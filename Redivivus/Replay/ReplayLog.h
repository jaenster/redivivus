// Redivivus' own code, not recovered from any Blizzard binary.
//
// The replay log: one file per game. A header, then tagged records, byte-aligned, little-endian.
//
//   header   "D2RPLAY\0", u32 format version, u64 schema hash,
//            u32 records, per record: str name (the schema's record table, for dump tools),
//            u32 pairs, per pair: str key, str value (game version, recording build, config),
//            (version 4) u32 length, the schema description: every record and field the writings
//            follow, by name, in the recorder's layout (ReplaySchemaDesc.h), so a reader of another
//            schema can match them by name (ReplayMigrate.h)
//   record   u8 tag, u32 payload length, payload
//   str      u16 length, bytes
//
// Payloads:
//   kFrameZero  u32 game frame, the object table, the writings (ReplayState.h)
//                 table: u32 objects, per object u16 record, u32 count, u32 capacity,
//                        u32 parent object (0xFFFFFFFF: none), u32 offset in it (ReplayState.h)
//                 writings: per object u32 length, bytes
//   kTick       u32 game frame about to run: the inputs after it are that frame's
//   kPacketIn   u32 client ID, u32 size, the whole 512-byte receive buffer (the handler may read
//               past size into an earlier packet's bytes), [u8 form]. No form: the buffer as the
//               in-game handler gets it (HandleIncomingPacketAfterClientCheck). Form 1 + n: the
//               buffer as HandleAnyIncomingPacket dequeued it in its mode n loop (0 setup, 1 in
//               game, 2 system), the client ID in front of the packet.
//   kClock      u8 clock (Win32PosixClockId, or kClockTime32: the C library's _time32, seconds),
//               u64 value, [u32 caller]: the 1.14d address the read returned to (the clock call's
//               return address, or for Fog's GetHighResolutionTime its caller's), when the host
//               gave it (version 3; 0 or absent: not given)
//   kFileRead   str name, u32 length, bytes
//   kShared     u32 entries, per entry: str name, u32 length, bytes (process-wide globals): all of
//               them at frame zero, then those that changed before a kTick or a kPacketIn,
//               which a replay sets before that frame's packets or that packet
//   kPacketOut  u32 client ID, u32 length, bytes
//   kFileWrite  str name, u32 length, bytes
//   kDelta      u32 game frame, u8 table follows, [the object table], u32 writings, per writing:
//               u32 object ID, u32 length, bytes (every object whose writing changed, and every
//               object of an `always` record)
//   kEnd        nothing
//   kOutside    u32 entries, per entry: u32 object ID, u32 length, bytes (the object's whole writing):
//               memory of the state that something other than the server wrote between two
//               server turns (single player's client, building its own rooms over the DS1 layers
//               the server's preset rooms are windows into). Written before the record it
//               precedes (a kTick, a kPacketIn, or the kDelta of a frame whose turn took no
//               packet); a replay writes it into the live game there and takes it as the
//               recorded state of those objects.
//   kUnwritten  u32 site, u32 length, bytes: memory 1.14d took that nothing wrote (a stack struct's
//               unset fields a callee copies into game state, a pool node's field never
//               initialised), as it held it there (ReplayUnwritten.h). The site is a 1.14d address
//               (the return address of the copying call, or of the allocation). A replay hands the
//               bytes to its game at the same site, in order, while the frame runs. Logged only by a
//               recorder whose header has the key "unwritten"; a reader without them ignores them.
//
// A log ends with kEnd. One without it was cut short (the process exited without closing it, or
// was killed): it is read up to its last whole record and marked truncated. The writer flushes
// after every frame's delta, so a killed recorder leaves every frame up to the last one whole.
#pragma once

#include <stdint.h>
#include <stdio.h>

#include <string>
#include <utility>
#include <vector>

namespace Replay {

// 4: the schema description in the header. 3: kOutside records and the clock's caller. 2: function
// IDs are 1.14d addresses (ReplayHost.h); 1 had distances from an anchor. Readers take 2 to 4: a log
// of 2 or 3 is described by the schemas of earlier commits (ReplaySchemaDesc.h, HistoricalSchemas).
constexpr uint32_t kLogVersion = 4;
constexpr uint32_t kLogVersionOldest = 2;
constexpr uint32_t kPacketBufferSize = 512;
constexpr uint8_t kClockTime32 = 7;

enum class Tag : uint8_t {
    FrameZero = 1,
    Tick = 2,
    PacketIn = 3,
    Clock = 4,
    FileRead = 5,
    Shared = 6,
    PacketOut = 7,
    FileWrite = 8,
    Delta = 9,
    End = 10,
    Outside = 11,
    Unwritten = 12,
};

struct LogHeader {
    uint32_t nVersion = kLogVersion;
    uint64_t nSchemaHash = 0;
    std::vector<std::string> aRecordNames;
    std::vector<std::pair<std::string, std::string>> aConfig;
    // The schema description (version 4; empty in older logs).
    std::string sSchemaDesc;
    // No end record: the log stops after its last whole record (sTruncated says where and how).
    bool bTruncated = false;
    std::string sTruncated;

    std::string Get(const std::string & sKey) const;
};

// A payload under construction.
class Bytes {
public:
    void U8(uint8_t v) { a.push_back(v); }
    void U16(uint16_t v) { U8((uint8_t)v); U8((uint8_t)(v >> 8)); }
    void U32(uint32_t v) { for (int i = 0; i < 4; i++) U8((uint8_t)(v >> (8 * i))); }
    void U64(uint64_t v) { for (int i = 0; i < 8; i++) U8((uint8_t)(v >> (8 * i))); }
    void Str(const std::string & s) { U16((uint16_t)s.size()); Raw(s.data(), s.size()); }
    void Raw(const void * p, size_t n) { a.insert(a.end(), (const uint8_t *)p, (const uint8_t *)p + n); }
    std::vector<uint8_t> a;
};

// A payload being read; reads past the end give zeros and set bBad.
class Reader {
public:
    Reader(const uint8_t * p, size_t n) : m_p(p), m_n(n) {}
    explicit Reader(const std::vector<uint8_t> & a) : m_p(a.data()), m_n(a.size()) {}
    uint8_t U8() { return Take(1) ? m_p[m_at - 1] : 0; }
    uint16_t U16() { uint16_t v = U8(); return (uint16_t)(v | (U8() << 8)); }
    uint32_t U32() { uint32_t v = 0; for (int i = 0; i < 4; i++) v |= (uint32_t)U8() << (8 * i); return v; }
    uint64_t U64() { uint64_t v = 0; for (int i = 0; i < 8; i++) v |= (uint64_t)U8() << (8 * i); return v; }
    std::string Str() { const uint16_t n = U16(); const uint8_t * p = Raw(n); return p ? std::string((const char *)p, n) : std::string(); }
    const uint8_t * Raw(size_t n) { if (!Take(n)) return nullptr; return m_p + m_at - n; }
    bool Bad() const { return m_bBad; }
    bool Done() const { return m_at >= m_n; }
    size_t At() const { return m_at; }

private:
    bool Take(size_t n) {
        if (m_at + n > m_n) { m_bBad = true; m_at = m_n; return false; }
        m_at += n;
        return true;
    }
    const uint8_t * m_p;
    size_t m_n;
    size_t m_at = 0;
    bool m_bBad = false;
};

class LogWriter {
public:
    ~LogWriter() { Close(); }
    bool Open(const std::string & sPath, const LogHeader & tHeader);
    void Write(Tag eTag, const Bytes & tPayload);
    // Puts what was written so far in the file (the frame boundary a killed process keeps).
    void Flush();
    void Close();
    bool IsOpen() const { return m_pFile != nullptr; }
    uint64_t Size() const { return m_nSize; }

private:
    FILE * m_pFile = nullptr;
    uint64_t m_nSize = 0;
};

struct LogRecord {
    Tag eTag;
    std::vector<uint8_t> aPayload;
};

// Reads a whole log. False (with sError) when it is not a log or its header is cut short; a log with
// no end record is read up to its last whole record and marked truncated (pHeader->bTruncated).
bool ReadLog(const std::string & sPath, LogHeader * pHeader, std::vector<LogRecord> * pRecords, std::string * psError);

}  // namespace Replay
