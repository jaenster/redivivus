// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Search for Cain (A1Q4) world side: the Inifuss tree, the Cairn Stones, the gibbet in Tristram,
// Cain's spawn and portal objects, the Cow King and the cow portal, Wirt's gold, the level events and
// the forced start. Objects are spawned beside a fixture player (in the level the code checks, where
// it checks one) and operated through the operate and init functions the object tables name.
// Expected values are the branches of the 1.14d functions (Source/D2Game/Quests/A1Q4.cpp, MATCH).
#include "Redivivus/Server/test/engine/d2game_quests/quests_quests_a1_fixture.h"

#include "Source/D2Common/Items/Items.h"
#include "Source/D2Game/Monster/MonsterAI.h"
#include "Source/D2Game/Quests/A1Q4.h"
#include "Source/D2Headers/D2OriginalLimits.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a1;

namespace {

namespace A1Q4 = D2Game::Quests::QUESTS::A1Q4;
constexpr int kStoneAlpha = 17;  // objects.txt 17..21: StoneAlpha..StoneLambda, bOperateFunction 9, bInitFunction 6
constexpr int kGibbet = 26;      // objects.txt 26: bOperateFunction 10, bInitFunction 7
constexpr int kInifuss = 30;     // objects.txt 30: bOperateFunction 12, bInitFunction 9
constexpr int kDummySS = 61;     // objects.txt 61: bInitFunction 13 (the rescue marker)
constexpr int kCainPortal = 189; // objects.txt 189 (0xbd): the portal Cain leaves Tristram by
constexpr int kWirt = 268;       // objects.txt 268: wirt's body
constexpr int kMalusObject = 108;

D2QuestDataA1Q4Strc * Block(D2QuestDataStrc * pQuest) {
    return pQuest->pQuestSpecificData.pA1Q4;
}

int Mode(UNIT * pUnit) {
    return (int)pUnit->eAnimMode.eObjectMode;
}

D2QuestDataStrc * FreshCain(TestPlayer & tPlayer) {
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    D2QuestDataA1Q4Strc * pBlock = Block(pQuest);
    memset(pBlock, 0, offsetof(D2QuestDataA1Q4Strc, sQuestGUID1));
    Q::SetPlayerCountToZero(&pBlock->sQuestGUID1);
    Q::SetPlayerCountToZero(&pBlock->sQuestGUID2);
    pQuest->bInThisGame = 1;
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    return pQuest;
}

}  // namespace

TEST_CASE("quests: A1Q4 the Inifuss tree drops the Scroll of Inifuss once") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1Tree");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshCain(tPlayer);
    D2QuestDataA1Q4Strc * pBlock = Block(pQuest);
    D2BitBufferStrc * pRecord = Record(tPlayer);

    // InitFuncInifussTree (on spawn): saved, mode = nStonesUnitGUID (0) on a live, unactivated quest.
    ScopedUnit tTree(tPlayer, kInifuss);
    REQUIRE(tTree.Get() != nullptr);
    CHECK(pBlock->sSub.bTreeObjectSaved == 1);
    CHECK(Mode(tTree.Get()) == OBJECT_MODE_NEUTRAL);
    // On a closed quest it takes mode 1 (nStonesUnitGUID forced to 1).
    pQuest->bInThisGame = 0;
    D2ObjectInitFnArg tInit = InitArg(tPlayer.pGame, tTree.Get());
    A1Q4::InitFuncInifussTree(&tInit);
    CHECK(pBlock->sSub.nStonesUnitGUID == 1);
    CHECK(Mode(tTree.Get()) == OBJECT_MODE_OPERATING);

    // OperateFuncActivateInifussTree: a closed quest just plays the tree (Operating).
    D2Common::Units::ChangeAnimMode(tTree.Get(), OBJECT_MODE_NEUTRAL);
    D2ObjectOperateFnArg tOp = OperateArg(tPlayer.pGame, tTree.Get(), tPlayer.pUnit);
    CHECK(A1Q4::OperateFuncActivateInifussTree(&tOp) == 0);
    CHECK(Mode(tTree.Get()) == OBJECT_MODE_OPERATING);
    CHECK(tSpawns.Added(UNIT_ITEM).empty());
    // Live but past the rescue (state 6): nothing.
    pQuest->bInThisGame = 1;
    pBlock->sSub.nStonesUnitGUID = 0;
    D2Common::Units::ChangeAnimMode(tTree.Get(), OBJECT_MODE_NEUTRAL);
    pQuest->nStateFlag = 6;
    A1Q4::OperateFuncActivateInifussTree(&tOp);
    CHECK(pQuest->nStateFlag == 6);
    CHECK(pBlock->sSub.nTreeObjectGUID == 0);
    // A player already carrying a scroll: nothing drops.
    pQuest->nStateFlag = 1;
    REQUIRE(GiveItem(tPlayer, kDecipheredScroll) != nullptr);
    A1Q4::OperateFuncActivateInifussTree(&tOp);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(tSpawns.Added(UNIT_ITEM).empty());
    Q::RemoveQuestItemFromPlayer(tPlayer.pGame, tPlayer.pUnit, kDecipheredScroll);
    // A player whose reward awaits: nothing.
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    A1Q4::OperateFuncActivateInifussTree(&tOp);
    CHECK(pQuest->nStateFlag == 1);
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);

    // The first real operate: state 4, the scroll on the ground, prev 2, the drop handler (slot 9)
    // hooked, the scroll's GUID, one held item, the tree Operating and remembered.
    pQuest->sStateFunctions.pCallback[QUESTCALLBACK_PLAYERDROPPEDWITHQUESTITEM] = nullptr;
    A1Q4::OperateFuncActivateInifussTree(&tOp);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pQuest->sStateFunctions.pCallback[QUESTCALLBACK_PLAYERDROPPEDWITHQUESTITEM] == A1Q4::PlayerDroppedWithQuestItemCallback);
    const std::vector<uint32_t> aItems = tSpawns.Added(UNIT_ITEM);
    REQUIRE(aItems.size() == 1);
    UNIT * pDropped = D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, aItems[0]);
    REQUIRE(pDropped != nullptr);
    CHECK(D2Common::ITEMS::Items::GetItemsTxtCode(pDropped) == kScrollOfInifuss);
    CHECK(pBlock->sSub.nScrollItemGUID == (int32_t)aItems[0]);
    CHECK(pBlock->sSub.bScrollItemGUIDSet == 1);
    CHECK(pBlock->sSub.bScrollOfInifussFound == 1);
    CHECK(pBlock->sSub.nStonesUnitGUID == 1);
    CHECK(pBlock->sSub.nRewardRetryCount == 1);
    CHECK(pBlock->sSub.nTreeObjectGUID == (int32_t)tTree.Guid());
    CHECK(Mode(tTree.Get()) == OBJECT_MODE_OPERATING);
    // Operated once, the tree is no longer neutral: a second operate drops nothing.
    A1Q4::OperateFuncActivateInifussTree(&tOp);
    CHECK(tSpawns.Added(UNIT_ITEM).size() == 1);
}

TEST_CASE("quests: A1Q4 the Cairn Stones open in the rolled order with the deciphered scroll") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1Stones");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    LevelRoom tField = RoomOf(tPlayer.pGame, LEVEL_StonyField);
    REQUIRE(tField.pRoom != nullptr);
    ScopedMove tMove(tPlayer, tField);
    REQUIRE(LevelOf(tPlayer.pUnit) == LEVEL_StonyField);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshCain(tPlayer);
    D2QuestDataA1Q4Strc * pBlock = Block(pQuest);
    const int16_t * aStones = (const int16_t *)pBlock;      // the stone order at +0
    const uint16_t & nIndex = *(const uint16_t *)((const uint8_t *)pBlock + 0xc);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    pQuest->nStateFlag = 0;

    // The rescue marker (objects.txt 61): its init attaches it to the quest, which arms the rescue
    // with its GUID (AttachToUnitByQuestId -> SetRescueTrigger for class 0x3d).
    ScopedUnit tMarker(tPlayer, kDummySS, -4, -4);
    REQUIRE(tMarker.Get() != nullptr);
    CHECK(pBlock->sSub.bRescueArmed);
    CHECK(pBlock->sSub.nUnitGUID == (int32_t)tMarker.Guid());

    // The five stones; InitFuncCairnStone leaves them neutral on a live, unsolved quest.
    std::vector<ScopedUnit *> aStoneUnits;
    for (int i = 0; i < 5; i++) {
        aStoneUnits.push_back(new ScopedUnit(tPlayer, kStoneAlpha + i, 2 + 2 * i, 3));
        REQUIRE(aStoneUnits.back()->Get() != nullptr);
        CHECK(Mode(aStoneUnits.back()->Get()) == OBJECT_MODE_NEUTRAL);
    }
    auto StoneOfClass = [&](int nClass) { return aStoneUnits[nClass - kStoneAlpha]->Get(); };

    // No deciphered scroll: the order is rolled on first use, the no-scroll count goes up, nothing else.
    D2ObjectOperateFnArg tFirst = OperateArg(tPlayer.pGame, StoneOfClass(kStoneAlpha), tPlayer.pUnit);
    CHECK(A1Q4::OperateFuncActivateCairnStone(&tFirst) == 0);
    CHECK(pBlock->sSub.bStoneOrderRolled == 1);
    CHECK(pBlock->sSub.nNoScrollClickCount == 1);
    CHECK(pQuest->nStateFlag == 0);
    // A player whose reward awaits is turned away before the count.
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    A1Q4::OperateFuncActivateCairnStone(&tFirst);
    CHECK(pBlock->sSub.nNoScrollClickCount == 1);
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);

    // With the scroll and the rescue armed: state 0 -> 1 (the armed branch), then -> 5. A stone out
    // of order is ignored.
    REQUIRE(GiveItem(tPlayer, kDecipheredScroll) != nullptr);
    int nWrong = aStones[1];
    D2ObjectOperateFnArg tWrong = OperateArg(tPlayer.pGame, StoneOfClass(nWrong), tPlayer.pUnit);
    A1Q4::OperateFuncActivateCairnStone(&tWrong);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(nIndex == 0);
    CHECK(Mode(StoneOfClass(nWrong)) == OBJECT_MODE_NEUTRAL);

    // The right order: each stone Operating, the marker's mode the stone count.
    pBlock->sSub.nRewardRetryCount = 1;
    for (int i = 0; i < 4; i++) {
        D2ObjectOperateFnArg tOp = OperateArg(tPlayer.pGame, StoneOfClass(aStones[i]), tPlayer.pUnit);
        A1Q4::OperateFuncActivateCairnStone(&tOp);
        CHECK(nIndex == i + 1);
        CHECK(Mode(StoneOfClass(aStones[i])) == OBJECT_MODE_OPERATING);
        CHECK(Mode(tMarker.Get()) == i + 2);
    }
    CHECK(pBlock->sSub.bStoneSequenceComplete == 0);
    // The fifth: solved, the marker to 6, the scroll taken, prev 4, Step0x04, event 1 for the client.
    tPlayer.pGame->hsQuestList->nEventId = 0;
    D2ObjectOperateFnArg tLast = OperateArg(tPlayer.pGame, StoneOfClass(aStones[4]), tPlayer.pUnit);
    A1Q4::OperateFuncActivateCairnStone(&tLast);
    CHECK(nIndex == 5);
    CHECK(pBlock->sSub.bStoneSequenceComplete == 1);
    CHECK(Mode(tMarker.Get()) == OBJECT_MODE_SPECIAL3);
    CHECK_FALSE(HasItem(tPlayer, kDecipheredScroll));
    CHECK(pBlock->sSub.nRewardRetryCount == 0);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x04));
    CHECK(tPlayer.pGame->hsQuestList->nEventId == 1);
    // The stones open the way: a Cairnstones missile beside StoneLambda (missiles.txt "cairnstones").
    CHECK(tSpawns.Added(UNIT_MISSILE).size() >= 1);
    // Solved: another operate changes nothing.
    REQUIRE(GiveItem(tPlayer, kDecipheredScroll) != nullptr);
    A1Q4::OperateFuncActivateCairnStone(&tFirst);
    CHECK(nIndex == 5);

    // InitFuncCairnStone on a solved quest opens the stone (Opened, 2).
    pBlock->sSub.bStonesSolved = 1;
    D2ObjectInitFnArg tInit = InitArg(tPlayer.pGame, StoneOfClass(kStoneAlpha + 1));
    A1Q4::InitFuncCairnStone(&tInit);
    CHECK(Mode(StoneOfClass(kStoneAlpha + 1)) == OBJECT_MODE_OPENED);
    pBlock->sSub.bStonesSolved = 0;
    pBlock->sSub.bQuestObjectsActivated = 1;
    D2Common::Units::ChangeAnimMode(StoneOfClass(kStoneAlpha + 1), OBJECT_MODE_NEUTRAL);
    A1Q4::InitFuncCairnStone(&tInit);
    CHECK(Mode(StoneOfClass(kStoneAlpha + 1)) == OBJECT_MODE_OPENED);
    // A pending portal byte of the stone goes back to neutral and is cleared.
    pBlock->sSub.bQuestObjectsActivated = 0;
    pBlock->sSub.bPortalSpawnPending[1] = 1;
    A1Q4::InitFuncCairnStone(&tInit);
    CHECK(pBlock->sSub.bPortalSpawnPending[1] == 0);
    CHECK(Mode(StoneOfClass(kStoneAlpha + 1)) == OBJECT_MODE_NEUTRAL);
    // Restoring (a finished quest re-entered): StoneAlpha records its GUID for the portal and arms the
    // portal timer once; every stone opens.
    pBlock->sSub.bStonesRestorePending = 1;
    pBlock->sSub.nStoneAttemptCount = 0;
    D2QuestTimerStrc * pTimerBefore = tPlayer.pGame->hsQuestList->pTimer;
    D2ObjectInitFnArg tAlpha = InitArg(tPlayer.pGame, StoneOfClass(kStoneAlpha));
    A1Q4::InitFuncCairnStone(&tAlpha);
    CHECK(pBlock->sSub.bStonesRestorePending == 0);
    CHECK(pBlock->sSub.nPortalGUID == aStoneUnits[0]->Guid());
    CHECK((pBlock->sSub.nStoneAttemptCount & 0xff) == 1);
    REQUIRE(tPlayer.pGame->hsQuestList->pTimer != pTimerBefore);
    CHECK(tPlayer.pGame->hsQuestList->pTimer->pfUpdate == A1Q4::SpawnTristramPortal);
    CHECK(Mode(StoneOfClass(kStoneAlpha)) == OBJECT_MODE_OPENED);

    // SpawnTristramPortal: a red portal (objects.txt 60) beside StoneAlpha; the spawned byte set.
    CHECK(A1Q4::SpawnTristramPortal(tPlayer.pGame, pQuest) == 1);
    CHECK((pBlock->sSub.nStoneAttemptCount & 0xff) == 0);
    CHECK((pBlock->sSub.nStoneAttemptCount >> 8) == 1);
    CHECK(tSpawns.AddedOfClass(UNIT_OBJECT, 60) >= 1);
    // Without the stone: only the pending byte is cleared.
    pBlock->sSub.nPortalGUID = 0;
    pBlock->sSub.nStoneAttemptCount = 1;
    CHECK(A1Q4::SpawnTristramPortal(tPlayer.pGame, pQuest) == 1);
    CHECK(pBlock->sSub.nStoneAttemptCount == 0);
    for (ScopedUnit * p : aStoneUnits) {
        delete p;
    }
}

TEST_CASE("quests: A1Q4 opening the gibbet in Tristram credits the opener") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1Gibbet");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    LevelRoom tTris = RoomOf(tPlayer.pGame, LEVEL_Tristram);
    REQUIRE(tTris.pRoom != nullptr);
    ScopedMove tMove(tPlayer, tTris);
    REQUIRE(LevelOf(tPlayer.pUnit) == LEVEL_Tristram);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshCain(tPlayer);
    D2QuestDataA1Q4Strc * pBlock = Block(pQuest);
    D2BitBufferStrc * pRecord = Record(tPlayer);

    // InitFuncCainGibbet -> InitCainGibbetObject: mode = nCairnAnimState (0), saved with its GUID.
    ScopedUnit tGibbet(tPlayer, kGibbet);
    REQUIRE(tGibbet.Get() != nullptr);
    CHECK(Mode(tGibbet.Get()) == OBJECT_MODE_NEUTRAL);
    CHECK(pBlock->sSub.bCairnStonesObjectSaved == 1);
    CHECK(pBlock->sSub.nCairnStonesObjectGUID == (int32_t)tGibbet.Guid());

    // RegisterTristramVisitor: a player in Tristram is remembered.
    CHECK(A1Q4::RegisterTristramVisitor(tPlayer.pGame, tPlayer.pUnit, nullptr) == 1);
    CHECK(pBlock->sSub.pUnit == tPlayer.pUnit);

    // OperateFuncOpenCainGibbet by a player whose reward awaits: no credit.
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    D2ObjectOperateFnArg tOp = OperateArg(tPlayer.pGame, tGibbet.Get(), tPlayer.pUnit);
    CHECK(A1Q4::OperateFuncOpenCainGibbet(&tOp) == 0);
    CHECK(Mode(tGibbet.Get()) == OBJECT_MODE_NEUTRAL);
    CHECK(pBlock->sSub.nPlayerGUID == 0);
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    // Past the rescue (state 6): nothing.
    pQuest->nStateFlag = 6;
    A1Q4::OperateFuncOpenCainGibbet(&tOp);
    CHECK(Mode(tGibbet.Get()) == OBJECT_MODE_NEUTRAL);
    pQuest->nStateFlag = 4;

    // The opener: gibbet Operating, anim state 3, the opener's GUID, JustCompleted and RewardAwaits.
    A1Q4::OperateFuncOpenCainGibbet(&tOp);
    CHECK(Mode(tGibbet.Get()) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->sSub.nCairnAnimState == 3);
    CHECK(pBlock->sSub.nPlayerGUID == (int32_t)UnitGetId(tPlayer.pUnit));
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits));

    // CreateTownPortalFromScroolTree (the gibbet's object event): the gibbet to mode 3, Cain (cain1)
    // spawned beside it, the player in Tristram credited, prev 6 broadcast.
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
    pBlock->sSub.nCairnAnimState = 0;
    A1Q4::CreateTownPortalFromScroolTree(tPlayer.pGame, tGibbet.Get());
    CHECK(pBlock->sSub.nCairnAnimState == 3);
    CHECK(Mode(tGibbet.Get()) == OBJECT_MODE_SPECIAL0);
    CHECK(tSpawns.AddedOfClass(UNIT_MONSTER, 0x92) == 1);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(pQuest->nStateFlagPrev == 6);
    // Once the quest objects are activated it does nothing.
    pBlock->sSub.bQuestObjectsActivated = 1;
    pQuest->nStateFlagPrev = 0;
    A1Q4::CreateTownPortalFromScroolTree(tPlayer.pGame, tGibbet.Get());
    CHECK(pQuest->nStateFlagPrev == 0);
    CHECK(tSpawns.AddedOfClass(UNIT_MONSTER, 0x92) == 1);

    // CompleteOnEnterTristram for a player in Tristram: JustCompleted and RewardAwaits.
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
    CHECK(A1Q4::CompleteOnEnterTristram(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits));
}

TEST_CASE("quests: A1Q4 a player elsewhere is locked out when Cain is freed") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1GibbetAway");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshCain(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedUnit tGibbet(tPlayer, kGibbet);
    REQUIRE(tGibbet.Get() != nullptr);
    // The player stands in town, not in Tristram: SetQuestCannotComplete locks it out.
    A1Q4::CreateTownPortalFromScroolTree(tPlayer.pGame, tGibbet.Get());
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK_FALSE(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits));
    CHECK(pQuest->nStateFlagPrev == 6);
}

TEST_CASE("quests: A1Q4 the guard timer removes Cain from Tristram") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1CainGone");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshCain(tPlayer);
    D2QuestDataA1Q4Strc * pBlock = Block(pQuest);
    ScopedNpc tCain(tPlayer, 0x92);
    ScopedNpc tAkara(tPlayer, 0x94);
    REQUIRE(tCain.Get() != nullptr);
    REQUIRE(tAkara.Get() != nullptr);
    // RemoveCainFromTristram (0022115b): any other monster -> 0.
    CHECK(A1Q4::RemoveCainFromTristram(tPlayer.pGame, tAkara.Get(), nullptr) == 0);
    CHECK(A1Q4::RemoveCainFromTristram(tPlayer.pGame, nullptr, nullptr) == 0);
    // TimerRemoveCainFromTristram: every cain1 handled, the timer flag cleared, done (1). A Cain with
    // no AI sub-state dies (mode Death) and arms the portal.
    pBlock->sSub.bRogueGuardTimerArmed = true;
    const bool bHadSub = D2Game::Monster::MonsterAI::HasAiSub(tCain.Get()->uTypeData.ptMonsterInfo->pMonsterAi) != 0;
    CHECK(A1Q4::TimerRemoveCainFromTristram(tPlayer.pGame, pQuest) == 1);
    CHECK_FALSE(pBlock->sSub.bRogueGuardTimerArmed);
    if (!bHadSub) {
        CHECK(tCain.Get()->eAnimMode.eMonsterMode == MMODE_DEATH);
        CHECK(pBlock->sSub.bPortalArmed == 1);
    }
    CHECK(A1Q4::RemoveCainFromTristram(tPlayer.pGame, tCain.Get(), nullptr) == 1);
}

TEST_CASE("quests: A1Q4 the forced starts activate the stones and the tree") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1Force");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshCain(tPlayer);
    D2QuestDataA1Q4Strc * pBlock = Block(pQuest);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedUnit tGibbet(tPlayer, kGibbet, 3, 3);
    ScopedUnit tTree(tPlayer, kInifuss, -3, 3);
    REQUIRE(tGibbet.Get() != nullptr);
    REQUIRE(tTree.Get() != nullptr);
    pBlock->sSub.bTreeObjectSaved = 1;
    pBlock->sSub.nTreeObjectGUID = (int32_t)tTree.Guid();

    // ForceStartQuestProgression: the gibbet (saved by its init) to mode 3, anim state 3, the tree to
    // mode 1, the guard timer armed, the objects activated, state 6, done once.
    D2QuestTimerStrc * pTimerBefore = tPlayer.pGame->hsQuestList->pTimer;
    A1Q4::ForceStartQuestProgression(tPlayer.pGame);
    CHECK(Mode(tGibbet.Get()) == OBJECT_MODE_SPECIAL0);
    CHECK(pBlock->sSub.nCairnAnimState == 3);
    CHECK(Mode(tTree.Get()) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->sSub.bRogueGuardTimerArmed);
    REQUIRE(tPlayer.pGame->hsQuestList->pTimer != pTimerBefore);
    CHECK(tPlayer.pGame->hsQuestList->pTimer->pfUpdate == A1Q4::TimerRemoveCainFromTristram);
    CHECK(pBlock->sSub.bQuestObjectsActivated == 1);
    CHECK(pQuest->nStateFlag == 6);
    CHECK(pBlock->sSub.bForceStartDone == 1);
    pQuest->nStateFlag = 2;
    A1Q4::ForceStartQuestProgression(tPlayer.pGame);
    CHECK(pQuest->nStateFlag == 2);

    // ForceStartQuest (Warriv's act change): objects activated already -> nothing.
    A1Q4::ForceStartQuest(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pQuest->nStateFlag == 2);
    // Fresh: state 7, prev 5, the game's JustCompleted, the Cain spawn pending, the player locked out
    // and put in list 1 (MarkCannotComplete).
    pBlock->sSub.bQuestObjectsActivated = 0;
    pBlock->sSub.bCairnStonesObjectSaved = 0;
    A1Q4::ForceStartQuest(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pQuest->nStateFlag == 7);
    CHECK(pQuest->nStateFlagPrev == 5);
    CHECK(pBlock->sSub.bQuestObjectsActivated == 1);
    CHECK(pBlock->sSub.bPendingCairnActivation == 1);
    CHECK(GameFlag(tPlayer.pGame, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUID1, (int32_t)UnitGetId(tPlayer.pUnit)));
    // A Completed player cannot force it.
    pBlock->sSub.bQuestObjectsActivated = 0;
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Completed);
    A1Q4::ForceStartQuest(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pQuest->nStateFlag == 2);
}

TEST_CASE("quests: A1Q4 level changes advance, spawn Cain in town and close the quest") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1CainLevels");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshCain(tPlayer);
    D2QuestDataA1Q4Strc * pBlock = Block(pQuest);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);

    // ChangedLevelCallback: entering Tristram (0x26) after the forced state 6 and nothing spawned:
    // state 5, prev 4, the sync records Step0x03.
    pQuest->nStateFlag = 6;
    D2QuestArgStrc tTris = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 4, 0x26);
    A1Q4::ChangedLevelCallback(pQuest, &tTris);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x03));

    // Leaving town (old level 1) at state 2: list 1 and the participants lose the player, state 3.
    pQuest->nStateFlag = 2;
    Q::AddPlayerToList(&pBlock->sQuestGUID1, nGuid);
    Q::AddPlayerToList(&pQuest->sQuestGUID, nGuid);
    D2QuestArgStrc tLeave = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 1, 2);
    A1Q4::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUID1, nGuid));
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, nGuid));

    // Arriving in town (new level 1) with Cain's start object saved and the spawn pending: Deckard
    // Cain (cain5) appears and the block records him.
    ScopedUnit tStart(tPlayer, kDummySS, 4, -2);
    REQUIRE(tStart.Get() != nullptr);
    pBlock->sSub.bCairnObjectSaved = 1;
    pBlock->sSub.nCainSpawnObjectGUID = (int32_t)tStart.Guid();
    pBlock->sSub.bPendingCairnActivation = 1;
    pBlock->sSub.bCairnMonsterSaved = 0;
    D2QuestArgStrc tTown = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 2, 1);
    A1Q4::ChangedLevelCallback(pQuest, &tTown);
    CHECK(tSpawns.AddedOfClass(UNIT_MONSTER, 0x109) == 1);
    CHECK(pBlock->sSub.bCairnMonsterSaved == 1);
    CHECK(pBlock->sSub.bPendingCairnActivation == 0);
    UNIT * pCain = D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_MONSTER, pBlock->sSub.nCainMonsterGUID);
    REQUIRE(pCain != nullptr);
    CHECK(pCain->nClassId == 0x109);
    // Again: Cain is saved, no second one.
    A1Q4::ChangedLevelCallback(pQuest, &tTown);
    CHECK(tSpawns.AddedOfClass(UNIT_MONSTER, 0x109) == 1);

    // Reaching Lut Gholein (0x28) unrescued closes it: state 7, prev 5, objects activated, the game's
    // JustCompleted, the player locked out, the stones GUID set.
    pQuest->nStateFlag = 4;
    pBlock->sSub.bQuestObjectsActivated = 0;
    pBlock->sSub.bCairnMonsterSaved = 1;
    D2QuestArgStrc tLut = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 1, 0x28);
    A1Q4::ChangedLevelCallback(pQuest, &tLut);
    CHECK(pQuest->nStateFlag == 7);
    CHECK(pQuest->nStateFlagPrev == 5);
    CHECK(pBlock->sSub.bQuestObjectsActivated == 1);
    CHECK(pBlock->sSub.nStonesUnitGUID == 1);
    CHECK(GameFlag(tPlayer.pGame, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame));
    // A player with the reward waiting leaves town and reaches Lut Gholein without effect.
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    pQuest->nStateFlag = 2;
    A1Q4::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    pBlock->sSub.bQuestObjectsActivated = 0;
    A1Q4::ChangedLevelCallback(pQuest, &tLut);
    CHECK(pQuest->nStateFlag == 2);
}

TEST_CASE("quests: A1Q4 Cain's start position, cage and portal objects") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1CainObjs");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshCain(tPlayer);
    D2QuestDataA1Q4Strc * pBlock = Block(pQuest);
    ScopedUnit tStart(tPlayer, kDummySS, 4, -2);
    REQUIRE(tStart.Get() != nullptr);

    // InitFuncCainStartPosition: the object's GUID and position, no spawn while nothing is pending.
    D2ObjectInitFnArg tInit = InitArg(tPlayer.pGame, tStart.Get());
    A1Q4::InitFuncCainStartPosition(&tInit);
    CHECK(pBlock->sSub.nCainSpawnObjectGUID == (int32_t)tStart.Guid());
    CHECK(pBlock->sSub.bCairnObjectSaved == 1);
    CHECK(pBlock->sSub.nCainStartX == tInit.nX);
    CHECK(pBlock->sSub.nCainStartY == tInit.nY);
    CHECK(tSpawns.AddedOfClass(UNIT_MONSTER, 0x109) == 0);

    // InitTristramObjects: the closing and pending flags; the start object re-inits and spawns Cain,
    // then a Cain portal (0xbd) appears where he stands and the block records it.
    A1Q4::InitTristramObjects(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pBlock->sSub.bCainTristramPortalClosing == 1);
    CHECK(tSpawns.AddedOfClass(UNIT_MONSTER, 0x109) == 1);
    CHECK(pBlock->sSub.bCairnMonsterSaved == 1);
    CHECK(*((uint8_t *)&pBlock->sSub.dwCainPortalSpawnFlags + 2) == 1);
    UNIT * pPortal = D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_OBJECT, pBlock->nCainTownPortalGUID);
    REQUIRE(pPortal != nullptr);
    CHECK(pPortal->nClassId == kCainPortal);
    // Without the start object saved only the flags change.
    pBlock->sSub.bCairnObjectSaved = 0;
    pBlock->sSub.bPendingCairnActivation = 0;
    A1Q4::InitTristramObjects(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pBlock->sSub.bPendingCairnActivation == 1);
    CHECK(tSpawns.AddedOfClass(UNIT_OBJECT, kCainPortal) == 1);

    // SpawnCainCage: a cage (0xbd) at the stored position, once.
    D2Common::Units::GetCoords(tPlayer.pUnit, &pBlock->ptCainPos);
    pBlock->ptCainPos.x += 2;
    CHECK(A1Q4::SpawnCainCage(tPlayer.pGame, tPlayer.pUnit) == 1);
    CHECK(*((uint8_t *)&pBlock->sSub.dwCainPortalSpawnFlags + 1) == 1);
    UNIT * pCage = D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_OBJECT, pBlock->nCainPortalGUID);
    REQUIRE(pCage != nullptr);
    CHECK(pCage->nClassId == kCainPortal);
    // A position in no room: nudged by 3 and retried later.
    *((uint8_t *)&pBlock->sSub.dwCainPortalSpawnFlags + 1) = 0;
    pBlock->ptCainPos.x = 10;
    pBlock->ptCainPos.y = 10;
    CHECK(A1Q4::SpawnCainCage(tPlayer.pGame, tPlayer.pUnit) == 1);
    CHECK(pBlock->ptCainPos.x == 13);
    CHECK(pBlock->ptCainPos.y == 13);

    // InitFuncCainPortal: mode 1. UpdateCainPortalInTown: mode 1 -> 2; mode 3 -> 4; mode 2 in the
    // Rogue Encampment counts updates and past 5 goes to mode 3.
    D2ObjectInitFnArg tPortalInit = InitArg(tPlayer.pGame, pCage);
    A1Q4::InitFuncCainPortal(&tPortalInit);
    CHECK(Mode(pCage) == OBJECT_MODE_OPERATING);
    A1Q4::UpdateCainPortalInTown(pQuest, pCage);
    CHECK(Mode(pCage) == OBJECT_MODE_OPENED);
    pBlock->sSub.nCainPortalUpdateCount = 0;
    pBlock->sSub.bCainTownPortalClosing = 0;
    for (int i = 1; i <= 5; i++) {
        A1Q4::UpdateCainPortalInTown(pQuest, pCage);
        CHECK(pBlock->sSub.nCainPortalUpdateCount == i);
        CHECK(Mode(pCage) == OBJECT_MODE_OPENED);
    }
    A1Q4::UpdateCainPortalInTown(pQuest, pCage);
    CHECK(pBlock->sSub.bCainTownPortalClosing == 1);
    CHECK(Mode(pCage) == OBJECT_MODE_SPECIAL0);
    A1Q4::UpdateCainPortalInTown(pQuest, pCage);
    CHECK(Mode(pCage) == OBJECT_MODE_SPECIAL1);
}

TEST_CASE("quests: A1Q4 the Malus init and Wirt's gold") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1Wirt");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshCain(tPlayer);
    D2QuestDataA1Q4Strc * pBlock = Block(pQuest);

    // InitFuncMalus -> UpdateCainNpcAnimState with Tools of the Trade: the Malus taken flag and the
    // object's GUID in the Tools block; on a closed Tools quest the Malus mode is 2 and applied.
    D2QuestDataStrc * pTools = Quest(tPlayer.pGame, QUESTINT_ToolsOfTheTrade);
    pTools->bInThisGame = 0;
    pTools->pQuestSpecificData.pA1Q3->bMalusTaken = 0;
    ScopedUnit tMalus(tPlayer, kMalusObject, 2, -3);
    REQUIRE(tMalus.Get() != nullptr);
    CHECK(pTools->pQuestSpecificData.pA1Q3->bMalusTaken == 1);
    CHECK(pTools->pQuestSpecificData.pA1Q3->nMalusGUID == (int32_t)tMalus.Guid());
    CHECK(pTools->pQuestSpecificData.pA1Q3->nMalusMode == 2);
    CHECK(Mode(tMalus.Get()) == OBJECT_MODE_OPENED);

    // DropShieldRewards (Wirt's body event): 10..19 drops armed (RollRange(10, 20)), the drop code
    // 'gld ', one gold pile dropped and counted down.
    ScopedUnit tWirt(tPlayer, kWirt, -3, -3);
    REQUIRE(tWirt.Get() != nullptr);
    A1Q4::DropShieldRewards(pQuest, tWirt.Get());
    CHECK(pBlock->sSub.bShieldDropActive);
    CHECK(tWirt.Get()->dwDropItemCode == 0x20646c67);
    CHECK(pBlock->sSub.nShieldsRemaining >= 9);
    CHECK(pBlock->sSub.nShieldsRemaining <= 18);
    const std::vector<uint32_t> aItems = tSpawns.Added(UNIT_ITEM);
    REQUIRE(aItems.size() == 1);
    UNIT * pGold = D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, aItems[0]);
    REQUIRE(pGold != nullptr);
    CHECK(D2Common::ITEMS::Items::GetItemsTxtCode(pGold) == 0x20646c67);
    // Counted down to 0: nothing more.
    pBlock->sSub.nShieldsRemaining = 0;
    A1Q4::DropShieldRewards(pQuest, tWirt.Get());
    CHECK(tSpawns.Added(UNIT_ITEM).size() == 1);
}

TEST_CASE("quests: A1Q4 the Cow King and the cow portal") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1Cows");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshCain(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    REQUIRE(tPlayer.pGame->fExpansion);
    ScopedNpc tKing(tPlayer, 391);  // hellbovine
    REQUIRE(tKing.Get() != nullptr);

    // MonsterKilledCallback (the Cow King): an expansion player who has not finished Eve of Destruction
    // gets nothing and nothing drops.
    D2QuestArgStrc tKill = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, tKing.Get());
    A1Q4::MonsterKilledCallback(pQuest, &tKill);
    CHECK_FALSE(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x10));
    CHECK(tSpawns.Added(UNIT_ITEM).empty());
    // Having finished it: Step0x10 (the Cow King killed, docs/quests.md), the drop code 'vps ' and
    // eight drops.
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Completed);
    A1Q4::MonsterKilledCallback(pQuest, &tKill);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x10));
    CHECK(tKing.Get()->dwDropItemCode == 0x20737076);
    const size_t nDrops = tSpawns.Added(UNIT_ITEM).size();
    CHECK(nDrops >= 1);
    CHECK(nDrops <= 8);
    // Already recorded: returns before dropping.
    A1Q4::MonsterKilledCallback(pQuest, &tKill);
    CHECK(tSpawns.Added(UNIT_ITEM).size() == nDrops);

    // CubeSpecialOutputCowPortal: the Cow King killed (Step0x10) refuses.
    CHECK(A1Q4::CubeSpecialOutputCowPortal(tPlayer.pGame, tPlayer.pUnit) == 0);
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x10);
    Unset(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Completed);
    // Eve of Destruction not finished: refuses.
    CHECK(A1Q4::CubeSpecialOutputCowPortal(tPlayer.pGame, tPlayer.pUnit) == 0);
    // Finished and standing in the Rogue Encampment: a red portal (objects.txt 60) to the Moo Moo
    // Farm, the game's Step0x11 (cow portal used), 1.
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Completed);
    CHECK(A1Q4::CubeSpecialOutputCowPortal(tPlayer.pGame, tPlayer.pUnit) == 1);
    CHECK(GameFlag(tPlayer.pGame, QUEST_TheSearchForCain, QUESTSTATE_Step0x11));
    CHECK(tSpawns.AddedOfClass(UNIT_OBJECT, 60) >= 1);
    // Used once in this game: refuses.
    CHECK(A1Q4::CubeSpecialOutputCowPortal(tPlayer.pGame, tPlayer.pUnit) == 0);

    // SetSecretCowLevelDiscovered: only a player in the Moo Moo Farm gets Step0x10.
    CHECK(A1Q4::SetSecretCowLevelDiscovered(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x10));
    LevelRoom tFarm = RoomOf(tPlayer.pGame, LEVEL_MooMooFarm);
    REQUIRE(tFarm.pRoom != nullptr);
    ScopedMove tMove(tPlayer, tFarm);
    REQUIRE(LevelOf(tPlayer.pUnit) == LEVEL_MooMooFarm);
    A1Q4::SetSecretCowLevelDiscovered(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x10));
}
