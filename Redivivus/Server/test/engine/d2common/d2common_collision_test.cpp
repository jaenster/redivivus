// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's room collision grid (Collisn/Collisn.cpp; cases of redivivus_engine_test): cell
// masks, the point/cross/3x3 shapes, bounding boxes split across rooms, moves, line tests and
// free-spot searches, on two side-by-side rooms built here with AllocRoomCollisionGrid.
// No case needs the tables.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/ROOM.h"
#include "Source/D2Common/Collision.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace Col = D2Common::Collision;

namespace {

// Two 20x20-subtile rooms side by side: A covers x 100..119, B covers x 120..139, both y 200..219.
// Each lists both as its near rooms, as the act does (a room is in its own list).
struct TwoRooms {
    ROOM a;
    ROOM b;
    D2DrlgRoomTilesStrc tiles;
    ROOM * list[2];

    TwoRooms() {
        memset(&a, 0, sizeof(a));
        memset(&b, 0, sizeof(b));
        memset(&tiles, 0, sizeof(tiles));
        Setup(&a, 100);
        Setup(&b, 120);
        list[0] = &a;
        list[1] = &b;
        a.ppRoomList = list;
        a.nRoomListCount = 2;
        b.ppRoomList = list;
        b.nRoomListCount = 2;
        Col::AllocRoomCollisionGrid(nullptr, &a);
        Col::AllocRoomCollisionGrid(nullptr, &b);
    }
    ~TwoRooms() {
        Col::FreeRoomCollisionGrid(nullptr, &a);
        Col::FreeRoomCollisionGrid(nullptr, &b);
    }
    void Setup(ROOM * p, int nX) {
        p->tCoords.nBackCornerGameX = nX;
        p->tCoords.nBackCornerGameY = 200;
        p->tCoords.nSizeGameX = 20;
        p->tCoords.nSizeGameY = 20;
        p->pRoomTiles = &tiles;
    }
    // The raw cell at world subtile (x,y), whichever room holds it.
    uint16_t Cell(int nX, int nY) {
        ROOM * p = nX < 120 ? &a : &b;
        D2RoomCollisionGridStrc * g = p->pCollisionGrid;
        return g->pMapStart[(nY - 200) * 20 + (nX - p->tCoords.nBackCornerGameX)];
    }
    void Set(int nX, int nY, uint16_t n) {
        ROOM * p = nX < 120 ? &a : &b;
        D2RoomCollisionGridStrc * g = p->pCollisionGrid;
        g->pMapStart[(nY - 200) * 20 + (nX - p->tCoords.nBackCornerGameX)] = n;
    }
    // How many cells of both rooms carry any bit of nMask.
    int Count(uint16_t nMask) {
        int n = 0;
        for (int y = 200; y < 220; ++y) {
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

TEST_CASE("d2common: a room's collision grid copies its coordinates and starts empty") {
    TwoRooms r;
    D2RoomCollisionGridStrc * g = r.a.pCollisionGrid;
    REQUIRE(g != nullptr);
    CHECK(g->tCoords.nBackCornerGameX == 100);
    CHECK(g->tCoords.nBackCornerGameY == 200);
    CHECK(g->tCoords.nSizeGameX == 20);
    CHECK(g->tCoords.nSizeGameY == 20);
    uint16_t * pCells = g->aMap;   // packed: copy before CHECK takes a reference
    CHECK(g->pMapStart == pCells);
    CHECK(r.Count(0xffff) == 0);

    ROOM c;
    memset(&c, 0, sizeof(c));
    Col::FreeRoomCollisionGrid(nullptr, &c);   // no grid: nothing to free
    Col::FreeRoomCollisionGrid(nullptr, nullptr);
    Col::AllocRoomCollisionGrid(nullptr, nullptr);
}

TEST_CASE("d2common: DungeonFindRoomGame finds the near room holding a subtile") {
    TwoRooms r;
    CHECK(Col::DungeonFindRoomGame(&r.a, 100, 200) == &r.a);
    CHECK(Col::DungeonFindRoomGame(&r.a, 119, 219) == &r.a);
    CHECK(Col::DungeonFindRoomGame(&r.a, 120, 200) == &r.b);
    CHECK(Col::DungeonFindRoomGame(&r.b, 105, 210) == &r.a);
    CHECK(Col::DungeonFindRoomGame(&r.a, 99, 210) == nullptr);
    CHECK(Col::DungeonFindRoomGame(&r.a, 140, 210) == nullptr);
    CHECK(Col::DungeonFindRoomGame(&r.a, 110, 220) == nullptr);
    CHECK(Col::DungeonFindRoomGame(nullptr, 110, 210) == nullptr);
}

TEST_CASE("d2common: one cell takes, masks and drops collision bits") {
    TwoRooms r;
    Col::AddCollision(&r.a, 105, 207, COLBIT_WALL | COLBIT_MISSILE_BARRIER);
    CHECK(r.Cell(105, 207) == (COLBIT_WALL | COLBIT_MISSILE_BARRIER));
    CHECK(r.Count(0xffff) == 1);
    CHECK(Col::CheckCollisionBlockPlayerMissile(&r.a, 105, 207, COLBIT_WALL) == COLBIT_WALL);
    CHECK(Col::CheckCollisionBlockPlayerMissile(&r.a, 105, 207, COLBIT_PLAYER) == 0);
    // Reached through the other room too.
    CHECK(Col::CheckCollisionBlockPlayerMissile(&r.b, 105, 207, 0xffff) == (COLBIT_WALL | COLBIT_MISSILE_BARRIER));
    Col::RemoveCollision(&r.a, 105, 207, COLBIT_WALL);
    CHECK(r.Cell(105, 207) == COLBIT_MISSILE_BARRIER);
    // Outside every room the answer is COLLISION_INVALID (0x27), and writes are ignored.
    CHECK(Col::CheckCollisionBlockPlayerMissile(&r.a, 300, 300, 0xffff) == COLLISION_INVALID);
    Col::AddCollision(&r.a, 300, 300, COLBIT_WALL);
    Col::RemoveCollision(&r.a, 300, 300, COLBIT_WALL);
    CHECK(r.Count(0xffff) == 1);
}

TEST_CASE("d2common: the unit sizes mark a point, a cross and a 3x3 square") {
    TwoRooms r;
    Col::AddCollisionWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_POINT, COLBIT_MONSTER);
    CHECK(r.Count(COLBIT_MONSTER) == 1);
    Col::RemoveCollisionWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_POINT, COLBIT_MONSTER);
    CHECK(r.Count(COLBIT_MONSTER) == 0);

    Col::AddCollisionWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_SMALL, COLBIT_MONSTER);
    CHECK(r.Count(COLBIT_MONSTER) == 5);
    CHECK(r.Cell(109, 210) == COLBIT_MONSTER);
    CHECK(r.Cell(111, 210) == COLBIT_MONSTER);
    CHECK(r.Cell(110, 209) == COLBIT_MONSTER);
    CHECK(r.Cell(110, 211) == COLBIT_MONSTER);
    CHECK(r.Cell(109, 209) == 0);
    Col::RemoveCollisionWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_SMALL, COLBIT_MONSTER);
    CHECK(r.Count(0xffff) == 0);

    Col::AddCollisionWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_BIG, COLBIT_PLAYER);
    CHECK(r.Count(COLBIT_PLAYER) == 9);
    CHECK(r.Cell(109, 209) == COLBIT_PLAYER);
    CHECK(r.Cell(111, 211) == COLBIT_PLAYER);
    CHECK(r.Cell(112, 210) == 0);
    Col::RemoveCollisionWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_BIG, COLBIT_PLAYER);
    CHECK(r.Count(0xffff) == 0);

    Col::AddCollisionWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_NONE, COLBIT_PLAYER);
    CHECK(r.Count(0xffff) == 0);
    Col::RemoveCollisionWidth(nullptr, 110, 210, COLLISION_UNIT_SIZE_POINT, COLBIT_PLAYER);
}

TEST_CASE("d2common: a cross on a room edge spills into the next room") {
    TwoRooms r;
    Col::AddCollisionWidth(&r.a, 119, 210, COLLISION_UNIT_SIZE_SMALL, COLBIT_MONSTER);
    CHECK(r.Cell(120, 210) == COLBIT_MONSTER);   // in room B
    CHECK(r.Cell(118, 210) == COLBIT_MONSTER);
    CHECK(r.Count(COLBIT_MONSTER) == 5);
    // Seen from the edge, the cross test asks room B for the cell over the line.
    CHECK(Col::CheckCollisionBlockAllWidth(&r.a, 119, 213, COLLISION_UNIT_SIZE_SMALL, COLBIT_MONSTER) == 0);
    CHECK(Col::CheckCollisionBlockAllWidth(&r.b, 121, 210, COLLISION_UNIT_SIZE_SMALL, COLBIT_MONSTER) == COLBIT_MONSTER);
    Col::RemoveCollisionWidth(&r.b, 119, 210, COLLISION_UNIT_SIZE_SMALL, COLBIT_MONSTER);
    CHECK(r.Count(0xffff) == 0);
}

TEST_CASE("d2common: the width tests see a point, the cross or the square") {
    TwoRooms r;
    r.Set(111, 210, COLBIT_WALL);   // east neighbour of (110,210)
    CHECK(Col::CheckCollisionBlockAllWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_POINT, 0xffff) == 0);
    CHECK(Col::CheckCollisionBlockAllWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_NONE, 0xffff) == 0);
    CHECK(Col::CheckCollisionBlockAllWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_SMALL, 0xffff) == COLBIT_WALL);
    CHECK(Col::CheckCollisionBlockAllWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_SMALL, COLBIT_PLAYER) == 0);
    CHECK(Col::CheckCollisionBlockAllWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_BIG, 0xffff) == COLBIT_WALL);
    CHECK(Col::CheckCollisionBlockAllWidth(&r.a, 110, 210, 4, 0xffff) == COLLISION_ALL);

    r.Set(111, 210, 0);
    r.Set(111, 211, COLBIT_WALL);   // diagonal: outside the cross, inside the square
    CHECK(Col::CheckCollisionBlockAllWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_SMALL, 0xffff) == 0);
    CHECK(Col::CheckCollisionBlockAllWidth(&r.a, 110, 210, COLLISION_UNIT_SIZE_BIG, 0xffff) == COLBIT_WALL);
    CHECK(Col::CheckCollisionVector(&r.a, 110, 210, 3, 3, 0xffff) == COLBIT_WALL);
    CHECK(Col::CheckCollisionVector(&r.a, 110, 210, 1, 1, 0xffff) == 0);
    CHECK(Col::CheckCollisionVector(&r.a, 111, 211, 1, 1, 0xffff) == COLBIT_WALL);

    // The shape tests: a pattern-less unit is a point, the presence shapes a cross or a square.
    CHECK(Col::CheckCollisionBlockAllType(&r.a, 110, 210, COLLISION_PATTERN_NONE, 0xffff) == 0);
    CHECK(Col::CheckCollisionBlockAllType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, 0xffff) == 0);
    CHECK(Col::CheckCollisionBlockAllType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, 0xffff) == 0);
    CHECK(Col::CheckCollisionBlockAllType(&r.a, 110, 210, COLLISION_PATTERN_BIG_PET_PRESENCE, 0xffff) == COLBIT_WALL);
    CHECK(Col::CheckCollisionBlockAllType(&r.a, 110, 210, 9, 0xffff) == COLLISION_ALL);
    CHECK(Col::CheckCollisionBlockPlayerType(&r.a, 110, 210, COLLISION_PATTERN_NONE, 0xffff) == 0);
    CHECK(Col::CheckCollisionBlockPlayerType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_PET_PRESENCE, 0xffff) == 0);
    CHECK(Col::CheckCollisionBlockPlayerType(&r.a, 110, 210, COLLISION_PATTERN_BIG_UNIT_PRESENCE, 0xffff) == 1);
    CHECK(Col::CheckCollisionBlockPlayerType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, 0xffff) == 0);
    CHECK(Col::CheckCollisionBlockPlayerType(&r.a, 111, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, 0xffff) == 1);
    CHECK(Col::CheckCollisionBlockPlayerType(&r.a, 110, 210, 9, 0xffff) == 1);
}

TEST_CASE("d2common: the player cross test checks each of the five cells and the room edges") {
    TwoRooms r;
    const int aDx[5] = { 0, -1, 1, 0, 0 };
    const int aDy[5] = { 0, 0, 0, -1, 1 };
    for (int i = 0; i < 5; ++i) {
        r.Set(110 + aDx[i], 210 + aDy[i], COLBIT_WALL);
        CAPTURE(i);
        CHECK(Col::CheckCollisionBlockPlayerType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 1);
        CHECK(Col::CheckCollisionBlockAllType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == COLBIT_WALL);
        r.Set(110 + aDx[i], 210 + aDy[i], 0);
    }
    // On the outer edges the missing neighbour reads as COLLISION_INVALID (0x27), unmasked.
    CHECK(Col::CheckCollisionBlockAllType(&r.a, 100, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == COLLISION_INVALID);
    CHECK(Col::CheckCollisionBlockAllType(&r.a, 110, 200, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == COLLISION_INVALID);
    CHECK(Col::CheckCollisionBlockAllType(&r.b, 139, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == COLLISION_INVALID);
    CHECK(Col::CheckCollisionBlockAllType(&r.a, 110, 219, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == COLLISION_INVALID);
    CHECK(Col::CheckCollisionBlockAllType(&r.a, 100, 200, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == COLLISION_INVALID);
    CHECK(Col::CheckCollisionBlockAllType(&r.b, 139, 219, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == COLLISION_INVALID);
    CHECK(Col::CheckCollisionBlockPlayerType(&r.a, 100, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 1);
    CHECK(Col::CheckCollisionBlockPlayerType(&r.a, 110, 200, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 1);
    CHECK(Col::CheckCollisionBlockPlayerType(&r.b, 139, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 1);
    CHECK(Col::CheckCollisionBlockPlayerType(&r.a, 110, 219, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 1);
    // Where the two rooms meet nothing is missing: an empty cross is free.
    CHECK(Col::CheckCollisionBlockAllType(&r.a, 119, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 0);
    CHECK(Col::CheckCollisionBlockAllType(&r.b, 120, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 0);
    CHECK(Col::CheckCollisionBlockPlayerType(&r.a, 119, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 0);
    CHECK(Col::CheckCollisionBlockPlayerType(&r.b, 120, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 0);
    CHECK(Col::CheckCollisionBlockAllType(&r.a, 300, 300, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == COLBIT_WALL);
    CHECK(Col::CheckCollisionBlockPlayerType(&r.a, 300, 300, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_WALL) == 1);
}

TEST_CASE("d2common: the presence shapes add the unit-related and pet bits") {
    TwoRooms r;
    // Small unit: a cross of the flag plus COLLIDE_UNIT_RELATED (0x1000) on the centre.
    Col::AddCollisionType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_MONSTER);
    CHECK(r.Count(COLBIT_MONSTER) == 5);
    CHECK(r.Count(COLLIDE_UNIT_RELATED) == 1);
    CHECK(r.Cell(110, 210) == (COLBIT_MONSTER | COLLIDE_UNIT_RELATED));
    Col::RemoveCollisionType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_MONSTER);
    CHECK(r.Count(0xffff) == 0);

    // Big unit: a 3x3 square plus a cross of COLLIDE_UNIT_RELATED.
    Col::AddCollisionType(&r.a, 110, 210, COLLISION_PATTERN_BIG_UNIT_PRESENCE, COLBIT_MONSTER);
    CHECK(r.Count(COLBIT_MONSTER) == 9);
    CHECK(r.Count(COLLIDE_UNIT_RELATED) == 5);
    Col::RemoveCollisionType(&r.a, 110, 210, COLLISION_PATTERN_BIG_UNIT_PRESENCE, COLBIT_MONSTER);
    CHECK(r.Count(0xffff) == 0);

    // Pets use COLLIDE_PET (0x2000) the same way.
    Col::AddCollisionType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_PET_PRESENCE, COLBIT_MONSTER);
    CHECK(r.Count(COLLIDE_PET) == 1);
    Col::RemoveCollisionType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_PET_PRESENCE, COLBIT_MONSTER);
    Col::AddCollisionType(&r.a, 110, 210, COLLISION_PATTERN_BIG_PET_PRESENCE, COLBIT_MONSTER);
    CHECK(r.Count(COLLIDE_PET) == 5);
    CHECK(r.Count(COLBIT_MONSTER) == 9);
    Col::RemoveCollisionType(&r.a, 110, 210, COLLISION_PATTERN_BIG_PET_PRESENCE, COLBIT_MONSTER);
    CHECK(r.Count(0xffff) == 0);

    // No-presence: only the cross. No pattern: nothing. A zero flag adds no extra bit.
    Col::AddCollisionType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MISSILE);
    CHECK(r.Count(0xffff) == 5);
    Col::RemoveCollisionType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MISSILE);
    Col::AddCollisionType(&r.a, 110, 210, COLLISION_PATTERN_NONE, COLBIT_MISSILE);
    Col::AddCollisionType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, 0);
    Col::AddCollisionType(&r.a, 110, 210, 9, COLBIT_MISSILE);
    CHECK(r.Count(0xffff) == 0);
    Col::RemoveCollisionType(nullptr, 110, 210, COLLISION_PATTERN_SMALL_UNIT_PRESENCE, COLBIT_MISSILE);
    Col::RemoveCollisionType(&r.a, 110, 210, 9, COLBIT_MISSILE);
    Col::RemoveCollisionType(&r.a, 110, 210, COLLISION_PATTERN_NONE, COLBIT_MISSILE);
}

// BoundingBox (0064d0d0): left = x - w/2, right = left + w - 1, the same in y.
TEST_CASE("d2common: a collision vector across two rooms fills its box in both") {
    TwoRooms r;
    // 4x4 at (119,210): x 117..120, y 208..211; column 120 is room B's.
    Col::AddCollisionVector(&r.a, 119, 210, 4, 4, COLBIT_OBJECT);
    CHECK(r.Count(COLBIT_OBJECT) == 16);
    CHECK(r.Cell(117, 208) == COLBIT_OBJECT);
    CHECK(r.Cell(120, 211) == COLBIT_OBJECT);
    CHECK(r.Cell(121, 210) == 0);
    CHECK(r.Cell(116, 210) == 0);
    CHECK(Col::CheckCollisionVector(&r.a, 119, 210, 4, 4, COLBIT_OBJECT) == COLBIT_OBJECT);
    CHECK(Col::CheckCollisionVector(&r.a, 125, 215, 2, 2, COLBIT_OBJECT) == 0);
    Col::RemoveCollisionVector(&r.a, 119, 210, 4, 4, COLBIT_OBJECT);
    CHECK(r.Count(0xffff) == 0);

    // 1x1 vectors are single cells; empty vectors do nothing.
    Col::AddCollisionVector(&r.b, 130, 205, 1, 1, COLBIT_ITEM);
    CHECK(r.Cell(130, 205) == COLBIT_ITEM);
    CHECK(r.Count(0xffff) == 1);
    Col::RemoveCollisionVector(&r.b, 130, 205, 0, 1, COLBIT_ITEM);
    CHECK(r.Count(0xffff) == 1);
    Col::RemoveCollisionVector(&r.b, 130, 205, 1, 1, COLBIT_ITEM);
    CHECK(r.Count(0xffff) == 0);
}

TEST_CASE("d2common: bounding boxes off the grid read as blocked") {
    TwoRooms r;
    D2BoundingBoxStrc box;
    box.nLeft = 110;
    box.nRight = 111;
    box.nBottom = 205;
    box.nTop = 206;
    CHECK(Col::CheckCollisionBoundingBox(&r.a, &box, 0xffff) == 0);
    CHECK(Col::CheckCollisionBlockPlayerBoundingBox(&r.a, &box, 0xffff) == 0);
    Col::AddCollisionBoundingBox(&r.a, &box, COLBIT_DOOR);
    CHECK(r.Count(COLBIT_DOOR) == 4);
    CHECK(Col::CheckCollisionBoundingBox(&r.a, &box, 0xffff) == COLBIT_DOOR);
    CHECK(Col::CheckCollisionBlockPlayerBoundingBox(&r.a, &box, COLBIT_DOOR) == 1);
    CHECK(Col::CheckCollisionBlockPlayerBoundingBox(&r.a, &box, COLBIT_WALL) == 0);
    Col::RemoveCollisionBoundingBox(&r.a, &box, COLBIT_DOOR);
    CHECK(r.Count(0xffff) == 0);

    // Running past the bottom of both rooms: the part below has no room, so 0x27.
    box.nBottom = 218;
    box.nTop = 221;
    CHECK(Col::CheckCollisionBoundingBox(&r.a, &box, 0xffff) == COLLISION_INVALID);
    CHECK(Col::CheckCollisionBlockPlayerBoundingBox(&r.a, &box, 0xffff) == 1);
    Col::AddCollisionBoundingBox(&r.a, &box, COLBIT_DOOR);
    CHECK(r.Count(COLBIT_DOOR) == 4);   // only y 218..219 are on a grid
    Col::RemoveCollisionBoundingBox(&r.a, &box, COLBIT_DOOR);
    CHECK(r.Count(0xffff) == 0);

    // An inverted box or one outside every room.
    box.nBottom = 210;
    box.nTop = 205;
    CHECK(Col::CheckCollisionBoundingBox(&r.a, &box, 0xffff) == COLLISION_INVALID);
    CHECK(Col::CheckCollisionBlockPlayerBoundingBox(&r.a, &box, 0xffff) == 1);
    box.nLeft = 300;
    box.nRight = 301;
    box.nBottom = 300;
    box.nTop = 301;
    CHECK(Col::CheckCollisionBoundingBox(&r.a, &box, 0xffff) == COLLISION_INVALID);
    CHECK(Col::CheckCollisionBlockPlayerBoundingBox(&r.a, &box, 0xffff) == 1);
    Col::AddCollisionBoundingBox(&r.a, &box, COLBIT_DOOR);
    Col::RemoveCollisionBoundingBox(&r.a, &box, COLBIT_DOOR);
    CHECK(r.Count(0xffff) == 0);
}

TEST_CASE("d2common: moving a collision mark stays put when the new spot is a wall") {
    TwoRooms r;
    Col::AddCollisionWidth(&r.a, 105, 205, COLLISION_UNIT_SIZE_POINT, COLBIT_PLAYER);
    CHECK(Col::RemoveGetCollisionWidth(&r.a, 105, 205, 106, 205, COLLISION_UNIT_SIZE_POINT, COLBIT_PLAYER, 0xffff) == 0);
    CHECK(r.Cell(105, 205) == 0);
    CHECK(r.Cell(106, 205) == COLBIT_PLAYER);
    r.Set(107, 205, COLBIT_WALL);
    CHECK(Col::RemoveGetCollisionWidth(&r.a, 106, 205, 107, 205, COLLISION_UNIT_SIZE_POINT, COLBIT_PLAYER, 0xffff) == COLBIT_WALL);
    CHECK(r.Cell(106, 205) == COLBIT_PLAYER);
    CHECK(r.Cell(107, 205) == COLBIT_WALL);
    r.Set(107, 205, 0);
    Col::RemoveCollisionWidth(&r.a, 106, 205, COLLISION_UNIT_SIZE_POINT, COLBIT_PLAYER);

    // The shape version moves whenever the new spot is clear of the checked bits.
    Col::AddCollisionType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MONSTER);
    CHECK(Col::RemoveGetCollisionType(&r.a, 110, 210, 112, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MONSTER, COLBIT_WALL) == 0);
    CHECK(r.Cell(110, 210) == 0);
    CHECK(r.Cell(112, 210) == COLBIT_MONSTER);
    r.Set(115, 210, COLBIT_WALL);
    CHECK(Col::RemoveGetCollisionType(&r.a, 112, 210, 114, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MONSTER, COLBIT_WALL) == COLBIT_WALL);
    CHECK(r.Cell(112, 210) == COLBIT_MONSTER);
    CHECK(r.Cell(114, 210) == 0);
    r.Set(115, 210, 0);

    // UpdateGetCollision only looks: the mark is back where it was.
    CHECK(Col::UpdateGetCollision(&r.a, 112, 210, 116, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MONSTER, COLBIT_MONSTER) == 0);
    CHECK(r.Cell(112, 210) == COLBIT_MONSTER);
    CHECK(Col::UpdateGetCollision(&r.a, 112, 210, 113, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MONSTER, COLBIT_MONSTER) == 0);
    Col::RemoveCollisionType(&r.a, 112, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MONSTER);
    CHECK(r.Count(0xffff) == 0);
}

TEST_CASE("d2common: moving a collision mark from one room into the next") {
    TwoRooms r;
    Col::AddCollisionWidth(&r.a, 118, 205, COLLISION_UNIT_SIZE_POINT, COLBIT_MONSTER);
    CHECK(Col::UpdateGetCollisionWidth(&r.a, 118, 205, &r.b, 125, 205, COLLISION_UNIT_SIZE_POINT, COLBIT_MONSTER, 0xffff) == 0);
    CHECK(r.Cell(118, 205) == 0);
    CHECK(r.Cell(125, 205) == COLBIT_MONSTER);
    CHECK(Col::UpdateCollisionWidth(&r.b, 125, 205, &r.a, 101, 201, COLLISION_UNIT_SIZE_POINT, COLBIT_MONSTER) == 0);
    CHECK(r.Cell(125, 205) == 0);
    CHECK(r.Cell(101, 201) == COLBIT_MONSTER);
    // No old room: the mark is only added, and the old cell's bits are reported.
    CHECK(Col::UpdateGetCollisionWidth(nullptr, 0, 0, &r.a, 101, 201, COLLISION_UNIT_SIZE_POINT, COLBIT_PLAYER, 0xffff) == COLBIT_MONSTER);
    CHECK(r.Cell(101, 201) == (COLBIT_MONSTER | COLBIT_PLAYER));
    Col::UpdateCollisionWidth(nullptr, 0, 0, &r.a, 102, 201, COLLISION_UNIT_SIZE_POINT, COLBIT_ITEM);
    CHECK(r.Cell(102, 201) == COLBIT_ITEM);
    r.Set(101, 201, 0);
    r.Set(102, 201, 0);

    Col::AddCollisionType(&r.a, 110, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MONSTER);
    CHECK(Col::UpdateGetCollisionType(&r.a, 110, 210, &r.b, 130, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MONSTER, COLBIT_WALL) == 0);
    CHECK(r.Count(COLBIT_MONSTER) == 5);
    CHECK(r.Cell(130, 210) == COLBIT_MONSTER);
    CHECK(r.Cell(110, 210) == 0);
    r.Set(131, 210, COLBIT_WALL);
    CHECK(Col::UpdateGetCollisionType(&r.b, 130, 210, &r.a, 110, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MONSTER, COLBIT_WALL) == 0);
    CHECK(r.Cell(110, 210) == COLBIT_MONSTER);
    // Blocked: the mark goes back to the old room.
    CHECK(Col::UpdateGetCollisionType(&r.a, 110, 210, &r.b, 130, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MONSTER, COLBIT_WALL) == 1);
    CHECK(r.Cell(110, 210) == COLBIT_MONSTER);
    CHECK(r.Cell(130, 210) == 0);
    r.Set(131, 210, 0);
    Col::UpdateCollisionType(&r.a, 110, 210, &r.b, 135, 215, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MONSTER);
    CHECK(r.Cell(135, 215) == COLBIT_MONSTER);
    CHECK(r.Cell(110, 210) == 0);
    Col::UpdateCollisionType(nullptr, 0, 0, &r.a, 110, 210, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MONSTER);
    CHECK(r.Cell(110, 210) == 0);   // without an old room nothing happens
    Col::RemoveCollisionType(&r.b, 135, 215, COLLISION_PATTERN_SMALL_NO_PRESENCE, COLBIT_MONSTER);
    CHECK(r.Count(0xffff) == 0);
}

// TestCollision returns 1 when the line is blocked and writes the blocking cell back.
TEST_CASE("d2common: a line test stops at the first blocking cell") {
    TwoRooms r;
    POINT tFrom;
    POINT tTo;
    // Along a row, across the room line.
    tFrom.x = 102;
    tFrom.y = 205;
    tTo.x = 135;
    tTo.y = 205;
    CHECK(Col::TestCollision(&r.a, &tFrom, &tTo, COLBIT_WALL) == 0);
    r.Set(125, 205, COLBIT_WALL);
    CHECK(Col::TestCollision(&r.a, &tFrom, &tTo, COLBIT_WALL) == 1);
    CHECK(tTo.x == 125);
    CHECK(tTo.y == 205);
    // Backwards along the same row, from room B.
    tFrom.x = 135;
    tTo.x = 102;
    tTo.y = 205;
    CHECK(Col::TestCollision(&r.b, &tFrom, &tTo, COLBIT_WALL) == 1);
    CHECK(tTo.x == 125);
    r.Set(125, 205, 0);

    // Down a column, and back up.
    tFrom.x = 110;
    tFrom.y = 201;
    tTo.x = 110;
    tTo.y = 218;
    CHECK(Col::TestCollision(&r.a, &tFrom, &tTo, COLBIT_WALL) == 0);
    r.Set(110, 212, COLBIT_WALL);
    CHECK(Col::TestCollision(&r.a, &tFrom, &tTo, COLBIT_WALL) == 1);
    CHECK(tTo.x == 110);
    CHECK(tTo.y == 212);
    tFrom.y = 218;
    tTo.x = 110;
    tTo.y = 201;
    CHECK(Col::TestCollision(&r.a, &tFrom, &tTo, COLBIT_WALL) == 1);
    CHECK(tTo.y == 212);
    r.Set(110, 212, 0);

    // A 45-degree diagonal steps through (107,207).
    tFrom.x = 102;
    tFrom.y = 202;
    tTo.x = 112;
    tTo.y = 212;
    CHECK(Col::TestCollision(&r.a, &tFrom, &tTo, COLBIT_WALL) == 0);
    r.Set(107, 207, COLBIT_WALL);
    CHECK(Col::TestCollision(&r.a, &tFrom, &tTo, COLBIT_WALL) == 1);
    CHECK(tTo.x == 107);
    CHECK(tTo.y == 207);
    r.Set(107, 207, 0);

    // Steep lines, both ways.
    tFrom.x = 105;
    tFrom.y = 201;
    tTo.x = 108;
    tTo.y = 215;
    CHECK(Col::TestCollision(&r.a, &tFrom, &tTo, COLBIT_WALL) == 0);
    tFrom.x = 108;
    tFrom.y = 215;
    tTo.x = 105;
    tTo.y = 201;
    CHECK(Col::TestCollision(&r.a, &tFrom, &tTo, COLBIT_WALL) == 0);

    // A single point: blocked only by its own cell. No room: blocked.
    tFrom.x = 111;
    tFrom.y = 211;
    tTo = tFrom;
    CHECK(Col::TestCollision(&r.a, &tFrom, &tTo, COLBIT_WALL) == 0);
    r.Set(111, 211, COLBIT_WALL);
    CHECK(Col::TestCollision(&r.a, &tFrom, &tTo, COLBIT_WALL) == 1);
    CHECK(Col::TestCollision(nullptr, &tFrom, &tTo, COLBIT_WALL) == 1);
}

TEST_CASE("d2common: the free-spot search keeps a free point and takes the nearest free one") {
    TwoRooms r;
    POINT t;
    t.x = 110;
    t.y = 210;
    CHECK(Col::GetFreeCoordinatesWithMaxDistance(&r.a, &t, COLLISION_UNIT_SIZE_POINT, COLBIT_WALL, FALSE, 10) == &r.a);
    CHECK(t.x == 110);
    CHECK(t.y == 210);

    // Blocked: the first ring is scanned row by row, the first distance-1 spot is (x-1, y).
    r.Set(110, 210, COLBIT_WALL);
    CHECK(Col::GetFreeCoordinatesWithNeighboorRooms(&r.a, &t, COLLISION_UNIT_SIZE_POINT, COLBIT_WALL, FALSE) == &r.a);
    CHECK(t.x == 109);
    CHECK(t.y == 210);

    // With the whole first ring blocked and a two-ring limit there is nothing.
    for (int y = 209; y <= 211; ++y) {
        for (int x = 109; x <= 111; ++x) {
            r.Set(x, y, COLBIT_WALL);
        }
    }
    t.x = 110;
    t.y = 210;
    CHECK(Col::GetFreeCoordinatesWithMaxDistance(&r.a, &t, COLLISION_UNIT_SIZE_POINT, COLBIT_WALL, FALSE, 2) == nullptr);
    CHECK(Col::GetFreeCoordinatesWithMaxDistance(&r.a, &t, COLLISION_UNIT_SIZE_POINT, COLBIT_WALL, TRUE, 2) == &r.a);
    // The second ring: its column pass meets (108,210) at distance 2 before the row pass's (110,208).
    CHECK(Col::GetFreeCoordinatesWithIncrementValue(&r.a, &t, COLLISION_UNIT_SIZE_POINT, COLBIT_WALL, 1) == &r.a);
    CHECK(t.x == 108);
    CHECK(t.y == 210);
}

TEST_CASE("d2common: the spiral search starts one step up and left") {
    TwoRooms r;
    POINT t;
    t.x = 110;
    t.y = 210;
    ROOM * pRoom = nullptr;
    Col::FindFreeCoordSpiral(&r.a, &t, 1, COLBIT_WALL, &pRoom);
    CHECK(pRoom == &r.a);
    CHECK(t.x == 109);
    CHECK(t.y == 209);
    // A wall in the 3x3 box there pushes it on.
    r.Set(109, 209, COLBIT_WALL);
    t.x = 110;
    t.y = 210;
    Col::FindFreeCoordSpiral(&r.a, &t, 1, COLBIT_WALL, &pRoom);
    CHECK(pRoom != nullptr);
    CHECK(Col::CheckCollisionVector(pRoom, t.x, t.y, 3, 3, COLBIT_WALL) == 0);
}
