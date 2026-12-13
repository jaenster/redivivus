// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's MPQ reader (SFILE.CPP) on archives the case writes itself: a version-0 MPQ with 512-byte
// sectors (shift 0), built after the public format description (the crypt table from seed
// 0x00100001, the three name hashes and the key hash, encrypted hash and block tables, per-sector
// file encryption with the base-name key and the fix-key variant (key + position) ^ size). The
// shipped archives have none of these shapes: a file whose last sector is not a multiple of four
// bytes, a stored file that runs past the end of the archive, a compressed file whose sector table
// goes backwards, a header 0x200 bytes into the file, and an MPQ stored as a file of another MPQ.
// The expected bytes are what the writer put in. Pure: no tables, no game data.
#include "Source/Storm/Source/SFile.h"
#include "Source/Storm/WindowHandle.h"
#include "Source/Storm/3rdparty/zlib/crc32.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

namespace storm3_synth {

namespace F = Storm::Source::SFile;

// The MPQ crypt table: five 256-entry rows from the 0x00100001 generator.
struct CryptTable {
    uint32_t a[0x500];
    CryptTable() {
        uint32_t nSeed = 0x00100001;
        for (uint32_t i = 0; i < 0x100; i++) {
            for (uint32_t j = 0, k = i; j < 5; j++, k += 0x100) {
                nSeed = (nSeed * 125 + 3) % 0x2AAAAB;
                const uint32_t nHigh = (nSeed & 0xFFFF) << 16;
                nSeed = (nSeed * 125 + 3) % 0x2AAAAB;
                a[k] = nHigh | (nSeed & 0xFFFF);
            }
        }
    }
};

const CryptTable & Table() {
    static CryptTable t;
    return t;
}

// Name hash of the given kind (0 table index, 1 and 2 the check values, 3 the key), upper-cased.
uint32_t NameHash(const char * sz, uint32_t nKind) {
    uint32_t nHash = 0x7FED7FED;
    uint32_t nSeed = 0xEEEEEEEE;
    for (; *sz; sz++) {
        uint32_t c = (uint8_t)*sz;
        if (c >= 'a' && c <= 'z') {
            c -= 0x20;
        }
        nHash = Table().a[nKind * 0x100 + c] ^ (nHash + nSeed);
        nSeed = c + nHash + nSeed + (nSeed << 5) + 3;
    }
    return nHash;
}

// Encrypts nBytes / 4 dwords in place; the remainder stays plain.
void Encrypt(uint8_t * p, uint32_t nBytes, uint32_t nKey) {
    uint32_t nSeed = 0xEEEEEEEE;
    for (uint32_t i = 0; i + 4 <= nBytes; i += 4) {
        uint32_t nPlain;
        memcpy(&nPlain, p + i, 4);
        nSeed += Table().a[0x400 + (nKey & 0xFF)];
        const uint32_t nCipher = nPlain ^ (nKey + nSeed);
        nKey = ((~nKey << 0x15) + 0x11111111) | (nKey >> 0x0B);
        nSeed = nPlain + nSeed + (nSeed << 5) + 3;
        memcpy(p + i, &nCipher, 4);
    }
}

void Put32(std::vector<uint8_t> & v, size_t nAt, uint32_t n) {
    memcpy(&v[nAt], &n, 4);
}

std::vector<uint8_t> Pattern(uint32_t nSize, uint32_t nSalt) {
    std::vector<uint8_t> v(nSize);
    for (uint32_t i = 0; i < nSize; i++) {
        v[i] = (uint8_t)(i * 31 + nSalt + (i >> 7));
    }
    return v;
}

const uint32_t kSector = 0x200;
const uint32_t kExists = 0x80000000;
const uint32_t kEncrypted = 0x00010000;
const uint32_t kFixKey = 0x00020000;
const uint32_t kImplode = 0x00000100;

struct Entry {
    std::string sName;
    std::vector<uint8_t> vData;      // the file's bytes (what a reader must return)
    uint32_t nFlags;
    std::vector<uint8_t> vStored;    // set: written as is in place of vData
    uint32_t nClaimedSize;           // set: the block table's file size
    uint32_t nPresent;               // set (last entry only): how many stored bytes the archive keeps
};

Entry Make(const char * szName, const std::vector<uint8_t> & v, uint32_t nFlags) {
    Entry e;
    e.sName = szName;
    e.vData = v;
    e.nFlags = nFlags;
    e.nClaimedSize = 0;
    e.nPresent = 0;
    return e;
}

// A version-0 archive: a 32-byte header, the files, the hash table (16 slots), the block table,
// and then the one entry with nPresent set, cut short. File positions are relative to the header.
std::vector<uint8_t> BuildMpq(const std::vector<Entry> & vEntries) {
    const uint32_t nHashSize = 16;
    const uint32_t nBlocks = (uint32_t)vEntries.size();
    std::vector<uint8_t> img(32, 0);
    std::vector<uint32_t> aBlock(nBlocks * 4, 0);
    std::vector<uint32_t> aHash(nHashSize * 4, 0xFFFFFFFF);
    size_t nTail = (size_t)-1;
    for (uint32_t i = 0; i < nBlocks; i++) {
        const Entry & e = vEntries[i];
        if (e.nPresent) {
            nTail = i;
            continue;
        }
        const uint32_t nPos = (uint32_t)img.size();
        std::vector<uint8_t> vStored = e.vStored.empty() ? e.vData : e.vStored;
        const uint32_t nSize = e.nClaimedSize ? e.nClaimedSize : (uint32_t)e.vData.size();
        if (e.nFlags & kEncrypted) {
            const size_t nSlash = e.sName.rfind('\\');
            const std::string sBase = nSlash == std::string::npos ? e.sName : e.sName.substr(nSlash + 1);
            uint32_t nKey = NameHash(sBase.c_str(), 3);
            if (e.nFlags & kFixKey) {
                nKey = (nKey + nPos) ^ nSize;
            }
            for (uint32_t s = 0; s * kSector < vStored.size(); s++) {
                const uint32_t nLen = (uint32_t)std::min<size_t>(kSector, vStored.size() - s * kSector);
                Encrypt(&vStored[s * kSector], nLen, nKey + s);
            }
        }
        img.insert(img.end(), vStored.begin(), vStored.end());
        aBlock[i * 4 + 0] = nPos;
        aBlock[i * 4 + 1] = (uint32_t)vStored.size();
        aBlock[i * 4 + 2] = nSize;
        aBlock[i * 4 + 3] = e.nFlags;
    }
    const uint32_t nHashPos = (uint32_t)img.size();
    const uint32_t nBlockPos = nHashPos + nHashSize * 16;
    const uint32_t nTailPos = nBlockPos + nBlocks * 16;
    if (nTail != (size_t)-1) {
        const Entry & e = vEntries[nTail];
        aBlock[nTail * 4 + 0] = nTailPos;
        aBlock[nTail * 4 + 1] = (uint32_t)e.vData.size();
        aBlock[nTail * 4 + 2] = (uint32_t)e.vData.size();
        aBlock[nTail * 4 + 3] = e.nFlags;
    }
    for (uint32_t i = 0; i < nBlocks; i++) {
        const char * sz = vEntries[i].sName.c_str();
        uint32_t nSlot = NameHash(sz, 0) & (nHashSize - 1);
        while (aHash[nSlot * 4 + 3] != 0xFFFFFFFF) {
            nSlot = (nSlot + 1) & (nHashSize - 1);
        }
        aHash[nSlot * 4 + 0] = NameHash(sz, 1);
        aHash[nSlot * 4 + 1] = NameHash(sz, 2);
        aHash[nSlot * 4 + 2] = 0;  // locale 0 (neutral), platform 0
        aHash[nSlot * 4 + 3] = i;
    }
    std::vector<uint8_t> vHash(nHashSize * 16), vBlock(nBlocks * 16);
    memcpy(vHash.data(), aHash.data(), vHash.size());
    memcpy(vBlock.data(), aBlock.data(), vBlock.size());
    Encrypt(vHash.data(), (uint32_t)vHash.size(), NameHash("(hash table)", 3));
    Encrypt(vBlock.data(), (uint32_t)vBlock.size(), NameHash("(block table)", 3));
    img.insert(img.end(), vHash.begin(), vHash.end());
    img.insert(img.end(), vBlock.begin(), vBlock.end());
    if (nTail != (size_t)-1) {
        const Entry & e = vEntries[nTail];
        img.insert(img.end(), e.vData.begin(), e.vData.begin() + e.nPresent);
    }
    Put32(img, 0, 0x1A51504D);  // "MPQ\x1a"
    Put32(img, 4, 32);
    Put32(img, 8, (uint32_t)img.size());
    Put32(img, 12, 0);  // format version 0, sector shift 0 (512 bytes)
    Put32(img, 16, nHashPos);
    Put32(img, 20, nBlockPos);
    Put32(img, 24, nHashSize);
    Put32(img, 28, nBlocks);
    return img;
}

bool WriteFile(const std::string & sPath, const std::vector<uint8_t> & v) {
    FILE * f = fopen(sPath.c_str(), "wb");
    if (!f) {
        return false;
    }
    const bool bOk = fwrite(v.data(), 1, v.size(), f) == v.size();
    fclose(f);
    return bOk;
}

D2MPQFileStrc * Open(D2ArchiveStrc * pArchive, const char * szName) {
    void * h = nullptr;
    if (!F::SFileOpenFileEx(pArchive, (char *)szName, 0, &h)) {
        return nullptr;
    }
    return (D2MPQFileStrc *)h;
}

// Reads nWant bytes from the start; returns what SFileReadFile reported.
std::vector<uint8_t> Read(D2MPQFileStrc * h, uint32_t nWant, int * pnResult) {
    std::vector<uint8_t> v(nWant + 16, 0xEE);
    uint32_t nRead = 0xDEAD;
    *pnResult = F::SFileReadFile(h, v.data(), nWant, &nRead, nullptr);
    v.resize(nRead <= nWant ? nRead : 0);
    return v;
}

// The files of the outer archive, kept for the expectations.
struct Outer {
    std::vector<uint8_t> vPlain = Pattern(700, 1);
    std::vector<uint8_t> vEnc = Pattern(1030, 2);
    std::vector<uint8_t> vFix = Pattern(601, 3);
    std::vector<uint8_t> vInnerFile = Pattern(100, 4);
    std::vector<uint8_t> vTrunc = Pattern(3000, 5);
    std::vector<uint8_t> vInner;
    std::vector<uint8_t> vImage;

    Outer() {
        // The inner archive: 0x200 bytes of filler (no header at 0, so the scan steps once) and an
        // MPQ holding a.txt.
        std::vector<Entry> vIn;
        vIn.push_back(Make("a.txt", vInnerFile, kExists));
        std::vector<uint8_t> vInnerMpq = BuildMpq(vIn);
        vInner.assign(0x200, 0xA5);
        vInner.insert(vInner.end(), vInnerMpq.begin(), vInnerMpq.end());

        std::vector<Entry> v;
        v.push_back(Make("plain.txt", vPlain, kExists));
        v.push_back(Make("dir\\enc.bin", vEnc, kExists | kEncrypted));
        v.push_back(Make("fix.bin", vFix, kExists | kEncrypted | kFixKey));
        v.push_back(Make("inner.mpq", vInner, kExists));
        // Imploded, 1000 bytes in two sectors, with a sector table (12, 8, 20) that goes backwards.
        Entry eBad = Make("badsect.bin", std::vector<uint8_t>(1000, 0), kExists | kImplode);
        eBad.vStored.assign(20, 0);
        Put32(eBad.vStored, 0, 12);
        Put32(eBad.vStored, 4, 8);
        Put32(eBad.vStored, 8, 20);
        eBad.nClaimedSize = 1000;
        v.push_back(eBad);
        // Stored, 3000 bytes claimed, the archive ends after 100.
        Entry eTrunc = Make("trunc.bin", vTrunc, kExists);
        eTrunc.nPresent = 100;
        v.push_back(eTrunc);
        vImage = BuildMpq(v);
    }
};

const char kOuterPath[] = "storm3_synth.mpq";

struct OuterArchive {
    Outer o;
    D2ArchiveStrc * p = nullptr;
    bool bWritten = false;
    OuterArchive() {
        bWritten = WriteFile(kOuterPath, o.vImage);
        if (bWritten) {
            F::SFileOpenArchive((char *)kOuterPath, 1, 0, &p);
        }
    }
    ~OuterArchive() {
        if (p) {
            F::SFileCloseArchive(p);
        }
        remove(kOuterPath);
    }
};

}  // namespace storm3_synth

using namespace storm3_synth;

TEST_CASE("storm: the synthetic MPQ writer agrees with Storm's hash on the shipped names") {
    // Two published values of the MPQ name hash: the hash- and block-table keys.
    CHECK(NameHash("(hash table)", 3) == 0xC3AF3770u);
    CHECK(NameHash("(block table)", 3) == 0xEC83B3A3u);
}

TEST_CASE("storm: SFile reads stored and encrypted files with a short last sector") {
    OuterArchive a;
    REQUIRE(a.bWritten);
    REQUIRE(a.p != nullptr);
    int nResult = 0;
    {
        D2MPQFileStrc * h = Open(a.p, "plain.txt");
        REQUIRE(h != nullptr);
        CHECK(F::SFileGetFileSize(h, nullptr) == 700u);
        CHECK(Read(h, 700, &nResult) == a.o.vPlain);
        CHECK(nResult == 1);
        F::SFileCloseFile(h);
    }
    {
        // 1030 bytes: two whole sectors and a last one of six, of which four are encrypted.
        D2MPQFileStrc * h = Open(a.p, "dir\\enc.bin");
        REQUIRE(h != nullptr);
        CHECK(Read(h, 1030, &nResult) == a.o.vEnc);
        CHECK(nResult == 1);
        // Read again from 1027: the tail sector alone, through the sector buffer.
        CHECK(F::SFileSetFilePointer(h, 1027, nullptr, 0) == 1027u);
        uint8_t aTail[3];
        uint32_t nRead = 0;
        CHECK(F::SFileReadFile(h, aTail, 3, &nRead, nullptr));
        CHECK(nRead == 3u);
        CHECK(memcmp(aTail, &a.o.vEnc[1027], 3) == 0);
        // The record keeps the name it was opened with.
        char szName[64];
        CHECK(F::CopyFileRecordNameOrAlias(h, szName, sizeof(szName)) == 1);
        CHECK(strcmp(szName, "dir\\enc.bin") == 0);
        // A buffer of 4 holds three characters and the terminator.
        CHECK(F::CopyFileRecordNameOrAlias(h, szName, 4) == 1);
        CHECK(strcmp(szName, "dir") == 0);
        F::SFileCloseFile(h);
    }
    {
        D2MPQFileStrc * h = Open(a.p, "fix.bin");
        REQUIRE(h != nullptr);
        CHECK(Read(h, 601, &nResult) == a.o.vFix);
        CHECK(nResult == 1);
        F::SFileCloseFile(h);
    }
}

TEST_CASE("storm: SFile stops at the end of the archive and at a sector table that goes backwards") {
    OuterArchive a;
    REQUIRE(a.bWritten);
    REQUIRE(a.p != nullptr);
    int nResult = -1;
    {
        // The middle run asks for 2560 bytes and the file holds 100 of them: the read returns
        // those, reports 100, fails with ERROR_HANDLE_EOF (0x26).
        D2MPQFileStrc * h = Open(a.p, "trunc.bin");
        REQUIRE(h != nullptr);
        CHECK(F::SFileGetFileSize(h, nullptr) == 3000u);
        std::vector<uint8_t> v = Read(h, 3000, &nResult);
        CHECK(nResult == 0);
        CHECK(Storm::WindowHandle::SErrGetLastError() == 0x26u);
        REQUIRE(v.size() == 100u);
        CHECK(memcmp(v.data(), a.o.vTrunc.data(), 100) == 0);
        F::SFileCloseFile(h);
    }
    {
        // InternalReadAligned refuses the table (12 > 8) and reads nothing.
        D2MPQFileStrc * h = Open(a.p, "badsect.bin");
        REQUIRE(h != nullptr);
        CHECK(F::SFileGetFileSize(h, nullptr) == 1000u);
        std::vector<uint8_t> v = Read(h, 1000, &nResult);
        CHECK(nResult == 0);
        CHECK(v.empty());
        F::SFileCloseFile(h);
    }
}

TEST_CASE("storm: SFileOpenFileAsArchive opens an MPQ stored inside another") {
    OuterArchive a;
    REQUIRE(a.bWritten);
    REQUIRE(a.p != nullptr);
    D2ArchiveStrc * pInner = nullptr;
    // The stored inner.mpq: its header is found 0x200 bytes in, and its block positions are moved
    // by the inner archive's offset in the outer file.
    REQUIRE(F::SFileOpenFileAsArchive(a.p, (char *)"inner.mpq", 1, 0, &pInner) == 1);
    REQUIRE(pInner != nullptr);
    {
        D2MPQFileStrc * h = Open(pInner, "a.txt");
        REQUIRE(h != nullptr);
        int nResult = 0;
        CHECK(Read(h, 100, &nResult) == a.o.vInnerFile);
        CHECK(nResult == 1);
        F::SFileCloseFile(h);
    }
    // The inner archive does not see the outer one's files.
    CHECK(Open(pInner, "plain.txt") == nullptr);
    F::SFileCloseArchive(pInner);
    // A compressed or encrypted entry is no archive: ERROR_INVALID_ACCESS-like 0x3ee.
    D2ArchiveStrc * pBad = nullptr;
    CHECK(F::SFileOpenFileAsArchive(a.p, (char *)"dir\\enc.bin", 1, 0, &pBad) == 0);
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x3eeu);
    // A name the archive lacks fails in SFileOpenFileEx.
    CHECK(F::SFileOpenFileAsArchive(a.p, (char *)"none.mpq", 1, 0, &pBad) == 0);
}

TEST_CASE("storm: SFileOpenArchive scans for the header in 0x200 steps and fails without one") {
    // The inner archive on its own: the header at 0x200.
    Outer o;
    const char szShifted[] = "storm3_shifted.mpq";
    REQUIRE(WriteFile(szShifted, o.vInner));
    D2ArchiveStrc * p = nullptr;
    CHECK(F::SFileOpenArchive((char *)szShifted, 1, 0, &p) == 1);
    if (p) {
        D2MPQFileStrc * h = Open(p, "a.txt");
        REQUIRE(h != nullptr);
        int nResult = 0;
        CHECK(Read(h, 100, &nResult) == o.vInnerFile);
        F::SFileCloseFile(h);
        F::SFileCloseArchive(p);
    }
    remove(szShifted);
    // 5000 bytes with no header anywhere: the scan runs off the end, 0x8510006c.
    const char szJunk[] = "storm3_junk.mpq";
    REQUIRE(WriteFile(szJunk, std::vector<uint8_t>(5000, 0x5A)));
    p = nullptr;
    CHECK(F::SFileOpenArchive((char *)szJunk, 1, 0, &p) == 0);
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x8510006cu);
    CHECK(p == nullptr);
    remove(szJunk);
}

// zlib's get_crc_table hands out the reflected IEEE table (polynomial 0xEDB88320). The rest of
// crc32.cpp past what the other cases reach is crc32_big, which only a big-endian build calls.
TEST_CASE("storm: zlib's get_crc_table is the reflected 0xEDB88320 table") {
    const uint32_t * p = Storm::_3rdparty::zlib::crc32::get_crc_table();
    REQUIRE(p != nullptr);
    CHECK(p[0] == 0u);
    CHECK(p[1] == 0x77073096u);
    CHECK(p[128] == 0xEDB88320u);
    CHECK(p[255] == 0x2D02EF8Du);
}
