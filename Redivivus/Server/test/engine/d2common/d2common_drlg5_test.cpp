// Redivivus' own code, not recovered from any Blizzard binary.
//
// Level generation on acts of the case's own (Dungeon::AllocAct with no game, freed by FreeAct
// before the case ends, as redivivus_drlg_test does), so the shared game is never touched: the
// automap callbacks of Drlg/Preset.cpp, the client and server room activation lists of
// Drlg/Activate.cpp, the animated lava tiles of Drlg/DrlgAnim.cpp and their frame sync in
// Drlg/RoomTile.cpp, the roof "pops" of Preset::UpdatePops, and small getters of Dungeon.cpp and
// Drlg.cpp.
#include "Source/globals/globals.h"
#include "Source/D2CMP/D2CMP.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/DataTbls/LvlTbls.h"
#include "Source/D2Common/Drlg/D2DrlgActStrc.h"
#include "Source/D2Common/Drlg/D2DrlgLevelStrc.h"
#include "Source/D2Common/Drlg/D2DrlgMapStrc.h"
#include "Source/D2Common/Drlg/D2DrlgStrc.h"
#include "Source/D2Common/Drlg/D2DrlgTileDataStrc.h"
#include "Source/D2Common/Drlg/D2DrlgTileGridStrc.h"
#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Common/Drlg/DrlgAnim.h"
#include "Source/D2Common/Drlg/DrlgGrid.h"
#include "Source/D2Common/Drlg/D2DrlgGridStrc.h"
#include "Source/D2Common/Drlg/DrlgRoom.h"
#include "Source/D2Common/Drlg/Preset.h"
#include "Source/D2Common/Drlg/RoomTile.h"
#include "Source/D2Common/Drlg/Transform.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <map>
#include <set>
#include <vector>

namespace {

namespace Dun = D2Common::DUNGEON::Dungeon;
namespace Drlg = D2Common::Drlg;

// The level ids of an act: Act I 1..39, Act II 40..74, Act III 75..102, Act IV 103..108,
// Act V 109..136 (levels.txt rows by act).
constexpr int kAct1 = 0;
constexpr int kAct2 = 1;
constexpr int kAct3 = 2;
constexpr int kAct4 = 3;

// What the automap callbacks were given.
struct AutoCall {
    int nLevel;
    D2RoomStrc * pRoom;
};
struct TownCall {
    int nLevel;
    int nFile;
    int nX;
    int nY;
};
std::vector<AutoCall> & AutoCalls() {
    static std::vector<AutoCall> t;
    return t;
}
std::vector<TownCall> & TownCalls() {
    static std::vector<TownCall> t;
    return t;
}
void __stdcall OnAutoMap(D2RoomStrc * pRoom) {
    AutoCall t;
    t.nLevel = pRoom ? (int)Dun::DrlgRoomGetLevelIdFromRoom(pRoom) : -1;
    t.pRoom = pRoom;
    AutoCalls().push_back(t);
}
void __stdcall OnTownAutoMap(eD2LevelId eLevel, int nFile, int nX, int nY) {
    TownCall t;
    t.nLevel = (int)eLevel;
    t.nFile = nFile;
    t.nX = nX;
    t.nY = nY;
    TownCalls().push_back(t);
}

// An act of the case's own: a server act lays out its town at once, a client act (flag 1 on its
// drlg) does not. FreeAct takes every level and room with it.
struct LocalAct {
    D2DrlgActStrc * p;
    LocalAct(int nAct, BOOL bClient, int32_t nSeed, fAutoMap pfAuto, fTownAutoMap pfTown) {
        AutoCalls().clear();
        TownCalls().clear();
        p = Dun::AllocAct((BYTE)nAct, nSeed, bClient, nullptr, 0, nullptr, Dun::GetTownLevelIdFromActNo((uint8_t)nAct), pfAuto, pfTown);
    }
    ~LocalAct() {
        Dun::FreeAct(p);
        AutoCalls().clear();
        TownCalls().clear();
    }
    D2DrlgStrc * Drlg() const { return p->pDrlg; }
    D2DrlgLevelStrc * Level(int nLevel) const {
        D2DrlgLevelStrc * pLevel = Drlg::GetLevelAndAlloc(p->pDrlg, nLevel);
        if (pLevel && !pLevel->pRoomExFirst) {
            Drlg::InitLevel(pLevel);
        }
        return pLevel;
    }
    // The room of a room ex, made (with its tiles) if it was not.
    D2RoomStrc * Room(D2RoomExStrc * pRoomEx) const {
        return Dun::DrlgRoomGetRoomFromActAndCoord(p, pRoomEx->sCoords.WorldPosition.x, pRoomEx->sCoords.WorldPosition.y);
    }
};

int CountNear(D2RoomExStrc * pRoomEx, D2RoomExStrc * pWho) {
    int n = 0;
    for (int i = 0; i < pRoomEx->nDrlgRoomsExNearCount; ++i) {
        n += pRoomEx->ppDrlgRoomsExNear[i] == pWho;
    }
    return n;
}

// Whether a wall tile of pRoomEx lies in the pop's tile box grown by one (sUpdatePopTiles).
bool InPopBox(D2RoomExStrc * pRoomEx, const D2DrlgTileDataStrc * pTile, const D2DrlgCoordStrc & tPop) {
    const int nX = pRoomEx->sCoords.WorldPosition.x + pTile->nPosX;
    const int nY = pRoomEx->sCoords.WorldPosition.y + pTile->nPosY;
    return nX >= tPop.nPosX - 1 && nX < tPop.nPosX + tPop.nWidth + 1 && nY >= tPop.nPosY - 1 && nY < tPop.nPosY + tPop.nHeight + 1;
}

D2DrlgMapStrc * MapOf(D2RoomExStrc * p) {
    return p->nPresetType == 2 ? p->pRoomExData.pRoomExDataPreset->pMap : nullptr;
}

// The pop index UpdatePops picks for subtile (nX, nY): the first pop whose box, tile rect times
// five plus PopPad, holds it; 0 when none does.
int PopIndexAt(D2DrlgMapStrc * pMap, int nX, int nY) {
    for (int i = 0; i < pMap->nPops; ++i) {
        const D2DrlgCoordStrc c = pMap->pPosLocation[i];
        const int nW = pMap->pTxtLevelPrest->PopPad + 5 * c.nWidth;
        const int nH = pMap->pTxtLevelPrest->PopPad + 5 * c.nHeight;
        if (nX >= 5 * c.nPosX && nX < 5 * c.nPosX + nW && nY >= 5 * c.nPosY && nY < 5 * c.nPosY + nH) {
            return pMap->pPopsIndex[i];
        }
    }
    return 0;
}

// Whether the tile lies in the box of a pop of pMap whose index is not nIndex.
bool InOtherPop(D2RoomExStrc * pRoomEx, const D2DrlgTileDataStrc * pTile, D2DrlgMapStrc * pMap, int nIndex) {
    for (int j = 0; j < pMap->nPops; ++j) {
        if (pMap->pPopsIndex[j] != nIndex && InPopBox(pRoomEx, pTile, pMap->pPosLocation[j])) {
            return true;
        }
    }
    return false;
}

bool HasRefs(D2RoomExStrc * p) {
    for (int i = 0; i < (int)_countof(p->awRoomsInList); ++i) {
        if (p->awRoomsInList[i]) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("d2common: a standalone act frees cleanly and rolls its act-specific tomb and jungle seeds") {
    ENGINE_TEST_REQUIRE_DATA();
    for (int nSeed = 1; nSeed <= 4; ++nSeed) {
        CAPTURE(nSeed);
        LocalAct tAct(kAct2, FALSE, nSeed * 0x1111, nullptr, nullptr);
        D2DrlgStrc * pDrlg = tAct.Drlg();
        // AllocDrlgActMisc: two rolls % 7 until they differ, over the Tal Rasha tombs 66..72.
        const int nStaff = pDrlg->nStaffTombLevel;
        const int nBoss = pDrlg->nBossTombLevel;
        CHECK(nStaff != nBoss);
        CHECK(nStaff >= 66);
        CHECK(nStaff <= 72);
        CHECK(nBoss >= 66);
        CHECK(nBoss <= 72);
        CHECK(Drlg::CheckFlag0x1(pDrlg) == 0);
        // The server act lays out its town (Lut Gholein) at once.
        D2DrlgLevelStrc * pTown = Drlg::GetLevelAndAlloc(pDrlg, LEVEL_LutGholein);
        CHECK(pTown->pRoomExFirst != nullptr);
        CHECK(Dun::GetTownLevelIdFromAct(tAct.p) == LEVEL_LutGholein);
    }
    LocalAct tJungle(kAct3, TRUE, 77, nullptr, nullptr);
    const int nInterlink = tJungle.Drlg()->bJungleInterlink;
    CHECK((nInterlink == 0 || nInterlink == 1));
    // A client act (flag 1) lays out nothing until asked.
    CHECK(Drlg::CheckFlag0x1(tJungle.Drlg()) == 1);
    D2DrlgLevelStrc * pDocks = Drlg::GetLevelAndAlloc(tJungle.Drlg(), LEVEL_KurastDocktown);
    CHECK(pDocks->pRoomExFirst == nullptr);
}

TEST_CASE("d2common: the town automap callback gets Lut Gholein's picked file and centre") {
    ENGINE_TEST_REQUIRE_DATA();
    // lvlprest.txt: Lut Gholein's row has AutoMap set.
    D2LvlPrestTxt * pRow = D2Common::DATATBLS::LvlTbls::LvlPrestFindLineByLevelId(LEVEL_LutGholein);
    REQUIRE(pRow != nullptr);
    REQUIRE(pRow->AutoMap != 0);
    for (int bClient = 0; bClient < 2; ++bClient) {
        CAPTURE(bClient);
        LocalAct tAct(kAct2, bClient, 0x2468, OnAutoMap, OnTownAutoMap);
        // A server act lays out its town in AllocAct; a client act when asked.
        CHECK(TownCalls().size() == (bClient ? 0u : 1u));
        D2DrlgLevelStrc * pTown = tAct.Level(LEVEL_LutGholein);
        REQUIRE(pTown != nullptr);
        REQUIRE(TownCalls().size() == 1);
        const TownCall t = TownCalls()[0];
        CHECK(t.nLevel == LEVEL_LutGholein);
        const int nPicked = pTown->pDrlgLevelData.pDrlgLevelPresetData->pDrlgMap->nRandomMapFileSelector;
        CHECK(t.nFile == nPicked);
        const D2DrlgCoordsStrc b = pTown->sCoordinatesAndSize;
        CHECK(t.nX == b.WorldPosition.x + b.WorldSize.x / 2);
        CHECK(t.nY == b.WorldPosition.y + b.WorldSize.y / 2);
        // The town branch does not walk the rooms for the plain automap callback.
        for (size_t i = 0; i < AutoCalls().size(); ++i) {
            CHECK(AutoCalls()[i].nLevel != LEVEL_LutGholein);
        }
    }
}

TEST_CASE("d2common: an automapped preset level hands every room to the automap callback") {
    ENGINE_TEST_REQUIRE_DATA();
    // The Rogue Encampment is not one of the three towns with the town callback; with AutoMap set
    // in lvlprest.txt, Preset::InitRoomEx lays out its vis levels and passes each room on.
    D2LvlPrestTxt * pRow = D2Common::DATATBLS::LvlTbls::LvlPrestFindLineByLevelId(LEVEL_RogueEncampment);
    REQUIRE(pRow != nullptr);
    REQUIRE(pRow->AutoMap != 0);
    LocalAct tAct(kAct1, TRUE, 0x1357, OnAutoMap, OnTownAutoMap);
    CHECK(AutoCalls().empty());
    D2DrlgLevelStrc * pTown = tAct.Level(LEVEL_RogueEncampment);
    REQUIRE(pTown != nullptr);
    CHECK(TownCalls().empty());
    std::vector<D2RoomStrc *> tGot;
    for (size_t i = 0; i < AutoCalls().size(); ++i) {
        if (AutoCalls()[i].nLevel == LEVEL_RogueEncampment) {
            tGot.push_back(AutoCalls()[i].pRoom);
        }
    }
    std::vector<D2RoomStrc *> tWant;
    for (D2RoomExStrc * p = pTown->pRoomExFirst; p; p = p->pRoomExNext) {
        CHECK(p->pRoom != nullptr);
        tWant.push_back(p->pRoom);
    }
    CHECK(tGot == tWant);
    CHECK((int)tWant.size() == pTown->nRoomExCount);
    // Its vis levels (levels.txt Vis0..7), if any, are laid out too.
    D2LevelDefsTxt * pDefs = D2Common::DATATBLS::LvlTbls::LevelDefsGetLine(LEVEL_RogueEncampment);
    for (int i = 0; i < (int)_countof(pDefs->Vis); ++i) {
        if (pDefs->Vis[i] != LEVEL_None) {
            CHECK(Drlg::GetLevelAndAlloc(tAct.Drlg(), pDefs->Vis[i])->pRoomExFirst != nullptr);
        }
    }
}

TEST_CASE("d2common: a client act activates a room and its neighbours and lets them go again") {
    ENGINE_TEST_REQUIRE_DATA();
    LocalAct tAct(kAct1, TRUE, 0x9abc, nullptr, nullptr);
    D2DrlgStrc * pDrlg = tAct.Drlg();
    D2DrlgLevelStrc * pMoor = tAct.Level(LEVEL_BloodMoor);
    REQUIRE(pMoor != nullptr);
    D2RoomExStrc * pFirst = pMoor->pRoomExFirst;
    REQUIRE(pFirst != nullptr);
    const int nX = pFirst->sCoords.WorldPosition.x;
    const int nY = pFirst->sCoords.WorldPosition.y;
    // Every room of a fresh level is off the lists (status 4).
    for (D2RoomExStrc * p = pMoor->pRoomExFirst; p; p = p->pRoomExNext) {
        CHECK(p->fRoomStatus == 4);
        CHECK(!HasRefs(p));
    }
    CHECK(Dun::DrlgRoomExGetCurrentSubA0(pDrlg) == nullptr);

    const int nGenBefore = pDrlg->nRoomDataGeneration;
    Dun::AddRoomData(tAct.p, LEVEL_BloodMoor, nX, nY, nullptr);
    // AddRoomDataPrepare takes a priority-1 reference; the activation handler of 1 builds the room.
    CHECK(pFirst->awRoomsInList[1] == 1);
    CHECK(pFirst->fRoomStatus <= 1);
    CHECK(pFirst->pRoom != nullptr);
    CHECK(pDrlg->nRoomDataGeneration > nGenBefore);
    // InitNearRooms counts a priority-2 reference on each near room per near room naming it.
    for (int i = 0; i < pFirst->nDrlgRoomsExNearCount; ++i) {
        D2RoomExStrc * pNear = pFirst->ppDrlgRoomsExNear[i];
        CHECK(pNear->awRoomsInList[2] >= 1);
        CHECK(pNear->fRoomStatus <= 2);
    }
    // The status 0 and 1 lists, walked from the act, give rooms at status 0 or 1, ending at the
    // sentinel of list 1 (no room).
    std::set<D2RoomStrc *> tWalked;
    for (D2RoomStrc * pRoom = Dun::DrlgRoomExGetCurrentSubA0(pDrlg); pRoom && tWalked.size() < 1000;
         pRoom = Dun::DrlgRoomExGetSubA0ForRoom(pDrlg, pRoom->pRoomEx)) {
        CHECK(pRoom->pRoomEx->fRoomStatus <= 1);
        tWalked.insert(pRoom);
    }
    CHECK(tWalked.count(pFirst->pRoom) == 1);

    // The client builds the status-2 rooms one per countdown (5 updates on the client).
    for (int i = 0; i < 4000; ++i) {
        Dun::DrlgRoomExUpdateClientRoomExActivation(pDrlg);
    }
    int nA = -1;
    int nB = -1;
    int nC = -1;
    int nD = -1;
    Dun::DrlgRoomGetActMiscCacheInfo(&nA, &nB, &nC, &nD);
    // The client copies its drlg's counters into the first two.
    CHECK(nA == pDrlg->nRoomDataGeneration);
    CHECK(nB == pDrlg->nRoomDataFreeGeneration);
    std::vector<D2RoomExStrc *> tHeld;
    for (D2DrlgLevelStrc * pLevel = pDrlg->pLevel; pLevel; pLevel = pLevel->pLevelNext) {
        for (D2RoomExStrc * p = pLevel->pRoomExFirst; p; p = p->pRoomExNext) {
            if (HasRefs(p)) {
                tHeld.push_back(p);
            }
            if (p->fRoomStatus == 2) {
                CHECK(p->pRoom != nullptr);
            }
        }
    }
    CHECK(!tHeld.empty());

    const int nFreedBefore = pDrlg->nRoomDataFreeGeneration;
    int nBuilt = 0;
    for (size_t i = 0; i < tHeld.size(); ++i) {
        nBuilt += (tHeld[i]->eRoomExFlags & 0x100000) != 0;
    }
    Dun::RemoveRoomData(tAct.p, LEVEL_BloodMoor, nX, nY, nullptr);
    // Every reference is gone; on the client a room back at status 4 is untiled at once.
    for (size_t i = 0; i < tHeld.size(); ++i) {
        CAPTURE(i);
        CHECK(!HasRefs(tHeld[i]));
        CHECK(tHeld[i]->fRoomStatus == 4);
        CHECK(tHeld[i]->pRoom == nullptr);
        CHECK((tHeld[i]->eRoomExFlags & 0x100000) == 0);
    }
    CHECK(pDrlg->nRoomDataFreeGeneration == nFreedBefore + nBuilt);
    CHECK(Dun::DrlgRoomExGetCurrentSubA0(pDrlg) == nullptr);
}

TEST_CASE("d2common: a town can be untiled only when none of its rooms is active") {
    ENGINE_TEST_REQUIRE_DATA();
    LocalAct tAct(kAct1, FALSE, 0x5150, nullptr, nullptr);
    D2DrlgLevelStrc * pTown = tAct.Level(LEVEL_RogueEncampment);
    REQUIRE(pTown != nullptr);
    D2RoomExStrc * pFirst = pTown->pRoomExFirst;
    REQUIRE(pFirst != nullptr);
    REQUIRE(pFirst->pRoomExNext != nullptr);
    // A room far from the first, so the first's activation does not reach it.
    D2RoomExStrc * pOther = nullptr;
    for (D2RoomExStrc * p = pFirst->pRoomExNext; p; p = p->pRoomExNext) {
        pOther = p;
    }
    // Nothing is active: every town room is above status 1.
    for (D2RoomExStrc * p = pTown->pRoomExFirst; p; p = p->pRoomExNext) {
        CHECK(p->fRoomStatus > 1);
    }
    CHECK(Dun::DrlgRoomExTestCanUntile(pOther) == 1);
    Dun::AddRoomData(tAct.p, LEVEL_RogueEncampment, pFirst->sCoords.WorldPosition.x, pFirst->sCoords.WorldPosition.y, nullptr);
    CHECK(pFirst->fRoomStatus <= 1);
    CHECK(Dun::DrlgRoomExTestCanUntile(pFirst) == 0);
    // A town room keeps its tiles while any room of the town is active.
    if (pOther->fRoomStatus > 1) {
        CHECK(Dun::DrlgRoomExTestCanUntile(pOther) == 0);
    }
    // The server walks its status lists too.
    D2RoomStrc * pHead = Dun::DrlgRoomGetActMiscSubA0FromAct(tAct.p);
    REQUIRE(pHead != nullptr);
    CHECK(pHead->pRoomEx->fRoomStatus <= 1);
    Dun::RemoveRoomData(tAct.p, LEVEL_RogueEncampment, pFirst->sCoords.WorldPosition.x, pFirst->sCoords.WorldPosition.y, nullptr);
    CHECK(pFirst->fRoomStatus > 1);
    CHECK(Dun::DrlgRoomExTestCanUntile(pOther) == 1);
    Dun::ToggleHasPortalFlag(pOther, FALSE);
    CHECK(Dun::DrlgRoomExTestCanUntile(pOther) == 0);
    Dun::ToggleHasPortalFlag(pOther, TRUE);
    CHECK(Dun::DrlgRoomExTestCanUntile(pOther) == 1);
}

TEST_CASE("d2common: lava tiles of the River of Flame cycle one visible frame at 0x50 a tick") {
    ENGINE_TEST_REQUIRE_DATA();
    // lvlprest.txt has no frame step column (AllocTxtLvlprest parses none), so AllocAnimatedTiles
    // takes its default of 0x50 (8.8 fixed point: a frame every 3.2 ticks).
    LocalAct tAct(kAct4, FALSE, 0x4242, nullptr, nullptr);
    D2DrlgLevelStrc * pLevel = tAct.Level(LEVEL_RiverOfFlame);
    REQUIRE(pLevel != nullptr);
    D2RoomStrc * pRoom = nullptr;
    // Animate is set on the River of Flame's lvlprest rows; the counting pass of InitPresetRoom
    // flags a room 0x8000000 once its tiles hold an animated one.
    for (D2RoomExStrc * p = pLevel->pRoomExFirst; p && !pRoom; p = p->pRoomExNext) {
        D2RoomStrc * pMade = tAct.Room(p);
        if (pMade && (p->eRoomExFlags & 0x8000000) && p->pRoomTiles && p->pRoomTiles->pAnimTiles) {
            pRoom = pMade;
        }
    }
    REQUIRE(pRoom != nullptr);
    D2RoomExStrc * pRoomEx = pRoom->pRoomEx;
    // The grids of the room and how often AnimateTiles visits each (once per near entry).
    std::map<D2DrlgAnimTileGridStrc *, int> tVisits;
    for (int i = 0; i < pRoomEx->nDrlgRoomsExNearCount; ++i) {
        D2RoomExStrc * pNear = pRoomEx->ppDrlgRoomsExNear[i];
        if ((pNear->eRoomExFlags & 0x8000000) && pNear->pRoomTiles) {
            for (D2DrlgAnimTileGridStrc * g = pNear->pRoomTiles->pAnimTiles; g; g = g->pNext) {
                ++tVisits[g];
            }
        }
    }
    REQUIRE(!tVisits.empty());
    std::map<D2DrlgAnimTileGridStrc *, int> tStart;
    for (std::map<D2DrlgAnimTileGridStrc *, int>::iterator it = tVisits.begin(); it != tVisits.end(); ++it) {
        D2DrlgAnimTileGridStrc * g = it->first;
        const int nStep = g->nFrameStep;
        const int nFrames = g->nFrames;
        CHECK(nStep == 0x50);
        CHECK(nFrames >= 1);
        // Frame 0 is the tile itself; the others are hidden copies (flag 8) at the same place.
        REQUIRE(g->ppTileData[0] != nullptr);
        for (int f = 1; f < nFrames; ++f) {
            REQUIRE(g->ppTileData[f] != nullptr);
            CHECK(g->ppTileData[f] != g->ppTileData[0]);
            CHECK(g->ppTileData[f]->nPosX == g->ppTileData[0]->nPosX);
            CHECK(g->ppTileData[f]->nPosY == g->ppTileData[0]->nPosY);
        }
        tStart[g] = g->nCurrentFrame;
    }
    for (int nTick = 1; nTick <= 12; ++nTick) {
        CAPTURE(nTick);
        Dun::AnimateTiles(pRoom);
        for (std::map<D2DrlgAnimTileGridStrc *, int>::iterator it = tVisits.begin(); it != tVisits.end(); ++it) {
            D2DrlgAnimTileGridStrc * g = it->first;
            const int nFrames = g->nFrames;
            const int nWant = (tStart[g] + nTick * it->second * 0x50) % (nFrames << 8);
            const int nNow = g->nCurrentFrame;
            CHECK(nNow == nWant);
            // Exactly the current frame shows.
            int nShown = 0;
            for (int f = 0; f < nFrames; ++f) {
                if (!(g->ppTileData[f]->nFlags & 8)) {
                    ++nShown;
                    CHECK(f == nNow >> 8);
                }
            }
            CHECK(nShown == 1);
        }
    }

    // InitRoomTileAnimation copies the first animated near room's frame of the source room to
    // every grid near the destination; an unknown source room gives frame 0.
    D2RoomStrc * pOther = nullptr;
    for (int i = 0; i < pRoomEx->nDrlgRoomsExNearCount && !pOther; ++i) {
        D2RoomExStrc * pNear = pRoomEx->ppDrlgRoomsExNear[i];
        if (pNear != pRoomEx) {
            pOther = tAct.Room(pNear);
        }
    }
    REQUIRE(pOther != nullptr);
    int nSourceFrame = 0;
    for (int i = 0; i < pRoomEx->nDrlgRoomsExNearCount; ++i) {
        D2DrlgTileGridStrc * t = pRoomEx->ppDrlgRoomsExNear[i]->pRoomTiles;
        if (t && t->pAnimTiles) {
            nSourceFrame = t->pAnimTiles->nCurrentFrame;
            break;
        }
    }
    Dun::InitRoomTileAnimation(tAct.p, pRoom, pOther);
    D2RoomExStrc * pOtherEx = pOther->pRoomEx;
    for (int i = 0; i < pOtherEx->nDrlgRoomsExNearCount; ++i) {
        D2DrlgTileGridStrc * t = pOtherEx->ppDrlgRoomsExNear[i]->pRoomTiles;
        for (D2DrlgAnimTileGridStrc * g = t ? t->pAnimTiles : nullptr; g; g = g->pNext) {
            CHECK(g->nCurrentFrame == nSourceFrame);
        }
    }
    D2RoomStrc tStranger;
    memset(&tStranger, 0, sizeof(tStranger));
    Dun::InitRoomTileAnimation(tAct.p, &tStranger, pOther);
    for (int i = 0; i < pOtherEx->nDrlgRoomsExNearCount; ++i) {
        D2DrlgTileGridStrc * t = pOtherEx->ppDrlgRoomsExNear[i]->pRoomTiles;
        for (D2DrlgAnimTileGridStrc * g = t ? t->pAnimTiles : nullptr; g; g = g->pNext) {
            CHECK(g->nCurrentFrame == 0);
        }
    }
}

TEST_CASE("d2common: standing under a Kurast Docks roof pop fades it out and leaving fades it back") {
    ENGINE_TEST_REQUIRE_DATA();
    LocalAct tAct(kAct3, FALSE, 0x3131, nullptr, nullptr);
    D2DrlgLevelStrc * pLevel = tAct.Level(LEVEL_KurastDocktown);
    REQUIRE(pLevel != nullptr);
    for (D2RoomExStrc * p = pLevel->pRoomExFirst; p; p = p->pRoomExNext) {
        tAct.Room(p);
    }
    // A docks room holding the corner of a pop of its map (the lvlprest rows of the docks set
    // Pops) of non-zero index, which a point outside every pop (index 0) does not match.
    D2RoomExStrc * pRoomEx = nullptr;
    int nPop = -1;
    for (D2RoomExStrc * p = pLevel->pRoomExFirst; p && nPop < 0; p = p->pRoomExNext) {
        D2DrlgMapStrc * pMap = MapOf(p);
        if (!pMap || !p->pRoom) {
            continue;
        }
        for (int i = 0; i < pMap->nPops && nPop < 0; ++i) {
            const D2DrlgCoordStrc c = pMap->pPosLocation[i];
            const D2DrlgCoordsStrc b = p->sCoords;
            const bool bHere = c.nPosX >= b.WorldPosition.x && c.nPosX < b.WorldPosition.x + b.WorldSize.x && c.nPosY >= b.WorldPosition.y
                && c.nPosY < b.WorldPosition.y + b.WorldSize.y;
            if (bHere && pMap->pPopsIndex[i] != 0 && PopIndexAt(pMap, 5 * c.nPosX, 5 * c.nPosY) == pMap->pPopsIndex[i]) {
                pRoomEx = p;
                nPop = i;
            }
        }
    }
    REQUIRE(pRoomEx != nullptr);
    D2DrlgMapStrc * pMap = MapOf(pRoomEx);
    const int nIndex = pMap->pPopsIndex[nPop];
    // The near rooms that share the map: UpdatePops works on theirs.
    std::vector<D2RoomExStrc *> tShare;
    for (int i = 0; i < pRoomEx->nDrlgRoomsExNearCount; ++i) {
        D2RoomExStrc * pNear = pRoomEx->ppDrlgRoomsExNear[i];
        if (MapOf(pNear) == pMap && pNear->pRoom) {
            tShare.push_back(pNear);
        }
    }
    REQUIRE(!tShare.empty());
    for (int j = 0; j < pMap->nPops; ++j) {
        CHECK(pMap->pPopsOrientation[j] == 0);
    }

    // Stepping under the pop: its index's pops take a deadline, the rest stay 0, and their roof
    // tiles start fading out (alpha 255 to 0) while the 0x200 tiles are shown.
    const int nX = 5 * pMap->pPosLocation[nPop].nPosX;
    const int nY = 5 * pMap->pPosLocation[nPop].nPosY;
    Dun::UpdatePops(pRoomEx->pRoom, nX, nY, FALSE);
    for (int j = 0; j < pMap->nPops; ++j) {
        CAPTURE(j);
        CHECK((pMap->pPopsOrientation[j] != 0) == (pMap->pPopsIndex[j] == nIndex));
    }
    int nFading = 0;
    for (size_t r = 0; r < tShare.size(); ++r) {
        D2DrlgRoomTilesStrc * t = &tShare[r]->pRoomTiles->sRoomTiles;
        for (int k = 0; k < t->nWallTilesCount; ++k) {
            D2DrlgTileDataStrc * w = &t->pWallTiles[k];
            for (int j = 0; j < pMap->nPops; ++j) {
                if (pMap->pPopsIndex[j] != nIndex || !InPopBox(tShare[r], w, pMap->pPosLocation[j])) {
                    continue;
                }
                if (w->nFlags & 0x200) {
                    CHECK((w->nTransitionFlags & 4) == 0);
                    CHECK((w->nFlags & 8) == 0);
                } else if (!(w->nFlags & 0x100) && D2CMP::DUNGEON::Dungeon::GetIndex(w->pTileLibraryEntry) == pMap->pPopsSubIndex[j]) {
                    ++nFading;
                    CHECK((w->nTransitionFlags & 2) != 0);
                    const int nStart = w->nAlphaStart;
                    const int nEnd = w->nAlphaEnd;
                    CHECK(nStart == 255);
                    CHECK(nEnd == 0);
                }
            }
        }
    }
    CHECK(nFading > 0);

    // Walking away (a point in no pop, index 0): the pop fades back in and its deadline clears.
    Dun::UpdatePops(pRoomEx->pRoom, -1000, -1000, FALSE);
    CHECK(pMap->pPopsOrientation[nPop] == 0);
    for (size_t r = 0; r < tShare.size(); ++r) {
        D2DrlgRoomTilesStrc * t = &tShare[r]->pRoomTiles->sRoomTiles;
        for (int k = 0; k < t->nWallTilesCount; ++k) {
            D2DrlgTileDataStrc * w = &t->pWallTiles[k];
            if (!InPopBox(tShare[r], w, pMap->pPosLocation[nPop]) || InOtherPop(tShare[r], w, pMap, nIndex)) {
                continue;
            }
            if (w->nFlags & 0x200) {
                CHECK((w->nTransitionFlags & 4) != 0);
            } else if (!(w->nFlags & 0x100) && D2CMP::DUNGEON::Dungeon::GetIndex(w->pTileLibraryEntry) == pMap->pPopsSubIndex[nPop]) {
                const int nStart = w->nAlphaStart;
                const int nEnd = w->nAlphaEnd;
                CHECK(nStart == 0);
                CHECK(nEnd == 255);
            }
        }
    }
}

TEST_CASE("d2common: a room ex lookup tries its hint, then the hint's near rooms, then the level") {
    ENGINE_TEST_REQUIRE_DATA();
    LocalAct tAct(kAct1, FALSE, 0x7777, nullptr, nullptr);
    D2DrlgStrc * pDrlg = tAct.Drlg();
    D2DrlgLevelStrc * pMoor = tAct.Level(LEVEL_BloodMoor);
    REQUIRE(pMoor != nullptr);
    D2RoomExStrc * pFirst = pMoor->pRoomExFirst;
    REQUIRE(pFirst != nullptr);
    tAct.Room(pFirst);
    REQUIRE(pFirst->nDrlgRoomsExNearCount > 0);
    const int nX = pFirst->sCoords.WorldPosition.x;
    const int nY = pFirst->sCoords.WorldPosition.y;
    CHECK(Drlg::GetRoomOfCoords(nX, nY, pDrlg, pFirst, nullptr) == pFirst);
    CHECK(Drlg::GetRoomOfCoords(nX, nY, pDrlg, nullptr, nullptr) == pFirst);
    CHECK(Drlg::GetRoomOfCoords(nX, nY, pDrlg, nullptr, pMoor) == pFirst);
    for (int i = 0; i < pFirst->nDrlgRoomsExNearCount; ++i) {
        D2RoomExStrc * pNear = pFirst->ppDrlgRoomsExNear[i];
        if (pNear == pFirst) {
            continue;
        }
        CAPTURE(i);
        const int nNX = pNear->sCoords.WorldPosition.x + pNear->sCoords.WorldSize.x - 1;
        const int nNY = pNear->sCoords.WorldPosition.y + pNear->sCoords.WorldSize.y - 1;
        CHECK(Drlg::GetRoomOfCoords(nNX, nNY, pDrlg, pFirst, nullptr) == pNear);
        // Without a hint the level is found from the coordinates.
        CHECK(Drlg::GetRoomOfCoords(nNX, nNY, pDrlg, nullptr, nullptr) == pNear);
    }
    // Unreferenced stubs of 1.14d: always 0.
    CHECK(Drlg::Unknown1(LEVEL_BloodMoor) == 0);
    CHECK(Drlg::Unknown3() == 0);
    CHECK(Dun::Unknown1(tAct.Room(pFirst)) == 0);
    CHECK(Dun::Unknown1(nullptr) == 0);
}

TEST_CASE("d2common: a room's shape against itself is 0 when its width or height is negative") {
    // DrlgRoomGetRoomShape compares the tile rect with itself: a negative width puts left past
    // left + width, a negative height top past top + height.
    D2RoomStrc tRoom;
    memset(&tRoom, 0, sizeof(tRoom));
    tRoom.sCoords.sTileRect.left = 40;
    tRoom.sCoords.sTileRect.top = 60;
    tRoom.sCoords.sTileRect.right = -1;
    tRoom.sCoords.sTileRect.bottom = 8;
    CHECK(Dun::DrlgRoomGetRoomShape(&tRoom, 0) == 0);
    tRoom.sCoords.sTileRect.right = 8;
    tRoom.sCoords.sTileRect.bottom = -1;
    CHECK(Dun::DrlgRoomGetRoomShape(&tRoom, 0) == 0);
    tRoom.sCoords.sTileRect.bottom = 0;
    tRoom.sCoords.sTileRect.right = 0;
    // Width 0 is tested before height 0.
    CHECK(Dun::DrlgRoomGetRoomShape(&tRoom, 0) == 1);
}

TEST_CASE("d2common: every room of Acts II to V builds inside its tile rect and in its level") {
    ENGINE_TEST_REQUIRE_DATA();
    // levels.txt rows by act: Act II 40..74, Act III 75..102, Act IV 103..108, Act V 109..136.
    const int aFirst[5] = {1, 40, 75, 103, 109};
    const int aLast[5] = {39, 74, 102, 108, 136};
    for (int nAct = kAct2; nAct < (int)_countof(aFirst); ++nAct) {
        CAPTURE(nAct);
        LocalAct tAct(nAct, FALSE, 0x600d + nAct, nullptr, nullptr);
        for (int nLevel = aFirst[nAct]; nLevel <= aLast[nAct]; ++nLevel) {
            CAPTURE(nLevel);
            D2DrlgLevelStrc * pLevel = tAct.Level(nLevel);
            REQUIRE(pLevel != nullptr);
            const D2DrlgCoordsStrc tBox = pLevel->sCoordinatesAndSize;
            int nRooms = 0;
            for (D2RoomExStrc * p = pLevel->pRoomExFirst; p; p = p->pRoomExNext) {
                ++nRooms;
                D2RoomStrc * pRoom = tAct.Room(p);
                REQUIRE(pRoom != nullptr);
                CHECK(pRoom->pRoomEx == p);
                CHECK(Dun::DrlgRoomGetLevelIdFromRoom(pRoom) == (eD2LevelId)nLevel);
                const D2DrlgCoordsStrc c = p->sCoords;
                const RECT r = pRoom->sCoords.sTileRect;
                CHECK(r.left == c.WorldPosition.x);
                CHECK(r.top == c.WorldPosition.y);
                CHECK(r.right == c.WorldSize.x);
                CHECK(r.bottom == c.WorldSize.y);
                CHECK(c.WorldPosition.x >= tBox.WorldPosition.x);
                CHECK(c.WorldPosition.y >= tBox.WorldPosition.y);
                CHECK(c.WorldPosition.x + c.WorldSize.x <= tBox.WorldPosition.x + tBox.WorldSize.x);
                CHECK(c.WorldPosition.y + c.WorldSize.y <= tBox.WorldPosition.y + tBox.WorldSize.y);
                // Tiles sit on the room's (W + 1) x (H + 1) corner grid.
                REQUIRE(p->pRoomTiles != nullptr);
                const D2DrlgRoomTilesStrc * t = &p->pRoomTiles->sRoomTiles;
                bool bInside = true;
                for (int i = 0; i < t->nWallTilesCount; ++i) {
                    bInside = bInside && t->pWallTiles[i].nPosX >= 0 && t->pWallTiles[i].nPosX <= c.WorldSize.x && t->pWallTiles[i].nPosY >= 0
                        && t->pWallTiles[i].nPosY <= c.WorldSize.y;
                }
                for (int i = 0; i < t->nFloorTilesCount; ++i) {
                    bInside = bInside && t->pFloorTiles[i].nPosX >= 0 && t->pFloorTiles[i].nPosX <= c.WorldSize.x && t->pFloorTiles[i].nPosY >= 0
                        && t->pFloorTiles[i].nPosY <= c.WorldSize.y;
                }
                CHECK(bInside);
            }
            CHECK(nRooms == pLevel->nRoomExCount);
            CHECK(nRooms > 0);
        }
    }
}

TEST_CASE("d2common: the ds1 tile type table maps 1.14d's layer types and orientations") {
    namespace Anim = D2Common::Drlg::DrlgAnim;
    // gaDs1TileTypeConversion (DrlgAnim.cpp, 42 entries): MapTileType reads it from the start,
    // GetOrientationFromIndex from entry 26.
    const int aType[26] = {0, 1, 2, 1, 2, 3, 3, 5, 5, 6, 6, 7, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 20, 0};
    for (int i = 0; i < (int)_countof(aType); ++i) {
        CAPTURE(i);
        CHECK(Anim::MapTileType(i) == aType[i]);
    }
    const int aOrient[16] = {0, 1, 2, 5, 5, 7, 9, 11, 13, 14, 15, 16, 17, 18, 19, 20};
    for (int i = 0; i < (int)_countof(aOrient); ++i) {
        CAPTURE(i);
        CHECK(Anim::GetOrientationFromIndex(i) == aOrient[i]);
        CHECK(Anim::GetOrientationFromIndex(i) == Anim::MapTileType(i + 26));
    }
}

TEST_CASE("d2common: the drlg coordinate transforms between screen, iso and tile space") {
    namespace Tf = D2Common::Drlg::Transform;
    // CoordsScreenToWorldTile: x' = (2y + x) / 160, y' = (2y - x) / 160, truncated toward 0.
    int32_t nX = 160;
    int32_t nY = 80;
    Tf::CoordsScreenToWorldTile(&nX, &nY);
    CHECK(nX == 2);
    CHECK(nY == 0);
    nX = -160;
    nY = 80;
    Tf::CoordsScreenToWorldTile(&nX, &nY);
    CHECK(nX == 0);
    CHECK(nY == 2);
    nX = 100;
    nY = 10;
    Tf::CoordsScreenToWorldTile(&nX, &nY);
    CHECK(nX == 0);
    CHECK(nY == 0);
    // OrthToIsoCoordsDiv160 / Div32: the same sums, divided, one less when negative (so an exact
    // negative multiple lands one past the floor).
    Tf::OrthToIsoCoordsDiv160(160, 80, &nX, &nY);
    CHECK(nX == 2);
    CHECK(nY == 0);
    Tf::OrthToIsoCoordsDiv160(-160, 0, &nX, &nY);
    CHECK(nX == -2);
    CHECK(nY == 1);
    Tf::OrthToIsoCoordsDiv160(-10, 0, &nX, &nY);
    CHECK(nX == -1);
    CHECK(nY == 0);
    Tf::OrthToIsoCoordsDiv32(32, 16, &nX, &nY);
    CHECK(nX == 2);
    CHECK(nY == 0);
    Tf::OrthToIsoCoordsDiv32(-1, 0, &nX, &nY);
    CHECK(nX == -1);
    CHECK(nY == 0);
    Tf::OrthToIsoCoordsDiv32(0, -16, &nX, &nY);
    CHECK(nX == -2);
    CHECK(nY == -2);
    // ScreenToWorldShift5: the sums shifted right by 5 (rounding toward minus infinity).
    nX = 32;
    nY = 16;
    Tf::ScreenToWorldShift5(&nX, &nY);
    CHECK(nX == 2);
    CHECK(nY == 0);
    nX = -1;
    nY = 0;
    Tf::ScreenToWorldShift5(&nX, &nY);
    CHECK(nX == -1);
    CHECK(nY == 0);
    // SizeMapToScreen: x = (w - h) * 16 - 16, y = (w + h) * 8 + 16.
    Tf::SizeMapToScreen(3, 1, &nX, &nY);
    CHECK(nX == 16);
    CHECK(nY == 48);
    Tf::SizeMapToScreen(0, 0, &nX, &nY);
    CHECK(nX == -16);
    CHECK(nY == 16);
    // Five subtiles a tile; back again one less for a negative size.
    Tf::SizeRoomToWorld(3, -2, &nX, &nY);
    CHECK(nX == 15);
    CHECK(nY == -10);
    Tf::SizeWorldToRoom(12, -5, &nX, &nY);
    CHECK(nX == 2);
    CHECK(nY == -2);
    Tf::SizeWorldToRoom(-3, 7, &nX, &nY);
    CHECK(nX == -1);
    CHECK(nY == 1);
    for (int i = 0; i < 40; ++i) {
        Tf::SizeRoomToWorld(i, i + 1, &nX, &nY);
        int32_t nBackX = 0;
        int32_t nBackY = 0;
        Tf::SizeWorldToRoom(nX, nY, &nBackX, &nBackY);
        CHECK(nBackX == i);
        CHECK(nBackY == i + 1);
    }
}

TEST_CASE("d2common: drlg grid flag operations by table index, borders and copies") {
    namespace Grid = D2Common::Drlg::DrlgGrid;
    // apFlagOperations: 0 or, 1 and, 2 xor, 3 overwrite, 4 overwrite if zero, 5 and-not.
    constexpr int kW = 5;
    constexpr int kH = 4;
    int aCells[kW * kH];
    int aRows[kH];
    D2DrlgGridStrc tGrid;
    memset(&tGrid, 0, sizeof(tGrid));
    Grid::FillGrid(&tGrid, kW, kH, aCells, aRows);
    CHECK(Grid::IsGridValid(&tGrid) == 1);
    CHECK(Grid::IsPointInsideGridArea(&tGrid, kW - 1, kH - 1) == 1);
    CHECK(Grid::IsPointInsideGridArea(&tGrid, kW, 0) == 0);
    CHECK(Grid::IsPointInsideGridArea(&tGrid, 0, -1) == 0);
    Grid::AlterAllGridFlags(&tGrid, 0x0c, 3);
    Grid::AlterAllGridFlags(&tGrid, 0x03, 0);
    CHECK(Grid::GetGridFlags(&tGrid, 2, 2) == 0x0f);
    Grid::AlterAllGridFlags(&tGrid, 0x06, 1);
    CHECK(Grid::GetGridFlags(&tGrid, 4, 3) == 0x06);
    Grid::AlterAllGridFlags(&tGrid, 0x05, 2);
    CHECK(Grid::GetGridFlags(&tGrid, 0, 0) == 0x03);
    Grid::AlterAllGridFlags(&tGrid, 0x01, 5);
    CHECK(Grid::GetGridFlags(&tGrid, 1, 1) == 0x02);
    // Overwrite-if-zero leaves set cells alone.
    D2DrlgCoordStrc tCell;
    memset(&tCell, 0, sizeof(tCell));
    tCell.nPosX = 3;
    tCell.nPosY = 1;
    Grid::ApplyFlagOperation(&tGrid, &tCell, 0, 3);
    Grid::AlterAllGridFlags(&tGrid, 0x40, 4);
    CHECK(Grid::GetGridFlags(&tGrid, 3, 1) == 0x40);
    CHECK(Grid::GetGridFlags(&tGrid, 2, 1) == 0x02);
    // The border pass: the bottom row but its last cell, then the whole right column.
    Grid::AlterAllGridFlags(&tGrid, 0, 3);
    Grid::ApplyFlagToBorderCells(&tGrid, 0x100, 0);
    int nMarked = 0;
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            const bool bBorder = y == kH - 1 || x == kW - 1;
            CHECK((Grid::GetGridFlags(&tGrid, x, y) == 0x100) == bBorder);
            nMarked += Grid::GetGridFlags(&tGrid, x, y) != 0;
        }
    }
    CHECK(nMarked == kW + kH - 1);
    // A copy of the whole cell array; a sub-grid view over it with its own row offsets.
    int aCopy[kW * kH];
    int aCopyRows[kH];
    D2DrlgGridStrc tCopy;
    memset(&tCopy, 0, sizeof(tCopy));
    Grid::FillGrid(&tCopy, kW, kH, aCopy, aCopyRows);
    Grid::CopyGridCellFlags(&tCopy, &tGrid);
    CHECK(memcmp(aCopy, aCells, sizeof(aCells)) == 0);
    D2DrlgGridStrc tView;
    memset(&tView, 0, sizeof(tView));
    Grid::AllocGrid(nullptr, &tView, (eD2GridCellFlags *)aCells, kW, kH);
    CHECK(tView.bIsSubGrid == 1);
    CHECK(Grid::GetGridFlags(&tView, kW - 1, 0) == 0x100);
    CHECK(Grid::GetGridFlags(&tView, 0, 0) == 0);
    Grid::FreeGrid(nullptr, &tView);
    CHECK(tView.pCellsFlags == nullptr);
    CHECK(Grid::IsGridValid(&tView) == 0);
    CHECK(Grid::IsGridValid(nullptr) == 0);
    // The reset variants clear both pointers.
    void (__fastcall * const aResets[])(D2DrlgGridStrc *) = {Grid::ResetGrid, Grid::ResetGrid2, Grid::ResetGrid3, Grid::ResetGrid4, Grid::ResetGrid5,
        Grid::ResetGrid6, Grid::ResetGrid7, Grid::ResetGrid8, Grid::ResetGrid9, Grid::ResetGrid10, Grid::ResetGrid11, Grid::ResetGrid12,
        Grid::ResetGrid13, Grid::ResetGrid14, Grid::ResetGrid15, Grid::ResetGrid16, Grid::ResetGrid17, Grid::ResetGrid18};
    for (int i = 0; i < (int)_countof(aResets); ++i) {
        CAPTURE(i);
        D2DrlgGridStrc t = tGrid;
        aResets[i](&t);
        CHECK(t.pCellsFlags == nullptr);
        CHECK(t.pCellsRowOffsets == nullptr);
        CHECK(t.nWidth == kW);
    }
}
