// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q2 Khalim's Will (Source/D2Game/Quests/A3Q2.cpp): Cain's relic lines, the relic chests, the sewer
// lever and stairs, the journal filters, driven through their callbacks with a player in the shared
// game. Expected values are the branches of the 1.14d callbacks and docs/quests.md (record 18,
// internal 16, Cain 0xf5, relics "qey "/"qbr "/"qhr "/"qf1 ", the will "qf2 ").
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Game/Quests/A3Q2.h"
#include "Source/D2Headers/D2OriginalLimits.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q2 = D2Game::Quests::QUESTS::A3Q2;

D2QuestDataStrc * Khalim(TestPlayer & tPlayer) {
    return Quest(tPlayer.pGame, QUESTINT_KhalimsWill);
}

// The four relics and the will taken off again, whatever a case gave.
void TakeRelics(TestPlayer & tPlayer) {
    const uint32_t aCodes[5] = {kEye, kBrain, kHeart, kFlail, kWill};
    for (uint32_t c : aCodes) {
        TakeQuestItem(tPlayer, c);
    }
}

}  // namespace

TEST_CASE("quests: A3Q2 Cain's relic lines write their record steps") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3KhalimMsg");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Khalim(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    // Another npc: nothing.
    D2QuestArgStrc tOther = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kOrmus, 0x21f);
    A3Q2::ScrollMessageCallback(pQuest, &tOther);
    CHECK_FALSE(Has(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x02));
    // 0x21f: state 2 (a3q2.cpp:0x1f8), Step0x02, the told flag, slot 2 hooked.
    D2QuestArgStrc tTell = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCain3, 0x21f);
    A3Q2::ScrollMessageCallback(pQuest, &tTell);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(Has(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x02));
    CHECK(pQuest->pQuestSpecificData.pA3Q2->bQuestCompleted == 1);
    CHECK(pQuest->sStateFunctions.pCallback[2] == A3Q2::NpcDeactivateCallback);
    // The relic lines: 0x221 -> 3, 0x220 -> 6, 0x222 -> 4, 0x223 -> 5, 0x224 -> 7.
    const struct { uint16_t nMsg; eD2QuestState eStep; } aLines[] = {
        {0x221, QUESTSTATE_Step0x03}, {0x220, QUESTSTATE_Step0x06}, {0x222, QUESTSTATE_Step0x04},
        {0x223, QUESTSTATE_Step0x05}, {0x224, QUESTSTATE_Step0x07},
    };
    for (const auto & l : aLines) {
        CAPTURE(l.nMsg);
        CHECK_FALSE(Has(pRecord, QUEST_KhalimsWill, l.eStep));
        D2QuestArgStrc tArg = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCain3, l.nMsg);
        A3Q2::ScrollMessageCallback(pQuest, &tArg);
        CHECK(Has(pRecord, QUEST_KhalimsWill, l.eStep));
    }

    // NpcDeactivateCallback: Cain with the told flag -> journal 1, slot 2 unhooked; another npc nothing.
    ScopedNpc tCain(tPlayer, kCain3);
    ScopedNpc tOrmus(tPlayer, kOrmus);
    REQUIRE(tCain.Get() != nullptr);
    REQUIRE(tOrmus.Get() != nullptr);
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tDeact = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tOrmus.Get());
    A3Q2::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 0);
    tDeact.pTarget = tCain.Get();
    tPlayer.Drain();
    A3Q2::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pQuest->sStateFunctions.pCallback[2] == nullptr);
    // PlayerNotifyKhalimsWill sent the unfinished player the 0x5D of internal 16.
    CHECK(HasQuestState(tPlayer.Drain(), QUESTINT_KhalimsWill));
    // A finished player is not notified.
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_FinishedInPreviousGame);
    A3Q2::PlayerNotifyKhalimsWill(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(HasQuestState(tPlayer.Drain(), QUESTINT_KhalimsWill));
    ClearSlot(pRecord, QUEST_KhalimsWill);
}

TEST_CASE("quests: A3Q2 level change, sequence filter, rejoin and InitData") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3KhalimSeq");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Khalim(tPlayer);
    D2QuestDataA3Q2Strc * pBlock = pQuest->pQuestSpecificData.pA3Q2;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    // ChangedLevelCallback: entering 0x4d (Great Marsh, level 77) below state 3 -> 1.
    pQuest->bInThisGame = 1;
    pQuest->nStateFlag = 0;
    D2QuestArgStrc tLevel = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x4c, 0x4d);
    A3Q2::ChangedLevelCallback(pQuest, &tLevel);
    CHECK(pQuest->nStateFlag == 1);
    pQuest->nStateFlag = 3;
    A3Q2::ChangedLevelCallback(pQuest, &tLevel);
    CHECK(pQuest->nStateFlag == 3);
    D2QuestArgStrc tOther = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x4c, 0x4e);
    pQuest->nStateFlag = 0;
    A3Q2::ChangedLevelCallback(pQuest, &tOther);
    CHECK(pQuest->nStateFlag == 0);

    // SequenceFilter: live and unfinished -> state 0 bumps to 1, true.
    CHECK(A3Q2::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);
    // Finished: chains to internal 15 (Lam Esen), whose filter is true while it is live.
    D2QuestDataStrc * pNext = Quest(tPlayer.pGame, QUESTINT_LamEsensTome);
    CHECK(pQuest->nSequenceQuestId == QUESTINT_LamEsensTome);
    pNext->bInThisGame = 1;
    pNext->nStateFlag = 1;
    pQuest->nStateFlag = 5;
    CHECK(A3Q2::SequenceFilter(pQuest));

    // PlayerStartedGameCallback: Completed -> untouched; Step0x07 or Step0x02 or relics in play -> 2/7.
    D2QuestArgStrc tStart = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    A3Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    pBlock->nKhalimsHeartCount = 1;
    A3Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 7);
    pBlock->nKhalimsHeartCount = 0;
    pQuest->nStateFlag = 0;
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x02);
    A3Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    pQuest->nStateFlag = 0;
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x07);
    A3Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    pQuest->nStateFlag = 0;
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Completed);
    A3Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    ClearSlot(pRecord, QUEST_KhalimsWill);

    // The leave callbacks are empty; InitData wires the quest (a3q2.cpp:0x39b).
    D2QuestArgStrc tLeave = MakeArg(tPlayer.pGame, 10, tPlayer.pUnit, nullptr);
    A3Q2::PlayerLeavesGameCallback(pQuest, &tLeave);
    A3Q2::PlayerLeavesGameCallback2(pQuest, &tLeave);
    A3Q2::InitData(pQuest);
    CHECK(pQuest->eFilter == QUEST_KhalimsWill);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pQuest->nSequenceQuestId == QUEST_AbleGoToAct3);
    CHECK(pQuest->sStateFunctions.pCallback[4] == A3Q2::ItemPickedUpCallback);
    CHECK(pQuest->sStateFunctions.pCallback[QUESTCALLBACK_CHANGEDLEVEL] == A3Q2::ChangedLevelCallback);
    CHECK(pQuest->sStateFunctions.pCallback[10] == A3Q2::PlayerLeavesGameCallback);
    CHECK(pQuest->pStatusFilter == A3Q2::StatusFilter);
    REQUIRE(pQuest->pQuestSpecificData.pA3Q2 != nullptr);
    CHECK(pQuest->pQuestSpecificData.pA3Q2->nSewerStairsUpdateMode == 0);
}

TEST_CASE("quests: A3Q2 picking up a relic tells the client which part is still missing") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3KhalimPick");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Khalim(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    // Act III not open: nothing is sent.
    UNIT * pFlail = GiveQuestItem(tPlayer, kFlail);
    REQUIRE(pFlail != nullptr);
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 4, tPlayer.pUnit, pFlail);
    tPlayer.Drain();
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == -1);
    Set(pRecord, QUEST_AbleGoToAct3, QUESTSTATE_Completed);
    // The flail with no eye: display 1 (the eye is missing next).
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 1);
    // + eye: brain missing -> 2; + brain: heart missing -> 4; + heart, no Step0x05 -> 5, else 7.
    REQUIRE(GiveQuestItem(tPlayer, kEye) != nullptr);
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 2);
    UNIT * pBrain = GiveQuestItem(tPlayer, kBrain);
    REQUIRE(pBrain != nullptr);
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 4);
    UNIT * pHeart = GiveQuestItem(tPlayer, kHeart);
    REQUIRE(pHeart != nullptr);
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 5);
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x05);
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 7);
    // Holding all four: picking up the brain or the heart -> 7.
    tArg.pTarget = pBrain;
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 7);
    tArg.pTarget = pHeart;
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 7);
    // Drop the flail: the heart -> 3 (flail missing), the brain -> 3.
    TakeQuestItem(tPlayer, kFlail);
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 3);
    tArg.pTarget = pBrain;
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 3);
    // The eye with brain but no flail -> 3; without the brain -> 2 for eye and heart.
    UNIT * pEye = D2Game::ITEMS::Items::Drop::HasQuestItem(tPlayer.pGame, tPlayer.pUnit, kEye);
    REQUIRE(pEye != nullptr);
    tArg.pTarget = pEye;
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 3);
    TakeQuestItem(tPlayer, kBrain);
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 2);
    tArg.pTarget = pHeart;
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 2);
    // The brain alone with no heart -> 4; the heart with flail and brain but no eye -> 1.
    TakeQuestItem(tPlayer, kHeart);
    TakeQuestItem(tPlayer, kEye);
    pBrain = GiveQuestItem(tPlayer, kBrain);
    REQUIRE(pBrain != nullptr);
    tArg.pTarget = pBrain;
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 4);
    pHeart = GiveQuestItem(tPlayer, kHeart);
    REQUIRE(GiveQuestItem(tPlayer, kFlail) != nullptr);
    tArg.pTarget = pHeart;
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 1);
    tArg.pTarget = pBrain;
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 1);
    // The eye with brain and flail, no heart -> 4.
    TakeQuestItem(tPlayer, kHeart);
    pEye = GiveQuestItem(tPlayer, kEye);
    tArg.pTarget = pEye;
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 4);
    // The will: journal 7 if one was shown; no packet, since the asm returns when Act III is open
    // (the second AbleGoToAct3 test of the 0x20326671 branch can never pass: ORIGINAL).
    UNIT * pWill = GiveQuestItem(tPlayer, kWill);
    REQUIRE(pWill != nullptr);
    tArg.pTarget = pWill;
    pQuest->nStateFlagPrev = 1;
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlagPrev == 7);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == -1);
    // Completed: nothing.
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Completed);
    tArg.pTarget = pEye;
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == -1);
    TakeRelics(tPlayer);
    ClearSlot(pRecord, QUEST_KhalimsWill);
    ClearSlot(pRecord, QUEST_AbleGoToAct3);
}

TEST_CASE("quests: A3Q2 Cain's active filter and gossip follow the relics in hand") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3KhalimCain");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Khalim(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tCain(tPlayer, kCain3);
    REQUIRE(tCain.Get() != nullptr);
    D2QuestDataA3Q5Strc * pTemple = Quest(tPlayer.pGame, QUESTINT_TheBlackenedTemple)->pQuestSpecificData.pA3Q5;
    pTemple->bOrbSmashed = 0;
    auto Rows = [&](int nRow) { return GossipStrings(pQuest, nRow, kCain3); };
    auto Talk = [&]() { return Gossip(A3Q2::NpcActivateCallback, pQuest, tPlayer, tCain.Get()); };
    auto Active = [&]() { return A3Q2::ActiveFilter(pQuest, kCain3, tPlayer.pUnit, pRecord, nullptr); };

    // Open quest not yet told: row 0, active.
    pQuest->nStateFlag = 1;
    CHECK(Talk() == Rows(0));
    CHECK(Active());
    CHECK_FALSE(A3Q2::ActiveFilter(pQuest, kOrmus, tPlayer.pUnit, pRecord, nullptr));
    // Told, nothing held: row 6, not active. State 0, not told: nothing.
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x02);
    CHECK(Talk() == Rows(6));
    CHECK_FALSE(Active());
    // The flail without Step0x05: row 4, active; with it: row 10 (flail in hand).
    REQUIRE(GiveQuestItem(tPlayer, kFlail) != nullptr);
    CHECK(Talk() == Rows(4));
    CHECK(Active());
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x05);
    CHECK(Talk() == Rows(10));
    CHECK_FALSE(Active());
    TakeQuestItem(tPlayer, kFlail);
    // The eye: row 1 until Step0x03, then row 7.
    REQUIRE(GiveQuestItem(tPlayer, kEye) != nullptr);
    CHECK(Talk() == Rows(1));
    CHECK(Active());
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x03);
    CHECK(Talk() == Rows(7));
    CHECK_FALSE(Active());
    TakeQuestItem(tPlayer, kEye);
    // The heart: row 2 until Step0x06, then row 8.
    REQUIRE(GiveQuestItem(tPlayer, kHeart) != nullptr);
    CHECK(Talk() == Rows(2));
    CHECK(Active());
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x06);
    CHECK(Talk() == Rows(8));
    TakeQuestItem(tPlayer, kHeart);
    // The brain: row 3 until Step0x04, then row 9.
    REQUIRE(GiveQuestItem(tPlayer, kBrain) != nullptr);
    CHECK(Talk() == Rows(3));
    CHECK(Active());
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x04);
    CHECK(Talk() == Rows(9));
    CHECK_FALSE(Active());
    TakeQuestItem(tPlayer, kBrain);
    // The will before the orb is smashed: row 5 and active until Step0x07; then row 11.
    REQUIRE(GiveQuestItem(tPlayer, kWill) != nullptr);
    CHECK(Talk() == Rows(5));
    CHECK(Active());
    pTemple->bOrbSmashed = 1;
    CHECK(Talk() == Rows(0xb));
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x07);
    CHECK(Talk() == Rows(0xb));
    CHECK_FALSE(Active());
    TakeQuestItem(tPlayer, kWill);
    // All four relics without Step0x05: the active filter's four-part test.
    Unset(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x05);
    const uint32_t aParts[4] = {kEye, kBrain, kHeart, kFlail};
    for (uint32_t c : aParts) {
        REQUIRE(GiveQuestItem(tPlayer, c) != nullptr);
    }
    CHECK(Active());
    TakeRelics(tPlayer);
    // An npc other than Cain hears nothing.
    ScopedNpc tOrmus(tPlayer, kOrmus);
    REQUIRE(tOrmus.Get() != nullptr);
    CHECK(Gossip(A3Q2::NpcActivateCallback, pQuest, tPlayer, tOrmus.Get()).empty());
    ClearSlot(pRecord, QUEST_KhalimsWill);
}

TEST_CASE("quests: A3Q2 status filter journal codes for the relics") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3KhalimStat");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Khalim(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestDataA3Q5Strc * pTemple = Quest(tPlayer.pGame, QUESTINT_TheBlackenedTemple)->pQuestSpecificData.pA3Q5;
    BYTE nCode = 0x55;
    auto Code = [&]() {
        A3Q2::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nCode);
        return (int)nCode;
    };
    // Act III closed: 0.
    CHECK(Code() == 0);
    Set(pRecord, QUEST_AbleGoToAct3, QUESTSTATE_Completed);
    // Nothing: state > 1 gives 1, else 0.
    pQuest->bInThisGame = 0;
    pQuest->nStateFlag = 1;
    CHECK(Code() == 0);
    pQuest->nStateFlag = 2;
    CHECK(Code() == 1);
    pQuest->nStateFlag = 1;
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x02);
    CHECK(Code() == 1);
    // The will: 6 before the orb is smashed, 12 after.
    pTemple->bOrbSmashed = 0;
    REQUIRE(GiveQuestItem(tPlayer, kWill) != nullptr);
    CHECK(Code() == 6);
    pTemple->bOrbSmashed = 1;
    CHECK(Code() == 12);
    TakeQuestItem(tPlayer, kWill);
    // Parts: the first missing of eye, brain, heart -> 1, 2, 4; eye+brain+heart -> 3; all four ->
    // 7 without Step0x05, 5 with it.
    REQUIRE(GiveQuestItem(tPlayer, kFlail) != nullptr);
    CHECK(Code() == 1);
    REQUIRE(GiveQuestItem(tPlayer, kEye) != nullptr);
    CHECK(Code() == 2);
    REQUIRE(GiveQuestItem(tPlayer, kBrain) != nullptr);
    CHECK(Code() == 4);
    REQUIRE(GiveQuestItem(tPlayer, kHeart) != nullptr);
    CHECK(Code() == 7);
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x05);
    CHECK(Code() == 5);
    TakeQuestItem(tPlayer, kFlail);
    CHECK(Code() == 3);
    TakeRelics(tPlayer);
    ClearSlot(pRecord, QUEST_KhalimsWill);
    ClearSlot(pRecord, QUEST_AbleGoToAct3);
}

TEST_CASE("quests: A3Q2 relic counters, the cube hook and the orb count") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3KhalimCount");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Khalim(tPlayer);
    D2QuestDataA3Q2Strc * pBlock = pQuest->pQuestSpecificData.pA3Q2;
    memset(pBlock, 0, sizeof(*pBlock));
    // The three "does this player need one" counters all count into +0x0C (nKhalimsEyeCount).
    A3Q2::CheckPlayerHasKhalimsEye(tPlayer.pGame, tPlayer.pUnit, nullptr);
    A3Q2::CheckPlayerHasKhalimsBrain(tPlayer.pGame, tPlayer.pUnit, nullptr);
    A3Q2::CheckPlayerHasKhalimsHeart(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nKhalimsEyeCount == 3);
    // Holding the relic, or the will, stops the count.
    REQUIRE(GiveQuestItem(tPlayer, kEye) != nullptr);
    A3Q2::CheckPlayerHasKhalimsEye(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nKhalimsEyeCount == 3);
    REQUIRE(GiveQuestItem(tPlayer, kWill) != nullptr);
    A3Q2::CheckPlayerHasKhalimsBrain(tPlayer.pGame, tPlayer.pUnit, nullptr);
    A3Q2::CheckPlayerHasKhalimsHeart(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nKhalimsEyeCount == 3);
    CHECK_FALSE(A3Q2::LacksKhalimsWill(tPlayer.pGame, tPlayer.pUnit));
    TakeRelics(tPlayer);
    CHECK(A3Q2::LacksKhalimsWill(tPlayer.pGame, tPlayer.pUnit));

    // OnPlayerCubeKhalimsWill: the four relic counts drop by one, the cubed count rises.
    pBlock->nKhalimsFlailCount = 1;
    pBlock->nKhalimsBrainCount = 1;
    pBlock->nKhalimsHeartCount = 1;
    pBlock->nKhalimsWillCount = 1;
    A3Q2::OnPlayerCubeKhalimsWill(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pBlock->nKhalimsFlailCount == 0);
    CHECK(pBlock->nKhalimsBrainCount == 0);
    CHECK(pBlock->nKhalimsHeartCount == 0);
    CHECK(pBlock->nKhalimsWillCount == 0);
    CHECK(pBlock->nCubedWillCount == 1);
    // UpdateOrbCount adds to the will count and flags it.
    A3Q2::UpdateOrbCount(tPlayer.pGame, 2);
    CHECK(pBlock->nKhalimsWillCount == 2);
    CHECK(bool(pBlock->bOrbCountUpdated));

    // IsKhalimsWillNotComplete: live and the stairs not opened (mode != 2) -> 1.
    pQuest->bInThisGame = 1;
    pBlock->nSewerStairsUpdateMode = 0;
    CHECK(A3Q2::IsKhalimsWillNotComplete(tPlayer.pGame) == 1);
    pBlock->nSewerStairsUpdateMode = 2;
    CHECK(A3Q2::IsKhalimsWillNotComplete(tPlayer.pGame) == 0);
    pQuest->bInThisGame = 0;
    pBlock->nSewerStairsUpdateMode = 0;
    CHECK(A3Q2::IsKhalimsWillNotComplete(tPlayer.pGame) == 0);
    // OperateFuncUseStairDirect: an object not in Walk mode is left alone.
    D2ObjectOperateFnArg tOp = MakeOperateArg(tPlayer, nullptr);
    CHECK(A3Q2::OperateFuncUseStairDirect(&tOp) == 0);
}

TEST_CASE("quests: A3Q2 the sewer lever opens the stairs and the inits restore their mode") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3KhalimSewer");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Khalim(tPlayer);
    D2QuestDataA3Q2Strc * pBlock = pQuest->pQuestSpecificData.pA3Q2;
    memset(pBlock, 0, sizeof(*pBlock));
    // objects.txt row 367: sewer lever (bOperateFunction 45, bInitFunction 42). Any object stands in for the stairs.
    ScopedObject tLever(tPlayer, 367, 1, 1);
    ScopedObject tStairs(tPlayer, 367, 2, 2);
    REQUIRE(tLever.Get() != nullptr);
    REQUIRE(tStairs.Get() != nullptr);
    D2Common::Units::ChangeAnimMode(tLever.Get(), OBJECT_MODE_NEUTRAL);
    D2ObjectOperateFnArg tOp = MakeOperateArg(tPlayer, tLever.Get());
    // Stairs not initialised: the lever does nothing.
    CHECK(A3Q2::OperateFuncPullSewerLever(&tOp) == 0);
    CHECK(UnitGetMode(tLever.Get()) == OBJECT_MODE_NEUTRAL);
    // InitFuncSewerStairs: records the stairs; introduced -> the block's mode (0).
    pQuest->bInThisGame = 1;
    D2ObjectInitFnArg tInit = MakeInitArg(tPlayer, tStairs.Get());
    A3Q2::InitFuncSewerStairs(&tInit);
    CHECK(pBlock->bSewerStairsInitialized == 1);
    CHECK(pBlock->nSewerStairsGUID == (int32_t)UnitGetId(tStairs.Get()));
    CHECK(UnitGetMode(tStairs.Get()) == OBJECT_MODE_NEUTRAL);
    // The lever with the stairs present: lever operating (1), stairs mode 2 recorded.
    CHECK(A3Q2::OperateFuncPullSewerLever(&tOp) == 0);
    CHECK(UnitGetMode(tLever.Get()) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->nSewerStairsUpdateMode == 2);
    // A lever not in neutral mode is ignored.
    pBlock->nSewerStairsUpdateMode = 0;
    CHECK(A3Q2::OperateFuncPullSewerLever(&tOp) == 0);
    CHECK(pBlock->nSewerStairsUpdateMode == 0);

    // UpdateSewerStairsObject: the stairs take the block's mode; a mode other than 2 becomes 2.
    pBlock->nSewerStairsUpdateMode = 1;
    A3Q2::UpdateSewerStairsObject(pQuest, nullptr);
    CHECK(UnitGetMode(tStairs.Get()) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->nSewerStairsUpdateMode == 2);
    A3Q2::UpdateSewerStairsObject(pQuest, nullptr);
    CHECK(UnitGetMode(tStairs.Get()) == OBJECT_MODE_OPENED);
    // Stairs gone: mode 2 without an object.
    pBlock->nSewerStairsUpdateMode = 0;
    pBlock->nSewerStairsGUID = -5;
    A3Q2::UpdateSewerStairsObject(pQuest, nullptr);
    CHECK(pBlock->nSewerStairsUpdateMode == 2);
    // Not initialised: nothing.
    pBlock->bSewerStairsInitialized = 0;
    pBlock->nSewerStairsUpdateMode = 0;
    A3Q2::UpdateSewerStairsObject(pQuest, nullptr);
    CHECK(pBlock->nSewerStairsUpdateMode == 0);

    // Not introduced: the stairs init and the lever init both show mode 2.
    pQuest->bInThisGame = 0;
    D2Common::Units::ChangeAnimMode(tStairs.Get(), OBJECT_MODE_NEUTRAL);
    A3Q2::InitFuncSewerStairs(&tInit);
    CHECK(UnitGetMode(tStairs.Get()) == OBJECT_MODE_OPENED);
    D2Common::Units::ChangeAnimMode(tLever.Get(), OBJECT_MODE_NEUTRAL);
    D2ObjectInitFnArg tLeverInit = MakeInitArg(tPlayer, tLever.Get());
    A3Q2::InitFuncSewerLever(&tLeverInit);
    CHECK(UnitGetMode(tLever.Get()) == OBJECT_MODE_OPENED);
    // Introduced: the lever init leaves the lever alone.
    pQuest->bInThisGame = 1;
    D2Common::Units::ChangeAnimMode(tLever.Get(), OBJECT_MODE_NEUTRAL);
    A3Q2::InitFuncSewerLever(&tLeverInit);
    CHECK(UnitGetMode(tLever.Get()) == OBJECT_MODE_NEUTRAL);
}

TEST_CASE("quests: A3Q2 the relic chests drop gold and one relic per player lacking it") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3KhalimChest");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataA3Q2Strc * pBlock = Khalim(tPlayer)->pQuestSpecificData.pA3Q2;
    memset(pBlock, 0, sizeof(*pBlock));
    const std::vector<uint32_t> aItems = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM);
    // objects.txt rows 405/407/406: the chests with bOperateFunction 57/58/59.
    struct Chest { int nClass; BOOL (__fastcall * fpOperate)(D2ObjectOperateFnArg *); };
    const Chest aChests[3] = {
        {405, A3Q2::OperateFuncKhalimsRelicPortalDrop1},
        {407, A3Q2::OperateFuncKhalimsRelicPortalDrop2},
        {406, A3Q2::OperateFuncKhalimsRelicPortalDrop3},
    };
    for (int i = 0; i < 3; i++) {
        CAPTURE(i);
        ScopedObject tChest(tPlayer, aChests[i].nClass, 1 + i, 1);
        REQUIRE(tChest.Get() != nullptr);
        D2Common::Units::ChangeAnimMode(tChest.Get(), OBJECT_MODE_NEUTRAL);
        D2ObjectOperateFnArg tOp = MakeOperateArg(tPlayer, tChest.Get());
        const std::vector<uint32_t> aBefore = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM);
        CHECK(aChests[i].fpOperate(&tOp) == 0);
        // One player lacks the relic: nKhalimsEyeCount (the need counter) is 1.
        CHECK(pBlock->nKhalimsEyeCount == 1);
        // The chest is opened (not neutral, not targetable any more).
        CHECK(UnitGetMode(tChest.Get()) != OBJECT_MODE_NEUTRAL);
        CHECK((tChest.Get()->eUnitFlags & UNITFLAG_TARGETABLE) == 0);
        // 5..9 gold piles (seed % 5 + 5) and the relic, plus whatever the chest TC rolled.
        CHECK(D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM).size() >= aBefore.size() + 6);
        // A second operate on the opened chest drops nothing.
        const size_t nAfter = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM).size();
        CHECK(aChests[i].fpOperate(&tOp) == 0);
        CHECK(D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM).size() == nAfter);
    }
    // Drop1 ("qhr ") counts into +0x18/+0x26, Drop2 ("qey ") into +0x10/+0x24, Drop3 ("qbr ") into
    // +0x14/+0x25 (the asm's offsets, whatever the field names say).
    CHECK(pBlock->nKhalimsBrainCount == 1);
    CHECK(pBlock->bKhalimsBrainDropped == 1);
    CHECK(pBlock->nKhalimsFlailCount == 1);
    CHECK(pBlock->bKhalimsFlailDropped == 1);
    CHECK(pBlock->nKhalimsHeartCount == 1);
    CHECK(pBlock->bKhalimsHeartDropped == 1);
    CHECK(D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aItems) >= 18);
}
