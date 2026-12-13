// Redivivus' own code, not recovered from any Blizzard binary.
//
// Every monstats.txt row's think (the AI record's function, as ExecuteAiFunc calls it) entered with
// each of its first AI states forced, engaged and not, at three distances, beside a player in the
// Cold Plains: states the timers rarely reach. Each call leaves the monster and the player sound.
#include "Redivivus/Server/test/engine/d2game_monai3/ai3_world.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Game/Monster/Ai/AI.h"

using namespace d2game_monai3;
using d2game_units::Stat;
using d2game_units::UnitScope;

namespace {

// Rows left out. 434 prisondoor, 498 catapult2, 517 catapultspotter2: their spawn reads the quest
// record (QUESTS.cpp 0x7c5); 413 bladecreeper, 414 invisopet: their AI reads the owner's attack rate,
// which halts for a non-player owner (Units.cpp GetAttackRate 0x107f).
bool Skips(int nClass) {
    return nClass == 434 || nClass == 498 || nClass == 517 || nClass == 413 || nClass == 414;
}

// A live or dying monster is in a room with 0 <= hit points <= its maximum, and its mode is a
// monmode.txt row (0..15).
void CheckSound(D2UnitStrc * pUnit) {
    CHECK(D2Common::Units::UnitGetRoom(pUnit) != nullptr);
    const int nHp = Stat(pUnit, UNITSTAT_hitpoints);
    const int nMax = D2Common::Stats::StatsEx::StatsGetCurrentStat(pUnit, UNITSTAT_maxhp, 0);
    CHECK(nHp >= 0);
    CHECK(nHp <= nMax);
    CHECK(Mode(pUnit) < 16u);
}

// In a sequence (STATE_uninterruptable) no mode may be changed: ExecuteLifecycleTransition halts
// (MonsterMode.cpp 0x753). Such a monster is replaced.
bool Busy(D2UnitStrc * p) {
    return D2Common::DATATBLS::ItemStats::StatsGetState(p, STATE_uninterruptable) != 0;
}

// GetOwnerUnit finds the owner through the AI record's game, null on a plain spawn.
void Own(D2AiGeneralStrc * pAi, D2UnitStrc * pOwner, ::SGAMEDATA * pGame) {
    pAi->pGame = pGame;
    pAi->nOwnerGUIDEx = pOwner ? (int)pOwner->nUnitGUID : -1;
    // AllocAiGeneral's defaults: no owner GUID, UNIT_MONSTER.
    pAi->eOwnerTypeEx = pOwner ? UNIT_PLAYER : UNIT_MONSTER;
}

struct Tally {
    int nRows = 0;
    int nCalls = 0;
    int nChanged = 0;   // the call changed the mode, the state or the think timer
};

// nVariant 0: states 0..6 at full life, distances 2, 10, 25, nArgs[1] = state % 3, nArgs[2] = state / 2.
// nVariant 1: states 0..11 at 15 percent life, distances 1, 6, 16, nArgs[1] = nArgs[2] = state.
// nVariant 2: as 0, the player set as the monster's owner (AI record +0x2c/+0x30, GetOwnerUnit), so
// the pet, hireling and summon thinks follow it.
void SweepRows(Field & f, int nFirst, int nLast, uint32_t nSeedBase, Tally & t, int nVariant = 0) {
    static const int kDistanceSets[3][3] = {{2, 10, 25}, {1, 6, 16}, {2, 10, 25}};
    const int(&kDistances)[3] = kDistanceSets[nVariant];
    const int nStates = nVariant == 1 ? 12 : 7;
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize;
    const eD2LevelId eLevel = D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(f.Room());
    for (int nClass = nFirst; nClass <= nLast && nClass < nRows; nClass++) {
        if (Skips(nClass)) {
            continue;
        }
        CAPTURE(nClass);
        UnitScope tScope;
        D2UnitStrc * pMon = f.Spawn(nClass, 3, 0, nSeedBase + (uint32_t)nClass);
        if (!pMon || !AiOf(pMon) || !AiOf(pMon)->fpFunction) {
            continue;
        }
        t.nRows++;
        uint32_t nGuid = pMon->nUnitGUID;
        for (int nState = 0; nState < nStates; nState++) {
            for (int bEngaged = 0; bEngaged <= 1; bEngaged++) {
                for (int nDist : kDistances) {
                    pMon = FindMonster(nGuid);
                    if (!pMon || Mode(pMon) == kModeDeath || Mode(pMon) == kModeDead || Busy(pMon)) {
                        if (pMon) {
                            if (AiOf(pMon)) {
                                Own(AiOf(pMon), nullptr, nullptr);
                            }
                            f.Free(pMon);
                        }
                        pMon = f.Spawn(nClass, 3, 0, nSeedBase + (uint32_t)nClass);
                        if (!pMon) {
                            break;
                        }
                        nGuid = pMon->nUnitGUID;
                    }
                    D2AiGeneralStrc * pAi = AiOf(pMon);
                    if (!pAi || !pAi->fpFunction) {
                        break;
                    }
                    ToNeutral(f.Game(), pMon);
                    // The catapult spotter's state is UnitGetModuloFromSeed(, 5) and indexes a
                    // 5-entry skill table (ThinkCatapultSpotter): only 0..4 are reachable.
                    const int nArg0 = pAi->fpFunction == &D2Game::Monster::AI::ThinkCatapultSpotter ? nState % 5 : nState;
                    pAi->nArgs[0] = nArg0;
                    pAi->nArgs[1] = nVariant == 1 ? nState : nState % 3;
                    pAi->nArgs[2] = nVariant == 1 ? nState : nState >> 1;
                    if (nVariant == 2) {
                        Own(pAi, f.Player(), f.Game());
                    }
                    if (nVariant == 1) {
                        const int nMax = D2Common::Stats::StatsEx::StatsGetCurrentStat(pMon, UNITSTAT_maxhp, 0);
                        const int nLow = nMax / 100 * 15;
                        D2Common::Stats::StatsEx::SetUnitStat(pMon, UNITSTAT_hitpoints, nLow < 0x100 ? nMax : nLow, 0);
                    }
                    SetSeed(pMon, nSeedBase + (uint32_t)(nClass * 64 + nState * 8 + bEngaged * 4 + nDist));
                    const uint32_t eModeBefore = Mode(pMon);
                    const int32_t nThinkBefore = ThinkIn(f.Game(), pMon);
                    D2AiParamStrc tParam = Param(pMon, f.Player(), nDist, bEngaged);
                    pAi->fpFunction(f.Game(), pMon, &tParam);
                    t.nCalls++;
                    D2UnitStrc * pAfter = FindMonster(nGuid);
                    if (pAfter) {
                        CheckSound(pAfter);
                        D2AiGeneralStrc * pAiAfter = AiOf(pAfter);
                        if (Mode(pAfter) != eModeBefore || ThinkIn(f.Game(), pAfter) != nThinkBefore ||
                            (pAiAfter && pAiAfter->nArgs[0] != nArg0)) {
                            t.nChanged++;
                        }
                    }
                    f.UpdateClient();
                    d2game_monai2::MakeSturdy(f.Player());
                }
            }
        }
        if (D2UnitStrc * pLast = FindMonster(nGuid)) {
            if (AiOf(pLast)) {
                Own(AiOf(pLast), nullptr, nullptr);
            }
        }
        // No think moves the player off the level or out of its room.
        CHECK(D2Common::Units::UnitGetRoom(f.Player()) != nullptr);
        CHECK(D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(f.Room()) == eLevel);
    }
}

}  // namespace

TEST_CASE("ai3 states: the thinks of rows 0 to 249 with forced states keep the units sound") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "ai3st1");
    REQUIRE(f.Ok());
    Tally t;
    SweepRows(f, 0, 249, 0x6000, t);
    CHECK(t.nRows > 150);
    // Each call either acts (a mode, a timer or a state change) or, rarely, finds nothing to do.
    CHECK(t.nChanged > t.nCalls / 2);
}

TEST_CASE("ai3 states: the thinks of rows 250 to 499 with forced states keep the units sound") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "ai3st2");
    REQUIRE(f.Ok());
    Tally t;
    SweepRows(f, 250, 499, 0x7000, t);
    CHECK(t.nRows > 150);
    CHECK(t.nChanged > t.nCalls / 2);
}

TEST_CASE("ai3 states: the thinks of rows 500 on with forced states keep the units sound") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "ai3st3");
    REQUIRE(f.Ok());
    Tally t;
    SweepRows(f, 500, 100000, 0x8000, t);
    CHECK(t.nRows > 150);
    CHECK(t.nChanged > t.nCalls / 2);
}

TEST_CASE("ai3 states: wounded, the thinks of rows 0 to 349 with states up to 11 stay sound") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "ai3st4");
    REQUIRE(f.Ok());
    Tally t;
    SweepRows(f, 0, 349, 0x9000, t, 1);
    CHECK(t.nRows > 200);
    CHECK(t.nChanged > t.nCalls / 2);
}

TEST_CASE("ai3 states: wounded, the thinks of rows 350 on with states up to 11 stay sound") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "ai3st5");
    REQUIRE(f.Ok());
    Tally t;
    SweepRows(f, 350, 100000, 0xa000, t, 1);
    CHECK(t.nRows > 200);
    CHECK(t.nChanged > t.nCalls / 2);
}

TEST_CASE("ai3 states: owned by the player, the thinks of rows 0 to 399 stay sound") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "ai3st6");
    REQUIRE(f.Ok());
    Tally t;
    SweepRows(f, 0, 399, 0xb000, t, 2);
    CHECK(t.nRows > 250);
    CHECK(t.nChanged > t.nCalls / 2);
}

TEST_CASE("ai3 states: owned by the player, the thinks of rows 400 on stay sound") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "ai3st7");
    REQUIRE(f.Ok());
    Tally t;
    SweepRows(f, 400, 100000, 0xc000, t, 2);
    CHECK(t.nRows > 200);
    CHECK(t.nChanged > t.nCalls / 2);
}
