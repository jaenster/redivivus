// D2Server: the types the host shares between its source files.
//
// Reconstructed from the 1.00 D2Server.dll (2000-05-26). Not part of the 1.14d byte
// match, and not linked into Game.exe yet: the tree builds it as its own object
// library (d2server_objs). Offsets are 1.00 offsets; the layout is 32-bit, pack(1)
// as in the binary.

#pragma once

#include <cstdint>
#include <cstddef>
#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Game/Game/Server.h"

struct D2QSSocketStrc;

namespace D2Server {

#pragma pack(push, 1)

// The table's types are naturally aligned: their fields are dwords and pointers, so
// the 32-bit layout is the binary's either way.
#pragma pack(push, 8)

// A Storm list link: the next link, and the previous one encoded either as a
// complemented pointer to that link (negative) or as the previous element, to which
// the list's link offset is added. Both are pointer-wide.
struct GameTableLink {
    uintptr_t uNext;                // 0x00 the next link
    uintptr_t uPrev;                // 0x04 ~previous link, or the previous element
};

// A Storm list: where the link sits inside an element, and the terminator link.
struct GameTableList {
    intptr_t nLinkOffset;           // 0x00 byte offset of the link inside an element
    GameTableLink head;             // 0x04 head.uNext first link, head.uPrev last element
};

// A growable array of lists (the hash buckets).
struct GameTableListArray {
    uint32_t nCapacity;             // 0x00
    uint32_t nCount;                // 0x04
    GameTableList * pLists;         // 0x08
    uint32_t nGrowth;               // 0x0C 0 until the first resize picks one
};

// The game-data element D2Game keeps per game. Its RTTI name is SGAMEDATA in 1.00
// and 1.14d alike, but D2Server only ever holds it as an opaque handle: no function
// of the host reads a body field. The body belongs to D2Game.
struct SGAMEDATA {
    void * vtable;                  // 0x00 TSHashObject vtable
    GameTableLink bucketLink;       // 0x04 the hash bucket's (or the reuse list's) link
    GameTableLink listLink;         // 0x0C the table's element list link
    uint8_t aBody[0x304C];          // 0x14 owned by D2Game
};
static_assert(sizeof(void*) != 4 || sizeof(SGAMEDATA) == 0x3060, "SGAMEDATA is 0x3060 bytes in 1.00");

// One block of the table's element heap.
struct GameTableChunk {
    uint32_t dw00;                  // 0x00
    uint32_t nCount;                // 0x04 elements in the block
    SGAMEDATA * pElements;          // 0x08 the elements
    uint32_t dw0C;                  // 0x0C
    GameTableLink link;             // 0x10 the table's chunk list link
};

#pragma pack(pop)

// One character-server connection; the host keeps three (CharServ.cpp).
struct CharServerConn {
    D2QSSocketStrc * hSocket;       // 0x00 Fog socket; null when not connected
    char szIpAddr[36];              // 0x04 dotted address from realms.ini; "0..." = unused slot
    HANDLE hConnThread;             // 0x28 pending asynchronous connect (Fog D2QSSocket::Init)
};
static_assert(sizeof(void*) != 4 || sizeof(CharServerConn) == 0x2C, "CharServerConn is 0x2C bytes");

// MCP -> server: GTM create game (FromMCP.cpp, message 0x06).
struct MCP_GTM_CreateGameReq {
    uint8_t nCmd;                   // 0x00
    uint32_t dwMCPToken;            // 0x01 echoed in the reply
    uint32_t dwFlags;               // 0x05 the arena flags; bits 12-14 are the difficulty
    uint8_t nTemplateLevel;         // 0x09 CreateBattleNetGame's three bytes, by the tree's names;
    uint8_t nReserved;              // 0x0A the game keeps them and reports them at 0x84..0x86 of its
    uint8_t nLadder;                // 0x0B information (D2MOO: template, max level difference, max players)
    char szGameName[16];            // 0x0C name, then the password, packed
};
static_assert(sizeof(MCP_GTM_CreateGameReq) == 28, "MCP_GTM_CreateGameReq is 28 bytes");

// MCP -> server: GTM join game (FromMCP.cpp, message 0x07).
struct MCP_GTM_JoinGameReq {
    uint8_t nCmd;                   // 0x00
    uint32_t dwRequestId;           // 0x01 echoed in the reply
    uint32_t dwGameToken;           // 0x05
    uint32_t dwClientToken;         // 0x09
    uint32_t dwServerIp;            // 0x0D
    char szGameName[16];            // 0x11
};
static_assert(sizeof(MCP_GTM_JoinGameReq) == 33, "MCP_GTM_JoinGameReq is 33 bytes");

// MCP -> server: one chunk of a game's guild data (messages 0x0C and 0x0D, D2Game
// 10048 and 10049).
struct MCP_GTM_GuildDataReq {
    uint8_t nCmd;                   // 0x00 0x0C or 0x0D
    uint32_t dwToken;               // 0x01
    uint32_t dwGameNameRef;         // 0x05 four wire bytes; D2Game 10048/10049 take their address
    uint16_t wContinuation;         // 0x09 0: start the buffer over
    uint16_t wChunkSize;            // 0x0B
    uint16_t wTotalSize;            // 0x0D
    uint8_t aChunk[1];              // 0x0F
};
static_assert(sizeof(MCP_GTM_GuildDataReq) == 16, "MCP_GTM_GuildDataReq is 16 bytes on the wire");

// The display's per-game list node (Display.cpp): what D2Game's QServerExportGameStats
// reports for the game, then the list fields. In 1.00 the report was 0x90 bytes (no
// description) and the node 0x98; 1.14d's report has the 32-byte description at 0x84,
// so the node carries 1.14d's layout.
struct GameInfoNode {
    D2QServerGameStatsStrc tInfo;   // 0x00 the first 25 dwords are the detail list's counters
    int32_t bActive;                // 0xB0 0 = marked for removal
    GameInfoNode * pNext;           // 0xB4
};
static_assert(sizeof(void*) != 4 || sizeof(GameInfoNode) == 0xB8, "GameInfoNode is 0xB8 bytes with 1.14d's game information");

// A pending join, registered by the MCP and consumed when the client arrives (PlayerToken.cpp).
struct PlayerTokenNode {
    uint32_t dwClientToken;         // 0x00
    uint32_t dwServerIp;            // 0x04
    uint32_t dwTickStamp;           // 0x08 GetTickCount at registration; 120001 ms life
    char szGameName[16];            // 0x0C
    char szAccountName[16];         // 0x1C
    uint32_t dwGameToken;           // 0x2C
    PlayerTokenNode * pNext;        // 0x30
};
static_assert(sizeof(void*) != 4 || sizeof(PlayerTokenNode) == 0x34, "PlayerTokenNode is 0x34 bytes");

// The 5 bytes McpServiceThread hands ToMCP_SendGameJoinInfo once a minute.
struct GameJoinInfoFields {
    uint16_t nGames;                // 0x00 D2Game's GetActiveGameCount
    uint16_t wPad;                  // 0x02 always 0
    uint8_t nCycleRate;             // 0x04 D2Game's game cycles per second (GetCycleLastSecond)
};
static_assert(sizeof(GameJoinInfoFields) == 5, "GameJoinInfoFields is 5 bytes");

// The ladder thresholds the MCP sends in message 0x0F (0x88 bytes, copied as is):
// a character is reported in ToMCP_SendCharEnter only when its experience reaches the
// total or its class's entry. Expansion first, then classic.
struct LadderThresholds {
    uint64_t nExpansionTotal;       // 0x00
    uint64_t aExpansionClass[8];    // 0x08
    uint64_t nClassicTotal;         // 0x48
    uint64_t aClassicClass[7];      // 0x50
};
static_assert(sizeof(LadderThresholds) == 0x88, "LadderThresholds is 0x88 bytes");

// The launcher's configuration block WinMain receives in its third argument (the
// MCP's OnServerStart passes it through). Only the bytes the switch handlers read
// are known.
struct D2ServerLaunchConfig {
    uint8_t unk0x000[0x46];         // 0x000
    char cLadder;                   // 0x046 '0' = no ladder
    uint8_t unk0x047[0x17];         // 0x047
    char szServerName[0x190];       // 0x05E '0...' = no character servers
    char cEnableLogFile;            // 0x1EE nonzero: D2Common writes d2log.txt
};

// QServerCountObjectsAndPlayersAllGames' output. The first four dwords are shown in the
// status window and logged in the order of the performance log's header. D2Game zeroes
// nInactiveMonsters and never counts it, and writes nothing past it.
struct D2GameServerStats {
    int32_t nGames;                 // 0x00
    int32_t nActiveMonsters;        // 0x04
    int32_t nInactiveMonsters;      // 0x08
    int32_t nPlayers;               // 0x0C
    uint8_t aUnused0x10[0x1EC];     // 0x10 never written
};
static_assert(sizeof(D2GameServerStats) == 0x1FC, "D2GameServerStats is 0x1FC bytes");

#pragma pack(push, 8)

// The game-data table: Storm's TSHashTable<SGAMEDATA,HASHKEY_NONE>, 0x68 bytes. Its
// member functions are in GameTable.cpp. It is a global C++ object (ToMCP.cpp):
// constructed before WinMain and destroyed at exit by the code the compiler generates
// for it.
struct GameDataTable {
    void * const * pVtable;         // 0x00
    GameTableList elements;         // 0x04 every element, through SGAMEDATA::listLink
    uint32_t dw10;                  // 0x10
    GameTableListArray buckets;     // 0x14 lists through SGAMEDATA::bucketLink
    uint32_t nBucketMask;           // 0x24
    GameTableList reuse;            // 0x28 freed elements, through SGAMEDATA::bucketLink
    uint32_t dw34;                  // 0x34 0x10
    GameTableList chunks;           // 0x38 the element heap, through GameTableChunk::link
    uint32_t dw44;                  // 0x44
    uint32_t dwHashSeed;            // 0x48 low 28 bits of the complemented this
    uint32_t dw4C;                  // 0x4C
    CRITICAL_SECTION cs;            // 0x50
    GameDataTable();
    ~GameDataTable();
};
static_assert(sizeof(void*) != 4 || sizeof(GameDataTable) == 0x68, "GameDataTable is 0x68 bytes");
static_assert(sizeof(void*) != 4 || offsetof(GameDataTable, cs) == 0x50, "the critical section is at 0x50");

#pragma pack(pop)

// One entry of realms.ini's accept list.
struct AcceptIpEntry {
    uint32_t dwIpAddr;              // 0x00 network order
    int32_t nPrefixLen;             // 0x04 0..32
};

// Everything ParseIniFile fills, cleared as one block when a realm section starts.
struct RealmIniInfo {
    char szName[16];                // 0x0000
    char szDescription[0x80];       // 0x0010
    char szAdminPass[16];           // 0x0090
    char szPublicPass[16];          // 0x00A0
    char szBnetIp[0x400];           // 0x00B0
    char szMcpIp[0x18];             // 0x04B0
    uint32_t dwMcpIpAddr;           // 0x04C8
    AcceptIpEntry aAcceptIps[256];  // 0x04CC
    int32_t nAcceptIps;             // 0x0CCC
    uint32_t aCharServerIps[3];     // 0x0CD0
    int32_t nCharServers;           // 0x0CDC
    char aAnnouncements[20][0x100]; // 0x0CE0
    int32_t nAnnouncements;         // 0x20E0
    int32_t nMaxMultiClient;        // 0x20E4
};
static_assert(sizeof(RealmIniInfo) == 0x20E8, "RealmIniInfo is 0x20E8 bytes (the 0x83A-dword clear)");

#pragma pack(pop)

} // namespace D2Server
