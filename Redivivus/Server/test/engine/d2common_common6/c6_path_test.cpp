// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's dynamic paths (Path/Path.cpp): where CalcPath aims a monster's path at a target unit
// that is a door, another object or an item (sResolveTargetPosition, AimAtDoorSide). The
// monster stands on the shared game's free ground; the targets are units built here.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/Path/Path.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/d2common/d2common_world.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <utility>
#include <vector>

namespace c6path {

namespace Dyn = D2Common::PATH::DynamicPath;

const int kZombie1 = 7;   // monstats.txt hcIdx of zombie1

struct SavedTarget {
    int nX;
    int nY;
};

// CalcPath from pMon's dynamic path toward pTarget (path type 2, toward), returning the target
// cell it stored in tSavedTargetCoord; the path's own fields are put back afterwards.
SavedTarget AimAt(D2UnitStrc * pMon, D2UnitStrc * pTarget) {
    D2DynamicPathStrc * p = pMon->pPath.pDynamicPath;
    const int nType = p->ePathType;
    const uint32_t nFlags = p->nFlags;
    p->ePathType = 2;
    p->nFlags &= ~(0x800u | 0x1000u);
    p->pTargetUnit = pTarget;
    p->tSavedTargetCoord.nX = 0;
    p->tSavedTargetCoord.nY = 0;
    Dyn::CalcPath(p, pMon, 1);
    SavedTarget t = {p->tSavedTargetCoord.nX, p->tSavedTargetCoord.nY};
    p->pTargetUnit = nullptr;
    p->ePathType = nType;
    p->nFlags = nFlags;
    p->dwPathPoints = 0;
    p->nPathPointIndex = 0;
    return t;
}

// CalcPath for pMon as if it were a player, with flag 0x1000 (route around a blocked target),
// toward (nTx, nTy) with walls (collision flag 1) at (nTx, nTy) and (nWx, nWy). The path tests
// only flag 1 on the single cell (pattern none, which also adds and removes no collision of the
// walker's own). Returns tSavedTargetCoord; puts everything back.
SavedTarget AroundWall(D2UnitStrc * pMon, int nTx, int nTy, int nWx, int nWy) {
    D2DynamicPathStrc * p = pMon->pPath.pDynamicPath;
    D2RoomStrc * pRoom = p->pRoom;
    const int nType = p->ePathType;
    const uint32_t nFlags = p->nFlags;
    const eD2CollisionShapeType ePattern = p->nCollisionPattern;
    const int nMask = p->nMoveTestCollisionMask;
    D2Common::Collision::AddCollision(pRoom, nTx, nTy, (eCollisionFlags)1);
    D2Common::Collision::AddCollision(pRoom, nWx, nWy, (eCollisionFlags)1);
    p->ePathType = 2;
    p->nFlags = (nFlags & ~0x800u) | 0x1000u;
    p->nCollisionPattern = COLLISION_PATTERN_NONE;
    p->nMoveTestCollisionMask = 1;
    p->pTargetUnit = nullptr;
    p->tTargetCoord.nX = (uint16_t)nTx;
    p->tTargetCoord.nY = (uint16_t)nTy;
    p->tSavedTargetCoord.nX = 0;
    p->tSavedTargetCoord.nY = 0;
    pMon->eUnitType = UNIT_PLAYER;
    Dyn::CalcPath(p, pMon, 1);
    pMon->eUnitType = UNIT_MONSTER;
    SavedTarget t = {p->tSavedTargetCoord.nX, p->tSavedTargetCoord.nY};
    D2Common::Collision::RemoveCollision(pRoom, nWx, nWy, 1);
    D2Common::Collision::RemoveCollision(pRoom, nTx, nTy, 1);
    p->ePathType = nType;
    p->nFlags = nFlags;
    p->nCollisionPattern = ePattern;
    p->nMoveTestCollisionMask = nMask;
    p->dwPathPoints = 0;
    p->nPathPointIndex = 0;
    return t;
}

// Declared before the case's scope, so it runs its end after the scope has freed the case's
// units: the free ground the scope picked (with its margin of 2) is free again, and the act's
// room seeds, which spawning advances and the scope does not restore, are put back so later
// cases spawn as they would without this one.
struct RestoresGround {
    std::vector<std::pair<D2RoomStrc *, D2SeedStrc>> tSeeds;
    RestoresGround() {
        for (D2RoomStrc * r : D2cActRooms()) {
            tSeeds.push_back(std::make_pair(r, r->sSeed));
        }
    }
    ~RestoresGround() {
        for (size_t i = 0; i < tSeeds.size(); i++) {
            tSeeds[i].first->sSeed = tSeeds[i].second;
        }
        const D2cBase & tBase = D2cSpawnBase();
        if (tBase.bFound) {
            CHECK(D2cAreaFree(tBase.nX, tBase.nY, 8, 5, 2));
        }
    }
};

D2cTestUnit * Door(int nX, int nY, int nOrientation) {
    D2cTestUnit * t = D2cMakeUnitAt(UNIT_OBJECT, nX, nY);
    t->objTxt.IsDoor = 1;
    t->objTxt.Orientation = (uint8_t)nOrientation;
    return t;
}

}  // namespace c6path

// sResolveTargetPosition takes the target unit's cell; for a door (objects.txt IsDoor) it aims
// two subtiles past it on the side the unit stands (AimAtDoorSide): along y for orientation 1,
// along x otherwise, minus 2 when the unit is before the door, plus 2 when not. Another object
// and an item are aimed at as they stand.
TEST_CASE("d2common: c6 path a path at a door aims two subtiles to the walker's side") {
    D2C_REQUIRE_WORLD();
    using namespace c6path;
    RestoresGround tAfter;
    D2cScope tScope;
    REQUIRE(D2cSpawnBase().bFound);
    const int bx = D2cSpawnBase().nX;
    const int by = D2cSpawnBase().nY;
    D2UnitStrc * pMon = D2cSpawnMonster(kZombie1, 3, 2);
    REQUIRE(pMon != nullptr);
    REQUIRE(D2cX(pMon) == bx + 3);
    REQUIRE(D2cY(pMon) == by + 2);

    D2cTestUnit * east = Door(bx + 7, by + 2, 0);
    SavedTarget t = AimAt(pMon, &east->u);
    CHECK(t.nX == bx + 5);
    CHECK(t.nY == by + 2);
    D2cTestUnit * west = Door(bx + 0, by + 2, 0);
    t = AimAt(pMon, &west->u);
    CHECK(t.nX == bx + 2);
    CHECK(t.nY == by + 2);

    D2cTestUnit * south = Door(bx + 5, by + 4, 1);
    t = AimAt(pMon, &south->u);
    CHECK(t.nX == bx + 5);
    CHECK(t.nY == by + 2);
    D2cTestUnit * north = Door(bx + 5, by + 0, 1);
    t = AimAt(pMon, &north->u);
    CHECK(t.nX == bx + 5);
    CHECK(t.nY == by + 2);

    D2cTestUnit * chest = D2cMakeUnitAt(UNIT_OBJECT, bx + 6, by + 1);
    t = AimAt(pMon, &chest->u);
    CHECK(t.nX == bx + 6);
    CHECK(t.nY == by + 1);

    D2cTestItem * item = D2cMakeItem(0, 77);
    item->path.nPosX = bx + 6;
    item->path.nPosY = by + 3;
    t = AimAt(pMon, &item->u);
    CHECK(t.nX == bx + 6);
    CHECK(t.nY == by + 3);

    free(item);
    free(chest);
    free(north);
    free(south);
    free(west);
    free(east);
}

// A player's blocked target (flag 0x1000) is moved to the first free cell back toward the start
// (sFindAlternateAroundObstacle): straight back is walled too, so it takes the diagonal, one off
// the line. A player's endpoint is then pushed on in the direction of travel up to distance 5
// (sExtendPathEndpoint, Windows 00648050): from distance 2 three steps of (+1, 0), the step read
// from the 81-entry table at 006eb490 indexed by dx + 9 * dy for x and dy + 9 * dx for y
// (dx 2, dy +-1: entries 11 and -7 give 1, 19 and 17 give 0).
TEST_CASE("d2common: c6 path a player's blocked target steps aside and extends eastward") {
    D2C_REQUIRE_WORLD();
    using namespace c6path;
    RestoresGround tAfter;
    D2cScope tScope;
    REQUIRE(D2cSpawnBase().bFound);
    const int bx = D2cSpawnBase().nX;
    const int by = D2cSpawnBase().nY;
    D2UnitStrc * pMon = D2cSpawnMonster(kZombie1, 4, 2);
    REQUIRE(pMon != nullptr);
    REQUIRE(D2cX(pMon) == bx + 4);
    REQUIRE(D2cY(pMon) == by + 2);
    SavedTarget t = AroundWall(pMon, bx + 7, by + 2, bx + 6, by + 2);
    CHECK(t.nX == bx + 9);
    CHECK((t.nY == by + 1 || t.nY == by + 3));
}

// The same toward the west (dx -2, dy +-1): x steps from entries 7 / -11 (-1), y from -17 / -19
// (0). Our gaPathDirectionStepDeltas holds only the table's upper 41 entries (006eb490 on), so
// a negative index reads before the array: OURS, out of bounds on every target; the Windows
// table runs from 006eb3f0 (81 dwords, centre 006eb490).
TEST_CASE("d2common: c6 path a player's blocked target steps aside and extends westward"
          * doctest::may_fail()) {
    D2C_REQUIRE_WORLD();
    using namespace c6path;
    RestoresGround tAfter;
    D2cScope tScope;
    REQUIRE(D2cSpawnBase().bFound);
    const int bx = D2cSpawnBase().nX;
    const int by = D2cSpawnBase().nY;
    D2UnitStrc * pMon = D2cSpawnMonster(kZombie1, 4, 2);
    REQUIRE(pMon != nullptr);
    REQUIRE(D2cX(pMon) == bx + 4);
    REQUIRE(D2cY(pMon) == by + 2);
    SavedTarget t = AroundWall(pMon, bx + 1, by + 2, bx + 2, by + 2);
    CHECK(t.nX == bx - 1);
    CHECK((t.nY == by + 1 || t.nY == by + 3));
}
