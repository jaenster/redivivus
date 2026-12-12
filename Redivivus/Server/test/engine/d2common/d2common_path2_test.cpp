// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's dynamic paths, second round (Path/Path.cpp and Path/Step.cpp; cases of
// redivivus_engine_test): interact sizes, screen velocity, shifted targets, facing a target,
// path points inside a room, collision removal outside any room, allocating and freeing a
// path, the moving-path check and the ally test, on hand-built paths and units.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/Path/Path.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace Path = D2Common::PATH::Path;
namespace Dyn = D2Common::PATH::DynamicPath;

namespace {

const int kZombie1 = 7;   // monstats.txt hcIdx

// A unit of the given type that owns a zeroed dynamic path at tile (nX, nY).
struct TestUnit {
    D2UnitStrc u;
    D2DynamicPathStrc path;
};

TestUnit * MakeUnit(eD2UnitType eType, int nX, int nY) {
    TestUnit * t = (TestUnit *)calloc(1, sizeof(TestUnit));
    t->u.eUnitType = eType;
    t->u.pPath.pDynamicPath = &t->path;
    t->path.pOwner = &t->u;
    t->path.Coords.tFixed.x = (nX << 16) | 0x8000;
    t->path.Coords.tFixed.y = (nY << 16) | 0x8000;
    return t;
}

}  // namespace

// The interact sizes (Path.cpp gaUnitTypeInteractSizes, 1.14d data): size class 0 is 0, 1 and
// 2 are 1, 3 is 2; anything outside 0..3 is 1. A monster that can't stand in town keeps them.
TEST_CASE("d2common: interact sizes by size class") {
    TestUnit * t = MakeUnit(UNIT_PLAYER, 0, 0);
    const int aExpected[4] = { 0, 1, 1, 2 };
    for (int n = 0; n < 4; ++n) {
        CAPTURE(n);
        CHECK(Dyn::GetInteractSize(&t->u, n) == aExpected[n]);
        CHECK(Dyn::GetInteractSize(nullptr, n) == aExpected[n]);
    }
    CHECK(Dyn::GetInteractSize(&t->u, 4) == 1);
    CHECK(Dyn::GetInteractSize(&t->u, -1) == 1);
    CHECK(Dyn::GetInteractSize(&t->u, 0x7fffffff) == 1);
    free(t);
}

TEST_CASE("d2common: a monster outside town keeps its plain interact size") {
    ENGINE_TEST_REQUIRE_DATA();
    TestUnit * t = MakeUnit(UNIT_MONSTER, 0, 0);
    t->u.nClassId = kZombie1;
    CHECK(Dyn::GetInteractSize(&t->u, 1) == 1);
    CHECK(Dyn::GetInteractSize(&t->u, 3) == 2);
    free(t);
}

// GetDynamicPathField: the interact size of a monstats row's monstats2 SizeX, or 1 when the
// row (or its monstats2 row) is missing. Sizes 1 and 2 may only grow to 3 and 4.
TEST_CASE("d2common: the monster path size field stays among the interact sizes") {
    ENGINE_TEST_REQUIRE_DATA();
    CHECK(Dyn::GetDynamicPathField(-1) == 1);
    CHECK(Dyn::GetDynamicPathField(D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize) == 1);
    int nSeen[5] = { 0, 0, 0, 0, 0 };
    for (int nClass = 0; nClass < D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize; ++nClass) {
        const int nSize = Dyn::GetDynamicPathField(nClass);
        CAPTURE(nClass);
        REQUIRE(nSize >= 0);
        REQUIRE(nSize <= 4);
        ++nSeen[nSize];
        D2MonStats2Txt * p2 = D2Common::DATATBLS::MonsterTbls::MonStatsGetMonStats2(nClass);
        if (p2 && (uint32_t)(int)p2->SizeX <= 3) {
            const int nPlain = Dyn::GetInteractSize(nullptr, p2->SizeX);
            const bool bPlainOrGrown = nSize == nPlain || (nPlain == 1 && nSize == 3) || (nPlain == 2 && nSize == 4);
            CHECK(bPlainOrGrown);
        } else {
            CHECK(nSize == 1);
        }
    }
    CHECK(nSeen[1] > 0);
    CHECK(nSeen[2] > 0);
}

// GetScreenVelocity (1.14d mac 0017f0a7): a moving unit with path points reports its velocity
// >> 11 in screen axes, x' = (x - y) >> 1, y' = (x + y) >> 2 (MapWorldToScreenCoords).
// Walk (2) moves a monster without reading any table.
TEST_CASE("d2common: screen velocity of a walking monster") {
    TestUnit * t = MakeUnit(UNIT_MONSTER, 10, 10);
    t->u.eAnimMode.field_1c = 2;   // Walk
    t->path.dwPathPoints = 1;
    t->path.nVelocityX = 6 << 11;
    t->path.nVelocityY = 2 << 11;
    int nX = 99;
    int nY = 99;
    Path::GetScreenVelocity(&t->u, &nX, &nY);
    CHECK(nX == 2);   // (6 - 2) >> 1
    CHECK(nY == 2);   // (6 + 2) >> 2
    t->path.nVelocityX = -(8 << 11);
    t->path.nVelocityY = 0;
    Path::GetScreenVelocity(&t->u, &nX, &nY);
    CHECK(nX == -4);
    CHECK(nY == -2);

    // No path points, not moving, or no unit: zero.
    t->path.dwPathPoints = 0;
    nX = nY = 99;
    Path::GetScreenVelocity(&t->u, &nX, &nY);
    CHECK(nX == 0);
    CHECK(nY == 0);
    t->path.dwPathPoints = 1;
    t->u.eAnimMode.field_1c = 1;   // Neutral
    nX = nY = 99;
    Path::GetScreenVelocity(&t->u, &nX, &nY);
    CHECK(nX == 0);
    CHECK(nY == 0);
    nX = nY = 99;
    Path::GetScreenVelocity(nullptr, &nX, &nY);
    CHECK(nX == 0);
    CHECK(nY == 0);
    free(t);
}

// SetSP1Shifted: screen to world without shift (x' = 2y + x, y' = 2y - x), then >> 11.
TEST_CASE("d2common: a shifted screen target lands on its world tile") {
    TestUnit * t = MakeUnit(UNIT_MONSTER, 0, 0);
    Dyn::SetSP1Shifted(&t->path, 0x800, 0x1000);
    D2PathPointStrc tTarget = t->path.tTargetCoord;
    CHECK(tTarget.nX == 5);   // 0x2000 + 0x800
    CHECK(tTarget.nY == 3);   // 0x2000 - 0x800
    Dyn::SetSP1Shifted(&t->path, 0, 0x8000);
    tTarget = t->path.tTargetCoord;
    CHECK(tTarget.nX == 32);
    CHECK(tTarget.nY == 32);
    free(t);
}

// SetDirectionToTarget: east (+X) is direction 56 and south (+Y) 7 (see d2common_path_test's
// axis case). Immediately both the direction and the new direction take it; otherwise an
// ownerless path only sets its new direction.
TEST_CASE("d2common: facing a target tile") {
    TestUnit * t = MakeUnit(UNIT_MONSTER, 100, 100);
    t->path.pOwner = nullptr;
    Dyn::SetDirectionToTarget(&t->path, 105, 100, 1);
    uint8_t nDir = t->path.nDirection;
    uint8_t nNew = t->path.nNewDirection;
    CHECK(nDir == 56);
    CHECK(nNew == 56);
    Dyn::SetDirectionToTarget(&t->path, 100, 105, 0);
    nDir = t->path.nDirection;
    nNew = t->path.nNewDirection;
    CHECK(nDir == 56);
    CHECK(nNew == 7);
    Dyn::SetDirectionToTarget(nullptr, 1, 1, 1);
    free(t);
}

// CheckPathPointsInRoom: flag 1 is set when a path point leaves the path's room (or there is
// no room), cleared otherwise.
TEST_CASE("d2common: path points are checked against the room bounds") {
    D2RoomStrc * pRoom = (D2RoomStrc *)calloc(1, sizeof(D2RoomStrc));
    pRoom->sCoords.dwXStart = 100;
    pRoom->sCoords.dwYStart = 200;
    pRoom->sCoords.dwXSize = 10;
    pRoom->sCoords.dwYSize = 20;
    TestUnit * t = MakeUnit(UNIT_MONSTER, 0, 0);
    t->path.pRoom = pRoom;
    t->path.nFlags = 0x101;
    t->path.dwPathPoints = 3;
    t->path.PathPoints[0].nX = 100;
    t->path.PathPoints[0].nY = 200;
    t->path.PathPoints[1].nX = 109;
    t->path.PathPoints[1].nY = 219;
    t->path.PathPoints[2].nX = 105;
    t->path.PathPoints[2].nY = 210;
    Path::CheckPathPointsInRoom(&t->path);
    CHECK(t->path.nFlags == 0x100);

    t->path.PathPoints[1].nX = 110;   // one past the right edge
    Path::CheckPathPointsInRoom(&t->path);
    CHECK(t->path.nFlags == 0x101);
    t->path.PathPoints[1].nX = 109;
    t->path.PathPoints[2].nY = 199;   // one above the top
    Path::CheckPathPointsInRoom(&t->path);
    CHECK(t->path.nFlags == 0x101);
    t->path.PathPoints[2].nY = 220;   // one below the bottom
    Path::CheckPathPointsInRoom(&t->path);
    CHECK(t->path.nFlags == 0x101);

    t->path.pRoom = nullptr;
    t->path.PathPoints[2].nY = 210;
    Path::CheckPathPointsInRoom(&t->path);
    CHECK(t->path.nFlags == 0x101);
    t->path.dwPathPoints = 0;          // no points: only the clear
    Path::CheckPathPointsInRoom(&t->path);
    CHECK(t->path.nFlags == 0x100);
    free(t);
    free(pRoom);
}

// RemoveUnitCollision outside any room: the removal itself does nothing, but the result says
// whether it applied. Living players and monsters always do; the dead (player
// Dead 17 / Death 0, monster Dead 12 / Death 0) only when forced.
TEST_CASE("d2common: removing collision outside a room reports whether it applies") {
    TestUnit * t = MakeUnit(UNIT_MONSTER, 3, 4);
    t->u.eAnimMode.field_1c = 1;   // Neutral
    CHECK(Dyn::RemoveUnitCollision(&t->u, 0) == 1);
    t->u.eAnimMode.field_1c = 0;   // Death
    CHECK(Dyn::RemoveUnitCollision(&t->u, 0) == 0);
    CHECK(Dyn::RemoveUnitCollision(&t->u, 1) == 1);
    t->u.eAnimMode.field_1c = 12;  // Dead (the check uses the player Kick constant, also 12)
    CHECK(Dyn::RemoveUnitCollision(&t->u, 0) == 0);
    CHECK(Dyn::RemoveUnitCollision(&t->u, 1) == 1);

    t->u.eUnitType = UNIT_PLAYER;
    t->u.eAnimMode.field_1c = 17;  // player Dead
    CHECK(Dyn::RemoveUnitCollision(&t->u, 0) == 0);
    CHECK(Dyn::RemoveUnitCollision(&t->u, 1) == 1);
    t->u.eAnimMode.field_1c = 0;   // player Death
    CHECK(Dyn::RemoveUnitCollision(&t->u, 0) == 0);
    t->u.eAnimMode.field_1c = 1;
    CHECK(Dyn::RemoveUnitCollision(&t->u, 0) == 1);
    free(t);
}

// AllocDynamicPath with no room (1.14d mac 0018043a): the tile's centre, velocity 0x800, one
// saved coordinate, the owner link and the screen position (world >> 11 through
// MapWorldToScreenCoords); a player gets IDA* distance 73, a monster 14. nParam sets 0x10.
TEST_CASE("d2common: a freshly allocated path sits at the centre of its tile") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pPlayer = (D2UnitStrc *)calloc(1, sizeof(D2UnitStrc));
    pPlayer->eUnitType = UNIT_PLAYER;
    Dyn::AllocDynamicPath(nullptr, nullptr, 20, 10, pPlayer, 0);
    D2DynamicPathStrc * p = pPlayer->pPath.pDynamicPath;
    REQUIRE(p != nullptr);
    CHECK(p->pOwner == pPlayer);
    CHECK(p->pRoom == nullptr);
    const uint32_t nFixedX = p->Coords.tFixed.x;
    const uint32_t nFixedY = p->Coords.tFixed.y;
    CHECK(nFixedX == ((20u << 16) | 0x8000u));
    CHECK(nFixedY == ((10u << 16) | 0x8000u));
    const int nVelocity = p->dwVelocity;
    CHECK(nVelocity == 0x800);
    const int nSaved = p->nSaveCoordsSize;
    CHECK(nSaved == 1);
    D2PathPointStrc tSaved = p->SaveCoords[0];
    CHECK(tSaved.nX == 20);
    CHECK(tSaved.nY == 10);
    const int nUnitSize = p->nUnitSize;
    CHECK(nUnitSize == 2);        // GetUnitSizeX: players are 2
    const uint8_t nDistMax = p->nDistMax;
    CHECK(nDistMax == 73);
    // Fixed 0x148000 >> 11 = 656 and 0xa8000 >> 11 = 336; screen x = (656 - 336) >> 1 = 160,
    // y = (656 + 336) >> 2 = 248.
    POINT tScreen = p->ScreenPos;
    CHECK(tScreen.x == 160);
    CHECK(tScreen.y == 248);
    CHECK((p->nFlags & 0x10) == 0);
    Dyn::FreePath(nullptr, p);

    D2UnitStrc * pMonster = (D2UnitStrc *)calloc(1, sizeof(D2UnitStrc));
    pMonster->eUnitType = UNIT_MONSTER;
    pMonster->nClassId = kZombie1;
    Dyn::AllocDynamicPath(nullptr, nullptr, 5, 6, pMonster, 1);
    p = pMonster->pPath.pDynamicPath;
    REQUIRE(p != nullptr);
    const uint8_t nMonDistMax = p->nDistMax;
    CHECK(nMonDistMax == 14);
    const int nMonFlags = p->nFlags;
    CHECK((nMonFlags & 0x10) != 0);
    const int nCollisionFlag = p->nCollisionFlag;
    CHECK(nCollisionFlag == 0x100);   // COLLIDE_MONSTER
    const int nMask = p->nMoveTestCollisionMask;
    // sGetMoveTestCollisionMaskFromMonStats: flying gives 0x1804, else opendoors 0x3401, else 0x3c01.
    // monstats.txt zombie1 has neither flying nor opendoors (skeleton1 has opendoors).
    CHECK(nMask == 0x3c01);
    Dyn::FreePath(nullptr, p);
    free(pPlayer);
    free(pMonster);
}

// GetMovingDynamicPath: a path counts as moving with flag 0x20, path points and a velocity; it
// always drops flag 8, and a path that isn't moving is reset to its tile centre.
TEST_CASE("d2common: only an active path with points and speed is moving") {
    TestUnit * t = MakeUnit(UNIT_MONSTER, 7, 8);
    t->path.nFlags = 0x28;
    t->path.dwPathPoints = 2;
    t->path.dwVelocity = 0x800;
    CHECK(Path::Get8FlagsFromDynamicPath(&t->path) == 8u);
    CHECK(Path::GetMovingDynamicPath(&t->u) == &t->path);
    CHECK(Path::Get8FlagsFromDynamicPath(&t->path) == 0u);
    CHECK(t->path.nFlags == 0x20);
    CHECK(Path::Get8FlagsFromDynamicPath(nullptr) == 0u);

    t->path.dwVelocity = 0;
    t->path.Coords.tFixed.x = (7 << 16) | 0x1234;
    CHECK(Path::GetMovingDynamicPath(&t->u) == nullptr);
    CHECK(t->path.dwPathPoints == 0);
    CHECK((t->path.nFlags & 0x20) == 0);
    const uint32_t nX = t->path.Coords.tFixed.x;
    CHECK(nX == ((7u << 16) | 0x8000u));

    t->u.pPath.pDynamicPath = nullptr;
    CHECK(Path::GetMovingDynamicPath(&t->u) == nullptr);
    free(t);
}

// IsAllyOf: a unit is its own ally; units without stats have alignment 0 (StatsGetAlignment)
// and so are allies; a missing unit is no ally.
TEST_CASE("d2common: units without alignment are allies") {
    TestUnit * a = MakeUnit(UNIT_MONSTER, 0, 0);
    TestUnit * b = MakeUnit(UNIT_PLAYER, 0, 0);
    CHECK(Path::IsAllyOf(&a->u, &a->u) == 1);
    CHECK(Path::IsAllyOf(&a->u, &b->u) == 1);
    CHECK(Path::IsAllyOf(&b->u, &a->u) == 1);
    CHECK(Path::IsAllyOf(nullptr, &a->u) == 0);
    CHECK(Path::IsAllyOf(&a->u, nullptr) == 0);
    free(a);
    free(b);
}
