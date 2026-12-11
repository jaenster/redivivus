// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's unit helpers (cases of redivivus_engine_test): the getters and setters of
// Units/Units.cpp on units built here (players and monsters on a dynamic path, objects, items
// and warps on a static one), the room searches of Units/UnitFinds.cpp, and the unit distances
// of Collision.cpp. Units that need a table row (monster sizes, object lines) are not used
// except where the case says so.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/Unit.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Common/Units/UnitFinds.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace Units = D2Common::Units;
namespace Finds = D2Common::Units::UnitFinds;
namespace Col = D2Common::Collision;
namespace DynPath = D2Common::PATH::DynamicPath;

namespace {

// A unit of any type, its path (dynamic for players, monsters and missiles, static otherwise)
// and, for objects, an objects.txt line of its own. Everything is zeroed.
struct TestUnit {
    D2UnitStrc u;
    D2DynamicPathStrc dyn;
    D2StaticPathStrc stat;
    D2UnitDataObjectStrc obj;
    D2ObjectsTxt objTxt;
};

TestUnit * MakeUnit(eD2UnitType eType, int32_t nX, int32_t nY) {
    TestUnit * t = (TestUnit *)calloc(1, sizeof(TestUnit));
    t->u.eUnitType = eType;
    if (eType == UNIT_PLAYER || eType == UNIT_MONSTER || eType == UNIT_MISSILE) {
        t->u.pPath.pDynamicPath = &t->dyn;
        t->dyn.pOwner = &t->u;
        t->dyn.Coords.tFixed.x = (nX << 16) | 0x8000;
        t->dyn.Coords.tFixed.y = (nY << 16) | 0x8000;
    } else {
        t->u.pPath.pStaticPath = &t->stat;
        t->stat.nPosX = nX;
        t->stat.nPosY = nY;
        if (eType == UNIT_OBJECT) {
            t->u.pUnitData.pUnitDataObject = &t->obj;
            t->obj.pTxtObjectsLine = &t->objTxt;
        }
    }
    return t;
}

// Two 20x20 rooms side by side (A: x 100..119, B: x 120..139, y 200..219), each listing both,
// and a third room C (x 300..319) that lists only itself.
struct Rooms {
    D2RoomStrc a;
    D2RoomStrc b;
    D2RoomStrc c;
    D2DrlgRoomTilesStrc tiles;
    D2RoomStrc * listAB[2];
    D2RoomStrc * listC[1];

    Rooms() {
        memset(&a, 0, sizeof(a));
        memset(&b, 0, sizeof(b));
        memset(&c, 0, sizeof(c));
        memset(&tiles, 0, sizeof(tiles));
        Setup(&a, 100);
        Setup(&b, 120);
        Setup(&c, 300);
        listAB[0] = &a;
        listAB[1] = &b;
        listC[0] = &c;
        a.ppRoomList = listAB;
        a.nRoomListCount = 2;
        b.ppRoomList = listAB;
        b.nRoomListCount = 2;
        c.ppRoomList = listC;
        c.nRoomListCount = 1;
        Col::AllocRoomCollisionGrid(nullptr, &a);
        Col::AllocRoomCollisionGrid(nullptr, &b);
    }
    ~Rooms() {
        Col::FreeRoomCollisionGrid(nullptr, &a);
        Col::FreeRoomCollisionGrid(nullptr, &b);
    }
    void Setup(D2RoomStrc * p, int nX) {
        p->sCoords.dwXStart = nX;
        p->sCoords.dwYStart = 200;
        p->sCoords.dwXSize = 20;
        p->sCoords.dwYSize = 20;
        p->pRoomTiles = &tiles;
    }
    uint16_t Cell(D2RoomStrc * p, int nX, int nY) {
        return p->pCollisionGrid->pMapStart[(nY - 200) * 20 + (nX - p->sCoords.dwXStart)];
    }
};

// Puts a unit at the head of a room's unit list and in that room.
void Link(D2RoomStrc * pRoom, TestUnit * t) {
    t->u.pRoomNext = pRoom->pUnitList;
    pRoom->pUnitList = &t->u;
    if (t->u.pPath.pDynamicPath == &t->dyn) {
        t->dyn.pRoom = pRoom;
    } else {
        t->stat.pRoom = pRoom;
    }
}

int __fastcall AcceptAll(D2UnitStrc *, D2UnitFindArgStrc *) {
    return 1;
}

int __fastcall AcceptMonsters(D2UnitStrc * pUnit, D2UnitFindArgStrc *) {
    return pUnit->eUnitType == UNIT_MONSTER;
}

int __fastcall AcceptOtherMonsters(D2UnitStrc * pUnit, D2UnitStrc * pSelf) {
    return pUnit != pSelf && pUnit->eUnitType == UNIT_MONSTER;
}

int __fastcall RejectOdd(D2UnitStrc * pUnit, D2UnitFindArgStrc *) {
    return !(pUnit->nUnitGUID & 1);
}

int __fastcall AcceptGuid7(D2UnitStrc * pUnit, void * pContext) {
    *(int *)pContext += 1;
    return pUnit->nUnitGUID == 7;
}

int __fastcall AcceptAny(D2UnitStrc *, void * pContext) {
    *(int *)pContext += 1;
    return 1;
}

}  // namespace

TEST_CASE("d2common: unit coordinates come from the dynamic or the static path") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 1000, 2000);
    TestUnit * it = MakeUnit(UNIT_ITEM, 1003, 1996);
    TestUnit * ob = MakeUnit(UNIT_OBJECT, 7, 8);

    POINT t;
    Units::GetCoords(&pl->u, &t);
    CHECK(t.x == 1000);
    CHECK(t.y == 2000);
    Units::GetCoords(&it->u, &t);
    CHECK(t.x == 1003);
    CHECK(t.y == 1996);
    CHECK(Units::GetPrecisionX(&pl->u) == ((1000 << 16) | 0x8000));
    CHECK(Units::GetPrecisionY(&pl->u) == ((2000 << 16) | 0x8000));
    CHECK(Units::GetPrecisionX(&it->u) == (1003 << 16));
    CHECK(Units::GetPrecisionY(&ob->u) == (8 << 16));
    CHECK(Units::GetAbsoluteXDistance(&pl->u, &it->u) == 3);
    CHECK(Units::GetAbsoluteYDistance(&pl->u, &it->u) == 4);
    CHECK(Units::GetAbsoluteXDistance(&it->u, &pl->u) == 3);
    CHECK(Units::GetAbsoluteYDistance(&ob->u, &it->u) == 1988);

    Units::SetXForStaticUnit(&it->u, 50);
    Units::SetYForStaticUnit(&it->u, 60);
    Units::GetCoords(&it->u, &t);
    CHECK(t.x == 50);
    CHECK(t.y == 60);

    // A mover without a path stands at (0,0).
    TestUnit * lost = MakeUnit(UNIT_MONSTER, 5, 5);
    lost->u.pPath.pDynamicPath = nullptr;
    Units::GetCoords(&lost->u, &t);
    CHECK(t.x == 0);
    CHECK(t.y == 0);
    CHECK(Units::GetAbsoluteXDistance(&lost->u, &it->u) == 50);
    CHECK(Units::GetAbsoluteYDistance(&it->u, &lost->u) == 60);
    CHECK(Units::UnitGetRoom(&lost->u) == nullptr);

    // Screen coordinates.
    Units::SetScreenX(&pl->u, 321);
    Units::SetScreenY(&pl->u, -654);
    CHECK(Units::GetScreenX(&pl->u) == 321);
    CHECK(Units::GetScreenY(&pl->u) == -654);
    Units::GetScreenCoords(&pl->u, &t);
    CHECK(t.x == 321);
    CHECK(t.y == -654);
    it->stat.nScreenX = 11;
    it->stat.nScreenY = 12;
    CHECK(Units::GetScreenX(&it->u) == 11);
    CHECK(Units::GetScreenY(&it->u) == 12);
    Units::GetScreenCoords(&it->u, &t);
    CHECK(t.x == 11);
    CHECK(t.y == 12);

    free(pl);
    free(it);
    free(ob);
    free(lost);
}

TEST_CASE("d2common: a static path starts at its tile with isometric screen coordinates") {
    TestUnit * ob = MakeUnit(UNIT_OBJECT, 0, 0);
    D2RoomStrc room;
    memset(&room, 0, sizeof(room));
    ob->stat.nDirection = 9;
    Units::InitStaticPath(&ob->u, &room, 30, 10);
    CHECK(ob->stat.nPosX == 30);
    CHECK(ob->stat.nPosY == 10);
    CHECK(ob->stat.nDirection == 0);
    // CoordsMapToScreen: ((x - y) * 16, (x + y) * 8).
    CHECK(ob->stat.nScreenX == 320);
    CHECK(ob->stat.nScreenY == 320);
    CHECK(Units::UnitGetRoom(&ob->u) == &room);
    Units::ResetRoom(&ob->u);
    CHECK(Units::UnitGetRoom(&ob->u) == nullptr);

    TestUnit * pl = MakeUnit(UNIT_PLAYER, 1, 1);
    pl->dyn.pRoom = &room;
    CHECK(Units::UnitGetRoom(&pl->u) == &room);
    Units::ResetRoom(&pl->u);
    CHECK(Units::UnitGetRoom(&pl->u) == nullptr);
    free(ob);
    free(pl);
}

TEST_CASE("d2common: warps keep their position and target on the static path") {
    TestUnit * w = MakeUnit(UNIT_WARP, 0, 0);
    Units::SetWarpStaticPathCoords(&w->u, 5, 6, 7, 8);
    CHECK(w->stat.nPosX == 5);
    CHECK(w->stat.nPosY == 6);
    CHECK(w->stat.nUnkX == 7);
    CHECK(w->stat.nUnkY == 8);
    Units::SetTargetXYForWarp(&w->u, 900, 901);
    CHECK(w->stat.nScreenX == 900);
    CHECK(w->stat.nScreenY == 901);
    CHECK(Units::GetUnitSizeX(&w->u) == 0);
    CHECK(Units::GetUnitSizeY(&w->u) == 0);
    CHECK(Units::GetCollisionType(&w->u) == 1);
    free(w);
}

TEST_CASE("d2common: unit sizes and collision types by unit type") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 0, 0);
    TestUnit * it = MakeUnit(UNIT_ITEM, 0, 0);
    TestUnit * ob = MakeUnit(UNIT_OBJECT, 0, 0);
    CHECK(Units::GetUnitSizeX(&pl->u) == 2);
    CHECK(Units::GetUnitSizeY(&pl->u) == 2);
    CHECK(Units::GetUnitSizeX(&it->u) == 1);
    CHECK(Units::GetUnitSizeY(&it->u) == 1);
    CHECK(Units::GetUnitSizeX(nullptr) == 0);
    ob->objTxt.SizeX = 3;
    ob->objTxt.SizeY = 4;
    CHECK(Units::GetUnitSizeX(&ob->u) == 3);
    CHECK(Units::GetUnitSizeY(&ob->u) == 4);

    CHECK(Units::GetCollisionType(&it->u) == 0x200);
    pl->dyn.nCollisionFlag = 0x80;
    CHECK(Units::GetCollisionType(&pl->u) == 0x80);

    // Objects (GetCollisionType, 1.14d mac 0018f03b): doors 0x806 / 0x804 / 0x400, subclass 4
    // 0x8000, missile-blockers 0x404, the rest 0x400.
    ob->objTxt.IsDoor = true;
    ob->objTxt.BlocksVis = true;
    CHECK(Units::GetCollisionType(&ob->u) == 0x806);
    ob->objTxt.BlocksVis = false;
    ob->objTxt.BlockMissile = 1;
    CHECK(Units::GetCollisionType(&ob->u) == 0x804);
    ob->objTxt.BlockMissile = 0;
    CHECK(Units::GetCollisionType(&ob->u) == 0x400);
    ob->objTxt.IsDoor = false;
    ob->objTxt.SubClass = 4;
    CHECK(Units::GetCollisionType(&ob->u) == 0x8000);
    ob->objTxt.SubClass = 0;
    ob->objTxt.BlockMissile = 1;
    CHECK(Units::GetCollisionType(&ob->u) == 0x404);
    ob->objTxt.BlockMissile = 0;
    CHECK(Units::GetCollisionType(&ob->u) == 0x400);
    free(pl);
    free(it);
    free(ob);
}

TEST_CASE("d2common: object lines answer door, shrine, orientation and portal questions") {
    TestUnit * ob = MakeUnit(UNIT_OBJECT, 0, 0);
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 0, 0);
    CHECK(Units::IsDoor(&ob->u) == 0);
    ob->objTxt.IsDoor = true;
    CHECK(Units::IsDoor(&ob->u) == 1);
    CHECK(Units::IsDoor(&pl->u) == 0);

    CHECK(Units::IsShrine(&ob->u) == 0);
    ob->objTxt.SubClass = 1;
    CHECK(Units::IsShrine(&ob->u) == 1);
    CHECK(Units::IsShrine(&pl->u) == 0);

    CHECK(Units::CheckIfObjectOrientationIs1(&ob->u) == 0);
    ob->objTxt.Orientation = 1;
    CHECK(Units::CheckIfObjectOrientationIs1(&ob->u) == 1);

    ob->objTxt.NameOffset = -42;
    CHECK(Units::GetNameOffsetFromObject(&ob->u) == -42);
    CHECK(Units::GetNameOffsetFromObject(&pl->u) == 0);

    CHECK(Units::GetObjectTxtRecordFromObject(&ob->u) == &ob->objTxt);
    D2ShrinesTxt * pShrine = (D2ShrinesTxt *)&ob->stat;
    Units::SetShrineTxtRecordInObjectData(&ob->u, pShrine);
    CHECK(Units::GetShrineTxtRecordFromObject(&ob->u) == pShrine);

    Units::SetObjectPortalFlags(&ob->u, 0x5);
    CHECK(Units::GetObjectPortalFlags(&ob->u) == 0x5);
    CHECK(Units::CheckObjectPortalFlag(&ob->u, 0x4) == 1);
    CHECK(Units::CheckObjectPortalFlag(&ob->u, 0x2) == 0);

    // HasCollision: per animation mode for objects, always for anything else.
    ob->objTxt.HasCollision[0] = true;
    ob->objTxt.HasCollision[1] = false;
    ob->u.eAnimMode.field_1c = 0;
    CHECK(Units::HasCollision(&ob->u) == 1);
    ob->u.eAnimMode.field_1c = 1;
    CHECK(Units::HasCollision(&ob->u) == 0);
    CHECK(Units::HasCollision(&pl->u) == 1);
    free(ob);
    free(pl);
}

TEST_CASE("d2common: a unit's direction and the direction to a point") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 100, 100);
    TestUnit * it = MakeUnit(UNIT_ITEM, 100, 100);
    DynPath::SetDirectionAndNewDirection(&pl->dyn, 24);
    CHECK(Units::GetDirection(&pl->u) == 24);
    it->stat.nDirection = 3;
    CHECK(Units::GetDirection(&it->u) == 3);

    // DrlgPathGetDirectionFromCoords: (+1,+1) is 0, +Y is 7 (worked out in d2common_path_test.cpp).
    CHECK(Units::GetDirectionToCoords(&pl->u, 101, 101) == 0);
    CHECK(Units::GetDirectionToCoords(&pl->u, 100, 105) == 7);
    CHECK(Units::GetDirectionToCoords(&it->u, 99, 99) == 32);

    // PathGetCurrentDirection: towards SP1, or the new direction when standing on it.
    DynPath::SetSP1(&pl->dyn, 100, 100);
    CHECK(Units::PathGetCurrentDirection(&pl->u) == 24);
    DynPath::SetSP1(&pl->dyn, 101, 101);
    CHECK(Units::PathGetCurrentDirection(&pl->u) == 0);
    DynPath::SetSP1(&pl->dyn, 100, 95);
    CHECK(Units::PathGetCurrentDirection(&pl->u) == 40);
    free(pl);
    free(it);
}

TEST_CASE("d2common: room-update flags live on the static path or the dynamic path's flag 2") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 0, 0);
    TestUnit * it = MakeUnit(UNIT_ITEM, 0, 0);
    CHECK(Units::NeedsRoomUpdate(&pl->u) == 0);
    Units::SetCurrentRoomInvalid(&pl->u, TRUE);
    CHECK(Units::NeedsRoomUpdate(&pl->u) == 2);
    Units::SetCurrentRoomInvalid(&pl->u, FALSE);
    CHECK(Units::NeedsRoomUpdate(&pl->u) == 0);
    Units::SetCurrentRoomInvalid(&it->u, 7);
    CHECK(Units::NeedsRoomUpdate(&it->u) == 1);
    Units::SetCurrentRoomInvalid(&it->u, FALSE);
    CHECK(Units::NeedsRoomUpdate(&it->u) == 0);

    pl->u.eUnitFlagsEx = (eD2UnitFlagsEx)(UNITFLAGEX_HASINV | UNITFLAGEX_UPDATEINV);
    Units::RefreshInventory(&pl->u, FALSE);
    CHECK((pl->u.eUnitFlagsEx & UNITFLAGEX_HASINV) == 0);
    CHECK((pl->u.eUnitFlagsEx & UNITFLAGEX_UPDATEINV) == UNITFLAGEX_UPDATEINV);
    free(pl);
    free(it);
}

// The inventory.txt rows (1.13c/1.14d): 0 Amazon, 1 Sorceress, 2 Necromancer, 3 Paladin,
// 4 Barbarian, 5 Monster, 6/7 Trade Page 1/2, 8 Bank Page 1, 9 Transmogrify Page 1, 10 Guild
// Vault, 11 Trophy Case, 12 Big Bank Page 1, 13 Hireling, 14 Druid, 15 Assassin.
TEST_CASE("d2common: GetInventoryRecordId maps classes and pages to inventory.txt rows") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 0, 0);
    for (int nClass = 0; nClass <= 4; ++nClass) {
        pl->u.nClassId = nClass;
        CHECK(Units::GetInventoryRecordId(&pl->u, 0, TRUE) == nClass);
    }
    pl->u.nClassId = 5;   // druid
    CHECK(Units::GetInventoryRecordId(&pl->u, 0, TRUE) == 14);
    pl->u.nClassId = 6;   // assassin
    CHECK(Units::GetInventoryRecordId(&pl->u, 0, TRUE) == 15);
    pl->u.nClassId = 7;
    CHECK(Units::GetInventoryRecordId(&pl->u, 0, TRUE) == -1);
    CHECK(Units::GetInventoryRecordId(&pl->u, 1, TRUE) == 6);
    CHECK(Units::GetInventoryRecordId(&pl->u, 2, TRUE) == 7);
    CHECK(Units::GetInventoryRecordId(&pl->u, 3, TRUE) == 9);
    CHECK(Units::GetInventoryRecordId(&pl->u, 4, TRUE) == 12);   // the expansion's big stash
    CHECK(Units::GetInventoryRecordId(&pl->u, 4, FALSE) == 8);   // the classic stash

    TestUnit * mo = MakeUnit(UNIT_MONSTER, 0, 0);
    CHECK(Units::GetInventoryRecordId(&mo->u, 0, TRUE) == 5);
    TestUnit * ob = MakeUnit(UNIT_OBJECT, 0, 0);
    ob->u.nClassId = 0x152;
    CHECK(Units::GetInventoryRecordId(&ob->u, 0, TRUE) == 10);
    ob->u.nClassId = 0x153;
    CHECK(Units::GetInventoryRecordId(&ob->u, 0, TRUE) == 11);
    ob->u.nClassId = 1;
    CHECK(Units::GetInventoryRecordId(&ob->u, 0, TRUE) == -1);
    TestUnit * it = MakeUnit(UNIT_ITEM, 0, 0);
    CHECK(Units::GetInventoryRecordId(&it->u, 0, TRUE) == -1);
    free(pl);
    free(mo);
    free(ob);
    free(it);
}

TEST_CASE("d2common: moving modes are walk, run and town walk for players, walk and run for monsters") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 0, 0);
    // PlrMode.txt: 0 DT, 1 NU, 2 WL, 3 RN, 4 GH, 5 TN, 6 TW, 7 A1 ...
    for (int nMode = 0; nMode < 20; ++nMode) {
        pl->u.eAnimMode.field_1c = nMode;
        CAPTURE(nMode);
        CHECK(Units::IsInMovingMode(&pl->u) == (nMode == 2 || nMode == 3 || nMode == 6));
        CHECK(Units::IsInMovingModeEx(&pl->u) == (nMode == 2 || nMode == 3 || nMode == 6));
    }
    TestUnit * mo = MakeUnit(UNIT_MONSTER, 0, 0);
    // MonMode.txt: 2 WL, 15 RN.
    const int aStill[] = { 0, 1, 3, 4, 7, 10, 11, 12, 13, 14 };
    for (size_t i = 0; i < sizeof(aStill) / sizeof(aStill[0]); ++i) {
        mo->u.eAnimMode.field_1c = aStill[i];
        CHECK(Units::IsInMovingMode(&mo->u) == 0);
    }
    mo->u.eAnimMode.field_1c = 2;
    CHECK(Units::IsInMovingMode(&mo->u) == 1);
    mo->u.eAnimMode.field_1c = 15;
    CHECK(Units::IsInMovingMode(&mo->u) == 1);
    TestUnit * ob = MakeUnit(UNIT_OBJECT, 0, 0);
    CHECK(Units::IsInMovingMode(&ob->u) == 0);
    CHECK(Units::IsInMovingMode(nullptr) == 0);

    // Without an animation sequence the mode is the unit's own.
    Units::SetAnimOrSeqMode(&pl->u, 3);
    CHECK(Units::GetAnimOrSeqMode(&pl->u) == 3);
    CHECK(pl->u.eAnimMode.field_1c == 3);
    CHECK(Units::GetAnimOrSeqMode(nullptr) == 0);
    free(pl);
    free(mo);
    free(ob);
}

TEST_CASE("d2common: owner and last attacker are stored with their flags") {
    TestUnit * mi = MakeUnit(UNIT_MISSILE, 0, 0);
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 0, 0);
    pl->u.nUnitGUID = 77;
    Units::StoreOwner(&mi->u, &pl->u);
    CHECK(mi->u.eOwnerType == UNIT_PLAYER);
    CHECK(mi->u.nOwnerGUID == 77);
    CHECK((mi->u.eUnitFlagsEx & UNITFLAGEX_STOREOWNERINFO) == UNITFLAGEX_STOREOWNERINFO);
    Units::StoreOwnerInfo(&mi->u, UNIT_MONSTER, 99);
    CHECK(mi->u.eOwnerType == UNIT_MONSTER);
    CHECK(mi->u.nOwnerGUID == 99);
    Units::StoreOwner(&mi->u, nullptr);
    CHECK(mi->u.eOwnerType == UNIT_PLAYER);
    CHECK(mi->u.nOwnerGUID == 0);
    CHECK((mi->u.eUnitFlagsEx & UNITFLAGEX_STOREOWNERINFO) == 0);
    Units::StoreOwner(nullptr, nullptr);
    Units::StoreOwnerInfo(nullptr, UNIT_MONSTER, 1);

    TestUnit * mo = MakeUnit(UNIT_MONSTER, 0, 0);
    mo->u.nUnitGUID = 5;
    Units::StoreLastAttacker(&pl->u, &mo->u);
    CHECK(pl->u.eKillerType == UNIT_MONSTER);
    CHECK(pl->u.nKillerGUID == 5);
    CHECK((pl->u.eUnitFlagsEx & UNITFLAGEX_STORELASTATTACKER) == UNITFLAGEX_STORELASTATTACKER);
    Units::StoreLastAttacker(&pl->u, nullptr);
    CHECK(pl->u.eKillerType == UNIT_PLAYER);
    CHECK(pl->u.nKillerGUID == 0);
    CHECK((pl->u.eUnitFlagsEx & UNITFLAGEX_STORELASTATTACKER) == 0);
    free(mi);
    free(pl);
    free(mo);
}

TEST_CASE("d2common: dynamic units keep their path target") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 0, 0);
    TestUnit * mo = MakeUnit(UNIT_MONSTER, 0, 0);
    mo->u.nUnitGUID = 0x55;
    Units::SetTargetUnitForDynamicUnit(&pl->u, &mo->u);
    CHECK(DynPath::GetTargetUnit(&pl->dyn) == &mo->u);
    CHECK(Units::GetTargetTypeFromDynamicUnit(&pl->u) == UNIT_MONSTER);
    CHECK(Units::GetTargetGUIDFromDynamicUnit(&pl->u) == 0x55);
    Units::SetTargetUnitForPlayerOrMonster(&mo->u, &pl->u);
    CHECK(Units::GetTargetTypeFromDynamicUnit(&mo->u) == UNIT_PLAYER);
    free(pl);
    free(mo);
}

TEST_CASE("d2common: dual wielding is for barbarians and assassins; the stash holds 2.5 million") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 0, 0);
    // PlayerClass.txt order: ama, sor, nec, pal, bar, dru, ass.
    const BOOL aExpected[7] = { 0, 0, 0, 0, 1, 0, 1 };
    for (int nClass = 0; nClass < 7; ++nClass) {
        pl->u.nClassId = nClass;
        CAPTURE(nClass);
        CHECK(Units::CanDualWield(&pl->u) == aExpected[nClass]);
    }
    CHECK(Units::CanDualWield(nullptr) == 0);
    TestUnit * it = MakeUnit(UNIT_ITEM, 0, 0);
    CHECK(Units::CanDualWield(&it->u) == 0);
    // The 1.13c/1.14d stash gold cap, whatever the unit.
    CHECK(Units::GetStashGoldLimit(&pl->u) == 2500000);
    CHECK(Units::GetStashGoldLimit(nullptr) == 2500000);
    free(pl);
    free(it);
}

TEST_CASE("d2common: small unit getters and setters") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 0, 0);
    D2TimerArgStrc * pArg = (D2TimerArgStrc *)&pl->stat;
    Units::SetTimerArg(&pl->u, pArg);
    CHECK(Units::GetTimerArg(&pl->u) == pArg);
    D2LightMapStrc * pLight = (D2LightMapStrc *)&pl->obj;
    pl->u.uSideData.pClientSide.pLight = pLight;
    CHECK(Units::GetLightMap(&pl->u) == pLight);
    CHECK(Units::GetLightMap(&pl->u) == nullptr);   // handed over once
    Units::Unknown1(&pl->u, 0);

    TestUnit * it = MakeUnit(UNIT_ITEM, 0, 0);
    it->u.pPath.pStaticPath = nullptr;
    Units::AllocStaticPath(&it->u);
    REQUIRE(it->u.pPath.pStaticPath != nullptr);
    CHECK(it->u.pPath.pStaticPath->nPosX == 0);
    D2StaticPathStrc * pKeep = it->u.pPath.pStaticPath;
    Units::AllocStaticPath(&it->u);   // already there: kept
    CHECK(it->u.pPath.pStaticPath == pKeep);
    Units::FreeStaticPath(&it->u);
    free(pl);
    free(it);

    // AllocUnit zeroes the unit and gives monsters their monster data.
    D2UnitStrc * pMonster = Units::AllocUnit(nullptr, UNIT_MONSTER);
    REQUIRE(pMonster != nullptr);
    CHECK(pMonster->eUnitType == UNIT_MONSTER);
    CHECK(pMonster->pUnitData.pUnitDataMonster != nullptr);
    CHECK(pMonster->pPath.pDynamicPath == nullptr);
    Units::Free(pMonster);
    D2UnitStrc * pItem = Units::AllocUnit(nullptr, UNIT_ITEM);
    REQUIRE(pItem != nullptr);
    CHECK(pItem->pUnitData.pUnitDataItem == nullptr);
    Units::Free(pItem);
    Units::Free(nullptr);
}

TEST_CASE("d2common: an item blocks and frees its cell in its room") {
    Rooms r;
    TestUnit * it = MakeUnit(UNIT_ITEM, 105, 205);
    Units::BlockCollisionPath(&it->u, &r.a, 105, 205);
    CHECK(r.Cell(&r.a, 105, 205) == 0x200);
    Units::BlockCollisionPath(&it->u, &r.a, 125, 205);
    CHECK(r.Cell(&r.b, 125, 205) == 0x200);
    it->stat.pRoom = &r.a;
    Units::RemoveCollisionVector(&it->u);
    CHECK(r.Cell(&r.a, 105, 205) == 0);
    // A warp has no size: nothing is blocked.
    TestUnit * w = MakeUnit(UNIT_WARP, 110, 210);
    Units::BlockCollisionPath(&w->u, &r.a, 110, 210);
    CHECK(r.Cell(&r.a, 110, 210) == 0);
    // A 2x2 object blocks a 2x2 box with its collision type (0x400).
    TestUnit * ob = MakeUnit(UNIT_OBJECT, 110, 210);
    ob->objTxt.SizeX = 2;
    ob->objTxt.SizeY = 2;
    Units::BlockCollisionPath(&ob->u, &r.a, 110, 210);
    CHECK(r.Cell(&r.a, 109, 209) == 0x400);
    CHECK(r.Cell(&r.a, 110, 210) == 0x400);
    CHECK(r.Cell(&r.a, 111, 210) == 0);
    free(it);
    free(w);
    free(ob);
}

// gnCollisionGridMaxNodes (GetDistanceBetweenUnits, 1.14d mac 00193388), indexed dx + 8*dy, for
// close small units; otherwise max + 2*min... of the edge-to-edge gaps.
TEST_CASE("d2common: the distance between units uses the near table and the far estimate") {
    TestUnit * a = MakeUnit(UNIT_PLAYER, 100, 100);
    TestUnit * b = MakeUnit(UNIT_PLAYER, 100, 100);
    CHECK(Col::GetDistanceBetweenUnits(&a->u, &b->u) == 0);   // table -1
    b->dyn.Coords.tFixed.x = (105 << 16) | 0x8000;
    CHECK(Col::GetDistanceBetweenUnits(&a->u, &b->u) == 4);   // [5]
    b->dyn.Coords.tFixed.x = (104 << 16) | 0x8000;
    b->dyn.Coords.tFixed.y = (104 << 16) | 0x8000;
    CHECK(Col::GetDistanceBetweenUnits(&a->u, &b->u) == 5);   // [4 + 32]
    CHECK(Col::GetDistanceBetweenUnits(&b->u, &a->u) == 5);
    // Far: (10, 2) minus the half sizes (1 + 1) is (8, 0): 0 + 2*8.
    b->dyn.Coords.tFixed.x = (110 << 16) | 0x8000;
    b->dyn.Coords.tFixed.y = (102 << 16) | 0x8000;
    CHECK(Col::GetDistanceBetweenUnits(&a->u, &b->u) == 16);

    // Items are size 1: one more on the table's answer.
    TestUnit * i1 = MakeUnit(UNIT_ITEM, 100, 100);
    TestUnit * i2 = MakeUnit(UNIT_ITEM, 103, 100);
    CHECK(Col::GetDistanceBetweenUnits(&i1->u, &i2->u) == 1);   // [3] = 0, +1
    // Size 3 takes one off: a 3x3 object at dx 5 reads [5] - 1 = 3, no +1 for the 2-size player.
    TestUnit * ob = MakeUnit(UNIT_OBJECT, 105, 100);
    ob->objTxt.SizeX = 3;
    CHECK(Col::GetDistanceBetweenUnits(&a->u, &ob->u) == 3);

    // GetCollisionDistance halves the same estimate: (10,4) less (1+1) is (8,2): (2 + 16) / 2.
    b->dyn.Coords.tFixed.x = (110 << 16) | 0x8000;
    b->dyn.Coords.tFixed.y = (104 << 16) | 0x8000;
    CHECK(Col::GetCollisionDistance(&a->u, &b->u) == 9);
    b->dyn.Coords.tFixed.x = (101 << 16) | 0x8000;
    b->dyn.Coords.tFixed.y = (101 << 16) | 0x8000;
    CHECK(Col::GetCollisionDistance(&a->u, &b->u) == 0);

    // To a point: (longer * 2 + shorter) / 2.
    CHECK(Col::GetDistanceToXY(&a->u, 110, 104) == 12);
    CHECK(Col::GetDistanceToXY(&a->u, 97, 90) == 11);
    CHECK(Col::GetDistanceToXY(&i2->u, 103, 100) == 0);

    // In range: true squared distance against the squared range.
    int aPos[2] = { 103, 104 };
    CHECK(Col::IsUnitInRange(&a->u, aPos, 5) == 1);
    CHECK(Col::IsUnitInRange(&a->u, aPos, 4) == 0);
    CHECK(Col::IsUnitInRange(&i1->u, aPos, 5) == 1);
    CHECK(Col::Unknown1() == 0);
    free(a);
    free(b);
    free(i1);
    free(i2);
    free(ob);
}

TEST_CASE("d2common: an object is in interact range around its footprint") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 100, 100);
    TestUnit * ob = MakeUnit(UNIT_OBJECT, 100, 100);
    CHECK(Units::IsObjectInInteractRange(&pl->u, &ob->u) == 1);   // same spot: distance 0
    CHECK(Units::IsObjectInInteractRange(&pl->u, &pl->u) == 0);   // not an object
    // A 2x2 object at (103,101): the table gives [3 + 8] = 1, not 0, so the footprint box is
    // checked: left 102, top 100, and the player at (100,100) is within its 2-wide margin.
    ob->objTxt.SizeX = 2;
    ob->objTxt.SizeY = 2;
    ob->stat.nPosX = 103;
    ob->stat.nPosY = 101;
    CHECK(Col::GetDistanceBetweenUnits(&pl->u, &ob->u) == 1);
    CHECK(Units::IsObjectInInteractRange(&pl->u, &ob->u) == 1);
    ob->stat.nPosX = 105;   // left 104: 100 < 104 - 2
    CHECK(Units::IsObjectInInteractRange(&pl->u, &ob->u) == 0);
    ob->stat.nPosY = 100;
    ob->stat.nPosX = 110;
    CHECK(Units::IsObjectInInteractRange(&pl->u, &ob->u) == 0);
    // A footprint-less object at (103,100): table [3] = 0, +1 for its size 0, then only the
    // +-1 box around it counts.
    ob->objTxt.SizeX = 0;
    ob->objTxt.SizeY = 0;
    ob->stat.nPosX = 103;
    CHECK(Units::IsObjectInInteractRange(&pl->u, &ob->u) == 0);
    ob->stat.nPosX = 102;   // table [2] = -1: distance 0
    CHECK(Units::IsObjectInInteractRange(&pl->u, &ob->u) == 1);
    free(pl);
    free(ob);
}

TEST_CASE("d2common: units in the same or a listed room are neighbours") {
    Rooms r;
    TestUnit * a = MakeUnit(UNIT_PLAYER, 105, 205);
    TestUnit * b = MakeUnit(UNIT_MONSTER, 125, 205);
    TestUnit * c = MakeUnit(UNIT_MONSTER, 305, 205);
    TestUnit * lost = MakeUnit(UNIT_MONSTER, 0, 0);
    Link(&r.a, a);
    Link(&r.b, b);
    Link(&r.c, c);
    CHECK(Finds::AreUnitsInNeighboredRooms(&a->u, &b->u) == 1);
    CHECK(Finds::AreUnitsInNeighboredRooms(&b->u, &a->u) == 1);
    CHECK(Finds::AreUnitsInNeighboredRooms(&a->u, &a->u) == 1);
    CHECK(Finds::AreUnitsInNeighboredRooms(&c->u, &a->u) == 0);
    CHECK(Finds::AreUnitsInNeighboredRooms(&lost->u, &a->u) == 0);
    CHECK(Finds::AreUnitsInNeighboredRooms(&a->u, &lost->u) == 0);

    b->u.nClassId = 42;
    CHECK(Finds::FindUnitInNeighboredRooms(&r.a, UNIT_MONSTER, 42) == &b->u);
    CHECK(Finds::FindUnitInNeighboredRooms(&r.a, UNIT_MONSTER, 43) == nullptr);
    CHECK(Finds::FindUnitInNeighboredRooms(&r.a, UNIT_PLAYER, 0) == &a->u);
    CHECK(Finds::FindUnitInNeighboredRooms(&r.c, UNIT_PLAYER, 0) == nullptr);
    free(a);
    free(b);
    free(c);
    free(lost);
}

TEST_CASE("d2common: a room's units are tested one by one") {
    Rooms r;
    TestUnit * aUnits[4];
    for (int i = 0; i < 4; ++i) {
        aUnits[i] = MakeUnit(i < 2 ? UNIT_MONSTER : UNIT_ITEM, 105 + i, 205);
        aUnits[i]->u.nUnitGUID = i;
        Link(&r.a, aUnits[i]);
    }
    D2UnitStrc * aFound[16];
    memset(aFound, 0, sizeof(aFound));
    CHECK(Finds::GetTestedUnitsFromRoom(&r.a, aFound, AcceptAll, nullptr) == 4);
    CHECK(aFound[0] == &aUnits[3]->u);   // the list is newest first
    CHECK(aFound[3] == &aUnits[0]->u);
    CHECK(Finds::GetTestedUnitsFromRoom(&r.a, aFound, AcceptMonsters, nullptr) == 2);
    CHECK(Finds::GetTestedUnitsFromRoom(&r.a, aFound, RejectOdd, nullptr) == 2);
    CHECK(Finds::GetTestedUnitsFromRoom(&r.b, aFound, AcceptAll, nullptr) == 0);
    for (int i = 0; i < 4; ++i) {
        free(aUnits[i]);
    }
}

TEST_CASE("d2common: the nearest unit passing a test is found across the near rooms") {
    Rooms r;
    TestUnit * self = MakeUnit(UNIT_MONSTER, 110, 210);
    TestUnit * near1 = MakeUnit(UNIT_MONSTER, 114, 210);
    TestUnit * near2 = MakeUnit(UNIT_MONSTER, 122, 210);
    TestUnit * item = MakeUnit(UNIT_ITEM, 111, 210);
    Link(&r.a, self);
    Link(&r.a, near1);
    Link(&r.b, near2);
    Link(&r.a, item);
    CHECK(Finds::GetNearestTestedUnit(&self->u, 110, 210, 0, AcceptOtherMonsters) == &near1->u);
    // From (121,210) the one in room B is nearer.
    CHECK(Finds::GetNearestTestedUnit(&self->u, 121, 210, 0, AcceptOtherMonsters) == &near2->u);
    // A range of 3 leaves none: (114,210) is 4 away.
    CHECK(Finds::GetNearestTestedUnit(&self->u, 110, 210, 3, AcceptOtherMonsters) == nullptr);
    free(self);
    free(near1);
    free(near2);
    free(item);
}

TEST_CASE("d2common: TestUnit filters by distance, type, mode and flags") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 100, 100);
    TestUnit * mo = MakeUnit(UNIT_MONSTER, 103, 104);
    TestUnit * ob = MakeUnit(UNIT_OBJECT, 100, 101);
    TestUnit * it = MakeUnit(UNIT_ITEM, 101, 100);
    TestUnit * wa = MakeUnit(UNIT_WARP, 100, 100);
    pl->u.eAnimMode.field_1c = 1;   // neutral
    mo->u.eAnimMode.field_1c = 1;
    D2UnitFindArgStrc arg;
    memset(&arg, 0, sizeof(arg));
    arg.nX = 100;
    arg.nY = 100;
    arg.nDistance = 5;
    CHECK(Finds::TestUnit(&pl->u, nullptr) == 0);

    // Each type needs its flag: 1 players, 2 monsters, 0x10 objects, 0x20 items; never warps.
    CHECK(Finds::TestUnit(&pl->u, &arg) == 0);
    arg.nFlags = 1 | 2 | 0x10 | 0x20;
    CHECK(Finds::TestUnit(&pl->u, &arg) == 1);
    CHECK(Finds::TestUnit(&mo->u, &arg) == 1);   // 3*3 + 4*4 = 25 = 5*5
    CHECK(Finds::TestUnit(&ob->u, &arg) == 1);
    CHECK(Finds::TestUnit(&it->u, &arg) == 1);
    CHECK(Finds::TestUnit(&wa->u, &arg) == 0);
    CHECK(arg.nIndex == 4);
    arg.nDistance = 4;
    CHECK(Finds::TestUnit(&mo->u, &arg) == 0);
    arg.nDistance = 5;

    // The attacker itself is skipped; dead or dying players and monsters too.
    arg.pAttacker = &pl->u;
    CHECK(Finds::TestUnit(&pl->u, &arg) == 0);
    arg.pAttacker = nullptr;
    pl->u.eAnimMode.field_1c = 0;   // death
    CHECK(Finds::TestUnit(&pl->u, &arg) == 0);
    pl->u.eAnimMode.field_1c = 17;  // dead
    CHECK(Finds::TestUnit(&pl->u, &arg) == 0);
    mo->u.eAnimMode.field_1c = 0;
    CHECK(Finds::TestUnit(&mo->u, &arg) == 0);
    mo->u.eAnimMode.field_1c = 12;
    CHECK(Finds::TestUnit(&mo->u, &arg) == 0);
    // Flag 0x1000 asks for the dead instead.
    arg.nFlags |= 0x1000;
    CHECK(Finds::TestUnit(&pl->u, &arg) == 1);
    CHECK(Finds::TestUnit(&mo->u, &arg) == 1);
    mo->u.eAnimMode.field_1c = 1;
    CHECK(Finds::TestUnit(&mo->u, &arg) == 0);
    pl->u.eAnimMode.field_1c = 1;
    CHECK(Finds::TestUnit(&pl->u, &arg) == 0);
    arg.nFlags &= ~0x1000;

    // 0x80: attackable only; 0x400: valid targets only.
    arg.nFlags |= 0x80;
    CHECK(Finds::TestUnit(&mo->u, &arg) == 0);
    mo->u.eUnitFlags = (eD2UnitFlags)UNITFLAG_CANBEATTACKED;
    CHECK(Finds::TestUnit(&mo->u, &arg) == 1);
    arg.nFlags |= 0x400;
    CHECK(Finds::TestUnit(&mo->u, &arg) == 0);
    mo->u.eUnitFlags = (eD2UnitFlags)(UNITFLAG_CANBEATTACKED | UNITFLAG_ISVALIDTARGET);
    CHECK(Finds::TestUnit(&mo->u, &arg) == 1);
    arg.nFlags &= ~(0x80 | 0x400);

    // 0x800: the caller's test excludes. A nonzero answer rejects the unit (TestUnit is a byte
    // match of 1.14d 0065aa40 in asm_matching/msvc8/evidence/audit.tsv, so this is the original's).
    arg.nFlags |= 0x800;
    arg.fpUnitTest = AcceptMonsters;
    CHECK(Finds::TestUnit(&mo->u, &arg) == 0);
    CHECK(Finds::TestUnit(&it->u, &arg) == 1);
    arg.nFlags &= ~0x800;

    // 0x40: at most nMaxArrayEntries.
    arg.nFlags |= 0x40;
    arg.nMaxArrayEntries = arg.nIndex;
    CHECK(Finds::TestUnit(&it->u, &arg) == 0);
    arg.nMaxArrayEntries = arg.nIndex + 1;
    CHECK(Finds::TestUnit(&it->u, &arg) == 1);
    free(pl);
    free(mo);
    free(ob);
    free(it);
    free(wa);
}

TEST_CASE("d2common: a range cull collects matching units and grows its array") {
    Rooms r;
    // 20 items in room A and 2 in room B, all within 8 of (118,210).
    TestUnit * aUnits[22];
    for (int i = 0; i < 22; ++i) {
        const int nX = i < 20 ? 112 + (i % 8) : 121 + (i - 20);
        aUnits[i] = MakeUnit(UNIT_ITEM, nX, 208 + (i / 8));
        aUnits[i]->u.nUnitGUID = i;
        Link(i < 20 ? &r.a : &r.b, aUnits[i]);
    }
    D2UnitFindArgStrc arg;
    memset(&arg, 0, sizeof(arg));
    arg.nFlags = 0x20;
    arg.nX = 118;
    arg.nY = 210;
    arg.nDistance = 8;

    D2UnitFindDataStrc data;
    memset(&data, 0, sizeof(data));
    Finds::InitUnitFindData(nullptr, &data, &r.a, 118, 210, 8, nullptr, &arg);
    CHECK(data.nUnitFindsSize == 0xf);
    CHECK(data.nCountedUnits == 0);
    // The circle crosses into room B, so both rooms are searched.
    CHECK(Finds::UnitFindCullRange(&data) == 22);
    CHECK(data.nCountedUnits == 22);
    CHECK(data.nUnitFindsSize == 0x1e);   // grown by 15 once
    int nSeen = 0;
    for (int i = 0; i < 22; ++i) {
        nSeen |= 0;
        bool bFound = false;
        for (int j = 0; j < 22; ++j) {
            if (data.pUnitsArray->aFoundUnitsList[j] == &aUnits[i]->u) {
                bFound = true;
            }
        }
        if (bFound) {
            ++nSeen;
        }
    }
    CHECK(nSeen == 22);
    Finds::FreeUnitFindData(&data);
    CHECK(data.pUnitsArray == nullptr);
    Finds::FreeUnitFindData(&data);

    // A small circle well inside room A searches A only, with the caller's test.
    Finds::InitUnitFindData(nullptr, &data, &r.a, 110, 210, 2, RejectOdd, &arg);
    CHECK(Finds::UnitFindCullRange(&data) == 10);   // the even GUIDs of room A
    Finds::FreeUnitFindData(&data);

    // No room: nothing.
    Finds::InitUnitFindData(nullptr, &data, nullptr, 110, 210, 2, nullptr, &arg);
    CHECK(Finds::UnitFindCullRange(&data) == 0);
    Finds::FreeUnitFindData(&data);
    for (int i = 0; i < 22; ++i) {
        free(aUnits[i]);
    }
}

// The footprint of a width-1 search (CallCollisionFunc, case nWidth*3 + size): size-2 units are
// hit within a manhattan distance of 1.
TEST_CASE("d2common: the collision scans call back for living units under a footprint") {
    Rooms r;
    TestUnit * pl = MakeUnit(UNIT_PLAYER, 110, 210);
    // A monster's size needs monstats2: the unit in room B is a player too.
    TestUnit * mo = MakeUnit(UNIT_PLAYER, 125, 210);
    pl->u.nUnitGUID = 7;
    pl->u.eAnimMode.field_1c = 1;
    mo->u.nUnitGUID = 8;
    mo->u.eAnimMode.field_1c = 1;
    Link(&r.a, pl);
    Link(&r.b, mo);
    int nCalls = 0;
    CHECK(Col::CallCollisionFunc(&r.a, 110, 210, AcceptGuid7, &nCalls, 1) == &pl->u);
    CHECK(Col::CallCollisionFunc(&r.a, 111, 210, AcceptGuid7, &nCalls, 1) == &pl->u);
    CHECK(Col::CallCollisionFunc(&r.a, 111, 211, AcceptGuid7, &nCalls, 1) == nullptr);
    // Width 2 with a size-2 unit (case 5): manhattan 2.
    CHECK(Col::CallCollisionFunc(&r.a, 111, 211, AcceptGuid7, &nCalls, 2) == &pl->u);
    // Width 3 (case 8): a 5x3 / 3x5 cross.
    CHECK(Col::CallCollisionFunc(&r.a, 112, 211, AcceptGuid7, &nCalls, 3) == &pl->u);
    CHECK(Col::CallCollisionFunc(&r.a, 112, 212, AcceptGuid7, &nCalls, 3) == nullptr);
    // The unit in room B is found from room A.
    CHECK(Col::CallCollisionFunc(&r.a, 125, 210, AcceptAny, &nCalls, 1) == &mo->u);
    // Bad widths and no room.
    CHECK(Col::CallCollisionFunc(&r.a, 110, 210, AcceptAny, &nCalls, 0) == nullptr);
    CHECK(Col::CallCollisionFunc(&r.a, 110, 210, AcceptAny, &nCalls, 4) == nullptr);
    CHECK(Col::CallCollisionFunc(nullptr, 110, 210, AcceptAny, &nCalls, 1) == nullptr);
    // A dead player is not hit.
    pl->u.eAnimMode.field_1c = 17;
    nCalls = 0;
    CHECK(Col::CallCollisionFunc(&r.a, 110, 210, AcceptAny, &nCalls, 1) == nullptr);
    CHECK(nCalls == 0);
    pl->u.eAnimMode.field_1c = 1;

    // FindNearbyUnitByCallback scans around a unit, never returning the unit itself: two
    // size-2 units are near within manhattan 2 (case 5).
    TestUnit * pl2 = MakeUnit(UNIT_PLAYER, 111, 211);
    pl2->u.eAnimMode.field_1c = 1;
    Link(&r.a, pl2);
    pl->dyn.pRoom = &r.a;
    CHECK(Col::FindNearbyUnitByCallback(&pl->u, (pfnUnitProximityTest)AcceptAny, &nCalls) == &pl2->u);
    pl2->dyn.Coords.tFixed.x = (113 << 16) | 0x8000;
    CHECK(Col::FindNearbyUnitByCallback(&pl->u, (pfnUnitProximityTest)AcceptAny, &nCalls) == nullptr);
    free(pl);
    free(mo);
    free(pl2);
}
