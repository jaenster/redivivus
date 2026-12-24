// Redivivus' own code, not recovered from any Blizzard binary.
//
// The quest framework hooks in QUESTS.cpp the earlier framework cases leave open: CheckNearbyPrisoners,
// OnMonsterKilled's single-player killer, minion owner and superunique force rules, DispatchObjectEvent's
// Spider Forest marker, the Act II/V portal timers and its no-quest returns, the Golden Bird drop and
// council hooks in Act III, HandleClientQuestMessage's Tal Rasha tomb answer and Unknown2. Expected
// values are the branches of the 1.14d functions (QUESTS.cpp.map addresses).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_fw_fixture.h"

#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Ai/D2AiGeneralStrc.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Quests/A3Q4.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace quests3;
using d2game_quests_fw::SpyCalls;
using d2game_quests_fw::SpyHandler;
using d2game_quests_fw::OnEventList;
using D2GamePlayersTest::FindFramedPacket;

namespace {

namespace Units = D2Common::Units;

struct ActSpot {
    ROOM * pRoom = nullptr;
    int nX = 0;
    int nY = 0;
};

// A free spot in a room of eLevel, the act loaded first as a player entering it loads it.
ActSpot SpotIn(::SGAMEDATA * pGame, int nAct, eD2LevelId eLevel) {
    ActSpot t;
    D2Game::GAME::Level::EnsureDrlgActLoaded(pGame, (uint8_t)nAct);
    if (pGame->pAct[nAct]) {
        t.pRoom = D2Common::DUNGEON::Dungeon::SpawnUnit(pGame->pAct[nAct], eLevel, 0, &t.nX, &t.nY, 1);
    }
    return t;
}

uint32_t Mode(UNIT * p) {
    return UnitGetMode(p);
}

// Swaps a unit's class id for the scope (DispatchObjectEvent switches on UnitGetClass only).
struct ClassAs {
    UNIT * p;
    uint32_t n;
    ClassAs(UNIT * pUnit, uint32_t nClass) : p(pUnit), n(pUnit->nClassId) { p->nClassId = nClass; }
    ~ClassAs() { p->nClassId = n; }
};

// Hides a quest from the lookups for the scope (QuestScope restores the block either way).
struct Hidden {
    D2QuestDataStrc * p;
    eD2QuestsInternal n;
    explicit Hidden(D2QuestDataStrc * pQuest) : p(pQuest), n(pQuest->nQuestNoInternal) { p->nQuestNoInternal = (eD2QuestsInternal)77; }
    ~Hidden() { p->nQuestNoInternal = n; }
};

int RowWithHcIdx(int nHcIdx) {
    for (int i = 0; i < D2Common::ITEMS::Items::sgptDataTable->nTxtSuperUniquesSize; i++) {
        if (D2Common::ITEMS::Items::sgptDataTable->pTxtSuperUniques[i].hcIdx == nHcIdx) {
            return i;
        }
    }
    return -1;
}

}  // namespace

TEST_CASE("quests: QUESTS CheckNearbyPrisoners finds a dead 0x1b2 in the unit's room or the fallback's") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3fwPris");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    SpawnScope tSpawn(pGame);
    UNIT * pPrisoner = MonsterBeside(tPlayer, 0x1b2, 3, 3);
    REQUIRE(pPrisoner);

    // alive: the class matches but the mode is not Dead (12)
    CHECK(Q::CheckNearbyPrisoners(pGame, tPlayer.pUnit, nullptr) == 0);
    const uint32_t nWas = pPrisoner->eAnimMode.eMonsterMode;
    pPrisoner->eAnimMode.eMonsterMode = MMODE_DEAD;
    CHECK(Q::CheckNearbyPrisoners(pGame, tPlayer.pUnit, nullptr) == 1);
    // no unit in a multiplayer game: the fallback's room is searched
    const eD2HostGameType eType = pGame->nGameType;
    pGame->nGameType = (eD2HostGameType)0;
    CHECK(Q::CheckNearbyPrisoners(pGame, nullptr, tPlayer.pUnit) == 1);
    // single player: the first client's unit stands in before the fallback
    pGame->nGameType = SGAMETYPE_SINGLEPLAYER;
    SCLIENT * pFirst = D2Game::GAME::Clients::GetFirstClientOfGame(pGame);
    UNIT * pFirstUnit = pFirst ? D2Game::GAME::Clients::ClientGetControlUnit(pFirst, 0) : nullptr;
    if (pFirstUnit == tPlayer.pUnit) {
        CHECK(Q::CheckNearbyPrisoners(pGame, nullptr, nullptr) == 1);
    }
    pGame->nGameType = eType;
    // another class in Dead mode does not count
    {
        ClassAs tAs(pPrisoner, 0x1b1);
        CHECK(Q::CheckNearbyPrisoners(pGame, tPlayer.pUnit, nullptr) == 0);
    }
    pPrisoner->eAnimMode.eMonsterMode = nWas;
}

TEST_CASE("quests: QUESTS OnMonsterKilled resolves single-player and minion killers and forces quest superuniques") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "q3fwKill");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    SpawnScope tSpawn(pGame);
    D2QuestDataStrc * pDen = Quest(pGame, QUESTINT_DenOfEvil);
    pDen->sStateFunctions.pCallback[8] = SpyHandler;
    pDen->bIsActive = 1;
    UNIT * pVictim = MonsterBeside(tPlayer, MonsterUnitSkeleton1, 3, 3);
    UNIT * pMinion = MonsterBeside(tPlayer, MonsterUnitSkeleton1, -3, -3);
    REQUIRE((pVictim && pMinion));
    REQUIRE(Q::AttachToUnitByQuestId(pGame, pVictim, QUESTINT_DenOfEvil) == 1);

    // single player, no killer: pPlayer = the first client's control unit (00213930)
    const eD2HostGameType eType = pGame->nGameType;
    pGame->nGameType = SGAMETYPE_SINGLEPLAYER;
    SCLIENT * pFirst = D2Game::GAME::Clients::GetFirstClientOfGame(pGame);
    UNIT * pFirstUnit = pFirst ? D2Game::GAME::Clients::ClientGetControlUnit(pFirst, 0) : nullptr;
    SpyCalls().clear();
    Q::OnMonsterKilled(pGame, pVictim, nullptr);
    pGame->nGameType = eType;
    REQUIRE(SpyCalls().size() == 1);
    CHECK(SpyCalls()[0].pPlayer == pFirstUnit);
    CHECK(SpyCalls()[0].nEvent == 8);

    // a monster killer with a live AI and owner type 0 resolves to that player (GetOwnerData)
    D2AiGeneralStrc * pAi = pMinion->uTypeData.ptMonsterInfo->pAiGeneralOrClientFlags.pAiGeneral;
    REQUIRE(pAi);
    ::SGAMEDATA * pAiGameWas = pAi->pGame;
    const int nOwnerWas = pAi->nOwnerGUIDEx;
    const UNIT_TYPE eOwnerTypeWas = pAi->eOwnerTypeEx;
    pAi->pGame = pGame;
    pAi->nOwnerGUIDEx = (int)UnitGetId(tPlayer.pUnit);
    pAi->eOwnerTypeEx = UNIT_PLAYER;
    SpyCalls().clear();
    Q::OnMonsterKilled(pGame, pVictim, pMinion);
    REQUIRE(SpyCalls().size() == 1);
    CHECK(SpyCalls()[0].pPlayer == tPlayer.pUnit);
    // owner type 1: no player
    pAi->eOwnerTypeEx = UNIT_MONSTER;
    SpyCalls().clear();
    Q::OnMonsterKilled(pGame, pVictim, pMinion);
    REQUIRE(SpyCalls().size() == 1);
    CHECK(SpyCalls()[0].pPlayer == nullptr);
    pAi->pGame = pAiGameWas;
    pAi->nOwnerGUIDEx = nOwnerWas;
    pAi->eOwnerTypeEx = eOwnerTypeWas;

    // superunique with hcIdx 0x1a forces the event past an inactive quest; hcIdx 0 does not
    D2UnitDataMonsterStrc * pData = pVictim->uTypeData.ptMonsterInfo;
    const uint16_t nTypeWas = pData->eMonsterType;
    const int16_t nBossWas = pData->nBossNo;
    const int nForced = RowWithHcIdx(0x1a);
    const int nPlain = RowWithHcIdx(0);
    REQUIRE((nForced >= 0 && nPlain >= 0));
    pDen->bIsActive = 0;
    pData->eMonsterType = (uint16_t)(nTypeWas | 2);
    pData->nBossNo = (int16_t)nForced;
    SpyCalls().clear();
    Q::OnMonsterKilled(pGame, pVictim, tPlayer.pUnit);
    CHECK(SpyCalls().size() == 1);
    pData->nBossNo = (int16_t)nPlain;
    SpyCalls().clear();
    Q::OnMonsterKilled(pGame, pVictim, tPlayer.pUnit);
    CHECK(SpyCalls().empty());
    pData->eMonsterType = nTypeWas;
    pData->nBossNo = nBossWas;
    // class 0xf2 (Mephisto) is forced too
    {
        ClassAs tAs(pVictim, 0xf2);
        SpyCalls().clear();
        Q::OnMonsterKilled(pGame, pVictim, tPlayer.pUnit);
        CHECK(SpyCalls().size() == 1);
    }
}

TEST_CASE("quests: QUESTS DispatchObjectEvent wakes the Spider Forest marker with its monster") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3fwMark");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    ActSpot t = SpotIn(pGame, 2, LEVEL_SpiderForest);
    REQUIRE(t.pRoom);
    SpawnScope tSpawn(pGame);
    ScopedUnit tMarker(pGame, t.pRoom, UNIT_OBJECT, 0x83, t.nX, t.nY);
    REQUIRE(tMarker.Get());
    Units::ChangeAnimMode(tMarker.Get(), OBJECT_MODE_OPERATING);

    Q::DispatchObjectEvent(pGame, tMarker.Get());
    // mode 1 -> 2, then SpawnMonsterAtUnit(pGame, pObject, 0x12d, ...) in Spider Forest
    CHECK(Mode(tMarker.Get()) == OBJECT_MODE_OPENED);
    CHECK(tSpawn.AddedOfClass(UNIT_MONSTER, 0x12d) == 1);
}

TEST_CASE("quests: QUESTS DispatchObjectEvent runs the Act II prisoner and Harrogath Anya portal timers") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3fwPort");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    SpawnScope tSpawn(pGame);

    // Act II: not Act I, not Harrogath and below 0x71 -> A5Q2::PrisonerTimerCallback
    ActSpot tLut = SpotIn(pGame, 1, LEVEL_LutGholein);
    REQUIRE(tLut.pRoom);
    ScopedUnit tPortal(pGame, tLut.pRoom, UNIT_OBJECT, 0xbd, tLut.nX, tLut.nY);
    REQUIRE(tPortal.Get());
    D2QuestDataStrc * pRescue = Quest(pGame, QUESTINT_RescueOnMountArreat);
    REQUIRE(pRescue);
    pRescue->pQuestSpecificData.pA5Q2->anBarricadePortalGUID[0] = (int32_t)tPortal.Guid();
    Units::ChangeAnimMode(tPortal.Get(), OBJECT_MODE_OPERATING);
    Q::DispatchObjectEvent(pGame, tPortal.Get());
    CHECK(Mode(tPortal.Get()) == OBJECT_MODE_OPENED);  // a listed portal in Neutral (1) walks (2)
    // with the Rescue quest gone nothing happens
    {
        Hidden tHide(pRescue);
        Units::ChangeAnimMode(tPortal.Get(), OBJECT_MODE_OPERATING);
        Q::DispatchObjectEvent(pGame, tPortal.Get());
        CHECK(Mode(tPortal.Get()) == OBJECT_MODE_OPERATING);
    }

    // Harrogath -> A5Q3::AnyaTimerCallback: Neutral (1) -> Walk (2)
    ActSpot tHarro = SpotIn(pGame, 4, LEVEL_Harrogath);
    REQUIRE(tHarro.pRoom);
    ScopedUnit tAnya(pGame, tHarro.pRoom, UNIT_OBJECT, 0xbd, tHarro.nX, tHarro.nY);
    REQUIRE(tAnya.Get());
    Units::ChangeAnimMode(tAnya.Get(), OBJECT_MODE_OPERATING);
    Q::DispatchObjectEvent(pGame, tAnya.Get());
    CHECK(Mode(tAnya.Get()) == OBJECT_MODE_OPENED);
    {
        Hidden tHide(Quest(pGame, QUESTINT_PrisonOfIce));
        Units::ChangeAnimMode(tAnya.Get(), OBJECT_MODE_OPERATING);
        Q::DispatchObjectEvent(pGame, tAnya.Get());
        CHECK(Mode(tAnya.Get()) == OBJECT_MODE_OPERATING);
    }
}

TEST_CASE("quests: QUESTS DispatchObjectEvent does nothing when the object's quest is not in the game") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3fwNoQ");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    SpawnScope tSpawn(pGame);
    ScopedUnit tObject(tPlayer, 0xbd, 3, 3);
    REQUIRE(tObject.Get());
    static const eD2QuestsInternal kHide[] = {QUESTINT_TheArcaneSanctuary, QUESTINT_TheSearchForCain, QUESTINT_TheGuardian,
                                              QUESTINT_KhalimsWill, QUESTINT_HellsForge, QUESTINT_RiteOfPassage};
    std::vector<Hidden *> aHidden;
    for (eD2QuestsInternal n : kHide) {
        D2QuestDataStrc * p = Quest(pGame, n);
        REQUIRE(p);
        aHidden.push_back(new Hidden(p));
    }
    // each class's quest lookup fails: the object is left as it was and nothing spawns
    static const uint32_t kClasses[] = {0x7a, 0xbd, 0x10c, 0x155, 0x16f, 0x178, 0x1da, 0x1db, 0x1dc};
    for (uint32_t nClass : kClasses) {
        Units::ChangeAnimMode(tObject.Get(), OBJECT_MODE_OPERATING);
        ClassAs tAs(tObject.Get(), nClass);
        Q::DispatchObjectEvent(pGame, tObject.Get());
        CHECK(Mode(tObject.Get()) == OBJECT_MODE_OPERATING);
    }
    for (Hidden * p : aHidden) {
        delete p;
    }
    CHECK(tSpawn.Added(UNIT_MONSTER).empty());
    CHECK(tSpawn.Added(UNIT_ITEM).empty());
}

TEST_CASE("quests: QUESTS the Golden Bird drop arms on an Act III kill and the council kill confirms it") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3fwBird");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    ActSpot t = SpotIn(pGame, 2, LEVEL_SpiderForest);
    REQUIRE(t.pRoom);
    SpawnScope tSpawn(pGame);
    UNIT * pMonster = Q::SpawnMonsterNearCoords(pGame, t.nX, t.nY, t.pRoom, 0, MonsterUnitSkeleton1);
    REQUIRE(pMonster);
    D2QuestDataStrc * pBird = Quest(pGame, QUESTINT_TheGoldenBird);
    D2QuestDataStrc * pBlade = Quest(pGame, QUESTINT_BladeOfTheOldReligion);
    REQUIRE((pBird && pBlade));
    D2QuestDataA3Q4Strc * pData = pBird->pQuestSpecificData.pA3Q4;
    pBird->bInThisGame = 1;
    pData->bBirdDropEnabled = 1;
    pData->bCanDropBird = 1;
    pData->bBossKillTracking = false;
    pBlade->pQuestSpecificData.pA3Q3->nBladeGivenFlag = 0;

    Q::CheckGoldenBirdDrop(pGame, pMonster);
    // CheckGoldenBirdDropConditions: attach, handler 8, arm tracking, record the unit
    CHECK(OnEventList(pMonster, pBird));
    CHECK(pBird->sStateFunctions.pCallback[8] == D2Game::Quests::QUESTS::A3Q4::MonsterKilledCallback);
    CHECK(pData->bCanDropBird == 0);
    CHECK(pData->bBossKillTracking == true);
    CHECK(pData->nBirdKillerGUID == (int32_t)UnitGetId(pMonster));

    // the council hook needs the quest active (0x2158ed)
    pBird->bIsActive = 0;
    Q::OnGoldenBirdCouncilKilled(pGame, pMonster);
    CHECK(pData->bCanDropBird == 0);
    pBird->bIsActive = 1;
    Q::OnGoldenBirdCouncilKilled(pGame, pMonster);
    CHECK(pData->bBossKillTracking == false);
    CHECK(pData->bCanDropBird == 1);

    // an Act I unit never reaches the bird
    UNIT * pTown = MonsterBeside(tPlayer, MonsterUnitSkeleton1, 3, 3);
    REQUIRE(pTown);
    Q::CheckGoldenBirdDrop(pGame, pTown);
    CHECK_FALSE(OnEventList(pTown, pBird));
}

TEST_CASE("quests: QUESTS HandleClientQuestMessage answers the stone order for a held deciphered scroll") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3fwStone");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    CHECK(Q::Unknown2(tPlayer.pUnit) == 0);  // a new character carries no quest item
    UNIT * pItem = GiveItem(tPlayer, Code4('b', 'k', 'd', ' '));
    REQUIRE(pItem);
    // Unknown2: 1 when a carried item's ItemsTxt dwBitfield1 has bit 1 (the table decides for 'bkd ')
    CHECK(Q::Unknown2(tPlayer.pUnit) == (D2Common::ITEMS::Items::GetBitFieldAnd0x02(pItem->nClassId) ? 1u : 0u));
    tPlayer.Drain();

    // 'bkd ' -> A1Q4::SendStonesOrderToClient: 0x50, type 4, five stone indices (stone class - 0x11)
    Q::HandleClientQuestMessage(pGame, tPlayer.pUnit, UnitGetId(pItem));
    const std::vector<uint8_t> aPacket = FindFramedPacket(tPlayer.Drain(), 0x50, 15);
    REQUIRE(aPacket.size() == 15);
    CHECK(D2GamePlayersTest::ReadU16(&aPacket[1]) == 4);
    int nSeen = 0;
    for (int i = 0; i < 5; i++) {
        const int n = D2GamePlayersTest::ReadU16(&aPacket[3 + 2 * i]);
        REQUIRE(n < 5);
        nSeen |= 1 << n;
    }
    CHECK(nSeen == 0x1f);  // an order of the five stones: each once
    // an unknown GUID: nothing
    Q::HandleClientQuestMessage(pGame, tPlayer.pUnit, 0x7ffffff0);
    CHECK(FindFramedPacket(tPlayer.Drain(), 0x50, 15).empty());
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, Code4('b', 'k', 'd', ' '));
    // another held item (not 'bkd ', not 'trs '): nothing
    UNIT * pOther = GiveItem(tPlayer, Code4('b', 'k', 's', ' '));
    REQUIRE(pOther);
    Q::HandleClientQuestMessage(pGame, tPlayer.pUnit, UnitGetId(pOther));
    CHECK(FindFramedPacket(tPlayer.Drain(), 0x50, 15).empty());
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, Code4('b', 'k', 's', ' '));
}
