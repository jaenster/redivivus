// Redivivus' own code, not recovered from any Blizzard binary.
//
// Dungeon/Dungeon.cpp on acts of the case's own (Dungeon::AllocAct with no game, freed by FreeAct
// before the case ends): the act's room callback that AllocRoom calls, TakeStairsInternal finding
// the warp unit of the destination room, and FreeRoom unlinking the units still standing in a room
// when its act goes. The units are the fixture's hand-made static-path units.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/DataTbls/LvlTbls.h"
#include "Source/D2Common/Drlg/D2DrlgActStrc.h"
#include "Source/D2Common/Drlg/D2DrlgLevelStrc.h"
#include "Source/D2Common/Drlg/D2DrlgStrc.h"
#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Common/Drlg/DrlgRoom.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Unit.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>

#include <set>
#include <vector>

namespace c6dungeon {

namespace Dun = D2Common::DUNGEON::Dungeon;
namespace Drlg = D2Common::Drlg;

struct Act {
    D2DrlgActStrc * p;
    Act(int nAct, BOOL bClient, int32_t nSeed) {
        p = Dun::AllocAct((BYTE)nAct, nSeed, bClient, nullptr, 0, nullptr, Dun::GetTownLevelIdFromActNo((uint8_t)nAct), nullptr, nullptr);
    }
    ~Act() { Free(); }
    void Free() {
        if (p) {
            Dun::FreeAct(p);
            p = nullptr;
        }
    }
    D2DrlgLevelStrc * Level(int nLevel) const {
        D2DrlgLevelStrc * pLevel = Drlg::GetLevelAndAlloc(p->pDrlg, nLevel);
        if (pLevel && !pLevel->pRoomExFirst) {
            Drlg::InitLevel(pLevel);
        }
        return pLevel;
    }
    D2RoomStrc * Load(D2RoomExStrc * pRoomEx) const {
        return Dun::DrlgRoomGetRoomFromActAndCoord(p, pRoomEx->sCoords.WorldPosition.x, pRoomEx->sCoords.WorldPosition.y);
    }
    int CountRooms() const {
        int n = 0;
        for (D2RoomStrc * r = p->pRoom; r; r = r->pDrlgRoomNext) {
            ++n;
        }
        return n;
    }
};

std::vector<D2RoomStrc *> & Calls() {
    static std::vector<D2RoomStrc *> t;
    return t;
}

void __fastcall OnRoom(D2RoomStrc * pRoom) {
    Calls().push_back(pRoom);
}

// A static-path unit standing at (nX, nY) in pRoom, linked into its unit list.
D2cTestUnit * PlaceUnit(eD2UnitType eType, int nClass, D2RoomStrc * pRoom, int nX, int nY) {
    D2cTestUnit * t = D2cMakeUnitAt(eType, nX, nY);
    t->u.nClassId = nClass;
    t->stat.pRoom = pRoom;
    D2Common::Unit::DrlgRoomAddUnitToRoom(&t->u, pRoom);
    return t;
}

}  // namespace c6dungeon

using namespace c6dungeon;

TEST_CASE("d2common: c6 dungeon the act callback sees every room AllocRoom makes while it is set") {
    ENGINE_TEST_REQUIRE_DATA();
    Calls().clear();
    // A client act (flag 1) makes no room until one is asked for.
    Act tAct(0, TRUE, 0x51515);
    D2DrlgLevelStrc * pMoor = tAct.Level(LEVEL_BloodMoor);
    REQUIRE(pMoor != nullptr);
    REQUIRE(pMoor->pRoomExFirst != nullptr);
    const int nBefore = tAct.CountRooms();
    // SetActCallbackFunc stores it; AllocRoom (00619890) calls it with each new room.
    Dun::SetActCallbackFunc(tAct.p, OnRoom);
    D2RoomStrc * pRoom = tAct.Load(pMoor->pRoomExFirst);
    REQUIRE(pRoom != nullptr);
    const int nMade = tAct.CountRooms() - nBefore;
    CHECK(nMade >= 1);
    CHECK((int)Calls().size() == nMade);
    std::set<D2RoomStrc *> tSeen(Calls().begin(), Calls().end());
    CHECK(tSeen.size() == Calls().size());
    CHECK(tSeen.count(pRoom) == 1);
    for (size_t i = 0; i < Calls().size(); ++i) {
        CHECK(Calls()[i]->pDrlgAct == tAct.p);
        CHECK(Calls()[i]->pRoomEx->pRoom == Calls()[i]);
    }
    // Cleared, it is not called.
    Dun::SetActCallbackFunc(tAct.p, nullptr);
    const size_t nCalls = Calls().size();
    D2RoomExStrc * pLast = pMoor->pRoomExFirst;
    for (D2RoomExStrc * r = pMoor->pRoomExFirst; r; r = r->pRoomExNext) {
        pLast = r;
    }
    const int nBefore2 = tAct.CountRooms();
    tAct.Load(pLast);
    CHECK(tAct.CountRooms() > nBefore2);
    CHECK(Calls().size() == nCalls);
    Calls().clear();
}

TEST_CASE("d2common: c6 dungeon stairs find the destination's warp unit and freeing the act unlinks its units") {
    ENGINE_TEST_REQUIRE_DATA();
    Act tAct(0, TRUE, 0x2a2a2);
    D2DrlgLevelStrc * pMoor = tAct.Level(LEVEL_BloodMoor);
    REQUIRE(pMoor != nullptr);
    // The Blood Moor room whose warp node leads into the Den of Evil (levels.txt Vis/Warp).
    D2RoomStrc * pRoom = nullptr;
    D2DrlgRoomExRoomTileNodeStrc * pNode = nullptr;
    for (D2RoomExStrc * r = pMoor->pRoomExFirst; r && !pNode; r = r->pRoomExNext) {
        if (r->nPresetType != 2) {
            continue;
        }
        D2RoomStrc * pLoaded = tAct.Load(r);
        for (D2DrlgRoomExRoomTileNodeStrc * n = pLoaded ? pLoaded->pRoomEx->pRoomTileNodes : nullptr; n; n = n->pRoomTileNext) {
            if (n->pRoomEx && n->pRoomEx->pLevel->eD2LevelId == LEVEL_DenOfEvil) {
                pRoom = pLoaded;
                pNode = n;
                break;
            }
        }
    }
    REQUIRE(pNode != nullptr);
    const int nWarpId = pNode->pLvlWarpTxt->Id;
    D2RoomStrc * pDest = tAct.Load(pNode->pRoomEx);
    REQUIRE(pDest != nullptr);
    int nOrth = -1;
    D2LvlWarpTxt * pBack = nullptr;
    REQUIRE(Drlg::DrlgRoom::GetWarpDestinationRoom(pRoom->pRoomEx, (eD2LevelId)nWarpId, &nOrth, &pBack) == pDest);
    REQUIRE(pDest->pUnitList == nullptr);

    // 006195a0: the first unit of the destination's list that is a warp (type 5) of class nOrth;
    // an object of that class in front of it is passed over.
    const int nX = pDest->sCoords.dwXStart + 1;
    const int nY = pDest->sCoords.dwYStart + 1;
    D2cTestUnit * pWarp = PlaceUnit(UNIT_WARP, nOrth, pDest, nX, nY);
    D2cTestUnit * pObject = PlaceUnit(UNIT_OBJECT, nOrth, pDest, nX + 1, nY);
    D2cTestUnit * pOtherWarp = PlaceUnit(UNIT_WARP, (nOrth + 1) & 0xff, pDest, nX, nY + 1);
    REQUIRE(pDest->pUnitList == &pOtherWarp->u);
    pObject->u.eUnitFlags = (eD2UnitFlags)((uint32_t)pObject->u.eUnitFlags | 0x400000);
    D2LvlWarpTxt * pTxt = nullptr;
    CHECK(Dun::TakeStairsInternal(pRoom, (eD2LevelId)nWarpId, &pTxt) == &pWarp->u);
    CHECK(pTxt == pBack);

    // 0061a840 FreeRoom: every unit still in the room gets flag 0x800000, and flagex 0x20 unless it
    // has flag 0x400000, and leaves the room.
    tAct.Free();
    D2cTestUnit * aUnits[3] = {pWarp, pObject, pOtherWarp};
    for (int i = 0; i < 3; ++i) {
        CAPTURE(i);
        D2UnitStrc * u = &aUnits[i]->u;
        CHECK(((uint32_t)u->eUnitFlags & 0x800000) != 0);
        CHECK(((uint32_t)u->eUnitFlagsEx & 0x20) == (aUnits[i] == pObject ? 0u : 0x20u));
        CHECK(((uint32_t)u->eUnitFlags & UNITFLAG_ISLINKREFRESHMSG) == 0);
        CHECK(aUnits[i]->stat.pRoom == nullptr);
        CHECK(u->pRoomNext == nullptr);
        free(aUnits[i]);
    }
}
