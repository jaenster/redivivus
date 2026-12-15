// Redivivus' own code, not recovered from any Blizzard binary.
//
// A log recorded with another schema, read by this tree (ReplayMigrate.h).
#include "Redivivus/Replay/ReplayMigrate.h"

#include <stdio.h>
#include <string.h>

#include <map>
#include <set>
#include <unordered_map>
#include <utility>

#include "Redivivus/Replay/ReplayState.h"

namespace Replay {

namespace {

constexpr uint32_t kDropped = 0xFFFFFFFFu;

uint32_t Get32(const uint8_t * p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
uint16_t Get16(const uint8_t * p) { return (uint16_t)(p[0] | (p[1] << 8)); }
void Set32(uint8_t * p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
void Set16(uint8_t * p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

bool IsWalked(Label e) {
    return e == Label::Own || e == Label::OwnArray || e == Label::Link || e == Label::Backref;
}

struct TableEntry {
    uint16_t nRecord = 0;
    uint32_t nCount = 0;
    uint32_t nCapacity = 0;
    uint32_t nParent = kNoParent;
    uint32_t nParentOffset = 0;
    bool operator==(const TableEntry & o) const {
        return nRecord == o.nRecord && nCount == o.nCount && nCapacity == o.nCapacity && nParent == o.nParent && nParentOffset == o.nParentOffset;
    }
};

// A writing taken apart by the log's schema.
struct RVal;
struct FVal {
    bool bPresent = false;
    std::vector<uint8_t> aBytes;               // Scalar: every element
    std::vector<std::vector<uint8_t>> aRefs;   // Pointer, Func: each slot's reference, its tag first
    std::vector<RVal> aElems;                  // Struct: each element; Union: each element's members
    std::vector<uint8_t> aMember;              // Union: each element's member byte
    std::vector<std::vector<uint8_t>> aRaw;    // Union: each element's raw bytes (member 0xFF)
};
struct RVal {
    std::vector<FVal> aFields;
};

// The bytes of a reference after its tag (p at the tag, n bytes from there); -1 when cut short or unknown.
long RefLen(const uint8_t * p, size_t n) {
    switch (p[0]) {
    case 0: case 5: return 0;
    case 1: case 2: case 4: return 8;
    case 3: return 10;
    case 6: return n >= 5 ? (long)Get16(p + 3) + 12 : -1;
    default: return -1;
    }
}

class Cursor {
public:
    Cursor(const uint8_t * p, size_t n) : m_p(p), m_n(n) {}
    bool Take(size_t n, const uint8_t ** pp) {
        if (m_at + n > m_n) {
            return false;
        }
        *pp = m_p + m_at;
        m_at += n;
        return true;
    }
    bool Ref(std::vector<uint8_t> * pa) {
        if (m_at >= m_n) {
            return false;
        }
        const long n = RefLen(m_p + m_at, m_n - m_at);
        if (n < 0 || m_at + 1 + (size_t)n > m_n) {
            return false;
        }
        pa->assign(m_p + m_at, m_p + m_at + 1 + n);
        m_at += 1 + n;
        return true;
    }
    bool Done() const { return m_at == m_n; }

private:
    const uint8_t * m_p;
    size_t m_n;
    size_t m_at = 0;
};

// The last member a union's member byte m covers under rule nRule.
uint32_t LastMember(const SchemaDesc & D, int32_t nRule, uint32_t m) {
    uint32_t nLast = m;
    if (nRule >= 0) {
        for (const DescCase & c : D.aRules[nRule].aCases) {
            if (c.nFirst == m) {
                nLast = c.nLast;
            }
        }
    }
    return nLast;
}

bool DecodeRecord(const SchemaDesc & D, int nRecord, Cursor & c, RVal * pv, uint32_t nFrom = 0, uint32_t nTo = 0xFFFFFFFFu);

bool DecodeField(const SchemaDesc & D, const DescField & f, Cursor & c, FVal * pv) {
    pv->bPresent = true;
    const uint8_t * b = nullptr;
    switch (f.eKind) {
    case FieldKind::Scalar:
        if (!c.Take((size_t)f.nElemSize * f.nCount, &b)) {
            return false;
        }
        pv->aBytes.assign(b, b + (size_t)f.nElemSize * f.nCount);
        return true;
    case FieldKind::Skip:
        return true;
    case FieldKind::Struct:
        pv->aElems.resize(f.nCount);
        for (uint32_t i = 0; i < f.nCount; i++) {
            if (!DecodeRecord(D, f.nTarget, c, &pv->aElems[i])) {
                return false;
            }
        }
        return true;
    case FieldKind::Union:
        pv->aElems.resize(f.nCount);
        pv->aMember.resize(f.nCount);
        pv->aRaw.resize(f.nCount);
        for (uint32_t i = 0; i < f.nCount; i++) {
            if (!c.Take(1, &b)) {
                return false;
            }
            const uint8_t m = *b;
            pv->aMember[i] = m;
            if (m == 0xFE) {
                continue;
            }
            if (m == 0xFF) {
                if (!c.Take(f.nElemSize, &b)) {
                    return false;
                }
                pv->aRaw[i].assign(b, b + f.nElemSize);
                continue;
            }
            if (m >= D.aRecords[f.nTarget].aFields.size()) {
                return false;
            }
            if (!DecodeRecord(D, f.nTarget, c, &pv->aElems[i], m, LastMember(D, f.nRule, m))) {
                return false;
            }
        }
        return true;
    case FieldKind::Func:
    case FieldKind::Pointer:
        pv->aRefs.resize(f.nCount);
        for (uint32_t i = 0; i < f.nCount; i++) {
            if (!c.Ref(&pv->aRefs[i])) {
                return false;
            }
        }
        return true;
    }
    return true;
}

bool DecodeRecord(const SchemaDesc & D, int nRecord, Cursor & c, RVal * pv, uint32_t nFrom, uint32_t nTo) {
    const DescRecord & R = D.aRecords[nRecord];
    pv->aFields.resize(R.aFields.size());
    for (uint32_t i = nFrom; i < R.aFields.size() && i <= nTo; i++) {
        if (!DecodeField(D, R.aFields[i], c, &pv->aFields[i])) {
            return false;
        }
    }
    return true;
}

// Walks a writing of this schema slot by slot and copies it, letting fn rewrite each reference
// (fn(field, ref) may change the reference in place). False when the writing does not fit.
template <typename Fn>
class Rewriter {
public:
    Rewriter(const SchemaDesc & d, Fn & fn) : D(d), m_fn(fn) {}

    bool Object(uint16_t nRecord, uint32_t nCount, const std::vector<uint8_t> & aIn, std::vector<uint8_t> * pOut) {
        m_p = aIn.data();
        m_n = aIn.size();
        m_at = 0;
        m_pOut = pOut;
        for (uint32_t e = 0; e < nCount; e++) {
            if (!Record(nRecord, 0, 0xFFFFFFFFu)) {
                return false;
            }
        }
        return m_at == m_n;
    }

private:
    bool Copy(size_t n) {
        if (m_at + n > m_n) {
            return false;
        }
        if (m_pOut) {
            m_pOut->insert(m_pOut->end(), m_p + m_at, m_p + m_at + n);
        }
        m_at += n;
        return true;
    }

    bool Record(int nRecord, uint32_t nFrom, uint32_t nTo) {
        const DescRecord & R = D.aRecords[nRecord];
        for (uint32_t i = nFrom; i < R.aFields.size() && i <= nTo; i++) {
            if (!Field(nRecord, i)) {
                return false;
            }
        }
        return true;
    }

    bool Field(int nRecord, uint32_t nField) {
        const DescField & f = D.aRecords[nRecord].aFields[nField];
        switch (f.eKind) {
        case FieldKind::Scalar:
            return Copy((size_t)f.nElemSize * f.nCount);
        case FieldKind::Skip:
            return true;
        case FieldKind::Struct:
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (!Record(f.nTarget, 0, 0xFFFFFFFFu)) {
                    return false;
                }
            }
            return true;
        case FieldKind::Union:
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (m_at >= m_n) {
                    return false;
                }
                const uint8_t m = m_p[m_at];
                Copy(1);
                if (m == 0xFE) {
                    continue;
                }
                if (m == 0xFF) {
                    if (!Copy(f.nElemSize)) {
                        return false;
                    }
                    continue;
                }
                if (!Record(f.nTarget, m, LastMember(D, f.nRule, m))) {
                    return false;
                }
            }
            return true;
        case FieldKind::Func:
        case FieldKind::Pointer:
            for (uint32_t i = 0; i < f.nCount; i++) {
                if (m_at >= m_n) {
                    return false;
                }
                const long n = RefLen(m_p + m_at, m_n - m_at);
                if (n < 0 || m_at + 1 + (size_t)n > m_n) {
                    return false;
                }
                std::vector<uint8_t> a(m_p + m_at, m_p + m_at + 1 + n);
                m_at += 1 + n;
                m_fn(nRecord, nField, a);
                if (m_pOut) {
                    m_pOut->insert(m_pOut->end(), a.begin(), a.end());
                }
            }
            return true;
        }
        return true;
    }

    const SchemaDesc & D;
    Fn & m_fn;
    const uint8_t * m_p = nullptr;
    size_t m_n = 0, m_at = 0;
    std::vector<uint8_t> * m_pOut = nullptr;
};

template <typename Fn>
bool RewriteObject(const SchemaDesc & D, uint16_t nRecord, uint32_t nCount, const std::vector<uint8_t> & aIn, std::vector<uint8_t> * pOut, Fn fn) {
    Rewriter<Fn> w(D, fn);
    return w.Object(nRecord, nCount, aIn, pOut);
}

class Migrator {
public:
    Migrator(const SchemaDesc & tLog, const SchemaDesc & tCur, const Schema & tSchema, AbsentFields & absent, MigrateStats & st)
        : L(tLog), C(tCur), S(tSchema), m_absent(absent), St(st) {}

    void Prepare(bool bWalkAgain) {
        m_absent.assign(C.aRecords.size(), std::vector<uint8_t>());
        for (size_t r = 0; r < C.aRecords.size(); r++) {
            m_absent[r].assign(C.aRecords[r].aFields.size(), 0);
        }
        m_aRecMap.assign(L.aRecords.size(), -1);
        m_aCurUsed.assign(C.aRecords.size(), false);
        for (size_t r = 0; r < L.aRecords.size(); r++) {
            m_aRecMap[r] = C.FindRecord(L.aRecords[r].sName);
            if (m_aRecMap[r] >= 0) {
                m_aCurUsed[m_aRecMap[r]] = true;
                St.nRecordsByName++;
            } else {
                St.nRecordsLogOnly++;
                Note("record " + L.aRecords[r].sName + ": in the log, not in this schema (its objects are dropped)");
            }
        }
        for (size_t r = 0; r < C.aRecords.size(); r++) {
            if (!m_aCurUsed[r]) {
                St.nRecordsNew++;
                Note("record " + C.aRecords[r].sName + ": not in the log");
            }
        }
        m_aLogNames.resize(L.aRecords.size());
        for (size_t r = 0; r < L.aRecords.size(); r++) {
            for (size_t i = 0; i < L.aRecords[r].aFields.size(); i++) {
                m_aLogNames[r][L.aRecords[r].aFields[i].sName] = (int)i;
            }
        }
        // Field statistics and the walk's shape, over the records both have.
        bool bWalkDiffers = St.nRecordsLogOnly != 0;
        for (size_t r = 0; r < L.aRecords.size(); r++) {
            const int c = m_aRecMap[r];
            if (c < 0) {
                continue;
            }
            const DescRecord & LR = L.aRecords[r];
            const DescRecord & CR = C.aRecords[c];
            std::set<std::string> aCurNames;
            for (const DescField & f : CR.aFields) {
                aCurNames.insert(f.sName);
                auto it = m_aLogNames[r].find(f.sName);
                const DescField * g = it == m_aLogNames[r].end() ? nullptr : &LR.aFields[it->second];
                const bool bWalkedNow = f.eKind == FieldKind::Pointer && IsWalked(f.eLabel);
                const bool bWalkedThen = g && g->eKind == FieldKind::Pointer && IsWalked(g->eLabel);
                if (bWalkedNow != bWalkedThen ||
                    (bWalkedNow && (f.nTarget < 0) != (g->nTarget < 0)) ||
                    (bWalkedNow && f.nTarget >= 0 && g->nTarget >= 0 && C.aRecords[f.nTarget].sName != L.aRecords[g->nTarget].sName)) {
                    bWalkDiffers = true;
                    Note(CR.sName + "." + f.sName + ": walked " + (bWalkedThen ? "in the log" : "now") + ", not " +
                        (bWalkedThen ? "now (" + std::string(LabelName(f.eLabel)) + ")" : "in the log") + ": objects numbered by this schema's walk");
                }
                if (g && f.eKind == FieldKind::Struct && g->eKind == FieldKind::Pointer && IsWalked(g->eLabel)) {
                    bWalkDiffers = true;  // the object it pointed at is taken in place and dropped
                }
                if (g && g->eKind == FieldKind::Pointer && f.eKind == FieldKind::Pointer && g->bRows != f.bRows && f.bRows) {
                    St.bLinearWindows = true;
                }
                if (g && g->eLabel != f.eLabel && !(bWalkedNow != bWalkedThen)) {
                    Note(CR.sName + "." + f.sName + ": label " + LabelName(g->eLabel) + " in the log, " + LabelName(f.eLabel) + " now");
                }
            }
            for (const DescField & g : LR.aFields) {
                if (!aCurNames.count(g.sName)) {
                    if (g.eKind == FieldKind::Pointer && IsWalked(g.eLabel)) {
                        bWalkDiffers = true;
                    }
                }
            }
        }
        m_bRenumber = bWalkDiffers || bWalkAgain;
        St.bRenumbered = m_bRenumber;
    }

    bool Record(LogRecord & rec, std::string * psError) {
        if (rec.eTag == Tag::Outside) {
            return Outside(rec, psError);
        }
        Reader r(rec.aPayload);
        const bool bZero = rec.eTag == Tag::FrameZero;
        const uint32_t nFrame = r.U32();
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
            m_aLogBlobs.resize(n);
            m_aMig.resize(n);
        }
        std::vector<uint32_t> aChanged;
        const uint32_t nWritings = bZero ? (uint32_t)m_aTable.size() : r.U32();
        for (uint32_t i = 0; i < nWritings && !r.Bad(); i++) {
            const uint32_t nId = bZero ? i : r.U32();
            const uint32_t nLen = r.U32();
            const uint8_t * p = r.Raw(nLen);
            if (nId >= m_aTable.size()) {
                *psError = "a writing of object " + std::to_string(nId) + ", which the table does not have";
                return false;
            }
            m_aLogBlobs[nId].assign(p, p + (p ? nLen : 0));
            aChanged.push_back(nId);
        }
        if (r.Bad()) {
            *psError = std::string(bZero ? "frame zero" : "delta") + " of game frame " + std::to_string(nFrame) + " is cut short";
            return false;
        }
        m_nFrame = nFrame;
        // Into this schema, the references still by the log's object IDs.
        bool bWalkedRefsChanged = false;
        for (uint32_t nId : aChanged) {
            std::vector<uint8_t> aOld;
            if (m_bRenumber && !bTable) {
                aOld = WalkedRefs(nId);
            }
            if (!MigrateObject(nId, &m_aMig[nId], psError)) {
                return false;
            }
            St.nWritings++;
            if (m_bRenumber && !bTable && !bWalkedRefsChanged && WalkedRefs(nId) != aOld) {
                bWalkedRefsChanged = true;
            }
        }
        Bytes out;
        out.U32(nFrame);
        if (!m_bRenumber) {
            // The same objects: their records by name, offsets into this layout.
            if (bTable) {
                if (!bZero) {
                    out.U8(1);
                }
                out.U32((uint32_t)m_aTable.size());
                for (uint32_t i = 0; i < m_aTable.size(); i++) {
                    PutEntry(out, MapEntry(i, nullptr));
                }
            } else {
                out.U8(0);
            }
            if (!bZero) {
                out.U32((uint32_t)aChanged.size());
            }
            for (uint32_t nId : aChanged) {
                if (!bZero) {
                    out.U32(nId);
                }
                out.U32((uint32_t)m_aMig[nId].size());
                out.Raw(m_aMig[nId].data(), m_aMig[nId].size());
            }
            rec.aPayload = std::move(out.a);
            return true;
        }
        // Numbered again by this schema's walk.
        const bool bOrder = bZero || bTable || bWalkedRefsChanged;
        bool bOrderChanged = false;
        if (bOrder) {
            std::vector<uint32_t> aPrev = m_aOrder;
            Order();
            bOrderChanged = aPrev != m_aOrder;
        }
        std::vector<TableEntry> aTable(m_aOrder.size());
        for (uint32_t n = 0; n < m_aOrder.size(); n++) {
            aTable[n] = MapEntry(m_aOrder[n], &m_aNewOf);
        }
        const bool bNewTable = bZero || aTable != m_aEmittedTable;
        if (bNewTable) {
            if (!bZero) {
                out.U8(1);
            }
            out.U32((uint32_t)aTable.size());
            for (const TableEntry & e : aTable) {
                PutEntry(out, e);
            }
            m_aEmittedTable = aTable;
        } else {
            out.U8(0);
        }
        m_aEmitted.resize(m_aOrder.size());
        std::vector<uint32_t> aOut;  // new IDs written
        // Every object the log's record wrote (an always record's too), and, when the numbering or
        // the table moved, every other object whose writing is not what was written last under its ID.
        std::vector<bool> aWrite(m_aOrder.size(), bZero);
        for (uint32_t nId : aChanged) {
            if (m_aNewOf[nId] != kDropped) {
                aWrite[m_aNewOf[nId]] = true;
            }
        }
        const bool bAll = bZero || bOrderChanged || bNewTable;
        for (uint32_t n = 0; n < m_aOrder.size(); n++) {
            if (!aWrite[n] && !bAll) {
                continue;
            }
            std::vector<uint8_t> x;
            if (!Renumbered(m_aOrder[n], &x)) {
                *psError = "game frame " + std::to_string(nFrame) + ": object #" + std::to_string(m_aOrder[n]) + " does not fit this schema after migration";
                return false;
            }
            if (aWrite[n] || x != m_aEmitted[n]) {
                m_aEmitted[n] = std::move(x);
                aOut.push_back(n);
            }
        }
        if (!bZero) {
            out.U32((uint32_t)aOut.size());
        }
        for (uint32_t n : aOut) {
            if (!bZero) {
                out.U32(n);
            }
            out.U32((uint32_t)m_aEmitted[n].size());
            out.Raw(m_aEmitted[n].data(), m_aEmitted[n].size());
        }
        rec.aPayload = std::move(out.a);
        return true;
    }

private:
    static const char * LabelName(Label e) {
        static const char * const a[] = {"none", "own", "own_array", "link", "backref", "unit", "txt", "func", "ref", "data", "asset",
                                         "infra", "client", "undefined", "unread"};
        return a[(int)e];
    }

    void Note(const std::string & s) {
        if (m_tNoted.insert(s).second) {
            St.aNotes.push_back(s);
        }
    }

    static void PutEntry(Bytes & out, const TableEntry & e) {
        out.U16(e.nRecord);
        out.U32(e.nCount);
        out.U32(e.nCapacity);
        out.U32(e.nParent);
        out.U32(e.nParentOffset);
    }

    uint16_t CurRecordOf(uint32_t nId) const {
        const uint16_t r = m_aTable[nId].nRecord;
        if (r == kBytesRecord || r >= m_aRecMap.size() || m_aRecMap[r] < 0) {
            return kBytesRecord;
        }
        return (uint16_t)m_aRecMap[r];
    }

    bool Known(uint32_t nId) const {
        const uint16_t r = m_aTable[nId].nRecord;
        return r == kBytesRecord || (r < m_aRecMap.size() && m_aRecMap[r] >= 0);
    }

    // A table entry in this schema; pNewOf: the parent by its new ID.
    TableEntry MapEntry(uint32_t nId, const std::vector<uint32_t> * pNewOf) {
        TableEntry e = m_aTable[nId];
        e.nRecord = CurRecordOf(nId);
        if (e.nParent != kNoParent && e.nParent < m_aTable.size()) {
            e.nParentOffset = MapOffset(e.nParent, e.nParentOffset);
            if (pNewOf) {
                e.nParent = (*pNewOf)[e.nParent];
                if (e.nParent == kDropped) {
                    e.nParent = kNoParent;
                    e.nParentOffset = 0;
                }
            }
        }
        return e;
    }

    // An offset into object nId, from the log's layout to this schema's.
    uint32_t MapOffset(uint32_t nId, uint32_t nOff) {
        const uint16_t r = m_aTable[nId].nRecord;
        if (r == kBytesRecord || r >= m_aRecMap.size() || m_aRecMap[r] < 0 || nOff == 0) {
            return nOff;
        }
        const uint32_t nSize = L.aRecords[r].nSize;
        if (!nSize) {
            return nOff;
        }
        bool bExact = true;
        const uint32_t v = nOff / nSize * C.aRecords[m_aRecMap[r]].nSize + In(r, m_aRecMap[r], nOff % nSize, &bExact);
        if (!bExact) {
            St.nUnmapped++;
            Note("an offset into " + L.aRecords[r].sName + " lies on no field of this schema (kept as recorded)");
        }
        return v;
    }

    uint32_t In(int lr, int cr, uint32_t nRem, bool * pbExact) {
        if (nRem == 0) {
            return 0;
        }
        const DescRecord & LR = L.aRecords[lr];
        const DescRecord & CR = C.aRecords[cr];
        for (const DescField & g : LR.aFields) {
            const uint64_t nSpan = (uint64_t)g.nElemSize * g.nCount;
            if (!g.nElemSize || nRem < g.nOffset || nRem >= g.nOffset + nSpan) {
                continue;
            }
            const DescField * f = nullptr;
            for (const DescField & x : CR.aFields) {
                if (x.sName == g.sName) {
                    f = &x;
                }
            }
            const uint32_t k = (nRem - g.nOffset) / g.nElemSize;
            const uint32_t w = (nRem - g.nOffset) % g.nElemSize;
            if (!f || k >= f->nCount) {
                *pbExact = false;
                return nRem;
            }
            const uint32_t nBase = f->nOffset + k * f->nElemSize;
            if ((g.eKind == FieldKind::Struct || g.eKind == FieldKind::Union) && f->eKind == g.eKind && g.nTarget >= 0 && f->nTarget >= 0) {
                return nBase + In(g.nTarget, f->nTarget, w, pbExact);
            }
            if (w && g.nElemSize != f->nElemSize) {
                *pbExact = false;
                return nBase;
            }
            return nBase + w;
        }
        if (nRem == LR.nSize) {
            return CR.nSize;
        }
        *pbExact = false;
        return nRem;
    }

    // ---- one object's writing into this schema ----

    bool MigrateObject(uint32_t nId, std::vector<uint8_t> * pOut, std::string * psError) {
        pOut->clear();
        const TableEntry & e = m_aTable[nId];
        if (e.nRecord == kBytesRecord) {
            *pOut = m_aLogBlobs[nId];
            return true;
        }
        if (e.nRecord >= L.aRecords.size()) {
            *psError = "object " + std::to_string(nId) + " has record " + std::to_string(e.nRecord) + ", which the log's schema does not have";
            return false;
        }
        if (m_aRecMap[e.nRecord] < 0) {
            return true;  // dropped by the walk
        }
        Cursor c(m_aLogBlobs[nId].data(), m_aLogBlobs[nId].size());
        for (uint32_t k = 0; k < e.nCount; k++) {
            RVal v;
            if (!DecodeRecord(L, e.nRecord, c, &v)) {
                *psError = "game frame " + std::to_string(m_nFrame) + ": object #" + std::to_string(nId) + " (" + L.aRecords[e.nRecord].sName +
                    "): its writing does not follow the log's schema";
                return false;
            }
            Ctx ctx{&v, e.nRecord, 0};
            EncodeRecord(m_aRecMap[e.nRecord], &v, e.nRecord, &ctx, 0, 0xFFFFFFFFu, *pOut);
        }
        if (!c.Done()) {
            *psError = "game frame " + std::to_string(m_nFrame) + ": object #" + std::to_string(nId) + " (" + L.aRecords[e.nRecord].sName +
                "): its writing is longer than the log's schema";
            return false;
        }
        return true;
    }

    // Where a field missing by name may be found by position: the log record value enclosing it and
    // the field's offset in that record.
    struct Ctx {
        const RVal * pVal;
        int nLogRecord;
        uint32_t nBase;
    };

    void Absent(int cr, uint32_t i, const std::string & sWhy) {
        if (!m_absent[cr][i]) {
            m_absent[cr][i] = 1;
            St.nFieldsAbsent++;
        }
        Note(C.aRecords[cr].sName + "." + C.aRecords[cr].aFields[i].sName + ": " + sWhy);
    }

    void EncodeRecord(int cr, const RVal * pv, int lr, const Ctx * pCtx, uint32_t nFrom, uint32_t nTo, std::vector<uint8_t> & out) {
        const DescRecord & CR = C.aRecords[cr];
        for (uint32_t i = nFrom; i < CR.aFields.size() && i <= nTo; i++) {
            const DescField & f = CR.aFields[i];
            const DescField * g = nullptr;
            const FVal * gv = nullptr;
            if (pv && lr >= 0) {
                auto it = m_aLogNames[lr].find(f.sName);
                if (it != m_aLogNames[lr].end() && pv->aFields[it->second].bPresent) {
                    g = &L.aRecords[lr].aFields[it->second];
                    gv = &pv->aFields[it->second];
                    m_aLogUsed.insert(std::make_pair(lr, it->second));
                }
            }
            if (g && Compatible(f, *g)) {
                Count(cr, i, m_tByName);
                EncodeMatched(cr, i, *g, *gv, out);
                continue;
            }
            if (g && f.eKind == FieldKind::Struct && g->eKind == FieldKind::Pointer && EmbedFromObject(cr, i, *g, *gv, out)) {
                continue;
            }
            // By position: a scalar of the enclosing log record over exactly these bytes.
            if (pCtx && f.eKind != FieldKind::Skip) {
                const uint32_t nAt = pCtx->nBase + f.nOffset;
                if (f.eKind == FieldKind::Scalar) {
                    const DescRecord & XR = L.aRecords[pCtx->nLogRecord];
                    bool bDone = false;
                    for (uint32_t j = 0; j < XR.aFields.size() && !bDone; j++) {
                        const DescField & x = XR.aFields[j];
                        if (x.eKind == FieldKind::Scalar && x.nOffset == nAt && (uint64_t)x.nElemSize * x.nCount == (uint64_t)f.nElemSize * f.nCount &&
                            pCtx->pVal->aFields[j].bPresent && !NameTaken(pCtx->nLogRecord, x.sName)) {
                            const std::vector<uint8_t> & a = pCtx->pVal->aFields[j].aBytes;
                            out.insert(out.end(), a.begin(), a.end());
                            m_aLogUsed.insert(std::make_pair(pCtx->nLogRecord, (int)j));
                            if (Count(cr, i, m_tByPosition)) {
                                Note(CR.sName + "." + f.sName + ": matched by position to " + XR.sName + "." + x.sName);
                            }
                            bDone = true;
                        }
                    }
                    if (bDone) {
                        continue;
                    }
                } else if (f.eKind == FieldKind::Struct && !g) {
                    for (uint32_t k = 0; k < f.nCount; k++) {
                        Ctx sub{pCtx->pVal, pCtx->nLogRecord, nAt + k * f.nElemSize};
                        EncodeRecord(f.nTarget, nullptr, -1, &sub, 0, 0xFFFFFFFFu, out);
                    }
                    continue;
                }
            }
            Absent(cr, i, g ? "in the log as another kind, not compared" : "not in the log, not compared");
            Neutral(f, out);
        }
    }

    // Counts a (record, field) once in a set; true the first time.
    bool Count(int cr, uint32_t i, std::set<std::pair<int, uint32_t>> & t) {
        const bool bNew = t.insert(std::make_pair(cr, i)).second;
        if (bNew && &t == &m_tByName) {
            St.nFieldsByName++;
        } else if (bNew && &t == &m_tByPosition) {
            St.nFieldsByPosition++;
        }
        return bNew;
    }

    // A log field whose name a field of this schema's record of the same name has.
    bool NameTaken(int lr, const std::string & sName) {
        const int cr = m_aRecMap[lr];
        if (cr < 0) {
            return false;
        }
        for (const DescField & f : C.aRecords[cr].aFields) {
            if (f.sName == sName) {
                return true;
            }
        }
        return false;
    }

    bool Compatible(const DescField & f, const DescField & g) const {
        if (f.eKind != g.eKind) {
            return false;
        }
        if (f.eKind == FieldKind::Union) {
            return f.nTarget >= 0 && g.nTarget >= 0;
        }
        return true;
    }

    void Neutral(const DescField & f, std::vector<uint8_t> & out) {
        switch (f.eKind) {
        case FieldKind::Scalar:
            out.insert(out.end(), (size_t)f.nElemSize * f.nCount, 0);
            break;
        case FieldKind::Skip:
            break;
        case FieldKind::Struct:
            for (uint32_t k = 0; k < f.nCount; k++) {
                for (const DescField & x : C.aRecords[f.nTarget].aFields) {
                    Neutral(x, out);
                }
            }
            break;
        case FieldKind::Union:
            out.insert(out.end(), f.nCount, 0xFE);
            break;
        case FieldKind::Func:
        case FieldKind::Pointer:
            out.insert(out.end(), f.nCount, 0);
            break;
        }
    }

    void Resize(const uint8_t * p, uint32_t nFrom, uint32_t nTo, bool bSigned, std::vector<uint8_t> & out) {
        if (nFrom >= nTo) {
            out.insert(out.end(), p, p + nTo);
            return;
        }
        out.insert(out.end(), p, p + nFrom);
        const uint8_t nFill = bSigned && nFrom && (p[nFrom - 1] & 0x80) ? 0xFF : 0;
        out.insert(out.end(), nTo - nFrom, nFill);
    }

    void EncodeMatched(int cr, uint32_t i, const DescField & g, const FVal & v, std::vector<uint8_t> & out) {
        const DescField & f = C.aRecords[cr].aFields[i];
        const std::string sName = C.aRecords[cr].sName + "." + f.sName;
        if (f.nCount != g.nCount && f.eKind != FieldKind::Skip) {
            Note(sName + ": " + std::to_string(g.nCount) + " elements in the log, " + std::to_string(f.nCount) + " now (the rest zero or null)");
        }
        switch (f.eKind) {
        case FieldKind::Scalar:
            if (f.nElemSize != g.nElemSize) {
                Note(sName + ": " + std::to_string(g.nElemSize) + " bytes in the log, " + std::to_string(f.nElemSize) + " now (resized)");
            }
            for (uint32_t k = 0; k < f.nCount; k++) {
                if (k < g.nCount) {
                    Resize(v.aBytes.data() + (size_t)k * g.nElemSize, g.nElemSize, f.nElemSize, g.bSigned, out);
                } else {
                    out.insert(out.end(), f.nElemSize, 0);
                }
            }
            return;
        case FieldKind::Skip:
            return;
        case FieldKind::Struct:
            for (uint32_t k = 0; k < f.nCount; k++) {
                if (k < g.nCount) {
                    Ctx sub{&v.aElems[k], g.nTarget, 0};
                    EncodeRecord(f.nTarget, &v.aElems[k], g.nTarget, &sub, 0, 0xFFFFFFFFu, out);
                } else {
                    for (const DescField & x : C.aRecords[f.nTarget].aFields) {
                        Neutral(x, out);
                    }
                }
            }
            return;
        case FieldKind::Union:
            for (uint32_t k = 0; k < f.nCount; k++) {
                const uint8_t m = k < g.nCount ? v.aMember[k] : 0xFE;
                if (m == 0xFE) {
                    out.push_back(0xFE);
                    continue;
                }
                if (m == 0xFF) {
                    out.push_back(0xFF);
                    Resize(v.aRaw[k].data(), g.nElemSize, f.nElemSize, false, out);
                    continue;
                }
                const std::string & sMember = L.aRecords[g.nTarget].aFields[m].sName;
                int m2 = -1;
                const DescRecord & U = C.aRecords[f.nTarget];
                for (uint32_t j = 0; j < U.aFields.size(); j++) {
                    if (U.aFields[j].sName == sMember) {
                        m2 = (int)j;
                    }
                }
                if (m2 < 0 || m2 >= 0xFE) {
                    Absent(cr, i, "the log's member " + sMember + " is not in this schema's union, not compared");
                    out.push_back(0xFE);
                    continue;
                }
                out.push_back((uint8_t)m2);
                EncodeRecord(f.nTarget, &v.aElems[k], g.nTarget, nullptr, (uint32_t)m2, LastMember(C, f.nRule, (uint32_t)m2), out);
            }
            return;
        case FieldKind::Func:
        case FieldKind::Pointer:
            for (uint32_t k = 0; k < f.nCount; k++) {
                if (k >= g.nCount) {
                    out.push_back(0);
                    continue;
                }
                std::vector<uint8_t> a = v.aRefs[k];
                MapRef(a);
                out.insert(out.end(), a.begin(), a.end());
            }
            return;
        }
    }

    // A reference into this schema: an object offset into this layout, a txt table and an asset kind by name.
    void MapRef(std::vector<uint8_t> & a) {
        if (a[0] == 1) {
            const uint32_t nId = Get32(&a[1]);
            if (nId < m_aTable.size()) {
                Set32(&a[5], MapOffset(nId, Get32(&a[5])));
            }
        } else if (a[0] == 3) {
            const uint16_t t = Get16(&a[1]);
            if (t < L.aTxt.size()) {
                int t2 = -1;
                for (size_t j = 0; j < C.aTxt.size(); j++) {
                    if (C.aTxt[j].first == L.aTxt[t].first) {
                        t2 = (int)j;
                    }
                }
                if (t2 < 0) {
                    Note("txt table " + L.aTxt[t].first + ": not in this schema (its rows unresolved)");
                    a.assign(1, 5);
                    return;
                }
                Set16(&a[1], (uint16_t)t2);
            }
        } else if (a[0] == 6) {
            const uint16_t k = Get16(&a[1]);
            if (k < L.aAssetKinds.size()) {
                int k2 = -1;
                for (size_t j = 0; j < C.aAssetKinds.size(); j++) {
                    if (C.aAssetKinds[j] == L.aAssetKinds[k]) {
                        k2 = (int)j;
                    }
                }
                if (k2 < 0) {
                    Note("asset kind " + L.aAssetKinds[k] + ": not in this schema (unresolved)");
                    a.assign(1, 5);
                    return;
                }
                Set16(&a[1], (uint16_t)k2);
            }
        }
    }

    // An embedded record that the log held as a walked pointer to an object of that record: the
    // object's writing, in place.
    bool EmbedFromObject(int cr, uint32_t i, const DescField & g, const FVal & v, std::vector<uint8_t> & out) {
        const DescField & f = C.aRecords[cr].aFields[i];
        if (!IsWalked(g.eLabel) || g.nCount != f.nCount) {
            return false;
        }
        std::vector<uint8_t> aOut;
        for (uint32_t k = 0; k < f.nCount; k++) {
            const std::vector<uint8_t> & a = v.aRefs[k];
            if (a[0] != 1 || Get32(&a[5]) != 0) {
                return false;
            }
            const uint32_t nId = Get32(&a[1]);
            if (nId >= m_aTable.size() || m_aTable[nId].nRecord >= L.aRecords.size() ||
                L.aRecords[m_aTable[nId].nRecord].sName != C.aRecords[f.nTarget].sName || m_aTable[nId].nCount < 1) {
                return false;
            }
            const int lr = m_aTable[nId].nRecord;
            Cursor c(m_aLogBlobs[nId].data(), m_aLogBlobs[nId].size());
            RVal x;
            if (!DecodeRecord(L, lr, c, &x)) {
                return false;
            }
            Ctx sub{&x, lr, 0};
            EncodeRecord(f.nTarget, &x, lr, &sub, 0, 0xFFFFFFFFu, aOut);
        }
        out.insert(out.end(), aOut.begin(), aOut.end());
        Note(C.aRecords[cr].sName + "." + f.sName + ": embedded now, a pointer to its own object in the log (the object's writing taken in place)");
        return true;
    }

    // ---- numbering by this schema's walk ----

    // The walked references of a migrated writing, as bytes (to see whether a delta moved one).
    std::vector<uint8_t> WalkedRefs(uint32_t nId) {
        std::vector<uint8_t> a;
        const uint16_t r = CurRecordOf(nId);
        if (r == kBytesRecord || m_aMig[nId].empty()) {
            return a;
        }
        RewriteObject(C, r, m_aTable[nId].nCount, m_aMig[nId], nullptr, [&](int nRec, uint32_t nField, std::vector<uint8_t> & ref) {
            const DescField & f = C.aRecords[nRec].aFields[nField];
            if (f.eKind == FieldKind::Pointer && IsWalked(f.eLabel)) {
                a.insert(a.end(), ref.begin(), ref.end());
            }
        });
        return a;
    }

    // Whether this schema's walk, meeting field (nRec, nField) pointing at the start of object nId,
    // would find nId there (rather than an object of another record that it later drops inside it).
    bool Finds(int nRec, uint32_t nField, uint32_t nId) const {
        const FieldDesc & f = S.pRecords[nRec].pFields[nField];
        const uint16_t r = CurRecordOf(nId);
        if (!Known(nId)) {
            return false;
        }
        if (f.nTarget < 0) {
            return r == kBytesRecord;
        }
        return r == (uint16_t)f.nTarget || (f.nPolyTarget >= 0 && r == (uint16_t)f.nPolyTarget);
    }

    // The writing of one element of record nRecord at byte nOffset (this layout) of log object nId's
    // migrated writing: an embedded record or an element of an embedded array there. False when
    // nothing of that record starts there.
    bool Locate(uint32_t nId, uint32_t nOffset, uint16_t nRecord, std::vector<uint8_t> * pOut) {
        const uint16_t r = CurRecordOf(nId);
        if (r == kBytesRecord) {
            return false;
        }
        const std::vector<uint8_t> & w = m_aMig[nId];
        size_t at = 0;
        const uint32_t nSize = C.aRecords[r].nSize;
        for (uint32_t e = 0; e < m_aTable[nId].nCount; e++) {
            size_t b = 0, x = 0;
            if (LocateIn(w, at, r, e * nSize, 0, 0xFFFFFFFFu, nOffset, nRecord, &b, &x)) {
                pOut->assign(w.begin() + b, w.begin() + x);
                return true;
            }
            if (at > w.size()) {
                return false;
            }
        }
        return false;
    }

    // Walks one record's writing from at (laid at nBase); true when an element of nRecord starting at
    // nOffset was found, its span in [*pb, *pe). at moves past the record either way when not found.
    bool LocateIn(const std::vector<uint8_t> & w, size_t & at, int r, uint32_t nBase, uint32_t nFrom, uint32_t nTo, uint32_t nOffset,
        uint16_t nRecord, size_t * pb, size_t * pe) {
        if (r == nRecord && nBase == nOffset && nFrom == 0) {
            const size_t b = at;
            if (!Skip(w, at, r, 0, 0xFFFFFFFFu)) {
                return false;
            }
            *pb = b;
            *pe = at;
            return true;
        }
        const DescRecord & R = C.aRecords[r];
        for (uint32_t i = nFrom; i < R.aFields.size() && i <= nTo; i++) {
            const DescField & f = R.aFields[i];
            const uint32_t nAt = nBase + f.nOffset;
            if (f.eKind == FieldKind::Struct) {
                for (uint32_t k = 0; k < f.nCount; k++) {
                    if (LocateIn(w, at, f.nTarget, nAt + k * f.nElemSize, 0, 0xFFFFFFFFu, nOffset, nRecord, pb, pe)) {
                        return true;
                    }
                }
                continue;
            }
            if (f.eKind == FieldKind::Union) {
                for (uint32_t k = 0; k < f.nCount; k++) {
                    if (at >= w.size()) {
                        return false;
                    }
                    const uint8_t m = w[at++];
                    if (m == 0xFF) {
                        at += f.nElemSize;
                    } else if (m != 0xFE &&
                        LocateIn(w, at, f.nTarget, nAt + k * f.nElemSize, m, LastMember(C, f.nRule, m), nOffset, nRecord, pb, pe)) {
                        return true;
                    }
                }
                continue;
            }
            if (!SkipField(w, at, f)) {
                return false;
            }
        }
        return false;
    }

    bool Skip(const std::vector<uint8_t> & w, size_t & at, int r, uint32_t nFrom, uint32_t nTo) {
        const DescRecord & R = C.aRecords[r];
        for (uint32_t i = nFrom; i < R.aFields.size() && i <= nTo; i++) {
            if (!SkipField(w, at, R.aFields[i])) {
                return false;
            }
        }
        return true;
    }

    bool SkipField(const std::vector<uint8_t> & w, size_t & at, const DescField & f) {
        switch (f.eKind) {
        case FieldKind::Scalar:
            at += (size_t)f.nElemSize * f.nCount;
            return at <= w.size();
        case FieldKind::Skip:
            return true;
        case FieldKind::Struct:
            for (uint32_t k = 0; k < f.nCount; k++) {
                if (!Skip(w, at, f.nTarget, 0, 0xFFFFFFFFu)) {
                    return false;
                }
            }
            return true;
        case FieldKind::Union:
            for (uint32_t k = 0; k < f.nCount; k++) {
                if (at >= w.size()) {
                    return false;
                }
                const uint8_t m = w[at++];
                if (m == 0xFF) {
                    at += f.nElemSize;
                } else if (m != 0xFE && !Skip(w, at, f.nTarget, m, LastMember(C, f.nRule, m))) {
                    return false;
                }
            }
            return at <= w.size();
        case FieldKind::Func:
        case FieldKind::Pointer:
            for (uint32_t k = 0; k < f.nCount; k++) {
                if (at >= w.size()) {
                    return false;
                }
                const long n = RefLen(w.data() + at, w.size() - at);
                if (n < 0) {
                    return false;
                }
                at += 1 + (size_t)n;
            }
            return at <= w.size();
        }
        return true;
    }

    void Order() {
        St.nOrders++;
        const uint32_t n = (uint32_t)m_aTable.size();
        m_aOrder.clear();
        m_aNewOf.assign(n, kDropped);
        if (!n) {
            return;
        }
        m_aOrder.push_back(0);
        m_aNewOf[0] = 0;
        // A walked pointer to a unit is written as the unit's (type, GUID): the units by their key.
        std::map<std::pair<uint32_t, uint32_t>, uint32_t> tUnits;
        if (S.nUnitRecord >= 0) {
            const DescRecord & U = C.aRecords[S.nUnitRecord];
            int nType = -1, nGuid = -1;
            for (size_t i = 0; i < U.aFields.size(); i++) {
                if (U.aFields[i].sName == "eUnitType") nType = (int)i;
                if (U.aFields[i].sName == "nUnitGUID") nGuid = (int)i;
            }
            for (uint32_t i = 0; i < n && nType >= 0 && nGuid >= 0; i++) {
                if (CurRecordOf(i) != (uint16_t)S.nUnitRecord || !m_aTable[i].nCount) {
                    continue;
                }
                Cursor k(m_aMig[i].data(), m_aMig[i].size());
                RVal v;
                if (!DecodeRecord(C, S.nUnitRecord, k, &v)) {
                    continue;
                }
                auto Value = [&](int j) {
                    uint32_t x = 0;
                    const std::vector<uint8_t> & a = v.aFields[j].aBytes;
                    for (size_t b = 0; b < a.size() && b < 4; b++) x |= (uint32_t)a[b] << (8 * b);
                    return x;
                };
                tUnits.emplace(std::make_pair(Value(nType), Value(nGuid)), i);
            }
        }
        // The walk's queue: objects of the log, and objects the walk finds inside another object it has
        // not found yet (a pointer into the middle of a block, or at its start with another record):
        // it visits those, and drops them once the block is found (ReplayState.cpp, Prune). They take
        // no number, but what they point at is found when they are visited.
        struct Inner {
            uint32_t nIn;       // the log object they lie in
            uint32_t nOffset;   // where, in this layout
            uint32_t nSize;
        };
        std::vector<Inner> aInner;
        std::map<uint32_t, std::vector<size_t>> tInnerOf;
        struct Item {
            uint32_t nId;       // a log object, or kDropped for an inner one
            size_t nInner;
            uint16_t nRecord;
            std::vector<uint8_t> aSpan;
        };
        std::vector<Item> aQueue;
        aQueue.push_back(Item{0, 0, CurRecordOf(0), {}});
        for (size_t q = 0; q < aQueue.size(); q++) {
            const uint32_t nId = aQueue[q].nId;
            const uint16_t r = aQueue[q].nRecord;
            if (r == kBytesRecord) {
                continue;
            }
            const bool bInner = nId == kDropped;
            const std::vector<uint8_t> aSpan = bInner ? aQueue[q].aSpan : std::vector<uint8_t>();
            const std::vector<uint8_t> & w = bInner ? aSpan : m_aMig[nId];
            RewriteObject(C, r, bInner ? 1 : m_aTable[nId].nCount, w, nullptr, [&](int nRec, uint32_t nField, std::vector<uint8_t> & ref) {
                const DescField & f = C.aRecords[nRec].aFields[nField];
                if (f.eKind != FieldKind::Pointer || !IsWalked(f.eLabel)) {
                    return;
                }
                uint32_t t = kDropped, nOff = 0;
                if (ref[0] == 1) {
                    t = Get32(&ref[1]);
                    nOff = Get32(&ref[5]);
                } else if (ref[0] == 2) {
                    auto it = tUnits.find(std::make_pair(Get32(&ref[1]), Get32(&ref[5])));
                    if (it != tUnits.end()) {
                        t = it->second;
                    }
                }
                if (t >= n || m_aNewOf[t] != kDropped) {
                    return;
                }
                if (nOff == 0 && Finds(nRec, nField, t)) {
                    m_aNewOf[t] = (uint32_t)m_aOrder.size();
                    m_aOrder.push_back(t);
                    aQueue.push_back(Item{t, 0, CurRecordOf(t), {}});
                    return;
                }
                // Inside a block not found yet: an inner object, unless one already covers it.
                const FieldDesc & g = S.pRecords[nRec].pFields[nField];
                if (g.nTarget < 0) {
                    return;
                }
                for (size_t k : tInnerOf[t]) {
                    if (nOff >= aInner[k].nOffset && nOff < aInner[k].nOffset + aInner[k].nSize) {
                        return;
                    }
                }
                std::vector<uint8_t> a;
                const uint16_t nTarget = (uint16_t)g.nTarget;
                if (!Locate(t, nOff, nTarget, &a)) {
                    return;
                }
                tInnerOf[t].push_back(aInner.size());
                aInner.push_back(Inner{t, nOff, C.aRecords[nTarget].nSize});
                aQueue.push_back(Item{kDropped, aInner.size() - 1, nTarget, std::move(a)});
            });
        }
        const uint32_t nDropped = n - (uint32_t)m_aOrder.size();
        if (nDropped > St.nObjectsDropped) {
            St.nObjectsDropped = nDropped;
        }
    }

    bool Renumbered(uint32_t nId, std::vector<uint8_t> * pOut) {
        pOut->clear();
        const uint16_t r = CurRecordOf(nId);
        if (r == kBytesRecord) {
            *pOut = m_aMig[nId];
            return true;
        }
        return RewriteObject(C, r, m_aTable[nId].nCount, m_aMig[nId], pOut, [&](int, uint32_t, std::vector<uint8_t> & ref) {
            if (ref[0] != 1) {
                return;
            }
            const uint32_t t = Get32(&ref[1]);
            const uint32_t t2 = t < m_aNewOf.size() ? m_aNewOf[t] : kDropped;
            if (t2 == kDropped) {
                ref.assign(1, 5);
                return;
            }
            Set32(&ref[1], t2);
        });
    }

    bool Outside(LogRecord & rec, std::string * psError) {
        Reader r(rec.aPayload);
        const uint32_t n = r.U32();
        std::vector<std::pair<uint32_t, std::vector<uint8_t>>> a;
        for (uint32_t i = 0; i < n && !r.Bad(); i++) {
            const uint32_t nId = r.U32();
            const uint32_t nLen = r.U32();
            const uint8_t * p = r.Raw(nLen);
            if (!p) {
                break;
            }
            a.emplace_back(nId, std::vector<uint8_t>(p, p + nLen));
        }
        if (r.Bad()) {
            *psError = "an outside record is cut short";
            return false;
        }
        Bytes out;
        std::vector<std::pair<uint32_t, std::vector<uint8_t>>> aOut;
        for (auto & x : a) {
            // Outside writes are windows' cells: bytes, the same in every schema.
            if (x.first < m_aTable.size()) {
                m_aLogBlobs[x.first] = x.second;
                m_aMig[x.first] = x.second;
            }
            uint32_t nId = x.first;
            if (m_bRenumber) {
                nId = x.first < m_aNewOf.size() ? m_aNewOf[x.first] : kDropped;
                if (nId == kDropped) {
                    continue;
                }
                if (nId < m_aEmitted.size()) {
                    m_aEmitted[nId] = x.second;
                }
            }
            aOut.emplace_back(nId, std::move(x.second));
        }
        out.U32((uint32_t)aOut.size());
        for (const auto & x : aOut) {
            out.U32(x.first);
            out.U32((uint32_t)x.second.size());
            out.Raw(x.second.data(), x.second.size());
        }
        rec.aPayload = std::move(out.a);
        return true;
    }

public:
    // The log's fields no field of this schema took.
    void NoteLogOnly() {
        for (size_t r = 0; r < L.aRecords.size(); r++) {
            if (m_aRecMap[r] < 0) {
                continue;
            }
            for (size_t i = 0; i < L.aRecords[r].aFields.size(); i++) {
                const DescField & g = L.aRecords[r].aFields[i];
                if (g.eKind == FieldKind::Skip || m_aLogUsed.count(std::make_pair((int)r, (int)i)) || NameTaken((int)r, g.sName)) {
                    continue;
                }
                St.nFieldsLogOnly++;
                Note(L.aRecords[r].sName + "." + g.sName + ": in the log, not in this schema (skipped)");
            }
        }
    }

private:
    const SchemaDesc & L;
    const SchemaDesc & C;
    const Schema & S;
    AbsentFields & m_absent;
    MigrateStats & St;
    std::vector<int> m_aRecMap;
    std::vector<bool> m_aCurUsed;
    std::vector<std::unordered_map<std::string, int>> m_aLogNames;
    std::set<std::string> m_tNoted;
    std::set<std::pair<int, uint32_t>> m_tByName, m_tByPosition;
    std::set<std::pair<int, int>> m_aLogUsed;
    bool m_bRenumber = false;
    uint32_t m_nFrame = 0;
    std::vector<TableEntry> m_aTable;
    std::vector<std::vector<uint8_t>> m_aLogBlobs;
    std::vector<std::vector<uint8_t>> m_aMig;
    std::vector<uint32_t> m_aOrder;
    std::vector<uint32_t> m_aNewOf;
    std::vector<TableEntry> m_aEmittedTable;
    std::vector<std::vector<uint8_t>> m_aEmitted;
};

}  // namespace

std::string MigrateStats::Text() const {
    char sz[400];
    snprintf(sz, sizeof(sz),
        "warning: recorded with schema %016llx (described %s), read into this tree's schema by name: records %u matched, %u only in "
        "the log, %u new; fields %u by name, %u by position, %u not in the log (not compared), %u only in the log (skipped); "
        "%u writings rewritten%s",
        (unsigned long long)nLogHash, bFromHeader ? "in the log" : "by this tree's history", nRecordsByName, nRecordsLogOnly, nRecordsNew,
        nFieldsByName, nFieldsByPosition, nFieldsAbsent, nFieldsLogOnly, nWritings, bLinearWindows ? "; windows written as runs" : "");
    std::string s = sz;
    if (bRenumbered) {
        snprintf(sz, sizeof(sz), "; objects numbered by this schema's walk (%u walks, up to %u objects of the log dropped)", nOrders, nObjectsDropped);
        s += sz;
    }
    if (nUnmapped) {
        s += "; " + std::to_string(nUnmapped) + " offsets kept as recorded";
    }
    s += "\n";
    for (const std::string & n : aNotes) {
        s += "  schema: " + n + "\n";
    }
    return s;
}

bool Migrate(const SchemaDesc & tLog, const Schema & tSchema, std::vector<LogRecord> & aRecords, AbsentFields * pAbsent, MigrateStats * pStats,
    std::string * psError, bool bWalkAgain) {
    const SchemaDesc tCur = Describe(tSchema, tLog.nBits == 32);
    pStats->nLogHash = tLog.nHash;
    Migrator m(tLog, tCur, tSchema, *pAbsent, *pStats);
    m.Prepare(bWalkAgain);
    for (LogRecord & rec : aRecords) {
        if (rec.eTag != Tag::FrameZero && rec.eTag != Tag::Delta && rec.eTag != Tag::Outside) {
            continue;
        }
        if (!m.Record(rec, psError)) {
            return false;
        }
    }
    m.NoteLogOnly();
    return true;
}

}  // namespace Replay
