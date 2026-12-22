/*
 * Redivivus' own code, not recovered from any Blizzard binary.
 *
 * redivivus/server.h - the Redivivus game server as a library.
 *
 * The library is the 1.14d game server (the QServer, D2Game and the modules it runs) with
 * the realm left to whoever links it. The host supplies the realm through a table of
 * callbacks (rd_realm_callbacks): it validates the join tokens it issued, loads and stores
 * characters, and hears about players entering and leaving and games closing. It creates
 * and closes games through rd_game_create and rd_game_close. The library knows nothing of
 * how the host keeps characters or talks to its realm.
 *
 * Plain C (C89 plus <stdint.h>), no C++ types, fixed-width integers and opaque handles, so
 * any language with a C FFI can use it (a Zig host: @cImport this header).
 *
 * Process model. The engine keeps its state in globals: one server per process, created
 * once, run once. rd_server_run takes over the calling thread (the "server thread") until
 * rd_server_request_stop is called; the host's work on the engine happens in its on_tick
 * callback or in functions it hands to rd_server_post.
 *
 * Thread safety.
 *  - Functions marked [server thread] may only be called on the server thread: from a
 *    realm callback, from on_tick, or from a function run by rd_server_post. Called on any
 *    other thread they return RD_ERR_WRONG_THREAD and do nothing.
 *  - Functions marked [any thread] may be called from any thread at any time between
 *    rd_server_create and rd_server_destroy, including while rd_server_run is running.
 *    rd_server_request_stop is also safe from a signal handler.
 *  - Every realm callback is called on the server thread, never concurrently with another.
 *    A callback must not block for long: every game on the server waits for it. Work that
 *    waits on a network or a store belongs on the host's own thread, answered later through
 *    an [any thread] function (rd_character_deliver, rd_server_post).
 *  - The log callback is called on whichever thread logs, which is the server thread except
 *    for errors reported by [any thread] functions.
 *
 * Strings are NUL-terminated and in the engine's 8-bit encoding (ASCII for names). Pointers
 * handed to a callback are valid only for the duration of that callback.
 *
 * What the engine still does on its own: a broken invariant inside the game halts the
 * process with the engine's own error report (as Game.exe did), and a full server refuses
 * new games. The library does not catch either.
 */
#ifndef REDIVIVUS_SERVER_H
#define REDIVIVUS_SERVER_H

#include <stddef.h>
#include <stdint.h>

/* The version of this interface. Bumped on every change a host built against an earlier
 * header could notice; rd_server_create refuses a config whose api_version differs. */
#define RD_SERVER_API_VERSION 1

/* Symbol visibility. Define RD_SERVER_STATIC when linking the static library on Windows. */
#if defined(_WIN32) && !defined(RD_SERVER_STATIC)
#  if defined(RD_SERVER_BUILD)
#    define RD_SERVER_API __declspec(dllexport)
#  else
#    define RD_SERVER_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define RD_SERVER_API __attribute__((visibility("default")))
#else
#  define RD_SERVER_API
#endif

/* Calling convention of every function and callback: the platform's C one. */
#if defined(_WIN32) && !defined(_WIN64)
#  define RD_CALL __cdecl
#else
#  define RD_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------------------
 * Results. Every function that can fail returns one of these; 0 is success.
 * ------------------------------------------------------------------------------------- */
typedef int32_t rd_result;
#define RD_OK                   0
#define RD_ERR_INVALID_ARGUMENT (-1)  /* a NULL that may not be NULL, a value out of range */
#define RD_ERR_VERSION          (-2)  /* config.api_version is not RD_SERVER_API_VERSION */
#define RD_ERR_STATE            (-3)  /* wrong lifecycle stage (run twice, create twice, ...) */
#define RD_ERR_WRONG_THREAD     (-4)  /* a [server thread] function called on another thread */
#define RD_ERR_DATA             (-5)  /* the game data (MPQs, tables) did not load */
#define RD_ERR_FULL             (-6)  /* max_games reached, or the engine has no room */
#define RD_ERR_NAME_TAKEN       (-7)  /* a game of that name is already running */
#define RD_ERR_NOT_FOUND        (-8)  /* no game, player or request with that id */
#define RD_ERR_ENGINE           (-9)  /* the engine refused (it logged why) */
#define RD_ERR_NO_MEMORY        (-10)
#define RD_ERR_UNSUPPORTED      (-11) /* a config value this build cannot honour */

/* Returns a short English description of a result code. Never NULL. [any thread] */
RD_SERVER_API const char * RD_CALL rd_result_string(rd_result result);

/* Returns the RD_SERVER_API_VERSION the library was built with. [any thread] */
RD_SERVER_API uint32_t RD_CALL rd_server_api_version(void);

/* ---------------------------------------------------------------------------------------
 * Handles and limits.
 * ------------------------------------------------------------------------------------- */
typedef struct rd_server rd_server;  /* the one server of the process */

/* A game is named by its id: the engine's 16-bit server token, 1..65535. It is what a
 * client presents when it joins (the game token of the 0x68 game logon), what every
 * callback names a game by, and never reused while the game runs. */
typedef uint32_t rd_game_id;

/* A pending character load, named in rd_character_request and answered with
 * rd_character_deliver or rd_character_refuse. */
typedef uint64_t rd_request_id;

#define RD_GAME_NAME_MAX      16 /* bytes, including the NUL: names of up to 15 characters */
#define RD_GAME_PASSWORD_MAX  16
#define RD_GAME_DESC_MAX      32
#define RD_CHAR_NAME_MAX      16
#define RD_ACCOUNT_NAME_MAX   48
#define RD_AREA_NAME_MAX      128 /* bytes of rd_player_info.area_name, including the NUL */
#define RD_CHARACTER_SAVE_MAX 8192 /* bytes of .d2s the engine accepts for one character */

/* Games one process can run at once. Fog keeps eight memory-pool managers, one of them the
 * global one, and every game takes one; an eighth game would halt the process, so the
 * library refuses it instead. */
#define RD_ENGINE_MAX_GAMES   7

/* Log levels, most severe first. */
#define RD_LOG_ERROR 0
#define RD_LOG_WARN  1
#define RD_LOG_INFO  2
#define RD_LOG_DEBUG 3

/* Character classes as the engine numbers them (char_class below). */
#define RD_CLASS_AMAZON      0
#define RD_CLASS_SORCERESS   1
#define RD_CLASS_NECROMANCER 2
#define RD_CLASS_PALADIN     3
#define RD_CLASS_BARBARIAN   4
#define RD_CLASS_DRUID       5
#define RD_CLASS_ASSASSIN    6

/* Character status bits (the .d2s status byte, char_status below). */
#define RD_STATUS_HARDCORE  0x04
#define RD_STATUS_DEAD      0x08
#define RD_STATUS_EXPANSION 0x20
#define RD_STATUS_LADDER    0x40

/* ---------------------------------------------------------------------------------------
 * The realm: what the host provides.
 *
 * Every pointer may be NULL. A NULL callback means "no realm answer": validate_join NULL
 * refuses every join, load_character NULL refuses every character, and the notifications
 * are simply not sent. `user` is handed back unchanged as each callback's first argument.
 * ------------------------------------------------------------------------------------- */

/* A client asks to join a game: the engine has checked the name, the class and that the
 * game exists, and asks the realm whether the client may enter. */
typedef struct rd_join_request {
    rd_game_id game_id;     /* the game the client asks for (the token in its game logon) */
    uint32_t game_hash;     /* the game hash in its game logon, as the realm issued it */
    const char * char_name; /* the character the client says it plays */
} rd_join_request;

/* What the host answers a join it admits with. */
typedef struct rd_join_grant {
    /* The account the character belongs to, NUL-terminated. The engine keeps it with the
     * client and every later callback for this player (load, save, enter, leave) carries
     * it, so a host keys its characters by it. Zero-filled on entry. */
    char account_name[RD_ACCOUNT_NAME_MAX];

    /* The character's guild as the realm knows it, which every player in the game is shown
     * (the engine sends it with the player, 0x5B; the party screen draws "Name {TAG}"). Applied
     * when the character loads, over what its save carries. guild_tag: up to 4 characters,
     * NUL-padded; all NUL keeps the save's tag. guild_flags: the guild's flags word (which the
     * 0x5B carries beside the tag); 0 keeps the save's. Zero-filled on entry.
     * These came after the first release: the grant is the library's, so a host writes them
     * only when rd_server_config_size() >= RD_SERVER_CONFIG_SIZE_V2 (an older library's grant
     * ends at account_name). */
    char guild_tag[4];
    uint16_t guild_flags;
} rd_join_grant;

/* The engine wants a character's save: the client passed validate_join and is in the game,
 * waiting for its character. */
typedef struct rd_character_request {
    rd_request_id request_id; /* answer with rd_character_deliver/rd_character_refuse */
    rd_game_id game_id;
    uint32_t client_id;       /* the engine's connection id of the client */
    const char * char_name;
    const char * account_name; /* as validate_join granted it */
} rd_character_request;

/* The engine saved a character: the .d2s it wants stored. */
typedef struct rd_character_save {
    rd_game_id game_id;        /* 0 when the engine did not say (a save outside a game) */
    const char * char_name;
    const char * account_name;
    const uint8_t * data;      /* the whole .d2s, its checksum already set by the engine */
    uint32_t size;             /* bytes at data */
} rd_character_save;

/* A player, as the enter, leave and update notifications describe it. */
typedef struct rd_player_info {
    rd_game_id game_id;
    const char * char_name;
    const char * account_name; /* "" when the engine did not carry it */
    uint32_t char_class;       /* RD_CLASS_* */
    uint32_t char_level;       /* 0 when the player never got a unit (left while loading) */
    uint32_t char_status;      /* RD_STATUS_* bits */
    uint64_t experience;       /* 0 where the engine does not report it */
    /* Where the player is: the act (0 for Act I) and the area (the level's id in Levels.txt,
     * 1 the Rogue Encampment). Set in on_player_chat only; 0 in the other notifications. They
     * came after the first release, so read them only there: a library older than this header
     * never calls on_player_chat, and its other notifications pass a struct that ends before
     * them. */
    uint32_t act;
    uint32_t area;
    /* Where in the area, in the engine's map coordinates (subtiles), and the area's name in the
     * game's language as UTF-8 ("" when the area is unknown). Set in on_player_chat only, with
     * act and area, and read as they are. */
    int32_t x;
    int32_t y;
    const char * area_name;
} rd_player_info;

/* A game ended: the engine destroyed it (it emptied and timed out, or rd_game_close). */
typedef struct rd_game_closed {
    rd_game_id game_id;
    uint32_t expansion;        /* 1 for an expansion (D2XP) game, 0 for classic (D2DV) */
    uint32_t players_spawned;  /* players the game created over its life */
    uint32_t seconds;          /* how long the game ran, in game time */
} rd_game_closed;

/* A join the engine refused. */
typedef struct rd_join_refusal {
    rd_game_id game_id;        /* the game the client asked for; 0 when not known */
    uint32_t client_id;        /* the engine's connection id of the client */
    const char * char_name;    /* the name the client sent (at most 15 characters); "" when none */
    const char * account_name; /* as validate_join granted it; "" before the realm was asked */
    uint32_t reason;           /* RD_JOIN_REFUSED_* */
} rd_join_refusal;

/* Why (rd_join_refusal.reason). Below 0x100: the reason of the 0xB4 the engine sent the client,
 * which shows it as a message (after the character load: a character the game does not take). */
#define RD_JOIN_REFUSED_SOFTCORE_CHARACTER 0x13  /* a softcore character in a hardcore game */
#define RD_JOIN_REFUSED_HARDCORE_CHARACTER 0x14  /* a hardcore character in a softcore game */
#define RD_JOIN_REFUSED_DEAD_CHARACTER     0x15  /* a dead hardcore character */
#define RD_JOIN_REFUSED_CLASSIC_CHARACTER  0x17  /* a classic character in an expansion game */
#define RD_JOIN_REFUSED_EXPANSION_CHARACTER 0x18 /* an expansion character (or class) in a classic game */
/* Other values below 0x100 are the character load's own error (the .d2s did not load).
 * From 0x100: the game logon's checks, which refuse without a word to the client. */
#define RD_JOIN_REFUSED_NAME_LENGTH        0x101 /* the name is empty, or 16 characters or more */
#define RD_JOIN_REFUSED_LANGUAGE           0x102 /* a language code of 14 or more */
#define RD_JOIN_REFUSED_CONNECTION_IN_USE  0x103 /* the connection already plays a character */
#define RD_JOIN_REFUSED_NAME_IN_USE        0x104 /* a character of that name is on the server */
#define RD_JOIN_REFUSED_NO_GAME            0x105 /* no game has the id the client asked for */
#define RD_JOIN_REFUSED_CLASS              0x106 /* not a character class */
#define RD_JOIN_REFUSED_NAME_CHARACTERS    0x107 /* the name has a character a name may not have */
#define RD_JOIN_REFUSED_REALM              0x108 /* validate_join said no (or there is none) */
#define RD_JOIN_REFUSED_GAME_FULL          0x109 /* the game holds its max_players (validate_join
                                                  * was not asked) */

typedef struct rd_realm_callbacks {
    void * user;

    /* A client asks to join. Return 1 to admit it (and fill grant->account_name), 0 to
     * refuse; a refused client is disconnected by the engine. Called during the client's
     * game logon, synchronously: answer from what the host already knows (the join it
     * authorised a moment ago), not from a slow store. */
    int32_t (RD_CALL * validate_join)(void * user, const rd_join_request * request,
                                      rd_join_grant * grant);

    /* The engine wants the character's .d2s. Answer later, from any thread, with
     * rd_character_deliver (or rd_character_refuse); the library hands it to the engine on
     * the server thread's next pass. The client waits at its loading screen meanwhile and
     * the engine drops it after three minutes without an answer. Answering inside this
     * callback is allowed too: the answer is queued the same way. */
    void (RD_CALL * load_character)(void * user, const rd_character_request * request);

    /* The engine saved a character: store save->data. Called on every change (every
     * save_interval_frames in a game, on leave and when the server stops) and only when the
     * save changed. Synchronous: copy what you need before returning. */
    void (RD_CALL * save_character)(void * user, const rd_character_save * save);

    /* The engine checked a character it would have saved and found it unchanged: the
     * realm's copy is current and the player is still here, so a lock the realm keeps on
     * the character can be renewed. */
    void (RD_CALL * character_unchanged)(void * user, const char * char_name,
                                         const char * account_name);

    /* A join failed after validate_join admitted it (the game was full, the client
     * vanished): a lock the realm took on the character for this join can be released. */
    void (RD_CALL * release_character)(void * user, rd_game_id game_id, const char * char_name,
                                       const char * account_name);

    /* A player is in the game: loaded, placed, visible to the others. */
    void (RD_CALL * on_player_enter)(void * user, const rd_player_info * player);

    /* A player left the game (or its connection was dropped). The character's last save,
     * if it changed, was sent to save_character before this. */
    void (RD_CALL * on_player_leave)(void * user, const rd_player_info * player);

    /* A player's level changed (a level up). */
    void (RD_CALL * on_player_update)(void * user, const rd_player_info * player);

    /* The engine reports a character's ladder standing: level and experience, after a save. */
    void (RD_CALL * on_ladder_update)(void * user, const rd_player_info * player);

    /* A game ended. Its id may be reused by a later game. */
    void (RD_CALL * on_game_close)(void * user, const rd_game_closed * game);

    /* Called once per pass of the server loop (about every 10 to 40 ms), on the server
     * thread: the place to create and close games, deliver what the host prepared, and
     * publish presence. Return nonzero to ask the server to stop (as rd_server_request_stop). */
    int32_t (RD_CALL * on_tick)(void * user);

    /* The fields below came after the first release of this version: the library reads them
     * only from a host that says it has them, through rd_server_config.realm_size. */

    /* The engine refused a join: every refusal, whatever stage it came at, the game logon's
     * checks (which tell the client nothing) and the 0xB4 refusals (which the client shows). */
    void (RD_CALL * on_join_refused)(void * user, const rd_join_refusal * refusal);

    /* A client's game logon asks for a character whose name another client still holds, and
     * that client's connection is gone: the seat a player leaves outlives its socket by a
     * second or two, so a character coming straight back is refused (NAME_IN_USE) until the
     * engine's timeout ends it. Return 1 when the join is one the realm issued: the old seat
     * is ended as that timeout ends it (saved first, the others told) and the logon goes on.
     * 0, or no callback: refused, as the engine always did. Not asked when the holder's
     * connection is still open: that is the character being played, and its second login is
     * refused. Server thread, during the logon: answer from what the host knows. */
    int32_t (RD_CALL * release_stale_seat)(void * user, const char * char_name);

    /* A player said something: a line to the game (whisper_to "") or a whisper to whisper_to,
     * after the engine checked it and before anyone hears it. player carries the act and the
     * area. Return 1 to take the line: nobody hears it, and a whisper to a name nobody plays
     * gets no "not in game" (answer with rd_player_message). 0: the game delivers it as
     * always. Server thread, inside the game's frame: no waiting here. */
    int32_t (RD_CALL * on_player_chat)(void * user, const rd_player_info * player, const char * text,
                                       const char * whisper_to);
} rd_realm_callbacks;

/* The size of rd_realm_callbacks as the first release of RD_SERVER_API_VERSION 1 had it,
 * through on_tick. */
#define RD_REALM_CALLBACKS_SIZE_V1 (offsetof(rd_realm_callbacks, on_join_refused))

/* ---------------------------------------------------------------------------------------
 * Configuration and lifecycle.
 * ------------------------------------------------------------------------------------- */

typedef void (RD_CALL * rd_log_fn)(void * user, int32_t level, const char * message);

typedef struct rd_server_config {
    uint32_t api_version;   /* RD_SERVER_API_VERSION */
    uint32_t struct_size;   /* sizeof(rd_server_config) */

    /* The folder holding the 1.14d MPQs (d2data.mpq, d2exp.mpq, patch_d2.mpq). NULL: the
     * platform's own search (D2_MPQ_DIR, beside the program, the install folder). On
     * Windows the library makes it the process's current directory for the data load. */
    const char * data_dir;

    /* Where game clients connect. The engine's listener binds every IPv4 interface, on TCP
     * listen_port; 0 is 4000, the port the client expects. listen_address NULL, "" or
     * "0.0.0.0": that alone. "::": IPv6 as well, on the same port (dual stack): the library
     * listens on [::] and passes each IPv6 connection to the engine over 127.0.0.1, so the
     * engine sees every IPv6 client as 127.0.0.1 and its per-address limit and ban list treat
     * them as one address (set connections_per_ip negative). Anything else (the engine binds
     * no single address) is RD_ERR_UNSUPPORTED. A port already taken shows as no client ever
     * connecting: the engine logs it, the library cannot tell. */
    const char * listen_address;
    uint16_t listen_port;

    /* The most games the server runs at once; rd_game_create refuses beyond it with
     * RD_ERR_FULL. 0, or anything above RD_ENGINE_MAX_GAMES: RD_ENGINE_MAX_GAMES. */
    uint32_t max_games;

    /* Extra words for the engine's command line (as d2host passes its own, for example
     * "-direct -txt" or "-log"). NULL for none. */
    const char * engine_args;

    /* Where the library and the engine report. NULL: lines on stdout. */
    rd_log_fn log;
    void * log_user;

    /* The fields below came after the first release of this version. A host built against
     * an earlier header passes a smaller struct_size (RD_SERVER_CONFIG_SIZE_V1 at least),
     * and the library takes the default for every field past it. A library older than the
     * header ignores them: a host that depends on one checks rd_server_config_size(). */

    /* Connections the engine accepts from one IP address at once (Fog's per-address limit,
     * which the engine's host sets through D2Net's SetPlayersCount). 0: the engine's own
     * default for a game server, 1. A positive number: that many. Negative: no limit.
     * Over the limit the engine closes the new connection without a word, and drops the
     * client already connected from that address with it; it also bans an address that
     * reconnects more than 2 * limit + 3 times in 15 seconds (not at all with no limit).
     * A host whose clients reach it through one address (a proxy, a NAT, a realm edge,
     * clients on the same machine) sets it negative, or every second client is dropped. */
    int32_t connections_per_ip;

    /* 1: send the game stream raw: the client is greeted with 0xAF00 instead of 0xAF01, and
     * every packet goes out as it is, without the Huffman compression and the length
     * prefix. A stock client reads it (0xAF00 is what puts it in its unframed receive path,
     * as on a single-player connection). For a realm edge that greets the client itself and
     * passes the stream through unframed. 0: the Battle.net stream, compressed. */
    uint32_t raw_stream;

    /* How often the engine saves every player of a game while it runs, in game frames (25 a
     * second, counted per game from its creation): every save_interval_frames frames each
     * player's character goes to save_character, or to character_unchanged when it did not
     * change. 0: the engine's own 8192 frames, about five and a half minutes. Any value from 1
     * on is taken as it is; saves are cheap when nothing changed, a few seconds is reasonable.
     * Leaving a game and the server's stop save as they always do. */
    uint32_t save_interval_frames;

    /* How long a game nobody plays in is kept, in milliseconds, before the engine destroys it
     * (on_game_close tells): from the moment it was found empty, so a player who left can come
     * back to it as it was. 0: the engine's own 300000, five minutes. The engine also destroys
     * at once an empty game 1500 to 7500 frames old (one to five minutes), unless
     * keep_young_games says otherwise. rd_server_set_empty_game_idle changes it while the
     * server runs. */
    uint32_t empty_game_idle_ms;

    /* sizeof(rd_realm_callbacks) as the host was built, which rd_server_config_init sets: the
     * library reads the realm table this far and takes every callback past it as NULL. 0 (or
     * a config too short to have this field): RD_REALM_CALLBACKS_SIZE_V1, the first release's
     * table. A nonzero value below that: RD_ERR_INVALID_ARGUMENT. */
    uint32_t realm_size;

    /* Archives the server opens after the game's own (d2data.mpq, d2exp.mpq, patch_d2.mpq),
     * each a file name in data_dir or a path, at priorities RD_EXTRA_ARCHIVE_PRIORITY,
     * RD_EXTRA_ARCHIVE_PRIORITY + 1, ...: above patch_d2.mpq's 5000, so a file found in one is
     * read from it rather than from the game's, and of two the later one wins. An archive that
     * does not open fails rd_server_run with RD_ERR_DATA. At most RD_MAX_EXTRA_ARCHIVES, each
     * path shorter than 260 bytes, else RD_ERR_INVALID_ARGUMENT. The strings are copied. */
    const char * const * extra_archives;
    uint32_t extra_archive_count;

    /* 1: an empty game of any age is kept for empty_game_idle_ms. 0: the engine's own rule
     * stays as well, which destroys an empty game 1500 to 7500 frames old (one to five
     * minutes) the moment its last player leaves, so a player who left such a game cannot
     * come back to it. */
    uint32_t keep_young_games;

    /* The engine halted: one of its internal checks failed ("Unrecoverable internal error").
     * Called once, on the halting thread, before the engine writes its own report and ends the
     * process: a copy for the host to ship. where is the code that halted, "<file>+0x<offset>"
     * (the program or library file it is in and its offset from that file's load address, for
     * the build's map); line is the halt's line; report the engine's line about it (its address,
     * its line, and what the code knew, if anything). The process ends when it returns. NULL: not
     * called. halt_user is its first argument. */
    void (RD_CALL * on_halt)(void * user, const char * where, int32_t line, const char * report);
    void * halt_user;

    /* 1: run the Pandemonium Event: in Hell the cube's three keys and three organs open
     * their portals from Harrogath, the levels behind them have their bosses, and the three
     * of Uber Tristram think. 1.14d's Game.exe has that part as empty functions, so 0 is
     * the server as 1.14d: the cube refuses the ingredients and no boss is made. */
    uint32_t pandemonium_event;
} rd_server_config;

#define RD_MAX_EXTRA_ARCHIVES 16
#define RD_EXTRA_ARCHIVE_PRIORITY 6000

/* The size of rd_server_config as the first release of RD_SERVER_API_VERSION 1 had it,
 * through log_user: the smallest struct_size the library accepts. */
#define RD_SERVER_CONFIG_SIZE_V1 (offsetof(rd_server_config, connections_per_ip))

/* The size of rd_server_config through halt_user. A library whose rd_server_config_size() is
 * at least this has on_halt, and the other fields of the same release that a host cannot see
 * being read (each says so where it is declared). */
#define RD_SERVER_CONFIG_SIZE_V2 (offsetof(rd_server_config, halt_user) + sizeof(void *))

/* Fills *config with the defaults for this header's version (api_version, struct_size and
 * realm_size set, everything else zero or NULL). [any thread] */
RD_SERVER_API void RD_CALL rd_server_config_init(rd_server_config * config);

/* Returns sizeof(rd_server_config) as the library was built: every field that ends at or
 * before it is honoured. A host built against a newer header compares it with the end of a
 * field it needs (offsetof + sizeof) before relying on it. [any thread] */
RD_SERVER_API uint32_t RD_CALL rd_server_config_size(void);

/* Creates the process's server. Copies *config and *realm (strings included); neither
 * needs to outlive the call. Nothing is loaded or opened yet. Fails with RD_ERR_STATE when
 * a server was already created in this process (even a destroyed one: the engine cannot
 * be started twice). [any thread, once] */
RD_SERVER_API rd_result RD_CALL rd_server_create(const rd_server_config * config,
                                                 const rd_realm_callbacks * realm,
                                                 rd_server ** out_server);

/* Runs the server on the calling thread, which becomes the server thread: loads the game
 * data, opens the listener, then passes over the network and the games until a stop is
 * requested, then saves every player, closes every game and frees the data. Returns
 * RD_OK after a requested stop, RD_ERR_DATA when the data did not load (nothing else was
 * started then), RD_ERR_STATE when called a second time. Blocks for the life of the
 * server. [any thread, once] */
RD_SERVER_API rd_result RD_CALL rd_server_run(rd_server * server);

/* Asks rd_server_run to finish its current pass, shut down and return. Safe from any
 * thread and from a signal handler; a no-op once the server stopped. [any thread] */
RD_SERVER_API void RD_CALL rd_server_request_stop(rd_server * server);

/* Queues fn(user) to run on the server thread at the start of its next pass, in the order
 * posted. The way for a host thread (a realm connection, a queue consumer) to create
 * games or answer anything else that needs the server thread. RD_ERR_STATE once the
 * server has stopped (fn is then not called). [any thread] */
RD_SERVER_API rd_result RD_CALL rd_server_post(rd_server * server, void (RD_CALL * fn)(void * user),
                                               void * user);

/* Sets how long an empty game is kept (rd_server_config.empty_game_idle_ms; 0 is the engine's
 * five minutes) from now on, for every game, including those empty now: a host short of game
 * slots shortens it, and lengthens it again when it has room. [server thread] */
RD_SERVER_API rd_result RD_CALL rd_server_set_empty_game_idle(rd_server * server, uint32_t milliseconds);

/* What the server loop and the engine's pools look like now. */
typedef struct rd_server_stats {
    uint32_t struct_size;          /* set by the caller: sizeof(rd_server_stats) */
    uint64_t passes;               /* passes of the server loop since it started */
    uint64_t busy_passes;          /* of those, the passes that ran a game frame (40 ms each) */
    uint32_t last_pass_us;         /* what the last pass took, sleep and on_tick left out */
    uint32_t max_pass_us;          /* the longest pass since the server started */
    uint32_t pool_managers_in_use; /* Fog's memory-pool managers taken: the global one, and one per game */
    uint32_t pool_managers_total;  /* how many Fog has (8); a game needs a free one */
} rd_server_stats;

/* The first release's size of rd_server_stats: the smallest struct_size accepted. */
#define RD_SERVER_STATS_SIZE_V1 (sizeof(rd_server_stats))

/* Fills *out (as far as out->struct_size, which the caller sets). A pass whose work nears
 * 40 ms is a server at the end of its frame budget: every game on it falls below 25 frames
 * a second. RD_ERR_INVALID_ARGUMENT for a struct_size below RD_SERVER_STATS_SIZE_V1.
 * [server thread] */
RD_SERVER_API rd_result RD_CALL rd_server_get_stats(rd_server * server, rd_server_stats * out);

/* Frees the server. Call after rd_server_run returned, or instead of it. Queued posts and
 * deliveries are dropped. [any thread, once] */
RD_SERVER_API void RD_CALL rd_server_destroy(rd_server * server);

/* ---------------------------------------------------------------------------------------
 * Games. [server thread]
 * ------------------------------------------------------------------------------------- */

typedef struct rd_game_params {
    const char * name;        /* 1..15 characters, unique among the running games */
    const char * password;    /* NULL or "" for none; up to 15 characters */
    const char * description; /* NULL or ""; up to 31 characters */
    uint32_t difficulty;      /* 0 normal, 1 nightmare, 2 hell */
    uint32_t expansion;       /* 1: an expansion game (only expansion characters join) */
    uint32_t hardcore;        /* 1: hardcore */
    uint32_t ladder;          /* 1: a ladder game (only ladder characters join, and only these) */

    /* The fields below came after the first release of this version. Only rd_game_create_ex
     * reads them, up to the params_size the host passes; rd_game_create reads the fields
     * above and nothing past them, as a host built against the first release has them. */

    /* The most players the game takes. A client that asks to join it while it holds that many
     * is refused before validate_join is asked (on_join_refused: RD_JOIN_REFUSED_GAME_FULL):
     * the engine takes no further part in its join, as with a refusal of validate_join. 0, or more than the engine holds: the engine's own
     * limit (eight players; a build of the engine may hold more), which rd_game_info reports in
     * max_players. */
    uint32_t max_players;

    /* The game's seed: its maps (every act is generated from it) and the start of its random
     * numbers. Two games of one seed, difficulty and type have the same maps. 0: a random seed,
     * as the engine rolls one for every game. 0xFFFFFFFF is RD_ERR_INVALID_ARGUMENT (the engine
     * keeps it to mean "random"). rd_game_info reports the seed a game has in seed. */
    uint32_t seed;
} rd_game_params;

/* The size of rd_game_params as the first release of RD_SERVER_API_VERSION 1 had it, through
 * ladder: the smallest params_size rd_game_create_ex accepts. */
#define RD_GAME_PARAMS_SIZE_V1 (offsetof(rd_game_params, max_players))

/* Creates a game and stores its id in *out_game_id. Fails with RD_ERR_NAME_TAKEN when a
 * game of that name runs, RD_ERR_FULL at max_games or when the engine has no game slot,
 * RD_ERR_ENGINE when the engine refused. A game nobody joins is destroyed by the engine
 * after empty_game_idle_ms (on_game_close tells). Reads the first release's fields of *params
 * (through ladder): the game takes the engine's limit of players. [server thread] */
RD_SERVER_API rd_result RD_CALL rd_game_create(rd_server * server, const rd_game_params * params,
                                               rd_game_id * out_game_id);

/* As rd_game_create, reading *params up to params_size bytes (sizeof(rd_game_params) for a
 * host built against this header): the fields past it take their defaults. A params_size
 * below RD_GAME_PARAMS_SIZE_V1 is RD_ERR_INVALID_ARGUMENT. [server thread] */
RD_SERVER_API rd_result RD_CALL rd_game_create_ex(rd_server * server, const rd_game_params * params,
                                                  uint32_t params_size, rd_game_id * out_game_id);

/* Closes a game now: every player in it is saved (save_character) and disconnected, then
 * the game is destroyed (on_player_leave for each player, then on_game_close).
 * RD_ERR_NOT_FOUND when no such game runs. [server thread] */
RD_SERVER_API rd_result RD_CALL rd_game_close(rd_server * server, rd_game_id game_id);

typedef struct rd_game_info {
    rd_game_id game_id;
    char name[RD_GAME_NAME_MAX];
    char password[RD_GAME_PASSWORD_MAX];
    char description[RD_GAME_DESC_MAX];
    uint32_t difficulty;
    uint32_t expansion;
    uint32_t hardcore;
    uint32_t ladder;
    uint32_t players;         /* clients in the game now */
    uint32_t game_seconds;    /* game time since the game was created, in 4-second steps */

    /* The fields below came after the first release of this version: rd_game_list_ex and
     * rd_game_get_ex write them, up to the info_size the host passes; rd_game_list and
     * rd_game_get write the fields above and nothing past them. */

    /* The most players the game takes (rd_game_params.max_players, or the engine's limit). */
    uint32_t max_players;

    /* The game's seed (rd_game_params.seed, or the one the engine rolled): what a host records
     * to make the same maps again. */
    uint32_t seed;
} rd_game_info;

/* The size of rd_game_info as the first release of RD_SERVER_API_VERSION 1 had it, through
 * game_seconds: what rd_game_list and rd_game_get write, and the smallest info_size the _ex
 * functions accept. */
#define RD_GAME_INFO_SIZE_V1 (offsetof(rd_game_info, max_players))

/* Writes up to `capacity` running games to out[] and returns how many were written
 * (0 on a wrong thread or a NULL out with nonzero capacity). With out NULL and capacity 0
 * it returns how many games run. Each entry is the first release's rd_game_info
 * (RD_GAME_INFO_SIZE_V1 bytes apart). [server thread] */
RD_SERVER_API uint32_t RD_CALL rd_game_list(rd_server * server, rd_game_info * out, uint32_t capacity);

/* Fills *out for one game, its first release's fields only. RD_ERR_NOT_FOUND when no such
 * game runs. [server thread] */
RD_SERVER_API rd_result RD_CALL rd_game_get(rd_server * server, rd_game_id game_id, rd_game_info * out);

/* As rd_game_list, with entries info_size bytes long and info_size bytes apart
 * (sizeof(rd_game_info) for a host built against this header); the bytes of an entry past
 * the fields this library knows are zeroed. An info_size below RD_GAME_INFO_SIZE_V1 writes
 * nothing and returns 0. [server thread] */
RD_SERVER_API uint32_t RD_CALL rd_game_list_ex(rd_server * server, rd_game_info * out, uint32_t capacity,
                                               uint32_t info_size);

/* As rd_game_get, filling info_size bytes at out. An info_size below RD_GAME_INFO_SIZE_V1 is
 * RD_ERR_INVALID_ARGUMENT. [server thread] */
RD_SERVER_API rd_result RD_CALL rd_game_get_ex(rd_server * server, rd_game_id game_id, rd_game_info * out,
                                               uint32_t info_size);

/* ---------------------------------------------------------------------------------------
 * Players and characters.
 * ------------------------------------------------------------------------------------- */

/* Answers a load_character request with the character's .d2s (size bytes at data, at most
 * RD_CHARACTER_SAVE_MAX). The bytes are copied; the engine gets them on the server
 * thread's next pass. RD_ERR_NOT_FOUND for a request that is not pending (answered
 * already, or its client left). [any thread] */
RD_SERVER_API rd_result RD_CALL rd_character_deliver(rd_server * server, rd_request_id request_id,
                                                     const uint8_t * data, uint32_t size);

/* Answers a load_character request with "no such character": the engine disconnects the
 * client. [any thread] */
RD_SERVER_API rd_result RD_CALL rd_character_refuse(rd_server * server, rd_request_id request_id);

/* Disconnects the player playing char_name, in whatever game it is (saving it first, as a
 * leave does). RD_ERR_NOT_FOUND when nobody plays it here. [server thread] */
RD_SERVER_API rd_result RD_CALL rd_player_kick(rd_server * server, const char * char_name);

/* Shows the player playing char_name one line in its chat. from NULL or "": a game message, in
 * gold, with no name before it. Otherwise a whisper from that name (at most 15 characters),
 * which the player can answer with /w (and on_player_chat hears the answer). text is cut at
 * 255 bytes. RD_ERR_NOT_FOUND when nobody plays it here (or its client is not in a game yet).
 * Allowed inside on_player_chat. [server thread] */
RD_SERVER_API rd_result RD_CALL rd_player_message(rd_server * server, const char * char_name, const char * from,
                                                  const char * text);

#ifdef __cplusplus
}  /* extern "C" */
#endif

#endif /* REDIVIVUS_SERVER_H */
