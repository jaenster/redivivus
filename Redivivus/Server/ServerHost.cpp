// Redivivus' own code, not recovered from any Blizzard binary.
//
// The server library's APPMODE_server row: it brings the QServer up as a dedicated
// Battle.net-style game server with the host's realm (ServerRealm.cpp) as its callback
// table, and passes over the network and the games until the host stops it. Between
// passes it runs the host's work (rd_server_post, the character deliveries) and the host's
// on_tick. Signals, consoles and command-line options are the host's business (d2host).
//
// The bring-up is QServerStartServer's host branch (0044bc30) minus the local
// player's connection, with SetupAsBnetServer (0052c0e0) ahead of it - the same order the
// d2gs host uses. The pass is QServerCooperativeThreadMain's (0044cf20).
#if defined(_WIN32)
#include <windows.h>
#include <mmsystem.h>  // timeBeginPeriod, timeEndPeriod (winmm)
#endif

#include <cstdio>
#include <cstring>

#include "Source/globals/globals.h"
#include "Source/D2Client/D2IniConfigStrc.h"                // D2IniConfigStrc, filed under D2Client
#include "Source/D2Client/Game/Game/SGAMEDATA.h"            // the game table's element, filed under D2Client
#include "Source/Storm/H/stpl.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Net/D2Net.h"
#include "Redivivus/Server/ServerData.h"
#include "Redivivus/Server/ServerHost.h"
#include "Redivivus/Server/ServerInternal.h"

namespace Redivivus::Server {
namespace {

using GameTable = TSExportTableSync<::SGAMEDATA, HSGAMEDATA__*, HSGAMEDATALOCK__*, CCritSect, 0>;

// ---------------------------------------------------------------------------
// The game table. Game.exe keeps it in a D2Client file-static that the compiler's dynamic
// initializer (006ca9c0) builds and its atexit destructor tears down; the server owns its own,
// a real object built and destroyed the same way.
// ---------------------------------------------------------------------------
GameTable gServerGameTable;

// The APPMODE_server row's run function. Like the client's, it loads the data first and
// returns the next app mode: APPMODE_mode0, which ends ApplicationMain's loop.
int32_t __fastcall RunServerHost(D2IniConfigStrc * pIni) {
    if (!ServerData_Load(pIni)) {
        // Nothing of the server is up yet; rd_server_run reports it to the host.
        SetRunResult(RD_ERR_DATA);
        return APPMODE_mode0;
    }

    D2Game::GAME::Server::InitAsBnetServer(BuildRealmTable());
    // QServerCreateAndInit, on the config's port and stream. The per-address limit is the one
    // the engine's own host sets once the listener is up (SetPlayersCount; Fog's game server
    // starts at 1); it is left alone unless the config asks.
    const ListenerConfig & tListener = Listener();
    D2Net::Game::Server::QSERVER_CreateAndInitServer(CONNECTIONTYPE_SERVER, GAMETYPE_BNET, tListener.nPort, tListener.bRawStream ? 1 : 0);
    if (tListener.nConnectionsPerIp != 0) {
        D2Net::Game::Server::SetPlayersCount(tListener.nConnectionsPerIp);
    }
    D2Net::Game::Server::SetUseQServerHack(0);
    static int sInitState = 1;      // any non-null value; the engine only tests it
    D2Game::GAME::Server::QServerSetGlobalInstance(&gServerGameTable, &sInitState);
    D2Game::GAME::Server::QServerInitServerState();
    char szPerAddress[16];
    if (tListener.nConnectionsPerIp < 0) {
        strcpy(szPerAddress, "no limit");
    } else {
        snprintf(szPerAddress, sizeof(szPerAddress), "%d", tListener.nConnectionsPerIp ? (int)tListener.nConnectionsPerIp : 1);
    }
    LogInfo("server up on TCP %u (%s stream, connections per address: %s, %s), ticking", (unsigned)tListener.nPort,
        tListener.bRawStream ? "raw" : "compressed", szPerAddress, pIni && pIni->bNOSAVE ? "no saves" : "realm saves");

    const DWORD dwStart = GetTickCount();
    unsigned long nTicks = 0;
    unsigned long nBusyTicks = 0;
    DWORD dwLastReport = dwStart;
    // Sleep() waits in whole ticks of the system timer, 15.6 ms by default on Windows, so a sleep
    // to the next frame would overshoot it by up to a tick.
    // SrvProcessAllGames runs at most one 40 ms frame per call and keeps at most one frame of
    // backlog, so while the passes take longer than 40 ms a game advances one frame per pass and
    // falls below 25 frames a second. A 1 ms timer period while the loop runs keeps each sleep
    // close to what it asks for.
#if defined(_WIN32)
    const bool bTimerPeriod = timeBeginPeriod(1) == TIMERR_NOERROR;
#endif
    LARGE_INTEGER tFrequency;
    QueryPerformanceFrequency(&tFrequency);
    while (!StopRequested()) {
        LARGE_INTEGER tPassStart;
        LARGE_INTEGER tPassEnd;
        QueryPerformanceCounter(&tPassStart);
        RunPendingWork();
        D2Game::GAME::Server::HandleAnyIncomingPacket();
        const int32_t bHasActiveGames = D2Game::GAME::Server::SrvProcessAllGames(1);
        if (bHasActiveGames) {
            // Forced. The frame just run queued its packets, and the dispatch's own gate (40 ms
            // by GetTickCount since its last pass, no remainder carried) turns a pass that wakes on
            // the frame's due time a millisecond early into a frame's delay for every packet.
            D2Game::GAME::Server::QServerDispatchAndCleanup(nullptr, 1);
            nBusyTicks++;
        }
        nTicks++;
        QueryPerformanceCounter(&tPassEnd);
        const long long nPassUs = tFrequency.QuadPart > 0
            ? (tPassEnd.QuadPart - tPassStart.QuadPart) * 1000000LL / tFrequency.QuadPart : 0;
        RecordPass(bHasActiveGames != 0, nPassUs > 0xffffffffLL ? 0xffffffffu : (uint32_t)(nPassUs < 0 ? 0 : nPassUs));
        // To the engine's next frame: SrvProcessAllGames runs one when 40 ms passed since the
        // last, so waking earlier finds nothing to do and waking later delays the frame. At least
        // 1 ms, so a frame already due lets the other threads in; 10 ms before the first pass.
        const int32_t nToFrame = D2Game::GAME::Server::ServerMsToNextFrame();
        Sleep(nToFrame < 0 ? 10 : (nToFrame < 1 ? 1 : (DWORD)nToFrame));

        const DWORD dwNow = GetTickCount();
        if (dwNow - dwLastReport >= 10000) {
            LogInfo("alive: %lu passes, %lu with games", nTicks, nBusyTicks);
            dwLastReport = dwNow;
        }
        if (HostTick()) {
            break;
        }
    }
#if defined(_WIN32)
    if (bTimerPeriod) {
        timeEndPeriod(1);
    }
#endif
    LogInfo("stopping after %lu passes (%lu with games)", nTicks, nBusyTicks);

    D2Game::GAME::Server::QServerShutdownAllGames();
    D2Game::GAME::Server::QServerDispatchAndCleanup(nullptr, 1);
    D2Net::Game::Server::QServerFreeAndSend0xB0ToEveryone();
    D2Game::GAME::Server::InitAsBnetServer(nullptr);
    ServerData_Free();
    SetRunResult(RD_OK);
    return APPMODE_mode0;
}

fnAppModeRun gpfnServerHostRun = &RunServerHost;

}  // namespace

fnAppModeRun * (__fastcall ServerHost_Init)(HMODULE) {
    return &gpfnServerHostRun;
}

// The game table outlives the server loop; its destructor runs at exit.
void __stdcall ServerHost_Shutdown() {
}

}  // namespace Redivivus::Server
