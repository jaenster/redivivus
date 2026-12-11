// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's level tables (DataTbls/LvlTbls.cpp; cases of redivivus_engine_test): levels.txt
// rows (acts, waypoints, area levels per difficulty), the leveldefs half, lvltypes, lvlprest and
// lvlmaze lookups, checked against the vanilla 1.13c/1.14d levels.txt.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/DataTbls/LvlTbls.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace Lvl = D2Common::DATATBLS::LvlTbls;

namespace {

// levels.txt Id (row) values used here.
const int kRogueEncampment = 1;
const int kBloodMoor = 2;
const int kColdPlains = 3;
const int kStonyField = 4;
const int kDarkWood = 5;
const int kBlackMarsh = 6;
const int kDenOfEvil = 8;
const int kCatacombs4 = 37;
const int kLutGholein = 40;
const int kKurastDocks = 75;
const int kPandemonium = 103;
const int kChaosSanctuary = 108;
const int kHarrogath = 109;
const int kThrone = 131;
const int kWorldstoneChamber = 132;

}  // namespace

TEST_CASE("d2common: levels.txt rows carry their id, act and display name") {
    ENGINE_TEST_REQUIRE_DATA();
    struct Row {
        int nId;
        int nAct;   // levels.txt Act, 0-based
        const char * szName;   // levels.txt LevelName
    };
    const Row aRows[] = {
        { kRogueEncampment, 0, "Rogue Encampment" },
        { kBloodMoor, 0, "Blood Moor" },
        { kDenOfEvil, 0, "Den of Evil" },
        { kLutGholein, 1, "Lut Gholein" },
        { kHarrogath, 4, "Harrogath" },
    };
    for (size_t i = 0; i < sizeof(aRows) / sizeof(aRows[0]); ++i) {
        D2LevelsTxt * p = Lvl::LevelsGetLine(aRows[i].nId);
        REQUIRE(p != nullptr);
        CAPTURE(aRows[i].nId);
        CHECK(p->Id == aRows[i].nId);
        CHECK(p->Act == aRows[i].nAct);
        CHECK(strcmp(p->LevelName, aRows[i].szName) == 0);
    }
    // Row 0 is the "Null" level and is never served; nor is anything past the end.
    CHECK(Lvl::LevelsGetLine(0) == nullptr);
    CHECK(Lvl::LevelsGetLine(-1) == nullptr);
    CHECK(Lvl::LevelsGetLine(D2Common::ITEMS::Items::sgptDataTable->nTxtLevelsSize) == nullptr);
}

// levels.txt Waypoint: the index in the waypoint menu, 255 for none. Act 1 has 0..8, act 2
// 9..17, act 3 18..26, act 4 27..29 and act 5 30..38; each town is its act's first.
TEST_CASE("d2common: waypoint indices of the towns and the first act 1 areas") {
    ENGINE_TEST_REQUIRE_DATA();
    struct Row {
        int nId;
        int nWaypoint;
    };
    const Row aRows[] = {
        { kRogueEncampment, 0 }, { kColdPlains, 1 }, { kStonyField, 2 }, { kDarkWood, 3 },
        { kBlackMarsh, 4 }, { kLutGholein, 9 }, { kKurastDocks, 18 }, { kPandemonium, 27 },
        { kHarrogath, 30 }, { kBloodMoor, 255 }, { kDenOfEvil, 255 },
    };
    for (size_t i = 0; i < sizeof(aRows) / sizeof(aRows[0]); ++i) {
        CAPTURE(aRows[i].nId);
        CHECK(Lvl::LevelsGetLine(aRows[i].nId)->Waypoint == aRows[i].nWaypoint);
    }
}

// levels.txt MonLvlEx / MonLvlEx(N) / MonLvlEx(H): the expansion area levels.
TEST_CASE("d2common: expansion area levels per difficulty") {
    ENGINE_TEST_REQUIRE_DATA();
    struct Row {
        int nId;
        int aLevel[3];
    };
    const Row aRows[] = {
        { kBloodMoor, { 1, 36, 67 } },
        { kColdPlains, { 2, 36, 68 } },
        { kStonyField, { 4, 37, 68 } },
        { kDarkWood, { 5, 38, 68 } },
        { kBlackMarsh, { 6, 38, 69 } },
        { kDenOfEvil, { 1, 36, 79 } },
        { kThrone, { 43, 66, 85 } },
        { kWorldstoneChamber, { 43, 66, 85 } },
    };
    for (size_t i = 0; i < sizeof(aRows) / sizeof(aRows[0]); ++i) {
        CAPTURE(aRows[i].nId);
        for (int d = 0; d < 3; ++d) {
            CAPTURE(d);
            CHECK(Lvl::LevelsGetMonLvlForDifficulty(aRows[i].nId, d, TRUE) == aRows[i].aLevel[d]);
            CHECK(Lvl::LevelsGetLine(aRows[i].nId)->MonLvlEx[d] == aRows[i].aLevel[d]);
        }
    }
    // The classic column is a different one: it is read when bIsExpansion is 0.
    D2LevelsTxt * p = Lvl::LevelsGetLine(kChaosSanctuary);
    const int nClassic = p->MonLvl[1];   // packed: copied before CHECK takes a reference
    CHECK(Lvl::LevelsGetMonLvlForDifficulty(kChaosSanctuary, 1, FALSE) == nClassic);
    // A bad difficulty or level gives 1.
    CHECK(Lvl::LevelsGetMonLvlForDifficulty(kBloodMoor, 3, TRUE) == 1);
    CHECK(Lvl::LevelsGetMonLvlForDifficulty(0, 0, TRUE) == 1);
    CHECK(Lvl::LevelsGetMonLvlForDifficulty(10000, 0, TRUE) == 1);
}

// levels.txt Rain (rain falls in the act 1 wilderness, never in the desert or indoors),
// IsInside.
TEST_CASE("d2common: weather and indoor flags of a few areas") {
    ENGINE_TEST_REQUIRE_DATA();
    CHECK(Lvl::LevelCanHaveRain(kBloodMoor) != 0);
    CHECK(Lvl::LevelCanHaveRain(kLutGholein) == 0);
    CHECK(Lvl::LevelCanHaveRain(kDenOfEvil) == 0);
    CHECK(Lvl::LevelCanHaveRain(0) == 0);
    CHECK(Lvl::LevelCanHaveMud(0) == 0);
    CHECK(Lvl::GetNoPer(0) == 0);
    CHECK(Lvl::LevelCanHaveMud(kBloodMoor) == Lvl::LevelsGetLine(kBloodMoor)->Mud);
    CHECK(Lvl::GetNoPer(kBloodMoor) == Lvl::LevelsGetLine(kBloodMoor)->NoPer);
    CHECK(Lvl::LevelsGetLine(kDenOfEvil)->IsInside == 1);
    CHECK(Lvl::LevelsGetLine(kCatacombs4)->IsInside == 1);
    CHECK(Lvl::LevelsGetLine(kBloodMoor)->IsInside == 0);
}

// levels.txt DrlgType: 1 maze, 2 preset, 3 outdoors.
TEST_CASE("d2common: level definitions give the generator type and level type") {
    ENGINE_TEST_REQUIRE_DATA();
    CHECK(Lvl::LevelDefsGetLine(kBloodMoor)->DrlgType == 3);
    CHECK(Lvl::LevelDefsGetLine(kDenOfEvil)->DrlgType == 1);
    CHECK(Lvl::LevelDefsGetLine(kCatacombs4)->DrlgType == 2);
    CHECK(Lvl::LevelDefsGetLine(-1) == nullptr);

    // lvltypes.txt Act (1-based): an area's level type belongs to its own act.
    const int nBloodMoorType = Lvl::LevelDefsGetLine(kBloodMoor)->LevelType;
    CHECK(Lvl::LvlTypesCheckIfTypeIsAssignedToAct(nBloodMoorType, 1) == 1);
    CHECK(Lvl::LvlTypesCheckIfTypeIsAssignedToAct(nBloodMoorType, 2) == 0);
    const int nLutType = Lvl::LevelDefsGetLine(kLutGholein)->LevelType;
    CHECK(Lvl::LvlTypesCheckIfTypeIsAssignedToAct(nLutType, 2) == 1);
    CHECK(Lvl::LvlTypesGetLine(nLutType) != nullptr);

    // The maze generator's own row for the Den of Evil, the preset rows for Andariel's lair.
    D2LvlMazeTxt * pMaze = Lvl::LvlMazeFindLineByLevelId(kDenOfEvil);
    REQUIRE(pMaze != nullptr);
    CHECK(pMaze->Level == kDenOfEvil);
    D2LvlPrestTxt * pPrest = Lvl::LvlPrestFindLineByLevelId(kCatacombs4);
    REQUIRE(pPrest != nullptr);
    CHECK(pPrest->LevelId == kCatacombs4);
    CHECK(Lvl::LvlPrestGetLine(pPrest->Def) == pPrest);
    CHECK(Lvl::LvlPrestFindLineByLevelId(10000) == nullptr);
    CHECK(Lvl::LvlPrestGetLine(-1) == nullptr);
}

// The town-portal list holds exactly the levels.txt rows with Portal set, in row order.
TEST_CASE("d2common: the portal level list is the rows flagged Portal") {
    ENGINE_TEST_REQUIRE_DATA();
    uint32_t nCount = 0;
    eD2LevelId * pLevels = Lvl::GetPortalLevelArrayFromPortalFlags(&nCount);
    REQUIRE(pLevels != nullptr);
    REQUIRE(nCount > 0);
    uint32_t nFlagged = 0;
    const int nLevels = D2Common::ITEMS::Items::sgptDataTable->nTxtLevelsSize;
    for (int i = 0; i < nLevels; ++i) {
        const int nPortal = Lvl::LevelDefsGetLine(i)->Portal;
        if (nPortal) {
            REQUIRE(nFlagged < nCount);
            CHECK((int)pLevels[nFlagged] == i);
            ++nFlagged;
        }
    }
    CHECK(nFlagged == nCount);
}
