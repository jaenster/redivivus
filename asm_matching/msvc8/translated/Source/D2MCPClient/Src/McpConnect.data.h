/**
 * Data defined in D2MCPClient/McpConnect.cpp that other translation units name.
 * Binary: Game.exe
 */

#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2MCPClient)
#error "D2MCPClient header included by a module that may not use D2MCPClient (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2MCPClient) && !defined(D2_LOADS_D2MCPClient)
#error "internal D2MCPClient header included from another module; include D2MCPClient's public header (see module-gates.tsv)"
#endif

#include "Source/D2Headers/d2_platform.h"

// Forward declarations
struct D2McpGameInfoStrc;
struct D2QSSocketStrc;
typedef void (__fastcall *pfnMCPPacketCallback)(uint16_t wPacketField, char * pPayload);
#ifndef RECON_FPTD_pfnMCPGameListEntry
#define RECON_FPTD_pfnMCPGameListEntry
typedef void (__fastcall *pfnMCPGameListEntry)(uint32_t nEntryField0, uint32_t nEntryCount, uint32_t nEntryField2, uint8_t nListFlag, void * pEntryData);
#endif
#ifndef RECON_FPTD_pfnVoidNoArgCallback
#define RECON_FPTD_pfnVoidNoArgCallback
typedef void (__stdcall *pfnVoidNoArgCallback)();
#endif
#ifndef RECON_FPTD_pfnMCPMessage
#define RECON_FPTD_pfnMCPMessage
typedef void (__fastcall *pfnMCPMessage)(uint32_t nMessageId, uint32_t nDataLength, void * pMessageData);
#endif

extern D2McpGameInfoStrc g_CharSelectBuffer;
extern pfnMCPPacketCallback g_pfnMCPCallback1;
extern pfnMCPPacketCallback g_pfnMCPCallback2;
// Former interior labels: gInterfaceConfig6=+0x4 gInterfaceConfig5=+0x8 gInterfaceConfig4=+0xc gInterfaceConfig3=+0x10 gInterfaceConfig2=+0x14
extern uint8_t gMCPGameListBuffer[28680];
extern uint16_t nMcpPacketSequence;
extern HANDLE pMCPEventHandle;
extern pfnMCPGameListEntry g_pfnMCPGameListCallback;
extern pfnVoidNoArgCallback g_pfnMCPGameListCompleteCallback;
extern pfnMCPMessage g_pfnMCPMessageCallback;

namespace D2MCPClient { namespace McpConnect {
extern uint16_t D2GSRequestId;
extern uint32_t D2GSGameHash;
extern uint32_t D2GSGameToken;
extern D2QSSocketStrc * MCPD2QSSocket;
extern uint32_t D2GSJoinResult;
extern char D2GSConnectIp[18];
extern uint8_t * CharListPacket;
}} // namespace D2MCPClient::McpConnect
