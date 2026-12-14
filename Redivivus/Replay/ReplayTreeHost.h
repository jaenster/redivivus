// Redivivus' own code, not recovered from any Blizzard binary.
//
// The host environment (ReplayHost.h) of this tree: the txt tables and data tables from
// D2Common's globals, the function addresses from the generated table (generated/ReplayTree.gen.cpp)
// and the asset keys from ReplayGame.cpp. Only a binary that links the game code has it; the
// recorder DLL does not.
#pragma once

#include "Redivivus/Replay/ReplayHost.h"

namespace Replay {

const HostEnv & TreeHost();

// The generated table behind it: this build's function and its 1.14d address, sorted by address.
struct TreeFunction {
    const void * pFunction;
    uint32_t nAddress;
};
const TreeFunction * TreeFunctions(uint32_t * pnCount);
bool TreeTxtRange(uint32_t nTable, const void ** ppBase, uint32_t * pnCount);
const void * TreeDataTables();

// The function of this build at a 1.14d address, or null when the table has none.
const void * TreeFunctionAt(uint32_t nAddress);

}  // namespace Replay
