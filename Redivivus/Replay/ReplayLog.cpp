// Redivivus' own code, not recovered from any Blizzard binary.
//
// The replay log (ReplayLog.h).
#include "Redivivus/Replay/ReplayLog.h"

#include <string.h>

#include <chrono>

#include "3rdparty/zstd/zstd.h"

namespace Replay {

namespace {
const char kMagic[8] = {'D', '2', 'R', 'P', 'L', 'A', 'Y', 0};

// zstd's default level. After the delta step a frame's records are small, and on them level 3
// costs about what level 1 does while storing a recorded game ~1.3x smaller (rec6 game 2: 3.9 MB
// against 5.0 MB; 227 MB as format 4).
constexpr int kZstdLevel = 3;

// Reader's little-endian reads, from a file. At() counts the bytes read, those of a short read too.
class FileReader {
public:
    explicit FileReader(FILE * f) : m_f(f) {}
    uint8_t U8() { uint8_t v = 0; Raw(&v, 1); return v; }
    uint16_t U16() { uint16_t v = U8(); return (uint16_t)(v | (U8() << 8)); }
    uint32_t U32() { uint32_t v = 0; for (int i = 0; i < 4; i++) v |= (uint32_t)U8() << (8 * i); return v; }
    uint64_t U64() { uint64_t v = 0; for (int i = 0; i < 8; i++) v |= (uint64_t)U8() << (8 * i); return v; }
    std::string Str() { const uint16_t n = U16(); std::string s(n, '\0'); return Raw(s.data(), n) ? s : std::string(); }
    bool Raw(void * p, size_t n) {
        if (m_bBad) return false;
        const size_t k = n ? fread(p, 1, n, m_f) : 0;
        m_at += k;
        if (k < n) m_bBad = true;
        return !m_bBad;
    }
    void Skip(size_t n) { m_at += n; }
    bool Bad() const { return m_bBad; }
    uint64_t At() const { return m_at; }

private:
    FILE * m_f;
    uint64_t m_at = 0;
    bool m_bBad = false;
};

size_t VarSize(uint64_t v) {
    size_t n = 1;
    while (v >= 0x80) {
        v >>= 7;
        n++;
    }
    return n;
}

uint64_t ZzOf(int64_t v) {
    return ((uint64_t)v << 1) ^ (uint64_t)(v >> 63);
}

// One object of a log's table (ReplayState.h Object, as the log has it).
struct TableEntry {
    uint16_t nRecord = 0;
    uint32_t nCount = 0, nCapacity = 0, nParent = 0, nOffset = 0;
    bool operator==(const TableEntry & o) const {
        return nRecord == o.nRecord && nCount == o.nCount && nCapacity == o.nCapacity && nParent == o.nParent && nOffset == o.nOffset;
    }
    bool operator!=(const TableEntry & o) const { return !(*this == o); }
};

bool GetTable(Reader & r, std::vector<TableEntry> * pa) {
    const uint32_t n = r.U32();
    pa->clear();
    pa->reserve(n < (1u << 20) ? n : (1u << 20));
    for (uint32_t i = 0; i < n && !r.Bad(); i++) {
        TableEntry e;
        e.nRecord = r.U16();
        e.nCount = r.U32();
        e.nCapacity = r.U32();
        e.nParent = r.U32();
        e.nOffset = r.U32();
        pa->push_back(e);
    }
    return !r.Bad();
}

void PutTable(Bytes & b, const std::vector<TableEntry> & a) {
    b.U32((uint32_t)a.size());
    for (const TableEntry & e : a) {
        b.U16(e.nRecord);
        b.U32(e.nCount);
        b.U32(e.nCapacity);
        b.U32(e.nParent);
        b.U32(e.nOffset);
    }
}

void PutEntryVar(Bytes & b, const TableEntry & e) {
    b.Var(e.nRecord);
    b.Var(e.nCount);
    b.Var(e.nCapacity);
    b.Var((uint32_t)(e.nParent + 1));
    b.Var(e.nOffset);
}

bool GetEntryVar(Reader & r, TableEntry * e) {
    const uint64_t a = r.Var(), b = r.Var(), c = r.Var(), d = r.Var(), f = r.Var();
    if (a > 0xFFFF || b > 0xFFFFFFFFu || c > 0xFFFFFFFFu || d > 0xFFFFFFFFu || f > 0xFFFFFFFFu) {
        return false;
    }
    e->nRecord = (uint16_t)a;
    e->nCount = (uint32_t)b;
    e->nCapacity = (uint32_t)c;
    e->nParent = (uint32_t)d - 1;
    e->nOffset = (uint32_t)f;
    return !r.Bad();
}

// A run of a table's changes: entries copied from the last table (from nFrom) or new ones (the new
// table's from nAt).
struct TableRun {
    bool bNew;
    uint32_t nAt, nFrom, n;
};

// The first i >= at where a's byte differs from the base's (cut or padded with zeros to n).
size_t NextDiff(const uint8_t * a, size_t n, const uint8_t * b, size_t nb, size_t at) {
    const size_t m = n < nb ? n : nb;
    while (at + 8 <= m) {
        uint64_t x, y;
        memcpy(&x, a + at, 8);
        memcpy(&y, b + at, 8);
        if (x != y) {
            break;
        }
        at += 8;
    }
    while (at < m && a[at] == b[at]) {
        at++;
    }
    if (at < m) {
        return at;
    }
    while (at + 8 <= n) {
        uint64_t x;
        memcpy(&x, a + at, 8);
        if (x) {
            break;
        }
        at += 8;
    }
    while (at < n && !a[at]) {
        at++;
    }
    return at;
}

inline bool SameAt(const uint8_t * a, const uint8_t * b, size_t nb, size_t i) {
    return a[i] == (i < nb ? b[i] : 0);
}
}  // namespace

// ---------- the state a format 5 delta is written against ----------

struct LogState {
    std::vector<TableEntry> aTable;
    std::vector<std::vector<uint8_t>> aBlobs;
    // Scratch, kept between deltas.
    std::vector<TableEntry> aNew;
    std::vector<int64_t> aMap;
    std::vector<uint32_t> aRefs;
    std::vector<TableRun> aRuns;
    std::vector<std::pair<size_t, size_t>> aSpans;
    Bytes tRuns;

    bool FrameZero(const uint8_t * p, size_t n);
    void Outside(const uint8_t * p, size_t n);
    // A delta as format 4 lays it out, stored as format 5 (false: not a delta's layout; nothing
    // changed then).
    bool Encode(const uint8_t * p, size_t n, Bytes * pOut);
    // A format 5 delta, as format 4 lays it out.
    bool Decode(const uint8_t * p, size_t n, Bytes * pOut);

private:
    void Step();
    void EditRuns();
    void PutWriting(Bytes & out, uint32_t nId, const uint8_t * p, uint32_t n);
};

bool LogState::FrameZero(const uint8_t * p, size_t n) {
    Reader r(p, n);
    r.U32();
    if (!GetTable(r, &aTable)) {
        aTable.clear();
        aBlobs.clear();
        return false;
    }
    aBlobs.assign(aTable.size(), std::vector<uint8_t>());
    for (auto & a : aBlobs) {
        const uint32_t k = r.U32();
        const uint8_t * b = r.Raw(k);
        if (b) {
            a.assign(b, b + k);
        }
    }
    return !r.Bad();
}

void LogState::Outside(const uint8_t * p, size_t n) {
    Reader r(p, n);
    const uint32_t k = r.U32();
    for (uint32_t i = 0; i < k && !r.Bad(); i++) {
        const uint32_t nId = r.U32();
        const uint32_t nLen = r.U32();
        const uint8_t * b = r.Raw(nLen);
        if (b && nId < aBlobs.size()) {
            aBlobs[nId].assign(b, b + nLen);
        }
    }
}

// The new table (aNew) takes the place of the last one: each object's base is the blob aMap names
// (-1: none). A blob named once moves; one named more than once is copied until its last use.
void LogState::Step() {
    aRefs.assign(aBlobs.size(), 0);
    for (int64_t m : aMap) {
        if (m >= 0) {
            aRefs[(size_t)m]++;
        }
    }
    std::vector<std::vector<uint8_t>> a(aNew.size());
    for (size_t k = 0; k < aNew.size(); k++) {
        const int64_t m = aMap[k];
        if (m < 0) {
            continue;
        }
        if (--aRefs[(size_t)m] == 0) {
            a[k] = std::move(aBlobs[(size_t)m]);
        } else {
            a[k] = aBlobs[(size_t)m];
        }
    }
    aBlobs.swap(a);
    aTable.swap(aNew);
}

// The new table (aNew) as runs against the last one (aTable): copies where they agree, new entries
// where not. Greedy: on a mismatch, the nearest point where both agree again for a few entries
// (an object inserted, removed or changed); a budget bounds the search on a table unlike the last.
void LogState::EditRuns() {
    aRuns.clear();
    const std::vector<TableEntry> & O = aTable;
    const std::vector<TableEntry> & N = aNew;
    const size_t nO = O.size(), nN = N.size();
    constexpr size_t kWindow = 32, kAgree = 4;
    int64_t nBudget = 1 << 20;
    auto AddNew = [&](size_t i, size_t k) {
        if (!aRuns.empty() && aRuns.back().bNew && aRuns.back().nAt + aRuns.back().n == i) {
            aRuns.back().n += (uint32_t)k;
        } else {
            aRuns.push_back(TableRun{true, (uint32_t)i, 0, (uint32_t)k});
        }
    };
    size_t i = 0, j = 0;
    while (i < nN) {
        if (j < nO && N[i] == O[j]) {
            size_t k = 1;
            while (i + k < nN && j + k < nO && N[i + k] == O[j + k]) {
                k++;
            }
            aRuns.push_back(TableRun{false, (uint32_t)i, (uint32_t)j, (uint32_t)k});
            i += k;
            j += k;
            continue;
        }
        bool bFound = false;
        for (size_t d = 1; d <= kWindow && !bFound && nBudget > 0; d++) {
            for (size_t a = 0; a <= d && nBudget > 0; a++) {
                const size_t b = d - a;
                if (i + a >= nN || j + b >= nO) {
                    continue;
                }
                const size_t nWant = std::min(kAgree, std::min(nN - i - a, nO - j - b));
                size_t m = 0;
                while (m < nWant && N[i + a + m] == O[j + b + m]) {
                    m++;
                }
                nBudget -= (int64_t)m + 1;
                if (m == nWant) {
                    if (a) {
                        AddNew(i, a);
                    }
                    i += a;
                    j += b;
                    bFound = true;
                    break;
                }
            }
        }
        if (!bFound) {
            AddNew(i, 1);
            i++;
            j++;
        }
    }
}

void LogState::PutWriting(Bytes & out, uint32_t nId, const uint8_t * p, uint32_t n) {
    const std::vector<uint8_t> * pBase = nId < aBlobs.size() ? &aBlobs[nId] : nullptr;
    const size_t nWhole = 1 + VarSize(n) + n;
    if (pBase && !pBase->empty()) {
        // Runs of bytes that differ from the base, joined across equal stretches too short to pay
        // for a run of their own.
        constexpr size_t kJoin = 3;
        const uint8_t * b = pBase->data();
        const size_t nb = pBase->size();
        aSpans.clear();
        size_t nSize = 1 + VarSize(n);
        size_t i = NextDiff(p, n, b, nb, 0);
        size_t nPrev = 0;
        while (i < n && nSize < nWhole) {
            size_t e = i + 1;
            for (;;) {
                while (e < n && !SameAt(p, b, nb, e)) {
                    e++;
                }
                if (e >= n) {
                    break;
                }
                const size_t d = NextDiff(p, n, b, nb, e);
                if (d >= n || d - e > kJoin) {
                    break;
                }
                e = d + 1;
            }
            aSpans.emplace_back(i, e);
            nSize += VarSize(i - nPrev) + VarSize(e - i) + (e - i);
            nPrev = e;
            i = e < n ? NextDiff(p, n, b, nb, e) : n;
        }
        nSize += VarSize(aSpans.size());
        if (i >= n && nSize < nWhole) {
            out.U8(1);
            out.Var(n);
            out.Var(aSpans.size());
            nPrev = 0;
            for (const auto & s : aSpans) {
                out.Var(s.first - nPrev);
                out.Var(s.second - s.first);
                out.Raw(p + s.first, s.second - s.first);
                nPrev = s.second;
            }
            return;
        }
    }
    out.U8(0);
    out.Var(n);
    out.Raw(p, n);
}

bool LogState::Encode(const uint8_t * p, size_t n, Bytes * pOut) {
    // Checked whole first, so a payload not laid out as a delta changes nothing.
    {
        Reader r(p, n);
        r.U32();
        if (r.U8()) {
            const uint32_t k = r.U32();
            if ((uint64_t)k * 18 > n || !r.Raw((size_t)k * 18)) {
                return false;
            }
        }
        const uint32_t w = r.U32();
        for (uint32_t i = 0; i < w && !r.Bad(); i++) {
            r.U32();
            r.Raw(r.U32());
        }
        if (r.Bad() || !r.Done()) {
            return false;
        }
    }
    Reader r(p, n);
    Bytes & out = *pOut;
    out.U32(r.U32());
    const uint8_t nTable = r.U8();
    if (nTable != 0 && nTable != 1) {
        return false;
    }
    if (nTable) {
        GetTable(r, &aNew);
        EditRuns();
        tRuns.a.clear();
        tRuns.Var(aNew.size());
        tRuns.Var(aRuns.size());
        int64_t nEnd = 0;
        for (const TableRun & t : aRuns) {
            tRuns.Var(((uint64_t)t.n << 1) | (t.bNew ? 1 : 0));
            if (t.bNew) {
                for (uint32_t k = 0; k < t.n; k++) {
                    PutEntryVar(tRuns, aNew[t.nAt + k]);
                }
            } else {
                tRuns.Zz((int64_t)t.nFrom - nEnd);
                nEnd = (int64_t)t.nFrom + t.n;
            }
        }
        aMap.assign(aNew.size(), -1);
        if (tRuns.a.size() < 4 + aNew.size() * 18) {
            out.U8(2);
            out.Raw(tRuns.a.data(), tRuns.a.size());
            for (const TableRun & t : aRuns) {
                for (uint32_t k = 0; k < t.n; k++) {
                    const size_t at = t.nAt + k;
                    aMap[at] = t.bNew ? (at < aTable.size() ? (int64_t)at : -1) : (int64_t)(t.nFrom + k);
                }
            }
        } else {
            out.U8(1);
            PutTable(out, aNew);
            for (size_t k = 0; k < aNew.size() && k < aTable.size(); k++) {
                aMap[k] = (int64_t)k;
            }
        }
        Step();
    } else {
        out.U8(0);
    }
    const uint32_t w = r.U32();
    out.Var(w);
    int64_t nPrev = -1;
    for (uint32_t i = 0; i < w; i++) {
        const uint32_t nId = r.U32();
        const uint32_t nLen = r.U32();
        const uint8_t * b = r.Raw(nLen);
        out.Zz((int64_t)nId - nPrev - 1);
        nPrev = nId;
        PutWriting(out, nId, b, nLen);
        if (nId < aBlobs.size()) {
            aBlobs[nId].assign(b, b + nLen);
        }
    }
    return true;
}

bool LogState::Decode(const uint8_t * p, size_t n, Bytes * pOut) {
    Reader r(p, n);
    Bytes & out = *pOut;
    out.U32(r.U32());
    const uint8_t nTable = r.U8();
    if (nTable == 1 || nTable == 2) {
        if (nTable == 1) {
            if (!GetTable(r, &aNew)) {
                return false;
            }
            aMap.assign(aNew.size(), -1);
            for (size_t k = 0; k < aNew.size() && k < aTable.size(); k++) {
                aMap[k] = (int64_t)k;
            }
        } else {
            const uint64_t nObjects = r.Var();
            const uint64_t nRuns = r.Var();
            if (r.Bad() || nObjects > n * 8 + aTable.size()) {
                return false;
            }
            aNew.clear();
            aNew.reserve((size_t)nObjects);
            aMap.clear();
            aMap.reserve((size_t)nObjects);
            int64_t nEnd = 0;
            for (uint64_t t = 0; t < nRuns && !r.Bad(); t++) {
                const uint64_t h = r.Var();
                const uint64_t k = h >> 1;
                if (aNew.size() + k > nObjects) {
                    return false;
                }
                if (h & 1) {
                    for (uint64_t m = 0; m < k; m++) {
                        TableEntry e;
                        if (!GetEntryVar(r, &e)) {
                            return false;
                        }
                        aMap.push_back(aNew.size() < aTable.size() ? (int64_t)aNew.size() : -1);
                        aNew.push_back(e);
                    }
                } else {
                    const int64_t nFrom = nEnd + r.Zz();
                    if (nFrom < 0 || (uint64_t)nFrom + k > aTable.size()) {
                        return false;
                    }
                    for (uint64_t m = 0; m < k; m++) {
                        aMap.push_back(nFrom + (int64_t)m);
                        aNew.push_back(aTable[(size_t)(nFrom + (int64_t)m)]);
                    }
                    nEnd = nFrom + (int64_t)k;
                }
            }
            if (r.Bad() || aNew.size() != nObjects) {
                return false;
            }
        }
        Step();
        out.U8(1);
        PutTable(out, aTable);
    } else if (nTable == 0) {
        out.U8(0);
    } else {
        return false;
    }
    const uint64_t w = r.Var();
    if (r.Bad() || w > 0xFFFFFFFFu) {
        return false;
    }
    out.U32((uint32_t)w);
    int64_t nPrev = -1;
    std::vector<uint8_t> a;
    for (uint64_t i = 0; i < w; i++) {
        const int64_t nId = nPrev + 1 + r.Zz();
        const uint8_t nForm = r.U8();
        const uint64_t nLen = r.Var();
        if (r.Bad() || nId < 0 || nId > 0xFFFFFFFFll || nLen > 0xFFFFFFFFu) {
            return false;
        }
        nPrev = nId;
        out.U32((uint32_t)nId);
        out.U32((uint32_t)nLen);
        std::vector<uint8_t> * pBlob = (uint64_t)nId < aBlobs.size() ? &aBlobs[(size_t)nId] : nullptr;
        if (nForm == 0) {
            const uint8_t * b = r.Raw((size_t)nLen);
            if (!b) {
                return false;
            }
            out.Raw(b, (size_t)nLen);
            if (pBlob) {
                pBlob->assign(b, b + nLen);
            }
        } else if (nForm == 1) {
            if (!pBlob) {
                return false;
            }
            a = *pBlob;
            a.resize((size_t)nLen, 0);
            const uint64_t nRuns = r.Var();
            uint64_t at = 0;
            for (uint64_t k = 0; k < nRuns && !r.Bad(); k++) {
                at += r.Var();
                const uint64_t m = r.Var();
                const uint8_t * b = r.Raw((size_t)m);
                if (!b || at + m > nLen) {
                    return false;
                }
                memcpy(a.data() + at, b, (size_t)m);
                at += m;
            }
            if (r.Bad()) {
                return false;
            }
            out.Raw(a.data(), a.size());
            pBlob->swap(a);
        } else {
            return false;
        }
    }
    return !r.Bad() && r.Done();
}

// ---------- the header ----------

std::string LogHeader::Get(const std::string & sKey) const {
    for (const auto & kv : aConfig) {
        if (kv.first == sKey) {
            return kv.second;
        }
    }
    return std::string();
}

// ---------- the writer ----------

LogWriter::LogWriter() = default;

LogWriter::~LogWriter() {
    Close();
    delete m_pState;
}

bool LogWriter::Open(const std::string & sPath, const LogHeader & tHeader) {
    Close();
    m_pFile = fopen(sPath.c_str(), "wb");
    if (!m_pFile) {
        return false;
    }
    if (!m_pZstd) {
        m_pZstd = ZSTD_createCCtx();
    }
    ZSTD_CCtx * z = (ZSTD_CCtx *)m_pZstd;
    ZSTD_CCtx_reset(z, ZSTD_reset_session_and_parameters);
    ZSTD_CCtx_setParameter(z, ZSTD_c_compressionLevel, kZstdLevel);
    delete m_pState;
    m_pState = new LogState();
    m_aPending.clear();
    m_nRecordBytes = 0;
    Bytes b;
    b.Raw(kMagic, sizeof(kMagic));
    b.U32(kLogVersion);
    b.U32(tHeader.nVersion);
    b.U64(tHeader.nSchemaHash);
    b.U32((uint32_t)tHeader.aRecordNames.size());
    for (const std::string & s : tHeader.aRecordNames) {
        b.Str(s);
    }
    b.U32((uint32_t)tHeader.aConfig.size());
    for (const auto & kv : tHeader.aConfig) {
        b.Str(kv.first);
        b.Str(kv.second);
    }
    b.U32((uint32_t)tHeader.sSchemaDesc.size());
    b.Raw(tHeader.sSchemaDesc.data(), tHeader.sSchemaDesc.size());
    fwrite(b.a.data(), 1, b.a.size(), m_pFile);
    m_nSize = b.a.size();
    return true;
}

void LogWriter::Write(Tag eTag, const Bytes & tPayload) {
    Write(eTag, tPayload.a.data(), tPayload.a.size());
}

void LogWriter::Write(Tag eTag, const uint8_t * pPayload, size_t nPayload) {
    if (!m_pFile) {
        return;
    }
    const size_t nGiven = nPayload;
    if (eTag == Tag::Delta) {
        m_tDelta.a.clear();
        if (m_pState->Encode(pPayload, nPayload, &m_tDelta)) {
            pPayload = m_tDelta.a.data();
            nPayload = m_tDelta.a.size();
        } else {
            // Not laid out as a delta (no recorder writes one): left out rather than stored in a
            // form no reader takes.
            return;
        }
    } else if (eTag == Tag::FrameZero) {
        m_pState->FrameZero(pPayload, nPayload);
    } else if (eTag == Tag::Outside) {
        m_pState->Outside(pPayload, nPayload);
    }
    m_nRecordBytes += 5 + nGiven;
    uint8_t h[5] = {(uint8_t)eTag, (uint8_t)nPayload, (uint8_t)(nPayload >> 8), (uint8_t)(nPayload >> 16), (uint8_t)(nPayload >> 24)};
    m_aPending.insert(m_aPending.end(), h, h + 5);
    m_aPending.insert(m_aPending.end(), pPayload, pPayload + nPayload);
}

void LogWriter::Compress(bool bEnd) {
    ZSTD_CCtx * z = (ZSTD_CCtx *)m_pZstd;
    ZSTD_inBuffer in = {m_aPending.data(), m_aPending.size(), 0};
    if (m_aOut.size() < ZSTD_CStreamOutSize()) {
        m_aOut.resize(ZSTD_CStreamOutSize());
    }
    for (;;) {
        ZSTD_outBuffer out = {m_aOut.data(), m_aOut.size(), 0};
        const size_t nLeft = ZSTD_compressStream2(z, &out, &in, bEnd ? ZSTD_e_end : ZSTD_e_flush);
        if (out.pos) {
            fwrite(m_aOut.data(), 1, out.pos, m_pFile);
            m_nSize += out.pos;
        }
        if (ZSTD_isError(nLeft) || (nLeft == 0 && in.pos == in.size)) {
            break;
        }
    }
    m_aPending.clear();
}

void LogWriter::Flush() {
    if (m_pFile) {
        Compress(false);
        fflush(m_pFile);
    }
}

void LogWriter::Close() {
    if (m_pFile) {
        Write(Tag::End, Bytes());
        CloseCut();
    }
    if (m_pZstd) {
        ZSTD_freeCCtx((ZSTD_CCtx *)m_pZstd);
        m_pZstd = nullptr;
    }
}

void LogWriter::CloseCut() {
    if (m_pFile) {
        Compress(true);
        fclose(m_pFile);
        m_pFile = nullptr;
    }
}

// ---------- the reader ----------

namespace {
// The records of a log, from its bytes after the header, as format 4 lays them out.
class RecordSink {
public:
    RecordSink(uint32_t nFormat, std::vector<LogRecord> * p) : m_nFormat(nFormat), m_pRecords(p) {}
    // Takes the whole records at the front of the bytes; false once the end record is read or a
    // record does not decode (sError).
    bool Take(std::vector<uint8_t> & a, size_t * pAt) {
        for (;;) {
            const size_t nHave = a.size() - *pAt;
            if (nHave < 5) {
                return true;
            }
            const uint8_t * h = a.data() + *pAt;
            const uint32_t nLen = (uint32_t)h[1] | (uint32_t)h[2] << 8 | (uint32_t)h[3] << 16 | (uint32_t)h[4] << 24;
            if (nHave - 5 < nLen) {
                return true;
            }
            const Tag eTag = (Tag)h[0];
            const uint8_t * p = h + 5;
            *pAt += 5 + (size_t)nLen;
            m_nWhole += 5 + (uint64_t)nLen;
            if (eTag == Tag::End) {
                bEnd = true;
                return false;
            }
            LogRecord rec;
            rec.eTag = eTag;
            if (m_nFormat >= 5 && eTag == Tag::Delta) {
                m_tOut.a.clear();
                if (!m_tState.Decode(p, nLen, &m_tOut)) {
                    sError = "record " + std::to_string(m_pRecords->size()) + " (a delta) does not decode against the state before it";
                    return false;
                }
                rec.aPayload.swap(m_tOut.a);
            } else {
                rec.aPayload.assign(p, p + nLen);
                if (m_nFormat >= 5 && eTag == Tag::FrameZero) {
                    m_tState.FrameZero(p, nLen);
                } else if (m_nFormat >= 5 && eTag == Tag::Outside) {
                    m_tState.Outside(p, nLen);
                }
            }
            m_pRecords->push_back(std::move(rec));
        }
    }
    bool bEnd = false;
    std::string sError;
    uint64_t Whole() const { return m_nWhole; }

private:
    uint32_t m_nFormat;
    std::vector<LogRecord> * m_pRecords;
    LogState m_tState;
    Bytes m_tOut;
    uint64_t m_nWhole = 0;
};
}  // namespace

// Reads the file as it goes, a record at a time: a log is held once, as its records, never also as
// one buffer of the whole file (a long game's log is gigabytes, more than a 32-bit test can hold
// twice).
bool ReadLog(const std::string & sPath, LogHeader * pHeader, std::vector<LogRecord> * pRecords, std::string * psError) {
    FILE * f = fopen(sPath.c_str(), "rb");
    if (!f) {
        *psError = "cannot open " + sPath;
        return false;
    }
    FileReader r(f);
    uint8_t aMagic[sizeof(kMagic)];
    if (!r.Raw(aMagic, sizeof(aMagic)) || memcmp(aMagic, kMagic, sizeof(kMagic)) != 0) {
        fclose(f);
        *psError = sPath + " is not a replay log";
        return false;
    }
    const uint32_t nFormat = r.U32();
    if (nFormat < kLogVersionOldest || nFormat > kLogVersion) {
        fclose(f);
        *psError = sPath + ": unknown log version";
        return false;
    }
    pHeader->nFormat = nFormat;
    pHeader->nVersion = nFormat >= 5 ? r.U32() : nFormat;
    pHeader->nSchemaHash = r.U64();
    pHeader->bTruncated = false;
    pHeader->sTruncated.clear();
    const uint32_t nNames = r.U32();
    for (uint32_t i = 0; i < nNames && !r.Bad(); i++) {
        pHeader->aRecordNames.push_back(r.Str());
    }
    const uint32_t nPairs = r.U32();
    for (uint32_t i = 0; i < nPairs && !r.Bad(); i++) {
        std::string k = r.Str();
        pHeader->aConfig.emplace_back(k, r.Str());
    }
    if (nFormat >= 4) {
        const uint32_t nDesc = r.U32();
        std::string sDesc(nDesc, '\0');
        pHeader->sSchemaDesc = r.Raw(sDesc.data(), nDesc) ? sDesc : std::string();
    }
    if (r.Bad() || (nFormat >= 5 && (pHeader->nVersion < kLogVersionOldest || pHeader->nVersion > kLogVersion))) {
        fclose(f);
        *psError = sPath + (r.Bad() ? ": the header is cut short" : ": unknown records version");
        return false;
    }
    const uint64_t nHeader = r.At();
    RecordSink tSink(nFormat, pRecords);
    std::vector<uint8_t> a;   // record bytes not yet taken
    size_t nAt = 0;
    uint64_t nFile = nHeader;  // file bytes read
    bool bStreamOpen = false;  // format 5: the compressed stream stops inside a frame
    bool bOk = true;
    if (nFormat < 5) {
        std::vector<uint8_t> aIn(1 << 20);
        for (;;) {
            const size_t n = fread(aIn.data(), 1, aIn.size(), f);
            if (!n) {
                break;
            }
            nFile += n;
            a.insert(a.end(), aIn.data(), aIn.data() + n);
            if (!tSink.Take(a, &nAt)) {
                break;
            }
            if (nAt > (1u << 22)) {
                a.erase(a.begin(), a.begin() + (ptrdiff_t)nAt);
                nAt = 0;
            }
        }
    } else {
        ZSTD_DCtx * z = ZSTD_createDCtx();
        std::vector<uint8_t> aIn(ZSTD_DStreamInSize());
        const size_t nOutStep = ZSTD_DStreamOutSize();
        size_t nHint = 1;
        bool bTaking = true;
        while (bTaking) {
            const size_t n = fread(aIn.data(), 1, aIn.size(), f);
            if (!n) {
                break;
            }
            nFile += n;
            ZSTD_inBuffer in = {aIn.data(), n, 0};
            for (;;) {
                const size_t nFrom = a.size();
                a.resize(nFrom + nOutStep);
                ZSTD_outBuffer out = {a.data() + nFrom, nOutStep, 0};
                nHint = ZSTD_decompressStream(z, &out, &in);
                a.resize(nFrom + out.pos);
                if (ZSTD_isError(nHint)) {
                    tSink.sError = std::string("the compressed records are damaged (") + ZSTD_getErrorName(nHint) + ")";
                    bTaking = false;
                    break;
                }
                if (!tSink.Take(a, &nAt)) {
                    bTaking = false;
                    break;
                }
                if (nAt > (1u << 22)) {
                    a.erase(a.begin(), a.begin() + (ptrdiff_t)nAt);
                    nAt = 0;
                }
                if (out.pos < nOutStep && in.pos == in.size) {
                    break;
                }
            }
        }
        bStreamOpen = !tSink.bEnd && nHint != 0;
        ZSTD_freeDCtx(z);
    }
    // What the file holds past the records taken.
    while (!tSink.bEnd && tSink.sError.empty()) {
        uint8_t buf[65536];
        const size_t n = fread(buf, 1, sizeof(buf), f);
        if (!n) {
            break;
        }
        nFile += n;
    }
    fclose(f);
    if (!tSink.sError.empty()) {
        *psError = sPath + ": " + tSink.sError;
        bOk = false;
    } else if (!tSink.bEnd) {
        pHeader->bTruncated = true;
        const size_t nPart = a.size() - nAt;
        if (nFormat < 5) {
            const uint64_t nWhole = nHeader + tSink.Whole();
            pHeader->sTruncated = "no end record: " + std::to_string(pRecords->size()) + " whole records to byte " + std::to_string(nWhole);
            if (nWhole < nFile) {
                pHeader->sTruncated += ", then " + std::to_string(nFile - nWhole) + " bytes of a record cut short (left out)";
            }
        } else {
            pHeader->sTruncated = "no end record: " + std::to_string(pRecords->size()) + " whole records (" + std::to_string(tSink.Whole()) +
                " bytes of records)";
            if (nPart) {
                pHeader->sTruncated += ", then " + std::to_string(nPart) + " bytes of a record cut short (left out)";
            }
            if (bStreamOpen) {
                pHeader->sTruncated += ", the compressed stream cut short at byte " + std::to_string(nFile);
            }
        }
    }
    return bOk;
}

// ---------- converting ----------

bool ConvertLog(const std::string & sFrom, const std::string & sTo, std::string * psReport, std::string * psError) {
    const auto t0 = std::chrono::steady_clock::now();
    LogHeader h;
    std::vector<LogRecord> a;
    if (!ReadLog(sFrom, &h, &a, psError)) {
        return false;
    }
    const auto t1 = std::chrono::steady_clock::now();
    LogWriter w;
    if (!w.Open(sTo, h)) {
        *psError = "cannot write " + sTo;
        return false;
    }
    size_t nDeltas = 0;
    for (const LogRecord & rec : a) {
        w.Write(rec.eTag, rec.aPayload.data(), rec.aPayload.size());
        if (rec.eTag == Tag::Delta) {
            w.Flush();
            nDeltas++;
        }
    }
    const uint64_t nRecordBytes = w.RecordBytes();
    if (h.bTruncated) {
        w.CloseCut();
    } else {
        w.Close();
    }
    const auto t2 = std::chrono::steady_clock::now();
    LogHeader g;
    std::vector<LogRecord> b;
    if (!ReadLog(sTo, &g, &b, psError)) {
        *psError = "the converted log does not read: " + *psError;
        return false;
    }
    const auto t3 = std::chrono::steady_clock::now();
    std::string sDiff;
    if (g.nVersion != h.nVersion || g.nFormat != kLogVersion || g.nSchemaHash != h.nSchemaHash || g.aRecordNames != h.aRecordNames ||
        g.aConfig != h.aConfig || g.sSchemaDesc != h.sSchemaDesc || g.bTruncated != h.bTruncated) {
        sDiff = "the headers differ";
    } else if (a.size() != b.size()) {
        sDiff = std::to_string(a.size()) + " records, read back " + std::to_string(b.size());
    } else {
        for (size_t i = 0; i < a.size(); i++) {
            if (a[i].eTag != b[i].eTag || a[i].aPayload != b[i].aPayload) {
                sDiff = "record " + std::to_string(i) + " (tag " + std::to_string((int)a[i].eTag) + ") differs";
                break;
            }
        }
    }
    if (!sDiff.empty()) {
        *psError = sTo + ": read back, " + sDiff;
        return false;
    }
    auto Ms = [](std::chrono::steady_clock::duration d) {
        return std::to_string((long long)std::chrono::duration_cast<std::chrono::milliseconds>(d).count());
    };
    long long nFrom = 0;
    if (FILE * f = fopen(sFrom.c_str(), "rb")) {
        uint8_t buf[65536];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
            nFrom += (long long)n;
        }
        fclose(f);
    }
    char sz[512];
    snprintf(sz, sizeof(sz),
        "%s: format %u (records version %u) %lld bytes -> %s: format %u %llu bytes (%.1fx smaller); %zu records (%zu deltas, %llu bytes as "
        "format 4 lays them out) read back identical%s; read %s ms, write %s ms, read back %s ms\n",
        sFrom.c_str(), h.nFormat, h.nVersion, nFrom, sTo.c_str(), g.nFormat, (unsigned long long)w.Size(),
        w.Size() ? (double)nFrom / (double)w.Size() : 0.0, a.size(), nDeltas, (unsigned long long)nRecordBytes,
        h.bTruncated ? ", cut short as the original" : "", Ms(t1 - t0).c_str(), Ms(t2 - t1).c_str(), Ms(t3 - t2).c_str());
    *psReport = sz;
    return true;
}

}  // namespace Replay
