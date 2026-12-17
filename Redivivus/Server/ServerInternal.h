// Redivivus' own code, not recovered from any Blizzard binary.
//
// What the server library's three parts share: the public API (ServerApi.cpp), the realm
// callback table the engine calls (ServerRealm.cpp) and the APPMODE_server row that runs the
// server loop (ServerHost.cpp). Nothing here is exported; the library's only exported names
// are the rd_* functions of include/redivivus/server.h.
#pragma once

#include <cstdarg>
#include <cstdint>

#include "Source/D2Headers/d2_platform.h"  // the Win32 surface: LONG, the Interlocked calls
#include "Redivivus/Server/include/redivivus/server.h"

struct D2BattleNetEventCallbackTable;

namespace Redivivus::Server {

// A lock on the Win32 surface every build of the tree has (Windows, Win32Posix), rather than
// <mutex>, whose system headers collide with that surface on macOS. Usable from static
// initialisation on: the section is set up on first use.
class Lock {
public:
    void Enter();
    void Leave();
private:
    void * m_pSection = nullptr;
    volatile LONG m_nInit = 0;
};

class LockGuard {
public:
    explicit LockGuard(Lock & tLock) : m_tLock(tLock) { m_tLock.Enter(); }
    ~LockGuard() { m_tLock.Leave(); }
    LockGuard(const LockGuard &) = delete;
    LockGuard & operator=(const LockGuard &) = delete;
private:
    Lock & m_tLock;
};

// FILETIME for now (100 ns since 1601), as two dwords, low first.
void NowFileTime(uint32_t aFileTime[2]);

// The host's realm, copied at rd_server_create. Never null while a server exists: a server
// created without a realm gets an all-null table.
const rd_realm_callbacks & Realm();

// The process's server handle (the one rd_server_create hands out).
rd_server * Handle();

// True on the thread inside rd_server_run.
bool OnServerThread();

// The engine's realm callback table, built from Realm() (ServerRealm.cpp).
D2BattleNetEventCallbackTable * BuildRealmTable();

// Forgets every join and pending load (ServerRealm.cpp); called when the server stops.
void ResetRealmState();

// The command line the engine is started with, set by rd_server_run.
const char * EngineCommandLine();

// The listener as the config asked for it: the TCP port (4000 when the config left it 0), the
// per-address connection limit to hand the engine (0: leave the engine's own) and whether the
// stream goes out raw.
struct ListenerConfig {
    uint16_t nPort;
    int32_t nConnectionsPerIp;
    bool bRawStream;
};
const ListenerConfig & Listener();

// One pass's host work, run by the server loop at the start of every pass: the functions
// posted with rd_server_post, then the character deliveries that arrived since.
void RunPendingWork();

// Closes the connections whose game logon was refused on an earlier pass (RunPendingWork).
void CloseRefusedLogons();

// Hands one queued character answer to the engine (ServerRealm.cpp). bRefuse: no character.
void DeliverCharacter(rd_request_id nRequestId, const uint8_t * pData, uint32_t nSize, bool bRefuse);

// True while a load_character request with this id waits for its answer (ServerRealm.cpp).
// Any thread.
bool IsRequestPending(rd_request_id nRequestId);

// Called once per pass after the engine's work. True: stop.
bool HostTick();

// The server row counts every pass: whether it ran a game frame, and what its work took
// (rd_server_get_stats). A server row of a host's own calls it too, or its stats stay zero.
void RecordPass(bool bBusy, uint32_t nMicroseconds);

// The config's extra_archives, in order: the data load opens them after the game's own.
uint32_t ExtraArchiveCount();
const char * ExtraArchivePath(uint32_t nIndex);

// True once a stop was requested.
bool StopRequested();

// The result rd_server_run returns, set by the server row.
void SetRunResult(rd_result nResult);

// The game registry: the hash token the engine keys a game by, and the most players the game
// takes, for each game id the library created. Server thread only.
void RegisterGame(rd_game_id nGameId, uint32_t nHashToken, uint32_t nMaxPlayers);
// True when the game holds as many clients as it takes; *pPlayers and *pMaxPlayers say how
// many (a game the library did not create takes the engine's limit).
bool GameIsFull(rd_game_id nGameId, uint32_t * pPlayers, uint32_t * pMaxPlayers);
// The most players the game takes: its creator's choice, or the engine's limit.
uint32_t GameMaxPlayers(rd_game_id nGameId);
void ForgetGame(rd_game_id nGameId);
void ForgetAllGames();
// The id of the game the engine keys by nHashToken, or 0.
rd_game_id GameIdOfHashToken(uint32_t nHashToken);

// The library's log, through the host's log callback (stdout without one). nLevel is RD_LOG_*;
// LogInfo is Log(RD_LOG_INFO, ...).
void LogV(int32_t nLevel, const char * szFormat, va_list args);
void Log(int32_t nLevel, const char * szFormat, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;
void LogInfo(const char * szFormat, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;

// The host's on_halt (ServerHalt.cpp): set before the engine runs; NULL tells nobody.
void SetHaltHandler(void (RD_CALL * pfnOnHalt)(void *, const char *, int32_t, const char *), void * pUser);

}  // namespace Redivivus::Server
