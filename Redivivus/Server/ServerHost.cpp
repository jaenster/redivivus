// Redivivus' own code, not recovered from any Blizzard binary.
//
// The server library's APPMODE_server row: it brings the QServer up as a dedicated
// Battle.net-style game server with the host's realm (ServerRealm.cpp) as its callback
// table, and passes over the network and the games until the host stops it. Between
// passes it runs the host's work (rd_server_post, the character deliveries) and the host's
// on_tick. Signals, consoles and command-line options are the host's business (d2host).
//
// The bring-up is NET_QServer_StartServer's host branch (0044bc30) minus the local
// player's connection, with SetupAsBnetServer (0052c0e0) ahead of it - the same order the
// d2gs host uses. The pass is QSERVER_CooperativeThreadMain's (0044cf20).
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
// The game table. Game.exe keeps it in a D2Client file-static, built by the C++ static
// initialiser at 006ca9c0 (QSERVER_InitGlobalGameState); the server owns its own and
// builds it the same way.
// ---------------------------------------------------------------------------
GameTable gServerGameTable;
bool gbServerGameTableBuilt = false;

void BuildGameTable() {
    gServerGameTable.TSHashTableReuse<::SGAMEDATA, HASHKEY_NONE, 0>::Constructor();
    gServerGameTable.nSequence = ~(uint32_t)(uintptr_t)&gServerGameTable & 0xfffffff;
    gServerGameTable.bWrapped = 0;
    gServerGameTable.pVtable = (TSHashTable<::SGAMEDATA, HASHKEY_NONE>::Vtable *)(void *)GameTable::vftable;
    InitializeCriticalSection(&gServerGameTable.tSync.m_critsect);
    gbServerGameTableBuilt = true;
}

void DestroyGameTable() {
    if (!gbServerGameTableBuilt) {
        return;
    }
    DeleteCriticalSection(&gServerGameTable.tSync.m_critsect);
    gServerGameTable.TSHashTableReuse<::SGAMEDATA, HASHKEY_NONE, 0>::Destructor();
    gbServerGameTableBuilt = false;
}

// The APPMODE_server row's run function. Like the client's, it loads the data first and
// returns the next app mode: APPMODE_mode0, which ends ApplicationMain's loop.
int32_t __fastcall RunServerHost(D2IniConfigStrc * pIni) {
    if (!ServerData_Load(pIni)) {
        // Nothing of the server is up yet; rd_server_run reports it to the host.
        SetRunResult(RD_ERR_DATA);
        return APPMODE_mode0;
    }

    D2Game::GAME::Server::SetupAsBnetServer(BuildRealmTable());
    // QSERVER_CreateAndInit, on the config's port and stream. The per-address limit is the one
    // the engine's own host sets once the listener is up (NET_SetPlayersCount; Fog's game server
    // starts at 1); it is left alone unless the config asks.
    const ListenerConfig & tListener = Listener();
    D2Net::Game::Server::QSERVER_CreateAndInitServer(CONNECTIONTYPE_SERVER, GAMETYPE_BNET, tListener.nPort, tListener.bRawStream ? 1 : 0);
    if (tListener.nConnectionsPerIp != 0) {
        D2Net::Game::Server::NET_SetPlayersCount(tListener.nConnectionsPerIp);
    }
    D2Net::Game::Server::NET_HACK_SetUseQServerHack(0);
    BuildGameTable();
    static int sInitState = 1;      // any non-null value; the engine only tests it
    D2Game::GAME::Server::QSERVER_SetGlobalInstance(&gServerGameTable, &sInitState);
    D2Game::GAME::Server::QSERVER_InitializeServerState();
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
    // Sleep() waits in whole ticks of the system timer, 15.6 ms by default on Windows, so the
    // Sleep(30) after a game frame lasts 31 or 47 ms and the Sleep(10) of an idle pass about 16.
    // SrvProcessAllGames runs at most one 40 ms frame per call and keeps at most one frame of
    // backlog, so while the passes take longer than 40 ms a game advances one frame per pass and
    // falls below 25 frames a second. A 1 ms timer period while the loop runs keeps each sleep
    // close to what it asks for.
#if defined(_WIN32)
    const bool bTimerPeriod = timeBeginPeriod(1) == TIMERR_NOERROR;
#endif
    while (!StopRequested()) {
        RunPendingWork();
        D2Game::GAME::Server::NET_D2GS_SERVER_HandleAnyIncomingPacket();
        const int32_t bHasActiveGames = D2Game::GAME::Server::SrvProcessAllGames(1);
        if (bHasActiveGames) {
            D2Game::GAME::Server::QSERVER_DispatchAndCleanup(nullptr, 0);
            nBusyTicks++;
        }
        nTicks++;
        Sleep(bHasActiveGames ? 30 : 10);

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

    D2Game::GAME::Server::QSERVER_ShutdownAllGames();
    D2Game::GAME::Server::QSERVER_DispatchAndCleanup(nullptr, 1);
    D2Net::Game::Server::NET_QServer_FreeAndSend0xB0ToEveryone();
    D2Game::GAME::Server::SetupAsBnetServer(nullptr);
    ServerData_Free();
    SetRunResult(RD_OK);
    return APPMODE_mode0;
}

fnAppModeRun gpfnServerHostRun = &RunServerHost;

}  // namespace

fnAppModeRun * (__fastcall ServerHost_Init)(HMODULE) {
    return &gpfnServerHostRun;
}

void __stdcall ServerHost_Shutdown() {
    DestroyGameTable();
}

}  // namespace Redivivus::Server
