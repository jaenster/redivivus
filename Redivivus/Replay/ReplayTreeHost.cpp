// Redivivus' own code, not recovered from any Blizzard binary.
//
// The tree's host environment (ReplayTreeHost.h).
#include "Redivivus/Replay/ReplayTreeHost.h"
#include "Redivivus/Replay/ReplaySchema.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace Replay {

namespace {

using Pair = std::pair<uintptr_t, uint32_t>;

const std::vector<Pair> & ByPointer() {
    static const std::vector<Pair> a = [] {
        uint32_t n = 0;
        const TreeFunction * p = TreeFunctions(&n);
        std::vector<Pair> v;
        v.reserve(n);
        for (uint32_t i = 0; i < n; i++) {
            v.emplace_back((uintptr_t)p[i].pFunction, p[i].nAddress);
        }
        std::sort(v.begin(), v.end());
        return v;
    }();
    return a;
}

bool TxtRange(void *, uint32_t nTable, const void ** ppBase, uint32_t * pnCount) {
    return TreeTxtRange(nTable, ppBase, pnCount);
}

bool TreeAssetKey(void *, const char * szKind, const void * p, std::string * psName, uint32_t * pnIndex, uint32_t * pnOffset) {
    return AssetKey(szKind, p, psName, pnIndex, pnOffset);
}

const void * DataTables(void *) {
    return TreeDataTables();
}

uint32_t ServerPacketSize(void *, const uint8_t * p, uint32_t nAvail) {
    return TreeServerPacketSize(p, nAvail);
}

uint32_t FunctionAddress(void *, const void * pFunction) {
    const std::vector<Pair> & a = ByPointer();
    const auto it = std::lower_bound(a.begin(), a.end(), Pair((uintptr_t)pFunction, 0));
    return it != a.end() && it->first == (uintptr_t)pFunction ? it->second : 0;
}

}  // namespace

const HostEnv & TreeHost() {
    static const HostEnv t = [] {
        HostEnv h;
        h.pfnTxtRange = TxtRange;
        h.pfnFunctionAddress = FunctionAddress;
        h.pfnDataTables = DataTables;
        h.pfnAssetKey = TreeAssetKey;
        h.pfnServerPacketSize = ServerPacketSize;
        return h;
    }();
    return t;
}

const void * TreeFunctionAt(uint32_t nAddress) {
    uint32_t n = 0;
    const TreeFunction * p = TreeFunctions(&n);  // sorted by address
    const TreeFunction * pEnd = p + n;
    const TreeFunction * it =
        std::lower_bound(p, pEnd, nAddress, [](const TreeFunction & a, uint32_t v) { return a.nAddress < v; });
    return it != pEnd && it->nAddress == nAddress ? it->pFunction : nullptr;
}

}  // namespace Replay
