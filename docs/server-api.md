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
- The engine listens on TCP 4000 on every interface; map the port outside the process if you
  need another one.

## The realm contract

| Engine event | Callback | The host answers |
|-|-|-|
| A client's game logon (0x68) | `validate_join` | 1 and the account name, or 0 to refuse |
| The client is in the game, waiting for its character | `load_character` | `rd_character_deliver(request_id, .d2s)` later, from any thread, or `rd_character_refuse` |
| A save changed (every ~5.5 min, on leave, on stop) | `save_character` | stores the `.d2s` before returning |
| A save was checked and is unchanged | `character_unchanged` | may renew a character lock |
| A join failed after it was admitted | `release_character` | may drop a character lock |
| The player is in the game | `on_player_enter` | |
| The player left or dropped | `on_player_leave` | |
| A level up | `on_player_update` | |
| A ladder standing after a save | `on_ladder_update` | |
| A game ended (emptied and timed out, or `rd_game_close`) | `on_game_close` | |
| Every pass of the server loop (10-40 ms) | `on_tick` | nonzero to stop |

A game's id is the engine's 16-bit server token: what `rd_game_create` returns, what the client
puts in its game logon, and what every callback names the game by. The ladder flag of a game
must match the joining character's, as the engine refuses a ladder character in a non-ladder
game and the reverse.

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
