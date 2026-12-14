// Redivivus' own code, not recovered from any Blizzard binary.
//
// Recording and replaying a game (ReplaySession.h).
#include "Redivivus/Replay/ReplaySession.h"

#include <stdio.h>
#include <string.h>

#include "Redivivus/Replay/ReplayClock.h"

namespace Replay {

namespace {

void PutTable(Bytes & b, const std::vector<Object> & a) {
    b.U32((uint32_t)a.size());
    for (const Object & o : a) {
        b.U16(o.nRecord);
        b.U32(o.nCount);
        b.U32(o.nCapacity);
        b.U32(o.nParent);
        b.U32(o.nParentOffset);
    }
}

void GetTable(Reader & r, std::vector<Object> * pa) {
    const uint32_t n = r.U32();
    pa->clear();
    pa->resize(n);
    for (uint32_t i = 0; i < n && !r.Bad(); i++) {
        Object & o = (*pa)[i];
        o.nRecord = r.U16();
        o.nCount = r.U32();
        o.nCapacity = r.U32();
        o.nParent = r.U32();
        o.nParentOffset = r.U32();
    }
}

bool SameTable(const std::vector<Object> & a, const std::vector<Object> & b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); i++) {
        if (a[i].nRecord != b[i].nRecord || a[i].nCount != b[i].nCount || a[i].nCapacity != b[i].nCapacity ||
            a[i].nParent != b[i].nParent || a[i].nParentOffset != b[i].nParentOffset) {
            return false;
        }
    }
    return true;
}

}  // namespace

LogHeader MakeHeader(const std::vector<std::pair<std::string, std::string>> & aConfig) {
    const Schema & S = GeneratedSchema();
    LogHeader h;
    h.nSchemaHash = S.nHash;
    for (uint32_t i = 0; i < S.nRecords; i++) {
        h.aRecordNames.push_back(S.pRecords[i].szName);
    }
    h.aConfig = aConfig;
    return h;
}

// ---------- Recorder ----------

bool Recorder::Open(const std::string & sPath, const std::vector<std::pair<std::string, std::string>> & aConfig) {
    if (!m_tLog.Open(sPath, MakeHeader(aConfig))) {
        return false;
    }
    return true;
}

void Recorder::WriteShared(bool bAll) {
    std::vector<size_t> aChanged;
    m_aSharedLast.resize(m_aShared.size());
    for (size_t i = 0; i < m_aShared.size(); i++) {
        const SharedGlobal & g = m_aShared[i];
        std::vector<uint8_t> & a = m_aSharedLast[i];
        if (bAll || a.size() != g.nSize || memcmp(a.data(), g.pAddr, g.nSize)) {
            a.assign((const uint8_t *)g.pAddr, (const uint8_t *)g.pAddr + g.nSize);
            aChanged.push_back(i);
        }
    }
    if (aChanged.empty()) {
        return;
    }
    Bytes s;
    s.U32((uint32_t)aChanged.size());
    for (size_t i : aChanged) {
        s.Str(m_aShared[i].sName);
        s.U32(m_aShared[i].nSize);
        s.Raw(m_aSharedLast[i].data(), m_aSharedLast[i].size());
    }
    m_tLog.Write(Tag::Shared, s);
}

void Recorder::ClockRead(uint32_t nClock, uint64_t nValue) {
    Bytes c;
    c.U8((uint8_t)nClock);
    c.U64(nValue);
    m_tLog.Write(Tag::Clock, c);
}

void Recorder::FrameZero(const void * pGame, uint32_t nGameFrame, const std::vector<SharedGlobal> & aShared) {
    m_aShared = aShared;
    WriteShared(true);
    m_tPrev = Take(GeneratedSchema(), pGame);
    Bytes b;
    b.U32(nGameFrame);
    PutTable(b, m_tPrev.aObjects);
    for (const std::vector<uint8_t> & a : m_tPrev.aBlobs) {
        b.U32((uint32_t)a.size());
        b.Raw(a.data(), a.size());
    }
    m_tLog.Write(Tag::FrameZero, b);
    if (!bCaptureClock) {
        return;
    }
    m_bClock = true;
    Clock::StartRecording([this](uint32_t nClock, uint64_t nValue) { ClockRead(nClock, nValue); });
}

void Recorder::BeginFrame(uint32_t nGameFrame) {
    WriteShared(false);
    Bytes b;
    b.U32(nGameFrame);
    m_tLog.Write(Tag::Tick, b);
}

void Recorder::Packet(uint32_t nClientId, const uint8_t * pBuffer, uint32_t nSize, uint8_t nForm) {
    WriteShared(false);
    Bytes b;
    b.U32(nClientId);
    b.U32(nSize);
    b.Raw(pBuffer, kPacketBufferSize);
    if (nForm) {
        b.U8(nForm);
    }
    m_tLog.Write(Tag::PacketIn, b);
}

void Recorder::FileRead(const std::string & sName, const void * p, uint32_t n) {
    Bytes b;
    b.Str(sName);
    b.U32(n);
    b.Raw(p, n);
    m_tLog.Write(Tag::FileRead, b);
}

void Recorder::FileWrite(const std::string & sName, const void * p, uint32_t n) {
    Bytes b;
    b.Str(sName);
    b.U32(n);
    b.Raw(p, n);
    m_tLog.Write(Tag::FileWrite, b);
}

void Recorder::Outgoing(uint32_t nClientId, const std::vector<uint8_t> & aBytes) {
    if (aBytes.empty()) {
        return;
    }
    Bytes b;
    b.U32(nClientId);
    b.U32((uint32_t)aBytes.size());
    b.Raw(aBytes.data(), aBytes.size());
    m_tLog.Write(Tag::PacketOut, b);
}

void Recorder::EndFrame(const void * pGame, uint32_t nGameFrame) {
    const Schema & S = GeneratedSchema();
    Snapshot s = Take(S, pGame);
    Bytes b;
    b.U32(nGameFrame);
    const bool bTable = !SameTable(s.aObjects, m_tPrev.aObjects);
    b.U8(bTable ? 1 : 0);
    if (bTable) {
        PutTable(b, s.aObjects);
    }
    std::vector<uint32_t> aChanged;
    for (size_t i = 0; i < s.aObjects.size(); i++) {
        const Object & o = s.aObjects[i];
        const bool bAlways = o.nRecord != kBytesRecord && (S.pRecords[o.nRecord].nFlags & kRecordAlways);
        if (bAlways || bTable || i >= m_tPrev.aBlobs.size() || s.aBlobs[i] != m_tPrev.aBlobs[i]) {
            aChanged.push_back((uint32_t)i);
        }
    }
    b.U32((uint32_t)aChanged.size());
    for (uint32_t i : aChanged) {
        b.U32(i);
        b.U32((uint32_t)s.aBlobs[i].size());
        b.Raw(s.aBlobs[i].data(), s.aBlobs[i].size());
    }
    m_tLog.Write(Tag::Delta, b);
    m_tLog.Flush();
    m_tPrev = std::move(s);
    m_nFrames++;
}

Recorder::~Recorder() {
    End();
}

void Recorder::StopClock() {
    if (m_bClock) {
        Clock::Stop();
        m_bClock = false;
    }
}

void Recorder::End() {
    StopClock();
    m_tLog.Close();
}

// ---------- Player ----------

Player::~Player() {
    StopClock();
}

void Player::StopClock() {
    if (m_bClock) {
        Clock::Stop();
        m_bClock = false;
    }
}

std::string FrameResult::Report(uint32_t nMax) const {
    std::string s = FormatReport(tState, nGameFrame, nMax) + sPacketReport;
    char sz[128];
    if (nClockMismatches || nClockLeft) {
        snprintf(sz, sizeof(sz), "frame %u: error: clock reads out of order %u, logged reads not made %u\n", nGameFrame, nClockMismatches,
            nClockLeft);
        s += sz;
        if (!sClockFirst.empty()) {
            s += "frame " + std::to_string(nGameFrame) + ": error: " + sClockFirst + "\n";
        }
    }
    return s;
}

bool Player::Open(const std::string & sPath, std::string * psError) {
    if (!ReadLog(sPath, &m_tHeader, &m_aRecords, psError)) {
        return false;
    }
    if (m_tHeader.nSchemaHash != GeneratedSchema().nHash) {
        *psError = sPath + ": recorded with another schema (regenerate or replay with the build that recorded it)";
        return false;
    }
    std::string sWidth;
    if (NeedsWidening(m_tHeader, &sWidth)) {
        if (!Widen(GeneratedSchema(), m_aRecords, &m_tWidth, &sWidth)) {
            *psError = sPath + ": " + sWidth;
            return false;
        }
        m_bWidened = true;
    } else if (!sWidth.empty()) {
        *psError = sPath + ": " + sWidth;
        return false;
    }
    for (m_nAt = 0; m_nAt < m_aRecords.size(); m_nAt++) {
        const LogRecord & rec = m_aRecords[m_nAt];
        Reader r(rec.aPayload);
        if (rec.eTag == Tag::Shared) {
            const uint32_t n = r.U32();
            for (uint32_t i = 0; i < n && !r.Bad(); i++) {
                std::string sName = r.Str();
                const uint32_t nSize = r.U32();
                const uint8_t * p = r.Raw(nSize);
                m_aShared.emplace_back(sName, p ? std::vector<uint8_t>(p, p + nSize) : std::vector<uint8_t>());
            }
        } else if (rec.eTag == Tag::FrameZero) {
            m_nFrameZeroGameFrame = r.U32();
            GetTable(r, &m_aObjects);
            m_aBlobs.resize(m_aObjects.size());
            for (auto & a : m_aBlobs) {
                const uint32_t n = r.U32();
                const uint8_t * p = r.Raw(n);
                a.assign(p, p + (p ? n : 0));
            }
            m_nAt++;
            return !r.Bad() || (*psError = sPath + ": bad frame zero", false);
        }
    }
    *psError = sPath + ": no frame zero";
    return false;
}

void Player::RestoreShared(const std::vector<SharedGlobal> & aShared) {
    for (const SharedGlobal & g : aShared) {
        for (const auto & kv : m_aShared) {
            if (kv.first == g.sName && kv.second.size() == g.nSize) {
                memcpy(g.pAddr, kv.second.data(), g.nSize);
            }
        }
    }
}

uint32_t Player::SetShared(const SharedValues & aValues, const std::vector<SharedGlobal> & aShared) {
    uint32_t nDiffer = 0;
    for (const SharedGlobal & g : aShared) {
        for (const auto & kv : aValues) {
            if (kv.first == g.sName && kv.second.size() == g.nSize) {
                if (memcmp(g.pAddr, kv.second.data(), g.nSize)) {
                    memcpy(g.pAddr, kv.second.data(), g.nSize);
                    nDiffer++;
                }
            }
        }
    }
    return nDiffer;
}

FrameResult Player::FrameZero(const void * pGame, bool bResync) {
    WalkOptions w;
    w.bPaths = true;
    const Snapshot s = Take(GeneratedSchema(), pGame, w);
    CompareOptions o = tOptions;
    o.bResync = bResync;
    FrameResult r;
    r.nGameFrame = m_nFrameZeroGameFrame;
    r.tState = Compare(GeneratedSchema(), m_aObjects, m_aBlobs, s, o);
    return r;
}

bool Player::NextFrame(FrameInputs * pInputs) {
    pInputs->aPackets.clear();
    pInputs->aShared.clear();
    SharedValues aShared;
    m_aExpectedOut.clear();
    m_aClock.clear();
    m_nClockMismatches = 0;
    m_pDelta = nullptr;
    bool bTick = false;
    for (; m_nAt < m_aRecords.size(); m_nAt++) {
        const LogRecord & rec = m_aRecords[m_nAt];
        Reader r(rec.aPayload);
        switch (rec.eTag) {
        case Tag::Tick:
            if (bTick) {
                return false;  // a tick without a delta: cut short
            }
            bTick = true;
            m_nFrame = pInputs->nGameFrame = r.U32();
            pInputs->aShared = std::move(aShared);
            aShared.clear();
            break;
        case Tag::Shared: {
            const uint32_t n = r.U32();
            for (uint32_t i = 0; i < n && !r.Bad(); i++) {
                std::string sName = r.Str();
                const uint32_t nSize = r.U32();
                const uint8_t * p = r.Raw(nSize);
                aShared.emplace_back(sName, p ? std::vector<uint8_t>(p, p + nSize) : std::vector<uint8_t>());
            }
            break;
        }
        case Tag::PacketIn: {
            PacketIn p;
            p.aShared = std::move(aShared);
            aShared.clear();
            p.nClientId = r.U32();
            p.nSize = r.U32();
            const uint8_t * b = r.Raw(kPacketBufferSize);
            if (b) {
                memcpy(p.aBuffer, b, kPacketBufferSize);
            }
            p.nForm = r.Done() ? 0 : r.U8();
            pInputs->aPackets.push_back(p);
            break;
        }
        case Tag::Clock: {
            const uint32_t nClock = r.U8();
            m_aClock.emplace_back(nClock, r.U64());
            break;
        }
        case Tag::PacketOut: {
            PacketOut p;
            p.nClientId = r.U32();
            const uint32_t n = r.U32();
            const uint8_t * b = r.Raw(n);
            if (b) {
                p.aBytes.assign(b, b + n);
            }
            m_aExpectedOut.push_back(std::move(p));
            break;
        }
        case Tag::Delta:
            m_pDelta = &rec;
            m_nAt++;
            m_bClock = true;
            m_sClockFirst.clear();
            Clock::StartServing(&m_aClock, &m_nClockMismatches, &m_sClockFirst);
            return bTick;
        default:
            break;
        }
    }
    return false;
}

FrameResult Player::EndFrame(const void * pGame, const std::vector<PacketOut> & aOutgoing, bool bResync) {
    StopClock();
    FrameResult res;
    res.nGameFrame = m_nFrame;
    res.nClockMismatches = m_nClockMismatches;
    res.nClockLeft = (uint32_t)m_aClock.size();
    res.sClockFirst = m_sClockFirst;
    if (m_pDelta) {
        Reader r(m_pDelta->aPayload);
        r.U32();
        if (r.U8()) {
            GetTable(r, &m_aObjects);
            m_aBlobs.resize(m_aObjects.size());
        }
        const uint32_t n = r.U32();
        for (uint32_t i = 0; i < n && !r.Bad(); i++) {
            const uint32_t nId = r.U32();
            const uint32_t nLen = r.U32();
            const uint8_t * p = r.Raw(nLen);
            if (p && nId < m_aBlobs.size()) {
                m_aBlobs[nId].assign(p, p + nLen);
            }
        }
    }
    WalkOptions w;
    w.bPaths = true;
    const Snapshot s = Take(GeneratedSchema(), pGame, w);
    CompareOptions o = tOptions;
    o.bResync = bResync;
    res.tState = Compare(GeneratedSchema(), m_aObjects, m_aBlobs, s, o);
    // Outgoing packets, in order.
    char sz[200];
    const size_t nOut = aOutgoing.size() > m_aExpectedOut.size() ? aOutgoing.size() : m_aExpectedOut.size();
    for (size_t i = 0; i < nOut; i++) {
        const PacketOut * a = i < m_aExpectedOut.size() ? &m_aExpectedOut[i] : nullptr;
        const PacketOut * b = i < aOutgoing.size() ? &aOutgoing[i] : nullptr;
        if (a && b && a->nClientId == b->nClientId && a->aBytes == b->aBytes) {
            continue;
        }
        res.nPacketMismatches++;
        if (!a || !b) {
            snprintf(sz, sizeof(sz), "frame %u: error: outgoing batch %zu: %s\n", m_nFrame, i, a ? "recorded, not sent" : "sent, not recorded");
        } else {
            size_t k = 0;
            while (k < a->aBytes.size() && k < b->aBytes.size() && a->aBytes[k] == b->aBytes[k]) {
                k++;
            }
            snprintf(sz, sizeof(sz), "frame %u: error: outgoing batch %zu to client %u: differs at byte %zu (recorded %zu bytes, sent %zu)\n",
                m_nFrame, i, b->nClientId, k, a->aBytes.size(), b->aBytes.size());
        }
        res.sPacketReport += sz;
    }
    return res;
}

}  // namespace Replay
