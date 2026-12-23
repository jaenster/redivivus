// Redivivus' own code, not recovered from any Blizzard binary.
//
// The path helpers of Drlg/Path.cpp and Drlg/PathMisc.cpp that read a room's collision grid:
// CheckFullPath and its ray test, StepPathWithCollisionCheck, the surroundings test in front of
// FindPathAStarLocalPool, and the missile offset of ApplyMissileOffset and
// GetMissileTargetPosition. The ground is free ground of the shared game's Blood Moor
// (D2cClearSpot); a case that marks a cell blocked puts the cell back before it ends.
#include "Redivivus/Server/test/engine/d2common/d2common_world.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/D2PathTypeArg.h"
#include "Source/D2Common/Drlg/Path.h"

#include <stdlib.h>
#include <string.h>

#include <vector>

namespace {

namespace DPath = D2Common::Drlg::Path;

// The bit the cases plant to block a cell: no game code sets it on Blood Moor ground, and
// D2cCellFree counts it as taken.
constexpr int kBlockBit = COLBIT_4000;

// Sets kBlockBit on cells and clears it again when the scope ends.
struct Blocks {
    std::vector<eCollisionFlags *> tCells;
    std::vector<eCollisionFlags> tSaved;
    void Add(int nX, int nY) {
        ROOM * p = D2cRoomAt(nX, nY);
        REQUIRE(p != nullptr);
        eCollisionFlags * pCell = &p->pCollisionGrid->pMapStart[(nY - p->tCoords.nBackCornerGameY) * p->tCoords.nSizeGameX + (nX - p->tCoords.nBackCornerGameX)];
        tCells.push_back(pCell);
        tSaved.push_back(*pCell);
        *pCell = (eCollisionFlags)(*pCell | kBlockBit);
    }
    ~Blocks() {
        for (size_t i = tCells.size(); i-- > 0;) {
            *tCells[i] = tSaved[i];
        }
    }
};

D2PathPointStrc Point(int nX, int nY) {
    D2PathPointStrc t;
    t.nX = (uint16_t)nX;
    t.nY = (uint16_t)nY;
    return t;
}

// A path argument over the room that holds (nX, nY), testing single cells (pattern 0, size 0)
// against kBlockBit, with the owner's dynamic path.
D2PathTypeArg PathArg(D2cTestUnit * pOwner, int nX, int nY, int nTargetX, int nTargetY) {
    D2PathTypeArg t;
    memset(&t, 0, sizeof(t));
    t.tStartCoord = Point(nX, nY);
    t.tTargetCoord = Point(nTargetX, nTargetY);
    t.hRoomStart = D2cRoomAt(nX, nY);
    t.nCollisionPattern = COLLISION_PATTERN_NONE;
    t.nUnitSize = COLLISION_UNIT_SIZE_NONE;
    t.nCollisionMask = kBlockBit;
    t.nDistMax = 20;
    t.ptPath = &pOwner->dyn;
    pOwner->dyn.pRoom = t.hRoomStart;
    pOwner->dyn.nCollisionPattern = COLLISION_PATTERN_NONE;
    pOwner->dyn.nMoveTestCollisionMask = kBlockBit;
    return t;
}

D2PathSegmentStrc Segment(int nX0, int nY0, int nX1, int nY1, int nSpeed) {
    D2PathSegmentStrc t;
    memset(&t, 0, sizeof(t));
    t.tStart.nX = (uint16_t)nX0;
    t.tStart.nY = (uint16_t)nY0;
    t.tTarget.nX = (uint16_t)nX1;
    t.tTarget.nY = (uint16_t)nY1;
    t.nSpeed = nSpeed;
    return t;
}

}  // namespace

TEST_CASE("d2common: a full path check passes clear ground and stops at a blocked cell or step") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    int nX = 0;
    int nY = 0;
    REQUIRE(D2cClearSpot(9, 5, &nX, &nY));
    D2cTestUnit * pOwner = D2cMakeUnitAt(UNIT_MONSTER, nX, nY + 2);
    D2PathTypeArg tArg = PathArg(pOwner, nX, nY + 2, nX + 8, nY + 2);
    D2DynamicPathStrc * p = &pOwner->dyn;
    // Unit steps along the row.
    p->dwPathPoints = 0;
    for (int i = 1; i <= 8; ++i) {
        p->PathPoints[p->dwPathPoints++] = Point(nX + i, nY + 2);
    }
    CHECK(DPath::CheckFullPath(&tArg) == 1);
    // Long legs are ray-tested at the path's speed; with no speed a long leg fails.
    p->dwPathPoints = 0;
    p->PathPoints[p->dwPathPoints++] = Point(nX + 5, nY + 2);
    p->PathPoints[p->dwPathPoints++] = Point(nX + 8, nY + 4);
    p->PathPoints[p->dwPathPoints++] = Point(nX + 1, nY);
    p->dwVelocity = 0x800;
    CHECK(DPath::CheckFullPath(&tArg) == 1);
    p->dwVelocity = 0;
    CHECK(DPath::CheckFullPath(&tArg) == 0);
    p->dwVelocity = 0x800;
    {
        Blocks tBlocks;
        // A cell on the first long leg (x-major) and one on a unit step.
        tBlocks.Add(nX + 4, nY + 2);
        CHECK(DPath::CheckFullPath(&tArg) == 0);
        p->dwPathPoints = 0;
        for (int i = 1; i <= 3; ++i) {
            p->PathPoints[p->dwPathPoints++] = Point(nX + i, nY + 2);
        }
        CHECK(DPath::CheckFullPath(&tArg) == 1);
        p->PathPoints[p->dwPathPoints++] = Point(nX + 4, nY + 2);
        CHECK(DPath::CheckFullPath(&tArg) == 0);
        // A y-major leg past a blocked cell of its column.
        tBlocks.Add(nX + 7, nY + 3);
        tArg.tStartCoord = Point(nX + 7, nY);
        p->dwPathPoints = 0;
        p->PathPoints[p->dwPathPoints++] = Point(nX + 7, nY + 4);
        CHECK(DPath::CheckFullPath(&tArg) == 0);
        tArg.tStartCoord = Point(nX + 8, nY);
        p->dwPathPoints = 0;
        p->PathPoints[p->dwPathPoints++] = Point(nX + 8, nY + 4);
        CHECK(DPath::CheckFullPath(&tArg) == 1);
    }
    // An empty path is valid.
    p->dwPathPoints = 0;
    CHECK(DPath::CheckFullPath(&tArg) == 1);
    free(pOwner);
}

TEST_CASE("d2common: stepping a segment with collision checks walks to the target unless blocked") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    int nX = 0;
    int nY = 0;
    REQUIRE(D2cClearSpot(9, 5, &nX, &nY));
    D2cTestUnit * pOwner = D2cMakeUnitAt(UNIT_MONSTER, nX, nY);
    D2PathTypeArg tArg = PathArg(pOwner, nX, nY, nX + 8, nY);
    // No speed, or already at the target (UpdatePathVelocityAndDirection zeroes the speed): 0.
    D2PathSegmentStrc t = Segment(nX, nY + 1, nX + 8, nY + 1, 0);
    CHECK(DPath::StepPathWithCollisionCheck(&tArg, &t) == 0);
    t = Segment(nX + 3, nY + 1, nX + 3, nY + 1, 0x100);
    CHECK(DPath::StepPathWithCollisionCheck(&tArg, &t) == 0);
    // Along x, along y and diagonally over free ground.
    t = Segment(nX, nY + 1, nX + 8, nY + 1, 0x100);
    CHECK(DPath::StepPathWithCollisionCheck(&tArg, &t) == 1);
    t = Segment(nX + 2, nY, nX + 2, nY + 4, 0x100);
    CHECK(DPath::StepPathWithCollisionCheck(&tArg, &t) == 1);
    t = Segment(nX + 1, nY, nX + 5, nY + 4, 0x200);
    CHECK(DPath::StepPathWithCollisionCheck(&tArg, &t) == 1);
    {
        Blocks tBlocks;
        tBlocks.Add(nX + 5, nY + 1);
        t = Segment(nX, nY + 1, nX + 8, nY + 1, 0x100);
        CHECK(DPath::StepPathWithCollisionCheck(&tArg, &t) == 0);
        // The row below is still clear.
        t = Segment(nX, nY + 2, nX + 8, nY + 2, 0x100);
        CHECK(DPath::StepPathWithCollisionCheck(&tArg, &t) == 1);
        // A mask without the bit does not see it.
        tArg.nCollisionMask = COLBIT_WALL;
        t = Segment(nX, nY + 1, nX + 8, nY + 1, 0x100);
        CHECK(DPath::StepPathWithCollisionCheck(&tArg, &t) == 1);
    }
    free(pOwner);
}

TEST_CASE("d2common: the local A* gives up at once when all eight cells around a target unit are blocked") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    int nX = 0;
    int nY = 0;
    REQUIRE(D2cClearSpot(9, 5, &nX, &nY));
    // Target at the centre of a 5 x 5 box; the start three cells left of the box.
    const int nTX = nX + 6;
    const int nTY = nY + 2;
    D2cTestUnit * pOwner = D2cMakeUnitAt(UNIT_MONSTER, nX, nTY);
    D2cTestUnit * pTarget = D2cMakeUnitAt(UNIT_MONSTER, nTX, nTY);
    D2PathTypeArg tArg = PathArg(pOwner, nX, nTY, nTX, nTY);
    tArg.nIdaStarVariable = 1;
    pOwner->dyn.pTargetUnit = &pTarget->u;
    // sCheckSurroundingCollisions tries (-2,-2), (-2,+2), (+2,-2), (+2,+2), (-2,0), (0,-2),
    // (+2,0) and (0,+2) in turn; the first free one lets the search run.
    const int aCells[8][2] = {{-2, -2}, {-2, 2}, {2, -2}, {2, 2}, {-2, 0}, {0, -2}, {2, 0}, {0, 2}};
    for (int nFree = 0; nFree <= 8; ++nFree) {
        CAPTURE(nFree);
        Blocks tBlocks;
        for (int i = 0; i < (int)_countof(aCells); ++i) {
            if (i != nFree) {
                tBlocks.Add(nTX + aCells[i][0], nTY + aCells[i][1]);
            }
        }
        pOwner->dyn.dwPathPoints = 0;
        const int nPoints = DPath::FindPathAStarLocalPool(&tArg);
        if (nFree == 8) {
            CHECK(nPoints == 0);
            CHECK(pOwner->dyn.dwPathPoints == 0);
        } else {
            CHECK(nPoints > 0);
        }
    }
    free(pTarget);
    free(pOwner);
}

TEST_CASE("d2common: a missile offset moves the target point by its radius around the target's facing") {
    D2cTestUnit * pMissile = D2cMakeUnitAt(UNIT_MISSILE, 100, 200);
    D2cTestUnit * pTarget = D2cMakeUnitAt(UNIT_MONSTER, 300, 400);
    D2DynamicPathStrc * p = &pMissile->dyn;
    p->pTargetUnit = &pTarget->u;
    const int aRadius[3] = {6, 20, 33};
    for (int r = 0; r < (int)_countof(aRadius); ++r) {
        for (int nDir = 0; nDir < 64; nDir += 7) {
            CAPTURE(r);
            CAPTURE(nDir);
            const int nRadius = aRadius[r];
            pTarget->dyn.nDirection = (uint8_t)nDir;
            p->nMissileOffset = (uint8_t)nRadius;
            p->tTargetCoord = Point(1000, 2000);
            DPath::ApplyMissileOffset(p);
            const int nDX = p->tTargetCoord.nX - 1000;
            const int nDY = p->tTargetCoord.nY - 2000;
            // A point on the circle of that radius, each axis truncated toward 0.
            const int nD2 = nDX * nDX + nDY * nDY;
            CHECK(nD2 <= nRadius * nRadius);
            CHECK(nD2 >= (nRadius - 2) * (nRadius - 2));
            // GetMissileTargetPosition puts the same offset on the target unit's position.
            D2PathPointStrc tOut = Point(0, 0);
            DPath::GetMissileTargetPosition(&tOut, p);
            CHECK(tOut.nX == 300 + nDX);
            CHECK(tOut.nY == 400 + nDY);
        }
    }
    // With no offset the target point is the target unit's own.
    pTarget->dyn.nDirection = 0;
    p->nMissileOffset = 0;
    p->tTargetCoord = Point(50, 60);
    D2PathPointStrc tOut = Point(0, 0);
    DPath::GetMissileTargetPosition(&tOut, p);
    CHECK(tOut.nX == 300);
    CHECK(tOut.nY == 400);
    free(pTarget);
    free(pMissile);
}
