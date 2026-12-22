// Redivivus' own code, not recovered from any Blizzard binary.
//
// The server library's public functions (include/redivivus/server.h): the process's one
// server, its lifecycle, the work queues other threads feed, and the game calls.
//
// rd_server_run starts the engine the way d2host always has: the game's own entry
// (WinMain on Windows, PreInitApplication elsewhere) with "-server" last on its command
// line, which reaches the APPMODE_server row; that row (ServerHost.cpp) loads the data and
// runs the loop, and calls back here once per pass.
#if defined(_WIN32)
#include <windows.h>
#else
#include <cstdlib>  // setenv
#endif

// No <string>, <vector> or <mutex> here: on macOS their system headers collide with the Win32
// surface every unit of the tree is compiled against. Plain C memory and the surface's own
// critical sections do instead.
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Game/D2Game.h"  // D2SCmdChatStartStrc
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/SCmd.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Net/D2Net.h"
#include "Source/Fog/Fog.h"  // D2MemoryManagerStrc
#include "Source/D2Headers/D2MaxPlayers.h"
#include "Redivivus/Server/PandemoniumEvent.h"
#include "Redivivus/Server/ServerInternal.h"
#include "Redivivus/Server/ServerListen6.h"

#if defined(_WIN32)
extern "C" int32_t __stdcall WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int32_t nShowCmd);
#else
namespace Game::Main { void __fastcall PreInitApplication(int32_t argc, char * * argv); }
#endif

struct rd_server {
    int nUnused;
};

// Fog's pool managers (Fog/Memory.cpp; its Memory.data.h is Fog's own to include).
namespace Fog::Memory { extern D2MemoryManagerStrc pGlobalPoolSystem; }

namespace Redivivus::Server {
namespace {

namespace GS = D2Game::GAME::Server;

// The game ids D2Game hands out: its game table's slots (Server.cpp gaQServerGameTokens).
constexpr rd_game_id kServerGameSlots = 1024;

enum Stage : LONG { kStageNone, kStageCreated, kStageRunning, kStageStopped, kStageDestroyed };

// The queues other threads feed: singly linked, appended at the tail, taken whole.
struct PostedWork {
    PostedWork * pNext;
    void (RD_CALL * fn)(void *);
    void * pUser;
};

struct Delivery {
    Delivery * pNext;
    rd_request_id nRequestId;
    bool bRefuse;
    uint32_t nSize;
    uint8_t aData[1];  // nSize bytes
};

template <typename T>
struct Queue {
    T * pHead = nullptr;
    T * pTail = nullptr;

    void Push(T * p) {
        p->pNext = nullptr;
        if (pTail) {
            pTail->pNext = p;
        } else {
            pHead = p;
        }
        pTail = p;
    }

    T * TakeAll() {
        T * p = pHead;
        pHead = pTail = nullptr;
        return p;
    }

    static void FreeList(T * p) {
        while (p) {
            T * pNext = p->pNext;
            free(p);
            p = pNext;
        }
    }
};

char * CopyString(const char * sz) {
    const size_t n = sz ? strlen(sz) : 0;
    char * p = (char *)malloc(n + 1);
    if (p) {
        if (n) {
            memcpy(p, sz, n);
        }
        p[n] = '\0';
    }
    return p;
}

struct GameEntry {
    rd_game_id nGameId;
    uint32_t nHashToken;
    uint32_t nMaxPlayers;  // 1..D2_MAX_PLAYERS
};

struct ServerState {
    rd_server tHandle = {};
    volatile LONG eStage = kStageNone;
    volatile LONG bStop = 0;
    DWORD dwServerThread = 0;

    // The config's strings, owned here.
    char * szDataDir = nullptr;
    char * szEngineArgs = nullptr;
    char * szCommandLine = nullptr;
    uint32_t nMaxGames = RD_ENGINE_MAX_GAMES;
    ListenerConfig tListener = {4000, 0, false};
    uint32_t nSaveIntervalFrames = 0;  // 0: the engine's own
    uint32_t nEmptyGameIdleMs = 0;     // 0: the engine's own
    bool bKeepYoungGames = false;      // true: the engine's young-game rule off
    bool bListen6 = false;             // listen_address "::": the IPv6 front too
    char * aszExtraArchives[RD_MAX_EXTRA_ARCHIVES] = {};
    uint32_t nExtraArchives = 0;
    rd_log_fn pfnLog = nullptr;
    void * pLogUser = nullptr;
    rd_realm_callbacks tRealm = {};

    Lock tQueueLock;                  // guards aPosted and aDeliveries
    Queue<PostedWork> tPosted;
    Queue<Delivery> tDeliveries;

    GameEntry aGames[RD_ENGINE_MAX_GAMES];  // server thread only
    uint32_t nGames = 0;
    uint64_t nPasses = 0;                   // server thread only, as the three below
    uint64_t nBusyPasses = 0;
    uint32_t nLastPassUs = 0;
    uint32_t nMaxPassUs = 0;
    rd_result nRunResult = RD_ERR_ENGINE;
};

// Never destroyed: the engine is not restartable, and a post or a log arriving during
// process exit must still find valid state.
ServerState & State() {
    static ServerState * pState = new ServerState();
    return *pState;
}

LONG GetStage() {
    return InterlockedCompareExchange(&State().eStage, 0, 0);
}

void SetStage(LONG eStage) {
    InterlockedExchange(&State().eStage, eStage);
}

// Moves the stage from eFrom to eTo; false when it was not eFrom.
bool MoveStage(LONG eFrom, LONG eTo) {
    return InterlockedCompareExchange(&State().eStage, eTo, eFrom) == eFrom;
}

bool IsServer(rd_server * pServer) {
    return pServer && pServer == &State().tHandle && GetStage() != kStageDestroyed;
}

// The default log: one timestamped line on stdout, flushed at once.
void StdoutLog(int32_t nLevel, const char * szMessage) {
    char szTime[32];
    const time_t tNow = time(nullptr);
    const struct tm * pNow = localtime(&tNow);
    if (!pNow || !strftime(szTime, sizeof(szTime), "%Y-%m-%d %H:%M:%S", pNow)) {
        szTime[0] = '\0';
    }
    static const char * const kLevels[] = {"error", "warn", "info", "debug"};
    printf("%s rd_server %s: %s\n", szTime, (nLevel >= 0 && nLevel <= 3) ? kLevels[nLevel] : "?", szMessage);
    fflush(stdout);
}

void CopyField(char * szOut, size_t nSize, const char * szIn) {
    size_t n = 0;
    if (szIn) {
        for (; n + 1 < nSize && szIn[n]; n++) {
            szOut[n] = szIn[n];
        }
    }
    memset(szOut + n, 0, nSize - n);
}

// The game's entry in the registry, null for a game the library did not create.
const GameEntry * FindGame(rd_game_id nGameId) {
    ServerState & s = State();
    for (uint32_t i = 0; i < s.nGames; i++) {
        if (s.aGames[i].nGameId == nGameId) {
            return &s.aGames[i];
        }
    }
    return nullptr;
}

// Fills info_size bytes at pOut (at least RD_GAME_INFO_SIZE_V1): the fields this library knows
// that fit, zeros past them.
void FillGameInfo(const D2QServerGameStatsStrc & tStats, rd_game_info * pOutSized, uint32_t nInfoSize) {
    rd_game_info tInfo;
    rd_game_info * pOut = &tInfo;
    memset(pOut, 0, sizeof(*pOut));
    pOut->game_id = (rd_game_id)(uint16_t)tStats.nServerToken;
    CopyField(pOut->name, sizeof(pOut->name), tStats.szGameName);
    CopyField(pOut->password, sizeof(pOut->password), tStats.szPassword);
    CopyField(pOut->description, sizeof(pOut->description), tStats.szDescription);
    const uint32_t nFlags = (uint32_t)tStats.eArenaFlags;
    pOut->difficulty = (nFlags >> 12) & 7;
    pOut->expansion = (nFlags & ARENAFLAG_Expansion) ? 1 : 0;
    pOut->hardcore = (nFlags & 0x800) ? 1 : 0;
    pOut->ladder = tStats.nLadder ? 1 : 0;
    pOut->players = tStats.nClientCount > 0 ? (uint32_t)tStats.nClientCount : 0;
    pOut->game_seconds = tStats.nGameFrameDiv100 > 0 ? (uint32_t)tStats.nGameFrameDiv100 * 4 : 0;
    pOut->max_players = GameMaxPlayers(pOut->game_id);
    pOut->seed = (uint32_t)tStats.nSeedLow;
    const uint32_t nKnown = nInfoSize < sizeof(tInfo) ? nInfoSize : (uint32_t)sizeof(tInfo);
    memcpy(pOutSized, &tInfo, nKnown);
    if (nInfoSize > nKnown) {
        memset((char *)pOutSized + nKnown, 0, nInfoSize - nKnown);
    }
}

}  // namespace

// ---------------------------------------------------------------------------------------
// Shared with the server row and the realm table (ServerInternal.h).
// ---------------------------------------------------------------------------------------
void Lock::Enter() {
    if (InterlockedCompareExchange(&m_nInit, 1, 0) == 0) {
        CRITICAL_SECTION * pSection = new CRITICAL_SECTION;
        InitializeCriticalSection(pSection);
        m_pSection = pSection;
        InterlockedExchange(&m_nInit, 2);
    }
    while (InterlockedCompareExchange(&m_nInit, 2, 2) != 2) {
        Sleep(0);
    }
    EnterCriticalSection((CRITICAL_SECTION *)m_pSection);
}

void Lock::Leave() {
    LeaveCriticalSection((CRITICAL_SECTION *)m_pSection);
}

void NowFileTime(uint32_t aFileTime[2]) {
    // 100 ns intervals from 1601-01-01 to 1970-01-01, then the seconds since.
    const uint64_t n = ((uint64_t)time(nullptr) + 11644473600ull) * 10000000ull;
    aFileTime[0] = (uint32_t)n;
    aFileTime[1] = (uint32_t)(n >> 32);
}

rd_server * Handle() {
    return &State().tHandle;
}

const rd_realm_callbacks & Realm() {
    return State().tRealm;
}

bool OnServerThread() {
    return GetStage() == kStageRunning && GetCurrentThreadId() == State().dwServerThread;
}

const ListenerConfig & Listener() {
    return State().tListener;
}

const char * EngineCommandLine() {
    return State().szCommandLine ? State().szCommandLine : "";
}

bool StopRequested() {
    return InterlockedCompareExchange(&State().bStop, 0, 0) != 0;
}

void SetRunResult(rd_result nResult) {
    State().nRunResult = nResult;
}

void RunPendingWork() {
    ServerState & s = State();
    CloseRefusedLogons();
    PostedWork * pPosted;
    Delivery * pDeliveries;
    {
        LockGuard tLock(s.tQueueLock);
        pPosted = s.tPosted.TakeAll();
        pDeliveries = s.tDeliveries.TakeAll();
    }
    for (PostedWork * w = pPosted; w; w = w->pNext) {
        w->fn(w->pUser);
    }
    for (Delivery * d = pDeliveries; d; d = d->pNext) {
        DeliverCharacter(d->nRequestId, d->aData, d->nSize, d->bRefuse);
    }
    Queue<PostedWork>::FreeList(pPosted);
    Queue<Delivery>::FreeList(pDeliveries);
}

bool HostTick() {
    const rd_realm_callbacks & r = Realm();
    if (r.on_tick && r.on_tick(r.user)) {
        InterlockedExchange(&State().bStop, 1);
    }
    return StopRequested();
}

uint32_t ExtraArchiveCount() {
    return State().nExtraArchives;
}

const char * ExtraArchivePath(uint32_t nIndex) {
    const ServerState & s = State();
    return nIndex < s.nExtraArchives ? s.aszExtraArchives[nIndex] : nullptr;
}

void RecordPass(bool bBusy, uint32_t nMicroseconds) {
    ServerState & s = State();
    s.nPasses++;
    if (bBusy) {
        s.nBusyPasses++;
    }
    s.nLastPassUs = nMicroseconds;
    if (nMicroseconds > s.nMaxPassUs) {
        s.nMaxPassUs = nMicroseconds;
    }
}

void RegisterGame(rd_game_id nGameId, uint32_t nHashToken, uint32_t nMaxPlayers) {
    ForgetGame(nGameId);
    ServerState & s = State();
    if (s.nGames < RD_ENGINE_MAX_GAMES) {
        s.aGames[s.nGames].nGameId = nGameId;
        s.aGames[s.nGames].nHashToken = nHashToken;
        s.aGames[s.nGames].nMaxPlayers = nMaxPlayers;
        s.nGames++;
    }
}

uint32_t GameMaxPlayers(rd_game_id nGameId) {
    const GameEntry * pEntry = FindGame(nGameId);
    return pEntry ? pEntry->nMaxPlayers : D2_MAX_PLAYERS;
}

bool GameIsFull(rd_game_id nGameId, uint32_t * pPlayers, uint32_t * pMaxPlayers) {
    *pPlayers = 0;
    *pMaxPlayers = GameMaxPlayers(nGameId);
    if (nGameId == 0 || nGameId > kServerGameSlots) {
        return false;
    }
    D2QServerGameStatsStrc tStats;
    memset(&tStats, 0, sizeof(tStats));
    if (!GS::QServerExportGameStats((uint16_t)nGameId, &tStats) || (uint16_t)tStats.nServerToken != (uint16_t)nGameId) {
        return false;
    }
    *pPlayers = tStats.nClientCount > 0 ? (uint32_t)tStats.nClientCount : 0;
    return *pPlayers >= *pMaxPlayers;
}

void ForgetGame(rd_game_id nGameId) {
    ServerState & s = State();
    for (uint32_t i = 0; i < s.nGames; i++) {
        if (s.aGames[i].nGameId == nGameId) {
            s.aGames[i] = s.aGames[--s.nGames];
            return;
        }
    }
}

void ForgetAllGames() {
    State().nGames = 0;
}

rd_game_id GameIdOfHashToken(uint32_t nHashToken) {
    const ServerState & s = State();
    for (uint32_t i = 0; nHashToken && i < s.nGames; i++) {
        if (s.aGames[i].nHashToken == nHashToken) {
            return s.aGames[i].nGameId;
        }
    }
    return 0;
}

void LogV(int32_t nLevel, const char * szFormat, va_list args) {
    char szLine[1024];
    vsnprintf(szLine, sizeof(szLine), szFormat, args);
    ServerState & s = State();
    if (s.pfnLog) {
        s.pfnLog(s.pLogUser, nLevel, szLine);
    } else {
        StdoutLog(nLevel, szLine);
    }
}

void Log(int32_t nLevel, const char * szFormat, ...) {
    va_list args;
    va_start(args, szFormat);
    LogV(nLevel, szFormat, args);
    va_end(args);
}

void LogInfo(const char * szFormat, ...) {
    va_list args;
    va_start(args, szFormat);
    LogV(RD_LOG_INFO, szFormat, args);
    va_end(args);
}

}  // namespace Redivivus::Server

// ---------------------------------------------------------------------------------------
// The public API.
// ---------------------------------------------------------------------------------------
using namespace Redivivus::Server;

extern "C" {

RD_SERVER_API const char * RD_CALL rd_result_string(rd_result nResult) {
    switch (nResult) {
        case RD_OK: return "ok";
        case RD_ERR_INVALID_ARGUMENT: return "invalid argument";
        case RD_ERR_VERSION: return "API version mismatch";
        case RD_ERR_STATE: return "wrong server state";
        case RD_ERR_WRONG_THREAD: return "not on the server thread";
        case RD_ERR_DATA: return "the game data did not load";
        case RD_ERR_FULL: return "the server is full";
        case RD_ERR_NAME_TAKEN: return "a game of that name runs";
        case RD_ERR_NOT_FOUND: return "not found";
        case RD_ERR_ENGINE: return "the engine refused";
        case RD_ERR_NO_MEMORY: return "out of memory";
        case RD_ERR_UNSUPPORTED: return "not supported by this build";
        default: return "unknown result";
    }
}

RD_SERVER_API uint32_t RD_CALL rd_server_api_version(void) {
    return RD_SERVER_API_VERSION;
}

RD_SERVER_API void RD_CALL rd_server_config_init(rd_server_config * pConfig) {
    if (!pConfig) {
        return;
    }
    memset(pConfig, 0, sizeof(*pConfig));
    pConfig->api_version = RD_SERVER_API_VERSION;
    pConfig->struct_size = (uint32_t)sizeof(*pConfig);
    pConfig->realm_size = (uint32_t)sizeof(rd_realm_callbacks);
}

RD_SERVER_API uint32_t RD_CALL rd_server_config_size(void) {
    return (uint32_t)sizeof(rd_server_config);
}

RD_SERVER_API rd_result RD_CALL rd_server_create(const rd_server_config * pConfig, const rd_realm_callbacks * pRealm,
                                                 rd_server ** ppOut) {
    if (!pConfig || !ppOut) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    *ppOut = nullptr;
    if (pConfig->api_version != RD_SERVER_API_VERSION) {
        return RD_ERR_VERSION;
    }
    if (pConfig->struct_size < RD_SERVER_CONFIG_SIZE_V1) {
        return RD_ERR_VERSION;
    }
    // A host built against an earlier header passes a shorter struct: the fields past its end
    // are not its, and take their defaults.
    rd_server_config tConfig;
    memset(&tConfig, 0, sizeof(tConfig));
    memcpy(&tConfig, pConfig, pConfig->struct_size < sizeof(tConfig) ? pConfig->struct_size : sizeof(tConfig));
    pConfig = &tConfig;
    // Every interface, IPv4 (the engine's own listener), or with "::" IPv6 as well.
    const bool bListen6 = pConfig->listen_address && strcmp(pConfig->listen_address, "::") == 0;
    if (pConfig->listen_address && *pConfig->listen_address && !bListen6 &&
        strcmp(pConfig->listen_address, "0.0.0.0") != 0) {
        return RD_ERR_UNSUPPORTED;
    }
    if (pConfig->raw_stream > 1 || pConfig->keep_young_games > 1 || pConfig->pandemonium_event > 1 ||
        pConfig->save_interval_frames > 0x7fffffff ||
        (pConfig->realm_size && pConfig->realm_size < RD_REALM_CALLBACKS_SIZE_V1)) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    if (pConfig->extra_archive_count > RD_MAX_EXTRA_ARCHIVES ||
        (pConfig->extra_archive_count && !pConfig->extra_archives)) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    for (uint32_t i = 0; i < pConfig->extra_archive_count; i++) {
        // The engine keeps an archive's path in MAX_PATH bytes (D2FogArchiveStrc).
        const char * sz = pConfig->extra_archives[i];
        if (!sz || !*sz || strlen(sz) >= MAX_PATH) {
            return RD_ERR_INVALID_ARGUMENT;
        }
    }
    ServerState & s = State();
    if (!MoveStage(kStageNone, kStageCreated)) {
        return RD_ERR_STATE;
    }
    s.szDataDir = CopyString(pConfig->data_dir);
    s.szEngineArgs = CopyString(pConfig->engine_args);
    s.nMaxGames = (pConfig->max_games == 0 || pConfig->max_games > RD_ENGINE_MAX_GAMES)
        ? RD_ENGINE_MAX_GAMES : pConfig->max_games;
    s.pfnLog = pConfig->log;
    s.pLogUser = pConfig->log_user;
    s.tListener.nPort = pConfig->listen_port ? pConfig->listen_port : 4000;
    s.tListener.nConnectionsPerIp = pConfig->connections_per_ip;
    s.tListener.bRawStream = pConfig->raw_stream != 0;
    Redivivus::PandemoniumEvent::SetEnabled(pConfig->pandemonium_event != 0);
    s.nSaveIntervalFrames = pConfig->save_interval_frames;
    s.nEmptyGameIdleMs = pConfig->empty_game_idle_ms;
    s.bKeepYoungGames = pConfig->keep_young_games != 0;
    s.bListen6 = bListen6;
    SetHaltHandler(pConfig->on_halt, pConfig->halt_user);
    s.nExtraArchives = pConfig->extra_archive_count;
    for (uint32_t i = 0; i < s.nExtraArchives; i++) {
        s.aszExtraArchives[i] = CopyString(pConfig->extra_archives[i]);
    }
    // The realm table as far as the host has it: a host built against an earlier header has a
    // shorter one, and the callbacks past its end are NULL.
    memset(&s.tRealm, 0, sizeof(s.tRealm));
    if (pRealm) {
        const size_t nRealmSize = pConfig->realm_size ? pConfig->realm_size : RD_REALM_CALLBACKS_SIZE_V1;
        memcpy(&s.tRealm, pRealm, nRealmSize < sizeof(s.tRealm) ? nRealmSize : sizeof(s.tRealm));
    }
    *ppOut = &s.tHandle;
    return RD_OK;
}

RD_SERVER_API rd_result RD_CALL rd_server_run(rd_server * pServer) {
    if (!IsServer(pServer)) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    ServerState & s = State();
    s.dwServerThread = GetCurrentThreadId();
    if (!MoveStage(kStageCreated, kStageRunning)) {
        return RD_ERR_STATE;
    }

    if (s.szDataDir && *s.szDataDir) {
#if defined(_WIN32)
        // The engine opens the archives by bare name first (FindMpqFromDiskOrCd), so the
        // data folder has to be the current one.
        if (!SetCurrentDirectoryA(s.szDataDir)) {
            Log(RD_LOG_ERROR, "data_dir %s cannot be made the current directory", s.szDataDir);
        }
#else
        // Win32Posix's MPQ folder: D2_MPQ_DIR first, read once at the first archive opened.
        setenv("D2_MPQ_DIR", s.szDataDir, 1);
#endif
    }

    // The game picks its app mode from the command line, the last one winning, and the
    // server has only the server mode: -server goes last.
    {
        const char * szArgs = s.szEngineArgs ? s.szEngineArgs : "";
        const size_t nSize = strlen(szArgs) + sizeof(" ") + sizeof(" -server");
        s.szCommandLine = (char *)malloc(nSize);
        if (!s.szCommandLine) {
            SetStage(kStageStopped);
            return RD_ERR_NO_MEMORY;
        }
        snprintf(s.szCommandLine, nSize, " %s -server", szArgs);
    }
    s.nRunResult = RD_ERR_ENGINE;
    // What the config sets of what the engine has as constants, before the engine runs.
    GS::SetServerSaveIntervalFrames(s.nSaveIntervalFrames);
    GS::SetServerEmptyGameIdleMs(s.nEmptyGameIdleMs);
    GS::SetServerYoungGameRule(!s.bKeepYoungGames);
    // The IPv6 front, which splices to the engine's IPv4 listener once that is up. Without IPv6
    // the server still runs, on IPv4.
    if (s.bListen6) {
        char szError[128];
        if (RedivivusServer_Listen6Start(s.tListener.nPort, szError, sizeof(szError)) == 0) {
            Log(RD_LOG_INFO, "listening on [::]:%u too (IPv6 clients reach the engine as 127.0.0.1)", (unsigned)s.tListener.nPort);
        } else {
            Log(RD_LOG_ERROR, "listen_address \"::\": %s; IPv4 only", szError);
        }
    }
#if defined(_WIN32)
    // The engine may write into the line it parses: it gets a copy.
    char * szCmdLine = CopyString(s.szCommandLine);
    WinMain(GetModuleHandleA(nullptr), nullptr, szCmdLine, SW_SHOWDEFAULT);
    free(szCmdLine);
#else
    // The engine may write into the line it parses: it gets a copy.
    char * szCmdLine = CopyString(s.szCommandLine);
    char szProgram[] = "d2server";
    char * aszArgv[2] = {szProgram, szCmdLine};
    Game::Main::PreInitApplication(2, aszArgv);
    free(szCmdLine);
#endif
    RedivivusServer_Listen6Stop();
    SetStage(kStageStopped);
    ForgetAllGames();
    ResetRealmState();
    {
        LockGuard tLock(s.tQueueLock);
        Queue<PostedWork>::FreeList(s.tPosted.TakeAll());
        Queue<Delivery>::FreeList(s.tDeliveries.TakeAll());
    }
    return s.nRunResult;
}

RD_SERVER_API void RD_CALL rd_server_request_stop(rd_server * pServer) {
    if (pServer == &State().tHandle) {
        InterlockedExchange(&State().bStop, 1);
    }
}

RD_SERVER_API rd_result RD_CALL rd_server_post(rd_server * pServer, void (RD_CALL * fn)(void *), void * pUser) {
    if (!IsServer(pServer) || !fn) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    ServerState & s = State();
    LockGuard tLock(s.tQueueLock);
    const LONG eStage = GetStage();
    if (eStage != kStageCreated && eStage != kStageRunning) {
        return RD_ERR_STATE;
    }
    PostedWork * w = (PostedWork *)malloc(sizeof(PostedWork));
    if (!w) {
        return RD_ERR_NO_MEMORY;
    }
    w->fn = fn;
    w->pUser = pUser;
    s.tPosted.Push(w);
    return RD_OK;
}

RD_SERVER_API void RD_CALL rd_server_destroy(rd_server * pServer) {
    if (!IsServer(pServer)) {
        return;
    }
    ServerState & s = State();
    if (GetStage() == kStageRunning) {
        // Destroying a running server is a host bug; stopping it is the safe reading.
        InterlockedExchange(&s.bStop, 1);
        return;
    }
    LockGuard tLock(s.tQueueLock);
    Queue<PostedWork>::FreeList(s.tPosted.TakeAll());
    Queue<Delivery>::FreeList(s.tDeliveries.TakeAll());
    SetStage(kStageDestroyed);
}

RD_SERVER_API rd_result RD_CALL rd_server_set_empty_game_idle(rd_server * pServer, uint32_t nMilliseconds) {
    if (!IsServer(pServer)) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    if (!OnServerThread()) {
        return RD_ERR_WRONG_THREAD;
    }
    GS::SetServerEmptyGameIdleMs(nMilliseconds);
    return RD_OK;
}

RD_SERVER_API rd_result RD_CALL rd_server_get_stats(rd_server * pServer, rd_server_stats * pOut) {
    if (!IsServer(pServer) || !pOut || pOut->struct_size < RD_SERVER_STATS_SIZE_V1) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    if (!OnServerThread()) {
        return RD_ERR_WRONG_THREAD;
    }
    const ServerState & s = State();
    rd_server_stats t;
    memset(&t, 0, sizeof(t));
    t.struct_size = pOut->struct_size;
    t.passes = s.nPasses;
    t.busy_passes = s.nBusyPasses;
    t.last_pass_us = s.nLastPassUs;
    t.max_pass_us = s.nMaxPassUs;
    // Taken: every manager Fog handed out, less the ones on its free list. Games come and go on
    // this thread, so the two agree here.
    const D2MemoryManagerStrc & tPools = Fog::Memory::pGlobalPoolSystem;
    t.pool_managers_total = (uint32_t)(sizeof(tPools.pManagers) / sizeof(tPools.pManagers[0]));
    if (tPools.bInit) {
        t.pool_managers_in_use = (uint32_t)(tPools.nManagers - (int)tPools.nFreeManagerIndex);
    }
    memcpy(pOut, &t, pOut->struct_size < sizeof(t) ? pOut->struct_size : sizeof(t));
    return RD_OK;
}

RD_SERVER_API rd_result RD_CALL rd_game_create(rd_server * pServer, const rd_game_params * pParams, rd_game_id * pOutGameId) {
    return rd_game_create_ex(pServer, pParams, (uint32_t)RD_GAME_PARAMS_SIZE_V1, pOutGameId);
}

RD_SERVER_API rd_result RD_CALL rd_game_create_ex(rd_server * pServer, const rd_game_params * pParamsSized, uint32_t nParamsSize,
                                                  rd_game_id * pOutGameId) {
    if (pOutGameId) {
        *pOutGameId = 0;
    }
    if (!IsServer(pServer) || !pParamsSized || !pOutGameId || nParamsSize < RD_GAME_PARAMS_SIZE_V1) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    // The host's struct as far as it reaches, the defaults past it.
    rd_game_params tParams;
    memset(&tParams, 0, sizeof(tParams));
    memcpy(&tParams, pParamsSized, nParamsSize < sizeof(tParams) ? nParamsSize : sizeof(tParams));
    const rd_game_params * pParams = &tParams;
    if (!pParams->name || !*pParams->name) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    *pOutGameId = 0;
    if (!OnServerThread()) {
        return RD_ERR_WRONG_THREAD;
    }
    if (strlen(pParams->name) >= RD_GAME_NAME_MAX || pParams->difficulty > 2 ||
        (pParams->password && strlen(pParams->password) >= RD_GAME_PASSWORD_MAX) ||
        (pParams->description && strlen(pParams->description) >= RD_GAME_DESC_MAX) || pParams->seed == 0xffffffffu) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    ServerState & s = State();
    if (s.nGames >= s.nMaxGames) {
        return RD_ERR_FULL;
    }
    char szName[RD_GAME_NAME_MAX];
    char szPassword[RD_GAME_PASSWORD_MAX];
    char szDescription[RD_GAME_DESC_MAX];
    CopyField(szName, sizeof(szName), pParams->name);
    CopyField(szPassword, sizeof(szPassword), pParams->password);
    CopyField(szDescription, sizeof(szDescription), pParams->description);
    // A taken name is refused here: the engine's own de-duplication (SetGameName) formats
    // the name pointer into a fixed buffer, and a host wants to know anyway.
    if (!GS::CheckIfGameNameExistsSafely(szName)) {
        return RD_ERR_NAME_TAKEN;
    }
    // The game's flags: difficulty in bits 12-14, bit 2 (client updates, without which the
    // first update of the game halts), hardcore, expansion, and bit 21, the ladder bit the
    // engine checks every joining character against. Ladder also goes in as its own
    // argument, which only lands in pGame->nLadder.
    uint32_t nFlags = (pParams->difficulty << 12) | 0x04;
    if (pParams->expansion) {
        nFlags |= ARENAFLAG_Expansion;
    }
    if (pParams->hardcore) {
        nFlags |= 0x800;
    }
    if (pParams->ladder) {
        nFlags |= 0x200000;
    }
    uint16_t nServerToken = 0;
    // The engine's forced seed (RollSeed takes it for the game it creates; -1 rolls one), for this
    // game only.
    if (pParams->seed) {
        GS::SetForcedGameSeed(pParams->seed);
    }
    const uint32_t bCreated = GS::CreateBattleNetGame(szName, szPassword, szDescription, (eD2ArenaFlags)nFlags,
        0, 0, pParams->ladder ? 1 : 0, &nServerToken);
    if (pParams->seed) {
        GS::SetForcedGameSeed(0xffffffffu);
    }
    if (!bCreated || !nServerToken) {
        Log(RD_LOG_WARN, "game %s: the engine did not create it", szName);
        return RD_ERR_ENGINE;
    }
    const uint32_t nHashToken = GS::QServerFindGameTokenByName(szName);
    const uint32_t nMaxPlayers = pParams->max_players && pParams->max_players < D2_MAX_PLAYERS ? pParams->max_players : D2_MAX_PLAYERS;
    RegisterGame(nServerToken, nHashToken, nMaxPlayers);
    *pOutGameId = nServerToken;
    Log(RD_LOG_INFO, "game %s created: id %u, flags 0x%x, %u players", szName, (unsigned)nServerToken, (unsigned)nFlags,
        (unsigned)nMaxPlayers);
    return RD_OK;
}

RD_SERVER_API rd_result RD_CALL rd_game_close(rd_server * pServer, rd_game_id nGameId) {
    if (!IsServer(pServer)) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    if (!OnServerThread()) {
        return RD_ERR_WRONG_THREAD;
    }
    uint32_t nHashToken = 0;
    for (uint32_t i = 0; i < State().nGames; i++) {
        if (State().aGames[i].nGameId == nGameId) {
            nHashToken = State().aGames[i].nHashToken;
        }
    }
    ::SGAMEDATA * pGame = nHashToken ? GS::QServerFindAndLockGame(nHashToken) : nullptr;
    if (!pGame) {
        return RD_ERR_NOT_FOUND;
    }
    if (pGame->nServerToken != (uint16_t)nGameId) {
        GS::Unlock(pGame);
        return RD_ERR_NOT_FOUND;
    }
    // Each player leaves as a dropped connection does (DisconnectClient: the leave
    // event to the others, the save, the realm's leave, the connection closed); then the
    // empty game goes the way the engine's own idle cleanup sends it.
    D2ClientStrc * pClient = pGame->pClient;
    while (pClient) {
        D2ClientStrc * pNext = pClient->pNext;
        GS::DisconnectClient(pGame, pClient, 0);
        pClient = pNext;
    }
    GS::Unlock(pGame);
    GS::QServerDestroyGameByToken(nHashToken);
    ForgetGame(nGameId);
    return RD_OK;
}

RD_SERVER_API uint32_t RD_CALL rd_game_list(rd_server * pServer, rd_game_info * pOut, uint32_t nCapacity) {
    return rd_game_list_ex(pServer, pOut, nCapacity, (uint32_t)RD_GAME_INFO_SIZE_V1);
}

RD_SERVER_API uint32_t RD_CALL rd_game_list_ex(rd_server * pServer, rd_game_info * pOut, uint32_t nCapacity, uint32_t nInfoSize) {
    if (!IsServer(pServer) || !OnServerThread() || (!pOut && nCapacity) || nInfoSize < RD_GAME_INFO_SIZE_V1) {
        return 0;
    }
    uint16_t aIds[1024];
    const int32_t nIds = GS::QServerFillServerTokenArray(aIds, 1024);
    if (!pOut) {
        return nIds > 0 ? (uint32_t)nIds : 0;
    }
    uint32_t nWritten = 0;
    for (int32_t i = 0; i < nIds && nWritten < nCapacity; i++) {
        D2QServerGameStatsStrc tStats;
        memset(&tStats, 0, sizeof(tStats));
        if (GS::QServerExportGameStats(aIds[i], &tStats)) {
            FillGameInfo(tStats, (rd_game_info *)((char *)pOut + (size_t)nWritten * nInfoSize), nInfoSize);
            nWritten++;
        }
    }
    return nWritten;
}

RD_SERVER_API rd_result RD_CALL rd_game_get(rd_server * pServer, rd_game_id nGameId, rd_game_info * pOut) {
    return rd_game_get_ex(pServer, nGameId, pOut, (uint32_t)RD_GAME_INFO_SIZE_V1);
}

RD_SERVER_API rd_result RD_CALL rd_game_get_ex(rd_server * pServer, rd_game_id nGameId, rd_game_info * pOut, uint32_t nInfoSize) {
    if (!IsServer(pServer) || !pOut || nGameId == 0 || nGameId > 0xffff || nInfoSize < RD_GAME_INFO_SIZE_V1) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    if (!OnServerThread()) {
        return RD_ERR_WRONG_THREAD;
    }
    // QServerExportGameStats indexes D2Game's game table (gaQServerGameTokens, 1024 slots)
    // with the id unchecked: an id past it is no game, not a read past the table.
    if (nGameId > kServerGameSlots) {
        return RD_ERR_NOT_FOUND;
    }
    D2QServerGameStatsStrc tStats;
    memset(&tStats, 0, sizeof(tStats));
    if (!GS::QServerExportGameStats((uint16_t)nGameId, &tStats) || (uint16_t)tStats.nServerToken != (uint16_t)nGameId) {
        return RD_ERR_NOT_FOUND;
    }
    FillGameInfo(tStats, pOut, nInfoSize);
    return RD_OK;
}

static rd_result QueueDelivery(rd_server * pServer, rd_request_id nRequestId, const uint8_t * pData, uint32_t nSize, bool bRefuse) {
    if (!IsServer(pServer)) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    if (!bRefuse && (!pData || nSize == 0 || nSize > RD_CHARACTER_SAVE_MAX)) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    if (!IsRequestPending(nRequestId)) {
        return RD_ERR_NOT_FOUND;
    }
    ServerState & s = State();
    Delivery * d = (Delivery *)malloc(offsetof(Delivery, aData) + (bRefuse ? 1 : nSize));
    if (!d) {
        return RD_ERR_NO_MEMORY;
    }
    d->nRequestId = nRequestId;
    d->bRefuse = bRefuse;
    d->nSize = bRefuse ? 0 : nSize;
    if (!bRefuse) {
        memcpy(d->aData, pData, nSize);
    }
    LockGuard tLock(s.tQueueLock);
    if (GetStage() != kStageRunning) {
        free(d);
        return RD_ERR_STATE;
    }
    s.tDeliveries.Push(d);
    return RD_OK;
}

RD_SERVER_API rd_result RD_CALL rd_character_deliver(rd_server * pServer, rd_request_id nRequestId,
                                                     const uint8_t * pData, uint32_t nSize) {
    return QueueDelivery(pServer, nRequestId, pData, nSize, false);
}

RD_SERVER_API rd_result RD_CALL rd_character_refuse(rd_server * pServer, rd_request_id nRequestId) {
    return QueueDelivery(pServer, nRequestId, nullptr, 0, true);
}

RD_SERVER_API rd_result RD_CALL rd_player_kick(rd_server * pServer, const char * szCharName) {
    if (!IsServer(pServer) || !szCharName || !*szCharName || strlen(szCharName) >= RD_CHAR_NAME_MAX) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    if (!OnServerThread()) {
        return RD_ERR_WRONG_THREAD;
    }
    char szName[RD_CHAR_NAME_MAX];
    CopyField(szName, sizeof(szName), szCharName);
    return GS::QServerDisconnectClientByName(szName, 0) ? RD_OK : RD_ERR_NOT_FOUND;
}

RD_SERVER_API rd_result RD_CALL rd_player_message(rd_server * pServer, const char * szCharName, const char * szFrom,
                                                  const char * szText) {
    if (!IsServer(pServer) || !szCharName || !*szCharName || strlen(szCharName) >= RD_CHAR_NAME_MAX || !szText ||
        (szFrom && strlen(szFrom) >= RD_CHAR_NAME_MAX)) {
        return RD_ERR_INVALID_ARGUMENT;
    }
    if (!OnServerThread()) {
        return RD_ERR_WRONG_THREAD;
    }
    char szName[RD_CHAR_NAME_MAX];
    CopyField(szName, sizeof(szName), szCharName);
    const int32_t nClientId = D2Game::GAME::Clients::GetClientId(szName);
    const uint32_t nToken = nClientId ? D2Net::Game::Server::QServerGetClientGameToken((uint32_t)nClientId) : 0;
    // The game's lock is the engine's critical section, which the thread may hold already (a call
    // from on_player_chat, inside the game's frame): it takes it again.
    ::SGAMEDATA * pGame = nToken ? GS::QServerFindAndLockGame(nToken) : nullptr;
    if (!pGame) {
        return RD_ERR_NOT_FOUND;
    }
    D2ClientStrc * pClient = D2Game::GAME::Clients::GetClientFromGmeByClientId(pGame, nClientId);
    if (!pClient || pClient->ConnectionState != 4) {  // 4: in the game, its unit placed
        GS::Unlock(pGame);
        return RD_ERR_NOT_FOUND;
    }
    // The 0x26 as the engine builds its own: a game message (type 4, here in gold) as
    // ChatBroadcastMessageToAllClients sends one, a whisper (type 2) as ReceiveChatMessage
    // passes one on.
    D2SCmdChatStartStrc tPacket;
    memset(&tPacket, 0, sizeof(tPacket));
    tPacket.nPacketId = 0x26;
    if (szFrom && *szFrom) {
        tPacket.nMessageType = 2;
        tPacket.nMsgSubType = 2;
        CopyField(tPacket.szName, sizeof(tPacket.szName), szFrom);
    } else {
        tPacket.nMessageType = 4;
        tPacket.nMessageColor = 4;  // gold
    }
    CopyField(tPacket.szMessage, sizeof(tPacket.szMessage), szText);
    D2Game::GAME::SCmd::SendChatStart(pClient, &tPacket);
    GS::Unlock(pGame);
    return RD_OK;
}

}  // extern "C"
