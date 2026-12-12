// Redivivus' own code, not recovered from any Blizzard binary.
//
// Monster AI through the engine's own pipeline (ExecuteAiFunc: CheckStunnedOpenDoorAndParent,
// AiDecideTarget, DistanceAndCollisionChecks, the think function): every monstats.txt row spawned
// beside a player in the Blood Moor at several distances, healthy and wounded, with the server's
// timers ticked as ServerGameLoop ticks them.
#include "Redivivus/Server/test/engine/d2game_monsters/monai_world.h"

using namespace d2game_monsters;
using namespace d2game_units;

namespace {

// prisondoor (434), catapult2 (498), catapultspotter2 (517): their spawn reads the quest record
// (QUESTS.cpp 0x7c5). bladecreeper (413), invisopet (414): their AI reads the owner's attack rate,
// which halts for a non-player owner (Units.cpp GetAttackRate 0x107f).
bool SweepSkips(int nClass) {
    return nClass == 434 || nClass == 498 || nClass == 517 || nClass == 413 || nClass == 414;
}

D2UnitStrc * FindMonster(uint32_t nGuid) {
    return D2Game::UNIT::SUnit::FindUnitFromTable(GetWorld()->pGame, UNIT_MONSTER, nGuid);
}

// A live or dying monster is in a room with 0 <= hit points <= its own maximum, and in its death or
// dead mode once its hit points are gone (rows spawned without hit points live on). The maximum is
// the unit's own stat list value: a state's maxhp modifier lowers the effective one below the hit
// points, which nothing clamps until the monster regenerates.
void CheckMonsterSound(D2UnitStrc * pUnit) {
    CHECK(D2Common::Units::UnitGetRoom(pUnit) != nullptr);
    const int nHp = Stat(pUnit, UNITSTAT_hitpoints);
    const int nMax = D2Common::Stats::StatsEx::StatsGetCurrentStat(pUnit, UNITSTAT_maxhp, 0);
    CHECK(nHp >= 0);
    CHECK(nHp <= nMax);
    if (nHp == 0 && nMax > 0) {
        const uint32_t eMode = pUnit->eAnimMode.eMonsterMode;
        CHECK((eMode == eD2MonsterAnimMode_ns::Death || eMode == eD2MonsterAnimMode_ns::Dead));
    }
}

// The player back on tAt, in the room that holds it (RelocateUnit, the engine's teleport).
void PutBack(Arena & tArena, const POINT & tAt) {
    const POINT tNow = Coords(tArena.Player());
    if (tNow.x == tAt.x && tNow.y == tAt.y) {
        return;
    }
    World * pWorld = GetWorld();
    D2RoomStrc * pRoom = D2Common::Collision::DungeonFindRoomGame(pWorld->pRoom, tAt.x, tAt.y);
    REQUIRE(D2Game::UNIT::SUnit::RelocateUnit(pWorld->pGame, tArena.Player(), pRoom, tAt.x, tAt.y, 0, 0) != 0);
    tArena.UpdateClient();
    const POINT tBack = Coords(tArena.Player());
    REQUIRE(tBack.x == tAt.x);
    REQUIRE(tBack.y == tAt.y);
}

struct SweepResult {
    int nSpawned = 0;
    int nActed = 0;    // left neutral mode at least once
    int nHurtPlayer = 0;
};

// Every row at nDistance tiles east of the player for nFrames frames; nLifePercent < 100 starts
// the monster wounded.
SweepResult Sweep(Arena & tArena, int nDistance, int nLifePercent, int nFrames, uint32_t nSeedBase) {
    SweepResult tResult;
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize;
    const POINT tAt = Coords(tArena.Player());
    const eD2LevelId eLevel = D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(D2Common::Units::UnitGetRoom(tArena.Player()));
    for (int nClass = 0; nClass < nRows; nClass++) {
        if (SweepSkips(nClass)) {
            continue;
        }
        CAPTURE(nClass);
        // A row before this one may have knocked the player off its spot, into another room (the
        // blunderbores' knockback has carried it 21 tiles); every row spawns from the spot the
        // sweep measures its distance from, in the room that holds it.
        PutBack(tArena, tAt);
        UnitScope tScope;
        ResetSeed(nSeedBase + (uint32_t)nClass);
        D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(GetWorld()->pGame, D2Common::Units::UnitGetRoom(tArena.Player()), nClass,
                                                                   tAt.x + nDistance, tAt.y, 1);
        if (!pMon) {
            continue;
        }
        tResult.nSpawned++;
        const uint32_t nGuid = pMon->nUnitGUID;
        if (nLifePercent < 100 && Stat(pMon, UNITSTAT_maxhp) > 0) {
            const int nMax = Stat(pMon, UNITSTAT_maxhp);
            int32_t nHp = (int32_t)((int64_t)nMax * nLifePercent / 100);
            D2Common::Stats::StatsEx::SetUnitStat(pMon, UNITSTAT_hitpoints, nHp < 0x100 ? 0x100 : nHp, 0);
        }
        bool bActed = false;
        bool bHurt = false;
        for (int i = 0; i < nFrames; i++) {
            Tick();
            D2UnitStrc * p = FindMonster(nGuid);
            if (!p) {
                break;
            }
            bActed = bActed || p->eAnimMode.eMonsterMode != eD2MonsterAnimMode_ns::Neutral;
            bHurt = bHurt || Stat(tArena.Player(), UNITSTAT_hitpoints) < kSturdyHp;
            if (i % 16 == 15) {
                CheckMonsterSound(p);
            }
            tArena.UpdateClient();
            MakeSturdy(tArena.Player());
        }
        // The player is never moved by a monster out of the level it stands in.
        CHECK(D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(D2Common::Units::UnitGetRoom(tArena.Player())) == eLevel);
        tResult.nActed += bActed ? 1 : 0;
        tResult.nHurtPlayer += bHurt ? 1 : 0;
    }
    return tResult;
}

}  // namespace

TEST_CASE("monai: every monster beside a player keeps both sound and the melee ones hit it") {
    UNITS_TEST_REQUIRE_WORLD();
    Arena tArena;
    REQUIRE(tArena.Ok());
    const SweepResult t = Sweep(tArena, 2, 100, 160, 0x4000);
    // monstats.txt has 734 rows (data loaded line of the server log); all but the five skipped spawn
    // in the Blood Moor except the ones whose size finds no free tile.
    CHECK(t.nSpawned > 600);
    // Most rows are hostile melee or ranged monsters that attack a player two tiles away.
    CHECK(t.nHurtPlayer > t.nSpawned / 4);
    CHECK(t.nActed >= t.nHurtPlayer);
}

TEST_CASE("monai: every monster at range and far away approaches or shoots without breaking") {
    UNITS_TEST_REQUIRE_WORLD();
    Arena tArena;
    REQUIRE(tArena.Ok());
    const SweepResult tMid = Sweep(tArena, 7, 100, 160, 0x5000);
    const SweepResult tFar = Sweep(tArena, 16, 100, 160, 0x6000);
    CHECK(tMid.nSpawned > 600);
    CHECK(tFar.nSpawned > 400);
    CHECK(tMid.nActed > tMid.nSpawned / 2);
}

TEST_CASE("monai: every monster wounded beside a player flees, heals or fights on soundly") {
    UNITS_TEST_REQUIRE_WORLD();
    Arena tArena;
    REQUIRE(tArena.Ok());
    const SweepResult t = Sweep(tArena, 3, 12, 160, 0x7000);
    CHECK(t.nSpawned > 600);
    CHECK(t.nActed > t.nSpawned / 2);
}

TEST_CASE("monai: no monster beside a player in town hurts it") {
    UNITS_TEST_REQUIRE_WORLD();
    Arena tArena(1, "MonAiTown", true);
    REQUIRE(tArena.Ok());
    REQUIRE(D2Common::DUNGEON::Dungeon::DrlgRoomIsRoomInTown(D2Common::Units::UnitGetRoom(tArena.Player())));
    // The AI's target check refuses a target standing in a town room (sCanTargetUnit, AiUtil), and
    // the town NPCs run their town AIs (ThinkNpc, ThinkTowner, ThinkTownRogue ...).
    const SweepResult t = Sweep(tArena, 3, 100, 120, 0x7800);
    CHECK(t.nSpawned > 400);
    CHECK(t.nHurtPlayer == 0);
}
