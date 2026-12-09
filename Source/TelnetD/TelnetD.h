// TelnetD: the telnet console of the Diablo II game server, as the host sees it.
//
// Reconstructed from the LoD 1.07 beta TelnetD.dll (2001-04-14, debug build); not part of
// the 1.14d byte match and not linked into Game.exe. Built as its own DLL with
// -DREDIVIVUS_TELNETD=ON (Source/TelnetD/README.md).
//
// The three exports, by the names and ordinals of the original export table. The DLL has no
// header of its own on disk; the declarations follow the call sites.

#pragma once

#include "Source/D2Headers/d2_platform.h"

// The host's command handler: the console hands it each line a logged-on user types, and the
// context TelnetStart was given. The console has no commands of its own.
typedef void (__fastcall * TelnetCommandProc)(void * pContext, char * pszLine);

extern "C" {

// Starts the console thread, which listens on nPort. FALSE when the thread could not be created.
// Export ordinal 2. 1.07 beta TelnetD: 6feb1400
BOOL __fastcall TelnetStart(uint16_t nPort, void * pContext, TelnetCommandProc pfnCommand);

// Stops the console thread, terminating it after 500 ms.
// Export ordinal 3. 1.07 beta TelnetD: 6feb1ee0
void __cdecl TelnetStop();

// Queues a line for every connection, logged on or not, followed by CR LF.
// Export ordinal 1. 1.07 beta TelnetD: 6feb1fc0
void __fastcall TelnetSendString(char * pszString);

} // extern "C"
