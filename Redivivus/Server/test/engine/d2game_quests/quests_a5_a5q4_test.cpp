// Redivivus' own code, not recovered from any Blizzard binary.
//
// A5Q4 Betrayal of Harrogath: Anya (MonStats 0x200, Drehya) gives the quest after the rescue, a red
// portal (object 0x3c) to Nihlathak's Temple opens beside her, and Nihlathak's death completes it for the
// players near him and their party. Expected values are the branches of the 1.14d functions
// (Source/D2Game/Quests/A5Q4.cpp) and docs/quests.md.
#include "Redivivus/Server/test/engine/d2game_quests/quests_a5_fixture.h"

#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Quests/A5Q4.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a5;

namespace {

namespace A5Q4 = D2Game::Quests::QUESTS::A5Q4;

D2QuestDataStrc * Betrayal(::SGAMEDATA * pGame) {
    return Quest(pGame, QUESTINT_BetrayalOfHaggorath);
}

int Status(D2QuestDataStrc * pQuest, TestPlayer & t) {
    BYTE nCode = 0xff;
    A5Q4::StatusFilter(pQuest, t.pUnit, Record(t), Record(t), &nCode);
    return nCode;
}

bool Active(D2QuestDataStrc * pQuest, TestPlayer & t, int nClass) {
    return A5Q4::ActiveFilter(pQuest, nClass, t.pUnit, Record(t), nullptr);
}

// Event type 7 (the quest npc follow-up) armed on the unit, then dropped again.
bool TakeEvent7(::SGAMEDATA * pGame, D2UnitStrc * pUnit) {
    const bool bArmed = D2Game::GAME::Event::GetTimerFrame(pGame, pUnit, (eD2TimerTypeDWORD)7) != 0;
    D2Game::GAME::Event::RemoveUnitTimersByType(pGame, pUnit, (eD2TimerTypeDWORD)7, 0);
    return bArmed;
}

}  // namespace

TEST_CASE("quests: A5Q4 filters follow the Prison of Ice prerequisite and the record") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q4Filter");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    D2QuestDataStrc * pQuest = Betrayal(p->pGame);
    D2BitBufferStrc * pRecord = Record(*p);
    pQuest->bIsNotIntroduction = 1;

    // StatusFilter: Completed -> 0; RewardAwaits/JustCompleted -> 4, or 5 with Step0x04; closed -> 0;
    // CannotComplete -> 0xc; state >= 4 -> 0; otherwise the journal byte.
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_Completed);
    CHECK(Status(pQuest, *p) == 0);
    ClearQuest(pRecord, QUEST_BetrayalOfHaggorath);
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits);
    CHECK(Status(pQuest, *p) == 4);
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_Step0x04);
    CHECK(Status(pQuest, *p) == 5);
    ClearQuest(pRecord, QUEST_BetrayalOfHaggorath);
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted);
    CHECK(Status(pQuest, *p) == 4);
    ClearQuest(pRecord, QUEST_BetrayalOfHaggorath);
    pQuest->bIsNotIntroduction = 0;
    CHECK(Status(pQuest, *p) == 0);
    pQuest->bIsNotIntroduction = 1;
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_CannotCompleteQuestInGame);
    CHECK(Status(pQuest, *p) == 0xc);
    ClearQuest(pRecord, QUEST_BetrayalOfHaggorath);
    pQuest->nStateFlag = 4;
    CHECK(Status(pQuest, *p) == 0);
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 3;
    CHECK(Status(pQuest, *p) == 3);

    // ActiveFilter: only Anya (0x200). At state 1: Prison done and Betrayal not done or pending.
    pQuest->nStateFlag = 1;
    CHECK_FALSE(Active(pQuest, *p, kMalah));
    CHECK_FALSE(Active(pQuest, *p, kAnya));
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits);
    CHECK(Active(pQuest, *p, kAnya));
    ClearQuest(pRecord, QUEST_PrisonOfIce);
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Completed);
    CHECK(Active(pQuest, *p, kAnya));
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits);
    CHECK_FALSE(Active(pQuest, *p, kAnya));
    ClearQuest(pRecord, QUEST_BetrayalOfHaggorath);
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_Completed);
    CHECK_FALSE(Active(pQuest, *p, kAnya));
    ClearQuest(pRecord, QUEST_BetrayalOfHaggorath);
    // At another state: JustCompleted and not yet Step0x04.
    pQuest->nStateFlag = 4;
    CHECK_FALSE(Active(pQuest, *p, kAnya));
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted);
    CHECK(Active(pQuest, *p, kAnya));
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_Step0x04);
    CHECK_FALSE(Active(pQuest, *p, kAnya));
    ClearQuest(pRecord, QUEST_BetrayalOfHaggorath);
    ClearQuest(pRecord, QUEST_PrisonOfIce);

    // SequenceFilter: open below state 4 (0 -> 1), else chains to Rite of Passage (A5Q5) 0 -> 1.
    D2QuestDataStrc * pRite = Quest(p->pGame, QUESTINT_RiteOfPassage);
    pQuest->nStateFlag = 0;
    CHECK(A5Q4::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);
    pQuest->nStateFlag = 2;
    CHECK(A5Q4::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 2);
    pQuest->nStateFlag = 5;
    pRite->bIsNotIntroduction = 1;
    pRite->nStateFlag = 0;
    CHECK(A5Q4::SequenceFilter(pQuest));
    CHECK(pRite->nStateFlag == 1);
}

TEST_CASE("quests: A5Q4 Anya gives the quest, opens the temple portal and takes the report") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q4Anya");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Betrayal(pGame);
    D2QuestDataA5Q4Strc * pBlock = pQuest->pQuestSpecificData.pA5Q4;
    D2BitBufferStrc * pRecord = Record(*p);
    ScopedNpc tAnya(*p, kAnya);
    ScopedNpc tMalah(*p, kMalah);
    REQUIRE(tAnya.Get() != nullptr);
    REQUIRE(tMalah.Get() != nullptr);
    PortalFlagReset tFlag(D2Common::Units::UnitGetRoom(tAnya.Get()));
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    memset(&pBlock->bAcceptedQuest, 0, 3);

    // Gossip before Prison of Ice is done: nothing at all.
    CHECK(Gossip(A5Q4::NpcActivateCallback, pQuest, *p, tAnya.Get()).empty());
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Completed);
    // Anya at state 1 for a player without Betrayal progress: row 0.
    CHECK(!GossipStrings(pQuest, 0, kAnya).empty());
    CHECK(Gossip(A5Q4::NpcActivateCallback, pQuest, *p, tAnya.Get()) == GossipStrings(pQuest, 0, kAnya));

    // A message from another npc is ignored.
    D2QuestArgStrc tOther = NpcMessage(pGame, p->pUnit, tMalah.Get(), kMalah, 0x4ea9);
    A5Q4::ScrollMessageCallback(pQuest, &tOther);
    CHECK(pQuest->nStateFlag == 1);
    // 0x4ea9 (the quest given) on a closed quest: nothing.
    D2QuestArgStrc tGive = NpcMessage(pGame, p->pUnit, tAnya.Get(), kAnya, 0x4ea9);
    pQuest->bIsNotIntroduction = 0;
    A5Q4::ScrollMessageCallback(pQuest, &tGive);
    CHECK(pQuest->nStateFlag == 1);
    pQuest->bIsNotIntroduction = 1;
    // Open: state 2, accepted, notified, and Step0x02 for a player with Prison done.
    A5Q4::ScrollMessageCallback(pQuest, &tGive);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pBlock->bAcceptedQuest == 1);
    CHECK(pBlock->bNotifiedCompletion == 1);
    CHECK(Has(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_Step0x02));

    // NpcDeactivate on another npc: nothing. On Anya: journal 1 (0x5D of quest 0x22), accepted cleared,
    // and the temple portal (object 0x3c) appears 10 east / 5 south of her.
    D2QuestArgStrc tLeaveOther = MakeArg(pGame, 2, p->pUnit, tMalah.Get());
    A5Q4::NpcDeactivateCallback(pQuest, &tLeaveOther);
    CHECK(pBlock->bAcceptedQuest == 1);
    const std::vector<uint32_t> aObjects = D2GamePlayersTest::UnitGuids(pGame, UNIT_OBJECT);
    p->Drain();
    pBlock->bPortalSpawned = 0;
    D2QuestArgStrc tLeave = MakeArg(pGame, 2, p->pUnit, tAnya.Get());
    A5Q4::NpcDeactivateCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bAcceptedQuest == 0);
    CHECK(HasAlert(p->Drain(), 0x22, 0));
    CHECK(pBlock->bPortalSpawned == 1);
    CHECK(pBlock->bNotifiedCompletion == 0);
    std::vector<D2UnitStrc *> aNew = NewUnits(pGame, UNIT_OBJECT, aObjects);
    // SpawnPortal makes the pair; the town end stands at Anya + (10, 5).
    bool bRedPortal = false;
    for (D2UnitStrc * pObject : aNew) {
        bRedPortal = bRedPortal || (UnitGetClass(pObject) == 0x3c &&
                                    D2Common::Units::GetXPosFromDynamicPathUnit(pObject) == D2Common::Units::GetXPosFromDynamicPathUnit(tAnya.Get()) + 10 &&
                                    D2Common::Units::GetYPosFromDynamicPathUnit(pObject) == D2Common::Units::GetYPosFromDynamicPathUnit(tAnya.Get()) + 5);
    }
    CHECK(bRedPortal);
    // Spawned once: SpawnNihlathakPortalTimer with a pending notice re-arms event 7 on the unit instead.
    pBlock->bNotifiedCompletion = 1;
    A5Q4::SpawnNihlathakPortalTimer(pGame, tAnya.Get());
    CHECK(TakeEvent7(pGame, tAnya.Get()));
    // No notice pending: neither timer helper does anything.
    pBlock->bNotifiedCompletion = 0;
    A5Q4::SpawnNihlathakPortalTimer(pGame, tAnya.Get());
    A5Q4::SetAnyaTimerEvent(pGame, tAnya.Get());
    CHECK_FALSE(TakeEvent7(pGame, tAnya.Get()));
    pBlock->bNotifiedCompletion = 1;
    A5Q4::SetAnyaTimerEvent(pGame, tAnya.Get());
    CHECK(TakeEvent7(pGame, tAnya.Get()));
    // A pending notice with no portal yet: the timer spawns it and arms nothing.
    pBlock->bPortalSpawned = 0;
    A5Q4::SpawnNihlathakPortalTimer(pGame, tAnya.Get());
    CHECK(pBlock->bPortalSpawned == 1);
    CHECK_FALSE(TakeEvent7(pGame, tAnya.Get()));

    // Leaving Harrogath at state 2: state 3 and Step0x03.
    D2QuestArgStrc tOut = MakeLevelArg(pGame, p->pUnit, LEVEL_Harrogath, 0x6e);
    A5Q4::ChangedLevelCallback(pQuest, &tOut);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(Has(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_Step0x03));
    // Entering 0x79 (Nihlathak's Temple) with journal 1: journal 2, accepted cleared.
    pQuest->nStateFlagPrev = 1;
    pBlock->bAcceptedQuest = 1;
    D2QuestArgStrc tTemple = MakeLevelArg(pGame, p->pUnit, 0x6e, 0x79);
    A5Q4::ChangedLevelCallback(pQuest, &tTemple);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pBlock->bAcceptedQuest == 0);
    // Not at journal 1: nothing.
    A5Q4::ChangedLevelCallback(pQuest, &tTemple);
    CHECK(pQuest->nStateFlagPrev == 2);

    // Nihlathak engaged (OnNihlathakAI): journal 3 below 3, otherwise nothing; closed: nothing.
    A5Q4::OnNihlathakAI(pGame, nullptr);
    CHECK(pQuest->nStateFlagPrev == 3);
    pQuest->nStateFlagPrev = 1;
    pQuest->bIsNotIntroduction = 0;
    A5Q4::OnNihlathakAI(pGame, nullptr);
    CHECK(pQuest->nStateFlagPrev == 1);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlagPrev = 3;

    // Gossip after the kill: RewardAwaits -> row 3, with Step0x04 -> row 4.
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits);
    CHECK(Gossip(A5Q4::NpcActivateCallback, pQuest, *p, tMalah.Get()) == GossipStrings(pQuest, 3, kMalah));
    // The report (0x4eb4): journal = prev, Step0x04; without JustCompleted the state stays.
    pQuest->nStateFlag = 4;
    D2QuestArgStrc tReport = NpcMessage(pGame, p->pUnit, tAnya.Get(), kAnya, 0x4eb4);
    A5Q4::ScrollMessageCallback(pQuest, &tReport);
    CHECK(Has(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_Step0x04));
    CHECK(pQuest->nStateFlag == 4);
    CHECK(Gossip(A5Q4::NpcActivateCallback, pQuest, *p, tMalah.Get()) == GossipStrings(pQuest, 4, kMalah));
    // Closed for the game but RewardAwaits: state 5 (and the chain runs).
    pQuest->bIsNotIntroduction = 0;
    A5Q4::ScrollMessageCallback(pQuest, &tReport);
    CHECK(pQuest->nStateFlag == 5);
    pQuest->bIsNotIntroduction = 1;
    // JustCompleted: state 5.
    pQuest->nStateFlag = 4;
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted);
    A5Q4::ScrollMessageCallback(pQuest, &tReport);
    CHECK(pQuest->nStateFlag == 5);
    // ClaimReward: Completed set, RewardAwaits cleared.
    A5Q4::ClaimReward(pGame, p->pUnit);
    CHECK(Has(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    ClearQuest(pRecord, QUEST_BetrayalOfHaggorath);

    // A participant hears row 4; intro rows {-1, 0, 1, 2, 3, 4}[state] below state 4.
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(p->pUnit));
    CHECK(Gossip(A5Q4::NpcActivateCallback, pQuest, *p, tMalah.Get()) == GossipStrings(pQuest, 4, kMalah));
    D2QuestArgStrc tGone = MakeArg(pGame, 10, p->pUnit, nullptr);
    Q::AddPlayerToList(&pBlock->sQuestGUID, UnitGetId(p->pUnit));
    A5Q4::PlayerLeavesGameCallback(pQuest, &tGone);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(p->pUnit)));
    pQuest->nStateFlag = 2;
    CHECK(Gossip(A5Q4::NpcActivateCallback, pQuest, *p, tMalah.Get()) == GossipStrings(pQuest, 1, kMalah));
    pQuest->nStateFlag = 0;
    CHECK(Gossip(A5Q4::NpcActivateCallback, pQuest, *p, tMalah.Get()).empty());
    // Anya at state 1 with Betrayal pending: the Anya branch takes it and says nothing (the general
    // rows are its else branch).
    pQuest->nStateFlag = 1;
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits);
    CHECK(Gossip(A5Q4::NpcActivateCallback, pQuest, *p, tAnya.Get()).empty());
    ClearQuest(pRecord, QUEST_BetrayalOfHaggorath);
    ClearQuest(pRecord, QUEST_PrisonOfIce);
}

TEST_CASE("quests: A5Q4 Nihlathak's death completes the quest near him and for the party") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> pA = MakeAct5Player(4, "qa5q4KillA");
    std::unique_ptr<TestPlayer> pB = MakeAct5Player(2, "qa5q4KillB");
    REQUIRE(pA);
    REQUIRE(pB);
    REQUIRE(pA->Ok());
    REQUIRE(pB->Ok());
    TestPlayer tFar(0, "qa5q4KillFar");
    REQUIRE(tFar.Ok());
    QuestScope tScope(pA->pGame);
    ::SGAMEDATA * pGame = pA->pGame;
    D2QuestDataStrc * pQuest = Betrayal(pGame);
    D2QuestDataA5Q4Strc * pBlock = pQuest->pQuestSpecificData.pA5Q4;
    D2BitBufferStrc * pRecA = Record(*pA);
    D2BitBufferStrc * pRecB = Record(*pB);
    D2BitBufferStrc * pRecFar = Record(tFar);
    ScopedNpc tVictim(*pA, kQualKehk);
    REQUIRE(tVictim.Get() != nullptr);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 3;
    pQuest->nStateFlagPrev = 3;
    pBlock->bNihlathakSpeakTimerAdded = 0;
    Set(pRecA, QUEST_PrisonOfIce, QUESTSTATE_Completed);
    Set(pRecB, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits);

    // Closed quest: nothing.
    D2QuestArgStrc tKill = MakeArg(pGame, 8, pA->pUnit, tVictim.Get());
    pQuest->bIsNotIntroduction = 0;
    A5Q4::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == 3);
    pQuest->bIsNotIntroduction = 1;

    // The kill in the Harrogath rooms: both Act V players stand in or next to the room, so both get
    // RewardAwaits + JustCompleted; the Act I player is locked out (0x5D quest 0x22, status 0xc); the
    // game record gets JustCompleted, players hear event 0x11 (0x89), state 4, and the OnNihlathakSpeak
    // timer (8 frames) is added once.
    pA->Drain();
    tFar.Drain();
    {
        ScopedParty tParty(pGame, pA->pUnit, pB->pUnit);
        A5Q4::MonsterKilledCallback(pQuest, &tKill);
    }
    CHECK(pBlock->pRoomTarget == (uint8_t *)D2Common::Units::UnitGetRoom(tVictim.Get()));
    CHECK(Has(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    CHECK(Has(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecB, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecFar, QUEST_BetrayalOfHaggorath, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(HasAlert(tFar.Drain(), 0x22, 0, 0xc));
    CHECK(GameFlag(pGame, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted));
    CHECK(HasByte(pA->Drain(), 0x89));
    CHECK(pQuest->nStateFlag == 4);
    CHECK(pBlock->bNihlathakSpeakTimerAdded == 1);
    // The timer: journal 4 and the guard dropped; at journal 4 already, only the guard.
    pQuest->nStateFlagPrev = 3;
    CHECK(A5Q4::OnNihlathakSpeak(pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(pBlock->bNihlathakSpeakTimerAdded == 0);
    pBlock->bNihlathakSpeakTimerAdded = 1;
    CHECK(A5Q4::OnNihlathakSpeak(pGame, pQuest) == 1);
    CHECK(pBlock->bNihlathakSpeakTimerAdded == 0);
    // A second kill with the timer guard up adds no timer and keeps the guard.
    pBlock->bNihlathakSpeakTimerAdded = 1;
    A5Q4::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->bNihlathakSpeakTimerAdded == 1);

    // CheckNearNihlathak on its own: a room far away (none stored) gives nothing; a CannotComplete or
    // Completed player is skipped; a player without Prison of Ice gets nothing.
    ClearQuest(pRecA, QUEST_BetrayalOfHaggorath);
    pBlock->pRoomTarget = nullptr;
    A5Q4::CheckNearNihlathak(pGame, pA->pUnit, nullptr);
    CHECK_FALSE(Has(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    pBlock->pRoomTarget = (uint8_t *)D2Common::Units::UnitGetRoom(pA->pUnit);
    Set(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_CannotCompleteQuestInGame);
    A5Q4::CheckNearNihlathak(pGame, pA->pUnit, nullptr);
    CHECK_FALSE(Has(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    ClearQuest(pRecA, QUEST_BetrayalOfHaggorath);
    Set(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_Completed);
    A5Q4::CheckNearNihlathak(pGame, pA->pUnit, nullptr);
    CHECK_FALSE(Has(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    ClearQuest(pRecA, QUEST_BetrayalOfHaggorath);
    ClearQuest(pRecA, QUEST_PrisonOfIce);
    A5Q4::CheckNearNihlathak(pGame, pA->pUnit, nullptr);
    CHECK_FALSE(Has(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    Set(pRecA, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits);
    Set(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits);
    A5Q4::CheckNearNihlathak(pGame, pA->pUnit, nullptr);
    CHECK_FALSE(Has(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted));
    ClearQuest(pRecA, QUEST_BetrayalOfHaggorath);
    A5Q4::CheckNearNihlathak(pGame, pA->pUnit, nullptr);
    CHECK(Has(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted));

    // Party credit skips members already done in any way, outside Act V, or without Prison of Ice.
    const eD2QuestState aDone[4] = {QUESTSTATE_Completed, QUESTSTATE_CannotCompleteQuestInGame, QUESTSTATE_RewardAwaits, QUESTSTATE_JustCompleted};
    for (eD2QuestState e : aDone) {
        ClearQuest(pRecB, QUEST_BetrayalOfHaggorath);
        Set(pRecB, QUEST_BetrayalOfHaggorath, e);
        A5Q4::SetCompleteForPartyMember(pGame, pB->pUnit, nullptr);
        CHECK(Has(pRecB, QUEST_BetrayalOfHaggorath, e));
        CHECK((e == QUESTSTATE_RewardAwaits) == Has(pRecB, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    }
    ClearQuest(pRecB, QUEST_BetrayalOfHaggorath);
    Set(pRecFar, QUEST_PrisonOfIce, QUESTSTATE_Completed);
    ClearQuest(pRecFar, QUEST_BetrayalOfHaggorath);
    A5Q4::SetCompleteForPartyMember(pGame, tFar.pUnit, nullptr);
    CHECK_FALSE(Has(pRecFar, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    ClearQuest(pRecB, QUEST_PrisonOfIce);
    A5Q4::SetCompleteForPartyMember(pGame, pB->pUnit, nullptr);
    CHECK_FALSE(Has(pRecB, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    Set(pRecB, QUEST_PrisonOfIce, QUESTSTATE_Completed);
    A5Q4::SetCompleteForPartyMember(pGame, pB->pUnit, nullptr);
    CHECK(Has(pRecB, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    CHECK(Has(pRecB, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted));
    // No party: PropagateCompleteToParty does nothing.
    ClearQuest(pRecB, QUEST_BetrayalOfHaggorath);
    A5Q4::PropagateCompleteToParty(pGame, pA->pUnit, nullptr);
    CHECK_FALSE(Has(pRecB, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));

    // SetCannotComplete leaves anyone done or pending alone.
    for (eD2QuestState e : {QUESTSTATE_Completed, QUESTSTATE_RewardAwaits, QUESTSTATE_JustCompleted}) {
        ClearQuest(pRecB, QUEST_BetrayalOfHaggorath);
        Set(pRecB, QUEST_BetrayalOfHaggorath, e);
        A5Q4::SetCannotComplete(pGame, pB->pUnit, nullptr);
        CHECK_FALSE(Has(pRecB, QUEST_BetrayalOfHaggorath, QUESTSTATE_CannotCompleteQuestInGame));
    }
    // PlayCompletionSound runs for a JustCompleted player only (event sound 0x52 attached); it does not
    // touch the record.
    A5Q4::PlayCompletionSound(pGame, pB->pUnit, nullptr);
    ClearQuest(pRecB, QUEST_BetrayalOfHaggorath);
    A5Q4::PlayCompletionSound(pGame, pB->pUnit, nullptr);
    CHECK_FALSE(Has(pRecB, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted));

    // NotifyQuestState sends the 0x5D of quest 0x22 unless done in an earlier game without a fresh
    // completion or lock-out.
    ClearQuest(pRecA, QUEST_BetrayalOfHaggorath);
    pA->Drain();
    pQuest->nQuestPacketFlags = 0;
    A5Q4::NotifyQuestState(pGame, pA->pUnit, nullptr);
    CHECK(HasAlert(pA->Drain(), 0x22, 0));
    Set(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_Completed);
    A5Q4::NotifyQuestState(pGame, pA->pUnit, nullptr);
    CHECK_FALSE(HasAlert(pA->Drain(), 0x22, 0));
    Set(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_CannotCompleteQuestInGame);
    A5Q4::NotifyQuestState(pGame, pA->pUnit, nullptr);
    CHECK(HasAlert(pA->Drain(), 0x22, 0));
    ClearQuest(pRecA, QUEST_BetrayalOfHaggorath);
    Set(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_FinishedInPreviousGame);
    Set(pRecA, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted);
    A5Q4::NotifyQuestState(pGame, pA->pUnit, nullptr);
    CHECK(HasAlert(pA->Drain(), 0x22, 0));
    ClearQuest(pRecA, QUEST_BetrayalOfHaggorath);
    ClearQuest(pRecA, QUEST_PrisonOfIce);
    ClearQuest(pRecB, QUEST_PrisonOfIce);
    ClearQuest(pRecFar, QUEST_PrisonOfIce);
    ClearQuest(pRecFar, QUEST_BetrayalOfHaggorath);
}

TEST_CASE("quests: A5Q4 a rejoin restores the stage and the missing waypoint defers the portal") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q4Join");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Betrayal(pGame);
    D2QuestDataA5Q4Strc * pBlock = pQuest->pQuestSpecificData.pA5Q4;
    D2BitBufferStrc * pRecord = Record(*p);
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, p->pUnit, nullptr);
    pQuest->bIsNotIntroduction = 1;

    // Step0x03: notice pending, journal 2, state 3. Step0x02: journal 1, state 2. RewardAwaits: nothing.
    pBlock->bNotifiedCompletion = 0;
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_Step0x03);
    A5Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->bNotifiedCompletion == 1);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pQuest->nStateFlag == 3);
    ClearQuest(pRecord, QUEST_BetrayalOfHaggorath);
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_Step0x02);
    A5Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pQuest->nStateFlag == 2);
    ClearQuest(pRecord, QUEST_BetrayalOfHaggorath);
    Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits);
    pQuest->nStateFlag = 0;
    A5Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    ClearQuest(pRecord, QUEST_BetrayalOfHaggorath);

    // Closed quest: state 5, and a fresh character lacks the Halls of Pain waypoint, so the portal is
    // deferred (bWaypointNotActivated).
    pQuest->bIsNotIntroduction = 0;
    pBlock->bWaypointNotActivated = 0;
    A5Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pBlock->bWaypointNotActivated == 1);

    // The deferred portal: outside Act V nothing; in Act V the red portal opens and the flag clears.
    TestPlayer tFar(0, "qa5q4JoinFar");
    REQUIRE(tFar.Ok());
    A5Q4::NpcSpawnPortalInAct5(pGame, tFar.pUnit);
    CHECK(pBlock->bWaypointNotActivated == 1);
    PortalFlagReset tFlag(D2Common::Units::UnitGetRoom(p->pUnit));
    const std::vector<uint32_t> aObjects = D2GamePlayersTest::UnitGuids(pGame, UNIT_OBJECT);
    A5Q4::NpcSpawnPortalInAct5(pGame, p->pUnit);
    CHECK(pBlock->bWaypointNotActivated == 0);
    bool bRedPortal = false;
    for (D2UnitStrc * pObject : NewUnits(pGame, UNIT_OBJECT, aObjects)) {
        bRedPortal = bRedPortal || UnitGetClass(pObject) == 0x3c;
    }
    CHECK(bRedPortal);
    // Nothing deferred: nothing.
    const std::vector<uint32_t> aObjects2 = D2GamePlayersTest::UnitGuids(pGame, UNIT_OBJECT);
    A5Q4::NpcSpawnPortalInAct5(pGame, p->pUnit);
    CHECK(NewUnits(pGame, UNIT_OBJECT, aObjects2).empty());
}
