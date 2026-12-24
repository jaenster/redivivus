// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2CMP tile projects (cases of redivivus_engine_test, engine_test.h): Dungeon's slot array over
// TileProjects (TileProjectAllocSlot/TileProjectFreeSlot), the project lookups (GetProjectId,
// TileProjectFindLibraryOfTile, TileProjectForEachTileEntry) and the tile record getters, checked
// against the DT1 file's own records (layout as cmp3's DT1 cases: tile records of 0x60 bytes from
// the offset at 0x110, the count at 0x10c; direction at 0, roof height 4, height 8, width 0xc,
// orientation 0x14).
//
// Projects stay loaded for the life of the process (TileProjects::Free runs only at shutdown, and
// the DRLG cases share the list), so the case never frees one; it only clears its own slots.
#include "Source/D2CMP/Dungeon/Dungeon.h"
#include "Source/D2CMP/Pallete.h"
#include "Source/D2CMP/Src/TileProjects.h"
#include "Source/D2Common/D2TileLibraryEntryStrc.h"
#include "Source/D2Hell/D2Hell.h"
#include "Source/Fog/Fog.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <set>
#include <vector>

namespace cmp4_projects {

namespace Dungeon = D2CMP::DUNGEON::Dungeon;
namespace TileProjects = D2CMP::SRC::TileProjects;

const char kFile[] = "data\\global\\tiles\\Act1\\BARRACKS\\floor.dt1";
const char kFile2[] = "data\\global\\tiles\\Act1\\BARRACKS\\basewall.dt1";

int32_t Int(const uint8_t * p) {
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}

bool Load(const char * szFile, std::vector<uint8_t> * pOut) {
    uint32_t nSize = 0;
    uint8_t * pFile = (uint8_t *)D2Hell::D2FileAllocAndLoadD2File(nullptr, (char *)szFile, &nSize, (char *)__FILE__, __LINE__);
    if (!pFile) {
        return false;
    }
    pOut->assign(pFile, pFile + nSize);
    Fog::Memory::FreeClientMemory(pFile, (char *)__FILE__, __LINE__, 0);
    return true;
}

struct Visits {
    std::set<D2TileLibraryEntryStrc *> tSeen;
    int nCalls = 0;
};

void __fastcall OnTile(D2TileLibraryEntryStrc * pTile, void * pContext) {
    Visits * pVisits = (Visits *)pContext;
    pVisits->tSeen.insert(pTile);
    pVisits->nCalls++;
}

}  // namespace cmp4_projects

using namespace cmp4_projects;

TEST_CASE("d2cmp: tile projects load once, are found by name and tile, and free their slots") {
    ENGINE_TEST_REQUIRE_DATA();
    std::vector<uint8_t> aFile;
    std::vector<uint8_t> aFile2;
    if (!Load(kFile, &aFile) || !Load(kFile2, &aFile2)) {
        MESSAGE("the Act 1 barracks DT1s are not in the data");
        return;
    }

    D2TileLibraryHashStrc * aSlots[0x20] = {};
    // The first free slot takes the project; the return is the library (its first field).
    D2TileLibraryHeaderStrc * pLib = (D2TileLibraryHeaderStrc *)Dungeon::TileProjectAllocSlot(aSlots, (char *)kFile);
    REQUIRE(pLib != nullptr);
    REQUIRE(aSlots[0] != nullptr);
    CHECK(TileProjects::GetProjectId((char *)kFile) == aSlots[0]);
    CHECK(TileProjects::GetProjectId((char *)"data\\global\\tiles\\nope.dt1") == nullptr);
    // Loading the same file again returns the loaded project into the next free slot.
    D2TileLibraryHeaderStrc * pAgain = (D2TileLibraryHeaderStrc *)Dungeon::TileProjectAllocSlot(aSlots, (char *)kFile);
    CHECK(pAgain == pLib);
    CHECK(aSlots[1] == aSlots[0]);
    D2TileLibraryHashStrc * pHash2 = nullptr;
    D2TileLibraryHeaderStrc * pLib2 = TileProjects::Alloc(&pHash2, (char *)kFile2);
    REQUIRE(pLib2 != nullptr);
    CHECK(pLib2 != pLib);
    aSlots[2] = pHash2;

    // The library holds the file's tile records.
    REQUIRE(pLib->nNumTiles == Int(&aFile[0x10c]));
    REQUIRE(pLib2->nNumTiles == Int(&aFile2[0x10c]));
    for (int32_t i = 0; i < pLib->nNumTiles; i++) {
        CAPTURE(i);
        const uint8_t * pRec = &aFile[Int(&aFile[0x110]) + i * 0x60];
        D2TileLibraryEntryStrc * pTile = &pLib->ptTileArray[i];
        CHECK(Dungeon::TileProjectGetTileOrientationIndex(pTile) == Int(pRec));
        CHECK(Dungeon::TileProjectGetRoofHeightIndex(pTile) == Int(pRec + 8));
        CHECK(Dungeon::TileProjectGetTileDataPtr(pTile) == Int(pRec + 0xc));
        CHECK(Dungeon::GetOrientation(pTile) == Int(pRec + 0x14));
        CHECK(D2CMP::Pallete::TileProjectFindLibraryOfTile(pTile) == pLib);
    }
    for (int32_t i = 0; i < pLib2->nNumTiles; i++) {
        CHECK(D2CMP::Pallete::TileProjectFindLibraryOfTile(&pLib2->ptTileArray[i]) == pLib2);
    }
    // An entry outside every library.
    D2TileLibraryEntryStrc tOutside = {};
    CHECK(D2CMP::Pallete::TileProjectFindLibraryOfTile(&tOutside) == nullptr);

    // ForEach calls back once per tile of every loaded project, so it sees both libraries.
    Visits tVisits;
    int32_t nCalls = D2CMP::Pallete::TileProjectForEachTileEntry(OnTile, &tVisits);
    CHECK(nCalls == tVisits.nCalls);
    CHECK(nCalls >= pLib->nNumTiles + pLib2->nNumTiles);
    for (int32_t i = 0; i < pLib->nNumTiles; i++) {
        CHECK(tVisits.tSeen.count(&pLib->ptTileArray[i]) == 1u);
    }
    for (int32_t i = 0; i < pLib2->nNumTiles; i++) {
        CHECK(tVisits.tSeen.count(&pLib2->ptTileArray[i]) == 1u);
    }
    CHECK(D2CMP::Pallete::TileProjectForEachTileEntry(nullptr, &tVisits) == 0);

    // FreeSlot clears the first slot that holds the library's project, one per call.
    Dungeon::TileProjectFreeSlot(aSlots, pLib);
    CHECK(aSlots[0] == nullptr);
    CHECK(aSlots[1] != nullptr);
    Dungeon::TileProjectFreeSlot(aSlots, pLib);
    CHECK(aSlots[1] == nullptr);
    CHECK(aSlots[2] == pHash2);
    // No slot holds it any more, a null library, an unknown library name: nothing changes.
    Dungeon::TileProjectFreeSlot(aSlots, pLib);
    Dungeon::TileProjectFreeSlot(aSlots, nullptr);
    D2TileLibraryHeaderStrc tUnknown = {};
    strcpy(tUnknown.szLibraryName, "data\\global\\tiles\\nope.dt1");
    Dungeon::TileProjectFreeSlot(aSlots, &tUnknown);
    CHECK(aSlots[2] == pHash2);
    Dungeon::TileProjectFreeSlot(aSlots, pLib2);
    for (int i = 0; i < 0x20; i++) {
        CHECK(aSlots[i] == nullptr);
    }
}
