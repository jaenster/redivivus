// Redivivus' own code, not recovered from any Blizzard binary.
//
// The replay log (ReplayLog.h).
#include "Redivivus/Replay/ReplayLog.h"

#include <string.h>

namespace Replay {

namespace {
const char kMagic[8] = {'D', '2', 'R', 'P', 'L', 'A', 'Y', 0};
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

bool ReadLog(const std::string & sPath, LogHeader * pHeader, std::vector<LogRecord> * pRecords, std::string * psError) {
    FILE * f = fopen(sPath.c_str(), "rb");
    if (!f) {
        *psError = "cannot open " + sPath;
        return false;
    }
    std::vector<uint8_t> a;
    uint8_t buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        a.insert(a.end(), buf, buf + n);
    }
    fclose(f);
    Reader r(a);
    const uint8_t * pMagic = r.Raw(sizeof(kMagic));
    if (!pMagic || memcmp(pMagic, kMagic, sizeof(kMagic)) != 0) {
        *psError = sPath + " is not a replay log";
        return false;
    }
    const uint32_t nVersion = r.U32();
    if (nVersion < kLogVersionOldest || nVersion > kLogVersion) {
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
        const uint8_t * p = r.Raw(nDesc);
        pHeader->sSchemaDesc = p ? std::string((const char *)p, nDesc) : std::string();
    }
    if (r.Bad()) {
        *psError = sPath + ": the header is cut short";
        return false;
    }
    bool bEnd = false;
    size_t nWhole = r.At();  // the end of the last whole record
    while (!r.Done() && !r.Bad()) {
        LogRecord rec;
        rec.eTag = (Tag)r.U8();
        const uint32_t nLen = r.U32();
        const uint8_t * p = r.Raw(nLen);
        if (!p) {
            break;
        }
        nWhole = r.At();
        rec.aPayload.assign(p, p + nLen);
        if (rec.eTag == Tag::End) {
            bEnd = true;
            break;
        }
        pRecords->push_back(std::move(rec));
    }
    if (!bEnd) {
        pHeader->bTruncated = true;
        pHeader->sTruncated = "no end record: " + std::to_string(pRecords->size()) + " whole records to byte " + std::to_string(nWhole);
        if (nWhole < a.size()) {
            pHeader->sTruncated += ", then " + std::to_string(a.size() - nWhole) + " bytes of a record cut short (left out)";
        }
    }
    return true;
}

}  // namespace Replay
