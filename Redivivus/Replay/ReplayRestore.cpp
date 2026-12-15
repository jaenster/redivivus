// Redivivus' own code, not recovered from any Blizzard binary.
//
// Restoring a state from its writing (ReplayRestore.h).
#include "Redivivus/Replay/ReplayRestore.h"
#include "Redivivus/Replay/ReplayTreeHost.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <utility>

namespace Replay {

const void * FunctionFromId(int64_t nId) {
    return nId > 0 && nId <= (int64_t)UINT32_MAX ? TreeFunctionAt((uint32_t)nId) : nullptr;
}

const void * FunctionTable::Find(int64_t nId) const {
    auto it = std::lower_bound(aEntries.begin(), aEntries.end(), nId,
        [](const std::pair<int64_t, const void *> & e, int64_t v) { return e.first < v; });
    return it != aEntries.end() && it->first == nId ? it->second : nullptr;
}

void FunctionTable::Add(int64_t nId, const void * pFunction) {
    auto it = std::lower_bound(aEntries.begin(), aEntries.end(), nId,
        [](const std::pair<int64_t, const void *> & e, int64_t v) { return e.first < v; });
    if (it != aEntries.end() && it->first == nId) {
        it->second = pFunction;
    } else {
        aEntries.insert(it, {nId, pFunction});
    }
}

namespace {

uint32_t Get32(const uint8_t * p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
uint16_t Get16(const uint8_t * p) { return (uint16_t)(p[0] | (p[1] << 8)); }

void PutPtr(uintptr_t at, uintptr_t v) {
    memcpy((void *)at, &v, sizeof(v));
}

// A pointer to point once every object has memory.
struct Pending {
    uintptr_t nAt;
    uint32_t nObject;      // whose field (for the report)
    const FieldDesc * pField;
    const uint8_t * pRef;  // the tag and what follows it
    uintptr_t nOwner;      // the record holding the field
    uint32_t nIndex;       // the pointer's index in its array
};

class Decoder {
public:
    Decoder(const Schema & s, RestoreResult & r) : S(s), R(r) {}

    bool Object(uint32_t nId, const Replay::Object & o, uintptr_t nAddr, uint32_t nElemSize, const std::vector<uint8_t> & aBlob) {
        m_nId = nId;
        m_p = aBlob.data();
        m_nAt = 0;
        m_nEnd = aBlob.size();
        if (o.nRecord == kBytesRecord) {
            memcpy((void *)nAddr, m_p, m_nEnd);
            return true;
        }
        for (uint32_t e = 0; e < o.nCount; e++) {
            if (!Record(o.nRecord, nAddr + (uintptr_t)e * nElemSize)) {
                return false;
            }
        }
        return m_nAt == m_nEnd;
    }

    std::vector<Pending> aPending;

private:
    bool Take(size_t n, const uint8_t ** pp) {
        if (m_nAt + n > m_nEnd) {
            return false;
        }
        *pp = m_p + m_nAt;
        m_nAt += n;
        return true;
    }

    bool Record(uint16_t nRecord, uintptr_t p) {
        const RecordDesc & D = S.pRecords[nRecord];
        for (uint32_t i = 0; i < D.nFields; i++) {
            if (!Field(D.pFields[i], p)) {
                return false;
            }
        }
        return true;
    }

    bool Field(const FieldDesc & f, uintptr_t nOwner) {
        const uintptr_t p = nOwner + f.nOffset;
        const uint8_t * b = nullptr;
        switch (f.eKind) {
        case FieldKind::Scalar: {
            const size_t n = (size_t)f.nElemSize * f.nCount;
            if (!Take(n, &b)) {
                return false;
            }
            memcpy((void *)p, b, n);
            return true;
        }
        case FieldKind::Skip:
            return true;
        case FieldKind::Struct:
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (!Record((uint16_t)f.nTarget, p + (uintptr_t)i * f.nElemSize)) {
                    return false;
                }
            }
            return true;
        case FieldKind::Union:
            for (uint32_t i = 0; i < f.nCount; i++) {
                const uintptr_t u = p + (uintptr_t)i * f.nElemSize;
                if (!Take(1, &b)) {
                    return false;
                }
                const uint8_t m = *b;
                if (m == 0xFE) {
                    continue;
                }
                if (m == 0xFF) {
                    if (!Take(f.nElemSize, &b)) {
                        return false;
                    }
                    memcpy((void *)u, b, f.nElemSize);
                    continue;
                }
                const RecordDesc & U = S.pRecords[f.nTarget];
                int nLast = m;
                if (f.nRule >= 0) {
                    const UnionRule & r = S.pRules[f.nRule];
                    for (uint32_t c = 0; c < r.nCases; c++) {
                        if (r.pCases[c].nFirst == m) {
                            nLast = r.pCases[c].nLast;
                        }
                    }
                }
                for (int j = m; j <= nLast && j < (int)U.nFields; j++) {
                    if (!Field(U.pFields[j], u)) {
                        return false;
                    }
                }
            }
            return true;
        case FieldKind::Func:
        case FieldKind::Pointer: {
            // Slots outside [nFirst, limit) hold no state: null, whatever a log wrote there. The
            // limit is read now, from what is restored so far (txt counts, earlier fields).
            const uint32_t nEndAt = f.eKind == FieldKind::Pointer ? Limit(S, f, nOwner) : f.nCount;
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (!Take(1, &b)) {
                    return false;
                }
                const uint8_t * pTag = b;
                size_t n = 0;
                switch (*pTag) {
                case 0: case 5: n = 0; break;
                case 1: case 2: case 4: n = 8; break;
                case 3: n = 10; break;
                case 6: {
                    const uint8_t * h = nullptr;
                    if (!Take(4, &h)) {
                        return false;
                    }
                    n = (size_t)Get16(h + 2) + 8;
                    break;
                }
                default:
                    return false;
                }
                if (n && !Take(n, &b)) {
                    return false;
                }
                const uintptr_t at = p + (uintptr_t)i * f.nElemSize;
                if (*pTag == 0 || (f.eKind == FieldKind::Pointer && (i < f.nFirst || i >= nEndAt))) {
                    PutPtr(at, 0);
                    continue;
                }
                if (*pTag == 5) {
                    PutPtr(at, 0);
                    R.nUnresolved++;
                    continue;
                }
                aPending.push_back(Pending{at, m_nId, &f, pTag, nOwner, i});
            }
            return true;
        }
        }
        return true;
    }

    const Schema & S;
    RestoreResult & R;
    uint32_t m_nId = 0;
    const uint8_t * m_p = nullptr;
    size_t m_nAt = 0, m_nEnd = 0;
};

void Missing(RestoreResult & r, const std::string & s) {
    r.nMissing++;
    if (r.aMissing.size() < 20) {
        r.aMissing.push_back(s);
    }
}

}  // namespace

RestoreResult Restore(const Schema & S, const std::vector<Object> & aObjects, const std::vector<std::vector<uint8_t>> & aBlobs,
    void * pRoot, const RestoreHooks & H) {
    RestoreResult r;
    const size_t nObjects = aObjects.size();
    if (!nObjects || aBlobs.size() != nObjects || aObjects[0].nRecord != (uint16_t)S.nRoot) {
        r.sError = "no root object";
        return r;
    }
    // Each object's element size and the block each outermost object needs.
    std::vector<uint32_t> aElem(nObjects);
    std::vector<uint64_t> aNeed(nObjects, 0);
    for (size_t i = 0; i < nObjects; i++) {
        const Object & o = aObjects[i];
        if (o.nRecord != kBytesRecord && o.nRecord >= S.nRecords) {
            r.sError = "object #" + std::to_string(i) + ": record " + std::to_string(o.nRecord) + " is not in this schema";
            return r;
        }
        // An array of no elements still has an address (a zero-sized allocation of the game's).
        aElem[i] = o.nRecord != kBytesRecord ? S.pRecords[o.nRecord].nSize : o.nCount ? (uint32_t)(aBlobs[i].size() / o.nCount) : 1;
        if (o.nRecord == kBytesRecord && (uint64_t)aElem[i] * o.nCount != aBlobs[i].size()) {
            r.sError = "object #" + std::to_string(i) + ": its bytes are not whole elements";
            return r;
        }
        const uint64_t nSize = (uint64_t)aElem[i] * (o.nCapacity > o.nCount ? o.nCapacity : o.nCount);
        const size_t nOuter = o.nParent == kNoParent ? i : o.nParent;
        if (o.nParent != kNoParent && (o.nParent >= nObjects || aObjects[o.nParent].nParent != kNoParent)) {
            r.sError = "object #" + std::to_string(i) + ": its container is not an allocation";
            return r;
        }
        const uint64_t nEnd = (o.nParent == kNoParent ? 0 : o.nParentOffset) + nSize;
        aNeed[nOuter] = std::max(aNeed[nOuter], nEnd);
    }
    // Memory: the root where the host put it, the other allocations from the allocator, the
    // objects inside them in place.
    r.aAddr.assign(nObjects, 0);
    r.aAddr[0] = (uintptr_t)pRoot;
    if (aNeed[0] > S.pRecords[S.nRoot].nSize) {
        r.sError = "an object lies past the end of the root";
        return r;
    }
    for (size_t i = 1; i < nObjects; i++) {
        if (aObjects[i].nParent != kNoParent) {
            continue;
        }
        void * p = H.pfnAlloc(H.pCtx, aObjects[i].nRecord, (size_t)aNeed[i]);
        if (!p) {
            r.sError = "out of memory at object #" + std::to_string(i);
            return r;
        }
        r.aAddr[i] = (uintptr_t)p;
        r.nAllocated++;
    }
    for (size_t i = 1; i < nObjects; i++) {
        if (aObjects[i].nParent != kNoParent) {
            r.aAddr[i] = r.aAddr[aObjects[i].nParent] + aObjects[i].nParentOffset;
            r.nInside++;
        }
    }
    // The fields. Containers first, so the objects inside them write over what the container's
    // writing put there (both are the same bytes when the state was consistent).
    Decoder d(S, r);
    for (int nPass = 0; nPass < 2; nPass++) {
        for (size_t i = 0; i < nObjects; i++) {
            if ((aObjects[i].nParent != kNoParent) != (nPass == 1)) {
                continue;
            }
            if (!d.Object((uint32_t)i, aObjects[i], r.aAddr[i], aElem[i], aBlobs[i])) {
                const char * szName = aObjects[i].nRecord == kBytesRecord ? "bytes" : S.pRecords[aObjects[i].nRecord].szName;
                r.sError = "object #" + std::to_string(i) + " (" + szName + "): its writing does not fit the schema";
                return r;
            }
        }
    }
    // Units by (type, GUID), once their scalars are back.
    std::map<std::pair<uint32_t, uint32_t>, uintptr_t> tUnits;
    for (size_t i = 0; i < nObjects; i++) {
        if (S.nUnitRecord >= 0 && aObjects[i].nRecord == (uint16_t)S.nUnitRecord) {
            for (uint32_t e = 0; e < aObjects[i].nCount; e++) {
                uint32_t nType = 0, nGuid = 0;
                const uintptr_t p = r.aAddr[i] + (uintptr_t)e * aElem[i];
                S.pfnUnitKey((const void *)p, &nType, &nGuid);
                tUnits[{nType, nGuid}] = p;
            }
        }
    }
    std::vector<const Pending *> aAssets;
    char sz[160];
    for (const Pending & x : d.aPending) {
        const uint8_t * p = x.pRef;
        r.nPointers++;
        uintptr_t v = 0;
        switch (p[0]) {
        case 1: {
            const uint32_t nId = Get32(p + 1);
            if (nId < nObjects) {
                v = r.aAddr[nId] + Get32(p + 5);
            } else {
                snprintf(sz, sizeof(sz), "object #%u %s: object %u is not in the snapshot", x.nObject, x.pField->szName, nId);
                Missing(r, sz);
            }
            break;
        }
        case 2: {
            auto it = tUnits.find({Get32(p + 1), Get32(p + 5)});
            if (it != tUnits.end()) {
                v = it->second;
            } else {
                snprintf(sz, sizeof(sz), "object #%u %s: unit (type %u, GUID %u) is not in the snapshot", x.nObject, x.pField->szName, Get32(p + 1),
                    Get32(p + 5));
                Missing(r, sz);
            }
            break;
        }
        case 3: {
            const uint16_t t = Get16(p + 1);
            const void * pBase = nullptr;
            uint32_t nCount = 0;
            const uint32_t nRow = Get32(p + 3);
            if (t < S.nTxt && S.pfnTxtRange(t, &pBase, &nCount) && nRow < nCount) {
                v = (uintptr_t)pBase + (uintptr_t)nRow * S.pTxt[t].nRowSize + Get32(p + 7);
            } else {
                snprintf(sz, sizeof(sz), "object #%u %s: txt %u row %u is not loaded", x.nObject, x.pField->szName, t, nRow);
                Missing(r, sz);
            }
            break;
        }
        case 4: {
            int64_t nId = 0;
            for (int k = 0; k < 8; k++) {
                nId |= (int64_t)((uint64_t)p[1 + k] << (8 * k));
            }
            const void * f = H.pFunctions && !H.pFunctions->aEntries.empty() ? H.pFunctions->Find(nId) : FunctionFromId(nId);
            if (f) {
                v = (uintptr_t)f;
            } else {
                snprintf(sz, sizeof(sz), "object #%u %s: function %lld has no function of this build", x.nObject, x.pField->szName, (long long)nId);
                Missing(r, sz);
            }
            break;
        }
        case 6:
            aAssets.push_back(&x);
            continue;
        default:
            break;
        }
        PutPtr(x.nAt, v);
    }
    // Windows of rows (ReplayState.h): their writing is the rows in order, read back above as if the
    // elements followed each other; each row goes to its start now that the row starts are back.
    // A log from before windows were written by rows (ReplaySession.h) holds the elements that
    // followed the window's start, and an allocation of that many: the window gets a block of its
    // span with those elements at its start, where the recording's memory had them.
    for (const Pending & x : d.aPending) {
        const FieldDesc & f = *x.pField;
        if (!f.tRowLen.nTerms || x.pRef[0] != 1) {
            continue;
        }
        const uint32_t nId = Get32(x.pRef + 1);
        if (nId >= nObjects || Get32(x.pRef + 5) != 0 || aObjects[nId].nRecord != kBytesRecord || aObjects[nId].nParent != kNoParent) {
            continue;  // a window inside a restored object: that object's writing holds its cells
        }
        const Object & o = aObjects[nId];
        const uint64_t w = EvalLen(S, f.tRowLen, x.nOwner, x.nIndex);
        uintptr_t nRowStarts = 0;
        memcpy(&nRowStarts, (const void *)(x.nOwner + f.nRowsAt), sizeof(nRowStarts));
        uint32_t nSpan = 0;
        if (!w || !WindowRows(nRowStarts, o.nCount, (uint32_t)w, &nSpan)) {
            continue;
        }
        const size_t e = aElem[nId];
        const std::vector<uint8_t> & aBlob = aBlobs[nId];
        Object tWindow = o;
        tWindow.nElemSize = (uint32_t)e;
        tWindow.nRowLen = (uint32_t)w;
        tWindow.nRowStarts = nRowStarts;
        if ((o.nCapacity > o.nCount ? o.nCapacity : o.nCount) >= nSpan) {
            tWindow.nAddr = r.aAddr[nId];
            memset((void *)tWindow.nAddr, 0, (size_t)nSpan * e);
            WriteElements(tWindow, aBlob.data(), aBlob.size());
            r.nWindows++;
            continue;
        }
        void * pBlock = H.pfnAlloc(H.pCtx, kBytesRecord, (size_t)nSpan * e);
        if (!pBlock) {
            r.sError = "out of memory for the window of object #" + std::to_string(nId);
            return r;
        }
        memcpy(pBlock, aBlob.data(), aBlob.size() < (size_t)nSpan * e ? aBlob.size() : (size_t)nSpan * e);
        PutPtr(x.nAt, (uintptr_t)pBlock);
        r.aAddr[nId] = (uintptr_t)pBlock;
        r.nWindowsLinear++;
    }
    if (H.pfnBeforeAssets) {
        H.pfnBeforeAssets(H.pCtx, r.aAddr);
    }
    for (const Pending * x : aAssets) {
        const uint8_t * p = x->pRef;
        const uint16_t k = Get16(p + 1);
        const uint16_t n = Get16(p + 3);
        const std::string sName((const char *)p + 5, n);
        const uint32_t nIndex = Get32(p + 5 + n), nOffset = Get32(p + 9 + n);
        void * v = k < S.nAssetKinds ? AssetFind(S.pAssetKinds[k], sName, nIndex, nOffset, true) : nullptr;
        if (!v) {
            snprintf(sz, sizeof(sz), "object #%u %s: asset %s %s[%u]+%u not found", x->nObject, x->pField->szName, k < S.nAssetKinds ? S.pAssetKinds[k] : "?",
                sName.c_str(), nIndex, nOffset);
            Missing(r, sz);
        }
        PutPtr(x->nAt, (uintptr_t)v);
    }
    r.bOk = true;
    return r;
}

}  // namespace Replay
