// Redivivus' own code, not recovered from any Blizzard binary.
//
// The full-state serializer (ReplayState.h): the walk, the writing and the field-by-field compare.
#include "Redivivus/Replay/ReplayState.h"

#include <stdio.h>
#include <string.h>

#include <map>

namespace Replay {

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
            for (uint32_t e = 0; e < o.nCount; e++) {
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
        m_tSnap.aBlobs.resize(m_tSnap.aObjects.size());
        for (size_t i = 0; i < m_tSnap.aObjects.size(); i++) {
            const Object & o = m_tSnap.aObjects[i];
            std::vector<uint8_t> & a = m_tSnap.aBlobs[i];
            if (o.nRecord == kBytesRecord) {
                const uint8_t * p = (const uint8_t *)o.nAddr;
                a.assign(p, p + (size_t)o.nCount * o.nElemSize);
                continue;
            }
            for (uint32_t e = 0; e < o.nCount; e++) {
                EncodeRecord(o.nRecord, o.nAddr + (uintptr_t)e * o.nElemSize, a);
            }
        }
    }

    // The object holding address p, or -1.
    int Find(uintptr_t p) const {
        auto it = m_tByAddr.upper_bound(p);
        if (it == m_tByAddr.begin()) {
            return -1;
        }
        --it;
        const Object & o = m_tSnap.aObjects[it->second];
        const uintptr_t nEnd = o.nAddr + (uintptr_t)o.nCount * o.nElemSize;
        return p < nEnd || (p == o.nAddr) ? (int)it->second : -1;
    }

private:
    void Add(uintptr_t p, uint16_t nRecord, uint32_t nCount, uint32_t nElemSize, std::string sPath) {
        if (!p || !nCount || Find(p) >= 0 || m_tSnap.aObjects.size() >= O.nMaxObjects) {
            return;
        }
        Object o;
        o.nAddr = p;
        o.nRecord = nRecord;
        o.nCount = nCount;
        o.nElemSize = nElemSize ? nElemSize : 1;
        o.sPath = std::move(sPath);
        m_tByAddr[p] = (uint32_t)m_tSnap.aObjects.size();
        m_tSnap.aObjects.push_back(std::move(o));
    }

    uint32_t Length(const FieldDesc & f, uintptr_t nOwner, uintptr_t q) {
        if (f.tLen.bCstr) {
            const uint32_t nSize = f.nTargetElemSize ? f.nTargetElemSize : 1;
            uint32_t n = 0;
            while (n < O.nMaxArray && ReadUnsigned(q + (uintptr_t)n * nSize, nSize) != 0) {
                n++;
            }
            return n + 1;
        }
        uint64_t n = 1;
        for (int i = 0; i < f.tLen.nTerms; i++) {
            const LenTerm & t = f.tLen.aTerms[i];
            int64_t v = t.bField ? ReadInt(nOwner + t.nValue, t.nSize) : (int64_t)t.nValue;
            if (t.bField && t.nSize < 4) {
                v = (int64_t)ReadUnsigned(nOwner + t.nValue, t.nSize);
            }
            if (v <= 0) {
                return 0;
            }
            n *= (uint64_t)v;
        }
        if (f.tLen.nDivisor > 1) {
            n = (n + f.tLen.nDivisor - 1) / f.tLen.nDivisor;
        }
        if (n > O.nMaxArray) {
            m_tSnap.tStats.nLenClamped++;
            n = O.nMaxArray;
        }
        return (uint32_t)n;
    }

    void VisitRecord(uint16_t nRecord, uintptr_t p, const std::string & sPath) {
        const RecordDesc & R = S.pRecords[nRecord];
        for (uint32_t i = 0; i < R.nFields; i++) {
            VisitField(R.pFields[i], p, sPath);
        }
    }

    void VisitField(const FieldDesc & f, uintptr_t nOwner, const std::string & sPath) {
        const uintptr_t p = nOwner + f.nOffset;
        switch (f.eKind) {
        case FieldKind::Struct:
            for (uint32_t i = 0; i < f.nCount; i++) {
                VisitRecord((uint16_t)f.nTarget, p + (uintptr_t)i * f.nElemSize, O.bPaths ? Join(sPath, f, i) : std::string());
            }
            break;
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
        case FieldKind::Pointer:
            if (!IsWalked(f.eLabel)) {
                break;
            }
            for (uint32_t i = 0; i < f.nCount; i++) {
                const uintptr_t q = ReadPtr(p + (uintptr_t)i * f.nElemSize);
                if (!q || Find(q) >= 0) {
                    continue;
                }
                const uint32_t n = f.eLabel == Label::OwnArray ? Length(f, nOwner, q) : 1;
                const uint16_t nRecord = f.nTarget >= 0 ? (uint16_t)f.nTarget : kBytesRecord;
                const uint32_t nElem = f.nTarget >= 0 ? S.pRecords[f.nTarget].nSize : f.nTargetElemSize;
                if (!nElem) {
                    continue;
                }
                std::string sChild;
                if (O.bPaths) {
                    sChild = Join(sPath, f, i);
                }
                Add(q, nRecord, n, nElem, std::move(sChild));
            }
            break;
        default:
            break;
        }
    }

    std::string Join(const std::string & sPath, const FieldDesc & f, uint32_t i) const {
        return sPath + "->" + f.szName + Index(f, i);
    }

    void EncodeRecord(uint16_t nRecord, uintptr_t p, std::vector<uint8_t> & a) {
        const RecordDesc & R = S.pRecords[nRecord];
        for (uint32_t i = 0; i < R.nFields; i++) {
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
                if (!q) {
                    Put8(a, 0);
                } else {
                    Put8(a, 4);
                    Put64(a, (uint64_t)FunctionId((const void *)q));
                }
            }
            break;
        case FieldKind::Pointer:
            for (uint32_t i = 0; i < f.nCount; i++) {
                EncodeRef(f, ReadPtr(p + (uintptr_t)i * f.nElemSize), a);
            }
            break;
        }
    }

    void EncodeRef(const FieldDesc & f, uintptr_t q, std::vector<uint8_t> & a) {
        if (!q) {
            Put8(a, 0);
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
                const void * pBase = nullptr;
                uint32_t nCount = 0;
                if (!S.pfnTxtRange(t, &pBase, &nCount)) {
                    continue;
                }
                const uintptr_t b = (uintptr_t)pBase;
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

    const Schema & S;
    const WalkOptions & O;
    Snapshot & m_tSnap;
    std::map<uintptr_t, uint32_t> m_tByAddr;
};

// ---------- compare ----------

size_t RefSize(uint8_t nTag) {
    switch (nTag) {
    case 1: return 8;
    case 2: return 8;
    case 3: return 10;
    case 4: return 8;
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
        snprintf(sz, sizeof(sz), "function %+lld", (long long)(int64_t)v);
        return sz;
    }
    case 5: return "unresolved";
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

class Differ {
public:
    Differ(const Schema & s, const CompareOptions & o, CompareResult & r, std::vector<Restore> & aRestore)
        : S(s), O(o), m_tR(r), m_aRestore(aRestore) {}

    // false when the writings stop matching in layout (a union member or a pointer tag differs).
    bool Object(uint32_t nId, uint16_t nRecord, uint32_t nCount, uint32_t nElemSize, uintptr_t nAddr, const std::vector<uint8_t> & aRec,
        const std::vector<uint8_t> & aLive, const std::string & sPath) {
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
            for (size_t i = 0; i < aRec.size(); i += nElemSize) {
                if (memcmp(m_pRec + i, m_pLive + i, nElemSize) != 0) {
                    Scalar(sPath + "[" + std::to_string(i / nElemSize) + "]", nAddr + i, m_pRec + i, m_pLive + i, nElemSize);
                }
            }
            return true;
        }
        for (uint32_t e = 0; e < nCount && bOk; e++) {
            const std::string sElem = nCount > 1 ? sPath + "[" + std::to_string(e) + "]" : sPath;
            bOk = Record(nRecord, nAddr + (uintptr_t)e * nElemSize, sElem);
        }
        return bOk;
    }

private:
    bool Record(uint16_t nRecord, uintptr_t p, const std::string & sPath, const char * szSep = "->") {
        const RecordDesc & R = S.pRecords[nRecord];
        for (uint32_t i = 0; i < R.nFields; i++) {
            if (!Field(R.pFields[i], p, sPath, szSep)) {
                return false;
            }
        }
        return true;
    }

    bool Field(const FieldDesc & f, uintptr_t nOwner, const std::string & sPath, const char * szSep) {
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
            if (memcmp(a, b, n) != 0) {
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
                        if (!Field(U.pFields[j], u, sU, ".")) {
                            return false;
                        }
                    }
                }
            }
            return true;
        case FieldKind::Func:
        case FieldKind::Pointer:
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (m_nRecAt >= m_nRecEnd || m_nLiveAt >= m_nLiveEnd) {
                    return false;
                }
                const uint8_t * a = m_pRec + m_nRecAt;
                const uint8_t * b = m_pLive + m_nLiveAt;
                const size_t na = 1 + RefSize(a[0]), nb = 1 + RefSize(b[0]);
                if (na != nb || memcmp(a, b, na) != 0) {
                    Shape(sField + Index(f, i), FormatRef(S, a), FormatRef(S, b));
                }
                m_nRecAt += na;
                m_nLiveAt += nb;
            }
            return true;
        }
        return true;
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
    uint32_t m_nId = 0;
    const uint8_t * m_pRec = nullptr;
    const uint8_t * m_pLive = nullptr;
    size_t m_nRecAt = 0, m_nLiveAt = 0, m_nRecEnd = 0, m_nLiveEnd = 0;
    uint32_t m_nBefore = 0;
};

}  // namespace

int64_t FunctionId(const void * pFunction) {
    return (int64_t)((intptr_t)pFunction - (intptr_t)(const void *)&FunctionId);
}

Snapshot Take(const Schema & tSchema, const void * pRoot, const WalkOptions & tOptions) {
    Snapshot s;
    Walker w(tSchema, tOptions, s);
    w.Run(pRoot);
    return s;
}

CompareResult Compare(const Schema & tSchema, const std::vector<Object> & aRecObjects, const std::vector<std::vector<uint8_t>> & aRecBlobs,
    const Snapshot & tLive, const CompareOptions & tOptions) {
    CompareResult r;
    r.nObjects = (uint32_t)tLive.aObjects.size();
    std::vector<Restore> aRestore;
    Differ d(tSchema, tOptions, r, aRestore);
    const size_t n = aRecObjects.size() < tLive.aObjects.size() ? aRecObjects.size() : tLive.aObjects.size();
    size_t nUpTo = n;
    for (size_t i = 0; i < n; i++) {
        const Object & a = aRecObjects[i];
        const Object & b = tLive.aObjects[i];
        if (a.nRecord != b.nRecord || a.nCount != b.nCount) {
            auto Name = [&](const Object & o) {
                return std::string(o.nRecord == kBytesRecord ? "bytes" : tSchema.pRecords[o.nRecord].szName) + " x" + std::to_string(o.nCount);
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
        if (!d.Object((uint32_t)i, b.nRecord, b.nCount, b.nElemSize, b.nAddr, aRecBlobs[i], tLive.aBlobs[i], b.sPath)) {
            r.bShape = true;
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
    char sz[96];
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
