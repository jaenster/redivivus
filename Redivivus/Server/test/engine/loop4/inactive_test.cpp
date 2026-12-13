// Redivivus' own code, not recovered from any Blizzard binary.
//
// More of D2Game Unit/SUnitInactive: the save gates of sProcessDeadOrInactiveMonster (a lying corpse's
// room-seed roll, alignment, the merc flag, the resurrect flag), the NOXP/NOTC sentinel round trip,
// the town portal kept in the unit table while its room is away, removing object records and the
// item record sweep (FreeUnusedItems). All in the shared game's Blood Moor.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"

#include "Source/D2Common/D2Common.globals.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/D2SeedStrc.h"
#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Drlg/D2DrlgRoomCoordsStrc.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Items/Items/Drop.h"
#include "Source/D2Game/Unit/SUnitDmg.h"
#include "Source/D2Game/Unit/SUnitInactive.h"
#include "Source/D2Headers/D2UnitAccess.h"

#include <string.h>

#include <algorithm>

using namespace d2game_units;

namespace loop4_inactive {

namespace Inactive = D2Game::UNIT::SUnitInactive;
namespace SUnit = D2Game::UNIT::SUnit;

constexpr int kSkeleton = 0;  // monstats.txt row 0, skeleton1: monstats2 restore 1
constexpr int kCasket = 1;    // objects.txt row 1: Restore 1, RestoreVirgins 0
constexpr int kPortal = 0x3b; // objects.txt row 59, TownPortal: SaveOrFreeUnit keeps it (save_and_unlink)

D2UnitStrc * Find(int eType, uint32_t nGuid) {
    return SUnit::FindUnitFromTable(GetWorld()->pGame, (eD2UnitType)eType, nGuid);
}

int X(D2UnitStrc * p) {
    return D2Common::Units::GetXPosFromDynamicPathUnit(p);
}

int Y(D2UnitStrc * p) {
    return D2Common::Units::GetYPosFromDynamicPathUnit(p);
}

// The room's start subtile: the key a corpse record answers to in CheckDeadMonsterAtCoords.
void Corner(D2RoomStrc * pRoom, int * pX, int * pY) {
    D2DrlgRoomCoordsStrc tCoords;
    D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomCoordinates(pRoom, &tCoords);
    *pX = tCoords.dwXStart;
    *pY = tCoords.dwYStart;
}

// Act I's unit records of a type and class (objects, warps, players).
int UnitRecords(int eType, int nClass) {
    int n = 0;
    for (D2InactiveUnitListStrc * pList = GetWorld()->pGame->pInactiveUnitList[0]; pList; pList = pList->pNext) {
        for (D2InactiveUnitRecordStrc * p = pList->pInactiveUnits; p; p = p->pNext) {
            const int nType = p->eUnitType;
            const int nId = p->nClassId;
            n += nType == eType && nId == nClass;
        }
    }
    return n;
}

// Act I's item records.
int ItemRecords() {
    int n = 0;
    for (D2InactiveUnitListStrc * pList = GetWorld()->pGame->pInactiveUnitList[0]; pList; pList = pList->pNext) {
        for (D2InactiveItemRecordStrc * p = pList->pInactiveItems; p; p = p->pNext) {
            n++;
        }
    }
    return n;
}

// The D2 LCG (multiplier 0x6AC690C5, carry in the high word): the value one roll of {nLow, nHigh} gives.
uint32_t Roll(uint32_t nLow, uint32_t nHigh) {
    return (uint32_t)((uint64_t)nLow * 0x6ac690c5u + nHigh);
}

D2UnitStrc * Skeleton(int nDX, int nDY) {
    World * pWorld = GetWorld();
    return D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, kSkeleton, pWorld->nX + nDX, pWorld->nY + nDY, 1);
}

}  // namespace loop4_inactive

using namespace loop4_inactive;

TEST_CASE("loop4 inactive: a lying corpse is kept only when the room seed's roll divides by 3") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    // sProcessDeadOrInactiveMonster compares the mode with 12 (the player Kick value, monster mode
    // Dead): a corpse already lying there rolls the room seed and is saved only on roll % 3 == 0.
    // {1, 0} rolls 0x6AC690C5 (1791398085, divisible by 3); {1, 1} rolls one more, remainder 1.
    REQUIRE(Roll(1, 0) % 3 == 0);
    REQUIRE(Roll(1, 1) % 3 == 1);
    const uint32_t aHigh[2] = {0, 1};
    for (int i = 0; i < 2; i++) {
        CAPTURE(i);
        UnitScope tScope;
        ResetSeed(0x4c01 + i);
        D2UnitStrc * pMon = Skeleton(3, 3);
        REQUIRE(pMon != nullptr);
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMon);
        REQUIRE(pRoom != nullptr);
        int nCX = 0;
        int nCY = 0;
        Corner(pRoom, &nCX, &nCY);
        REQUIRE_FALSE(Inactive::CheckDeadMonsterAtCoords(pWorld->pGame, pRoom, nCX, nCY, kSkeleton));
        D2Common::Units::ChangeAnimMode(pMon, eD2MonsterAnimMode_ns::Dead);
        const D2SeedStrc tSeed = pRoom->sSeed;
        pRoom->sSeed.nSeedLow = 1;
        pRoom->sSeed.nSeedHigh = aHigh[i];
        Inactive::SaveOrFreeUnit(pWorld->pGame, pMon);
        // The roll is written back to the room's seed.
        CHECK((uint32_t)pRoom->sSeed.nSeedLow == Roll(1, aHigh[i]));
        CHECK((uint32_t)pRoom->sSeed.nSeedHigh == (uint32_t)(((uint64_t)1 * 0x6ac690c5u + aHigh[i]) >> 32));
        pRoom->sSeed = tSeed;
        // Kept: a corpse record (type flag 4) at the room's corner.
        CHECK(Inactive::CheckDeadMonsterAtCoords(pWorld->pGame, pRoom, nCX, nCY, kSkeleton) == (i == 0));
        Inactive::RoomInit(pWorld->pGame, pRoom);
    }
}

TEST_CASE("loop4 inactive: a dead monster of alignment 2 is not remembered") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    ResetSeed(0x4c11);
    D2UnitStrc * pMon = Skeleton(4, 3);
    REQUIRE(pMon != nullptr);
    const uint32_t nGuid = pMon->nUnitGUID;
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMon);
    const int32_t nAllies = pRoom->nAllies;
    // SetAlignment 2: the alignment stat list, and the room's ally count up by one (sOnAlignmentChanged).
    SUnit::SetAlignment(pMon, 2, 0);
    CHECK(D2Common::Stats::StatsEx::StatsGetAlignment(pMon) == 2);
    CHECK(pRoom->nAllies == nAllies + 1);
    D2Game::UNIT::SUnitDmg::KillMonster(pWorld->pGame, pMon, nullptr, 1);
    pMon = Find(UNIT_MONSTER, nGuid);
    REQUIRE(pMon != nullptr);
    Inactive::SaveOrFreeUnit(pWorld->pGame, pMon);
    pRoom->nAllies = nAllies;
    int nCX = 0;
    int nCY = 0;
    Corner(pRoom, &nCX, &nCY);
    CHECK_FALSE(Inactive::CheckDeadMonsterAtCoords(pWorld->pGame, pRoom, nCX, nCY, kSkeleton));
    Inactive::RoomInit(pWorld->pGame, pRoom);
    CHECK(Find(UNIT_MONSTER, nGuid) == nullptr);
}

TEST_CASE("loop4 inactive: a merc-flagged monster is freed, not saved") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    ResetSeed(0x4c21);
    D2UnitStrc * pMon = Skeleton(5, 3);
    REQUIRE(pMon != nullptr);
    const uint32_t nGuid = pMon->nUnitGUID;
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMon);
    // eUnitFlags bit 9 (UNITFLAG_ISMERC) clears bShouldSave even in a level that saves its monsters.
    pMon->eUnitFlags |= UNITFLAG_ISMERC;
    Inactive::SaveOrFreeUnit(pWorld->pGame, pMon);
    CHECK(Find(UNIT_MONSTER, nGuid) == nullptr);
    Inactive::RoomInit(pWorld->pGame, pRoom);
    CHECK(Find(UNIT_MONSTER, nGuid) == nullptr);
    CHECK(tScope.Added() == 0);
}

TEST_CASE("loop4 inactive: a resurrected monster is saved even in a level that saves none") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    int nX = 0;
    int nY = 0;
    D2RoomStrc * pTown = D2Common::DUNGEON::Dungeon::SpawnUnit(pWorld->pGame->pAct[0], LEVEL_RogueEncampment, 0, &nX, &nY, 1);
    REQUIRE(pTown != nullptr);
    UnitScope tScope;
    ResetSeed(0x4c31);
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pTown, kSkeleton, nX + 3, nY + 4, 1);
    REQUIRE(pMon != nullptr);
    const uint32_t nGuid = pMon->nUnitGUID;
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMon);
    // levels.txt Rogue Encampment SaveMonsters 0, but UNITFLAG_ISRESURRECT sets bShouldSave.
    pMon->eUnitFlags |= UNITFLAG_ISRESURRECT;
    Inactive::SaveOrFreeUnit(pWorld->pGame, pMon);
    CHECK(Find(UNIT_MONSTER, nGuid) == nullptr);
    Inactive::RoomInit(pWorld->pGame, pRoom);
    D2UnitStrc * pBack = Find(UNIT_MONSTER, nGuid);
    REQUIRE(pBack != nullptr);
    CHECK(pBack->nClassId == kSkeleton);
}

TEST_CASE("loop4 inactive: NOXP and NOTC survive the room going away") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    // sSaveMonsterStateToInactive: flag bit 26 (NOXP) or 17 (NOTC) stores the 0xDEADEAD sentinel as
    // the AI argument and ORs mask 1 or 2 into the second; sRestoreMonsterStateFromInactive sets the
    // flags again when it finds the sentinel.
    const uint32_t aFlags[3] = {UNITFLAG_NOXP, UNITFLAG_NOTC, UNITFLAG_NOXP | UNITFLAG_NOTC};
    for (int i = 0; i < 3; i++) {
        CAPTURE(i);
        UnitScope tScope;
        ResetSeed(0x4c41 + i);
        D2UnitStrc * pMon = Skeleton(3 + i, 5);
        REQUIRE(pMon != nullptr);
        const uint32_t nGuid = pMon->nUnitGUID;
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMon);
        pMon->eUnitFlags |= aFlags[i];
        Inactive::SaveOrFreeUnit(pWorld->pGame, pMon);
        REQUIRE(Find(UNIT_MONSTER, nGuid) == nullptr);
        Inactive::RoomInit(pWorld->pGame, pRoom);
        D2UnitStrc * pBack = Find(UNIT_MONSTER, nGuid);
        REQUIRE(pBack != nullptr);
        CHECK((pBack->eUnitFlags & (UNITFLAG_NOXP | UNITFLAG_NOTC)) == aFlags[i]);
    }
}

TEST_CASE("loop4 inactive: RemoveInactiveUnitByTypeAndId drops an object record of its class only") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    ResetSeed(0x4c51);
    D2UnitStrc * pObj = SUnit::SpawnUnitByType(pWorld->pGame, pWorld->pRoom, UNIT_OBJECT, kCasket, pWorld->nX + 7, pWorld->nY + 5, 0, 0);
    REQUIRE(pObj != nullptr);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pObj);
    const int nBefore = UnitRecords(UNIT_OBJECT, kCasket);
    Inactive::SaveOrFreeUnit(pWorld->pGame, pObj);
    REQUIRE(UnitRecords(UNIT_OBJECT, kCasket) == nBefore + 1);
    // Other class or other type: the walk finds nothing to free.
    Inactive::RemoveInactiveUnitByTypeAndId(pWorld->pGame, UNIT_OBJECT, kCasket + 1, 0);
    Inactive::RemoveInactiveUnitByTypeAndId(pWorld->pGame, UNIT_ITEM, kCasket, 0);
    CHECK(UnitRecords(UNIT_OBJECT, kCasket) == nBefore + 1);
    // Its own: one record of the class is unlinked and freed.
    Inactive::RemoveInactiveUnitByTypeAndId(pWorld->pGame, UNIT_OBJECT, kCasket, 0);
    CHECK(UnitRecords(UNIT_OBJECT, kCasket) == nBefore);
    Inactive::RoomInit(pWorld->pGame, pRoom);
}

TEST_CASE("loop4 inactive: FreeUnusedItems frees item records whose despawn frame has passed") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    uint32_t nTag = 0x20202020;
    memcpy(&nTag, "lsd", 3);
    const int32_t nClass = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nTag);
    REQUIRE(nClass >= 0);
    D2UnitStrc * pItem = D2Game::ITEMS::Items::Drop::CreateFromTemplate(nullptr, nClass, pWorld->pGame, 0, QUALITY_NORMAL, FALSE, FALSE, 10, 1, 0x4c61, 0x4c62);
    REQUIRE(pItem != nullptr);
    D2Game::ITEMS::Items::Drop::DropItem(pWorld->pGame, nullptr, pItem, pWorld->pRoom, pWorld->nX + 3, pWorld->nY + 6);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pItem);
    REQUIRE(pRoom != nullptr);
    const int32_t nDespawn = D2Game::ITEMS::Items::Drop::CalcDespawnTimer(pWorld->pGame, pItem);
    REQUIRE(nDespawn > (int32_t)pWorld->pGame->dwGameFrame);
    const int nBefore = ItemRecords();
    Inactive::SaveOrFreeUnit(pWorld->pGame, pItem);
    REQUIRE(ItemRecords() == nBefore + 1);
    const uint32_t nFrame = pWorld->pGame->dwGameFrame;
    // Up to and including the despawn frame the record stays (dwGameFrame > nDespawnTimer frees).
    pWorld->pGame->dwGameFrame = nDespawn;
    Inactive::FreeUnusedItems(pWorld->pGame, 0);
    CHECK(ItemRecords() == nBefore + 1);
    pWorld->pGame->dwGameFrame = nDespawn + 1;
    Inactive::FreeUnusedItems(pWorld->pGame, 0);
    CHECK(ItemRecords() <= nBefore);
    pWorld->pGame->dwGameFrame = nFrame;
    Inactive::RoomInit(pWorld->pGame, pRoom);
    CHECK(tScope.Added() == 0);
}

TEST_CASE("loop4 inactive: a town portal stays in the unit table while its room is away") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    ResetSeed(0x4c71);
    D2UnitStrc * pObj = SUnit::SpawnUnitByType(pWorld->pGame, pWorld->pRoom, UNIT_OBJECT, kPortal, pWorld->nX + 6, pWorld->nY + 6, 0, 0);
    REQUIRE(pObj != nullptr);
    const uint32_t nGuid = pObj->nUnitGUID;
    const int nX = X(pObj);
    const int nY = Y(pObj);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pObj);
    REQUIRE(pRoom != nullptr);
    pObj->pUnitData.pUnitDataObject->nShrineId = 3;
    // SaveOrFreeUnit, class 0x3b: save_and_unlink, UNITFLAGEX_HASBEENDELETED, a record with its GUID,
    // and the unit only leaves its room.
    Inactive::SaveOrFreeUnit(pWorld->pGame, pObj);
    REQUIRE(Find(UNIT_OBJECT, nGuid) == pObj);
    CHECK((pObj->eUnitFlagsEx & UNITFLAGEX_HASBEENDELETED) != 0);
    CHECK(D2Common::Units::UnitGetRoom(pObj) == nullptr);
    pObj->pUnitData.pUnitDataObject->nShrineId = 0;
    // RoomInit: the record's 0x100 flag finds the unit by GUID, relocates it into the room at the
    // saved place, sets UNITFLAG_INITSEEDSET and gives back the object's nShrineId.
    pObj->eUnitFlags &= ~UNITFLAG_INITSEEDSET;
    Inactive::RoomInit(pWorld->pGame, pRoom);
    CHECK(Find(UNIT_OBJECT, nGuid) == pObj);
    CHECK(D2Common::Units::UnitGetRoom(pObj) == pRoom);
    CHECK((pObj->eUnitFlags & UNITFLAG_INITSEEDSET) != 0);
    CHECK(pObj->pUnitData.pUnitDataObject->nShrineId == 3);
    CHECK(X(pObj) == nX);
    CHECK(Y(pObj) == nY);
}

TEST_CASE("loop4 inactive: a well refills by the frames its room was away") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    // objects.txt 130 Well: SubClass 0x20 (refills), not a shrine (bit 1), Restore 1, Parm0 750 frames
    // per stage, Parm2 1, so 2 stages (GetDoubledTxtSize) and mode = 2 - stage / Parm2.
    constexpr int kWell = 130;
    D2ObjectsTxt * pTxt = D2Common::DATATBLS::ObjectTbls::ObjectsGetLine(kWell);
    REQUIRE(pTxt != nullptr);
    REQUIRE((pTxt->SubClass & 0x21) == 0x20);
    REQUIRE(pTxt->Restore == 1);
    REQUIRE(pTxt->RestoreVirgins == 0);
    REQUIRE(pTxt->Parm[0] == 750);
    REQUIRE(pTxt->Parm[2] == 1);
    // Away 0 frames: stage 0, mode 2 and a refill event (type 2) per missing stage, 750 apart.
    // Away 750 frames: one stage refilled, mode 1, one event left.
    for (int nAway = 0; nAway < 2; nAway++) {
        CAPTURE(nAway);
        UnitScope tScope;
        ResetSeed(0x4c81 + nAway);
        D2UnitStrc * pObj = SUnit::SpawnUnitByType(pWorld->pGame, pWorld->pRoom, UNIT_OBJECT, kWell, pWorld->nX + 8, pWorld->nY + 8, 0, 0);
        REQUIRE(pObj != nullptr);
        const int nX = X(pObj);
        const int nY = Y(pObj);
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pObj);
        pObj->pUnitData.pUnitDataObject->nShrineId = 0;
        Inactive::SaveOrFreeUnit(pWorld->pGame, pObj);
        const uint32_t nFrame = pWorld->pGame->dwGameFrame;
        pWorld->pGame->dwGameFrame = nFrame + 750 * nAway;
        Inactive::RoomInit(pWorld->pGame, pRoom);
        D2UnitStrc * pBack = nullptr;
        for (D2UnitStrc * p = pRoom->pUnitList; p; p = p->pRoomNext) {
            if (p->eUnitType == UNIT_OBJECT && p->nClassId == kWell && X(p) == nX && Y(p) == nY) {
                pBack = p;
            }
        }
        REQUIRE(pBack != nullptr);
        CHECK((int)pBack->pUnitData.pUnitDataObject->nShrineId == nAway);
        CHECK((int)pBack->eAnimMode.eObjectMode == 2 - nAway);
        std::vector<int> tFrames;
        for (D2TimerStrc * t = SUnit::GetTimerList(pBack); t; t = t->pNextTimerOnUnit) {
            const int nType = t->nTimerType;
            if (nType == 2) {
                tFrames.push_back(t->nFrame);
            }
        }
        std::sort(tFrames.begin(), tFrames.end());
        const int nNow = (int)pWorld->pGame->dwGameFrame;
        REQUIRE(tFrames.size() == (size_t)(2 - nAway));
        for (size_t k = 0; k < tFrames.size(); k++) {
            CHECK(tFrames[k] == nNow + 750 * (int)(k + 1));
        }
        pWorld->pGame->dwGameFrame = nFrame;
    }
}
