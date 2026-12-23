// Redivivus' own code, not recovered from any Blizzard binary.
//
// A2Q6 The Seven Tombs driven through its callbacks, filters, timers and object functions with a
// player in the shared game (Act I town). Expected values are the branches of the 1.14d functions
// (Source/D2Game/Quests/A2Q6.cpp) and the A2Q6 row of docs/quests.md.
#include "Redivivus/Server/test/engine/d2game_quests/quests_a2_fixture.h"

#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Quests/A2Q3.h"
#include "Source/D2Game/Quests/A2Q6.h"

#include <algorithm>

using namespace d2game_quests_a2;

namespace {

namespace A2Q6 = D2Game::Quests::QUESTS::A2Q6;

constexpr int16_t kTyrael = 0xfb;
constexpr int16_t kJerhyn = 0xc9;
constexpr int16_t kMeshif = 0xd2;

bool HasBytes(const std::vector<uint8_t> & aStream, std::initializer_list<uint8_t> aBytes) {
    return std::search(aStream.begin(), aStream.end(), aBytes.begin(), aBytes.end()) != aStream.end();
}

void Unset(D2BitBufferStrc * pRecord, eD2Quests nQuest, eD2QuestState eState) {
    D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, eState);
}

}  // namespace

TEST_CASE("quests: A2Q6 town gossip follows the record steps and the live state") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa2TombsTalk");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    pQuest->sQuestGUID.nPlayerCount = 0;

    // Tyrael (0xfb) speaks row 2 only once Duriel is dead (nDurielState 2).
    ScopedNpc tTyrael(tPlayer, kTyrael);
    REQUIRE(tTyrael.Get() != nullptr);
    pBlock->nDurielState = 0;
    CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tTyrael.Get()).empty());
    pBlock->nDurielState = 2;
    CHECK_FALSE(GossipStrings(pQuest, 2, kTyrael).empty());
    CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tTyrael.Get()) == GossipStrings(pQuest, 2, kTyrael));

    // JustCompleted: each of the six town npcs says row 6 until its own step bit is set.
    struct Line {
        int16_t nNpc;
        eD2QuestState eStep;
        uint16_t nMessage;
    };
    const Line aLines[] = {
        {0xb0, QUESTSTATE_Step0x06, 0x1bd}, {0xaf, QUESTSTATE_Step0x07, 0x1be}, {0xb1, QUESTSTATE_Step0x08, 0x1c1},
        {0xca, QUESTSTATE_Step0x09, 0x1bc}, {0xf4, QUESTSTATE_Step0x10, 0x1c4}, {0xb2, QUESTSTATE_Step0x11, 0x1bf},
    };
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);
    for (const Line & l : aLines) {
        CAPTURE(l.nNpc);
        ScopedNpc tNpc(tPlayer, l.nNpc);
        REQUIRE(tNpc.Get() != nullptr);
        CHECK_FALSE(GossipStrings(pQuest, 6, l.nNpc).empty());
        CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tNpc.Get()) == GossipStrings(pQuest, 6, l.nNpc));
        // The npc's own message (ScrollMessageCallback switch) sets the step; then no row 6.
        Message(A2Q6::ScrollMessageCallback, pQuest, tPlayer, l.nNpc, l.nMessage);
        CHECK(Has(pRecord, QUEST_TheSevenTombs, l.eStep));
        CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tNpc.Get()) != GossipStrings(pQuest, 6, l.nNpc));
    }
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);

    ScopedNpc tAtma(tPlayer, 0xb0);
    ScopedNpc tMeshif(tPlayer, kMeshif);
    REQUIRE(tAtma.Get() != nullptr);
    REQUIRE(tMeshif.Get() != nullptr);
    // Step0x03 (Duriel dead): row 3 for anyone.
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x03);
    CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()) == GossipStrings(pQuest, 3, 0xb0));
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x03);
    // Step0x04: Meshif row 5, others row 4.
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x04);
    CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tMeshif.Get()) == GossipStrings(pQuest, 5, kMeshif));
    CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()) == GossipStrings(pQuest, 4, 0xb0));
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x04);

    // No steps, state 0: silent. State n picks gdwQ12QuestStateMessages[n] = n - 1.
    pQuest->nStateFlag = 0;
    CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()).empty());
    for (uint8_t nState = 1; nState <= 3; nState++) {
        CAPTURE(nState);
        pQuest->nStateFlag = nState;
        CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()) == GossipStrings(pQuest, nState - 1, 0xb0));
    }
    // State 2 (row 1) for Drognan is withheld while the game's Arcane Sanctuary is JustCompleted.
    ScopedNpc tDrognan(tPlayer, 0xb1);
    REQUIRE(tDrognan.Get() != nullptr);
    pQuest->nStateFlag = 2;
    Q::SetQuestRecordState(pGame, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted);
    CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tDrognan.Get()).empty());
    ClearGameFlag(pGame, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted);
    CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tDrognan.Get()) == GossipStrings(pQuest, 1, 0xb1));
    // State 4 and up without JustCompleted: silent; Completed without JustCompleted: silent.
    pQuest->nStateFlag = 4;
    CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()).empty());
    pQuest->nStateFlag = 1;
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()).empty());
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    // A participant hears row 4.
    Q::AddPlayerToList(&pQuest->sQuestGUID, (int32_t)UnitGetId(tPlayer.pUnit));
    CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()) == GossipStrings(pQuest, 4, 0xb0));
}

TEST_CASE("quests: A2Q6 Jerhyn and Meshif dialogs move the state and complete the quest") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa2TombsMsg");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;
    D2QuestDataStrc * pSun = Quest(pGame, QUESTINT_TheTaintedSun);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tJerhyn(tPlayer, kJerhyn);
    REQUIRE(tJerhyn.Get() != nullptr);

    // Jerhyn 0x1ae: the gossip packet 0x27, state 2, bJerhynSpokeFlag, slot 2 hooked, and the Tainted
    // Sun's sequence filter runs (A2Q3 SequenceFilter: live and not at 5, it returns without a change).
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    pQuest->sStateFunctions.pCallback[2] = nullptr;
    pSun->bIsNotIntroduction = 1;
    pSun->nStateFlag = 0;
    tPlayer.Drain();
    Message(A2Q6::ScrollMessageCallback, pQuest, tPlayer, kJerhyn, 0x1ae, tJerhyn.Get());
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pBlock->bJerhynSpokeFlag == 1);
    CHECK(pQuest->sStateFunctions.pCallback[2] == A2Q6::NpcDeactivateCallback);
    CHECK(pSun->nStateFlag == 0);
    CHECK(HasBytes(tPlayer.Drain(), {0x27}));

    // Closing Jerhyn's dialog: prev 1, flag cleared, slot 2 unhooked, and UpdateQuestRecordStep stamps
    // Step0x02 (state >= 2, not completed).
    D2QuestArgStrc tDeact = MakeArg(pGame, 2, tPlayer.pUnit, tJerhyn.Get());
    A2Q6::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bJerhynSpokeFlag == 0);
    CHECK(pQuest->sStateFunctions.pCallback[2] == nullptr);
    CHECK(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x02));
    // No flag set: nothing.
    pQuest->nStateFlagPrev = 0x22;
    A2Q6::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 0x22);

    // Jerhyn 0x1ba needs Step0x03; with it and JustCompleted: state 5, Dragoneye flag, Step3 -> Step4.
    pQuest->nStateFlag = 3;
    Message(A2Q6::ScrollMessageCallback, pQuest, tPlayer, kJerhyn, 0x1ba, tJerhyn.Get());
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pBlock->bDragoneyeSpokenFlag == 0);
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x03);
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);
    Message(A2Q6::ScrollMessageCallback, pQuest, tPlayer, kJerhyn, 0x1ba, tJerhyn.Get());
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pBlock->bDragoneyeSpokenFlag == 1);
    CHECK(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x04));
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x03));
    CHECK(pQuest->sStateFunctions.pCallback[2] == A2Q6::NpcDeactivateCallback);
    // Other Jerhyn messages are ignored.
    Message(A2Q6::ScrollMessageCallback, pQuest, tPlayer, kJerhyn, 0x1bb, tJerhyn.Get());
    CHECK(pQuest->nStateFlag == 5);
    // Closing with the Dragoneye flag: prev 6.
    A2Q6::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 6);
    CHECK(pBlock->bDragoneyeSpokenFlag == 0);

    // Meshif 0x1c2 needs Step0x04; with Horadric Staff completed it strips hst/vip/msf; with
    // JustCompleted the game record gets JustCompleted, state 5, prev 0xd; always Completed, Step4
    // cleared, the player listed.
    Message(A2Q6::ScrollMessageCallback, pQuest, tPlayer, kMeshif, 0x1c1);
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed));
    REQUIRE(GiveQuestItem(tPlayer, "vip") != nullptr);
    REQUIRE(HasItem(tPlayer, kCodeVip));
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    ClearGameFlag(pGame, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);
    pQuest->nStateFlag = 4;
    tPlayer.Drain();
    Message(A2Q6::ScrollMessageCallback, pQuest, tPlayer, kMeshif, 0x1c2);
    CHECK_FALSE(HasItem(tPlayer, kCodeVip));
    CHECK(GameFlag(pGame, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted));
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x04));
    CHECK(Q::HasPlayerParticipated(pQuest, (int32_t)UnitGetId(tPlayer.pUnit)));
    // SendQuestInfoToUnit: the 0x28 player quest record packet.
    CHECK(HasBytes(tPlayer.Drain(), {0x28}));
}

TEST_CASE("quests: A2Q6 Tyrael's portal is refused in town and the dialog close broadcasts state 4") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(6, "qa2Tyrael");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;
    ScopedNpc tTyrael(tPlayer, kTyrael);
    REQUIRE(tTyrael.Get() != nullptr);

    // Tyrael 0x12e from the Rogue Encampment: SpawnPortal refuses a town caster (sound 0x18 on the
    // player, SkillsServer.cpp town test), so no state 4 and no lock; the in-progress flag drops again.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 3;
    pBlock->bTyraelPortalSpawnLock = 0;
    pBlock->bTyraelPortalFlag = 0;
    tPlayer.pUnit->uSideData.pServerSide.nEventSound = 0;
    Message(A2Q6::ScrollMessageCallback, pQuest, tPlayer, kTyrael, 0x12e, tTyrael.Get());
    CHECK(tPlayer.pUnit->uSideData.pServerSide.nEventSound == 0x18);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pBlock->bTyraelPortalSpawnLock == 0);
    CHECK(pBlock->bPortalSpawnInProgress == 0);
    // Locked or another message: SpawnPortal is not reached.
    tPlayer.pUnit->uSideData.pServerSide.nEventSound = 0;
    pBlock->bTyraelPortalSpawnLock = 1;
    Message(A2Q6::ScrollMessageCallback, pQuest, tPlayer, kTyrael, 0x12e, tTyrael.Get());
    Message(A2Q6::ScrollMessageCallback, pQuest, tPlayer, kTyrael, 0x12d, tTyrael.Get());
    CHECK(tPlayer.pUnit->uSideData.pServerSide.nEventSound == 0);

    // Closing Tyrael with bTyraelPortalFlag: prev 4, flag cleared, slot 2 unhooked; without it nothing.
    D2QuestArgStrc tDeact = MakeArg(pGame, 2, tPlayer.pUnit, tTyrael.Get());
    pQuest->nStateFlagPrev = 0x22;
    A2Q6::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 0x22);
    pBlock->bTyraelPortalFlag = 1;
    pQuest->sStateFunctions.pCallback[2] = A2Q6::NpcDeactivateCallback;
    A2Q6::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(pBlock->bTyraelPortalFlag == 0);
    CHECK(pQuest->sStateFunctions.pCallback[2] == nullptr);
}

TEST_CASE("quests: A2Q6 Duriel's death credits the killer, arms the end timer and opens Tyrael's door") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "qa2Duriel");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tDuriel(tPlayer, 0xd3);
    REQUIRE(tDuriel.Get() != nullptr);
    ScopedObject tDoor(tPlayer, 0x40);
    REQUIRE(tDoor.Get() != nullptr);
    D2Common::Units::ChangeAnimMode(tDoor.Get(), OBJECT_MODE_NEUTRAL);

    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 2;
    pBlock->bTyraelObjectPresent = 1;
    pBlock->nTyraelObjectGUID = (int32_t)UnitGetId(tDoor.Get());
    pQuest->sStateFunctions.pCallback[2] = A2Q6::NpcDeactivateCallback;
    pQuest->sStateFunctions.pCallback[8] = A2Q6::MonsterKilledCallback;
    tPlayer.Drain();
    D2QuestArgStrc tKill = MakeArg(pGame, 8, tPlayer.pUnit, tDuriel.Get());
    A2Q6::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == 3);
    // AddQuestTimer(OnEndCallback, 8) is the new list head.
    D2QuestTimerStrc * pTimer = pGame->pQuestControl->pTimer;
    REQUIRE(pTimer != nullptr);
    CHECK(pTimer->pfUpdate == A2Q6::OnEndCallback);
    CHECK(pTimer->dwTimeout == 8);
    CHECK(pTimer->pQuest == pQuest);
    // The killer with no progress gets Step0x05 (tomb entered).
    CHECK(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x05));
    CHECK(pQuest->sStateFunctions.pCallback[2] == nullptr);
    CHECK(pQuest->sStateFunctions.pCallback[8] == nullptr);
    CHECK(pBlock->bTombEntered == 1);
    CHECK(pBlock->pDurielKillRoom == D2Common::Units::UnitGetRoom(tDuriel.Get()));
    CHECK(pBlock->nDurielState == 2);
    // Tyrael's door goes to mode 1 (opening).
    CHECK(UnitGetMode(tDoor.Get()) == OBJECT_MODE_OPERATING);
    // NotifyPlayersAboutEvent(8): the 0x89 event trigger with type 8.
    CHECK(HasBytes(tPlayer.Drain(), {0x89, 8}));

    // OnEndCallback: prev not 3..5 -> prev 3; returns 1 either way.
    pQuest->nStateFlagPrev = 2;
    CHECK(A2Q6::OnEndCallback(pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 3);
    pQuest->nStateFlagPrev = 5;
    CHECK(A2Q6::OnEndCallback(pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 5);

    // Not introduced: only the bookkeeping, no state change and no credit.
    QuestScope tInner(pGame);
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x05);
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 1;
    pBlock->bTyraelObjectPresent = 0;
    pBlock->nDurielState = 0;
    A2Q6::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == 1);
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x05));
    CHECK(pBlock->nDurielState == 2);
}

TEST_CASE("quests: A2Q6 credit helpers lock out players outside Act II and play the completion sound") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "qa2TombsCred");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2BitBufferStrc * pRecord = Record(tPlayer);

    // SetCannotComplete: no progress -> CannotComplete and 0x5D {quest 0xd, flags 0, status 0xc}.
    tPlayer.Drain();
    CHECK(A2Q6::SetCannotComplete(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_CannotCompleteQuestInGame));
    const std::vector<uint8_t> aAlert = QuestAlert(tPlayer);
    REQUIRE(aAlert.size() == 6);
    CHECK(aAlert[1] == 0xd);
    CHECK(aAlert[2] == 0);
    CHECK(aAlert[3] == 0xc);
    // With Step0x03, Step0x04 or Completed: untouched.
    for (eD2QuestState e : {QUESTSTATE_Step0x03, QUESTSTATE_Step0x04, QUESTSTATE_Completed}) {
        Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_CannotCompleteQuestInGame);
        Set(pRecord, QUEST_TheSevenTombs, e);
        A2Q6::SetCannotComplete(pGame, tPlayer.pUnit, nullptr);
        CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_CannotCompleteQuestInGame));
        Unset(pRecord, QUEST_TheSevenTombs, e);
    }

    // The Act II party helpers need the member to stand in Act II: the player is in Act I.
    A2Q6::SetDurielCompleteOnPartyMember(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted));
    A2Q6::SetTombEntryOnPartyMember(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x05));
    A2Q6::CompleteHoradricStaffOnPartyMember(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed));
    // ... and the in-lair checks need Duriel's Lair (0x49).
    CHECK(A2Q6::CheckDurielLairAndComplete(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x03));
    CHECK(A2Q6::CheckTombEntryAndPropagate(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x05));
    // Any of the progress bits stops the party helpers before the room test.
    for (eD2QuestState e : {QUESTSTATE_Completed, QUESTSTATE_Step0x03, QUESTSTATE_Step0x04, QUESTSTATE_Step0x05}) {
        Set(pRecord, QUEST_TheSevenTombs, e);
        A2Q6::SetDurielCompleteOnPartyMember(pGame, tPlayer.pUnit, nullptr);
        A2Q6::SetTombEntryOnPartyMember(pGame, tPlayer.pUnit, nullptr);
        CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted));
        Unset(pRecord, QUEST_TheSevenTombs, e);
    }
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    A2Q6::CompleteHoradricStaffOnPartyMember(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_JustCompleted));

    // PropagateRewardToParty: nothing without JustCompleted, nothing for a player in no party (0xffff).
    CHECK(A2Q6::PropagateRewardToParty(pGame, tPlayer.pUnit, nullptr) == 0);
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);
    CHECK(A2Q6::PropagateRewardToParty(pGame, tPlayer.pUnit, nullptr) == 0);

    // PlayCompletionSound: JustCompleted -> event sound 0x36 on the player.
    tPlayer.pUnit->uSideData.pServerSide.nEventSound = 0;
    A2Q6::PlayCompletionSoundAll(pGame);
    CHECK(tPlayer.pUnit->uSideData.pServerSide.nEventSound == 0x36);
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);
    tPlayer.pUnit->uSideData.pServerSide.nEventSound = 0;
    CHECK(A2Q6::PlayCompletionSound(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(tPlayer.pUnit->uSideData.pServerSide.nEventSound == 0);

    // NotifySevenTombsComplete: the 0x5D update is only sent inside the quest's act (Act II).
    tPlayer.Drain();
    CHECK(A2Q6::NotifySevenTombsComplete(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(QuestAlert(tPlayer).empty());

    // UpdateQuestRecordStep stamps Step0x02 from state 2 on, never once Completed.
    pQuest->nStateFlag = 1;
    A2Q6::UpdateQuestRecordStep(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x02));
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    pQuest->nStateFlag = 2;
    A2Q6::UpdateQuestRecordStep(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x02));
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    A2Q6::UpdateQuestRecordStep(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x02));

    // Leaving: SetRewardAndFinishFlags drops a listed player holding Completed + RewardAwaits.
    Q::AddPlayerToList(&pQuest->sQuestGUID, (int32_t)UnitGetId(tPlayer.pUnit));
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_RewardAwaits);
    D2QuestArgStrc tLeave = MakeArg(pGame, 10, tPlayer.pUnit, nullptr);
    A2Q6::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, (int32_t)UnitGetId(tPlayer.pUnit)));
}

TEST_CASE("quests: A2Q6 journal status codes follow the record and the live state") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(5, "qa2TombsLog");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pFlags = pGame->pQuestControl->pQuestFlags;
    uint8_t nStatus = 0x77;

    // Act II not open (AbleGoToAct2 clear): 0.
    Unset(pRecord, QUEST_AbleGoToAct2, QUESTSTATE_Completed);
    CHECK(A2Q6::StatusFilter(pQuest, tPlayer.pUnit, pFlags, pRecord, &nStatus));
    CHECK(nStatus == 0);
    Set(pRecord, QUEST_AbleGoToAct2, QUESTSTATE_Completed);
    // The Tyrael placement status wins.
    pBlock->bIzualLocationSet = 1;
    pBlock->nStatusCode = 9;
    CHECK(A2Q6::StatusFilter(pQuest, tPlayer.pUnit, pFlags, pRecord, &nStatus));
    CHECK(nStatus == 9);
    pBlock->bIzualLocationSet = 0;
    // Completed: 0; Step3: 5; Step4: 6.
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    A2Q6::StatusFilter(pQuest, tPlayer.pUnit, pFlags, pRecord, &nStatus);
    CHECK(nStatus == 0);
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x03);
    A2Q6::StatusFilter(pQuest, tPlayer.pUnit, pFlags, pRecord, &nStatus);
    CHECK(nStatus == 5);
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x03);
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x04);
    A2Q6::StatusFilter(pQuest, tPlayer.pUnit, pFlags, pRecord, &nStatus);
    CHECK(nStatus == 6);
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x04);
    // Closed for the game: 0.
    pQuest->bIsNotIntroduction = 0;
    nStatus = 0x77;
    A2Q6::StatusFilter(pQuest, tPlayer.pUnit, pFlags, pRecord, &nStatus);
    CHECK(nStatus == 0);
    // Live: Step5 or state < 3 -> the journal state nStateFlagPrev; else 0xc.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlagPrev = 2;
    pQuest->nStateFlag = 4;
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x05);
    A2Q6::StatusFilter(pQuest, tPlayer.pUnit, pFlags, pRecord, &nStatus);
    CHECK(nStatus == 2);
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x05);
    A2Q6::StatusFilter(pQuest, tPlayer.pUnit, pFlags, pRecord, &nStatus);
    CHECK(nStatus == 0xc);
    pQuest->nStateFlag = 2;
    A2Q6::StatusFilter(pQuest, tPlayer.pUnit, pFlags, pRecord, &nStatus);
    CHECK(nStatus == 2);
}

TEST_CASE("quests: A2Q6 active filter marks Jerhyn, Meshif, Tyrael and the post-win npcs") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qa2TombsBang");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    auto Active = [&](int nNpc) { return A2Q6::ActiveFilter(pQuest, nNpc, tPlayer.pUnit, pRecord, nullptr); };

    // Jerhyn: state 1 without steps, or Step0x03; never once Completed.
    pQuest->nStateFlag = 1;
    CHECK(Active(MONSTERCLASS_JERHYN));
    pQuest->nStateFlag = 2;
    CHECK_FALSE(Active(MONSTERCLASS_JERHYN));
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x03);
    CHECK(Active(MONSTERCLASS_JERHYN));
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    CHECK_FALSE(Active(MONSTERCLASS_JERHYN));
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x03);
    // Meshif: Step0x04.
    CHECK_FALSE(Active(MONSTERCLASS_MESHIF));
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x04);
    CHECK(Active(MONSTERCLASS_MESHIF));
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x04);
    // Tyrael (251): live, tomb entered, portal not yet spawned.
    pQuest->bIsNotIntroduction = 1;
    pBlock->bTombEntered = 1;
    pBlock->bTyraelPortalSpawnLock = 0;
    CHECK(Active(MONSTERCLASS_TYRAEL));
    pBlock->bTyraelPortalSpawnLock = 1;
    CHECK_FALSE(Active(MONSTERCLASS_TYRAEL));
    // Post-win npcs: JustCompleted and their own step clear.
    const struct {
        int nNpc;
        eD2QuestState eStep;
    } aNpcs[] = {
        {MONSTERCLASS_ATMA, QUESTSTATE_Step0x06},     {MONSTERCLASS_WARRIVACT2, QUESTSTATE_Step0x07},
        {MONSTERCLASS_DROGNAN, QUESTSTATE_Step0x08},  {MONSTERCLASS_LYSANDER, QUESTSTATE_Step0x09},
        {MonsterUnitDeckardCain2, QUESTSTATE_Step0x10}, {MONSTERCLASS_FARA, QUESTSTATE_Step0x11},
    };
    for (const auto & n : aNpcs) {
        CAPTURE(n.nNpc);
        CHECK_FALSE(Active(n.nNpc));
        Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);
        CHECK(Active(n.nNpc));
        Set(pRecord, QUEST_TheSevenTombs, n.eStep);
        CHECK_FALSE(Active(n.nNpc));
        Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);
    }
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);
    CHECK_FALSE(Active(MONSTERCLASS_GREIZ));
}

TEST_CASE("quests: A2Q6 level changes advance the state at the true tomb, Duriel's Lair and Canyon") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa2TombsLvl");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    auto Level = [&](int nOld, int nNew) {
        D2QuestArgStrc tArg = MakeLevelArg(pGame, tPlayer.pUnit, nOld, nNew);
        A2Q6::ChangedLevelCallback(pQuest, &tArg);
    };
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);

    // Outside 0x28..0x4a: ignored, even leaving Lut Gholein.
    Q::AddPlayerToList(&pQuest->sQuestGUID, nGuid);
    Level(0x28, 0x27);
    CHECK(Q::HasPlayerParticipated(pQuest, nGuid));
    // Leaving Lut Gholein (old 0x28) into Act II takes the player off the list.
    pQuest->bIsNotIntroduction = 0;
    Level(0x28, 0x29);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, nGuid));

    // The true tomb (cached id): state 2; prev <= 1 -> prev 2 without a broadcast, and the entering
    // player's Step0x02.
    pQuest->bIsNotIntroduction = 1;
    pBlock->bTombEntered = 0;
    pBlock->nHoradricStaffTombLevelId = LEVEL_TalRashasTomb3;
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 1;
    Level(0x2e, LEVEL_TalRashasTomb3);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x02));
    // Already at state 2: nothing.
    pQuest->nStateFlagPrev = 0x22;
    Level(0x2e, LEVEL_TalRashasTomb3);
    CHECK(pQuest->nStateFlagPrev == 0x22);
    // prev > 1 keeps prev and only records the step.
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x02);
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 3;
    Level(0x2e, LEVEL_TalRashasTomb3);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x02));

    // Canyon of the Magi (0x2e): state 0 -> 2 with the step; prev 0 -> prev 1.
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x02);
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    Level(0x29, 0x2e);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x02));
    // A later state and prev set: unchanged.
    pQuest->nStateFlag = 3;
    Level(0x29, 0x2e);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);

    // Duriel's Lair (0x49) once the tomb is entered: state <= 1 -> 2, prev <= 1 -> 2 plus the step.
    pBlock->bTombEntered = 1;
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x02);
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    Level(LEVEL_TalRashasTomb3, LEVEL_ID_ACT2_DURIELS_LAIR);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x02));
    // prev > 1: state only.
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 4;
    Level(LEVEL_TalRashasTomb3, LEVEL_ID_ACT2_DURIELS_LAIR);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 4);
    // State > 1: nothing; another level: nothing.
    pQuest->nStateFlag = 3;
    Level(LEVEL_TalRashasTomb3, LEVEL_ID_ACT2_DURIELS_LAIR);
    Level(LEVEL_TalRashasTomb3, 0x2f);
    CHECK(pQuest->nStateFlag == 3);
}

TEST_CASE("quests: A2Q6 rejoin restores the state from the record and the sequence filter chains on") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "qa2TombsJoin");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, tPlayer.pUnit, nullptr);
    D2QuestArgStrc tJoin = MakeArg(pGame, 0xe, tPlayer.pUnit, nullptr);

    // Event 14 and 13 clear Horadric Staff Step0x09.
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x09);
    A2Q6::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x09));
    // Staff completed: resume and portal-pending flags; Seven Tombs completed: bCompletedPlayerJoined.
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x09);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    pBlock->nStateResumeFlag = 0;
    pBlock->bPortalCreatePending = 0;
    pBlock->bCompletedPlayerJoined = 0;
    A2Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x09));
    CHECK(pBlock->nStateResumeFlag == 1);
    CHECK(pBlock->bPortalCreatePending == 1);
    CHECK(pBlock->bCompletedPlayerJoined == 1);
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    // FinishedInPreviousGame counts as done too.
    pBlock->bCompletedPlayerJoined = 0;
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_FinishedInPreviousGame);
    A2Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->bCompletedPlayerJoined == 1);
    Unset(pRecord, QUEST_TheSevenTombs, QUESTSTATE_FinishedInPreviousGame);
    // Step2 -> prev 1 state 2; Step3 -> 5/5; Step4 -> prev 6 state 5; none -> unchanged.
    struct {
        eD2QuestState eStep;
        uint8_t nPrev;
        uint8_t nState;
    } aSteps[] = {{QUESTSTATE_Step0x02, 1, 2}, {QUESTSTATE_Step0x03, 5, 5}, {QUESTSTATE_Step0x04, 6, 5}};
    for (const auto & s : aSteps) {
        pQuest->nStateFlag = 0x11;
        pQuest->nStateFlagPrev = 0x11;
        Set(pRecord, QUEST_TheSevenTombs, s.eStep);
        A2Q6::PlayerStartedGameCallback(pQuest, &tStart);
        CHECK(pQuest->nStateFlagPrev == s.nPrev);
        CHECK(pQuest->nStateFlag == s.nState);
        Unset(pRecord, QUEST_TheSevenTombs, s.eStep);
    }
    pQuest->nStateFlag = 0x11;
    A2Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0x11);

    // SequenceFilter: live at state 0 -> state 1, then the Tainted Sun's filter decides the result.
    D2QuestDataStrc * pSun = Quest(pGame, QUESTINT_TheTaintedSun);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    pSun->bIsNotIntroduction = 1;
    pSun->nStateFlag = 0;
    const bool bResult = A2Q6::SequenceFilter(pQuest);
    CHECK(pQuest->nStateFlag == 1);
    // A2Q3's filter on a live quest not at 5 returns true without chaining further or a change.
    CHECK(pSun->nStateFlag == 0);
    CHECK(bResult);
    // OnPlayerJoin is an empty stub.
    A2Q6::OnPlayerJoin(pGame, pQuest, tPlayer.pUnit);
    CHECK(pQuest->nStateFlag == 1);
}

TEST_CASE("quests: A2Q6 tomb objects take their mode from the portal and Duriel state") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "qa2TombsObj");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;
    ScopedObject tObj(tPlayer, 0x40);
    REQUIRE(tObj.Get() != nullptr);
    D2ObjectInitFnArg tInit;
    memset(&tInit, 0, sizeof(tInit));
    tInit.pGame = pGame;
    tInit.pObject = tObj.Get();
    tInit.pRoom = D2Common::Units::UnitGetRoom(tObj.Get());
    const int32_t nGuid = (int32_t)UnitGetId(tObj.Get());

    // InitFuncTombChamberObject: mode 2 when closed, portal created or pending; else 0. Records the GUID.
    pQuest->bIsNotIntroduction = 0;
    A2Q6::InitFuncTombChamberObject(&tInit);
    CHECK(pBlock->bChamberObjectPresent == 1);
    CHECK(pBlock->nChamberObjectGUID == nGuid);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPENED);
    pQuest->bIsNotIntroduction = 1;
    pBlock->bPortalCreated = 0;
    pBlock->bPortalCreatePending = 0;
    A2Q6::InitFuncTombChamberObject(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_NEUTRAL);
    pBlock->bPortalCreatePending = 1;
    A2Q6::InitFuncTombChamberObject(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPENED);
    pBlock->bPortalCreatePending = 0;
    pBlock->bPortalCreated = 1;
    D2Common::Units::ChangeAnimMode(tObj.Get(), OBJECT_MODE_NEUTRAL);
    A2Q6::InitFuncTombChamberObject(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPENED);

    // InitFuncTyraelsDoor: mode 2 when closed, else nDurielState.
    pQuest->bIsNotIntroduction = 0;
    A2Q6::InitFuncTyraelsDoor(&tInit);
    CHECK(pBlock->bTyraelObjectPresent == 1);
    CHECK(pBlock->nTyraelObjectGUID == nGuid);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPENED);
    pQuest->bIsNotIntroduction = 1;
    pBlock->nDurielState = 0;
    A2Q6::InitFuncTyraelsDoor(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_NEUTRAL);

    // InitFuncHoradricOrifice: resumed and no portal yet -> TimerCreatePortal armed (1 tick), mode 2.
    pBlock->nStateResumeFlag = 1;
    pBlock->bPortalTimerArmed = 0;
    pBlock->bPortalCreated = 0;
    A2Q6::InitFuncHoradricOrifice(&tInit);
    CHECK(pBlock->bOrificeObjectPresent == 1);
    CHECK(pBlock->nOrificeObjectGUID == nGuid);
    CHECK(pBlock->bPortalTimerArmed == 1);
    REQUIRE(pGame->pQuestControl->pTimer != nullptr);
    CHECK(pGame->pQuestControl->pTimer->pfUpdate == A2Q6::TimerCreatePortal);
    CHECK(pGame->pQuestControl->pTimer->dwTimeout == 1);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPENED);
    // Not resumed, no portal: untouched mode; portal created: mode 2.
    pBlock->nStateResumeFlag = 0;
    D2Common::Units::ChangeAnimMode(tObj.Get(), OBJECT_MODE_NEUTRAL);
    A2Q6::InitFuncHoradricOrifice(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_NEUTRAL);
    pBlock->bPortalCreated = 1;
    A2Q6::InitFuncHoradricOrifice(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPENED);

    // IsPortalNotCreated: !bPortalCreated while live, 0 when closed.
    CHECK(A2Q6::IsPortalNotCreated(pGame) == 0);
    pBlock->bPortalCreated = 0;
    CHECK(A2Q6::IsPortalNotCreated(pGame) == 1);
    pQuest->bIsNotIntroduction = 0;
    CHECK(A2Q6::IsPortalNotCreated(pGame) == 0);

    // OperateStairsToTombs returns before the stairs while the live quest has no portal, or when the
    // stairs are not in mode Walk.
    pQuest->bIsNotIntroduction = 1;
    D2ObjectOperateFnArg tOp;
    memset(&tOp, 0, sizeof(tOp));
    tOp.sArg.pGame = pGame;
    tOp.sArg.hObject = tObj.Get();
    tOp.hPlayer = tPlayer.pUnit;
    tOp.nObjectClassId = UnitGetClass(tObj.Get());
    const ROOM * pRoomBefore = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    CHECK(A2Q6::OperateStairsToTombs(&tOp) == 0);
    pBlock->bPortalCreated = 1;
    D2Common::Units::ChangeAnimMode(tObj.Get(), OBJECT_MODE_NEUTRAL);
    CHECK(A2Q6::OperateStairsToTombs(&tOp) == 0);
    CHECK(D2Common::Units::UnitGetRoom(tPlayer.pUnit) == pRoomBefore);
}

TEST_CASE("quests: A2Q6 the portal timer opens the chamber once its objects exist") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qa2TombsTimer");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;

    // Not pending: disarm and remove (1).
    pBlock->bPortalCreatePending = 0;
    pBlock->bPortalTimerArmed = 1;
    CHECK(A2Q6::TimerCreatePortal(pGame, pQuest) == 1);
    CHECK(pBlock->bPortalTimerArmed == 0);
    // Pending with no chamber or orifice object: keep the timer (0).
    pBlock->bPortalCreatePending = 1;
    pBlock->bChamberObjectPresent = 0;
    pBlock->bOrificeObjectPresent = 0;
    pBlock->bPortalTimerArmed = 1;
    CHECK(A2Q6::TimerCreatePortal(pGame, pQuest) == 0);
    CHECK(pBlock->bPortalTimerArmed == 1);
    // A chamber object GUID that is gone: still 0.
    pBlock->bChamberObjectPresent = 1;
    pBlock->nChamberObjectGUID = -2;
    CHECK(A2Q6::TimerCreatePortal(pGame, pQuest) == 0);

    // The chamber object in mode 0 (Death = 0 in the asm compare): resumed -> mode 2, else mode 1. Then
    // the portal is created, pending cleared and the timer removed.
    ScopedObject tChamber(tPlayer, 0x40);
    REQUIRE(tChamber.Get() != nullptr);
    D2Common::Units::ChangeAnimMode(tChamber.Get(), OBJECT_MODE_NEUTRAL);
    pBlock->nChamberObjectGUID = (int32_t)UnitGetId(tChamber.Get());
    pBlock->nStateResumeFlag = 1;
    pBlock->bPortalCreated = 0;
    CHECK(A2Q6::TimerCreatePortal(pGame, pQuest) == 1);
    CHECK(UnitGetMode(tChamber.Get()) == OBJECT_MODE_OPENED);
    CHECK(pBlock->bPortalCreated == 1);
    CHECK(pBlock->bPortalCreatePending == 0);
    CHECK(pBlock->bPortalTimerArmed == 0);
    pBlock->bPortalCreatePending = 1;
    pBlock->nStateResumeFlag = 0;
    D2Common::Units::ChangeAnimMode(tChamber.Get(), OBJECT_MODE_NEUTRAL);
    CHECK(A2Q6::TimerCreatePortal(pGame, pQuest) == 1);
    CHECK(UnitGetMode(tChamber.Get()) == OBJECT_MODE_OPERATING);
}

TEST_CASE("quests: A2Q6 the orifice wants the Horadric Staff and the staff opens the way") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa2Orifice");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedObject tOrifice(tPlayer, 0x40);
    REQUIRE(tOrifice.Get() != nullptr);
    D2Common::Units::ChangeAnimMode(tOrifice.Get(), OBJECT_MODE_NEUTRAL);
    D2ObjectOperateFnArg tOp;
    memset(&tOp, 0, sizeof(tOp));
    tOp.sArg.pGame = pGame;
    tOp.sArg.hObject = tOrifice.Get();
    tOp.hPlayer = tPlayer.pUnit;
    tOp.nObjectClassId = UnitGetClass(tOrifice.Get());

    // Without the staff: the "I can't" sound 0x13 on the player, result 1.
    tPlayer.pUnit->uSideData.pServerSide.nEventSound = 0;
    CHECK(A2Q6::OperateFuncUseHoradricOrifice(&tOp) == 1);
    CHECK(tPlayer.pUnit->uSideData.pServerSide.nEventSound == 0x13);
    CHECK(UnitGetMode(tOrifice.Get()) == OBJECT_MODE_NEUTRAL);
    // With the staff: interact with the orifice, mode 1 (operating), packet 0x58 {GUID, ui 0}; result 0.
    REQUIRE(GiveQuestItem(tPlayer, "hst") != nullptr);
    tPlayer.Drain();
    CHECK(A2Q6::OperateFuncUseHoradricOrifice(&tOp) == 0);
    CHECK(UnitGetMode(tOrifice.Get()) == OBJECT_MODE_OPERATING);
    const std::vector<uint8_t> aAccept = D2GamePlayersTest::FindPacket(tPlayer.Drain(), 0x58, 7);
    REQUIRE(aAccept.size() == 7);
    CHECK(D2GamePlayersTest::ReadU32(&aAccept[1]) == UnitGetId(tOrifice.Get()));
    // Operating and the player interacts with it: interaction cleared, mode 2.
    CHECK(A2Q6::OperateFuncUseHoradricOrifice(&tOp) == 0);
    CHECK(UnitGetMode(tOrifice.Get()) == OBJECT_MODE_OPENED);
    // Any other mode: 0, untouched.
    CHECK(A2Q6::OperateFuncUseHoradricOrifice(&tOp) == 0);
    CHECK(UnitGetMode(tOrifice.Get()) == OBJECT_MODE_OPENED);

    // OnStaffUsedInOrifice: Horadric Staff Completed + JustCompleted, the staff taken, event 3, and the
    // portal timer armed with (missiles row 0x152 Range - 0x4b) / 0x14 ticks; the orifice goes to mode 1.
    REQUIRE(HasItem(tPlayer, kCodeHst));
    pBlock->bPortalTimerArmed = 0;
    pBlock->bPortalCreatePending = 0;
    pBlock->bStaffInserted = 0;
    tPlayer.Drain();
    A2Q6::OnStaffUsedInOrifice(pGame, tPlayer.pUnit, tOrifice.Get());
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_JustCompleted));
    CHECK_FALSE(HasItem(tPlayer, kCodeHst));
    CHECK(HasBytes(tPlayer.Drain(), {0x89, 3}));
    CHECK(pBlock->bPortalCreatePending == 1);
    CHECK(pBlock->bStaffInserted == 1);
    CHECK(pBlock->bPortalTimerArmed == 1);
    const D2MissilesTxt * pMissile = D2Common::ITEMS::Items::sgptDataTable->pTxtMissiles + 0x152;
    REQUIRE(pGame->pQuestControl->pTimer != nullptr);
    CHECK(pGame->pQuestControl->pTimer->pfUpdate == A2Q6::TimerCreatePortal);
    CHECK(pGame->pQuestControl->pTimer->dwTimeout == (pMissile->Range - 0x4b) / 0x14);
    CHECK(UnitGetMode(tOrifice.Get()) == OBJECT_MODE_OPERATING);
    // Armed already: no second timer.
    D2QuestTimerStrc * pHead = pGame->pQuestControl->pTimer;
    A2Q6::OnStaffUsedInOrifice(pGame, tPlayer.pUnit, tOrifice.Get());
    CHECK(pGame->pQuestControl->pTimer == pHead);
}

TEST_CASE("quests: A2Q6 false tomb portals cycle through the six tombs that are not the true one") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa2FalseTomb");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;

    // Act II's drlg holds the true tomb (DRLG picks one of Tal Rasha's tombs 0x42..0x48).
    D2Game::GAME::Level::EnsureDrlgActLoaded(pGame, 1);
    REQUIRE(pGame->pAct[1] != nullptr);
    const int nTomb = D2Common::DUNGEON::Dungeon::GetHoradricStaffTombLevelId(pGame->pAct[1]);
    REQUIRE(nTomb >= LEVEL_TalRashasTomb1);
    REQUIRE(nTomb <= LEVEL_TalRashasTomb1 + 6);

    // The ring: gaArkaneThingIdTable in tomb order with the true tomb's entry left out, then repeating.
    static const uint32_t kaTable[7] = {0x139, 0x138, 0x134, 0x136, 0x137, 0x135, 0x133};
    std::vector<uint32_t> aRing;
    for (int i = 0; i < 7; i++) {
        if (i != nTomb - LEVEL_TalRashasTomb1) {
            aRing.push_back(kaTable[i]);
        }
    }
    pBlock->bFalseTombRingInit = 0;
    pBlock->nFalseTombRingIndex = 0;
    for (int i = 0; i < 13; i++) {
        CAPTURE(i);
        CHECK(A2Q6::GetNextFalseTombPortalClassIdForGame(pGame) == aRing[i % 6]);
    }

    // SendTombLevelInfo: 0x50 type 0xd with tomb - 0x42, and the tomb id cached.
    pBlock->nHoradricStaffTombLevelId = 0;
    tPlayer.Drain();
    A2Q6::SendTombLevelInfo(pGame, tPlayer.pUnit);
    const std::vector<uint8_t> aPacket = D2GamePlayersTest::FindPacket(tPlayer.Drain(), 0x50, 15);
    REQUIRE(aPacket.size() == 15);
    CHECK(D2GamePlayersTest::ReadU16(&aPacket[1]) == 0xd);
    CHECK(D2GamePlayersTest::ReadU16(&aPacket[3]) == nTomb - 0x42);
    CHECK(pBlock->nHoradricStaffTombLevelId == nTomb);

    // ChangedLevelCallback computes the tomb id itself when it is not cached yet.
    pBlock->nHoradricStaffTombLevelId = 0;
    pBlock->bTombEntered = 0;
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 1;
    D2QuestArgStrc tArg = MakeLevelArg(pGame, tPlayer.pUnit, 0x2e, nTomb);
    A2Q6::ChangedLevelCallback(pQuest, &tArg);
    CHECK(pBlock->nHoradricStaffTombLevelId == nTomb);
    CHECK(pQuest->nStateFlag == 2);
}
