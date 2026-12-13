// What D2Server uses from the other modules: the tree's own headers, whose functions it
// calls by name, and the few 1.00 exports that have no 1.14d counterpart.
//
// Reconstructed from the 1.00 D2Server.dll (2000-05-26). Not part of the 1.14d byte
// match, and not linked into Game.exe. The 1.00 DLLs exported these by ordinal; Fog,
// D2Game and D2Common ordinals moved after 1.00, so each call was matched to its 1.14d
// function by what the 1.00 export does, not by number. Where the 1.14d function takes
// other arguments or behaves differently, the call site says so.

#pragma once

#include <cstdint>
#include <cstddef>
#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Server/D2Server.h"
#include "Source/Storm/Storm.h"
#include "Source/D2Hell/D2Hell.h"
#include "Source/Fog/Fog.h"
#include "Source/Fog/Memory.h"
#include "Source/Fog/SMem.h"
#include "Source/Fog/Source/SFile.h"
#include "Source/Fog/Src/D2QSSocket.h"
#include "Source/Fog/Src/ErrorManager.h"
#include "Source/Fog/Src/LogManager.h"
#include "Source/Fog/Src/Safesock.h"
#include "Source/D2Net/Src/Server.h"
#include "Source/D2Lang/StrTable/strtable.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/Logging/ProfCore.h"
#include "Source/D2Common/Src/LogManager.h"
#include "Source/D2Client/D2BattleNetEventCallbackTable.h"
#include "Source/D2Game/D2GameRoot.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Game/Task.h"

struct D2PoolManagerStrc;

// The 1.00 exports 1.14d no longer has. Nothing in the tree defines them, so a link of
// D2Server has to supply them.
namespace D2Server::Imports {

// D2Game 10048 and 10049: one chunk of a game's guild data from the MCP into D2Common's
// guild code (1.00 D2Common 11033 and 11034, Guilds.cpp), on the game's guild handle.
// wContinuation 0 starts the buffer over; wTotalSize is the whole upload. 1.10f
// returns 1 from both; 1.14d has no guild code.
void __stdcall ReceiveGuildData(uint32_t dwToken, uint32_t * pGameNameRef, uint16_t wChunkSize, uint16_t wContinuation, uint16_t wTotalSize, uint8_t * pChunk);
void __stdcall ReceiveGuildData2(uint32_t dwToken, uint32_t * pGameNameRef, uint16_t wChunkSize, uint16_t wContinuation, uint16_t wTotalSize, uint8_t * pChunk);

// Fog 10037: clears 1.00 Fog's performance accumulators and stamps the tick count.
// 1.14d's Fog has no accumulators.
void __stdcall ClearPerformanceAccumulators();

// Fog 10113: the memory-pool dump (nMode 0 pool, 1 line, 2 clear, 3 count). Already a
// bare RET in the 1.00 retail Fog; 1.14d has no export for it.
void __cdecl DumpMemoryPool(D2PoolManagerStrc * pPool, int nMode);

} // namespace D2Server::Imports
