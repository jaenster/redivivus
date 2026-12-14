// Redivivus' own code, not recovered from any Blizzard binary.
//
// The game's side of a replay: building a running server game from a log's frame zero alone.
//
// Loading frame zero is the game's creation. The host makes the game's record (its slot in the
// server's game table, its name, token, lock and memory pool: what the host owns); EmptyForRestore
// takes every part of the game the engine put in it back out with the engine's own free functions,
// so nothing the creation rolled or loaded survives; RestoreFrameZero then builds the game from the
// log: every object of the snapshot from the game's own pool, every pointer pointed again, and what
// the snapshot leaves out because it is not game state rebuilt with the game's own functions (the
// allocator in each object that holds one, the tile projects a room loads, the client tables of
// the server). The game then runs as any other: frames, packets, saves, and its destruction.
#pragma once

#include <stdint.h>

#include <string>
#include <vector>

#include "Redivivus/Replay/ReplayRestore.h"
#include "Redivivus/Replay/ReplaySession.h"

struct SGAMEDATA;

namespace Replay {
namespace Game {

// Frees everything the engine put in a newly created game (seed state, timer queue, arena, party,
// regions, quests, NPCs, clients, units, acts) and zeroes every field of the game record that is
// game state; what the host owns (the infra fields) stays. pGame must hold no player.
void EmptyForRestore(::SGAMEDATA * pGame);

struct RestoreReport {
    bool bOk = false;
    std::string sError;
    RestoreResult tCore;
    uint32_t nPoolFields = 0;      // allocator fields pointed at the game's pool
    uint32_t nClients = 0;         // clients put in the server's client tables
    uint32_t nRoomTileProjects = 0;  // rooms whose tile projects were loaded again
    std::string Text() const;
};

// The process-wide counters the game reads that live outside the game record: the seed counter
// of new units, the monster AI command counter, the elemental damage-type round robin, the
// game-token allocator, the DRLG placement flag word, and Fog's high-res timer base
// (gHighResTimerInitTimestamp). A recording logs them, a replay sets them.
//
// The timer base is clock state: GetHighResolutionTime takes a fresh base, with a second
// GetTickCount, when the tick it reads is more than 30 s past the base's. The base is shared by
// every game and thread of the process, so a replay that ran with the base the process holds
// would see a logged tick from before the base (any refresh after it, in the recording itself or
// anywhere else) as nearly 2^32 ms past it, refresh where the recording did not, and ask for a
// clock read the log does not hold. A refresh's seconds come from _time32, which is not captured;
// the logged base replaces the replay's own at the next packet or frame.
std::vector<SharedGlobal> SharedGlobals();

// Those of them a replay sets: all but the game-token allocator (QServerNextToken and
// gaQServerGameTokens), which names the live games of this process and is read only when a game
// is created or the server shuts down; setting it from a log would put the recording's games in
// this process's table. The log still carries it.
std::vector<SharedGlobal> FrameGlobals();

// The host callback table (BattleNetServerService) as the log header names it: "none" when no
// table is installed (Game.exe's own single player: 16 sites branch on the pointer), otherwise the
// offsets of its filled slots ("0x18,0x34,...").
std::string CallbackTableSlots();
constexpr const char * kCallbackTableKey = "callbacks";

// Builds the game in pGame (EmptyForRestore'd) from the player's frame zero (Player::Open, before
// the first NextFrame). pFunctions: the log's function IDs (null: recorded by this build).
RestoreReport RestoreFrameZero(Player & tPlayer, ::SGAMEDATA * pGame, const FunctionTable * pFunctions = nullptr);

}  // namespace Game
}  // namespace Replay
