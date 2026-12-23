// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's paths and collision on a real map (Path/Path.cpp, Path/Step.cpp, Path/PathWF.cpp,
// Collisn/Collisn.cpp): a monster spawned into the shared game's Blood Moor paths to free
// points, walks there one subtile at a time, crosses into the next room, steps and teleports;
// the real rooms' collision grids answer line tests and free-spot searches. Every case frees
// what it spawned and checks that the rooms' collision grids are as it found them.
#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/ROOM.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/Drlg/D2DrlgActStrc.h"
#include "Source/D2Common/Drlg/D2DrlgLevelStrc.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Path/Path.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Monsters/Spawn.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

#include <utility>
#include <vector>

namespace Col = D2Common::Collision;
namespace Path = D2Common::PATH::Path;
namespace Dyn = D2Common::PATH::DynamicPath;

namespace {

const int kZombie1 = 7;              // monstats.txt hcIdx of zombie1
const int kMoveMask = 0x3c01;        // what a walking monster tests (sGetMoveTestCollisionMaskFromMonStats)
const int kUnitBits = 0x180;         // COLBIT_PLAYER | COLBIT_MONSTER
const int kSpeed = 0x800;            // half a subtile per frame at step scale 0x400
// The cells a case picks for its units must carry none of these: walls, missile barriers,
// no-player cells and any unit, item, object, door, pet or corpse bit. Other cases may leave
// collision bits behind in the Blood Moor (units, items, corpses with no unit left), so the
// cases choose their points from the live grid and keep clear of all of them.
const int kPickMask = 0xffcd;        // every bit but COLBIT_VISIBLE, COLBIT_PRESET, COLBIT_BLANK

struct World {
    ::SGAMEDATA * pGame;
    ROOM * pRoom;
    int nX;
    int nY;
};

// The Blood Moor of the shared game's Act I, and the free spot the act's spawn search gives.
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
    ROOM * pRoom = D2Common::DUNGEON::Dungeon::SpawnUnit(pGame->pAct[0], LEVEL_BloodMoor, 0, &nX, &nY, 1);
    if (!pRoom) {
        return nullptr;
    }
    tWorld.pGame = pGame;
    tWorld.pRoom = pRoom;
    tWorld.nX = nX;
    tWorld.nY = nY;
    return &tWorld;
}

#define PATH_REQUIRE_WORLD()          \
    ENGINE_TEST_REQUIRE_DATA();       \
    REQUIRE(GetWorld() != nullptr)

bool Inside(ROOM * pRoom, int nX, int nY) {
    return pRoom && nX >= pRoom->tCoords.nBackCornerGameX && nX < pRoom->tCoords.nBackCornerGameX + pRoom->tCoords.nSizeGameX
        && nY >= pRoom->tCoords.nBackCornerGameY && nY < pRoom->tCoords.nBackCornerGameY + pRoom->tCoords.nSizeGameY;
}

// The raw collision cell at world subtile (nX, nY), read from whichever near room of pNear holds
// it; false when no loaded room does.
bool Cell(ROOM * pNear, int nX, int nY, uint16_t * pCell) {
    for (uint32_t i = 0; i < pNear->nRoomListCount; ++i) {
        ROOM * p = pNear->ppRoomList[i];
        if (Inside(p, nX, nY) && p->pCollisionGrid) {
            D2RoomCollisionGridStrc * g = p->pCollisionGrid;
            eCollisionFlags * pMap = g->pMapStart;
            *pCell = pMap[(nY - p->tCoords.nBackCornerGameY) * p->tCoords.nSizeGameX + (nX - p->tCoords.nBackCornerGameX)];
            return true;
        }
    }
    return false;
}

// Every cell of a 5x5 square around (nX, nY) is loaded and free of nMask.
bool AreaFree(ROOM * pNear, int nX, int nY, int nMask) {
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            uint16_t n = 0;
            if (!Cell(pNear, nX + dx, nY + dy, &n) || (n & nMask)) {
                return false;
            }
        }
    }
    return true;
}

// The rooms of the same level around pRoom that the act has not loaded yet, loaded as the game
// loads a room it is asked for (DrlgRoomGetRoomFromActAndCoord, tile coordinates), and removed
// again as the server removes an idle room (DrlgRoomRemoveRoomFromAct), so the act's room list
// ends as it began. The shared game loads one room of the Blood Moor and none around it.
struct LoadedNeighbours {
    D2DrlgActStrc * pAct;
    std::vector<ROOM *> tAdded;
    explicit LoadedNeighbours(ROOM * pRoom) : pAct(pRoom->pDrlgAct) {
        D2DrlgLevelStrc * pLevel = pRoom->pRoomEx->ptDrlgLevel;
        const int nLX = pLevel->sCoordinatesAndSize.WorldPosition.x;
        const int nLY = pLevel->sCoordinatesAndSize.WorldPosition.y;
        const int nLW = pLevel->sCoordinatesAndSize.WorldSize.x;
        const int nLH = pLevel->sCoordinatesAndSize.WorldSize.y;
        const RECT r = pRoom->tCoords.sTileRect;  // left, top, width, height in tiles
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const int nTX = r.left + dx * r.right + r.right / 2;
                const int nTY = r.top + dy * r.bottom + r.bottom / 2;
                if ((dx == 0 && dy == 0) || nTX < nLX || nTX >= nLX + nLW || nTY < nLY || nTY >= nLY + nLH) {
                    continue;
                }
                if (D2Common::DUNGEON::Dungeon::FindRoomByTileCoordinates(pAct, nTX, nTY)) {
                    continue;
                }
                ROOM * pNew = D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomFromActAndCoord(pAct, nTX, nTY);
                if (pNew) {
                    tAdded.push_back(pNew);
                }
            }
        }
    }
    ~LoadedNeighbours() {
        for (size_t i = tAdded.size(); i-- > 0;) {
            if (!tAdded[i]->pUnitList) {
                D2Common::DUNGEON::Dungeon::DrlgRoomRemoveRoomFromAct(pAct, tAdded[i]);
            }
        }
    }
};

// The act's rooms, in list order.
std::vector<ROOM *> ActRooms(D2DrlgActStrc * pAct) {
    std::vector<ROOM *> t;
    for (ROOM * p = pAct->pRoom; p; p = p->pDrlgRoomNext) {
        t.push_back(p);
    }
    return t;
}

// Checks, when the case ends, that the act holds the rooms it held when the case began.
struct RoomListGuard {
    D2DrlgActStrc * pAct;
    std::vector<ROOM *> tRooms;
    explicit RoomListGuard(D2DrlgActStrc * p) : pAct(p), tRooms(ActRooms(p)) {}
    ~RoomListGuard() { CHECK(ActRooms(pAct) == tRooms); }
};

// The collision grids of a room and its near rooms, to compare after a case.
struct GridSnapshot {
    std::vector<std::pair<ROOM *, std::vector<uint16_t> > > tRooms;
    explicit GridSnapshot(ROOM * pRoom) {
        for (uint32_t i = 0; i < pRoom->nRoomListCount; ++i) {
            ROOM * p = pRoom->ppRoomList[i];
            if (!p->pCollisionGrid) {
                continue;
            }
            D2RoomCollisionGridStrc * g = p->pCollisionGrid;
            eCollisionFlags * pMap = g->pMapStart;
            const int n = p->tCoords.nSizeGameX * p->tCoords.nSizeGameY;
            tRooms.push_back(std::make_pair(p, std::vector<uint16_t>(pMap, pMap + n)));
        }
    }
    bool Same() const {
        for (size_t i = 0; i < tRooms.size(); ++i) {
            ROOM * p = tRooms[i].first;
            D2RoomCollisionGridStrc * g = p->pCollisionGrid;
            eCollisionFlags * pMap = g->pMapStart;
            if (std::vector<uint16_t>(pMap, pMap + tRooms[i].second.size()) != tRooms[i].second) {
                return false;
            }
        }
        return true;
    }
};

// A zombie spawned at (nX, nY), freed with the case.
struct Monster {
    D2UnitStrc * pUnit;
    Monster(ROOM * pRoom, int nX, int nY) {
        pUnit = D2Game::Monsters::Spawn::SpawnMonster(GetWorld()->pGame, pRoom, kZombie1, nX, nY, 1);
    }
    ~Monster() {
        if (pUnit) {
            D2Game::UNIT::SUnit::FreeServerUnit(GetWorld()->pGame, pUnit);
        }
    }
    D2DynamicPathStrc * Path() const { return pUnit->pPath.pDynamicPath; }
    int X() const { return Path()->Coords.tSubtile.nPosX; }
    int Y() const { return Path()->Coords.tSubtile.nPosY; }
};

// Is (nX, nY) blocked for pUnit's path, its own collision taken out first?
bool BlockedForSelf(D2UnitStrc * pUnit, int nX, int nY) {
    D2DynamicPathStrc * p = pUnit->pPath.pDynamicPath;
    Dyn::RemoveUnitCollision(pUnit, 0);
    ROOM * pRoom = Col::DungeonFindRoomGame(p->pRoom, nX, nY);
    const bool bBlocked = !pRoom || Col::CheckCollisionBlockPlayerType(pRoom, nX, nY, p->nCollisionPattern, p->nMoveTestCollisionMask) != 0;
    Dyn::AddUnitCollision(pUnit);
    return bBlocked;
}

// The first point, scanning outward from (nX, nY) at Chebyshev distance nMin..nMax, whose 5x5
// square is free of walls and units and that satisfies bWantOtherRoom about leaving pRoom.
bool FindFreePoint(ROOM * pRoom, int nX, int nY, int nMin, int nMax, bool bWantOtherRoom, int * pX, int * pY) {
    for (int r = nMin; r <= nMax; ++r) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (abs(dx) != r && abs(dy) != r) {
                    continue;
                }
                const int x = nX + dx;
                const int y = nY + dy;
                if (Inside(pRoom, x, y) == bWantOtherRoom) {
                    continue;
                }
                if (AreaFree(pRoom, x, y, kPickMask)) {
                    *pX = x;
                    *pY = y;
                    return true;
                }
            }
        }
    }
    return false;
}

// Every cell of the rectangle spanned by two points, widened by 2 on each side, is loaded and
// free of kPickMask: any path between them can go straight.
bool BoxFree(ROOM * pNear, int nX0, int nY0, int nX1, int nY1) {
    const int nLX = (nX0 < nX1 ? nX0 : nX1) - 2;
    const int nHX = (nX0 < nX1 ? nX1 : nX0) + 2;
    const int nLY = (nY0 < nY1 ? nY0 : nY1) - 2;
    const int nHY = (nY0 < nY1 ? nY1 : nY0) + 2;
    for (int y = nLY; y <= nHY; ++y) {
        for (int x = nLX; x <= nHX; ++x) {
            uint16_t n = 0;
            if (!Cell(pNear, x, y, &n) || (n & kPickMask)) {
                return false;
            }
        }
    }
    return true;
}

// A start point in pRoom within 14 subtiles of (nX, nY) and a target at one of the offsets
// below, both in pRoom, with a clear box between them. The offsets are neither straight nor
// diagonal, so every path between the points has at least two legs; nFirst rotates the list.
bool FindRoute(ROOM * pRoom, int nX, int nY, int nFirst, int * pSX, int * pSY, int * pTX, int * pTY) {
    static const int aOff[16][2] = {
        {5, 2}, {-2, 5}, {-5, -2}, {2, -5}, {2, 5}, {-5, 2}, {-2, -5}, {5, -2},
        {4, 1}, {-1, 4}, {-4, -1}, {1, -4}, {1, 4}, {-4, 1}, {-1, -4}, {4, -1},
    };
    for (int r = 0; r <= 14; ++r) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (abs(dx) != r && abs(dy) != r) {
                    continue;
                }
                const int x = nX + dx;
                const int y = nY + dy;
                if (!Inside(pRoom, x, y)) {
                    continue;
                }
                for (int k = 0; k < 16; ++k) {
                    const int tx = x + aOff[(k + nFirst) % 16][0];
                    const int ty = y + aOff[(k + nFirst) % 16][1];
                    if (Inside(pRoom, tx, ty) && BoxFree(pRoom, x, y, tx, ty)) {
                        *pSX = x;
                        *pSY = y;
                        *pTX = tx;
                        *pTY = ty;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

// Walks the unit along its path at step scale 0 (0x400) until it stops, checking every frame
// that it moved at most one subtile on each axis, onto a cell free for it, inside its room.
// Returns the frames taken, or -1 if it never stopped.
int WalkPath(Monster & m, int * pBadSteps, int * pBlocked, int * pOutside) {
    *pBadSteps = 0;
    *pBlocked = 0;
    *pOutside = 0;
    for (int nFrame = 0; nFrame < 600; ++nFrame) {
        const int nOldX = m.X();
        const int nOldY = m.Y();
        const BOOL bMoving = Path::AdvanceUnitAlongPath(m.pUnit, 0);
        const int dx = m.X() - nOldX;
        const int dy = m.Y() - nOldY;
        if (abs(dx) > 1 || abs(dy) > 1) {
            ++*pBadSteps;
        }
        if ((dx || dy) && BlockedForSelf(m.pUnit, m.X(), m.Y())) {
            ++*pBlocked;
        }
        if (!Inside(m.Path()->pRoom, m.X(), m.Y())) {
            ++*pOutside;
        }
        if (!bMoving) {
            return nFrame + 1;
        }
    }
    return -1;
}

bool InUnitList(ROOM * pRoom, D2UnitStrc * pUnit) {
    for (D2UnitStrc * p = pRoom->pUnitList; p; p = p->ptRoomNext) {
        if (p == pUnit) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("d2common: a monster's path to a free point ends there and its walk keeps to free cells") {
    PATH_REQUIRE_WORLD();
    World * w = GetWorld();
    RoomListGuard tGuard(w->pRoom->pDrlgAct);
    LoadedNeighbours tNear(w->pRoom);
    GridSnapshot tBefore(w->pRoom);
    // Path types: 1 = A* on the local pool, 0 = A*, 2 = toward, 15 = toward with the wall-follow
    // fallback (PathWF), 7 = toward with A* fallback (CalcPath's PATHTYPEFUNC).
    const int aTypes[5] = {1, 0, 2, 15, 7};
    for (int t = 0; t < 5; ++t) {
        CAPTURE(aTypes[t]);
        // Chosen from the grid as the case finds it: a clear box between start and target, so
        // every path type can reach the target, and a target off the eight straight lines (an
        // A* path of one leg is no path: sExtractPathFromResult wants at least two points).
        int nSX = 0;
        int nSY = 0;
        int nTX = 0;
        int nTY = 0;
        REQUIRE(FindRoute(w->pRoom, w->nX, w->nY, 3 * t, &nSX, &nSY, &nTX, &nTY));
        Monster m(w->pRoom, nSX, nSY);
        REQUIRE(m.pUnit != nullptr);
        REQUIRE(m.X() == nSX);
        REQUIRE(m.Y() == nSY);
        D2DynamicPathStrc * p = m.Path();
        Dyn::SetPathType(p, aTypes[t]);
        Dyn::SetSP1(p, nTX, nTY);
        Dyn::SetVelocities(p, kSpeed, (char *)__FILE__, __LINE__);
        const uint32_t nPoints = Dyn::CalcPath(p, m.pUnit, 1);
        REQUIRE(nPoints > 0);
        CHECK((int)nPoints == p->dwPathPoints);
        CHECK(nPoints <= 77);
        CHECK((p->nFlags & 0x20) != 0);  // path active
        CHECK(Dyn::GetFlags0x20(p) != 0);
        // No waypoint lands on a cell blocked for the walker.
        for (uint32_t i = 0; i < nPoints; ++i) {
            CHECK_FALSE(BlockedForSelf(m.pUnit, p->PathPoints[i].nX, p->PathPoints[i].nY));
        }
        const int nLastX = p->PathPoints[nPoints - 1].nX;
        const int nLastY = p->PathPoints[nPoints - 1].nY;
        CHECK(Dyn::GetLastPathPointX(p) == nLastX);
        CHECK(Dyn::GetLastPathPointY(p) == nLastY);
        int nBad = 0;
        int nBlocked = 0;
        int nOutside = 0;
        const int nFrames = WalkPath(m, &nBad, &nBlocked, &nOutside);
        CHECK(nFrames > 0);
        CHECK(nBad == 0);
        CHECK(nBlocked == 0);
        CHECK(nOutside == 0);
        // The target was free and in reach, so the walk ends on it.
        CHECK(m.X() == nTX);
        CHECK(m.Y() == nTY);
        CHECK(Path::HasReachedTarget(m.pUnit));
    }
    CHECK(tBefore.Same());
}

TEST_CASE("d2common: walking into the next room moves the unit into that room's list") {
    PATH_REQUIRE_WORLD();
    World * w = GetWorld();
    RoomListGuard tGuard(w->pRoom->pDrlgAct);
    LoadedNeighbours tNear(w->pRoom);
    GridSnapshot tBefore(w->pRoom);
    {
        ROOM * pRoom = w->pRoom;
        // A start point within 6 subtiles of a room edge, and a target across it.
        int nSX = 0;
        int nSY = 0;
        int nTX = 0;
        int nTY = 0;
        bool bFound = false;
        for (int r = 0; r < 40 && !bFound; ++r) {
            const int aX[4] = {pRoom->tCoords.nBackCornerGameX + 3, pRoom->tCoords.nBackCornerGameX + pRoom->tCoords.nSizeGameX - 4, pRoom->tCoords.nBackCornerGameX + r, pRoom->tCoords.nBackCornerGameX + r};
            const int aY[4] = {pRoom->tCoords.nBackCornerGameY + r, pRoom->tCoords.nBackCornerGameY + r, pRoom->tCoords.nBackCornerGameY + 3, pRoom->tCoords.nBackCornerGameY + pRoom->tCoords.nSizeGameY - 4};
            for (int k = 0; k < 4 && !bFound; ++k) {
                if (Inside(pRoom, aX[k], aY[k]) && AreaFree(pRoom, aX[k], aY[k], kPickMask)
                    && FindFreePoint(pRoom, aX[k], aY[k], 5, 7, true, &nTX, &nTY)
                    && BoxFree(pRoom, aX[k], aY[k], nTX, nTY)) {
                    nSX = aX[k];
                    nSY = aY[k];
                    bFound = true;
                }
            }
        }
        REQUIRE(bFound);
        ROOM * pTargetRoom = Col::DungeonFindRoomGame(pRoom, nTX, nTY);
        REQUIRE(pTargetRoom != nullptr);
        REQUIRE(pTargetRoom != pRoom);
        Monster m(pRoom, nSX, nSY);
        REQUIRE(m.pUnit != nullptr);
        REQUIRE(m.Path()->pRoom == pRoom);
        CHECK(InUnitList(pRoom, m.pUnit));
        D2DynamicPathStrc * p = m.Path();
        Dyn::SetPathType(p, 1);
        Dyn::SetSP1(p, nTX, nTY);
        Dyn::SetVelocities(p, kSpeed, (char *)__FILE__, __LINE__);
        REQUIRE(Dyn::CalcPath(p, m.pUnit, 1) > 0);
        // CheckPathPointsInRoom flags a path that leaves its room (bit 0).
        CHECK((p->nFlags & 1) != 0);
        int nBad = 0;
        int nBlocked = 0;
        int nOutside = 0;
        CHECK(WalkPath(m, &nBad, &nBlocked, &nOutside) > 0);
        CHECK(nBad == 0);
        CHECK(nBlocked == 0);
        CHECK(nOutside == 0);
        CHECK(m.X() == nTX);
        CHECK(m.Y() == nTY);
        CHECK(m.Path()->pRoom == pTargetRoom);
        CHECK(Dyn::GetRoom(p) == pTargetRoom);
        // The room it last came from (its start room, or a corner room it cut through).
        CHECK(Dyn::GetNextRoom(p) != nullptr);
        CHECK(Dyn::GetNextRoom(p) != pTargetRoom);
        CHECK((p->nFlags & 2) != 0);           // room changed
        CHECK(InUnitList(pTargetRoom, m.pUnit));
        CHECK_FALSE(InUnitList(pRoom, m.pUnit));
    }
    CHECK(tBefore.Same());
}

TEST_CASE("d2common: a step onto a free cell moves the unit and its collision, a blocked one does not") {
    PATH_REQUIRE_WORLD();
    World * w = GetWorld();
    RoomListGuard tGuard(w->pRoom->pDrlgAct);
    LoadedNeighbours tNear(w->pRoom);
    GridSnapshot tBefore(w->pRoom);
    {
        int nSX = 0;
        int nSY = 0;
        int nTX = 0;
        int nTY = 0;
        REQUIRE(FindRoute(w->pRoom, w->nX, w->nY, 8, &nSX, &nSY, &nTX, &nTY));
        Monster m(w->pRoom, nSX, nSY);
        REQUIRE(m.pUnit != nullptr);
        D2DynamicPathStrc * p = m.Path();
        const int nX0 = m.X();
        const int nY0 = m.Y();
        uint16_t nCell = 0;
        REQUIRE(Cell(w->pRoom, nX0, nY0, &nCell));
        CHECK((nCell & COLBIT_MONSTER) != 0);

        // TestLineOfSight moves the unit when its shape fits at the target.
        ROOM * pTRoom = Col::DungeonFindRoomGame(p->pRoom, nTX, nTY);
        CHECK(Path::TestLineOfSight(p, m.pUnit, pTRoom, nTX, nTY) == 1);
        CHECK(m.X() == nTX);
        CHECK(m.Y() == nTY);
        CHECK(p->dwPathPoints == 0);
        REQUIRE(Cell(w->pRoom, nTX, nTY, &nCell));
        CHECK((nCell & COLBIT_MONSTER) != 0);
        REQUIRE(Cell(w->pRoom, nX0, nY0, &nCell));
        CHECK((nCell & COLBIT_MONSTER) == 0);

        // A cell with a wall bit refuses it, and the unit stays.
        int nWX = -1;
        int nWY = -1;
        for (int y = p->pRoom->tCoords.nBackCornerGameY; y < p->pRoom->tCoords.nBackCornerGameY + p->pRoom->tCoords.nSizeGameY && nWX < 0; ++y) {
            for (int x = p->pRoom->tCoords.nBackCornerGameX; x < p->pRoom->tCoords.nBackCornerGameX + p->pRoom->tCoords.nSizeGameX; ++x) {
                if (Cell(w->pRoom, x, y, &nCell) && (nCell & COLBIT_WALL)) {
                    nWX = x;
                    nWY = y;
                    break;
                }
            }
        }
        if (nWX >= 0) {
            CHECK(Path::TestLineOfSight(p, m.pUnit, p->pRoom, nWX, nWY) == 0);
            CHECK(m.X() == nTX);
            CHECK(m.Y() == nTY);
        }

        // MoveUnitToRoomPosition and GetCollisionMaskAt move it unconditionally.
        CHECK(Path::MoveUnitToRoomPosition(p, nullptr, w->pRoom, (uint16_t)nX0, (uint16_t)nY0) == 1);
        CHECK(m.X() == nX0);
        CHECK(m.Y() == nY0);
        CHECK(p->nSavedPathPoints == 0xf);
        REQUIRE(Cell(w->pRoom, nX0, nY0, &nCell));
        CHECK((nCell & COLBIT_MONSTER) != 0);
        CHECK(Path::GetCollisionMaskAt(p, m.pUnit, pTRoom, (uint16_t)nTX, (uint16_t)nTY) == 1);
        CHECK(m.X() == nTX);
        CHECK(m.Y() == nTY);
        CHECK(Path::GetCollisionTypeAt(p, nullptr, w->pRoom, nX0, nY0) == 1);
        CHECK(m.X() == nX0);
        CHECK(m.Y() == nY0);
        CHECK(Path::Get8FlagsFromDynamicPath(p) == 0);
    }
    CHECK(tBefore.Same());
}

TEST_CASE("d2common: a corpse's collision swaps to the dead bit and back") {
    PATH_REQUIRE_WORLD();
    World * w = GetWorld();
    RoomListGuard tGuard(w->pRoom->pDrlgAct);
    LoadedNeighbours tNear(w->pRoom);
    GridSnapshot tBefore(w->pRoom);
    {
        int nSX = 0;
        int nSY = 0;
        REQUIRE(FindFreePoint(w->pRoom, w->nX, w->nY, 0, 12, false, &nSX, &nSY));
        Monster m(w->pRoom, nSX, nSY);
        REQUIRE(m.pUnit != nullptr);
        D2DynamicPathStrc * p = m.Path();
        const int nPattern = p->nCollisionPattern;
        uint16_t nCell = 0;
        // Client-side corpse (bServer 0): collision type 0x8000 with the small pattern.
        Dyn::SetCorpseCollision(m.pUnit, 0);
        CHECK(Dyn::GetCollisionType(p) == 0x8000);
        REQUIRE(Cell(w->pRoom, m.X(), m.Y(), &nCell));
        CHECK((nCell & COLBIT_DEAD) != 0);
        CHECK((nCell & COLBIT_MONSTER) == 0);
        // Restoring with bSkip does nothing; without, the monster bit and its pattern return.
        Dyn::RestoreMonsterCollision(m.pUnit, 1);
        CHECK(Dyn::GetCollisionType(p) == 0x8000);
        Dyn::RestoreMonsterCollision(m.pUnit, 0);
        CHECK(Dyn::GetCollisionType(p) == COLLIDE_MONSTER);
        CHECK((int)p->nCollisionPattern == nPattern);
        REQUIRE(Cell(w->pRoom, m.X(), m.Y(), &nCell));
        CHECK((nCell & COLBIT_DEAD) == 0);
        CHECK((nCell & COLBIT_MONSTER) != 0);
        // A second restore sees no 0x8000 and leaves it.
        Dyn::RestoreMonsterCollision(m.pUnit, 0);
        CHECK(Dyn::GetCollisionType(p) == COLLIDE_MONSTER);
        // Recomputing the width in a room takes the old collision out and puts the new in.
        Dyn::UpdateCollisionWidth(m.pUnit);
        CHECK((int)p->nCollisionPattern == nPattern);
        // The thunk re-adds the same bits (a no-op on a set cell) and ignores null.
        Dyn::AddUnitCollisionThunk(nullptr);
        Dyn::AddUnitCollisionThunk(m.pUnit);
        REQUIRE(Cell(w->pRoom, m.X(), m.Y(), &nCell));
        CHECK((nCell & COLBIT_MONSTER) != 0);
    }
    CHECK(tBefore.Same());
}

TEST_CASE("d2common: a path towards another monster stops short of it and recalculates") {
    PATH_REQUIRE_WORLD();
    World * w = GetWorld();
    RoomListGuard tGuard(w->pRoom->pDrlgAct);
    LoadedNeighbours tNear(w->pRoom);
    GridSnapshot tBefore(w->pRoom);
    {
        int nSX = 0;
        int nSY = 0;
        int nTX = 0;
        int nTY = 0;
        REQUIRE(FindRoute(w->pRoom, w->nX, w->nY, 0, &nSX, &nSY, &nTX, &nTY));
        Monster m(w->pRoom, nSX, nSY);
        Monster tTarget(w->pRoom, nTX, nTY);
        REQUIRE(m.pUnit != nullptr);
        REQUIRE(tTarget.pUnit != nullptr);
        D2DynamicPathStrc * p = m.Path();
        Dyn::SetPathType(p, 2);
        Dyn::SetTarget(p, tTarget.pUnit);
        CHECK(Dyn::GetTargetUnit(p) == tTarget.pUnit);
        eD2UnitType eType = 0;
        int nGuid = 0;
        Dyn::GetTargetTypeAndGUID(p, &eType, &nGuid);
        CHECK(eType == UNIT_MONSTER);
        CHECK((uint32_t)nGuid == tTarget.pUnit->dwId);
        Dyn::SetVelocities(p, kSpeed, (char *)__FILE__, __LINE__);
        REQUIRE(Dyn::CalcPath(p, m.pUnit, 1) > 0);
        // With a target unit the target coordinate is the unit's own position.
        CHECK(p->tTargetCoord.nX == tTarget.X());
        CHECK(p->tTargetCoord.nY == tTarget.Y());
        CHECK_FALSE(Path::HasReachedTarget(m.pUnit));
        int nBad = 0;
        int nBlocked = 0;
        int nOutside = 0;
        CHECK(WalkPath(m, &nBad, &nBlocked, &nOutside) > 0);
        CHECK(nBad == 0);
        CHECK(nOutside == 0);
        // It never stands on its target.
        CHECK((m.X() != tTarget.X() || m.Y() != tTarget.Y()));
        // RecalculatePath on a toward path retargets the saved coordinate and finds a path again
        // unless it already stands there.
        const uint32_t nRecalc = Path::RecalculatePath(m.pUnit, 1);
        CHECK(p->ePathType != 2);  // 0xd with a target unit, or the 0xf fallback
        CHECK(nRecalc == (uint32_t)p->dwPathPoints);
    }
    CHECK(tBefore.Same());
}

TEST_CASE("d2common: a path to a blocked cell aims at a free cell beside it") {
    PATH_REQUIRE_WORLD();
    World * w = GetWorld();
    RoomListGuard tGuard(w->pRoom->pDrlgAct);
    LoadedNeighbours tNear(w->pRoom);
    GridSnapshot tBefore(w->pRoom);
    {
        int nSX = 0;
        int nSY = 0;
        REQUIRE(FindFreePoint(w->pRoom, w->nX, w->nY, 0, 12, false, &nSX, &nSY));
        Monster m(w->pRoom, nSX, nSY);
        REQUIRE(m.pUnit != nullptr);
        D2DynamicPathStrc * p = m.Path();
        // The nearest wall cell within 10 subtiles, in a loaded room.
        int nWX = -1;
        int nWY = -1;
        uint16_t nCell = 0;
        for (int r = 3; r <= 10 && nWX < 0; ++r) {
            for (int dy = -r; dy <= r && nWX < 0; ++dy) {
                for (int dx = -r; dx <= r; ++dx) {
                    if ((abs(dx) == r || abs(dy) == r) && Cell(w->pRoom, nSX + dx, nSY + dy, &nCell) && (nCell & COLBIT_WALL)) {
                        nWX = nSX + dx;
                        nWY = nSY + dy;
                        break;
                    }
                }
            }
        }
        if (nWX < 0) {
            MESSAGE("no wall near the spawn point");
            return;
        }
        // Path type 1 carries flag 0x1000: a blocked target is moved towards the start first.
        Dyn::SetPathType(p, 1);
        Dyn::SetSP1(p, nWX, nWY);
        Dyn::SetVelocities(p, kSpeed, (char *)__FILE__, __LINE__);
        const uint32_t nPoints = Dyn::CalcPath(p, m.pUnit, 1);
        // The saved target is the cell it settled on: free for the walker, or the start.
        const int nSavedX = p->tSavedTargetCoord.nX;
        const int nSavedY = p->tSavedTargetCoord.nY;
        CHECK((nSavedX != nWX || nSavedY != nWY));
        if (nPoints) {
            CHECK_FALSE(BlockedForSelf(m.pUnit, nSavedX, nSavedY));
            CHECK(abs(nSavedX - nSX) <= abs(nWX - nSX) + 5);
            CHECK(abs(nSavedY - nSY) <= abs(nWY - nSY) + 5);
        }
    }
    CHECK(tBefore.Same());
}

TEST_CASE("d2common: the real collision grids match their rooms") {
    PATH_REQUIRE_WORLD();
    World * w = GetWorld();
    RoomListGuard tGuard(w->pRoom->pDrlgAct);
    LoadedNeighbours tNear(w->pRoom);
    ROOM * pRoom = w->pRoom;
    REQUIRE(pRoom->nRoomListCount > 0);
    int nWalls = 0;
    int nFree = 0;
    for (uint32_t i = 0; i < pRoom->nRoomListCount; ++i) {
        ROOM * p = pRoom->ppRoomList[i];
        CAPTURE(i);
        REQUIRE(p->pCollisionGrid != nullptr);
        D2RoomCollisionGridStrc * g = p->pCollisionGrid;
        const int nGX = g->tCoords.nBackCornerGameX;
        const int nGY = g->tCoords.nBackCornerGameY;
        const int nGW = g->tCoords.nSizeGameX;
        const int nGH = g->tCoords.nSizeGameY;
        CHECK(nGX == p->tCoords.nBackCornerGameX);
        CHECK(nGY == p->tCoords.nBackCornerGameY);
        CHECK(nGW == p->tCoords.nSizeGameX);
        CHECK(nGH == p->tCoords.nSizeGameY);
        eCollisionFlags * pMap = g->pMapStart;
        CHECK(pMap == (eCollisionFlags *)((uint8_t *)g + offsetof(D2RoomCollisionGridStrc, aMap)));
        // The cell getters read the same array.
        for (int y = nGY; y < nGY + nGH; y += 3) {
            for (int x = nGX; x < nGX + nGW; x += 3) {
                const uint16_t n = pMap[(y - nGY) * nGW + (x - nGX)];
                CHECK(Col::CheckCollisionBlockPlayerMissile(p, x, y, 0xffff) == n);
                if (n & COLBIT_WALL) {
                    ++nWalls;
                } else {
                    ++nFree;
                }
            }
        }
    }
    // The Blood Moor is open ground with trees and rocks: both kinds of cell.
    CHECK(nWalls > 0);
    CHECK(nFree > nWalls);
}

TEST_CASE("d2common: line tests on real rooms stop at the first cell carrying the mask") {
    PATH_REQUIRE_WORLD();
    World * w = GetWorld();
    RoomListGuard tGuard(w->pRoom->pDrlgAct);
    LoadedNeighbours tNear(w->pRoom);
    ROOM * pRoom = w->pRoom;
    const int aDX[8] = {1, 1, 0, -1, -1, -1, 0, 1};
    const int aDY[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    const int aMask[3] = {COLBIT_WALL, COLBIT_WALL | COLBIT_MISSILE_BARRIER, 0x1c09};
    int nBlockedLines = 0;
    int nClearLines = 0;
    for (int s = 0; s < 6; ++s) {
        // Six start points across the room, each line up to 15 subtiles long.
        const int nX0 = pRoom->tCoords.nBackCornerGameX + 3 + s * (pRoom->tCoords.nSizeGameX - 6) / 5;
        const int nY0 = pRoom->tCoords.nBackCornerGameY + 3 + ((s * 7) % 6) * (pRoom->tCoords.nSizeGameY - 6) / 5;
        for (int d = 0; d < 8; ++d) {
            for (int nLen = 0; nLen <= 15; nLen += 5) {
                for (int k = 0; k < 3; ++k) {
                    CAPTURE(nX0);
                    CAPTURE(nY0);
                    CAPTURE(d);
                    CAPTURE(nLen);
                    CAPTURE(k);
                    // Expected: walk the cells start..end inclusive; the first one with the mask,
                    // or outside every loaded room, is where the line stops.
                    int nStopX = 0;
                    int nStopY = 0;
                    bool bBlocked = false;
                    for (int i = 0; i <= nLen; ++i) {
                        const int x = nX0 + aDX[d] * i;
                        const int y = nY0 + aDY[d] * i;
                        uint16_t n = 0;
                        if (!Cell(pRoom, x, y, &n) || (n & aMask[k])) {
                            nStopX = x;
                            nStopY = y;
                            bBlocked = true;
                            break;
                        }
                    }
                    POINT tFrom;
                    tFrom.x = nX0;
                    tFrom.y = nY0;
                    POINT tTo;
                    tTo.x = nX0 + aDX[d] * nLen;
                    tTo.y = nY0 + aDY[d] * nLen;
                    const BOOL bResult = Col::TestCollision(pRoom, &tFrom, &tTo, aMask[k]);
                    CHECK((bResult != 0) == bBlocked);
                    if (bBlocked) {
                        ++nBlockedLines;
                        CHECK(tTo.x == nStopX);
                        CHECK(tTo.y == nStopY);
                    } else {
                        ++nClearLines;
                        CHECK(tTo.x == nX0 + aDX[d] * nLen);
                        CHECK(tTo.y == nY0 + aDY[d] * nLen);
                    }
                }
            }
        }
    }
    CHECK(nBlockedLines > 0);
    CHECK(nClearLines > 0);
}

TEST_CASE("d2common: the free-spot search on a real room takes the nearest free ring") {
    PATH_REQUIRE_WORLD();
    World * w = GetWorld();
    RoomListGuard tGuard(w->pRoom->pDrlgAct);
    LoadedNeighbours tNear(w->pRoom);
    ROOM * pRoom = w->pRoom;
    const int kMask = 0x1c09;  // what the act's spawn search uses (Dungeon SpawnUnit)
    int nSearched = 0;
    for (int y = pRoom->tCoords.nBackCornerGameY + 8; y < pRoom->tCoords.nBackCornerGameY + pRoom->tCoords.nSizeGameY - 8 && nSearched < 12; y += 2) {
        for (int x = pRoom->tCoords.nBackCornerGameX + 8; x < pRoom->tCoords.nBackCornerGameX + pRoom->tCoords.nSizeGameX - 8 && nSearched < 12; x += 2) {
            if (!Col::CheckCollisionBlockAllWidth(pRoom, x, y, 1, kMask)) {
                // A free start is kept as it is.
                if (nSearched == 0) {
                    POINT t;
                    t.x = x;
                    t.y = y;
                    CHECK(Col::GetFreeCoordinatesWithMaxDistance(pRoom, &t, 1, kMask, 0, 10) == pRoom);
                    CHECK(t.x == x);
                    CHECK(t.y == y);
                }
                continue;
            }
            ++nSearched;
            CAPTURE(x);
            CAPTURE(y);
            POINT t;
            t.x = x;
            t.y = y;
            ROOM * pFound = Col::GetFreeCoordinatesWithMaxDistance(pRoom, &t, 1, kMask, 0, 8);
            if (!pFound) {
                // Nothing free within the rings 1..7.
                for (int dy = -7; dy <= 7; ++dy) {
                    for (int dx = -7; dx <= 7; ++dx) {
                        ROOM * p = Col::DungeonFindRoomGame(pRoom, x + dx, y + dy);
                        CHECK((!p || Col::CheckCollisionBlockAllWidth(p, x + dx, y + dy, 1, kMask)));
                    }
                }
                continue;
            }
            CHECK(Inside(pFound, t.x, t.y));
            CHECK(Col::CheckCollisionBlockAllWidth(pFound, t.x, t.y, 1, kMask) == 0);
            const int nRing = abs(t.x - x) > abs(t.y - y) ? abs(t.x - x) : abs(t.y - y);
            CHECK(nRing >= 1);
            CHECK(nRing < 8);
            const int nManhattan = abs(t.x - x) + abs(t.y - y);
            // No free cell on a nearer ring, none nearer by Manhattan distance on its own ring.
            for (int dy = -nRing; dy <= nRing; ++dy) {
                for (int dx = -nRing; dx <= nRing; ++dx) {
                    const int nR = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
                    ROOM * p = Col::DungeonFindRoomGame(pRoom, x + dx, y + dy);
                    if (!p || Col::CheckCollisionBlockAllWidth(p, x + dx, y + dy, 1, kMask)) {
                        continue;
                    }
                    CHECK(nR == nRing);
                    CHECK(abs(dx) + abs(dy) >= nManhattan);
                }
            }
            // Stepping two at a time only looks at every other cell of each ring.
            POINT t2;
            t2.x = x;
            t2.y = y;
            if (Col::GetFreeCoordinatesWithIncrementValue(pRoom, &t2, 1, kMask, 2)) {
                CHECK(Col::CheckCollisionBlockAllWidth(Col::DungeonFindRoomGame(pRoom, t2.x, t2.y), t2.x, t2.y, 1, kMask) == 0);
                // Rings 1, 3, 5, ...: the found cell is an odd ring away.
                const int nRing2 = abs(t2.x - x) > abs(t2.y - y) ? abs(t2.x - x) : abs(t2.y - y);
                CHECK(nRing2 % 2 == 1);
            }
            // The spiral lands on a spot a (size + 2)-square fits.
            POINT t3;
            t3.x = x;
            t3.y = y;
            ROOM * pSpiral = nullptr;
            Col::FindFreeCoordSpiral(pRoom, &t3, 1, kMask, &pSpiral);
            if (pSpiral) {
                CHECK(Col::CheckCollisionVector(pSpiral, t3.x, t3.y, 3, 3, kMask) == 0);
                CHECK(abs(t3.x - x) < 50);
                CHECK(abs(t3.y - y) < 50);
            }
        }
    }
    CHECK(nSearched > 0);
}
