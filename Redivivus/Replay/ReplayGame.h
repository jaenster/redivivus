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
    uint32_t nClients = 0;         // clients put in the server's client tables and D2Net's
                                   // client-to-game table (single player's ID 0: D2Net's default
                                   // token, which stays pointed at this game until changed)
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
// clock read the log does not hold. The logged base replaces the replay's own at the next packet
// or frame.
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

// The network, as a recording or a replay stands in for it: while a Network lives, every packet the
// server sends a client (D2Net's SendPacketToClient: the flush's lists, and the packets sent at
// once, as the state commands are) is one outgoing record, in send order, and the send succeeds as
// single player's loopback always does. Fail(n) fails the next n sends instead (a failed send is
// not sent: the flush keeps the list for its next run and counts the failure in dwPacketsInList).
// One at a time; on the game thread.
class Network {
public:
    Network();
    ~Network();
    Network(const Network &) = delete;
    Network & operator=(const Network &) = delete;
    void Fail(uint32_t nSends) { m_nFail = nSends; }
    // The records since the last Take.
    std::vector<PacketOut> Take();

private:
    friend int32_t NetworkSend(uint8_t, int32_t, const char *, uint32_t);
    std::vector<PacketOut> m_aSent;
    uint32_t m_nFail = 0;
};

// The flush that follows every frame in the original's server loop (QServerDispatchAndCleanup
// after SrvProcessAllGames), as the game's own code runs it for one game (FlushAllClientPackets):
// sFlushClientPackets for each client with the status updates on, so the player's vital stats and
// the nearby unit positions are queued, and every queued list is sent. A frame's outgoing packets
// are those sent from its first packet through this flush: what a recording logs for the frame
// and a replay compares.
void Flush(::SGAMEDATA * pGame);
constexpr const char * kCallbackTableKey = "callbacks";

// The frame period SrvProcessAllGames gates on, in milliseconds (Frames_TimeBetweenFrames, 1.14d
// 0x883d60; 40 at the stock 25 frames a second; Charon's TargetFPS sets it through SetFrameRate):
// the header key and shared global a recording logs it under, and its value in this process. A
// replay does not run SrvProcessAllGames, so the value changes no frame; it says how fast the
// recording ran. A log from before it has neither.
constexpr const char * kFrameTimeKey = "Frames_TimeBetweenFrames";
std::string FrameTime();

// The character saves, as a recording or a replay stands in for the disk: while a SaveFiles lives,
// every save the server writes through SaveToFile (single player and LAN games with no realm:
// SaveGameAllGameTypes's file path) is one record, named kSaveFileName as Charon logs the fwrite at
// 0x5322f3, and no file is written. One at a time; on the game thread.
constexpr const char * kSaveFileName = "save.d2s";
class SaveFiles {
public:
    SaveFiles();
    ~SaveFiles();
    SaveFiles(const SaveFiles &) = delete;
    SaveFiles & operator=(const SaveFiles &) = delete;
    // The saves since the last Take, in the order they were written.
    std::vector<FileOut> Take();

private:
    friend void SaveFileWrite(const char *, const void *, uint32_t);
    std::vector<FileOut> m_aWritten;
};

// Builds the game in pGame (EmptyForRestore'd) from the player's frame zero (Player::Open, before
// the first NextFrame). pFunctions: the log's function IDs (null: this tree's table).
RestoreReport RestoreFrameZero(Player & tPlayer, ::SGAMEDATA * pGame, const FunctionTable * pFunctions = nullptr);

}  // namespace Game
}  // namespace Replay
