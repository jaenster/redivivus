// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q6 The Guardian (Source/D2Game/Quests/A3Q6.cpp): Ormus's charge, the Durance journal steps,
// Mephisto's death (completion, soulstones, the bridge and the hell gate), Mephisto's approach timer
// and the rejoin restore, driven through their callbacks with players in the shared game. Expected
// values are the branches of the 1.14d callbacks and docs/quests.md (record 22, internal 20; Ormus
// 0xff; levels 0x62 Durance 1 .. 0x66 Durance 3; soulstone "mss ").
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Game/Monster/Create.h"
#include "Source/D2Game/Quests/A3Q6.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q6 = D2Game::Quests::QUESTS::A3Q6;

D2QuestDataStrc * Guardian(TestPlayer & tPlayer) {
    return Quest(tPlayer.pGame, QUESTINT_TheGuardian);
}

void ClearGuardianHooks(D2QuestDataStrc * pQuest) {
    pQuest->sStateFunctions.fpQuestStateHandler[2] = nullptr;
}

}  // namespace

TEST_CASE("quests: A3Q6 temple gates, the active filter and the completion notify") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3GuardFilter");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Guardian(tPlayer);
    D2QuestDataStrc * pTemple = Quest(tPlayer.pGame, QUESTINT_TheBlackenedTemple);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    // IsBlackenedTempleNotDone / CheckDuranceOfHateLevel2 read the temple's +0x0C (bOrbSmashed);
    // outside Durance 2 the latter answers the same.
    pTemple->pQuestSpecificData.pA3Q5->bOrbSmashed = false;
    CHECK(A3Q6::IsBlackenedTempleNotDone(tPlayer.pGame) == 1);
    CHECK(A3Q6::CheckDuranceOfHateLevel2(tPlayer.pGame, tPlayer.pUnit) == 1);
    pTemple->pQuestSpecificData.pA3Q5->bOrbSmashed = true;
    CHECK(A3Q6::IsBlackenedTempleNotDone(tPlayer.pGame) == 0);
    CHECK(A3Q6::CheckDuranceOfHateLevel2(tPlayer.pGame, tPlayer.pUnit) == 0);

    auto Active = [&](int nNpc) { return A3Q6::ActiveFilter(pQuest, nNpc, tPlayer.pUnit, pRecord, nullptr); };
    // Ormus at state 1 is active; otherwise the record's Step0x11 (Mephisto dead, not yet told).
    pQuest->nStateFlag = 1;
    CHECK(Active(kOrmus));
    CHECK_FALSE(Active(kCain3));
    pQuest->nStateFlag = 2;
    CHECK_FALSE(Active(kOrmus));
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11);
    CHECK(Active(kCain3));
    Unset(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11);
    pQuest->nStateFlag = 1;
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Completed);
    CHECK_FALSE(Active(kOrmus));
    ClearSlot(pRecord, QUEST_TheGuardian);

    // PlayerNotifyCompleted: open -> 0x5D for internal 0x14; Completed with nothing pending -> none.
    tPlayer.Drain();
    A3Q6::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(HasQuestState(tPlayer.Drain(), QUESTINT_TheGuardian));
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Completed);
    A3Q6::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(HasQuestState(tPlayer.Drain(), QUESTINT_TheGuardian));
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_CannotCompleteQuestInGame);
    A3Q6::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(HasQuestState(tPlayer.Drain(), QUESTINT_TheGuardian));
    ClearSlot(pRecord, QUEST_TheGuardian);
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_FinishedInPreviousGame);
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_JustCompleted);
    A3Q6::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(HasQuestState(tPlayer.Drain(), QUESTINT_TheGuardian));
    ClearSlot(pRecord, QUEST_TheGuardian);
}

TEST_CASE("quests: A3Q6 gossip rows follow Step0x11, completion and the state table") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3GuardGossip");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Guardian(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tOrmus(tPlayer, kOrmus);
    REQUIRE(tOrmus.Get() != nullptr);
    auto Talk = [&]() { return Gossip(A3Q6::NpcActivateCallback, pQuest, tPlayer, tOrmus.Get()); };
    auto Rows = [&](int nRow) { return GossipStrings(pQuest, nRow, kOrmus); };
    // gdwQ20QuestStateMessages = {-1, 0, 1, 2, 3, 4, 5, 6}: state 0 nothing, 1..5 rows 0..4.
    pQuest->nStateFlag = 0;
    CHECK(Talk().empty());
    for (int nState = 1; nState <= 5; ++nState) {
        pQuest->nStateFlag = (uint8_t)nState;
        CHECK(Talk() == Rows(nState - 1));
    }
    // State 6+: row 6 only with the record's JustCompleted.
    pQuest->nStateFlag = 6;
    CHECK(Talk().empty());
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_JustCompleted);
    CHECK(Talk() == Rows(6));
    // Step0x11: row 5.
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11);
    CHECK(Talk() == Rows(5));
    Unset(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11);
    // Completed: row 6 for a listed participant only.
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Completed);
    CHECK(Talk().empty());
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    CHECK(Talk() == Rows(6));
    ClearSlot(pRecord, QUEST_TheGuardian);
}

TEST_CASE("quests: A3Q6 Ormus's charge, the deactivate and the Durance level journal") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3GuardOrmus");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Guardian(tPlayer);
    D2QuestDataA3Q6Strc * pBlock = pQuest->pQuestSpecificData.pA3Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tOrmus(tPlayer, kOrmus);
    REQUIRE(tOrmus.Get() != nullptr);
    memset(pBlock, 0, sizeof(*pBlock));
    ClearGuardianHooks(pQuest);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;

    // SequenceFilter: introduced at state 0 -> state 1 and slot 2 hooked; always true.
    CHECK(A3Q6::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == A3Q6::NpcDeactivateCallback);
    pQuest->nStateFlag = 0;
    ClearGuardianHooks(pQuest);
    // Entering Durance 1 (0x62) does the same.
    D2QuestArgStrc tDurance1 = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x61, 0x62);
    A3Q6::ChangedLevelCallback(pQuest, &tDurance1);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == A3Q6::NpcDeactivateCallback);

    // Ormus 0x274 without Lam Esen's game flag: state 3 (a3q6.cpp:0x1d3), accepted.
    D2QuestArgStrc tCharge = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kOrmus, 0x274);
    tCharge.pTarget = tOrmus.Get();
    A3Q6::ScrollMessageCallback(pQuest, &tCharge);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pBlock->bAcceptedQuest == 1);
    Q::SetQuestRecordState(tPlayer.pGame, QUEST_LamEsensTome, QUESTSTATE_JustCompleted);
    A3Q6::ScrollMessageCallback(pQuest, &tCharge);
    CHECK(pQuest->nStateFlag == 2);
    // Any other line outside 0x291..0x297: nothing.
    D2QuestArgStrc tOther = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kOrmus, 0x290);
    tOther.pTarget = tOrmus.Get();
    A3Q6::ScrollMessageCallback(pQuest, &tOther);
    CHECK(pQuest->nStateFlag == 2);

    // NpcDeactivate: another npc nothing; Ormus with the accepted flag -> journal 2, flag and slot cleared.
    D2QuestArgStrc tDeact = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tPlayer.pUnit);
    A3Q6::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pBlock->bAcceptedQuest == 1);
    tDeact.pTarget = tOrmus.Get();
    A3Q6::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pBlock->bAcceptedQuest == 0);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);
    A3Q6::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 2);

    // Leaving the docks at state 2: unlisted, journal already 2, Lam Esen's flag -> state 4 (0x16c);
    // the resync writes Step0x04 (state 4 after journal 2).
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    D2QuestArgStrc tLeave = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x4b, 0x4c);
    A3Q6::ChangedLevelCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    CHECK(pQuest->nStateFlag == 4);
    CHECK(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x04));
    // State 3, journal 1, no Lam Esen flag: journal 2 broadcast, state 5 (0x170), Step0x07.
    Unset(tPlayer.pGame->pQuestControl->pQuestFlags, QUEST_LamEsensTome, QUESTSTATE_JustCompleted);
    pQuest->nStateFlag = 3;
    pQuest->nStateFlagPrev = 1;
    A3Q6::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x07));
    // Completed or Step0x11: nothing past the unlisting.
    pQuest->nStateFlag = 3;
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11);
    A3Q6::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    Unset(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11);
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Completed);
    A3Q6::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    // Completed (without Step0x11): Ormus's line is ignored.
    A3Q6::ScrollMessageCallback(pQuest, &tCharge);
    CHECK(pQuest->nStateFlag == 3);
    ClearSlot(pRecord, QUEST_TheGuardian);

    // Durance 2 (100): journal 2 -> 3 broadcast; state 1 -> 5 (0x194) without Lam Esen's flag.
    D2QuestArgStrc tDurance2 = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x63, 100);
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 2;
    A3Q6::ChangedLevelCallback(pQuest, &tDurance2);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(pQuest->nStateFlag == 5);
    // Journal 0 -> 3 too; state 1 with Lam Esen's flag -> 4 (400).
    Q::SetQuestRecordState(tPlayer.pGame, QUEST_LamEsensTome, QUESTSTATE_JustCompleted);
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    A3Q6::ChangedLevelCallback(pQuest, &tDurance2);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(pQuest->nStateFlag == 4);
    // Journal 3, state 4: nothing to change.
    A3Q6::ChangedLevelCallback(pQuest, &tDurance2);
    CHECK(pQuest->nStateFlagPrev == 3);
    // Durance 3 (0x66): journal 4 broadcast; state 2 -> 4 with the flag (0x1aa), 5 without (0x1ae).
    D2QuestArgStrc tDurance3 = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 100, 0x66);
    pQuest->nStateFlag = 2;
    A3Q6::ChangedLevelCallback(pQuest, &tDurance3);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(pQuest->nStateFlag == 4);
    Unset(tPlayer.pGame->pQuestControl->pQuestFlags, QUEST_LamEsensTome, QUESTSTATE_JustCompleted);
    pQuest->nStateFlag = 2;
    A3Q6::ChangedLevelCallback(pQuest, &tDurance3);
    CHECK(pQuest->nStateFlag == 5);
    pQuest->nStateFlag = 4;
    A3Q6::ChangedLevelCallback(pQuest, &tDurance3);
    CHECK(pQuest->nStateFlag == 4);
    ClearSlot(pRecord, QUEST_TheGuardian);
}

TEST_CASE("quests: A3Q6 the journal resync writes one step per state and journal pair") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3GuardSteps");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Guardian(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    struct Row {
        int nState;
        int nPrev;
        eD2QuestState eStep;
    };
    // a3q6.cpp PlayerUpdateGuardianSteps: 2 -> Step0x02, 3 -> Step0x03, 4 after journal 2/3/4 ->
    // Step0x04/05/06, 5 after journal 2/3/4 -> Step0x07/08/09.
    const Row aRows[] = {
        {2, 0, QUESTSTATE_Step0x02}, {3, 0, QUESTSTATE_Step0x03}, {4, 2, QUESTSTATE_Step0x04},
        {4, 3, QUESTSTATE_Step0x05}, {4, 4, QUESTSTATE_Step0x06}, {5, 2, QUESTSTATE_Step0x07},
        {5, 3, QUESTSTATE_Step0x08}, {5, 4, QUESTSTATE_Step0x09},
    };
    for (const Row & r : aRows) {
        ClearSlot(pRecord, QUEST_TheGuardian);
        pQuest->nStateFlag = (uint8_t)r.nState;
        pQuest->nStateFlagPrev = (uint8_t)r.nPrev;
        A3Q6::PlayerUpdateGuardianSteps(tPlayer.pGame, tPlayer.pUnit, nullptr);
        CHECK(Has(pRecord, QUEST_TheGuardian, r.eStep));
    }
    // State 4 or 5 after another journal, or another state: nothing written.
    for (int nState : {4, 5, 6}) {
        ClearSlot(pRecord, QUEST_TheGuardian);
        pQuest->nStateFlag = (uint8_t)nState;
        pQuest->nStateFlagPrev = 1;
        A3Q6::PlayerUpdateGuardianSteps(tPlayer.pGame, tPlayer.pUnit, nullptr);
        CHECK_FALSE(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x04));
        CHECK_FALSE(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x07));
    }
    // Completed or Step0x11: skipped.
    pQuest->nStateFlag = 2;
    ClearSlot(pRecord, QUEST_TheGuardian);
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Completed);
    A3Q6::PlayerUpdateGuardianSteps(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x02));
    ClearSlot(pRecord, QUEST_TheGuardian);
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11);
    A3Q6::PlayerUpdateGuardianSteps(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x02));
    ClearSlot(pRecord, QUEST_TheGuardian);
}

TEST_CASE("quests: A3Q6 Mephisto's death completes, drops soulstones and opens the bridge") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3GuardKill");
    TestPlayer tMate(0, "qa3GuardMate");
    REQUIRE(tPlayer.Ok());
    REQUIRE(tMate.Ok());
    REQUIRE(ToKurast(tPlayer));
    ScopedParty tParty(tPlayer, tMate);
    REQUIRE(tParty.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Guardian(tPlayer);
    D2QuestDataA3Q6Strc * pBlock = pQuest->pQuestSpecificData.pA3Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pMate = Record(tMate);
    const std::vector<uint32_t> aItems = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM);
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 5;
    pQuest->nStateFlagPrev = 4;
    ScopedNpc tBoss(tPlayer, kAlkor);
    REQUIRE(tBoss.Get() != nullptr);
    ScopedObject tGate(tPlayer, 193, 2, 2);
    REQUIRE(tGate.Get() != nullptr);
    // InitFuncHellGatePortal outside the Outer Steppes: kept as +0x04, mode = approach mode (0).
    D2ObjectInitFnArg tInit = MakeInitArg(tPlayer, tGate.Get());
    tInit.pRoom = D2Common::Units::UnitGetRoom(tGate.Get());
    A3Q6::InitFuncHellGatePortal(&tInit);
    CHECK(pBlock->bBridgeObjectValid);
    CHECK(pBlock->nBridgeObjectGUID == UnitGetId(tGate.Get()));
    CHECK(UnitGetMode(tGate.Get()) == 0);

    D2QuestArgStrc tKill = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, tBoss.Get());
    A3Q6::MonsterKilledCallback(pQuest, &tKill);
    // State 6 (0x26c), slot 10 hooked; the killer counted and completed (JustCompleted, Completed,
    // Step0x11); the Act I mate is not in Act III, so CannotComplete; the timer started; the game's
    // JustCompleted; the gate mode 1; approach mode 2; one soulstone per counted player.
    CHECK(pQuest->nStateFlag == 6);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[10] == A3Q6::PlayerLeavesGameCallback);
    CHECK(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11));
    CHECK(pBlock->nPlayerCount == 1);
    CHECK(Has(pMate, QUEST_TheGuardian, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(pBlock->bQuestTimerActive);
    CHECK(GameFlag(tPlayer.pGame, QUEST_TheGuardian, QUESTSTATE_JustCompleted));
    CHECK(UnitGetMode(tGate.Get()) == 1);
    CHECK(pBlock->nMephistoApproachMode == 2);
    CHECK(pBlock->nMephistoSoulstoneCount == 1);
    CHECK(pBlock->bMephistoSoulstoneDropped);
    CHECK(D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aItems) == 1);
    // QuestUpdate (the 0xc-tick timer): journal 4 broadcast, timer flag cleared, keeps it (1).
    pQuest->nStateFlagPrev = 0;
    CHECK(A3Q6::QuestUpdate(tPlayer.pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK_FALSE(pBlock->bQuestTimerActive);
    CHECK(A3Q6::QuestUpdate(tPlayer.pGame, pQuest) == 1);

    // A second kill by the completed killer, not introduced: no new credit; the stale gate GUID
    // finds nothing; one more soulstone for the count.
    pQuest->bIsNotIntroduction = 0;
    pBlock->nBridgeObjectGUID = 0x7ffffff0;
    A3Q6::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->nPlayerCount == 1);
    CHECK(pBlock->nMephistoSoulstoneCount == 2);
    CHECK(D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aItems) == 1);
    // Introduced again, timer already running, the killer completed: credit skipped.
    pQuest->bIsNotIntroduction = 1;
    pBlock->bQuestTimerActive = true;
    pBlock->bBridgeObjectValid = false;
    A3Q6::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->nPlayerCount == 1);
    D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aItems);

    // The party helpers on their own: an Act III member gets the completion and a count; the Act I
    // mate is left; a completed one is skipped. JustCompleted in a party fans out.
    ClearSlot(pRecord, QUEST_TheGuardian);
    ClearSlot(pMate, QUEST_TheGuardian);
    pBlock->nPlayerCount = 0;
    A3Q6::PartyMemberSetCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Completed));
    CHECK(pBlock->nPlayerCount == 1);
    A3Q6::PartyMemberSetCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nPlayerCount == 1);
    A3Q6::PartyMemberSetCompleted(tPlayer.pGame, tMate.pUnit, nullptr);
    CHECK_FALSE(Has(pMate, QUEST_TheGuardian, QUESTSTATE_Completed));
    A3Q6::PropagateCompletionToParty(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pMate, QUEST_TheGuardian, QUESTSTATE_Completed));
    A3Q6::PartyMemberSetCannotComplete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(A3Q6::PartyMemberPlayCompleteSound(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(A3Q6::PartyMemberPlayCompleteSound(tPlayer.pGame, tMate.pUnit, nullptr) == 0);
    // PlayerCheckDuranceLevel3Complete: outside Durance 3, or completed, nothing.
    ClearSlot(pRecord, QUEST_TheGuardian);
    A3Q6::PlayerCheckDuranceLevel3Complete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Completed));

    // Cain's (any npc's) 0x291..0x297 with Step0x11 and JustCompleted: journal 0xd, state 7 (0x1e7),
    // Step0x11 cleared, the player listed.
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11);
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Completed);
    ScopedNpc tCain(tPlayer, kCain3);
    REQUIRE(tCain.Get() != nullptr);
    for (uint16_t nMsg = 0x291; nMsg <= 0x297; ++nMsg) {
        D2QuestArgStrc tTell = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCain3, nMsg);
        tTell.pTarget = tCain.Get();
        pQuest->nStateFlag = 6;
        Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11);
        A3Q6::ScrollMessageCallback(pQuest, &tTell);
        CHECK(pQuest->nStateFlag == 7);
        CHECK_FALSE(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11));
    }
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    // Without Step0x11 (and not Completed): only the gossip packet.
    ClearSlot(pRecord, QUEST_TheGuardian);
    pQuest->nStateFlag = 6;
    D2QuestArgStrc tTell = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCain3, 0x291);
    tTell.pTarget = tCain.Get();
    A3Q6::ScrollMessageCallback(pQuest, &tTell);
    CHECK(pQuest->nStateFlag == 6);
    // Step0x11 without JustCompleted: Step0x11 cleared, no state change.
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11);
    A3Q6::ScrollMessageCallback(pQuest, &tTell);
    CHECK(pQuest->nStateFlag == 6);
    CHECK_FALSE(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11));
    ClearSlot(pRecord, QUEST_TheGuardian);
    ClearSlot(pMate, QUEST_TheGuardian);
}

TEST_CASE("quests: A3Q6 Durance 3 completes on arrival and the bridge keeps Mephisto's mode") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3GuardDurance");
    REQUIRE(tPlayer.Ok());
    REQUIRE(WarpToLevel(tPlayer, LEVEL_DuranceOfHateLevel3));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Guardian(tPlayer);
    D2QuestDataA3Q6Strc * pBlock = pQuest->pQuestSpecificData.pA3Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    memset(pBlock, 0, sizeof(*pBlock));
    // In Durance 3 without the quest: JustCompleted, Completed, Step0x11, counted.
    A3Q6::PlayerCheckDuranceLevel3Complete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11));
    CHECK(pBlock->nPlayerCount == 1);
    // Step0x11 already (not Completed): no second count.
    Unset(pRecord, QUEST_TheGuardian, QUESTSTATE_Completed);
    A3Q6::PlayerCheckDuranceLevel3Complete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nPlayerCount == 1);
    ClearSlot(pRecord, QUEST_TheGuardian);

    // InitFuncMephistoBridge: kept as +0x08, given Mephisto's anim mode, re-armed unless it is 2.
    ScopedObject tBridge(tPlayer, 193, 2, 2);
    REQUIRE(tBridge.Get() != nullptr);
    D2ObjectInitFnArg tInit = MakeInitArg(tPlayer, tBridge.Get());
    pBlock->nMephistoAnimMode = 0;
    A3Q6::InitFuncMephistoBridge(&tInit);
    CHECK(pBlock->bBridge2Valid);
    CHECK(pBlock->nBridge2ObjectGUID == (int32_t)UnitGetId(tBridge.Get()));
    CHECK(UnitGetMode(tBridge.Get()) == 0);
    pBlock->nMephistoAnimMode = 2;
    A3Q6::InitFuncMephistoBridge(&tInit);
    CHECK(UnitGetMode(tBridge.Get()) == 2);
}

TEST_CASE("quests: A3Q6 Mephisto's approach timer walks him toward a near player") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3GuardApproach");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Guardian(tPlayer);
    D2QuestDataA3Q6Strc * pBlock = pQuest->pQuestSpecificData.pA3Q6;
    memset(pBlock, 0, sizeof(*pBlock));
    // A monster on the player's own tile area, in the player's room (the loop scans that room only).
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    D2UnitStrc * pMeph = D2Game::Monster::Create::SpawnMonsterAtRoomPosSimple(
        tPlayer.pGame, pRoom, D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit),
        D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit), kAlkor, eD2MonsterAnimMode_ns::Neutral, 0);
    REQUIRE(pMeph != nullptr);
    REQUIRE(D2Common::Units::UnitGetRoom(pMeph) == pRoom);
    // Approach mode not 2: only re-armed.
    A3Q6::TimerCallbackMephistoApproach(pQuest, pMeph);
    CHECK(UnitGetMode(pMeph) == eD2MonsterAnimMode_ns::Neutral);
    CHECK(pBlock->nMephistoAnimMode == 0);
    // Approach mode 2, standing, a player within 0x12: anim mode 2, walking.
    pBlock->nMephistoApproachMode = 2;
    A3Q6::TimerCallbackMephistoApproach(pQuest, pMeph);
    CHECK(pBlock->nMephistoAnimMode == 2);
    CHECK(UnitGetMode(pMeph) == Walk);
    // Walking: returns at once.
    pBlock->nMephistoAnimMode = 0;
    A3Q6::TimerCallbackMephistoApproach(pQuest, pMeph);
    CHECK(pBlock->nMephistoAnimMode == 0);
    // In mode Death near a player: back to Neutral, anim mode 2.
    D2Common::Units::ChangeAnimMode(pMeph, Death);
    A3Q6::TimerCallbackMephistoApproach(pQuest, pMeph);
    CHECK(pBlock->nMephistoAnimMode == 2);
    CHECK(UnitGetMode(pMeph) == eD2MonsterAnimMode_ns::Neutral);
    FreeSpawned(tPlayer.pGame, pMeph);
}

TEST_CASE("quests: A3Q6 rejoin restore and InitData") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3GuardStart");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Guardian(tPlayer);
    D2QuestDataA3Q6Strc * pBlock = pQuest->pQuestSpecificData.pA3Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestArgStrc tStart = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    struct Row {
        eD2QuestState eStep;
        int nState;
        int nPrev;
    };
    // a3q6.cpp PlayerStartedGameCallback, highest step first: 9 -> 5/4, 8 -> 5/3, 7 -> 5/2,
    // 6 -> 4/4, 5 -> 4/3, 4 -> 4/2, 3 -> 2/2, 2 -> 3/2.
    const Row aRows[] = {
        {QUESTSTATE_Step0x09, 5, 4}, {QUESTSTATE_Step0x08, 5, 3}, {QUESTSTATE_Step0x07, 5, 2},
        {QUESTSTATE_Step0x06, 4, 4}, {QUESTSTATE_Step0x05, 4, 3}, {QUESTSTATE_Step0x04, 4, 2},
        {QUESTSTATE_Step0x03, 2, 2}, {QUESTSTATE_Step0x02, 3, 2},
    };
    for (const Row & r : aRows) {
        ClearSlot(pRecord, QUEST_TheGuardian);
        Set(pRecord, QUEST_TheGuardian, r.eStep);
        pQuest->nStateFlag = 0;
        pQuest->nStateFlagPrev = 0;
        A3Q6::PlayerStartedGameCallback(pQuest, &tStart);
        CHECK(pQuest->nStateFlag == r.nState);
        CHECK(pQuest->nStateFlagPrev == r.nPrev);
    }
    // No step: untouched.
    ClearSlot(pRecord, QUEST_TheGuardian);
    pQuest->nStateFlag = 0;
    A3Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    // Completed, Step0x11 or Act IV open: the game's JustCompleted, approach mode 2.
    pBlock->nMephistoApproachMode = 0;
    Set(pRecord, QUEST_AbleGoToAct4, QUESTSTATE_Completed);
    A3Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->nMephistoApproachMode == 2);
    CHECK(GameFlag(tPlayer.pGame, QUEST_TheGuardian, QUESTSTATE_JustCompleted));
    ClearSlot(pRecord, QUEST_AbleGoToAct4);
    pBlock->nMephistoApproachMode = 0;
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Step0x11);
    A3Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->nMephistoApproachMode == 2);
    pBlock->nMephistoApproachMode = 0;
    Set(pRecord, QUEST_TheGuardian, QUESTSTATE_Completed);
    A3Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->nMephistoApproachMode == 2);
    ClearSlot(pRecord, QUEST_TheGuardian);

    // SequenceFilter past state 0 or not introduced: true, unchanged.
    pQuest->nStateFlag = 3;
    CHECK(A3Q6::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 3);

    D2QuestArgStrc tLeave = MakeArg(tPlayer.pGame, 10, tPlayer.pUnit, nullptr);
    A3Q6::PlayerLeavesGameCallback(pQuest, &tLeave);

    A3Q6::InitData(pQuest);
    CHECK(pQuest->nQuestIdReal == QUEST_TheGuardian);
    CHECK(pQuest->nInitNo == 6);
    CHECK(pQuest->fpActiveFilter == A3Q6::ActiveFilter);
    CHECK(pQuest->fpSequenceFilter == A3Q6::SequenceFilter);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[8] == A3Q6::MonsterKilledCallback);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[3] == A3Q6::ChangedLevelCallback);
    REQUIRE(pQuest->pQuestSpecificData.pA3Q6 != nullptr);
    CHECK(pQuest->pQuestSpecificData.pA3Q6->nPlayerCount == 0);
}
