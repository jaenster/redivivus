// Redivivus' own code, not recovered from any Blizzard binary.
//
// Reads through a stale pointer (ReplayStale.h).
#include "Redivivus/Replay/ReplayStale.h"

#include <stdio.h>

#include "Redivivus/Replay/ReplayState.h"

namespace Replay {

namespace Stale {
LifetimeHook * gppfnLifetimeSlot = nullptr;
ReadHook * gppfnReadSlot = nullptr;
}  // namespace Stale

std::string StaleRead::Text() const {
    return sField + " read through by " + sReader + ": " + sWhat;
}

void StaleReads::Lifetime(const void * pUnit, bool bAlive) {
    if (bAlive) {
        m_tFreed.erase(pUnit);
    } else {
        m_tFreed.insert(pUnit);
    }
}

void StaleReads::Frame(uint32_t nFrame) {
    m_nFrame = nFrame;
    m_tSeen.clear();
}

void StaleReads::Compared(const std::vector<std::pair<uintptr_t, uintptr_t>> & aWrites) {
    m_tCompared.clear();
    for (const auto & x : aWrites) {
        m_tCompared[x.first] = x.second;
    }
}

void StaleReads::Read(const char * szField, const char * szReader, const void * pOwner, const void * const * ppSlot, uint32_t nType,
    uint32_t nGuid) {
    const void * p = *ppSlot;
    if (!p) {
        return;
    }
    auto Key = [&](const void * pUnit) {
        uint32_t t = 0, g = 0;
        if (m_pfnUnitKey) {
            m_pfnUnitKey(pUnit, &t, &g);
        }
        return std::make_pair(t, g);
    };
    char sz[192];
    std::string sWhat;
    if (p == StaleNowhere()) {
        sWhat = "the recording's address held no object (1.14d read freed memory)";
    } else if (Freed(p)) {
        sWhat = "it holds a freed unit (ours)";
    } else if (nType != Stale::kNoIdentity) {
        const auto k = Key(p);
        if (k.first != nType || k.second != nGuid) {
            const auto it = m_tCompared.find((uintptr_t)ppSlot);
            const bool bRecording = it != m_tCompared.end() && it->second == (uintptr_t)p;
            snprintf(sz, sizeof(sz), "it holds unit %u/%u, the record stored %u/%u (%s)", k.first, k.second, nType, nGuid,
                bRecording ? "the recording's: 1.14d's address held another unit" : "ours");
            sWhat = sz;
        }
    }
    if (sWhat.empty()) {
        return;
    }
    if (!m_tSeen.insert(std::make_tuple(std::string(szField), std::string(szReader), (uintptr_t)ppSlot)).second) {
        return;
    }
    if (pOwner && !Freed(pOwner)) {
        const auto k = Key(pOwner);
        snprintf(sz, sizeof(sz), "; owner unit %u/%u", k.first, k.second);
        sWhat += sz;
    }
    m_aFound.push_back(StaleRead{m_nFrame, szField, szReader, sWhat});
}

std::vector<StaleRead> StaleReads::Take() {
    std::vector<StaleRead> a;
    a.swap(m_aFound);
    return a;
}

}  // namespace Replay
