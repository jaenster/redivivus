// Redivivus' own code, not recovered from any Blizzard binary.
//
// Moving a player to another level of its act (D2Game Game/Level.cpp InitLevel), and what a player
// outside town does once a hit is resolved (Unit/SUnitDmg GetHitCalculation, the player branch).
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Unit/SUnitDmg.h"

using namespace d2game_units;

namespace unitgame_level {

namespace Level = D2Game::GAME::Level;
namespace Dmg = D2Game::UNIT::SUnitDmg;
using D2GamePlayersTest::TestPlayer;

constexpr int kSkeleton = 0;

int LevelOf(D2UnitStrc * p) {
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(p);
    return pRoom ? (int)D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) : -1;
}

int PlayerMode(D2UnitStrc * p) {
    return (int)p->eAnimMode.ePlayerMode;
}

D2DamageStrc Hit(uint16_t wFlags, int32_t nTotal) {
    D2DamageStrc t;
    memset(&t, 0, sizeof(t));
    t.wResultFlags = wFlags;
    t.dwDmgTotal = nTotal;
    t.dwPhysDamage = nTotal;
    t.dwHitClass = 1;
    return t;
}

}  // namespace unitgame_level

using namespace unitgame_level;

TEST_CASE("unitgame: InitLevel moves a player to another level of its act and back") {
    UNITS_TEST_REQUIRE_WORLD();
    TestPlayer tP(4, "WalkBarb");
    REQUIRE(tP.Ok());
    ::SGAMEDATA * pGame = tP.pGame;
    REQUIRE(LevelOf(tP.pUnit) == LEVEL_RogueEncampment);
    // Town and the Blood Moor are loaded, so act 1 has at least their rooms.
    CHECK(Level::CountRoomsInAct(pGame, 0) >= 2);
    Level::InitLevel(pGame, tP.pUnit, LEVEL_BloodMoor, 0);
    CHECK(LevelOf(tP.pUnit) == LEVEL_BloodMoor);
    Level::InitLevel(pGame, tP.pUnit, LEVEL_RogueEncampment, 0);
    CHECK(LevelOf(tP.pUnit) == LEVEL_RogueEncampment);
}

TEST_CASE("unitgame: outside town a player gets hit or blocks by the result flags") {
    UNITS_TEST_REQUIRE_WORLD();
    TestPlayer tP(4, "HitBarb");
    REQUIRE(tP.Ok());
    ::SGAMEDATA * pGame = tP.pGame;
    Level::InitLevel(pGame, tP.pUnit, LEVEL_BloodMoor, 0);
    REQUIRE(LevelOf(tP.pUnit) == LEVEL_BloodMoor);
    D2UnitStrc * p = tP.pUnit;
    World * w = GetWorld();
    UnitScope tScope;
    ResetSeed(0xb001);
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX, w->nY, 1);
    REQUIRE(pMon != nullptr);
    const int32_t nMax = D2Common::Stats::StatsEx::GetMaxLifeFromUnit(p);

    // In town nothing reacts; out here a heavy hit (a whole max life, past every roll in
    // DamageShouldSkipHitRecovery) starts GetHit (mode 4) through PlrModesMoveToLocation.
    D2DamageStrc d = Hit(1 | 4, nMax);
    Dmg::GetHitCalculation(pGame, pMon, p, &d);
    CHECK(PlayerMode(p) == eD2PlayerAnimMode_ns::GetHit);
    // The elemental hit class was added (sDamageGetElementalDamageTypeFlags) and stored on the victim.
    CHECK(p->dwLastHitClass == d.dwHitClass);

    // Block (0x10) starts mode 9 and stamps the block frame, unless the last block is still within
    // the faster-block-rate recovery (rate / 8 + 15 frames).
    D2Common::Stats::StatsEx::SetUnitStat(p, UNITSTAT_lastblockframe, (int32_t)pGame->dwGameFrame - 100, 0);
    D2Common::Stats::StatsEx::SetUnitStat(p, UNITSTAT_item_fasterblockrate, 0, 0);
    D2Common::Units::ChangeAnimMode(p, eD2PlayerAnimMode_ns::Neutral);
    D2DamageStrc b = Hit(0x10, 0);
    Dmg::GetHitCalculation(pGame, pMon, p, &b);
    CHECK(PlayerMode(p) == eD2PlayerAnimMode_ns::Block);
    CHECK(Stat(p, UNITSTAT_lastblockframe) == (int32_t)pGame->dwGameFrame);
    D2Common::Units::ChangeAnimMode(p, eD2PlayerAnimMode_ns::Neutral);
    Dmg::GetHitCalculation(pGame, pMon, p, &b);
    CHECK(PlayerMode(p) == eD2PlayerAnimMode_ns::Neutral);

    // A light hit marks the life bar for an update instead.
    p->eUnitFlags &= ~UNITFLAG_UPGRLIFENHITCLASS;
    D2DamageStrc l = Hit(1 | 4, 0x80);
    Dmg::GetHitCalculation(pGame, pMon, p, &l);
    CHECK(PlayerMode(p) == eD2PlayerAnimMode_ns::Neutral);
    CHECK((p->eUnitFlags & UNITFLAG_UPGRLIFENHITCLASS) != 0);
    Level::InitLevel(pGame, p, LEVEL_RogueEncampment, 0);
}
