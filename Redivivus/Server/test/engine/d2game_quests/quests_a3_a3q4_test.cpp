// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q4 The Golden Bird (Source/D2Game/Quests/A3Q4.cpp): the jade figurine drop, Cain, Meshif and
// Alkor's lines, the party copy of each step and the journal filters, driven through their
// callbacks with players in the shared game. Expected values are the branches of the 1.14d
// callbacks and docs/quests.md (record 20, internal 18, jade "j34 ", bird "g34 ", potion "xyz ").
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Game/Quests/A3Q4.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q4 = D2Game::Quests::QUESTS::A3Q4;

D2QuestDataStrc * Bird(TestPlayer & tPlayer) {
    return Quest(tPlayer.pGame, QUESTINT_TheGoldenBird);
}

}  // namespace

TEST_CASE("quests: A3Q4 active and status filters follow the jade and the bird") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BirdFilter");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Bird(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    auto Active = [&](int nNpc) { return A3Q4::ActiveFilter(pQuest, nNpc, tPlayer.pUnit, pRecord, nullptr); };
    BYTE nCode = 0x55;
    auto Code = [&]() {
        CHECK(A3Q4::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nCode));
        return (int)nCode;
    };
    // Nothing held: no npc is active; status 0 with Act III closed.
    CHECK_FALSE(Active(kAlkor));
    CHECK_FALSE(Active(kMeshif2));
    CHECK_FALSE(Active(kCain3));
    CHECK(Code() == 0);
    Set(pRecord, QUEST_AbleGoToAct3, QUESTSTATE_Completed);
    // Not introduced: 0; introduced: the journal byte, 6 and up -> 7 multiplayer / 6 single player.
    pQuest->bIsNotIntroduction = 0;
    CHECK(Code() == 0);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlagPrev = 3;
    CHECK(Code() == 3);
    pQuest->nStateFlagPrev = 6;
    CHECK(Code() == (tPlayer.pGame->nGameType != SGAMETYPE_SINGLEPLAYER ? 7 : 6));
    // The jade: Meshif and Cain (without Step0x02) active; status 1, with Step0x02 2.
    REQUIRE(GiveQuestItem(tPlayer, kJade) != nullptr);
    CHECK(Active(kMeshif2));
    CHECK(Active(kCain3));
    CHECK_FALSE(Active(kAlkor));
    CHECK(Code() == 1);
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x02);
    CHECK_FALSE(Active(kCain3));
    CHECK(Code() == 2);
    TakeQuestItem(tPlayer, kJade);
    // The bird: Alkor active, Cain until Step0x04; status 3, with Step0x04 4.
    REQUIRE(GiveQuestItem(tPlayer, kGoldBird) != nullptr);
    CHECK(Active(kAlkor));
    CHECK(Active(kCain3));
    CHECK(Code() == 3);
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x04);
    CHECK_FALSE(Active(kCain3));
    CHECK(Code() == 4);
    TakeQuestItem(tPlayer, kGoldBird);
    // Completed: 0xb / 0xd; RewardAwaits: 5. Either makes every npc inactive.
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Completed);
    CHECK(Code() == 0xb);
    CHECK_FALSE(Active(kMeshif2));
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_JustCompleted);
    CHECK(Code() == 0xd);
    Unset(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_RewardAwaits);
    CHECK(Code() == 5);
    CHECK_FALSE(Active(kAlkor));
    ClearSlot(pRecord, QUEST_TheGoldenBird);
    ClearSlot(pRecord, QUEST_AbleGoToAct3);
}

TEST_CASE("quests: A3Q4 gossip rows for the jade, the bird and the reward") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BirdGossip");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Bird(tPlayer);
    D2QuestDataA3Q4Strc * pBlock = pQuest->pQuestSpecificData.pA3Q4;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tCain(tPlayer, kCain3);
    ScopedNpc tAlkor(tPlayer, kAlkor);
    ScopedNpc tMeshif(tPlayer, kMeshif2);
    REQUIRE(tCain.Get() != nullptr);
    REQUIRE(tAlkor.Get() != nullptr);
    REQUIRE(tMeshif.Get() != nullptr);
    auto Talk = [&](D2UnitStrc * pNpc) { return Gossip(A3Q4::NpcActivateCallback, pQuest, tPlayer, pNpc); };
    auto Rows = [&](int nRow, int nNpc) { return GossipStrings(pQuest, nRow, nNpc); };
    pBlock->bBirdDropped = 0;
    // Nothing held: nothing.
    CHECK(Talk(tCain.Get()).empty());
    // The jade: Cain row 0 before Step0x02, row 7 after; Meshif row 1.
    REQUIRE(GiveQuestItem(tPlayer, kJade) != nullptr);
    CHECK(Talk(tCain.Get()) == Rows(0, kCain3));
    CHECK(Talk(tMeshif.Get()) == Rows(1, kMeshif2));
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x02);
    CHECK(Talk(tCain.Get()) == Rows(7, kCain3));
    CHECK(Talk(tMeshif.Get()) == Rows(1, kMeshif2));
    TakeQuestItem(tPlayer, kJade);
    // The bird: Cain row 3 before Step0x04; Alkor row 2; Meshif row 2; Cain after Step0x04 row 2.
    REQUIRE(GiveQuestItem(tPlayer, kGoldBird) != nullptr);
    CHECK(Talk(tCain.Get()) == Rows(3, kCain3));
    CHECK(Talk(tAlkor.Get()) == Rows(2, kAlkor));
    CHECK(Talk(tMeshif.Get()) == Rows(2, kMeshif2));
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x04);
    CHECK(Talk(tCain.Get()) == Rows(2, kCain3));
    // Alkor once the bird was handed over (+0x00 set): nothing at all.
    pBlock->bBirdDropped = 1;
    CHECK(Talk(tAlkor.Get()).empty());
    pBlock->bBirdDropped = 0;
    TakeQuestItem(tPlayer, kGoldBird);
    // RewardAwaits: row 5 everywhere.
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_RewardAwaits);
    CHECK(Talk(tAlkor.Get()) == Rows(5, kAlkor));
    CHECK(Talk(tCain.Get()) == Rows(5, kCain3));
    // Completed: row 6 for a participant only.
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Completed);
    CHECK(Talk(tAlkor.Get()).empty());
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    CHECK(Talk(tAlkor.Get()) == Rows(6, kAlkor));
    ClearSlot(pRecord, QUEST_TheGoldenBird);
}

TEST_CASE("quests: A3Q4 the whole chain from Cain to Alkor's potion, copied to the party") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BirdChain");
    TestPlayer tMate(0, "qa3BirdMate");
    REQUIRE(tPlayer.Ok());
    REQUIRE(tMate.Ok());
    REQUIRE(ToKurast(tPlayer));
    // The mate stays in Act I: PartySetGoldenBirdState has no act test (docs/quests.md).
    ScopedParty tParty(tPlayer, tMate);
    REQUIRE(tParty.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Bird(tPlayer);
    D2QuestDataA3Q4Strc * pBlock = pQuest->pQuestSpecificData.pA3Q4;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pMate = Record(tMate);
    ScopedNpc tCain(tPlayer, kCain3);
    ScopedNpc tAlkor(tPlayer, kAlkor);
    ScopedNpc tMeshif(tPlayer, kMeshif2);
    REQUIRE(tCain.Get() != nullptr);
    REQUIRE(tAlkor.Get() != nullptr);
    REQUIRE(tMeshif.Get() != nullptr);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    memset(pBlock, 0, sizeof(*pBlock));

    // Cain 0x20f: Step0x02, state 2 (a3q4.cpp:0x1de), told flag, slot 2; the party copy of state 2.
    D2QuestArgStrc tCainTell = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCain3, 0x20f);
    tCainTell.pTarget = tCain.Get();
    A3Q4::ScrollMessageCallback(pQuest, &tCainTell);
    CHECK(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x02));
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pBlock->bCainToldAboutTome == 1);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == A3Q4::NpcDeactivateCallback);
    CHECK(pBlock->nGoldenBirdState == 2);
    CHECK(Has(pMate, QUEST_TheGoldenBird, QUESTSTATE_Step0x02));
    // NpcDeactivate with Cain: journal 2, flag cleared.
    D2QuestArgStrc tDeact = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tCain.Get());
    A3Q4::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pBlock->bCainToldAboutTome == 0);

    // Meshif 0x211 with the jade: jade taken, bird given, state 3 (0x236), flag.
    REQUIRE(GiveQuestItem(tPlayer, kJade) != nullptr);
    pBlock->nBirdItemCount = 1;
    D2QuestArgStrc tMeshifTrade = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kMeshif2, 0x211);
    A3Q4::ScrollMessageCallback(pQuest, &tMeshifTrade);
    CHECK_FALSE(Holds(tPlayer, kJade));
    CHECK(Holds(tPlayer, kGoldBird));
    CHECK(pBlock->nBirdItemCount == 1);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pBlock->bJadeGivenToMeshif == 1);
    tDeact.pTarget = tMeshif.Get();
    A3Q4::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(pBlock->bJadeGivenToMeshif == 0);
    // Meshif without the jade: nothing.
    A3Q4::ScrollMessageCallback(pQuest, &tMeshifTrade);
    CHECK(Holds(tPlayer, kGoldBird));

    // Cain 0x213: Step0x04, traded flag, the party copy of state 4.
    D2QuestArgStrc tCainBird = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCain3, 0x213);
    tCainBird.pTarget = tCain.Get();
    A3Q4::ScrollMessageCallback(pQuest, &tCainBird);
    CHECK(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x04));
    CHECK(pBlock->bAlchemistTradedBird == 1);
    CHECK(Has(pMate, QUEST_TheGoldenBird, QUESTSTATE_Step0x04));
    tDeact.pTarget = tCain.Get();
    A3Q4::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(pBlock->bAlchemistTradedBird == 0);

    // Alkor 0x216 with the bird: bird taken, state 4 (0x1fd), RewardAwaits, the party copy of state 1
    // (RewardAwaits).
    A3Q4::ScrollMessageCallback(pQuest, &tMeshifTrade);  // still no jade: no-op
    D2QuestArgStrc tAlkorTake = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAlkor, 0x216);
    A3Q4::ScrollMessageCallback(pQuest, &tAlkorTake);
    CHECK_FALSE(Holds(tPlayer, kGoldBird));
    CHECK(pBlock->nBirdItemCount == 0);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_RewardAwaits));
    CHECK(pBlock->bRewardGivenToAlchemist == 1);
    CHECK(Has(pMate, QUEST_TheGoldenBird, QUESTSTATE_RewardAwaits));
    tDeact.pTarget = tAlkor.Get();
    A3Q4::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 5);
    CHECK(pBlock->bRewardGivenToAlchemist == 0);
    CHECK(pBlock->bBirdDropped == 1);

    // Alkor 0x21a: RewardAwaits -> Completed + JustCompleted, steps cleared, Step0x05, state 5 (0x218),
    // the potion in the inventory, listed, the game's JustCompleted.
    D2QuestArgStrc tAlkorReward = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAlkor, 0x21a);
    A3Q4::ScrollMessageCallback(pQuest, &tAlkorReward);
    CHECK(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_JustCompleted));
    CHECK_FALSE(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x04));
    CHECK(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x05));
    CHECK(pQuest->nStateFlag == 5);
    CHECK(Holds(tPlayer, kPotion));
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    CHECK(GameFlag(tPlayer.pGame, QUEST_TheGoldenBird, QUESTSTATE_JustCompleted));
    TakeQuestItem(tPlayer, kPotion);
    // Completed: every line is ignored.
    pQuest->nStateFlag = 1;
    A3Q4::ScrollMessageCallback(pQuest, &tCainTell);
    CHECK(pQuest->nStateFlag == 1);
    ClearSlot(pRecord, QUEST_TheGoldenBird);
    ClearSlot(pMate, QUEST_TheGoldenBird);
}

TEST_CASE("quests: A3Q4 pickups, the boss drop and the carrier bookkeeping") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BirdItems");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Bird(tPlayer);
    D2QuestDataA3Q4Strc * pBlock = pQuest->pQuestSpecificData.pA3Q4;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    memset(pBlock, 0, sizeof(*pBlock));
    const std::vector<uint32_t> aItems = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;

    // MonsterKilledCallback: tracking off -> nothing; on -> the jade drops from the victim, slot 8
    // unhooked, count 1, drop disabled, given, state 1 (0x36f), journal 1.
    ScopedNpc tVictim(tPlayer, kOrmus);
    REQUIRE(tVictim.Get() != nullptr);
    D2QuestArgStrc tKill = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, tVictim.Get());
    pBlock->bBirdDropEnabled = true;
    A3Q4::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->nBirdItemCount == 0);
    pBlock->bBossKillTracking = true;
    // A killer who completed the quest: nothing.
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Completed);
    A3Q4::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->nBirdItemCount == 0);
    Unset(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Completed);
    pQuest->sStateFunctions.fpQuestStateHandler[8] = A3Q4::MonsterKilledCallback;
    A3Q4::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[8] == nullptr);
    CHECK(pBlock->nBirdItemCount == 1);
    CHECK_FALSE(pBlock->bBirdDropEnabled);
    CHECK(pBlock->bBirdItemGiven);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK_FALSE(pBlock->bBossKillTracking);
    CHECK(D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aItems) == 1);
    // A second kill with journal already set: drop, tracking cleared, journal untouched.
    pBlock->bBirdDropEnabled = true;
    pBlock->bBossKillTracking = true;
    pQuest->nStateFlagPrev = 2;
    A3Q4::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK_FALSE(pBlock->bBossKillTracking);
    CHECK(D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aItems) == 1);

    // ItemPickedUpCallback: the jade -> journal 1, state 1, Step0x06 once; the bird -> state 3,
    // journal 3; anything else nothing; RewardAwaits blocks it.
    D2UnitStrc * pJade = GiveQuestItem(tPlayer, kJade);
    REQUIRE(pJade != nullptr);
    pQuest->nStateFlag = 0;
    D2QuestArgStrc tPick = MakeArg(tPlayer.pGame, 4, tPlayer.pUnit, pJade);
    A3Q4::ItemPickedUpCallback(pQuest, &tPick);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x06));
    A3Q4::ItemPickedUpCallback(pQuest, &tPick);
    D2UnitStrc * pBird = GiveQuestItem(tPlayer, kGoldBird);
    REQUIRE(pBird != nullptr);
    tPick.pTarget = pBird;
    A3Q4::ItemPickedUpCallback(pQuest, &tPick);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 3);
    D2UnitStrc * pTome = GiveQuestItem(tPlayer, kTome);
    REQUIRE(pTome != nullptr);
    tPick.pTarget = pTome;
    A3Q4::ItemPickedUpCallback(pQuest, &tPick);
    CHECK(pQuest->nStateFlag == 3);
    TakeQuestItem(tPlayer, kTome);
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_RewardAwaits);
    tPick.pTarget = pJade;
    A3Q4::ItemPickedUpCallback(pQuest, &tPick);
    CHECK(pQuest->nStateFlag == 3);
    Unset(pRecord, QUEST_TheGoldenBird, QUESTSTATE_RewardAwaits);

    // PlayerJoinedGameCallback: jade and bird both count; back to one after a loss re-shows.
    pBlock->nBirdItemCount = 0;
    pBlock->bReShowPending = 1;
    D2QuestArgStrc tJoin = MakeArg(tPlayer.pGame, 0xe, tPlayer.pUnit, nullptr);
    A3Q4::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pBlock->nBirdItemCount == 2);
    CHECK(pBlock->bReShowPending == 1);
    TakeQuestItem(tPlayer, kJade);
    pBlock->nBirdItemCount = 0;
    A3Q4::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pBlock->nBirdItemCount == 1);
    CHECK(pBlock->bReShowPending == 0);
    CHECK(pQuest->nStateFlagPrev == 3);  // the bird: journal 3
    // PlayerDroppedWithQuestItemCallback: the last item after a drop, below state 4 -> re-show
    // pending, journal 6.
    pQuest->nStateFlag = 3;
    pBlock->bBirdItemGiven = true;
    A3Q4::PlayerDroppedWithQuestItemCallback(pQuest, &tJoin);
    CHECK(pBlock->nBirdItemCount == 0);
    CHECK(pBlock->bReShowPending == 1);
    CHECK(pQuest->nStateFlagPrev == 6);
    TakeQuestItem(tPlayer, kGoldBird);
    ClearSlot(pRecord, QUEST_TheGoldenBird);
}

TEST_CASE("quests: A3Q4 rejoin restore, the sequence filter and InitData") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BirdStart");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Bird(tPlayer);
    D2QuestDataA3Q4Strc * pBlock = pQuest->pQuestSpecificData.pA3Q4;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestArgStrc tStart = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    auto Reset = [&]() {
        pBlock->bCanDropBird = 1;
        pBlock->bBirdDropEnabled = true;
        pQuest->bIsNotIntroduction = 1;
        pQuest->nStateFlag = 0;
        pQuest->nStateFlagPrev = 0;
    };
    // Nothing: untouched.
    Reset();
    A3Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->bCanDropBird == 1);
    CHECK(pQuest->nStateFlag == 0);
    // The jade: drops off; 1/1, with Step0x02 2/2.
    REQUIRE(GiveQuestItem(tPlayer, kJade) != nullptr);
    A3Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->bCanDropBird == 0);
    CHECK_FALSE(pBlock->bBirdDropEnabled);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->nStateFlagPrev == 1);
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x02);
    A3Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 2);
    TakeQuestItem(tPlayer, kJade);
    // The bird: 3/3, with Step0x04 3/4.
    Reset();
    REQUIRE(GiveQuestItem(tPlayer, kGoldBird) != nullptr);
    A3Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 3);
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x04);
    A3Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlagPrev == 4);
    TakeQuestItem(tPlayer, kGoldBird);
    // Completed or RewardAwaits: closed for the game, no drop.
    Reset();
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_RewardAwaits);
    A3Q4::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->bIsNotIntroduction == 0);
    CHECK(pBlock->bCanDropBird == 0);
    ClearSlot(pRecord, QUEST_TheGoldenBird);

    // ChangedLevelCallback leaving the docks unlists the player.
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    D2QuestArgStrc tLeave = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x4b, 0x4c);
    A3Q4::ChangedLevelCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    D2QuestArgStrc tOther = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x4c, 0x4d);
    A3Q4::ChangedLevelCallback(pQuest, &tOther);

    // SequenceFilter: live and unfinished -> true. Finished -> internal 16 (Khalim's Will, which
    // bumps 0 -> 1) or the Blade (internal 17, also bumped).
    Reset();
    CHECK(A3Q4::SequenceFilter(pQuest));
    pQuest->nStateFlag = 5;
    D2QuestDataStrc * pKhalim = Quest(tPlayer.pGame, QUESTINT_KhalimsWill);
    D2QuestDataStrc * pBlade = Quest(tPlayer.pGame, QUESTINT_BladeOfTheOldReligion);
    pKhalim->bIsNotIntroduction = 1;
    pKhalim->nStateFlag = 0;
    pBlade->bIsNotIntroduction = 1;
    pBlade->nStateFlag = 0;
    CHECK(A3Q4::SequenceFilter(pQuest));
    CHECK(pKhalim->nStateFlag == 1);
    CHECK(pBlade->nStateFlag == 1);

    A3Q4::InitData(pQuest);
    CHECK(pQuest->nQuestIdReal == QUEST_TheGoldenBird);
    CHECK(pQuest->nSequenceQuestId == QUEST_SpokeToHratli);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[9] == A3Q4::PlayerDroppedWithQuestItemCallback);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[10] == A3Q4::PlayerLeavesGameCallback);
    REQUIRE(pQuest->pQuestSpecificData.pA3Q4 != nullptr);
    CHECK(pQuest->pQuestSpecificData.pA3Q4->bCanDropBird == 1);
    CHECK(pQuest->pQuestSpecificData.pA3Q4->bBirdDropEnabled);
}

TEST_CASE("quests: A3Q4 notify and party copy writers") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BirdNotify");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Bird(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    tPlayer.Drain();
    A3Q4::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(HasQuestState(tPlayer.Drain(), QUESTINT_TheGoldenBird));
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Completed);
    A3Q4::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(HasQuestState(tPlayer.Drain(), QUESTINT_TheGoldenBird));
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_CannotCompleteQuestInGame);
    A3Q4::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(HasQuestState(tPlayer.Drain(), QUESTINT_TheGoldenBird));
    ClearSlot(pRecord, QUEST_TheGoldenBird);
    // PlayerSetGoldenBirdQuestState writes the block's state bit unless done or rewarded.
    pQuest->pQuestSpecificData.pA3Q4->nGoldenBirdState = 4;
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_RewardAwaits);
    A3Q4::PlayerSetGoldenBirdQuestState(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x04));
    Unset(pRecord, QUEST_TheGoldenBird, QUESTSTATE_RewardAwaits);
    A3Q4::PlayerSetGoldenBirdQuestState(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x04));
    ClearSlot(pRecord, QUEST_TheGoldenBird);
}
