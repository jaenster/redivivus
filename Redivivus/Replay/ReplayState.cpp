// Redivivus' own code, not recovered from any Blizzard binary.
//
// The full-state serializer (ReplayState.h): the walk, the writing and the field-by-field compare.
#include "Redivivus/Replay/ReplayState.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <unordered_map>

#include "Redivivus/Replay/ReplayHost.h"

namespace Replay {

WalkCursor gtWalkCursor;

namespace {

uintptr_t ReadPtr(uintptr_t p) {
    uintptr_t v;
    memcpy(&v, (const void *)p, sizeof(v));
    return v;
}

int64_t ReadInt(uintptr_t p, uint32_t nSize) {
    switch (nSize) {
    case 1: { int8_t v; memcpy(&v, (const void *)p, 1); return v; }
    case 2: { int16_t v; memcpy(&v, (const void *)p, 2); return v; }
    case 4: { int32_t v; memcpy(&v, (const void *)p, 4); return v; }
    case 8: { int64_t v; memcpy(&v, (const void *)p, 8); return v; }
    default: return 0;
    }
}

uint64_t ReadUnsigned(uintptr_t p, uint32_t nSize) {
    switch (nSize) {
    case 1: { uint8_t v; memcpy(&v, (const void *)p, 1); return v; }
    case 2: { uint16_t v; memcpy(&v, (const void *)p, 2); return v; }
    case 4: { uint32_t v; memcpy(&v, (const void *)p, 4); return v; }
    case 8: { uint64_t v; memcpy(&v, (const void *)p, 8); return v; }
    default: return 0;
    }
}

void Put8(std::vector<uint8_t> & a, uint8_t v) { a.push_back(v); }
void Put16(std::vector<uint8_t> & a, uint16_t v) { a.push_back((uint8_t)v); a.push_back((uint8_t)(v >> 8)); }
void Put32(std::vector<uint8_t> & a, uint32_t v) { for (int i = 0; i < 4; i++) a.push_back((uint8_t)(v >> (8 * i))); }
void Put64(std::vector<uint8_t> & a, uint64_t v) { for (int i = 0; i < 8; i++) a.push_back((uint8_t)(v >> (8 * i))); }

bool IsWalked(Label e) {
    return e == Label::Own || e == Label::OwnArray || e == Label::Link || e == Label::Backref;
}

// "[i]" or "[i][j]" for element n of an array with dims.
std::string Index(const FieldDesc & f, uint32_t n) {
    if (f.nCount <= 1) {
        return std::string();
    }
    uint32_t aDims[3];
    int nDims = 0;
    for (int i = 0; i < 3 && f.anDims[i]; i++) {
        aDims[nDims++] = f.anDims[i];
    }
    if (!nDims) {
        aDims[nDims++] = f.nCount;
    }
    uint32_t aIx[3] = {0, 0, 0};
    for (int i = nDims - 1; i >= 0; i--) {
        aIx[i] = n % aDims[i];
        n /= aDims[i];
    }
    std::string s;
    char sz[16];
    for (int i = 0; i < nDims; i++) {
        snprintf(sz, sizeof(sz), "[%u]", aIx[i]);
        s += sz;
    }
    return s;
}

// The union rule's pick: [first, last] member, or -1 none, -2 raw.
int PickMember(const Schema & S, const FieldDesc & f, uintptr_t nOwner, int * pnLast) {
    const UnionRule & r = S.pRules[f.nRule];
    if (!r.nOnSize) {
        *pnLast = r.pCases[0].nLast;
        return r.pCases[0].nFirst;
    }
    const int64_t nOn = ReadInt(nOwner + r.nOnOffset, r.nOnSize);
    for (uint32_t i = 0; i < r.nCases; i++) {
        if (r.pCases[i].nValue == nOn) {
            *pnLast = r.pCases[i].nLast;
            return r.pCases[i].nFirst;
        }
    }
    return r.bRawOtherwise ? -2 : -1;
}

}  // namespace

uint64_t EvalLen(const Schema & S, const LenDesc & L, uintptr_t nOwner, uint32_t nIndex) {
    uint64_t n = 1;
    for (int i = 0; i < L.nTerms; i++) {
        const LenTerm & t = L.aTerms[i];
        int64_t v = 0;
        switch (t.bField) {
        case kLenConst:
            v = (int64_t)t.nValue;
            break;
        case kLenField:
            v = t.nSize < 4 ? (int64_t)ReadUnsigned(nOwner + t.nValue, t.nSize) : ReadInt(nOwner + t.nValue, t.nSize);
            break;
        case kLenIndexedField: {
            const uintptr_t a = nOwner + t.nValue + (uintptr_t)nIndex * t.nSize;
            v = t.nSize < 4 ? (int64_t)ReadUnsigned(a, t.nSize) : ReadInt(a, t.nSize);
            break;
        }
        case kLenExpr:
            v = S.pfnExpr ? (int64_t)(int32_t)S.pfnExpr(t.nValue, nIndex, (const void *)nOwner) : 0;
            break;
        default:
            break;
        }
        if (v <= 0) {
            return 0;
        }
        n *= (uint64_t)v;
    }
    if (L.nDivisor > 1) {
        n = (n + L.nDivisor - 1) / L.nDivisor;
    }
    return n;
}

uint32_t Limit(const Schema & S, const FieldDesc & f, uintptr_t nOwner) {
    if (!f.tLimit.nTerms) {
        return f.nCount;
    }
    const uint64_t n = EvalLen(S, f.tLimit, nOwner, 0);
    return n < f.nCount ? (uint32_t)n : f.nCount;
}

namespace {

int32_t RowStart(uintptr_t nRowStarts, uint32_t r) {
    int32_t v;
    memcpy(&v, (const void *)(nRowStarts + (uintptr_t)r * sizeof(int32_t)), sizeof(v));
    return v;
}

}  // namespace

bool WindowRows(uintptr_t nRowStarts, uint32_t nCount, uint32_t nRowLen, uint32_t * pnSpan) {
    if (!nRowStarts || !nRowLen || nCount % nRowLen || nCount / nRowLen < 2) {
        return false;
    }
    const uint32_t nRows = nCount / nRowLen;
    // The game's row starts begin at 0 (InitGridFromTileData and its siblings, DrlgGrid.cpp).
    int64_t nPrev = RowStart(nRowStarts, 0);
    if (nPrev != 0) {
        return false;
    }
    bool bContiguous = true;
    for (uint32_t r = 1; r < nRows; r++) {
        const int64_t v = RowStart(nRowStarts, r);
        if (v < nPrev + nRowLen || v > (int64_t)1 << 24) {
            return false;
        }
        bContiguous = bContiguous && v == (int64_t)r * nRowLen;
        nPrev = v;
    }
    if (bContiguous) {
        return false;
    }
    *pnSpan = (uint32_t)nPrev + nRowLen;
    return true;
}

uintptr_t ElementAddr(const Object & o, uint32_t k) {
    if (!o.nRowLen) {
        return o.nAddr + (uintptr_t)k * o.nElemSize;
    }
    const uint32_t r = k / o.nRowLen, c = k % o.nRowLen;
    return o.nAddr + ((uintptr_t)(uint32_t)RowStart(o.nRowStarts, r) + c) * o.nElemSize;
}

void ReadElements(const Object & o, std::vector<uint8_t> * pa) {
    const uint8_t * p = (const uint8_t *)o.nAddr;
    if (!o.nRowLen) {
        pa->assign(p, p + (size_t)o.nCount * o.nElemSize);
        return;
    }
    pa->clear();
    pa->reserve((size_t)o.nCount * o.nElemSize);
    const size_t nRow = (size_t)o.nRowLen * o.nElemSize;
    for (uint32_t r = 0; r < o.nCount / o.nRowLen; r++) {
        const uint8_t * q = p + (size_t)(uint32_t)RowStart(o.nRowStarts, r) * o.nElemSize;
        pa->insert(pa->end(), q, q + nRow);
    }
}

bool WriteElements(const Object & o, const uint8_t * pBytes, size_t nBytes) {
    if (o.nRecord != kBytesRecord || nBytes != (size_t)o.nCount * o.nElemSize) {
        return false;
    }
    if (!o.nRowLen) {
        memcpy((void *)o.nAddr, pBytes, nBytes);
        return true;
    }
    const size_t nRow = (size_t)o.nRowLen * o.nElemSize;
    for (uint32_t r = 0; r < o.nCount / o.nRowLen; r++) {
        memcpy((void *)(o.nAddr + (size_t)(uint32_t)RowStart(o.nRowStarts, r) * o.nElemSize), pBytes + r * nRow, nRow);
    }
    return true;
}

namespace {

class Walker {
public:
    Walker(const Schema & s, const WalkOptions & o, Snapshot & snap) : S(s), O(o), m_tSnap(snap) {}

    void Run(const void * pRoot) {
        Add((uintptr_t)pRoot, (uint16_t)S.nRoot, 1, S.pRecords[S.nRoot].nSize, O.bPaths ? std::string("pGame") : std::string());
        for (size_t i = 0; i < m_tSnap.aObjects.size(); i++) {
            const Object o = m_tSnap.aObjects[i];
            if (o.nRecord == kBytesRecord) {
                continue;
            }
            for (uint32_t e = 0; e < o.nCount && e < o.nUsed; e++) {
                std::string sPath;
                if (O.bPaths) {
                    sPath = o.sPath;
                    if (o.nCount > 1) {
                        sPath += "[" + std::to_string(e) + "]";
                    }
                }
                VisitRecord(o.nRecord, o.nAddr + (uintptr_t)e * o.nElemSize, sPath);
            }
        }
        Contain();
        if (Prune()) {
            Contain();
        }
        for (Object & o : m_tSnap.aObjects) {
            if (o.nRowLen) {
                m_tSnap.tStats.nWindows++;
                o.bOutside = o.nParent == kNoParent;
                m_tSnap.tStats.nOutside += o.bOutside;
            }
        }
        m_tSnap.aBlobs.resize(m_tSnap.aObjects.size());
        // Every object is written into one buffer that keeps its capacity, then copied out at its
        // exact size: growing each object's vector field by field cost most of a walk.
        std::vector<uint8_t> a;
        a.reserve(1u << 20);
        for (size_t i = 0; i < m_tSnap.aObjects.size(); i++) {
            const Object & o = m_tSnap.aObjects[i];
            if (o.nRecord == kBytesRecord) {
                ReadElements(o, &m_tSnap.aBlobs[i]);
                continue;
            }
            a.clear();
            for (uint32_t e = 0; e < o.nCount; e++) {
                if (e >= o.nUsed) {
                    EncodeNull(o.nRecord, a);
                    continue;
                }
                EncodeRecord(o.nRecord, o.nAddr + (uintptr_t)e * o.nElemSize, a);
            }
            m_tSnap.aBlobs[i].assign(a.begin(), a.end());
        }
    }

    // The object holding address p, or -1: the one starting last at or before p that covers it
    // (objects nest: a timer in its pool, a grid's cells in its block).
    // Objects are found through the pages they span, the few that span very many on their own: a
    // search back through every object that starts within the largest object's size of p cost
    // most of a walk.
    int Find(uintptr_t p) const {
        int nFound = -1;
        auto Consider = [&](uint32_t i) {
            const Object & o = m_tSnap.aObjects[i];
            if (o.nAddr > p || !m_aCurrent[i] || !Covers(o, p)) {
                return;
            }
            if (nFound < 0 || o.nAddr > m_tSnap.aObjects[nFound].nAddr) {
                nFound = (int)i;
            }
        };
        auto it = m_tPages.find(p >> kPageBits);
        if (it != m_tPages.end()) {
            for (const uint32_t i : it->second) {
                Consider(i);
            }
        }
        for (const uint32_t i : m_aHuge) {
            Consider(i);
        }
        return nFound;
    }

private:
    static constexpr uint32_t kPageBits = 12;
    static constexpr uintptr_t kHugePages = 64;   // objects spanning more are searched one by one

    static uintptr_t Bytes(const Object & o) { return (uintptr_t)o.nCapacity * o.nElemSize; }

    // Whether o holds p: a window only at its start (its span holds other rooms' cells between its
    // rows), any other object anywhere in its allocation.
    static bool Covers(const Object & o, uintptr_t p) {
        if (o.nRowLen) {
            return p == o.nAddr;
        }
        return p < o.nAddr + Bytes(o) || p == o.nAddr;
    }

    // Object i becomes the one found at its start, in place of the one there before.
    void Place(uint32_t i) {
        const Object & o = m_tSnap.aObjects[i];
        if (m_aCurrent.size() <= i) {
            m_aCurrent.resize(i + 1, false);
        }
        auto it = m_tByAddr.find(o.nAddr);
        if (it != m_tByAddr.end()) {
            m_aCurrent[it->second] = false;
            it->second = i;
        } else {
            m_tByAddr.emplace(o.nAddr, i);
        }
        m_aCurrent[i] = true;
        const uintptr_t nFirst = o.nAddr >> kPageBits;
        const uintptr_t nLast = o.nRowLen || !Bytes(o) ? nFirst : (o.nAddr + Bytes(o) - 1) >> kPageBits;
        if (nLast - nFirst >= kHugePages) {
            m_aHuge.push_back(i);
            return;
        }
        for (uintptr_t n = nFirst; n <= nLast; n++) {
            m_tPages[n].push_back(i);
        }
    }

    void Unindex() {
        m_tByAddr.clear();
        m_tPages.clear();
        m_aHuge.clear();
        m_aCurrent.clear();
    }

    // bRunsPast: add it even when it starts inside a known object, if it runs past that object's
    // end (an array in the tail of the block its record starts). An array is added with no
    // elements too: the game allocates arrays of a count that can be 0 (an NPC's empty trade
    // list), and such a pointer is not null.
    // nRowLen, nRowStarts: a window of rows (nCapacity its span).
    bool Add(uintptr_t p, uint16_t nRecord, uint32_t nCount, uint32_t nElemSize, std::string sPath, uint32_t nCapacity = 0,
        bool bRunsPast = false, uint32_t nRowLen = 0, uintptr_t nRowStarts = 0) {
        if (!p || (!nCount && !bRunsPast) || m_tSnap.aObjects.size() >= O.nMaxObjects) {
            return false;
        }
        const uint32_t nElem = nElemSize ? nElemSize : 1;
        const uint64_t nBytes = (uint64_t)(nCapacity > nCount ? nCapacity : nCount) * nElem;
        auto it = m_tByAddr.find(p);
        if (it != m_tByAddr.end()) {
            // One start, two objects: the walk met the first element of a block (a timer, the
            // first slot of its pool) before the block. The larger one is the allocation; the
            // other lies inside it (Contain).
            const Object & c = m_tSnap.aObjects[it->second];
            if (nBytes <= (uint64_t)c.nCapacity * c.nElemSize) {
                return false;
            }
        }
        const int nIn = it != m_tByAddr.end() ? -1 : Find(p);
        if (nIn >= 0) {
            const Object & c = m_tSnap.aObjects[nIn];
            const uintptr_t nEnd = c.nAddr + (uintptr_t)c.nCapacity * c.nElemSize;
            const uint32_t nReach = nRowLen ? nCapacity : nCount;
            if (!bRunsPast || p + (uintptr_t)nReach * (nElemSize ? nElemSize : 1) <= nEnd) {
                return false;
            }
        }
        Object o;
        o.nAddr = p;
        o.nRecord = nRecord;
        o.nCount = nCount;
        o.nCapacity = nCapacity > nCount ? nCapacity : nCount;
        o.nElemSize = nElemSize ? nElemSize : 1;
        o.nRowLen = nRowLen;
        o.nRowStarts = nRowStarts;
        o.sPath = std::move(sPath);
        m_tSnap.aObjects.push_back(std::move(o));
        Place((uint32_t)m_tSnap.aObjects.size() - 1);
        return true;
    }

    // Each object's outermost container, by a sweep in address order (larger first at one start).
    void Contain() {
        std::vector<uint32_t> a(m_tSnap.aObjects.size());
        for (uint32_t i = 0; i < a.size(); i++) {
            a[i] = i;
        }
        auto Size = [&](uint32_t i) { return (uintptr_t)m_tSnap.aObjects[i].nCapacity * m_tSnap.aObjects[i].nElemSize; };
        std::sort(a.begin(), a.end(), [&](uint32_t x, uint32_t y) {
            const Object & ox = m_tSnap.aObjects[x];
            const Object & oy = m_tSnap.aObjects[y];
            return ox.nAddr != oy.nAddr ? ox.nAddr < oy.nAddr : Size(x) > Size(y);
        });
        uint32_t nOuter = kNoParent;
        uintptr_t nEnd = 0;
        for (uint32_t i : a) {
            Object & o = m_tSnap.aObjects[i];
            if (nOuter != kNoParent && o.nAddr < nEnd) {
                o.nParent = nOuter;
                o.nParentOffset = (uint32_t)(o.nAddr - m_tSnap.aObjects[nOuter].nAddr);
                m_tSnap.tStats.nInside++;
                if (!o.nRowLen && o.nAddr + Size(i) > nEnd) {
                    nEnd = o.nAddr + Size(i);
                }
                continue;
            }
            if (o.nRowLen) {
                // A window holds no other object: the cells between its rows are other rooms'.
                continue;
            }
            nOuter = i;
            nEnd = o.nAddr + Size(i);
        }
    }

    // Drops the objects whose bytes their container's writing already holds (a timer the walk met
    // through a link before its pool, a sub-grid's cells inside the grid's): which slot of a pool a
    // timer holds changes every frame, the pool does not. Pointers to them are written as their
    // container's ID and an offset. Objects in the tail of a container (past its record) stay.
    bool Prune() {
        std::vector<Object> & a = m_tSnap.aObjects;
        std::vector<bool> aDrop(a.size(), false);
        bool bAny = false;
        for (size_t i = 1; i < a.size(); i++) {
            const Object & o = a[i];
            if (o.nParent == kNoParent) {
                continue;
            }
            const Object & c = a[o.nParent];
            const uint64_t nWritten = (uint64_t)c.nCount * c.nElemSize;
            if ((uint64_t)o.nParentOffset + (uint64_t)o.nCapacity * o.nElemSize <= nWritten) {
                aDrop[i] = true;
                bAny = true;
            }
        }
        if (!bAny) {
            return false;
        }
        std::vector<Object> aKept;
        aKept.reserve(a.size());
        for (size_t i = 0; i < a.size(); i++) {
            if (!aDrop[i]) {
                aKept.push_back(std::move(a[i]));
                aKept.back().nParent = kNoParent;
                aKept.back().nParentOffset = 0;
            }
        }
        a = std::move(aKept);
        Unindex();
        for (size_t i = 0; i < a.size(); i++) {
            auto it = m_tByAddr.find(a[i].nAddr);
            if (it == m_tByAddr.end() || (uint64_t)a[it->second].nCapacity * a[it->second].nElemSize < (uint64_t)a[i].nCapacity * a[i].nElemSize) {
                Place((uint32_t)i);
            }
        }
        m_tSnap.tStats.nInside = 0;
        return true;
    }

    uint32_t Length(const FieldDesc & f, uintptr_t nOwner, uintptr_t q, uint32_t nIndex) {
        if (f.tLen.bCstr) {
            const uint32_t nSize = f.nTargetElemSize ? f.nTargetElemSize : 1;
            uint32_t n = 0;
            while (n < O.nMaxArray && ReadUnsigned(q + (uintptr_t)n * nSize, nSize) != 0) {
                n++;
            }
            return n + 1;
        }
        uint64_t n = EvalLen(S, f.tLen, nOwner, nIndex);
        if (n > O.nMaxArray) {
            m_tSnap.tStats.nLenClamped++;
            n = O.nMaxArray;
        }
        return (uint32_t)n;
    }

    void VisitRecord(uint16_t nRecord, uintptr_t p, const std::string & sPath) {
        const RecordDesc & R = S.pRecords[nRecord];
        for (uint32_t i = 0; i < R.nFields; i++) {
            gtWalkCursor = WalkCursor{R.szName, R.pFields[i].szName, p};
            VisitField(R.pFields[i], p, sPath);
        }
    }

    void VisitField(const FieldDesc & f, uintptr_t nOwner, const std::string & sPath) {
        const uintptr_t p = nOwner + f.nOffset;
        switch (f.eKind) {
        case FieldKind::Struct: {
            const bool bIdentities = m_bIdentities;
            m_bIdentities = m_bIdentities || f.bUnread == 3;
            for (uint32_t i = 0; i < f.nCount; i++) {
                VisitRecord((uint16_t)f.nTarget, p + (uintptr_t)i * f.nElemSize, O.bPaths ? Join(sPath, f, i) : std::string());
            }
            m_bIdentities = bIdentities;
            break;
        }
        case FieldKind::Union:
            for (uint32_t i = 0; i < f.nCount; i++) {
                int nLast = 0;
                const int nFirst = f.nRule >= 0 ? PickMember(S, f, nOwner, &nLast) : -2;
                if (nFirst < 0) {
                    continue;
                }
                const RecordDesc & U = S.pRecords[f.nTarget];
                const std::string sUnion = O.bPaths ? Join(sPath, f, i) : std::string();
                for (int j = nFirst; j <= nLast; j++) {
                    VisitField(U.pFields[j], p + (uintptr_t)i * f.nElemSize, sUnion);
                }
            }
            break;
        case FieldKind::Pointer: {
            if (!IsWalked(f.eLabel)) {
                break;
            }
            const uint32_t nEndAt = Limit(S, f, nOwner);
            for (uint32_t i = f.nFirst; i < nEndAt; i++) {
                const uintptr_t q = ReadPtr(p + (uintptr_t)i * f.nElemSize);
                if (!q) {
                    continue;
                }
                const bool bArray = f.eLabel == Label::OwnArray;
                // A pointer into a known object adds nothing (Add), unless it is the start of a
                // larger one.
                const int nKnown = Find(q);
                if (nKnown >= 0 && !bArray && m_tSnap.aObjects[nKnown].nAddr != q) {
                    continue;
                }
                const uint32_t n = bArray ? Length(f, nOwner, q, i) : 1;
                uint16_t nRecord = f.nTarget >= 0 ? (uint16_t)f.nTarget : kBytesRecord;
                if (f.nPolyTarget >= 0 && (ReadUnsigned(q + f.nPolyOffset, f.nPolySize) & f.nPolyMask) != 0) {
                    nRecord = (uint16_t)f.nPolyTarget;
                }
                const uint32_t nElem = nRecord != kBytesRecord ? S.pRecords[nRecord].nSize : f.nTargetElemSize;
                if (!nElem) {
                    continue;
                }
                uint32_t nCap = 0;
                if (bArray && f.tCap.nTerms) {
                    const uint64_t c = EvalLen(S, f.tCap, nOwner, i);
                    nCap = c > O.nMaxArray ? O.nMaxArray : (uint32_t)c;
                }
                // A window of rows: written row by row, its span the allocation it claims. Row
                // starts that are no window (contiguous rows: a grid of its own) leave a plain array.
                uint32_t nRowLen = 0, nSpan = 0;
                uintptr_t nRowStarts = 0;
                if (bArray && f.tRowLen.nTerms) {
                    const uint64_t w = EvalLen(S, f.tRowLen, nOwner, i);
                    const uintptr_t rs = ReadPtr(nOwner + f.nRowsAt);
                    if (w && w <= n && WindowRows(rs, n, (uint32_t)w, &nSpan) && nSpan <= O.nMaxArray) {
                        nRowLen = (uint32_t)w;
                        nRowStarts = rs;
                        nCap = nSpan;
                    }
                }
                std::string sChild;
                if (O.bPaths) {
                    sChild = Join(sPath, f, i);
                }
                if (Add(q, nRecord, n, nElem, std::move(sChild), nCap, bArray, nRowLen, nRowStarts)) {
                    if (bArray && f.tUsed.nTerms) {
                        const uint64_t u = EvalLen(S, f.tUsed, nOwner, i);
                        m_tSnap.aObjects.back().nUsed = u < n ? (uint32_t)u : n;
                    }
                    m_tSnap.aObjects.back().bIdentities = m_bIdentities && bArray && nRecord == kBytesRecord;
                }
            }
            break;
        }
        default:
            break;
        }
    }

    std::string Join(const std::string & sPath, const FieldDesc & f, uint32_t i) const {
        return sPath + "->" + f.szName + Index(f, i);
    }

    // An element that is no state (past its array's used= count): zero scalars, null pointers, no
    // union member.
    void EncodeNull(uint16_t nRecord, std::vector<uint8_t> & a) {
        const RecordDesc & R = S.pRecords[nRecord];
        for (uint32_t i = 0; i < R.nFields; i++) {
            const FieldDesc & f = R.pFields[i];
            switch (f.eKind) {
            case FieldKind::Scalar:
                a.insert(a.end(), (size_t)f.nElemSize * f.nCount, 0);
                break;
            case FieldKind::Struct:
                for (uint32_t k = 0; k < f.nCount; k++) {
                    EncodeNull((uint16_t)f.nTarget, a);
                }
                break;
            case FieldKind::Union:
                a.insert(a.end(), f.nCount, 0xFE);
                break;
            case FieldKind::Func:
            case FieldKind::Pointer:
                a.insert(a.end(), f.nCount, 0);
                break;
            case FieldKind::Skip:
                break;
            }
        }
    }

    void EncodeRecord(uint16_t nRecord, uintptr_t p, std::vector<uint8_t> & a) {
        const RecordDesc & R = S.pRecords[nRecord];
        for (uint32_t i = 0; i < R.nFields; i++) {
            gtWalkCursor = WalkCursor{R.szName, R.pFields[i].szName, p};
            EncodeField(R.pFields[i], p, a);
        }
    }

    void EncodeField(const FieldDesc & f, uintptr_t nOwner, std::vector<uint8_t> & a) {
        const uintptr_t p = nOwner + f.nOffset;
        switch (f.eKind) {
        case FieldKind::Scalar: {
            const uint8_t * b = (const uint8_t *)p;
            a.insert(a.end(), b, b + (size_t)f.nElemSize * f.nCount);
            break;
        }
        case FieldKind::Skip:
            m_tSnap.tStats.nSkipped++;
            break;
        case FieldKind::Struct:
            for (uint32_t i = 0; i < f.nCount; i++) {
                EncodeRecord((uint16_t)f.nTarget, p + (uintptr_t)i * f.nElemSize, a);
            }
            break;
        case FieldKind::Union:
            for (uint32_t i = 0; i < f.nCount; i++) {
                const uintptr_t u = p + (uintptr_t)i * f.nElemSize;
                int nLast = 0;
                const int nFirst = f.nRule >= 0 ? PickMember(S, f, nOwner, &nLast) : -2;
                if (nFirst == -1) {
                    Put8(a, 0xFE);
                } else if (nFirst == -2) {
                    Put8(a, 0xFF);
                    a.insert(a.end(), (const uint8_t *)u, (const uint8_t *)u + f.nElemSize);
                } else {
                    Put8(a, (uint8_t)nFirst);
                    const RecordDesc & U = S.pRecords[f.nTarget];
                    for (int j = nFirst; j <= nLast; j++) {
                        EncodeField(U.pFields[j], u, a);
                    }
                }
            }
            break;
        case FieldKind::Func:
            for (uint32_t i = 0; i < f.nCount; i++) {
                const uintptr_t q = ReadPtr(p + (uintptr_t)i * f.nElemSize);
                const uint32_t nId = q ? Function(q) : 0;
                if (!q) {
                    Put8(a, 0);
                } else if (!nId) {
                    Put8(a, 5);
                    m_tSnap.tStats.nUnresolved++;
                    m_tSnap.tStats.nUnknownFunctions++;
                } else {
                    Put8(a, 4);
                    Put64(a, nId);
                }
            }
            break;
        case FieldKind::Pointer: {
            const uint32_t nEndAt = Limit(S, f, nOwner);
            for (uint32_t i = 0; i < f.nCount; i++) {
                const uintptr_t q = ReadPtr(p + (uintptr_t)i * f.nElemSize);
                if (i < f.nFirst || i >= nEndAt) {
                    // Not a slot the game keeps a pointer in (never written, whatever the memory
                    // held before): not state, written as null. Logs that wrote 5 for a slot
                    // holding something are read alike: the compare skips these slots.
                    Put8(a, 0);
                    continue;
                }
                EncodeRef(f, q, a);
            }
            break;
        }
        }
    }

    void EncodeRef(const FieldDesc & f, uintptr_t q, std::vector<uint8_t> & a) {
        if (!q) {
            Put8(a, 0);
            return;
        }
        if (f.eLabel == Label::Asset) {
            const AssetHit * h = f.nTxt >= 0 && (uint32_t)f.nTxt < S.nAssetKinds ? Asset((uint32_t)f.nTxt, q) : nullptr;
            if (h) {
                Put8(a, 6);
                Put16(a, (uint16_t)f.nTxt);
                Put16(a, (uint16_t)h->sName.size());
                a.insert(a.end(), h->sName.begin(), h->sName.end());
                Put32(a, h->nIndex);
                Put32(a, h->nOffset);
                return;
            }
            Put8(a, 5);
            m_tSnap.tStats.nUnresolved++;
            return;
        }
        if (f.eLabel == Label::Unit || (S.nUnitRecord >= 0 && f.nTarget == S.nUnitRecord)) {
            // Only a unit the walk reached is read: one it did not reach (freed, or never in the
            // game's unit table) is not dereferenced.
            const int n = Find(q);
            if (n < 0 || m_tSnap.aObjects[n].nRecord != (uint16_t)S.nUnitRecord || m_tSnap.aObjects[n].nAddr != q) {
                Put8(a, 5);
                m_tSnap.tStats.nUnresolved++;
                return;
            }
            uint32_t nType = 0, nGuid = 0;
            S.pfnUnitKey((const void *)q, &nType, &nGuid);
            Put8(a, 2);
            Put32(a, nType);
            Put32(a, nGuid);
            return;
        }
        if (f.eLabel == Label::Txt && f.nTxt >= 0) {
            const char * szRecord = S.pTxt[f.nTxt].szRecord;
            for (uint32_t t = 0; t < S.nTxt; t++) {
                if (strcmp(S.pTxt[t].szRecord, szRecord) != 0) {
                    continue;
                }
                uintptr_t b = 0;
                uint32_t nCount = 0;
                if (!TxtRange(t, &b, &nCount)) {
                    continue;
                }
                const uint32_t nRow = S.pTxt[t].nRowSize;
                if (q >= b && q < b + (uintptr_t)nCount * nRow) {
                    Put8(a, 3);
                    Put16(a, (uint16_t)t);
                    Put32(a, (uint32_t)((q - b) / nRow));
                    Put32(a, (uint32_t)((q - b) % nRow));
                    return;
                }
            }
            Put8(a, 5);
            m_tSnap.tStats.nUnresolved++;
            return;
        }
        const int n = Find(q);
        if (n >= 0) {
            Put8(a, 1);
            Put32(a, (uint32_t)n);
            Put32(a, (uint32_t)(q - m_tSnap.aObjects[n].nAddr));
            return;
        }
        Put8(a, 5);
        m_tSnap.tStats.nUnresolved++;
    }

    // What the host says is asked once a walk: a txt table's rows, a function's ID, an asset's key
    // (the host's lookups are the host's code, unoptimised in Charon, and a walk asks the same
    // things thousands of times; within one walk the answers cannot change).
    struct AssetHit {
        std::string sName;
        uint32_t nIndex = 0;
        uint32_t nOffset = 0;
    };

    // A table's rows, false when the host has none.
    bool TxtRange(uint32_t t, uintptr_t * pnBase, uint32_t * pnCount) {
        if (m_aTxt.empty()) {
            m_aTxt.assign(S.nTxt, TxtRows{});
        }
        TxtRows & r = m_aTxt[t];
        if (!r.bAsked) {
            r.bAsked = true;
            const void * pBase = nullptr;
            uint32_t nCount = 0;
            if (S.pfnTxtRange(t, &pBase, &nCount)) {
                r.nBase = (uintptr_t)pBase;
                r.nCount = nCount;
                r.bHas = true;
            }
        }
        *pnBase = r.nBase;
        *pnCount = r.nCount;
        return r.bHas;
    }

    uint32_t Function(uintptr_t q) {
        auto it = m_tFunctions.find(q);
        if (it != m_tFunctions.end()) {
            return it->second;
        }
        const uint32_t nId = FunctionId((const void *)q);
        m_tFunctions.emplace(q, nId);
        return nId;
    }

    // Null when the host has no key for it.
    const AssetHit * Asset(uint32_t nKind, uintptr_t q) {
        if (m_aAssets.size() <= nKind) {
            m_aAssets.resize(nKind + 1);
        }
        auto it = m_aAssets[nKind].find(q);
        if (it == m_aAssets[nKind].end()) {
            AssetHit h;
            const bool bHit = HostAssetKey(S.pAssetKinds[nKind], (const void *)q, &h.sName, &h.nIndex, &h.nOffset);
            it = m_aAssets[nKind].emplace(q, std::make_pair(bHit, std::move(h))).first;
        }
        return it->second.first ? &it->second.second : nullptr;
    }

    struct TxtRows {
        bool bAsked = false;
        bool bHas = false;
        uintptr_t nBase = 0;
        uint32_t nCount = 0;
    };

    const Schema & S;
    const WalkOptions & O;
    Snapshot & m_tSnap;
    std::vector<TxtRows> m_aTxt;
    std::unordered_map<uintptr_t, uint32_t> m_tFunctions;
    std::vector<std::unordered_map<uintptr_t, std::pair<bool, AssetHit>>> m_aAssets;
    std::unordered_map<uintptr_t, uint32_t> m_tByAddr;   // the object found at each start
    std::unordered_map<uintptr_t, std::vector<uint32_t>> m_tPages;   // the objects on each page
    std::vector<uint32_t> m_aHuge;   // the objects spanning kHugePages and more
    std::vector<bool> m_aCurrent;   // whether an object is still the one found at its start
    bool m_bIdentities = false;     // inside a record embedded at a field labelled identities
};

// ---------- compare ----------

// The bytes after a reference's tag (p at the tag, n bytes available from it).
size_t RefSize(const uint8_t * p, size_t n) {
    switch (p[0]) {
    case 1: return 8;
    case 2: return 8;
    case 3: return 10;
    case 4: return 8;
    case 6: return n >= 5 ? 2 + 2 + (size_t)(p[3] | (p[4] << 8)) + 8 : 0;
    default: return 0;
    }
}

uint32_t Get32(const uint8_t * p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

std::string FormatRef(const Schema & S, const uint8_t * p) {
    char sz[160];
    switch (p[0]) {
    case 0: return "null";
    case 1: snprintf(sz, sizeof(sz), "object #%u+%u", Get32(p + 1), Get32(p + 5)); return sz;
    case 2: snprintf(sz, sizeof(sz), "unit (type %u, GUID %u)", Get32(p + 1), Get32(p + 5)); return sz;
    case 3: {
        const uint16_t t = (uint16_t)(p[1] | (p[2] << 8));
        snprintf(sz, sizeof(sz), "%s[%u]+%u", t < S.nTxt ? S.pTxt[t].szName : "?", Get32(p + 3), Get32(p + 7));
        return sz;
    }
    case 4: {
        uint64_t v = 0;
        for (int i = 0; i < 8; i++) v |= (uint64_t)p[1 + i] << (8 * i);
        const char * szName = FunctionNameAt((uint32_t)v);
        snprintf(sz, sizeof(sz), "function %08llx%s%s", (unsigned long long)v, szName ? " " : "", szName ? szName : "");
        return sz;
    }
    case 5: return "unresolved";
    case 6: {
        const uint16_t k = (uint16_t)(p[1] | (p[2] << 8));
        const uint16_t n = (uint16_t)(p[3] | (p[4] << 8));
        const uint8_t * q = p + 5 + n;
        snprintf(sz, sizeof(sz), "%s %.*s[%u]+%u", k < S.nAssetKinds ? S.pAssetKinds[k] : "?", (int)(n > 100 ? 100 : n), (const char *)p + 5,
            Get32(q), Get32(q + 4));
        return sz;
    }
    default: return "?";
    }
}

std::string FormatScalar(const uint8_t * p, uint32_t nSize) {
    char sz[64];
    switch (nSize) {
    case 1: snprintf(sz, sizeof(sz), "%u (0x%02x)", p[0], p[0]); break;
    case 2: { const unsigned v = (unsigned)(p[0] | (p[1] << 8)); snprintf(sz, sizeof(sz), "%u (0x%04x)", v, v); break; }
    case 4: { const uint32_t v = Get32(p); snprintf(sz, sizeof(sz), "%d (0x%08x)", (int32_t)v, v); break; }
    case 8: {
        const uint64_t v = (uint64_t)Get32(p) | ((uint64_t)Get32(p + 4) << 32);
        snprintf(sz, sizeof(sz), "%lld (0x%016llx)", (long long)v, (unsigned long long)v);
        break;
    }
    default: {
        std::string s;
        for (uint32_t i = 0; i < nSize && i < 16; i++) {
            snprintf(sz, sizeof(sz), "%02x", p[i]);
            s += sz;
        }
        return nSize > 16 ? s + "..." : s;
    }
    }
    return sz;
}

struct Restore {
    uintptr_t nAddr;
    const uint8_t * pBytes;
    size_t nSize;
};

// A stale pointer to point at the recording's object: where the live pointer is, and the object.
struct Stale {
    uintptr_t nAddr;
    uint32_t nId;  // kStaleNowhereId: point at StaleNowhere(); kStaleUnitId: the unit nType, nOffset (its GUID)
    uint32_t nOffset;
    uint32_t nType = 0;
};
constexpr uint32_t kStaleNowhereId = 0xFFFFFFFFu;
constexpr uint32_t kStaleUnitId = 0xFFFFFFFEu;
const uint8_t kStaleNowhere = 0;

class Differ {
public:
    Differ(const Schema & s, const CompareOptions & o, CompareResult & r, std::vector<Restore> & aRestore, std::vector<Stale> & aStale)
        : S(s), O(o), m_tR(r), m_aRestore(aRestore), m_aStale(aStale) {}

    // false when the writings stop matching in layout (a union member or a pointer tag differs).
    bool Object(uint32_t nId, const Replay::Object & tLive, const std::vector<uint8_t> & aRec, const std::vector<uint8_t> & aLive) {
        const uint16_t nRecord = tLive.nRecord;
        const uint32_t nCount = tLive.nCount, nElemSize = tLive.nElemSize;
        const uintptr_t nAddr = tLive.nAddr;
        const std::string & sPath = tLive.sPath;
        m_nId = nId;
        m_pRec = aRec.data();
        m_pLive = aLive.data();
        m_nRecEnd = aRec.size();
        m_nLiveEnd = aLive.size();
        m_nRecAt = m_nLiveAt = 0;
        m_nBefore = m_tR.nFields;
        bool bOk = true;
        if (nRecord == kBytesRecord) {
            if (aRec.size() != aLive.size()) {
                Shape(sPath, "length " + std::to_string(aRec.size()), "length " + std::to_string(aLive.size()));
                return false;
            }
            if (tLive.bIdentities) {
                Identities(tLive, aRec, aLive);
                return true;
            }
            for (size_t i = 0; i < aRec.size(); i += nElemSize) {
                if (memcmp(m_pRec + i, m_pLive + i, nElemSize) != 0) {
                    const uint32_t k = (uint32_t)(i / nElemSize);
                    // A window's cell by [row][column].
                    const std::string sIx = tLive.nRowLen ? "[" + std::to_string(k / tLive.nRowLen) + "][" + std::to_string(k % tLive.nRowLen) + "]"
                                                          : "[" + std::to_string(k) + "]";
                    Scalar(sPath + sIx, ElementAddr(tLive, k), m_pRec + i, m_pLive + i, nElemSize);
                }
            }
            return true;
        }
        for (uint32_t e = 0; e < nCount && bOk; e++) {
            if (e >= tLive.nUsed) {
                // No state (ReplayState.h): stepped over in both writings.
                const RecordDesc & R = S.pRecords[nRecord];
                for (uint32_t j = 0; j < R.nFields && bOk; j++) {
                    bOk = Step(R.pFields[j], m_pRec, m_nRecAt, m_nRecEnd) && Step(R.pFields[j], m_pLive, m_nLiveAt, m_nLiveEnd);
                }
                continue;
            }
            const std::string sElem = nCount > 1 ? sPath + "[" + std::to_string(e) + "]" : sPath;
            bOk = Record(nRecord, nAddr + (uintptr_t)e * nElemSize, sElem);
        }
        return bOk;
    }

private:
    bool Record(uint16_t nRecord, uintptr_t p, const std::string & sPath, const char * szSep = "->") {
        const RecordDesc & R = S.pRecords[nRecord];
        for (uint32_t i = 0; i < R.nFields; i++) {
            if (!Field(R.pFields[i], p, sPath, szSep, IsAbsent(nRecord, i))) {
                return false;
            }
        }
        return true;
    }

    bool IsAbsent(uint32_t nRecord, uint32_t nField) const {
        return O.pAbsent && nRecord < O.pAbsent->size() && nField < (*O.pAbsent)[nRecord].size() && (*O.pAbsent)[nRecord][nField];
    }

    // Steps over one field's writing in one of the two streams (a field the recording has no value for).
    bool Step(const FieldDesc & f, const uint8_t * b, size_t & at, size_t end) {
        switch (f.eKind) {
        case FieldKind::Scalar:
            at += (size_t)f.nElemSize * f.nCount;
            return at <= end;
        case FieldKind::Skip:
            return true;
        case FieldKind::Struct:
            for (uint32_t i = 0; i < f.nCount; i++) {
                const RecordDesc & R = S.pRecords[f.nTarget];
                for (uint32_t j = 0; j < R.nFields; j++) {
                    if (!Step(R.pFields[j], b, at, end)) {
                        return false;
                    }
                }
            }
            return true;
        case FieldKind::Union:
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (at >= end) {
                    return false;
                }
                const uint8_t m = b[at++];
                if (m == 0xFF) {
                    at += f.nElemSize;
                } else if (m != 0xFE) {
                    const RecordDesc & U = S.pRecords[f.nTarget];
                    int nLast = m;
                    for (uint32_t c = 0; f.nRule >= 0 && c < S.pRules[f.nRule].nCases; c++) {
                        if (S.pRules[f.nRule].pCases[c].nFirst == m) {
                            nLast = S.pRules[f.nRule].pCases[c].nLast;
                        }
                    }
                    for (int j = m; j <= nLast && j < (int)U.nFields; j++) {
                        if (!Step(U.pFields[j], b, at, end)) {
                            return false;
                        }
                    }
                }
            }
            return at <= end;
        case FieldKind::Func:
        case FieldKind::Pointer:
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (at >= end) {
                    return false;
                }
                at += 1 + RefSize(b + at, end - at);
            }
            return at <= end;
        }
        return true;
    }

    bool Field(const FieldDesc & f, uintptr_t nOwner, const std::string & sPath, const char * szSep, bool bAbsent = false) {
        if (bAbsent) {
            m_tR.nAbsent++;
            return Step(f, m_pRec, m_nRecAt, m_nRecEnd) && Step(f, m_pLive, m_nLiveAt, m_nLiveEnd);
        }
        const uintptr_t p = nOwner + f.nOffset;
        const std::string sField = sPath + (sPath.empty() ? "" : szSep) + f.szName;
        switch (f.eKind) {
        case FieldKind::Scalar: {
            const size_t n = (size_t)f.nElemSize * f.nCount;
            if (m_nRecAt + n > m_nRecEnd || m_nLiveAt + n > m_nLiveEnd) {
                return false;
            }
            const uint8_t * a = m_pRec + m_nRecAt;
            const uint8_t * b = m_pLive + m_nLiveAt;
            if (f.eLabel == Label::Unread &&
                (f.bUnread != 2 || (ReadUnsigned(nOwner + f.nUnreadIfOffset, f.nUnreadIfSize) & f.nUnreadIfMask) == f.nUnreadIfValue)) {
                // What the allocator left there (ReplaySchema.h): counted, never a mismatch. With a
                // byte mask only those bytes; a difference in the others is one.
                for (uint32_t i = 0; i < f.nCount; i++) {
                    const uint8_t * ae = a + (size_t)i * f.nElemSize;
                    const uint8_t * be = b + (size_t)i * f.nElemSize;
                    bool bUnread = false, bRead = false;
                    for (uint32_t k = 0; k < f.nElemSize; k++) {
                        if (ae[k] != be[k]) {
                            (!f.nUnreadBytes || (k < 8 && (f.nUnreadBytes >> k) & 1) ? bUnread : bRead) = true;
                        }
                    }
                    if (bRead) {
                        Scalar(sField + Index(f, i), p + (uintptr_t)i * f.nElemSize, ae, be, f.nElemSize);
                    } else {
                        m_tR.nUnread += bUnread;
                    }
                }
            } else if (memcmp(a, b, n) != 0) {
                for (uint32_t i = 0; i < f.nCount; i++) {
                    if (memcmp(a + (size_t)i * f.nElemSize, b + (size_t)i * f.nElemSize, f.nElemSize) != 0) {
                        Scalar(sField + Index(f, i), p + (uintptr_t)i * f.nElemSize, a + (size_t)i * f.nElemSize,
                            b + (size_t)i * f.nElemSize, f.nElemSize);
                    }
                }
            }
            m_nRecAt += n;
            m_nLiveAt += n;
            return true;
        }
        case FieldKind::Skip:
            return true;
        case FieldKind::Struct:
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (!Record((uint16_t)f.nTarget, p + (uintptr_t)i * f.nElemSize, sField + Index(f, i), ".")) {
                    return false;
                }
            }
            return true;
        case FieldKind::Union:
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (m_nRecAt >= m_nRecEnd || m_nLiveAt >= m_nLiveEnd) {
                    return false;
                }
                const uint8_t a = m_pRec[m_nRecAt++], b = m_pLive[m_nLiveAt++];
                const std::string sU = sField + Index(f, i);
                if (a != b) {
                    Shape(sU, "member " + std::to_string(a), "member " + std::to_string(b));
                    return false;
                }
                const uintptr_t u = p + (uintptr_t)i * f.nElemSize;
                if (a == 0xFF) {
                    const size_t n = f.nElemSize;
                    if (memcmp(m_pRec + m_nRecAt, m_pLive + m_nLiveAt, n) != 0) {
                        Scalar(sU, u, m_pRec + m_nRecAt, m_pLive + m_nLiveAt, (uint32_t)n);
                    }
                    m_nRecAt += n;
                    m_nLiveAt += n;
                } else if (a != 0xFE) {
                    const RecordDesc & U = S.pRecords[f.nTarget];
                    int nLast = a;
                    for (uint32_t c = 0; c < S.pRules[f.nRule].nCases; c++) {
                        if (S.pRules[f.nRule].pCases[c].nFirst == a) {
                            nLast = S.pRules[f.nRule].pCases[c].nLast;
                        }
                    }
                    for (int j = a; j <= nLast; j++) {
                        if (!Field(U.pFields[j], u, sU, ".", IsAbsent((uint32_t)f.nTarget, (uint32_t)j))) {
                            return false;
                        }
                    }
                }
            }
            return true;
        case FieldKind::Func:
        case FieldKind::Pointer: {
            // Slots outside [nFirst, limit) are no state (ReplayState.h, the writing of a pointer
            // array with first= / limit=), whatever a log holds there.
            const uint32_t nEndAt = f.eKind == FieldKind::Pointer ? Limit(S, f, nOwner) : f.nCount;
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (m_nRecAt >= m_nRecEnd || m_nLiveAt >= m_nLiveEnd) {
                    return false;
                }
                const uint8_t * a = m_pRec + m_nRecAt;
                const uint8_t * b = m_pLive + m_nLiveAt;
                const size_t na = 1 + RefSize(a, m_nRecEnd - m_nRecAt), nb = 1 + RefSize(b, m_nLiveEnd - m_nLiveAt);
                if (m_nRecAt + na > m_nRecEnd || m_nLiveAt + nb > m_nLiveEnd) {
                    return false;
                }
                if (f.eKind == FieldKind::Pointer && (i < f.nFirst || i >= nEndAt)) {
                    m_nRecAt += na;
                    m_nLiveAt += nb;
                    continue;
                }
                if (*a == 5) {
                    m_tR.aUnresolved.push_back(sField + Index(f, i));
                }
                if (na != nb || memcmp(a, b, na) != 0) {
                    if (f.bUnread == 4 && *a == 1 && (*b == 5 || *b == 1) && na >= 9) {
                        // A stale pointer (ReplaySchema.h): the recording names the object its
                        // allocator put at the freed address, ours points at freed memory or at
                        // what our allocator put there. The live pointer is pointed at the
                        // recording's object, as 1.14d's address compare sees it.
                        m_tR.nStaleOther += *b == 1;
                        uint32_t nId = 0, nOff = 0;
                        memcpy(&nId, a + 1, sizeof(nId));
                        memcpy(&nOff, a + 5, sizeof(nOff));
                        m_aStale.push_back(Stale{p + (uintptr_t)i * f.nElemSize, nId, nOff});
                        m_tR.nStale++;
                    } else if (f.bUnread == 4 && *a == 2 && (*b == 5 || *b == 2) && na >= 9) {
                        // The same for a unit pointer: the recording names the unit (type, GUID)
                        // 1.14d's allocator put at the freed address.
                        m_tR.nStaleOther += *b == 2;
                        uint32_t nType = 0, nGuid = 0;
                        memcpy(&nType, a + 1, sizeof(nType));
                        memcpy(&nGuid, a + 5, sizeof(nGuid));
                        m_aStale.push_back(Stale{p + (uintptr_t)i * f.nElemSize, kStaleUnitId, nGuid, nType});
                        m_tR.nStale++;
                    } else if (f.bUnread == 4 && *a == 5 && (*b == 1 || *b == 2)) {
                        // Stale the other way: 1.14d's address held no object, ours reused it.
                        m_aStale.push_back(Stale{p + (uintptr_t)i * f.nElemSize, kStaleNowhereId, 0});
                        m_tR.nStale++;
                        m_tR.nStaleDangling++;
                    } else if (f.bUnread == 1 ||
                        (f.bUnread == 2 && (ReadUnsigned(nOwner + f.nUnreadIfOffset, f.nUnreadIfSize) & f.nUnreadIfMask) == f.nUnreadIfValue)) {
                        // A pointer 1.14d never reads (ReplaySchema.h): counted, never a mismatch.
                        m_tR.nUnread++;
                    } else {
                        Shape(sField + Index(f, i), FormatRef(S, a), FormatRef(S, b));
                    }
                }
                m_nRecAt += na;
                m_nLiveAt += nb;
            }
            return true;
        }
        }
        return true;
    }

    // Cells that hold pointers as ints (Object::bIdentities): a recording's values are 1.14d
    // addresses, ours are this process's, so a cell is compared by which cells name the same
    // thing: each value stands for the first cell that holds it (0 for none), and a cell differs
    // when that cell is not the same in both. Never restored: the recorded addresses mean nothing
    // here. A 64-bit target keeps the cells pointer-sized (DrlgLogic.cpp's coord-index grid), so the
    // walk's 4-byte elements are not its cells: counted, not compared.
    void Identities(const Replay::Object & tLive, const std::vector<uint8_t> & aRec, const std::vector<uint8_t> & aLive) {
        const uint32_t nElemSize = tLive.nElemSize;
        const uint32_t n = nElemSize ? (uint32_t)(aRec.size() / nElemSize) : 0;
        if (sizeof(void *) != 4 || nElemSize != 4) {
            m_tR.nIdentityCellsSkipped += n;
            return;
        }
        m_tR.nIdentityCells += n;
        std::unordered_map<uint32_t, uint32_t> tRec, tLiveFirst;
        for (uint32_t k = 0; k < n; k++) {
            uint32_t a = 0, b = 0;
            memcpy(&a, m_pRec + (size_t)k * 4, 4);
            memcpy(&b, m_pLive + (size_t)k * 4, 4);
            const uint32_t ra = a ? tRec.emplace(a, k + 1).first->second : 0;
            const uint32_t rb = b ? tLiveFirst.emplace(b, k + 1).first->second : 0;
            if (ra != rb) {
                const std::string sIx = tLive.nRowLen ? "[" + std::to_string(k / tLive.nRowLen) + "][" + std::to_string(k % tLive.nRowLen) + "]"
                                                      : "[" + std::to_string(k) + "]";
                const auto Name = [](uint32_t r) { return r ? "as cell " + std::to_string(r - 1) : std::string("null"); };
                Shape(tLive.sPath + sIx, Name(ra), Name(rb));
            }
        }
    }

    void Scalar(const std::string & sPath, uintptr_t nAddr, const uint8_t * a, const uint8_t * b, uint32_t nSize) {
        m_tR.nFields++;
        if (m_tR.nFields - m_nBefore == 1) {
            m_tR.nObjectsDiffering++;
        }
        if (O.bResync) {
            m_aRestore.push_back(Restore{nAddr, a, nSize});
        }
        if (m_tR.aMismatches.size() < O.nMaxReport) {
            Mismatch m;
            m.nObject = m_nId;
            m.sPath = sPath;
            m.sRecorded = FormatScalar(a, nSize);
            m.sLive = FormatScalar(b, nSize);
            m_tR.aMismatches.push_back(std::move(m));
        }
    }

    void Shape(const std::string & sPath, const std::string & sRec, const std::string & sLive) {
        m_tR.bShape = true;
        m_tR.nFields++;
        if (m_tR.nFields - m_nBefore == 1) {
            m_tR.nObjectsDiffering++;
        }
        if (m_tR.aMismatches.size() < O.nMaxReport) {
            Mismatch m;
            m.nObject = m_nId;
            m.sPath = sPath;
            m.sRecorded = sRec;
            m.sLive = sLive;
            m.bShape = true;
            m_tR.aMismatches.push_back(std::move(m));
        }
    }

    const Schema & S;
    const CompareOptions & O;
    CompareResult & m_tR;
    std::vector<Restore> & m_aRestore;
    std::vector<Stale> & m_aStale;
    uint32_t m_nId = 0;
    const uint8_t * m_pRec = nullptr;
    const uint8_t * m_pLive = nullptr;
    size_t m_nRecAt = 0, m_nLiveAt = 0, m_nRecEnd = 0, m_nLiveEnd = 0;
    uint32_t m_nBefore = 0;
};

}  // namespace

uint32_t FunctionId(const void * pFunction) {
    const HostEnv & h = Host();
    return h.pfnFunctionAddress ? h.pfnFunctionAddress(h.pUser, pFunction) : 0;
}

Snapshot Take(const Schema & tSchema, const void * pRoot, const WalkOptions & tOptions) {
    Snapshot s;
    Walker w(tSchema, tOptions, s);
    w.Run(pRoot);
    return s;
}

const void * StaleNowhere() {
    return &kStaleNowhere;
}

CompareResult Compare(const Schema & tSchema, const std::vector<Object> & aRecObjects, const std::vector<std::vector<uint8_t>> & aRecBlobs,
    const Snapshot & tLive, const CompareOptions & tOptions) {
    CompareResult r;
    r.nObjects = (uint32_t)tLive.aObjects.size();
    std::vector<Restore> aRestore;
    std::vector<Stale> aStale;
    Differ d(tSchema, tOptions, r, aRestore, aStale);
    const size_t n = aRecObjects.size() < tLive.aObjects.size() ? aRecObjects.size() : tLive.aObjects.size();
    size_t nUpTo = n;
    for (size_t i = 0; i < n; i++) {
        const Object & a = aRecObjects[i];
        const Object & b = tLive.aObjects[i];
        if (a.nRecord != b.nRecord || a.nCount != b.nCount || a.nCapacity != b.nCapacity || a.nParent != b.nParent ||
            a.nParentOffset != b.nParentOffset) {
            auto Name = [&](const Object & o) {
                std::string s = std::string(o.nRecord == kBytesRecord ? "bytes" : tSchema.pRecords[o.nRecord].szName) + " x" + std::to_string(o.nCount);
                if (o.nCapacity != o.nCount) {
                    s += " (capacity " + std::to_string(o.nCapacity) + ")";
                }
                if (o.nParent != kNoParent) {
                    s += " inside #" + std::to_string(o.nParent) + "+" + std::to_string(o.nParentOffset);
                }
                return s;
            };
            r.bShape = true;
            r.sShape = "object #" + std::to_string(i) + " (" + b.sPath + "): recorded " + Name(a) + ", live " + Name(b);
            nUpTo = i;
            break;
        }
    }
    if (r.sShape.empty() && aRecObjects.size() != tLive.aObjects.size()) {
        r.bShape = true;
        const Object * p = aRecObjects.size() > tLive.aObjects.size() ? nullptr : &tLive.aObjects[n];
        r.sShape = "recorded " + std::to_string(aRecObjects.size()) + " objects, live " + std::to_string(tLive.aObjects.size()) +
            (p ? " (first extra: " + p->sPath + ")" : std::string());
    }
    for (size_t i = 0; i < nUpTo; i++) {
        if (aRecBlobs[i] == tLive.aBlobs[i]) {
            continue;
        }
        const Object & b = tLive.aObjects[i];
        if (!d.Object((uint32_t)i, b, aRecBlobs[i], tLive.aBlobs[i])) {
            r.bShape = true;
        }
    }
    // Stale pointers take the recording's object whether or not the scalars are restored: it is the
    // allocator's doing, not a difference. The object is the live one of the same ID (the tables
    // agree up to nUpTo).
    for (const Stale & x : aStale) {
        if (x.nId == kStaleNowhereId) {
            const uintptr_t v = (uintptr_t)StaleNowhere();
            memcpy((void *)x.nAddr, &v, sizeof(v));
            r.aStaleWrites.emplace_back(x.nAddr, v);
        } else if (x.nId == kStaleUnitId) {
            // The live unit of that type and GUID: the walk reached every unit in the game's table.
            uintptr_t v = 0;
            for (const Object & o : tLive.aObjects) {
                uint32_t nType = 0, nGuid = 0;
                if (tSchema.nUnitRecord < 0 || o.nRecord != (uint16_t)tSchema.nUnitRecord || !tSchema.pfnUnitKey) {
                    continue;
                }
                tSchema.pfnUnitKey((const void *)o.nAddr, &nType, &nGuid);
                if (nType == x.nType && nGuid == x.nOffset) {
                    v = o.nAddr;
                    break;
                }
            }
            if (v) {
                memcpy((void *)x.nAddr, &v, sizeof(v));
                r.aStaleWrites.emplace_back(x.nAddr, v);
            } else {
                r.nStaleNotFound++;
            }
        } else if (x.nId < nUpTo) {
            const uintptr_t v = tLive.aObjects[x.nId].nAddr + x.nOffset;
            memcpy((void *)x.nAddr, &v, sizeof(v));
            r.aStaleWrites.emplace_back(x.nAddr, v);
        } else {
            r.nStaleNotFound++;
        }
    }
    if (tOptions.bResync && !r.bShape) {
        for (const Restore & x : aRestore) {
            memcpy((void *)x.nAddr, x.pBytes, x.nSize);
        }
        r.nRestored = (uint32_t)aRestore.size();
    }
    return r;
}

std::string FormatReport(const CompareResult & r, uint32_t nFrame, uint32_t nMax) {
    std::string s;
    char sz[192];
    if (!r.sShape.empty()) {
        snprintf(sz, sizeof(sz), "frame %u: error: object set differs: ", nFrame);
        s += sz + r.sShape + "\n";
    }
    uint32_t n = 0;
    for (const Mismatch & m : r.aMismatches) {
        if (n++ >= nMax) {
            break;
        }
        snprintf(sz, sizeof(sz), "frame %u: %s: ", nFrame, m.bShape ? "error" : "mismatch");
        s += sz + m.sPath + ": recorded " + m.sRecorded + ", live " + m.sLive + "\n";
    }
    if (r.nFields > n) {
        snprintf(sz, sizeof(sz), "frame %u: note: %u more differing fields in %u objects not shown\n", nFrame, r.nFields - n,
            r.nObjectsDiffering);
        s += sz;
    }
    if (r.nAbsent) {
        snprintf(sz, sizeof(sz), "frame %u: note: %u fields the recording has no value for (not compared)\n", nFrame, r.nAbsent);
        s += sz;
    }
    if (r.nUnread) {
        snprintf(sz, sizeof(sz), "frame %u: note: %u fields labelled unread differ (not compared)\n", nFrame, r.nUnread);
        s += sz;
    }
    if (r.nStale) {
        snprintf(sz, sizeof(sz),
            "frame %u: note: %u stale pointers pointed at the object the recording names (%u held another object, %u dangling in the recording, %u not found)\n",
            nFrame, r.nStale, r.nStaleOther, r.nStaleDangling, r.nStaleNotFound);
        s += sz;
    }
    if (r.bShape) {
        snprintf(sz, sizeof(sz), "frame %u: note: the shape differs, nothing restored this frame\n", nFrame);
        s += sz;
    } else if (r.nRestored) {
        snprintf(sz, sizeof(sz), "frame %u: note: %u fields restored from the recording\n", nFrame, r.nRestored);
        s += sz;
    }
    return s;
}

}  // namespace Replay
