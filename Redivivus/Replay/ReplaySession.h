// Redivivus' own code, not recovered from any Blizzard binary.
//
// Recording a game and replaying it, on top of the serializer (ReplayState.h), the log
// (ReplayLog.h) and the clock capture (ReplayClock.h).
//
// A recording: Open (the header), FrameZero after the join (the frame-zero snapshot; the clock is
// logged from there on), then per frame BeginFrame, the frame's inputs as the host feeds them (Packet, FileRead), the frame, the frame's outputs
// (Outgoing, FileWrite) and EndFrame, which writes the state delta. The clock reads in between are
// logged by the capture itself.
//
// The frame's outputs are the packets the server sends from its first packet through the flush
// after it (Game::Network, Game::Flush: the original's loop flushes after each frame), the vital
// stats it queues there included.
//
// Outside writes. In single player the client runs in the server's process and thread, between the
// server's turns, and some of the state the server walks is memory the client writes too: a preset
// room's grids are windows into the DS1 file's layers, and the DS1 cache is one per process, so the
// client's own rooms over the same layers set their border flags in it (ReplayState.h, windows).
// The recorder checks that memory (the windows in no walked object) at the start of each server
// turn against what it held when the last turn ended, and logs what changed as an input
// (kOutside) that the replay writes into its game before the turn, as it sets the shared globals.
// Only that memory is checked: everything else the walk reaches is the game's own allocation, which
// nothing but the server writes. The host marks the turns (TurnStart, TurnEnd); BeginFrame checks
// too, so a host that marks none checks once per frame.
//
// A replay of it: Open, FrameZero (compare a fresh game, made and joined the same way, with the
// recording, and restore the recorded scalars), then per frame NextFrame (the inputs to feed; the clock is served from
// the log while the frame runs) and EndFrame (compare the state and the outgoing packets).
#pragma once

#include <stdint.h>

#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "Redivivus/Replay/ReplayLog.h"
#include "Redivivus/Replay/ReplayMigrate.h"
#include "Redivivus/Replay/ReplayStale.h"
#include "Redivivus/Replay/ReplayState.h"
#include "Redivivus/Replay/ReplayWidth.h"

namespace Replay {

struct SharedGlobal {
    std::string sName;
    void * pAddr;
    uint32_t nSize;
};

// Recorded values of shared globals, by name.
using SharedValues = std::vector<std::pair<std::string, std::vector<uint8_t>>>;
// Outside writes (kOutside): object ID, the object's whole writing.
using OutsideWrites = std::vector<std::pair<uint32_t, std::vector<uint8_t>>>;

struct PacketIn {
    SharedValues aShared;  // the shared globals that changed since the last record, set before it
    OutsideWrites aOutside;  // outside writes logged before it (Player::ApplyOutside before it)
    uint32_t nClientId = 0;
    uint32_t nSize = 0;
    uint8_t nForm = 0;
    uint8_t aBuffer[kPacketBufferSize] = {};
};

struct PacketOut {
    uint32_t nClientId = 0;
    std::vector<uint8_t> aBytes;
};

// A file the server wrote (kFileWrite): the name the host logged it under (Replay::Game::
// kSaveFileName for the character save SaveToFile writes) and the bytes.
struct FileOut {
    std::string sName;
    std::vector<uint8_t> aBytes;
};

// A recorded file write against one the replay's server made.
struct FileCompare {
    bool bEqual = false;
    size_t nFirstDiff = 0;    // the first byte that differs (the shorter size when one is a prefix)
    uint32_t nDiffer = 0;     // bytes that differ where both have one
    std::string Text() const; // "equal", or where and how they differ
};
FileCompare CompareFile(const FileOut & tRecorded, const FileOut & tWritten);

// The logs of a session folder, in the order they were written: a recorder that plays several
// games in one process writes one log per game (Charon: <seconds>-<n>.d2rplay, n counting the
// process's logs from 1). Ordered by the leading number, then the one after the dash, both as
// numbers (so -10 follows -9), then by name. Full paths; files that do not end in .d2rplay are not
// logs.
std::vector<std::string> SessionLogs(const std::string & sFolder);
bool SessionLogBefore(const std::string & sA, const std::string & sB);

// A recorded outgoing batch against a sent one. The batch is split into packets by the host
// (HostEnv::pfnServerPacketSize); where both split into the same opcodes and sizes, the bytes the
// schema marks as never written by 1.14d (ReplaySchema.h PacketMask) are counted, not compared.
struct OutgoingCompare {
    bool bEqual = false;      // equal, but for masked bytes
    uint32_t nMasked = 0;     // masked bytes that differ
    size_t nFirstDiff = 0;    // the first byte that differs and counts (when not bEqual)
};
OutgoingCompare CompareOutgoing(const PacketOut & tRecorded, const PacketOut & tSent);
// Whether byte nAt of the packet p (nSize bytes, p[0] its opcode) is one 1.14d never writes.
bool PacketByteMasked(const uint8_t * p, uint32_t nSize, uint32_t nAt);

// Both take the clock capture over while they record or serve it, and give it back in End,
// EndFrame and their destructors, so a case that fails halfway leaves no hook installed.
class Recorder {
public:
    Recorder() = default;
    Recorder(const Recorder &) = delete;
    Recorder & operator=(const Recorder &) = delete;
    ~Recorder();
    // Writes the header.
    bool Open(const std::string & sPath, const std::vector<std::pair<std::string, std::string>> & aConfig);
    // The frame-zero snapshot of pGame and the shared globals' values; starts logging the clock.
    // From here on BeginFrame and Packet log the shared globals that changed before their record.
    void FrameZero(const void * pGame, uint32_t nGameFrame, const std::vector<SharedGlobal> & aShared = {});
    void BeginFrame(uint32_t nGameFrame);
    // The server's turn starts (single player: HandleAnyIncomingPacket, before the frame's packets
    // and the frame): the outside-writable windows that changed since the last turn ended are
    // logged (kOutside). BeginFrame does this too.
    void TurnStart();
    // The server's turn ended (packets taken, the frame and its flush run, or only packets): what
    // the windows hold now is the server's own writing. A turn that took packets and ran no frame
    // may have freed what the last snapshot holds (a handler frees rooms, and with them a grid's
    // row starts): the windows are then found again by a walk of the game the last frame ended
    // with, and a window that is gone is no longer checked (the next frame's table has the truth).
    void TurnEnd();
    // A packet as the server's receive path hands it on: the whole buffer and the size it read.
    // nForm: 0, or 1 + the dequeue mode for a buffer taken at the dequeue (ReplayLog.h).
    void Packet(uint32_t nClientId, const uint8_t * pBuffer, uint32_t nSize, uint8_t nForm = 0);
    void FileRead(const std::string & sName, const void * p, uint32_t n);
    void FileWrite(const std::string & sName, const void * p, uint32_t n);
    void Outgoing(uint32_t nClientId, const std::vector<uint8_t> & aBytes);
    // A clock read the host captured itself (with bCaptureClock off): clock ID, value, and the
    // 1.14d address it returned to (0: not known).
    void ClockRead(uint32_t nClock, uint64_t nValue, uint32_t nCaller = 0);
    // Bytes 1.14d took that nothing wrote (ReplayUnwritten.h): the site and the whole region as it
    // holds it now. Logged by the game's hook while this recorder records (bCaptureUnwritten), or by
    // a host that captures them itself.
    void Unwritten(uint32_t nSite, const void * p, uint32_t n);
    // The state delta of the frame just run.
    void EndFrame(const void * pGame, uint32_t nGameFrame);
    void End();

    // Off: the host logs the clock with ClockRead (a process with no capture hook, e.g. 1.14d).
    bool bCaptureClock = true;
    // Off: the game's unwritten-memory hook is left alone (the host logs with Unwritten, or not at
    // all). On, in a build with the game, Open marks the header (Unwritten::kHeaderKey) and the hook
    // logs from FrameZero to End. Set before Open.
    bool bCaptureUnwritten = true;

    uint32_t Frames() const { return m_nFrames; }
    uint32_t OutsideLogged() const { return m_nOutsideWrites; }   // objects logged in kOutside records
    uint32_t OutsideWindows() const { return (uint32_t)m_aOutside.size(); }  // windows checked now
    uint32_t TurnWalks() const { return m_nTurnWalks; }          // turns of packets only, walked at their end
    uint32_t OutsideDropped() const { return m_nOutsideDropped; }  // windows such a turn left behind
    uint64_t LogBytes() const { return m_tLog.Size(); }
    const Snapshot & Last() const { return m_tPrev; }

private:
    void StopClock();
    void StopUnwritten();
    void WriteShared(bool bAll);
    void TakeOutsideBase();
    void FindOutsideAgain();

    LogWriter m_tLog;
    std::vector<uint32_t> m_aOutside;                    // the windows checked (IDs in m_tPrev)
    std::vector<std::vector<uint8_t>> m_aOutsideBase;    // what each held when the last turn ended
    uint32_t m_nOutsideWrites = 0;
    const void * m_pGame = nullptr;  // the game the last snapshot walked
    bool m_bTurnPackets = false;     // since the last turn ended: a packet was logged
    bool m_bTurnFrame = false;       // since the last turn ended: a frame's snapshot was taken
    uint32_t m_nTurnWalks = 0;
    uint32_t m_nOutsideDropped = 0;
    Snapshot m_tPrev;
    std::vector<SharedGlobal> m_aShared;
    std::vector<std::vector<uint8_t>> m_aSharedLast;
    uint32_t m_nFrames = 0;
    bool m_bClock = false;
    bool m_bUnwritten = false;
};

struct FrameInputs {
    SharedValues aShared;  // the shared globals that changed, set before the frame's packets
    OutsideWrites aOutside;      // outside writes before the frame's packets
    OutsideWrites aOutsideLast;  // outside writes after its packets, before the frame runs
    uint32_t nGameFrame = 0;
    std::vector<PacketIn> aPackets;
};

struct FrameResult {
    uint32_t nGameFrame = 0;
    CompareResult tState;
    uint32_t nPacketMismatches = 0;    // outgoing packets that differ, are missing or extra
    uint32_t nPacketMasked = 0;        // bytes 1.14d never writes that differ: not compared
    std::string sPacketReport;
    uint32_t nClockMismatches = 0;     // clock reads the log could not serve in order
    uint32_t nClockLeft = 0;           // logged clock reads the replay did not make
    std::string sClockFirst;           // the first clock read the log could not serve, and from where
    std::string sClockLeftCallers;     // the 1.14d addresses the reads not made returned to, when logged
    uint32_t nUnwrittenServed = 0;      // unwritten-memory records handed to the game (ReplayUnwritten.h)
    uint32_t nUnwrittenMismatches = 0;  // the game asked at a site or size the next record is not for
    uint32_t nUnwrittenLeft = 0;        // logged records the game never asked for
    std::string sUnwrittenFirst;        // the first mismatch, and what was logged next
    // Reads through a stale-labelled pointer that held a freed or another object (ReplayStale.h),
    // since the last frame's compare.
    std::vector<StaleRead> aStaleReads;
    bool Green() const {
        return tState.nFields == 0 && !tState.bShape && !nPacketMismatches && !nClockMismatches && !nClockLeft && !nUnwrittenMismatches &&
            !nUnwrittenLeft && aStaleReads.empty();
    }
    std::string Report(uint32_t nMax) const;
};

class Player {
public:
    Player() = default;
    Player(const Player &) = delete;
    Player & operator=(const Player &) = delete;
    ~Player();
    bool Open(const std::string & sPath, std::string * psError);
    const LogHeader & Header() const { return m_tHeader; }
    // The log has no end record (the recorder's process exited or was killed): NextFrame stops at
    // its last whole frame; Header().sTruncated says where the log stops.
    bool Truncated() const { return m_tHeader.bTruncated; }
    // The log was written by a recorder of another width (a 32-bit one, read by a 64-bit build):
    // Open rewrote its writings into this build's layout (ReplayWidth.h), and Width() says how.
    bool Widened() const { return m_bWidened; }
    // The log was recorded with another schema: Open matched its records and fields to this tree's
    // by name (ReplayMigrate.h); Migration() says what differs (a warning, not a refusal). Fields
    // the log has no value for are left out of every compare.
    bool Migrated() const { return m_bMigrated; }
    const MigrateStats & Migration() const { return m_tMigration; }
    const WidthStats & Width() const { return m_tWidth; }
    uint32_t RecordedFrameZeroGameFrame() const { return m_nFrameZeroGameFrame; }
    // Writes the frame-zero values of the shared globals back (those named in aShared).
    void RestoreShared(const std::vector<SharedGlobal> & aShared);
    // Sets the shared globals to recorded values; returns how many held another value.
    static uint32_t SetShared(const SharedValues & aValues, const std::vector<SharedGlobal> & aShared);
    // Writes outside writes into the live game (the objects of the last snapshot FrameZero or
    // EndFrame took); returns how many were written. NextFrame has taken them as the recorded
    // state already: a replay that does not apply them differs there.
    uint32_t ApplyOutside(const OutsideWrites & aWrites);
    uint32_t OutsideFailed() const { return m_nOutsideFailed; }  // writes that found no such live object
    // The log is from before windows were written by rows (its schema has no rows= where this one
    // has): its windows hold the elements that followed their start. The compare takes those of a
    // window's cells (the cells the window shares with that run) and leaves the others out.
    bool LinearWindows() const { return m_bLinearWindows; }
    // Compares the fresh game with frame zero; with bResync restores the recorded scalars.
    FrameResult FrameZero(const void * pGame, bool bResync);
    // The next frame's inputs; false at the end of the log. Serves the frame's clock reads from
    // here on, until EndFrame.
    bool NextFrame(FrameInputs * pInputs);
    // Compares the state and the outgoing packets with the recording.
    FrameResult EndFrame(const void * pGame, const std::vector<PacketOut> & aOutgoing, bool bResync);
    // Changes one recorded scalar of the current frame's expected state (for tests of the compare).
    std::vector<std::vector<uint8_t>> & ExpectedBlobs() { return m_aBlobs; }
    const std::vector<Object> & ExpectedObjects() const { return m_aObjects; }
    // The log carries unwritten-memory records (its header has Unwritten::kHeaderKey): NextFrame
    // hands them to the game's hook while the frame runs. Without it the game keeps its own bytes.
    bool ServesUnwritten() const { return m_bServeUnwritten; }
    // The game's hook asking for the next record (ReplayUnwritten.h).
    void ServeUnwritten(uint32_t nSite, void * pBase, uint32_t nSize, uint32_t nFrom, uint32_t nTo);
    // The reads through stale pointers (ReplayStale.h): the game's hooks report here from FrameZero
    // until this player is destroyed, in a build with the game.
    StaleReads & Stale() { return m_tStale; }

    // The files the recording wrote in the frame NextFrame returned (kFileWrite: the character
    // saves), in order. Not part of the frame's compare: the host compares them with what its
    // server wrote (Replay::Game::SaveFiles).
    const std::vector<FileOut> & ExpectedFiles() const { return m_aExpectedFiles; }

    CompareOptions tOptions;

private:
    void StopClock();
    void StopUnwritten();
    void StopStale();
    CompareResult CompareLive(const Snapshot & tLive, bool bResync);

    LogHeader m_tHeader;
    bool m_bWidened = false;
    bool m_bMigrated = false;
    MigrateStats m_tMigration;
    AbsentFields m_aAbsent;
    bool m_bLinearWindows = false;
    Snapshot m_tLive;  // the last live snapshot (for ApplyOutside)
    uint32_t m_nOutsideFailed = 0;
    std::vector<uint32_t> m_aClockCallers;
    WidthStats m_tWidth;
    bool m_bClock = false;
    std::vector<LogRecord> m_aRecords;
    size_t m_nAt = 0;
    std::vector<Object> m_aObjects;
    std::vector<std::vector<uint8_t>> m_aBlobs;
    SharedValues m_aShared;
    std::vector<PacketOut> m_aExpectedOut;
    std::vector<FileOut> m_aExpectedFiles;
    std::deque<std::pair<uint32_t, uint64_t>> m_aClock;
    bool m_bServeUnwritten = false;
    bool m_bUnwrittenHook = false;
    std::deque<std::pair<uint32_t, std::vector<uint8_t>>> m_aUnwritten;  // this frame's, in order
    uint32_t m_nUnwrittenServed = 0;
    uint32_t m_nUnwrittenMismatches = 0;
    std::string m_sUnwrittenFirst;
    uint32_t m_nClockMismatches = 0;
    std::string m_sClockFirst;
    uint32_t m_nFrame = 0;
    uint32_t m_nFrameZeroGameFrame = 0;
    StaleReads m_tStale{nullptr};
    bool m_bStaleHooks = false;
    const LogRecord * m_pDelta = nullptr;
};

// The header's record names and the schema hash for the generated schema.
LogHeader MakeHeader(const std::vector<std::pair<std::string, std::string>> & aConfig);

}  // namespace Replay
