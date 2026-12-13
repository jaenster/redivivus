// Redivivus' own code, not recovered from any Blizzard binary.
//
// Drlg/Drlg.cpp, Drlg/Preset.cpp and Drlg/RoomTile.cpp on acts of the case's own (Dungeon::AllocAct
// with no game, freed before the case ends): the level lookups that allocate or lay out a level on
// demand (room counts, room-by-coordinates, the vis levels' active counts), the DS1 file cache and
// the preset getters, and the roof tile compaction RoomTile::CompactTileDataArray does.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/DataTbls/LvlTbls.h"
#include "Source/D2Common/Drlg/D2DrlgActStrc.h"
#include "Source/D2Common/Drlg/D2DrlgActWarpsInfoStrc.h"
#include "Source/D2Common/Drlg/D2DrlgLevelStrc.h"
#include "Source/D2Common/Drlg/D2DrlgMapStrc.h"
#include "Source/D2Common/Drlg/D2DrlgStrc.h"
#include "Source/D2Common/Drlg/D2DrlgTileDataStrc.h"
#include "Source/D2Common/Drlg/D2DrlgTileGridStrc.h"
#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Common/Drlg/DrlgRoom.h"
#include "Source/D2Common/Drlg/Preset.h"
#include "Source/D2Common/Drlg/RoomTile.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <vector>

namespace D2Common::Drlg::Preset {
D2DrlgFileCacheNodeStrc * DRLGPRESET_GetFileCacheHead();
}

namespace c6drlg {

namespace Dun = D2Common::DUNGEON::Dungeon;
namespace Drlg = D2Common::Drlg;

struct Act {
    D2DrlgActStrc * p;
    Act(int nAct, BOOL bClient, int32_t nSeed) {
        p = Dun::AllocAct((BYTE)nAct, nSeed, bClient, nullptr, 0, nullptr, Dun::GetTownLevelIdFromActNo((uint8_t)nAct), nullptr, nullptr);
    }
    ~Act() { Dun::FreeAct(p); }
    D2DrlgStrc * Drlg() const { return p->pDrlg; }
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
};

// The level if the act has allocated it, without allocating it.
D2DrlgLevelStrc * Find(D2DrlgStrc * pDrlg, int nLevel) {
    for (D2DrlgLevelStrc * p = pDrlg->pLevel; p; p = p->pLevelNext) {
        if ((int)p->eD2LevelId == nLevel) {
            return p;
        }
    }
    return nullptr;
}

// Act I levels.txt rows 9..39 (caves, crypts, the monastery): none is placed with the outdoors.
int FirstUnallocated(D2DrlgStrc * pDrlg) {
    for (int n = 9; n <= 39; ++n) {
        if (!Find(pDrlg, n)) {
            return n;
        }
    }
    return -1;
}

bool Inside(const D2DrlgCoordsStrc & c, int nX, int nY) {
    return nX >= c.WorldPosition.x && nX < c.WorldPosition.x + c.WorldSize.x && nY >= c.WorldPosition.y
        && nY < c.WorldPosition.y + c.WorldSize.y;
}

}  // namespace c6drlg

using namespace c6drlg;

TEST_CASE("d2common: c6 drlg counting a level's rooms allocates it first, then counts its live rooms") {
    ENGINE_TEST_REQUIRE_DATA();
    Act tAct(0, TRUE, 0x3131);
    const int nLevel = FirstUnallocated(tAct.Drlg());
    REQUIRE(nLevel > 0);
    CAPTURE(nLevel);
    // 00642be0: a level the act has not allocated is allocated (no rooms yet) and counts 0.
    CHECK(Drlg::ActMiscCountLevelRooms(tAct.Drlg(), (eD2LevelId)nLevel) == 0);
    D2DrlgLevelStrc * pLevel = Find(tAct.Drlg(), nLevel);
    REQUIRE(pLevel != nullptr);
    CHECK(pLevel->pRoomExFirst == nullptr);
    CHECK(Drlg::GetLevelAndAlloc(tAct.Drlg(), nLevel) == pLevel);
    // Laid out, it counts the rooms without flag 0x800000.
    Drlg::InitLevel(pLevel);
    int nWant = 0;
    for (D2RoomExStrc * r = pLevel->pRoomExFirst; r; r = r->pRoomExNext) {
        nWant += ((uint32_t)r->eRoomExFlags & 0x800000u) == 0;
    }
    CHECK(nWant > 0);
    CHECK(Drlg::ActMiscCountLevelRooms(tAct.Drlg(), (eD2LevelId)nLevel) == nWant);
}

TEST_CASE("d2common: c6 drlg a level's active count reaches its vis levels, allocating them, and stops at 0") {
    ENGINE_TEST_REQUIRE_DATA();
    Act tAct(0, TRUE, 0x4141);
    D2DrlgStrc * pDrlg = tAct.Drlg();
    // A level with a vis level the act has not allocated.
    int nLevel = -1;
    for (int n = 9; n <= 39 && nLevel < 0; ++n) {
        const int * pVis = Drlg::DrlgRoom::GetVisArrayFromLevelId(pDrlg, (eD2LevelId)n);
        for (int i = 0; i < 8; ++i) {
            if (pVis[i] != LEVEL_None && !Find(pDrlg, pVis[i])) {
                nLevel = n;
            }
        }
    }
    REQUIRE(nLevel > 0);
    CAPTURE(nLevel);
    D2DrlgLevelStrc * pLevel = Drlg::GetLevelAndAlloc(pDrlg, nLevel);
    const int * pVis = Drlg::DrlgRoom::GetVisArrayFromLevelId(pDrlg, (eD2LevelId)nLevel);
    std::map<int, int> tBefore;
    for (int i = 0; i < 8; ++i) {
        if (pVis[i] != LEVEL_None) {
            D2DrlgLevelStrc * v = Find(pDrlg, pVis[i]);
            tBefore[pVis[i]] = v ? (int)v->nActiveCount : 0;
        }
    }
    const int nOwn = (int)pLevel->nActiveCount;
    // 00642f70: the level and each vis level gain nCount and 10 inactive frames; the sum is kept >= 0.
    Drlg::AddActiveCountToDrlgLevel(pLevel, 1);
    CHECK((int)pLevel->nActiveCount == nOwn + 1);
    CHECK(pLevel->dwInactiveFrames == 10);
    for (std::map<int, int>::iterator it = tBefore.begin(); it != tBefore.end(); ++it) {
        CAPTURE(it->first);
        D2DrlgLevelStrc * v = Find(pDrlg, it->first);
        REQUIRE(v != nullptr);
        CHECK((int)v->nActiveCount == it->second + 1);
        CHECK(v->dwInactiveFrames == 10);
    }
    Drlg::AddActiveCountToDrlgLevel(pLevel, -1);
    Drlg::AddActiveCountToDrlgLevel(pLevel, -1);
    CHECK((int)pLevel->nActiveCount == (nOwn > 0 ? nOwn - 1 : 0));
    for (std::map<int, int>::iterator it = tBefore.begin(); it != tBefore.end(); ++it) {
        CAPTURE(it->first);
        CHECK((int)Find(pDrlg, it->first)->nActiveCount == (it->second > 0 ? it->second - 1 : 0));
    }
}

TEST_CASE("d2common: c6 drlg a room by coordinates lays out a placed level that has no rooms yet") {
    ENGINE_TEST_REQUIRE_DATA();
    // A client act places the outdoor levels but lays none out.
    Act tAct(0, TRUE, 0x5151);
    D2DrlgLevelStrc * pPlains = Find(tAct.Drlg(), LEVEL_ColdPlains);
    REQUIRE(pPlains != nullptr);
    REQUIRE(pPlains->pRoomExFirst == nullptr);
    const D2DrlgCoordsStrc c = pPlains->sCoordinatesAndSize;
    const int nX = c.WorldPosition.x + c.WorldSize.x / 2;
    const int nY = c.WorldPosition.y + c.WorldSize.y / 2;
    // 00642c30: no hint room and no level: the level is found by its rect and laid out first.
    D2RoomExStrc * pRoomEx = Drlg::GetRoomOfCoords(nX, nY, tAct.Drlg(), nullptr, nullptr);
    CHECK(pPlains->pRoomExFirst != nullptr);
    REQUIRE(pRoomEx != nullptr);
    CHECK(pRoomEx->pLevel == pPlains);
    CHECK(Inside(pRoomEx->sCoords, nX, nY));
}

TEST_CASE("d2common: c6 drlg the DS1 cache holds a laid-out town's file and the preset getters read its map") {
    ENGINE_TEST_REQUIRE_DATA();
    namespace Preset = D2Common::Drlg::Preset;
    Act tAct(0, TRUE, 0x6161);
    D2DrlgLevelStrc * pTown = tAct.Level(LEVEL_RogueEncampment);
    REQUIRE(pTown != nullptr);
    REQUIRE(pTown->eDrlgType == DRLGTYPE_PresetArea);
    D2DrlgMapStrc * pMap = pTown->pDrlgLevelData.pDrlgLevelPresetData->pDrlgMap;
    REQUIRE(pMap != nullptr);
    REQUIRE(pMap->pDrlgFile != nullptr);
    Preset::PresetEnterCriticalSection();
    D2DrlgFileCacheNodeStrc * pFound = nullptr;
    for (D2DrlgFileCacheNodeStrc * n = Preset::DRLGPRESET_GetFileCacheHead(); n; n = n->pNext) {
        if (n->pDrlgFile == pMap->pDrlgFile) {
            pFound = n;
        }
    }
    Preset::PresetLeaveCriticalSection();
    REQUIRE(pFound != nullptr);
    CHECK(pFound->nRefCount >= 1);
    char szLower[260];
    size_t nLen = strlen(pFound->szName);
    REQUIRE(nLen > 4);
    for (size_t i = 0; i <= nLen; ++i) {
        szLower[i] = (char)tolower((unsigned char)pFound->szName[i]);
    }
    CHECK(strcmp(szLower + nLen - 4, ".ds1") == 0);
    // 00667420: the level's map's vertex list.
    CHECK(Preset::GetPresetMapVertices(pTown) == (D2DrlgVertexStrc *)pMap->pVertices);
    for (D2RoomExStrc * r = pTown->pRoomExFirst; r; r = r->pRoomExNext) {
        if (r->nPresetType == 2) {
            CHECK(Preset::GetPresetMazeGrid(r) == (D2DrlgGridStrc *)r->pRoomExData.pRoomExDataPreset->pMazeGrid);
        }
    }
    // An outdoor room's orientation grid cells.
    D2DrlgLevelStrc * pMoor = tAct.Level(LEVEL_BloodMoor);
    REQUIRE(pMoor != nullptr);
    int nOutdoor = 0;
    for (D2RoomExStrc * r = pMoor->pRoomExFirst; r; r = r->pRoomExNext) {
        if (r->nPresetType == 1) {
            ++nOutdoor;
            CHECK(Preset::GetOrientationGridCellFlags(r) == (eD2GridCellFlags *)r->pRoomExData.pRoomExDataOutdoorRoom->pOrientationGrid.pCellsFlags);
        }
    }
    CHECK(nOutdoor > 0);
}

TEST_CASE("d2common: c6 drlg compacting a room's roof tiles trims the array to the used count and relinks it") {
    ENGINE_TEST_REQUIRE_DATA();
    // A server Act II lays out Lut Gholein, whose roofs give rooms several roof tiles.
    Act tAct(1, FALSE, 0x7171);
    D2DrlgLevelStrc * pTown = tAct.Level(LEVEL_LutGholein);
    REQUIRE(pTown != nullptr);
    D2RoomExStrc * pPick = nullptr;
    for (D2RoomExStrc * r = pTown->pRoomExFirst; r && !pPick; r = r->pRoomExNext) {
        tAct.Load(r);
        D2DrlgTileGridStrc * g = r->pRoomTiles;
        if (g && g->nShadows >= 2 && !g->pAnimTiles && g->sRoomTiles.pRoofTiles) {
            pPick = r;
        }
    }
    REQUIRE(pPick != nullptr);
    D2DrlgTileGridStrc * g = pPick->pRoomTiles;
    const int n = g->nShadows;
    CHECK(g->sRoomTiles.nRoofTilesCount == n);
    std::vector<int> tX;
    std::vector<int> tY;
    for (int i = 0; i < n; ++i) {
        tX.push_back(g->sRoomTiles.pRoofTiles[i].nPosX);
        tY.push_back(g->sRoomTiles.pRoofTiles[i].nPosY);
    }
    // 0066e090: no more allocated than used: left alone.
    D2DrlgTileDataStrc * pSame = g->sRoomTiles.pRoofTiles;
    D2Common::Drlg::RoomTile::CompactTileDataArray(pPick);
    CHECK(g->sRoomTiles.pRoofTiles == pSame);
    CHECK(g->sRoomTiles.nRoofTilesCount == n);
    // More allocated than used: reallocated to the used count, each tile linked to the next.
    g->sRoomTiles.nRoofTilesCount = n + 5;
    D2Common::Drlg::RoomTile::CompactTileDataArray(pPick);
    CHECK(g->sRoomTiles.nRoofTilesCount == n);
    D2DrlgTileDataStrc * a = g->sRoomTiles.pRoofTiles;
    REQUIRE(a != nullptr);
    for (int i = 0; i < n; ++i) {
        CAPTURE(i);
        CHECK(a[i].nPosX == tX[i]);
        CHECK(a[i].nPosY == tY[i]);
        CHECK(a[i].pNext == (i + 1 < n ? &a[i + 1] : nullptr));
    }
    // None used: the array is freed and the pointer cleared.
    g->nShadows = 0;
    D2Common::Drlg::RoomTile::CompactTileDataArray(pPick);
    CHECK(g->sRoomTiles.pRoofTiles == nullptr);
    g->sRoomTiles.nRoofTilesCount = 0;
}

TEST_CASE("d2common: c6 drlg a level's warp record is made once from levels.txt and a known target is rewired in place") {
    ENGINE_TEST_REQUIRE_DATA();
    Act tAct(0, TRUE, 0x8181);
    D2DrlgActWarpsInfoStrc * pWarps = Drlg::AllocWarpsInfo(tAct.Drlg(), LEVEL_BloodMoor);
    REQUIRE(pWarps != nullptr);
    CHECK(pWarps->nLevelId == LEVEL_BloodMoor);
    CHECK(Drlg::AllocWarpsInfo(tAct.Drlg(), LEVEL_BloodMoor) == pWarps);
    // The Blood Moor's levels.txt Vis columns hold the Den of Evil; AllocWarpsInfo copies Vis and Warp.
    int nSlot = -1;
    for (int i = 0; i < 8; ++i) {
        if (pWarps->nTargetArea[i] == LEVEL_DenOfEvil && nSlot < 0) {
            nSlot = i;
        }
    }
    REQUIRE(nSlot >= 0);
    const int nOld = pWarps->nWarpId[nSlot];
    // 0014d5ce (mac): the first slot listing the target takes the new warp id, whatever slot is
    // asked for.
    CHECK(Drlg::SetWarpConnection(pWarps, LEVEL_DenOfEvil, 77, -1) == pWarps);
    CHECK(pWarps->nTargetArea[nSlot] == LEVEL_DenOfEvil);
    CHECK(pWarps->nWarpId[nSlot] == 77);
    const int nOther = (nSlot + 1) % 8;
    const int nOtherTarget = pWarps->nTargetArea[nOther];
    const int nOtherWarp = pWarps->nWarpId[nOther];
    CHECK(Drlg::SetWarpConnection(pWarps, LEVEL_DenOfEvil, nOld, nOther) == pWarps);
    CHECK(pWarps->nWarpId[nSlot] == nOld);
    CHECK((int)pWarps->nTargetArea[nOther] == nOtherTarget);
    CHECK(pWarps->nWarpId[nOther] == nOtherWarp);
}

TEST_CASE("d2common: c6 drlg storing a skill hit target leaves a unit that is not a player alone") {
    D2cTestUnit * t = D2cMakeUnit(UNIT_MONSTER, 5, 9);
    D2cTestUnit tBefore;
    memcpy(&tBefore, t, sizeof(tBefore));
    // 1.14d: the first test is the unit type against UNIT_PLAYER.
    Drlg::PlayerSetSkillHitFlagAndStoreTarget(&t->u, (eD2Skills)36, UNIT_MONSTER, 1234);
    CHECK(memcmp(&tBefore, t, sizeof(tBefore)) == 0);
    free(t);
}
