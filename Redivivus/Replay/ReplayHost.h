// Redivivus' own code, not recovered from any Blizzard binary.
//
// What the serializer needs from the process it runs in, beyond the schema: where the loaded txt
// tables are, D2Common's data tables (lengths the schema reads from them), which function a code
// pointer is, and the key of an asset pointer (ReplaySchema.h AssetKey). Our build and the original 1.14d Game.exe
// answer differently, so the caller fills this in: the tree from its own symbols
// (ReplayTreeHost.h), the recorder DLL's host (Charon) from 1.14d addresses.
//
// A function is named by its 1.14d Game.exe address in either process, so a function ID means the
// same thing whichever side recorded it. The generator lists the functions a code-pointer field
// of the schema can hold (Functions()), name and 1.14d address.
#pragma once

#include <stdint.h>

#include <string>

namespace Replay {

struct HostEnv {
    void * pUser = nullptr;
    // The rows of txt table nTable (the schema's kTxt order) now: base and count. False when the
    // table is not loaded.
    bool (*pfnTxtRange)(void * pUser, uint32_t nTable, const void ** ppBase, uint32_t * pnCount) = nullptr;
    // The 1.14d Game.exe address of the function pFunction points at; 0 when it is not known.
    uint32_t (*pfnFunctionAddress)(void * pUser, const void * pFunction) = nullptr;
    // D2Common's data tables now (sgptDataTable, a D2DataTableTxtStrc); null when not loaded.
    const void * (*pfnDataTables)(void * pUser) = nullptr;
    // The key of p in the shared data of its kind (ReplaySchema.h AssetKey); false when not known.
    // None: asset pointers are written unresolved.
    bool (*pfnAssetKey)(void * pUser, const char * szKind, const void * p, std::string * psName, uint32_t * pnIndex,
        uint32_t * pnOffset) = nullptr;
    // The size of the server-to-client packet at p (nAvail bytes there), as the client splits what
    // it receives; 0 when it cannot tell. None: an outgoing batch is compared as one run of bytes,
    // without the packet masks (ReplaySchema.h PacketMask).
    uint32_t (*pfnServerPacketSize)(void * pUser, const uint8_t * p, uint32_t nAvail) = nullptr;
};

// The host the serializer asks from now on (copied). Without one no txt row and no function is
// resolved: they are written as unresolved.
void SetHost(const HostEnv & tHost);
const HostEnv & Host();

// The schema's txt lookup, through the host (the generated schema's pfnTxtRange).
bool HostTxtRange(uint32_t nTable, const void ** ppBase, uint32_t * pnCount);
// The data tables through the host (the schema's length expressions); null without them.
const void * HostDataTables();
bool HostAssetKey(const char * szKind, const void * p, std::string * psName, uint32_t * pnIndex, uint32_t * pnOffset);
// The server-to-client packet size through the host; 0 without one.
uint32_t HostServerPacketSize(const uint8_t * p, uint32_t nAvail);

// A function a code-pointer field can hold: its name in the tree and its 1.14d address.
struct FunctionName {
    const char * szName;
    uint32_t nAddress;
};

// The generated list, sorted by address (Redivivus/Replay/generated/ReplayFunctions.gen.cpp).
const FunctionName * Functions(uint32_t * pnCount);
// The name of the function at a 1.14d address, or null.
const char * FunctionNameAt(uint32_t nAddress);

}  // namespace Replay
