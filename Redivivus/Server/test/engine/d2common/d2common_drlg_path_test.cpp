// Redivivus' own code, not recovered from any Blizzard binary.
//
// The level generator's pure helpers (no tables): the approximate distance and the 4- and
// 8-direction tables of Drlg/Path.cpp, its straight-segment velocity, the circular path of
// Drlg/PathMisc.cpp, the door preset table of Drlg/Preset.cpp, the warp and wall tile tests of
// Drlg/RoomTile.cpp and Drlg/DrlgLogic.cpp, and the room bounds test of Drlg/DrlgRoom.cpp.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/DRLG_ROOM.h"
#include "Source/D2Common/ROOM.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Drlg/D2DrlgTileDataStrc.h"
#include "Source/D2Common/Drlg/DrlgLogic.h"
#include "Source/D2Common/Drlg/DrlgRoom.h"
#include "Source/D2Common/Drlg/Path.h"
#include "Source/D2Common/Drlg/Preset.h"
#include "Source/D2Common/Drlg/RoomTile.h"
#include "Source/D2Common/Path/Path.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace DPath = D2Common::Drlg::Path;

namespace {

uint32_t Pack(int nX, int nY) {
    return (uint32_t)(uint16_t)nX | ((uint32_t)(uint16_t)nY << 16);
}

// The unit step of a 4-direction byte (Path.cpp's gaDrlgPathDirectionTable): 0 = +x, 2 = +y,
// 4 = -x, 6 = -y, as the dx = +2 / dy = +2 / dx = -2 / dy = -2 rows of the table give them.
void Step4(uint32_t nDir, int * pX, int * pY) {
    static const int kX[8] = {1, 0, 0, 0, -1, 0, 0, 0};
    static const int kY[8] = {0, 0, 1, 0, 0, 0, -1, 0};
    *pX = kX[nDir & 7];
    *pY = kY[nDir & 7];
}

// The unit step of an 8-direction value (gPathDirectionTable): 0 = +x, then a quarter turn
// every 2, so 1 = +x+y, 3 = -x+y, 5 = -x-y and 7 = +x-y.
void Step8(int nDir, int * pX, int * pY) {
    static const int kX[8] = {1, 1, 0, -1, -1, -1, 0, 1};
    static const int kY[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    *pX = kX[nDir & 7];
    *pY = kY[nDir & 7];
}

D2PathSegmentStrc Segment(int nX0, int nY0, int nX1, int nY1, int nSpeed, uint32_t dwFlags) {
    D2PathSegmentStrc t;
    memset(&t, 0, sizeof(t));
    t.tStart.nX = (uint16_t)nX0;
    t.tStart.nY = (uint16_t)nY0;
    t.tTarget.nX = (uint16_t)nX1;
    t.tTarget.nY = (uint16_t)nY1;
    t.nSpeed = nSpeed;
    t.dwFlags = dwFlags;
    return t;
}

}  // namespace

TEST_CASE("d2common: the drlg approximate distance is min plus twice max of the axis deltas") {
    CHECK(DPath::GetApproxDistance(0, 0, 0, 0) == 0);
    // (x1, y1, x2, y2): |dx| = 3, |dy| = 4: 3 + 2 * 4.
    CHECK(DPath::GetApproxDistance(10, 20, 13, 24) == 11);
    CHECK(DPath::GetApproxDistance(13, 24, 10, 20) == 11);
    // An axis move counts double; a diagonal three times.
    CHECK(DPath::GetApproxDistance(5, 5, 12, 5) == 14);
    CHECK(DPath::GetApproxDistance(5, 5, 5, -2) == 14);
    CHECK(DPath::GetApproxDistance(0, 0, 6, 6) == 18);
    for (int dx = -5; dx <= 5; ++dx) {
        for (int dy = -5; dy <= 5; ++dy) {
            CAPTURE(dx);
            CAPTURE(dy);
            const int nAx = abs(dx);
            const int nAy = abs(dy);
            const int nWant = (nAx < nAy ? nAx : nAy) + 2 * (nAx > nAy ? nAx : nAy);
            CHECK(DPath::GetApproxDistance(100, 100, 100 + dx, 100 + dy) == nWant);
            // The packed form keeps x in the low and y in the high word.
            CHECK(DPath::GetApproxDistancePacked(Pack(100, 100), Pack(100 + dx, 100 + dy)) == nWant);
        }
    }
}

TEST_CASE("d2common: the four drlg directions point along the larger move") {
    // The axes, as the dx = +-2 / dy = +-2 rows of gaDrlgPathDirectionTable read.
    CHECK(DPath::GetDirection(10, 10, 20, 10) == 0);
    CHECK(DPath::GetDirection(10, 10, 10, 20) == 2);
    CHECK(DPath::GetDirection(10, 10, 0, 10) == 4);
    CHECK(DPath::GetDirection(10, 10, 10, 0) == 6);
    for (int dx = -6; dx <= 6; ++dx) {
        for (int dy = -6; dy <= 6; ++dy) {
            if (!dx && !dy) {
                continue;
            }
            CAPTURE(dx);
            CAPTURE(dy);
            const uint32_t nDir = DPath::GetDirection(50, 50, 50 + dx, 50 + dy);
            CHECK(DPath::GetDirectionPacked(Pack(50, 50), Pack(50 + dx, 50 + dy)) == nDir);
            uint32_t aTriplet[3] = {9, 9, 9};
            DPath::GetDirectionTriplet(50, 50, 50 + dx, 50 + dy, aTriplet);
            uint32_t aPacked[3] = {9, 9, 9};
            DPath::GetDirectionTripletPacked(aPacked, Pack(50, 50), Pack(50 + dx, 50 + dy));
            CHECK(aTriplet[0] == nDir);
            for (int i = 0; i < (int)_countof(aPacked); ++i) {
                CHECK(aPacked[i] == aTriplet[i]);
            }
            // The first choice is an even direction that gets closer; the alternates (0xff
            // when there is none) are the turns at right angles to it.
            REQUIRE(nDir < 8);
            CHECK((nDir & 1) == 0);
            int sx = 0;
            int sy = 0;
            Step4(nDir, &sx, &sy);
            CHECK(sx * dx + sy * dy > 0);
            for (int i = 1; i < (int)_countof(aTriplet); ++i) {
                if (aTriplet[i] == 0xff) {
                    continue;
                }
                CHECK(aTriplet[i] < 8);
                CHECK((aTriplet[i] & 1) == 0);
                int ax = 0;
                int ay = 0;
                Step4(aTriplet[i], &ax, &ay);
                CHECK(ax * sx + ay * sy == 0);
            }
            CHECK(aTriplet[1] != 0xff);
        }
    }
}

TEST_CASE("d2common: the eight drlg path directions point at the move and agree packed") {
    CHECK(DPath::GetPathDirection(10, 10, 20, 10) == 0);
    CHECK(DPath::GetPathDirection(10, 10, 20, 20) == 1);
    CHECK(DPath::GetPathDirection(10, 10, 10, 20) == 2);
    CHECK(DPath::GetPathDirection(10, 10, 0, 20) == 3);
    CHECK(DPath::GetPathDirection(10, 10, 0, 10) == 4);
    CHECK(DPath::GetPathDirection(10, 10, 0, 0) == 5);
    CHECK(DPath::GetPathDirection(10, 10, 10, 0) == 6);
    CHECK(DPath::GetPathDirection(10, 10, 20, 0) == 7);
    for (int dx = -6; dx <= 6; ++dx) {
        for (int dy = -6; dy <= 6; ++dy) {
            if (!dx && !dy) {
                continue;
            }
            CAPTURE(dx);
            CAPTURE(dy);
            const int nDir = DPath::GetPathDirection(50, 50, 50 + dx, 50 + dy);
            CHECK(DPath::GetPathDirectionPacked(Pack(50, 50), Pack(50 + dx, 50 + dy)) == nDir);
            int aTriplet[3] = {9, 9, 9};
            DPath::GetPathDirectionTriplet(50, 50, 50 + dx, 50 + dy, aTriplet);
            int aPacked[3] = {9, 9, 9};
            DPath::GetPathDirectionTripletPacked(aPacked, Pack(50, 50), Pack(50 + dx, 50 + dy));
            CHECK(aTriplet[0] == nDir);
            REQUIRE(nDir >= 0);
            REQUIRE(nDir < 8);
            int sx = 0;
            int sy = 0;
            Step8(nDir, &sx, &sy);
            CHECK(sx * dx + sy * dy > 0);
            for (int i = 0; i < (int)_countof(aPacked); ++i) {
                CHECK(aPacked[i] == aTriplet[i]);
                CHECK(aTriplet[i] >= 0);
                CHECK(aTriplet[i] < 8);
                Step8(aTriplet[i], &sx, &sy);
                // The two alternates still do not move away.
                CHECK(sx * dx + sy * dy >= 0);
            }
            CHECK(aTriplet[1] != aTriplet[0]);
            CHECK(aTriplet[2] != aTriplet[0]);
        }
    }
}

TEST_CASE("d2common: a straight segment's velocity is its unit vector times the speed") {
    // Standing on the target: no direction, no speed, done.
    D2PathSegmentStrc t = Segment(7, 7, 7, 7, 0x80, 0);
    t.nVelocityX = 5;
    t.nVelocityY = 5;
    CHECK(DPath::UpdatePathVelocityAndDirection(&t) == 1);
    CHECK(t.nVelocityX == 0);
    CHECK(t.nVelocityY == 0);
    CHECK(t.nSpeed == 0);

    // Along +x the unit vector is (0x1000, 0) and the 64-direction is 56 (Path/Step.cpp, as
    // d2common_path_test works it): velocity = 0x1000 * 0x100 >> 8.
    t = Segment(10, 10, 15, 10, 0x100, 0);
    CHECK(DPath::UpdatePathVelocityAndDirection(&t) == 1);
    CHECK(t.tDirection.x == 0x1000);
    CHECK(t.tDirection.y == 0);
    CHECK(t.nVelocityX == 0x1000);
    CHECK(t.nVelocityY == 0);
    CHECK(t.nDirection == 56);
    CHECK(t.nDirection == D2Common::PATH::Path::DrlgPathGetDirectionFromCoords(10, 10, 15, 10));

    // Flag 0x200 turns the direction half way round the 64.
    t = Segment(10, 10, 15, 10, 0x100, 0x200);
    DPath::UpdatePathVelocityAndDirection(&t);
    CHECK(t.nDirection == ((56 - 0x20) & 0x3f));

    // Diagonal (0xb50, 0xb50): one subtile away a speed of 0x2000 steps 0x16a00 on both axes,
    // past the 1 << 16 left on each, so the segment overshoots.
    t = Segment(10, 10, 11, 11, 0x2000, 0);
    CHECK(DPath::UpdatePathVelocityAndDirection(&t) == 0);
    CHECK(t.nVelocityX == 0x16a00);
    CHECK(t.nVelocityY == 0x16a00);
    // At speed 0x100 it does not.
    t = Segment(10, 10, 11, 11, 0x100, 0);
    CHECK(DPath::UpdatePathVelocityAndDirection(&t) == 1);
    CHECK(t.nVelocityX == 0xb50);
    CHECK(t.nVelocityY == 0xb50);
}

TEST_CASE("d2common: a fixed-point pair is halved together until both fit 0x10000") {
    int x = 0x40000;
    int y = 0x8000;
    DPath::NormalizeFixedPointPair(&x, &y);
    CHECK(x == 0x10000);
    CHECK(y == 0x2000);
    x = -0x30000;
    y = 0x50000;
    DPath::NormalizeFixedPointPair(&x, &y);
    // y needs three halvings (0x50000 -> 0xa000); x is halved with it.
    CHECK(y == 0xa000);
    CHECK(x == -0x30000 >> 3);
    x = 0x100;
    y = -0x200;
    DPath::NormalizeFixedPointPair(&x, &y);
    CHECK(x == 0x100);
    CHECK(y == -0x200);
}

TEST_CASE("d2common: the scaled velocity vector is the unit vector times the scale") {
    D2VelocityStrc t;
    t.nXV = 0;
    t.nYV = 0;
    DPath::ScaleVelocityVector(0x100, &t, Pack(10, 10), Pack(10, 20));
    CHECK(t.nXV == 0);
    CHECK(t.nYV == 0x1000);
    // Towards -x-y the unit vector is (-0xb50, -0xb50); a scale of 0x200 doubles it.
    DPath::ScaleVelocityVector(0x200, &t, Pack(10, 10), Pack(0, 0));
    CHECK(t.nXV == -0x16a0);
    CHECK(t.nYV == -0x16a0);
}

TEST_CASE("d2common: the circular path spirals out from its centre in 77 distinct steps") {
    D2DynamicPathStrc * p = (D2DynamicPathStrc *)calloc(1, sizeof(D2DynamicPathStrc));
    REQUIRE(p != nullptr);
    p->tGameCoord.tFixed.x = (100 << 16) + 0x8000;
    p->tGameCoord.tFixed.y = (200 << 16) + 0x8000;
    CHECK(DPath::BuildCircularPathPoints(p, nullptr) == 77);
    const int nPoints = (int)p->nPathLength;
    CHECK(nPoints == 77);
    int nPrevX = 100;
    int nPrevY = 200;
    int nMaxR2 = 0;
    for (int i = 0; i < 77; ++i) {
        CAPTURE(i);
        const int nX = p->PathPoints[i].nX;
        const int nY = p->PathPoints[i].nY;
        // A point is written only when the subtile changes.
        CHECK((nX != nPrevX || nY != nPrevY));
        nPrevX = nX;
        nPrevY = nY;
        const int nR2 = (nX - 100) * (nX - 100) + (nY - 200) * (nY - 200);
        nMaxR2 = nR2 > nMaxR2 ? nR2 : nMaxR2;
    }
    // The radius grows by 0x2580 / 0x10000 of a subtile a step, so the walk leaves the centre.
    CHECK(nMaxR2 > 25);
    free(p);
}

TEST_CASE("d2common: the door preset table finds an orientation and type and side per level") {
    namespace Preset = D2Common::Drlg::Preset;
    // gPresetTypeTables: levels 0x1c..0x1f use rows 0..3, row 0 is orientation 7, type 0, side 1
    // and row 1 the same with side 0; row 3 is orientation 5, side 0.
    CHECK(Preset::FindPresetTypeIndex(0x1c, 7u << 20, 1) == 0);
    CHECK(Preset::FindPresetTypeIndex(0x1c, 7u << 20, 0) == 1);
    CHECK(Preset::FindPresetTypeIndex(0x1f, 5u << 20, 0) == 3);
    // Levels 0x1a and 0x1b use rows 4..6: row 6 is orientation 4, type 0, side 0; levels 0x20 and
    // 0x21 start at row 5 and find the same row.
    CHECK(Preset::FindPresetTypeIndex(0x1a, 4u << 20, 0) == 6);
    CHECK(Preset::FindPresetTypeIndex(0x20, 4u << 20, 0) == 6);
    // Row 7 is orientation 4, type 3, side 1: the type comes from bits 8..15.
    CHECK(Preset::FindPresetTypeIndex(0x20, (4u << 20) | (3u << 8), 1) == 7);
    // Bits outside the orientation and type fields do not matter.
    CHECK(Preset::FindPresetTypeIndex(0x1c, (7u << 20) | 0x7f, 1) == 0);
    // A row outside the level's range is not found, nor is a level with no rows.
    CHECK(Preset::FindPresetTypeIndex(0x1c, 4u << 20, 0) == -1);
    CHECK(Preset::FindPresetTypeIndex(0x1c, 7u << 20, 2) == -1);
    CHECK(Preset::FindPresetTypeIndex(1, 7u << 20, 1) == -1);
}

TEST_CASE("d2common: warp tiles face right for orientation 11 and left otherwise") {
    namespace RoomTile = D2Common::Drlg::RoomTile;
    // 'r' and 'l', the LvlWarp Direction column's values.
    CHECK(RoomTile::GetWarpDirectionByte(0xb) == 'r');
    CHECK(RoomTile::GetWarpDirectionByte(0xa) == 'l');
    CHECK(RoomTile::GetWarpDirectionByte(0) == 'l');
}

TEST_CASE("d2common: a plain wall tile is layer 1 and not type 15 and without bit 0x800") {
    namespace DrlgLogic = D2Common::Drlg::DrlgLogic;
    D2DrlgTileDataStrc t;
    memset(&t, 0, sizeof(t));
    t.eTileType = 3;
    t.nFlags = 0x4000;
    CHECK(DrlgLogic::IsPlainWallTile(&t) == 1);
    t.nFlags = 0x4000 | 0x400 | 0x8;
    CHECK(DrlgLogic::IsPlainWallTile(&t) == 1);
    t.nFlags = 0x4000 | 0x800;
    CHECK(DrlgLogic::IsPlainWallTile(&t) == 0);
    t.nFlags = 0x8000;
    CHECK(DrlgLogic::IsPlainWallTile(&t) == 0);
    t.nFlags = 0;
    CHECK(DrlgLogic::IsPlainWallTile(&t) == 0);
    t.nFlags = 0x4000;
    t.eTileType = 0xf;
    CHECK(DrlgLogic::IsPlainWallTile(&t) == 0);
}

TEST_CASE("d2common: world subtile bounds of a room are its tile rect times five and half-open") {
    namespace DrlgRoom = D2Common::Drlg::DrlgRoom;
    D2DrlgCoordsStrc t;
    memset(&t, 0, sizeof(t));
    t.WorldPosition.x = 10;
    t.WorldPosition.y = 20;
    t.nSizeTileX = 8;
    t.nSizeTileY = 4;
    CHECK(DrlgRoom::CheckWorldCoordsInRoomBounds(&t, 50, 100) == 1);
    CHECK(DrlgRoom::CheckWorldCoordsInRoomBounds(&t, 89, 119) == 1);
    CHECK(DrlgRoom::CheckWorldCoordsInRoomBounds(&t, 90, 100) == 0);
    CHECK(DrlgRoom::CheckWorldCoordsInRoomBounds(&t, 50, 120) == 0);
    CHECK(DrlgRoom::CheckWorldCoordsInRoomBounds(&t, 49, 100) == 0);
    CHECK(DrlgRoom::CheckWorldCoordsInRoomBounds(&t, 50, 99) == 0);
}

TEST_CASE("d2common: a room's shape against itself reads its zero width or height") {
    // DrlgRoomGetRoomShape compares the room's tile rect with itself: 1 when it has no width,
    // 3 when it has no height, 4 otherwise.
    ROOM tRoom;
    memset(&tRoom, 0, sizeof(tRoom));
    tRoom.tCoords.sTileRect.left = 40;
    tRoom.tCoords.sTileRect.top = 60;
    tRoom.tCoords.sTileRect.right = 8;
    tRoom.tCoords.sTileRect.bottom = 8;
    CHECK(D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomShape(&tRoom, 0) == 4);
    tRoom.tCoords.sTileRect.right = 0;
    CHECK(D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomShape(&tRoom, 0) == 1);
    tRoom.tCoords.sTileRect.right = 8;
    tRoom.tCoords.sTileRect.bottom = 0;
    CHECK(D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomShape(&tRoom, 1) == 3);
}
