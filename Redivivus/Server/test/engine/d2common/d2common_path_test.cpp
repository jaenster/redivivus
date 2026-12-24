// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's path helpers (cases of redivivus_engine_test): the 64-direction table of
// DrlgPathCalcDirectionVector (Path/Step.cpp), and the D2DynamicPathStrc accessors and turning
// logic of Path/Path.cpp, on paths built here. No case needs the tables.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/Path/Path.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace Path = D2Common::PATH::Path;
namespace DynPath = D2Common::PATH::DynamicPath;

namespace {

// A zeroed dynamic path: no owner, no room, path type 0.
struct PathFixture {
    D2DynamicPathStrc * p;
    PathFixture() : p((D2DynamicPathStrc *)calloc(1, sizeof(D2DynamicPathStrc))) {}
    ~PathFixture() { free(p); }
};

// A zeroed unit of a type, for a path's owner.
struct UnitFixture {
    UNIT * p;
    explicit UnitFixture(UNIT_TYPE eType) : p((UNIT *)calloc(1, sizeof(UNIT))) { p->eType = eType; }
    ~UnitFixture() { free(p); }
};

// The direction from tile (x0,y0) to tile (x1,y1), as Units::GetDirectionToCoords asks it.
uint32_t Dir(int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    return Path::DrlgPathGetDirectionFromCoords((uint32_t)x0, y0, x1, y1);
}

// The unit vector DrlgPathCalcDirectionVector writes, from tile centres.
POINT Vec(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t * pDir) {
    POINT tFrom;
    POINT tTo;
    tFrom.x = (x0 << 16) + 0x8000;
    tFrom.y = (y0 << 16) + 0x8000;
    tTo.x = (x1 << 16) + 0x8000;
    tTo.y = (y1 << 16) + 0x8000;
    POINT tVec;
    tVec.x = 0;
    tVec.y = 0;
    Path::DrlgPathCalcDirectionVector(&tVec, pDir, tFrom, tTo);
    return tVec;
}

}  // namespace

// The expected directions are worked by hand through DrlgPathCalcDirectionVector (1.14d mac
// 001834c5): the ratio index 0x7f*minor/major picks a row of gaPathDirectionVectors, then the
// octant corrections (axis swap: (-1-d)&0xf, -Y: (-1-d)&0x1f, +X: (-1-d)&0x3f) and +8.
TEST_CASE("d2common: the four diagonals give directions 0, 15, 32 and 47") {
    CHECK(Dir(0, 0, 1, 1) == 0);    // row 127 (dir 7), +X: 56, +8 = 0
    CHECK(Dir(1, 0, 0, 1) == 15);   // -X keeps 7, +8
    CHECK(Dir(1, 1, 0, 0) == 32);   // -Y: 24, -X keeps it, +8
    CHECK(Dir(0, 1, 1, 0) == 47);   // -Y: 24, +X: 39, +8
}

TEST_CASE("d2common: the four axes give directions 7, 23, 40 and 56") {
    CHECK(Dir(0, 0, 0, 5) == 7);    // +Y: row 0, +X (equal x counts as +): 63, +8
    CHECK(Dir(5, 0, 0, 0) == 23);   // -X: swapped row 0 gives 15, +8
    CHECK(Dir(0, 5, 0, 0) == 40);   // -Y: 31, +X: 32, +8
    CHECK(Dir(0, 0, 5, 0) == 56);   // +X: swapped 15, +X: 48, +8
}

TEST_CASE("d2common: the direction vector is the table row, signed by the octant") {
    uint32_t nDir = 0xdead;
    POINT t = Vec(0, 0, 1, 1, &nDir);
    CHECK(nDir == 0);
    CHECK(t.x == 0xb50);
    CHECK(t.y == 0xb50);

    t = Vec(1, 1, 0, 0, &nDir);
    CHECK(nDir == 32);
    CHECK(t.x == -0xb50);
    CHECK(t.y == -0xb50);

    t = Vec(0, 0, 5, 0, &nDir);
    CHECK(nDir == 56);
    CHECK(t.x == 0x1000);
    CHECK(t.y == 0);

    t = Vec(0, 5, 0, 0, &nDir);
    CHECK(nDir == 40);
    CHECK(t.x == 0);
    CHECK(t.y == -0x1000);

    // (3,10): ratio 0x7f*3/10 = 38, row 38 is {0x496, 0xf54, 2}; both positive: (-1-2)&0x3f = 61, +8 = 5.
    t = Vec(0, 0, 3, 10, &nDir);
    CHECK(nDir == 5);
    CHECK(t.x == 0x496);
    CHECK(t.y == 0xf54);

    // (10,3): the same row with the axes swapped: x/y exchanged, (-1-2)&0xf = 13, +X: 50, +8 = 58.
    t = Vec(0, 0, 10, 3, &nDir);
    CHECK(nDir == 58);
    CHECK(t.x == 0xf54);
    CHECK(t.y == 0x496);
}

TEST_CASE("d2common: every direction vector has length 0x1000 and the signs of the move") {
    for (int dx = -6; dx <= 6; ++dx) {
        for (int dy = -6; dy <= 6; ++dy) {
            if (!dx && !dy) {
                continue;
            }
            uint32_t nDir = 0;
            POINT t = Vec(100, 100, 100 + dx, 100 + dy, &nDir);
            CAPTURE(dx);
            CAPTURE(dy);
            CHECK(nDir < 64);
            const double fLen2 = (double)t.x * t.x + (double)t.y * t.y;
            CHECK(fLen2 > 0xfe0 * 0xfe0);
            CHECK(fLen2 < 0x1010 * 0x1010);
            if (dx > 0) CHECK(t.x >= 0);
            if (dx < 0) CHECK(t.x <= 0);
            if (dy > 0) CHECK(t.y >= 0);
            if (dy < 0) CHECK(t.y <= 0);
        }
    }
}

// World coordinates are unsigned: the origins stay positive.
TEST_CASE("d2common: a direction depends only on the ratio of the move, not its origin or scale") {
    for (int dx = -4; dx <= 4; ++dx) {
        for (int dy = -4; dy <= 4; ++dy) {
            if (!dx && !dy) {
                continue;
            }
            const uint32_t nBase = Dir(100, 100, 100 + dx, 100 + dy);
            CAPTURE(dx);
            CAPTURE(dy);
            CHECK(Dir(5000, 4000, 5000 + dx, 4000 + dy) == nBase);
            CHECK(Dir(200, 300, 200 + 3 * dx, 300 + 3 * dy) == nBase);
        }
    }
}

TEST_CASE("d2common: the precise and path-point direction wrappers agree with the tile one") {
    POINT tFrom;
    POINT tTo;
    tFrom.x = (10 << 16) + 0x8000;
    tFrom.y = (20 << 16) + 0x8000;
    tTo.x = (13 << 16) + 0x8000;
    tTo.y = (30 << 16) + 0x8000;
    CHECK(Path::CalcDirectionFromPreciseCoords(tFrom, tTo) == 5);

    // DrlgPathCalcPathDirection takes two packed path points: x in the low word, y in the high.
    POINT tVec;
    uint32_t nDir = 0;
    Path::DrlgPathCalcPathDirection(&tVec, &nDir, (20u << 16) | 10u, (30u << 16) | 13u);
    CHECK(nDir == 5);
    CHECK(tVec.x == 0x496);
    CHECK(tVec.y == 0xf54);
}

TEST_CASE("d2common: GetDistanceSquaredXY is the squared euclidean distance") {
    CHECK(DynPath::GetDistanceSquaredXY(1, 2, 4, 6) == 25);
    CHECK(DynPath::GetDistanceSquaredXY(4, 6, 1, 2) == 25);
    CHECK(DynPath::GetDistanceSquaredXY(7, 7, 7, 7) == 0);
    CHECK(DynPath::GetDistanceSquaredXY(0, 0, -3, 0) == 9);
}

TEST_CASE("d2common: dynamic path velocities, sizes and distances keep their limits") {
    PathFixture f;
    D2DynamicPathStrc * p = f.p;

    // SetVelocities sets both speeds and marks a recalculation (nSavedPathPoints = 0xf) on a change.
    DynPath::SetVelocities(p, 0x800, nullptr, 0);
    CHECK(DynPath::GetVelocity(p) == 0x800);
    CHECK(DynPath::GetMaxVelocity(p) == 0x800);
    CHECK(p->nSavedPathPoints == 0xf);
    p->nSavedPathPoints = 0;
    DynPath::SetVelocities(p, 0x800, nullptr, 0);
    CHECK(p->nSavedPathPoints == 0);
    DynPath::SetVelocities(nullptr, 5, nullptr, 0);   // a null path is ignored
    DynPath::SetMaxVelocity(p, 0x1000);
    CHECK(DynPath::GetMaxVelocity(p) == 0x1000);
    DynPath::SetAcceleration(p, 7);
    CHECK(DynPath::GetAcceleration(p) == 7);

    // 77 (0x4d) path points at most.
    DynPath::SetPathPointsSize(p, 10);
    CHECK(DynPath::GetPathPointsSize(p) == 10);
    DynPath::SetPathPointsSize(p, 200);
    CHECK(DynPath::GetPathPointsSize(p) == 0x4d);
    D2PathPointStrc * pPoints = nullptr;
    CHECK(DynPath::GetPathPoint(p, &pPoints) == 0x4d);
    CHECK(pPoints == p->PathPoints);
    DynPath::SetUnsetFlags0x20(p, TRUE);
    CHECK(DynPath::GetFlags0x20(p) == 0x20);
    DynPath::ZeroPathPointsSize(p);
    CHECK(DynPath::GetPathPointsSize(p) == 0);
    CHECK(DynPath::GetFlags0x20(p) == 0);

    // The IDA* distance and its maximum are capped at 0x4d too.
    DynPath::OverwriteDistanceAndMaxDistance(p, 0x30);
    CHECK(DynPath::GetDistance(p) == 0x30);
    CHECK(DynPath::GetMaxDistance(p) == 0x30);
    DynPath::OverwriteDistanceAndMaxDistance(p, 0xf0);
    CHECK(DynPath::GetDistance(p) == 0x4d);
    CHECK(DynPath::GetMaxDistance(p) == 0x4d);
    DynPath::SetDistance(p, 3);
    CHECK(DynPath::GetDistance(p) == 3);
    CHECK(DynPath::GetMaxDistance(p) == 0x4d);

    // The travelled distance is a byte: AddToDistance saturates at 0 and 0xff.
    DynPath::SetDistanceWithChecks(p, 200);
    CHECK(DynPath::GetDistanceCastedToInt(p) == 200);
    DynPath::AddToDistance(p, 100);
    CHECK(DynPath::GetDistanceCastedToInt(p) == 0xff);
    DynPath::AddToDistance(p, -300);
    CHECK(DynPath::GetDistanceCastedToInt(p) == 0);
    DynPath::AddToDistance(p, 42);
    CHECK(DynPath::GetDistanceCastedToInt(p) == 42);

    // The step number is stored minus one, for 1..19; anything else reads back as 1.
    DynPath::SetStepNum(p, 5);
    CHECK(p->nStepNum == 4);
    CHECK(DynPath::GetStepNum(p) == 5);
    DynPath::SetStepNum(p, 0x13);
    CHECK(DynPath::GetStepNum(p) == 0x13);
    DynPath::SetStepNum(p, 0x14);
    CHECK(DynPath::GetStepNum(p) == 1);
    DynPath::SetStepNum(p, 0);
    CHECK(DynPath::GetStepNum(p) == 1);
}

TEST_CASE("d2common: dynamic path flags, coordinates and targets read back") {
    PathFixture f;
    D2DynamicPathStrc * p = f.p;

    // SetUnsetFlags0x40 is inverted: a false argument sets the bit.
    DynPath::SetUnsetFlags0x40(p, FALSE);
    CHECK((p->dwFlags & 0x40) == 0x40);
    DynPath::SetUnsetFlags0x40(p, TRUE);
    CHECK((p->dwFlags & 0x40) == 0);
    DynPath::SetUnset0x02Flag(p, TRUE);
    CHECK(DynPath::Get0x02Flag(p) == 2);
    DynPath::SetUnset0x02Flag(p, FALSE);
    CHECK(DynPath::Get0x02Flag(p) == 0);
    DynPath::SetUnset0x04Flag(p, TRUE);
    CHECK(DynPath::Get0x04Flag(p) == 4);
    DynPath::SetUnset0x04Flag(p, FALSE);
    CHECK(DynPath::Get0x04Flag(p) == 0);
    p->dwFlags = 8 | 1;
    CHECK(Path::Get8FlagsFromDynamicPath(p) == 8);
    CHECK(Path::Get8FlagsFromDynamicPath(nullptr) == 0);

    // The world position: tile in the high word, subtile in the low one.
    DynPath::SetPrecisionX(p, (1234 << 16) | 0x8000);
    DynPath::SetPrecisionY(p, (5678 << 16) | 0x4000);
    CHECK(DynPath::GetXPos(p) == 1234);
    CHECK(DynPath::GetYPos(p) == 5678);
    CHECK(DynPath::GetPrecisionX(p) == ((1234 << 16) | 0x8000));
    CHECK(DynPath::GetPrecisionY(p) == ((5678 << 16) | 0x4000));
    DynPath::SetScreenX(p, -17);
    DynPath::SetScreenY(p, 99);
    CHECK(DynPath::GetScreenX(p) == -17);
    CHECK(DynPath::GetScreenY(p) == 99);

    // The target coordinate (SP1), the saved one (SP3) and the previous one (SP2).
    DynPath::SetSP1(p, 300, 400);
    CHECK(DynPath::GetXSP1(p) == 300);
    CHECK(DynPath::GetYSP1(p) == 400);
    p->tSavedTargetCoord.nX = 11;
    p->tSavedTargetCoord.nY = 12;
    CHECK(DynPath::GetXSP3(p) == 11);
    CHECK(DynPath::GetYSP3(p) == 12);
    p->tPrevTargetCoord.nX = 5;
    p->tPrevTargetCoord.nY = 6;
    DynPath::ResetSP2(p);
    CHECK(p->tPrevTargetCoord.nX == 0);
    CHECK(p->tPrevTargetCoord.nY == 0);
    DynPath::SetSP1(nullptr, 1, 1);   // ignored

    // The last path point, 0 without points.
    CHECK(DynPath::GetLastPathPointX(p) == 0);
    CHECK(DynPath::GetLastPathPointY(p) == 0);
    p->PathPoints[0] = D2PathPointStrc(1, 2);
    p->PathPoints[1] = D2PathPointStrc(30, 40);
    p->nPathLength = 2;
    CHECK(DynPath::GetLastPathPointX(p) == 30);
    CHECK(DynPath::GetLastPathPointY(p) == 40);
    p->nPathPointIndex = 1;
    CHECK(DynPath::GetPathPointIndex(p) == 1);

    // Rooms are plain pointers here.
    ROOM * pFakeRoom = (ROOM *)&f;
    DynPath::SetRoom(p, pFakeRoom);
    CHECK(DynPath::GetRoom(p) == pFakeRoom);
    p->pRoomNext = pFakeRoom;
    CHECK(DynPath::GetNextRoom(p) == pFakeRoom);
    DynPath::ResetNextRoom(p);
    CHECK(DynPath::GetNextRoom(p) == nullptr);

    // The target unit keeps its type and GUID; SetSP1 drops it.
    UnitFixture target(UNIT_MONSTER);
    target.p->dwId = 0x1234;
    DynPath::SetTarget(p, target.p);
    CHECK(DynPath::GetTargetUnit(p) == target.p);
    UNIT_TYPE eType = NUM_UNITTYPE;
    int nGUID = 0;
    DynPath::GetTargetTypeAndGUID(p, &eType, &nGUID);
    CHECK(eType == UNIT_MONSTER);
    CHECK(nGUID == 0x1234);
    DynPath::SetSP1(p, 1, 1);
    CHECK(DynPath::GetTargetUnit(p) == nullptr);
    CHECK(DynPath::GetTargetUnit(nullptr) == nullptr);

    // Collision accessors; a null path's collision type reads 0xffff (00649ff0).
    CHECK(DynPath::GetCollisionType(nullptr) == 0xffff);
    p->nCollisionFlag = 0x100;
    CHECK(DynPath::GetCollisionType(p) == 0x100);
    DynPath::ChangeCollisionType(p, 0x80);   // no room: only the field changes
    CHECK(DynPath::GetCollisionType(p) == 0x80);
    DynPath::SetMoveTestCollisionMask(p, 0x3c01);
    CHECK(DynPath::GetMoveTestCollisionMask(p) == 0x3c01);
    p->eCollisionFlag = 5;
    CHECK(DynPath::GetCollisionFlag(p) == 5);
    p->dwVelocity = 1;   // moving: the stored flag is returned without a room lookup
    CHECK(DynPath::CheckAndGetCollisionFlag(p) == 5);

    // Missile offsets and the IDA* variable (path type 0 only).
    DynPath::SetMissileOffsets(p, 3, 9);
    CHECK(p->nMissileSubOffset == 3);
    CHECK(p->nMissileOffset == 9);
    DynPath::SetIdaStarVariable(p, 0x22);
    CHECK(p->nIdaStarVariable == 0x22);
}

TEST_CASE("d2common: the server path decides whether distance remains") {
    PathFixture f;
    PathFixture server;
    CHECK(DynPath::HasRemainingDistance(nullptr) == 0);
    CHECK(DynPath::HasRemainingDistance(f.p) == 0);
    f.p->pServerPath = server.p;
    server.p->nPathLength = 3;
    server.p->nPathPointIndex = 1;
    CHECK(DynPath::HasRemainingDistance(f.p) == 1);
    server.p->nPathPointIndex = 3;
    CHECK(DynPath::HasRemainingDistance(f.p) == 0);
}

TEST_CASE("d2common: SetDirectionAndNewDirection keeps six bits") {
    PathFixture f;
    DynPath::SetDirectionAndNewDirection(f.p, 0x45);
    CHECK(DynPath::GetDirection(f.p) == 5);
    CHECK(DynPath::UpdateDirection(f.p) == 5);
    CHECK(DynPath::GetDirection(nullptr) == 0);
    DynPath::SetDirectionAndNewDirection(nullptr, 3);   // ignored
}

// DIFFDIRECTIONS (Path.cpp) read as dwords: a turn of 1..8 steps by 1, 9..16 by 4, 17..32 by 8,
// 33..48 by -8, 49..56 by -4 and 57..63 by -1; InterpolateDirection lands on the goal when the
// next step would cross it.
TEST_CASE("d2common: an ownerless path turns towards its new direction in table steps") {
    PathFixture f;
    D2DynamicPathStrc * p = f.p;
    DynPath::SetDirectionAndNewDirection(p, 0);
    DynPath::SetNewDirection(p, 20);
    CHECK(p->nNewDirection == 20);
    CHECK(p->nDiffDirection == 8);
    CHECK(DynPath::GetDirection(p) == 0);
    DynPath::InterpolateDirection(p);
    CHECK(DynPath::GetDirection(p) == 8);
    DynPath::InterpolateDirection(p);
    CHECK(DynPath::GetDirection(p) == 16);
    DynPath::InterpolateDirection(p);
    CHECK(DynPath::GetDirection(p) == 20);
    DynPath::InterpolateDirection(p);
    CHECK(DynPath::GetDirection(p) == 20);

    // A short turn the other way: 0 to 60 is a diff of 60, -1 per step.
    DynPath::SetDirectionAndNewDirection(p, 0);
    DynPath::SetNewDirection(p, 60);
    CHECK(p->nDiffDirection == 0xff);
    DynPath::InterpolateDirection(p);
    CHECK(DynPath::GetDirection(p) == 63);
    DynPath::InterpolateDirection(p);
    DynPath::InterpolateDirection(p);
    CHECK(DynPath::GetDirection(p) == 61);
    DynPath::InterpolateDirection(p);
    CHECK(DynPath::GetDirection(p) == 60);

    // 0 to 33: -8 per step, snapping on the fourth.
    DynPath::SetDirectionAndNewDirection(p, 0);
    DynPath::SetNewDirection(p, 33);
    CHECK(p->nDiffDirection == 0xf8);
    DynPath::InterpolateDirection(p);
    CHECK(DynPath::GetDirection(p) == 56);
    DynPath::InterpolateDirection(p);
    DynPath::InterpolateDirection(p);
    CHECK(DynPath::GetDirection(p) == 40);
    DynPath::InterpolateDirection(p);
    CHECK(DynPath::GetDirection(p) == 33);

    // Flag 0x40 freezes the turn.
    DynPath::SetDirectionAndNewDirection(p, 0);
    DynPath::SetNewDirection(p, 10);
    p->dwFlags |= 0x40;
    DynPath::InterpolateDirection(p);
    CHECK(DynPath::GetDirection(p) == 0);
}

TEST_CASE("d2common: every turn between two directions ends on the goal") {
    PathFixture f;
    D2DynamicPathStrc * p = f.p;
    for (int nFrom = 0; nFrom < 64; nFrom += 3) {
        for (int nTo = 0; nTo < 64; ++nTo) {
            DynPath::SetDirectionAndNewDirection(p, (uint8_t)nFrom);
            DynPath::SetNewDirection(p, (uint8_t)nTo);
            int nSteps = 0;
            while (DynPath::GetDirection(p) != nTo && nSteps < 64) {
                DynPath::InterpolateDirection(p);
                ++nSteps;
            }
            CAPTURE(nFrom);
            CAPTURE(nTo);
            CHECK(DynPath::GetDirection(p) == nTo);
            CHECK(nSteps <= 8);
        }
    }
}

TEST_CASE("d2common: items and objects face a new direction at once, frozen missiles not at all") {
    PathFixture f;
    UnitFixture item(UNIT_ITEM);
    f.p->hUnit = item.p;
    DynPath::SetNewDirection(f.p, 40);
    CHECK(DynPath::GetDirection(f.p) == 40);

    UnitFixture missile(UNIT_MISSILE);
    f.p->hUnit = missile.p;
    DynPath::SetNewDirection(f.p, 12);
    CHECK(DynPath::GetDirection(f.p) == 12);
    f.p->dwFlags |= 0x40;
    DynPath::SetNewDirection(f.p, 30);
    CHECK(DynPath::GetDirection(f.p) == 12);
}

// PATHTYPEFLAGS and PATHTYPEPOINTS (SetPathType, 1.14d mac 001806a6).
TEST_CASE("d2common: SetPathType merges the type's flags and saves the previous type") {
    PathFixture f;
    UnitFixture monster(UNIT_MONSTER);
    D2DynamicPathStrc * p = f.p;
    p->hUnit = monster.p;
    p->dwFlags = 0xff | 0x80000;   // bits outside 0x0007ff00 survive

    DynPath::SetPathType(p, 7);
    CHECK(DynPath::GetPathType(p) == 7);
    CHECK(p->dwFlags == (0xff | 0x80000 | 0x21900));
    CHECK(p->nDirOffset == 0);

    // Type 8 (0x1e600) saves the previous type (0x2000) and the velocity (0x8000).
    p->dwVelocity = 0x900;
    DynPath::SetPathType(p, 8);
    CHECK(DynPath::GetPathType(p) == 8);
    CHECK(p->ePrevType == 7);
    CHECK(p->nCurrentVelocity == 0x900);
    CHECK(p->dwFlags == (0xff | 0x80000 | 0x1e600));

    // Restoring brings the velocity and the previous type back.
    p->dwVelocity = 0x100;
    DynPath::RestoreVelocityAndPathType(p);
    CHECK(DynPath::GetPathType(p) == 7);
    CHECK(DynPath::GetVelocity(p) == 0x900);

    // Direction offsets: type 5 is +2, type 6 is -2, type 12 is -4.
    DynPath::SetPathType(p, 5);
    CHECK(p->nDirOffset == 2);
    DynPath::SetPathType(p, 6);
    CHECK(p->nDirOffset == -2);
    DynPath::SetPathType(p, 12);
    CHECK(p->nDirOffset == -4);
    DynPath::SetPathType(p, 15);
    CHECK((p->dwFlags & 0x7ff00) == 0x800);
}

TEST_CASE("d2common: a player's path restores to type 7") {
    PathFixture f;
    UnitFixture player(UNIT_PLAYER);
    f.p->hUnit = player.p;
    DynPath::SetPathType(f.p, 13);
    CHECK(DynPath::GetPathType(f.p) == 13);
    DynPath::RestoreVelocityAndPathType(f.p);
    CHECK(DynPath::GetPathType(f.p) == 7);
}

TEST_CASE("d2common: the init coords are the path's saved coords under flag 0x20000") {
    PathFixture f;
    D2DynamicPathStrc * p = f.p;
    DynPath::SetPathType(p, 0);   // 0x21900 includes 0x20000
    p->SaveCoords[0] = D2PathPointStrc(7, 8);
    p->SaveCoords[1] = D2PathPointStrc(70, 80);
    p->nSaveCoordsSize = 2;
    D2PathPointStrc * pCoords = nullptr;
    CHECK(DynPath::GetInitCoords(p, &pCoords) == 2);
    CHECK(pCoords == p->SaveCoords);
    CHECK(DynPath::GetLastInitCoordX(p) == 70);
    CHECK(DynPath::GetLastInitCoordY(p) == 80);
    p->nSaveCoordsSize = 0;
    CHECK(DynPath::GetLastInitCoordX(p) == 0);
    CHECK(DynPath::GetLastInitCoordY(p) == 0);
}

TEST_CASE("d2common: unit-level path flags and the collision pattern") {
    PathFixture f;
    UnitFixture unit(UNIT_MONSTER);
    unit.p->pPath.pDynamicPath = f.p;
    f.p->nSavedPathPoints = 9;
    DynPath::SetOrClearFlag0x2000(unit.p, TRUE);
    CHECK((unit.p->eUnitFlagsEx & 0x2000) == 0x2000);
    CHECK(f.p->nSavedPathPoints == 0);
    DynPath::SetOrClearFlag0x2000(unit.p, FALSE);
    CHECK((unit.p->eUnitFlagsEx & 0x2000) == 0);

    DynPath::SetUnitCollisionPattern(unit.p, 3);
    CHECK(DynPath::GetUnitCollisionPattern(unit.p) == 3);

    // PeriodicPathRecalc only counts for a unit with flag-ex 0x2000; the first tick only counts.
    DynPath::PeriodicPathRecalc(nullptr);
    DynPath::PeriodicPathRecalc(unit.p);
    CHECK(f.p->nSavedPathPoints == 0);
    DynPath::SetOrClearFlag0x2000(unit.p, TRUE);
    DynPath::PeriodicPathRecalc(unit.p);
    CHECK(f.p->nSavedPathPoints == 1);
}

TEST_CASE("d2common: reaching the target is standing on SP1") {
    PathFixture f;
    UnitFixture unit(UNIT_MONSTER);
    CHECK(Path::HasReachedTarget(unit.p) == TRUE);   // no path
    unit.p->pPath.pDynamicPath = f.p;
    DynPath::SetPrecisionX(f.p, (50 << 16) | 0x8000);
    DynPath::SetPrecisionY(f.p, (60 << 16) | 0x8000);
    DynPath::SetSP1(f.p, 50, 61);
    CHECK(Path::HasReachedTarget(unit.p) == FALSE);
    DynPath::SetSP1(f.p, 50, 60);
    CHECK(Path::HasReachedTarget(unit.p) == TRUE);
}

TEST_CASE("d2common: CheckPathCollision depends on the owner type and flag 0x10") {
    PathFixture f;
    UnitFixture player(UNIT_PLAYER);
    UnitFixture monster(UNIT_MONSTER);
    UnitFixture missile(UNIT_MISSILE);
    CHECK(Path::CheckPathCollision(player.p, f.p) == 0);
    CHECK(Path::CheckPathCollision(monster.p, f.p) == 1);
    CHECK(Path::CheckPathCollision(missile.p, f.p) == 1);
    CHECK(Path::CheckPathCollision(nullptr, f.p) == 1);
    f.p->dwFlags = 0x10;
    CHECK(Path::CheckPathCollision(player.p, f.p) == 1);
    CHECK(Path::CheckPathCollision(monster.p, f.p) == 0);
    monster.p->eUnitFlags = (eD2UnitFlags)(1u << 21);
    CHECK(Path::CheckPathCollision(monster.p, f.p) == 1);
}

TEST_CASE("d2common: an idle path stops at the centre of its tile") {
    PathFixture f;
    UnitFixture unit(UNIT_MONSTER);
    unit.p->pPath.pDynamicPath = f.p;
    D2DynamicPathStrc * p = f.p;
    p->tGameCoord.tFixed.x = (40 << 16) | 0x1234;
    p->tGameCoord.tFixed.y = (41 << 16) | 0xfedc;
    p->nPathLength = 4;
    p->nPathPointIndex = 2;
    p->dwFlags = 0x20 | 8;
    p->nVelocityX = 77;
    // No velocity: the path is reset and snapped to the centre (0x8000) of tile (40,41).
    CHECK(Path::GetMovingDynamicPath(unit.p) == nullptr);
    CHECK(p->tGameCoord.tFixed.x == ((40 << 16) | 0x8000));
    CHECK(p->tGameCoord.tFixed.y == ((41 << 16) | 0x8000));
    CHECK(p->nPathLength == 0);
    CHECK(p->nPathPointIndex == 0);
    CHECK((p->dwFlags & (0x20 | 8)) == 0);
    CHECK(p->nVelocityX == 0);

    // With points, velocity and flag 0x20 the path is the moving one.
    p->dwFlags = 0x20;
    p->nPathLength = 2;
    p->dwVelocity = 0x800;
    CHECK(Path::GetMovingDynamicPath(unit.p) == p);

    p->tGameCoord.tFixed.x = (7 << 16) | 0x10;
    p->tGameCoord.tFixed.y = (9 << 16) | 0xfff0;
    Path::SnapPositionToTile(p);
    CHECK(DynPath::GetPrecisionX(p) == ((7 << 16) | 0x8000));
    CHECK(DynPath::GetPrecisionY(p) == ((9 << 16) | 0x8000));
    // The screen position follows (MapWorldToScreenCoords on fixed >> 11): x 240, y 304 give
    // ((240 - 304) >> 1, (304 + 240) >> 2) = (-32, 136).
    CHECK(DynPath::GetScreenX(p) == -32);
    CHECK(DynPath::GetScreenY(p) == 136);

    UnitFixture noPath(UNIT_MONSTER);
    CHECK(Path::GetMovingDynamicPath(noPath.p) == nullptr);
}

TEST_CASE("d2common: advancing along path points aims at the next point") {
    PathFixture f;
    D2DynamicPathStrc * p = f.p;
    // At the centre of (10,10), heading for (13,20): the (3,10) row, direction 5.
    p->tGameCoord.tFixed.x = (10 << 16) + 0x8000;
    p->tGameCoord.tFixed.y = (10 << 16) + 0x8000;
    p->PathPoints[0] = D2PathPointStrc(10, 10);
    p->PathPoints[1] = D2PathPointStrc(13, 20);
    p->nPathLength = 2;
    p->nPathPointIndex = 0;
    p->dwVelocity = 0x100;
    CHECK(Path::DrlgPathAdvanceAlongPathPoints(p, TRUE, FALSE) == 0);
    CHECK(p->nPathPointIndex == 1);   // the point under the unit is skipped
    CHECK(p->nDirectionVectorX == 0x496);
    CHECK(p->nDirectionVectorY == 0xf54);
    CHECK(p->nVelocityX == (0x100 * 0x496 >> 8));
    CHECK(p->nVelocityY == (0x100 * 0xf54 >> 8));
    // Forcing the direction turns the ownerless path towards 5.
    Path::DrlgPathAdvanceAlongPathPoints(p, FALSE, TRUE);
    CHECK(p->nNewDirection == 5);
    // Flag 0x200 walks backwards: the direction is turned by 32.
    p->dwFlags |= 0x200;
    Path::DrlgPathAdvanceAlongPathPoints(p, FALSE, TRUE);
    CHECK(p->nNewDirection == 37);

    // Standing on the last point ends the path.
    p->tGameCoord.tFixed.x = (13 << 16) + 0x8000;
    p->tGameCoord.tFixed.y = (20 << 16) + 0x8000;
    CHECK(Path::DrlgPathAdvanceAlongPathPoints(p, TRUE, FALSE) == 1);
    CHECK(p->nPathPointIndex == 2);
    CHECK(p->dwVelocity == 0);
    CHECK(p->nVelocityX == 0);
}

TEST_CASE("d2common: clearing a roomless path position zeroes it") {
    PathFixture f;
    f.p->tGameCoord.tFixed.x = 0x123456;
    f.p->ScreenPos.x = 77;
    f.p->nPathLength = 5;
    Path::DrlgPathClearPathPosition(f.p);
    CHECK(f.p->tGameCoord.tFixed.x == 0);
    CHECK(f.p->tGameCoord.tFixed.y == 0);
    CHECK(f.p->ScreenPos.x == 0);
    CHECK(f.p->nPathLength == 0);
    CHECK((f.p->dwFlags & 2) == 0);
}

TEST_CASE("d2common: a path in no room moves onto another unit's position") {
    PathFixture src;
    PathFixture dst;
    UnitFixture a(UNIT_MONSTER);
    UnitFixture b(UNIT_MONSTER);
    a.p->pPath.pDynamicPath = src.p;
    b.p->pPath.pDynamicPath = dst.p;
    dst.p->tGameCoord.tFixed.x = (100 << 16) + 0x8000;
    dst.p->tGameCoord.tFixed.y = (200 << 16) + 0x8000;
    Path::MoveUnitToUnitPosition(a.p, b.p);
    CHECK(DynPath::GetXPos(src.p) == 100);
    CHECK(DynPath::GetYPos(src.p) == 200);
    CHECK((src.p->dwFlags & 8) == 8);   // it moved
    Path::MoveUnitToUnitPosition(a.p, b.p);
    CHECK((src.p->dwFlags & 8) == 0);   // already there
}
