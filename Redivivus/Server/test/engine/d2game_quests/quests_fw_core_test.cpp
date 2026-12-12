// Redivivus' own code, not recovered from any Blizzard binary.
//
// The quest framework of QUESTS.cpp: the player GUID lists, the quest timers, building and freeing
// the quest control, the event dispatchers (checked with spy handlers in the quests' slots), unit
// attachment and the debug print path. Expected values are the branches of the 1.14d functions
// (addresses from QUESTS.cpp.map) and docs/quests.md.
#include "Redivivus/Server/test/engine/d2game_quests/quests_fw_fixture.h"

#include "Source/D2Common/DataTbls/LvlTbls.h"
#include "Source/D2Common/Seed.h"
#include "Source/D2Game/Game/Clients.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_fw;

namespace {

int gnTimerAgain = 0;
int gnTimerDone = 0;

uint8_t __fastcall TimerAgain(::SGAMEDATA *, D2QuestDataStrc *) {
    gnTimerAgain++;
    return 0;
}

uint8_t __fastcall TimerDone(::SGAMEDATA *, D2QuestDataStrc *) {
    gnTimerDone++;
    return 1;
}

int gnUnitCallbacks = 0;
void * gpUnitCallbackArg = nullptr;

BOOL __fastcall CountUnit(::SGAMEDATA *, D2UnitStrc * pUnit, void * pArg) {
    if (pUnit && pUnit->eUnitType == UNIT_PLAYER) {
        gnUnitCallbacks++;
    }
    gpUnitCallbackArg = pArg;
    return 0;
}

int TimerCount(::SGAMEDATA * pGame) {
    int n = 0;
    for (D2QuestTimerStrc * p = pGame->pQuestControl->pTimer; p; p = p->pNext) {
        n++;
    }
    return n;
}

}  // namespace

TEST_CASE("quests: framework player GUID lists add once, cap at 32 and remove by moving the last in") {
    D2QuestGUIDStrc tList;
    memset(&tList, 0, sizeof(tList));
    // AddPlayerToList @00545200: no duplicates; full at 0x20.
    Q::AddPlayerToList(&tList, 11);
    Q::AddPlayerToList(&tList, 22);
    Q::AddPlayerToList(&tList, 11);
    CHECK(tList.nPlayerCount == 2);
    CHECK(Q::Unknown3((intptr_t)&tList) == 2);  // @005452f0 reads the word count
    for (int i = 0; i < 40; i++) {
        Q::AddPlayerToList(&tList, 100 + i);
    }
    CHECK(tList.nPlayerCount == 32);
    CHECK(Q::SearchForValueInIntArray32(&tList, 129) == 1);
    CHECK(Q::SearchForValueInIntArray32(&tList, 130) == 0);  // the 33rd add was refused
    // RemovePlayerFromList @00545240: the last entry fills the hole.
    CHECK(Q::RemovePlayerFromList(&tList, 11) == 1);
    CHECK(tList.aPlayerGUID[0] == 129);
    CHECK(tList.nPlayerCount == 31);
    CHECK(Q::RemovePlayerFromList(&tList, 11) == 0);
    // Removing the last entry itself leaves the others in place.
    CHECK(Q::RemovePlayerFromList(&tList, tList.aPlayerGUID[30]) == 1);
    CHECK(tList.nPlayerCount == 30);
    Q::SetPlayerCountToZero(&tList);
    CHECK(tList.nPlayerCount == 0);
    CHECK(Q::SearchForValueInIntArray32(&tList, 129) == 0);

    // HasPlayerParticipated and RemovePlayerFromQuest read the quest's own list; a null player is
    // GUID -1 (@00545310).
    static D2QuestDataStrc tQuest;
    memset(&tQuest, 0, sizeof(tQuest));
    Q::AddPlayerToList(&tQuest.sQuestGUID, -1);
    Q::AddPlayerToList(&tQuest.sQuestGUID, 5);
    CHECK(Q::HasPlayerParticipated(&tQuest, 5) == 1);
    CHECK(Q::HasPlayerParticipated(&tQuest, 6) == 0);
    D2QuestArgStrc tArg;
    memset(&tArg, 0, sizeof(tArg));
    Q::RemovePlayerFromQuest(&tQuest, &tArg);
    CHECK(tQuest.sQuestGUID.nPlayerCount == 1);
    CHECK(Q::HasPlayerParticipated(&tQuest, -1) == 0);
    Q::SetPlayerCountToZero(&tQuest.sQuestGUID);
    Q::RemovePlayerFromQuest(&tQuest, &tArg);  // an empty list is left alone
    CHECK(tQuest.sQuestGUID.nPlayerCount == 0);
}

TEST_CASE("quests: framework Unknown1 finds the node whose first dword matches, stopping at an empty node") {
    // Unknown1 @00543690: walks the {data, next} list whose head is at +0x74 and returns the data
    // pointer whose first int equals the key; a node with null data ends the walk.
    int aData1[1] = {7};
    int aData2[1] = {9};
    int * aNode3[2] = {nullptr, nullptr};
    int * aNode2[2] = {aData2, (int *)aNode3};
    int * aNode1[2] = {aData1, (int *)aNode2};
    uint8_t aOwner[0x80];
    memset(aOwner, 0, sizeof(aOwner));
    int ** pHead = aNode1;
    memcpy(aOwner + 0x74, &pHead, sizeof(pHead));
    CHECK(Q::Unknown1((intptr_t)aOwner, 7) == aData1);
    CHECK(Q::Unknown1((intptr_t)aOwner, 9) == aData2);
    CHECK(Q::Unknown1((intptr_t)aOwner, 8) == nullptr);
}

TEST_CASE("quests: framework timers fire after timeout+1 ticks, re-arm unless done, and unlink by callback and quest") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "qfwTimers");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestControlStrc * pControl = pGame->pQuestControl;
    const int nTickWas = pControl->nTickcount;
    pControl->pTimer = nullptr;
    D2QuestDataStrc * pDen = Quest(pGame, QUESTINT_DenOfEvil);
    D2QuestDataStrc * pBurial = Quest(pGame, QUESTINT_SistersBurialGrounds);
    gnTimerAgain = 0;
    gnTimerDone = 0;

    // AddQuestTimer @00543f10 prepends {fn, quest, tick + timeout, timeout}.
    pControl->nTickcount = 100;
    Q::AddQuestTimer(pDen, TimerAgain, 2);
    REQUIRE(pControl->pTimer != nullptr);
    CHECK(pControl->pTimer->pfUpdate == TimerAgain);
    CHECK(pControl->pTimer->pQuest == pDen);
    CHECK(pControl->pTimer->dwTicks == 102);
    CHECK(pControl->pTimer->dwTimeout == 2);
    // ProcessQuestTimers @00543e10: due < tick (strict), so it fires on tick 103, then re-arms at
    // tick + timeout.
    Q::ProcessQuestTimers(pGame);
    Q::ProcessQuestTimers(pGame);
    CHECK(gnTimerAgain == 0);
    Q::ProcessQuestTimers(pGame);
    CHECK(gnTimerAgain == 1);
    CHECK(pControl->nTickcount == 103);
    CHECK(pControl->pTimer->dwTicks == 105);
    CHECK(pControl->bExecuting == 0);

    // A callback returning 1 frees its timer: at the head, and behind another one.
    Q::AddQuestTimer(pDen, TimerDone, 0);
    Q::ProcessQuestTimers(pGame);
    CHECK(gnTimerDone == 1);
    CHECK(TimerCount(pGame) == 1);
    Q::AddQuestTimer(pDen, TimerDone, 0);
    Q::AddQuestTimer(pBurial, TimerAgain, 0);
    Q::ProcessQuestTimers(pGame);
    CHECK(gnTimerDone == 2);
    REQUIRE(TimerCount(pGame) == 2);
    CHECK(pControl->pTimer->pQuest == pBurial);
    CHECK(pControl->pTimer->pNext->pQuest == pDen);

    // The tick counter reaching -1 mirrors every due tick (due = -1 - due) before the pass.
    pControl->pTimer->dwTicks = 5;
    pControl->pTimer->pNext->dwTicks = 0x7ffffff0;
    pControl->nTickcount = -2;
    const int nAgainWas = gnTimerAgain;
    Q::ProcessQuestTimers(pGame);
    CHECK(pControl->nTickcount == -1);
    // Both mirrored dues (-6, -0x7ffffff1) are below 0xffffffff unsigned, so both fire and re-arm
    // at -1 + timeout (0 for the Burial timer, 2 for the Den one).
    CHECK(gnTimerAgain == nAgainWas + 2);
    CHECK(pControl->pTimer->dwTicks == -1);
    CHECK(pControl->pTimer->pNext->dwTicks == 1);

    // RemoveQuestTimer @00545fa0 needs both the callback and the quest to match.
    Q::RemoveQuestTimer(pDen, TimerDone);
    CHECK(TimerCount(pGame) == 2);
    Q::RemoveQuestTimer(pDen, TimerAgain);
    REQUIRE(TimerCount(pGame) == 1);
    CHECK(pControl->pTimer->pQuest == pBurial);
    {
        // Nothing to remove: with DEBUGPRINT the game is told "Error in timer usage".
        ScopedDebugPrint tDebug(1);
        tPlayer.Drain();
        Q::RemoveQuestTimer(pDen, TimerAgain);
        CHECK(HasChat(tPlayer.Drain(), "Error in timer usage"));
    }
    Q::RemoveQuestTimer(pBurial, TimerAgain);
    CHECK(pControl->pTimer == nullptr);
    pControl->nTickcount = nTickWas;
}

TEST_CASE("quests: framework AllocQuestControl builds the 37 table quests and 4 intro quests, newest first") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    D2QuestControlStrc * pWas = pGame->pQuestControl;
    const D2SeedStrc tGameSeedWas = pGame->pGameSeed;

    Q::AllocQuestControl(pGame);
    D2QuestControlStrc * pNew = pGame->pQuestControl;
    REQUIRE(pNew != nullptr);
    REQUIRE(pNew != pWas);
    CHECK(pNew->bPickedSet == 0);
    CHECK(pNew->pTimer == nullptr);
    CHECK(pNew->nTickcount == 0);
    CHECK(pNew->bExecuting == 0);
    CHECK(pNew->pQuestFlags != nullptr);
    // The quest seed is the next roll of the game seed, high word 666 (InitSeedParam666,
    // @00545d80); the game seed advanced by that one roll.
    D2SeedStrc tRoll = tGameSeedWas;
    const uint32_t nLow = D2_SeedRoll(&tRoll);
    CHECK(pNew->sSeed.nSeedLow == nLow);
    CHECK(pNew->sSeed.nSeedHigh == 666);
    CHECK((uint64_t)pGame->pGameSeed == (uint64_t)tRoll);
    CHECK(Q::GetQuestControlSeed(pGame) == &pNew->sSeed);

    // The list runs newest first: the four intro quests (Quest40..37, acts 4, 2, 1, 0; active,
    // no introduction), then the 37 rows of aQuestInitDataExtended backwards.
    static const uint8_t aSimpleActs[4] = {4, 2, 1, 0};
    D2QuestDataStrc * p = pNew->pQuestData;
    for (int i = 0; i < 4; i++) {
        REQUIRE(p != nullptr);
        CHECK(p->nQuestNoInternal == (eD2QuestsInternal)(QUESTINT_SimpleQuest1 + 3 - i));
        CHECK(p->nAct == aSimpleActs[i]);
        CHECK(p->bIsActive == 1);
        CHECK(p->bIsNotIntroduction == 0);
        CHECK(p->pGame == pGame);
        p = p->pPrev;
    }
    for (int i = 36; i >= 0; i--) {
        REQUIRE(p != nullptr);
        CHECK(p->nQuestNoInternal == (int)Q::aQuestInitDataExtended[i].nQuestNoInternal);
        CHECK(p->nAct == Q::aQuestInitDataExtended[i].nAct);
        CHECK(p->pGame == pGame);
        CHECK(p->sQuestGUID.nPlayerCount == 0);
        p = p->pPrev;
    }
    CHECK(p == nullptr);
    Q::FreeQuestControl(pGame);

    // No quest control at all: the lookups return null and the dispatch and timer entry points
    // return without touching anything.
    pGame->pQuestControl = nullptr;
    CHECK(Q::GetQuestDataByQuestNoInternal(pGame, QUESTINT_DenOfEvil) == nullptr);
    CHECK(Q::GetQuestSpecificDataPtr(pGame) == 0);
    Q::ProcessQuestTimers(pGame);
    Q::FreeQuestControl(pGame);
    Q::OnPlayerEnteredArea(pGame, 1, 2, nullptr);
    pGame->pQuestControl = pWas;
    pGame->pGameSeed = tGameSeedWas;
    CHECK(Q::GetQuestSpecificDataPtr(pGame) == 1);  // @00544470 returns bPickedSet
}

TEST_CASE("quests: framework OnMonsterKilled sends event 8 to the dead unit's quests, forced for the bosses") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "qfwKilled");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    d2game_units::UnitScope tUnits;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pDen = Quest(pGame, QUESTINT_DenOfEvil);
    SpyCalls().clear();

    D2UnitStrc * pMonster = MonsterNear(tPlayer, 0);  // MonStats row 0, skeleton
    REQUIRE(pMonster != nullptr);
    pDen->sStateFunctions.fpQuestStateHandler[8] = SpyHandler;
    pDen->bIsActive = 1;
    // No quest on the unit: nothing to tell.
    Q::OnMonsterKilled(pGame, pMonster, tPlayer.pUnit);
    CHECK(SpyCalls().empty());
    // AttachToUnitByQuestId @005436b0 attaches once.
    CHECK(Q::AttachToUnitByQuestId(pGame, pMonster, QUESTINT_DenOfEvil) == 1);
    CHECK(Q::AttachToUnitByQuestId(pGame, pMonster, QUESTINT_DenOfEvil) == 0);
    CHECK(EventListLength(pMonster) == 1);
    // A quest the game does not hold attaches nothing.
    CHECK(Q::AttachToUnitByQuestId(pGame, pMonster, (eD2QuestsInternal)60) == 0);

    Q::OnMonsterKilled(pGame, pMonster, tPlayer.pUnit);
    REQUIRE(SpyCalls().size() == 1);
    CHECK(SpyCalls()[0].pQuest == pDen);
    CHECK(SpyCalls()[0].nEvent == 8);
    CHECK(SpyCalls()[0].pTarget == pMonster);
    CHECK(SpyCalls()[0].pPlayer == tPlayer.pUnit);
    // An inactive quest hears an ordinary kill only when forced.
    pDen->bIsActive = 0;
    Q::OnMonsterKilled(pGame, pMonster, tPlayer.pUnit);
    CHECK(SpyCalls().size() == 1);
    pDen->bIsActive = 1;

    // A monster killer resolves to its owner when the owner type is 0 (a player).
    D2UnitStrc * pMinion = MonsterNear(tPlayer, 0, -3, -3);
    REQUIRE(pMinion != nullptr);
    D2AiGeneralStrc * pAi = pMinion->pUnitData.pUnitDataMonster->pAiGeneralOrClientFlags.pAiGeneral;
    REQUIRE(pAi != nullptr);
    if (pAi->pGame) {
        const int nOwnerWas = pAi->nOwnerGUIDEx;
        const eD2UnitType eTypeWas = pAi->eOwnerTypeEx;
        pAi->nOwnerGUIDEx = (int)UnitGetId(tPlayer.pUnit);
        pAi->eOwnerTypeEx = UNIT_PLAYER;
        SpyCalls().clear();
        Q::OnMonsterKilled(pGame, pMonster, pMinion);
        REQUIRE(SpyCalls().size() == 1);
        CHECK(SpyCalls()[0].pPlayer == tPlayer.pUnit);
        // Owner type 1 (a monster) gives no player.
        pAi->eOwnerTypeEx = UNIT_MONSTER;
        SpyCalls().clear();
        Q::OnMonsterKilled(pGame, pMonster, pMinion);
        REQUIRE(SpyCalls().size() == 1);
        CHECK(SpyCalls()[0].pPlayer == nullptr);
        pAi->nOwnerGUIDEx = nOwnerWas;
        pAi->eOwnerTypeEx = eTypeWas;
    }
    // No killer: in a single-player game the first client's unit, otherwise none.
    SpyCalls().clear();
    Q::OnMonsterKilled(pGame, pMonster, nullptr);
    REQUIRE(SpyCalls().size() == 1);
    D2UnitStrc * pExpected = nullptr;
    if (pGame->nGameType == SGAMETYPE_SINGLEPLAYER) {
        D2ClientStrc * pFirst = D2Game::GAME::Clients::GetFirstClientOfGame(pGame);
        pExpected = pFirst ? D2Game::GAME::Clients::ClientGetControlUnit(pFirst, 0) : nullptr;
    }
    CHECK(SpyCalls()[0].pPlayer == pExpected);

    // Forced (docs/quests.md, "Attachment"): MonStats row 0x187 hellbovine reaches an inactive quest.
    pDen->bIsActive = 0;
    D2UnitStrc * pCow = MonsterNear(tPlayer, 0x187, 4, -4);
    REQUIRE(pCow != nullptr);
    Q::AttachToUnitByQuestId(pGame, pCow, QUESTINT_DenOfEvil);
    SpyCalls().clear();
    Q::OnMonsterKilled(pGame, pCow, tPlayer.pUnit);
    CHECK(SpyCalls().size() == 1);
    // ... and so does the superunique of hcIdx 0x2b (an Ancient), spawned by SpawnSuperUniqueAtPoint.
    POINT tAt;
    tAt.x = D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit) - 4;
    tAt.y = D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit) + 4;
    const int nAncient = D2Common::ITEMS::Items::sgptDataTable->aTxtSuperUniquesHardcoded[0x2b];
    D2UnitStrc * pBoss = Q::SpawnSuperUniqueAtPoint(pGame, tPlayer.pUnit, &tAt, 2, nAncient);
    if (pBoss) {
        CHECK(pBoss->eUnitType == UNIT_MONSTER);
        Q::AttachToUnitByQuestId(pGame, pBoss, QUESTINT_DenOfEvil);
        SpyCalls().clear();
        Q::OnMonsterKilled(pGame, pBoss, tPlayer.pUnit);
        CHECK(SpyCalls().size() == 1);
    }
    // A point no room covers spawns nothing.
    tAt.x = -1000;
    tAt.y = -1000;
    CHECK(Q::SpawnSuperUniqueAtPoint(pGame, tPlayer.pUnit, &tAt, 2, nAncient) == nullptr);
    SpyCalls().clear();
}

TEST_CASE("quests: framework the to-unit dispatchers honour bIsActive and the npc broadcasts filter by act") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qfwToUnit");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    d2game_units::UnitScope tUnits;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pDen = Quest(pGame, QUESTINT_DenOfEvil);
    D2QuestDataStrc * pRadament = Quest(pGame, QUESTINT_RadamentsLair);
    D2UnitStrc * pMonster = MonsterNear(tPlayer, 0);
    REQUIRE(pMonster != nullptr);
    REQUIRE(Q::AttachToUnitByQuestId(pGame, pMonster, QUESTINT_DenOfEvil) == 1);
    for (int nEvent : {0, 4, 5, 6}) {
        pDen->sStateFunctions.fpQuestStateHandler[nEvent] = SpyHandler;
    }
    // OnUnitInteraction (0), OnItemPickedUp (4), OnItemDropped (5), OnItemEvent (6): sDispatchToUnit
    // without force reaches only an active quest.
    for (int bActive = 0; bActive < 2; bActive++) {
        pDen->bIsActive = (uint8_t)bActive;
        SpyCalls().clear();
        Q::OnUnitInteraction(pGame, tPlayer.pUnit, pMonster);
        Q::OnItemPickedUp(pGame, tPlayer.pUnit, pMonster);
        Q::OnItemDropped(pGame, tPlayer.pUnit, pMonster);
        Q::OnItemEvent(pGame, pMonster);
        if (!bActive) {
            CHECK(SpyCalls().empty());
            continue;
        }
        REQUIRE(SpyCalls().size() == 4);
        const int aEvents[4] = {0, 4, 5, 6};
        for (int i = 0; i < 4; i++) {
            CHECK(SpyCalls()[i].nEvent == aEvents[i]);
            CHECK(SpyCalls()[i].pTarget == pMonster);
            CHECK(SpyCalls()[i].pPlayer == (i == 3 ? nullptr : tPlayer.pUnit));
        }
    }

    // OnNpcDeactivate: event 2 broadcast to every quest with the handler, filtered to the act the
    // player stands in (Act I), active or not.
    UnhookAll(pGame, 2);
    pDen->sStateFunctions.fpQuestStateHandler[2] = SpyHandler;
    pRadament->sStateFunctions.fpQuestStateHandler[2] = SpyHandler;
    pDen->bIsActive = 0;
    SpyCalls().clear();
    Q::OnNpcDeactivate(pGame, tPlayer.pUnit, pMonster);
    CHECK(SpyCount(pDen, 2) == 1);
    CHECK(SpyCount(pRadament, 2) == 0);
    REQUIRE(!SpyCalls().empty());
    CHECK(SpyCalls()[0].pTarget == pMonster);
    CHECK(SpyCalls()[0].pPlayer == tPlayer.pUnit);
    // OnPlayerEnteredArea broadcasts event 3 to every act (no player filter).
    UnhookAll(pGame, 3);
    pDen->sStateFunctions.fpQuestStateHandler[3] = SpyHandler;
    pRadament->sStateFunctions.fpQuestStateHandler[3] = SpyHandler;
    SpyCalls().clear();
    Q::OnPlayerEnteredArea(pGame, 0x28, 0x29, tPlayer.pUnit);
    CHECK(SpyCount(pDen, 3) == 1);
    CHECK(SpyCount(pRadament, 3) == 1);
    CHECK(SpyCalls()[0].nLevelOld == 0x28);
    CHECK(SpyCalls()[0].nLevelNew == 0x29);
    SpyCalls().clear();
}

TEST_CASE("quests: framework OnPlayerDisconnect tells a carried quest item's quest, then broadcasts event 10") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qfwLeave");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    // "bks " (Bark Scroll) has misc.txt quest 5: OnPlayerDisconnect @00543bd0 calls handler 9 of
    // internal quest 5 - 1 = The Search for Cain with the item as target.
    D2UnitStrc * pScroll = d2game_items::GiveItem(tPlayer.pUnit, "bks", 0, 0, true);
    REQUIRE(pScroll != nullptr);
    const D2ItemsTxt * pTxt = d2game_items::ItemsTxt("bks");
    REQUIRE(pTxt != nullptr);
    CHECK(pTxt->bQuest == 5);
    D2QuestDataStrc * pCain = Quest(pGame, (eD2QuestsInternal)(pTxt->bQuest - 1));
    REQUIRE(pCain != nullptr);
    CHECK(pCain->nQuestNoInternal == QUESTINT_TheSearchForCain);
    D2QuestDataStrc * pDen = Quest(pGame, QUESTINT_DenOfEvil);
    UnhookAll(pGame, 9);
    UnhookAll(pGame, 10);
    pCain->sStateFunctions.fpQuestStateHandler[9] = SpyHandler;
    pDen->sStateFunctions.fpQuestStateHandler[10] = SpyHandler;
    pCain->sStateFunctions.fpQuestStateHandler[10] = SpyHandler;
    SpyCalls().clear();
    Q::OnPlayerDisconnect(pGame, tPlayer.pUnit);
    CHECK(SpyCount(pCain, 9) == 1);
    CHECK(SpyCount(pCain, 10) == 1);
    CHECK(SpyCount(pDen, 10) == 1);
    for (const SpyCall & t : SpyCalls()) {
        if (t.nEvent == 9) {
            CHECK(t.pTarget == pScroll);
        }
        CHECK(t.pPlayer == tPlayer.pUnit);
    }
    // A quest item whose quest has no handler 9 is skipped.
    pCain->sStateFunctions.fpQuestStateHandler[9] = nullptr;
    SpyCalls().clear();
    Q::OnPlayerDisconnect(pGame, tPlayer.pUnit);
    CHECK(SpyCount(pCain, 9) == 0);
    CHECK(SpyCount(pDen, 10) == 1);

    // RemoveQuestItemFromPlayer @00544160 takes the scroll out of the inventory grid; a code the
    // player does not hold changes nothing.
    const int nItems = d2game_items::CountItems(tPlayer.pUnit);
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, 0x20736b62);  // "bks "
    CHECK(D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, 0x20736b62) == nullptr);
    CHECK(d2game_items::CountItems(tPlayer.pUnit) == nItems - 1);
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, 0x20736b62);
    CHECK(d2game_items::CountItems(tPlayer.pUnit) == nItems - 1);
    SpyCalls().clear();
}

TEST_CASE("quests: framework AttachToUnit takes the quest from Levels.txt, and the gibbet arms Cain's rescue") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(5, "qfwAttach");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    d2game_units::UnitScope tUnits;
    QuestScope tScope(pGame);
    D2UnitStrc * pMonster = MonsterNear(tPlayer, 0);
    REQUIRE(pMonster != nullptr);
    // The Rogue Encampment's Levels.txt Quest is 0: AttachToUnit @00545cd0 attaches nothing.
    Q::AttachToUnit(pGame, pMonster, D2Common::Units::UnitGetRoom(tPlayer.pUnit), 1);
    CHECK(EventListLength(pMonster) == 0);
    // The Den of Evil (level 8) has Quest 1 (Levels.txt): the unit hears internal quest 1.
    int nX = 0;
    int nY = 0;
    D2RoomStrc * pDenRoom = D2Common::DUNGEON::Dungeon::SpawnUnit(pGame->pAct[0], (eD2LevelId)8, 0, &nX, &nY, 1);
    REQUIRE(pDenRoom != nullptr);
    const int nQuest = D2Common::DATATBLS::LvlTbls::LevelsGetLine(8)->Quest;
    CHECK(nQuest == 1);
    Q::AttachToUnit(pGame, pMonster, pDenRoom, 1);
    CHECK(OnEventList(pMonster, Quest(pGame, (eD2QuestsInternal)nQuest)));
    CHECK(EventListLength(pMonster) == 1);
    {
        // Attaching again fails; with an expected success and DEBUGPRINT that is reported, with an
        // expected failure it is not.
        ScopedDebugPrint tDebug(1);
        tPlayer.Drain();
        Q::AttachToUnit(pGame, pMonster, pDenRoom, 0);
        CHECK(!HasChat(tPlayer.Drain(), "Error attaching to unit"));
        Q::AttachToUnit(pGame, pMonster, pDenRoom, 1);
        CHECK(HasChat(tPlayer.Drain(), "Error attaching to unit"));
    }
    CHECK(EventListLength(pMonster) == 1);

    // Cain's gibbet (object 0x3d) with The Search for Cain: SetRescueTrigger arms the rescue with the
    // gibbet's GUID, then the quest attaches.
    D2UnitStrc * pGibbet = ObjectNear(tPlayer, 0x3d);
    if (pGibbet) {
        D2QuestDataStrc * pCain = Quest(pGame, QUESTINT_TheSearchForCain);
        D2QuestDataA1Q4Strc * pA1Q4 = pCain->pQuestSpecificData.pA1Q4;
        pA1Q4->sSub.bRescueArmed = 0;
        const int nListWas = EventListLength(pGibbet);
        CHECK(Q::AttachToUnitByQuestId(pGame, pGibbet, QUESTINT_TheSearchForCain) == (OnEventList(pGibbet, pCain) ? 0 : 1));
        CHECK(pA1Q4->sSub.bRescueArmed);
        CHECK(pA1Q4->sSub.nUnitGUID == (int)UnitGetId(pGibbet));
        CHECK(OnEventList(pGibbet, pCain));
        CHECK(EventListLength(pGibbet) >= nListWas);
    }
    // Another unit with The Search for Cain is attached without arming anything.
    D2QuestDataStrc * pCain = Quest(pGame, QUESTINT_TheSearchForCain);
    pCain->pQuestSpecificData.pA1Q4->sSub.bRescueArmed = 0;
    CHECK(Q::AttachToUnitByQuestId(pGame, pMonster, QUESTINT_TheSearchForCain) == 1);
    CHECK(!pCain->pQuestSpecificData.pA1Q4->sSub.bRescueArmed);
    // Radament (0xe5) and the Summoner (0xfa) take their join hooks, then attach; the monster
    // creation path attaches them already, so the second attach answers 0 and the list keeps one.
    D2UnitStrc * pRadament = MonsterNear(tPlayer, 0xe5, -4, 4);
    if (pRadament) {
        const bool bWas = OnEventList(pRadament, Quest(pGame, QUESTINT_RadamentsLair));
        CHECK(Q::AttachToUnitByQuestId(pGame, pRadament, QUESTINT_RadamentsLair) == (bWas ? 0 : 1));
        CHECK(OnEventList(pRadament, Quest(pGame, QUESTINT_RadamentsLair)));
        CHECK(Q::AttachToUnitByQuestId(pGame, pRadament, QUESTINT_RadamentsLair) == 0);
    }
    D2UnitStrc * pSummoner = MonsterNear(tPlayer, 0xfa, 4, -4);
    if (pSummoner) {
        const bool bWas = OnEventList(pSummoner, Quest(pGame, QUESTINT_TheSummoner));
        CHECK(Q::AttachToUnitByQuestId(pGame, pSummoner, QUESTINT_TheSummoner) == (bWas ? 0 : 1));
        CHECK(OnEventList(pSummoner, Quest(pGame, QUESTINT_TheSummoner)));
    }
    // A monster that is not Radament attached to Radament's Lair still attaches.
    CHECK(Q::AttachToUnitByQuestId(pGame, pMonster, QUESTINT_RadamentsLair) == 1);
}

TEST_CASE("quests: framework the debug print, state setters and introduction lookups") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(6, "qfwDebug");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pDen = Quest(pGame, QUESTINT_DenOfEvil);
    {
        // DebugPrint @00544070 and SetStateFlag @00544350 chat to the game only under DEBUGPRINT.
        ScopedDebugPrint tDebug(0);
        tPlayer.Drain();
        char szMessage[0x100] = "qfw debug line";
        Q::DebugPrint(pGame, szMessage, (char *)"file", 1);
        Q::SetStateFlag(pDen, 4, (char *)"file", 1);
        CHECK(pDen->nStateFlag == 4);
        const std::vector<uint8_t> aQuiet = tPlayer.Drain();
        CHECK(!HasChat(aQuiet, "qfw debug line"));
        CHECK(!HasChat(aQuiet, "changing state to"));
    }
    {
        ScopedDebugPrint tDebug(1);
        tPlayer.Drain();
        char szMessage[0x100] = "qfw debug line";
        Q::DebugPrint(pGame, szMessage, (char *)"file", 1);
        CHECK(HasChat(tPlayer.Drain(), "qfw debug line"));
        Q::SetStateFlag(pDen, 5, (char *)"file", 1);
        CHECK(pDen->nStateFlag == 5);
        CHECK(HasChat(tPlayer.Drain(), "changing state to 5"));
    }

    // SetStateAndBroadcast @00544300: always the previous state; with bExecute 1 the callback runs
    // for every player of the game with the unit as argument.
    gnUnitCallbacks = 0;
    Q::SetStateAndBroadcast(pDen, 3, tPlayer.pUnit, CountUnit, 0);
    CHECK(pDen->nStateFlagPrev == 3);
    CHECK(gnUnitCallbacks == 0);
    Q::SetStateAndBroadcast(pDen, 4, tPlayer.pUnit, CountUnit, 1);
    CHECK(pDen->nStateFlagPrev == 4);
    CHECK(gnUnitCallbacks >= 1);
    CHECK(gpUnitCallbackArg == tPlayer.pUnit);

    // CheckIntroductionFlagByInternalQuestId @005444b0: a quest the game lacks counts as introduced.
    CHECK(Q::CheckIntroductionFlagByInternalQuestId(pGame, (eD2QuestsInternal)60) == 1);
    // GetSistersToTheSlaughterSpecificFlag: 1 before the introduction, else Andariel's kill flag.
    D2QuestDataStrc * pAndy = Quest(pGame, QUESTINT_SistersToTheSlaughter);
    pAndy->bIsNotIntroduction = 0;
    CHECK(Q::GetSistersToTheSlaughterSpecificFlag(pGame) == 1);
    pAndy->bIsNotIntroduction = 1;
    pAndy->pQuestSpecificData.pA1Q6->bAndarielKilled = 0;
    CHECK(Q::GetSistersToTheSlaughterSpecificFlag(pGame) == 0);
    pAndy->pQuestSpecificData.pA1Q6->bAndarielKilled = 1;
    CHECK(Q::GetSistersToTheSlaughterSpecificFlag(pGame) == 1);
    // GetPlayerInteractedNpcs @00543540: the player's table for the game's difficulty.
    CHECK(Q::GetPlayerInteractedNpcs(pGame, tPlayer.pUnit) ==
          D2Common::Units::GetPlayerData(tPlayer.pUnit)->pInteractedNPCs[pGame->nDifficulty]);
    // FreeQuestDataList frees a unit's list: a list built by attaching, handed back.
    D2UnitStrc * pMonster = MonsterNear(tPlayer, 0);
    REQUIRE(pMonster != nullptr);
    Q::AttachToUnitByQuestId(pGame, pMonster, QUESTINT_DenOfEvil);
    Q::AttachToUnitByQuestId(pGame, pMonster, QUESTINT_SistersBurialGrounds);
    CHECK(EventListLength(pMonster) == 2);
    Q::FreeQuestDataList(pGame, pMonster->uSideData.pServerSide.pQuestEventList);
    pMonster->uSideData.pServerSide.pQuestEventList = nullptr;
    CHECK(EventListLength(pMonster) == 0);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMonster);
    if (pRoom) {
        D2Common::DUNGEON::Dungeon::AllocDrlgDelete(pRoom, UNIT_MONSTER, UnitGetId(pMonster));
    }
    D2Game::UNIT::SUnit::FreeServerUnit(pGame, pMonster);
}
