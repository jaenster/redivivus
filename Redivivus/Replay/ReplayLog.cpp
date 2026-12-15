// Redivivus' own code, not recovered from any Blizzard binary.
//
// The replay log (ReplayLog.h).
#include "Redivivus/Replay/ReplayLog.h"

#include <string.h>

namespace Replay {

namespace {
const char kMagic[8] = {'D', '2', 'R', 'P', 'L', 'A', 'Y', 0};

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
}

std::string LogHeader::Get(const std::string & sKey) const {
    for (const auto & kv : aConfig) {
        if (kv.first == sKey) {
            return kv.second;
        }
    }
    return std::string();
}

bool LogWriter::Open(const std::string & sPath, const LogHeader & tHeader) {
    Close();
    m_pFile = fopen(sPath.c_str(), "wb");
    if (!m_pFile) {
        return false;
    }
    Bytes b;
    b.Raw(kMagic, sizeof(kMagic));
    b.U32(kLogVersion);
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
    if (!m_pFile) {
        return;
    }
    Bytes h;
    h.U8((uint8_t)eTag);
    h.U32((uint32_t)tPayload.a.size());
    fwrite(h.a.data(), 1, h.a.size(), m_pFile);
    fwrite(tPayload.a.data(), 1, tPayload.a.size(), m_pFile);
    m_nSize += h.a.size() + tPayload.a.size();
}

void LogWriter::Flush() {
    if (m_pFile) {
        fflush(m_pFile);
    }
}

void LogWriter::Close() {
    if (m_pFile) {
        Write(Tag::End, Bytes());
        fclose(m_pFile);
        m_pFile = nullptr;
    }
}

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
    const uint32_t nVersion = r.U32();
    if (nVersion < kLogVersionOldest || nVersion > kLogVersion) {
        fclose(f);
        *psError = sPath + ": unknown log version";
        return false;
    }
    pHeader->nVersion = nVersion;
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
    if (nVersion >= 4) {
        const uint32_t nDesc = r.U32();
        std::string sDesc(nDesc, '\0');
        pHeader->sSchemaDesc = r.Raw(sDesc.data(), nDesc) ? sDesc : std::string();
    }
    if (r.Bad()) {
        fclose(f);
        *psError = sPath + ": the header is cut short";
        return false;
    }
    bool bEnd = false;
    uint64_t nWhole = r.At();  // the end of the last whole record
    for (;;) {
        uint8_t aHead[5];
        const size_t nHead = fread(aHead, 1, sizeof(aHead), f);
        if (nHead < sizeof(aHead)) {
            r.Skip(nHead);
            break;
        }
        LogRecord rec;
        rec.eTag = (Tag)aHead[0];
        const uint32_t nLen = (uint32_t)aHead[1] | (uint32_t)aHead[2] << 8 | (uint32_t)aHead[3] << 16 | (uint32_t)aHead[4] << 24;
        r.Skip(sizeof(aHead));
        rec.aPayload.resize(nLen);
        if (!r.Raw(rec.aPayload.data(), nLen)) {
            break;
        }
        nWhole = r.At();
        if (rec.eTag == Tag::End) {
            bEnd = true;
            break;
        }
        pRecords->push_back(std::move(rec));
    }
    fclose(f);
    if (!bEnd) {
        pHeader->bTruncated = true;
        pHeader->sTruncated = "no end record: " + std::to_string(pRecords->size()) + " whole records to byte " + std::to_string(nWhole);
        if (nWhole < r.At()) {
            pHeader->sTruncated += ", then " + std::to_string(r.At() - nWhole) + " bytes of a record cut short (left out)";
        }
    }
    return true;
}

}  // namespace Replay
