// Redivivus' own code, not recovered from any Blizzard binary.
//
// A log written by a 32-bit recorder, read by a build of another width (ReplayWidth.h).
#include "Redivivus/Replay/ReplayWidth.h"

#include <string.h>

#include <map>
#include <utility>

#include "Redivivus/Replay/ReplayState.h"

namespace Replay {

namespace {

uint32_t Get32(const uint8_t * p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
uint16_t Get16(const uint8_t * p) { return (uint16_t)(p[0] | (p[1] << 8)); }
void Set32(uint8_t * p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }

bool IsWalked(Label e) {
    return e == Label::Own || e == Label::OwnArray || e == Label::Link || e == Label::Backref;
}

struct TableEntry {
    uint16_t nRecord;
    uint32_t nCount;
    uint32_t nCapacity;
    uint32_t nParent;
    uint32_t nParentOffset;
};

// A scalar array's element size in the recorder's layout and in this build's.
struct ElemSizes {
    uint32_t n32;
    uint32_t nNative;
};

class Widener {
public:
    Widener(const Schema & s, WidthStats & st) : S(s), St(st) {}

    bool Record(LogRecord & rec, std::string * psError) {
        Reader r(rec.aPayload);
        Bytes out;
        const bool bZero = rec.eTag == Tag::FrameZero;
        const uint32_t nFrame = r.U32();
        out.U32(nFrame);
        bool bTable = true;
        if (!bZero) {
            bTable = r.U8() != 0;
        }
        if (bTable) {
            const uint32_t n = r.U32();
            m_aTable.assign(n, TableEntry{});
            for (uint32_t i = 0; i < n && !r.Bad(); i++) {
                TableEntry & e = m_aTable[i];
                e.nRecord = r.U16();
                e.nCount = r.U32();
                e.nCapacity = r.U32();
                e.nParent = r.U32();
                e.nParentOffset = r.U32();
            }
            m_tBytes.clear();
        }
        // The writings, as (ID, bytes): every object at frame zero, the changed ones in a delta.
        std::vector<std::pair<uint32_t, std::vector<uint8_t>>> aIn;
        const uint32_t nWritings = bZero ? (uint32_t)m_aTable.size() : r.U32();
        for (uint32_t i = 0; i < nWritings && !r.Bad(); i++) {
            const uint32_t nId = bZero ? i : r.U32();
            const uint32_t nLen = r.U32();
            const uint8_t * p = r.Raw(nLen);
            aIn.emplace_back(nId, p ? std::vector<uint8_t>(p, p + nLen) : std::vector<uint8_t>());
        }
        if (r.Bad()) {
            *psError = std::string(bZero ? "frame zero" : "delta") + " of game frame " + std::to_string(nFrame) + " is cut short";
            return false;
        }
        // Records first: their pointers name the element sizes of the scalar arrays they point at.
        std::vector<std::vector<uint8_t>> aOut(aIn.size());
        for (int nPass = 0; nPass < 2; nPass++) {
            for (size_t i = 0; i < aIn.size(); i++) {
                const uint32_t nId = aIn[i].first;
                if (nId >= m_aTable.size()) {
                    *psError = "a writing of object " + std::to_string(nId) + ", which the table does not have";
                    return false;
                }
                const bool bBytes = m_aTable[nId].nRecord == kBytesRecord;
                if (bBytes != (nPass == 1)) {
                    continue;
                }
                if (!Object(nId, aIn[i].second, &aOut[i])) {
                    const TableEntry & e = m_aTable[nId];
                    *psError = "game frame " + std::to_string(nFrame) + ": object #" + std::to_string(nId) + " (" +
                        (bBytes ? "bytes" : S.pRecords[e.nRecord].szName) + "): its writing does not fit the i686 layout";
                    return false;
                }
                St.nWritings++;
            }
        }
        if (bTable) {
            if (!bZero) {
                out.U8(1);
            }
            out.U32((uint32_t)m_aTable.size());
            for (const TableEntry & e : m_aTable) {
                out.U16(e.nRecord);
                out.U32(e.nCount);
                out.U32(e.nCapacity);
                out.U32(e.nParent);
                uint32_t nOff = e.nParentOffset;
                if (e.nParent != kNoParent && e.nParent < m_aTable.size()) {
                    nOff = ObjectOffset(e.nParent, nOff, nullptr, "an object inside #" + std::to_string(e.nParent));
                }
                out.U32(nOff);
            }
        } else {
            out.U8(0);
        }
        if (!bZero) {
            out.U32((uint32_t)aOut.size());
        }
        for (size_t i = 0; i < aOut.size(); i++) {
            if (!bZero) {
                out.U32(aIn[i].first);
            }
            out.U32((uint32_t)aOut[i].size());
            out.Raw(aOut[i].data(), aOut[i].size());
        }
        rec.aPayload = std::move(out.a);
        return true;
    }

private:
    bool Object(uint32_t nId, const std::vector<uint8_t> & aIn, std::vector<uint8_t> * pOut) {
        const TableEntry & e = m_aTable[nId];
        m_p = aIn.data();
        m_nAt = 0;
        m_nEnd = aIn.size();
        m_pOut = pOut;
        if (e.nRecord == kBytesRecord) {
            const ElemSizes z = BytesSizes(nId, aIn.size());
            if (z.n32 == z.nNative || !z.n32) {
                *pOut = aIn;
                return true;
            }
            St.nBytesObjects++;
            for (size_t i = 0; i + z.n32 <= aIn.size(); i += z.n32) {
                Convert(aIn.data() + i, z.n32, z.nNative, false);
            }
            return true;
        }
        if (e.nRecord >= S.nRecords) {
            return false;
        }
        for (uint32_t k = 0; k < e.nCount; k++) {
            if (!Rec(e.nRecord)) {
                return false;
            }
        }
        return m_nAt == m_nEnd;
    }

    ElemSizes BytesSizes(uint32_t nId, size_t nBytes) {
        const TableEntry & e = m_aTable[nId];
        const uint32_t n32 = e.nCount ? (uint32_t)(nBytes / e.nCount) : 0;
        auto it = m_tBytes.find(nId);
        if (it != m_tBytes.end()) {
            return it->second;
        }
        return ElemSizes{n32, n32};
    }

    bool Take(size_t n, const uint8_t ** pp) {
        if (m_nAt + n > m_nEnd) {
            return false;
        }
        *pp = m_p + m_nAt;
        m_nAt += n;
        return true;
    }

    void Put(const uint8_t * p, size_t n) { m_pOut->insert(m_pOut->end(), p, p + n); }

    // One scalar element of n32 bytes written as nNative bytes.
    void Convert(const uint8_t * p, uint32_t n32, uint32_t nNative, bool bSigned) {
        if (n32 == nNative) {
            Put(p, n32);
            return;
        }
        St.nScalars++;
        if (nNative > n32) {
            Put(p, n32);
            const uint8_t nFill = bSigned && n32 && (p[n32 - 1] & 0x80) ? 0xFF : 0x00;
            m_pOut->insert(m_pOut->end(), nNative - n32, nFill);
            return;
        }
        Put(p, nNative);
        const uint8_t nFill = bSigned && (p[nNative - 1] & 0x80) ? 0xFF : 0x00;
        for (uint32_t i = nNative; i < n32; i++) {
            if (p[i] != nFill) {
                St.nNarrowedLossy++;
                break;
            }
        }
    }

    bool Rec(uint16_t nRecord) {
        const RecordDesc & R = S.pRecords[nRecord];
        for (uint32_t i = 0; i < R.nFields; i++) {
            if (!Field(R.pFields[i], R.pFields32[i])) {
                return false;
            }
        }
        return true;
    }

    bool Field(const FieldDesc & f, const FieldLayout32 & L) {
        const uint8_t * b = nullptr;
        switch (f.eKind) {
        case FieldKind::Scalar:
            if (!Take((size_t)L.nElemSize * f.nCount, &b)) {
                return false;
            }
            for (uint32_t i = 0; i < f.nCount; i++) {
                Convert(b + (size_t)i * L.nElemSize, L.nElemSize, f.nElemSize, L.bSigned != 0);
            }
            return true;
        case FieldKind::Skip:
            return true;
        case FieldKind::Struct:
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (!Rec((uint16_t)f.nTarget)) {
                    return false;
                }
            }
            return true;
        case FieldKind::Union:
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (!Take(1, &b)) {
                    return false;
                }
                const uint8_t m = *b;
                Put(b, 1);
                if (m == 0xFE) {
                    continue;
                }
                if (m == 0xFF) {
                    if (!Take(L.nElemSize, &b)) {
                        return false;
                    }
                    if (L.nElemSize == f.nElemSize) {
                        Put(b, L.nElemSize);
                    } else {
                        St.nRawUnions++;
                        const uint32_t n = L.nElemSize < f.nElemSize ? L.nElemSize : f.nElemSize;
                        Put(b, n);
                        m_pOut->insert(m_pOut->end(), f.nElemSize - n, 0);
                    }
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
                    if (!Field(U.pFields[j], U.pFields32[j])) {
                        return false;
                    }
                }
            }
            return true;
        case FieldKind::Func:
        case FieldKind::Pointer:
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (!Take(1, &b)) {
                    return false;
                }
                const uint8_t nTag = *b;
                size_t n = 0;
                const uint8_t * h = nullptr;
                switch (nTag) {
                case 0: case 5: n = 0; break;
                case 1: case 2: case 4: n = 8; break;
                case 3: n = 10; break;
                case 6:
                    if (m_nAt + 4 > m_nEnd) {
                        return false;
                    }
                    n = (size_t)Get16(m_p + m_nAt + 2) + 12;
                    break;
                default:
                    return false;
                }
                if (n && !Take(n, &h)) {
                    return false;
                }
                std::vector<uint8_t> a(b, b + 1 + n);
                if (nTag == 1) {
                    const uint32_t nId = Get32(h);
                    const uint32_t nOff = Get32(h + 4);
                    if (nId < m_aTable.size()) {
                        const ElemSizes * pz = nullptr;
                        ElemSizes z{0, 0};
                        if (m_aTable[nId].nRecord == kBytesRecord && f.nTarget < 0 && IsWalked(f.eLabel) && f.nTargetElemSize) {
                            z = ElemSizes{L.nTargetElemSize, f.nTargetElemSize};
                            m_tBytes[nId] = z;
                            pz = &z;
                        }
                        Set32(&a[5], ObjectOffset(nId, nOff, pz, f.szName));
                    }
                } else if (nTag == 3) {
                    const uint16_t t = Get16(h);
                    const uint32_t nOff = Get32(h + 6);
                    if (nOff && t < S.nTxt && S.pTxt[t].nRowSize32 != S.pTxt[t].nRowSize) {
                        Unmapped(std::string(f.szName) + ": offset " + std::to_string(nOff) + " into a " + S.pTxt[t].szName + " row");
                    }
                } else if (nTag == 6) {
                    const uint16_t nKind = Get16(h);
                    const uint16_t nName = Get16(h + 2);
                    if (Get32(h + 4 + nName + 4)) {
                        Unmapped(std::string(f.szName) + ": an offset into a " + (nKind < S.nAssetKinds ? S.pAssetKinds[nKind] : "?") + " entry");
                    }
                }
                Put(a.data(), a.size());
            }
            return true;
        }
        return true;
    }

    void Unmapped(const std::string & s) {
        if (!St.nUnmapped++) {
            St.sFirstUnmapped = s;
        }
    }

    // An offset into object nId, from the recorder's layout to this build's.
    uint32_t ObjectOffset(uint32_t nId, uint32_t nOff32, const ElemSizes * pz, const std::string & sWhat) {
        const TableEntry & e = m_aTable[nId];
        uint32_t v;
        bool bExact = true;
        if (e.nRecord == kBytesRecord) {
            ElemSizes z{0, 0};
            if (pz) {
                z = *pz;
            } else {
                auto it = m_tBytes.find(nId);
                if (it == m_tBytes.end()) {
                    return nOff32;
                }
                z = it->second;
            }
            if (!z.n32 || z.n32 == z.nNative) {
                return nOff32;
            }
            const uint32_t w = nOff32 % z.n32;
            bExact = w < z.nNative;
            v = nOff32 / z.n32 * z.nNative + (bExact ? w : z.nNative);
        } else if (e.nRecord < S.nRecords) {
            const RecordDesc & R = S.pRecords[e.nRecord];
            if (!R.nSize32) {
                return nOff32;
            }
            v = nOff32 / R.nSize32 * R.nSize + In(e.nRecord, nOff32 % R.nSize32, &bExact);
        } else {
            return nOff32;
        }
        if (!bExact) {
            Unmapped(sWhat + ": offset " + std::to_string(nOff32) + " lies on no field of " +
                (e.nRecord == kBytesRecord ? std::string("bytes") : S.pRecords[e.nRecord].szName));
        }
        if (v != nOff32) {
            St.nOffsets++;
        }
        return v;
    }

    // An offset inside one element of nRecord.
    uint32_t In(uint16_t nRecord, uint32_t nRem, bool * pbExact) {
        const RecordDesc & R = S.pRecords[nRecord];
        if (nRem == 0) {
            return 0;
        }
        for (uint32_t i = 0; i < R.nFields; i++) {
            const FieldDesc & f = R.pFields[i];
            const FieldLayout32 & L = R.pFields32[i];
            const uint64_t nSpan = (uint64_t)L.nElemSize * f.nCount;
            if (!L.nElemSize || nRem < L.nOffset || nRem >= L.nOffset + nSpan) {
                continue;
            }
            const uint32_t k = (nRem - L.nOffset) / L.nElemSize;
            const uint32_t w = (nRem - L.nOffset) % L.nElemSize;
            const uint32_t nBase = f.nOffset + k * f.nElemSize;
            if ((f.eKind == FieldKind::Struct || f.eKind == FieldKind::Union) && f.nTarget >= 0) {
                return nBase + In((uint16_t)f.nTarget, w, pbExact);
            }
            if (w && (L.nElemSize != f.nElemSize)) {
                *pbExact = false;
                return nBase;
            }
            return nBase + w;
        }
        if (nRem == R.nSize32) {
            return R.nSize;
        }
        // Padding: the same distance before the next field.
        *pbExact = false;
        for (uint32_t i = 0; i < R.nFields; i++) {
            if (R.pFields32[i].nOffset > nRem) {
                const uint32_t d = R.pFields32[i].nOffset - nRem;
                return R.pFields[i].nOffset > d ? R.pFields[i].nOffset - d : 0;
            }
        }
        return nRem;
    }

    const Schema & S;
    WidthStats & St;
    std::vector<TableEntry> m_aTable;
    std::map<uint32_t, ElemSizes> m_tBytes;
    const uint8_t * m_p = nullptr;
    size_t m_nAt = 0, m_nEnd = 0;
    std::vector<uint8_t> * m_pOut = nullptr;
};

}  // namespace

std::string WidthStats::Text() const {
    std::string s = "widened from the i686 layout: " + std::to_string(nWritings) + " writings, " + std::to_string(nScalars) +
        " scalars resized (" + std::to_string(nNarrowedLossy) + " lossy), " + std::to_string(nOffsets) + " offsets moved, " +
        std::to_string(nRawUnions) + " raw unions resized, " + std::to_string(nBytesObjects) + " scalar arrays resized, " +
        std::to_string(nUnmapped) + " offsets kept as recorded";
    if (nUnmapped) {
        s += " (first: " + sFirstUnmapped + ")";
    }
    return s;
}

bool NeedsWidening(const LogHeader & tHeader, std::string * psError) {
    const std::string s = tHeader.Get("target");
    const std::string sThis = sizeof(void *) == 8 ? "64-bit" : "32-bit";
    if (s.empty() || s == sThis) {
        return false;
    }
    if (s != "32-bit") {
        *psError = "the log was written by a " + s + " recorder; this " + sThis + " build reads logs of its own width and 32-bit ones";
    }
    return s == "32-bit";
}

bool Widen(const Schema & tSchema, std::vector<LogRecord> & aRecords, WidthStats * pStats, std::string * psError) {
    Widener w(tSchema, *pStats);
    for (LogRecord & rec : aRecords) {
        if (rec.eTag != Tag::FrameZero && rec.eTag != Tag::Delta) {
            continue;
        }
        if (!w.Record(rec, psError)) {
            return false;
        }
    }
    return true;
}

}  // namespace Replay
