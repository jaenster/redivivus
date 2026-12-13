// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's MPQ reader (SFILE.CPP) on archives the cases write themselves (cmp4_mpq.h): the search
// over every open archive in priority order and the per-archive hold (SetArchivePriority), the
// locale and platform selectors of the hash table and its neutral fallback, deleted hash entries,
// zlib-compressed sectors (plain, encrypted, fix-key, a full last sector, sectors kept raw because
// packing did not pay, an archive that ends inside the file), the raw-handle open (flag 4), the
// load-notify callback, archive open flags, and an archive closed under an open file. The
// expected bytes are what the writer put in.
#include "Source/Storm/Source/SFile.h"
#include "Source/Storm/Source/SFile.data.h"
#include "Source/Storm/Source/SMem.h"
#include "Source/Storm/D2ArchiveStrc.h"
#include "Source/Storm/D2MPQFileStrc.h"
#include "Source/Storm/WindowHandle.h"
#include "Redivivus/Server/test/engine/cmp4/cmp4_mpq.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

namespace cmp4_chain {

namespace F = Storm::Source::SFile;
using namespace cmp4_mpq;

uint32_t LastError() {
    return Storm::WindowHandle::SErrGetLastError();
}

struct Archive {
    std::string sPath;
    D2ArchiveStrc * p = nullptr;
    Archive(const char * szPath, const std::vector<uint8_t> & vImage, uint32_t nPriority, uint32_t nFlags = 0) : sPath(szPath) {
        if (WriteFile(sPath, vImage)) {
            F::SFileOpenArchive((char *)sPath.c_str(), nPriority, nFlags, &p);
        }
    }
    ~Archive() {
        Close();
        remove(sPath.c_str());
    }
    void Close() {
        if (p) {
            F::SFileCloseArchive(p);
            p = nullptr;
        }
    }
};

D2MPQFileStrc * Open(D2ArchiveStrc * pArchive, const char * szName, uint32_t nFlags = 0) {
    void * h = nullptr;
    if (!F::SFileOpenFileEx(pArchive, (char *)szName, nFlags, &h)) {
        return nullptr;
    }
    return (D2MPQFileStrc *)h;
}

// The whole file through SFileReadFile, empty when the open fails.
std::vector<uint8_t> ReadAll(D2ArchiveStrc * pArchive, const char * szName) {
    std::vector<uint8_t> v;
    D2MPQFileStrc * h = Open(pArchive, szName);
    if (!h) {
        return v;
    }
    v.resize(F::SFileGetFileSize(h, nullptr));
    uint32_t nRead = 0;
    if (!v.empty() && (!F::SFileReadFile(h, v.data(), (uint32_t)v.size(), &nRead, nullptr) || nRead != v.size())) {
        v.clear();
    }
    F::SFileCloseFile(h);
    return v;
}

std::vector<uint8_t> Text(const char * sz) {
    return std::vector<uint8_t>(sz, sz + strlen(sz));
}

int gnNotify = 0;
void * gpNotifyParam = nullptr;
std::string gsNotifyName;

void __stdcall OnLoad(char * szName, void * pParam) {
    gnNotify++;
    gpNotifyParam = pParam;
    gsNotifyName = szName;
}

}  // namespace cmp4_chain

using namespace cmp4_chain;

TEST_CASE("storm: SFile searches the open archives by priority and skips held ones") {
    std::vector<Entry> vLow, vHigh;
    vLow.push_back(Make("cmp4\\shared.txt", Text("from the low archive")));
    vLow.push_back(Make("cmp4\\lowonly.txt", Text("only low")));
    vHigh.push_back(Make("cmp4\\shared.txt", Text("from the high archive"), kExists | kEncrypted));
    Archive aLow("cmp4_low.mpq", BuildMpq(vLow), 0x7100);
    Archive aHigh("cmp4_high.mpq", BuildMpq(vHigh), 0x7200);
    REQUIRE(aLow.p != nullptr);
    REQUIRE(aHigh.p != nullptr);

    // Archives are kept in descending priority; the first that has the name serves it.
    CHECK(ReadAll(nullptr, "cmp4\\shared.txt") == Text("from the high archive"));
    CHECK(ReadAll(nullptr, "cmp4\\lowonly.txt") == Text("only low"));
    CHECK(ReadAll(aLow.p, "cmp4\\shared.txt") == Text("from the low archive"));
    CHECK(F::SFileFileExistsEx(nullptr, (char *)"cmp4\\lowonly.txt", 0) == 1);
    CHECK(F::SFileFileExistsEx(aHigh.p, (char *)"cmp4\\lowonly.txt", 0) == 0);
    CHECK(LastError() == 2u);

    // SetArchivePriority(p, 0) raises the hold count: a held archive is passed over until it is
    // released with SetArchivePriority(p, 1).
    CHECK(F::SetArchivePriority(aHigh.p, 0));
    CHECK(aHigh.p->nPriority == 1);
    CHECK(ReadAll(nullptr, "cmp4\\shared.txt") == Text("from the low archive"));
    CHECK(F::SetArchivePriority(aHigh.p, 1));
    CHECK(aHigh.p->nPriority == 0);
    CHECK(ReadAll(nullptr, "cmp4\\shared.txt") == Text("from the high archive"));

    // SFileGetArchiveInfo reports the open priority; neither archive is a CD-ROM.
    int nType = -1;
    uint32_t bCd = 7;
    CHECK(F::SFileGetArchiveInfo(aHigh.p, &nType, &bCd));
    CHECK(nType == 0x7200);
    CHECK(bCd == 0u);

    // Closing the high archive uncovers the low one's copy.
    aHigh.Close();
    CHECK(ReadAll(nullptr, "cmp4\\shared.txt") == Text("from the low archive"));
}

TEST_CASE("storm: SFile picks a hash entry by locale and platform, neutral as the fallback") {
    const uint16_t nSavedLocale = gnSFileSearchLocale;
    std::vector<Entry> v;
    Entry eNeutral = Make("cmp4\\loc.txt", Text("neutral"));
    Entry eGerman = Make("cmp4\\loc.txt", Text("deutsch"));
    eGerman.nLocale = 0x407;
    Entry ePlat = Make("cmp4\\loc.txt", Text("platform 2"));
    ePlat.nPlatform = 2;
    Entry eGermanOnly = Make("cmp4\\de.txt", Text("nur deutsch"));
    eGermanOnly.nLocale = 0x407;
    // A deleted entry with the name's hashes comes first in the probe chain and is skipped.
    Entry eGone = Make("cmp4\\gone.txt", Text("deleted"));
    eGone.bDeleted = true;
    Entry eLive = Make("cmp4\\gone.txt", Text("live"));
    v.push_back(eNeutral);
    v.push_back(eGerman);
    v.push_back(ePlat);
    v.push_back(eGermanOnly);
    v.push_back(eGone);
    v.push_back(eLive);
    Archive a("cmp4_locale.mpq", BuildMpq(v, 32), 0x7300);
    REQUIRE(a.p != nullptr);

    F::SFileSetLocale(0);
    F::SFileSetPlatform(0);
    CHECK(ReadAll(a.p, "cmp4\\loc.txt") == Text("neutral"));
    CHECK(ReadAll(a.p, "cmp4\\de.txt").empty());
    CHECK(ReadAll(a.p, "cmp4\\gone.txt") == Text("live"));

    // An exact locale match wins; another locale falls back to the neutral entry.
    F::SFileSetLocale(0x407);
    CHECK(gnSFileSearchLocale == 0x407);
    CHECK(ReadAll(a.p, "cmp4\\loc.txt") == Text("deutsch"));
    CHECK(ReadAll(a.p, "cmp4\\de.txt") == Text("nur deutsch"));
    F::SFileSetLocale(0x40c);
    CHECK(ReadAll(a.p, "cmp4\\loc.txt") == Text("neutral"));

    // The platform selector works the same way.
    F::SFileSetLocale(0);
    F::SFileSetPlatform(2);
    CHECK(ReadAll(a.p, "cmp4\\loc.txt") == Text("platform 2"));
    F::SFileSetPlatform(3);
    CHECK(ReadAll(a.p, "cmp4\\loc.txt") == Text("neutral"));

    F::SFileSetPlatform(0);
    F::SFileSetLocale(nSavedLocale);
}

TEST_CASE("storm: SFile inflates zlib sectors, plain, encrypted and fix-key") {
    // 0x200-byte sectors (shift 0) and 0x1000-byte sectors (shift 3).
    for (uint16_t nShift = 0; nShift <= 3; nShift += 3) {
        CAPTURE(nShift);
        const uint32_t nSector = 0x200u << nShift;
        std::vector<uint8_t> vRuns = Runs(nSector * 5 + 77, 1);
        std::vector<uint8_t> vFull = Runs(nSector * 3, 2);       // the last sector is a full one
        std::vector<uint8_t> vEnc = Runs(nSector * 2 + 5, 3);
        std::vector<uint8_t> vFix = Runs(nSector * 4 + 300, 4);
        std::vector<uint8_t> vRaw = Pattern(nSector * 2 + 40, 5);  // does not pack: kept raw
        std::vector<uint8_t> vMixed = Runs(nSector, 6);             // one packed sector, one raw
        std::vector<uint8_t> vTail = Pattern(nSector, 7);
        vMixed.insert(vMixed.end(), vTail.begin(), vTail.end());
        std::vector<Entry> v;
        v.push_back(Make("z\\runs.bin", vRuns, kExists | kCompress));
        v.push_back(Make("z\\full.bin", vFull, kExists | kCompress));
        v.push_back(Make("z\\enc.bin", vEnc, kExists | kCompress | kEncrypted));
        v.push_back(Make("z\\fix.bin", vFix, kExists | kCompress | kEncrypted | kFixKey));
        v.push_back(Make("z\\raw.bin", vRaw, kExists | kCompress));
        v.push_back(Make("z\\mixed.bin", vMixed, kExists | kCompress));
        v.push_back(Make("z\\empty.bin", std::vector<uint8_t>(), kExists | kCompress));
        const std::vector<uint8_t> vImage = BuildMpq(v, 16, nShift);
        Archive a("cmp4_zlib.mpq", vImage, 0x7400);
        REQUIRE(a.p != nullptr);
        CHECK(a.p->nSectorSize == nSector);
        CHECK(ReadAll(a.p, "z\\runs.bin") == vRuns);
        CHECK(ReadAll(a.p, "z\\full.bin") == vFull);
        CHECK(ReadAll(a.p, "z\\enc.bin") == vEnc);
        CHECK(ReadAll(a.p, "z\\fix.bin") == vFix);
        CHECK(ReadAll(a.p, "z\\raw.bin") == vRaw);
        CHECK(ReadAll(a.p, "z\\mixed.bin") == vMixed);

        // The stored size is the sector table plus the packed sectors.
        D2MPQFileStrc * h = Open(a.p, "z\\runs.bin");
        REQUIRE(h != nullptr);
        const uint32_t nPacked = (uint32_t)StoreFile(v[0], nSector, 0).size();
        CHECK((uint32_t)F::SFileGetFileCompressedSize(h, nullptr) == nPacked);
        CHECK(nPacked < vRuns.size());
        CHECK(F::SFileGetFileSize(h, nullptr) == vRuns.size());
        // Reads that start inside a sector and cross into the next.
        const uint32_t nAt = nSector + nSector / 2;
        CHECK(F::SFileSetFilePointer(h, (int32_t)nAt, nullptr, 0) == nAt);
        std::vector<uint8_t> vPart(nSector + 10);
        uint32_t nRead = 0;
        CHECK(F::SFileReadFile(h, vPart.data(), (uint32_t)vPart.size(), &nRead, nullptr));
        CHECK(nRead == vPart.size());
        CHECK(std::equal(vPart.begin(), vPart.end(), vRuns.begin() + nAt));
        F::SFileCloseFile(h);

        // A zero-length file opens and reads nothing.
        h = Open(a.p, "z\\empty.bin");
        REQUIRE(h != nullptr);
        CHECK(F::SFileGetFileSize(h, nullptr) == 0u);
        F::SFileCloseFile(h);
    }
}

TEST_CASE("storm: SFile returns the whole sectors that precede an archive's cut-off end") {
    // 0x200-byte sectors; the archive keeps the sector table and the first two packed sectors of
    // a five-sector file. A read reports the bytes of the sectors that are fully there.
    std::vector<uint8_t> vData = Runs(0x200 * 5, 8);
    Entry e = Make("cut\\file.bin", vData, kExists | kCompress);
    const std::vector<uint8_t> vStored = StoreFile(e, 0x200, 0);
    uint32_t aTable[6];
    memcpy(aTable, vStored.data(), sizeof(aTable));
    e.nPresent = aTable[2];
    std::vector<Entry> v;
    v.push_back(Make("cut\\other.bin", Text("other")));
    v.push_back(e);
    Archive a("cmp4_cut.mpq", BuildMpq(v), 0x7500);
    REQUIRE(a.p != nullptr);
    D2MPQFileStrc * h = Open(a.p, "cut\\file.bin");
    REQUIRE(h != nullptr);
    std::vector<uint8_t> vBuf(vData.size(), 0xEE);
    uint32_t nRead = 0;
    CHECK(!F::SFileReadFile(h, vBuf.data(), (uint32_t)vBuf.size(), &nRead, nullptr));
    CHECK(LastError() == 0x26u);
    CHECK(nRead == 0x400u);
    CHECK(std::equal(vData.begin(), vData.begin() + 0x400, vBuf.begin()));
    F::SFileCloseFile(h);
}

TEST_CASE("storm: SFileOpenFileEx flag 4 hands back the archive's handle at the file") {
    std::vector<uint8_t> vPlain = Pattern(300, 11);
    std::vector<Entry> v;
    v.push_back(Make("raw\\first.bin", Pattern(1000, 10)));
    v.push_back(Make("raw\\plain.bin", vPlain));
    v.push_back(Make("raw\\packed.bin", Runs(2000, 12), kExists | kCompress));
    v.push_back(Make("raw\\enc.bin", vPlain, kExists | kEncrypted));
    Archive a("cmp4_raw.mpq", BuildMpq(v), 0x7600);
    REQUIRE(a.p != nullptr);

    void * hv = nullptr;
    REQUIRE(F::SFileOpenFileEx(a.p, (char *)"raw\\plain.bin", 4, &hv));
    HANDLE hFile = (HANDLE)hv;
    REQUIRE(hFile != INVALID_HANDLE_VALUE);
    // The handle is the archive file itself, positioned at the entry: header (32) + first.bin.
    CHECK(SetFilePointer(hFile, 0, nullptr, FILE_CURRENT) == 32u + 1000u);
    std::vector<uint8_t> vBuf(vPlain.size());
    DWORD nRead = 0;
    CHECK(ReadFile(hFile, vBuf.data(), (DWORD)vBuf.size(), &nRead, nullptr));
    CHECK(nRead == vPlain.size());
    CHECK(vBuf == vPlain);
    CloseHandle(hFile);

    // Packed or encrypted entries cannot be handed out raw: 0x3ee.
    hv = nullptr;
    CHECK(!F::SFileOpenFileEx(a.p, (char *)"raw\\packed.bin", 4, &hv));
    CHECK(LastError() == 0x3eeu);
    CHECK(!F::SFileOpenFileEx(a.p, (char *)"raw\\enc.bin", 4, &hv));
    CHECK(LastError() == 0x3eeu);
    CHECK(F::SFileFileExistsEx(a.p, (char *)"raw\\enc.bin", 4) == 0);
    CHECK(F::SFileFileExistsEx(a.p, (char *)"raw\\enc.bin", 0) == 1);
}

TEST_CASE("storm: SFile keys a file by the name after its last colon and backslash") {
    std::vector<uint8_t> vData = Pattern(700, 13);
    std::vector<Entry> v;
    v.push_back(Make("pre:sub\\keyed.bin", vData, kExists | kEncrypted));
    v.push_back(Make("pre:flat.bin", vData, kExists | kEncrypted | kFixKey));
    Archive a("cmp4_colon.mpq", BuildMpq(v), 0x7700);
    REQUIRE(a.p != nullptr);
    CHECK(ReadAll(a.p, "pre:sub\\keyed.bin") == vData);
    CHECK(ReadAll(a.p, "pre:flat.bin") == vData);
}

TEST_CASE("storm: SFileRegisterLoadNotifyProc reports every file that opens") {
    std::vector<Entry> v;
    v.push_back(Make("note\\a.txt", Text("a")));
    Archive a("cmp4_notify.mpq", BuildMpq(v), 0x7800);
    REQUIRE(a.p != nullptr);
    gnNotify = 0;
    int nParam = 0;
    F::SFileRegisterLoadNotifyProc(OnLoad, &nParam);
    D2MPQFileStrc * h = Open(a.p, "note\\a.txt");
    // A failed open is not reported.
    D2MPQFileStrc * hMissing = Open(a.p, "note\\b.txt");
    F::SFileRegisterLoadNotifyProc(nullptr, nullptr);
    REQUIRE(h != nullptr);
    CHECK(hMissing == nullptr);
    CHECK(gnNotify == 1);
    CHECK(gpNotifyParam == &nParam);
    CHECK(gsNotifyName == "note\\a.txt");
    F::SFileCloseFile(h);
    D2MPQFileStrc * hAfter = Open(a.p, "note\\a.txt");
    REQUIRE(hAfter != nullptr);
    CHECK(gnNotify == 1);
    F::SFileCloseFile(hAfter);
}

TEST_CASE("storm: SFileOpenArchive flags and an archive closed under an open file") {
    std::vector<uint8_t> vData = Runs(5000, 14);
    std::vector<Entry> v;
    v.push_back(Make("keep\\data.bin", vData, kExists | kCompress));
    const std::vector<uint8_t> vImage = BuildMpq(v);

    {
        // Flag 1 asks for a CD-ROM archive: a disk file is refused with 0xf.
        Archive a("cmp4_cd.mpq", vImage, 0x7900, 1);
        CHECK(a.p == nullptr);
        CHECK(LastError() == 0xfu);
    }
    {
        // Flag 2 reads through the CD thread (type 1), flag 4 keeps loose disk files out.
        Archive a("cmp4_async.mpq", vImage, 0x7900, 2 | 4);
        REQUIRE(a.p != nullptr);
        CHECK(a.p->nArchiveType == 1);
        CHECK(a.p->nFlags == 1);
        CHECK(ReadAll(a.p, "keep\\data.bin") == vData);
        CHECK(F::SFileFileExistsEx(a.p, (char *)"keep\\data.bin", 1) == 1);
    }
    {
        Archive a("cmp4_keep.mpq", vImage, 0x7900);
        REQUIRE(a.p != nullptr);
        D2MPQFileStrc * h = Open(a.p, "keep\\data.bin");
        REQUIRE(h != nullptr);
        // The open file holds the archive: closing the archive takes it out of the search, but the
        // file still reads.
        a.Close();
        CHECK(F::SFileFileExistsEx(nullptr, (char *)"keep\\data.bin", 0) == 0);
        std::vector<uint8_t> vBuf(vData.size());
        uint32_t nRead = 0;
        CHECK(F::SFileReadFile(h, vBuf.data(), (uint32_t)vBuf.size(), &nRead, nullptr));
        CHECK(vBuf == vData);
        F::SFileCloseFile(h);
    }
}

TEST_CASE("storm: SFileLoadFile loads from the open archives and SFileUnloadFile frees it") {
    std::vector<uint8_t> vData = Runs(3000, 15);
    std::vector<Entry> v;
    v.push_back(Make("load\\x.bin", vData, kExists | kCompress | kEncrypted));
    Archive a("cmp4_load.mpq", BuildMpq(v), 0x7A00);
    REQUIRE(a.p != nullptr);

    void * pBuf = nullptr;
    DWORD nSize = 0;
    REQUIRE(F::SFileLoadFile((char *)"load\\x.bin", &pBuf, &nSize, 8, nullptr));
    REQUIRE(pBuf != nullptr);
    CHECK(nSize == vData.size());
    CHECK(memcmp(pBuf, vData.data(), vData.size()) == 0);
    // The extra bytes asked for are zeroed.
    for (int i = 0; i < 8; i++) {
        CHECK(((uint8_t *)pBuf)[vData.size() + i] == 0);
    }
    CHECK(F::SFileUnloadFile(pBuf));
    CHECK(!F::SFileUnloadFile(nullptr));
    CHECK(LastError() == 0x57u);

    pBuf = nullptr;
    REQUIRE(F::SFileLoadFileEx(a.p, (char *)"load\\x.bin", &pBuf, &nSize, 0, 0, nullptr));
    CHECK(nSize == vData.size());
    CHECK(memcmp(pBuf, vData.data(), vData.size()) == 0);
    F::SFileUnloadFile(pBuf);
    pBuf = (void *)1;
    CHECK(!F::SFileLoadFile((char *)"load\\nothing.bin", &pBuf, &nSize, 0, nullptr));
    CHECK(pBuf == nullptr);

    // CloseArchiveByName only asks whether the name exists; the archive stays open.
    F::CloseArchiveByName((char *)"load\\x.bin");
    CHECK(F::SFileFileExistsEx(a.p, (char *)"load\\x.bin", 0) == 1);
}
