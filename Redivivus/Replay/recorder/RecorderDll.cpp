// Redivivus' own code, not recovered from any Blizzard binary.
//
// redivivus_recorder.dll: the C ABI over Replay::Recorder (redivivus_recorder.h).
#define RR_BUILDING 1
#include "Redivivus/Replay/recorder/redivivus_recorder.h"

#include <stdio.h>
#include <string.h>

#include <string>
#include <utility>
#include <vector>

#include "Redivivus/Replay/ReplayHost.h"
#include "Redivivus/Replay/ReplaySchema.h"
#include "Redivivus/Replay/ReplaySession.h"
#include "Redivivus/Replay/ReplayState.h"

#if defined(_WIN32)
#include <windows.h>
#endif

struct rr_recorder {
    Replay::Recorder tRecorder;
    rr_host tHost;
    std::string sPath;
    // The shared globals as the host named them, and the copy the Recorder reads: taken when a
    // frame ends (written before the next tick) and before each packet.
    std::vector<rr_shared> aHostShared;
    std::vector<std::string> aSharedNames;
    std::vector<uint8_t> aSharedCopy;
    uint32_t nNextFrame = 0;
    bool bFrameZero = false;
    bool bTickOpen = false;
    bool bTurns = false;   // the host marks the server's turns (rr_turn_start)
    bool bInTurn = false;
    uint32_t nClocksBetweenTurns = 0;
};

namespace {

rr_recorder * gpWalking = nullptr;  // the recorder whose walk runs now (for the fault note)

// The logs open now. A host that never calls rr_close (its process exits in game: Charon has no
// exit hook) still leaves a whole log: when the DLL is unloaded, at FreeLibrary or at process exit,
// each one gets its end record. A process that is killed runs nothing; its log stops after the
// last frame the recorder flushed, and readers take it as truncated (ReplayLog.h).
struct OpenLogs {
    std::vector<rr_recorder *> a;
    ~OpenLogs() {
        for (rr_recorder * r : a) {
            r->tRecorder.End();
        }
        a.clear();
    }
};
OpenLogs gtOpen;

#if defined(_WIN32)

// An access violation inside a walk: the walk read memory of the host's game through a pointer the
// schema says is live and it is not. Note where, then let the fault go on to the host's handlers.
LONG CALLBACK OnFault(EXCEPTION_POINTERS * p) {
    if (!gpWalking || p->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    rr_recorder * r = gpWalking;
    gpWalking = nullptr;
    const std::string sNote = r->sPath + ".fault.txt";
    if (FILE * f = fopen(sNote.c_str(), "w")) {
        const Replay::WalkCursor & c = Replay::gtWalkCursor;
        fprintf(f, "access violation in the state walk\nrecord %s\nfield %s\nrecord address 0x%08x\nread address 0x%08x\nframe %u\n",
            c.szRecord ? c.szRecord : "?", c.szField ? c.szField : "?", (unsigned)c.nAddr,
            (unsigned)p->ExceptionRecord->ExceptionInformation[1], r->nNextFrame);
        fclose(f);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

// The fault note is there only while a walk runs: a handler left behind would outlive the DLL.
struct Walking {
    explicit Walking(rr_recorder * r) {
        gpWalking = r;
#if defined(_WIN32)
        pVeh = AddVectoredExceptionHandler(1, OnFault);
#endif
    }
    ~Walking() {
#if defined(_WIN32)
        if (pVeh) {
            RemoveVectoredExceptionHandler(pVeh);
        }
#endif
        gpWalking = nullptr;
    }
    void * pVeh = nullptr;
};

bool TxtRange(void * pUser, uint32_t nTable, const void ** ppBase, uint32_t * pnCount) {
    const rr_host * h = (const rr_host *)pUser;
    return h->txt_range && h->txt_range(h->user, nTable, ppBase, pnCount) != 0;
}

uint32_t FunctionAddress(void * pUser, const void * pFunction) {
    const rr_host * h = (const rr_host *)pUser;
    return h->function_address ? h->function_address(h->user, pFunction) : 0;
}

const void * DataTables(void * pUser) {
    const rr_host * h = (const rr_host *)pUser;
    return h->data_tables ? h->data_tables(h->user) : nullptr;
}

bool AssetKey(void * pUser, const char * szKind, const void * p, std::string * psName, uint32_t * pnIndex, uint32_t * pnOffset) {
    const rr_host * h = (const rr_host *)pUser;
    char szName[260] = {};
    if (!h->asset_key || !h->asset_key(h->user, szKind, p, szName, sizeof(szName), pnIndex, pnOffset)) {
        return false;
    }
    szName[sizeof(szName) - 1] = 0;
    *psName = szName;
    return true;
}

void UseHost(rr_recorder * r) {
    Replay::HostEnv e;
    e.pUser = &r->tHost;
    e.pfnTxtRange = TxtRange;
    e.pfnFunctionAddress = FunctionAddress;
    e.pfnDataTables = DataTables;
    e.pfnAssetKey = AssetKey;
    Replay::SetHost(e);
}

// The tick of the frame the next records belong to.
void Tick(rr_recorder * r) {
    if (r->bFrameZero && !r->bTickOpen) {
        r->tRecorder.BeginFrame(r->nNextFrame);
        r->bTickOpen = true;
    }
}

// The host's shared globals into the copy the Recorder reads.
void CopyShared(rr_recorder * r) {
    size_t nAt = 0;
    for (const rr_shared & g : r->aHostShared) {
        if (g.address) {
            memcpy(r->aSharedCopy.data() + nAt, g.address, g.size);
        }
        nAt += g.size;
    }
}

std::vector<Replay::SharedGlobal> KeepShared(rr_recorder * r, const rr_shared * a, uint32_t n) {
    size_t nBytes = 0;
    for (uint32_t i = 0; a && i < n; i++) {
        r->aHostShared.push_back(a[i]);
        r->aSharedNames.push_back(a[i].name ? a[i].name : "");
        nBytes += a[i].size;
    }
    r->aSharedCopy.assign(nBytes, 0);
    CopyShared(r);
    std::vector<Replay::SharedGlobal> v;
    size_t nAt = 0;
    for (size_t i = 0; i < r->aHostShared.size(); i++) {
        v.push_back(Replay::SharedGlobal{r->aSharedNames[i], r->aSharedCopy.data() + nAt, r->aHostShared[i].size});
        nAt += r->aHostShared[i].size;
    }
    return v;
}

}  // namespace

extern "C" {

uint32_t rr_abi_version(void) {
    return RR_ABI_VERSION;
}

uint64_t rr_schema_hash(void) {
    return Replay::GeneratedSchema().nHash;
}

uint32_t rr_txt_table_count(void) {
    return Replay::GeneratedSchema().nTxt;
}

const char * rr_txt_table_name(uint32_t table) {
    const Replay::Schema & S = Replay::GeneratedSchema();
    return table < S.nTxt ? S.pTxt[table].szName : nullptr;
}

uint32_t rr_txt_row_size(uint32_t table) {
    const Replay::Schema & S = Replay::GeneratedSchema();
    return table < S.nTxt ? S.pTxt[table].nRowSize : 0;
}

uint32_t rr_record_size(const char * name) {
    const Replay::Schema & S = Replay::GeneratedSchema();
    for (uint32_t i = 0; name && i < S.nRecords; i++) {
        if (strcmp(S.pRecords[i].szName, name) == 0) {
            return S.pRecords[i].nSize;
        }
    }
    return 0;
}

rr_recorder * rr_open(const char * path, const rr_host * host, const char * const * keys, const char * const * values, uint32_t pairs) {
    if (!path || !host || host->size < sizeof(rr_host)) {
        return nullptr;
    }
    rr_recorder * r = new rr_recorder();
    r->tHost = *host;
    r->sPath = path;
    r->tRecorder.bCaptureClock = false;
    r->tRecorder.bCaptureUnwritten = false;
    std::vector<std::pair<std::string, std::string>> aConfig;
    for (uint32_t i = 0; i < pairs; i++) {
        aConfig.emplace_back(keys[i] ? keys[i] : "", values[i] ? values[i] : "");
    }
    aConfig.emplace_back("recorder", "redivivus_recorder.dll, C ABI " + std::to_string(RR_ABI_VERSION));
    if (!r->tRecorder.Open(path, aConfig)) {
        delete r;
        return nullptr;
    }
    gtOpen.a.push_back(r);
    return r;
}

void rr_frame_zero(rr_recorder * r, const void * game, uint32_t game_frame, const rr_shared * shared, uint32_t shared_count) {
    if (!r || r->bFrameZero || !game) {
        return;
    }
    UseHost(r);
    {
        Walking w(r);
        r->tRecorder.FrameZero(game, game_frame, KeepShared(r, shared, shared_count));
    }
    r->bFrameZero = true;
    r->nNextFrame = game_frame;
}

void rr_frame(rr_recorder * r, const void * game, uint32_t game_frame) {
    if (!r || !r->bFrameZero || !game) {
        return;
    }
    Tick(r);
    UseHost(r);
    {
        Walking w(r);
        r->tRecorder.EndFrame(game, game_frame);
    }
    r->bTickOpen = false;
    r->nNextFrame = game_frame;
    CopyShared(r);
}

void rr_packet_in(rr_recorder * r, uint32_t client, const void * buffer512, uint32_t size, uint32_t form) {
    if (!r || !r->bFrameZero || !buffer512) {
        return;
    }
    Tick(r);
    CopyShared(r);
    r->tRecorder.Packet(client, (const uint8_t *)buffer512, size, (uint8_t)form);
}

void rr_packet_out(rr_recorder * r, uint32_t client, const void * bytes, uint32_t size) {
    if (!r || !r->bFrameZero || !bytes || !size) {
        return;
    }
    Tick(r);
    r->tRecorder.Outgoing(client, std::vector<uint8_t>((const uint8_t *)bytes, (const uint8_t *)bytes + size));
}

void rr_clock_from(rr_recorder * r, uint32_t clock, uint64_t value, uint32_t caller) {
    if (!r || !r->bFrameZero) {
        return;
    }
    // Between the server's turns only other code runs on the game thread (single player's client,
    // reading the clock through D2Common): none of it is a server read.
    if (r->bTurns && !r->bInTurn) {
        r->nClocksBetweenTurns++;
        return;
    }
    Tick(r);
    r->tRecorder.ClockRead(clock, value, caller);
}

void rr_clock(rr_recorder * r, uint32_t clock, uint64_t value) {
    rr_clock_from(r, clock, value, 0);
}

void rr_turn_start(rr_recorder * r) {
    if (!r) {
        return;
    }
    r->bTurns = true;
    r->bInTurn = true;
    if (!r->bFrameZero) {
        return;
    }
    // The outside writes go before the tick when it opens now, otherwise before the turn's first
    // packet (or the frame, when the turn takes none).
    {
        Walking w(r);
        r->tRecorder.TurnStart();
    }
    Tick(r);
}

void rr_turn_end(rr_recorder * r) {
    if (!r) {
        return;
    }
    // A host that marks a turn's end marks turns: what runs after it is between turns even before
    // its first turn start (Charon opens the log and takes frame zero at the end of a turn, and
    // single player's client loads its act before the next one starts).
    r->bTurns = true;
    r->bInTurn = false;
    if (r->bFrameZero) {
        Walking w(r);
        r->tRecorder.TurnEnd();
    }
}

uint32_t rr_outside_writes(const rr_recorder * r) {
    return r ? r->tRecorder.OutsideLogged() : 0;
}

uint32_t rr_clocks_between_turns(const rr_recorder * r) {
    return r ? r->nClocksBetweenTurns : 0;
}

void rr_file_read(rr_recorder * r, const char * name, const void * bytes, uint32_t size) {
    if (!r || !r->bFrameZero) {
        return;
    }
    Tick(r);
    r->tRecorder.FileRead(name ? name : "", bytes, size);
}

void rr_file_write(rr_recorder * r, const char * name, const void * bytes, uint32_t size) {
    if (!r || !r->bFrameZero) {
        return;
    }
    Tick(r);
    r->tRecorder.FileWrite(name ? name : "", bytes, size);
}

void rr_unwritten(rr_recorder * r, uint32_t site, const void * bytes, uint32_t size) {
    if (!r || !r->bFrameZero || !bytes) {
        return;
    }
    Tick(r);
    r->tRecorder.Unwritten(site, bytes, size);
}

void rr_close(rr_recorder * r) {
    if (!r) {
        return;
    }
    for (size_t i = 0; i < gtOpen.a.size(); i++) {
        if (gtOpen.a[i] == r) {
            gtOpen.a.erase(gtOpen.a.begin() + (long)i);
            break;
        }
    }
    r->tRecorder.End();
    delete r;
}

void rr_get_stats(const rr_recorder * r, rr_stats * stats) {
    if (!r || !stats) {
        return;
    }
    const Replay::Snapshot & s = r->tRecorder.Last();
    stats->frames = r->tRecorder.Frames();
    stats->bytes = r->tRecorder.LogBytes();
    stats->objects = (uint32_t)s.aObjects.size();
    stats->unresolved = s.tStats.nUnresolved;
    stats->unknown_functions = s.tStats.nUnknownFunctions;
}

rr_cursor rr_walk_cursor(void) {
    const Replay::WalkCursor & c = Replay::gtWalkCursor;
    return rr_cursor{c.szRecord, c.szField, (uint32_t)c.nAddr};
}

}  // extern "C"
