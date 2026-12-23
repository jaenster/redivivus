// Redivivus' own code, not recovered from any Blizzard binary.
//
// A2Q4 The Arcane Sanctuary driven through its callbacks, the harem blocker, Jerhyn's placement and
// AI hook, Horazon's journal and the record helpers with a player in the shared game. Expected
// values are the branches of the 1.14d functions (Source/D2Game/Quests/A2Q4.cpp) and the A2Q4 row
// of docs/quests.md. Units a case makes the engine spawn are found by GUID difference and removed.
#include "Redivivus/Server/test/engine/d2game_quests/quests_a2_fixture.h"

#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Quests/A2Q4.h"

#include <cstdlib>
#include <cstring>

using namespace d2game_quests_a2;

namespace {

namespace A2Q4 = D2Game::Quests::QUESTS::A2Q4;

constexpr int16_t kDrognan = 0xb1;
constexpr int16_t kJerhyn = 0xc9;
constexpr int16_t kGuard = 0x14b;  // the harem guard in front of Jerhyn (gossip rows 7..10)

void Unset(D2BitBufferStrc * pRecord, eD2Quests nQuest, eD2QuestState eState) {
    D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, eState);
}

// Removes a unit of the game the way CleanUpClient does, timers first.
void FreeUnit(::SGAMEDATA * pGame, int32_t nType, uint32_t nGuid) {
    UNIT * pUnit = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, nType, nGuid);
    if (!pUnit) {
        return;
    }
    D2Game::GAME::Event::FreeAllTimersForUnit(pGame, pUnit);
    ROOM * pRoom = D2Common::Units::UnitGetRoom(pUnit);
    if (pRoom) {
        D2Common::DUNGEON::Dungeon::AllocDrlgDelete(pRoom, nType, nGuid);
    }
    D2Game::UNIT::SUnit::FreeServerUnit(pGame, pUnit);
}

// The units of nType added since aBefore, removed; returns how many there were.
int FreeNewUnits(::SGAMEDATA * pGame, int32_t nType, const std::vector<uint32_t> & aBefore) {
    int n = 0;
    for (uint32_t nGuid : D2GamePlayersTest::UnitGuids(pGame, nType)) {
        bool bOld = false;
        for (uint32_t nOld : aBefore) {
            bOld = bOld || nOld == nGuid;
        }
        if (!bOld) {
            FreeUnit(pGame, nType, nGuid);
            n++;
        }
    }
    return n;
}

// The classes of the monsters added since aBefore.
std::vector<int> NewMonsterClasses(::SGAMEDATA * pGame, const std::vector<uint32_t> & aBefore) {
    std::vector<int> a;
    for (uint32_t nGuid : D2GamePlayersTest::UnitGuids(pGame, UNIT_MONSTER)) {
        bool bOld = false;
        for (uint32_t nOld : aBefore) {
            bOld = bOld || nOld == nGuid;
        }
        UNIT * pUnit = bOld ? nullptr : D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, nGuid);
        if (pUnit) {
            a.push_back((int)UnitGetClass(pUnit));
        }
    }
    return a;
}

bool Contains(const std::vector<int> & a, int n) {
    for (int x : a) {
        if (x == n) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("quests: A2Q4 Arcane Sanctuary gossip and the guard's hint rows") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa2ArcTalk");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2QuestDataA2Q4Strc * pBlock = pQuest->pQuestSpecificData.pA2Q4;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    pQuest->sQuestGUID.nPlayerCount = 0;
    ScopedNpc tDrognan(tPlayer, kDrognan);
    ScopedNpc tGuard(tPlayer, kGuard);
    REQUIRE(tDrognan.Get() != nullptr);
    REQUIRE(tGuard.Get() != nullptr);
    auto Talk = [&]() { return Gossip(A2Q4::NpcActivateCallback, pQuest, tPlayer, tDrognan.Get()); };

    // The guard: row 7, or one of rows 8..10 (seed % 3 + 8) once the Summoner hint is on.
    pBlock->bDrognanSummonerHint = 0;
    CHECK(Gossip(A2Q4::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()) == GossipStrings(pQuest, 7, kGuard));
    pBlock->bDrognanSummonerHint = 1;
    CHECK(IsOneOfRows(Gossip(A2Q4::NpcActivateCallback, pQuest, tPlayer, tGuard.Get()), pQuest, {8, 9, 10}, kGuard));

    // States 1..4 -> rows 0..3 (gdwQ08QuestStateMessages {-1,0,1,2,3,4,0}); 5 only with JustCompleted.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    CHECK(Talk().empty());
    for (uint8_t n = 1; n <= 4; n++) {
        CAPTURE(n);
        pQuest->nStateFlag = n;
        CHECK(Talk() == GossipStrings(pQuest, n - 1, kDrognan));
    }
    pQuest->nStateFlag = 5;
    CHECK(Talk().empty());
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted);
    CHECK(Talk() == GossipStrings(pQuest, 4, kDrognan));
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted);
    // Closed or completed: silent.
    pQuest->nStateFlag = 1;
    pQuest->bIsNotIntroduction = 0;
    CHECK(Talk().empty());
    pQuest->bIsNotIntroduction = 1;
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed);
    CHECK(Talk().empty());
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed);
    // RewardAwaits: row 4; a participant: row 5.
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    CHECK(Talk() == GossipStrings(pQuest, 4, kDrognan));
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    Q::AddPlayerToList(&pQuest->sQuestGUID, (int32_t)UnitGetId(tPlayer.pUnit));
    CHECK(Talk() == GossipStrings(pQuest, 5, kDrognan));
    CHECK_FALSE(GossipStrings(pQuest, 5, kDrognan).empty());

    // ActiveFilter. The guard: portal state 0 without Step0x07, or 2 with the blocker neutral and
    // without Step0x08.
    auto Active = [&](int32_t nNpc) { return A2Q4::ActiveFilter(pQuest, nNpc, tPlayer.pUnit, pRecord, nullptr); };
    pBlock->nPortalPlacedState = 0;
    CHECK(Active(kGuard));
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x07);
    CHECK_FALSE(Active(kGuard));
    pBlock->nPortalPlacedState = 2;
    pBlock->bHaremBlockerNeutral = 1;
    CHECK(Active(kGuard));
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x08);
    CHECK_FALSE(Active(kGuard));
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x08);
    pBlock->bHaremBlockerNeutral = 0;
    CHECK_FALSE(Active(kGuard));
    pBlock->nPortalPlacedState = 1;
    CHECK_FALSE(Active(kGuard));
    // Drognan at state 1, Jerhyn at state 2.
    pQuest->nStateFlag = 1;
    CHECK(Active(kDrognan));
    CHECK_FALSE(Active(kJerhyn));
    pQuest->nStateFlag = 2;
    CHECK_FALSE(Active(kDrognan));
    CHECK(Active(kJerhyn));
    CHECK_FALSE(Active(0xb0));
    // RewardAwaits or Completed: none.
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    CHECK_FALSE(Active(kJerhyn));
    pBlock->nPortalPlacedState = 0;
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x07);
    CHECK_FALSE(Active(kGuard));
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed);
    CHECK_FALSE(Active(kGuard));
}

TEST_CASE("quests: A2Q4 the record helpers and the small getters") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "qa2ArcRecord");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2QuestDataA2Q4Strc * pBlock = pQuest->pQuestSpecificData.pA2Q4;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    UNIT * pUnit = tPlayer.pUnit;

    // UpdateQuestRecord: state 2 Step0x02, 3 Step0x03, 4 with journal 2/3 Step0x04, journal 4 Step0x05.
    const struct {
        uint8_t nState, nPrev;
        eD2QuestState eStep;
    } aSteps[] = {{2, 0, QUESTSTATE_Step0x02}, {3, 0, QUESTSTATE_Step0x03}, {4, 2, QUESTSTATE_Step0x04},
                  {4, 3, QUESTSTATE_Step0x04}, {4, 4, QUESTSTATE_Step0x05}};
    for (const auto & s : aSteps) {
        CAPTURE((int)s.nState);
        CAPTURE((int)s.nPrev);
        Unset(pRecord, QUEST_TheArcaneSanctuary, s.eStep);
        pQuest->nStateFlag = s.nState;
        pQuest->nStateFlagPrev = s.nPrev;
        A2Q4::UpdateQuestRecord(pGame, pUnit, nullptr);
        CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, s.eStep));
    }
    // State 4 with journal 1, state 1, Completed or RewardAwaits: nothing.
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x04);
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x05);
    pQuest->nStateFlagPrev = 1;
    A2Q4::UpdateQuestRecord(pGame, pUnit, nullptr);
    pQuest->nStateFlag = 1;
    A2Q4::UpdateQuestRecord(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x04));
    CHECK_FALSE(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x05));
    pQuest->nStateFlag = 2;
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x02);
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    A2Q4::UpdateQuestRecord(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x02));
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed);
    A2Q4::UpdateQuestRecord(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x02));

    // SetCannotComplete: Completed or RewardAwaits leave it.
    A2Q4::SetCannotComplete(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_CannotCompleteQuestInGame));
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    A2Q4::SetCannotComplete(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_CannotCompleteQuestInGame));
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    A2Q4::SetCannotComplete(pGame, pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_CannotCompleteQuestInGame));
    // NotifyArcaneComplete: nothing reaches a player in Act I.
    tPlayer.Drain();
    A2Q4::NotifyArcaneComplete(pGame, pUnit, nullptr);
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed);
    A2Q4::NotifyArcaneComplete(pGame, pUnit, nullptr);
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_CannotCompleteQuestInGame);
    A2Q4::NotifyArcaneComplete(pGame, pUnit, nullptr);
    CHECK(QuestAlert(tPlayer).empty());
    // CheckArcaneAndReward: a player outside the Arcane Sanctuary gets nothing.
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed);
    A2Q4::CheckArcaneAndReward(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits));
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    A2Q4::CheckArcaneAndReward(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed));
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed);
    A2Q4::CheckArcaneAndReward(pGame, pUnit, nullptr);
    A2Q4::CheckJustCompleted(pGame, pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed));

    // CheckJournalState: portal state 2.
    pBlock->nPortalPlacedState = 1;
    CHECK(A2Q4::CheckJournalState(pGame) == 0);
    pBlock->nPortalPlacedState = 2;
    CHECK(A2Q4::CheckJournalState(pGame) == 1);
    // IsSanctuaryComplete: portal state 2 with neither Summoner flag.
    pBlock->bSummonerKilled = false;
    pBlock->bSummonerCoordsFallback = false;
    CHECK(A2Q4::IsSanctuaryComplete(pGame) == 1);
    pBlock->nPortalPlacedState = 0;
    CHECK(A2Q4::IsSanctuaryComplete(pGame) == 0);
    pBlock->nPortalPlacedState = 2;
    pBlock->bSummonerKilled = true;
    CHECK(A2Q4::IsSanctuaryComplete(pGame) == 0);
    // GetSummonerCoords: the coords when killed, 4 above when on the fallback, else none.
    pBlock->sSummonerCoords.nX = 100;
    pBlock->sSummonerCoords.nY = 200;
    D2CoordStrc tCoord(0, 0);
    CHECK(A2Q4::GetSummonerCoords(pGame, &tCoord) == 1);
    CHECK(tCoord.nX == 100);
    CHECK(tCoord.nY == 200);
    pBlock->bSummonerKilled = false;
    pBlock->bSummonerCoordsFallback = true;
    CHECK(A2Q4::GetSummonerCoords(pGame, &tCoord) == 1);
    CHECK(tCoord.nY == 196);
    pBlock->bSummonerCoordsFallback = false;
    CHECK(A2Q4::GetSummonerCoords(pGame, &tCoord) == 0);
    // CheckJerhynGateOpen: once, with bJerhynInitial set.
    pBlock->bJerhynInitial = 0;
    pBlock->bJerhynGateOpened = false;
    CHECK(A2Q4::CheckJerhynGateOpen(pGame, pUnit) == 0);
    pBlock->bJerhynInitial = 1;
    CHECK(A2Q4::CheckJerhynGateOpen(pGame, pUnit) == 1);
    CHECK(pBlock->bJerhynGateOpened);
    CHECK(A2Q4::CheckJerhynGateOpen(pGame, pUnit) == 0);
    // SetObjectOperateState: from the Arcane Sanctuary (0x4a) or the Palace Cellar 3 (0x36), once.
    pBlock->nObjectOperateState1 = 0;
    pBlock->nObjectOperateState2 = 0;
    A2Q4::SetObjectOperateState(pGame, 0x4a);
    CHECK(pBlock->nObjectOperateState2 == 1);
    CHECK(pBlock->nObjectOperateState1 == 2);
    A2Q4::SetObjectOperateState(pGame, 0x4a);
    CHECK(pBlock->nObjectOperateState2 == 1);
    pBlock->nObjectOperateState1 = 0;
    pBlock->nObjectOperateState2 = 0;
    A2Q4::SetObjectOperateState(pGame, 0x36);
    CHECK(pBlock->nObjectOperateState1 == 1);
    CHECK(pBlock->nObjectOperateState2 == 2);
    A2Q4::SetObjectOperateState(pGame, 0x36);
    A2Q4::SetObjectOperateState(pGame, 0x28);
    CHECK(pBlock->nObjectOperateState1 == 1);
    // The two creation hooks are empty in 1.14d.
    A2Q4::OnJerhynCreated(pGame, nullptr, 0, 0);
    A2Q4::OnAct2Guard2Created(pGame, nullptr, 0, 0);
    CHECK(pBlock->nObjectOperateState1 == 1);
    // Leaving the game: SetRewardAndFinishFlags only.
    D2QuestArgStrc tLeave = MakeArg(pGame, 10, pUnit, nullptr);
    A2Q4::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed));
}

TEST_CASE("quests: A2Q4 the npc answers move the quest and open the journal") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qa2ArcMsg");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2QuestDataA2Q4Strc * pBlock = pQuest->pQuestSpecificData.pA2Q4;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tDrognan(tPlayer, kDrognan);
    REQUIRE(tDrognan.Get() != nullptr);
    pQuest->bIsNotIntroduction = 1;

    // The guard's messages: 0xba Step0x07, 0xbb..0xbd Step0x08.
    Message(A2Q4::ScrollMessageCallback, pQuest, tPlayer, kGuard, 0xba);
    CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x07));
    for (uint16_t nMsg : {0xbb, 0xbc, 0xbd}) {
        Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x08);
        Message(A2Q4::ScrollMessageCallback, pQuest, tPlayer, kGuard, nMsg);
        CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x08));
    }
    // A null quest is ignored.
    D2QuestArgStrc tNull = MakeMessageArg(pGame, tPlayer.pUnit, kGuard, 0xba);
    A2Q4::ScrollMessageCallback(nullptr, &tNull);

    // Drognan 0x175: state 2, bAtmaSpokeToJerhyn, the journal hook (hint on, portal state 2, blocker
    // neutral from state 0) and the harem blocker object set to mode 2.
    ScopedObject tBlocker(tPlayer, 0x40);
    REQUIRE(tBlocker.Get() != nullptr);
    pBlock->nPortalPlacedState = 0;
    pBlock->bHaremBlockerNeutral = 0;
    pBlock->bPortalJerhynSpawned = 1;
    pBlock->nJerhynObjectGUID = (int32_t)UnitGetId(tBlocker.Get());
    pQuest->nStateFlag = 1;
    Message(A2Q4::ScrollMessageCallback, pQuest, tPlayer, kDrognan, 0x175, tDrognan.Get());
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pBlock->bAtmaSpokeToJerhyn == 1);
    CHECK(pBlock->bDrognanSummonerHint == 1);
    CHECK(pBlock->nPortalPlacedState == 2);
    CHECK(pBlock->bHaremBlockerNeutral == 1);
    CHECK(UnitGetMode(tBlocker.Get()) == OBJECT_MODE_OPENED);
    CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x02));

    // NpcDeactivate: only Drognan with bAtmaSpokeToJerhyn: journal 2, slot 2 unhooked.
    pQuest->nStateFlagPrev = 1;
    pQuest->sStateFunctions.pCallback[2] = A2Q4::NpcDeactivateCallback;
    D2QuestArgStrc tOther = MakeArg(pGame, 2, tPlayer.pUnit, tPlayer.pUnit);
    A2Q4::NpcDeactivateCallback(pQuest, &tOther);
    CHECK(pQuest->nStateFlagPrev == 1);
    D2QuestArgStrc tDeact = MakeArg(pGame, 2, tPlayer.pUnit, tDrognan.Get());
    A2Q4::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pBlock->bAtmaSpokeToJerhyn == 0);
    CHECK(pQuest->sStateFunctions.pCallback[2] == nullptr);
    pQuest->nStateFlagPrev = 1;
    A2Q4::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 1);

    // Jerhyn 0x179: state 3, journal 3, Step0x03.
    Message(A2Q4::ScrollMessageCallback, pQuest, tPlayer, kJerhyn, 0x179, tDrognan.Get());
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x03));

    // A reward answer (0x18d..0x197) with RewardAwaits: cleared and the player listed.
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    Message(A2Q4::ScrollMessageCallback, pQuest, tPlayer, kDrognan, 0x191, tDrognan.Get());
    CHECK_FALSE(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits));
    CHECK(Q::HasPlayerParticipated(pQuest, (int32_t)UnitGetId(tPlayer.pUnit)));
    // 0x18c (the journal's message): journal 5 below 5; the portal only in the journal's room, and
    // SpawnPortal refuses a caster in town.
    pQuest->nStateFlagPrev = 3;
    pBlock->bPortalSpawned = false;
    pBlock->pPortalSpawnRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    Message(A2Q4::ScrollMessageCallback, pQuest, tPlayer, 0x14c, 0x18c, tDrognan.Get());
    CHECK(pQuest->nStateFlagPrev == 5);
    CHECK_FALSE(pBlock->bPortalSpawned);
    pBlock->pPortalSpawnRoom = nullptr;
    Message(A2Q4::ScrollMessageCallback, pQuest, tPlayer, 0x14c, 0x18c, tDrognan.Get());
    CHECK(pQuest->nStateFlagPrev == 5);
}

TEST_CASE("quests: A2Q4 sequence, staff and rejoin callbacks restore the quest") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa2ArcJoin");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2QuestDataA2Q4Strc * pBlock = pQuest->pQuestSpecificData.pA2Q4;
    D2QuestDataStrc * pTombs = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataStrc * pSun = Quest(pGame, QUESTINT_TheTaintedSun);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pFlags = pGame->pQuestControl->pQuestFlags;

    // SequenceFilter: live at state 0 -> state 1 and the next filter (QUEST_TheSummoner = 13 ->
    // QUESTINT_TheSevenTombs, which chains to the Tainted Sun); always true.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    pTombs->bIsNotIntroduction = 1;
    pTombs->nStateFlag = 2;
    pSun->bIsNotIntroduction = 1;
    pSun->nStateFlag = 1;
    CHECK(A2Q4::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);
    CHECK(A2Q4::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);

    // OnHoradricStaffAssembled: live -> state 1 and journal 1 when 0; closed -> the journal hook.
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    A2Q4::OnHoradricStaffAssembled(pGame);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->nStateFlagPrev == 1);
    A2Q4::OnHoradricStaffAssembled(pGame);
    CHECK(pQuest->nStateFlagPrev == 1);
    pQuest->bIsNotIntroduction = 0;
    pBlock->nPortalPlacedState = 1;
    pBlock->bPortalJerhynSpawned = 0;
    A2Q4::OnHoradricStaffAssembled(pGame);
    CHECK(pBlock->nPortalPlacedState == 2);
    CHECK(pBlock->bDrognanSummonerHint == 1);
    pQuest->bIsNotIntroduction = 1;

    // PlayerStartedGame: the record steps pick the state; Tainted Sun or Horadric Staff done set the
    // hint.
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, tPlayer.pUnit, nullptr);
    auto Reset = [&]() {
        pBlock->bDrognanSummonerHint = 0;
        pBlock->nPortalPlacedState = 0;
        pQuest->nStateFlag = 0;
        pQuest->nStateFlagPrev = 0;
    };
    Reset();
    A2Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    CHECK(pBlock->nPortalPlacedState == 0);
    const struct {
        eD2QuestState eStep;
        uint8_t nState, nPrev;
    } aSteps[] = {{QUESTSTATE_Step0x02, 2, 2}, {QUESTSTATE_Step0x03, 3, 3}, {QUESTSTATE_Step0x04, 4, 3}, {QUESTSTATE_Step0x05, 4, 4}};
    for (const auto & s : aSteps) {
        CAPTURE((int)s.eStep);
        Reset();
        Set(pRecord, QUEST_TheArcaneSanctuary, s.eStep);
        A2Q4::PlayerStartedGameCallback(pQuest, &tStart);
        CHECK(pQuest->nStateFlag == s.nState);
        CHECK(pQuest->nStateFlagPrev == s.nPrev);
        CHECK(pBlock->bDrognanSummonerHint == 1);
        CHECK(pBlock->nPortalPlacedState == 2);
    }
    for (eD2QuestState e : {QUESTSTATE_Step0x02, QUESTSTATE_Step0x03, QUESTSTATE_Step0x04, QUESTSTATE_Step0x05}) {
        Unset(pRecord, QUEST_TheArcaneSanctuary, e);
    }
    // Carrying the staff: state 1.
    Reset();
    REQUIRE(GiveQuestItem(tPlayer, "hst") != nullptr);
    A2Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->nStateFlagPrev == 1);
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, kCodeHst);
    // Tainted Sun done; Horadric Staff done.
    Reset();
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    A2Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->nPortalPlacedState == 2);
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    Reset();
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    A2Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->bDrognanSummonerHint == 1);
    Unset(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    // Completed: the game record gets JustCompleted and the state is left.
    Reset();
    ClearGameFlag(pGame, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    A2Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(Has(pFlags, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted));
    CHECK(pBlock->nPortalPlacedState == 2);
    CHECK(pQuest->nStateFlag == 0);
}

TEST_CASE("quests: A2Q4 level changes advance the quest and replace Jerhyn") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(5, "qa2ArcLevel");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2QuestDataA2Q4Strc * pBlock = pQuest->pQuestSpecificData.pA2Q4;
    D2QuestDataStrc * pTombs = Quest(pGame, QUESTINT_TheSevenTombs);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    pQuest->bIsNotIntroduction = 1;

    // Entering the Arcane Sanctuary (0x4a): state 4, journal 4, Step0x05 (journal 4).
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 2;
    D2QuestArgStrc tArcane = MakeLevelArg(pGame, tPlayer.pUnit, 0x49, 0x4a);
    Q::ChangedLevelCallback(pQuest, &tArcane);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x05));
    // Already at 4/4: no records step.
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x05);
    Q::ChangedLevelCallback(pQuest, &tArcane);
    CHECK_FALSE(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x05));
    // State 2 with journal 4: state 4, records step.
    pQuest->nStateFlag = 2;
    Q::ChangedLevelCallback(pQuest, &tArcane);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x05));
    // The Harem (0x32): Step0x08 and Step0x07.
    D2QuestArgStrc tHarem = MakeLevelArg(pGame, tPlayer.pUnit, 0x2a, 0x32);
    Q::ChangedLevelCallback(pQuest, &tHarem);
    CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x08));
    CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x07));

    // Leaving Lut Gholein (old 0x28): a Jerhyn GUID that no longer exists clears the AI flag; with
    // the blocker spawned Jerhyn is placed beside it (monster 0xc9, coords stored once); state 3
    // moves to 4.
    const std::vector<uint32_t> aMonsters = D2GamePlayersTest::UnitGuids(pGame, UNIT_MONSTER);
    ScopedObject tBlocker(tPlayer, 0x40);
    REQUIRE(tBlocker.Get() != nullptr);
    pBlock->bJerhynAiActive = 1;
    pBlock->nJerhynMonsterGUID = 0x7ffffff0;
    pBlock->bShouldSpawnJerhyn = 0;
    pBlock->bPortalJerhynSpawned = 1;
    pBlock->bJerhynCoordsStored = 0;
    pBlock->nJerhynObjectGUID = (int32_t)UnitGetId(tBlocker.Get());
    pTombs->bIsNotIntroduction = 1;
    pTombs->nStateFlag = 0;
    pQuest->nStateFlag = 3;
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x04);
    pQuest->nStateFlagPrev = 3;
    D2QuestArgStrc tLeave = MakeLevelArg(pGame, tPlayer.pUnit, 0x28, 0x29);
    Q::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pBlock->bJerhynAiActive == 0);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x04));
    const std::vector<int> aNew = NewMonsterClasses(pGame, aMonsters);
    if (pBlock->bShouldSpawnJerhyn) {
        CHECK(Contains(aNew, kJerhyn));
        CHECK(pBlock->bJerhynCoordsStored == 1);
        // Seven Tombs live below 2 ("not started" false): aimed 10 west and 3 north of the blocker,
        // then moved by FindSpawnableLocation (radius 9) to a free spot.
        POINT tPos;
        D2Common::Units::GetCoords(tBlocker.Get(), &tPos);
        CHECK(std::abs(pBlock->nJerhynX - (tPos.x - 10)) <= 9);
        CHECK(std::abs(pBlock->nJerhynY - (tPos.y - 3)) <= 9);
    }
    FreeNewUnits(pGame, UNIT_MONSTER, aMonsters);
    // Completed: no state change.
    pQuest->nStateFlag = 3;
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed);
    Q::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    Q::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
}

TEST_CASE("quests: A2Q4 the harem blocker, the journal and the sanctuary portal objects") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "qa2ArcObj");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2QuestDataA2Q4Strc * pBlock = pQuest->pQuestSpecificData.pA2Q4;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    UNIT * pUnit = tPlayer.pUnit;
    POINT tPos;
    D2Common::Units::GetCoords(pUnit, &tPos);

    // BlockHaremRoomForPlayerAccess: object 0x13e two west and one north of the player, its GUID
    // kept; nothing once the hint is on.
    pBlock->bDrognanSummonerHint = 1;
    pBlock->bPortalJerhynSpawned = 0;
    pBlock->nPortalPlacedState = 2;
    A2Q4::BlockHaremRoomForPlayerAccess(pQuest, pUnit);
    CHECK(pBlock->nPortalPlacedState == 2);
    pBlock->bDrognanSummonerHint = 0;
    A2Q4::BlockHaremRoomForPlayerAccess(pQuest, pUnit);
    CHECK(pBlock->nPortalPlacedState == 0);
    CHECK(pBlock->nHaremBlockerX == tPos.x - 2);
    if (pBlock->bPortalJerhynSpawned) {
        UNIT * pBlocker = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_OBJECT, pBlock->nJerhynObjectGUID);
        REQUIRE(pBlocker != nullptr);
        CHECK(UnitGetClass(pBlocker) == 0x13e);
        FreeUnit(pGame, UNIT_OBJECT, (uint32_t)pBlock->nJerhynObjectGUID);
    }

    // CheckDistanceToHaremBlocker: within 30 of the blocker coords records the player; Seven Tombs
    // done (Completed or RewardAwaits) skips.
    pBlock->nHaremBlockerX = tPos.x;
    pBlock->nHaremBlockerY = tPos.y;
    pBlock->bPlayerNearHaremBlocker = 0;
    CHECK(A2Q4::CheckDistanceToHaremBlocker(pGame, pUnit, nullptr) == 1);
    CHECK(pBlock->bPlayerNearHaremBlocker == 1);
    CHECK(pBlock->nPlayerNearHaremBlockerGUID == (int32_t)UnitGetId(pUnit));
    pBlock->nHaremBlockerX = tPos.x + 100;
    CHECK(A2Q4::CheckDistanceToHaremBlocker(pGame, pUnit, nullptr) == 0);
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_RewardAwaits);
    CHECK(A2Q4::CheckDistanceToHaremBlocker(pGame, pUnit, nullptr) == 0);
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    CHECK(A2Q4::CheckDistanceToHaremBlocker(pGame, pUnit, nullptr) == 0);

    // InitFuncHaremBlocker: the object takes the portal state as mode and its GUID is kept.
    ScopedObject tObj(tPlayer, 0x40);
    REQUIRE(tObj.Get() != nullptr);
    D2ObjectInitFnArg tInit;
    memset(&tInit, 0, sizeof(tInit));
    tInit.pGame = pGame;
    tInit.pObject = tObj.Get();
    tInit.pRoom = D2Common::Units::UnitGetRoom(tObj.Get());
    pBlock->nPortalPlacedState = 1;
    A2Q4::InitFuncHaremBlocker(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->nJerhynObjectGUID == (int32_t)UnitGetId(tObj.Get()));
    pBlock->nPortalPlacedState = 2;
    A2Q4::InitFuncHaremBlocker(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPENED);

    // OperateFuncReadHorazonsJournal: the journal's room kept, the 0x18c info packet; live below 5 ->
    // state 5 and the lock-out for players who are not done (this one stands outside the sanctuary).
    D2Common::Units::ChangeAnimMode(tObj.Get(), OBJECT_MODE_OPERATING);
    D2ObjectOperateFnArg tOp;
    memset(&tOp, 0, sizeof(tOp));
    tOp.sArg.pGame = pGame;
    tOp.sArg.hObject = tObj.Get();
    tOp.hPlayer = pUnit;
    tOp.pSeed = &tObj.Get()->sSeed;
    tOp.nObjectClassId = UnitGetClass(tObj.Get());
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 4;
    Unset(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_CannotCompleteQuestInGame);
    tPlayer.Drain();
    CHECK(A2Q4::OperateFuncReadHorazonsJournal(&tOp) == 0);
    CHECK(pBlock->pPortalSpawnRoom == D2Common::Units::UnitGetRoom(tObj.Get()));
    CHECK(pQuest->nStateFlag == 5);
    CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK_FALSE(tPlayer.Drain().empty());
    // In mode 0 the journal starts operating: mode 1 and a timer of type 1.
    D2Common::Units::ChangeAnimMode(tObj.Get(), OBJECT_MODE_NEUTRAL);
    CHECK(A2Q4::OperateFuncReadHorazonsJournal(&tOp) == 0);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPERATING);
    CHECK(D2Game::GAME::Event::GetTimerFrame(pGame, tObj.Get(), (eD2TimerTypeDWORD)1) != 0);
    D2Game::GAME::Event::FreeAllTimersForUnit(pGame, tObj.Get());

    // InitFuncArcaneSanctuaryPortal in an Arcane Sanctuary room: mode nObjectOperateState1, and at 1
    // it moves to 2 with a timer; in another level nothing.
    Spot tSanctuary;
    REQUIRE(Act2Spot(pGame, LEVEL_ArcaneSanctuary, tSanctuary));
    tInit.pRoom = tSanctuary.pRoom;
    pBlock->nObjectOperateState1 = 1;
    A2Q4::InitFuncArcaneSanctuaryPortal(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->nObjectOperateState1 == 2);
    CHECK(D2Game::GAME::Event::GetTimerFrame(pGame, tObj.Get(), (eD2TimerTypeDWORD)1) != 0);
    D2Game::GAME::Event::FreeAllTimersForUnit(pGame, tObj.Get());
    A2Q4::InitFuncArcaneSanctuaryPortal(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPENED);
    Spot tCellar;
    REQUIRE(Act2Spot(pGame, LEVEL_PalaceCellarLevel3, tCellar));
    tInit.pRoom = tCellar.pRoom;
    pBlock->nObjectOperateState2 = 1;
    A2Q4::InitFuncArcaneSanctuaryPortal(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->nObjectOperateState2 == 2);
    D2Game::GAME::Event::FreeAllTimersForUnit(pGame, tObj.Get());
    A2Q4::InitFuncArcaneSanctuaryPortal(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPENED);
    tInit.pRoom = D2Common::Units::UnitGetRoom(tObj.Get());
    D2Common::Units::ChangeAnimMode(tObj.Get(), OBJECT_MODE_NEUTRAL);
    A2Q4::InitFuncArcaneSanctuaryPortal(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_NEUTRAL);
}

TEST_CASE("quests: A2Q4 Jerhyn and the harem guard are placed by the palace objects") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa2ArcPlace");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2QuestDataA2Q4Strc * pBlock = pQuest->pQuestSpecificData.pA2Q4;
    D2QuestDataStrc * pTombs = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataStrc * pRada = Quest(pGame, QUESTINT_RadamentsLair);
    D2BitBufferStrc * pFlags = pGame->pQuestControl->pQuestFlags;
    const std::vector<uint32_t> aMonsters = D2GamePlayersTest::UnitGuids(pGame, UNIT_MONSTER);
    ScopedObject tObj(tPlayer, 0x40);
    REQUIRE(tObj.Get() != nullptr);
    POINT tPos;
    D2Common::Units::GetCoords(tObj.Get(), &tPos);
    D2ObjectInitFnArg tInit;
    memset(&tInit, 0, sizeof(tInit));
    tInit.pGame = pGame;
    tInit.pObject = tObj.Get();
    tInit.pRoom = D2Common::Units::UnitGetRoom(tObj.Get());
    // Placement points four tiles off the object, which stands on its own tile.
    tInit.nX = tPos.x + 4;
    tInit.nY = tPos.y + 4;
    for (eD2Quests q : {QUEST_SpokeToJerhyn, QUEST_TheArcaneSanctuary, QUEST_TheSevenTombs, QUEST_RadamentsLair}) {
        ClearGameFlag(pGame, q, QUESTSTATE_JustCompleted);
    }

    // PlaceJerhyn: refused once placed, after Jerhyn was spoken to, or with Seven Tombs not live
    // below 2; otherwise Jerhyn (0xc9) is spawned and his GUID kept for the AI.
    pBlock->bShouldSpawnJerhyn = 1;
    Q::PlaceJerhyn(pQuest, &tInit);
    pBlock->bShouldSpawnJerhyn = 0;
    Q::SetQuestRecordState(pGame, QUEST_SpokeToJerhyn, QUESTSTATE_JustCompleted);
    Q::PlaceJerhyn(pQuest, &tInit);
    ClearGameFlag(pGame, QUEST_SpokeToJerhyn, QUESTSTATE_JustCompleted);
    Q::SetQuestRecordState(pGame, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted);
    Q::PlaceJerhyn(pQuest, &tInit);
    ClearGameFlag(pGame, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted);
    pTombs->bIsNotIntroduction = 1;
    pTombs->nStateFlag = 2;
    Q::PlaceJerhyn(pQuest, &tInit);
    CHECK(NewMonsterClasses(pGame, aMonsters).empty());
    pTombs->nStateFlag = 0;
    pBlock->bJerhynAiActive = 0;
    Q::PlaceJerhyn(pQuest, &tInit);
    CHECK(pBlock->bJerhynAiActive == 1);
    UNIT * pJerhyn = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, (uint32_t)pBlock->nJerhynMonsterGUID);
    REQUIRE(pJerhyn != nullptr);
    CHECK(UnitGetClass(pJerhyn) == kJerhyn);
    FreeNewUnits(pGame, UNIT_MONSTER, aMonsters);

    // PlaceGuardInFrontOfJerhyn: the guard (0x14b) one east of the object unless Seven Tombs is
    // done, the object's event 7 next frame; with Jerhyn spoken to, Jerhyn replaced beside it.
    pBlock->bShouldSpawnJerhyn = 1;
    Q::PlaceGuardInFrontOfJerhyn(pQuest, &tInit);
    CHECK(pBlock->sSummonerCoords.nX == tInit.nX + 1);
    CHECK(Contains(NewMonsterClasses(pGame, aMonsters), kGuard));
    CHECK(D2Game::GAME::Event::GetTimerFrame(pGame, tObj.Get(), (eD2TimerTypeDWORD)7) == pGame->dwGameFrame + 1);
    D2Game::GAME::Event::FreeAllTimersForUnit(pGame, tObj.Get());
    FreeNewUnits(pGame, UNIT_MONSTER, aMonsters);
    // Seven Tombs done: no guard; Radament done and Jerhyn not placed: Jerhyn placed 15 east
    // (Seven Tombs "not started": state >= 2).
    Q::SetQuestRecordState(pGame, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);
    Q::SetQuestRecordState(pGame, QUEST_RadamentsLair, QUESTSTATE_JustCompleted);
    pBlock->bShouldSpawnJerhyn = 0;
    pBlock->bJerhynCoordsStored = 0;
    pBlock->bJerhynAiActive = 0;
    pTombs->nStateFlag = 2;
    Q::PlaceGuardInFrontOfJerhyn(pQuest, &tInit);
    const std::vector<int> aNew = NewMonsterClasses(pGame, aMonsters);
    CHECK_FALSE(Contains(aNew, kGuard));
    if (pBlock->bShouldSpawnJerhyn) {
        CHECK(Contains(aNew, kJerhyn));
        CHECK(std::abs(pBlock->nJerhynX - (tInit.nX + 15)) <= 9);
        CHECK(std::abs(pBlock->nJerhynY - (tInit.nY - 3)) <= 9);
    }
    D2Game::GAME::Event::FreeAllTimersForUnit(pGame, tObj.Get());
    FreeNewUnits(pGame, UNIT_MONSTER, aMonsters);
    // Nothing spoken, Seven Tombs live below 2: no Jerhyn.
    ClearGameFlag(pGame, QUEST_RadamentsLair, QUESTSTATE_JustCompleted);
    pBlock->bShouldSpawnJerhyn = 0;
    pTombs->nStateFlag = 0;
    Q::PlaceGuardInFrontOfJerhyn(pQuest, &tInit);
    CHECK(pBlock->bShouldSpawnJerhyn == 0);
    D2Game::GAME::Event::FreeAllTimersForUnit(pGame, tObj.Get());
    FreeNewUnits(pGame, UNIT_MONSTER, aMonsters);

    // CheckJerhynShouldBlock: 0 only with Jerhyn placed, Radament live below 5, Seven Tombs live
    // below 4, the sanctuary live below 2.
    pBlock->bShouldSpawnJerhyn = 1;
    pRada->bIsNotIntroduction = 1;
    pRada->nStateFlag = 1;
    pTombs->nStateFlag = 1;
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    CHECK(Q::CheckJerhynShouldBlock(pGame) == 0);
    CHECK(Q::ShouldBlockJerhyn(pGame) == 0);
    pQuest->nStateFlag = 2;
    CHECK(Q::CheckJerhynShouldBlock(pGame) == 1);
    CHECK(Q::ShouldBlockJerhyn(pGame) == 1);
    pQuest->nStateFlag = 1;
    pTombs->nStateFlag = 4;
    CHECK(Q::CheckJerhynShouldBlock(pGame) == 1);
    pTombs->nStateFlag = 1;
    pRada->nStateFlag = 5;
    CHECK(Q::CheckJerhynShouldBlock(pGame) == 1);
    pRada->nStateFlag = 1;
    pBlock->bShouldSpawnJerhyn = 0;
    CHECK(Q::CheckJerhynShouldBlock(pGame) == 1);
    (void)pFlags;
}

TEST_CASE("quests: A2Q4 Jerhyn's AI hook walks him to the harem blocker") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "qa2ArcAi");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2QuestDataA2Q4Strc * pBlock = pQuest->pQuestSpecificData.pA2Q4;
    D2QuestDataStrc * pTombs = Quest(pGame, QUESTINT_TheSevenTombs);
    ScopedNpc tJerhyn(tPlayer, kJerhyn);
    REQUIRE(tJerhyn.Get() != nullptr);
    BOOL bDefault = 7;
    BOOL bDelay = 7;
    auto Tick = [&]() {
        bDefault = 7;
        bDelay = 7;
        Q::JerhynNpcAILogic(pGame, tJerhyn.Get(), &bDefault, &bDelay);
    };
    for (eD2Quests q : {QUEST_TheArcaneSanctuary, QUEST_TheSevenTombs}) {
        ClearGameFlag(pGame, q, QUESTSTATE_JustCompleted);
    }

    // Default AI (1, 0): closed quest, Jerhyn not placed, a quest just completed, Seven Tombs not
    // live below 2, already relocated, or no walk pending.
    pQuest->bIsNotIntroduction = 0;
    Tick();
    CHECK(bDefault == 1);
    CHECK(bDelay == 0);
    pQuest->bIsNotIntroduction = 1;
    pBlock->bShouldSpawnJerhyn = 0;
    Tick();
    CHECK(bDefault == 1);
    pBlock->bShouldSpawnJerhyn = 1;
    Q::SetQuestRecordState(pGame, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);
    Tick();
    CHECK(bDefault == 1);
    ClearGameFlag(pGame, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);
    pTombs->bIsNotIntroduction = 1;
    pTombs->nStateFlag = 2;
    Tick();
    CHECK(bDefault == 1);
    pTombs->nStateFlag = 0;
    pBlock->bJerhynRelocated = 1;
    Tick();
    CHECK(bDefault == 1);
    pBlock->bJerhynRelocated = 0;
    pBlock->bJerhynWalkPending = 0;
    Tick();
    CHECK(bDefault == 1);
    CHECK(bDelay == 0);

    // Seven Tombs at 1: the walk turns pending. No player near the blocker: wait (0, 1).
    POINT tPos;
    D2Common::Units::GetCoords(tPlayer.pUnit, &tPos);
    pTombs->nStateFlag = 1;
    pBlock->bJerhynWalkIssued = 0;
    pBlock->bJerhynInitial = 0;
    pBlock->nHaremBlockerX = tPos.x + 200;
    pBlock->nHaremBlockerY = tPos.y + 200;
    Tick();
    CHECK(pBlock->bJerhynWalkPending == 1);
    CHECK(bDefault == 0);
    CHECK(bDelay == 1);
    // A player within 30: walk issued (0, 0) and pending cleared.
    pBlock->nHaremBlockerX = tPos.x;
    pBlock->nHaremBlockerY = tPos.y;
    pTombs->nStateFlag = 0;
    Tick();
    CHECK(pBlock->bJerhynWalkIssued == 1);
    CHECK(pBlock->bJerhynWalkPending == 0);
    CHECK(bDefault == 0);
    CHECK(bDelay == 0);
    // Walk issued and pending again without the blocker spawned: wait.
    pBlock->bJerhynWalkPending = 1;
    pBlock->bPortalJerhynSpawned = 0;
    Tick();
    CHECK(bDefault == 0);
    CHECK(bDelay == 1);
    // Blocker spawned but Jerhyn far from it: the Summoner fallback flag and another walk.
    pBlock->bPortalJerhynSpawned = 1;
    pBlock->nHaremBlockerX = tPos.x + 50;
    pBlock->bSummonerCoordsFallback = false;
    pBlock->bSummonerKilled = true;
    Tick();
    CHECK(pBlock->bSummonerCoordsFallback);
    CHECK_FALSE(pBlock->bSummonerKilled);
    CHECK(bDelay == 0);
    // Next to the blocker coords but the blocker object gone: wait.
    POINT tJ;
    D2Common::Units::GetCoords(tJerhyn.Get(), &tJ);
    pBlock->nHaremBlockerX = tJ.x;
    pBlock->nHaremBlockerY = tJ.y;
    pBlock->nJerhynObjectGUID = 0x7ffffff0;
    Tick();
    CHECK(bDefault == 0);
    CHECK(bDelay == 1);
    CHECK(pBlock->bJerhynRelocated == 0);
}
