// Redivivus' own code, not recovered from any Blizzard binary.
//
// Act I levels of the shared game, loaded room by room (cases of redivivus_engine_test): the
// logical regions Drlg/DrlgLogic.cpp builds for LvlPrest rows with Logicals set (the Crypt), the
// single region of other rooms, the warp tiles between the Blood Moor and the Den of Evil and the
// Dungeon.cpp calls that follow them, the Burial Grounds' grave points, spawn locations, the room
// accessors of Dungeon/Dungeon.cpp, and the levels.txt getters of Drlg/Drlg.cpp. Every room a
// case loads is removed again by D2cScope; the level and spawn seeds it rolls are put back.
#include "Redivivus/Server/test/engine/d2common/d2common_world.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Source/D2Common/D2CoordStrc.h"
#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/DataTbls/LvlTbls.h"
#include "Source/D2Common/Drlg/D2DrlgLevelStrc.h"
#include "Source/D2Common/Drlg/D2DrlgMapStrc.h"
#include "Source/D2Common/Drlg/D2DrlgStrc.h"
#include "Source/D2Common/Drlg/D2DrlgTileDataStrc.h"
#include "Source/D2Common/Drlg/D2DrlgTileGridStrc.h"
#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Common/Drlg/DrlgLogic.h"
#include "Source/D2Common/Drlg/DrlgRoom.h"
#include "Source/D2Common/Drlg/Preset.h"
#include "Source/D2Common/Drlg/RoomTile.h"

#include <stdlib.h>
#include <string.h>

#include <map>
#include <vector>

namespace {

namespace Dun = D2Common::DUNGEON::Dungeon;
namespace Drlg = D2Common::Drlg;

D2DrlgActStrc * WorldAct() {
    return D2cGetWorld()->pRoom->pDrlgAct;
}

// The level, laid out if it was not yet (its layout comes from the act seed and its id).
D2DrlgLevelStrc * GetLevel(eD2LevelId eLevel) {
    D2DrlgLevelStrc * pLevel = Drlg::GetLevelAndAlloc(WorldAct()->pDrlg, eLevel);
    if (pLevel && !pLevel->pRoomExFirst) {
        Drlg::InitLevel(pLevel);
    }
    return pLevel;
}

// Loads a room of the act by its tile position, unless it is loaded.
void LoadRoomEx(D2RoomExStrc * p) {
    if (!p->pRoom) {
        Dun::DrlgRoomGetRoomFromActAndCoord(WorldAct(), p->sCoords.WorldPosition.x, p->sCoords.WorldPosition.y);
    }
}

// Loads the rooms of the level that pPick accepts (all when null) and returns every loaded room
// of the level, the ones loaded before included. D2cScope removes the ones loaded here.
std::vector<D2RoomStrc *> LoadRooms(D2DrlgLevelStrc * pLevel, bool (*pPick)(D2RoomExStrc *)) {
    std::vector<D2RoomStrc *> t;
    for (D2RoomExStrc * p = pLevel->pRoomExFirst; p; p = p->pRoomExNext) {
        if (!pPick || pPick(p)) {
            LoadRoomEx(p);
        }
        if (p->pRoom) {
            t.push_back(p->pRoom);
        }
    }
    return t;
}

bool IsPresetRoom(D2RoomExStrc * p) {
    return p->nPresetType == 2;
}

D2LvlPrestTxt * PrestRow(D2RoomExStrc * p) {
    if (p->nPresetType != 2 || !p->pRoomExData.pRoomExDataPreset || !p->pRoomExData.pRoomExDataPreset->pMap) {
        return nullptr;
    }
    return p->pRoomExData.pRoomExDataPreset->pMap->pTxtLevelPrest;
}

// The region of a room's logical grid that holds tile (nTX, nTY): the one whose box has it.
bool BoxHas(const RECT & r, int nTX, int nTY) {
    return nTX >= r.left && nTX < r.right && nTY >= r.top && nTY < r.bottom;
}

// Puts a level's seed back after a spawn search rolled it.
struct LevelSeedGuard {
    D2DrlgLevelStrc * pLevel;
    D2SeedStrc tSeed;
    explicit LevelSeedGuard(D2DrlgLevelStrc * p) : pLevel(p), tSeed(p->sSeed) {}
    ~LevelSeedGuard() { pLevel->sSeed = tSeed; }
};

}  // namespace

TEST_CASE("d2common: a crypt room's logical regions tile its grid and answer the lookups") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2DrlgLevelStrc * pLevel = GetLevel(LEVEL_Crypt);
    REQUIRE(pLevel != nullptr);
    const std::vector<D2RoomStrc *> tRooms = LoadRooms(pLevel, nullptr);
    REQUIRE(!tRooms.empty());
    const int nLast = pLevel->nLastRoomExCoordsIndex;
    int nLogical = 0;
    for (size_t r = 0; r < tRooms.size(); ++r) {
        CAPTURE(r);
        D2RoomStrc * pRoom = tRooms[r];
        D2RoomExStrc * pRoomEx = pRoom->pRoomEx;
        D2LvlPrestTxt * pRow = PrestRow(pRoomEx);
        // The Crypt is a maze of LvlPrest rooms.
        REQUIRE(pRow != nullptr);
        D2DrlgCoordListStrc * pList = pRoomEx->pDrlgCoordList;
        REQUIRE(pList != nullptr);
        // InitPresetRoom builds logical regions (flag 2) for a row with Logicals, else one
        // region (flag 1).
        const int nFlags = pList->eFlags;
        CHECK(nFlags == (pRow->Logicals ? 2 : 1));
        if (!pRow->Logicals) {
            continue;
        }
        ++nLogical;
        const int nX0 = pRoomEx->sCoords.WorldPosition.x;
        const int nY0 = pRoomEx->sCoords.WorldPosition.y;
        const int nW = pRoomEx->sCoords.WorldSize.x;
        const int nH = pRoomEx->sCoords.WorldSize.y;
        // The regions cover the (W+1) x (H+1) grid once: the list ends in the zeroed array.
        std::vector<int> tCover((size_t)(nW + 1) * (nH + 1), 0);
        int nArea = 0;
        int nRegions = 0;
        for (D2RoomCoordListStrc * c = Drlg::DrlgLogic::GetCoordList(pRoomEx); c; c = c->pNext) {
            const RECT b = c->pBox;
            if (b.right <= b.left || b.bottom <= b.top) {
                continue;
            }
            ++nRegions;
            CHECK(b.left >= nX0);
            CHECK(b.top >= nY0);
            CHECK(b.right <= nX0 + nW + 1);
            CHECK(b.bottom <= nY0 + nH + 1);
            nArea += (b.right - b.left) * (b.bottom - b.top);
            for (int y = b.top; y < b.bottom; ++y) {
                for (int x = b.left; x < b.right; ++x) {
                    if (x >= nX0 && x <= nX0 + nW && y >= nY0 && y <= nY0 + nH) {
                        ++tCover[(size_t)(y - nY0) * (nW + 1) + (x - nX0)];
                    }
                }
            }
            // The rect is the box cut at the room's far edges, or empty when it starts there.
            const RECT t = c->pRect;
            if (b.left >= nX0 + nW || b.top >= nY0 + nH) {
                CHECK(t.left == 0);
                CHECK(t.right == 0);
            } else {
                CHECK(t.left == b.left);
                CHECK(t.top == b.top);
                CHECK(t.right == (b.right < nX0 + nW ? b.right : nX0 + nW));
                CHECK(t.bottom == (b.bottom < nY0 + nH ? b.bottom : nY0 + nH));
            }
            // Indices come from the level's running counter, past 0.
            CHECK(c->nIndex > 0);
            CHECK(c->nIndex < nLast);
        }
        CHECK(nRegions >= 1);
        CHECK(nArea == (nW + 1) * (nH + 1));
        bool bOnce = true;
        for (size_t i = 0; i < tCover.size(); ++i) {
            bOnce = bOnce && tCover[i] == 1;
        }
        CHECK(bOnce);
        CHECK(Dun::GetCoordList(pRoom) == Drlg::DrlgLogic::GetCoordList(pRoomEx));
        // A subtile looks up the region of its tile (subtile / 5), in every form.
        for (int ty = 0; ty < nH; ++ty) {
            for (int tx = 0; tx < nW; ++tx) {
                const int nSX = (nX0 + tx) * 5 + 2;
                const int nSY = (nY0 + ty) * 5 + 2;
                D2RoomCoordListStrc * c = Drlg::DrlgLogic::GetCoordListFromSubtilePos(pRoomEx, nSX, nSY);
                REQUIRE(c != nullptr);
                const RECT b = c->pBox;
                CHECK(BoxHas(b, nX0 + tx, nY0 + ty));
                CHECK(Dun::DrlgRoomGetCoordListFromSubtilePos(pRoom, nSX, nSY) == c);
                const int nIndex = c->nIndex;
                CHECK(Drlg::DrlgLogic::GetGridIndex(pRoomEx, nSX, nSY) == nIndex);
                CHECK(Dun::GetGridIndex(pRoom, nSX, nSY) == nIndex);
            }
        }
        // FillTileGridFlags gave each wall tile the region of its tile.
        D2DrlgRoomTilesStrc * pTiles = &pRoomEx->pRoomTiles->sRoomTiles;
        for (int i = 0; i < pTiles->nWallTilesCount; ++i) {
            D2DrlgTileDataStrc * w = &pTiles->pWallTiles[i];
            if (w->nPosX < 0 || w->nPosY < 0 || w->nPosX > nW || w->nPosY > nH) {
                continue;
            }
            REQUIRE(w->pRoomCoordList != nullptr);
            CHECK(BoxHas(w->pRoomCoordList->pBox, nX0 + w->nPosX, nY0 + w->nPosY));
        }
    }
    // lvlprest.txt flags Logicals on the Act 1 crypt rooms.
    CHECK(nLogical > 0);
}

TEST_CASE("d2common: a room without logicals is one region of index 1 covering the room") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2DrlgLevelStrc * pLevel = GetLevel(LEVEL_DenOfEvil);
    REQUIRE(pLevel != nullptr);
    const std::vector<D2RoomStrc *> tRooms = LoadRooms(pLevel, nullptr);
    REQUIRE(!tRooms.empty());
    for (size_t r = 0; r < tRooms.size(); ++r) {
        CAPTURE(r);
        D2RoomExStrc * pRoomEx = tRooms[r]->pRoomEx;
        D2LvlPrestTxt * pRow = PrestRow(pRoomEx);
        if (pRow && pRow->Logicals) {
            continue;
        }
        D2DrlgCoordListStrc * pList = pRoomEx->pDrlgCoordList;
        REQUIRE(pList != nullptr);
        const int nFlags = pList->eFlags;
        const int nSize = pList->nListSize;
        CHECK(nFlags == 1);
        CHECK(nSize == 1);
        // AllocDrlgCoordList: index 1, box and rect the room's tile rect.
        D2RoomCoordListStrc * c = Drlg::DrlgLogic::GetCoordList(pRoomEx);
        REQUIRE(c != nullptr);
        CHECK(c->nIndex == 1);
        const RECT b = c->pBox;
        const int nRoomX = pRoomEx->sCoords.WorldPosition.x;
        const int nRoomY = pRoomEx->sCoords.WorldPosition.y;
        CHECK(b.left == nRoomX);
        CHECK(b.top == nRoomY);
        CHECK(b.right == pRoomEx->sCoords.WorldPosition.x + pRoomEx->sCoords.WorldSize.x);
        CHECK(b.bottom == pRoomEx->sCoords.WorldPosition.y + pRoomEx->sCoords.WorldSize.y);
        // Every position gives that region, whatever it is.
        CHECK(Drlg::DrlgLogic::GetCoordListFromSubtilePos(pRoomEx, 0, 0) == c);
        CHECK(Drlg::DrlgLogic::GetGridIndex(pRoomEx, -50, 12345) == 1);
        CHECK(Dun::GetCoordList(tRooms[r]) == c);
    }
}

TEST_CASE("d2common: the Blood Moor's cave warp leads to the Den of Evil and back") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2DrlgLevelStrc * pMoor = GetLevel(LEVEL_BloodMoor);
    REQUIRE(pMoor != nullptr);
    const std::vector<D2RoomStrc *> tRooms = LoadRooms(pMoor, IsPresetRoom);
    // The room whose warp node leads into the Den of Evil.
    D2RoomStrc * pRoom = nullptr;
    D2DrlgRoomExRoomTileNodeStrc * pNode = nullptr;
    for (size_t r = 0; r < tRooms.size() && !pNode; ++r) {
        for (D2DrlgRoomExRoomTileNodeStrc * n = tRooms[r]->pRoomEx->pRoomTileNodes; n; n = n->pRoomTileNext) {
            if (n->pRoomEx && n->pRoomEx->pLevel->eD2LevelId == LEVEL_DenOfEvil) {
                pRoom = tRooms[r];
                pNode = n;
                break;
            }
        }
    }
    REQUIRE(pNode != nullptr);
    const int nWarpId = pNode->pLvlWarpTxt->Id;
    CHECK(pNode->bEnabled == 1);
    // levels.txt: the Den of Evil is one of the Blood Moor's Vis columns, its Warp column is the
    // node's lvlwarp id and the room carries that column's vis bit (0x10 << column).
    D2LevelDefsTxt * pDefs = D2Common::DATATBLS::LvlTbls::LevelDefsGetLine(LEVEL_BloodMoor);
    int nColumn = -1;
    for (int i = 0; i < (int)_countof(pDefs->Vis); ++i) {
        if (pDefs->Vis[i] == LEVEL_DenOfEvil) {
            nColumn = i;
        }
    }
    REQUIRE(nColumn >= 0);
    CHECK(pDefs->Warp[nColumn] == nWarpId);
    CHECK((pRoom->pRoomEx->eRoomExFlags & (0x10 << nColumn)) != 0);

    // The destination is the Den's room that links back; its node names the Blood Moor's warp.
    // Its warp nodes exist once it is loaded (GetWarpDestinationRoom needs them, and
    // TakeStairsInternal halts without them).
    LoadRoomEx(pNode->pRoomEx);
    REQUIRE(pNode->pRoomEx->pRoomTileNodes != nullptr);
    int nBackId = -1;
    D2LvlWarpTxt * pBack = nullptr;
    D2RoomStrc * pDest = Drlg::DrlgRoom::GetWarpDestinationRoom(pRoom->pRoomEx, (eD2LevelId)nWarpId, &nBackId, &pBack);
    REQUIRE(pDest != nullptr);
    CHECK(pDest->pRoomEx == pNode->pRoomEx);
    REQUIRE(pBack != nullptr);
    CHECK(pBack->Id == nBackId);
    D2LevelDefsTxt * pDenDefs = D2Common::DATATBLS::LvlTbls::LevelDefsGetLine(LEVEL_DenOfEvil);
    bool bBackColumn = false;
    for (int i = 0; i < (int)_countof(pDenDefs->Vis); ++i) {
        bBackColumn = bBackColumn || (pDenDefs->Vis[i] == LEVEL_BloodMoor && pDenDefs->Warp[i] == nBackId);
    }
    CHECK(bBackColumn);
    CHECK(Dun::GetWarpDestinationLevel(pRoom, (eD2LevelId)nWarpId) == LEVEL_DenOfEvil);
    CHECK(Dun::GetWarpDestinationLevel(pDest, (eD2LevelId)nBackId) == LEVEL_BloodMoor);
    CHECK(Dun::GetWarpDestinationLevel(nullptr, (eD2LevelId)nWarpId) == LEVEL_None);
    // A warp id the room has no node for leads nowhere.
    int nNone = -1;
    D2LvlWarpTxt * pNoneTxt = nullptr;
    CHECK(Drlg::DrlgRoom::GetWarpDestinationRoom(pRoom->pRoomEx, (eD2LevelId)0xfe, &nNone, &pNoneTxt) == nullptr);

    // TakeStairsInternal gives the warp record and the destination's warp unit of that class,
    // if one is spawned there.
    D2LvlWarpTxt * pStairsTxt = nullptr;
    D2UnitStrc * pWarp = Dun::TakeStairsInternal(pRoom, (eD2LevelId)nWarpId, &pStairsTxt);
    CHECK(pStairsTxt == pBack);
    if (pWarp) {
        CHECK(pWarp->eUnitType == UNIT_WARP);
        CHECK((int)pWarp->nClassId == nBackId);
    }

    // A warp unit of the node's class finds the record while the node is enabled.
    D2cTestUnit * pUnit = D2cMakeUnit(UNIT_WARP, nWarpId, 1);
    CHECK(Dun::GetLvlWarpTxtForWarpUnit(pRoom, &pUnit->u) == pNode->pLvlWarpTxt);
    Dun::DrlgRoomSetWarpTileSelect(pRoom, FALSE);
    CHECK(pNode->bEnabled == 0);
    CHECK(Dun::GetLvlWarpTxtForWarpUnit(pRoom, &pUnit->u) == nullptr);
    Dun::DrlgRoomSetWarpTileSelect(pRoom, TRUE);
    CHECK(pNode->bEnabled == 1);
    CHECK(Dun::GetLvlWarpTxtForWarpUnit(pRoom, &pUnit->u) == pNode->pLvlWarpTxt);
    pUnit->u.nClassId = (nWarpId + 1) & 0xff;
    CHECK(Dun::GetLvlWarpTxtForWarpUnit(pRoom, &pUnit->u) != pNode->pLvlWarpTxt);
    free(pUnit);
}

TEST_CASE("d2common: selecting a warp swaps the hidden bit between its two tile lists") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2DrlgLevelStrc * pMoor = GetLevel(LEVEL_BloodMoor);
    REQUIRE(pMoor != nullptr);
    const std::vector<D2RoomStrc *> tRooms = LoadRooms(pMoor, IsPresetRoom);
    D2RoomStrc * pRoom = nullptr;
    D2DrlgRoomExRoomTileNodeStrc * pNode = nullptr;
    for (size_t r = 0; r < tRooms.size() && !pNode; ++r) {
        for (D2DrlgRoomExRoomTileNodeStrc * n = tRooms[r]->pRoomEx->pRoomTileNodes; n; n = n->pRoomTileNext) {
            if (n->pTileListSetOnSelect && n->pTileListClearedOnSelect) {
                pRoom = tRooms[r];
                pNode = n;
                break;
            }
        }
    }
    REQUIRE(pNode != nullptr);
    // Every tile's flags, to put back at the end.
    std::map<D2DrlgTileDataStrc *, int> tSaved;
    for (D2DrlgTileDataStrc * t = pNode->pTileListSetOnSelect; t; t = t->pNext) {
        tSaved[t] = t->nFlags;
    }
    for (D2DrlgTileDataStrc * t = pNode->pTileListClearedOnSelect; t; t = t->pNext) {
        tSaved[t] = t->nFlags;
    }
    const eD2LevelId eWarp = (eD2LevelId)pNode->pLvlWarpTxt->Id;
    Dun::UpdateWarpRoomSelect(pRoom, eWarp);
    for (D2DrlgTileDataStrc * t = pNode->pTileListSetOnSelect; t; t = t->pNext) {
        CHECK((t->nFlags & 8) != 0);
    }
    for (D2DrlgTileDataStrc * t = pNode->pTileListClearedOnSelect; t; t = t->pNext) {
        CHECK((t->nFlags & 8) == 0);
    }
    Dun::UpdateWarpRoomDeselect(pRoom, eWarp);
    for (D2DrlgTileDataStrc * t = pNode->pTileListSetOnSelect; t; t = t->pNext) {
        CHECK((t->nFlags & 8) == 0);
    }
    for (D2DrlgTileDataStrc * t = pNode->pTileListClearedOnSelect; t; t = t->pNext) {
        CHECK((t->nFlags & 8) != 0);
    }
    // Only bit 8 moves; a warp id with no node changes nothing.
    for (std::map<D2DrlgTileDataStrc *, int>::iterator it = tSaved.begin(); it != tSaved.end(); ++it) {
        CHECK((it->first->nFlags & ~8) == (it->second & ~8));
    }
    std::map<D2DrlgTileDataStrc *, int> tNow;
    for (std::map<D2DrlgTileDataStrc *, int>::iterator it = tSaved.begin(); it != tSaved.end(); ++it) {
        tNow[it->first] = it->first->nFlags;
    }
    Dun::UpdateWarpRoomSelect(pRoom, (eD2LevelId)0xfe);
    Dun::UpdateWarpRoomDeselect(pRoom, (eD2LevelId)0xfe);
    for (std::map<D2DrlgTileDataStrc *, int>::iterator it = tNow.begin(); it != tNow.end(); ++it) {
        CHECK(it->first->nFlags == it->second);
    }
    for (std::map<D2DrlgTileDataStrc *, int>::iterator it = tSaved.begin(); it != tSaved.end(); ++it) {
        it->first->nFlags = it->second;
    }
}

TEST_CASE("d2common: every warp node of a crypt room matches the levels.txt vis and warp columns") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    const eD2LevelId aLevels[2] = {LEVEL_Crypt, LEVEL_BurialGrounds};
    int nNodes = 0;
    for (int l = 0; l < (int)_countof(aLevels); ++l) {
        CAPTURE(l);
        D2DrlgLevelStrc * pLevel = GetLevel(aLevels[l]);
        REQUIRE(pLevel != nullptr);
        D2LevelDefsTxt * pDefs = D2Common::DATATBLS::LvlTbls::LevelDefsGetLine(aLevels[l]);
        const std::vector<D2RoomStrc *> tRooms = LoadRooms(pLevel, IsPresetRoom);
        for (size_t r = 0; r < tRooms.size(); ++r) {
            D2RoomExStrc * p = tRooms[r]->pRoomEx;
            for (D2DrlgRoomExRoomTileNodeStrc * n = p->pRoomTileNodes; n; n = n->pRoomTileNext) {
                ++nNodes;
                REQUIRE(n->pRoomEx != nullptr);
                const int nDest = n->pRoomEx->pLevel->eD2LevelId;
                CAPTURE(nDest);
                bool bColumn = false;
                for (int i = 0; i < (int)_countof(pDefs->Vis); ++i) {
                    if (pDefs->Vis[i] == nDest && pDefs->Warp[i] == n->pLvlWarpTxt->Id) {
                        bColumn = true;
                        CHECK((p->eRoomExFlags & (0x10 << i)) != 0);
                    }
                }
                CHECK(bColumn);
                // The node on the other side, once that room is loaded, points back at this room.
                LoadRoomEx(n->pRoomEx);
                bool bBack = false;
                for (D2DrlgRoomExRoomTileNodeStrc * m = n->pRoomEx->pRoomTileNodes; m; m = m->pRoomTileNext) {
                    bBack = bBack || m->pRoomEx == p;
                }
                CHECK(bBack);
            }
        }
    }
    // The Crypt and the Mausoleum open off the Burial Grounds, which opens off the Cold Plains.
    CHECK(nNodes >= 3);
}

TEST_CASE("d2common: the Burial Grounds' grave points lie in their rooms") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2DrlgLevelStrc * pLevel = GetLevel(LEVEL_BurialGrounds);
    REQUIRE(pLevel != nullptr);
    const std::vector<D2RoomStrc *> tRooms = LoadRooms(pLevel, nullptr);
    REQUIRE(!tRooms.empty());
    int nPreset = 0;
    for (size_t r = 0; r < tRooms.size(); ++r) {
        CAPTURE(r);
        D2RoomStrc * pRoom = tRooms[r];
        D2CoordStrc * pPoints = (D2CoordStrc *)&nPreset;
        int nPoints = -1;
        Dun::GetTombStoneTileCoords(pRoom, &pPoints, &nPoints);
        if (pRoom->pRoomEx->nPresetType != 2) {
            // Outdoor rooms have none.
            CHECK(pPoints == nullptr);
            CHECK(nPoints == 0);
            continue;
        }
        ++nPreset;
        // sAllocRoomExDataWorldPointsBurialGrounds keeps at most six, two subtiles into the
        // tile of each grave.
        CHECK(nPoints >= 0);
        CHECK(nPoints <= 6);
        CHECK(pPoints != nullptr);
        for (int i = 0; i < nPoints; ++i) {
            CAPTURE(i);
            const int nX = pPoints[i].nX;
            const int nY = pPoints[i].nY;
            CHECK(D2cInside(pRoom, nX, nY));
            CHECK((nX - pRoom->sCoords.dwXStart) % 5 == 2);
            CHECK((nY - pRoom->sCoords.dwYStart) % 5 == 2);
        }
    }
    CHECK(nPreset > 0);
}

TEST_CASE("d2common: loaded rooms report their rects and minimap corners and their table colour and file") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    const eD2LevelId aLevels[3] = {LEVEL_Crypt, LEVEL_DenOfEvil, LEVEL_BurialGrounds};
    for (int l = 0; l < (int)_countof(aLevels); ++l) {
        CAPTURE(l);
        D2DrlgLevelStrc * pLevel = GetLevel(aLevels[l]);
        REQUIRE(pLevel != nullptr);
        const D2DrlgCoordsStrc tLevelBox = pLevel->sCoordinatesAndSize;
        D2LevelDefsTxt * pDefs = D2Common::DATATBLS::LvlTbls::LevelDefsGetLine(aLevels[l]);
        const std::vector<D2RoomStrc *> tRooms = LoadRooms(pLevel, nullptr);
        REQUIRE(!tRooms.empty());
        for (size_t r = 0; r < tRooms.size(); ++r) {
            CAPTURE(r);
            D2RoomStrc * pRoom = tRooms[r];
            D2RoomExStrc * pRoomEx = pRoom->pRoomEx;
            const RECT tTile = pRoom->sCoords.sTileRect;
            // The room lies in its level's box.
            CHECK(tTile.left >= tLevelBox.WorldPosition.x);
            CHECK(tTile.top >= tLevelBox.WorldPosition.y);
            CHECK(tTile.left + tTile.right <= tLevelBox.WorldPosition.x + tLevelBox.WorldSize.x);
            CHECK(tTile.top + tTile.bottom <= tLevelBox.WorldPosition.y + tLevelBox.WorldSize.y);
            RECT tSub;
            Dun::GetSubtileRect(pRoom, &tSub);
            CHECK(tSub.left == tTile.left * 5);
            CHECK(tSub.top == tTile.top * 5);
            CHECK(tSub.right == (tTile.left + tTile.right) * 5);
            CHECK(tSub.bottom == (tTile.top + tTile.bottom) * 5);
            // Transform::SizeMiniMapToScreen: x = (w - h) * 80 - 80, y = (w + h) * 40 + 80, of the
            // corners (left, top + height), (left, top), (left + width, top) and the far one.
            int32_t aRect[4] = {0, 0, 0, 0};
            int32_t * pEnd = Dun::DrlgRoomGetMinimapRect(pRoom, aRect);
            CHECK(pEnd == aRect + 2);
            const int L = tTile.left;
            const int T = tTile.top;
            const int W = tTile.right;
            const int H = tTile.bottom;
            CHECK(aRect[0] == (L - T - H) * 0x50 - 0x50);
            CHECK(aRect[1] == (L + T) * 0x28 + 0x50);
            CHECK(aRect[2] == (L + W - T) * 0x50 - 0x50);
            CHECK(aRect[3] == (L + W + T + H) * 0x28 + 0x50);
            // levels.txt colour columns.
            char nI = 1;
            char nR = 1;
            char nG = 1;
            char nB = 1;
            Dun::GetRGBIntensityFromRoom(pRoom, &nI, &nR, &nG, &nB);
            CHECK(nI == pDefs->ColorInfo.Intensity);
            CHECK(nR == pDefs->ColorInfo.Red);
            CHECK(nG == pDefs->ColorInfo.Green);
            CHECK(nB == pDefs->ColorInfo.Blue);
            CHECK(Drlg::DrlgRoom::GetDrlgTypeFromRoomEx(pRoomEx) == (int)pDefs->DrlgType);
            D2DrlgStrc * pActDrlg = WorldAct()->pDrlg;
            CHECK(Drlg::DrlgRoom::GetDrlgFromRoomEx(pRoomEx) == pActDrlg);
            // A preset room names its picked .ds1, any other "None".
            const char * szFile = Dun::GetPickedLevelPrestFilePathFromRoom(pRoom);
            REQUIRE(szFile != nullptr);
            D2LvlPrestTxt * pRow = PrestRow(pRoomEx);
            if (pRow) {
                const int nPick = pRoomEx->pRoomExData.pRoomExDataPreset->pMap->nRandomMapFileSelector;
                // AllocDrlgMap rolls it below Files; mazes may set it to another of the six.
                CHECK(nPick >= 0);
                CHECK(nPick < 6);
                CHECK(szFile == pRow->File[nPick]);
                const size_t n = strlen(szFile);
                CHECK(n > 4);
                CHECK(strcmp(Drlg::Preset::GetPickedFilePathFromRoomEx(pRoomEx), szFile) == 0);
                int32_t nNumber = -1;
                int32_t nSelector = -1;
                Drlg::Preset::GetDrlgFileSize(pRoomEx, &nNumber, &nSelector);
                const int nMapNumber = pRoomEx->pRoomExData.pRoomExDataPreset->pMap->nNumber;
                CHECK(nNumber == nMapNumber);
                CHECK(nSelector == nPick);
                Drlg::Preset::GetDrlgFileSize(pRoomEx, nullptr, nullptr);
                // A preset room draws line of sight when flagged 0x80000.
                CHECK(Dun::DrlgRoomCheckLOSDraw(pRoom) == (uint32_t)(pRoomEx->eRoomExFlags & 0x80000));
            } else {
                CHECK(strcmp(szFile, "None") == 0);
                CHECK(Dun::DrlgRoomCheckLOSDraw(pRoom) == (pRoomEx->nPresetType == 1 ? 1u : 0u));
            }
            const int nShadows = pRoomEx->pRoomTiles->nShadows;
            CHECK(Drlg::RoomTile::GetRoomShadowCount(pRoom) == nShadows);
            CHECK(Drlg::RoomTile::GetRoomShadowCount(pRoom) >= 0);
            CHECK(Dun::Is0x44Above2(pRoom) == (uint32_t)(pRoomEx->fRoomStatus >= 3));
            // No unit was spawned into these rooms.
            if (!pRoom->pUnitList) {
                CHECK(Dun::DrlgRoomGetFirstUnitInRoom(pRoom) == nullptr);
            }
            // Animated tiles move a frame without leaving the room's tiles.
            Dun::AnimateTiles(pRoom);
            Dun::AnimateTiles(nullptr);
        }
    }
    CHECK(Drlg::RoomTile::GetRoomShadowCount(nullptr) == 0);
}

TEST_CASE("d2common: a loaded room can be untiled unless it is flagged for a portal") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2DrlgLevelStrc * pLevel = GetLevel(LEVEL_Crypt);
    REQUIRE(pLevel != nullptr);
    const std::vector<D2RoomStrc *> tRooms = LoadRooms(pLevel, nullptr);
    REQUIRE(!tRooms.empty());
    D2DrlgActStrc * pAct = WorldAct();
    for (size_t r = 0; r < tRooms.size(); ++r) {
        CAPTURE(r);
        D2RoomStrc * pRoom = tRooms[r];
        D2RoomExStrc * pRoomEx = pRoom->pRoomEx;
        const int nSaved = pRoomEx->eRoomExFlags;
        // DrlgRoomExTestCanUntile: a room off the active lists (status above 1), outside the
        // towns and Arreat Summit, can go.
        const bool bIdle = pRoomEx->fRoomStatus > 1;
        CHECK(Dun::DrlgRoomTestRoomCanUntile(pAct, pRoom) == (bIdle ? 1 : 0));
        Dun::ToggleHasPortalFlagRoom(pRoom, FALSE);
        CHECK((pRoomEx->eRoomExFlags & 0x400000) != 0);
        CHECK(Dun::DrlgRoomTestRoomCanUntile(pAct, pRoom) == 0);
        Dun::ToggleHasPortalFlagRoom(pRoom, TRUE);
        CHECK((pRoomEx->eRoomExFlags & 0x400000) == 0);
        CHECK(Dun::DrlgRoomTestRoomCanUntile(pAct, pRoom) == (bIdle ? 1 : 0));
        pRoomEx->eRoomExFlags = nSaved;
        // The activation queues hand back a room at status 0 or 1, or none.
        D2RoomStrc * pFirst = Dun::DrlgRoomGetActMiscSubA0FromAct(pAct);
        if (pFirst) {
            CHECK(pFirst->pRoomEx->fRoomStatus <= 1);
        }
        D2RoomStrc * pNext = Dun::DrlgRoomGetActMiscSubA0FromRoom(pAct, pRoom);
        if (pRoomEx->fRoomStatus != 0) {
            // Off status 0 the room's queue neighbour is returned as it is.
            D2RoomExStrc * pStatusNext = pRoomEx->pStatusNext;
            CHECK(pNext == (pStatusNext ? pStatusNext->pRoom : nullptr));
        }
    }
}

TEST_CASE("d2common: adding and removing room data leaves the activation counts as they were") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2DrlgLevelStrc * pLevel = GetLevel(LEVEL_Crypt);
    REQUIRE(pLevel != nullptr);
    D2DrlgActStrc * pAct = WorldAct();
    // A room of the level, loaded for the case.
    const std::vector<D2RoomStrc *> tRooms = LoadRooms(pLevel, nullptr);
    REQUIRE(!tRooms.empty());
    D2RoomStrc * pRoom = tRooms[0];
    D2RoomExStrc * pRoomEx = pRoom->pRoomEx;
    std::map<D2RoomExStrc *, std::vector<int> > tBefore;
    for (D2RoomExStrc * p = pLevel->pRoomExFirst; p; p = p->pRoomExNext) {
        std::vector<int> v;
        for (int i = 0; i < (int)_countof(p->awRoomsInList); ++i) {
            v.push_back(p->awRoomsInList[i]);
        }
        tBefore[p] = v;
    }
    const int nTX = pRoomEx->sCoords.WorldPosition.x + 1;
    const int nTY = pRoomEx->sCoords.WorldPosition.y + 1;
    const int nHeld = pRoomEx->awRoomsInList[1];
    Dun::AddRoomData(pAct, LEVEL_Crypt, nTX, nTY, pRoom);
    // AddRoomDataPrepare takes the room's priority-1 reference once.
    CHECK(pRoomEx->awRoomsInList[1] == (nHeld ? nHeld : 1));
    CHECK(pRoomEx->fRoomStatus <= 1);
    Dun::RemoveRoomData(pAct, LEVEL_Crypt, nTX, nTY, pRoom);
    if (!nHeld) {
        for (D2RoomExStrc * p = pLevel->pRoomExFirst; p; p = p->pRoomExNext) {
            for (int i = 0; i < (int)_countof(p->awRoomsInList); ++i) {
                CHECK(p->awRoomsInList[i] == tBefore[p][i]);
            }
        }
        CHECK(pRoomEx->fRoomStatus > 1);
    }
}

TEST_CASE("d2common: spawn locations land in their level and at the waypoint when it has one") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2DrlgStrc * pDrlg = WorldAct()->pDrlg;
    const eD2LevelId aLevels[3] = {LEVEL_ColdPlains, LEVEL_Crypt, LEVEL_DenOfEvil};
    for (int l = 0; l < (int)_countof(aLevels); ++l) {
        CAPTURE(l);
        D2DrlgLevelStrc * pLevel = GetLevel(aLevels[l]);
        REQUIRE(pLevel != nullptr);
        LevelSeedGuard tGuard(pLevel);
        int nX = 0;
        int nY = 0;
        D2RoomStrc * pRoom = Drlg::DrlgRoom::FindSpawnLocationInLevel(pDrlg, aLevels[l], 0, &nX, &nY);
        REQUIRE(pRoom != nullptr);
        CHECK(Dun::DrlgRoomGetLevelIdFromRoom(pRoom) == aLevels[l]);
        // The point is a tile of the level.
        const D2DrlgCoordsStrc b = pLevel->sCoordinatesAndSize;
        CHECK(nX >= b.WorldPosition.x);
        CHECK(nY >= b.WorldPosition.y);
        CHECK(nX < b.WorldPosition.x + b.WorldSize.x);
        CHECK(nY < b.WorldPosition.y + b.WorldSize.y);
        // The Cold Plains has Act I's first waypoint (the Blood Moor has none).
        if (aLevels[l] == LEVEL_ColdPlains) {
            CHECK(Dun::HasWaypoint(pRoom));
            CHECK(Dun::DrlgRoomGetRoomFromActAndCoord(WorldAct(), nX, nY) == pRoom);
        }
        // The room at the level's centre (size / 2 - 2 past its origin) plus an offset is the
        // first of the level's rooms holding that tile.
        for (int d = -4; d <= 4; d += 4) {
            const int nCX = b.WorldPosition.x + b.WorldSize.x / 2 - 2 + d;
            const int nCY = b.WorldPosition.y + b.WorldSize.y / 2 - 2 - d;
            D2RoomExStrc * pWant = nullptr;
            for (D2RoomExStrc * p = pLevel->pRoomExFirst; p && !pWant; p = p->pRoomExNext) {
                const D2DrlgCoordsStrc c = p->sCoords;
                if (nCX >= c.WorldPosition.x && nCX < c.WorldPosition.x + c.WorldSize.x && nCY >= c.WorldPosition.y && nCY < c.WorldPosition.y + c.WorldSize.y) {
                    pWant = p;
                }
            }
            CHECK(Drlg::DrlgRoom::GetRoomAtLevelCenterOffset(pLevel, d, -d) == pWant);
        }
    }
    // The Rogue Encampment has a waypoint: spawning at it (mode 0xd) finds its room, and any
    // other spawn lands in the town.
    D2DrlgLevelStrc * pTown = GetLevel(LEVEL_RogueEncampment);
    REQUIRE(pTown != nullptr);
    LevelSeedGuard tTownGuard(pTown);
    const D2DrlgCoordsStrc tTown = pTown->sCoordinatesAndSize;
    const int aModes[2] = {0xd, 0};
    for (int m = 0; m < (int)_countof(aModes); ++m) {
        CAPTURE(m);
        int nX = 0;
        int nY = 0;
        D2RoomStrc * pRoom = Drlg::DrlgRoom::FindSpawnLocationInLevel(pDrlg, LEVEL_RogueEncampment, aModes[m], &nX, &nY);
        REQUIRE(pRoom != nullptr);
        CHECK(Dun::DrlgRoomGetLevelIdFromRoom(pRoom) == LEVEL_RogueEncampment);
        CHECK(Dun::DrlgRoomIsRoomInTown(pRoom));
        if (aModes[m] == 0xd) {
            CHECK(Dun::HasWaypoint(pRoom));
        }
        CHECK(nX >= tTown.WorldPosition.x);
        CHECK(nY >= tTown.WorldPosition.y);
        CHECK(nX < tTown.WorldPosition.x + tTown.WorldSize.x);
        CHECK(nY < tTown.WorldPosition.y + tTown.WorldSize.y);
    }
}

TEST_CASE("d2common: Act I levels.txt and lvltypes.txt getters") {
    ENGINE_TEST_REQUIRE_DATA();
    // levels.txt DrlgType: 1 maze, 2 preset, 3 wilderness.
    CHECK(Drlg::GetDrlgTypeFromLevelId(LEVEL_RogueEncampment) == 2);
    CHECK(Drlg::GetDrlgTypeFromLevelId(LEVEL_BloodMoor) == 3);
    CHECK(Drlg::GetDrlgTypeFromLevelId(LEVEL_DenOfEvil) == 1);
    CHECK(Drlg::GetDrlgTypeFromLevelId(LEVEL_Crypt) == 1);
    // levels.txt LevelType, rows of lvltypes.txt: 1 Act 1 - Town, 2 Act 1 - Wilderness,
    // 3 Act 1 - Cave, 4 Act 1 - Crypt.
    CHECK(Drlg::LevelDefsGetLevelType(LEVEL_RogueEncampment) == 1);
    CHECK(Drlg::LevelDefsGetLevelType(LEVEL_BloodMoor) == 2);
    CHECK(Drlg::LevelDefsGetLevelType(LEVEL_ColdPlains) == 2);
    CHECK(Drlg::LevelDefsGetLevelType(LEVEL_DenOfEvil) == 3);
    CHECK(Drlg::LevelDefsGetLevelType(LEVEL_Crypt) == 4);
    // lvltypes.txt's Act column: the Act I types share one act, Lut Gholein's is the next.
    const int nAct1 = Drlg::LvlTypesGetActFromLvlTypeId(Drlg::LevelDefsGetLevelType(LEVEL_RogueEncampment));
    CHECK(Drlg::LvlTypesGetActFromLvlTypeId(Drlg::LevelDefsGetLevelType(LEVEL_Crypt)) == nAct1);
    CHECK(Drlg::LvlTypesGetActFromLvlTypeId(Drlg::LevelDefsGetLevelType(LEVEL_LutGholein)) == nAct1 + 1);
    // The flag getters read their levels.txt columns.
    const eD2LevelId aLevels[4] = {LEVEL_RogueEncampment, LEVEL_BloodMoor, LEVEL_DenOfEvil, LEVEL_Crypt};
    for (int i = 0; i < (int)_countof(aLevels); ++i) {
        D2LevelDefsTxt * pDefs = D2Common::DATATBLS::LvlTbls::LevelDefsGetLine(aLevels[i]);
        const int nSave = pDefs->SaveMonsters;
        const int nLOS = pDefs->LOSDraw;
        CHECK(Drlg::LevelDefsGetSaveMonsters(aLevels[i]) == nSave);
        CHECK(Drlg::LevelDefsGetLOSDraw(aLevels[i]) == nLOS);
    }
}
