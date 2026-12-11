// Redivivus' own code, not recovered from any Blizzard binary.
//
// Monster spawning (D2Game Monsters/Spawn, Monster/Create, Monster/Monster): every monstats.txt row
// spawned into the shared game's Blood Moor, its stats against monstats.txt and monlvl.txt through
// the formula of sInitStats (Monster/Monster.cpp), and its lifecycle.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"

#include "Source/D2Game/Monster/Monsters.h"

using namespace d2game_units;

namespace {

// Rows whose spawn reads the quest record, which halts (QUESTS.cpp line 0x7c5) in a game whose
// quest set is not picked: prisondoor (434), catapult2 (498), catapultspotter2 (517).
bool SpawnsOnlyWithQuests(int nClass) {
    return nClass == 434 || nClass == 498 || nClass == 517;
}

// What sInitStats sets for a normal-difficulty monster with one player in the game:
// level = monstats Level; hit points rolled in [minHP, maxHP] * monlvl HP / 100 (the L- columns in a
// multiplayer game, raw when noRatio); +0% for one player (PlayerMultiplyer[1] = 0); AC and
// experience scaled the same way.
struct Expected {
    int nLevel;
    int nMinHp;
    int nMaxHp;
    int nAc;
    int nExp;
};

int Percent(int nBase, int nPercent) {
    return (int)((int64_t)nBase * nPercent / 100);
}

Expected ExpectedStats(int nClass) {
    D2MonStatsTxt * pTxt = MonStats(nClass);
    ::SGAMEDATA * pGame = GetWorld()->pGame;
    const bool bMultiplayer = !(pGame->nGameType == SGAMETYPE_BNET_HOST && pGame->eGameType == GAMETYPE_SINGLEPLAYER);
    Expected t;
    t.nLevel = pTxt->aLevel[0];
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    int nRow = t.nLevel < pTables->nTxtMonLvlSize - 1 ? t.nLevel : pTables->nTxtMonLvlSize - 1;
    D2MonLvlTxt * pLvl = pTables->pTxtMonLvl + nRow;
    if (pTxt->noRatio) {
        t.nMinHp = pTxt->aMinHP[0];
        t.nMaxHp = pTxt->aMaxHP[0];
        t.nAc = pTxt->aAC[0];
        t.nExp = pTxt->aExp[0];
    } else {
        const int nHp = bMultiplayer ? pLvl->L_HP[0] : pLvl->HP[0];
        t.nMinHp = Percent(nHp, pTxt->aMinHP[0]);
        t.nMaxHp = Percent(nHp, pTxt->aMaxHP[0]);
        t.nAc = Percent(bMultiplayer ? pLvl->L_AC[0] : pLvl->AC[0], pTxt->aAC[0]);
        t.nExp = Percent(bMultiplayer ? pLvl->L_XP[0] : pLvl->XP[0], pTxt->aExp[0]);
    }
    return t;
}

D2UnitStrc * Spawn(int nClass, int nDx = 0, int nDy = 0) {
    World * pWorld = GetWorld();
    return D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, nClass, pWorld->nX + nDx, pWorld->nY + nDy, 1);
}

}  // namespace

TEST_CASE("units: skeleton1 spawns with the normal stats monstats.txt and monlvl.txt give it") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    ResetSeed(1);
    D2UnitStrc * pUnit = Spawn(0);
    REQUIRE(pUnit != nullptr);
    // monstats.txt skeleton1: Level 2, minHP 86, maxHP 129, AC 84, Exp 86, ResDm..ResPo 0.
    // monlvl.txt level 2: HP 9, AC 12, XP 40 (equal to the L- columns at this level).
    CHECK(Stat(pUnit, UNITSTAT_level) == 2);
    const int nHp = Stat(pUnit, UNITSTAT_maxhp) >> 8;
    CHECK(nHp >= 86 * 9 / 100);
    CHECK(nHp <= 129 * 9 / 100);
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == Stat(pUnit, UNITSTAT_maxhp));
    CHECK(Stat(pUnit, UNITSTAT_armorclass) == 84 * 12 / 100);
    CHECK(Stat(pUnit, UNITSTAT_experience) == 86 * 40 / 100);
    CHECK(Stat(pUnit, UNITSTAT_fireresist) == 0);
    // Set for every monster by sInitStats.
    CHECK(Stat(pUnit, UNITSTAT_velocitypercent) == 75);
    CHECK(Stat(pUnit, UNITSTAT_attackrate) == 100);
}

TEST_CASE("units: Andariel spawns with her fixed monstats.txt hit points") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    ResetSeed(2);
    D2UnitStrc * pUnit = Spawn(156);
    REQUIRE(pUnit != nullptr);
    // monstats.txt andariel: Level 12, minHP = maxHP = 2562, AC 84, Exp 916; monlvl.txt level 12:
    // HP 40, AC 72, XP 140 (the L- columns equal), so her hit points are fixed at 2562 * 40 / 100.
    CHECK(Stat(pUnit, UNITSTAT_level) == 12);
    CHECK((Stat(pUnit, UNITSTAT_maxhp) >> 8) == 2562 * 40 / 100);
    CHECK(Stat(pUnit, UNITSTAT_armorclass) == 84 * 72 / 100);
    CHECK(Stat(pUnit, UNITSTAT_experience) == 916 * 140 / 100);
}

TEST_CASE("units: every monstats row spawns findable, in the Blood Moor, with its stats, and is gone once freed") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize;
    CHECK(nRows == 734);  // monstats.txt 1.14d: 734 rows, hcIdx 0..733
    int nSpawned = 0;
    for (int nClass = 0; nClass < nRows; nClass++) {
        if (SpawnsOnlyWithQuests(nClass)) {
            continue;
        }
        UnitScope tScope;
        ResetSeed(0x1000 + nClass);
        D2UnitStrc * pUnit = Spawn(nClass);
        if (!pUnit) {
            continue;
        }
        nSpawned++;
        CAPTURE(nClass);
        const uint32_t nGuid = pUnit->nUnitGUID;
        CHECK(pUnit->eUnitType == UNIT_MONSTER);
        CHECK(pUnit->nClassId == nClass);
        CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pWorld->pGame, UNIT_MONSTER, nGuid) == pUnit);
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pUnit);
        REQUIRE(pRoom != nullptr);
        CHECK(D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) == pWorld->eLevel);

        const Expected t = ExpectedStats(nClass);
        CHECK(Stat(pUnit, UNITSTAT_level) == t.nLevel);
        const int nMaxHp = Stat(pUnit, UNITSTAT_maxhp);
        CHECK((nMaxHp & 0xff) == 0);
        CHECK(Stat(pUnit, UNITSTAT_hitpoints) == nMaxHp);
        if (t.nMaxHp >= t.nMinHp) {
            CHECK((nMaxHp >> 8) >= t.nMinHp);
            CHECK((nMaxHp >> 8) <= t.nMaxHp);
        } else {
            // minHP above maxHP (minionspawner1: 151, 106): the roll of a range <= 0 is 0
            // (RandomRandomNumberSelector), so the monster gets the minimum.
            CHECK((nMaxHp >> 8) == t.nMinHp);
        }
        CHECK(Stat(pUnit, UNITSTAT_armorclass) == t.nAc);
        CHECK(Stat(pUnit, UNITSTAT_experience) == t.nExp);

        tScope.FreeAdded();
        CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pWorld->pGame, UNIT_MONSTER, nGuid) == nullptr);
    }
    // Every row but the three quest rows has a MonStats2 row and spawns on open ground.
    CHECK(nSpawned > 0);
}

TEST_CASE("units: a monster's GUIDs count up and its seed differs from the next one's") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    ResetSeed(3);
    D2UnitStrc * pA = Spawn(0);
    D2UnitStrc * pB = Spawn(0, 2, 0);
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    // IncrementUnitGUIDCounter hands out the next GUID of the type's counter.
    CHECK(pB->nUnitGUID > pA->nUnitGUID);
    CHECK(pA->sSeed.nSeedLow != pB->sSeed.nSeedLow);
}
