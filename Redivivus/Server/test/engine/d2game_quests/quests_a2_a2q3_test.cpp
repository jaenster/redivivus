// Redivivus' own code, not recovered from any Blizzard binary.
//
// A2Q3 The Tainted Sun driven through its callbacks, the darkness timer, the altar and the record
// helpers with a player in the shared game. Expected values are the branches of the 1.14d functions
// (Source/D2Game/Quests/A2Q3.cpp) and the A2Q3 row of docs/quests.md. The Act II drlg is loaded so
// the eclipse paths run; its environment is saved and put back by every case that darkens the sun.
#include "Redivivus/Server/test/engine/d2game_quests/quests_a2_fixture.h"

#include "Source/D2Common/Drlg/ACT.h"
#include "Source/D2Game/Quests/A2Q3.h"

#include <cstring>

using namespace d2game_quests_a2;

namespace D2Game {
uint8_t __fastcall OnEndCallback(::SGAMEDATA * pGame, D2QuestDataStrc * pQuestData);
}

namespace {

namespace A2Q3 = D2Game::Quests::QUESTS::A2Q3;

constexpr int16_t kDrognan = 0xb1;

void Unset(D2BitBufferStrc * pRecord, eD2Quests nQuest, eD2QuestState eState) {
    D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, eState);
}

// The Act II environment (time of day, eclipse) restored on scope exit, after the act is loaded.
class EnvScope {
public:
    explicit EnvScope(::SGAMEDATA * pGame) {
        D2Game::GAME::Level::EnsureDrlgActLoaded(pGame, 1);
        if (pGame->pAct[1]) {
            mpEnv = D2Common::DUNGEON::Dungeon::DrlgEnvGetEnvironmentFromAct(pGame->pAct[1]);
            memcpy(&mtSaved, mpEnv, sizeof(mtSaved));
        }
    }
    ~EnvScope() {
        if (mpEnv) {
            memcpy(mpEnv, &mtSaved, sizeof(mtSaved));
        }
    }
    EnvScope(const EnvScope &) = delete;
    EnvScope & operator=(const EnvScope &) = delete;
    D2DrlgEnvironmentStrc * Get() const { return mpEnv; }

private:
    D2DrlgEnvironmentStrc * mpEnv = nullptr;
    D2DrlgEnvironmentStrc mtSaved;
};

}  // namespace

TEST_CASE("quests: A2Q3 Tainted Sun gossip follows the quest state") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa2SunTalk");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheTaintedSun);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    pQuest->sQuestGUID.nPlayerCount = 0;
    ScopedNpc tDrognan(tPlayer, kDrognan);
    REQUIRE(tDrognan.Get() != nullptr);
    auto Talk = [&]() { return Gossip(A2Q3::NpcActivateCallback, pQuest, tPlayer, tDrognan.Get()); };

    // States 1..3 map to rows 0..2 (gdwQ10QuestStateMessages {-1,0,1,2,3,0}); 0 and >= 4 are silent.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    CHECK(Talk().empty());
    for (uint8_t n = 1; n <= 3; n++) {
        CAPTURE(n);
        pQuest->nStateFlag = n;
        CHECK(Talk() == GossipStrings(pQuest, n - 1, kDrognan));
    }
    pQuest->nStateFlag = 4;
    CHECK(Talk().empty());
    // Closed or completed: silent.
    pQuest->nStateFlag = 1;
    pQuest->bIsNotIntroduction = 0;
    CHECK(Talk().empty());
    pQuest->bIsNotIntroduction = 1;
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    CHECK(Talk().empty());
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    // CannotComplete: silent; RewardAwaits wins over it with row 3.
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_CannotCompleteQuestInGame);
    CHECK(Talk().empty());
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    CHECK(Talk() == GossipStrings(pQuest, 3, kDrognan));
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_CannotCompleteQuestInGame);
    // A listed participant: row 4.
    Q::AddPlayerToList(&pQuest->sQuestGUID, (int32_t)UnitGetId(tPlayer.pUnit));
    CHECK(Talk() == GossipStrings(pQuest, 4, kDrognan));
    CHECK_FALSE(GossipStrings(pQuest, 4, kDrognan).empty());

    // ActiveFilter: RewardAwaits for the town npcs; Drognan at state 1; Completed never.
    pQuest->nStateFlag = 2;
    CHECK_FALSE(A2Q3::ActiveFilter(pQuest, kDrognan, tPlayer.pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 1;
    CHECK(A2Q3::ActiveFilter(pQuest, kDrognan, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A2Q3::ActiveFilter(pQuest, 0xb0, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    for (int32_t nNpc : {0xb0, 0xaf, 0xc6, 199, 0xb1, 0xca, 0xf4, 0xd2, 200, 0xc9}) {
        CAPTURE(nNpc);
        CHECK(A2Q3::ActiveFilter(pQuest, nNpc, tPlayer.pUnit, pRecord, nullptr));
    }
    CHECK_FALSE(A2Q3::ActiveFilter(pQuest, 0x14b, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    CHECK_FALSE(A2Q3::ActiveFilter(pQuest, 0xb0, tPlayer.pUnit, pRecord, nullptr));
}

TEST_CASE("quests: A2Q3 the record helpers write the steps and the lock-out") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "qa2SunRecord");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheTaintedSun);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    UNIT * pUnit = tPlayer.pUnit;

    // UpdateQuestRecord: >= 1 Step0x02; 2 adds Step0x03; 3 adds Step0x04.
    pQuest->nStateFlag = 0;
    A2Q3::UpdateQuestRecord(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x02));
    pQuest->nStateFlag = 2;
    A2Q3::UpdateQuestRecord(pGame, pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x02));
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x03));
    CHECK_FALSE(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x04));
    pQuest->nStateFlag = 3;
    A2Q3::UpdateQuestRecord(pGame, pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x04));
    // Completed or RewardAwaits: untouched.
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x04);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    A2Q3::UpdateQuestRecord(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x04));
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    A2Q3::UpdateQuestRecord(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x04));

    // SetCannotComplete: Completed or RewardAwaits leave it; else CannotComplete and the 0x5d packet
    // (SendQuestStatePacket(unit, 10, 0): quest 10, status 0xc).
    tPlayer.Drain();
    A2Q3::SetCannotComplete(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_CannotCompleteQuestInGame));
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    A2Q3::SetCannotComplete(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(QuestAlert(tPlayer).empty());
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    A2Q3::SetCannotComplete(pGame, pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_CannotCompleteQuestInGame));
    const std::vector<uint8_t> aAlert = QuestAlert(tPlayer);
    REQUIRE(aAlert.size() == 6);
    CHECK(aAlert[1] == 10);
    CHECK(aAlert[3] == 0xc);

    // NotifyTaintedSunComplete: an Act II quest sends nothing to a player in Act I, whatever the bits.
    tPlayer.Drain();
    A2Q3::NotifyTaintedSunComplete(pGame, pUnit, nullptr);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    A2Q3::NotifyTaintedSunComplete(pGame, pUnit, nullptr);
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_CannotCompleteQuestInGame);
    A2Q3::NotifyTaintedSunComplete(pGame, pUnit, nullptr);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_FinishedInPreviousGame);
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted);
    A2Q3::NotifyTaintedSunComplete(pGame, pUnit, nullptr);
    CHECK(QuestAlert(tPlayer).empty());

    // PlayCompletionSound: sound 0x34 only with JustCompleted.
    pUnit->uSideData.pServerSide.nEventSound = 0;
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted);
    A2Q3::PlayCompletionSound(pGame, pUnit, nullptr);
    CHECK(pUnit->uSideData.pServerSide.nEventSound == 0);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted);
    A2Q3::PlayCompletionSound(pGame, pUnit, nullptr);
    CHECK(pUnit->uSideData.pServerSide.nEventSound == 0x34);
    pUnit->uSideData.pServerSide.nEventSound = 0;
    // PropagateRewardToParty: a player in no party (id 0xffff) reaches nobody.
    A2Q3::PropagateRewardToParty(pGame, pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted));
    // The darkness and sun packets go only to clients in Act II: nothing for this player.
    tPlayer.Drain();
    A2Q3::SendDarknessPacket(pGame, pUnit, nullptr);
    A2Q3::SendSunRestoredPacket(pGame, pUnit, nullptr);
    CHECK(tPlayer.Drain().empty());

    // CheckViperAmuletRoomComplete: the player's room level against the altar level.
    D2QuestDataA2Q3Strc * pBlock = pQuest->pQuestSpecificData.pA2Q3;
    const int32_t nLevel = D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(D2Common::Units::UnitGetRoom(pUnit));
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted);
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_FinishedInPreviousGame);
    pBlock->nAltarLevelId = nLevel + 1;
    A2Q3::CheckViperAmuletRoomComplete(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits));
    pBlock->nAltarLevelId = nLevel;
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_FinishedInPreviousGame);
    A2Q3::CheckViperAmuletRoomComplete(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits));
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_FinishedInPreviousGame);
    A2Q3::CheckViperAmuletRoomComplete(pGame, pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits));
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted));

    // Leaving: off the participant list.
    const int32_t nGuid = (int32_t)UnitGetId(pUnit);
    Q::AddPlayerToList(&pBlock->sPlayerGUID, nGuid);
    D2QuestArgStrc tLeave = MakeArg(pGame, 10, pUnit, nullptr);
    A2Q3::PlayerLeavesGameCallback(pQuest, &tLeave);
    bool bListed = false;
    for (int i = 0; i < pBlock->sPlayerGUID.nPlayerCount; i++) {
        bListed = bListed || pBlock->sPlayerGUID.aPlayerGUID[i] == nGuid;
    }
    CHECK_FALSE(bListed);
}

TEST_CASE("quests: A2Q3 the sun darkens with Act II loaded and the timer and level callbacks") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qa2SunDark");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    EnvScope tEnv(pGame);
    REQUIRE(tEnv.Get() != nullptr);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheTaintedSun);
    D2QuestDataA2Q3Strc * pBlock = pQuest->pQuestSpecificData.pA2Q3;
    D2BitBufferStrc * pRecord = Record(tPlayer);

    // TimerCheckDarkness: already dark -> nothing; else BeginTaintedSun (state 1, eclipse on) and the
    // records step.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    pBlock->bDarknessTimerArmed = 1;
    pBlock->bSunDarkened = true;
    CHECK(A2Q3::TimerCheckDarkness(pGame, pQuest) == 1);
    CHECK(pBlock->bDarknessTimerArmed == 0);
    CHECK(pQuest->nStateFlag == 0);
    pBlock->bSunDarkened = false;
    tEnv.Get()->bEclipse = 0;
    CHECK(A2Q3::TimerCheckDarkness(pGame, pQuest) == 1);
    CHECK(pBlock->bSunDarkened);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(tEnv.Get()->bEclipse == 1);
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x02));
    // IsTaintedSunComplete: state >= 4, or the quest closed.
    CHECK_FALSE(A2Q3::IsTaintedSunComplete(pGame));
    pQuest->nStateFlag = 4;
    CHECK(A2Q3::IsTaintedSunComplete(pGame));
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 1;
    CHECK(A2Q3::IsTaintedSunComplete(pGame));
    pQuest->bIsNotIntroduction = 1;

    // InitTaintedSunForAct: Act II only, and only with the init pending.
    tEnv.Get()->bEclipse = 0;
    pBlock->bSunDarkened = false;
    pBlock->bViperAmuletInitPending = 1;
    A2Q3::InitTaintedSunForAct(pGame, 0);
    CHECK(pBlock->bViperAmuletInitPending == 1);
    A2Q3::InitTaintedSunForAct(pGame, 1);
    CHECK(pBlock->bViperAmuletInitPending == 0);
    CHECK(pBlock->bSunDarkened);
    CHECK(tEnv.Get()->bEclipse == 1);
    A2Q3::InitTaintedSunForAct(pGame, 1);
    CHECK(pBlock->bViperAmuletInitPending == 0);
    // GetTaintedSunFlag reads bTaintedSunStartedFailed.
    pBlock->bTaintedSunStartedFailed = true;
    CHECK(A2Q3::GetTaintedSunFlag(pQuest) == 1);
    pBlock->bTaintedSunStartedFailed = false;
    CHECK(A2Q3::GetTaintedSunFlag(pQuest) == 0);

    // ChangedLevelCallback: entering the Far Oasis (0x2c) or Lost City (0x2d) at state 0 arms one
    // timer of 15..17 seconds.
    pQuest->nStateFlag = 0;
    pBlock->bDarknessTimerArmed = 0;
    D2QuestTimerStrc * pHead = pGame->pQuestControl->pTimer;
    D2QuestArgStrc tOasis = MakeLevelArg(pGame, tPlayer.pUnit, 0x2b, 0x2c);
    A2Q3::ChangedLevelCallback(pQuest, &tOasis);
    CHECK(pBlock->bDarknessTimerArmed == 1);
    CHECK(pGame->pQuestControl->pTimer != pHead);
    D2QuestTimerStrc * pArmed = pGame->pQuestControl->pTimer;
    D2QuestArgStrc tCity = MakeLevelArg(pGame, tPlayer.pUnit, 0x2c, 0x2d);
    A2Q3::ChangedLevelCallback(pQuest, &tCity);
    CHECK(pGame->pQuestControl->pTimer == pArmed);
    // Entering Lut Gholein with the init pending darkens the sun and clears it.
    tEnv.Get()->bEclipse = 0;
    pBlock->bViperAmuletInitPending = 1;
    D2QuestArgStrc tTown = MakeLevelArg(pGame, tPlayer.pUnit, 0x29, 0x28);
    A2Q3::ChangedLevelCallback(pQuest, &tTown);
    CHECK(pBlock->bViperAmuletInitPending == 0);
    CHECK(tEnv.Get()->bEclipse == 1);
    CHECK(pQuest->nStateFlag == 1);
    // Leaving Lut Gholein at state 2 moves to state 3; at another state it stays.
    pQuest->nStateFlag = 2;
    D2QuestArgStrc tLeave = MakeLevelArg(pGame, tPlayer.pUnit, 0x28, 0x29);
    A2Q3::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    A2Q3::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);

    // OnEndCallback: at state 4 the journal moves to 3; always returns 1.
    pQuest->nStateFlag = 4;
    pQuest->nStateFlagPrev = 2;
    pBlock->field_0x06 = 1;
    CHECK(D2Game::OnEndCallback(pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(pBlock->field_0x06 == 0);
    pQuest->nStateFlag = 3;
    CHECK(D2Game::OnEndCallback(pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 3);
}

TEST_CASE("quests: A2Q3 a rejoining player resumes the darkness from the record") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa2SunJoin");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    EnvScope tEnv(pGame);
    REQUIRE(tEnv.Get() != nullptr);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheTaintedSun);
    D2QuestDataA2Q3Strc * pBlock = pQuest->pQuestSpecificData.pA2Q3;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pFlags = pGame->pQuestControl->pQuestFlags;
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, tPlayer.pUnit, nullptr);
    pQuest->bIsNotIntroduction = 1;

    // No Step0x02: nothing.
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    A2Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    // Step0x02 only: state 1, prev 1, the sun darkened.
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x02);
    pBlock->bSunDarkened = false;
    A2Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bSunDarkened);
    // Step0x03: state 2, prev 2; Step0x04: state 3, prev 2.
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x03);
    A2Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 2);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x04);
    A2Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    // Completed or RewardAwaits: the game record gets JustCompleted, nothing else.
    ClearGameFlag(pGame, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    pQuest->nStateFlag = 0;
    A2Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(Has(pFlags, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted));
    CHECK(pQuest->nStateFlag == 0);
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    ClearGameFlag(pGame, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    A2Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(Has(pFlags, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted));

    // OnViperAmuletInit: the object's GUID, and at state <= 1 the darkness starts (state 3) and the
    // journal goes to 2 when still 0; the object takes nViperAmuletUpdateFlag as its mode.
    ScopedObject tAmulet(tPlayer, 0x40);
    REQUIRE(tAmulet.Get() != nullptr);
    D2ObjectInitFnArg tInit;
    memset(&tInit, 0, sizeof(tInit));
    tInit.pGame = pGame;
    tInit.pObject = tAmulet.Get();
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    pBlock->bSunDarkened = false;
    pBlock->nViperAmuletUpdateFlag = 2;
    A2Q3::OnViperAmuletInit(pQuest, &tInit);
    CHECK(pBlock->bViperAmuletInitialized);
    CHECK(pBlock->nViperAmuletUnitGUID == (int32_t)UnitGetId(tAmulet.Get()));
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);  // BeginTaintedSun already broadcast journal state 1
    CHECK(pBlock->bSunDarkened);
    CHECK(UnitGetMode(tAmulet.Get()) == OBJECT_MODE_OPENED);
    // Past state 1 with journal 0: only the journal moves to 2.
    pQuest->nStateFlagPrev = 0;
    A2Q3::OnViperAmuletInit(pQuest, &tInit);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    // Closed quest: only the GUID and the mode.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 0;
    pBlock->nViperAmuletUpdateFlag = 0;
    A2Q3::OnViperAmuletInit(pQuest, &tInit);
    CHECK(pQuest->nStateFlag == 0);
    CHECK(UnitGetMode(tAmulet.Get()) == OBJECT_MODE_NEUTRAL);

    // SequenceFilter: live and not at 5 -> true; closed -> chains to the quest named by
    // nSequenceQuestId (11 = QUESTINT_TheArcaneSanctuary).
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 2;
    CHECK(A2Q3::SequenceFilter(pQuest));
}

TEST_CASE("quests: A2Q3 Drognan's and the reward answers move the quest and close the reward") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(5, "qa2SunMsg");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheTaintedSun);
    D2QuestDataStrc * pArcane = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pFlags = pGame->pQuestControl->pQuestFlags;
    ScopedNpc tDrognan(tPlayer, kDrognan);
    REQUIRE(tDrognan.Get() != nullptr);
    pQuest->bIsNotIntroduction = 1;

    // 0x15c from another npc: nothing.
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 1;
    Message(A2Q3::ScrollMessageCallback, pQuest, tPlayer, 0xb0, 0x15c);
    CHECK(pQuest->nStateFlag == 1);
    // 0x15c from Drognan: journal 2, state 2 and the records step (Step0x02 + Step0x03).
    Message(A2Q3::ScrollMessageCallback, pQuest, tPlayer, kDrognan, 0x15c);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x03));
    // Again: no change.
    Message(A2Q3::ScrollMessageCallback, pQuest, tPlayer, kDrognan, 0x15c);
    CHECK(pQuest->nStateFlag == 2);

    // A reward answer (0x16a..0x174) with RewardAwaits: Completed, the player listed, gossip sent.
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    tPlayer.Drain();
    Message(A2Q3::ScrollMessageCallback, pQuest, tPlayer, kDrognan, 0x16a, tDrognan.Get());
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits));
    CHECK(Q::HasPlayerParticipated(pQuest, nGuid));
    CHECK(pQuest->nStateFlag == 2);
    // With JustCompleted on a live quest: journal 0xd, state 5, the sequence filter runs. The chained
    // Arcane Sanctuary filter is kept live and short of its end so it returns at once.
    pArcane->bIsNotIntroduction = 1;
    pArcane->nStateFlag = 1;
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted);
    Message(A2Q3::ScrollMessageCallback, pQuest, tPlayer, kDrognan, 0x174, tDrognan.Get());
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    // A closed quest with RewardAwaits: the game record gets JustCompleted.
    pQuest->bIsNotIntroduction = 0;
    ClearGameFlag(pGame, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted);
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    Message(A2Q3::ScrollMessageCallback, pQuest, tPlayer, kDrognan, 0x16f, tDrognan.Get());
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed));
    CHECK(Has(pFlags, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted));
    // Another message index: nothing.
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    Message(A2Q3::ScrollMessageCallback, pQuest, tPlayer, kDrognan, 0x175, tDrognan.Get());
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits));
}

TEST_CASE("quests: A2Q3 the altar refuses a player with the amulet and drops it otherwise") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "qa2SunAltar");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    EnvScope tEnv(pGame);
    REQUIRE(tEnv.Get() != nullptr);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheTaintedSun);
    D2QuestDataA2Q3Strc * pBlock = pQuest->pQuestSpecificData.pA2Q3;
    D2QuestDataA2Q2Strc * pStaff = Quest(pGame, QUESTINT_TheHoradricStaff)->pQuestSpecificData.pA2Q2;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pFlags = pGame->pQuestControl->pQuestFlags;
    UNIT * pUnit = tPlayer.pUnit;
    const std::vector<uint32_t> aBefore = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
    constexpr uint32_t kGold = 0x20646c67;  // "gld "

    ScopedObject tAltar(tPlayer, 0x40);
    REQUIRE(tAltar.Get() != nullptr);
    D2ObjectOperateFnArg tOp;
    memset(&tOp, 0, sizeof(tOp));
    tOp.sArg.pGame = pGame;
    tOp.sArg.hObject = tAltar.Get();
    tOp.hPlayer = pUnit;
    tOp.pSeed = &tAltar.Get()->sSeed;
    tOp.nObjectClassId = UnitGetClass(tAltar.Get());

    // Done (RewardAwaits) and the staff quest done: refused with sound 0x13.
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    pUnit->uSideData.pServerSide.nEventSound = 0;
    CHECK(A2Q3::OperateFuncActivateTaintedSunAltar(&tOp) == 0);
    CHECK(pUnit->uSideData.pServerSide.nEventSound == 0x13);
    pUnit->uSideData.pServerSide.nEventSound = 0;
    Unset(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    // Not neutral: nothing.
    D2Common::Units::ChangeAnimMode(tAltar.Get(), OBJECT_MODE_OPENED);
    CHECK(A2Q3::OperateFuncActivateTaintedSunAltar(&tOp) == 0);
    CHECK(D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM).size() == aBefore.size());

    // Live quest: the altar room and level stored, state 4, the sun restored, the reward bits set
    // (the player stands in the altar's room level), one amulet per player lacking vip/hst with the
    // staff quest open, magic chest drops and 5..9 gold piles, nVipCount up, and the end timer.
    D2Common::Units::ChangeAnimMode(tAltar.Get(), OBJECT_MODE_NEUTRAL);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 3;
    tEnv.Get()->bEclipse = 1;
    pBlock->bSunDarkened = true;
    pStaff->nVipCount = 0;
    ClearGameFlag(pGame, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_CannotCompleteQuestInGame);
    D2QuestTimerStrc * pHead = pGame->pQuestControl->pTimer;
    CHECK(A2Q3::OperateFuncActivateTaintedSunAltar(&tOp) == 0);
    CHECK(UnitGetMode(tAltar.Get()) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->pAltarRoom == D2Common::Units::UnitGetRoom(tAltar.Get()));
    CHECK(pBlock->nAltarLevelId == D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pBlock->pAltarRoom));
    CHECK(pBlock->nViperAmuletUnitGUID == (int32_t)UnitGetId(tAltar.Get()));
    CHECK(pBlock->bTaintedSunStartedFailed);
    CHECK_FALSE(pBlock->bSunDarkened);
    CHECK(tEnv.Get()->bEclipse == 0);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits));
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted));
    CHECK_FALSE(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(Has(pFlags, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted));
    CHECK(pUnit->uSideData.pServerSide.nEventSound == 0x34);
    CHECK(pBlock->nViperAmuletDropCount == 1);
    CHECK(tAltar.Get()->dwDropItemCode == kCodeVip);
    CHECK(CountNewItems(pGame, aBefore, kCodeVip) == 1);
    CHECK(pStaff->nVipCount == 1);
    CHECK(CountNewItems(pGame, aBefore, kGold) >= 5);
    CHECK(pGame->pQuestControl->pTimer != pHead);
    D2GamePlayersTest::RemoveGroundItemsExcept(pGame, aBefore);
    pUnit->uSideData.pServerSide.nEventSound = 0;

    // Closed quest: the amulet still drops for a needy player, no state change.
    D2Common::Units::ChangeAnimMode(tAltar.Get(), OBJECT_MODE_NEUTRAL);
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 0;
    pStaff->nVipCount = 0;
    Unset(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    CHECK(A2Q3::OperateFuncActivateTaintedSunAltar(&tOp) == 0);
    CHECK(UnitGetMode(tAltar.Get()) == OBJECT_MODE_OPERATING);
    CHECK(pQuest->nStateFlag == 0);
    CHECK(pBlock->nViperAmuletDropCount == 1);
    CHECK(CountNewItems(pGame, aBefore, kCodeVip) == 1);
    CHECK(pStaff->nVipCount == 1);
    CHECK(CountNewItems(pGame, aBefore, kGold) >= 5);
    D2GamePlayersTest::RemoveGroundItemsExcept(pGame, aBefore);

    // CountPlayersNeedingViperAmulet: not with vip, not with hst, not with the staff quest done.
    pBlock->nViperAmuletDropCount = 0;
    REQUIRE(GiveQuestItem(tPlayer, "vip") != nullptr);
    A2Q3::CountPlayersNeedingViperAmulet(pGame, pUnit, nullptr);
    CHECK(pBlock->nViperAmuletDropCount == 0);
    Q::RemoveQuestItemFromPlayer(pGame, pUnit, kCodeVip);
    REQUIRE(GiveQuestItem(tPlayer, "hst") != nullptr);
    A2Q3::CountPlayersNeedingViperAmulet(pGame, pUnit, nullptr);
    CHECK(pBlock->nViperAmuletDropCount == 0);
    Q::RemoveQuestItemFromPlayer(pGame, pUnit, kCodeHst);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    A2Q3::CountPlayersNeedingViperAmulet(pGame, pUnit, nullptr);
    CHECK(pBlock->nViperAmuletDropCount == 0);
    Unset(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    A2Q3::CountPlayersNeedingViperAmulet(pGame, pUnit, nullptr);
    CHECK(pBlock->nViperAmuletDropCount == 1);
}
