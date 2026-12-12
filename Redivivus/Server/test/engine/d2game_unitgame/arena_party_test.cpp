// Redivivus' own code, not recovered from any Blizzard binary.
//
// Arena scoring and flags (D2Game Game/Arena.cpp) and party gold and map info (Unit/Party.cpp).
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Common/DataTbls/ArenaTbls.h"
#include "Source/D2Game/Game/Arena.h"
#include "Source/D2Game/Unit/Party.h"

#include <vector>

using namespace d2game_units;

namespace unitgame_arena {

namespace Arena = D2Game::GAME::Arena;
namespace Party = D2Game::UNIT::Party;
using D2GamePlayersTest::FindPacket;
using D2GamePlayersTest::ReadU16;
using D2GamePlayersTest::ReadU32;
using D2GamePlayersTest::TestPlayer;

constexpr int kSkeleton = 0;

D2UnitDataPlayerArenaStrc * ArenaOf(D2UnitStrc * p) {
    return D2Common::Units::GetPlayerData(p)->pArena;
}

void SetGold(D2UnitStrc * p, int32_t n) {
    D2Common::Stats::StatsEx::SetUnitStat(p, UNITSTAT_gold, n, 0);
}

// Restores the arena flags on scope exit.
struct FlagsGuard {
    ::SGAMEDATA * pGame;
    eD2ArenaFlags eFlags;
    explicit FlagsGuard(::SGAMEDATA * p) : pGame(p), eFlags(p->pArenaCtrl->eArenaFlags) {}
    ~FlagsGuard() { pGame->pArenaCtrl->eArenaFlags = eFlags; }
};

}  // namespace unitgame_arena

using namespace unitgame_arena;

TEST_CASE("unitgame: arena flags are set, cleared and read bit by bit") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    REQUIRE(pGame->pArenaCtrl != nullptr);
    FlagsGuard tGuard(pGame);
    Arena::SetOrClearFlags(pGame, 0xffffffffu, 0);
    CHECK(Arena::GetFlags(pGame) == 0u);
    CHECK(Arena::IsArenaMode(pGame) == 0u);
    CHECK(Arena::GetClientUpdateFlag(pGame) == 0u);
    // Each getter reads its own bit: 2 arena level, 4 client update, 0x40, 0x80, 0x100 arena mode,
    // 0x10000 no cube recipes (Arena.cpp getters, 001a76d4..001a7741).
    Arena::SetOrClearFlags(pGame, 0x2 | 0x4 | 0x40 | 0x80 | 0x100 | 0x10000, 1);
    CHECK(Arena::IsArenaLevel(pGame) == 1u);
    CHECK(Arena::GetClientUpdateFlag(pGame) == 1u);
    CHECK(Arena::IsFlag0x40Set(pGame) == 1);
    CHECK(Arena::IsFlag0x80Set(pGame) == 1);
    CHECK(Arena::IsArenaMode(pGame) == 1u);
    CHECK(Arena::IsNoCubeRecipes(pGame) == 1u);
    CHECK(Arena::TestFlags(pGame, (eD2ArenaFlags)0x140) == 0x140);
    Arena::SetOrClearFlags(pGame, 0x40 | 0x10000, 0);
    CHECK(Arena::IsFlag0x40Set(pGame) == 0);
    CHECK(Arena::IsNoCubeRecipes(pGame) == 0u);
    CHECK(Arena::GetFlags(pGame) == (eD2ArenaFlags)(0x2 | 0x4 | 0x80 | 0x100));
    // ClearUpdateFlag drops only the scores-dirty bit (0x400).
    Arena::SetOrClearFlags(pGame, ARENAFLAG_ScoresDirty, 1);
    Arena::ClearUpdateFlag(pGame);
    CHECK(Arena::TestFlags(pGame, ARENAFLAG_ScoresDirty) == 0);
    CHECK(Arena::GetTemplate(pGame) == (uint32_t)(uint8_t)pGame->pArenaCtrl->nTemplateLevel);
    CHECK(Arena::GetResurrectLevelOverride(pGame, nullptr) == 0);
}

TEST_CASE("unitgame: arena kills score from the game's arena.txt row") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(0, "ScoreAma");
    REQUIRE(tA.Ok());
    TestPlayer tB(1, "ScoreSorc", tA);
    REQUIRE(tB.Ok());
    ::SGAMEDATA * pGame = tA.pGame;
    FlagsGuard tGuard(pGame);
    D2ArenaTxt * pTxt = D2Common::DATATBLS::ArenaTbls::GetArenaTxtRecord(pGame->pArenaCtrl->nArenaTxtRecord);
    REQUIRE(pTxt != nullptr);
    D2UnitDataPlayerArenaStrc * pA = ArenaOf(tA.pUnit);
    D2UnitDataPlayerArenaStrc * pB = ArenaOf(tB.pUnit);
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);

    // A kills B: A gets PlayerKill plus PlayerKillPercent of B's score; B then gets PlayerDeath plus
    // PlayerDeathPercent of A's new score (KillHandler's call order, 001a7179).
    pA->nScore = 100;
    pB->nScore = 200;
    pA->bScoreDirty = 0;
    Arena::KillHandler(pGame, tA.pUnit, tB.pUnit);
    const int nA = 100 + pTxt->dwPlayerKill + pTxt->dwPlayerKillPercent * 200 / 100;
    CHECK(pA->nScore == nA);
    CHECK(pB->nScore == 200 + pTxt->dwPlayerDeath + pTxt->dwPlayerDeathPercent * nA / 100);
    CHECK(pA->bScoreDirty == 1);
    CHECK(Arena::TestFlags(pGame, ARENAFLAG_ScoresDirty) != 0);

    // Suicide.
    pA->nScore = 50;
    Arena::KillHandler(pGame, tA.pUnit, tA.pUnit);
    CHECK(pA->nScore == 50 + pTxt->dwSuicide);

    // A monster kill and a monster death.
    World * w = GetWorld();
    REQUIRE(w != nullptr);
    {
        UnitScope tScope;
        ResetSeed(0xa001);
        D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX, w->nY, 1);
        REQUIRE(pMon != nullptr);
        pA->nScore = 10;
        Arena::KillHandler(pGame, tA.pUnit, pMon);
        CHECK(pA->nScore == 10 + pTxt->dwMonsterKill);
        pA->nScore = 10;
        Arena::KillHandler(pGame, pMon, tA.pUnit);
        CHECK(pA->nScore == 10 + pTxt->dwMonsterDeath);
    }

    // The dirty score goes to the client as 0x65 [guid:4][score:2].
    tA.Drain();
    pA->nScore = 321;
    pA->bScoreDirty = 1;
    Arena::SetOrClearFlags(pGame, ARENAFLAG_ScoresDirty, 1);
    Arena::UpdatePlayerKillState(pGame, tA.pClient);
    std::vector<uint8_t> p = FindPacket(tA.Drain(), 0x65, 7);
    REQUIRE(p.size() == 7);
    CHECK(ReadU32(&p[1]) == tA.pUnit->nUnitGUID);
    CHECK(ReadU16(&p[5]) == 321);
    Arena::ClearScoreDirty(pGame, tA.pUnit);
    CHECK(pA->bScoreDirty == 0);

    // On join every in-game player's score is sent, B's among them.
    pB->nScore = 77;
    Arena::BroadcastScoreOnJoin(pGame, tA.pClient);
    std::vector<uint8_t> a = tA.Drain();
    bool bSawB = false;
    for (size_t i = 0; i + 7 <= a.size(); i++) {
        if (a[i] == 0x65 && ReadU32(&a[i + 1]) == tB.pUnit->nUnitGUID) {
            bSawB = ReadU16(&a[i + 5]) == 77;
        }
    }
    CHECK(bSawB);
    pA->nScore = 0;
    pB->nScore = 0;
    pA->bScoreDirty = 0;
    pB->bScoreDirty = 0;
}

TEST_CASE("unitgame: picked-up gold is shared evenly with party members on the same level") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(2, "GoldNecro");
    REQUIRE(tA.Ok());
    TestPlayer tB(3, "GoldPal", tA);
    REQUIRE(tB.Ok());
    ::SGAMEDATA * pGame = tA.pGame;
    // Alone: everything to the picker, the part over the carry limit handed back.
    const uint32_t nLimit = D2Common::Units::GetInventoryGoldLimit(tA.pUnit);
    SetGold(tA.pUnit, (int32_t)nLimit - 100);
    CHECK(Party::SplitGoldToPartyMembers(pGame, tA.pUnit, 300) == 200u);
    CHECK(Stat(tA.pUnit, UNITSTAT_gold) == (int32_t)nLimit);
    SetGold(tA.pUnit, 0);

    const int16_t nParty = Party::CreateParty(pGame);
    Party::AddUnitToParty(pGame, nParty, tA.pUnit);
    Party::AddUnitToParty(pGame, nParty, tB.pUnit);
    SetGold(tB.pUnit, 0);
    // Two members in town: 1001 / 2 = 500 to the other, the rest (501) to the picker.
    CHECK(Party::SplitGoldToPartyMembers(pGame, tA.pUnit, 1001) == 0u);
    CHECK(Stat(tB.pUnit, UNITSTAT_gold) == 500);
    CHECK(Stat(tA.pUnit, UNITSTAT_gold) == 501);
    // A member who cannot carry its share gives the overflow back to the picker.
    const uint32_t nLimitB = D2Common::Units::GetInventoryGoldLimit(tB.pUnit);
    SetGold(tB.pUnit, (int32_t)nLimitB - 100);
    SetGold(tA.pUnit, 0);
    CHECK(Party::SplitGoldToPartyMembers(pGame, tA.pUnit, 1000) == 0u);
    CHECK(Stat(tB.pUnit, UNITSTAT_gold) == (int32_t)nLimitB);
    CHECK(Stat(tA.pUnit, UNITSTAT_gold) == 900);

    // ChangeGoldForPlayer adds, refuses below zero (sets 0) and past the limit (sets 0).
    SetGold(tA.pUnit, 100);
    Party::ChangeGoldForPlayer(tA.pUnit, UNITSTAT_gold, 50);
    CHECK(Stat(tA.pUnit, UNITSTAT_gold) == 150);
    Party::ChangeGoldForPlayer(tA.pUnit, UNITSTAT_gold, -500);
    CHECK(Stat(tA.pUnit, UNITSTAT_gold) == 0);
    Party::ChangeGoldForPlayer(tA.pUnit, UNITSTAT_gold, (int32_t)nLimit + 1);
    CHECK(Stat(tA.pUnit, UNITSTAT_gold) == 0);

    // The automap info lists the other member (0x7f party stat update with its GUID).
    tA.Drain();
    Party::BroadcastAutomapAllyPartyInfo(pGame, tA.pUnit);
    std::vector<uint8_t> a = tA.Drain();
    bool bSawB = false;
    for (size_t i = 0; i + 6 <= a.size(); i++) {
        if (a[i] == 0x7f && a[i + 1] == 1 && ReadU32(&a[i + 4]) == tB.pUnit->nUnitGUID) {
            bSawB = true;
        }
    }
    CHECK(bSawB);

    // Disbanding drops both members from the party.
    Party::DisbandParty(pGame, nParty);
    CHECK(Party::GetPartyIdFromUnit(pGame, tA.pUnit) == -1);
    CHECK(Party::GetPartyIdFromUnit(pGame, tB.pUnit) == -1);
    SetGold(tA.pUnit, 0);
    SetGold(tB.pUnit, 0);
}
