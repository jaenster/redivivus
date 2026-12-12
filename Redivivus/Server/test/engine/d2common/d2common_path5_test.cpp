// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's dynamic paths, fifth round (Path/Path.cpp, Path/PathWF.cpp): the direction, flag,
// collision-type and velocity setters on hand-built paths, the roomless collision width, the
// periodic recalculation counter, the collinear waypoint simplifier, and on the shared game a
// missile's circular and direct paths and a monster's corpse collision restored by base id.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/Drlg/Path.h"
#include "Source/D2Common/Path/Path.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/d2common/d2common_world.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>

namespace Dyn = D2Common::PATH::DynamicPath;
namespace DPath = D2Common::Drlg::Path;

namespace {

const int kZombie1 = 7;   // monstats.txt hcIdx of zombie1
const int kArrow = 0;     // missiles.txt row 0, arrow

D2PathPointStrc Pt(int nX, int nY) {
    D2PathPointStrc t;
    t.nX = (uint16_t)nX;
    t.nY = (uint16_t)nY;
    return t;
}

int Dist2(int nX0, int nY0, int nX1, int nY1) {
    return (nX1 - nX0) * (nX1 - nX0) + (nY1 - nY0) * (nY1 - nY0);
}

}  // namespace

// SetDirection (Path.cpp): missiles, objects and items face the new direction at once, but a
// missile whose path carries flag 0x40 keeps its facing.
TEST_CASE("d2common: SetDirection leaves a missile with path flag 0x40 facing where it was") {
    D2cTestUnit * m = D2cMakeUnitAt(UNIT_MISSILE, 10, 10);
    m->u.eUnitType = UNIT_MISSILE;
    m->dyn.nDirection = 5;
    Dyn::SetDirection(&m->dyn, 20);
    int nDir = m->dyn.nDirection;
    CHECK(nDir == 20);
    m->dyn.nFlags |= 0x40;
    Dyn::SetDirection(&m->dyn, 33);
    nDir = m->dyn.nDirection;
    CHECK(nDir == 20);
    int nNew = m->dyn.nNewDirection;
    CHECK(nNew == 0);
    free(m);

    // An item owning a dynamic path takes the direction, masked to six bits, at once.
    D2cTestUnit * it = D2cMakeUnit(UNIT_ITEM);
    it->dyn.pOwner = &it->u;
    Dyn::SetDirection(&it->dyn, 0x40 + 9);
    nDir = it->dyn.nDirection;
    CHECK(nDir == 9);
    free(it);
}

TEST_CASE("d2common: path flag 0x20 clears and the null-path setters do nothing") {
    D2cTestUnit * t = D2cMakeUnitAt(UNIT_MONSTER, 10, 10);
    t->dyn.nFlags = 0x21;
    Dyn::SetUnsetFlags0x20(&t->dyn, 0);
    int nFlags = t->dyn.nFlags;
    CHECK(nFlags == 0x1);
    CHECK(Dyn::GetFlags0x20(&t->dyn) == 0);
    Dyn::SetUnsetFlags0x20(&t->dyn, 1);
    CHECK(Dyn::GetFlags0x20(&t->dyn) != 0);
    free(t);
    // Each returns at once on a null path (0018101b, 001810eb, 0018111b).
    Dyn::OverwriteDistanceAndMaxDistance(nullptr, 5);
    Dyn::SetUnsetFlags0x40(nullptr, 1);
    Dyn::SetStepNum(nullptr, 5);
}

// ChangeCollisionType (001809a8) on a path in no room only records the new flag.
TEST_CASE("d2common: changing the collision type of a roomless path only stores it") {
    D2cTestUnit * t = D2cMakeUnitAt(UNIT_MONSTER, 10, 10);
    t->dyn.nCollisionFlag = 0x100;
    Dyn::ChangeCollisionType(&t->dyn, 0x8000);
    CHECK(Dyn::GetCollisionType(&t->dyn) == 0x8000);
    t->u.eUnitType = UNIT_MISSILE;
    Dyn::ChangeCollisionType(&t->dyn, 0x4);
    CHECK(Dyn::GetCollisionType(&t->dyn) == 0x4);
    free(t);
}

// RestoreVelocityAndPathType (00180f75): flag 0x8000 puts the saved velocity back; a non-player
// path goes back to its previous type only under flag 0x2000.
TEST_CASE("d2common: a monster path without flag 0x2000 keeps its type when restored") {
    D2cTestUnit * t = D2cMakeUnitAt(UNIT_MONSTER, 10, 10);
    t->dyn.ePathType = 7;
    t->dyn.dwPrevPathType = 2;
    t->dyn.dwVelocity = 0x100;
    t->dyn.nCurrentVelocity = 0x900;
    t->dyn.nFlags = 0x8000;
    Dyn::RestoreVelocityAndPathType(&t->dyn);
    int nType = t->dyn.ePathType;
    int nVel = t->dyn.dwVelocity;
    CHECK(nType == 7);
    CHECK(nVel == 0x900);

    // Without 0x8000 the velocity stays.
    t->dyn.nFlags = 0;
    t->dyn.dwVelocity = 0x100;
    Dyn::RestoreVelocityAndPathType(&t->dyn);
    nVel = t->dyn.dwVelocity;
    nType = t->dyn.ePathType;
    CHECK(nVel == 0x100);
    CHECK(nType == 7);
    free(t);
}

// UpdateCollisionWidth (Path.cpp) with no room: the pattern becomes GetInteractSize of the path's
// unit size, which for a player is gaUnitTypeInteractSizes {0, 1, 1, 2}.
TEST_CASE("d2common: a roomless player's collision pattern follows its unit size") {
    const int aExpected[4] = {0, 1, 1, 2};
    for (int i = 0; i < (int)_countof(aExpected); ++i) {
        CAPTURE(i);
        D2cTestUnit * t = D2cMakeUnitAt(UNIT_PLAYER, 10, 10);
        t->dyn.nUnitSize = i;
        t->dyn.nCollisionPattern = (eD2CollisionShapeType)7;
        Dyn::UpdateCollisionWidth(&t->u);
        int nPattern = t->dyn.nCollisionPattern;
        CHECK(nPattern == aExpected[i]);
        free(t);
    }
}

// PeriodicPathRecalc (Path.cpp): for a unit with flags-ex bit 13 and not flags bit 21, every second
// call resets the counter and, when the unit already stands on its target, stops there.
TEST_CASE("d2common: the periodic recalculation counts to two and stops at a reached target") {
    D2cTestUnit * t = D2cMakeUnitAt(UNIT_MONSTER, 30, 40);
    t->u.eUnitFlagsEx = (eD2UnitFlagsEx)(1 << 13);
    t->dyn.tTargetCoord = Pt(30, 40);
    Dyn::PeriodicPathRecalc(&t->u);
    int n = t->dyn.nSavedPathPoints;
    CHECK(n == 1);
    Dyn::PeriodicPathRecalc(&t->u);
    n = t->dyn.nSavedPathPoints;
    CHECK(n == 0);
    CHECK(D2Common::PATH::Path::HasReachedTarget(&t->u) == 1);
    // Bit 21 of the unit flags turns it off.
    t->u.eUnitFlags = (eD2UnitFlags)(1 << 21);
    Dyn::PeriodicPathRecalc(&t->u);
    n = t->dyn.nSavedPathPoints;
    CHECK(n == 0);
    free(t);
}

// SimplifyCollinearWaypoints (00182eb8): a run of equal steps collapses to its last point; a turn
// keeps the corner; one point is copied as it is.
TEST_CASE("d2common: collinear waypoints collapse to the corners and the end") {
    D2PathPointStrc aDst[8];
    D2PathPointStrc aOne[1] = {Pt(7, 9)};
    aDst[0] = Pt(0, 0);
    CHECK(DPath::SimplifyCollinearWaypoints(Pt(6, 9), aDst, aOne, 1) == 1);
    int nX = aDst[0].nX;
    int nY = aDst[0].nY;
    CHECK(nX == 7);
    CHECK(nY == 9);
    CHECK(DPath::SimplifyCollinearWaypoints(Pt(6, 9), aDst, aOne, 0) == 0);

    // Straight east: only the end remains.
    D2PathPointStrc aLine[3] = {Pt(1, 0), Pt(2, 0), Pt(3, 0)};
    CHECK(DPath::SimplifyCollinearWaypoints(Pt(0, 0), aDst, aLine, 3) == 1);
    nX = aDst[0].nX;
    nY = aDst[0].nY;
    CHECK(nX == 3);
    CHECK(nY == 0);

    // East then south: the corner (2,0) and the end (2,2).
    D2PathPointStrc aL[4] = {Pt(1, 0), Pt(2, 0), Pt(2, 1), Pt(2, 2)};
    CHECK(DPath::SimplifyCollinearWaypoints(Pt(0, 0), aDst, aL, 4) == 2);
    nX = aDst[0].nX;
    nY = aDst[0].nY;
    CHECK(nX == 2);
    CHECK(nY == 0);
    nX = aDst[1].nX;
    nY = aDst[1].nY;
    CHECK(nX == 2);
    CHECK(nY == 2);
}

// CalcPath hands a missile's path (flag 0x40000) to sCalcMissilePath: type 14 spirals out in 77
// steps from where the missile is (BuildCircularPathPoints), type 4 goes straight at a target
// under 100 subtiles away and gives up, clearing flag 0x20, on one farther off.
TEST_CASE("d2common: a missile's circular path has 77 points and its direct path stops at 100 subtiles") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    REQUIRE(D2cSpawnBase().bFound);
    D2UnitStrc * pMon = D2cSpawnMonster(kZombie1, 2, 2);
    REQUIRE(pMon != nullptr);
    D2UnitStrc * pMissile = D2cFire(pMon, kArrow, 1, D2cX(pMon) + 6, D2cY(pMon));
    REQUIRE(pMissile != nullptr);
    D2DynamicPathStrc * p = pMissile->pPath.pDynamicPath;
    REQUIRE(p != nullptr);
    REQUIRE((p->nFlags & 0x40000) != 0);
    const int nX0 = D2cX(pMissile);
    const int nY0 = D2cY(pMissile);

    p->ePathType = 0xe;
    const uint32_t nPoints = Dyn::CalcPath(p, pMissile, 0);
    CHECK(nPoints == 77);
    int nCount = p->dwPathPoints;
    CHECK(nCount == 77);
    CHECK((p->nFlags & 0x20) != 0);
    // An outward spiral: no point repeats the one before it, and it ends farther out than it began.
    int nPrevX = nX0;
    int nPrevY = nY0;
    for (int i = 0; i < 77; ++i) {
        const int nX = p->PathPoints[i].nX;
        const int nY = p->PathPoints[i].nY;
        CHECK((nX != nPrevX || nY != nPrevY));
        nPrevX = nX;
        nPrevY = nY;
    }
    CHECK(Dist2(nX0, nY0, nPrevX, nPrevY) > Dist2(nX0, nY0, p->PathPoints[0].nX, p->PathPoints[0].nY));

    // Direct: 100 subtiles or more on one axis is too far (sBuildDirectPathToTarget).
    p->ePathType = 4;
    p->pTargetUnit = nullptr;
    p->tTargetCoord = Pt(nX0 + 100, nY0);
    CHECK(Dyn::CalcPath(p, pMissile, 0) == 0);
    CHECK((p->nFlags & 0x20) == 0);
    p->tTargetCoord = Pt(nX0, nY0 - 100);
    CHECK(Dyn::CalcPath(p, pMissile, 0) == 0);
    p->tTargetCoord = Pt(nX0 + 5, nY0 + 3);
    CHECK(Dyn::CalcPath(p, pMissile, 0) == 1);
    CHECK((p->nFlags & 0x20) != 0);
    int nTX = p->PathPoints[0].nX;
    int nTY = p->PathPoints[0].nY;
    CHECK(nTX == nX0 + 5);
    CHECK(nTY == nY0 + 3);
}

// RestoreMonsterCollision (00180a66): a corpse (collision type 0x8000) of base id 0x26, 0x9d,
// 0x9e or 0x13f comes back with the small no-presence pattern; the restored type is 0x100.
TEST_CASE("d2common: the listed base ids restore their corpse with the small no-presence pattern") {
    D2C_REQUIRE_WORLD();
    const int aBase[4] = {0x26, 0x9d, 0x9e, 0x13f};
    int nTried = 0;
    for (int i = 0; i < (int)_countof(aBase); ++i) {
        CAPTURE(aBase[i]);
        D2cScope tScope;
        if (!D2cSpawnBase().bFound) {
            continue;
        }
        D2UnitStrc * pMon = D2cSpawnMonster(aBase[i], 3, 2);
        if (!pMon) {
            continue;  // not every row spawns as a plain monster
        }
        ++nTried;
        CHECK(D2Common::DATATBLS::MonsterTbls::MonStatsGetBaseId(pMon) == aBase[i]);
        D2DynamicPathStrc * p = pMon->pPath.pDynamicPath;
        Dyn::SetCorpseCollision(pMon, 0);
        CHECK(Dyn::GetCollisionType(p) == 0x8000);
        Dyn::RestoreMonsterCollision(pMon, 0);
        CHECK(Dyn::GetCollisionType(p) == 0x100);
        int nPattern = p->nCollisionPattern;
        CHECK(nPattern == COLLISION_PATTERN_SMALL_NO_PRESENCE);
    }
    CHECK(nTried > 0);
}

// AdvanceUnitAlongPath (00183964) applies the acceleration every fifth frame
// (sUpdateVelocityWithAcceleration): past the maximum the velocity is clamped and the
// acceleration dropped; below zero it is clamped to 0, and a path with no velocity stops.
TEST_CASE("d2common: path acceleration clamps the velocity to its maximum and to zero") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    REQUIRE(D2cSpawnBase().bFound);
    D2UnitStrc * pMon = D2cSpawnMonster(kZombie1, 0, 2);
    REQUIRE(pMon != nullptr);
    D2UnitStrc * pMissile = D2cFire(pMon, kArrow, 1, D2cX(pMon) + 7, D2cY(pMon));
    REQUIRE(pMissile != nullptr);
    D2DynamicPathStrc * p = pMissile->pPath.pDynamicPath;
    REQUIRE((p->nFlags & 0x40000) != 0);
    const int nX0 = D2cX(pMissile);
    const int nY0 = D2cY(pMissile);

    p->ePathType = 4;
    p->pTargetUnit = nullptr;
    p->tTargetCoord = Pt(nX0 + 7, nY0);
    REQUIRE(Dyn::CalcPath(p, pMissile, 0) == 1);
    p->dwVelocity = 0x100;
    p->nMaxVelocity = 0x200;
    p->nAcceleration = 0x1000;
    p->nAccelerationCounter = 4;
    D2Common::PATH::Path::AdvanceUnitAlongPath(pMissile, 0);
    int nVel = p->dwVelocity;
    int nAcc = p->nAcceleration;
    int nCounter = p->nAccelerationCounter;
    CHECK(nVel == 0x200);
    CHECK(nAcc == 0);
    CHECK(nCounter == 0);

    p->tTargetCoord = Pt(D2cX(pMissile) + 7, D2cY(pMissile));
    REQUIRE(Dyn::CalcPath(p, pMissile, 0) == 1);
    p->dwVelocity = 0x100;
    p->nAcceleration = -0x1000;
    p->nAccelerationCounter = 4;
    CHECK(D2Common::PATH::Path::AdvanceUnitAlongPath(pMissile, 0) == 0);
    nVel = p->dwVelocity;
    CHECK(nVel == 0);
    CHECK((p->nFlags & 0x20) == 0);
    nCounter = p->dwPathPoints;
    CHECK(nCounter == 0);
}
