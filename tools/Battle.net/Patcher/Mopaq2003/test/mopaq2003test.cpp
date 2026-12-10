// Ours: replays BNUpdate's Patch_D2.mpq build through either the original Mopaq-API inside
// BNUpdate-2003.exe or the rebuild (PatcherMopaq2003), so run.sh can compare the archives.
//
//   mopaq2003test <orig|new> <BNUpdate-2003.exe> <base.mpq|-> <out.mpq> <flags> <members.lst> [orig-implode]
//
// The call sequence is BNUpdate's (0x402d90, 0x406ad0, 0x4038c0, 0x402b90): copy the base archive to
// the output (none: start from no file, as after patch.cmd deletes patch_d2.mpq), MPQCreateArchive
// (out, flags | 0x20, 0x4000, 1, 0), then per member MPQSetLocale(lcid), MPQCreateFileFromMemory
// (name, 0x101, or 0x1 for .W3M .MP3 .SMK .MPQ), MPQSetLocale(0), and MPQCloseArchive(h, 0, NULL).
// members.lst has one member per line: name, lcid and the local file holding the data, tab-separated.
//
// The original is used in place: the exe has no relocations, so its sections are copied to their
// addresses (into the hole described below; its headers are not needed), its imports are bound, and
// its functions are called at their addresses. Its entry point is not run; only the archive list's
// constructor (0x420a10) is, as the Mopaq-API needs nothing else of the CRT start-up and the static
// Storm sets itself up.
// "orig-implode" makes the rebuild call the 2003 PKWARE implode (0x4177a0) instead of the tree's.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "mpqapi.h"

typedef HARCHIVE(__stdcall *CREATEARCHIVE)(LPCSTR, DWORD, DWORD, BOOL, DWORD);
typedef BOOL(__stdcall *CREATEFILEFROMMEMORY)(HARCHIVE, LPCSTR, DWORD, LPBYTE, DWORD);
typedef BOOL(__stdcall *SETLOCALE)(LCID);
typedef BOOL(__stdcall *CLOSEARCHIVE)(HARCHIVE, BOOL, LPCSTR);

// Set by main for stormshim.cpp: the 2003 implode, or NULL for the tree's.
void *g_origimplode;

static const DWORD BN_IMAGEBASE        = 0x400000;
static const DWORD BN_ARCHIVELIST_CTOR = 0x420a10;
static const DWORD BN_CREATEARCHIVE    = 0x420bd0;
static const DWORD BN_CREATEFILE       = 0x421fb0;
static const DWORD BN_SETLOCALE        = 0x422580;
static const DWORD BN_CLOSEARCHIVE     = 0x4225a0;
static const DWORD BN_IMPLODE          = 0x4177a0;

// Wine maps its own data near 0x400000 before main runs, so the space is taken at link time: this
// program's image base is 0x400000 and its first section, .bnimg, is an empty hole from 0x401000 to
// BNUpdate's image end (run.sh links with --section-start=.bnimg=0x401000 and -Ttext=0x448000).
#define BN_HOLESIZE 0x47000
__asm__(".section .bnimg,\"bwx\"\n.globl _bnimg\n_bnimg:\n.space 0x47000\n.text\n");
extern unsigned char bnimg[] __asm__("_bnimg");

static std::vector<unsigned char> ReadAll(const char *path) {
    std::vector<unsigned char> data;
    FILE *f = fopen(path, "rb");
    if (!f)
        return data;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    data.resize(size > 0 ? (size_t)size : 0);
    if (size > 0 && fread(data.data(), 1, (size_t)size, f) != (size_t)size)
        data.clear();
    fclose(f);
    return data;
}

static bool MapImage(const char *path) {
    std::vector<unsigned char> file = ReadAll(path);
    if (file.size() < sizeof(IMAGE_DOS_HEADER))
        return false;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)file.data();
    IMAGE_NT_HEADERS32 *nt = (IMAGE_NT_HEADERS32 *)(file.data() + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.ImageBase != BN_IMAGEBASE)
        return false;

    // The image goes into this program's own .bnimg hole (0x401000-0x447fff); its headers stay ours.
    unsigned char *base = (unsigned char *)(uintptr_t)BN_IMAGEBASE;
    DWORD holesize = nt->OptionalHeader.SizeOfImage - 0x1000;
    DWORD oldprotect;
    if (bnimg != base + 0x1000 || holesize > BN_HOLESIZE ||
        !VirtualProtect(bnimg, holesize, PAGE_EXECUTE_READWRITE, &oldprotect)) {
        fprintf(stderr, "the .bnimg hole is not at 0x401000 or too small\n");
        return false;
    }
    memset(bnimg, 0, holesize);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        DWORD raw = sec->SizeOfRawData < sec->Misc.VirtualSize || !sec->Misc.VirtualSize ? sec->SizeOfRawData
                                                                                          : sec->Misc.VirtualSize;
        if (raw && sec->PointerToRawData + raw <= file.size())
            memcpy(base + sec->VirtualAddress, file.data() + sec->PointerToRawData, raw);
    }

    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (IMAGE_IMPORT_DESCRIPTOR *imp = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress); imp->Name; imp++) {
        const char *dll = (const char *)(base + imp->Name);
        HMODULE module = LoadLibraryA(dll);
        if (!module) {
            fprintf(stderr, "cannot load %s\n", dll);
            return false;
        }
        IMAGE_THUNK_DATA32 *lookup = (IMAGE_THUNK_DATA32 *)(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        IMAGE_THUNK_DATA32 *iat = (IMAGE_THUNK_DATA32 *)(base + imp->FirstThunk);
        for (; lookup->u1.AddressOfData; lookup++, iat++) {
            FARPROC proc;
            if (lookup->u1.Ordinal & IMAGE_ORDINAL_FLAG32)
                proc = GetProcAddress(module, (LPCSTR)(uintptr_t)IMAGE_ORDINAL32(lookup->u1.Ordinal));
            else
                proc = GetProcAddress(module, (const char *)((IMAGE_IMPORT_BY_NAME *)(base + lookup->u1.AddressOfData))->Name);
            // Imports the Mopaq-API does not reach may be missing under wine; they stay unbound.
            iat->u1.Function = (DWORD)(uintptr_t)proc;
        }
    }

    ((void (*)())(uintptr_t)BN_ARCHIVELIST_CTOR)();
    return true;
}

struct Member {
    std::string name;
    LCID lcid;
    std::string file;
};

static std::vector<Member> ReadMembers(const char *path) {
    std::vector<Member> members;
    FILE *f = fopen(path, "rb");
    if (!f)
        return members;
    char line[2048];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *tab1 = strchr(line, '\t');
        char *tab2 = tab1 ? strchr(tab1 + 1, '\t') : NULL;
        if (!tab2)
            continue;
        *tab1 = *tab2 = 0;
        members.push_back(Member{line, (LCID)strtoul(tab1 + 1, NULL, 0), tab2 + 1});
    }
    fclose(f);
    return members;
}

// BNUpdate 0x403990: the extension after the last '\' and the last '.' picks the flags.
static DWORD MemberFlags(const char *name) {
    const char *slash = strrchr(name, '\\');
    const char *dot = strrchr(slash ? slash : name, '.');
    if (dot && (!_stricmp(dot, ".W3M") || !_stricmp(dot, ".MP3") || !_stricmp(dot, ".SMK") || !_stricmp(dot, ".MPQ")))
        return MPQAPI_FILE_FLAG_1;
    return MPQAPI_FILE_FLAG_1 | MPQ_COMPRESSED_PKWARE;
}

int main(int argc, char **argv) {
    if (argc < 7) {
        fprintf(stderr, "usage: %s <orig|new> <BNUpdate-2003.exe> <base.mpq|-> <out.mpq> <flags> <members.lst> [orig-implode]\n", argv[0]);
        return 2;
    }
    bool orig = !strcmp(argv[1], "orig");
    const char *base = argv[3];
    const char *out = argv[4];
    DWORD flags = strtoul(argv[5], NULL, 0);
    if (!MapImage(argv[2]))
        return 3;
    if (argc > 7 && !strcmp(argv[7], "orig-implode"))
        g_origimplode = (void *)(uintptr_t)BN_IMPLODE;

    CREATEARCHIVE createarchive = orig ? (CREATEARCHIVE)(uintptr_t)BN_CREATEARCHIVE : MPQCreateArchive;
    CREATEFILEFROMMEMORY createfile = orig ? (CREATEFILEFROMMEMORY)(uintptr_t)BN_CREATEFILE : MPQCreateFileFromMemory;
    SETLOCALE setlocale = orig ? (SETLOCALE)(uintptr_t)BN_SETLOCALE : MPQSetLocale;
    CLOSEARCHIVE closearchive = orig ? (CLOSEARCHIVE)(uintptr_t)BN_CLOSEARCHIVE : MPQCloseArchive;

    std::vector<Member> members = ReadMembers(argv[6]);
    if (members.empty()) {
        fprintf(stderr, "no members in %s\n", argv[6]);
        return 4;
    }

    DeleteFileA(out);
    if (strcmp(base, "-") && !CopyFileA(base, out, FALSE)) {
        fprintf(stderr, "cannot copy %s (error %lu)\n", base, GetLastError());
        return 5;
    }

    HARCHIVE archive = createarchive(out, flags | MPQAPI_ARCHIVE_OPEN_ALWAYS, 0x4000, TRUE, 0);
    if (!archive) {
        fprintf(stderr, "MPQCreateArchive failed (error 0x%08lx)\n", GetLastError());
        return 6;
    }
    unsigned failed = 0;
    for (const Member &m : members) {
        std::vector<unsigned char> data = ReadAll(m.file.c_str());
        setlocale(m.lcid);
        if (!createfile(archive, m.name.c_str(), MemberFlags(m.name.c_str()), data.data(), (DWORD)data.size())) {
            fprintf(stderr, "MPQCreateFileFromMemory %s failed (error 0x%08lx)\n", m.name.c_str(), GetLastError());
            failed++;
        }
        setlocale(0);
    }
    if (!closearchive(archive, FALSE, NULL)) {
        fprintf(stderr, "MPQCloseArchive failed (error 0x%08lx)\n", GetLastError());
        return 7;
    }
    printf("%s: %u members, %u failed\n", orig ? "orig" : "new", (unsigned)members.size(), failed);
    return failed ? 8 : 0;
}
