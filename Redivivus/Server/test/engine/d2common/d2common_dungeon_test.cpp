// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's room and act accessors (Dungeon/Dungeon.cpp): bounds and lookups by tile and
// subtile, near rooms, counters, client lists, pending deletes and the act getters, first on
// rooms built here (no tables), then on the shared game's Act I with the rooms around the
// Blood Moor spawn loaded for the case and removed again as the server removes idle rooms.
#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Drlg/D2DrlgActStrc.h"
#include "Source/D2Common/Drlg/D2DrlgDeleteStrc.h"
#include "Source/D2Common/Drlg/D2DrlgLevelStrc.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/Fog/Memory.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

#include <vector>

namespace Dun = D2Common::DUNGEON::Dungeon;

namespace {

// A room with tile rect (nTX, nTY, nTW, nTH) and the subtile rect five times it (a tile is 5x5
// subtiles), zeroed otherwise.
struct Room {
    D2RoomStrc r;
    Room(int nTX, int nTY, int nTW, int nTH) {
        memset(&r, 0, sizeof(r));
        r.sCoords.sTileRect.left = nTX;
        r.sCoords.sTileRect.top = nTY;
        r.sCoords.sTileRect.right = nTW;
        r.sCoords.sTileRect.bottom = nTH;
        r.sCoords.dwXStart = nTX * 5;
        r.sCoords.dwYStart = nTY * 5;
        r.sCoords.dwXSize = nTW * 5;
        r.sCoords.dwYSize = nTH * 5;
    }
};

struct Act {
    D2DrlgActStrc a;
    Act() { memset(&a, 0, sizeof(a)); }
};

BOOL __stdcall CountRooms(D2RoomStrc * pRoom, void * pArgs) {
    int * pCount = (int *)pArgs;
    ++*pCount;
    return pRoom != nullptr;
}

BOOL __stdcall StopAtFirst(D2RoomStrc *, void * pArgs) {
    ++*(int *)pArgs;
    return FALSE;
}

// The rooms of the shared game's Act I around its Blood Moor spawn room (see d2common_path3_test
// for the same loader): loaded for a case, removed again when it ends.
struct World {
    ::SGAMEDATA * pGame;
    D2DrlgActStrc * pAct;
    D2RoomStrc * pRoom;
};

World * GetWorld() {
    static World tWorld;
    static bool bTried = false;
    if (tWorld.pRoom || bTried) {
        return tWorld.pRoom ? &tWorld : nullptr;
    }
    bTried = true;
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    if (!pGame) {
        return nullptr;
    }
    D2Game::GAME::Level::EnsureDrlgActLoaded(pGame, 0);
    if (!pGame->pAct[0]) {
        return nullptr;
    }
    int nX = 0;
    int nY = 0;
    D2RoomStrc * pRoom = Dun::SpawnUnit(pGame->pAct[0], LEVEL_BloodMoor, 0, &nX, &nY, 1);
    if (!pRoom) {
        return nullptr;
    }
    tWorld.pGame = pGame;
    tWorld.pAct = pGame->pAct[0];
    tWorld.pRoom = pRoom;
    return &tWorld;
}

std::vector<D2RoomStrc *> ActRooms(D2DrlgActStrc * pAct) {
    std::vector<D2RoomStrc *> t;
    for (D2RoomStrc * p = pAct->pRoom; p; p = p->pDrlgRoomNext) {
        t.push_back(p);
    }
    return t;
}

struct LoadedNeighbours {
    D2DrlgActStrc * pAct;
    std::vector<D2RoomStrc *> tBefore;
    std::vector<D2RoomStrc *> tAdded;
    // Every neighbour cell's room after loading, whether this or an earlier case loaded it.
    std::vector<D2RoomStrc *> tNeighbours;
    explicit LoadedNeighbours(D2RoomStrc * pRoom) : pAct(pRoom->pDrlgAct), tBefore(ActRooms(pRoom->pDrlgAct)) {
        D2DrlgLevelStrc * pLevel = pRoom->pRoomEx->pLevel;
        const int nLX = pLevel->sCoordinatesAndSize.WorldPosition.x;
        const int nLY = pLevel->sCoordinatesAndSize.WorldPosition.y;
        const int nLW = pLevel->sCoordinatesAndSize.WorldSize.x;
        const int nLH = pLevel->sCoordinatesAndSize.WorldSize.y;
        const RECT r = pRoom->sCoords.sTileRect;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const int nTX = r.left + dx * r.right + r.right / 2;
                const int nTY = r.top + dy * r.bottom + r.bottom / 2;
                if ((dx == 0 && dy == 0) || nTX < nLX || nTX >= nLX + nLW || nTY < nLY || nTY >= nLY + nLH) {
                    continue;
                }
                if (D2RoomStrc * pOld = Dun::FindRoomByTileCoordinates(pAct, nTX, nTY)) {
                    tNeighbours.push_back(pOld);
                    continue;
                }
                D2RoomStrc * pNew = Dun::DrlgRoomGetRoomFromActAndCoord(pAct, nTX, nTY);
                if (pNew) {
                    tAdded.push_back(pNew);
                    tNeighbours.push_back(pNew);
                }
            }
        }
    }
    ~LoadedNeighbours() {
        for (size_t i = tAdded.size(); i-- > 0;) {
            if (!tAdded[i]->pUnitList) {
                Dun::DrlgRoomRemoveRoomFromAct(pAct, tAdded[i]);
            }
        }
        CHECK(ActRooms(pAct) == tBefore);
    }
};

#define DUNGEON_REQUIRE_WORLD()       \
    ENGINE_TEST_REQUIRE_DATA();       \
    REQUIRE(GetWorld() != nullptr)

}  // namespace

// ---- rooms built here ------------------------------------------------------------------------

TEST_CASE("d2common: the five towns by act number") {
    // levels.txt: Rogue Encampment 1, Lut Gholein 40, Kurast Docktown 75, Pandemonium Fortress 103,
    // Harrogath 109.
    CHECK(Dun::GetTownLevelIdFromActNo(0) == 1);
    CHECK(Dun::GetTownLevelIdFromActNo(1) == 40);
    CHECK(Dun::GetTownLevelIdFromActNo(2) == 75);
    CHECK(Dun::GetTownLevelIdFromActNo(3) == 103);
    CHECK(Dun::GetTownLevelIdFromActNo(4) == 109);
    for (int n = 0; n < 5; ++n) {
        CHECK(Dun::IsTownLevelId(Dun::GetTownLevelIdFromActNo((uint8_t)n)));
    }
    // Neighbours of the towns are not towns: Blood Moor 2, Rocky Waste 41, Spider Forest 76,
    // Outer Steppes 104, Bloody Foothills 110; nor is level 0.
    const int aNot[6] = {0, 2, 41, 76, 104, 110};
    for (int i = 0; i < 6; ++i) {
        CHECK_FALSE(Dun::IsTownLevelId(aNot[i]));
    }
    CHECK_FALSE(Dun::DrlgRoomIsRoomInTown(nullptr));
    CHECK(Dun::DrlgRoomGetLevelIdFromRoom(nullptr) == LEVEL_None);
    CHECK(Dun::GetLevelIdFromPopulatedRoom(nullptr) == LEVEL_None);
    CHECK(Dun::GetWarpDestinationLevel(nullptr, LEVEL_ColdPlains) == LEVEL_None);
    CHECK(Dun::GetPickedLevelPrestFilePathFromRoom(nullptr) == nullptr);
    CHECK(Dun::DrlgRoomCheckLOSDraw(nullptr) == 0);
    CHECK(Dun::GetInitSeedFromAct(nullptr) == 0);
    CHECK(Dun::GetHoradricStaffTombLevelId(nullptr) == LEVEL_None);
}

TEST_CASE("d2common: tile and subtile bounds of a room are half-open") {
    Room t(10, 20, 8, 6);  // tiles x 10..17, y 20..25
    D2RoomStrc * p = &t.r;
    CHECK(Dun::AreTileCoordinatesInsideRoom(p, 10, 20));
    CHECK(Dun::AreTileCoordinatesInsideRoom(p, 17, 25));
    CHECK_FALSE(Dun::AreTileCoordinatesInsideRoom(p, 18, 20));
    CHECK_FALSE(Dun::AreTileCoordinatesInsideRoom(p, 17, 26));
    CHECK_FALSE(Dun::AreTileCoordinatesInsideRoom(p, 9, 22));
    CHECK_FALSE(Dun::AreTileCoordinatesInsideRoom(p, 12, 19));

    RECT r;
    Dun::GetSubtileRect(p, &r);
    CHECK(r.left == 50);
    CHECK(r.top == 100);
    CHECK(r.right == 90);
    CHECK(r.bottom == 130);

    D2DrlgCoordsStrc c;
    memset(&c, 0, sizeof(c));
    c.WorldPosition.x = 50;
    c.WorldPosition.y = 100;
    c.WorldSize.x = 40;
    c.WorldSize.y = 30;
    CHECK(Dun::AreSubtileCoordinatesInsideRoom(&c, 50, 100));
    CHECK(Dun::AreSubtileCoordinatesInsideRoom(&c, 89, 129));
    CHECK_FALSE(Dun::AreSubtileCoordinatesInsideRoom(&c, 90, 100));
    CHECK_FALSE(Dun::AreSubtileCoordinatesInsideRoom(&c, 50, 130));
    CHECK_FALSE(Dun::AreSubtileCoordinatesInsideRoom(&c, 49, 110));

    D2DrlgRoomCoordsStrc tCopy;
    Dun::DrlgRoomGetRoomCoordinates(p, &tCopy);
    CHECK(memcmp(&tCopy, &p->sCoords, sizeof(tCopy)) == 0);
    Dun::DrlgRoomGetRoomCoordinates(nullptr, &tCopy);
    const int nX = tCopy.dwXStart;
    const int nW = tCopy.dwXSize;
    const LONG nRight = tCopy.sTileRect.right;
    CHECK(nX == 0);
    CHECK(nW == 0);
    CHECK(nRight == 0);
}

TEST_CASE("d2common: rooms touch when their tile rects meet or overlap") {
    Room a(0, 0, 8, 8);
    Room b(8, 0, 8, 8);    // shares a's right edge
    Room c(9, 0, 8, 8);    // one tile gap
    Room d(4, 4, 8, 8);    // overlaps
    Room e(8, 8, 8, 8);    // meets at a corner
    Room f(0, -9, 8, 8);   // one tile gap above
    CHECK(Dun::DoRoomsTouchOrOverlap(&a.r, &a.r) == 1);
    CHECK(Dun::DoRoomsTouchOrOverlap(&a.r, &b.r) == 1);
    CHECK(Dun::DoRoomsTouchOrOverlap(&b.r, &a.r) == 1);
    CHECK(Dun::DoRoomsTouchOrOverlap(&a.r, &c.r) == 0);
    CHECK(Dun::DoRoomsTouchOrOverlap(&c.r, &a.r) == 0);
    CHECK(Dun::DoRoomsTouchOrOverlap(&a.r, &d.r) == 1);
    CHECK(Dun::DoRoomsTouchOrOverlap(&a.r, &e.r) == 1);
    CHECK(Dun::DoRoomsTouchOrOverlap(&a.r, &f.r) == 0);
    CHECK(Dun::DoRoomsTouchOrOverlap(&f.r, &a.r) == 0);
    // The shape test compares a room with itself: 4 for any room with a size, 1 when its
    // width is 0 (left == left + width), 3 when only its height is 0.
    CHECK(Dun::DrlgRoomGetRoomShape(&a.r, 0) == 4);
    Room z(3, 3, 0, 5);
    CHECK(Dun::DrlgRoomGetRoomShape(&z.r, 0) == 1);
    Room h(3, 3, 5, 0);
    CHECK(Dun::DrlgRoomGetRoomShape(&h.r, 0) == 3);
}

TEST_CASE("d2common: an act finds its rooms by tile and by subtile") {
    Act act;
    Room a(0, 0, 8, 8);
    Room b(8, 0, 8, 8);
    Room c(0, 8, 8, 8);
    act.a.pRoom = &a.r;
    a.r.pDrlgRoomNext = &b.r;
    b.r.pDrlgRoomNext = &c.r;
    CHECK(Dun::DrlgRoomGetRoomFromAct(&act.a) == &a.r);
    CHECK(Dun::FindRoomByTileCoordinates(&act.a, 0, 0) == &a.r);
    CHECK(Dun::FindRoomByTileCoordinates(&act.a, 7, 7) == &a.r);
    CHECK(Dun::FindRoomByTileCoordinates(&act.a, 8, 7) == &b.r);
    CHECK(Dun::FindRoomByTileCoordinates(&act.a, 7, 8) == &c.r);
    CHECK(Dun::FindRoomByTileCoordinates(&act.a, 8, 8) == nullptr);
    CHECK(Dun::FindRoomByTileCoordinates(&act.a, -1, 0) == nullptr);
    CHECK(Dun::FindRoomBySubtileCoordinates(&act.a, 39, 39) == &a.r);
    CHECK(Dun::FindRoomBySubtileCoordinates(&act.a, 40, 0) == &b.r);
    CHECK(Dun::FindRoomBySubtileCoordinates(&act.a, 79, 39) == &b.r);
    CHECK(Dun::FindRoomBySubtileCoordinates(&act.a, 0, 40) == &c.r);
    CHECK(Dun::FindRoomBySubtileCoordinates(&act.a, 40, 40) == nullptr);
    CHECK(Dun::FindRoomBySubtileCoordinates(nullptr, 0, 0) == nullptr);

    // Adjacent lookup goes through a room's near list only.
    D2RoomStrc * aList[2] = {&a.r, &b.r};
    a.r.ppRoomList = aList;
    a.r.nRoomListCount = 2;
    CHECK(Dun::GetAdjacentRoomByCoordinates(&a.r, 1, 1) == &a.r);
    CHECK(Dun::GetAdjacentRoomByCoordinates(&a.r, 9, 1) == &b.r);
    CHECK(Dun::GetAdjacentRoomByCoordinates(&a.r, 1, 9) == nullptr);  // c is not in the list
    D2RoomStrc ** ppList = nullptr;
    int nCount = 0;
    Dun::DrlgRoomGetAdjacentRoomsList(&a.r, &ppList, &nCount);
    CHECK(ppList == aList);
    CHECK(nCount == 2);

    // The callback visits the near list until it returns FALSE.
    int nVisits = 0;
    Dun::CallRoomCallback(&a.r, CountRooms, &nVisits);
    CHECK(nVisits == 2);
    nVisits = 0;
    Dun::CallRoomCallback(&a.r, StopAtFirst, &nVisits);
    CHECK(nVisits == 1);

    // InitRoomTileAnimation only takes a source room the act holds: with neither room it
    // passes nulls through, which do nothing.
    Dun::InitRoomTileAnimation(&act.a, nullptr, nullptr);
}

TEST_CASE("d2common: room counters, flags and the dead-GUID ring") {
    Room t(0, 0, 8, 8);
    D2RoomStrc * p = &t.r;
    CHECK(Dun::GetAlliedCountFromRoom(p) == 0);
    Dun::DrlgRoomIncreaseAlliedCount(p);
    Dun::DrlgRoomIncreaseAlliedCount(p);
    CHECK(Dun::GetAlliedCountFromRoom(p) == 2);
    Dun::DrlgRoomDecreaseAlliedCount(p);
    CHECK(Dun::GetAlliedCountFromRoom(p) == 1);
    Dun::DrlgRoomIncreaseAlliedCount(nullptr);
    Dun::DrlgRoomDecreaseAlliedCount(nullptr);
    CHECK(Dun::GetAlliedCountFromRoom(nullptr) == 0);

    CHECK(Dun::DrlgRoomIsUnitInactiveProcessed(p) == 0);
    Dun::DrlgRoomSetUnitInactiveProcessed(p, TRUE);
    CHECK(Dun::DrlgRoomIsUnitInactiveProcessed(p) == 2);
    CHECK(p->eFlags == 2);
    Dun::DrlgRoomSetUnitInactiveProcessed(p, FALSE);
    CHECK(p->eFlags == 0);
    CHECK(Dun::DrlgRoomIsUpdateLocked(p) == 0);
    p->eFlags = 4;
    CHECK(Dun::DrlgRoomIsUpdateLocked(p) == 4);
    p->eFlags = 0;

    // Idle ticks count up while no client is in the room and reset once one is.
    CHECK(Dun::DrlgRoomGetIdleTicks(p) == 1);
    CHECK(Dun::DrlgRoomGetIdleTicks(p) == 2);
    p->nClientsCount = 1;
    CHECK(Dun::DrlgRoomGetIdleTicks(p) == 0);
    p->nClientsCount = 0;

    // Four slots, written in turn (DUNGEON 1875).
    for (int i = 1; i <= 6; ++i) {
        Dun::SaveKilledUnitGUID(p, 100 + i);
    }
    CHECK(p->nLastDeadGUIDs[0] == 105);
    CHECK(p->nLastDeadGUIDs[1] == 106);
    CHECK(p->nLastDeadGUIDs[2] == 103);
    CHECK(p->nLastDeadGUIDs[3] == 104);
    CHECK((p->nCurrentDeathIndex & 0xff) == 2);
    Dun::SaveKilledUnitGUID(nullptr, 1);

    CHECK(Dun::DrlgRoomGetUnitListFromRoom(p) == &p->pUnitList);
    Act act;
    p->pDrlgAct = &act.a;
    CHECK(Dun::DrlgRoomGetUnitUpdateListFromRoom(p, FALSE) == &p->pUnitUpdate);
    CHECK(act.a.eLevelIdFirst == 0);
    CHECK(Dun::DrlgRoomGetUnitUpdateListFromRoom(p, TRUE) == &p->pUnitUpdate);
    CHECK(act.a.eLevelIdFirst == LEVEL_RogueEncampment);

    D2RoomCollisionGridStrc * pGrid = (D2RoomCollisionGridStrc *)&t;  // any address
    Dun::DrlgRoomSetCollisionGridInRoom(p, pGrid);
    CHECK(Dun::DrlgRoomGetCollisionGridFromRoom(p) == pGrid);
    Dun::DrlgRoomSetCollisionGridInRoom(p, nullptr);
    CHECK(Dun::DrlgRoomGetCollisionGridFromRoom(p) == nullptr);
}

TEST_CASE("d2common: a room's tile arrays and the act's getters") {
    Room t(0, 0, 8, 8);
    D2RoomStrc * p = &t.r;
    int nCount = -1;
    CHECK(Dun::DrlgRoomGetFloorTilesFromRoom(p, &nCount) == nullptr);  // no tiles
    CHECK(nCount == 0);
    nCount = -1;
    CHECK(Dun::DrlgRoomGetFloorTilesFromRoom(nullptr, &nCount) == nullptr);
    CHECK(nCount == 0);
    D2DrlgRoomTilesStrc tiles;
    memset(&tiles, 0, sizeof(tiles));
    D2DrlgTileDataStrc * pWall = (D2DrlgTileDataStrc *)0x1000;
    D2DrlgTileDataStrc * pFloor = (D2DrlgTileDataStrc *)0x2000;
    D2DrlgTileDataStrc * pRoof = (D2DrlgTileDataStrc *)0x3000;
    tiles.pWallTiles = pWall;
    tiles.nWallTilesCount = 3;
    tiles.pFloorTiles = pFloor;
    tiles.nFloorTilesCount = 5;
    tiles.pRoofTiles = pRoof;
    tiles.nRoofTilesCount = 7;
    p->pRoomTiles = &tiles;
    CHECK(Dun::DrlgRoomGetWallTilesFromRoom(p, &nCount) == pWall);
    CHECK(nCount == 3);
    CHECK(Dun::DrlgRoomGetFloorTilesFromRoom(p, &nCount) == pFloor);
    CHECK(nCount == 5);
    CHECK(Dun::DrlgRoomGetRoofTilesFromRoom(p, &nCount) == pRoof);
    CHECK(nCount == 7);
    Dun::ClearRoomTiles(p);
    CHECK(p->pRoomTiles == nullptr);

    Act act;
    act.a.dwInitSeed = 0x1234;
    act.a.nLevelId = LEVEL_LutGholein;
    act.a.pDrlg = (D2DrlgStrc *)0x4000;
    act.a.pEnvironment = (D2DrlgEnvironmentStrc *)0x5000;
    act.a.pMemory = (D2PoolManagerStrc *)0x6000;
    CHECK(Dun::GetInitSeedFromAct(&act.a) == 0x1234);
    CHECK(Dun::GetTownLevelIdFromAct(&act.a) == LEVEL_LutGholein);
    CHECK(Dun::GetDrlgFromAct(&act.a) == (D2DrlgStrc *)0x4000);
    CHECK(Dun::DrlgEnvGetEnvironmentFromAct(&act.a) == (D2DrlgEnvironmentStrc *)0x5000);
    CHECK(Dun::GetMemPoolFromAct(&act.a) == (D2PoolManagerStrc *)0x6000);
    CHECK(Dun::GetTileDataFromAct(&act.a) == &act.a.sTileCache);
    Dun::SetActCallbackFunc(&act.a, nullptr);
    CHECK(act.a.pCallback == nullptr);

    D2RoomExStrc * pEx = (D2RoomExStrc *)0x7000;
    p->pRoomEx = pEx;
    CHECK(Dun::GetRoomExFromRoom(p) == pEx);
    CHECK(Dun::GetRoomExFromRoom2(p) == pEx);
}

TEST_CASE("d2common: pending deletes stack up in a room and free together") {
    Act act;
    Room t(0, 0, 8, 8);
    D2RoomStrc * p = &t.r;
    p->pDrlgAct = &act.a;
    CHECK(Dun::GetDrlgDeleteFromRoom(p) == nullptr);
    Dun::AllocDrlgDelete(p, UNIT_MONSTER, 11);
    Dun::AllocDrlgDelete(p, UNIT_ITEM, 22);
    Dun::AllocDrlgDelete(nullptr, UNIT_ITEM, 33);
    CHECK(act.a.bDrlgDeleteIsSet == 1);
    D2DrlgDeleteStrc * pFirst = Dun::GetDrlgDeleteFromRoom(p);
    REQUIRE(pFirst != nullptr);
    const uint32_t eType0 = pFirst->eUnitType;
    const int nGuid0 = pFirst->nUnitGUID;
    D2DrlgDeleteStrc * pSecond = pFirst->pNext;
    REQUIRE(pSecond != nullptr);
    const uint32_t eType1 = pSecond->eUnitType;
    const int nGuid1 = pSecond->nUnitGUID;
    D2DrlgDeleteStrc * pThird = pSecond->pNext;
    // Newest first.
    CHECK(eType0 == UNIT_ITEM);
    CHECK(nGuid0 == 22);
    CHECK(eType1 == UNIT_MONSTER);
    CHECK(nGuid1 == 11);
    CHECK(pThird == nullptr);
    Dun::DrlgRoomFreeDrlgDelete(p);
    CHECK(Dun::GetDrlgDeleteFromRoom(p) == nullptr);
    Dun::DrlgRoomFreeDrlgDelete(p);  // nothing left: a no-op
}

TEST_CASE("d2common: a room's client list stays sorted and grows four at a time") {
    Act act;
    Room t(0, 0, 8, 8);
    Room u(8, 0, 8, 8);
    D2RoomStrc * p = &t.r;
    p->pDrlgAct = &act.a;
    D2ClientStrc * c[5];
    for (int i = 0; i < 5; ++i) {
        c[i] = (D2ClientStrc *)(uintptr_t)(0x100 * (5 - i));  // 0x500, 0x400, ... 0x100
    }
    for (int i = 0; i < 4; ++i) {
        Dun::DrlgRoomAddClientToRoom(p, c[i]);
    }
    CHECK(p->nClientsCount == 4);
    CHECK(p->nClientsMax == 4);
    Dun::DrlgRoomAddClientToRoom(p, c[4]);
    CHECK(p->nClientsCount == 5);
    CHECK(p->nClientsMax == 8);
    for (int i = 0; i < 5; ++i) {
        CHECK(p->pClients[i] == (D2ClientStrc *)(uintptr_t)(0x100 * (i + 1)));
    }
    CHECK(Dun::DrlgRoomGetIdleTicks(p) == 0);

    // A second room with a subset has no client the first lacks, and the other way round it does.
    D2ClientStrc * aOther[2] = {c[0], c[2]};
    u.r.pClients = aOther;
    u.r.nClientsCount = 2;
    CHECK_FALSE(Dun::DrlgRoomHasUniqueClient(p, &u.r));
    CHECK(Dun::DrlgRoomHasUniqueClient(&u.r, p));
    u.r.nClientsCount = 0;
    CHECK_FALSE(Dun::DrlgRoomHasUniqueClient(p, &u.r));

    Dun::DrlgRoomRemoveClientFromRoom(p, c[2]);  // 0x300
    CHECK(p->nClientsCount == 4);
    CHECK(p->pClients[0] == (D2ClientStrc *)(uintptr_t)0x100);
    CHECK(p->pClients[1] == (D2ClientStrc *)(uintptr_t)0x200);
    CHECK(p->pClients[2] == (D2ClientStrc *)(uintptr_t)0x400);
    CHECK(p->pClients[3] == (D2ClientStrc *)(uintptr_t)0x500);
    for (int i = 0; i < 5; ++i) {
        if (i != 2) {
            Dun::DrlgRoomRemoveClientFromRoom(p, c[i]);
        }
    }
    CHECK(p->nClientsCount == 0);
    Fog::Memory::FreeServerMemory(nullptr, p->pClients, (char *)__FILE__, __LINE__, 0);
}

TEST_CASE("d2common: an allocated room starts zeroed") {
    D2RoomStrc * p = Dun::DrlgRoomAllocRoomStrc(nullptr);
    REQUIRE(p != nullptr);
    D2RoomStrc tZero;
    memset(&tZero, 0, sizeof(tZero));
    CHECK(memcmp(p, &tZero, sizeof(tZero)) == 0);
    Fog::Memory::FreeServerMemory(nullptr, p, (char *)__FILE__, __LINE__, 0);
}

// ---- the shared game ---------------------------------------------------------------------------

TEST_CASE("d2common: the shared game's Act I and its Blood Moor rooms") {
    DUNGEON_REQUIRE_WORLD();
    World * w = GetWorld();
    D2DrlgActStrc * pAct = w->pAct;
    // Level.cpp's EnsureDrlgActLoaded makes the act with the town's level and the game's seed.
    CHECK(Dun::GetTownLevelIdFromAct(pAct) == LEVEL_RogueEncampment);
    CHECK(Dun::GetInitSeedFromAct(pAct) == (int32_t)w->pGame->pInitSeed.nSeedLow);
    CHECK(Dun::GetMemPoolFromAct(pAct) == w->pGame->pMemoryPool);
    CHECK(Dun::GetDrlgFromAct(pAct) != nullptr);
    CHECK(Dun::DrlgEnvGetEnvironmentFromAct(pAct) != nullptr);
    // Act I has no Horadric Staff tomb (Act II's Tal Rasha's Tombs, levels 66..72).
    const int nTomb = Dun::GetHoradricStaffTombLevelId(pAct);
    CHECK((nTomb < 66 || nTomb > 72));

    LoadedNeighbours tNear(w->pRoom);
    D2RoomStrc * pRoom = w->pRoom;
    // Other cases may have loaded some neighbours already; either way the spawn room has some, and
    // each is a loaded room of its own that FindRoomByTileCoordinates now finds.
    CHECK(tNear.tNeighbours.size() > 0);
    for (size_t i = 0; i < tNear.tNeighbours.size(); ++i) {
        CHECK(tNear.tNeighbours[i] != pRoom);
        for (size_t j = 0; j < i; ++j) {
            CHECK(tNear.tNeighbours[i] != tNear.tNeighbours[j]);
        }
    }
    CHECK(pRoom->nRoomListCount >= 1 + tNear.tNeighbours.size());
    // The Blood Moor has more rooms than the ones loaded around the spawn.
    const int nLevelRooms = Dun::GetNumberOfPopulatedRoomsInLevel(pAct, LEVEL_BloodMoor);
    CHECK(nLevelRooms >= (int)pRoom->nRoomListCount);

    std::vector<D2RoomStrc *> tRooms = ActRooms(pAct);
    CHECK(Dun::DrlgRoomGetRoomFromAct(pAct) == tRooms[0]);
    // Other cases may have loaded rooms of other levels (the town) into the act's list: only the
    // Blood Moor's are checked, and at least the spawn room and its loaded neighbours are among them.
    size_t nBloodMoorRooms = 0;
    for (size_t i = 0; i < tRooms.size(); ++i) {
        D2RoomStrc * p = tRooms[i];
        CAPTURE(i);
        if (!p->pRoomEx || !p->pRoomEx->pLevel || p->pRoomEx->pLevel->eD2LevelId != LEVEL_BloodMoor) {
            continue;
        }
        ++nBloodMoorRooms;
        const int nTX = p->sCoords.sTileRect.left;
        const int nTY = p->sCoords.sTileRect.top;
        const int nTW = p->sCoords.sTileRect.right;
        const int nTH = p->sCoords.sTileRect.bottom;
        // A tile is 5x5 subtiles.
        CHECK(p->sCoords.dwXStart == nTX * 5);
        CHECK(p->sCoords.dwYStart == nTY * 5);
        CHECK(p->sCoords.dwXSize == nTW * 5);
        CHECK(p->sCoords.dwYSize == nTH * 5);
        // Act I outdoors is built from 8x8-tile cells.
        CHECK(nTW == 8);
        CHECK(nTH == 8);
        CHECK(Dun::FindRoomByTileCoordinates(pAct, nTX, nTY) == p);
        CHECK(Dun::FindRoomByTileCoordinates(pAct, nTX + nTW - 1, nTY + nTH - 1) == p);
        CHECK(Dun::FindRoomBySubtileCoordinates(pAct, p->sCoords.dwXStart, p->sCoords.dwYStart) == p);
        CHECK(Dun::FindRoomBySubtileCoordinates(pAct, p->sCoords.dwXStart + p->sCoords.dwXSize - 1, p->sCoords.dwYStart + p->sCoords.dwYSize - 1) == p);
        CHECK(Dun::DrlgRoomGetRoomFromActAndCoord(pAct, nTX + 1, nTY + 1) == p);
        CHECK(Dun::DrlgRoomGetLevelIdFromRoom(p) == LEVEL_BloodMoor);
        // A room flagged 0x800000 (not populated, DrlgRoom.cpp line 0x26b) reports no level.
        const bool bUnpopulated = (p->pRoomEx->eRoomExFlags & 0x800000) != 0;
        CHECK(Dun::GetLevelIdFromPopulatedRoom(p) == (bUnpopulated ? LEVEL_None : LEVEL_BloodMoor));
        CHECK_FALSE(Dun::DrlgRoomIsRoomInTown(p));
        // The Blood Moor has no waypoint (Act I's first is in the Cold Plains).
        CHECK_FALSE(Dun::HasWaypoint(p));
        CHECK(Dun::GetWarpCoordinatesFromRoom(p) == &p->pRoomEx->pLevel->sWarpCoordinates);
        CHECK(Dun::DrlgRoomGetLevelIdFromRoom(p) == p->pRoomEx->pLevel->eD2LevelId);
        // A room is in its own near list, and every near room touches it, except the room behind a
        // warp (the Den of Evil's, once a case has loaded it): sLinkNearRoomByDirection (mac 00150620)
        // adds that one to the near list together with a warp tile node naming it.
        bool bSelf = false;
        for (uint32_t k = 0; k < p->nRoomListCount; ++k) {
            D2RoomStrc * q = p->ppRoomList[k];
            bSelf = bSelf || q == p;
            // GetAdjacentRoomByCoordinates finds each near room by one of its tiles.
            CHECK(Dun::GetAdjacentRoomByCoordinates(p, q->sCoords.sTileRect.left + 2, q->sCoords.sTileRect.top + 2) == q);
            bool bWarpLinked = false;
            for (D2DrlgRoomExRoomTileNodeStrc * t = p->pRoomEx->pRoomTileNodes; t; t = t->pRoomTileNext) {
                bWarpLinked = bWarpLinked || t->pRoomEx == q->pRoomEx;
            }
            if (bWarpLinked) {
                CHECK(q->pRoomEx->pLevel->eD2LevelId != LEVEL_BloodMoor);
                CHECK(Dun::DoRoomsTouchOrOverlap(p, q) == 0);
                continue;
            }
            CHECK(Dun::DoRoomsTouchOrOverlap(p, q) == 1);
            CHECK(Dun::DoRoomsTouchOrOverlap(q, p) == 1);
        }
        CHECK(bSelf);
        CHECK(Dun::GetAdjacentRoomByCoordinates(p, nTX + 3 * nTW, nTY) == nullptr);
        int nN = 0;
        Dun::CallRoomCallback(p, CountRooms, &nN);
        CHECK(nN == (int)p->nRoomListCount);
        CHECK(Dun::DrlgRoomGetCollisionGridFromRoom(p) == p->pCollisionGrid);
        CHECK(Dun::GetGridIndex(p, p->sCoords.dwXStart + 1, p->sCoords.dwYStart + 1) >= 0);
        CHECK(Dun::GetGridIndex(p, -100, -100) == 0);
    }
    CHECK(nBloodMoorRooms >= 1 + tNear.tNeighbours.size());
    // "All near rooms active" needs every listed room to carry bit 0.
    bool bAllFlagged = true;
    for (uint32_t k = 0; k < pRoom->nRoomListCount; ++k) {
        bAllFlagged = bAllFlagged && (pRoom->ppRoomList[k]->eFlags & 1);
    }
    CHECK((!Dun::DrlgRoomAreAllNearRoomsActive(pRoom) || bAllFlagged));
}

TEST_CASE("d2common: portal flags and the portal level list round-trip") {
    ENGINE_TEST_REQUIRE_DATA();
    // Every bit names one level of the list, and that level's flag is that bit.
    int * pAll = nullptr;
    int nAll = 0;
    Dun::GetPortalLevelArrayFromPortalFlags(nullptr, -1, &pAll, &nAll);
    REQUIRE(nAll > 0);
    REQUIRE(nAll <= 32);
    // levels.txt flags Portal on the towns: the Rogue Encampment is among them.
    bool bHasRogues = false;
    for (int i = 0; i < nAll; ++i) {
        CAPTURE(i);
        CHECK(Dun::GetPortalFlagFromLevelId(pAll[i]) == (int32_t)(1u << i));
        int * pOne = nullptr;
        int nOne = 0;
        Dun::GetPortalLevelArrayFromPortalFlags(nullptr, (int32_t)(1u << i), &pOne, &nOne);
        CHECK(nOne == 1);
        if (pOne) {
            CHECK(pOne[0] == pAll[i]);
            Fog::Memory::FreeServerMemory(nullptr, pOne, (char *)__FILE__, __LINE__, 0);
        }
        bHasRogues = bHasRogues || pAll[i] == LEVEL_RogueEncampment;
    }
    CHECK(bHasRogues);
    Fog::Memory::FreeServerMemory(nullptr, pAll, (char *)__FILE__, __LINE__, 0);
    // No bits, no levels; a level off the list has no flag.
    int * pNone = (int *)&nAll;
    int nNone = -1;
    Dun::GetPortalLevelArrayFromPortalFlags(nullptr, 0, &pNone, &nNone);
    CHECK(pNone == nullptr);
    CHECK(nNone == 0);
    CHECK(Dun::GetPortalFlagFromLevelId(LEVEL_BloodMoor) == 0);
}
