// Redivivus' own code, not recovered from any Blizzard binary.
//
// The world helpers (engine_world.h): level moves, monster-region rooms, operable objects and the
// Battle.net opt-out, each through the engine's own functions.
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
    Enter(eLevel, nSpawnMasks);
}

WildernessScope::WildernessScope(const D2GamePlayersTest::TestPlayer & tPlayer, int32_t eLevel, int32_t nSpawnMasks)
    : m_pGame(tPlayer.pGame), m_pPlayer(tPlayer.pUnit) {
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

}  // namespace EngineTest
