// Redivivus' own code, not recovered from any Blizzard binary.
//
// Restoring a state from its writing (ReplayState.h): every object of a snapshot is given memory,
// its fields are read back from its writing, and its pointers are pointed again, object IDs at the
// restored objects, units at the restored unit with the same (type, GUID), txt rows at the loaded
// tables' rows, functions through a function-ID table, assets through AssetFind. The root object
// goes where the caller says (a record the host made); the others get memory from the caller's
// allocator, an object that lay inside another one goes back inside it.
//
// Fields the writing left out (infra, client, undefined) stay zero, the root's keep what the host
// put there: what the game needs of them is the caller's to rebuild (ReplayGame.h).
#pragma once

#include <stdint.h>

#include <string>
#include <vector>

#include "Redivivus/Replay/ReplayState.h"

namespace Replay {

// The function IDs of a log and the functions of this build. A function ID is the function's 1.14d
// address (FunctionId). Empty: each ID is looked up in this tree's function table
// (ReplayTreeHost.h). Otherwise in this table.
struct FunctionTable {
    std::vector<std::pair<int64_t, const void *>> aEntries;  // sorted by ID
    const void * Find(int64_t nId) const;
    void Add(int64_t nId, const void * pFunction);
};

struct RestoreHooks {
    void * pCtx = nullptr;
    // nBytes of zeroed memory for an object of nRecord (kBytesRecord: a scalar array).
    void * (*pfnAlloc)(void * pCtx, uint16_t nRecord, size_t nBytes) = nullptr;
    // Called once every object has its fields and its object, unit, txt and function pointers,
    // before the asset pointers are found: the caller rebuilds what assets depend on.
    void (*pfnBeforeAssets)(void * pCtx, const std::vector<uintptr_t> & aAddr) = nullptr;
    const FunctionTable * pFunctions = nullptr;
};

struct RestoreResult {
    bool bOk = false;
    std::string sError;
    std::vector<uintptr_t> aAddr;     // each object's address
    uint32_t nAllocated = 0;
    uint32_t nInside = 0;
    uint32_t nPointers = 0;
    uint32_t nWindows = 0;            // windows of rows laid back row by row
    uint32_t nWindowsLinear = 0;      // windows of a log from before rows: given a block of their span
    uint32_t nUnresolved = 0;         // written unresolved: restored as null
    uint32_t nMissing = 0;            // a unit, txt row, function or asset not found: null
    std::vector<std::string> aMissing;  // the first few, for the report
};

// Restores the objects into memory; object 0 (the root record) goes to pRoot.
RestoreResult Restore(const Schema & tSchema, const std::vector<Object> & aObjects, const std::vector<std::vector<uint8_t>> & aBlobs,
    void * pRoot, const RestoreHooks & tHooks);

// The function of this tree with this 1.14d address (the inverse of FunctionId with the tree's
// host); null when the tree has none.
const void * FunctionFromId(int64_t nId);

}  // namespace Replay
