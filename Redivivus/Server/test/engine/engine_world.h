// Redivivus' own code, not recovered from any Blizzard binary.
//
// World helpers for the engine tests: move a joined player to another level of its act and back,
// find a room of a level the monster spawner can draw from, find an object a player can operate,
// and run joins with the realm's Battle.net check off. Each one goes through the functions the
// game itself calls (InitLevel, RelocateUnit, UpdateSingleClient, InitAsBnetServer), and each scope
// puts the shared game back as it found it when destroyed, also when a REQUIRE throws.
#pragma once

#include <stdint.h>
#include <string.h>

#include <memory>
#include <set>
#include <utility>
#include <vector>

struct D2BattleNetEventCallbackTable;
struct D2BNetSystemInfoStrc;
struct D2ClientStrc;
struct D2DrlgActStrc;
struct D2DrlgLevelStrc;
struct D2InactiveUnitListStrc;
struct D2MissilesTxt;
struct D2MonStats2Txt;
struct D2MonStatsTxt;
struct D2SkillsTxt;
struct D2RoomStrc;
struct D2UnitStrc;
struct D2MonsterRegionStrc;
struct SGAMEDATA;

namespace D2GamePlayersTest {
struct TestPlayer;
}

namespace EngineTest {

// Saves the RNG seed (sSeed) of every active room of every act of a game when Take() runs and writes
// it back to each room still active at the same origin when destroyed. A spawn draws from its room's
// seed, so a case that spawns would otherwise change what every later case in that room rolls. Rooms
// activated after Take() start from their layout seed and are left alone. WildernessScope,
// PopulateScope, FrameScope and d2common's D2cScope each hold one; a case can hold its own too.
class RoomSeedScope {
public:
    RoomSeedScope() = default;
    explicit RoomSeedScope(::SGAMEDATA * pGame) { Take(pGame); }
    ~RoomSeedScope();
    RoomSeedScope(const RoomSeedScope &) = delete;
    RoomSeedScope & operator=(const RoomSeedScope &) = delete;

    // Snapshots the seeds now (again, if called twice: the first snapshot is dropped).
    void Take(::SGAMEDATA * pGame);
    int32_t Rooms() const { return (int32_t)m_aRooms.size(); }

private:
    struct Saved {
        D2RoomStrc * pRoom;
        int32_t nX;
        int32_t nY;
        uint8_t aSeed[8];
    };
    ::SGAMEDATA * m_pGame = nullptr;
    std::vector<Saved> m_aRooms;
};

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
    RoomSeedScope m_tSeeds;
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
    RoomSeedScope m_tSeeds;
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


// Runs server frames of a game the way the server's game tick runs them (SrvProcessAllGames at
// 0052fc20, GameTickCallback in Task.cpp): the fixed stats tick (dwStatsTick 0x400, gbQServerFixedStatsTick)
// and ServerGameLoop, which advances dwGameFrame and runs the room population (sInitNewRooms), the
// timers, the client update (sUpdateClients), the unit update flags, the pending DRLG deletes and the
// periodic passes off dwGameFrame: quest timers every 20th frame, FreeIdleRooms every 12th, the
// inactive level data every 11th, the unused ground items every 1500th. Nothing waits on the clock:
// each Run frame is one call. Before each frame every client's dwTimeOut is set to now, as a packet
// from it would (CCmd.cpp), so CheckClientTimeouts never drops a fixture player. The packets the
// frames queue stay on the clients' lists (no FlushAllClientPackets) for TestPlayer::Drain.
//
// The rooms active when the scope began are pinned (their idle count is held at 0, so FreeIdleRooms
// keeps them) and so are the levels laid out then (FreeInactiveLevelData keeps their rooms): other
// cases hold pointers to them. A pinned room the scope found unpopulated stays unpopulated (its preset
// units spawn once per game and a later PopulateScope expects to spawn them). A room activated after
// the scope began is the frames' to populate and free, unless Pin()ned. The destructor frees the units added since (as PopulateScope), the inactive-list records
// the freed rooms left (FreeAllInactiveLists over the new nodes only), clears the populated bits the
// frames set, and puts back the monster regions, the pinned rooms' idle counts and flags, the levels'
// inactive counters, the acts' bRoomDirty and the game seed. dwGameFrame stays where the frames left
// it (timers are scheduled against it), and quest timers and the day cycle keep what they did.
class FrameScope {
public:
    explicit FrameScope(::SGAMEDATA * pGame);
    ~FrameScope();
    FrameScope(const FrameScope &) = delete;
    FrameScope & operator=(const FrameScope &) = delete;

    bool Ok() const { return m_pGame != nullptr; }
    // Runs nFrames server frames.
    void Run(int32_t nFrames);
    // Runs frames up to and including the next one whose dwGameFrame is a multiple of nPeriod (the
    // frame a periodic pass runs on: 12 FreeIdleRooms, 11 the level data, 20 quest timers, 1500 the
    // unused items); returns how many ran.
    int32_t RunUntilPeriod(uint32_t nPeriod);
    // Keeps a room activated after the scope began as the pinned ones: not freed, not populated.
    void Pin(D2RoomStrc * pRoom);
    // Whether pRoom is pinned: active when the scope began, or Pin()ned since.
    bool Pinned(D2RoomStrc * pRoom) const;
    // Whether pRoom is still on its act's active room list (FreeIdleRooms takes it off).
    bool RoomActive(D2DrlgActStrc * pAct, D2RoomStrc * pRoom) const;

private:
    struct PinnedRoom {
        D2RoomStrc * pRoom;
        int32_t nIdleTicks;
        int32_t nFlags;
    };
    struct PinnedLevel {
        D2DrlgLevelStrc * pLevel;
        int32_t nInactiveFrames;
    };
    struct Region {
        int32_t eLevel;
        std::vector<uint8_t> aBytes;
    };
    void Hold();

    ::SGAMEDATA * m_pGame = nullptr;
    std::set<std::pair<int32_t, uint32_t>> m_tUnits;
    std::vector<PinnedRoom> m_aRooms;
    std::vector<PinnedLevel> m_aLevels;
    std::vector<Region> m_aRegions;
    std::set<D2InactiveUnitListStrc *> m_tInactive;
    int32_t m_abRoomDirty[5] = {0, 0, 0, 0, 0};
    bool m_abAct[5] = {false, false, false, false, false};
    std::vector<uint8_t> m_aSeed;
    RoomSeedScope m_tSeeds;
};

// The rows of the tables the game reads from sgptDataTable, null out of range. MonStats2Row is the
// monstats2 row a monstats row points at (MonStatsEx), the one CreateMonster reads.
D2MonStatsTxt * MonStatsRow(int32_t nClass);
D2MonStats2Txt * MonStats2Row(int32_t nClass);
D2SkillsTxt * SkillsRow(int32_t nSkill);
D2MissilesTxt * MissilesRow(int32_t nMissile);

// Saves a txt row's bytes when made and writes them back when destroyed, also when a REQUIRE throws:
// a case edits the row through Row() for the scope. T must be complete where the scope is made.
//   EngineTest::TxtRowScope<D2SkillsTxt> tRow(EngineTest::SkillsRow(SKILL_FireBolt));
//   tRow.Row()->wSrvStartFunc = 0;
template <typename T>
class TxtRowScope {
public:
    explicit TxtRowScope(T * pRow) : m_pRow(pRow) {
        if (m_pRow) {
            memcpy(m_aSaved, (const void *)m_pRow, sizeof(T));
        }
    }
    ~TxtRowScope() {
        if (m_pRow) {
            memcpy((void *)m_pRow, m_aSaved, sizeof(T));
        }
    }
    TxtRowScope(const TxtRowScope &) = delete;
    TxtRowScope & operator=(const TxtRowScope &) = delete;

    bool Ok() const { return m_pRow != nullptr; }
    T * Row() const { return m_pRow; }
    T * operator->() const { return m_pRow; }

private:
    T * m_pRow;
    unsigned char m_aSaved[sizeof(T)];
};

// Lets a monster class spawn that the spawn paths refuse, for the scope: the monstats enabled bit
// (CreateUnit, 1.14d mac 002788b4, returns null for a monster without it: firebeast 230, mosquito nest 334),
// and with bLand a monstats2 spawnCol of 1 set to 0 (CreateMonster places spawnCol 1 classes, the frog
// demons 247-249, only on a floor tile flagged as water through FindDiagonalNonCollisionCoords;
// spawnCol 0 is the ordinary 0x3c01 placement). Both rows come back when destroyed.
class MonsterSpawnOverride {
public:
    explicit MonsterSpawnOverride(int32_t nClass, bool bLand = true);
    ~MonsterSpawnOverride();
    MonsterSpawnOverride(const MonsterSpawnOverride &) = delete;
    MonsterSpawnOverride & operator=(const MonsterSpawnOverride &) = delete;

    bool Ok() const { return m_pMonStats != nullptr; }

private:
    D2MonStatsTxt * m_pMonStats = nullptr;
    D2MonStats2Txt * m_pMonStats2 = nullptr;
    std::vector<uint8_t> m_aMonStats;
    std::vector<uint8_t> m_aMonStats2;
};

// Gives a monster an owner as the summon skills do (SrvDoFuncBonePrison in SkillNec.cpp,
// SrvDoFuncSummonShadowClone): AssignMinionOwner, which also stores the game in the monster's AI block that
// AiGeneral::GetOwnerUnit looks the owner up through, then StoreOwner (the owner info and the
// UNITFLAGEX_STOREOWNERINFO bit SUnit::GetOwnerUnit tests). A monster owner also gets the monster on
// its minion list (AddMinionToList), as a boss's minions are. Freeing the units undoes it.
void SetMonsterOwner(::SGAMEDATA * pGame, D2UnitStrc * pMonster, D2UnitStrc * pOwner);

// Puts the realm's callback table back with a system-info source while in scope, so a 0x01 or 0xFD
// system message reaches ProcessClientMessageSystem's 0xFF01 reply (it needs fpReserved2_systemMsg
// and fpServerLogMessage, which the test realm leaves null). The stub fills the info with
// SystemInfoWord(i) words and counts its calls. The previous table comes back when destroyed. The
// QServer the replies go out through is the test server's own (rd_server_create brings it up on the
// test port): a reply to a client id it does not know is dropped and a kill is a no-op.
class SystemMsgScope {
public:
    SystemMsgScope();
    ~SystemMsgScope();
    SystemMsgScope(const SystemMsgScope &) = delete;
    SystemMsgScope & operator=(const SystemMsgScope &) = delete;

    // Times the system-info source was asked since the scope began.
    int32_t Calls() const;
    // A system message as the QServer queues it for ProcessClientMessageSystem: the client id
    // (u32), a byte, the subtype at offset 5, padded to 16 bytes.
    static std::vector<uint8_t> Message(uint32_t nClientId, uint8_t nSubType);
    static uint32_t SystemInfoWord(int32_t i) { return 0x5e570000u + (uint32_t)i; }

private:
    D2BattleNetEventCallbackTable * m_pSaved = nullptr;
    int32_t m_bSavedIsBnet = 0;
    std::vector<uint8_t> m_aTable;
};

// Picks a ground item up to the player's cursor while the player is busy (a trade open, an NPC
// interaction): PickToCursor refuses then (GetPlayerTradeTickOrBusy is nonzero while
// bInteracting is set). The interaction and the cutscene flag are taken off for the pick-up and put
// back after, so the trade stays open with the item on the cursor. True when the item is on it.
bool PickUpDuringTrade(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, D2UnitStrc * pItem);

// A room of eLevel to spawn in and a free spot in it: PopulatedRoom's when the level has one, else
// the level's entry room and the free spot Dungeon::SpawnUnit gives (the way InitLevel places a unit:
// FindSpawnLocationInLevel, then GetFreeCoordinatesWithNeighboorRooms with mask 0x1c09), which also
// serves a town or a level whose monster region rolls nothing. *pPopulated says which one it was.
D2RoomStrc * SpawnRoom(::SGAMEDATA * pGame, int32_t eLevel, int32_t * pX, int32_t * pY, bool * pPopulated = nullptr);

// The deferred inventory pass the frame's unit update runs (ProcessInventoryUpdates, from
// ClearUpdateData): clears the pick-up and put commands (ITEMCMD_*) and flags the item moves left on
// each item on pUnit's update list, deletes the ones marked ITEMCMD_DELETE and empties the list.
// After a GiveItem the item is then as it is a frame later.
void SettleItemCommands(::SGAMEDATA * pGame, D2UnitStrc * pUnit);

// A real player in the shared game: a joined client (TestPlayer, class nClass) moved from the Rogue
// Encampment to level eLevel of Act I as WildernessScope moves one (Blood Moor, 2, by default: the
// level d2common's D2cGetWorld uses). For the cases that need a player unit and would otherwise
// relabel a monster as one. MoveTo puts it on a given subtile of a loaded room. The destructor moves
// it back to town and takes it out of the game (TestPlayer's leave), so it must be destroyed before
// any scope that frees "every unit added since": declare it after a D2cScope or PopulateScope.
//   EngineTest::WorldPlayer tPlayer(0, "wp1");
//   REQUIRE(tPlayer.Ok());
//   tPlayer.MoveTo(nX, nY);
class WorldPlayer {
public:
    WorldPlayer(uint8_t nClass, const char * szName, int32_t eLevel = 2, int32_t nSpawnMasks = kSpawnDefault);
    ~WorldPlayer();
    WorldPlayer(const WorldPlayer &) = delete;
    WorldPlayer & operator=(const WorldPlayer &) = delete;

    bool Ok() const;
    ::SGAMEDATA * Game() const;
    D2UnitStrc * Unit() const;
    D2ClientStrc * Client() const;
    D2GamePlayersTest::TestPlayer & Player() const { return *m_pPlayer; }
    D2RoomStrc * Room() const;
    int32_t X() const;
    int32_t Y() const;
    // Moves the player to subtile (nX, nY) (RelocateUnit, the spot kept as given if free, else the
    // nearest free one) and runs the client update; false when no active room holds the spot.
    bool MoveTo(int32_t nX, int32_t nY);

private:
    std::unique_ptr<D2GamePlayersTest::TestPlayer> m_pPlayer;
    std::unique_ptr<WildernessScope> m_pWild;
};

}  // namespace EngineTest
