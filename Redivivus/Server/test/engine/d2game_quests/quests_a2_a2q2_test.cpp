// Redivivus' own code, not recovered from any Blizzard binary.
//
// A2Q2 The Horadric Staff (and the Radament AI hook that lives in the same TU) driven through its
// callbacks, item counts, chests and journal filter with a player in the shared game. Expected values
// are the branches of the 1.14d functions (Source/D2Game/Quests/A2Q2.cpp) and the A2Q2 row of
// docs/quests.md.
#include "Redivivus/Server/test/engine/d2game_quests/quests_a2_fixture.h"

#include "Source/D2Game/Quests/A2Q1.h"
#include "Source/D2Game/Quests/A2Q2.h"

#include <algorithm>

using namespace d2game_quests_a2;

namespace {

namespace A2Q1 = D2Game::Quests::QUESTS::A2Q1;
namespace A2Q2 = D2Game::Quests::QUESTS::A2Q2;

constexpr int16_t kCain2 = 0xf4;

void Unset(D2BitBufferStrc * pRecord, eD2Quests nQuest, eD2QuestState eState) {
    D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, eState);
}

void Take(TestPlayer & tPlayer, uint32_t dwCode) {
    Q::RemoveQuestItemFromPlayer(tPlayer.pGame, tPlayer.pUnit, dwCode);
}

bool HasBytes(const std::vector<uint8_t> & aStream, std::initializer_list<uint8_t> aBytes) {
    return std::search(aStream.begin(), aStream.end(), aBytes.begin(), aBytes.end()) != aStream.end();
}

}  // namespace

TEST_CASE("quests: A2Q2 Cain's staff gossip follows the quest items the player carries") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa2StaffTalk");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheHoradricStaff);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    pQuest->sQuestGUID.nPlayerCount = 0;
    ScopedNpc tCain(tPlayer, kCain2);
    REQUIRE(tCain.Get() != nullptr);
    auto Talk = [&]() { return Gossip(A2Q2::NpcActivateCallback, pQuest, tPlayer, tCain.Get()); };
    auto Active = [&]() { return A2Q2::ActiveFilter(pQuest, kCain2, tPlayer.pUnit, pRecord, nullptr); };

    // Nothing carried, no step: silent, no "!". With Step0x03 the fallback is row 6.
    CHECK(Talk().empty());
    CHECK_FALSE(Active());
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x03);
    CHECK(Talk() == GossipStrings(pQuest, 6, kCain2));
    Unset(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x03);
    // RewardAwaits: row 4 and "!".
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_RewardAwaits);
    CHECK(Talk() == GossipStrings(pQuest, 4, kCain2));
    CHECK(Active());
    Unset(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_RewardAwaits);
    // Another npc: no "!".
    CHECK_FALSE(A2Q2::ActiveFilter(pQuest, 0xb0, tPlayer.pUnit, pRecord, nullptr));

    // CheckQuestItemsForDialog, one item at a time: the item's step unset gives its row with "!", set
    // gives the "already told" row without "!" (tr1 0/6, vip 1/7, msf 2/8, box 3/9, hst 4/5).
    struct Item {
        const char * szCode;
        uint32_t dwCode;
        eD2QuestState eStep;
        int nNew;
        int nTold;
    };
    const Item aItems[] = {
        {"tr1", kCodeTr1, QUESTSTATE_Step0x03, 0, 6}, {"vip", kCodeVip, QUESTSTATE_Step0x04, 1, 7},
        {"msf", kCodeMsf, QUESTSTATE_Step0x05, 2, 8}, {"box", kCodeBox, QUESTSTATE_Step0x06, 3, 9},
        {"hst", kCodeHst, QUESTSTATE_Step0x10, 4, 5},
    };
    for (const Item & i : aItems) {
        CAPTURE(i.szCode);
        REQUIRE(GiveQuestItem(tPlayer, i.szCode) != nullptr);
        CHECK(Talk() == GossipStrings(pQuest, i.nNew, kCain2));
        CHECK(Active());
        Set(pRecord, QUEST_TheHoradricStaff, i.eStep);
        CHECK(Talk() == GossipStrings(pQuest, i.nTold, kCain2));
        CHECK_FALSE(Active());
        Unset(pRecord, QUEST_TheHoradricStaff, i.eStep);
        Take(tPlayer, i.dwCode);
        CHECK_FALSE(HasItem(tPlayer, i.dwCode));
    }

    // Completed: silent whatever is carried; a listed participant hears row 5.
    REQUIRE(GiveQuestItem(tPlayer, "vip") != nullptr);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x04);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    CHECK(Talk().empty());
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_JustCompleted);
    CHECK(Talk().empty());
    Q::AddPlayerToList(&pQuest->sQuestGUID, (int32_t)UnitGetId(tPlayer.pUnit));
    CHECK(Talk() == GossipStrings(pQuest, 5, kCain2));
}

TEST_CASE("quests: A2Q2 Cain's answers take the scroll and record what the player was told") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "qa2StaffMsg");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheHoradricStaff);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tCain(tPlayer, kCain2);
    REQUIRE(tCain.Get() != nullptr);
    auto Reset = [&]() {
        for (eD2QuestState e : {QUESTSTATE_Step0x03, QUESTSTATE_Step0x04, QUESTSTATE_Step0x05, QUESTSTATE_Step0x06, QUESTSTATE_Step0x10}) {
            Unset(pRecord, QUEST_TheHoradricStaff, e);
        }
    };

    // Another npc's messages are ignored.
    Message(A2Q2::ScrollMessageCallback, pQuest, tPlayer, 0xb0, 0x150);
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x04));
    // 0x14f takes the Horadric Scroll and records Step0x03.
    REQUIRE(GiveQuestItem(tPlayer, "tr1") != nullptr);
    Message(A2Q2::ScrollMessageCallback, pQuest, tPlayer, kCain2, 0x14f);
    CHECK_FALSE(HasItem(tPlayer, kCodeTr1));
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x03));
    // 0x150/0x151/0x152: the item's step plus Step0x03.
    const struct {
        uint16_t nMsg;
        eD2QuestState eStep;
    } aMsgs[] = {{0x150, QUESTSTATE_Step0x04}, {0x151, QUESTSTATE_Step0x05}, {0x152, QUESTSTATE_Step0x06}};
    for (const auto & m : aMsgs) {
        Reset();
        Message(A2Q2::ScrollMessageCallback, pQuest, tPlayer, kCain2, m.nMsg);
        CHECK(Has(pRecord, QUEST_TheHoradricStaff, m.eStep));
        CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x03));
    }
    // 0x153 (the staff): RewardAwaits cleared, every told step set, the player listed, gossip packet.
    Reset();
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_RewardAwaits);
    tPlayer.Drain();
    Message(A2Q2::ScrollMessageCallback, pQuest, tPlayer, kCain2, 0x153, tCain.Get());
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_RewardAwaits));
    for (eD2QuestState e : {QUESTSTATE_Step0x03, QUESTSTATE_Step0x04, QUESTSTATE_Step0x05, QUESTSTATE_Step0x06, QUESTSTATE_Step0x10}) {
        CHECK(Has(pRecord, QUEST_TheHoradricStaff, e));
    }
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    CHECK(Q::HasPlayerParticipated(pQuest, nGuid));
    CHECK(HasBytes(tPlayer.Drain(), {0x27}));

    // Leaving Lut Gholein (old 0x28) takes the player off the list; other levels do not.
    D2QuestArgStrc tOther = MakeLevelArg(pGame, tPlayer.pUnit, 0x29, 0x2a);
    A2Q2::ChangedLevelCallback(pQuest, &tOther);
    CHECK(Q::HasPlayerParticipated(pQuest, nGuid));
    D2QuestArgStrc tLeaveTown = MakeLevelArg(pGame, tPlayer.pUnit, 0x28, 0x29);
    A2Q2::ChangedLevelCallback(pQuest, &tLeaveTown);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, nGuid));
    // Leaving the game with Completed + RewardAwaits takes a listed player off.
    Q::AddPlayerToList(&pQuest->sQuestGUID, nGuid);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_RewardAwaits);
    D2QuestArgStrc tLeave = MakeArg(pGame, 10, tPlayer.pUnit, nullptr);
    A2Q2::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, nGuid));
    // Event 8 is an empty stub.
    D2QuestArgStrc tKill = MakeArg(pGame, 8, tPlayer.pUnit, tCain.Get());
    pQuest->nStateFlag = 3;
    A2Q2::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == 3);
}

TEST_CASE("quests: A2Q2 picking up and dropping staff pieces sets the journal state and clears steps") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qa2StaffItems");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheHoradricStaff);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    auto Pick = [&](const char * szCode) {
        D2UnitStrc * pItem = d2game_items::NewItem(szCode);
        REQUIRE(pItem != nullptr);
        pQuest->nStateFlagPrev = 0x22;
        D2QuestArgStrc tArg = MakeArg(pGame, 4, tPlayer.pUnit, pItem);
        A2Q2::ItemPickedUpCallback(pQuest, &tArg);
        d2game_items::FreeItem(pItem);
        return pQuest->nStateFlagPrev;
    };
    auto Drop = [&](const char * szCode) {
        D2UnitStrc * pItem = d2game_items::NewItem(szCode);
        REQUIRE(pItem != nullptr);
        D2QuestArgStrc tArg = MakeArg(pGame, 5, tPlayer.pUnit, pItem);
        A2Q2::ItemDroppedCallback(pQuest, &tArg);
        d2game_items::FreeItem(pItem);
    };

    // Before Step0x03: scroll 1, vip 6, box 6, msf 6; another item leaves it.
    CHECK(Pick("tr1") == 1);
    CHECK(Pick("vip") == 6);
    CHECK(Pick("box") == 6);
    CHECK(Pick("msf") == 6);
    CHECK(Pick("hp1") == 0x22);
    // After Step0x03: the scroll no longer counts, the pieces give 2.
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x03);
    CHECK(Pick("tr1") == 0x22);
    CHECK(Pick("vip") == 2);
    CHECK(Pick("box") == 2);
    CHECK(Pick("msf") == 2);

    // Dropping a piece clears its told step: vip Step0x04, box Step0x06, msf Step0x05.
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x04);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x05);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x06);
    Drop("hp1");
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x04));
    Drop("vip");
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x04));
    Drop("box");
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x06));
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x05));
    Drop("msf");
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x05));
    // Steps already clear: dropping changes nothing.
    Drop("msf");
    Drop("vip");
    Drop("box");
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x05));

    // The count helpers.
    D2QuestDataA2Q2Strc * pBlock = pQuest->pQuestSpecificData.pA2Q2;
    pBlock->nVipCount = 2;
    A2Q2::AdjustStaffPieceCount(pQuest, -1);
    CHECK(pBlock->nVipCount == 1);
    CHECK(A2Q2::LacksHoradricStaff(pGame, tPlayer.pUnit) == 1);
    REQUIRE(GiveQuestItem(tPlayer, "hst") != nullptr);
    CHECK(A2Q2::LacksHoradricStaff(pGame, tPlayer.pUnit) == 0);
}

TEST_CASE("quests: A2Q2 the drop counters count players who still need each piece") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa2StaffCount");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheHoradricStaff);
    D2QuestDataA2Q2Strc * pBlock = pQuest->pQuestSpecificData.pA2Q2;
    D2BitBufferStrc * pRecord = Record(tPlayer);

    // Scroll: needed without Completed and without Step0x03.
    pBlock->nItemDropCount = 0;
    A2Q2::CountPlayersNeedingScroll(pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nItemDropCount == 1);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x03);
    A2Q2::CountPlayersNeedingScroll(pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nItemDropCount == 1);
    Unset(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x03);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    A2Q2::CountPlayersNeedingScroll(pGame, tPlayer.pUnit, nullptr);
    // Staff: never once Completed.
    A2Q2::CountPlayersNeedingStaff(pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nItemDropCount == 1);
    Unset(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    // Staff: needed without msf and without hst.
    A2Q2::CountPlayersNeedingStaff(pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nItemDropCount == 2);
    // Cube: needed without box.
    A2Q2::CountPlayersNeedingCube(pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nItemDropCount == 3);
    REQUIRE(GiveQuestItem(tPlayer, "box") != nullptr);
    REQUIRE(GiveQuestItem(tPlayer, "msf") != nullptr);
    A2Q2::CountPlayersNeedingCube(pGame, tPlayer.pUnit, nullptr);
    A2Q2::CountPlayersNeedingStaff(pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nItemDropCount == 3);
    Take(tPlayer, kCodeMsf);
    REQUIRE(GiveQuestItem(tPlayer, "hst") != nullptr);
    A2Q2::CountPlayersNeedingStaff(pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nItemDropCount == 3);

    // GetQuestInfo overwrites what it read with 0 and true (the original stores both after the read).
    pBlock->nBoxCount = 3;
    pBlock->bHasCube = false;
    uint32_t nBoxes = 7;
    bool bPresent = false;
    A2Q2::GetQuestInfo(pGame, &nBoxes, &bPresent);
    CHECK(nBoxes == 0);
    CHECK(bPresent);
}

TEST_CASE("quests: A2Q2 the quest chests drop one piece per player who needs it plus gold") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "qa2StaffChest");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheHoradricStaff);
    D2QuestDataA2Q2Strc * pBlock = pQuest->pQuestSpecificData.pA2Q2;
    const std::vector<uint32_t> aBefore = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
    constexpr uint32_t kGold = 0x20646c67;  // "gld "

    // Each chest: OpenQuestChest (mode Neutral) -> dwDropItemCode, one quest item per needy player
    // (the fixture player), RollChestDrops, then seed % 5 + 5 gold piles. A second open finds the chest
    // no longer neutral and drops nothing.
    struct Chest {
        BOOL(__fastcall * fpOperate)(D2ObjectOperateFnArg *);
        uint32_t dwCode;
    };
    const Chest aChests[] = {
        {A2Q2::OperateFuncOpenHoradricScrollChest, kCodeTr1},
        {A2Q2::OperateFuncOpenStaffOfKingsChest, kCodeMsf},
        {A2Q2::OperateFuncOpenHoradricCubeChest, kCodeBox},
    };
    pBlock->nMsfCount = 0;
    pBlock->nBoxCount = 0;
    pBlock->bHasViperAmulet = false;
    pBlock->bHasCube = false;
    for (const Chest & c : aChests) {
        CAPTURE(c.dwCode);
        std::vector<uint32_t> aBase = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
        ScopedObject tChest(tPlayer, 0x40);
        REQUIRE(tChest.Get() != nullptr);
        D2Common::Units::ChangeAnimMode(tChest.Get(), 0);
        D2ObjectOperateFnArg tOp;
        memset(&tOp, 0, sizeof(tOp));
        tOp.sArg.pGame = pGame;
        tOp.sArg.pVictim = tChest.Get();
        tOp.pAttacker = tPlayer.pUnit;
        tOp.pSeed = &tChest.Get()->sSeed;
        tOp.nObjectClassId = UnitGetClass(tChest.Get());
        CHECK(c.fpOperate(&tOp) == 0);
        CHECK(tChest.Get()->dwDropItemCode == c.dwCode);
        CHECK(pBlock->nItemDropCount == 1);
        CHECK(CountNewItems(pGame, aBase, c.dwCode) == 1);
        CHECK(CountNewItems(pGame, aBase, kGold) >= 5);
        const std::vector<uint32_t> aAfter = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
        CHECK(UnitGetMode(tChest.Get()) != 0);
        CHECK(c.fpOperate(&tOp) == 0);
        CHECK(D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM).size() == aAfter.size());
        D2GamePlayersTest::RemoveGroundItemsExcept(pGame, aBefore);
    }
    // The staff and cube chests count what they dropped.
    CHECK(pBlock->nMsfCount == 1);
    CHECK(pBlock->bHasViperAmulet);
    CHECK(pBlock->nBoxCount == 1);
    CHECK(pBlock->bHasCube);
}

TEST_CASE("quests: A2Q2 the journal shows the staff progress from the carried pieces") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(5, "qa2StaffLog");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheHoradricStaff);
    D2QuestDataA2Q2Strc * pBlock = pQuest->pQuestSpecificData.pA2Q2;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pFlags = pGame->pQuestControl->pQuestFlags;
    auto Status = [&]() {
        uint8_t n = 0x77;
        CHECK(A2Q2::StatusFilter(pQuest, tPlayer.pUnit, pFlags, pRecord, &n));
        return n;
    };
    memset(pBlock, 0, sizeof(*pBlock));
    pBlock->nVipCount = 1;
    pBlock->nMsfCount = 1;
    pBlock->nBoxCount = 1;

    // Act II not open: 0.
    Unset(pRecord, QUEST_AbleGoToAct2, QUESTSTATE_Completed);
    CHECK(Status() == 0);
    Set(pRecord, QUEST_AbleGoToAct2, QUESTSTATE_Completed);
    // Nothing carried, nothing told: 0; Step0x03: 2.
    CHECK(Status() == 0);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x03);
    CHECK(Status() == 2);
    Unset(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x03);
    // A piece lost from the game (cube found, none left): 9.
    pBlock->bHasCube = true;
    pBlock->nBoxCount = 0;
    CHECK(Status() == 9);
    pBlock->bHasCube = false;
    pBlock->bHasViperAmulet = true;
    pBlock->nMsfCount = 0;
    CHECK(Status() == 9);
    pBlock->bHasViperAmulet = false;
    pBlock->nMsfCount = 1;
    pBlock->nBoxCount = 1;
    // The scroll unread: 1.
    REQUIRE(GiveQuestItem(tPlayer, "tr1") != nullptr);
    CHECK(Status() == 1);
    Take(tPlayer, kCodeTr1);
    // One piece: 4; with Step0x03: 2.
    REQUIRE(GiveQuestItem(tPlayer, "vip") != nullptr);
    CHECK(Status() == 4);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x03);
    CHECK(Status() == 2);
    Unset(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x03);
    // All three pieces: 4, Step0x03: 2, Step0x06: 3.
    REQUIRE(GiveQuestItem(tPlayer, "msf") != nullptr);
    REQUIRE(GiveQuestItem(tPlayer, "box") != nullptr);
    CHECK(Status() == 4);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x03);
    CHECK(Status() == 2);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x06);
    CHECK(Status() == 3);
    Take(tPlayer, kCodeVip);
    Take(tPlayer, kCodeMsf);
    Take(tPlayer, kCodeBox);
    // The staff: 6, told (Step0x10): 5.
    REQUIRE(GiveQuestItem(tPlayer, "hst") != nullptr);
    CHECK(Status() == 6);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x10);
    CHECK(Status() == 5);
    Unset(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x10);
    // Completed (or RewardAwaits): Seven Tombs open -> 5/6 by Step0x10; Seven Tombs done -> 0xb, or
    // 0xd while JustCompleted.
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_RewardAwaits);
    CHECK(Status() == 6);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x10);
    CHECK(Status() == 5);
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    CHECK(Status() == 0xb);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_JustCompleted);
    CHECK(Status() == 0xd);
}

TEST_CASE("quests: A2Q2 the cube assembly and the join and drop callbacks keep the piece counts") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa2StaffJoin");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheHoradricStaff);
    D2QuestDataA2Q2Strc * pBlock = pQuest->pQuestSpecificData.pA2Q2;
    D2QuestDataStrc * pTombs = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pTombsBlock = pTombs->pQuestSpecificData.pA2Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, tPlayer.pUnit, nullptr);
    D2QuestArgStrc tJoin = MakeArg(pGame, 0xe, tPlayer.pUnit, nullptr);
    memset(pBlock, 0, sizeof(*pBlock));

    // OnStaffAssembledViaCube: msf and vip counts down, hst up, the assembler's GUID, Step0x11, and
    // the 0x28 record packet.
    pBlock->nMsfCount = 1;
    pBlock->nVipCount = 1;
    tPlayer.Drain();
    A2Q2::OnStaffAssembledViaCube(pGame, tPlayer.pUnit);
    CHECK(pBlock->bStaffAssembled);
    CHECK(pBlock->nMsfCount == 0);
    CHECK(pBlock->nVipCount == 0);
    CHECK(pBlock->nHstCount == 1);
    CHECK(pBlock->nAssembledByPlayerGUID == (int32_t)UnitGetId(tPlayer.pUnit));
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x11));
    CHECK(HasBytes(tPlayer.Drain(), {0x28}));

    // Joining with the three pieces counts each one (the pick-up refuses the pieces next to a staff,
    // so the staff is counted on its own below).
    memset(pBlock, 0, sizeof(*pBlock));
    REQUIRE(GiveQuestItem(tPlayer, "msf") != nullptr);
    REQUIRE(GiveQuestItem(tPlayer, "vip") != nullptr);
    REQUIRE(GiveQuestItem(tPlayer, "box") != nullptr);
    A2Q2::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pBlock->nMsfCount == 1);
    CHECK(pBlock->nVipCount == 1);
    CHECK(pBlock->nBoxCount == 1);
    CHECK(pBlock->nHstCount == 0);
    // With all items accounted for and all three pieces in the game, the Seven Tombs placement flag
    // clears.
    pBlock->bAllItemsAccountedFor = true;
    pTombs->bIsNotIntroduction = 1;
    pTombsBlock->bStaffInserted = 0;
    pTombsBlock->bIzualLocationSet = 1;
    A2Q2::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pTombsBlock->bIzualLocationSet == 0);
    // Event 13 counts too, and stops at Completed.
    memset(pBlock, 0, sizeof(*pBlock));
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    A2Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->nMsfCount == 1);
    CHECK(pBlock->nVipCount == 1);
    CHECK(pBlock->nBoxCount == 1);
    Unset(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    // The staff alone: hst counted by both; with it event 13 clears no step.
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, kCodeMsf);
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, kCodeVip);
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, kCodeBox);
    REQUIRE(GiveQuestItem(tPlayer, "hst") != nullptr);
    memset(pBlock, 0, sizeof(*pBlock));
    A2Q2::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pBlock->nHstCount == 1);
    pTombsBlock->bPortalCreated = 0;
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x05);
    A2Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->nHstCount == 2);
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x05));

    // Event 13 without the staff: the told steps of pieces not carried are cleared (no portal yet).
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, kCodeHst);
    for (eD2QuestState e : {QUESTSTATE_Step0x04, QUESTSTATE_Step0x05, QUESTSTATE_Step0x06}) {
        Set(pRecord, QUEST_TheHoradricStaff, e);
    }
    A2Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x04));
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x05));
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x06));
    // Carrying msf and box keeps Step0x05 and Step0x06; vip missing still clears Step0x04.
    REQUIRE(GiveQuestItem(tPlayer, "msf") != nullptr);
    REQUIRE(GiveQuestItem(tPlayer, "box") != nullptr);
    for (eD2QuestState e : {QUESTSTATE_Step0x04, QUESTSTATE_Step0x05, QUESTSTATE_Step0x06}) {
        Set(pRecord, QUEST_TheHoradricStaff, e);
    }
    A2Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x04));
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x05));
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x06));
    // All three: nothing cleared.
    REQUIRE(GiveQuestItem(tPlayer, "vip") != nullptr);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x04);
    A2Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x04));
    // msf only: Step0x06 (box) cleared, Step0x05 kept.
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, kCodeBox);
    A2Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK_FALSE(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x06));
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x05));
    // The portal created or the quest closed: nothing cleared.
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x06);
    pTombsBlock->bPortalCreated = 1;
    A2Q2::PlayerStartedGameCallback(pQuest, &tStart);
    pTombsBlock->bPortalCreated = 0;
    pTombs->bIsNotIntroduction = 0;
    A2Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x06));
}

TEST_CASE("quests: A2Q2 a player leaving with the last staff piece raises the staff-missing status") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa2StaffLost");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheHoradricStaff);
    D2QuestDataA2Q2Strc * pBlock = pQuest->pQuestSpecificData.pA2Q2;
    D2QuestDataStrc * pTombs = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pTombsBlock = pTombs->pQuestSpecificData.pA2Q6;
    auto Dropped = [&](const char * szCode) {
        D2UnitStrc * pItem = d2game_items::NewItem(szCode);
        REQUIRE(pItem != nullptr);
        D2QuestArgStrc tArg = MakeArg(pGame, 9, tPlayer.pUnit, pItem);
        A2Q2::PlayerDroppedWithQuestItemCallback(pQuest, &tArg);
        d2game_items::FreeItem(pItem);
    };
    memset(pBlock, 0, sizeof(*pBlock));
    pTombs->bIsNotIntroduction = 1;
    pTombsBlock->bStaffInserted = 0;
    pTombsBlock->bIzualLocationSet = 0;

    // Each code counts its own piece down.
    pBlock->nHstCount = 2;
    pBlock->nMsfCount = 2;
    pBlock->nVipCount = 2;
    pBlock->nBoxCount = 2;
    Dropped("hst");
    Dropped("msf");
    Dropped("vip");
    Dropped("box");
    CHECK(pBlock->nHstCount == 1);
    CHECK(pBlock->nMsfCount == 1);
    CHECK(pBlock->nVipCount == 1);
    CHECK(pBlock->nBoxCount == 1);
    // A staff still in the game: no status.
    CHECK(pTombsBlock->bIzualLocationSet == 0);
    // The last Staff of Kings gone after one was found: status 8 (single player) or 9, latched.
    pBlock->nHstCount = 0;
    pBlock->bHasViperAmulet = true;
    pBlock->nMsfCount = 1;
    Dropped("msf");
    CHECK(pTombsBlock->bIzualLocationSet == 1);
    CHECK(pTombsBlock->nStatusCode == (pGame->nGameType == SGAMETYPE_SINGLEPLAYER ? 8 : 9));
    CHECK(pBlock->bAllItemsAccountedFor);
    // Latched: nothing more is checked.
    pTombsBlock->bIzualLocationSet = 0;
    Dropped("box");
    CHECK(pTombsBlock->bIzualLocationSet == 0);
    // The last cube gone: raised as well; staff already inserted: only the latch.
    pBlock->bAllItemsAccountedFor = false;
    pBlock->bHasViperAmulet = false;
    pBlock->bHasCube = true;
    pBlock->nBoxCount = 1;
    pTombsBlock->bStaffInserted = 1;
    Dropped("box");
    CHECK(pTombsBlock->bIzualLocationSet == 0);
    CHECK(pBlock->bAllItemsAccountedFor);
    // No piece lost: no latch.
    pBlock->bAllItemsAccountedFor = false;
    pBlock->bHasCube = false;
    pBlock->nVipCount = 2;
    Dropped("vip");
    CHECK_FALSE(pBlock->bAllItemsAccountedFor);
}

TEST_CASE("quests: A2Q2 Radament's AI tick in the sewers moves Radament's Lair to state 3") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "qa2RadaAi");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pRada = Quest(pGame, QUESTINT_RadamentsLair);
    D2BitBufferStrc * pRecord = Record(tPlayer);

    // IsRadamentCompleted: closed -> true; live -> state 5.
    pRada->bIsNotIntroduction = 0;
    CHECK(A2Q2::IsRadamentCompleted(pGame));
    pRada->bIsNotIntroduction = 1;
    pRada->nStateFlag = 4;
    CHECK_FALSE(A2Q2::IsRadamentCompleted(pGame));
    pRada->nStateFlag = 5;
    CHECK(A2Q2::IsRadamentCompleted(pGame));

    // A greater mummy outside the A2 Sewers Level 3 changes nothing.
    ScopedNpc tTown(tPlayer, MonsterUnitRadament);
    REQUIRE(tTown.Get() != nullptr);
    pRada->nStateFlag = 2;
    pRada->nStateFlagPrev = 1;
    pRada->sStateFunctions.fpQuestStateHandler[2] = A2Q1::NpcDeactivateCallback;
    A2Q2::AICallbackGreaterMummy(pGame, tTown.Get());
    CHECK(pRada->nStateFlag == 2);
    CHECK(pRada->sStateFunctions.fpQuestStateHandler[2] == A2Q1::NpcDeactivateCallback);

    // In the sewers: slot 2 unhooked, state 3, prev 2 (first time notified), and UpdateQuestRecord
    // (state 3, prev 2) gives the player Step0x04.
    Spot tSewers;
    REQUIRE(Act2Spot(pGame, LEVEL_A2SewersLevel3, tSewers));
    ScopedMonster tRadament(pGame, tSewers, MonsterUnitRadament);
    REQUIRE(tRadament.Get() != nullptr);
    pRada->pQuestSpecificData.pA2Q1->bRadamentCompleteNotified = 0;
    A2Q2::AICallbackGreaterMummy(pGame, tRadament.Get());
    CHECK(pRada->sStateFunctions.fpQuestStateHandler[2] == nullptr);
    CHECK(pRada->nStateFlag == 3);
    CHECK(pRada->nStateFlagPrev == 2);
    CHECK(pRada->pQuestSpecificData.pA2Q1->bRadamentCompleteNotified == 1);
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x04));
    // Already at state 3 with prev 2: no more ticks.
    pRada->sStateFunctions.fpQuestStateHandler[2] = A2Q1::NpcDeactivateCallback;
    A2Q2::AICallbackGreaterMummy(pGame, tRadament.Get());
    CHECK(pRada->sStateFunctions.fpQuestStateHandler[2] == A2Q1::NpcDeactivateCallback);
    // State 3 with prev 1: prev 2 again, but no new broadcast once notified.
    pRada->nStateFlagPrev = 1;
    A2Q2::AICallbackGreaterMummy(pGame, tRadament.Get());
    CHECK(pRada->nStateFlagPrev == 2);
    CHECK(pRada->nStateFlag == 3);
    // State 1 with prev 2: state 3 and the records step.
    Unset(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x04);
    pRada->nStateFlag = 1;
    A2Q2::AICallbackGreaterMummy(pGame, tRadament.Get());
    CHECK(pRada->nStateFlag == 3);
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x04));
}
