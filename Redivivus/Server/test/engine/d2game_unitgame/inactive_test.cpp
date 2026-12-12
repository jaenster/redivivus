// Redivivus' own code, not recovered from any Blizzard binary.
//
// Inactive units (D2Game Unit/SUnitInactive): a room's units saved as it leaves play (SaveOrFreeUnit)
// and brought back when it returns (RoomInit), in the shared game's Blood Moor.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"

#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Game/Items/Items/Drop.h"
#include "Source/D2Game/Monster/Monsters.h"
#include "Source/D2Game/Unit/SUnitDmg.h"
#include "Source/D2Game/Unit/SUnitInactive.h"
#include "Source/D2Headers/D2UnitAccess.h"

using namespace d2game_units;

namespace unitgame_inactive {

namespace Inactive = D2Game::UNIT::SUnitInactive;
namespace SUnit = D2Game::UNIT::SUnit;

constexpr int kSkeleton = 0;  // monstats.txt row 0, skeleton1: monstats2 restore 1
constexpr int kCasket = 1;    // objects.txt row 1: Restore 1, RestoreVirgins 0
constexpr int kChest = 5;     // objects.txt row 5: Restore 1, RestoreVirgins 1

D2UnitStrc * Monster(uint32_t nGuid) {
    return SUnit::FindUnitFromTable(GetWorld()->pGame, UNIT_MONSTER, nGuid);
}

int X(D2UnitStrc * p) {
    return D2Common::Units::GetXPosFromDynamicPathUnit(p);
}

int Y(D2UnitStrc * p) {
    return D2Common::Units::GetYPosFromDynamicPathUnit(p);
}

// The units of a type standing in a room, of one class.
std::vector<D2UnitStrc *> InRoom(D2RoomStrc * pRoom, int eType, int nClass) {
    std::vector<D2UnitStrc *> t;
    for (D2UnitStrc * p = pRoom->pUnitList; p; p = p->pRoomNext) {
        if ((int)p->eUnitType == eType && p->nClassId == nClass) {
            t.push_back(p);
        }
    }
    return t;
}

}  // namespace unitgame_inactive

using namespace unitgame_inactive;

TEST_CASE("unitgame: the Blood Moor saves its monsters and skeletons may be restored") {
    UNITS_TEST_REQUIRE_WORLD();
    // levels.txt: Blood Moor (2) SaveMonsters 1, Rogue Encampment (1) 0; monstats2.txt skeleton1 restore 1.
    CHECK(D2Common::Drlg::LevelDefsGetSaveMonsters(LEVEL_BloodMoor) == 1);
    CHECK(D2Common::Drlg::LevelDefsGetSaveMonsters(LEVEL_RogueEncampment) == 0);
}

TEST_CASE("unitgame: a live monster saved with its room returns with its GUID, place and life") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    REQUIRE(pWorld->eLevel == LEVEL_BloodMoor);
    UnitScope tScope;
    ResetSeed(0x51a1);
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, kSkeleton, pWorld->nX + 3, pWorld->nY + 2, 1);
    REQUIRE(pMon != nullptr);
    const uint32_t nGuid = pMon->nUnitGUID;
    const int nX = X(pMon);
    const int nY = Y(pMon);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMon);
    REQUIRE(pRoom != nullptr);
    const int32_t nMaxHp = Stat(pMon, UNITSTAT_maxhp);
    const int32_t nHp = nMaxHp / 2 & ~0xff;
    D2Common::Stats::StatsEx::SetUnitStat(pMon, UNITSTAT_hitpoints, nHp, 0);

    Inactive::SaveOrFreeUnit(pWorld->pGame, pMon);
    CHECK(Monster(nGuid) == nullptr);
    // Alive, so no corpse is remembered there.
    CHECK_FALSE(Inactive::CheckDeadMonsterAtCoords(pWorld->pGame, pRoom, nX, nY, kSkeleton));

    Inactive::RoomInit(pWorld->pGame, pRoom);
    D2UnitStrc * pBack = Monster(nGuid);
    REQUIRE(pBack != nullptr);
    CHECK(pBack->nClassId == kSkeleton);
    CHECK(X(pBack) == nX);
    CHECK(Y(pBack) == nY);
    // sRoomInitMonsters: fewer than 7500 frames away keeps the saved life, and the unit is marked
    // resurrected and initialised.
    CHECK(Stat(pBack, UNITSTAT_maxhp) == nMaxHp);
    CHECK(Stat(pBack, UNITSTAT_hitpoints) == nHp);
    CHECK((pBack->eUnitFlags & UNITFLAG_ISRESURRECT) != 0);
    CHECK(pBack->eAnimMode.eMonsterMode != eD2MonsterAnimMode_ns::Dead);

    // The room's record is consumed: a second RoomInit brings no second copy.
    tScope.FreeAdded();
    Inactive::RoomInit(pWorld->pGame, pRoom);
    CHECK(Monster(nGuid) == nullptr);
}

TEST_CASE("unitgame: a monster away for 7500 frames comes back at full life") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    ResetSeed(0x51a2);
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, kSkeleton, pWorld->nX + 3, pWorld->nY + 3, 1);
    REQUIRE(pMon != nullptr);
    const uint32_t nGuid = pMon->nUnitGUID;
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMon);
    const int32_t nMaxHp = Stat(pMon, UNITSTAT_maxhp);
    D2Common::Stats::StatsEx::SetUnitStat(pMon, UNITSTAT_hitpoints, 0x100, 0);
    Inactive::SaveOrFreeUnit(pWorld->pGame, pMon);

    const uint32_t nFrame = pWorld->pGame->dwGameFrame;
    pWorld->pGame->dwGameFrame = nFrame + 7500;
    Inactive::RoomInit(pWorld->pGame, pRoom);
    pWorld->pGame->dwGameFrame = nFrame;
    D2UnitStrc * pBack = Monster(nGuid);
    REQUIRE(pBack != nullptr);
    CHECK(Stat(pBack, UNITSTAT_hitpoints) == nMaxHp);
}

TEST_CASE("unitgame: a killed monster is remembered as a corpse and comes back dead") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    ResetSeed(0x51a3);
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, kSkeleton, pWorld->nX + 4, pWorld->nY + 2, 1);
    REQUIRE(pMon != nullptr);
    const uint32_t nGuid = pMon->nUnitGUID;
    const int nX = X(pMon);
    const int nY = Y(pMon);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMon);
    CHECK_FALSE(Inactive::CheckDeadMonsterAtCoords(pWorld->pGame, pRoom, nX, nY, kSkeleton));

    D2Game::UNIT::SUnitDmg::KillMonster(pWorld->pGame, pMon, nullptr, 1);
    pMon = Monster(nGuid);
    REQUIRE(pMon != nullptr);
    CHECK(pMon->eAnimMode.eMonsterMode == eD2MonsterAnimMode_ns::Death);
    // CheckDeadMonsterAtCoords finds the live corpse first ...
    CHECK(Inactive::CheckDeadMonsterAtCoords(pWorld->pGame, pRoom, nX, nY, kSkeleton));
    CHECK_FALSE(Inactive::CheckDeadMonsterAtCoords(pWorld->pGame, pRoom, nX, nY, kSkeleton + 1));
    // ... killing a dead monster again does nothing (KillMonster returns on Death).
    D2Game::UNIT::SUnitDmg::KillMonster(pWorld->pGame, pMon, nullptr, 1);
    CHECK(pMon->eAnimMode.eMonsterMode == eD2MonsterAnimMode_ns::Death);

    Inactive::SaveOrFreeUnit(pWorld->pGame, pMon);
    CHECK(Monster(nGuid) == nullptr);
    // ... and then the inactive record, whose type flag 4 marks a corpse. The bucket is looked up with
    // the position itself as the key (005429b0: x in EBX, y pushed, into 00541d20), while buckets are
    // keyed by the room's start subtile: the record answers at the room's corner, not at the corpse.
    D2DrlgRoomCoordsStrc tCoords;
    D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomCoordinates(pRoom, &tCoords);
    if (nX != tCoords.dwXStart || nY != tCoords.dwYStart) {
        CHECK_FALSE(Inactive::CheckDeadMonsterAtCoords(pWorld->pGame, pRoom, nX, nY, kSkeleton));
    }
    CHECK(Inactive::CheckDeadMonsterAtCoords(pWorld->pGame, pRoom, tCoords.dwXStart, tCoords.dwYStart, kSkeleton));
    CHECK_FALSE(Inactive::CheckDeadMonsterAtCoords(pWorld->pGame, pRoom, tCoords.dwXStart, tCoords.dwYStart, kSkeleton + 1));

    Inactive::RoomInit(pWorld->pGame, pRoom);
    D2UnitStrc * pBack = Monster(nGuid);
    REQUIRE(pBack != nullptr);
    CHECK(pBack->eAnimMode.eMonsterMode == eD2MonsterAnimMode_ns::Dead);
    tScope.FreeAdded();
    CHECK_FALSE(Inactive::CheckDeadMonsterAtCoords(pWorld->pGame, pRoom, tCoords.dwXStart, tCoords.dwYStart, kSkeleton));
}

TEST_CASE("unitgame: a monster of a level that saves none is not remembered") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    int nX = 0;
    int nY = 0;
    D2RoomStrc * pTown = D2Common::DUNGEON::Dungeon::SpawnUnit(pWorld->pGame->pAct[0], LEVEL_RogueEncampment, 0, &nX, &nY, 1);
    REQUIRE(pTown != nullptr);
    UnitScope tScope;
    ResetSeed(0x51a4);
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pTown, kSkeleton, nX + 3, nY + 3, 1);
    REQUIRE(pMon != nullptr);
    const uint32_t nGuid = pMon->nUnitGUID;
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMon);
    Inactive::SaveOrFreeUnit(pWorld->pGame, pMon);
    CHECK(Monster(nGuid) == nullptr);
    Inactive::RoomInit(pWorld->pGame, pRoom);
    CHECK(Monster(nGuid) == nullptr);
    CHECK(tScope.Added() == 0);
}

TEST_CASE("unitgame: RemoveInactiveUnitByTypeAndId drops a saved monster before its room returns") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    ResetSeed(0x51a5);
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, kSkeleton, pWorld->nX + 2, pWorld->nY + 4, 1);
    REQUIRE(pMon != nullptr);
    const uint32_t nGuid = pMon->nUnitGUID;
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMon);
    Inactive::SaveOrFreeUnit(pWorld->pGame, pMon);
    // Another class id leaves it; its own class id (act 0) removes it.
    Inactive::RemoveInactiveUnitByTypeAndId(pWorld->pGame, UNIT_MONSTER, kSkeleton + 1, 0);
    Inactive::RemoveInactiveUnitByTypeAndId(pWorld->pGame, UNIT_MONSTER, kSkeleton, 0);
    Inactive::RoomInit(pWorld->pGame, pRoom);
    CHECK(Monster(nGuid) == nullptr);
}

TEST_CASE("unitgame: a casket saved with its room is spawned again at its place") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    D2ObjectsTxt * pTxt = D2Common::DATATBLS::ObjectTbls::ObjectsGetLine(kCasket);
    REQUIRE(pTxt != nullptr);
    CHECK(pTxt->Restore == 1);
    CHECK(pTxt->RestoreVirgins == 0);
    UnitScope tScope;
    ResetSeed(0x51b1);
    D2UnitStrc * pObj = SUnit::SpawnUnitByType(pWorld->pGame, pWorld->pRoom, UNIT_OBJECT, kCasket, pWorld->nX + 5, pWorld->nY + 5, 0, 0);
    REQUIRE(pObj != nullptr);
    const uint32_t nGuid = pObj->nUnitGUID;
    const int nX = X(pObj);
    const int nY = Y(pObj);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pObj);
    const size_t nBefore = InRoom(pRoom, UNIT_OBJECT, kCasket).size();

    Inactive::SaveOrFreeUnit(pWorld->pGame, pObj);
    CHECK(SUnit::FindUnitFromTable(pWorld->pGame, UNIT_OBJECT, nGuid) == nullptr);
    CHECK(InRoom(pRoom, UNIT_OBJECT, kCasket).size() == nBefore - 1);

    Inactive::RoomInit(pWorld->pGame, pRoom);
    std::vector<D2UnitStrc *> tAfter = InRoom(pRoom, UNIT_OBJECT, kCasket);
    CHECK(tAfter.size() == nBefore);
    bool bAtPlace = false;
    for (D2UnitStrc * p : tAfter) {
        bAtPlace = bAtPlace || (X(p) == nX && Y(p) == nY);
    }
    CHECK(bAtPlace);
}

TEST_CASE("unitgame: a chest is restored only while unopened (RestoreVirgins)") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    D2ObjectsTxt * pTxt = D2Common::DATATBLS::ObjectTbls::ObjectsGetLine(kChest);
    REQUIRE(pTxt != nullptr);
    CHECK(pTxt->RestoreVirgins == 1);
    for (int nOpened = 0; nOpened < 2; nOpened++) {
        CAPTURE(nOpened);
        UnitScope tScope;
        ResetSeed(0x51b2 + nOpened);
        D2UnitStrc * pObj = SUnit::SpawnUnitByType(pWorld->pGame, pWorld->pRoom, UNIT_OBJECT, kChest, pWorld->nX + 6, pWorld->nY + 2, 0, 0);
        REQUIRE(pObj != nullptr);
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pObj);
        const size_t nBefore = InRoom(pRoom, UNIT_OBJECT, kChest).size();
        if (nOpened) {
            // objmode 2, opened (objects.txt Mode2 1 for the chest).
            D2Common::Units::ChangeAnimMode(pObj, 2);
        }
        Inactive::SaveOrFreeUnit(pWorld->pGame, pObj);
        Inactive::RoomInit(pWorld->pGame, pRoom);
        CHECK(InRoom(pRoom, UNIT_OBJECT, kChest).size() == (nOpened ? nBefore - 1 : nBefore));
    }
}

// May fail on 64-bit: sSerializeAndDeactivateItem copies nItemDataSize + 0xf bytes into the record, the
// 32-bit header (0xe) plus one; with 8-byte pointers the header is 0x12, the copy drops the last three
// bytes of the item and LoadFromSaveData then refuses it, so the item never comes back.
TEST_CASE("unitgame: a ground item saved with its room comes back with its class, quality and seed" * doctest::may_fail()) {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    uint32_t nTag = 0x20202020;
    memcpy(&nTag, "lsd", 3);
    const int32_t nClass = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nTag);
    REQUIRE(nClass >= 0);
    D2UnitStrc * pItem = D2Game::ITEMS::Items::Drop::CreateFromTemplate(nullptr, nClass, pWorld->pGame, 0, QUALITY_SUPERIOR, FALSE, FALSE, 20, 1, 0x2468, 0x1357);
    REQUIRE(pItem != nullptr);
    D2Game::ITEMS::Items::Drop::DropItem(pWorld->pGame, nullptr, pItem, pWorld->pRoom, pWorld->nX + 2, pWorld->nY + 2);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pItem);
    REQUIRE(pRoom != nullptr);
    const uint32_t nGuid = pItem->nUnitGUID;
    const uint32_t nSeed = D2Common::ITEMS::Items::GetModSeed(pItem);
    const int32_t nLevel = pItem->pUnitData.pUnitDataItem->nItemLevel;
    const size_t nBefore = InRoom(pRoom, UNIT_ITEM, nClass).size();

    Inactive::SaveOrFreeUnit(pWorld->pGame, pItem);
    CHECK(SUnit::FindUnitFromTable(pWorld->pGame, UNIT_ITEM, nGuid) == nullptr);
    CHECK(InRoom(pRoom, UNIT_ITEM, nClass).size() == nBefore - 1);

    Inactive::RoomInit(pWorld->pGame, pRoom);
    std::vector<D2UnitStrc *> tAfter = InRoom(pRoom, UNIT_ITEM, nClass);
    REQUIRE(tAfter.size() == nBefore);
    bool bSame = false;
    for (D2UnitStrc * p : tAfter) {
        bSame = bSame || (D2Common::ITEMS::Items::GetModSeed(p) == nSeed && p->pUnitData.pUnitDataItem->nItemLevel == nLevel &&
                          D2Common::ITEMS::Items::GetItemQuality(p) == QUALITY_SUPERIOR);
    }
    CHECK(bSame);
}

TEST_CASE("unitgame: FreeAllInactiveLists forgets every saved unit") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    ResetSeed(0x51c1);
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, kSkeleton, pWorld->nX + 1, pWorld->nY + 4, 1);
    D2UnitStrc * pObj = SUnit::SpawnUnitByType(pWorld->pGame, pWorld->pRoom, UNIT_OBJECT, kCasket, pWorld->nX + 6, pWorld->nY + 6, 0, 0);
    REQUIRE(pMon != nullptr);
    REQUIRE(pObj != nullptr);
    const uint32_t nGuid = pMon->nUnitGUID;
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMon);
    D2RoomStrc * pObjRoom = D2Common::Units::UnitGetRoom(pObj);
    const size_t nCaskets = InRoom(pObjRoom, UNIT_OBJECT, kCasket).size();
    Inactive::SaveOrFreeUnit(pWorld->pGame, pMon);
    Inactive::SaveOrFreeUnit(pWorld->pGame, pObj);
    CHECK(pWorld->pGame->pInactiveUnitList[0] != nullptr);
    Inactive::FreeAllInactiveLists(pWorld->pGame);
    for (int i = 0; i < 5; i++) {
        pWorld->pGame->pInactiveUnitList[i] = nullptr;
    }
    Inactive::RoomInit(pWorld->pGame, pRoom);
    Inactive::RoomInit(pWorld->pGame, pObjRoom);
    CHECK(Monster(nGuid) == nullptr);
    CHECK(InRoom(pObjRoom, UNIT_OBJECT, kCasket).size() == nCaskets - 1);
}

TEST_CASE("unitgame: a champion comes back a champion with its name seed") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    ResetSeed(0x51d1);
    uint8_t aMods[9] = {};
    // monstats.txt 19, fallen1; monstats2 restore 1.
    D2UnitStrc * pMon = D2Game::Monsters::SpawnMonster(pWorld->pGame, pWorld->pRoom, pWorld->nX + 3, pWorld->nY + 1, 19, -1, 0x4321, 1, 0, -1, (char *)aMods);
    REQUIRE(pMon != nullptr);
    const uint32_t nGuid = pMon->nUnitGUID;
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMon);
    const uint16_t eType = pMon->pUnitData.pUnitDataMonster->eMonsterType;
    REQUIRE((eType & 0x04) != 0);
    Inactive::SaveOrFreeUnit(pWorld->pGame, pMon);
    CHECK(Monster(nGuid) == nullptr);
    Inactive::RoomInit(pWorld->pGame, pRoom);
    D2UnitStrc * pBack = Monster(nGuid);
    REQUIRE(pBack != nullptr);
    CHECK(pBack->nClassId == 19);
    CHECK((pBack->pUnitData.pUnitDataMonster->eMonsterType & 0x04) != 0);
    CHECK(D2Game::Monsters::GetNameSeed(pBack) == 0x4321);
}

TEST_CASE("unitgame: Bishibosh comes back with his superuniques.txt modifiers") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    uint8_t aFlags[64];
    memcpy(aFlags, pWorld->pGame->nBossFlagList, sizeof(aFlags));
    {
        UnitScope tScope;
        ResetSeed(0x51d2);
        // superuniques.txt row 0: fallenshaman1 (58), Mod1 8, Mod2 9.
        D2UnitStrc * pBoss = D2Game::Monsters::SpawnUniqueMonster(pWorld->pGame, pWorld->pRoom, pWorld->nX, pWorld->nY, 0);
        REQUIRE(pBoss != nullptr);
        const uint32_t nGuid = pBoss->nUnitGUID;
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pBoss);
        Inactive::SaveOrFreeUnit(pWorld->pGame, pBoss);
        CHECK(Monster(nGuid) == nullptr);
        Inactive::RoomInit(pWorld->pGame, pRoom);
        D2UnitStrc * pBack = Monster(nGuid);
        REQUIRE(pBack != nullptr);
        CHECK(pBack->nClassId == 58);
        CHECK((pBack->pUnitData.pUnitDataMonster->eMonsterType & 0x02) != 0);
        CHECK(D2Game::Monsters::GetMonUModList(pBack)[0] == 8);
        CHECK(D2Game::Monsters::GetMonUModList(pBack)[1] == 9);
    }
    memcpy(pWorld->pGame->nBossFlagList, aFlags, sizeof(aFlags));
}

TEST_CASE("unitgame: a shrine comes back with its shrine type") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    ResetSeed(0x51d3);
    // objects.txt row 2, Shrine: Restore 1, SubClass 1 (shrine).
    D2UnitStrc * pObj = SUnit::SpawnUnitByType(pWorld->pGame, pWorld->pRoom, UNIT_OBJECT, 2, pWorld->nX + 7, pWorld->nY + 3, 0, 0);
    REQUIRE(pObj != nullptr);
    REQUIRE(D2Common::Units::IsShrine(pObj));
    const uint8_t nShrine = pObj->pUnitData.pUnitDataObject->nShrineId;
    const int nX = X(pObj);
    const int nY = Y(pObj);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pObj);
    Inactive::SaveOrFreeUnit(pWorld->pGame, pObj);
    Inactive::RoomInit(pWorld->pGame, pRoom);
    D2UnitStrc * pBack = nullptr;
    for (D2UnitStrc * p : InRoom(pRoom, UNIT_OBJECT, 2)) {
        if (X(p) == nX && Y(p) == nY) {
            pBack = p;
        }
    }
    REQUIRE(pBack != nullptr);
    CHECK(pBack->pUnitData.pUnitDataObject->nShrineId == nShrine);
}
