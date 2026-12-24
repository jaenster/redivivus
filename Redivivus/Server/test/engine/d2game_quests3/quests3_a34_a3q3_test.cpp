// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q3 The Blade of the Old Religion branches the Act III quest cases leave out: Ormus taking Gidbinn
// when the live state is already 5, his ring reward per difficulty, other messages, the dropped
// Gidbinn count, the party Step0x06 outside Act III, the Gidbinn object init (hidden when the quest is
// closed, the serpent when it arrived), the uncalled Unknown1 and the sequence filter's dead end.
// Expected values are the branches of the 1.14d functions (A3Q3.cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Common/Items/Items.h"
#include "Source/D2Game/Quests/A1Q3.h"
#include "Source/D2Game/Quests/A3Q3.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q3 = D2Game::Quests::QUESTS::A3Q3;
constexpr uint32_t kRing = 0x206e6972;  // "rin ", the reward of message 0x251

D2QuestDataStrc * Blade(TestPlayer & tPlayer) {
    return Quest(tPlayer.pGame, QUESTINT_BladeOfTheOldReligion);
}

struct DifficultyScope {
    ::SGAMEDATA * pGame;
    uint8_t nWas;
    DifficultyScope(::SGAMEDATA * p, uint8_t n) : pGame(p), nWas((uint8_t)p->bDifficultyLevel) { pGame->bDifficultyLevel = n; }
    ~DifficultyScope() { pGame->bDifficultyLevel = nWas; }
};

}  // namespace

TEST_CASE("quests: A3Q3 Ormus takes Gidbinn and marks the game, the live state already 5 stays") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Ormus");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Blade(tPlayer);
    D2QuestDataA3Q3Strc * pBlock = pQuest->pQuestSpecificData.pA3Q3;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x05);
    D2Common::QuestRecord::UnsetQuestState(pGame->pQuestControl->pQuestFlags, QUEST_BladeOfTheOldReligion, QUESTSTATE_JustCompleted);
    REQUIRE(GiveQuestItem(tPlayer, kGidbinn));
    pBlock->nBladeItemCount = 1;
    pBlock->bGidbinnBroughtToOrmus = 0;
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 5;

    D2QuestArgStrc tArg = MakeMessageArg(pGame, tPlayer.pUnit, kOrmus, 0x24b);
    A3Q3::ScrollMessageCallback(pQuest, &tArg);
    CHECK(pBlock->bGidbinnBroughtToOrmus == 1);
    CHECK_FALSE(Holds(tPlayer, kGidbinn));
    CHECK(pBlock->nBladeItemCount == 0);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06));
    CHECK(GameFlag(pGame, QUEST_BladeOfTheOldReligion, QUESTSTATE_JustCompleted));
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(pQuest->nStateFlag == 5);

    // another Ormus message: nothing
    Unset(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06);
    tArg.sQuestArgs.sNpcMessage.nMessageIndex = 0x250;
    A3Q3::ScrollMessageCallback(pQuest, &tArg);
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06));
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x08));
}

TEST_CASE("quests: A3Q3 Ormus' ring is level 0x23 in Nightmare and 0x4b in Hell") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Ring");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Blade(tPlayer);
    {
        DifficultyScope tNightmare(pGame, 1);
        D2BitBufferStrc * pRecord = Record(tPlayer);
        ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
        Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06);
        D2QuestArgStrc tArg = MakeMessageArg(pGame, tPlayer.pUnit, kOrmus, 0x251);
        A3Q3::ScrollMessageCallback(pQuest, &tArg);
        CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x08));
        UNIT * pRing = D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, kRing);
        REQUIRE(pRing);
        CHECK(D2Common::ITEMS::Items::GetItemDataItemLevel(pRing) == 0x23);
        CHECK(D2Common::ITEMS::Items::GetItemQuality(pRing) == QUALITY_RARE);
        // Step0x07 missing: no completion yet
        CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed));
        TakeQuestItem(tPlayer, kRing);
        ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
    }
    {
        DifficultyScope tHell(pGame, 2);
        D2BitBufferStrc * pRecord = Record(tPlayer);
        ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
        Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06);
        Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x07);
        D2QuestArgStrc tArg = MakeMessageArg(pGame, tPlayer.pUnit, kOrmus, 0x251);
        A3Q3::ScrollMessageCallback(pQuest, &tArg);
        UNIT * pRing = D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, kRing);
        REQUIRE(pRing);
        CHECK(D2Common::ITEMS::Items::GetItemDataItemLevel(pRing) == 0x4b);
        // Step0x07 and Step0x08 both: JustCompleted + Completed
        CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_JustCompleted));
        CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed));
        TakeQuestItem(tPlayer, kRing);
        ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
    }
}

TEST_CASE("quests: A3Q3 dropped Gidbinn, Step0x06 outside Act III, gossip and sequence guards") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Blade");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Blade(tPlayer);
    D2QuestDataA3Q3Strc * pBlock = pQuest->pQuestSpecificData.pA3Q3;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);

    // the player stands in Act I: PlayerCheckInAct3SetStep06 leaves the record alone
    A3Q3::PlayerCheckInAct3SetStep06(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06));

    // a dropped Gidbinn with another still out: the count only
    UNIT * pGidbinn = GiveQuestItem(tPlayer, kGidbinn);
    REQUIRE(pGidbinn);
    pBlock->nBladeItemCount = 2;
    pBlock->bSerpentItemDropped = 1;
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 3;
    D2QuestArgStrc tDrop = MakeArg(pGame, 9, tPlayer.pUnit, pGidbinn);
    A3Q3::PlayerDroppedWithQuestItemCallback(pQuest, &tDrop);
    CHECK(pBlock->nBladeItemCount == 1);
    CHECK(pQuest->nStateFlag == 3);
    TakeQuestItem(tPlayer, kGidbinn);

    CHECK(Gossip(A3Q3::NpcActivateCallback, pQuest, tPlayer, nullptr).empty());

    pQuest->nStateFlag = 5;
    pQuest->nSequenceQuestId = (eD2Quests)77;
    CHECK_FALSE(A3Q3::SequenceFilter(pQuest));
}

TEST_CASE("quests: A3Q3 the Gidbinn object hides when closed and calls the serpent when it arrived") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Gid");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    quests3::SpawnScope tSpawn(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Blade(tPlayer);
    D2QuestDataA3Q3Strc * pBlock = pQuest->pQuestSpecificData.pA3Q3;
    ScopedObject tObject(tPlayer, 0x182, 2, 2);
    REQUIRE(tObject.Get());
    D2ObjectInitFnArg tInit = MakeInitArg(tPlayer, tObject.Get());

    // closed for the game: ChangeAnimMode(object, 2)
    pQuest->bIsNotIntroduction = 0;
    A3Q3::InitFuncGidbinn(&tInit);
    CHECK(UnitGetMode(tObject.Get()) == OBJECT_MODE_OPENED);

    // live, serpent arrived and no drop yet: SpawnUniquePack(0x197) and the block records it
    pQuest->bIsNotIntroduction = 1;
    pBlock->bSerpentArrived = 1;
    pBlock->bCanDropBlade = 0;
    A3Q3::InitFuncGidbinn(&tInit);
    CHECK(pBlock->bSerpentLocationValid);
    CHECK(pBlock->nGidbinnX == tInit.nX);
    CHECK(pBlock->nBladeGivenFlag == 0);
    if (pBlock->bCanDropBlade) {
        CHECK_FALSE(pBlock->bSerpentArrived);
        CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, (uint32_t)pBlock->nSerpentUnitGUID) != nullptr);
    } else {
        CHECK(pBlock->bSerpentArrived);
    }
}

TEST_CASE("quests: A3Q3 Unknown1 clears the notice only for the listed player") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Unk");
    REQUIRE(tPlayer.Ok());
    D2QuestDataA1Q3Strc tBlock;
    memset(&tBlock, 0, sizeof(tBlock));
    D2QuestDataStrc tQuest;
    memset(&tQuest, 0, sizeof(tQuest));
    tQuest.pQuestSpecificData.pA1Q3 = &tBlock;
    // not notified: untouched
    tBlock.bCharsiNotified = 0;
    A3Q3::Unknown1(&tQuest, tPlayer.pUnit);
    CHECK(tBlock.bCharsiNotified == 0);
    // notified, another GUID at aPlayerGUID[4]: untouched
    tBlock.bCharsiNotified = 1;
    tBlock.sQuestGUID.aPlayerGUID[4] = (int)UnitGetId(tPlayer.pUnit) + 1;
    A3Q3::Unknown1(&tQuest, tPlayer.pUnit);
    CHECK(tBlock.bCharsiNotified == 1);
    // null unit compares -1
    tBlock.sQuestGUID.aPlayerGUID[4] = -1;
    A3Q3::Unknown1(&tQuest, nullptr);
    CHECK(tBlock.bCharsiNotified == 0);
    // the listed player: cleared
    tBlock.bCharsiNotified = 1;
    tBlock.sQuestGUID.aPlayerGUID[4] = (int)UnitGetId(tPlayer.pUnit);
    A3Q3::Unknown1(&tQuest, tPlayer.pUnit);
    CHECK(tBlock.bCharsiNotified == 0);
}
