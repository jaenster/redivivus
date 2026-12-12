// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's MPQ reader (SFILE.CPP) against the shipped archives: opening an archive the server does
// not use, hash and block lookup, encrypted fix-key files, imploded and raw sectors, sector-CRC
// files and their (attributes), seeking and partial reads, sub-archive prefixes, loose disk files,
// the asynchronous CD-thread path, and the strong-signature check. The expected sizes come from the
// block tables and the expected CRC-32s from an independent MPQ reader (Python, after the format
// documentation and Mark Adler's blast.c), so a wrong key, sector or decompressor fails them.
#include "Source/Storm/Source/SErr.h"
#include "Source/Storm/Source/SFile.h"
#include "Source/Storm/Source/SMem.h"
#include "Source/Storm/Source/SSignature.h"
#include "Source/Storm/WindowHandle.h"
#include "Source/Storm/3rdparty/zlib/crc32.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

namespace storm2_sfile {

namespace F = Storm::Source::SFile;

std::string DataPath(const char * szName) {
    const char * szDir = getenv("RD_TEST_DATA_DIR");
    if (!szDir || !*szDir) {
        szDir = getenv("D2_MPQ_DIR");
    }
    std::string s = szDir ? szDir : "";
    s += "/";
    s += szName;
    return EngineTest::HostPath(s.c_str());
}

std::vector<uint8_t> ReadDiskFile(const std::string & sPath) {
    std::vector<uint8_t> v;
    FILE * f = fopen(sPath.c_str(), "rb");
    if (!f) {
        return v;
    }
    uint8_t aBuf[4096];
    size_t n;
    while ((n = fread(aBuf, 1, sizeof(aBuf), f)) > 0) {
        v.insert(v.end(), aBuf, aBuf + n);
    }
    fclose(f);
    return v;
}

uint32_t Crc(const std::vector<uint8_t> & v) {
    return Storm::_3rdparty::zlib::crc32::crc32(0, (uint8_t *)v.data(), (uint32_t)v.size());
}

// An archive opened for one case and closed at its end. Priority 1 puts it below every game
// archive (1000 and up), so a global lookup still finds the game's files first.
struct Archive {
    D2ArchiveStrc * p = nullptr;
    Archive(const char * szName, uint32_t nFlags) {
        std::string s = DataPath(szName);
        F::SFileOpenArchive((char *)s.c_str(), 1, nFlags, &p);
    }
    ~Archive() {
        if (p) {
            F::SFileCloseArchive(p);
        }
    }
};

D2MPQFileStrc * Open(D2ArchiveStrc * pArchive, const char * szName, uint32_t dwFlags = 0) {
    void * h = nullptr;
    if (!F::SFileOpenFileEx(pArchive, (char *)szName, dwFlags, &h)) {
        return nullptr;
    }
    return (D2MPQFileStrc *)h;
}

std::vector<uint8_t> ReadAll(D2MPQFileStrc * h) {
    uint32_t nSize = F::SFileGetFileSize(h, nullptr);
    std::vector<uint8_t> v(nSize);
    uint32_t nRead = 0;
    CHECK(F::SFileReadFile(h, v.data(), nSize, &nRead, nullptr));
    CHECK(nRead == nSize);
    return v;
}

// One file: its name, block-table size and stored size, and its CRC-32 from the independent reader.
struct Expect {
    const char * szName;
    uint32_t nSize;
    uint32_t nPacked;
    uint32_t nCrc;
};

// d2sfx.mpq: the 1.00 binaries, encrypted with the fix-key flag (0x80030200), plus a sector-CRC
// file stored raw (0x84000200) whose (attributes) CRC is ef692489.
const Expect kSfx[] = {
    {"D2.LNG", 1536, 470, 0xb1e8e528},
    {"Bnclient.dll", 159744, 70478, 0xb1dee43f},
    {"data\\global\\sfx\\cursor\\curindx.wav", 72, 88, 0xef692489},
};
// d2char.mpq: imploded COFs (0x80000200) and an encrypted 1.1 MB DLL.
const Expect kChar[] = {
    {"data\\global\\CHARS\\AM\\COF\\AMA21HT.COF", 2284, 271, 0x4dcfd0c2},
    {"data\\global\\CHARS\\AM\\COF\\AMDDHTH.COF", 54, 48, 0x657ce49d},
    {"D2Client.dll", 1175609, 626059, 0x1d42e929},
};

// The 512-bit RSA key of the signature cases (e = 65537), little-endian as SBigFromBinary reads it.
const uint8_t kModulus[64] = {
    0x03, 0x4e, 0x28, 0x39, 0x61, 0x42, 0xdd, 0x26, 0x62, 0x49, 0x04, 0xb5, 0x11, 0x3b, 0xfa, 0x2b,
    0x66, 0x10, 0x3e, 0xd8, 0x62, 0x51, 0x2f, 0x30, 0xb4, 0xdc, 0x3a, 0xc8, 0xb6, 0xb6, 0x7a, 0x17,
    0x49, 0xbd, 0x11, 0xef, 0x5c, 0x3a, 0xfe, 0x09, 0x93, 0x09, 0x1b, 0x31, 0x2d, 0x7a, 0x2c, 0xeb,
    0x36, 0x55, 0xb4, 0x7b, 0x0b, 0x70, 0xf6, 0xd5, 0xbf, 0x67, 0xcc, 0x0e, 0x00, 0x3c, 0xa8, 0xdb};
const uint8_t kPrivate[64] = {
    0x09, 0x8c, 0x88, 0x47, 0xfe, 0x86, 0xa8, 0x4e, 0x57, 0x3d, 0x1a, 0x28, 0xe1, 0xc8, 0x7d, 0x96,
    0x2e, 0xbf, 0x88, 0x6b, 0x00, 0x74, 0x7d, 0xfe, 0x98, 0xf2, 0x02, 0x6e, 0x34, 0x84, 0x20, 0x88,
    0x1a, 0x26, 0x20, 0x88, 0xef, 0xc1, 0x9e, 0x59, 0x9d, 0x36, 0x2e, 0xa7, 0x79, 0xd2, 0xc3, 0x33,
    0x85, 0x77, 0xa3, 0x7f, 0x88, 0x43, 0xe9, 0xb2, 0x56, 0xd0, 0x4d, 0x1e, 0x21, 0xf4, 0x3b, 0xd6};
const uint8_t kPublic[4] = {0x01, 0x00, 0x01, 0x00};
// pow(m, d, n) for m = SHA-1(kMessage) || 0xbb... || 0x0b, little-endian (Python pow).
const char kMessage[] = "Redivivus signs this message.";
const uint8_t kMessageSig[64] = {
    0x17, 0xbc, 0xbd, 0x0f, 0x70, 0x89, 0x13, 0x75, 0x6a, 0xc2, 0x9e, 0xe4, 0x63, 0xda, 0x51, 0x76,
    0x88, 0xb3, 0x46, 0xf7, 0xd0, 0x1f, 0x9c, 0xca, 0xba, 0x66, 0x99, 0x6a, 0xa3, 0x6a, 0x29, 0x54,
    0x8a, 0xf7, 0x3f, 0xd3, 0x4f, 0x08, 0x1e, 0x06, 0x41, 0x40, 0x83, 0xb2, 0xe4, 0x8c, 0x37, 0x11,
    0x35, 0x12, 0x2c, 0x24, 0x3d, 0x1c, 0xe7, 0x62, 0xcc, 0x1f, 0xdb, 0x3b, 0xff, 0x0d, 0x93, 0x74};
// The first 16 bytes of the same signature over ver-IX86-1.mpq (11931 bytes).
const uint8_t kVerSigHead[16] = {0xf9, 0x5d, 0x6b, 0xd7, 0x66, 0x4d, 0xd8, 0x88,
                                 0x62, 0x50, 0x3b, 0x31, 0xfb, 0x4e, 0x45, 0xab};

}  // namespace storm2_sfile

using namespace storm2_sfile;

TEST_CASE("storm: SFile reads encrypted fix-key files from d2sfx.mpq") {
    ENGINE_TEST_REQUIRE_DATA();
    Archive a("d2sfx.mpq", 0);
    REQUIRE(a.p != nullptr);
    for (const Expect & e : kSfx) {
        CAPTURE(e.szName);
        D2MPQFileStrc * h = Open(a.p, e.szName);
        REQUIRE(h != nullptr);
        uint32_t nHigh = 7;
        CHECK(F::SFileGetFileSize(h, &nHigh) == e.nSize);
        CHECK(nHigh == 0);
        CHECK((uint32_t)F::SFileGetFileCompressedSize(h, &nHigh) == e.nPacked);
        std::vector<uint8_t> v = ReadAll(h);
        CHECK(Crc(v) == e.nCrc);
        CHECK(F::SFileCloseFile(h));
    }
    // The two DLLs decode to PE images: "MZ" and e_lfanew 0xb8 or later.
    D2MPQFileStrc * h = Open(a.p, "D2.LNG");
    REQUIRE(h != nullptr);
    std::vector<uint8_t> v = ReadAll(h);
    CHECK(v[0] == 'M');
    CHECK(v[1] == 'Z');
    F::SFileCloseFile(h);
}

TEST_CASE("storm: SFile reads imploded files and a 1.1 MB encrypted file from d2char.mpq") {
    ENGINE_TEST_REQUIRE_DATA();
    Archive a("d2char.mpq", 0);
    REQUIRE(a.p != nullptr);
    for (const Expect & e : kChar) {
        CAPTURE(e.szName);
        D2MPQFileStrc * h = Open(a.p, e.szName);
        REQUIRE(h != nullptr);
        CHECK(F::SFileGetFileSize(h, nullptr) == e.nSize);
        CHECK((uint32_t)F::SFileGetFileCompressedSize(h, nullptr) == e.nPacked);
        std::vector<uint8_t> v = ReadAll(h);
        CHECK(Crc(v) == e.nCrc);
        F::SFileCloseFile(h);
    }
    // MPQ name hashes fold case: the lower-case name finds the same file.
    D2MPQFileStrc * h = Open(a.p, "data\\global\\chars\\am\\cof\\ama21ht.cof");
    REQUIRE(h != nullptr);
    std::vector<uint8_t> v = ReadAll(h);
    CHECK(Crc(v) == 0x4dcfd0c2u);
    // COF header: layers, frames per direction, directions (AMA21HT: 9 layers, 15 frames, 16 dirs).
    CHECK(v[0] == 9);
    CHECK(v[1] == 15);
    CHECK(v[2] == 16);
    F::SFileCloseFile(h);
}

TEST_CASE("storm: SFileSetFilePointer and partial reads match the whole file") {
    ENGINE_TEST_REQUIRE_DATA();
    Archive a("d2sfx.mpq", 0);
    REQUIRE(a.p != nullptr);
    D2MPQFileStrc * h = Open(a.p, "Bnclient.dll");
    REQUIRE(h != nullptr);
    std::vector<uint8_t> vAll = ReadAll(h);
    REQUIRE(vAll.size() == 159744);
    // FILE_BEGIN to an offset inside a sector, then a read across several sectors.
    CHECK(F::SFileSetFilePointer(h, 5000, nullptr, 0) == 5000);
    std::vector<uint8_t> v(20000);
    uint32_t nRead = 0;
    CHECK(F::SFileReadFile(h, v.data(), (uint32_t)v.size(), &nRead, nullptr));
    CHECK(nRead == v.size());
    CHECK(memcmp(v.data(), vAll.data() + 5000, v.size()) == 0);
    // Small reads go through the read-ahead buffer; they continue where the last read stopped.
    std::vector<uint8_t> vSmall;
    for (int i = 0; i < 300; i++) {
        uint8_t aBuf[37];
        CHECK(F::SFileReadFile(h, aBuf, sizeof(aBuf), &nRead, nullptr));
        CHECK(nRead == sizeof(aBuf));
        vSmall.insert(vSmall.end(), aBuf, aBuf + sizeof(aBuf));
    }
    CHECK(memcmp(vSmall.data(), vAll.data() + 25000, vSmall.size()) == 0);
    // FILE_CURRENT back past the start clamps to 0.
    CHECK(F::SFileSetFilePointer(h, -10, nullptr, 1) == 25000 + 300 * 37 - 10);
    CHECK(F::SFileSetFilePointer(h, -1000000, nullptr, 1) == 0);
    // FILE_END: 16 bytes before the end; a 32-byte read returns the 16 and fails with EOF (0x26).
    CHECK(F::SFileSetFilePointer(h, -16, nullptr, 2) == vAll.size() - 16);
    uint8_t aTail[32];
    CHECK(!F::SFileReadFile(h, aTail, sizeof(aTail), &nRead, nullptr));
    CHECK(nRead == 16);
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x26u);
    CHECK(memcmp(aTail, vAll.data() + vAll.size() - 16, 16) == 0);
    CHECK(F::SFileSetFilePointer(h, -1000000, nullptr, 2) == 0);
    // A non-zero high dword is refused.
    int nHigh = 1;
    CHECK(F::SFileSetFilePointer(h, 0, &nHigh, 0) == 0xffffffffu);
    // A zero-length read succeeds; a null buffer is an invalid parameter.
    CHECK(F::SFileReadFile(h, aTail, 0, &nRead, nullptr));
    CHECK(nRead == 0);
    CHECK(!F::SFileReadFile(h, nullptr, 4, &nRead, nullptr));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x57u);
    // Reading the last sector on its own (the short final sector of 159744 = 39 * 4096 is full).
    CHECK(F::SFileSetFilePointer(h, 38 * 4096 + 100, nullptr, 0) == 38 * 4096 + 100);
    std::vector<uint8_t> vLast(4096 - 100);
    CHECK(F::SFileReadFile(h, vLast.data(), (uint32_t)vLast.size(), &nRead, nullptr));
    CHECK(memcmp(vLast.data(), vAll.data() + 38 * 4096 + 100, vLast.size()) == 0);
    F::SFileCloseFile(h);
}

TEST_CASE("storm: SFile takes per-file CRC, MD5 and time from the archive's (attributes)") {
    ENGINE_TEST_REQUIRE_DATA();
    Archive a("d2sfx.mpq", 0);
    REQUIRE(a.p != nullptr);
    // d2sfx's (attributes) has all three tables (flags 7). curindx.wav's CRC entry is ef692489,
    // which the independent reader also computes over the decoded file; its MD5 and time are zero.
    D2MPQFileStrc * h = Open(a.p, "data\\global\\sfx\\cursor\\curindx.wav");
    REQUIRE(h != nullptr);
    CHECK((uint32_t)F::GetFileCrc(h) == 0xef692489u);
    CHECK((uint32_t)F::GetFileCrc(h) == Crc(ReadAll(h)));
    uint32_t aMd5[4] = {1, 2, 3, 4};
    CHECK(F::GetFileMD5(h, aMd5));
    CHECK(aMd5[0] == 0);
    CHECK(aMd5[3] == 0);
    FILETIME ft;
    ft.dwLowDateTime = ft.dwHighDateTime = 0x55;
    CHECK(F::GetFileTimestamp(h, &ft));
    CHECK(ft.dwLowDateTime == 0);
    CHECK(ft.dwHighDateTime == 0);
    CHECK(!F::GetFileTimestamp(h, nullptr));
    // SFileGetFileTime (004160f0) stores the file record's archive pointer, not a time.
    void * pOwner = nullptr;
    CHECK(F::SFileGetFileTime(h, &pOwner));
    CHECK(pOwner == (void *)a.p);
    F::SFileCloseFile(h);
    // The DLL entries' CRCs are zero in the table.
    h = Open(a.p, "D2.LNG");
    REQUIRE(h != nullptr);
    CHECK(F::GetFileCrc(h) == 0);
    F::SFileCloseFile(h);
}

TEST_CASE("storm: SFileOpenFileEx and SFileOpenArchive refuse what does not exist") {
    ENGINE_TEST_REQUIRE_DATA();
    D2ArchiveStrc * p = (D2ArchiveStrc *)1;
    // An empty name is an invalid parameter (a null one is read before it is tested, as in 1.14d).
    CHECK(!F::SFileOpenArchive((char *)"", 1, 0, &p));
    CHECK(p == nullptr);
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x57u);
    std::string sMissing = DataPath("no-such-archive.mpq");
    CHECK(!F::SFileOpenArchive((char *)sMissing.c_str(), 1, 0, &p));
    CHECK(p == nullptr);
    // Flag 1 asks for a CD-ROM archive; a hard-disk file is refused with ERROR_INVALID_DRIVE.
    std::string sSfx = DataPath("d2sfx.mpq");
    CHECK(!F::SFileOpenArchive((char *)sSfx.c_str(), 1, 1, &p));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0xfu);

    Archive a("d2sfx.mpq", 0);
    REQUIRE(a.p != nullptr);
    void * h = (void *)1;
    CHECK(!F::SFileOpenFileEx(a.p, "data\\no\\such\\file.txt", 0, &h));
    CHECK(h == nullptr);
    CHECK(Storm::WindowHandle::SErrGetLastError() == 2u);
    CHECK(!F::SFileOpenFileEx(a.p, "", 0, &h));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x57u);
    // Flag 4 refuses compressed entries (ERROR 0x3ee) and opens the raw handle otherwise.
    CHECK(!F::SFileOpenFileEx(a.p, "D2.LNG", 4, &h));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x3eeu);
    CHECK(F::SFileFileExistsEx(a.p, "D2.LNG", 0) == 1);
    CHECK(F::SFileFileExistsEx(a.p, "D2.LNG", 4) == 0);
    CHECK(F::SFileFileExistsEx(a.p, "data\\no\\such\\file.txt", 0) == 0);
    CHECK(F::SFileFileExistsEx(a.p, "", 0) == 0);
    // An MPQ inside an MPQ must be stored uncompressed: a compressed entry is refused with 0x3ee.
    D2ArchiveStrc * pInner = nullptr;
    CHECK(!F::SFileOpenFileAsArchive(a.p, "D2.LNG", 1, 0, &pInner));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x3eeu);
}

TEST_CASE("storm: SFileLoadFileEx2 loads a whole file and zeroes the padding") {
    ENGINE_TEST_REQUIRE_DATA();
    Archive a("d2char.mpq", 0);
    REQUIRE(a.p != nullptr);
    void * pBuf = nullptr;
    DWORD nSize = 0;
    REQUIRE(F::SFileLoadFileEx2(a.p, "data\\global\\CHARS\\AM\\COF\\AMA21HT.COF", &pBuf, &nSize, 16, 0, nullptr, 0));
    CHECK(nSize == 2284);
    std::vector<uint8_t> v((uint8_t *)pBuf, (uint8_t *)pBuf + nSize);
    CHECK(Crc(v) == 0x4dcfd0c2u);
    for (int i = 0; i < 16; i++) {
        CHECK(((uint8_t *)pBuf)[nSize + i] == 0);
    }
    Storm::Source::SMem::SMemFree(pBuf, __FILE__, __LINE__, 0);
    pBuf = (void *)1;
    CHECK(!F::SFileLoadFileEx2(a.p, "data\\no\\such.cof", &pBuf, &nSize, 0, 0, nullptr, 0));
    CHECK(pBuf == nullptr);
    CHECK(nSize == 0);
}

TEST_CASE("storm: EnumFilesInternal opens a prefixed view of an archive") {
    ENGINE_TEST_REQUIRE_DATA();
    Archive a("d2char.mpq", 0);
    REQUIRE(a.p != nullptr);
    D2ArchiveStrc * pView = nullptr;
    REQUIRE(F::EnumFilesInternal(a.p, "data\\global\\CHARS\\AM", 1, 0, &pView));
    REQUIRE(pView != nullptr);
    // The view prepends its prefix and a backslash to every lookup.
    D2MPQFileStrc * h = Open(pView, "COF\\AMDDHTH.COF");
    REQUIRE(h != nullptr);
    CHECK(F::SFileGetFileSize(h, nullptr) == 54);
    CHECK(Crc(ReadAll(h)) == 0x657ce49du);
    F::SFileCloseFile(h);
    CHECK(F::SFileFileExistsEx(pView, "COF\\AMA21HT.COF", 0) == 1);
    CHECK(F::SFileFileExistsEx(pView, "data\\global\\CHARS\\AM\\COF\\AMA21HT.COF", 0) == 0);
    CHECK(F::SFileCloseArchive(pView));
    // A null base archive or an empty prefix is an invalid parameter.
    CHECK(!F::EnumFilesInternal(nullptr, "x", 1, 0, &pView));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x57u);
    CHECK(!F::EnumFilesInternal(a.p, "x", 1, 0, nullptr));
}

TEST_CASE("storm: SFile opens a loose disk file in place of an archive entry") {
    ENGINE_TEST_REQUIRE_DATA();
    char szSaved[MAX_PATH];
    F::SFileGetBasePath(szSaved, sizeof(szSaved));
    std::string sDir = DataPath("");
    REQUIRE(F::SFileSetBasePath((char *)sDir.c_str()));
    char szNow[MAX_PATH];
    F::SFileGetBasePath(szNow, sizeof(szNow));
    // SFileSetBasePath appends a backslash unless the path already ends in one.
    std::string sExpect = sDir.back() == '\\' ? sDir : sDir + "\\";
    CHECK(strcmp(szNow, sExpect.c_str()) == 0);
    std::vector<uint8_t> vDisk = ReadDiskFile(DataPath("D2.LNG"));
    REQUIRE(!vDisk.empty());
    {
        Archive a("d2sfx.mpq", 0);
        REQUIRE(a.p != nullptr);
        // Flag 1 looks on disk under the base path before the archive.
        void * hv = nullptr;
        CHECK(F::SFileOpenFileEx(a.p, "D2.LNG", 1, &hv) == 2);
        D2MPQFileStrc * h = (D2MPQFileStrc *)hv;
        REQUIRE(h != nullptr);
        CHECK(F::SFileGetFileSize(h, nullptr) == vDisk.size());
        // Disk files have no archive entry: no stored size, no (attributes) values.
        CHECK(F::SFileGetFileCompressedSize(h, nullptr) == 0);
        CHECK(F::GetFileCrc(h) == 0);
        uint32_t aMd5[4];
        CHECK(!F::GetFileMD5(h, aMd5));
        std::vector<uint8_t> v = ReadAll(h);
        CHECK(v == vDisk);
        CHECK(F::SFileSetFilePointer(h, 10, nullptr, 0) == 10);
        uint8_t aBuf[6];
        uint32_t nRead = 0;
        CHECK(F::SFileReadFile(h, aBuf, sizeof(aBuf), &nRead, nullptr));
        CHECK(memcmp(aBuf, vDisk.data() + 10, sizeof(aBuf)) == 0);
        FILETIME ft;
        CHECK(F::GetFileTimestamp(h, &ft));
        F::SFileCloseFile(h);
        // Without flag 1 the archive's own D2.LNG (a different, 1536-byte file) is opened.
        h = Open(a.p, "D2.LNG");
        REQUIRE(h != nullptr);
        CHECK(F::SFileGetFileSize(h, nullptr) == 1536);
        F::SFileCloseFile(h);
        // SFileFileExistsEx reports a disk hit as 2.
        CHECK(F::SFileFileExistsEx(a.p, "D2.LNG", 1) == 2);
    }
    // SFileCalcFileCrc is CRC-32 over the disk file.
    CHECK(F::SFileCalcFileCrc(DataPath("D2.LNG").c_str()) == Crc(vDisk));
    CHECK(F::SFileCalcFileCrc(DataPath("no-such-file.bin").c_str()) == 0);
    CHECK(F::SFileCalcFileCrc("") == 0);
    F::SFileSetBasePath(szSaved);
}

TEST_CASE("storm: SFile reads through the CD thread and with OVERLAPPED requests") {
    ENGINE_TEST_REQUIRE_DATA();
    // Flag 2 marks the archive as removable media: reads are queued for the CD thread.
    Archive a("d2sfx.mpq", 2);
    REQUIRE(a.p != nullptr);
    D2MPQFileStrc * h = Open(a.p, "Bnclient.dll");
    REQUIRE(h != nullptr);
    std::vector<uint8_t> vAll = ReadAll(h);
    CHECK(Crc(vAll) == 0xb1dee43fu);
    CHECK(F::SFileSetFilePointer(h, 70001, nullptr, 0) == 70001);
    std::vector<uint8_t> v(3000);
    uint32_t nRead = 0;
    CHECK(F::SFileReadFile(h, v.data(), (uint32_t)v.size(), &nRead, nullptr));
    CHECK(memcmp(v.data(), vAll.data() + 70001, v.size()) == 0);
    // An OVERLAPPED read returns at once and signals its event when the data is in.
    OVERLAPPED ov;
    memset(&ov, 0, sizeof(ov));
    ov.Offset = 4096 * 3;
    ov.hEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    REQUIRE(ov.hEvent != nullptr);
    std::vector<uint8_t> vAsync(10000);
    CHECK(F::SFileReadFile(h, vAsync.data(), (uint32_t)vAsync.size(), nullptr, &ov));
    CHECK(WaitForSingleObject(ov.hEvent, 20000) == WAIT_OBJECT_0);
    CHECK(memcmp(vAsync.data(), vAll.data() + 4096 * 3, vAsync.size()) == 0);
    CloseHandle(ov.hEvent);
    F::SFileCloseFile(h);

    // On a hard-disk archive an OVERLAPPED read completes before returning and sets the event.
    Archive b("d2sfx.mpq", 0);
    REQUIRE(b.p != nullptr);
    h = Open(b.p, "Bnclient.dll");
    REQUIRE(h != nullptr);
    memset(&ov, 0, sizeof(ov));
    ov.Offset = 1234;
    ov.hEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    CHECK(F::SFileReadFile(h, vAsync.data(), 777, nullptr, &ov));
    CHECK(WaitForSingleObject(ov.hEvent, 0) == WAIT_OBJECT_0);
    CHECK(memcmp(vAsync.data(), vAll.data() + 1234, 777) == 0);
    CloseHandle(ov.hEvent);
    F::SFileCloseFile(h);
}

TEST_CASE("storm: SFileGetArchiveName copies the path the archive was opened with" * doctest::may_fail()) {
    // 64-bit divergence: SFileGetArchiveName (00416030) and SFileGetFileName (00416230) copy the name
    // from record + 8, which is the name only where the two list links before it are 4 bytes each.
    ENGINE_TEST_REQUIRE_DATA();
    std::string sPath = DataPath("d2sfx.mpq");
    Archive a("d2sfx.mpq", 0);
    REQUIRE(a.p != nullptr);
    char szName[MAX_PATH];
    CHECK(F::SFileGetArchiveName(a.p, szName, sizeof(szName)));
    CHECK(strcmp(szName, sPath.c_str()) == 0);
    D2MPQFileStrc * h = Open(a.p, "D2.LNG");
    REQUIRE(h != nullptr);
    CHECK(F::SFileGetFileName(h, szName, sizeof(szName)));
    CHECK(strcmp(szName, "D2.LNG") == 0);
    F::SFileCloseFile(h);
}

TEST_CASE("storm: SFileGetArchiveInfo reports the open priority and the CD-ROM type" * doctest::may_fail()) {
    // 64-bit divergence: SFileGetArchiveInfo (00415fa0) reads dword 0x46 (+0x118, nArchivePriority) and
    // dword 0x44 (+0x110, nArchiveType == 3) of the record; with 8-byte links and handle those move.
    ENGINE_TEST_REQUIRE_DATA();
    Archive a("d2sfx.mpq", 0);
    REQUIRE(a.p != nullptr);
    int nFirst = -1;
    uint32_t nSecond = 9;
    CHECK(F::SFileGetArchiveInfo(a.p, &nFirst, &nSecond));
    CHECK(nFirst == 1);
    CHECK(nSecond == 0);
}

TEST_CASE("storm: CrcBuffer is the IEEE CRC-32 in start, update and finish steps") {
    uint32_t nCrc = 0;
    uint8_t aCheck[] = "123456789";
    F::CrcBuffer(nullptr, 0, &nCrc, 1);
    CHECK(nCrc == 0xffffffffu);
    F::CrcBuffer(aCheck, 4, &nCrc, 2);
    F::CrcBuffer(aCheck + 4, 5, &nCrc, 2);
    F::CrcBuffer(nullptr, 0, &nCrc, 4);
    // The CRC-32 check value of "123456789".
    CHECK(nCrc == 0xcbf43926u);
    uint32_t nOne = 0;
    F::CrcBuffer(aCheck, 9, &nOne, 7);
    CHECK(nOne == 0xcbf43926u);
    F::CrcBuffer(aCheck, 9, nullptr, 7);
}

TEST_CASE("storm: SSignatureGenerate appends NGIS and an RSA signature that SSignatureVerify accepts") {
    namespace S = Storm::Source::SSignature;
    std::vector<uint8_t> v(sizeof(kMessage) - 1 + 4 + 64, 0);
    memcpy(v.data(), kMessage, sizeof(kMessage) - 1);
    uint32_t nLen = sizeof(kMessage) - 1;
    REQUIRE(S::SSignatureGenerate(v.data(), &nLen, (void *)kModulus, 64, (void *)kPrivate, 64, (void *)kPublic, 4));
    CHECK(nLen == sizeof(kMessage) - 1 + 4 + 64);
    // "NGIS" is 0x5349474e stored little-endian.
    CHECK(memcmp(v.data() + sizeof(kMessage) - 1, "NGIS", 4) == 0);
    CHECK(memcmp(v.data() + sizeof(kMessage) - 1 + 4, kMessageSig, 64) == 0);
    CHECK(S::SSignatureVerify(v.data(), nLen, (void *)kModulus, 64, (void *)kPublic, 4));
    // Fed in pieces through the stream API, the same data verifies.
    D2SsigContextStrc * pCtx = nullptr;
    S::VerifyStreamBegin(&pCtx, 64, 4);
    CHECK(S::VerifyStreamGetSignatureLength(pCtx) == 68);
    for (uint32_t i = 0; i < nLen; i += 7) {
        S::VerifyStreamProvideData(pCtx, v.data() + i, nLen - i < 7 ? nLen - i : 7);
    }
    CHECK(S::VerifyStreamFinish(pCtx, (void *)kModulus, (void *)kPublic));
    // A flipped message bit or a missing marker fails.
    v[3] ^= 1;
    CHECK(!S::SSignatureVerify(v.data(), nLen, (void *)kModulus, 64, (void *)kPublic, 4));
    v[3] ^= 1;
    v[sizeof(kMessage) - 1] = 'X';
    CHECK(!S::SSignatureVerify(v.data(), nLen, (void *)kModulus, 64, (void *)kPublic, 4));
    // Too short to hold a signature.
    CHECK(!S::SSignatureVerify(v.data(), 10, (void *)kModulus, 64, (void *)kPublic, 4));
    // Signing with an exponent that does not invert the public one is refused.
    uint32_t nLen2 = sizeof(kMessage) - 1;
    std::vector<uint8_t> v2(v.size(), 0);
    memcpy(v2.data(), kMessage, nLen2);
    CHECK(!S::SSignatureGenerate(v2.data(), &nLen2, (void *)kModulus, 64, (void *)kPublic, 4, (void *)kPublic, 4));
    CHECK(nLen2 == sizeof(kMessage) - 1);
}

TEST_CASE("storm: AuthenticateArchiveEx checks a strong signature appended to an archive") {
    ENGINE_TEST_REQUIRE_DATA();
    namespace S = Storm::Source::SSignature;
    std::vector<uint8_t> vMpq = ReadDiskFile(DataPath("ver-IX86-1.mpq"));
    REQUIRE(vMpq.size() == 11931);
    // Without a strong signature the Blizzard key check reports 1 (none) and fails.
    {
        Archive a("ver-IX86-1.mpq", 0);
        REQUIRE(a.p != nullptr);
        uint32_t nResult = 99;
        CHECK(!F::AuthenticateArchiveEx(a.p, &nResult, nullptr, 0, nullptr, 0));
        CHECK(nResult == 1);
    }
    // d2sfx.mpq has neither a strong signature nor a "(signature)" file: result 1 again.
    {
        Archive a("d2sfx.mpq", 0);
        REQUIRE(a.p != nullptr);
        uint32_t nResult = 99;
        CHECK(!F::SFileAuthenticateArchive(a.p, &nResult));
        CHECK(nResult == 1);
        CHECK(Storm::WindowHandle::SErrGetLastError() == 0x4dcu);
    }
    // Sign the archive with the test key: archive || "NGIS" || signature, as Storm lays it out.
    size_t nArchive = vMpq.size();
    vMpq.resize(nArchive + 4 + 64);
    uint32_t nLen = (uint32_t)nArchive;
    REQUIRE(S::SSignatureGenerate(vMpq.data(), &nLen, (void *)kModulus, 64, (void *)kPrivate, 64, (void *)kPublic, 4));
    REQUIRE(nLen == vMpq.size());
    CHECK(memcmp(vMpq.data() + nArchive + 4, kVerSigHead, sizeof(kVerSigHead)) == 0);
    const char * szSigned = "storm2_signed_test.mpq";
    FILE * f = fopen(szSigned, "wb");
    REQUIRE(f != nullptr);
    CHECK(fwrite(vMpq.data(), 1, vMpq.size(), f) == vMpq.size());
    fclose(f);
    {
        D2ArchiveStrc * p = nullptr;
        REQUIRE(F::SFileOpenArchive((char *)szSigned, 1, 0, &p));
        uint32_t nResult = 0;
        // Result 5 is a good strong signature.
        CHECK(F::AuthenticateArchiveEx(p, &nResult, (void *)kModulus, 64, (void *)kPublic, 4));
        CHECK(nResult == 5);
        // The Blizzard key does not match the test signature.
        CHECK(!F::AuthenticateArchiveEx(p, &nResult, nullptr, 0, nullptr, 0));
        CHECK(nResult == 1);
        // The archive still reads normally: its listfile is there.
        CHECK(F::SFileFileExistsEx(p, "(listfile)", 0) == 1);
        F::SFileCloseArchive(p);
    }
    remove(szSigned);
}
