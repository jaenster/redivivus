// Redivivus' own code, not recovered from any Blizzard binary.
//
// Recording and replaying a game (ReplaySession.h).
#include "Redivivus/Replay/ReplaySession.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <tuple>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#endif

#include "Redivivus/Replay/ReplayClock.h"
#include "Redivivus/Replay/ReplayHost.h"
#include "Redivivus/Replay/ReplaySchema.h"
#include "Redivivus/Replay/ReplaySchemaDesc.h"
#include "Redivivus/Replay/ReplayUnwritten.h"

namespace Replay {

namespace Unwritten {
Hook * gppfnSlot = nullptr;
}  // namespace Unwritten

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

void ReadOutside(Reader & r, OutsideWrites * pa) {
    const uint32_t n = r.U32();
    for (uint32_t i = 0; i < n && !r.Bad(); i++) {
        const uint32_t nId = r.U32();
        const uint32_t nLen = r.U32();
        const uint8_t * p = r.Raw(nLen);
        if (p) {
            pa->emplace_back(nId, std::vector<uint8_t>(p, p + nLen));
        }
    }
}

void Append(OutsideWrites * pa, OutsideWrites && b) {
    for (auto & x : b) {
        pa->push_back(std::move(x));
    }
}

// What makes a window the same one in another walk: where its rows are and how they lie.
using WindowKey = std::tuple<uintptr_t, uintptr_t, uint32_t, uint32_t, uint32_t>;
WindowKey KeyOf(const Object & o) {
    return WindowKey(o.nAddr, o.nRowStarts, o.nCount, o.nRowLen, o.nElemSize);
}

void PointCursor(const Object & o) {
    gtWalkCursor = WalkCursor{"<outside window>", "rows", o.nAddr};
}

// The recorder or player the game's unwritten-memory hook goes to (one at a time, on the game thread).
Recorder * gpUnwrittenRecorder = nullptr;
Player * gpUnwrittenPlayer = nullptr;

void RecordUnwritten(uint32_t nSite, void * pBase, uint32_t nSize, uint32_t, uint32_t) {
    if (gpUnwrittenRecorder && pBase) {
        gpUnwrittenRecorder->Unwritten(nSite, pBase, nSize);
    }
}

Player * gpStalePlayer = nullptr;

void StaleLifetimeHook(const void * pUnit, int bAlive) {
    if (gpStalePlayer && pUnit) {
        gpStalePlayer->Stale().Lifetime(pUnit, bAlive != 0);
    }
}

void StaleReadHook(const char * szField, const char * szReader, const void * pOwner, const void * const * ppSlot, uint32_t nType,
    uint32_t nGuid) {
    if (gpStalePlayer && ppSlot) {
        gpStalePlayer->Stale().Read(szField, szReader, pOwner, ppSlot, nType, nGuid);
    }
}

void ServeUnwrittenHook(uint32_t nSite, void * pBase, uint32_t nSize, uint32_t nFrom, uint32_t nTo) {
    if (gpUnwrittenPlayer && pBase) {
        gpUnwrittenPlayer->ServeUnwritten(nSite, pBase, nSize, nFrom, nTo);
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
    // In this build's layout, which is the one the recorder writes in.
    h.sSchemaDesc = FormatDesc(Describe(S, sizeof(void *) == 4));
    return h;
}

// ---------- Recorder ----------

bool Recorder::Open(const std::string & sPath, const std::vector<std::pair<std::string, std::string>> & aConfig) {
    std::vector<std::pair<std::string, std::string>> a = aConfig;
    if (bCaptureUnwritten && Unwritten::gppfnSlot) {
        a.emplace_back(Unwritten::kHeaderKey, "hook");
    }
    if (!m_tLog.Open(sPath, MakeHeader(a))) {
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

void Recorder::ClockRead(uint32_t nClock, uint64_t nValue, uint32_t nCaller) {
    Bytes c;
    c.U8((uint8_t)nClock);
    c.U64(nValue);
    if (nCaller) {
        c.U32(nCaller);
    }
    m_tLog.Write(Tag::Clock, c);
}

void Recorder::TakeOutsideBase() {
    m_aOutside.clear();
    m_aOutsideBase.clear();
    for (size_t i = 0; i < m_tPrev.aObjects.size(); i++) {
        if (m_tPrev.aObjects[i].bOutside) {
            m_aOutside.push_back((uint32_t)i);
            m_aOutsideBase.push_back(m_tPrev.aBlobs[i]);
        }
    }
}

void Recorder::TurnStart() {
    if (!m_tLog.IsOpen()) {
        return;
    }
    Bytes body;
    uint32_t n = 0;
    std::vector<uint8_t> a;
    for (size_t k = 0; k < m_aOutside.size(); k++) {
        const uint32_t nId = m_aOutside[k];
        PointCursor(m_tPrev.aObjects[nId]);
        ReadElements(m_tPrev.aObjects[nId], &a);
        if (a == m_aOutsideBase[k]) {
            continue;
        }
        body.U32(nId);
        body.U32((uint32_t)a.size());
        body.Raw(a.data(), a.size());
        m_aOutsideBase[k] = a;
        // The recorded state of the object is now this: the frame's delta is what the server
        // changes on top of it (a replay takes the record as that state too).
        m_tPrev.aBlobs[nId] = a;
        n++;
    }
    if (!n) {
        return;
    }
    Bytes b;
    b.U32(n);
    b.Raw(body.a.data(), body.a.size());
    m_tLog.Write(Tag::Outside, b);
    m_nOutsideWrites += n;
}

void Recorder::TurnEnd() {
    const bool bStale = m_bTurnPackets && !m_bTurnFrame;
    m_bTurnPackets = false;
    m_bTurnFrame = false;
    if (bStale && m_pGame) {
        FindOutsideAgain();
        return;
    }
    for (size_t k = 0; k < m_aOutside.size(); k++) {
        PointCursor(m_tPrev.aObjects[m_aOutside[k]]);
        ReadElements(m_tPrev.aObjects[m_aOutside[k]], &m_aOutsideBase[k]);
    }
}

// The last snapshot's addresses are not to be read after packets ran without a frame: a fresh
// walk says which of its windows are still there (its IDs stay those of the last logged table,
// which the replay applies outside records to), and what they hold now.
void Recorder::FindOutsideAgain() {
    m_nTurnWalks++;
    const Snapshot s = Take(GeneratedSchema(), m_pGame);
    std::map<WindowKey, size_t> tLive;
    for (size_t j = 0; j < s.aObjects.size(); j++) {
        if (s.aObjects[j].bOutside) {
            tLive.emplace(KeyOf(s.aObjects[j]), j);
        }
    }
    size_t w = 0;
    for (size_t k = 0; k < m_aOutside.size(); k++) {
        const auto it = tLive.find(KeyOf(m_tPrev.aObjects[m_aOutside[k]]));
        if (it == tLive.end()) {
            m_nOutsideDropped++;
            continue;
        }
        m_aOutside[w] = m_aOutside[k];
        m_aOutsideBase[w] = s.aBlobs[it->second];
        w++;
    }
    m_aOutside.resize(w);
    m_aOutsideBase.resize(w);
}

void Recorder::FrameZero(const void * pGame, uint32_t nGameFrame, const std::vector<SharedGlobal> & aShared) {
    m_aShared = aShared;
    WriteShared(true);
    m_tPrev = Take(GeneratedSchema(), pGame);
    m_pGame = pGame;
    m_bTurnFrame = true;
    Bytes b;
    b.U32(nGameFrame);
    PutTable(b, m_tPrev.aObjects);
    for (const std::vector<uint8_t> & a : m_tPrev.aBlobs) {
        b.U32((uint32_t)a.size());
        b.Raw(a.data(), a.size());
    }
    m_tLog.Write(Tag::FrameZero, b);
    TakeOutsideBase();
    if (bCaptureUnwritten && Unwritten::gppfnSlot && m_tLog.IsOpen()) {
        m_bUnwritten = true;
        gpUnwrittenRecorder = this;
        *Unwritten::gppfnSlot = RecordUnwritten;
    }
    if (!bCaptureClock) {
        return;
    }
    m_bClock = true;
    Clock::StartRecording([this](uint32_t nClock, uint64_t nValue) { ClockRead(nClock, nValue); });
}

void Recorder::BeginFrame(uint32_t nGameFrame) {
    TurnStart();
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
    m_bTurnPackets = true;
}

void Recorder::FileRead(const std::string & sName, const void * p, uint32_t n) {
    Bytes b;
    b.Str(sName);
    b.U32(n);
    b.Raw(p, n);
    m_tLog.Write(Tag::FileRead, b);
}

void Recorder::Unwritten(uint32_t nSite, const void * p, uint32_t n) {
    Bytes b;
    b.U32(nSite);
    b.U32(n);
    b.Raw(p, n);
    m_tLog.Write(Tag::Unwritten, b);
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
    m_pGame = pGame;
    m_bTurnFrame = true;
    TakeOutsideBase();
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

void Recorder::StopUnwritten() {
    if (m_bUnwritten) {
        if (Unwritten::gppfnSlot && *Unwritten::gppfnSlot == RecordUnwritten) {
            *Unwritten::gppfnSlot = nullptr;
        }
        if (gpUnwrittenRecorder == this) {
            gpUnwrittenRecorder = nullptr;
        }
        m_bUnwritten = false;
    }
}

void Recorder::End() {
    StopClock();
    StopUnwritten();
    m_tLog.Close();
}

// ---------- Player ----------

Player::~Player() {
    StopClock();
    StopUnwritten();
    StopStale();
}

void Player::StopStale() {
    if (m_bStaleHooks) {
        if (Stale::gppfnLifetimeSlot && *Stale::gppfnLifetimeSlot == StaleLifetimeHook) {
            *Stale::gppfnLifetimeSlot = nullptr;
        }
        if (Stale::gppfnReadSlot && *Stale::gppfnReadSlot == StaleReadHook) {
            *Stale::gppfnReadSlot = nullptr;
        }
        if (gpStalePlayer == this) {
            gpStalePlayer = nullptr;
        }
        m_bStaleHooks = false;
    }
}

void Player::StopUnwritten() {
    if (m_bUnwrittenHook) {
        if (Unwritten::gppfnSlot && *Unwritten::gppfnSlot == ServeUnwrittenHook) {
            *Unwritten::gppfnSlot = nullptr;
        }
        if (gpUnwrittenPlayer == this) {
            gpUnwrittenPlayer = nullptr;
        }
        m_bUnwrittenHook = false;
    }
}

void Player::ServeUnwritten(uint32_t nSite, void * pBase, uint32_t nSize, uint32_t nFrom, uint32_t nTo) {
    // The next record should be this site's; one further on is served too (the game skipped or
    // added a call in between: a mismatch either way), none leaves the game's own bytes.
    size_t k = 0;
    while (k < m_aUnwritten.size() && (m_aUnwritten[k].first != nSite || m_aUnwritten[k].second.size() != nSize)) {
        k++;
    }
    if (k) {
        if (!m_nUnwrittenMismatches++) {
            char sz[160];
            if (m_aUnwritten.empty()) {
                snprintf(sz, sizeof(sz), "unwritten memory at %08x (%u bytes) asked for, none logged after the last one served", nSite, nSize);
            } else {
                snprintf(sz, sizeof(sz), "unwritten memory at %08x (%u bytes) asked for, the next logged is at %08x (%zu bytes)", nSite, nSize,
                    m_aUnwritten.front().first, m_aUnwritten.front().second.size());
            }
            m_sUnwrittenFirst = sz;
        }
        if (k == m_aUnwritten.size()) {
            return;
        }
    }
    if (nTo > nSize) {
        nTo = nSize;
    }
    if (nFrom < nTo) {
        memcpy((uint8_t *)pBase + nFrom, m_aUnwritten[k].second.data() + nFrom, nTo - nFrom);
    }
    m_aUnwritten.erase(m_aUnwritten.begin() + (long)k);
    m_nUnwrittenServed++;
}

void Player::StopClock() {
    if (m_bClock) {
        Clock::Stop();
        m_bClock = false;
    }
}

bool PacketByteMasked(const uint8_t * p, uint32_t nSize, uint32_t nAt) {
    if (!nSize || nAt >= nSize) {
        return false;
    }
    uint32_t n = 0;
    const PacketMask * a = PacketMasks(&n);
    for (uint32_t i = 0; i < n; i++) {
        const PacketMask & m = a[i];
        if (m.nOpcode != p[0] || nAt < m.nFirst || nAt > m.nLast || (m.nWhenAt && (m.nWhenAt >= nSize || p[m.nWhenAt] != m.nWhenValue))) {
            continue;
        }
        if (m.eKind == PacketMask::kBytes) {
            return true;
        }
        // kAfterNul: masked when a NUL of the string lies before nAt.
        for (uint32_t k = m.nFirst; k < nAt; k++) {
            if (!p[k]) {
                return true;
            }
        }
    }
    return false;
}

FileCompare CompareFile(const FileOut & tRecorded, const FileOut & tWritten) {
    FileCompare r;
    const std::vector<uint8_t> & a = tRecorded.aBytes;
    const std::vector<uint8_t> & b = tWritten.aBytes;
    const size_t n = a.size() < b.size() ? a.size() : b.size();
    r.nFirstDiff = n;
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i]) {
            r.nFirstDiff = r.nDiffer ? r.nFirstDiff : i;
            r.nDiffer++;
        }
    }
    r.bEqual = !r.nDiffer && a.size() == b.size() && tRecorded.sName == tWritten.sName;
    return r;
}

std::string FileCompare::Text() const {
    if (bEqual) {
        return "equal";
    }
    char sz[96];
    snprintf(sz, sizeof(sz), "differs from byte %zu (0x%zx), %u bytes differ", nFirstDiff, nFirstDiff, nDiffer);
    return sz;
}

namespace {

// The leading number of a log's file name and the number after its first dash (0 when none).
std::tuple<uint64_t, uint64_t> LogOrder(const std::string & sPath) {
    const size_t k = sPath.find_last_of("/\\");
    const char * p = sPath.c_str() + (k == std::string::npos ? 0 : k + 1);
    uint64_t nFirst = 0, nSecond = 0;
    for (; *p >= '0' && *p <= '9'; p++) {
        nFirst = nFirst * 10 + (uint64_t)(*p - '0');
    }
    if (*p == '-') {
        for (p++; *p >= '0' && *p <= '9'; p++) {
            nSecond = nSecond * 10 + (uint64_t)(*p - '0');
        }
    }
    return {nFirst, nSecond};
}

}  // namespace

bool SessionLogBefore(const std::string & sA, const std::string & sB) {
    const auto a = LogOrder(sA), b = LogOrder(sB);
    return a != b ? a < b : sA < sB;
}

std::vector<std::string> SessionLogs(const std::string & sFolder) {
    std::vector<std::string> a;
    std::string sDir = sFolder;
    if (sDir.empty()) {
        return a;
    }
    static const std::string kExt = ".d2rplay";
    auto Take = [&](const std::string & sName) {
        if (sName.size() > kExt.size() && sName.compare(sName.size() - kExt.size(), kExt.size(), kExt) == 0) {
            a.push_back(sDir + sName);
        }
    };
#if defined(_WIN32)
    if (sDir.back() != '\\' && sDir.back() != '/') {
        sDir += '\\';
    }
    WIN32_FIND_DATAA tFind;
    HANDLE h = FindFirstFileA((sDir + "*").c_str(), &tFind);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(tFind.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                Take(tFind.cFileName);
            }
        } while (FindNextFileA(h, &tFind));
        FindClose(h);
    }
#else
    if (sDir.back() != '/') {
        sDir += '/';
    }
    if (DIR * d = opendir(sDir.c_str())) {
        while (const dirent * e = readdir(d)) {
            Take(e->d_name);
        }
        closedir(d);
    }
#endif
    std::sort(a.begin(), a.end(), SessionLogBefore);
    return a;
}

OutgoingCompare CompareOutgoing(const PacketOut & tRecorded, const PacketOut & tSent) {
    OutgoingCompare r;
    const std::vector<uint8_t> & a = tRecorded.aBytes;
    const std::vector<uint8_t> & b = tSent.aBytes;
    size_t k = 0;
    while (k < a.size() && k < b.size() && a[k] == b[k]) {
        k++;
    }
    r.nFirstDiff = k;
    if (k == a.size() && k == b.size()) {
        r.bEqual = true;
        return r;
    }
    if (a.size() != b.size()) {
        return r;
    }
    // Split both by the client's sizes; each packet must have the same opcode and size in both
    // (a masked byte that moved a boundary is a real difference).
    uint32_t nMasked = 0;
    for (size_t nAt = 0; nAt < a.size();) {
        const uint32_t nAvail = (uint32_t)(a.size() - nAt);
        const uint32_t nSizeA = HostServerPacketSize(&a[nAt], nAvail);
        const uint32_t nSizeB = HostServerPacketSize(&b[nAt], nAvail);
        if (!nSizeA || nSizeA != nSizeB || nSizeA > nAvail || a[nAt] != b[nAt]) {
            return r;
        }
        for (uint32_t i = 0; i < nSizeA; i++) {
            if (a[nAt + i] == b[nAt + i]) {
                continue;
            }
            // Masked by what 1.14d wrote: the recorded packet decides where its string ends.
            if (!PacketByteMasked(&a[nAt], nSizeA, i)) {
                r.nFirstDiff = nAt + i;
                return r;
            }
            nMasked++;
        }
        nAt += nSizeA;
    }
    r.bEqual = true;
    r.nMasked = nMasked;
    return r;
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
        if (!sClockLeftCallers.empty()) {
            s += "frame " + std::to_string(nGameFrame) + ": note: the reads not made returned to " + sClockLeftCallers + "\n";
        }
    }
    for (const StaleRead & x : aStaleReads) {
        s += "frame " + std::to_string(x.nFrame) + ": error: stale read: " + x.Text() + "\n";
    }
    if (nUnwrittenMismatches || nUnwrittenLeft) {
        snprintf(sz, sizeof(sz), "frame %u: error: unwritten memory asked for out of order %u, logged and not asked for %u\n", nGameFrame,
            nUnwrittenMismatches, nUnwrittenLeft);
        s += sz;
        if (!sUnwrittenFirst.empty()) {
            s += "frame " + std::to_string(nGameFrame) + ": error: " + sUnwrittenFirst + "\n";
        }
    }
    return s;
}

bool Player::Open(const std::string & sPath, std::string * psError) {
    if (!ReadLog(sPath, &m_tHeader, &m_aRecords, psError)) {
        return false;
    }
    m_bServeUnwritten = !m_tHeader.Get(Unwritten::kHeaderKey).empty();
    if (m_tHeader.nSchemaHash != GeneratedSchema().nHash) {
        // Another schema: its records and fields by name (ReplayMigrate.h), in the recorder's layout,
        // before any widening.
        SchemaDesc tLog;
        std::string sDesc;
        if (!LogSchemaDesc(m_tHeader, &tLog, &sDesc)) {
            *psError = sPath + ": recorded with another schema, and " + sDesc;
            return false;
        }
        m_tMigration.bFromHeader = !m_tHeader.sSchemaDesc.empty();
        if (!Migrate(tLog, GeneratedSchema(), m_aRecords, &m_aAbsent, &m_tMigration, &sDesc)) {
            *psError = sPath + ": recorded with another schema, which its writings do not follow: " + sDesc;
            return false;
        }
        m_bMigrated = true;
        m_bLinearWindows = m_tMigration.bLinearWindows;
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

uint32_t Player::ApplyOutside(const OutsideWrites & aWrites) {
    uint32_t n = 0;
    for (const auto & x : aWrites) {
        const uint32_t nId = x.first;
        if (nId >= m_tLive.aObjects.size() || !WriteElements(m_tLive.aObjects[nId], x.second.data(), x.second.size())) {
            m_nOutsideFailed++;
            continue;
        }
        n++;
    }
    return n;
}

CompareResult Player::CompareLive(const Snapshot & s, bool bResync) {
    CompareOptions o = tOptions;
    o.bResync = bResync;
    o.pAbsent = m_bMigrated ? &m_aAbsent : nullptr;
    if (!m_bLinearWindows) {
        return Compare(GeneratedSchema(), m_aObjects, m_aBlobs, s, o);
    }
    // A log from before rows: a window's writing there is the nCount elements after its start. Of
    // the window's cells, those within that run are compared; the others take the live value. Its
    // run could lie inside another window's run (recorded nested there); a window is never nested
    // now, so its nesting is taken from the live walk.
    struct Swapped {
        size_t i;
        uint32_t nCapacity, nParent, nParentOffset;
        std::vector<uint8_t> a;
    };
    std::vector<Swapped> aSwapped;
    const size_t n = m_aObjects.size() < s.aObjects.size() ? m_aObjects.size() : s.aObjects.size();
    for (size_t i = 0; i < n; i++) {
        const Object & b = s.aObjects[i];
        Object & a = m_aObjects[i];
        if (!b.nRowLen || a.nRecord != kBytesRecord || b.nRecord != kBytesRecord || a.nCount != b.nCount ||
            m_aBlobs[i].size() != s.aBlobs[i].size()) {
            continue;
        }
        const std::vector<uint8_t> & aRec = m_aBlobs[i];
        std::vector<uint8_t> aWin = s.aBlobs[i];
        const size_t e = b.nElemSize;
        for (uint32_t k = 0; k < b.nCount; k++) {
            const size_t nAt = (size_t)((ElementAddr(b, k) - b.nAddr) / e);
            if ((nAt + 1) * e <= aRec.size()) {
                memcpy(aWin.data() + k * e, aRec.data() + nAt * e, e);
            }
        }
        aSwapped.push_back(Swapped{i, a.nCapacity, a.nParent, a.nParentOffset, std::move(aWin)});
        a.nCapacity = b.nCapacity;
        a.nParent = b.nParent;
        a.nParentOffset = b.nParentOffset;
        m_aBlobs[i].swap(aSwapped.back().a);
    }
    CompareResult r = Compare(GeneratedSchema(), m_aObjects, m_aBlobs, s, o);
    for (Swapped & x : aSwapped) {
        m_aBlobs[x.i].swap(x.a);
        m_aObjects[x.i].nCapacity = x.nCapacity;
        m_aObjects[x.i].nParent = x.nParent;
        m_aObjects[x.i].nParentOffset = x.nParentOffset;
    }
    return r;
}

FrameResult Player::FrameZero(const void * pGame, bool bResync) {
    WalkOptions w;
    w.bPaths = true;
    m_tLive = Take(GeneratedSchema(), pGame, w);
    FrameResult r;
    r.nGameFrame = m_nFrameZeroGameFrame;
    r.tState = CompareLive(m_tLive, bResync);
    // From here on the game reports its reads through stale pointers (ReplayStale.h).
    StopStale();
    m_tStale = StaleReads(GeneratedSchema().pfnUnitKey);
    m_tStale.Frame(m_nFrameZeroGameFrame);
    m_tStale.Compared(r.tState.aStaleWrites);
    if (Stale::gppfnLifetimeSlot && Stale::gppfnReadSlot) {
        m_bStaleHooks = true;
        gpStalePlayer = this;
        *Stale::gppfnLifetimeSlot = StaleLifetimeHook;
        *Stale::gppfnReadSlot = StaleReadHook;
    }
    return r;
}

bool Player::NextFrame(FrameInputs * pInputs) {
    pInputs->aPackets.clear();
    pInputs->aShared.clear();
    pInputs->aOutside.clear();
    pInputs->aOutsideLast.clear();
    SharedValues aShared;
    OutsideWrites aOutside;
    m_aClockCallers.clear();
    m_aExpectedOut.clear();
    m_aExpectedFiles.clear();
    m_aClock.clear();
    m_nClockMismatches = 0;
    m_aUnwritten.clear();
    m_nUnwrittenServed = 0;
    m_nUnwrittenMismatches = 0;
    m_sUnwrittenFirst.clear();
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
            m_tStale.Frame(m_nFrame);
            pInputs->aShared = std::move(aShared);
            aShared.clear();
            pInputs->aOutside = std::move(aOutside);
            aOutside.clear();
            break;
        case Tag::Outside: {
            // The recorded state of those objects from here on, applied to the live game or not.
            const size_t nFrom = aOutside.size();
            ReadOutside(r, &aOutside);
            for (size_t i = nFrom; i < aOutside.size(); i++) {
                if (aOutside[i].first < m_aBlobs.size()) {
                    m_aBlobs[aOutside[i].first] = aOutside[i].second;
                }
            }
            break;
        }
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
            p.aOutside = std::move(aOutside);
            aOutside.clear();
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
            m_aClockCallers.push_back(r.Done() ? 0 : r.U32());
            break;
        }
        case Tag::Unwritten: {
            const uint32_t nSite = r.U32();
            const uint32_t n = r.U32();
            const uint8_t * b = r.Raw(n);
            if (b) {
                m_aUnwritten.emplace_back(nSite, std::vector<uint8_t>(b, b + n));
            }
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
        case Tag::FileWrite: {
            FileOut f;
            f.sName = r.Str();
            const uint32_t n = r.U32();
            const uint8_t * b = r.Raw(n);
            if (b) {
                f.aBytes.assign(b, b + n);
            }
            m_aExpectedFiles.push_back(std::move(f));
            break;
        }
        case Tag::Delta:
            Append(&pInputs->aOutsideLast, std::move(aOutside));
            m_pDelta = &rec;
            m_nAt++;
            m_bClock = true;
            m_sClockFirst.clear();
            Clock::StartServing(&m_aClock, &m_nClockMismatches, &m_sClockFirst);
            if (m_bServeUnwritten && Unwritten::gppfnSlot) {
                m_bUnwrittenHook = true;
                gpUnwrittenPlayer = this;
                *Unwritten::gppfnSlot = ServeUnwrittenHook;
            }
            return bTick;
        default:
            break;
        }
    }
    return false;
}

FrameResult Player::EndFrame(const void * pGame, const std::vector<PacketOut> & aOutgoing, bool bResync) {
    StopClock();
    StopUnwritten();
    FrameResult res;
    res.nGameFrame = m_nFrame;
    res.nUnwrittenServed = m_nUnwrittenServed;
    res.nUnwrittenMismatches = m_nUnwrittenMismatches;
    res.nUnwrittenLeft = m_bServeUnwritten ? (uint32_t)m_aUnwritten.size() : 0;
    res.sUnwrittenFirst = m_sUnwrittenFirst;
    res.nClockMismatches = m_nClockMismatches;
    res.nClockLeft = (uint32_t)m_aClock.size();
    res.sClockFirst = m_sClockFirst;
    res.aStaleReads = m_tStale.Take();
    // The reads not made are the last ones logged (the log serves them in order).
    char szCaller[16];
    for (size_t i = m_aClockCallers.size() - (m_aClock.size() < m_aClockCallers.size() ? m_aClock.size() : m_aClockCallers.size());
         i < m_aClockCallers.size(); i++) {
        if (m_aClockCallers[i]) {
            snprintf(szCaller, sizeof(szCaller), "%s%08x", res.sClockLeftCallers.empty() ? "" : ",", m_aClockCallers[i]);
            res.sClockLeftCallers += szCaller;
        }
    }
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
    m_tLive = Take(GeneratedSchema(), pGame, w);
    res.tState = CompareLive(m_tLive, bResync);
    m_tStale.Compared(res.tState.aStaleWrites);
    // Outgoing packets, in order.
    char sz[200];
    const size_t nOut = aOutgoing.size() > m_aExpectedOut.size() ? aOutgoing.size() : m_aExpectedOut.size();
    for (size_t i = 0; i < nOut; i++) {
        const PacketOut * a = i < m_aExpectedOut.size() ? &m_aExpectedOut[i] : nullptr;
        const PacketOut * b = i < aOutgoing.size() ? &aOutgoing[i] : nullptr;
        OutgoingCompare t;
        if (a && b && a->nClientId == b->nClientId) {
            t = CompareOutgoing(*a, *b);
            res.nPacketMasked += t.nMasked;
            if (t.bEqual) {
                continue;
            }
        }
        res.nPacketMismatches++;
        if (!a || !b) {
            snprintf(sz, sizeof(sz), "frame %u: error: outgoing batch %zu: %s\n", m_nFrame, i, a ? "recorded, not sent" : "sent, not recorded");
        } else {
            snprintf(sz, sizeof(sz), "frame %u: error: outgoing batch %zu to client %u: differs at byte %zu (recorded %zu bytes, sent %zu)\n",
                m_nFrame, i, b->nClientId, t.nFirstDiff, a->aBytes.size(), b->aBytes.size());
        }
        res.sPacketReport += sz;
    }
    if (res.nPacketMasked) {
        snprintf(sz, sizeof(sz), "frame %u: note: %u outgoing packet bytes 1.14d never writes differ (not compared)\n", m_nFrame,
            res.nPacketMasked);
        res.sPacketReport += sz;
    }
    return res;
}

}  // namespace Replay
