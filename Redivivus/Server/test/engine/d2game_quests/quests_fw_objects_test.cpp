// Redivivus' own code, not recovered from any Blizzard binary.
//
// The quest framework's object and monster hooks in QUESTS.cpp: DispatchObjectEvent's class switch,
// the InitFunc* object inits, DispatchPresetObjectLoad, OpenQuestChest, SpawnMonsterNearCoords'
// retry path, the Golden Bird and council hooks and RemoveItemFromRoomAndDelete. The objects stand
// in the shared game's Blood Moor (units_world.h). Expected values are the branches of the 1.14d
// functions and of the quest callbacks they reach (addresses from the .cpp.map files).
#include "Redivivus/Server/test/engine/d2game_quests/quests_fw_fixture.h"

#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/D2ObjectOperateFnArg.h"
#include "Source/D2Game/Game/Event.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include <set>

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_fw;

namespace {

namespace Units = D2Common::Units;

// An object spawned at an offset from the world point, kept inside the world room (a point outside
// it halts in sDrlgRoomCheckUnitPosition).
UNIT * WorldObject(int nClass, int nDx, int nDy) {
    d2game_units::World * pWorld = d2game_units::GetWorld();
    D2DrlgRoomCoordsStrc tCoords;
    D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomCoordinates(pWorld->pRoom, &tCoords);
    const int nLeft = (int)tCoords.nBackCornerGameX + 1;
    const int nTop = (int)tCoords.nBackCornerGameY + 1;
    const int nRight = (int)(tCoords.nBackCornerGameX + tCoords.nSizeGameX) - 2;
    const int nBottom = (int)(tCoords.nBackCornerGameY + tCoords.nSizeGameY) - 2;
    int nX = pWorld->nX + nDx;
    int nY = pWorld->nY + nDy;
    if (nX > nRight) {
        nX = nLeft + (nX - nRight) % (nRight - nLeft);
    }
    if (nY > nBottom) {
        nY = nTop + (nY - nBottom) % (nBottom - nTop);
    }
    nX = nX < nLeft ? nLeft : nX;
    nY = nY < nTop ? nTop : nY;
    return D2Game::UNIT::SUnit::SpawnUnitByType(pWorld->pGame, pWorld->pRoom, UNIT_OBJECT, nClass, nX, nY, 0, 0);
}

UNIT * MonsterNearWorld(d2game_units::World * pWorld, uint32_t nClass, int nDx = 3) {
    return Q::SpawnMonsterNearCoords(pWorld->pGame, pWorld->nX + nDx, pWorld->nY + 3, pWorld->pRoom, 0, nClass);
}

uint32_t Mode(UNIT * pUnit) {
    return pUnit->eAnimMode.field_1c;
}

uint32_t TimerFrame(UNIT * pUnit, int nType) {
    return D2Game::GAME::Event::GetTimerFrame(d2game_units::GetWorld()->pGame, pUnit, (eD2TimerTypeDWORD)nType);
}

// The game's units of a type and class that are not in aBefore.
std::vector<UNIT *> NewUnits(const std::set<std::pair<int, uint32_t>> & aBefore, int nType, int nClass) {
    std::vector<UNIT *> a;
    for (UNIT * p : d2game_units::UnitsOfType(nType)) {
        if (p->nClassId == nClass && !aBefore.count(std::make_pair(nType, p->dwId))) {
            a.push_back(p);
        }
    }
    return a;
}

// Hides a quest from the lookups for the scope by changing its internal number (QuestScope restores
// the block either way).
struct HiddenQuest {
    D2QuestDataStrc * p;
    eD2QuestsInternal n;
    explicit HiddenQuest(D2QuestDataStrc * pQuest) : p(pQuest), n(pQuest->nQuestNoInternal) { p->nQuestNoInternal = (eD2QuestsInternal)77; }
    ~HiddenQuest() { p->nQuestNoInternal = n; }
};

}  // namespace

TEST_CASE("quests: framework DispatchObjectEvent routes each object class to its quest's timer") {
    UNITS_TEST_REQUIRE_WORLD();
    ::SGAMEDATA * pGame = d2game_units::GetWorld()->pGame;
    d2game_units::UnitScope tUnits;
    QuestScope tScope(pGame);
    const D2SeedStrc tSeedWas = pGame->pQuestControl->sSeed;
    const uint32_t nFrame = pGame->dwGameFrame;

    // 0x1a, the Tree of Inifuss (A1Q4 CreateTownPortalFromScroolTree): nothing before the quest is
    // introduced; then Cain (0x92) is freed beside it, the tree goes to mode 3 and the quest's
    // previous state is broadcast as 6.
    D2QuestDataStrc * pCain = Quest(pGame, QUESTINT_TheSearchForCain);
    D2QuestDataA1Q4Strc * pA1Q4 = pCain->pQuestSpecificData.pA1Q4;
    UNIT * pTree = WorldObject(0x1a, 4, 4);
    REQUIRE(pTree != nullptr);
    pCain->bIsNotIntroduction = 0;
    pA1Q4->sSub.nCairnAnimState = 0;
    const uint32_t nTreeMode = Mode(pTree);
    Q::DispatchObjectEvent(pGame, pTree);
    CHECK(pA1Q4->sSub.nCairnAnimState == 0);
    CHECK(Mode(pTree) == nTreeMode);
    pCain->bIsNotIntroduction = 1;
    pA1Q4->sSub.bQuestObjectsActivated = 0;
    const std::set<std::pair<int, uint32_t>> aBefore = d2game_units::AllUnits();
    Q::DispatchObjectEvent(pGame, pTree);
    CHECK(pA1Q4->sSub.nCairnAnimState == 3);
    CHECK(Mode(pTree) == OBJECT_MODE_SPECIAL0);
    CHECK(pCain->nStateFlagPrev == 6);
    CHECK(NewUnits(aBefore, UNIT_MONSTER, 0x92).size() == 1);

    // 0x7a, the harem blocker (A2Q4 BlockHaremRoomForPlayerAccess): object 0x13e at (x-2, y-1),
    // once.
    D2QuestDataA2Q4Strc * pA2Q4 = Quest(pGame, QUESTINT_TheArcaneSanctuary)->pQuestSpecificData.pA2Q4;
    UNIT * pHarem = WorldObject(0x7a, 8, 4);
    if (pHarem) {
        pA2Q4->bDrognanSummonerHint = 0;
        pA2Q4->bPortalJerhynSpawned = 0;
        const std::set<std::pair<int, uint32_t>> aBeforeHarem = d2game_units::AllUnits();
        Q::DispatchObjectEvent(pGame, pHarem);
        const std::vector<UNIT *> aBlockers = NewUnits(aBeforeHarem, UNIT_OBJECT, 0x13e);
        if (pA2Q4->bPortalJerhynSpawned) {
            REQUIRE(aBlockers.size() == 1);
            CHECK(pA2Q4->nJerhynObjectGUID == (int)aBlockers[0]->dwId);
            CHECK(pA2Q4->nHaremBlockerX == Units::GetXPosFromDynamicPathUnit(pHarem) - 2);
        } else {
            CHECK(aBlockers.empty());
        }
        const size_t nNow = d2game_units::AllUnits().size();
        pA2Q4->bPortalJerhynSpawned = 1;
        Q::DispatchObjectEvent(pGame, pHarem);
        CHECK(d2game_units::AllUnits().size() == nNow);
    }

    // 0x83 outside Spider Forest and the Chaos Sanctuary: mode 1 (the player-mode Neutral the case
    // compares against) goes to 2, other modes stay; nothing spawns.
    UNIT * pMarker = WorldObject(0x83, 4, 8);
    if (pMarker) {
        Units::ChangeAnimMode(pMarker, OBJECT_MODE_NEUTRAL);
        const size_t nNow = d2game_units::AllUnits().size();
        Q::DispatchObjectEvent(pGame, pMarker);
        CHECK(Mode(pMarker) == OBJECT_MODE_NEUTRAL);
        Units::ChangeAnimMode(pMarker, OBJECT_MODE_OPERATING);
        Q::DispatchObjectEvent(pGame, pMarker);
        CHECK(Mode(pMarker) == OBJECT_MODE_OPENED);
        CHECK(d2game_units::AllUnits().size() == nNow);
    }

    // 0xbd in Act I (A1Q4 UpdateCainPortalInTown, monster-mode names): Neutral (1) -> 2, Walk (2) ->
    // 3 only once the Tristram portal closes (outside town), GetHit (3) -> 4; the object timer
    // re-arms at frame + 0x19 every time.
    UNIT * pPortal = WorldObject(0xbd, 8, 8);
    if (pPortal) {
        Units::ChangeAnimMode(pPortal, OBJECT_MODE_OPERATING);
        Q::DispatchObjectEvent(pGame, pPortal);
        CHECK(Mode(pPortal) == OBJECT_MODE_OPENED);
        CHECK(TimerFrame(pPortal, 7) == pGame->dwGameFrame + 0x19);
        pA1Q4->sSub.bCainTristramPortalClosing = 0;
        Q::DispatchObjectEvent(pGame, pPortal);
        CHECK(Mode(pPortal) == OBJECT_MODE_OPENED);
        pA1Q4->sSub.bCainTristramPortalClosing = 1;
        Q::DispatchObjectEvent(pGame, pPortal);
        CHECK(Mode(pPortal) == OBJECT_MODE_SPECIAL0);
        Q::DispatchObjectEvent(pGame, pPortal);
        CHECK(Mode(pPortal) == OBJECT_MODE_SPECIAL1);
    }

    // 0x10c, Wirt's body (A1Q4 DropShieldRewards): an active drop with none left does nothing.
    UNIT * pWirt = WorldObject(0x10c, 12, 4);
    if (pWirt) {
        pA1Q4->sSub.bShieldDropActive = 1;
        pA1Q4->sSub.nShieldsRemaining = 0;
        const size_t nNow = d2game_units::AllUnits().size();
        Q::DispatchObjectEvent(pGame, pWirt);
        CHECK(d2game_units::AllUnits().size() == nNow);
        CHECK(pA1Q4->sSub.nShieldsRemaining == 0);
    }

    // 0x155 (A3Q6 TimerCallbackMephistoApproach): outside approach mode 2 it does nothing at all.
    UNIT * pBridge = WorldObject(0x155, 12, 8);
    if (pBridge) {
        Quest(pGame, QUESTINT_TheGuardian)->pQuestSpecificData.pA3Q6->nMephistoApproachMode = 0;
        const uint32_t nTimerWas = TimerFrame(pBridge, 7);
        const uint32_t nModeWas = Mode(pBridge);
        Q::DispatchObjectEvent(pGame, pBridge);
        CHECK(TimerFrame(pBridge, 7) == nTimerWas);
        CHECK(Mode(pBridge) == nModeWas);
    }

    // 0x16f (A3Q2 UpdateSewerStairsObject): the saved stairs take the update mode, then mode 2 and
    // an operate timer; a stairs GUID that is gone sets the update mode to 2.
    D2QuestDataA3Q2Strc * pA3Q2 = Quest(pGame, QUESTINT_KhalimsWill)->pQuestSpecificData.pA3Q2;
    UNIT * pStairs = WorldObject(0x16f, 4, 12);
    if (pStairs) {
        pA3Q2->bSewerStairsInitialized = 1;
        pA3Q2->nSewerStairsGUID = (int)pStairs->dwId;
        pA3Q2->nSewerStairsUpdateMode = 1;
        Q::DispatchObjectEvent(pGame, pStairs);
        CHECK(Mode(pStairs) == OBJECT_MODE_OPERATING);
        CHECK(pA3Q2->nSewerStairsUpdateMode == 2);
        CHECK(TimerFrame(pStairs, 1) == (D2Common::DATATBLS::ObjectTbls::ObjectsGetLine(0x16f)->FrameCnt[1] >> 8) + nFrame);
        pA3Q2->nSewerStairsGUID = 0x7ffffff0;
        pA3Q2->nSewerStairsUpdateMode = 0;
        Q::DispatchObjectEvent(pGame, pStairs);
        CHECK(pA3Q2->nSewerStairsUpdateMode == 2);
    }

    // 0x178, the forge (A4Q3 TimerCallbackDropForgeRunes): the set-up flag puts it in Special2.
    UNIT * pForge = WorldObject(0x178, 8, 12);
    if (pForge) {
        D2QuestDataA4Q3Strc * pA4Q3 = Quest(pGame, QUESTINT_HellsForge)->pQuestSpecificData.pA4Q3;
        pA4Q3->bSetupUpdateFlag = 1;
        pA4Q3->bDropActive = 0;
        Q::DispatchObjectEvent(pGame, pForge);
        CHECK(Mode(pForge) == OBJECT_MODE_SPECIAL1);
    }

    // 0x1da, an Ancients' statue (A5Q5 SpawnAncientTimer): with three spawned nothing more; else
    // its Ancient spawns at the statue, the statue goes to mode 4 and slot 1 is recorded.
    UNIT * pStatue = WorldObject(0x1da, 12, 12);
    if (pStatue) {
        D2QuestDataA5Q5Strc * pA5Q5 = Quest(pGame, QUESTINT_RiteOfPassage)->pQuestSpecificData.pA5Q5;
        pA5Q5->nSpawnedAncientCount = 3;
        size_t nNow = d2game_units::AllUnits().size();
        Q::DispatchObjectEvent(pGame, pStatue);
        CHECK(d2game_units::AllUnits().size() == nNow);
        pA5Q5->nSpawnedAncientCount = 0;
        pA5Q5->nResurrectionCount = 0;
        Units::ChangeAnimMode(pStatue, OBJECT_MODE_NEUTRAL);
        Q::DispatchObjectEvent(pGame, pStatue);
        if (pA5Q5->nSpawnedAncientCount == 1) {
            CHECK(pA5Q5->abAncientSpawned[0] == 1);
            UNIT * pAncient = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, pA5Q5->anAncientMonsterGUID[0]);
            REQUIRE(pAncient != nullptr);
            CHECK(Mode(pStatue) == OBJECT_MODE_SPECIAL1);
            CHECK(pA5Q5->anStatueMode[1] == 4);
            // The Ancients are superuniques of hcIdx 0x2b-0x2d: OnMonsterKilled forces event 8 to an
            // inactive quest for them (docs/quests.md, "Attachment").
            D2QuestDataStrc * pDen = Quest(pGame, QUESTINT_DenOfEvil);
            pDen->sStateFunctions.pCallback[8] = SpyHandler;
            pDen->bIsActive = 0;
            Q::AttachToUnitByQuestId(pGame, pAncient, QUESTINT_DenOfEvil);
            SpyCalls().clear();
            Q::OnMonsterKilled(pGame, pAncient, nullptr);
            CHECK(SpyCount(pDen, 8) == 1);
            SpyCalls().clear();
        } else {
            // The spawn failed: the statue re-arms at +10.
            CHECK(TimerFrame(pStatue, 7) == nFrame + 10);
        }
    }

    // 0x1cd, 0x1cb, 0x1cc (Act V Anya and Nihlathak): no corpse, no completion -> nothing; the
    // frozen Anya object 0x22e is created once while the quest is introduced.
    D2QuestDataA5Q3Strc * pA5Q3 = Quest(pGame, QUESTINT_PrisonOfIce)->pQuestSpecificData.pA5Q3;
    pA5Q3->nAnyaCorpseGUID = 0x7ffffff0;
    Quest(pGame, QUESTINT_BetrayalOfHaggorath)->pQuestSpecificData.pA5Q4->bNotifiedCompletion = 0;
    for (int nClass : {0x1cd, 0x1cb}) {
        UNIT * pObject = WorldObject(nClass, 16, 4 + (nClass & 3));
        if (pObject) {
            const size_t nNow = d2game_units::AllUnits().size();
            Q::DispatchObjectEvent(pGame, pObject);
            CHECK(d2game_units::AllUnits().size() == nNow);
        }
    }
    UNIT * pAnyaMark = WorldObject(0x1cc, 16, 12);
    if (pAnyaMark) {
        Quest(pGame, QUESTINT_PrisonOfIce)->bIsNotIntroduction = 1;
        pA5Q3->bFrozenAnyaSpawning = 0;
        const std::set<std::pair<int, uint32_t>> aBeforeAnya = d2game_units::AllUnits();
        Q::DispatchObjectEvent(pGame, pAnyaMark);
        const std::vector<UNIT *> aAnya = NewUnits(aBeforeAnya, UNIT_OBJECT, 0x22e);
        if (pA5Q3->bFrozenAnyaSpawning) {
            REQUIRE(aAnya.size() == 1);
            CHECK(pA5Q3->nFrozenAnyaObjectGUID == (int)aAnya[0]->dwId);
        } else {
            CHECK(TimerFrame(pAnyaMark, 7) == nFrame + 0x19);
        }
    }

    // 0x173, the Countess' chest marker (A1Q5 TriggerCountessDeathEffect): after the reward, before
    // the effect played, with no chests the marker re-arms at +10; otherwise nothing.
    UNIT * pTower = WorldObject(0x173, 16, 16);
    if (pTower) {
        D2QuestDataA1Q5Strc * pA1Q5 = Quest(pGame, QUESTINT_ForgottenTower)->pQuestSpecificData.pA1Q5;
        pA1Q5->bRewardDistributed = 0;
        pA1Q5->bDeathEffectPlayed = 0;
        Q::DispatchObjectEvent(pGame, pTower);
        CHECK(TimerFrame(pTower, 7) == 0);
        pA1Q5->bRewardDistributed = 1;
        pA1Q5->nCountessChestCount = 0;
        Q::DispatchObjectEvent(pGame, pTower);
        CHECK(TimerFrame(pTower, 7) == nFrame + 10);
    }

    // The lookups find nothing when the quest is missing: the object is left as it was.
    if (pPortal) {
        HiddenQuest tHide(pCain);
        Units::ChangeAnimMode(pPortal, OBJECT_MODE_OPERATING);
        Q::DispatchObjectEvent(pGame, pPortal);
        CHECK(Mode(pPortal) == OBJECT_MODE_OPERATING);
    }
    // A class with no hook does nothing.
    UNIT * pOther = WorldObject(1, 20, 4);
    if (pOther) {
        const uint32_t nWas = Mode(pOther);
        Q::DispatchObjectEvent(pGame, pOther);
        CHECK(Mode(pOther) == nWas);
    }
    pGame->pQuestControl->sSeed = tSeedWas;
}

TEST_CASE("quests: framework the object inits set their objects from the quest, or to mode 2 without it") {
    UNITS_TEST_REQUIRE_WORLD();
    d2game_units::World * pWorld = d2game_units::GetWorld();
    ::SGAMEDATA * pGame = pWorld->pGame;
    d2game_units::UnitScope tUnits;
    QuestScope tScope(pGame);
    UNIT * pObject = WorldObject(1, 6, 6);
    REQUIRE(pObject != nullptr);
    D2ObjectInitFnArg tArg;
    memset(&tArg, 0, sizeof(tArg));
    tArg.pGame = pGame;
    tArg.pObject = pObject;
    tArg.pRoom = pWorld->pRoom;
    tArg.nX = pWorld->nX + 6;
    tArg.nY = pWorld->nY + 6;

    // InitFuncCainGibbet @00544990 -> A1Q4 InitCainGibbetObject: the cairn mode, the GUID saved.
    D2QuestDataStrc * pCain = Quest(pGame, QUESTINT_TheSearchForCain);
    D2QuestDataA1Q4Strc * pA1Q4 = pCain->pQuestSpecificData.pA1Q4;
    pA1Q4->sSub.nCairnAnimState = 3;
    pA1Q4->sSub.bCairnStonesObjectSaved = 0;
    Q::InitFuncCainGibbet(&tArg);
    CHECK(Mode(pObject) == OBJECT_MODE_SPECIAL0);
    CHECK(pA1Q4->sSub.bCairnStonesObjectSaved == 1);
    CHECK(pA1Q4->sSub.nCairnStonesObjectGUID == (int)pObject->dwId);
    // InitFuncMalus @00544950 -> A1Q4 UpdateCainNpcAnimState on Tools of the Trade: Malus taken, its
    // GUID, the Malus mode (2 before the introduction).
    D2QuestDataStrc * pTools = Quest(pGame, QUESTINT_ToolsOfTheTrade);
    D2QuestDataA1Q3Strc * pA1Q3 = pTools->pQuestSpecificData.pA1Q3;
    pTools->bIsNotIntroduction = 1;
    pA1Q3->nMalusMode = 1;
    pA1Q3->bMalusTaken = 0;
    Q::InitFuncMalus(&tArg);
    CHECK(pA1Q3->bMalusTaken == 1);
    CHECK(pA1Q3->nMalusGUID == (int)pObject->dwId);
    CHECK(Mode(pObject) == OBJECT_MODE_OPERATING);
    pTools->bIsNotIntroduction = 0;
    Q::InitFuncMalus(&tArg);
    CHECK(pA1Q3->nMalusMode == 2);
    CHECK(Mode(pObject) == OBJECT_MODE_OPENED);
    // InitFuncTaintedSunAltar @00544910 -> A2Q3 OnViperAmuletInit (not introduced): the GUID and
    // the update mode.
    D2QuestDataStrc * pSun = Quest(pGame, QUESTINT_TheTaintedSun);
    D2QuestDataA2Q3Strc * pA2Q3 = pSun->pQuestSpecificData.pA2Q3;
    pSun->bIsNotIntroduction = 0;
    pA2Q3->nViperAmuletUpdateFlag = 3;
    pA2Q3->bViperAmuletInitialized = 0;
    Q::InitFuncTaintedSunAltar(&tArg);
    CHECK(pA2Q3->bViperAmuletInitialized);
    CHECK(pA2Q3->nViperAmuletUnitGUID == (int)pObject->dwId);
    CHECK(Mode(pObject) == OBJECT_MODE_SPECIAL0);
    // InitFuncLamEsenTome @00544e30 -> A3Q1 InitObjectMode: mode 2 before the introduction, else the
    // tome mode.
    D2QuestDataStrc * pTome = Quest(pGame, QUESTINT_LamEsensTome);
    pTome->bIsNotIntroduction = 0;
    Q::InitFuncLamEsenTome(&tArg);
    CHECK(Mode(pObject) == OBJECT_MODE_OPENED);
    pTome->bIsNotIntroduction = 1;
    pTome->pQuestSpecificData.pA3Q1->nTomeObjectMode = 1;
    Q::InitFuncLamEsenTome(&tArg);
    CHECK(Mode(pObject) == OBJECT_MODE_OPERATING);

    // Without their quest the three inits put the object in mode 2 unless it already is (the
    // fallback compares against Walk, 2).
    {
        HiddenQuest tHideCain(pCain);
        HiddenQuest tHideTools(pTools);
        HiddenQuest tHideSun(pSun);
        void(__fastcall * aInits[3])(D2ObjectInitFnArg *) = {Q::InitFuncCainGibbet, Q::InitFuncMalus, Q::InitFuncTaintedSunAltar};
        for (int i = 0; i < 3; i++) {
            Units::ChangeAnimMode(pObject, OBJECT_MODE_OPERATING);
            aInits[i](&tArg);
            CHECK(Mode(pObject) == OBJECT_MODE_OPENED);
            Units::ChangeAnimMode(pObject, OBJECT_MODE_NEUTRAL);
            aInits[i](&tArg);
            CHECK(Mode(pObject) == OBJECT_MODE_OPENED);
            aInits[i](&tArg);
            CHECK(Mode(pObject) == OBJECT_MODE_OPENED);
        }
    }

    // InitFuncJerhynPosition2 @005448e0 -> A2Q4 PlaceGuardInFrontOfJerhyn: before The Seven Tombs'
    // game bit 0xd a guard (0x14b) stands at (x + 1, y); the object timer re-arms next frame.
    D2QuestDataStrc * pArcane = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2QuestDataA2Q4Strc * pA2Q4 = pArcane->pQuestSpecificData.pA2Q4;
    REQUIRE(!GameFlag(pGame, QUEST_TheSevenTombs, (eD2QuestState)0xd));
    pA2Q4->bShouldSpawnJerhyn = 1;
    const std::set<std::pair<int, uint32_t>> aBefore = d2game_units::AllUnits();
    Q::InitFuncJerhynPosition2(&tArg);
    CHECK(pA2Q4->sSummonerCoords.nX == tArg.nX + 1);
    CHECK(pA2Q4->sSummonerCoords.nY == tArg.nY);
    CHECK(TimerFrame(pObject, 7) == pGame->dwGameFrame + 1);
    CHECK(NewUnits(aBefore, UNIT_MONSTER, 0x14b).size() <= 1);
    // InitFuncJerhynPosition @005448b0 -> A2Q4 PlaceJerhyn: a Jerhyn already placed stops it; else
    // with The Seven Tombs introduced below state 2 Jerhyn (0xc9) is spawned and recorded.
    const size_t nNow = d2game_units::AllUnits().size();
    Q::InitFuncJerhynPosition(&tArg);
    CHECK(d2game_units::AllUnits().size() == nNow);
    pA2Q4->bShouldSpawnJerhyn = 0;
    pA2Q4->bJerhynAiActive = 0;
    D2QuestDataStrc * pTombs = Quest(pGame, QUESTINT_TheSevenTombs);
    pTombs->bIsNotIntroduction = 1;
    pTombs->nStateFlag = 1;
    REQUIRE(!GameFlag(pGame, QUEST_SpokeToJerhyn, (eD2QuestState)0xd));
    REQUIRE(!GameFlag(pGame, QUEST_TheArcaneSanctuary, (eD2QuestState)0xd));
    const std::set<std::pair<int, uint32_t>> aBeforeJerhyn = d2game_units::AllUnits();
    Q::InitFuncJerhynPosition(&tArg);
    const std::vector<UNIT *> aJerhyn = NewUnits(aBeforeJerhyn, UNIT_MONSTER, 0xc9);
    if (pA2Q4->bJerhynAiActive) {
        REQUIRE(aJerhyn.size() == 1);
        CHECK(pA2Q4->nJerhynMonsterGUID == (int)aJerhyn[0]->dwId);
    }
    // The Seven Tombs not started (state 2+): PlaceJerhyn returns before spawning.
    pTombs->nStateFlag = 2;
    pA2Q4->bJerhynAiActive = 0;
    Q::InitFuncJerhynPosition(&tArg);
    CHECK(pA2Q4->bJerhynAiActive == 0);
    {
        // No Arcane Sanctuary in the game: neither Jerhyn init does anything.
        HiddenQuest tHide(pArcane);
        const size_t nNow2 = d2game_units::AllUnits().size();
        Q::InitFuncJerhynPosition(&tArg);
        Q::InitFuncJerhynPosition2(&tArg);
        CHECK(d2game_units::AllUnits().size() == nNow2);
    }

    // OpenQuestChest @00545850: a neutral object opens (objects.txt Mode[1] set: Operating plus an
    // operate timer at FrameCnt[1] >> 8; else Opened) and stops being targetable; any other mode
    // answers 0.
    D2ObjectOperateFnArg tOperate;
    memset(&tOperate, 0, sizeof(tOperate));
    tOperate.sArg.pGame = pGame;
    int nSpot = 0;
    for (int nClass : {1, 0x3d, 0x16f}) {
        UNIT * pChest = WorldObject(1, 2 + 3 * nSpot, 10);
        nSpot++;
        REQUIRE(pChest != nullptr);
        D2ObjectsTxt * pTxt = D2Common::DATATBLS::ObjectTbls::ObjectsGetLine(nClass);
        tOperate.sArg.hObject = pChest;
        tOperate.nObjectClassId = nClass;
        Units::ChangeAnimMode(pChest, OBJECT_MODE_NEUTRAL);
        pChest->eUnitFlags |= UNITFLAG_TARGETABLE;
        CHECK(Q::OpenQuestChest(&tOperate) == 1);
        CHECK(Mode(pChest) == (pTxt->Mode[1] ? (uint32_t)OBJECT_MODE_OPERATING : (uint32_t)OBJECT_MODE_OPENED));
        CHECK((pChest->eUnitFlags & UNITFLAG_TARGETABLE) == 0);
        if (pTxt->Mode[1]) {
            // SetEvent moves a frame not after the current one to the next frame.
            uint32_t nWant = (pTxt->FrameCnt[1] >> 8) + pGame->dwGameFrame;
            nWant = nWant <= pGame->dwGameFrame ? pGame->dwGameFrame + 1 : nWant;
            CHECK(TimerFrame(pChest, 1) == nWant);
        }
        CHECK(Q::OpenQuestChest(&tOperate) == 0);
    }
}

TEST_CASE("quests: framework preset loads, monster creation hooks, council hooks and the spawn retries") {
    UNITS_TEST_REQUIRE_WORLD();
    d2game_units::World * pWorld = d2game_units::GetWorld();
    ::SGAMEDATA * pGame = pWorld->pGame;
    d2game_units::UnitScope tUnits;
    QuestScope tScope(pGame);

    // DispatchPresetObjectLoad @00545c90: only objects; 0x21f hands its preset map to A5Q1 (a copy
    // in pPresetDrlgFile), 0x1cb and 0x1cd to A5Q3 (pDrlgMap, pAnyaRescuedDrlgMap). A null map is
    // ignored.
    D2PathPosStrc aPositions[1] = {{0, pWorld->nX, pWorld->nY}};
    D2MapAIStrc tMap;
    tMap.nSize = 1;
    tMap.pPosition = aPositions;
    D2QuestDataA5Q1Strc * pA5Q1 = Quest(pGame, QUESTINT_SiegeOnHaggorath)->pQuestSpecificData.pA5Q1;
    D2QuestDataA5Q3Strc * pA5Q3 = Quest(pGame, QUESTINT_PrisonOfIce)->pQuestSpecificData.pA5Q3;
    UNIT * pMonster = MonsterNearWorld(pWorld, 0);
    REQUIRE(pMonster != nullptr);
    pA5Q1->pPresetDrlgFile = nullptr;
    Q::DispatchPresetObjectLoad(pGame, pMonster, &tMap);
    CHECK(pA5Q1->pPresetDrlgFile == nullptr);
    // The 0x21f object's own init spawns Shenk (A5Q1 sets bShenkSpawned and his GUID).
    UNIT * pShenkMark = WorldObject(0x21f, 6, 6);
    if (pShenkMark) {
        pA5Q1->pPresetDrlgFile = nullptr;
        Q::DispatchPresetObjectLoad(pGame, pShenkMark, nullptr);
        CHECK(pA5Q1->pPresetDrlgFile == nullptr);
        // Shenk not spawned: the copy stays in the quest, a new allocation with the same points.
        pA5Q1->bShenkSpawned = 0;
        Q::DispatchPresetObjectLoad(pGame, pShenkMark, &tMap);
        REQUIRE(pA5Q1->pPresetDrlgFile != nullptr);
        CHECK(pA5Q1->pPresetDrlgFile != &tMap);
        CHECK(pA5Q1->pPresetDrlgFile->nSize == 1);
        CHECK(pA5Q1->pPresetDrlgFile->pPosition[0].nXpos == pWorld->nX);
        // Shenk alive and the map not yet taken: it moves to his AI, bDrlgMapTaken set.
        UNIT * pShenk = MonsterNearWorld(pWorld, 0, -3);
        REQUIRE(pShenk != nullptr);
        pA5Q1->bShenkSpawned = 1;
        pA5Q1->nShenkMonsterGUID = (int)pShenk->dwId;
        pA5Q1->bDrlgMapTaken = 0;
        Q::DispatchPresetObjectLoad(pGame, pShenkMark, &tMap);
        CHECK(pA5Q1->pPresetDrlgFile == nullptr);
        CHECK(pA5Q1->bDrlgMapTaken == 1);
        D2MapAIStrc ** ppShenkMap = D2Game::Ai::AiGeneral::GetMonsterMapAi(pShenk);
        if (ppShenkMap) {
            CHECK(*ppShenkMap != nullptr);
        }
    }
    UNIT * pAnya1 = WorldObject(0x1cb, 10, 6);
    if (pAnya1) {
        pA5Q3->bFrozenAnyaSpawned = 0;
        Q::DispatchPresetObjectLoad(pGame, pAnya1, &tMap);
        CHECK(pA5Q3->pDrlgMap != nullptr);
    }
    UNIT * pAnya2 = WorldObject(0x1cd, 6, 10);
    if (pAnya2) {
        pA5Q3->bAnyaMonsterAlive = 0;
        pA5Q3->pAnyaRescuedDrlgMap = nullptr;
        Q::DispatchPresetObjectLoad(pGame, pAnya2, &tMap);
        CHECK(pA5Q3->pAnyaRescuedDrlgMap != nullptr);
    }
    UNIT * pPlain = WorldObject(1, 10, 10);
    if (pPlain) {
        D2MapAIStrc * pWas = pA5Q3->pDrlgMap;
        Q::DispatchPresetObjectLoad(pGame, pPlain, &tMap);
        CHECK(pA5Q3->pDrlgMap == pWas);
    }

    // DispatchMonsterCreateToA2Q4 @005447a0: out-of-range classes return at once; Jerhyn (0xc9) and
    // the guard (0x14b) reach A2Q4's hooks, which are empty in 1.14d. None of them touch the quest.
    D2QuestDataStrc * pArcane = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    std::vector<uint8_t> aWas((const uint8_t *)pArcane->pQuestSpecificData.pA2Q4,
                              (const uint8_t *)pArcane->pQuestSpecificData.pA2Q4 + sizeof(D2QuestDataA2Q4Strc));
    for (int nClass : {-1, 0x7fff, 0xc9, 0x14b, 0}) {
        Q::DispatchMonsterCreateToA2Q4(pGame, pWorld->pRoom, pWorld->nX, pWorld->nY, nClass);
    }
    CHECK(memcmp(aWas.data(), pArcane->pQuestSpecificData.pA2Q4, aWas.size()) == 0);

    // OnUniqueMonsterSpawned @00545b50 below level 0x6c -> A3Q5 TrackCouncilKill: tracking on, the
    // unit's GUID counted once.
    D2QuestDataStrc * pTemple = Quest(pGame, QUESTINT_TheBlackenedTemple);
    D2QuestDataA3Q5Strc * pA3Q5 = pTemple->pQuestSpecificData.pA3Q5;
    pTemple->bIsNotIntroduction = 1;
    pA3Q5->nCouncilKillCount = 0;
    pA3Q5->bCouncilTrackingActive = 0;
    Q::OnUniqueMonsterSpawned(pGame, pMonster);
    CHECK(pA3Q5->bCouncilTrackingActive);
    CHECK(pA3Q5->nCouncilKillCount == 1);
    CHECK(pA3Q5->anCouncilKillerGUIDs[0] == (int)pMonster->dwId);
    Q::OnUniqueMonsterSpawned(pGame, pMonster);
    CHECK(pA3Q5->nCouncilKillCount == 1);

    // CheckGoldenBirdDrop @00544e80 and OnGoldenBirdCouncilKilled @00544f20 act only in Act III: in
    // the Blood Moor the Golden Bird's block is untouched.
    D2QuestDataStrc * pBird = Quest(pGame, QUESTINT_TheGoldenBird);
    D2QuestDataA3Q4Strc * pA3Q4 = pBird->pQuestSpecificData.pA3Q4;
    pA3Q4->bCanDropBird = 1;
    pA3Q4->bBirdDropEnabled = 1;
    pA3Q4->bBossKillTracking = 1;
    pBird->bIsNotIntroduction = 1;
    Q::CheckGoldenBirdDrop(pGame, pMonster);
    CHECK(pA3Q4->bCanDropBird == 1);
    Q::AttachToUnitByQuestId(pGame, pMonster, QUESTINT_TheGoldenBird);
    Q::OnGoldenBirdCouncilKilled(pGame, pMonster);
    CHECK(pA3Q4->bBossKillTracking == 1);
    // A unit without a quest list returns at once.
    UNIT * pBare = MonsterNearWorld(pWorld, 0, -3);
    REQUIRE(pBare != nullptr);
    Q::OnGoldenBirdCouncilKilled(pGame, pBare);
    CHECK(pA3Q4->bBossKillTracking == 1);

    // NpcWantsInteract @00544590: a monster without MonStats interact answers 0 at once.
    TestPlayer tPlayer(0, "qfwInteract");
    REQUIRE(tPlayer.Ok());
    tPlayer.Drain();
    CHECK(Q::NpcWantsInteract(pGame, tPlayer.pUnit, pBare) == 0);
    CHECK(tPlayer.Drain().empty());

    // SpawnMonsterNearCoords @005459a0: a point outside the room is stepped diagonally inside before
    // the search; a class MonStats lacks fails every retry and gives null.
    D2DrlgRoomCoordsStrc tCoords;
    D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomCoordinates(pWorld->pRoom, &tCoords);
    UNIT * pStepped = Q::SpawnMonsterNearCoords(pGame, tCoords.nBackCornerGameX - 2, tCoords.nBackCornerGameY - 2, pWorld->pRoom, 1, 0);
    if (pStepped) {
        CHECK((pStepped->eUnitFlags & (UNITFLAG_ISRESURRECT | UNITFLAG_ISINIT)) == (UNITFLAG_ISRESURRECT | UNITFLAG_ISINIT));
    }
    CHECK(Q::SpawnMonsterNearCoords(pGame, pWorld->nX, pWorld->nY, pWorld->pRoom, 0, 0x7fff) == nullptr);

    // RemoveItemFromRoomAndDelete @005454e0: a ground item leaves the room and the game.
    UNIT * pItem = d2game_items::NewItem("hp1");
    REQUIRE(pItem != nullptr);
    D2Game::ITEMS::Items::Drop::DropItem(pGame, nullptr, pItem, pWorld->pRoom, pWorld->nX + 2, pWorld->nY + 2);
    const uint32_t nGuid = pItem->dwId;
    REQUIRE(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid) == pItem);
    Q::RemoveItemFromRoomAndDelete(pGame, pItem);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid) == nullptr);
}

TEST_CASE("quests: framework RemoveQuestItemFromPlayer takes an equipped item off its body location") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "qfwEquip");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    // sRemoveItemFromInventory @005440a0, the Equipment arm: TakeItemFromBodyLoc. The Amazon starts
    // with equipped items; the first one found by code is no longer worn afterwards.
    UNIT * pWorn = nullptr;
    for (UNIT * p = D2Common::INVENTORY::Inventory::GetFirstItem(tPlayer.pUnit->pInventory); p;
         p = D2Common::INVENTORY::Inventory::GetNextItem(p)) {
        if (UnitGetMode(p) == ITEM_MODE_INVBODY) {
            pWorn = p;
            break;
        }
    }
    REQUIRE(pWorn != nullptr);
    const uint32_t nCode = D2Common::ITEMS::Items::GetItemsTxtCode(pWorn);
    REQUIRE(D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, nCode) == pWorn);
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, nCode);
    UNIT * pAfter = D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, nCode);
    CHECK((pAfter == nullptr || UnitGetMode(pAfter) != ITEM_MODE_INVBODY));
}
