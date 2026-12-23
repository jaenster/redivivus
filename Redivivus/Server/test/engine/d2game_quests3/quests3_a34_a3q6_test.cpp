// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q6 The Guardian branches the Act III quest cases leave out: the Durance of Hate level 2 gate, and
// the hell gate portal object's init on the Outer Steppes. Expected values are the branches of the
// 1.14d functions (A3Q6.cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a4_fixture.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Game/D2ObjectInitFnArg.h"
#include "Source/D2Game/Quests/A3Q6.h"

using namespace D2GamePlayersQuestTest;
using D2GamePlayersTest::TestPlayer;

namespace {

namespace A3Q6 = D2Game::Quests::QUESTS::A3Q6;

}  // namespace

TEST_CASE("quests: A3Q6 the Durance of Hate level 2 gate is closed there and follows the orb elsewhere") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Durance");
    REQUIRE(tPlayer.Ok());
    REQUIRE(d2game_quests_a3::ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataA3Q5Strc * pTemple = Quest(pGame, QUESTINT_TheBlackenedTemple)->pQuestSpecificData.pA3Q5;
    pTemple->bOrbSmashed = 0;
    // the docks: !bOrbSmashed
    CHECK(A3Q6::CheckDuranceOfHateLevel2(pGame, tPlayer.pUnit) == 1);
    pTemple->bOrbSmashed = 1;
    CHECK(A3Q6::CheckDuranceOfHateLevel2(pGame, tPlayer.pUnit) == 0);
    pTemple->bOrbSmashed = 0;
    // Durance of Hate level 2: 0 whatever the orb
    EngineTest::WildernessScope tWild(pGame, tPlayer.pUnit, LEVEL_DuranceOfHateLevel2);
    REQUIRE(tWild.Ok());
    CHECK(A3Q6::CheckDuranceOfHateLevel2(pGame, tPlayer.pUnit) == 0);
}

TEST_CASE("quests: A3Q6 the hell gate portal on the Outer Steppes is only set to mode 2") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_quests_a4::ActPlayer tPlayer(3, 1, "q3a34Steppes");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataA3Q6Strc * pBlock = Quest(pGame, QUESTINT_TheGuardian)->pQuestSpecificData.pA3Q6;
    pBlock->bBridgeObjectValid = false;
    pBlock->nBridgeObjectGUID = 0;
    UNIT * pObject = D2Game::UNIT::SUnit::SpawnUnitByType(
        pGame, D2Common::Units::UnitGetRoom(tPlayer.pUnit), UNIT_OBJECT, 0x182, D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit),
        D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit), 0, 0);
    REQUIRE(pObject);
    {
        EngineTest::WildernessScope tWild(pGame, tPlayer.pUnit, LEVEL_OuterSteppes);
        REQUIRE(tWild.Ok());
        D2ObjectInitFnArg tInit;
        memset(&tInit, 0, sizeof(tInit));
        tInit.pGame = pGame;
        tInit.pRoom = tWild.Room();
        tInit.pObject = pObject;
        tInit.nX = tWild.X();
        tInit.nY = tWild.Y();
        A3Q6::InitFuncHellGatePortal(&tInit);
        CHECK(UnitGetMode(pObject) == OBJECT_MODE_OPENED);
        // returned before the block
        CHECK_FALSE(pBlock->bBridgeObjectValid);
        CHECK(pBlock->nBridgeObjectGUID == 0);
    }
    d2game_quests_a3::FreeSpawned(pGame, pObject);
}
