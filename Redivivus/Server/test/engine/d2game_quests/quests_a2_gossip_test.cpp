// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Act II gossip slots driven through their callbacks with a player in the shared game: A2Q0
// (Spoke to Jerhyn), A2Q7 and A2Q8 (the palace guards) and Quest38 (the Act II town intros). Expected
// values are the branches of the 1.14d callbacks (Source/D2Game/Quests/A2Q0.cpp, A2Q7.cpp, A2Q8.cpp,
// Quests/Quest38.cpp) and docs/quests.md "Gossip pseudo-quests and intros".
#include "Redivivus/Server/test/engine/d2game_quests/quests_a2_fixture.h"

#include "Source/D2Game/Player/PlayerIntro.h"
#include "Source/D2Game/Quests/A2Q0.h"
#include "Source/D2Game/Quests/A2Q7.h"
#include "Source/D2Game/Quests/A2Q8.h"
#include "Source/D2Game/Quests/Quests/Quest38.h"

using namespace d2game_quests_a2;

namespace {

namespace A2Q0 = D2Game::Quests::QUESTS::A2Q0;
namespace A2Q7 = D2Game::Quests::QUESTS::A2Q7;
namespace A2Q8 = D2Game::Quests::QUESTS::A2Q8;
namespace Quest38 = D2Game::Quests::QUESTS::Quest38;
namespace Intro = D2Game::PLAYER::PlayerIntro;

constexpr int16_t kJerhyn = 0xc9;
constexpr int16_t kCain2 = 0xf4;
constexpr int16_t kGuard4 = 0x179;
constexpr int16_t kGuard5 = 0x17a;

}  // namespace

TEST_CASE("quests: A2Q0 Jerhyn's first line records SpokeToJerhyn and opens the palace for the game") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa2Jerhyn");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_SpokeToJerhyn);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tJerhyn(tPlayer, kJerhyn);
    REQUIRE(tJerhyn.Get() != nullptr);

    // Not greeted: Jerhyn adds row 0 and the "!" shows (ActiveFilter true only for 0xc9).
    CHECK_FALSE(GossipStrings(pQuest, 0, kJerhyn).empty());
    CHECK(Gossip(A2Q0::NpcActivateCallback, pQuest, tPlayer, tJerhyn.Get()) == GossipStrings(pQuest, 0, kJerhyn));
    CHECK(A2Q0::ActiveFilter(pQuest, kJerhyn, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A2Q0::ActiveFilter(pQuest, kCain2, tPlayer.pUnit, pRecord, nullptr));
    uint8_t nStatus = 0x77;
    CHECK_FALSE(A2Q0::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nStatus));

    // Another Jerhyn message does nothing; 0xfd sets Completed and the game-wide JustCompleted.
    Message(A2Q0::ScrollMessageCallback, pQuest, tPlayer, kJerhyn, 0xfc);
    CHECK_FALSE(Has(pRecord, QUEST_SpokeToJerhyn, QUESTSTATE_Completed));
    ClearGameFlag(pGame, QUEST_SpokeToJerhyn, QUESTSTATE_JustCompleted);
    Message(A2Q0::ScrollMessageCallback, pQuest, tPlayer, kJerhyn, 0xfd);
    CHECK(Has(pRecord, QUEST_SpokeToJerhyn, QUESTSTATE_Completed));
    CHECK(GameFlag(pGame, QUEST_SpokeToJerhyn, QUESTSTATE_JustCompleted));

    // Greeted: no line, no "!".
    CHECK(Gossip(A2Q0::NpcActivateCallback, pQuest, tPlayer, tJerhyn.Get()).empty());
    CHECK_FALSE(A2Q0::ActiveFilter(pQuest, kJerhyn, tPlayer.pUnit, pRecord, nullptr));

    // PlayerStartedGameCallback re-fires the game's JustCompleted for a greeted player only.
    ClearGameFlag(pGame, QUEST_SpokeToJerhyn, QUESTSTATE_JustCompleted);
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, tPlayer.pUnit, nullptr);
    A2Q0::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(GameFlag(pGame, QUEST_SpokeToJerhyn, QUESTSTATE_JustCompleted));
    ClearGameFlag(pGame, QUEST_SpokeToJerhyn, QUESTSTATE_JustCompleted);
    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_SpokeToJerhyn, QUESTSTATE_Completed);
    A2Q0::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK_FALSE(GameFlag(pGame, QUEST_SpokeToJerhyn, QUESTSTATE_JustCompleted));
}

TEST_CASE("quests: A2Q0 Cain's line about Tristram plays once for a player who could not rescue him") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa2CainLine");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_SpokeToJerhyn);
    D2QuestDataA2Q0Strc * pBlock = pQuest->pQuestSpecificData.pA2Q0;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    ScopedNpc tCain(tPlayer, kCain2);
    REQUIRE(tCain.Get() != nullptr);

    // Search for Cain still open for the player: no line.
    CHECK(Gossip(A2Q0::NpcActivateCallback, pQuest, tPlayer, tCain.Get()).empty());
    // CannotComplete on The Search for Cain and not yet heard: row 1 for 0xf4.
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame);
    CHECK_FALSE(GossipStrings(pQuest, 1, kCain2).empty());
    CHECK(Gossip(A2Q0::NpcActivateCallback, pQuest, tPlayer, tCain.Get()) == GossipStrings(pQuest, 1, kCain2));

    // 0xf4 message 0x7d lists the player (A2Q0 block GUID list); another message does not.
    Message(A2Q0::ScrollMessageCallback, pQuest, tPlayer, kCain2, 0x7c);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUID, nGuid));
    Message(A2Q0::ScrollMessageCallback, pQuest, tPlayer, kCain2, 0x7d);
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUID, nGuid));
    // Heard: no line any more.
    CHECK(Gossip(A2Q0::NpcActivateCallback, pQuest, tPlayer, tCain.Get()).empty());

    // Leaving the game takes the player off the list again.
    D2QuestArgStrc tLeave = MakeArg(pGame, 10, tPlayer.pUnit, nullptr);
    A2Q0::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUID, nGuid));
}

TEST_CASE("quests: A2Q7 guard 4 gossip records the greeting and arms its one-shot cleanup") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa2Guard4");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_Act2Guard4Gossip);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tGuard(tPlayer, kGuard4);
    REQUIRE(tGuard.Get() != nullptr);

    // Not greeted, Radament untouched and live: the seeded roll picks row 0 or 1 (seed % 2).
    D2QuestDataStrc * pRada = Quest(pGame, QUESTINT_RadamentsLair);
    pRada->bIsNotIntroduction = 1;
    ClearGameFlag(pGame, QUEST_RadamentsLair, QUESTSTATE_JustCompleted);
    CHECK(IsOneOfRows(Gossip(A2Q7::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()), pQuest, {0, 1}, kGuard4));
    CHECK(A2Q7::ActiveFilter(pQuest, kGuard4, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A2Q7::ActiveFilter(pQuest, kGuard5, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A2Q7::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, nullptr));
    // Radament closed for the game (not introduced): rows 2..4.
    pRada->bIsNotIntroduction = 0;
    CHECK(IsOneOfRows(Gossip(A2Q7::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()), pQuest, {2, 3, 4}, kGuard4));
    pRada->bIsNotIntroduction = 1;
    // Radament done by someone in this game: rows 2..4.
    Q::SetQuestRecordState(pGame, QUEST_RadamentsLair, QUESTSTATE_JustCompleted);
    CHECK(IsOneOfRows(Gossip(A2Q7::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()), pQuest, {2, 3, 4}, kGuard4));
    ClearGameFlag(pGame, QUEST_RadamentsLair, QUESTSTATE_JustCompleted);

    // Messages of another npc are ignored; 0x3b sets JustCompleted and hooks slot 2.
    pQuest->sStateFunctions.fpQuestStateHandler[2] = nullptr;
    Message(A2Q7::ScrollMessageCallback, pQuest, tPlayer, kGuard5, 0x3b);
    CHECK_FALSE(Has(pRecord, QUEST_Act2Guard4Gossip, QUESTSTATE_JustCompleted));
    Message(A2Q7::ScrollMessageCallback, pQuest, tPlayer, kGuard4, 0x3b);
    CHECK(Has(pRecord, QUEST_Act2Guard4Gossip, QUESTSTATE_JustCompleted));
    CHECK_FALSE(Has(pRecord, QUEST_Act2Guard4Gossip, QUESTSTATE_Completed));
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == A2Q7::NpcDeactivateCallback);
    // JustCompleted greeted: no "!" until Radament is done, then rows 2..4.
    CHECK_FALSE(A2Q7::ActiveFilter(pQuest, kGuard4, tPlayer.pUnit, pRecord, nullptr));
    CHECK(IsOneOfRows(Gossip(A2Q7::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()), pQuest, {2, 3, 4}, kGuard4));
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_JustCompleted);
    CHECK(A2Q7::ActiveFilter(pQuest, kGuard4, tPlayer.pUnit, pRecord, nullptr));
    CHECK(IsOneOfRows(Gossip(A2Q7::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()), pQuest, {2, 3, 4}, kGuard4));
    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_RadamentsLair, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits);
    CHECK(IsOneOfRows(Gossip(A2Q7::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()), pQuest, {2, 3, 4}, kGuard4));
    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed);
    CHECK(IsOneOfRows(Gossip(A2Q7::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()), pQuest, {2, 3, 4}, kGuard4));

    // Any other guard-4 message sets Completed; Completed always rolls rows 2..4 and never shows "!".
    Message(A2Q7::ScrollMessageCallback, pQuest, tPlayer, kGuard4, 0x40);
    CHECK(Has(pRecord, QUEST_Act2Guard4Gossip, QUESTSTATE_Completed));
    CHECK_FALSE(A2Q7::ActiveFilter(pQuest, kGuard4, tPlayer.pUnit, pRecord, nullptr));
    CHECK(IsOneOfRows(Gossip(A2Q7::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()), pQuest, {2, 3, 4}, kGuard4));

    // NpcDeactivateCallback: only guard 4 with bGossipAwaits clears the flag and unhooks slot 2.
    pQuest->pQuestSpecificData.pA2Q7->bGossipAwaits = 1;
    ScopedNpc tOther(tPlayer, kGuard5);
    REQUIRE(tOther.Get() != nullptr);
    D2QuestArgStrc tWrong = MakeArg(pGame, 2, tPlayer.pUnit, tOther.Get());
    A2Q7::NpcDeactivateCallback(pQuest, &tWrong);
    CHECK(pQuest->pQuestSpecificData.pA2Q7->bGossipAwaits == 1);
    D2QuestArgStrc tDeact = MakeArg(pGame, 2, tPlayer.pUnit, tGuard.Get());
    A2Q7::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->pQuestSpecificData.pA2Q7->bGossipAwaits == 0);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);
    // Event 8 is an empty stub.
    D2QuestArgStrc tKill = MakeArg(pGame, 8, tPlayer.pUnit, tGuard.Get());
    A2Q7::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == 0);
}

TEST_CASE("quests: A2Q7 Seven Tombs predicates read the live stage and the Tyrael placement flags") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "qa2TombPred");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pTombs = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pTombs->pQuestSpecificData.pA2Q6;

    // Introduced: AtState1 only at stage 1, Progressed false at 0/1, LessThanState4 false below 4.
    pTombs->bIsNotIntroduction = 1;
    pTombs->nStateFlag = 1;
    CHECK(A2Q7::IsSevenTombsAtState1(pGame) == 1);
    CHECK_FALSE(A2Q7::IsSevenTombsProgressed(pGame));
    CHECK_FALSE(A2Q7::IsSevenTombsLessThanState4(pGame));
    pTombs->nStateFlag = 0;
    CHECK(A2Q7::IsSevenTombsAtState1(pGame) == 0);
    CHECK_FALSE(A2Q7::IsSevenTombsProgressed(pGame));
    pTombs->nStateFlag = 4;
    CHECK(A2Q7::IsSevenTombsAtState1(pGame) == 0);
    CHECK(A2Q7::IsSevenTombsProgressed(pGame));
    CHECK(A2Q7::IsSevenTombsLessThanState4(pGame));
    // Closed for the game: AtState1 0, the other two 1.
    pTombs->bIsNotIntroduction = 0;
    pTombs->nStateFlag = 1;
    CHECK(A2Q7::IsSevenTombsAtState1(pGame) == 0);
    CHECK(A2Q7::IsSevenTombsProgressed(pGame));
    CHECK(A2Q7::IsSevenTombsLessThanState4(pGame));

    // GetPortalCreatedFlag: 1 when closed, else the block's bPortalCreated.
    D2QuestArgStrc tArg = MakeArg(pGame, 0, tPlayer.pUnit, nullptr);
    CHECK(A2Q7::GetPortalCreatedFlag(&tArg) == 1);
    pTombs->bIsNotIntroduction = 1;
    pBlock->bPortalCreated = 0;
    CHECK(A2Q7::GetPortalCreatedFlag(&tArg) == 0);
    pBlock->bPortalCreated = 1;
    CHECK(A2Q7::GetPortalCreatedFlag(&tArg) == 1);

    // SetTyraelState: sets bIzualLocationSet with status 8 (single player) or 9, clears it with a
    // non-zero argument, and does nothing once the staff is inserted or the quest is closed.
    pBlock->bStaffInserted = 0;
    pBlock->bIzualLocationSet = 0;
    A2Q7::SetTyraelState(pTombs, 0);
    CHECK(pBlock->bIzualLocationSet == 1);
    CHECK(pBlock->nStatusCode == (pGame->nGameType == SGAMETYPE_SINGLEPLAYER ? 8 : 9));
    A2Q7::SetTyraelState(pTombs, 1);
    CHECK(pBlock->bIzualLocationSet == 0);
    pBlock->bStaffInserted = 1;
    A2Q7::SetTyraelState(pTombs, 0);
    CHECK(pBlock->bIzualLocationSet == 0);
    pBlock->bStaffInserted = 0;
    pTombs->bIsNotIntroduction = 0;
    A2Q7::SetTyraelState(pTombs, 0);
    CHECK(pBlock->bIzualLocationSet == 0);

    // IsNpcStationary: 1 once a completed player joined; 0 with neither flag; with the spawn lock it
    // scans the units and any one closer than 0xc to the anchor (the anchor itself) blocks it.
    ScopedNpc tNpc(tPlayer, 0xb0);
    REQUIRE(tNpc.Get() != nullptr);
    pBlock->bCompletedPlayerJoined = 1;
    CHECK(A2Q7::IsNpcStationary(pGame, tNpc.Get()) == 1);
    pBlock->bCompletedPlayerJoined = 0;
    pBlock->bTyraelPortalSpawnLock = 0;
    CHECK(A2Q7::IsNpcStationary(pGame, tNpc.Get()) == 0);
    pBlock->bTyraelPortalSpawnLock = 1;
    CHECK(A2Q7::IsNpcStationary(pGame, tNpc.Get()) == 0);
    CHECK(pBlock->bTyraelSpawnSpotOccupied);
    CHECK(pBlock->pTyraelSpawnAnchor == tNpc.Get());
    // CheckUnitDistanceToTyrael directly: the player 3 tiles off is inside 0xc.
    pBlock->bTyraelSpawnSpotOccupied = false;
    A2Q7::CheckUnitDistanceToTyrael(pGame, tPlayer.pUnit, pBlock);
    CHECK(pBlock->bTyraelSpawnSpotOccupied);

    // GetTyraelSpawnCoords only works while the portal spawn is in progress.
    pBlock->bPortalSpawnInProgress = 0;
    POINT tPoint = {0, 0};
    D2RoomStrc * pRoom = nullptr;
    CHECK(A2Q7::GetTyraelSpawnCoords(pGame, &tPoint, &pRoom) == 0);
    CHECK(pRoom == nullptr);
}

TEST_CASE("quests: A2Q8 guard 5 gossips only between Tainted Sun and Duriel") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "qa2Guard5");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_Act2Guard5Gossip);
    D2QuestDataStrc * pTombs = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataStrc * pSun = Quest(pGame, QUESTINT_TheTaintedSun);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tGuard(tPlayer, kGuard5);
    REQUIRE(tGuard.Get() != nullptr);
    CHECK_FALSE(GossipStrings(pQuest, 0, kGuard5).empty());

    // Seven Tombs not started (closed): silent.
    pTombs->bIsNotIntroduction = 0;
    CHECK(Gossip(A2Q8::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()).empty());
    CHECK_FALSE(A2Q8::ActiveFilter(pQuest, kGuard5, tPlayer.pUnit, pRecord, nullptr));
    // Seven Tombs live at stage 1, Tainted Sun still running (stage 2): silent.
    pTombs->bIsNotIntroduction = 1;
    pTombs->nStateFlag = 1;
    pSun->bIsNotIntroduction = 1;
    pSun->nStateFlag = 2;
    CHECK(Gossip(A2Q8::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()).empty());
    // Tainted Sun past stage 4: row 0.
    pSun->nStateFlag = 4;
    CHECK(Gossip(A2Q8::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()) == GossipStrings(pQuest, 0, kGuard5));
    // Tainted Sun closed counts as done too.
    pSun->bIsNotIntroduction = 0;
    pSun->nStateFlag = 2;
    CHECK(Gossip(A2Q8::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()) == GossipStrings(pQuest, 0, kGuard5));
    // Another npc never.
    ScopedNpc tOther(tPlayer, kGuard4);
    REQUIRE(tOther.Get() != nullptr);
    CHECK(Gossip(A2Q8::NpcActivateCallback, pQuest, tPlayer, tOther.Get()).empty());

    // ActiveFilter wants the game's Tainted Sun JustCompleted.
    ClearGameFlag(pGame, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted);
    CHECK_FALSE(A2Q8::ActiveFilter(pQuest, kGuard5, tPlayer.pUnit, pRecord, nullptr));
    Q::SetQuestRecordState(pGame, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted);
    CHECK(A2Q8::ActiveFilter(pQuest, kGuard5, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A2Q8::ActiveFilter(pQuest, kGuard4, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A2Q8::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, nullptr));

    // Seven Tombs reward waiting or completed: silent.
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_RewardAwaits);
    CHECK(Gossip(A2Q8::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()).empty());
    CHECK_FALSE(A2Q8::ActiveFilter(pQuest, kGuard5, tPlayer.pUnit, pRecord, nullptr));
    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_TheSevenTombs, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    CHECK(Gossip(A2Q8::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()).empty());
    CHECK_FALSE(A2Q8::ActiveFilter(pQuest, kGuard5, tPlayer.pUnit, pRecord, nullptr));

    // Message 0x12f of guard 5 records Completed; other messages or npcs do not.
    Message(A2Q8::ScrollMessageCallback, pQuest, tPlayer, kGuard5, 0x12e);
    Message(A2Q8::ScrollMessageCallback, pQuest, tPlayer, kGuard4, 0x12f);
    CHECK_FALSE(Has(pRecord, QUEST_Act2Guard5Gossip, QUESTSTATE_Completed));
    Message(A2Q8::ScrollMessageCallback, pQuest, tPlayer, kGuard5, 0x12f);
    CHECK(Has(pRecord, QUEST_Act2Guard5Gossip, QUESTSTATE_Completed));
}

TEST_CASE("quests: Quest38 Act II intros pick the class line and mark the npc met") {
    ENGINE_TEST_REQUIRE_DATA();
    // A paladin (class 3): Fara's line 1 is the paladin one (Quest38 NpcActivateCallback class map).
    TestPlayer tPlayer(3, "qa2Intro");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_SimpleQuest2);
    REQUIRE(pQuest != nullptr);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    uint8_t nStatus = 0x77;
    CHECK_FALSE(Quest38::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nStatus));
    CHECK(nStatus == 0);
    CHECK_FALSE(Quest38::ActiveFilter(pQuest, MonsterUnitFara, tPlayer.pUnit, pRecord, nullptr));

    // npc, expected class, the two messages that mark it met (the second 0 when only one does).
    struct Row {
        int nNpc;
        int nClass;
        uint16_t nMsgA;
        uint16_t nMsgB;
    };
    const Row aRows[] = {
        {MonsterUnitElzix, 2, 0xcc, 0xcb},   {MonsterUnitGeglash, 4, 0xe7, 0xe6}, {MonsterUnitMeshif, 0, 0xf2, 0xf1},
        {MonsterUnitFara, 3, 0x108, 0x107},  {MonsterUnitDrognan, 1, 0x11e, 0x11d}, {MonsterUnitGreiz, 7, 0xbe, 0},
        {MonsterUnitWarrivAct2, 7, 0xd7, 0}, {MonsterUnitLysander, 7, 0x112, 0},
    };
    for (const Row & r : aRows) {
        CAPTURE(r.nNpc);
        ScopedNpc tNpc(tPlayer, r.nNpc);
        REQUIRE(tNpc.Get() != nullptr);
        REQUIRE_FALSE(Intro::CheckIfSpokenWithNPC(tPlayer.pUnit, pGame, r.nNpc));
        const int nRow = r.nClass == 3 ? 1 : 0;
        CHECK_FALSE(GossipStrings(pQuest, nRow, r.nNpc).empty());
        CHECK(Gossip(Quest38::NpcActivateCallback, pQuest, tPlayer, tNpc.Get()) == GossipStrings(pQuest, nRow, r.nNpc));
        // A message that is not the intro leaves it unmet.
        Message(Quest38::ScrollMessageCallback, pQuest, tPlayer, (int16_t)r.nNpc, 0x1ff);
        CHECK_FALSE(Intro::CheckIfSpokenWithNPC(tPlayer.pUnit, pGame, r.nNpc));
        Message(Quest38::ScrollMessageCallback, pQuest, tPlayer, (int16_t)r.nNpc, r.nMsgA);
        CHECK(Intro::CheckIfSpokenWithNPC(tPlayer.pUnit, pGame, r.nNpc));
        CHECK(Gossip(Quest38::NpcActivateCallback, pQuest, tPlayer, tNpc.Get()).empty());
    }
    // The second intro message of the two-line npcs marks a fresh player too.
    TestPlayer tOther(0, "qa2Intro2", tPlayer);
    REQUIRE(tOther.Ok());
    for (const Row & r : aRows) {
        if (r.nMsgB) {
            CAPTURE(r.nNpc);
            Message(Quest38::ScrollMessageCallback, pQuest, tOther, (int16_t)r.nNpc, r.nMsgB);
            CHECK(Intro::CheckIfSpokenWithNPC(tOther.pUnit, pGame, r.nNpc));
        }
    }
    // An npc outside the list adds nothing.
    ScopedNpc tAtma(tOther, MonsterUnitAtma);
    REQUIRE(tAtma.Get() != nullptr);
    CHECK(Gossip(Quest38::NpcActivateCallback, pQuest, tOther, tAtma.Get()).empty());
    Message(Quest38::ScrollMessageCallback, pQuest, tOther, MonsterUnitAtma, 0xcc);
    CHECK_FALSE(Intro::CheckIfSpokenWithNPC(tOther.pUnit, pGame, MonsterUnitAtma));
}
