// Redivivus' own code, not recovered from any Blizzard binary.
//
// The process the serializer runs in (ReplayHost.h).
#include "Redivivus/Replay/ReplayHost.h"

namespace Replay {

namespace {
HostEnv gtHost;
}

void SetHost(const HostEnv & tHost) {
    gtHost = tHost;
}

const HostEnv & Host() {
    return gtHost;
}

bool HostTxtRange(uint32_t nTable, const void ** ppBase, uint32_t * pnCount) {
    return gtHost.pfnTxtRange && gtHost.pfnTxtRange(gtHost.pUser, nTable, ppBase, pnCount);
}

const void * HostDataTables() {
    return gtHost.pfnDataTables ? gtHost.pfnDataTables(gtHost.pUser) : nullptr;
}

bool HostAssetKey(const char * szKind, const void * p, std::string * psName, uint32_t * pnIndex, uint32_t * pnOffset) {
    return gtHost.pfnAssetKey && gtHost.pfnAssetKey(gtHost.pUser, szKind, p, psName, pnIndex, pnOffset);
}

uint32_t HostServerPacketSize(const uint8_t * p, uint32_t nAvail) {
    return gtHost.pfnServerPacketSize ? gtHost.pfnServerPacketSize(gtHost.pUser, p, nAvail) : 0;
}

const char * FunctionNameAt(uint32_t nAddress) {
    uint32_t n = 0;
    const FunctionName * a = Functions(&n);
    uint32_t lo = 0, hi = n;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2;
        if (a[mid].nAddress < nAddress) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo < n && a[lo].nAddress == nAddress ? a[lo].szName : nullptr;
}

}  // namespace Replay
