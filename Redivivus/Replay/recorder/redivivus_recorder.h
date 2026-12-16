/* Redivivus' own code, not recovered from any Blizzard binary.
 *
 * redivivus_recorder: the replay recorder (Redivivus/Replay) as a DLL with a plain C ABI, for a
 * host that is not this tree: the original 1.14d Game.exe with a patch DLL (Charon) loading it.
 * It writes the same log the tree's Recorder writes (Redivivus/Replay/ReplayLog.h), with the
 * schema it was built with; replay-dump.ts reads it.
 *
 * The host calls, all on the game thread:
 *   rr_open        once, with the host environment and the log header's config
 *   rr_frame_zero  after the join, with the game (an SGAMEDATA), its frame counter and the shared
 *                  globals (process-wide values game logic reads; the recorder reads them itself)
 *   per frame      rr_packet_in / rr_clock / rr_file_read as they happen,
 *                  rr_packet_out for every send to a client that succeeded (D2Net's
 *                  SendPacketToClient, 0052b330: one call, one record; a failed send is not
 *                  logged, the game sends the list again in a later flush), rr_file_write as the
 *                  server saves,
 *                  then rr_frame after the frame ran AND the flush after it ran (Game.exe:
 *                  QServerDispatchAndCleanup's sFlushClientPackets loop for the game, which
 *                  queues and sends the vital stats): the state delta. A replay runs the same flush
 *                  (Replay::Game::Flush), so a frame's packets are those sent through its flush.
 *   rr_turn_start  at the start of each server turn (Game.exe: HandleAnyIncomingPacket, 0052cfe0,
 *                  which the loop calls before SrvProcessAllGames and the flush), and
 *   rr_turn_end    after it (Game.exe: GameLoopFrame at 0044f167, where the loop goes on to the
 *                  client's frame): optional, a host without them gets one outside-write check per
 *                  frame and every clock read logged. With them, the shared memory the state
 *                  points into that others write (windows into DS1 layers, which single player's
 *                  client writes) is checked at each turn start and its changes logged as an input
 *                  (kOutside, Redivivus/Replay/ReplaySession.h), and clock reads between turns
 *                  (the client's, through D2Common) are not logged.
 *   rr_unwritten   where 1.14d takes memory nothing wrote (Redivivus/Replay/ReplayUnwritten.h; the
 *                  sites are in Source/D2Game/Unwritten.h): the site and the whole region as the
 *                  game holds it there. A host that logs them names them in a header pair
 *                  "unwritten" (any value: the sites), which tells a replay to serve them.
 *   rr_close       at the end (or when the game goes away). A log the host never closes gets its
 *                  end record when the DLL is unloaded (FreeLibrary, process exit); one whose
 *                  process is killed stops after the last frame (each frame is flushed to the file)
 *                  and reads as truncated.
 * Clocks (rr_clock): the reads of server code only, as Redivivus' own capture takes them
 * (Redivivus/Replay/ReplayClock.h): made by D2Game or D2Common code but SrvProcessAllGames
 * (0052fc20) and QServerDispatchAndCleanup (0052fd90), the loop drivers a replay does not run;
 * and Fog's GetHighResolutionTime (00410a80) reads when its caller is such code.
 * Each record belongs to the frame that runs next: the frame tick is written before the first
 * record after frame zero or after the last rr_frame. The shared globals that changed are written
 * before the tick (their values when the last frame ended) and before each packet (their values
 * then).
 *
 * The shared globals' names are those of Replay::Game::SharedGlobals (Redivivus/Replay/ReplayGame.h);
 * a replay sets each by name and leaves those a log lacks as they are. Among them the frame period
 * "Frames_TimeBetweenFrames" (Game.exe 0x883d60, written by SetFrameRate: TargetFPS), which the
 * host also passes as a header pair of that name with its value when the log opens.
 *
 * Everything the walk reads that differs between processes comes from rr_host: the txt tables'
 * rows and the 1.14d address of a function (in Game.exe a code pointer IS that address).
 */
#ifndef REDIVIVUS_RECORDER_H
#define REDIVIVUS_RECORDER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && defined(RR_BUILDING)
#define RR_API __declspec(dllexport)
#elif defined(_WIN32)
#define RR_API __declspec(dllimport)
#else
#define RR_API
#endif

#define RR_ABI_VERSION 1u

/* Clock IDs of rr_clock (the log's, Redivivus/Replay/ReplayLog.h). Values: milliseconds for the
 * tick counts, counter ticks for the performance counter, FILETIME units for the SYSTEMTIME reads,
 * seconds for _time32. */
enum rr_clock_id {
    RR_CLOCK_GET_TICK_COUNT = 1,
    RR_CLOCK_TIME_GET_TIME = 2,
    RR_CLOCK_QUERY_PERFORMANCE_COUNTER = 3,
    RR_CLOCK_GET_SYSTEM_TIME = 5,
    RR_CLOCK_GET_LOCAL_TIME = 6,
    RR_CLOCK_TIME32 = 7
};

typedef struct rr_host {
    uint32_t size; /* sizeof(rr_host) */
    void * user;
    /* The rows of txt table `table` (rr_txt_table_name order): base and count; 0 when not loaded. */
    int (*txt_range)(void * user, uint32_t table, const void ** base, uint32_t * count);
    /* The 1.14d Game.exe address of the function `function` points at; 0 when unknown. */
    uint32_t (*function_address)(void * user, const void * function);
    /* D2Common's data tables (Game.exe: the D2DataTableTxtStrc at [0x744304]); null when not loaded. */
    const void * (*data_tables)(void * user);
    /* The key of an asset pointer p of kind `kind` (rr: "dt1", "ds1", "animdata", "gossip"; see
     * Redivivus/Replay/schema/game.schema): the name (at most name_size bytes with its NUL), index
     * and byte offset. 0 when not known; null: every asset pointer is written unresolved. */
    int (*asset_key)(void * user, const char * kind, const void * p, char * name, uint32_t name_size, uint32_t * index,
        uint32_t * offset);
} rr_host;

typedef struct rr_shared {
    const char * name;
    const void * address;
    uint32_t size;
} rr_shared;

typedef struct rr_recorder rr_recorder;

/* Where the walk was when it last ran: for a host that catches a fault inside rr_frame_zero or
 * rr_frame (the recorder also writes it to <log>.fault.txt when it sees an access violation). */
typedef struct rr_cursor {
    const char * record;
    const char * field;
    uint32_t address;
} rr_cursor;

RR_API uint32_t rr_abi_version(void);
RR_API uint64_t rr_schema_hash(void);
RR_API uint32_t rr_txt_table_count(void);
RR_API const char * rr_txt_table_name(uint32_t table);
RR_API uint32_t rr_txt_row_size(uint32_t table);
/* The size of a schema record in this build (0 when the schema has none of that name). */
RR_API uint32_t rr_record_size(const char * name);

/* Null when the file cannot be written or host is null. keys/values: `pairs` header entries. */
RR_API rr_recorder * rr_open(const char * path, const rr_host * host, const char * const * keys,
    const char * const * values, uint32_t pairs);
RR_API void rr_frame_zero(rr_recorder * r, const void * game, uint32_t game_frame, const rr_shared * shared,
    uint32_t shared_count);
RR_API void rr_frame(rr_recorder * r, const void * game, uint32_t game_frame);
/* The whole 512-byte receive buffer and the packet's size. form: 0 for the buffer as the in-game
 * handler gets it, 1 + n for the buffer HandleAnyIncomingPacket (0052cfe0) dequeued in its mode n
 * loop (0 setup, 1 in game, 2 system), with the client ID in front (ReplayLog.h). */
RR_API void rr_packet_in(rr_recorder * r, uint32_t client, const void * buffer512, uint32_t size, uint32_t form);
RR_API void rr_packet_out(rr_recorder * r, uint32_t client, const void * bytes, uint32_t size);
RR_API void rr_clock(rr_recorder * r, uint32_t clock, uint64_t value);
/* As rr_clock, with the 1.14d address the read returned to (the clock call's return address, or
 * for Fog's GetHighResolutionTime its caller's): logged beside the value, so a read can be told
 * apart by its caller. */
RR_API void rr_clock_from(rr_recorder * r, uint32_t clock, uint64_t value, uint32_t caller);
RR_API void rr_turn_start(rr_recorder * r);
RR_API void rr_turn_end(rr_recorder * r);
/* Objects logged as outside writes, and clock reads not logged because no turn was open. */
RR_API uint32_t rr_outside_writes(const rr_recorder * r);
RR_API uint32_t rr_clocks_between_turns(const rr_recorder * r);
RR_API void rr_file_read(rr_recorder * r, const char * name, const void * bytes, uint32_t size);
RR_API void rr_file_write(rr_recorder * r, const char * name, const void * bytes, uint32_t size);
/* Memory 1.14d took that nothing wrote: site (a 1.14d address: the return address of the call that
 * copies it, or of the allocation) and the whole region as the game holds it now. */
RR_API void rr_unwritten(rr_recorder * r, uint32_t site, const void * bytes, uint32_t size);
RR_API void rr_close(rr_recorder * r);

/* What has been written: frames (deltas), bytes in the log file so far (compressed, up to the
 * last frame's flush), and the last walk's objects and unresolved pointers (functions the host
 * did not know included). */
typedef struct rr_stats {
    uint32_t frames;
    uint64_t bytes;
    uint32_t objects;
    uint32_t unresolved;
    uint32_t unknown_functions;
} rr_stats;
RR_API void rr_get_stats(const rr_recorder * r, rr_stats * stats);
RR_API rr_cursor rr_walk_cursor(void);

#ifdef __cplusplus
}
#endif

#endif
