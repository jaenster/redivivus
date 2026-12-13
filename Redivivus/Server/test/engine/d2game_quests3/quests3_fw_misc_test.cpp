// Redivivus' own code, not recovered from any Blizzard binary.
//
// Edge branches of the quest framework in QUESTS.cpp: ItemRewardItemInInventory identifying an
// unidentified reward, GetQuestLogDisplayState for a closed quest before its first state, the timer
// and quest-log helpers in a game without a quest control, and an empty gossip row. Expected values
// are the branches of the 1.14d functions (QUESTS.cpp.map addresses).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"

#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Text/Text.h"

using namespace quests3;

namespace {

bool HasOpcode(const std::vector<uint8_t> & aStream, uint8_t nOpcode) {
    for (const std::vector<uint8_t> & a : D2GamePlayersTest::SplitPackets(aStream)) {
        if (!a.empty() && a[0] == nOpcode) {
            return true;
        }
    }
    return false;
}

uint8_t __fastcall NeverDue(::SGAMEDATA *, D2QuestDataStrc *) {
    return 1;
}

// The game without its quest control for the scope.
struct NoQuestControl {
    ::SGAMEDATA * p;
    D2QuestControlStrc * pWas;
    explicit NoQuestControl(::SGAMEDATA * pGame) : p(pGame), pWas(pGame->pQuestControl) { p->pQuestControl = nullptr; }
    ~NoQuestControl() { p->pQuestControl = pWas; }
};

}  // namespace

TEST_CASE("quests: QUESTS ItemRewardItemInInventory identifies an unidentified reward") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3fwRing");
    REQUIRE(tPlayer.Ok());
    const uint32_t kRing = Code4('r', 'i', 'n', ' ');
    D2UnitStrc * pRing = Q::ItemRewardItemInInventory(tPlayer.pGame, tPlayer.pUnit, (int32_t)kRing, 0, QUALITY_MAGIC, 0);
    REQUIRE(pRing);
    // placed in the inventory (00546f40 path), then CheckItemFlag(IDENTIFIED) fails -> IdentifyItem
    CHECK(D2Common::ITEMS::Items::CheckItemFlag(pRing, ITEMFLAG_IDENTIFIED, 0, "") != 0);
    CHECK(HasItem(tPlayer, kRing));
    Q::RemoveQuestItemFromPlayer(tPlayer.pGame, tPlayer.pUnit, kRing);
    CHECK_FALSE(HasItem(tPlayer, kRing));
}

TEST_CASE("quests: QUESTS GetQuestLogDisplayState shows 0xc for a closed quest before its first state") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3fwLog");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    REQUIRE(pQuest);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    const bool bWas = Has(pRecord, QUEST_DenOfEvil, QUESTSTATE_CannotCompleteQuestInGame);
    pQuest->nInitNo = 3;
    pQuest->nStateFlag = 1;  // below nInitNo
    pQuest->nStateFlagPrev = 2;
    uint8_t nOut = 0;
    Unset(pRecord, QUEST_DenOfEvil, QUESTSTATE_CannotCompleteQuestInGame);
    Q::GetQuestLogDisplayState(pQuest, &nOut, pRecord);
    CHECK(nOut == 2);  // open: the journal state
    Set(pRecord, QUEST_DenOfEvil, QUESTSTATE_CannotCompleteQuestInGame);
    Q::GetQuestLogDisplayState(pQuest, &nOut, pRecord);
    CHECK(nOut == 0xc);  // closed for the game
    if (!bWas) {
        Unset(pRecord, QUEST_DenOfEvil, QUESTSTATE_CannotCompleteQuestInGame);
    }
    // Search for Cain at journal state 6 before its first state and not just completed: 0xc
    D2QuestDataStrc * pCain = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    REQUIRE(pCain);
    const bool bCainClosed = Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame);
    const bool bCainJust = Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame);
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
    pCain->nInitNo = 3;
    pCain->nStateFlag = 1;
    pCain->nStateFlagPrev = 6;
    Q::GetQuestLogDisplayState(pCain, &nOut, pRecord);
    CHECK(nOut == 0xc);
    pCain->nStateFlagPrev = 5;
    Q::GetQuestLogDisplayState(pCain, &nOut, pRecord);
    CHECK(nOut == 5);
    if (bCainClosed) {
        Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame);
    }
    if (bCainJust) {
        Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
    }
}

TEST_CASE("quests: QUESTS timers and the quest log do nothing without a quest control") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3fwNoCtl");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_DenOfEvil);
    REQUIRE(pQuest);
    D2QuestTimerStrc * pHead = pGame->pQuestControl->pTimer;
    tPlayer.Drain();
    {
        NoQuestControl tNo(pGame);
        Q::AddQuestTimer(pQuest, NeverDue, 5);
        Q::RemoveQuestTimer(pQuest, NeverDue);
        // RefreshQuestDataForUnit sends 0x28 first, then returns before the 0x52 log
        Q::RefreshQuestDataForUnit(pGame, tPlayer.pUnit);
    }
    CHECK(pGame->pQuestControl->pTimer == pHead);
    const std::vector<uint8_t> aStream = tPlayer.Drain();
    CHECK(HasOpcode(aStream, 0x28));
    CHECK_FALSE(HasOpcode(aStream, 0x52));
    // with the control in place the log goes out
    Q::RefreshQuestDataForUnit(pGame, tPlayer.pUnit);
    CHECK(HasOpcode(tPlayer.Drain(), 0x52));
}

TEST_CASE("quests: QUESTS AddGossipMessageOnMonster adds nothing from an empty gossip row") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3fwGos");
    REQUIRE(tPlayer.Ok());
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    REQUIRE((pQuest && pQuest->pNpcMessages));
    int nEmpty = -1;
    for (int i = 0; i < 16 && nEmpty < 0; i++) {
        if (pQuest->pNpcMessages[i].nMessagesCount <= 0) {
            nEmpty = i;
        }
    }
    REQUIRE(nEmpty >= 0);
    D2SCmdPresetTalkMessageListStrc * pList = D2Common::Text::AllocTxtMessageForPacket0x27(tPlayer.pGame->pMemoryPool);
    Q::AddGossipMessageOnMonster(pQuest, pList, 0x94, nEmpty);
    CHECK(pList->pMessage == nullptr);
    D2Common::Text::FreeTxtMessageForPacket0x27(pList);
}

TEST_CASE("quests: QUESTS Warriv force-starts the Search for Cain when Sisters to the Slaughter is not in the game") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3fwWarr");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    SpawnScope tSpawn(pGame);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2UnitStrc * pWarriv = MonsterBeside(tPlayer, MonsterUnitWarrivAct1, 3, 3);
    REQUIRE(pWarriv);
    Set(pRecord, QUEST_AbleGoToAct2, QUESTSTATE_Completed);  // the act-2 part is done already
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed);
    D2QuestDataStrc * pCain = Quest(pGame, QUESTINT_TheSearchForCain);
    D2QuestDataStrc * pAndy = Quest(pGame, QUESTINT_SistersToTheSlaughter);
    REQUIRE((pCain && pAndy));
    D2QuestDataA1Q4Strc * pCainData = pCain->pQuestSpecificData.pA1Q4;
    pCainData->sSub.bCairnStonesObjectSaved = 0;
    pCainData->sSub.bTreeObjectSaved = 0;
    pCainData->sSub.bQuestObjectsActivated = 0;
    pCain->nStateFlag = 2;
    const bool bFlagWas = GameFlag(pGame, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
    REQUIRE_FALSE(bFlagWas);
    {
        // the Sisters lookup in ProcessActTransition walks off the list -> A1Q4::ForceStartQuest
        const eD2QuestsInternal nWas = pAndy->nQuestNoInternal;
        pAndy->nQuestNoInternal = (eD2QuestsInternal)77;
        Q::ProcessActTransition(pGame, tPlayer.pUnit, pWarriv, 1, 0);
        pAndy->nQuestNoInternal = nWas;
    }
    // ForceStartQuest: state 7, journal 5, the game record marks Cain just completed
    CHECK(pCain->nStateFlag == 7);
    CHECK(pCain->nStateFlagPrev == 5);
    CHECK(GameFlag(pGame, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted));
}

TEST_CASE("quests: QUESTS the Jerhyn position inits do nothing without a quest control") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3fwJerh");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    ScopedUnit tObject(tPlayer, 0xbd, 3, 3);
    REQUIRE(tObject.Get());
    D2QuestDataStrc * pArcane = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    REQUIRE(pArcane);
    std::vector<uint8_t> aBefore((const uint8_t *)pArcane->pQuestSpecificData.pA2Q4, (const uint8_t *)pArcane->pQuestSpecificData.pA2Q4 + sizeof(D2QuestDataA2Q4Strc));
    D2ObjectInitFnArg tArg = InitArg(pGame, tObject.Get());
    {
        NoQuestControl tNo(pGame);
        Q::InitFuncJerhynPosition(&tArg);
        Q::InitFuncJerhynPosition2(&tArg);
    }
    // 0021528c / 002152c3 return before PlaceJerhyn: the Arcane Sanctuary block is untouched
    CHECK(memcmp(aBefore.data(), pArcane->pQuestSpecificData.pA2Q4, aBefore.size()) == 0);
}
