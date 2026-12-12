// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's SFile getters that read an archive or file record (SFILE.CPP): the name an archive was
// opened with, an open file's name, and the archive's priority and CD-ROM type. Each reads a field
// that sits behind the record's two list links, so a fixed 32-bit offset reads the wrong bytes on a
// 64-bit build.
#include "Source/Storm/Source/SFile.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

#include <string>

namespace storm_sfile_record {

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

// Priority 1 puts the archive below every game archive (1000 and up), so a global lookup still
// finds the game's files first.
struct Archive {
    D2ArchiveStrc * p = nullptr;
    explicit Archive(const std::string & sPath) {
        F::SFileOpenArchive((char *)sPath.c_str(), 1, 0, &p);
    }
    ~Archive() {
        if (p) {
            F::SFileCloseArchive(p);
        }
    }
};

}  // namespace storm_sfile_record

using namespace storm_sfile_record;

// SFileGetArchiveName (00416030) and SFileGetFileName (00416230) copy the record's name, the field
// after the two list links (+8 in 1.14d).
TEST_CASE("storm: SFileGetArchiveName and SFileGetFileName copy the record's name") {
    ENGINE_TEST_REQUIRE_DATA();
    // Patch_D2.mpq is byte for byte the same in the full and the trimmed (CI) data set.
    const std::string sPath = DataPath("Patch_D2.mpq");
    Archive a(sPath);
    REQUIRE(a.p != nullptr);
    char szName[MAX_PATH];
    CHECK(F::SFileGetArchiveName(a.p, szName, sizeof(szName)));
    CHECK(strcmp(szName, sPath.c_str()) == 0);
    void * h = nullptr;
    const char * szFile = "data\\global\\sfx\\Item\\gem.wav";
    REQUIRE(F::SFileOpenFileEx(a.p, (char *)szFile, 0, &h));
    CHECK(F::SFileGetFileName((D2MPQFileStrc *)h, szName, sizeof(szName)));
    CHECK(strcmp(szName, szFile) == 0);
    F::SFileCloseFile((D2MPQFileStrc *)h);
}

// SFileGetArchiveInfo (00415fa0) reports nArchivePriority (+0x118 in 1.14d) and whether
// nArchiveType (+0x110) is 3, the CD-ROM type.
TEST_CASE("storm: SFileGetArchiveInfo reports the open priority and the CD-ROM type") {
    ENGINE_TEST_REQUIRE_DATA();
    Archive a(DataPath("Patch_D2.mpq"));
    REQUIRE(a.p != nullptr);
    int nPriority = -1;
    uint32_t nIsCdRom = 9;
    CHECK(F::SFileGetArchiveInfo(a.p, &nPriority, &nIsCdRom));
    CHECK(nPriority == 1);
    CHECK(nIsCdRom == 0);
}
