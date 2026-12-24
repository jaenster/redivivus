// Redivivus' own code, not recovered from any Blizzard binary.
//
// Act III gossip slots: A3Q0 Spoke to Hratli (Source/D2Game/Quests/A3Q0.cpp, plus Hratli's object
// inits in A3Q1.cpp) and the Act III intro Quest39 (Quests/Quests/Quest39.cpp), driven through their
// callbacks with a player in the shared game. Expected values are the branches of the 1.14d callbacks.
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Game/Quests/A3Q0.h"
#include "Source/D2Game/Quests/A3Q1.h"
#include "Source/D2Game/Quests/Quests/Quest39.h"
#include "Source/D2Game/Player/PlayerIntro.h"
#include "Source/D2Headers/D2OriginalLimits.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q0 = D2Game::Quests::QUESTS::A3Q0;
namespace A3Q1 = D2Game::Quests::QUESTS::A3Q1;
namespace Quest39 = D2Game::Quests::QUESTS::Quest39;
namespace Intro = D2Game::PLAYER::PlayerIntro;

}  // namespace

TEST_CASE("quests: A3Q0 a waypoint warp puts the fixture player in Kurast Docks") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3Warp");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    // Levels.txt: Kurast Docks (75) is in Act III.
    CHECK(D2Common::Drlg::DrlgGetActNum((eD2LevelId)LevelOf(tPlayer.pUnit)) == ACT_III);
}

TEST_CASE("quests: A3Q0 Hratli's greeting is offered until the intro message completes it") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3Hratli");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SpokeToHratli);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tHratli(tPlayer, kHratli);
    REQUIRE(tHratli.Get() != nullptr);

    // StatusFilter is a stub: false (no journal entry).
    BYTE nCode = 0x55;
    CHECK_FALSE(A3Q0::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nCode));
    // ActiveFilter: Hratli shows "!" while SpokeToHratli is not Completed; other npcs never.
    CHECK(A3Q0::ActiveFilter(pQuest, kHratli, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A3Q0::ActiveFilter(pQuest, kAlkor, tPlayer.pUnit, pRecord, nullptr));
    // NpcActivateCallback: player class 1 (this sorceress) gets row 1, every other class row 0
    // (the asm compares the player's class id with 1).
    CHECK(Gossip(A3Q0::NpcActivateCallback, pQuest, tPlayer, tHratli.Get()) == GossipStrings(pQuest, 1, kHratli));
    // Any npc but Hratli: nothing.
    ScopedNpc tAlkor(tPlayer, kAlkor);
    REQUIRE(tAlkor.Get() != nullptr);
    CHECK(Gossip(A3Q0::NpcActivateCallback, pQuest, tPlayer, tAlkor.Get()).empty());

    // ScrollMessageCallback: wrong npc or wrong message changes nothing.
    D2QuestArgStrc tOther = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAlkor, 0x1d1);
    A3Q0::ScrollMessageCallback(pQuest, &tOther);
    D2QuestArgStrc tWrong = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kHratli, 0x1d3);
    A3Q0::ScrollMessageCallback(pQuest, &tWrong);
    CHECK_FALSE(Has(pRecord, QUEST_SpokeToHratli, QUESTSTATE_Completed));
    // Message 0x1d2 (the second intro quote): Completed for the player, JustCompleted for the game.
    D2QuestArgStrc tDone = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kHratli, 0x1d2);
    A3Q0::ScrollMessageCallback(pQuest, &tDone);
    CHECK(Has(pRecord, QUEST_SpokeToHratli, QUESTSTATE_Completed));
    CHECK(GameFlag(tPlayer.pGame, QUEST_SpokeToHratli, QUESTSTATE_JustCompleted));
    // Completed: no "!", no greeting.
    CHECK_FALSE(A3Q0::ActiveFilter(pQuest, kHratli, tPlayer.pUnit, pRecord, nullptr));
    CHECK(Gossip(A3Q0::NpcActivateCallback, pQuest, tPlayer, tHratli.Get()).empty());
    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_SpokeToHratli, QUESTSTATE_Completed);
}

TEST_CASE("quests: A3Q0 other classes hear row 0 and a loaded completion resyncs the game") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa3HratliBarb");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SpokeToHratli);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tHratli(tPlayer, kHratli);
    REQUIRE(tHratli.Get() != nullptr);
    CHECK(Gossip(A3Q0::NpcActivateCallback, pQuest, tPlayer, tHratli.Get()) == GossipStrings(pQuest, 0, kHratli));
    CHECK(!GossipStrings(pQuest, 0, kHratli).empty());

    // Message 0x1d1 completes as well.
    D2QuestArgStrc tDone = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kHratli, 0x1d1);
    A3Q0::ScrollMessageCallback(pQuest, &tDone);
    CHECK(Has(pRecord, QUEST_SpokeToHratli, QUESTSTATE_Completed));

    // PlayerStartedGameCallback: not Completed -> the game record is left alone; Completed -> the
    // game's JustCompleted is set.
    D2Common::QuestRecord::UnsetQuestState(tPlayer.pGame->hsQuestList->pQuestFlags, QUEST_SpokeToHratli, QUESTSTATE_JustCompleted);
    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_SpokeToHratli, QUESTSTATE_Completed);
    D2QuestArgStrc tStart = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    A3Q0::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK_FALSE(GameFlag(tPlayer.pGame, QUEST_SpokeToHratli, QUESTSTATE_JustCompleted));
    Set(pRecord, QUEST_SpokeToHratli, QUESTSTATE_Completed);
    A3Q0::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(GameFlag(tPlayer.pGame, QUEST_SpokeToHratli, QUESTSTATE_JustCompleted));
    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_SpokeToHratli, QUESTSTATE_Completed);
}

TEST_CASE("quests: A3Q0 InitData installs the three handlers and both filters") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_SpokeToHratli);
    D2QuestDataA3Q0Strc * pKeep = pQuest->pQuestSpecificData.pA3Q0;
    A3Q0::InitData(pQuest);
    // a3q0.cpp InitData: slots 0, 0xb, 0xd; record 16; active; a fresh zeroed block.
    CHECK(pQuest->sStateFunctions.pCallback[0] == A3Q0::NpcActivateCallback);
    CHECK(pQuest->sStateFunctions.pCallback[0xb] == A3Q0::ScrollMessageCallback);
    CHECK(pQuest->sStateFunctions.pCallback[QUESTCALLBACK_PLAYERSTARTEDGAME] == A3Q0::PlayerStartedGameCallback);
    CHECK(pQuest->sStateFunctions.pCallback[QUESTCALLBACK_CHANGEDLEVEL] == nullptr);
    CHECK(pQuest->eFilter == QUEST_SpokeToHratli);
    CHECK(pQuest->bIsActive == 1);
    CHECK(pQuest->pStatusFilter == A3Q0::StatusFilter);
    CHECK(pQuest->pActiveFilter == A3Q0::ActiveFilter);
    REQUIRE(pQuest->pQuestSpecificData.pA3Q0 != nullptr);
    CHECK(pQuest->pQuestSpecificData.pA3Q0->bHratliSpawned == 0);
    // The scope restores the block pointer; the new block stays in the game's pool.
    (void)pKeep;
}

TEST_CASE("quests: A3Q0 Hratli coordinates are exported only once both flags are set") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    QuestScope tScope(pGame);
    D2QuestDataA3Q0Strc * pBlock = Quest(pGame, QUESTINT_SpokeToHratli)->pQuestSpecificData.pA3Q0;
    int32_t aCoords[2] = {-1, -1};
    pBlock->bHratliCoordsValid = 1;
    pBlock->bHasHratliCoords = 0;
    CHECK(A3Q1::GetHratliCoords(pGame, aCoords) == 0);
    CHECK(aCoords[0] == -1);
    pBlock->bHasHratliCoords = 1;
    pBlock->nHratliX = 5123;
    pBlock->nHratliY = 1789;
    CHECK(A3Q1::GetHratliCoords(pGame, aCoords) == 1);
    CHECK(aCoords[0] == 5123);
    CHECK(aCoords[1] == 1789);
}

TEST_CASE("quests: A3Q0 Quest39 Act III intros mark the npc spoken on its intro lines only") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "qa3Intro");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SimpleQuest3);
    REQUIRE(pQuest != nullptr);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    BYTE nCode = 0x55;
    // StatusFilter: code 0, false.
    CHECK_FALSE(Quest39::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nCode));
    CHECK(nCode == 0);

    // Asheara: row 1 for the class the asm pairs with her (0, this amazon); Cain row 0 (pair 7 = none).
    ScopedNpc tAsheara(tPlayer, kAsheara);
    ScopedNpc tCain(tPlayer, kCain3);
    ScopedNpc tHratli(tPlayer, kHratli);
    REQUIRE(tAsheara.Get() != nullptr);
    REQUIRE(tCain.Get() != nullptr);
    REQUIRE(tHratli.Get() != nullptr);
    CHECK(Gossip(Quest39::NpcActivateCallback, pQuest, tPlayer, tAsheara.Get()) == GossipStrings(pQuest, 1, kAsheara));
    CHECK(Gossip(Quest39::NpcActivateCallback, pQuest, tPlayer, tCain.Get()) == GossipStrings(pQuest, 0, kCain3));
    // Hratli is not in the switch: nothing.
    CHECK(Gossip(Quest39::NpcActivateCallback, pQuest, tPlayer, tHratli.Get()).empty());
    CHECK(Quest39::ActiveFilter(pQuest, kCain3, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(Quest39::ActiveFilter(pQuest, kAsheara, tPlayer.pUnit, pRecord, nullptr));

    // ScrollMessageCallback: each npc's intro message ids from the switch; a wrong id does nothing.
    struct Line { int16_t nNpc; uint16_t nGood; uint16_t nBad; };
    const Line aLines[] = {
        {kAlkor, 0x1f5, 0x1f7}, {kMeshif2, 0x1de, 0x1e0}, {kAsheara, 0x1ea, 0x1ec},
        {kOrmus, 0x202, 0x204}, {kNatalya, 0x1c5, 0x1c6}, {kCain3, 0x1ca, 0x1cb},
    };
    for (const Line & l : aLines) {
        CAPTURE(l.nNpc);
        D2QuestArgStrc tBad = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, l.nNpc, l.nBad);
        Quest39::ScrollMessageCallback(pQuest, &tBad);
        CHECK_FALSE(Intro::CheckIfSpokenWithNPC(tPlayer.pUnit, tPlayer.pGame, l.nNpc));
        D2QuestArgStrc tGood = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, l.nNpc, l.nGood);
        Quest39::ScrollMessageCallback(pQuest, &tGood);
        CHECK(Intro::CheckIfSpokenWithNPC(tPlayer.pUnit, tPlayer.pGame, l.nNpc));
    }
    // The second accepted id of the two-line npcs.
    D2QuestArgStrc tSecond = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kOrmus, 0x203);
    Quest39::ScrollMessageCallback(pQuest, &tSecond);
    // Spoken: no gossip, no "!".
    CHECK(Gossip(Quest39::NpcActivateCallback, pQuest, tPlayer, tCain.Get()).empty());
    CHECK_FALSE(Quest39::ActiveFilter(pQuest, kCain3, tPlayer.pUnit, pRecord, nullptr));
}

TEST_CASE("quests: A3Q0 Quest39 InitData wires the intro slot to record 42") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_SimpleQuest3);
    REQUIRE(pQuest != nullptr);
    Quest39::InitData(pQuest);
    CHECK(pQuest->sStateFunctions.pCallback[0] == Quest39::NpcActivateCallback);
    CHECK(pQuest->sStateFunctions.pCallback[0xb] == Quest39::ScrollMessageCallback);
    CHECK(pQuest->eFilter == QUEST_ActIntroduced);
    CHECK(pQuest->pQuestSpecificData.pA1Q1 == nullptr);
    CHECK(pQuest->pActiveFilter == Quest39::ActiveFilter);
}
