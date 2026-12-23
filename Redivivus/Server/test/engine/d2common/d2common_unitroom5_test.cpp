// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's room unit lists (Units/UnitRoom.cpp) on hand-built rooms: the draw-order pass by
// screen Y (SortUnitListByTargetY, 0018e331), the membership test (DrlgRoomIsUnitInRoom, 0018e693),
// clearing a unit's room link (DrlgRoomClearUnitRoomLink, 0018e3e3), the update list and the
// allied count kept by adding and removing units. No tables needed.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/ROOM.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/Drlg/D2DrlgActStrc.h"
#include "Source/D2Common/Unit.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>

namespace URoom = D2Common::Unit;

namespace {

// A zeroed room covering subtiles (0, 0)..(nSize - 1, nSize - 1), with an act of its own.
struct TestRoom {
    ROOM room;
    D2DrlgActStrc act;
};

TestRoom * NewRoom(int nSize) {
    TestRoom * t = (TestRoom *)calloc(1, sizeof(TestRoom));
    t->room.pDrlgAct = &t->act;
    t->room.tCoords.nSizeGameX = nSize;
    t->room.tCoords.nSizeGameY = nSize;
    return t;
}

// An item standing at (nX, nY) with this screen Y, not yet in any room.
D2cTestUnit * NewStatic(int nX, int nY, int nScreenY) {
    D2cTestUnit * t = D2cMakeUnitAt(UNIT_ITEM, nX, nY);
    t->stat.nScreenY = nScreenY;
    return t;
}

// The room's unit list, head first.
int ListLength(ROOM * pRoom) {
    int n = 0;
    for (D2UnitStrc * p = pRoom->pUnitList; p; p = p->ptRoomNext) {
        n++;
    }
    return n;
}

}  // namespace

// SortUnitListByTargetY makes a single bubble pass: the inner loop ends with no next unit, and the
// outer one tests that same null next unit and returns (Game.exe 0064c146: cmp bSwapped, esi; jne
// to test esi, esi; je ret). So one call moves the deepest unit to the end; it is not a full sort.
TEST_CASE("d2common: SortUnitListByTargetY makes one bubble pass by ascending screen Y") {
    TestRoom * r = NewRoom(16);
    D2cTestUnit * a = NewStatic(1, 1, 30);
    D2cTestUnit * b = NewStatic(2, 2, 10);
    D2cTestUnit * c = NewStatic(3, 3, 20);
    D2cTestUnit * d = NewStatic(4, 4, 5);
    // a, b, c, d linked by hand: 30, 10, 20, 5.
    r->room.pUnitList = &a->u;
    a->u.ptRoomNext = &b->u;
    b->u.ptRoomNext = &c->u;
    c->u.ptRoomNext = &d->u;
    // a (30) bubbles past everything: 10, 20, 5, 30.
    URoom::SortUnitListByTargetY(&r->room);
    CHECK(r->room.pUnitList == &b->u);
    CHECK(b->u.ptRoomNext == &c->u);
    CHECK(c->u.ptRoomNext == &d->u);
    CHECK(d->u.ptRoomNext == &a->u);
    CHECK(a->u.ptRoomNext == nullptr);
    // The second pass swaps c (20) and d (5) only: 10, 5, 20, 30.
    URoom::SortUnitListByTargetY(&r->room);
    CHECK(r->room.pUnitList == &b->u);
    CHECK(b->u.ptRoomNext == &d->u);
    CHECK(d->u.ptRoomNext == &c->u);
    CHECK(c->u.ptRoomNext == &a->u);
    // The third puts 5 first; a fourth changes nothing.
    URoom::SortUnitListByTargetY(&r->room);
    CHECK(r->room.pUnitList == &d->u);
    CHECK(d->u.ptRoomNext == &b->u);
    URoom::SortUnitListByTargetY(&r->room);
    CHECK(r->room.pUnitList == &d->u);
    CHECK(d->u.ptRoomNext == &b->u);
    CHECK(b->u.ptRoomNext == &c->u);
    CHECK(c->u.ptRoomNext == &a->u);
    CHECK(ListLength(&r->room) == 4);
    free(a);
    free(b);
    free(c);
    free(d);
    free(r);
}

TEST_CASE("d2common: SortUnitListByTargetY keeps equal screen Y in order and reads dynamic paths") {
    TestRoom * r = NewRoom(16);
    D2cTestUnit * a = NewStatic(1, 1, 7);
    D2cTestUnit * b = NewStatic(2, 2, 7);
    // A monster's screen Y comes from its dynamic path.
    D2cTestUnit * m = D2cMakeUnit(UNIT_MONSTER);
    m->dyn.ScreenPos.y = 3;
    r->room.pUnitList = &a->u;
    a->u.ptRoomNext = &b->u;
    b->u.ptRoomNext = &m->u;
    // Only a strictly greater Y swaps (jle at 0064c102): a stays before b, then b and m swap.
    URoom::SortUnitListByTargetY(&r->room);
    CHECK(r->room.pUnitList == &a->u);
    CHECK(a->u.ptRoomNext == &m->u);
    CHECK(m->u.ptRoomNext == &b->u);
    CHECK(b->u.ptRoomNext == nullptr);
    URoom::SortUnitListByTargetY(&r->room);
    CHECK(r->room.pUnitList == &m->u);
    CHECK(m->u.ptRoomNext == &a->u);
    CHECK(a->u.ptRoomNext == &b->u);
    free(a);
    free(b);
    free(m);
    free(r);
}

TEST_CASE("d2common: SortUnitListByTargetY leaves an empty room and a single unit alone") {
    TestRoom * r = NewRoom(16);
    URoom::SortUnitListByTargetY(&r->room);
    CHECK(r->room.pUnitList == nullptr);
    D2cTestUnit * a = NewStatic(1, 1, 99);
    r->room.pUnitList = &a->u;
    URoom::SortUnitListByTargetY(&r->room);
    CHECK(r->room.pUnitList == &a->u);
    CHECK(a->u.ptRoomNext == nullptr);
    free(a);
    free(r);
}

TEST_CASE("d2common: DrlgRoomIsUnitInRoom finds a unit anywhere in the room's list") {
    TestRoom * r = NewRoom(16);
    D2cTestUnit * a = NewStatic(1, 1, 0);
    D2cTestUnit * b = NewStatic(2, 2, 0);
    D2cTestUnit * outside = NewStatic(3, 3, 0);
    // No room: not in it.
    CHECK(URoom::DrlgRoomIsUnitInRoom(nullptr, &a->u) == 0);
    r->room.pUnitList = &a->u;
    a->u.ptRoomNext = &b->u;
    CHECK(URoom::DrlgRoomIsUnitInRoom(&r->room, &a->u) == 1);
    CHECK(URoom::DrlgRoomIsUnitInRoom(&r->room, &b->u) == 1);
    CHECK(URoom::DrlgRoomIsUnitInRoom(&r->room, &outside->u) == 0);
    free(a);
    free(b);
    free(outside);
    free(r);
}

TEST_CASE("d2common: adding units to a room prepends them, links the update list and counts players") {
    TestRoom * r = NewRoom(16);
    D2cTestUnit * item = NewStatic(5, 6, 0);
    D2cTestUnit * player = D2cMakeUnitAt(UNIT_PLAYER, 7, 8);
    item->stat.pRoom = &r->room;
    player->dyn.pRoom = &r->room;
    URoom::DrlgRoomAddUnitToRoom(&item->u, &r->room);
    URoom::DrlgRoomAddUnitToRoom(&player->u, &r->room);
    CHECK(r->room.pUnitList == &player->u);
    CHECK(player->u.ptRoomNext == &item->u);
    // Only players (and allied monsters) count as allies.
    CHECK(r->room.nPlayerUnits == 1);
    // Both went on the update list, newest first, flagged.
    CHECK(r->room.pUnitUpdate == &player->u);
    CHECK(player->u.pChangeNextUnit == &item->u);
    CHECK((item->u.eUnitFlags & UNITFLAG_ISLINKREFRESHMSG) != 0);
    // Linking again does nothing: the flag says it is already there.
    URoom::RoomLinkUnitToUpdateList(&item->u);
    CHECK(r->room.pUnitUpdate == &player->u);
    CHECK(item->u.pChangeNextUnit == nullptr);

    // Removing the player unlinks it from both lists, drops the count and its room.
    URoom::RemoveUnitFromRoom(&player->u);
    CHECK(r->room.pUnitList == &item->u);
    CHECK(r->room.nPlayerUnits == 0);
    CHECK(r->room.pUnitUpdate == &item->u);
    CHECK(player->dyn.pRoom == nullptr);
    CHECK((player->u.eUnitFlags & UNITFLAG_ISLINKREFRESHMSG) == 0);

    // Clearing the update list unflags what is left.
    URoom::RoomClearUnitUpdateList(&r->room);
    CHECK(r->room.pUnitUpdate == nullptr);
    CHECK((item->u.eUnitFlags & UNITFLAG_ISLINKREFRESHMSG) == 0);
    free(item);
    free(player);
    free(r);
}

TEST_CASE("d2common: RoomLinkUnitToUpdateList skips a room whose updates are locked") {
    TestRoom * r = NewRoom(16);
    D2cTestUnit * item = NewStatic(1, 1, 0);
    item->stat.pRoom = &r->room;
    r->room.eFlags = 4;  // bit 2: update locked (DrlgRoomIsUpdateLocked)
    URoom::RoomLinkUnitToUpdateList(&item->u);
    CHECK(r->room.pUnitUpdate == nullptr);
    CHECK((item->u.eUnitFlags & UNITFLAG_ISLINKREFRESHMSG) == 0);
    // A unit with no room is ignored too.
    D2cTestUnit * loose = NewStatic(1, 1, 0);
    URoom::RoomLinkUnitToUpdateList(&loose->u);
    CHECK((loose->u.eUnitFlags & UNITFLAG_ISLINKREFRESHMSG) == 0);
    free(item);
    free(loose);
    free(r);
}

TEST_CASE("d2common: DrlgRoomRemoveUnitFromUpdateList unlinks the head, a middle unit and ignores strangers") {
    TestRoom * r = NewRoom(16);
    D2cTestUnit * a = NewStatic(1, 1, 0);
    D2cTestUnit * b = NewStatic(2, 2, 0);
    D2cTestUnit * c = NewStatic(3, 3, 0);
    D2cTestUnit * stranger = NewStatic(4, 4, 0);
    a->stat.pRoom = &r->room;
    b->stat.pRoom = &r->room;
    c->stat.pRoom = &r->room;
    stranger->stat.pRoom = &r->room;
    URoom::RoomLinkUnitToUpdateList(&a->u);
    URoom::RoomLinkUnitToUpdateList(&b->u);
    URoom::RoomLinkUnitToUpdateList(&c->u);
    // c -> b -> a.
    URoom::DrlgRoomRemoveUnitFromUpdateList(&stranger->u);
    CHECK(r->room.pUnitUpdate == &c->u);
    URoom::DrlgRoomRemoveUnitFromUpdateList(&b->u);
    CHECK(c->u.pChangeNextUnit == &a->u);
    CHECK(b->u.pChangeNextUnit == nullptr);
    URoom::DrlgRoomRemoveUnitFromUpdateList(&c->u);
    CHECK(r->room.pUnitUpdate == &a->u);
    CHECK(c->u.pChangeNextUnit == nullptr);
    // A unit with no room and no link: nothing to do.
    D2cTestUnit * loose = NewStatic(1, 1, 0);
    URoom::DrlgRoomRemoveUnitFromUpdateList(&loose->u);
    CHECK(r->room.pUnitUpdate == &a->u);
    free(a);
    free(b);
    free(c);
    free(stranger);
    free(loose);
    free(r);
}

TEST_CASE("d2common: DrlgRoomClearUnitRoomLink takes a static unit out of its room") {
    TestRoom * r = NewRoom(16);
    D2cTestUnit * a = NewStatic(1, 1, 0);
    D2cTestUnit * b = NewStatic(2, 2, 0);
    a->stat.pRoom = &r->room;
    b->stat.pRoom = &r->room;
    URoom::DrlgRoomAddUnitToRoom(&a->u, &r->room);
    URoom::DrlgRoomAddUnitToRoom(&b->u, &r->room);
    URoom::DrlgRoomClearUnitRoomLink(&a->u);
    CHECK(a->stat.pRoom == nullptr);
    CHECK(r->room.pUnitList == &b->u);
    CHECK(b->u.ptRoomNext == nullptr);
    CHECK(URoom::DrlgRoomIsUnitInRoom(&r->room, &b->u) == 1);
    // Again, with no room: stays roomless.
    URoom::DrlgRoomClearUnitRoomLink(&a->u);
    CHECK(a->stat.pRoom == nullptr);
    URoom::DrlgRoomClearUnitRoomLink(&b->u);
    CHECK(r->room.pUnitList == nullptr);
    free(a);
    free(b);
    free(r);
}

TEST_CASE("d2common: DrlgRoomClearUnitRoomLink clears a dynamic unit's position and room") {
    TestRoom * r = NewRoom(16);
    D2cTestUnit * p = D2cMakeUnitAt(UNIT_PLAYER, 9, 10);
    p->dyn.ScreenPos.x = 123;
    p->dyn.ScreenPos.y = 456;
    p->dyn.dwPathPoints = 3;
    p->dyn.pRoom = &r->room;
    URoom::DrlgRoomAddUnitToRoom(&p->u, &r->room);
    REQUIRE(r->room.nPlayerUnits == 1);
    URoom::DrlgRoomClearUnitRoomLink(&p->u);
    // DrlgPathClearPathPosition: coordinates zeroed, the old room kept as the next one, flag 2.
    const uint32_t nFixedX = p->dyn.Coords.tFixed.x;
    const int32_t nScreenY = p->dyn.ScreenPos.y;
    const int32_t nPoints = p->dyn.dwPathPoints;
    CHECK(nFixedX == 0);
    CHECK(nScreenY == 0);
    CHECK(nPoints == 0);
    CHECK(p->dyn.pRoomNext == &r->room);
    CHECK((p->dyn.nFlags & 2) != 0);
    CHECK(p->dyn.pRoom == nullptr);
    CHECK(r->room.pUnitList == nullptr);
    CHECK(r->room.nPlayerUnits == 0);
    free(p);
    free(r);
}
