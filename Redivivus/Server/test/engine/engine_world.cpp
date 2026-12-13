// Redivivus' own code, not recovered from any Blizzard binary.
//
// The world helpers (engine_world.h): level moves, monster-region rooms, operable objects, the
// Battle.net opt-out, server frames, txt row overrides, owners, system messages and the item
// helpers, each through the engine's own functions.
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/Drlg/D2DrlgLevelStrc.h"
#include "Source/D2Common/Drlg/D2DrlgRoomCoordsStrc.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Game/Server.data.h"
#include "Source/D2Game/Monster/MonsterRegion.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Source/D2Client/D2BattleNetEventCallbackTable.h"
#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/Drlg/D2DrlgActStrc.h"
#include "Source/D2Common/Drlg/D2DrlgStrc.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Unit.h"
#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/Items/ItemMode.h"
#include "Source/D2Game/Unit/Item.h"
#include "Source/D2Game/Unit/SUnitInactive.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include <string.h>

namespace EngineTest {

namespace Clients = D2Game::GAME::Clients;
namespace Dungeon = D2Common::DUNGEON::Dungeon;

namespace {

// The bits RelocateUnit sets on a moved unit (UNITFLAGEX_TELEPORTED, or 0x800 for nRelocMode != 0).
// The server's unit update of the next frame sends the client the new position and the frame's
// end clears them; the cases run no frames, so the scope puts back what the player had.
constexpr uint32_t kRelocFlags = 0x10000u | 0x800u;

}  // namespace

WildernessScope::WildernessScope(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, int32_t eLevel, int32_t nSpawnMasks)
    : m_pGame(pGame), m_pPlayer(pPlayer) {
    m_tSeeds.Take(m_pGame);
    Enter(eLevel, nSpawnMasks);
}

WildernessScope::WildernessScope(const D2GamePlayersTest::TestPlayer & tPlayer, int32_t eLevel, int32_t nSpawnMasks)
    : m_pGame(tPlayer.pGame), m_pPlayer(tPlayer.pUnit) {
    m_tSeeds.Take(m_pGame);
    Enter(eLevel, nSpawnMasks);
}

void WildernessScope::Enter(int32_t eLevel, int32_t nSpawnMasks) {
    if (!m_pGame || !m_pPlayer || UnitGetType(m_pPlayer) != UNIT_PLAYER) {
        return;
    }
    m_pClient = D2Game::UNIT::SUnit::UnitGetClient(m_pPlayer, (char *)__FILE__, __LINE__);
    m_pHomeRoom = D2Common::Units::UnitGetRoom(m_pPlayer);
    if (!m_pClient || !m_pHomeRoom) {
        return;
    }
    // InitLevel hands a level of another act to WarpToAct, which only tells the client to load it.
    if ((int32_t)D2Common::Drlg::GetActNoFromLevelNumber((eD2LevelId)eLevel) != (int32_t)Clients::GetAct(m_pClient)) {
        return;
    }
    POINT tHome;
    D2Common::Units::GetCoords(m_pPlayer, &tHome);
    m_nHomeX = tHome.x;
    m_nHomeY = tHome.y;
    m_nHomeFlagsEx = (uint32_t)m_pPlayer->eUnitFlagsEx & kRelocFlags;

    // What TakeWaypoint (0x00584f60) does once the waypoint checks pass.
    D2Game::GAME::Level::InitLevel(m_pGame, m_pPlayer, (eD2LevelId)eLevel, nSpawnMasks);
    // The server's client update of the next frame (sUpdateClients): the client follows the unit into
    // its new room, which activates and reveals the rooms around it.
    Clients::UpdateSingleClient(m_pGame, m_pClient);
    m_bMoved = PlayerLevel(m_pPlayer) == eLevel && m_pClient->pRoom == D2Common::Units::UnitGetRoom(m_pPlayer);
}

WildernessScope::~WildernessScope() {
    if (!m_pClient || !m_pHomeRoom || (!m_bMoved && D2Common::Units::UnitGetRoom(m_pPlayer) == m_pHomeRoom)) {
        return;
    }
    // Back to the very tile: bFindFreeSpace 1 keeps the spot (it was the player's own), the room is
    // still active (the cases run no frame that would free it).
    if (!D2Game::UNIT::SUnit::RelocateUnit(m_pGame, m_pPlayer, m_pHomeRoom, (uint32_t)m_nHomeX, (uint32_t)m_nHomeY, 1, 0)) {
        D2Game::UNIT::SUnit::RelocateUnit(m_pGame, m_pPlayer, m_pHomeRoom, (uint32_t)m_nHomeX, (uint32_t)m_nHomeY, 0, 0);
    }
    Clients::UpdateSingleClient(m_pGame, m_pClient);
    m_pPlayer->eUnitFlagsEx = (eD2UnitFlagsEx)(((uint32_t)m_pPlayer->eUnitFlagsEx & ~kRelocFlags) | m_nHomeFlagsEx);
}

D2RoomStrc * WildernessScope::Room() const {
    return m_pPlayer ? D2Common::Units::UnitGetRoom(m_pPlayer) : nullptr;
}

int32_t WildernessScope::X() const {
    POINT t = {0, 0};
    if (m_pPlayer) {
        D2Common::Units::GetCoords(m_pPlayer, &t);
    }
    return t.x;
}

int32_t WildernessScope::Y() const {
    POINT t = {0, 0};
    if (m_pPlayer) {
        D2Common::Units::GetCoords(m_pPlayer, &t);
    }
    return t.y;
}

int32_t PlayerLevel(D2UnitStrc * pPlayer) {
    D2RoomStrc * pRoom = pPlayer ? D2Common::Units::UnitGetRoom(pPlayer) : nullptr;
    return pRoom ? (int32_t)Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) : 0;
}

bool RoomLoadedAt(D2RoomStrc * pNear, int32_t nX, int32_t nY) {
    return pNear && D2Common::Collision::DungeonFindRoomGame(pNear, nX, nY) != nullptr;
}

D2MonsterRegionStrc * MonsterRegion(::SGAMEDATA * pGame, int32_t eLevel) {
    if (!pGame || eLevel <= 0 || eLevel >= 1024) {
        return nullptr;
    }
    return D2Game::Monster::MonsterRegion::ReturnMonsterRegionEntryForLevel(pGame->pMonsterRegion, (eD2LevelId)eLevel);
}

D2RoomStrc * PopulatedRoom(::SGAMEDATA * pGame, int32_t eLevel, int32_t * pX, int32_t * pY) {
    if (!pGame || Dungeon::IsTownLevelId(eLevel)) {
        return nullptr;
    }
    D2MonsterRegionStrc * pRegion = MonsterRegion(pGame, eLevel);
    if (!pRegion || !pRegion->nCounter) {
        return nullptr;
    }
    const uint8_t nAct = (uint8_t)D2Common::Drlg::GetActNoFromLevelNumber((eD2LevelId)eLevel);
    D2Game::GAME::Level::EnsureDrlgActLoaded(pGame, (char)nAct);
    if (!pGame->pAct[nAct]) {
        return nullptr;
    }
    // SpawnUnit lays the level out and gives its entry room; the entry of a level beside a town is
    // a room flagged 0x800000 (DrlgRoom.cpp, set on rooms bordering a town level), which
    // GetLevelIdFromPopulatedRoomEx reports as LEVEL_None. The first room of the level's list
    // without that flag is activated as the DRLG activates a room for a client (InitRoomEx).
    int nX = 0;
    int nY = 0;
    D2RoomStrc * pEntry = Dungeon::SpawnUnit(pGame->pAct[nAct], (eD2LevelId)eLevel, 0, &nX, &nY, 1);
    if (!pEntry || !pEntry->pRoomEx || !pEntry->pRoomEx->pLevel) {
        return nullptr;
    }
    D2RoomStrc * pRoom = nullptr;
    for (D2RoomExStrc * pRoomEx = pEntry->pRoomEx->pLevel->pRoomExFirst; pRoomEx && !pRoom; pRoomEx = pRoomEx->pRoomExNext) {
        if (!((uint32_t)pRoomEx->eRoomExFlags & 0x800000u)) {
            pRoom = Dungeon::InitRoomEx(pRoomEx);
        }
    }
    if (!pRoom || (int32_t)Dungeon::GetLevelIdFromPopulatedRoom(pRoom) != eLevel) {
        return nullptr;
    }
    // A free spot for a one-subtile unit, searched from the room's centre the way RelocateUnit
    // searches (collision mask 0x1c09).
    D2DrlgRoomCoordsStrc tCoords;
    Dungeon::DrlgRoomGetRoomCoordinates(pRoom, &tCoords);
    POINT tAt;
    tAt.x = tCoords.dwXStart + tCoords.dwXSize / 2;
    tAt.y = tCoords.dwYStart + tCoords.dwYSize / 2;
    D2RoomStrc * pFree = D2Common::Collision::GetFreeCoordinatesWithNeighboorRooms(pRoom, &tAt, 1, 0x1c09, 0);
    if (pFree != pRoom) {
        return nullptr;
    }
    if (pX) {
        *pX = tAt.x;
    }
    if (pY) {
        *pY = tAt.y;
    }
    return pRoom;
}

D2UnitStrc * FindObjectNear(D2RoomStrc * pRoom, int32_t nOperateFn) {
    if (!pRoom) {
        return nullptr;
    }
    D2RoomStrc ** ppRooms = nullptr;
    int nRooms = 0;
    Dungeon::DrlgRoomGetAdjacentRoomsList(pRoom, &ppRooms, &nRooms);
    for (int i = -1; i < nRooms; i++) {
        D2RoomStrc * pScan = i < 0 ? pRoom : ppRooms[i];
        if (!pScan) {
            continue;
        }
        for (D2UnitStrc * pUnit = pScan->pUnitList; pUnit; pUnit = pUnit->pRoomNext) {
            if (UnitGetType(pUnit) != UNIT_OBJECT) {
                continue;
            }
            D2ObjectsTxt * pTxt = D2Common::Units::GetObjectTxtRecordFromObject(pUnit);
            if (pTxt && (uint8_t)pTxt->OperateFn == nOperateFn) {
                return pUnit;
            }
        }
    }
    return nullptr;
}

std::set<std::pair<int32_t, uint32_t>> GameUnits(::SGAMEDATA * pGame) {
    std::set<std::pair<int32_t, uint32_t>> tUnits;
    if (!pGame) {
        return tUnits;
    }
    for (int t = 0; t < 5; t++) {
        for (int i = 0; i < 128; i++) {
            for (D2UnitStrc * p = pGame->pUnitList[t][i]; p; p = p->pListNext) {
                tUnits.insert(std::make_pair((int32_t)p->eUnitType, (uint32_t)p->nUnitGUID));
            }
        }
    }
    return tUnits;
}

void FreeUnitsExcept(::SGAMEDATA * pGame, const std::set<std::pair<int32_t, uint32_t>> & tKeep) {
    // A monster frees its inventory with it and a freed unit can free others (its missiles,
    // minions), so each pass looks the units up again.
    static const int32_t kOrder[5] = {UNIT_MISSILE, UNIT_MONSTER, UNIT_OBJECT, UNIT_WARP, UNIT_ITEM};
    for (int nPass = 0; nPass < 4; nPass++) {
        std::vector<std::pair<int32_t, uint32_t>> aNew;
        const std::set<std::pair<int32_t, uint32_t>> tNow = GameUnits(pGame);
        for (int32_t nType : kOrder) {
            for (const auto & k : tNow) {
                if (k.first == nType && !tKeep.count(k)) {
                    aNew.push_back(k);
                }
            }
        }
        if (aNew.empty()) {
            return;
        }
        for (const auto & k : aNew) {
            D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, (eD2UnitType)k.first, k.second);
            if (p) {
                D2Game::UNIT::SUnit::FreeServerUnit(pGame, p);
            }
        }
    }
}

PopulateScope::PopulateScope(::SGAMEDATA * pGame, D2RoomStrc * pRoom) : m_pGame(pGame) {
    if (!pGame || !pRoom) {
        return;
    }
    m_tSeeds.Take(pGame);
    m_tBefore = GameUnits(pGame);
    D2RoomStrc ** ppRooms = nullptr;
    int nRooms = 0;
    Dungeon::DrlgRoomGetAdjacentRoomsList(pRoom, &ppRooms, &nRooms);
    std::vector<D2RoomStrc *> aScan(1, pRoom);
    for (int i = 0; i < nRooms; i++) {
        if (ppRooms[i] && ppRooms[i] != pRoom) {
            aScan.push_back(ppRooms[i]);
        }
    }
    for (D2RoomStrc * pScan : aScan) {
        if (pScan->eFlags & 1) {
            continue;
        }
        const int32_t eLevel = (int32_t)Dungeon::DrlgRoomGetLevelIdFromRoom(pScan);
        bool bSaved = false;
        for (const Region & r : m_aRegions) {
            bSaved = bSaved || r.eLevel == eLevel;
        }
        D2MonsterRegionStrc * pRegion = MonsterRegion(pGame, eLevel);
        if (!bSaved && pRegion) {
            Region r;
            r.eLevel = eLevel;
            r.aBytes.assign((const uint8_t *)pRegion, (const uint8_t *)pRegion + sizeof(D2MonsterRegionStrc));
            m_aRegions.push_back(r);
        }
        m_aRooms.push_back(pScan);
    }
    for (D2RoomStrc * pScan : m_aRooms) {
        D2Game::GAME::Server::SetSomeRoomFlags(pGame, pScan);
    }
}

PopulateScope::~PopulateScope() {
    if (!m_pGame) {
        return;
    }
    FreeUnitsExcept(m_pGame, m_tBefore);
    for (D2RoomStrc * pRoom : m_aRooms) {
        pRoom->eFlags &= ~1;
        Dungeon::DrlgRoomSetUnitInactiveProcessed(pRoom, 0);
    }
    for (const Region & r : m_aRegions) {
        memcpy(MonsterRegion(m_pGame, r.eLevel), r.aBytes.data(), r.aBytes.size());
    }
}

NoBattleNetScope::NoBattleNetScope() : m_pSaved(BattleNetServerService), m_bSavedIsBnet(IsBattleNetServer) {
    D2Game::GAME::Server::InitAsBnetServer(nullptr);
}

NoBattleNetScope::~NoBattleNetScope() {
    D2Game::GAME::Server::InitAsBnetServer(m_pSaved);
}


FrameScope::FrameScope(::SGAMEDATA * pGame) : m_pGame(pGame) {
    if (!pGame) {
        return;
    }
    m_tSeeds.Take(pGame);
    m_tUnits = GameUnits(pGame);
    m_aSeed.assign((const uint8_t *)&pGame->pGameSeed, (const uint8_t *)&pGame->pGameSeed + sizeof(pGame->pGameSeed));
    const int32_t nLevels = D2Common::ITEMS::Items::sgptDataTable->nTxtLevelsSize;
    for (int32_t eLevel = 0; eLevel < nLevels && eLevel < 1024; eLevel++) {
        if (D2MonsterRegionStrc * pRegion = pGame->pMonsterRegion[eLevel]) {
            Region r;
            r.eLevel = eLevel;
            r.aBytes.assign((const uint8_t *)pRegion, (const uint8_t *)pRegion + sizeof(D2MonsterRegionStrc));
            m_aRegions.push_back(r);
        }
    }
    for (int nAct = 0; nAct < 5; nAct++) {
        for (D2InactiveUnitListStrc * pList = pGame->pInactiveUnitList[nAct]; pList; pList = pList->pNext) {
            m_tInactive.insert(pList);
        }
        D2DrlgActStrc * pAct = pGame->pAct[nAct];
        if (!pAct) {
            continue;
        }
        m_abAct[nAct] = true;
        m_abRoomDirty[nAct] = pAct->bRoomDirty;
        for (D2RoomStrc * pRoom = Dungeon::DrlgRoomGetRoomFromAct(pAct); pRoom; pRoom = pRoom->pDrlgRoomNext) {
            PinnedRoom r = {pRoom, pRoom->nIdleTicks, pRoom->eFlags};
            m_aRooms.push_back(r);
        }
        for (D2DrlgLevelStrc * pLevel = pAct->pDrlg ? pAct->pDrlg->pLevel : nullptr; pLevel; pLevel = pLevel->pLevelNext) {
            PinnedLevel l = {pLevel, pLevel->dwInactiveFrames};
            m_aLevels.push_back(l);
        }
    }
}

void FrameScope::Pin(D2RoomStrc * pRoom) {
    if (!pRoom) {
        return;
    }
    for (const PinnedRoom & r : m_aRooms) {
        if (r.pRoom == pRoom) {
            return;
        }
    }
    PinnedRoom r = {pRoom, pRoom->nIdleTicks, pRoom->eFlags};
    m_aRooms.push_back(r);
}

bool FrameScope::Pinned(D2RoomStrc * pRoom) const {
    for (const PinnedRoom & r : m_aRooms) {
        if (r.pRoom == pRoom) {
            return true;
        }
    }
    return false;
}

bool FrameScope::RoomActive(D2DrlgActStrc * pAct, D2RoomStrc * pRoom) const {
    for (D2RoomStrc * p = pAct ? Dungeon::DrlgRoomGetRoomFromAct(pAct) : nullptr; p; p = p->pDrlgRoomNext) {
        if (p == pRoom) {
            return true;
        }
    }
    return false;
}

void FrameScope::Hold() {
    // A packet from the client sets dwTimeOut to now (CCmd.cpp ProcessClientMessage); with it
    // CheckClientTimeouts finds no client past its 10 or 45 seconds.
    const uint32_t nNow = (uint32_t)GetTickCount();
    for (D2ClientStrc * pClient = m_pGame->pClient; pClient; pClient = pClient->pNext) {
        pClient->dwTimeOut = nNow;
    }
    // FreeIdleRooms frees a room whose DrlgRoomGetIdleTicks passes 10; FreeInactiveLevelData frees a
    // level's rooms once its dwInactiveFrames count reaches 0.
    // A pinned room that was not populated stays so: its preset units spawn once per game (the
    // room's preset list is used up), and a later PopulateScope of another case expects to spawn
    // them. The frames populate only the rooms activated since the scope began.
    for (const PinnedRoom & r : m_aRooms) {
        r.pRoom->nIdleTicks = 0;
        if (!(r.nFlags & 1)) {
            r.pRoom->eFlags |= 3;
        }
    }
    for (const PinnedLevel & l : m_aLevels) {
        l.pLevel->dwInactiveFrames = 10;
    }
}

void FrameScope::Run(int32_t nFrames) {
    if (!m_pGame) {
        return;
    }
    for (int32_t i = 0; i < nFrames; i++) {
        Hold();
        // SrvProcessAllGames with gbQServerFixedStatsTick set (its initial value) stores 0x400.
        m_pGame->dwStatsTick = 0x400;
        D2Game::GAME::Server::ServerGameLoop(m_pGame);
    }
}

int32_t FrameScope::RunUntilPeriod(uint32_t nPeriod) {
    if (!m_pGame || !nPeriod) {
        return 0;
    }
    int32_t nRan = 0;
    do {
        Run(1);
        nRan++;
    } while (m_pGame->dwGameFrame % nPeriod);
    return nRan;
}

FrameScope::~FrameScope() {
    if (!m_pGame) {
        return;
    }
    FreeUnitsExcept(m_pGame, m_tUnits);

    // The records FreeIdleRooms left for the rooms it freed: the nodes added since, unlinked and handed
    // to FreeAllInactiveLists on their own, then the game's lists put back.
    D2InactiveUnitListStrc * aKeep[5];
    D2InactiveUnitListStrc * aNew[5];
    for (int nAct = 0; nAct < 5; nAct++) {
        D2InactiveUnitListStrc ** ppKeep = &aKeep[nAct];
        D2InactiveUnitListStrc ** ppNew = &aNew[nAct];
        for (D2InactiveUnitListStrc * pList = m_pGame->pInactiveUnitList[nAct]; pList; pList = pList->pNext) {
            if (m_tInactive.count(pList)) {
                *ppKeep = pList;
                ppKeep = &pList->pNext;
            } else {
                *ppNew = pList;
                ppNew = &pList->pNext;
            }
        }
        *ppKeep = nullptr;
        *ppNew = nullptr;
        m_pGame->pInactiveUnitList[nAct] = aNew[nAct];
    }
    D2Game::UNIT::SUnitInactive::FreeAllInactiveLists(m_pGame);
    for (int nAct = 0; nAct < 5; nAct++) {
        m_pGame->pInactiveUnitList[nAct] = aKeep[nAct];
    }

    // The populated bits (bit 0, and bit 1 unit-inactive-processed) the frames set on rooms that had
    // none, so the next population runs again; the pinned rooms get theirs back.
    for (int nAct = 0; nAct < 5; nAct++) {
        D2DrlgActStrc * pAct = m_pGame->pAct[nAct];
        if (!pAct) {
            continue;
        }
        bool bCleared = false;
        for (D2RoomStrc * pRoom = Dungeon::DrlgRoomGetRoomFromAct(pAct); pRoom; pRoom = pRoom->pDrlgRoomNext) {
            int32_t nWas = 0;
            bool bPinned = false;
            for (const PinnedRoom & r : m_aRooms) {
                if (r.pRoom == pRoom) {
                    nWas = r.nFlags;
                    bPinned = true;
                }
            }
            if ((pRoom->eFlags & 3) != (nWas & 3)) {
                pRoom->eFlags = (pRoom->eFlags & ~3) | (nWas & 3);
                bCleared = bCleared || !(nWas & 1);
            }
            if (bPinned) {
                for (const PinnedRoom & r : m_aRooms) {
                    if (r.pRoom == pRoom) {
                        pRoom->nIdleTicks = r.nIdleTicks;
                    }
                }
            }
        }
        if (m_abAct[nAct]) {
            pAct->bRoomDirty = m_abRoomDirty[nAct] || bCleared;
        } else if (bCleared) {
            pAct->bRoomDirty = 1;
        }
    }
    for (const PinnedLevel & l : m_aLevels) {
        l.pLevel->dwInactiveFrames = l.nInactiveFrames;
    }
    for (const Region & r : m_aRegions) {
        if (D2MonsterRegionStrc * pRegion = m_pGame->pMonsterRegion[r.eLevel]) {
            memcpy(pRegion, r.aBytes.data(), r.aBytes.size());
        }
    }
    memcpy(&m_pGame->pGameSeed, m_aSeed.data(), m_aSeed.size());
}

D2MonStatsTxt * MonStatsRow(int32_t nClass) {
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    return pTables && nClass >= 0 && nClass < pTables->nTxtMonStatsSize ? pTables->pTxtMonStats + nClass : nullptr;
}

D2MonStats2Txt * MonStats2Row(int32_t nClass) {
    D2MonStatsTxt * pMonStats = MonStatsRow(nClass);
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    if (!pMonStats || pMonStats->MonStatsEx < 0 || pMonStats->MonStatsEx >= pTables->nTxtMonStatsExSize) {
        return nullptr;
    }
    return pTables->pTxtMonStatsEx + pMonStats->MonStatsEx;
}

D2SkillsTxt * SkillsRow(int32_t nSkill) {
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    return pTables && nSkill >= 0 && nSkill < pTables->nTxtSkillsCount ? pTables->pTxtSkills + nSkill : nullptr;
}

D2MissilesTxt * MissilesRow(int32_t nMissile) {
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    return pTables && nMissile >= 0 && nMissile < pTables->nTxtMissilesSize ? pTables->pTxtMissiles + nMissile : nullptr;
}

MonsterSpawnOverride::MonsterSpawnOverride(int32_t nClass, bool bLand)
    : m_pMonStats(MonStatsRow(nClass)), m_pMonStats2(MonStats2Row(nClass)) {
    if (!m_pMonStats || !m_pMonStats2) {
        m_pMonStats = nullptr;
        return;
    }
    m_aMonStats.assign((const uint8_t *)m_pMonStats, (const uint8_t *)m_pMonStats + sizeof(D2MonStatsTxt));
    m_aMonStats2.assign((const uint8_t *)m_pMonStats2, (const uint8_t *)m_pMonStats2 + sizeof(D2MonStats2Txt));
    m_pMonStats->enabled = 1;
    if (bLand && (uint8_t)m_pMonStats2->spawnCol == 1) {
        m_pMonStats2->spawnCol = 0;
    }
}

MonsterSpawnOverride::~MonsterSpawnOverride() {
    if (m_pMonStats) {
        memcpy(m_pMonStats, m_aMonStats.data(), m_aMonStats.size());
        memcpy(m_pMonStats2, m_aMonStats2.data(), m_aMonStats2.size());
    }
}

void SetMonsterOwner(::SGAMEDATA * pGame, D2UnitStrc * pMonster, D2UnitStrc * pOwner) {
    if (!pGame || !pMonster || !pOwner || UnitGetType(pMonster) != UNIT_MONSTER) {
        return;
    }
    D2Game::Ai::AiGeneral::AssignMinionOwner(pGame, pMonster, (int32_t)UnitGetId(pOwner), UnitGetType(pOwner), 0, 0);
    if (UnitGetType(pOwner) == UNIT_MONSTER) {
        D2Game::Ai::AiGeneral::AddMinionToList(pGame, pOwner, pMonster);
    }
    D2Common::Units::StoreOwner(pMonster, pOwner);
}

namespace {

int32_t gnSystemInfoCalls = 0;

void __fastcall StubSystemInfo(D2BNetSystemInfoStrc * pInfo) {
    gnSystemInfoCalls++;
    uint32_t * pWords = (uint32_t *)pInfo;
    for (int32_t i = 0; i < (int32_t)(sizeof(D2BNetSystemInfoStrc) / 4); i++) {
        pWords[i] = SystemMsgScope::SystemInfoWord(i);
    }
    // The compilation string is copied with SStrCopy: a terminated one.
    memcpy(pInfo->szCompilationData, "harness", 8);
}

}  // namespace

SystemMsgScope::SystemMsgScope() : m_pSaved(BattleNetServerService), m_bSavedIsBnet(IsBattleNetServer) {
    m_aTable.assign(sizeof(D2BattleNetEventCallbackTable), 0);
    if (m_pSaved) {
        memcpy(m_aTable.data(), m_pSaved, sizeof(D2BattleNetEventCallbackTable));
    }
    D2BattleNetEventCallbackTable * pTable = (D2BattleNetEventCallbackTable *)m_aTable.data();
    pTable->fpReserved2_systemMsg = StubSystemInfo;
    if (!pTable->fpServerLogMessage) {
        // Tested for presence only on this path.
        pTable->fpServerLogMessage = (uint8_t *)m_aTable.data();
    }
    gnSystemInfoCalls = 0;
    D2Game::GAME::Server::InitAsBnetServer(pTable);
}

SystemMsgScope::~SystemMsgScope() {
    BattleNetServerService = m_pSaved;
    IsBattleNetServer = m_bSavedIsBnet;
}

int32_t SystemMsgScope::Calls() const {
    return gnSystemInfoCalls;
}

std::vector<uint8_t> SystemMsgScope::Message(uint32_t nClientId, uint8_t nSubType) {
    std::vector<uint8_t> a(16, 0);
    memcpy(a.data(), &nClientId, 4);
    a[5] = nSubType;
    return a;
}

bool PickUpDuringTrade(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, D2UnitStrc * pItem) {
    if (!pGame || !pPlayer || !pItem || UnitGetType(pPlayer) != UNIT_PLAYER) {
        return false;
    }
    eD2UnitType eType = UNIT_COUNT;
    uint32_t nGuid = 0;
    const BOOL bInteracting = D2Game::UNIT::SUnit::GetInteractInfo(pPlayer, &eType, &nGuid);
    D2UnitDataPlayerStrc * pData = D2Common::Units::GetPlayerData(pPlayer);
    const int32_t bCutscene = pData ? pData->bCutscenePending : 0;
    D2Game::UNIT::SUnit::ClearInteractInfo(pPlayer);
    if (pData) {
        pData->bCutscenePending = 0;
    }
    uint32_t nResult = 0;
    D2Game::ITEMS::ItemMode::PickToCursor(pGame, pPlayer, UnitGetId(pItem), &nResult);
    if (bInteracting) {
        D2Game::UNIT::SUnit::SetInteractInfo(pPlayer, eType, nGuid);
    }
    if (pData) {
        pData->bCutscenePending = bCutscene;
    }
    return D2Common::INVENTORY::Inventory::INVENTORYGetHandItem(pPlayer->pInventory) == pItem;
}

D2RoomStrc * SpawnRoom(::SGAMEDATA * pGame, int32_t eLevel, int32_t * pX, int32_t * pY, bool * pPopulated) {
    if (pPopulated) {
        *pPopulated = false;
    }
    if (!pGame || eLevel <= 0 || eLevel >= D2Common::ITEMS::Items::sgptDataTable->nTxtLevelsSize) {
        return nullptr;
    }
    if (D2RoomStrc * pRoom = PopulatedRoom(pGame, eLevel, pX, pY)) {
        if (pPopulated) {
            *pPopulated = true;
        }
        return pRoom;
    }
    const uint8_t nAct = (uint8_t)D2Common::Drlg::GetActNoFromLevelNumber((eD2LevelId)eLevel);
    D2Game::GAME::Level::EnsureDrlgActLoaded(pGame, (char)nAct);
    if (nAct >= 5 || !pGame->pAct[nAct]) {
        return nullptr;
    }
    int nX = 0;
    int nY = 0;
    D2RoomStrc * pRoom = Dungeon::SpawnUnit(pGame->pAct[nAct], (eD2LevelId)eLevel, 0, &nX, &nY, 1);
    if (pRoom) {
        if (pX) {
            *pX = nX;
        }
        if (pY) {
            *pY = nY;
        }
    }
    return pRoom;
}

void SettleItemCommands(::SGAMEDATA * pGame, D2UnitStrc * pUnit) {
    if (pGame && pUnit) {
        D2Game::UNIT::ProcessInventoryUpdates(pGame, pUnit);
    }
}

static_assert(sizeof(D2SeedStrc) == 8, "RoomSeedScope keeps 8 seed bytes");

void RoomSeedScope::Take(::SGAMEDATA * pGame) {
    m_pGame = pGame;
    m_aRooms.clear();
    if (!pGame) {
        return;
    }
    for (int32_t nAct = 0; nAct < 5; nAct++) {
        D2DrlgActStrc * pAct = pGame->pAct[nAct];
        for (D2RoomStrc * p = pAct ? Dungeon::DrlgRoomGetRoomFromAct(pAct) : nullptr; p; p = p->pDrlgRoomNext) {
            Saved t;
            t.pRoom = p;
            t.nX = (int32_t)p->sCoords.dwXStart;
            t.nY = (int32_t)p->sCoords.dwYStart;
            memcpy(t.aSeed, &p->sSeed, sizeof(t.aSeed));
            m_aRooms.push_back(t);
        }
    }
}

RoomSeedScope::~RoomSeedScope() {
    if (!m_pGame || m_aRooms.empty()) {
        return;
    }
    // Only rooms still on an act's list: a freed room's memory may hold another room by now, which
    // the origin check also catches.
    std::set<D2RoomStrc *> tActive;
    for (int32_t nAct = 0; nAct < 5; nAct++) {
        D2DrlgActStrc * pAct = m_pGame->pAct[nAct];
        for (D2RoomStrc * p = pAct ? Dungeon::DrlgRoomGetRoomFromAct(pAct) : nullptr; p; p = p->pDrlgRoomNext) {
            tActive.insert(p);
        }
    }
    for (const Saved & t : m_aRooms) {
        if (tActive.count(t.pRoom) && (int32_t)t.pRoom->sCoords.dwXStart == t.nX && (int32_t)t.pRoom->sCoords.dwYStart == t.nY) {
            memcpy(&t.pRoom->sSeed, t.aSeed, sizeof(t.aSeed));
        }
    }
}

WorldPlayer::WorldPlayer(uint8_t nClass, const char * szName, int32_t eLevel, int32_t nSpawnMasks)
    : m_pPlayer(new D2GamePlayersTest::TestPlayer(nClass, szName)) {
    if (m_pPlayer->Ok()) {
        m_pWild.reset(new WildernessScope(*m_pPlayer, eLevel, nSpawnMasks));
    }
}

WorldPlayer::~WorldPlayer() {
    // Home first (WildernessScope), then out of the game (TestPlayer).
    m_pWild.reset();
    m_pPlayer.reset();
}

bool WorldPlayer::Ok() const {
    return m_pPlayer->Ok() && m_pWild && m_pWild->Ok();
}

::SGAMEDATA * WorldPlayer::Game() const {
    return m_pPlayer->pGame;
}

D2UnitStrc * WorldPlayer::Unit() const {
    return m_pPlayer->pUnit;
}

D2ClientStrc * WorldPlayer::Client() const {
    return m_pPlayer->pClient;
}

D2RoomStrc * WorldPlayer::Room() const {
    return m_pPlayer->pUnit ? D2Common::Units::UnitGetRoom(m_pPlayer->pUnit) : nullptr;
}

int32_t WorldPlayer::X() const {
    POINT t = {0, 0};
    if (m_pPlayer->pUnit) {
        D2Common::Units::GetCoords(m_pPlayer->pUnit, &t);
    }
    return t.x;
}

int32_t WorldPlayer::Y() const {
    POINT t = {0, 0};
    if (m_pPlayer->pUnit) {
        D2Common::Units::GetCoords(m_pPlayer->pUnit, &t);
    }
    return t.y;
}

bool WorldPlayer::MoveTo(int32_t nX, int32_t nY) {
    D2RoomStrc * pNear = Room();
    if (!pNear || !m_pPlayer->pClient) {
        return false;
    }
    D2RoomStrc * pTarget = D2Common::Collision::DungeonFindRoomGame(pNear, nX, nY);
    if (!pTarget) {
        return false;
    }
    // bFindFreeSpace 1 keeps the spot when it is walkable; 0 searches the nearest free one.
    if (!D2Game::UNIT::SUnit::RelocateUnit(m_pPlayer->pGame, m_pPlayer->pUnit, pTarget, (uint32_t)nX, (uint32_t)nY, 1, 0)
        && !D2Game::UNIT::SUnit::RelocateUnit(m_pPlayer->pGame, m_pPlayer->pUnit, pTarget, (uint32_t)nX, (uint32_t)nY, 0, 0)) {
        return false;
    }
    Clients::UpdateSingleClient(m_pPlayer->pGame, m_pPlayer->pClient);
    return true;
}

}  // namespace EngineTest
