// Redivivus' own code, not recovered from any Blizzard binary.
//
// World helpers for the engine tests: move a joined player to another level of its act and back,
// find a room of a level the monster spawner can draw from, find an object a player can operate,
// and run joins with the realm's Battle.net check off. Each one goes through the functions the
// game itself calls (InitLevel, RelocateUnit, UpdateSingleClient, InitAsBnetServer), and each scope
// puts the shared game back as it found it when destroyed, also when a REQUIRE throws.
#pragma once

#include <stdint.h>

#include <set>
#include <utility>
#include <vector>

struct D2BattleNetEventCallbackTable;
struct D2ClientStrc;
struct D2RoomStrc;
struct D2UnitStrc;
struct D2MonsterRegionStrc;
struct SGAMEDATA;

namespace D2GamePlayersTest {
struct TestPlayer;
}

namespace EngineTest {

// The spawn masks InitLevel passes to SpawnUnit: 0 is the level's own entry spot, 0xd its waypoint
// (TakeWaypoint at 0x00584f60 passes 0xd for towns and the levels named there).
constexpr int32_t kSpawnDefault = 0;
constexpr int32_t kSpawnAtWaypoint = 0xd;

// Moves a joined player to level eLevel of the act it is in, as a waypoint takes it there: InitLevel
// (SpawnUnit picks a walkable spot, RelocateUnit moves the unit and sends the map reveal), then the
// server's per-frame client update (UpdateSingleClient), which activates the rooms around the player
// and reveals them to its client. The destructor moves the player back to the room and tile it came
// from the same way and runs the client update again; the monsters and objects the newly activated
// rooms populated stay, as they do in the game.
//
// Only levels of the player's current act: another act goes through WarpToAct, which waits for the
// client to load the act, and Ok() is false for it.
class WildernessScope {
public:
    WildernessScope(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, int32_t eLevel, int32_t nSpawnMasks = kSpawnDefault);
    WildernessScope(const D2GamePlayersTest::TestPlayer & tPlayer, int32_t eLevel, int32_t nSpawnMasks = kSpawnDefault);
    ~WildernessScope();
    WildernessScope(const WildernessScope &) = delete;
    WildernessScope & operator=(const WildernessScope &) = delete;

    // The player stands in a room of the asked level.
    bool Ok() const { return m_bMoved; }
    D2RoomStrc * Room() const;
    int32_t X() const;
    int32_t Y() const;

private:
    void Enter(int32_t eLevel, int32_t nSpawnMasks);

    ::SGAMEDATA * m_pGame = nullptr;
    D2UnitStrc * m_pPlayer = nullptr;
    D2ClientStrc * m_pClient = nullptr;
    D2RoomStrc * m_pHomeRoom = nullptr;
    int32_t m_nHomeX = 0;
    int32_t m_nHomeY = 0;
    uint32_t m_nHomeFlagsEx = 0;
    bool m_bMoved = false;
};

// The room the player's client stands in, and its level, as the engine sees them.
int32_t PlayerLevel(D2UnitStrc * pPlayer);
// Whether the game has an active room at subtile (nX, nY), searched from pNear and its neighbours
// (DungeonFindRoomGame): what a unit needs to be placed or to path there.
bool RoomLoadedAt(D2RoomStrc * pNear, int32_t nX, int32_t nY);

// The monster region of a level (pGame->pMonsterRegion, made for every levels.txt row when the game
// was created) and a room the spawner reads it through. The spawn paths that roll a monster from the
// region (SpawnMonster codes 2 and 3, the random spawns) look the region up by the room's populated
// level (GetLevelIdFromPopulatedRoom), which is LEVEL_None, and so no region, for a town room.
D2MonsterRegionStrc * MonsterRegion(::SGAMEDATA * pGame, int32_t eLevel);
// A room of eLevel in a populated level with a monster region that can roll a monster, and a free
// spot in it; null when the level is a town or its act could not be loaded. The room is activated
// as SpawnUnit activates one, without a player in it.
D2RoomStrc * PopulatedRoom(::SGAMEDATA * pGame, int32_t eLevel, int32_t * pX, int32_t * pY);

// The first object in pRoom or its adjacent rooms whose objects.txt OperateFn is nOperateFn (23 is
// the waypoint), null when there is none.
D2UnitStrc * FindObjectNear(D2RoomStrc * pRoom, int32_t nOperateFn);
constexpr int32_t kOperateFnWaypoint = 23;

// Populates pRoom and its adjacent rooms as the server populates a newly activated room
// (SetSomeRoomFlags, the body of the frame loop's sInitNewRooms): preset units (NPCs, waypoints,
// stairs), objects and the room's monsters. The cases run no frames, so the rooms a player activates
// stay empty until a case does this. The destructor frees every unit added since (whatever the case
// spawned too), clears the rooms' populated bits and puts back the monster regions the population
// counted in, so the next scope populates them again. Monster rolls draw from the rooms' seeds,
// which advance; what spawns besides the presets differs between runs in different orders.
class PopulateScope {
public:
    PopulateScope(::SGAMEDATA * pGame, D2RoomStrc * pRoom);
    ~PopulateScope();
    PopulateScope(const PopulateScope &) = delete;
    PopulateScope & operator=(const PopulateScope &) = delete;

    // Rooms this scope populated (those already populated are left alone).
    int32_t Populated() const { return (int32_t)m_aRooms.size(); }

private:
    struct Region {
        int32_t eLevel;
        std::vector<uint8_t> aBytes;
    };
    ::SGAMEDATA * m_pGame = nullptr;
    std::vector<D2RoomStrc *> m_aRooms;
    std::vector<Region> m_aRegions;
    std::set<std::pair<int32_t, uint32_t>> m_tBefore;
};

// Every unit of the game as (type, GUID), from its unit hash table.
std::set<std::pair<int32_t, uint32_t>> GameUnits(::SGAMEDATA * pGame);
// Frees the units of the game not in tKeep: missiles, then monsters and objects, items last.
void FreeUnitsExcept(::SGAMEDATA * pGame, const std::set<std::pair<int32_t, uint32_t>> & tKeep);

// Runs the scope's joins as a server without a Battle.net realm: InitAsBnetServer(null), which the
// engine's open-game mode sets (BattleNetServerService and IsBattleNetServer both cleared), so
// IsValidChecks skips the realm's token lookup. The destructor hands the realm table back through
// InitAsBnetServer.
class NoBattleNetScope {
public:
    NoBattleNetScope();
    ~NoBattleNetScope();
    NoBattleNetScope(const NoBattleNetScope &) = delete;
    NoBattleNetScope & operator=(const NoBattleNetScope &) = delete;

private:
    D2BattleNetEventCallbackTable * m_pSaved = nullptr;
    int32_t m_bSavedIsBnet = 0;
};

}  // namespace EngineTest
