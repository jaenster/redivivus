// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's room collision grid, fifth round (Collisn/Collisn.cpp): the cross tests at the four
// inner corners where four rooms meet and on a room one subtile wide, the presence shapes with
// no flag, the spiral free-spot search across rooms and off the map, and the line test starting
// outside its room, crossing rows of rooms and stopping on a room's last cell. Built on 2x2
// hand-made rooms; no case needs the tables.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/Collision.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace Col = D2Common::Collision;

namespace {

// Four 20x20-subtile rooms in a square: A x 100..119 y 200..219, B x 120..139 y 200..219,
// C x 100..119 y 220..239, D x 120..139 y 220..239. Each lists all four as its near rooms.
struct FourRooms {
    D2RoomStrc r[4];
    D2DrlgRoomTilesStrc tiles;
    D2RoomStrc * list[4];

    FourRooms() {
        memset(r, 0, sizeof(r));
        memset(&tiles, 0, sizeof(tiles));
        for (int i = 0; i < (int)_countof(r); ++i) {
            D2RoomStrc * p = &r[i];
            p->sCoords.dwXStart = 100 + 20 * (i & 1);
            p->sCoords.dwYStart = 200 + 20 * (i >> 1);
            p->sCoords.dwXSize = 20;
            p->sCoords.dwYSize = 20;
            p->pRoomTiles = &tiles;
            p->ppRoomList = list;
            p->nRoomListCount = 4;
            list[i] = p;
        }
        for (int i = 0; i < (int)_countof(r); ++i) {
            Col::AllocRoomCollisionGrid(nullptr, &r[i]);
        }
    }
    ~FourRooms() {
        for (int i = 0; i < (int)_countof(r); ++i) {
            Col::FreeRoomCollisionGrid(nullptr, &r[i]);
        }
    }
    D2RoomStrc * At(int nX, int nY) { return &r[(nX >= 120 ? 1 : 0) + (nY >= 220 ? 2 : 0)]; }
    D2RoomStrc * A() { return &r[0]; }
    D2RoomStrc * B() { return &r[1]; }
    D2RoomStrc * C() { return &r[2]; }
    D2RoomStrc * D() { return &r[3]; }
    uint16_t & Cell(int nX, int nY) {
        D2RoomStrc * p = At(nX, nY);
        return p->pCollisionGrid->pMapStart[(nY - p->sCoords.dwYStart) * 20 + (nX - p->sCoords.dwXStart)];
    }
    void Fill(uint16_t n) {
        for (int y = 200; y < 240; ++y) {
            for (int x = 100; x < 140; ++x) {
                Cell(x, y) = n;
            }
        }
    }
    int Count(uint16_t nMask) {
        int n = 0;
        for (int y = 200; y < 240; ++y) {
            for (int x = 100; x < 140; ++x) {
                if (Cell(x, y) & nMask) {
                    ++n;
                }
            }
        }
        return n;
    }
};

}  // namespace

// sCheckCollisionBlockPlayerCross / sCheckCollisionCross: a cell on a room's corner has two of its
// cross neighbours in other rooms (edge cases 3, 6, 9 and 12) and asks those rooms for them.
TEST_CASE("d2common: the cross tests at the four inner corners read both neighbouring rooms") {
    FourRooms f;
    // Corner cell, its room, and the two neighbours outside that room.
    struct Corner {
        int x, y, room, ax, ay, bx, by;
    };
    const Corner aCorners[4] = {
        {120, 220, 3, 119, 220, 120, 219},  // D's top-left: case 3
        {119, 220, 2, 120, 220, 119, 219},  // C's top-right: case 6
        {120, 219, 1, 119, 219, 120, 220},  // B's bottom-left: case 9
        {119, 219, 0, 120, 219, 119, 220},  // A's bottom-right: case 12
    };
    for (int i = 0; i < (int)_countof(aCorners); ++i) {
        const Corner & c = aCorners[i];
        CAPTURE(i);
        D2RoomStrc * p = &f.r[c.room];
        CHECK(Col::CheckCollisionBlockPlayerType(p, c.x, c.y, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 0);
        CHECK(Col::CheckCollisionBlockAllType(p, c.x, c.y, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 0);
        // Either outside neighbour blocks; the masked bit comes back from the cross test.
        f.Cell(c.ax, c.ay) = COLBIT_WALL;
        CHECK(Col::CheckCollisionBlockPlayerType(p, c.x, c.y, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 1);
        CHECK(Col::CheckCollisionBlockAllType(p, c.x, c.y, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == COLBIT_WALL);
        CHECK(Col::CheckCollisionBlockAllType(p, c.x, c.y, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_PLAYER) == 0);
        f.Cell(c.ax, c.ay) = 0;
        f.Cell(c.bx, c.by) = COLBIT_MONSTER;
        CHECK(Col::CheckCollisionBlockPlayerType(p, c.x, c.y, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_MONSTER) == 1);
        CHECK(Col::CheckCollisionBlockAllType(p, c.x, c.y, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_MONSTER) == COLBIT_MONSTER);
        CHECK(Col::CheckCollisionBlockAllWidth(p, c.x, c.y, COLLISION_UNIT_SIZE_SMALL, COLBIT_MONSTER) == COLBIT_MONSTER);
        f.Cell(c.bx, c.by) = 0;
        // The diagonal cell is outside the cross.
        f.Cell(c.ax, c.by) = COLBIT_WALL;
        CHECK(Col::CheckCollisionBlockPlayerType(p, c.x, c.y, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 0);
        CHECK(Col::CheckCollisionBlockAllType(p, c.x, c.y, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 0);
        f.Cell(c.ax, c.by) = 0;
    }
    // The outer corners have no room beyond them: blocked, and COLLISION_INVALID (0x27) unmasked.
    CHECK(Col::CheckCollisionBlockPlayerType(f.B(), 139, 200, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 1);
    CHECK(Col::CheckCollisionBlockPlayerType(f.C(), 100, 239, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 1);
    CHECK(Col::CheckCollisionBlockAllType(f.C(), 100, 239, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == COLLISION_INVALID);
    CHECK(Col::CheckCollisionBlockAllType(f.B(), 139, 200, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == COLLISION_INVALID);
}

// A room one subtile wide is on both its west and east edge at once (edge case 5), which no
// branch handles: the player test reports blocked, the mask test returns the whole mask.
TEST_CASE("d2common: a cross on a room one subtile wide is blocked") {
    D2RoomStrc a;
    D2DrlgRoomTilesStrc tiles;
    D2RoomStrc * list[1] = {&a};
    memset(&a, 0, sizeof(a));
    memset(&tiles, 0, sizeof(tiles));
    a.sCoords.dwXStart = 50;
    a.sCoords.dwYStart = 60;
    a.sCoords.dwXSize = 1;
    a.sCoords.dwYSize = 10;
    a.pRoomTiles = &tiles;
    a.ppRoomList = list;
    a.nRoomListCount = 1;
    Col::AllocRoomCollisionGrid(nullptr, &a);
    CHECK(Col::CheckCollisionBlockPlayerType(&a, 50, 65, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 1);
    CHECK(Col::CheckCollisionBlockAllType(&a, 50, 65, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == COLBIT_WALL);
    CHECK(Col::CheckCollisionBlockAllType(&a, 50, 65, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, 0x123) == 0x123);
    // A single point is just its cell.
    CHECK(Col::CheckCollisionBlockAllWidth(&a, 50, 65, COLLISION_UNIT_SIZE_POINT, COLBIT_WALL) == 0);
    Col::FreeRoomCollisionGrid(nullptr, &a);
}

// AddCollisionType / RemoveCollisionType (001370c0, 001372d0): the presence shapes add their
// unit-related (0x1000) or pet (0x2000) bit only along with a flag; with flag 0 nothing changes.
TEST_CASE("d2common: the presence shapes with no flag leave the grid as it was") {
    FourRooms f;
    const int aTypes[5] = {
        COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLLISION_PATTERN_BIG_UNIT_PRESENCE, COLLISION_PATTERN_SMALL_PET_PRESENCE,
        COLLISION_PATTERN_BIG_PET_PRESENCE, COLLISION_PATTERN_SMALL_NO_PRESENCE,
    };
    for (int i = 0; i < (int)_countof(aTypes); ++i) {
        CAPTURE(aTypes[i]);
        Col::AddCollisionType(f.A(), 110, 210, (eD2CollisionShapeType)aTypes[i], 0);
        CHECK(f.Count(0xffff) == 0);
    }
    // Removing with no flag leaves the bits a real add put there.
    Col::AddCollisionType(f.A(), 110, 210, COLLISION_PATTERN_BIG_PET_PRESENCE, COLBIT_MONSTER);
    const int nMonster = f.Count(COLBIT_MONSTER);
    const int nPet = f.Count(0x2000);
    CHECK(nMonster == 9);
    CHECK(nPet == 5);
    for (int i = 0; i < (int)_countof(aTypes); ++i) {
        Col::RemoveCollisionType(f.A(), 110, 210, (eD2CollisionShapeType)aTypes[i], 0);
    }
    CHECK(f.Count(COLBIT_MONSTER) == nMonster);
    CHECK(f.Count(0x2000) == nPet);
    Col::RemoveCollisionType(f.A(), 110, 210, (eD2CollisionShapeType)9, COLBIT_MONSTER);  // unknown: nothing
    CHECK(f.Count(COLBIT_MONSTER) == nMonster);
    Col::RemoveCollisionType(f.A(), 110, 210, COLLISION_PATTERN_BIG_PET_PRESENCE, COLBIT_MONSTER);
    CHECK(f.Count(0xffff) == 0);
}

// FindFreeCoordSpiral (00138aeb) tests (x, y) for a free (size + 2)-square box, x and y stepping
// by 2 from -r to r - 2 for r = 1..49, and looks the point up in the next room when it leaves
// the row's room. With room A walled, a search from A's east edge finds room B.
TEST_CASE("d2common: the spiral search crosses into the next room and gives up when all is walled") {
    FourRooms f;
    for (int y = 200; y < 220; ++y) {
        for (int x = 100; x < 120; ++x) {
            f.Cell(x, y) = COLBIT_WALL;
        }
    }
    POINT t;
    t.x = 119;
    t.y = 210;
    D2RoomStrc * pFound = nullptr;
    Col::FindFreeCoordSpiral(f.A(), &t, 0, COLBIT_WALL, &pFound);
    // Radii 1..3 only reach x <= 120, whose 2x2 box still holds column 119; at radius 4 the
    // first row (y - 4) reaches x = 121, box x 120..121, y 205..206, all in B.
    CHECK(pFound == f.B());
    CHECK(t.x == 121);
    CHECK(t.y == 206);

    // Walled rows above: from C's top edge the search finds C again past the wall of A.
    t.x = 110;
    t.y = 220;
    pFound = nullptr;
    Col::FindFreeCoordSpiral(f.A(), &t, 0, COLBIT_WALL, &pFound);
    CHECK(pFound == f.C());
    CHECK(t.y >= 221);
    CHECK(Col::CheckCollisionVector(f.C(), t.x, t.y, 2, 2, COLBIT_WALL) == 0);

    f.Fill(COLBIT_WALL);
    t.x = 120;
    t.y = 220;
    pFound = f.A();
    Col::FindFreeCoordSpiral(f.D(), &t, 0, COLBIT_WALL, &pFound);
    CHECK(pFound == nullptr);
}

// TestCollision (00137aa1): 1 when the line meets a cell carrying the mask or leaves the loaded
// rooms (that cell written back), 0 when it reaches its end.
TEST_CASE("d2common: line tests start in the right room, cross rows of rooms and end on a room's last cell") {
    FourRooms f;
    POINT tFrom;
    POINT tTo;
    // Started from room B for a point in A: the start room is looked up first.
    tFrom.x = 105;
    tFrom.y = 205;
    tTo.x = 115;
    tTo.y = 209;
    CHECK(Col::TestCollision(f.B(), &tFrom, &tTo, COLBIT_WALL) == 0);

    // A steep line from A down into C: clear, then stopped by a wall in C.
    tFrom.x = 110;
    tFrom.y = 205;
    tTo.x = 113;
    tTo.y = 235;
    CHECK(Col::TestCollision(f.A(), &tFrom, &tTo, COLBIT_WALL) == 0);
    // dx 3, dy 30: x steps once every 10 rows, so (111, 215), (112, 225), (113, 235).
    f.Cell(112, 228) = COLBIT_WALL;
    CHECK(Col::TestCollision(f.A(), &tFrom, &tTo, COLBIT_WALL) == 1);
    CHECK(tTo.x == 112);
    CHECK(tTo.y == 228);
    f.Cell(112, 228) = 0;

    // A shallow line ending on A's last column, and a steep one ending on A's last row.
    tFrom.x = 105;
    tFrom.y = 210;
    tTo.x = 119;
    tTo.y = 213;
    CHECK(Col::TestCollision(f.A(), &tFrom, &tTo, COLBIT_WALL) == 0);
    tFrom.x = 110;
    tFrom.y = 205;
    tTo.x = 112;
    tTo.y = 219;
    CHECK(Col::TestCollision(f.A(), &tFrom, &tTo, COLBIT_WALL) == 0);

    // Steep, out of C's bottom: the first cell past the rooms (y 240) is where it stops.
    tFrom.x = 110;
    tFrom.y = 230;
    tTo.x = 111;
    tTo.y = 245;
    CHECK(Col::TestCollision(f.C(), &tFrom, &tTo, COLBIT_WALL) == 1);
    CHECK(tTo.x == 110);
    CHECK(tTo.y == 240);

    // Steep upwards from C into A.
    tFrom.x = 112;
    tFrom.y = 235;
    tTo.x = 110;
    tTo.y = 205;
    CHECK(Col::TestCollision(f.C(), &tFrom, &tTo, COLBIT_WALL) == 0);
}
