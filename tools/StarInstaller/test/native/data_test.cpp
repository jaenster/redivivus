// data_test.cpp (test only): the real-data commands of native_test (README.md, "Tests on real
// data"). Each one runs reconstructed code on inputs test_data.ts prepares from the disc's archives,
// the installer's resource fork and the original binary, and prints what it computed, one line per
// case; test_data.ts compares that with its own reading of the same data and with the original's
// code run in an interpreter.
//
// StarInstallerFiles.cpp, StarInstallerPage.cpp and Font.cpp are included here, unchanged, so that
// their file-static functions and globals (ResetInstallState's lists, ParseDecimal,
// TextFindLineEnd) are reachable; StarInstaller.cpp is linked as its own object (built with
// -Dmain=StarInstaller_main, its `main` being the installer's). Everything they import that nothing
// defines is an abort() stub (build.sh).
//
//   native_test wav <file>...          FindRiffChunk/ParseWaveFile on each file, on every truncation
//                                      of it to less than 256 bytes and on the file short by 1, 2, 8
//   native_test insttype [<type>]      InstallTypeToFlags for 1..6, or for one type
//   native_test vers <pairs>           CompareVersRecords on each line "<8 hex> <8 hex>"
//   native_test reset                  ResetInstallState on 0xA5-filled state; dumps the state
//   native_test decimal <cases>        ParseDecimal on each line "<hex string> <offset>"
//   native_test font <fnt> <cases> <surfaces>
//                                      widths, TextFindLineEnd and TextDrawInRect (see testFont)
#include "StarInstallerFiles.cpp"
#include "StarInstallerPage.cpp"
#include "Font.cpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <string>

static_assert(sizeof(FSSpec) == 70, "FSSpec must have the Mac layout");

// StarInstaller.cpp's file-local WAVEFORMATEX, declared again with the same layout (and name) so
// that ParseWaveFile can be called.
#pragma pack(push, 2)
struct WaveFormat {
    UInt16 formatTag;
    UInt16 channels;
    UInt32 samplesPerSec;
    UInt32 avgBytesPerSec;
    UInt16 blockAlign;
    UInt16 bitsPerSample;
    UInt16 extraSize;
};
#pragma pack(pop)
static_assert(sizeof(WaveFormat) == 0x12, "WaveFormat");
const UInt8 *FindRiffChunk(const UInt8 *data, UInt32 *remaining, UInt32 id, UInt32 *size);
const UInt8 *ParseWaveFile(const UInt8 *data, UInt32 *size, WaveFormat *format);
UInt32 InstallTypeToFlags(SInt32 installType);

static std::vector<UInt8> readAll(const char *path) {
    std::vector<UInt8> out;
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "cannot open %s\n", path);
        exit(2);
    }
    UInt8 buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0)
        out.insert(out.end(), buf, buf + n);
    fclose(f);
    return out;
}

static std::vector<std::string> readLines(const char *path) {
    std::vector<UInt8> all = readAll(path);
    std::vector<std::string> lines;
    std::string cur;
    for (UInt8 c : all) {
        if (c == '\n') {
            lines.push_back(cur);
            cur.clear();
        }
        else
            cur.push_back((char)c);
    }
    if (!cur.empty())
        lines.push_back(cur);
    return lines;
}

static std::string unhex(const char *h) {
    std::string s;
    for (; h[0] && h[1]; h += 2) {
        unsigned v;
        sscanf(h, "%2x", &v);
        s.push_back((char)v);
    }
    return s;
}

static long offsetOf(const UInt8 *p, const UInt8 *base) {
    return p ? (long)(p - base) : -1;
}

// ---- wav ----
static void wavCase(const char *name, const UInt8 *data, UInt32 length) {
    static const struct { const char *tag; UInt32 id; } tags[] = {
        { "fmt", 0x666D7420 }, { "data", 0x64617461 }, { "none", 0x6E6F6E65 } };
    for (const auto &t : tags) {
        UInt32 remaining = length >= 12 ? length - 12 : 0, size = 0xA5A5A5A5;
        const UInt8 *p = length >= 12 ? FindRiffChunk(data + 12, &remaining, t.id, &size) : NULL;
        printf("%s %u find %s %ld %u %u\n", name, length, t.tag, offsetOf(p, data), p ? size : 0, remaining);
    }
    UInt32 size = length;
    WaveFormat format;
    memset(&format, 0xA5, sizeof format);
    const UInt8 *p = ParseWaveFile(data, &size, &format);
    if (p)
        printf("%s %u parse %ld %u %u %u %u %u %u %u %u\n", name, length, offsetOf(p, data), size, format.formatTag,
               format.channels, format.samplesPerSec, format.avgBytesPerSec, format.blockAlign, format.bitsPerSample,
               format.extraSize);
    else
        printf("%s %u parse -1\n", name, length);
}

static int testWav(int argc, char **argv) {
    for (int i = 0; i < argc; i++) {
        std::vector<UInt8> d = readAll(argv[i]);
        const char *name = strrchr(argv[i], '/') ? strrchr(argv[i], '/') + 1 : argv[i];
        wavCase(name, d.data(), (UInt32)d.size());
        // truncations: a fresh copy of each prefix, so nothing past it is readable by accident
        // (the headers end well inside 256 bytes)
        UInt32 upto = d.size() < 256 ? (UInt32)d.size() : 256;
        for (UInt32 n = 0; n < upto; n++) {
            std::vector<UInt8> cut(d.begin(), d.begin() + n);
            cut.reserve(n + 1);
            wavCase(name, cut.data(), n);
        }
        // and short of the end by 1, 2 and 8 bytes (the data chunk may end the file)
        for (UInt32 back : { 1u, 2u, 8u })
            if (d.size() > 256 + back)
                wavCase(name, d.data(), (UInt32)d.size() - back);
    }
    return 0;
}

// ---- insttype ----
static int testInstallType(int argc, char **argv) {
    if (argc > 0) {
        SInt32 t = atoi(argv[0]);
        printf("type %d flags 0x%08x\n", (int)t, (unsigned)InstallTypeToFlags(t));
        return 0;
    }
    for (SInt32 t = 1; t <= 6; t++)
        printf("type %d flags 0x%08x\n", (int)t, (unsigned)InstallTypeToFlags(t));
    return 0;
}

// ---- vers ----
static int testVers(const char *path) {
    for (const std::string &l : readLines(path)) {
        unsigned a, b;
        if (sscanf(l.c_str(), "%x %x", &a, &b) != 2)
            continue;
        NumVersion x = { (UInt8)(a >> 24), (UInt8)(a >> 16), (UInt8)(a >> 8), (UInt8)a };
        NumVersion y = { (UInt8)(b >> 24), (UInt8)(b >> 16), (UInt8)(b >> 8), (UInt8)b };
        printf("%08x %08x %d\n", a, b, (int)CompareVersRecords(&x, &y));
    }
    return 0;
}

// ---- reset ----
// Every byte ResetInstallState may touch, in the original's address order, as hex. The state is
// filled with 0xA5 first; with values that are 0x00 or 0xA5 bytes (or a single byte) the host's byte
// order does not show, so the dump reads as the PowerPC layout.
static void dumpBytes(const char *what, const void *p, size_t n) {
    printf("%s ", what);
    for (size_t i = 0; i < n; i++)
        printf("%02x", ((const UInt8 *)p)[i]);
    printf("\n");
}

static int testReset(void) {
    for (int i = 0; i < kInstallFileCount; i++) {
        InstallFileEntry &e = g_InstallFiles[i];
        memset(&e.state, 0xA5, 1);
        memset(e.reserved25, 0xA5, sizeof e.reserved25);
        memset(&e.target, 0xA5, sizeof e.target);
        memset(&e.finalLocation, 0xA5, sizeof e.finalLocation);
    }
    memset(g_CreatedAliases, 0xA5, sizeof g_CreatedAliases);
    memset(g_CreatedDirs, 0xA5, sizeof g_CreatedDirs);
    memset(&g_TempFolder, 0xA5, sizeof g_TempFolder);
    memset(&g_TempFolder2, 0xA5, sizeof g_TempFolder2);
    memset(g_ProgressStatus, 0xA5, sizeof g_ProgressStatus);
    memset(&g_InstallResult, 0xA5, sizeof g_InstallResult);
    memset(&g_InstallThreadRunning, 0xA5, sizeof g_InstallThreadRunning);
    memset(&g_InstallCancelled, 0xA5, sizeof g_InstallCancelled);
    memset(&g_InstallBytesDone, 0xA5, sizeof g_InstallBytesDone);
    memset(&g_InstallBytesTotal, 0xA5, sizeof g_InstallBytesTotal);
    memset(&g_InstallUnused24, 0xA5, sizeof g_InstallUnused24);
    memset(&g_TempFolderDirID, 0xA5, sizeof g_TempFolderDirID);
    memset(&g_CreatedDirCount, 0xA5, sizeof g_CreatedDirCount);
    memset(&g_CreatedAliasCount, 0xA5, sizeof g_CreatedAliasCount);
    ResetInstallState();
    // 1001af10..1001af30, one word each
    const void *words[] = { &g_InstallResult, &g_InstallThreadRunning, &g_InstallCancelled, &g_InstallBytesDone,
                            &g_InstallBytesTotal, &g_InstallUnused24, &g_TempFolderDirID, &g_CreatedDirCount,
                            &g_CreatedAliasCount };
    static_assert(sizeof(BOOL) == 4 && sizeof(UInt32) == 4 && sizeof(SInt32) == 4, "word globals");
    char what[32];
    for (int k = 0; k < 9; k++) {
        snprintf(what, sizeof what, "%08x", 0x1001af10 + 4 * k);
        dumpBytes(what, words[k], 4);
    }
    for (int i = 0; i < kInstallFileCount; i++) {
        const InstallFileEntry &e = g_InstallFiles[i];
        UInt8 runtime[0x90];
        runtime[0] = e.state;
        memcpy(runtime + 1, e.reserved25, 3);
        memcpy(runtime + 4, &e.target, 70);
        memcpy(runtime + 4 + 70, &e.finalLocation, 70);
        snprintf(what, sizeof what, "%08x", 0x1001b230 + 0xb4 * i + 0x24);
        dumpBytes(what, runtime, sizeof runtime);
    }
    dumpBytes("1001c478", g_CreatedAliases, sizeof g_CreatedAliases);
    dumpBytes("1001c8d8", g_CreatedDirs, sizeof g_CreatedDirs);
    dumpBytes("1001cd38", &g_TempFolder, sizeof g_TempFolder);
    dumpBytes("1001cd80", &g_TempFolder2, sizeof g_TempFolder2);
    dumpBytes("1001cdc6", g_ProgressStatus, sizeof g_ProgressStatus);
    return 0;
}

// ---- decimal ----
static int testDecimal(const char *path) {
    for (const std::string &l : readLines(path)) {
        char hex[1024];
        int offset;
        if (sscanf(l.c_str(), "%1023s %d", hex, &offset) != 2)
            continue;
        std::string s = unhex(hex);
        const char *cursor = s.c_str() + offset;
        SInt32 v = ParseDecimal(&cursor);
        printf("%s %d %d %ld\n", hex, offset, (int)v, (long)(cursor - s.c_str()));
    }
    return 0;
}

// ---- font ----
// The font in host memory: FontLoad's fix-up writes a pointer into each 4-byte offset slot, which on
// a 64-bit host overruns the table, so the header is built here with host-sized pointers into a
// copy of the file (what FontLoad produces where pointers are 4 bytes).
static FontHeader *hostFont(const std::vector<UInt8> &file, std::vector<UInt8> &keep) {
    keep = file;
    UInt8 low = file[4], high = file[5];
    size_t count = (size_t)high - low + 1;
    FontHeader *f = (FontHeader *)calloc(1, sizeof(FontHeader) + count * sizeof(FontGlyph *));
    f->magic = 0x464f4e54; // 'FONT', host order (FontLoad's SwapLE32 result)
    f->lowChar = low;
    f->highChar = high;
    f->maxWidth = file[6];
    f->maxHeight = file[7];
    for (size_t k = 0; k < count; k++) {
        const UInt8 *s = &file[8 + 4 * k];
        UInt32 off = (UInt32)s[0] | ((UInt32)s[1] << 8) | ((UInt32)s[2] << 16) | ((UInt32)s[3] << 24);
        f->glyphs[k] = off ? (FontGlyph *)(keep.data() + off) : NULL;
    }
    return f;
}

// Cases, one per line:
//   find <wrap> <clipLeft> <clipRight> <penX> <hex text>   TextFindLineEnd: "find <end offset> <penX>"
//   draw <x> <y> <clipRight> <clipBottom> <hex text>       TextDrawInRect on a zeroed 592x432 surface:
//                                                          "draw <rest offset or -1> <l t r b>", the
//                                                          surface appended to <surfaces>
static int testFont(const char *fnt, const char *casesPath, const char *surfacesPath) {
    std::vector<UInt8> keep;
    FontHeader *font = hostFont(readAll(fnt), keep);
    for (int k = 0; k < 6; k++)
        for (int j = 0; j < 8; j++)
            g_TextColorTables[k][j] = (UInt8)(0x10 * (k + 1) + j);
    TextSetFont(NULL);
    TextSetFont(font);
    for (int c = 0; c < 256; c++)
        printf("width %d %u\n", c, (unsigned)TextGetCharWidth((UInt8)c));
    printf("state tab %u spacing %u gap %u flags 0x%x height %u\n", g_TextTabWidth, g_TextSpacing, g_TextLineGap,
           g_TextFlags, g_TextFontHeight);
    static UInt8 surface[592 * 432];
    FILE *out = fopen(surfacesPath, "wb");
    if (!out)
        return 2;
    for (const std::string &l : readLines(casesPath)) {
        char kind[8], hex[8192];
        int a, b, c, d, e;
        if (sscanf(l.c_str(), "%7s", kind) != 1)
            continue;
        if (!strcmp(kind, "find") && sscanf(l.c_str(), "find %d %d %d %d %8191s", &a, &b, &c, &d, hex) == 5) {
            std::string s = unhex(hex);
            g_TextWordWrap = (UInt8)a;
            g_TextClipRect.left = (SInt16)b;
            g_TextClipRect.right = (SInt16)c;
            g_TextPenX = d;
            const char *end = TextFindLineEnd(s.c_str());
            printf("find %ld %d\n", (long)(end - s.c_str()), (int)g_TextPenX);
        }
        else if (!strcmp(kind, "draw") && sscanf(l.c_str(), "draw %d %d %d %d %8191s", &a, &b, &c, &d, hex) == 5) {
            (void)e;
            std::string s = unhex(hex);
            g_TextWordWrap = 1;
            memset(surface, 0, sizeof surface);
            TextSetSurface(surface, 592, 432);
            TextSetFont(NULL);
            TextSetFont(font);
            g_TextClipRect.right = (SInt16)c;
            g_TextClipRect.bottom = (SInt16)d;
            const char *rest = TextDrawInRect(a, b, s.c_str());
            printf("draw %ld %d %d %d %d\n", rest ? (long)(rest - s.c_str()) : -1L, g_TextDirtyRect.left,
                   g_TextDirtyRect.top, g_TextDirtyRect.right, g_TextDirtyRect.bottom);
            fwrite(surface, 1, sizeof surface, out);
        }
    }
    fclose(out);
    return 0;
}

int realDataMain(int argc, char **argv) {
    const char *cmd = argv[1];
    if (!strcmp(cmd, "wav"))
        return testWav(argc - 2, argv + 2);
    if (!strcmp(cmd, "insttype"))
        return testInstallType(argc - 2, argv + 2);
    if (!strcmp(cmd, "vers") && argc == 3)
        return testVers(argv[2]);
    if (!strcmp(cmd, "reset"))
        return testReset();
    if (!strcmp(cmd, "decimal") && argc == 3)
        return testDecimal(argv[2]);
    if (!strcmp(cmd, "font") && argc == 5)
        return testFont(argv[2], argv[3], argv[4]);
    return -1;
}
