# The server library

Redivivus's game server is a library, `redivivus_server`, with a C API:
[`Redivivus/Server/include/redivivus/server.h`](../Redivivus/Server/include/redivivus/server.h).
It is the 1.14d game server (the QServer, D2Game and the modules it runs) with the realm left
to the program that links it: the host validates join tokens, loads and stores characters and
hears about players and games through a table of callbacks, and creates and closes games
through the API. The library knows nothing of how a host keeps characters or talks to its
realm. `d2host` is the default host on it: no realm, so it refuses every join.

The header documents every function, the threading rules and the lifecycle. In short:

- One server per process (the engine keeps its state in globals), created once and run once.
- `rd_server_run` takes over the calling thread, the server thread, until a stop is requested.
  Engine calls (`rd_game_*`, `rd_player_kick`) are made on that thread: from a realm callback,
  from `on_tick`, or from a function handed to `rd_server_post`.
- `rd_server_post`, `rd_character_deliver`, `rd_character_refuse` and
  `rd_server_request_stop` are safe from any thread, so a host's realm connection can live on
  its own thread.
- The engine listens on every interface, on TCP 4000 or the config's `listen_port`; with
  `listen_address` `"::"` on IPv6 as well.

## The Pandemonium Event

`rd_server_config.pandemonium_event` 1 runs the whole event; 0, the default, is the server as
1.14d. This part is not in 1.14d's `Game.exe`: its data is there (the `cubemain.txt` rows, the
levels, the monsters, their unique mods and the reward of the third death), but the two cube
outputs and the thinks of the three bosses are empty functions, and the levels hold back the
objects the bosses belong to without making any boss. With the setting on:

- the three keys, cubed in Hell in Harrogath, open one of the Matron's Den, the Forgotten Sands
  and the Furnace of Pain, each once a game; the three organs open Uber Tristram, once a game;
- a portal that would cover another red portal opens on the next free place beside the player, and
  with no such place the recipe is refused and the ingredients stay in the cube;
- the levels have Lilith, Uber Duriel, Uber Izual, and in Uber Tristram Uber Mephisto, Uber Diablo
  and Uber Baal;
- those three think, and call their minions while there are few enough about.

The setting is the process's: every game of the server has it. The code is
`Redivivus/Server/PandemoniumEvent.cpp` and the calls to it are under `#if D2_TARGET_SERVER`, so
a client build has none of it (`Redivivus/tools/lint/client-stubs.mjs` checks that).

## The listener

These fields of `rd_server_config` shape what clients meet:

| Field | Default (0) | What it does |
|-|-|-|
| `listen_address` | NULL: every IPv4 interface | `"::"`: IPv6 as well, on the same port. Anything but NULL, `""`, `"0.0.0.0"` and `"::"` is `RD_ERR_UNSUPPORTED`. |
| `listen_port` | 4000 | The TCP port the engine listens on, every interface. |
| `connections_per_ip` | the engine's 1 | Connections accepted from one address at once; negative is no limit. |
| `raw_stream` | the compressed stream | 1: greet with `0xAF00` and send every packet uncompressed and unframed. |

**One connection per address is the engine's default**, and it is what drops joins when a host
runs more than one game: Fog's game server (`QServer98::CreateSocketOnline`) starts with a limit
of one connection per IP address, which the engine's own host raises through D2Net's
`SetPlayersCount` (the client hosting a TCP/IP game sets 8). Over the limit the accept loop
closes the new connection before the client's game logon is read (no `validate_join`, the client
sees a closed socket), and it may disconnect the client already connected from that address with
it; an address that reconnects more than `2 * limit + 3` times in 15 seconds is banned. Every
client behind one address - a proxy, a realm edge, a NAT, clients on the same machine - shares
that one connection. A host whose clients can share an address sets `connections_per_ip` to -1:
no limit, and with it no reconnect ban (both are the engine's, keyed on the same number).

**The raw stream** is the engine's own uncompressed path: `SendPacketToClient`
sends a mode-2 packet as it is, and `0xAF00` is the greeting a single-player connection gets,
which puts a stock client in its unframed receive path. With `raw_stream` every packet takes
that path and each accepted client is greeted with `0xAF00`. The default is the Battle.net
stream: `0xAF01`, then every packet Huffman-compressed behind a one- or two-byte length.

**IPv6** (`"::"`) is the library's, not the engine's: Fog's QServer binds IPv4 only and keeps every
client as an IPv4 address. The library listens on `[::]` on the same port (`IPV6_V6ONLY`, so the
two binds share it; `Redivivus/Server/ServerListen6.c`, plain C on the system's socket headers)
and passes each IPv6 connection through, byte for byte, to the engine at 127.0.0.1. IPv4 clients
reach the engine directly. The engine sees every IPv6 client as 127.0.0.1: its per-address
limit, reconnect ban and hack list treat them as one address, so a dual-stack host sets
`connections_per_ip` to -1, and a refused IPv6 client the engine hack-lists can hold back the
other IPv6 clients while that entry lasts. Without IPv6 on the machine the server logs it and
runs on IPv4.

`connections_per_ip`, `raw_stream` and the fields below came after the first release of `RD_SERVER_API_VERSION` 1, appended to the struct: a
host built against the earlier header passes a smaller `struct_size` (at least
`RD_SERVER_CONFIG_SIZE_V1`) and gets the defaults, so the version did not change. A library
older than the header ignores them; `rd_server_config_size()` says how much of the struct the
library reads.

## The engine's timings

1.14d has these as constants; the config sets them for the server, and 0 keeps the engine's.

| Field | Default (0) | What it does |
|-|-|-|
| `save_interval_frames` | 8192 frames, about 5.5 minutes | How often every player of a game is saved while it plays, in game frames (25 a second, counted per game). |
| `empty_game_idle_ms` | 300000, five minutes | How long a game nobody plays in is kept before the engine destroys it; `rd_server_set_empty_game_idle` changes it while the server runs. |

**The save interval** is the `dwGameFrame % 8192` in D2Game's `sUpdateClients` (1.14d 0x52d45c),
which is the only periodic path to `save_character`: a server that dies, or a client that drops
without a leave, loses what changed since. The modulus reads the configured value, so any interval
works, not only powers of two. A save is cheap when nothing changed: the engine compares the new
save with the one the realm delivered and calls `character_unchanged` instead of `save_character`.

**The empty-game idle time** is the `300000` in D2Game's `QServerDispatchAndCleanup` (1.14d
0x52fe59), counted from the first pass that found the game empty, so the players who left can
come back to the game as they left it. A game holds one of Fog's memory-pool managers until it is
destroyed (`RD_ENGINE_MAX_GAMES`), so a host that runs short of game slots shortens it with
`rd_server_set_empty_game_idle` [server thread], for every game including those empty now, and
lengthens it again when it has room. The same check also destroys at once an empty game 1500 to
7500 frames old (one to five minutes); that rule is the engine's and stays.

Both are set in the server build only (`D2_TARGET_SERVER`: `SetServerSaveIntervalFrames`,
`SetServerEmptyGameIdleMs`); the game's own build keeps the constants, its objects unchanged.

## Extra archives

`extra_archives` (`extra_archive_count` of them, at most `RD_MAX_EXTRA_ARCHIVES` = 16) are MPQs
the server opens after the game's own, each a file name in `data_dir` or a path, the way the
game opens its own (`ArchiveLoadMPQ`: the name as given, then beside the executable). The first
opens at priority 6000 (`RD_EXTRA_ARCHIVE_PRIORITY`), the next at 6001, and so on: above
patch_d2.mpq's 5000, so Storm finds a file in them before the game's copy, and of two extra
archives the later one's. This is how a mod's data reaches the server: a client that opens
the same archive above its own sees the tables the server reads. An archive that
does not open fails `rd_server_run` with `RD_ERR_DATA`; one past the limit, an empty name or a
path of 260 bytes or more is `RD_ERR_INVALID_ARGUMENT` from `rd_server_create`.

## Stats

`rd_server_get_stats` [server thread] fills an `rd_server_stats` (the caller sets `struct_size`):
the passes of the server loop and how many ran a game frame, what the last pass took and the
longest one (the loop's own work: the host's posted work, the network and the games, without the
sleep and `on_tick`), and Fog's memory-pool managers in use out of 8. The engine steps every game
of the process on that one thread at 25 frames a second, so a pass that nears 40 ms is the frame
budget spent: the CPU, not the pool, is then what caps the games per process. Each game holds a
pool manager and Fog keeps one for itself, so `pool_managers_in_use` is the number of games plus
one and reaches 8 at `RD_ENGINE_MAX_GAMES`. The passes are counted by the default server row
(`ServerHost.cpp`); a host's own row (`REDIVIVUS_SERVER_HOST`) calls `RecordPass` for them.

The default server row sleeps between passes until the engine's next game frame is due
(`ServerMsToNextFrame`, from `SrvProcessAllGames`' own frame clock), 10 ms while no game ran a
frame yet. Measured on macOS arm64 with one and three empty games over 20 s: 25.0 frames a
second either way; the interval between frames had a standard deviation of 6.3 ms (max 49.8 ms)
with the earlier fixed sleeps (30 ms after a frame, 10 ms otherwise) and 2.2 to 2.5 ms (max
45.6 to 47.5 ms) to the next frame; CPU stayed near 0.1% of a core both ways.

After a pass that ran a frame the row forces `QServerDispatchAndCleanup` (its `bForceDispatch`).
Unforced, the dispatch keeps its own 40 ms gate by `GetTickCount` from its last run, with no
remainder carried, so a pass that wakes on the frame's due time a millisecond early skips it and
the frame's packets wait a frame: 193 of about 580 frames over 23 s with one game (idle, and with
two players). Forced, none wait; 25.0 frames a second and CPU 0.2% either way.

## Halts

When one of the engine's internal checks fails ("Unrecoverable internal error"), the engine writes
its report and ends the process. `rd_server_config.on_halt` hears it first, once, on the halting
thread: `where` is the code that halted as `<file>+0x<offset>` (the program or library and the
offset from its load address, for the build's map), `line` the halt's line, `report` the engine's
line about it. The process ends when the callback
returns; it is for a copy to ship. Fog calls `gpfnServerHaltHook`, declared in the server build
only. `RD_SERVER_CONFIG_SIZE_V2` is the config through `halt_user`: a library whose
`rd_server_config_size()` reaches it has this release's fields.

## The realm contract

| Engine event | Callback | The host answers |
|-|-|-|
| A client's game logon (0x68) | `validate_join` | 1 and the account name, or 0 to refuse |
| The client is in the game, waiting for its character | `load_character` | `rd_character_deliver(request_id, .d2s)` later, from any thread, or `rd_character_refuse` |
| A save changed (every `save_interval_frames`, on leave, on stop) | `save_character` | stores the `.d2s` before returning |
| A save was checked and is unchanged | `character_unchanged` | may renew a character lock |
| A join failed after it was admitted | `release_character` | may drop a character lock |
| The player is in the game | `on_player_enter` | |
| The player left or dropped | `on_player_leave` | |
| A level up | `on_player_update` | |
| A ladder standing after a save | `on_ladder_update` | |
| A game ended (empty for `empty_game_idle_ms`, or `rd_game_close`) | `on_game_close` | |
| The engine refused a join, at any stage | `on_join_refused` | |
| A player's chat line, before anyone hears it | `on_player_chat` | 1 to take the line (nobody hears it), 0 to let it go on |
| Every pass of the server loop (10-40 ms) | `on_tick` | nonzero to stop |

A game's id is the engine's 16-bit server token: what `rd_game_create` returns, what the client
puts in its game logon, and what every callback names the game by. The ladder flag of a game
must match the joining character's, as the engine refuses a ladder character in a non-ladder
game and the reverse.

**Refused joins.** The engine refuses a join in two places, and `on_join_refused` hears both
with the client, the game, the name, the account (once `validate_join` granted one) and the
reason:

- The game logon's checks (D2Game `IsValidChecks`, 1.14d 0x52c690). On a realm the engine sends
  the client nothing and leaves its connection open; the library then tells the client as the
  engine does without a realm (0xB4 0x0F for a full game, 0xB4 6 for any other) and closes the
  connection on the next pass. A connection that already plays a character (0x103) stays open.
  Reasons from 0x100: the name's length (0x101), the language
  (0x102), a connection that already plays a character (0x103), a character of that name already
  on the server (0x104), no such game (0x105), not a class (0x106), a forbidden character in the
  name (0x107), the realm (0x108: `validate_join` said no, which the host already knows).
- After the character loaded, when the client asks for its act (`SrvJoinAct`, 0x5301f1): the
  engine sends 0xB4 with a reason the client shows, and the realm hears `on_player_leave` (no
  save). The reasons are the engine's: 0x13 a softcore character in a hardcore game, 0x14 a
  hardcore character in a softcore game, 0x15 a dead hardcore character, 0x17 a classic character
  in an expansion game, 0x18 an expansion character (or class) in a classic game; any other value
  below 0x100 is the character load's own error.

The engine calls a hook D2Game declares in the server build only (`D2_TARGET_SERVER`:
`gpfnServerJoinRefusedHook`, from `IsValidChecks` and `ServerCmd::SendConnectionRefused`); the game's
own build reports nothing, its objects unchanged.

`on_join_refused` came after the first release, and `rd_realm_callbacks` has no size of its own:
the config carries it. `realm_size` in `rd_server_config` is `sizeof(rd_realm_callbacks)` as the
host was built (`rd_server_config_init` sets it); the library reads the table that far and takes
the callbacks past it as NULL. A host built against the first header has no `realm_size` in its
config, and gets the first release's table (`RD_REALM_CALLBACKS_SIZE_V1`, through `on_tick`).

**Chat.** `on_player_chat` hears every line a player says, a line to the game (`whisper_to` "")
or a whisper, once the engine checked it (D2Game `ReceiveChatMessage`) and before anyone hears it,
with the player's act and area in `rd_player_info` (the other notifications leave them 0).
Returning 1 takes the line: nobody hears it, and a whisper to a name nobody plays gets no "not in
game". `rd_player_message(char_name, from, text)` shows a player a line, on the server thread
(inside `on_player_chat` too): a game message in gold with `from` NULL, else a whisper from that
name, which the player can answer with /w. The engine calls `gpfnServerChatHook`, declared in the
server build only.

**Guild.** `validate_join` may give the character's guild in `rd_join_grant` (`guild_tag`, up to
four characters, and `guild_flags`): the library sets them on the client once the character
loaded (D2Game `LoadPlayerFromNetworkSave`, `gpfnServerGuildHook`), before the game is told of the
player, so the 0x5B every client gets carries them and the party screen shows `Name {TAG}`. All
NUL and 0 keep what the save set; only a save older than 1.10's format sets any (1.14d's
`OldSaveGameLoadingPart` is the one setter, so a guild hooked there never reaches a 1.10+
character). The grant is the library's: a host writes these only when `rd_server_config_size()`
is at least `RD_SERVER_CONFIG_SIZE_V2`.

A game takes the engine's limit of players (eight; a build with `D2_MAX_PLAYERS` set holds more,
see `Source/D2Headers/D2MaxPlayers.h`) unless its creator chose fewer: `rd_game_create_ex` reads
`rd_game_params.max_players`, and a client that asks to join a game holding that many is refused
before `validate_join` is asked (`on_join_refused` hears it as `RD_JOIN_REFUSED_GAME_FULL`, 0x109,
where the engine itself says 0x108). `rd_game_get_ex` and `rd_game_list_ex` report the limit in
`rd_game_info.max_players`. The `_ex` functions take the size of the host's struct, so a host built
against the first header keeps calling `rd_game_create`, `rd_game_get` and `rd_game_list`, which
read and write the first release's fields only; a host built against this header calls the `_ex`
ones with `sizeof`. `rd_game_list` keeps writing entries `RD_GAME_INFO_SIZE_V1` bytes apart, so
an array a host built against the first header passes is filled as it expects.

A game's seed is chosen by its creator too: `rd_game_params.seed` (through `rd_game_create_ex`;
0 rolls one as the engine always did) is what the engine makes every act's maps from, and the
start of the game's random numbers (D2Game `SetForcedGameSeed` around `CreateBattleNetGame`, for
that game only). Two games of one seed, difficulty and type have the same maps. 0xFFFFFFFF is
refused, the engine's own "roll one". `rd_game_info.seed` reports the seed of every game, rolled
or chosen, from the `_ex` calls.

## Getting it

The Linux release tarball (and the Windows server zip from CI) carries:

```
include/redivivus/server.h
lib/libredivivus_server.so.1, libredivivus_server.so   (Windows: bin/redivivus_server.dll, lib/libredivivus_server.dll.a)
lib/libredivivus_server.a
lib/pkgconfig/redivivus_server.pc
```

The shared library exports the `rd_*` functions and nothing else; libstdc++ is linked into it.
The server is headless on every platform: no SDL, no display, input or audio library, at build
or run time. On Linux the library needs libc, libm and libgcc_s, and d2host libc, libm,
libstdc++ and libgcc_s, as Ubuntu 24.04 or Debian 13 has them, so it runs in a slim container
(`debian:trixie-slim`, `gcr.io/distroless/cc-debian13`) with the MPQs mounted and `D2_MPQ_DIR`
pointing at them. On macOS it needs only the system's libc++ and libSystem; on Windows the DLL
and d2host.exe have the C and C++ runtimes linked in.

The Linux library also builds on a Mac, with clang and ld.lld against a Linux sysroot
(`cmake/linux-cross-clang.cmake`):

```sh
cmake -S . -B build-cross -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/linux-cross-clang.cmake \
      -DD2_LINUX_SYSROOT=<sysroot> -DD2_LINUX_CROSS_ARCH=aarch64 -DREDIVIVUS_SERVER=ON
ninja -C build-cross redivivus_server redivivus_server_static
```

The static library is the library's units as one object plus every module of the engine, in
one archive; the engine's names stay global in it, so prefer the shared library when the
host has names of its own that could collide. Link the static one with the C++ runtime:
`pkg-config --static --libs redivivus_server`. On Windows define `RD_SERVER_STATIC` when
linking the static library.

Build it from source in a server build directory (see [building.md](building.md)):

```
ninja redivivus_server redivivus_server_static redivivus_server_test
```

`redivivus_server_test` is a C host with a fake realm. With the 1.14d MPQs
(`RD_TEST_DATA_DIR` or `D2_MPQ_DIR`) it runs the server, creates and closes games, and with a
character (`RD_TEST_D2S=<file.d2s>`) plays a client's join over TCP so the engine drives the
whole contract: token, load (answered from another thread), enter, leave and the save coming
back. Without data it checks the API contract and says what it skipped.

`redivivus_drlg_test` (Linux and macOS server builds) checks map generation on the engine's own
tables, in the server library's process: for a few seeds it compares where the Barracks lands
next to the Outer Cloister with the retail engine, and that rooms on both sides of the gate
list each other as near rooms. Without the MPQs it says it skipped. It and the engine tests run under CTest:
[testing.md](testing.md).

With data and a character it also runs scenarios on POSIX, each a server process of its own (the
test renames the character for every client, two characters per account; `RD_TEST_SCENARIO`
runs one by name). The servers listen on fixed ports and the clients go by fixed names, so the
test holds a lock (`/tmp/redivivus_server_test.lock`) for its run: a second run on the machine
waits for the first instead of joining its servers.

| Scenario | Games, clients | Config | Checks |
|-|-|-|-|
| limit | 1, 2 | defaults | a second connection from one address is closed before its logon is asked about |
| two | 2, 4 | `connections_per_ip` -1 | every account has a character in each game at once; every client then hops to the other game while its account's other character still plays there |
| seven | 7, 14 | port 4123, `raw_stream`, no limit, every game of seed 0x5EED1234 | an 8th game is refused, nothing listens on 4000, the same hop, the `0xAF00` greeting and the packets unframed; `rd_game_info.seed` is the seed and every client is sent it in act 1's 0x03 (the other scenarios' games report a rolled seed) |
| tuned | 1, 2 | `listen_address` `"::"`, `extra_archives` {d2char.mpq} (opened at 6000), `save_interval_frames` 25, `empty_game_idle_ms` 4000, no limit | the second client joins over IPv6 (::1); each client is saved (or found unchanged) about once a second while it plays (the other scenarios, on the engine's 8192 frames, never save mid-game); a game nobody joins closes 4 s after its creation, and the played one 1 s after its last leave, by `rd_server_set_empty_game_idle(1000)` |
| refuse | 2, 2 | `raw_stream`, no limit | a logon for a game that does not exist reaches `on_join_refused` as 0x105 with no account, and the client is sent 0xB4 6 and disconnected; an expansion character admitted into a classic game is refused after its load with 0xB4 0x18, which the client receives and `on_join_refused` reports with its account; no other scenario has a refusal |
| chat | 1, 1 | `raw_stream`, no limit | `on_player_chat` hears a line to the game, a whisper to "rdvs" and an "@rdvs" line with the speaker's account, act 0 and area 1; the realm takes the last two, which never reach the client (no "not in game" either), and answers from inside the callback with `rd_player_message`, which the client receives as a gold game message; a whisper from "rdvs" arrives as type 2; the grant's guild "RDVS" and flags 0x1234 reach the client in its 0x5B |
| halt | 0, 0 | `on_halt` | the engine's halt, called by the static test, reaches `on_halt` with its line, a report and where it came from (`redivivus_server_test+0x...`); the static library only |
| noarchive | 0, 0 | an extra archive that does not exist | `rd_server_run` returns `RD_ERR_DATA` |

Every client of `two` and `seven` must enter both its games and leave them with a save, none
dropped, none released. In `full` and `chosen` (players per game) the client one over the limit
is refused before `validate_join` and disconnected by the server. Every scenario reads `rd_server_get_stats`: creating its games takes one
pool manager each (all 8 with `seven`'s 7 games), and passes with a frame were counted. The test passes the same way against the static and the shared library.

## A Zig host

```zig
const std = @import("std");
const rd = @cImport(@cInclude("redivivus/server.h"));

// The host's state: `user` in every callback points at it.
const Host = struct { server: ?*rd.rd_server = null };
var host: Host = .{};

fn validateJoin(user: ?*anyopaque, req: [*c]const rd.rd_join_request, grant: [*c]rd.rd_join_grant) callconv(.c) i32 {
    _ = user;
    _ = req; // check game_id, game_hash and char_name against the join the realm authorised
    const account = "someaccount";
    @memcpy(grant.*.account_name[0..account.len], account);
    return 1;
}

fn loadCharacter(user: ?*anyopaque, req: [*c]const rd.rd_character_request) callconv(.c) void {
    const h: *Host = @ptrCast(@alignCast(user));
    // Fetch the .d2s on the realm's own thread, then, from there:
    //   _ = rd.rd_character_deliver(h.server, req.*.request_id, bytes.ptr, @intCast(bytes.len));
    _ = rd.rd_character_refuse(h.server, req.*.request_id);
}

fn saveCharacter(user: ?*anyopaque, save: [*c]const rd.rd_character_save) callconv(.c) void {
    _ = user;
    const bytes = save.*.data[0..save.*.size];
    std.log.info("save {s}/{s}: {d} bytes", .{ save.*.account_name, save.*.char_name, bytes.len });
}

pub fn main() !void {
    var config: rd.rd_server_config = undefined;
    rd.rd_server_config_init(&config);
    config.data_dir = "/data/d2";

    var realm = std.mem.zeroes(rd.rd_realm_callbacks);
    realm.user = &host;
    realm.validate_join = validateJoin;
    realm.load_character = loadCharacter;
    realm.save_character = saveCharacter;
    if (rd.rd_server_create(&config, &realm, &host.server) != rd.RD_OK) return error.Create;
    defer rd.rd_server_destroy(host.server);
    if (rd.rd_server_run(host.server) != rd.RD_OK) return error.Run; // until rd_server_request_stop
}
```

`@cImport` is Zig 0.16's (what d2-dedicated-server builds with). Zig 0.17 dropped it: there,
`zig translate-c -lc include/redivivus/server.h > rd.zig` (or `b.addTranslateC` in build.zig)
and `@import("rd.zig")`; this example compiles that way, linked with `-L lib
-lredivivus_server -lc`. In build.zig, `linkSystemLibrary("redivivus_server")` with
`PKG_CONFIG_PATH=lib/pkgconfig` finds the release's library. Games are created from `on_tick` or a posted function:

```zig
fn createGame(user: ?*anyopaque) callconv(.c) void {
    const server: ?*rd.rd_server = @ptrCast(user);
    var p = std.mem.zeroes(rd.rd_game_params);
    p.name = "baal-run-1";
    p.expansion = 1;
    var id: rd.rd_game_id = 0;
    _ = rd.rd_game_create(server, &p, &id);
}
// from the realm thread: _ = rd.rd_server_post(server, createGame, server);
```

## What d2-dedicated-server does with it

The dependency runs one way: d2-dedicated-server links redivivus, never the reverse. Its Redis
realm (presence, the create/join queues, the character store) stays on its side: the queue
consumer posts `rd_game_create` and remembers the join it authorised, `validate_join` checks
that join, `load_character` fetches the save on the realm thread and delivers it,
`save_character` writes it back, and the enter, leave and close callbacks feed its events.
Its clients reach the server through the realm's edge, which greets them with `0xAF00` itself:
it wants `raw_stream` 1 (no decompressing bridge in between) and `connections_per_ip` -1, since
its game connections share addresses (a bridge on 127.0.0.1, an edge, players behind one NAT).
