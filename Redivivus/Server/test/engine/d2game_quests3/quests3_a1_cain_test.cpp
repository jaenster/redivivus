// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Search for Cain (A1Q4): the forced start, the party credit helpers, the Tristram object
// restore (Cain's start spot, Cain himself and his portal) and the classic cow portal refusal.
// Expected values from the 1.14d bodies (A1Q4.cpp.map; Mac addresses in the source comments).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"

#include "Source/D2Game/Quests/A1Q4.h"

using namespace quests3;

namespace {

namespace A1Q4 = D2Game::Quests::QUESTS::A1Q4;

void ClearCain(D2BitBufferStrc * p) {
    for (int s = 0; s < 16; s++) {
        Unset(p, QUEST_TheSearchForCain, (eD2QuestState)s);
    }
}

bool Listed(const D2QuestGUIDStrc & t, uint32_t nGuid) {
    for (int i = 0; i < t.nPlayerCount && i < 32; i++) {
        if ((uint32_t)t.aPlayerGUID[i] == nGuid) {
            return true;
        }
    }
    return false;
}

// Monsters of class 0x92 (the Cain RemoveCainFromTristram kills) in the game.
int CainCount(::SGAMEDATA * pGame) {
    int n = 0;
    for (uint32_t nGuid : D2GamePlayersTest::UnitGuids(pGame, UNIT_MONSTER)) {
        D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, nGuid);
        n += p && p->nClassId == 0x92 ? 1 : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("quests: A1Q4 ForceStartQuest jumps to state 7 and locks the unfinished player out") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3a1Force");
    REQUIRE(tPlayer.Ok());
    // RemoveCainFromTristram would kill a 0x92 Cain of the shared game
    REQUIRE(CainCount(tPlayer.pGame) == 0);
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    REQUIRE(pQuest);
    D2QuestDataA1Q4Strc * pData = pQuest->pQuestSpecificData.pA1Q4;
    D2BitBufferStrc * pRec = Record(tPlayer);
    ClearCain(pRec);
    Unset(tPlayer.pGame->pQuestControl->pQuestFlags, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
    pQuest->nStateFlag = 2;
    pData->sSub.bQuestObjectsActivated = 0;
    pData->sSub.bCairnStonesObjectSaved = 0;
    pData->sSub.bTreeObjectSaved = 0;
    pData->sSub.bPortalArmed = 1;  // skips RemoveInactiveUnitByTypeAndId
    pData->sSub.bCairnMonsterSaved = 0;
    pData->sSub.bPendingCairnActivation = 0;
    pData->sSub.nCairnAnimState = 0;
    pData->sQuestGUID1.nPlayerCount = 0;
    tPlayer.Drain();

    A1Q4::ForceStartQuest(tPlayer.pGame, tPlayer.pUnit);
    // sActivateCairnStonesAndTree(0, 1): no stones object saved -> anim state 3; objects active;
    // no Cain monster saved -> pending activation
    CHECK(pData->sSub.nCairnAnimState == 3);
    CHECK(pData->sSub.bQuestObjectsActivated == 1);
    CHECK(pData->sSub.bPendingCairnActivation == 1);
    CHECK(pQuest->nStateFlag == 7);
    CHECK(pQuest->nStateFlagPrev == 5);
    CHECK(GameFlag(tPlayer.pGame, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted));
    // MarkCannotComplete: not Completed/RewardAwaits -> CannotComplete and listed in sQuestGUID1
    CHECK(Has(pRec, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(Listed(pData->sQuestGUID1, tPlayer.pUnit->nUnitGUID));
    // NotifyQuestStateToPlayer: a 0x5D for internal quest 4
    CHECK_FALSE(QuestStatePackets(tPlayer.Drain(), 4).empty());

    // a second call: objects already active -> nothing changes
    pQuest->nStateFlag = 2;
    A1Q4::ForceStartQuest(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pQuest->nStateFlag == 2);
    // a player with the reward pending is left alone too
    pData->sSub.bQuestObjectsActivated = 0;
    Set(pRec, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    A1Q4::ForceStartQuest(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pQuest->nStateFlag == 2);
    ClearCain(pRec);
    Set(pRec, QUEST_TheSearchForCain, QUESTSTATE_Completed);
    A1Q4::ForceStartQuest(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pQuest->nStateFlag == 2);
    ClearCain(pRec);
}

TEST_CASE("quests: A1Q4 party credit helpers act only on unfinished players in Act I") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3a1Credit");
    REQUIRE(tPlayer.Ok());
    D2BitBufferStrc * pRec = Record(tPlayer);
    ClearCain(pRec);

    // HandleNpcInteraction: in the Rogue Encampment (Act I) -> Step0x04
    A1Q4::HandleNpcInteraction(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRec, QUEST_TheSearchForCain, QUESTSTATE_Step0x04));
    ClearCain(pRec);
    Set(pRec, QUEST_TheSearchForCain, QUESTSTATE_Completed);
    A1Q4::HandleNpcInteraction(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_TheSearchForCain, QUESTSTATE_Step0x04));
    ClearCain(pRec);
    Set(pRec, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    A1Q4::HandleNpcInteraction(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_TheSearchForCain, QUESTSTATE_Step0x04));

    // AutoCompleteForActIPlayer: JustCompleted + RewardAwaits for an unfinished Act I player
    ClearCain(pRec);
    A1Q4::AutoCompleteForActIPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRec, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted));
    CHECK(Has(pRec, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits));
    // RewardAwaits already set: JustCompleted not written again
    Unset(pRec, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
    A1Q4::AutoCompleteForActIPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted));
    ClearCain(pRec);
    Set(pRec, QUEST_TheSearchForCain, QUESTSTATE_Completed);
    A1Q4::AutoCompleteForActIPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits));
    ClearCain(pRec);
}

TEST_CASE("quests: A1Q4 InitTristramObjects restores Cain at his start spot and opens his portal") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3a1Trist");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    SpawnScope tSpawn(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    D2QuestDataA1Q4Strc * pData = pQuest->pQuestSpecificData.pA1Q4;

    // no start object saved: only the two flags are written
    pData->sSub.bCainTristramPortalClosing = 0;
    pData->sSub.bPendingCairnActivation = 0;
    pData->sSub.bCairnObjectSaved = 0;
    pData->sSub.bCairnMonsterSaved = 0;
    A1Q4::InitTristramObjects(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pData->sSub.bCainTristramPortalClosing == 1);
    CHECK(pData->sSub.bPendingCairnActivation == 1);
    CHECK(tSpawn.Added(UNIT_MONSTER).empty());

    // a saved start object that no longer exists: stop there
    pData->sSub.bCairnObjectSaved = 1;
    pData->sSub.nCainSpawnObjectGUID = -7;
    A1Q4::InitTristramObjects(tPlayer.pGame, tPlayer.pUnit);
    CHECK(tSpawn.Added(UNIT_MONSTER).empty());

    // the start object exists: InitFuncCainStartPosition records it and, pending and no Cain,
    // spawns Cain (0x109); then the portal object 0xbd goes up at Cain's feet
    D2UnitStrc * pMarker = D2Game::UNIT::SUnit::SpawnUnitByType(tPlayer.pGame, D2Common::Units::UnitGetRoom(tPlayer.pUnit), UNIT_OBJECT, 29,
                                                                D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit) + 3,
                                                                D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit) + 3, 0, 0);
    REQUIRE(pMarker);
    pData->sSub.nCainSpawnObjectGUID = (int)pMarker->nUnitGUID;
    pData->nCainTownPortalGUID = 0;
    A1Q4::InitTristramObjects(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pData->sSub.nCainStartX == D2Common::Units::GetXPosFromDynamicPathUnit(pMarker));
    D2UnitStrc * pCain = AddedOfClass(tPlayer.pGame, tSpawn, UNIT_MONSTER, 0x109);
    REQUIRE(pCain);
    CHECK(pData->sSub.bCairnMonsterSaved == 1);
    CHECK(pData->sSub.bPendingCairnActivation == 0);
    CHECK((uint32_t)pData->sSub.nCainMonsterGUID == pCain->nUnitGUID);
    D2UnitStrc * pPortal = AddedOfClass(tPlayer.pGame, tSpawn, UNIT_OBJECT, 0xbd);
    REQUIRE(pPortal);
    CHECK((uint32_t)pData->nCainTownPortalGUID == pPortal->nUnitGUID);
}

TEST_CASE("quests: A1Q4 the classic cow portal recipe needs Terror's End") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3a1Cow");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2BitBufferStrc * pRec = Record(tPlayer);
    ClearCain(pRec);
    Unset(pRec, QUEST_TerrorsEnd, QUESTSTATE_Completed);
    Unset(tPlayer.pGame->pQuestControl->pQuestFlags, QUEST_TheSearchForCain, QUESTSTATE_Step0x11);
    const int bExpansion = tPlayer.pGame->bExpansion;
    tPlayer.pGame->bExpansion = 0;
    // classic game, Diablo not killed: refused (returns 0, no Step0x11 on the game record)
    const BOOL bResult = A1Q4::CubeSpecialOutputCowPortal(tPlayer.pGame, tPlayer.pUnit);
    tPlayer.pGame->bExpansion = bExpansion;
    CHECK(bResult == 0);
    CHECK_FALSE(GameFlag(tPlayer.pGame, QUEST_TheSearchForCain, QUESTSTATE_Step0x11));
}

TEST_CASE("quests: A1Q4 the fifth stone finds StoneLambda in the rooms when no touched stone was it") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3a1Lambda");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    d2game_quests_a1::LevelRoom tField = d2game_quests_a1::RoomOf(tPlayer.pGame, LEVEL_StonyField);
    REQUIRE(tField.pRoom != nullptr);
    d2game_quests_a1::ScopedMove tMove(tPlayer, tField);
    REQUIRE(d2game_quests_a1::LevelOf(tPlayer.pUnit) == LEVEL_StonyField);
    SpawnScope tSpawn(tPlayer.pGame);
    ScopedUnit tLambda(tPlayer, 21, 2, 3);  // objects.txt 21 StoneLambda (0x15)
    ScopedUnit tAlpha(tPlayer, 17, 5, 3);   // objects.txt 17 StoneAlpha
    REQUIRE((tLambda.Get() && tAlpha.Get()));
    REQUIRE(UnitGetMode(tAlpha.Get()) == eD2ObjectAnimMode_ns::Neutral);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    D2QuestDataA1Q4Strc * pBlock = pQuest->pQuestSpecificData.pA1Q4;
    // the stone order overlays the block start: int16 aStones[5] at +0, u16 index at +0xc, GUIDs at +0x10
    int16_t * aStones = (int16_t *)pBlock;
    uint16_t * pIndex = (uint16_t *)((uint8_t *)pBlock + 0xc);
    int32_t * aGuids = (int32_t *)((uint8_t *)pBlock + 0x10);
    for (int i = 0; i < 5; i++) {
        aStones[i] = 17;  // no 0x15 in the order: the GUID pass finds no Lambda
        aGuids[i] = -1;
    }
    *pIndex = 4;
    pBlock->sSub.bStoneOrderRolled = 1;
    pBlock->sSub.bRescueArmed = 0;
    pBlock->sSub.bStoneSequenceComplete = 0;
    pBlock->sSub.nRewardRetryCount = 3;
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 5;
    pQuest->nStateFlagPrev = 4;  // already 4: no rebroadcast, no Step0x04
    D2BitBufferStrc * pRec = Record(tPlayer);
    ClearCain(pRec);
    REQUIRE(GiveItem(tPlayer, d2game_quests_a1::kDecipheredScroll));

    D2ObjectOperateFnArg tOp = OperateArg(tPlayer.pGame, tAlpha.Get(), tPlayer.pUnit);
    CHECK(A1Q4::OperateFuncActivateCairnStone(&tOp) == 0);
    CHECK(*pIndex == 5);
    CHECK((uint32_t)aGuids[4] == tAlpha.Guid());
    CHECK(pBlock->sSub.bStoneSequenceComplete == 1);
    CHECK(pBlock->sSub.nRewardRetryCount == 2);
    CHECK(UnitGetMode(tAlpha.Get()) == eD2ObjectAnimMode_ns::Operating);
    CHECK_FALSE(HasItem(tPlayer, d2game_quests_a1::kDecipheredScroll));
    // Lambda found by the room walk: the Cairnstones missile goes up beside it
    CHECK(tSpawn.AddedOfClass(UNIT_MISSILE, MISSILE_Cairnstones) == 1);
    CHECK_FALSE(Has(pRec, QUEST_TheSearchForCain, QUESTSTATE_Step0x04));

    // a stone already operated: the index moves on but nothing animates (mode != Neutral)
    pBlock->sSub.bStoneSequenceComplete = 0;
    *pIndex = 0;
    REQUIRE(GiveItem(tPlayer, d2game_quests_a1::kDecipheredScroll));
    A1Q4::OperateFuncActivateCairnStone(&tOp);
    CHECK(*pIndex == 1);
    CHECK((uint32_t)aGuids[0] == tAlpha.Guid());
    CHECK(pBlock->sSub.bStoneSequenceComplete == 0);
    CHECK(HasItem(tPlayer, d2game_quests_a1::kDecipheredScroll));
    Q::RemoveQuestItemFromPlayer(tPlayer.pGame, tPlayer.pUnit, d2game_quests_a1::kDecipheredScroll);
}

TEST_CASE("quests: A1Q4 Akara's reward is a rare level 30 ring in Nightmare and level 60 in Hell") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3a1Ring");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    D2QuestDataA1Q4Strc * pData = pQuest->pQuestSpecificData.pA1Q4;
    const uint8_t nDifficulty = tPlayer.pGame->nDifficulty;
    // the difficulty switch in ScrollMessageCallback (message 0x76): Nightmare rare/30, Hell rare/60
    const int aLevel[2] = {30, 60};
    for (int d = 1; d <= 2; d++) {
        CAPTURE(d);
        tPlayer.pGame->nDifficulty = (uint8_t)d;
        D2BitBufferStrc * pRec = Record(tPlayer);  // the record of that difficulty
        ClearCain(pRec);
        Set(pRec, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
        Set(pRec, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
        Set(tPlayer.pGame->pQuestControl->pQuestFlags, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
        pData->sSub.bRewardReady = 1;
        pQuest->nStateFlag = 5;
        pQuest->nStateFlagPrev = 4;
        D2QuestArgStrc tArg = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, 0x94, 0x76);
        D2Game::Quests::QUESTS::A1Q4::ScrollMessageCallback(pQuest, &tArg);
        D2UnitStrc * pRing = D2Game::ITEMS::Items::Drop::HasQuestItem(tPlayer.pGame, tPlayer.pUnit, Code4('r', 'i', 'n', ' '));
        const bool bCompleted = Has(pRec, QUEST_TheSearchForCain, QUESTSTATE_Completed);
        const bool bAwaits = Has(pRec, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
        ClearCain(pRec);
        tPlayer.pGame->nDifficulty = nDifficulty;
        CHECK(bCompleted);
        CHECK_FALSE(bAwaits);
        // JustCompleted on the record: journal 0xd and state 6
        CHECK(pQuest->nStateFlagPrev == 0xd);
        CHECK(pQuest->nStateFlag == 6);
        REQUIRE(pRing);
        CHECK(D2Common::ITEMS::Items::GetItemQuality(pRing) == QUALITY_RARE);
        CHECK(D2Common::ITEMS::Items::GetItemDataItemLevel(pRing) == aLevel[d - 1]);
        Q::RemoveQuestItemFromPlayer(tPlayer.pGame, tPlayer.pUnit, Code4('r', 'i', 'n', ' '));
    }
}
