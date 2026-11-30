# Redivivus/Lua

The mod host. Built only with the CMake option `REDIVIVUS_MODS` (`D2_FEATURE_MODS=1`); with the
option off none of this is compiled.

Three layers:

|Layer|Where|What|
|-|-|-|
|Native (C++)|`d2_lua_*.cpp`|Everything that touches engine memory or enforces the sandbox: the state and the per-mod environments, the time budget and its watchdog, the memory limit, entering mod code (the owner a fault is charged to), handles, the module resolver and its grants, storage bytes, the settings file, the message envelope, the mod loader|
|Core (TypeScript, compiled to Lua, embedded)|`core/`|The `redivivus` mod: its public modules (`redivivus:server` and the rest), registries and wrap chains, events, scripts, channels, settings, persisted state, the objects a mod's exports receive. Mods never see the natives the core gets (`core/native/core.d.ts`)|
|Mods|`mods/<name>/`|TypeScript (built by `rdvmod`) or Lua|

## A mod

One program in its namespace `mods/<name>/`: `info.json`, the data stage entries (`settings`,
`data`, `data-updates`, `data-final-fixes`), and the control entry `main`, whose default export is
the mod:

```ts
import { defineMod } from "redivivus:mod";
import { Event, Side, StatId } from "redivivus:enums";

export default defineMod({
    patch(engine) {                                     // once per Lua state, first, with no game
        if (engine.side !== Side.Server) return;
        engine.D2Game.SKILLS.SkillsServer.CalculateManaUse.override((next, game, unit, skill, level) => {
            next(game, unit, skill, level);             // the stock deduction (or the next mod's override)
        });
    },
    server(game) { game.on(Event.Tick, () => {}); },   // once for every game this process hosts
    client(client) { client.on(Event.Draw, () => {}); }, // once for every game this client is in
    menu(menu) {                                        // once, when the main menu first comes up
        const screen = menu.addScreen((s) => <MyScreen close={() => s.close()} />);
        menu.addButton("MY MOD", () => screen.open());
    },
});
```

`defineMod` returns its argument; it is there for the types: every entry point is optional, each
parameter is typed from it, and a key that is no entry point is a compile error (and, from Lua, the
mod fails to load). The same `main` is loaded in the server state and in the client state; each
runs `patch` first, then calls only its own entries (`menu` is the client's too). Everything
registered through `game` or `client` lasts as long as that game. Plain Lua: `main.lua` returns
`{ default = require("redivivus:mod").defineMod({ ... }) }`, or as before a bare table of the entry
functions (named exports in TypeScript keep working the same way).

Modules are `<mod>:<path>`: `redivivus:<entry>` for the API, `other-mod:ids` for a dependency;
relative imports reach the mod's own files. `redivivus` is built into the game (version
`D2LUA_REDIVIVUS_VERSION`, 0.1.0): every mod depends on it (`"redivivus >= 0.1"`), and nothing on
disk may be named after it.

## The modules of redivivus

|Module|Resolves in|Holds|
|-|-|-|
|`redivivus:shared`|every state|`log`, `modName`, `side`, settings (`defineSettings`, `setting`, `listSettings`), channel declarations (`defineChannel`, `t`), the waits scripts use (`wait`, `waitUntil`) and `guard`, `optionalImport`, and the types (`Script`, `Handle`, `EventBase`, `ModMain`, registry types)|
|`redivivus:server`|every state|types: `Game`, the world classes (`Level`, `Room`, `Unit`, `Monster`, `Player`, `AnyUnit`), the monster AI (`AiRegistry`, `AiScript`, `AiWrapper`, `Think`), `ServerEvents`, `ServerRegistries`, `ServerChannel`; points (`subtile`, `tile`, `toTile`, `toSubtile`); re-exports `Event`, `Outcome`, `UnitType`, `MonsterId`, `MonsterAiId`, `StatId`, `StateId`, `AiTargeting`, `PointKind`|
|`redivivus:client`|every state|types: `Client`, `ClientEvents`, `ClientChannel`, `Menu`, `MenuScreen`; re-exports `Event`|
|`redivivus:data`|every state|`data` (`raw`, `extend`; extend only in the data stage)|
|`redivivus:enums`|every state|every enum, canonical: the engine's (from `Source/D2Headers/d2_enums.h`) and the API's|
|`redivivus:lualib`|every state|TypeScriptToLua's runtime, which compiled TypeScript requires|
|`redivivus:mod`|every state|`defineMod` and the mod's types: `ModDefinition`, `Engine` (`ServerEngine`, `ClientEngine`), `EngineFunction`, `Opaque`, `Pointer`|
|`redivivus:mods`|every state|the installed mods as the boot found them: `installedMods()` (state, error, dependencies as met), `readme`, `changelog`, `installedSettings()`; read-only|
|`redivivus:manager`|every state, the built-in mod only|`setEnabled(changes)` (writes `mods/mod-list.json`), `restart()`; no mod can import it|
|`redivivus:test`|server, with the test runner's grant|`world` (the runner's stand-in world), `probe`|
|`redivivus:automation`|client, driver scripts only|nothing yet but `isDriver`|
|`redivivus:ui`|every state|the UI kit (`core/ui`): signals, `h`/`Fragment` for TSX, `Show`/`For`/`Switch`, `mount`, the widget kinds, layout, text, input, `Markdown`, the recorder backend and the two themes, and its enums (`SizeMode`, `Align`, `Direction`, `BoxStyle`, `ButtonVariant`, `FontRole`, `TextColour`, `BlendMode`, `UIEventType`, ...)|

Every module a mod may import resolves in every state; only the grants (`redivivus:test`,
`redivivus:automation`) limit one. `redivivus:ui` too: a mod imports its UI from `main` like any
other module. Only the client state has a renderer and input, so UI built in the server state or
the data stage works exactly the same and is never drawn, as a server registration made on a
client is accepted and never run. Each mod gets its own instance of the kit.

`api/redivivus/*.d.ts` are emitted by the compiler from `core/redivivus/*.ts`; the reference is
`api/docs/reference.md`.

## The main menu and the built-in mod

A mod's `menu` export runs once, in the client state, when the main menu first comes up. Through
the `Menu` it gets, a mod adds main menu buttons (the menu has room for two) and full screens: a
screen is a `redivivus:ui` component that, while open, is the whole menu (it draws every frame and
gets the mouse and keyboard); `close()` or an Escape nothing took returns to the main menu.

The game's own `redivivus` mod is a program like any mod's (`builtin/`, compiled by rdvmod against
the same declarations and embedded in the exe, `generated/d2_lua_builtin.gen.cpp`): its `menu`
export adds MODS and the Mods screen, which reads `redivivus:mods`; only enabling and disabling
mods and restarting go through `redivivus:manager`, which nothing but the built-in mod resolves.
"Apply and restart" writes `mods/mod-list.json`, starts the executable again with the same command
line and quits as the menu's Exit does; the new process waits for the old one to end before its
boot. A mod that is off in the mod list is not loaded; its dependents are disabled with the reason.

In the game (`engine/d2_lua_menu.cpp`) the client state is made at the first main menu; the
backend draws through D2gfx with its own scissor stack (see that file for the drawing rules), the
buttons are the stock short button art appended to the menu's form list, and a screen is one
full-screen control as Credits is.

## Overriding engine functions: `patch(engine)`

Every named function of the compiled game can be overridden, by the names of the source:
`engine.<module>.<namespace>.<function>`, e.g. `engine.D2Common.Skills.GetSkillLevel` or
`engine.D2Game.SKILLS.SkillsServer.CalculateManaUse` (the module is the Source directory, the rest
the C++ namespace, or the class for a member function; a name two functions share in one namespace
gets the address appended, `Ptr_0060f360`). The registry is generated from the tree's own
definitions (`tools/src/overrides.ts` into `generated/override/`): 14547 functions, 14508 of them
overridable. Refused, and listed with the reason (`engine.X.Y.refused`, and `override` raises it):
34 that take `...`, and 5 that take a record by value that is not plain (a platform's `in_addr`).
Each target holds the functions it compiles (an `#if` around a definition leaves it out): the native
macOS arm64 build 13907, 13869 of them overridable (33 variadic, 5 by value). An override that the
build cannot honour (an entry without its patch area) is refused at run time the same way.
Constructors and destructors are listed (`Class.Constructor`, `Class.Destructor`) and refused: the
compiler emits several copies of each (complete, base, deleting) and inlines them, so no one entry
catches every call. The tree's sources list 14 more functions the registry cannot place (an
`operator=`, an address-named handler, 12 template members the tree does not define), and 11
second copies of template members that the tree defines once: overriding that one definition
covers both.

```ts
engine.D2Common.Skills.SKILLS_GetManaCostMultiplier.override((next, skill) => next(skill) / 2);
```

- `override(fn)` works only inside `patch`, which runs once per Lua state (the client's, and each
  game's server state, made at its first frame) before `menu`, `server` and `client`.
- `fn(next, ...args)` returns the result; `next(...args)` runs what is below. Several mods on one
  function chain in load order: a mod's override wraps those of the mods it depends on, the
  original at the bottom. An override may call `next` with other arguments, twice, or not at all.
- The engine of a state holds that side's functions only: a server state the server's (`D2Game`)
  and the shared ones (`D2Common`, `Fog`, `Storm`, `D2Lang`, `D2Net`, `D2CMP`, `D2Hell`), the
  client state the client's and the shared ones. Narrow it on `engine.side`.
- Which state runs an override: the thread's. A thread processing a game (`ServerGameLoop`'s frame
  and a client's in-game command) uses that game's server state; the client's thread uses the
  client state; any other thread, or a state without an override of the function, runs the
  original. In single player the server runs on the client's thread: there a shared function uses
  the server state inside the game's frame and the client state outside it.
- An override that raises, returns something of the wrong type, yields, or runs out of time or
  memory faults its mod (logged): all of the mod's overrides are removed and the call goes on with
  what is below it. The time budget and the memory cap of every entry apply.
- Overrides run compiled: LuaJIT records the override's body as traces (the host test checks it);
  `next` is a C function the trace stitches around.
- A member function gets its object first: `override((next, self, ...args) => next(self, ...args))`.
  `self` is an opaque value in the typed tier (handed back to `next` as it came: another object is
  refused like any pointer the call was not given) and a typed cdata pointer in the raw tier. A
  static member has no `self`. Every convention a member is declared with works (on i686 a default
  member is `__thiscall`, `__fastcall` and `__stdcall` ones pass their object as their first
  argument). A virtual one is overridden at its own body (`engine.X.Shape.Measure` is
  `Shape::Measure`, not a derived class's override, which has its own path): calls through the
  vtable and direct calls of that body both reach the chain, and `next` runs that body. Its entry
  comes from the vtable of a class the generated table derives from the member's class (a probe);
  a member of a `final` class has none and is refused at run time.
- A member that the source map places in a namespace ending in its class (a function of the
  decompiler's `...::IgnoreList` namespace that became a member of `class IgnoreList`) keeps that
  namespace's path, so converting the tree's emulated vtables into classes keeps the paths mods use.
- A plain record by value (data members that are all numbers or booleans: the tree's point, coordinate
  and colour records, `POINT`, `RECT`, `SIZE`, `FILETIME`, `LARGE_INTEGER`'s `QuadPart`) arrives as a
  table of its fields, a copy, in both tiers; `next` takes a table back and a record result is
  returned as a table, each field checked against its member's type (a missing or wrong one faults
  the mod).

### The two tiers

The typed tier, every mod's: numbers are numbers (an integer argument or result is checked against
its C type's range; -1 for an unsigned one wraps as in C), `bool` is a boolean, a unit is a checked
handle of `redivivus:server` in a server state (opaque in the client's), and every other pointer
is an opaque value a mod can only hand on. A pointer handed to `next` or returned must be one the
call was given or one `next` returned, of the same C type; `nil` only where the call was given a
null one. So a typed mod never reads, writes or makes a pointer. Numbers it changes are the
engine's to check, as a data mod's are.

The raw tier, `engine.unsafe`: the same functions, but pointers arrive as LuaJIT FFI cdata of their
C type and `engine.unsafe.ffi` is LuaJIT's ffi. The tree's records come declared (below): a
`struct D2UnitStrc *` reads and writes `p.nUnitGUID`; a record that is not declared is an
incomplete type. `next` takes cdata back, unchecked. It exists only for mods the player listed in
`mods/unsafe-mods.json` (`{ "mods": ["name"] }`, a file nothing but the player writes); for every
other mod `engine.unsafe` is nil.

### The raw tier's record layouts

The raw tier's ffi has the tree's records declared before a mod sees it, once per state: every
struct and union of `Source/` whose layout LuaJIT computes exactly as the compiler does on the
target the game is built for, with the typedef names their members use (`DWORD`, `eD2UnitType`, as
the compiler's integer of that size). i686 (mingw-w64): 1426 of the 1432 records the headers
compile; arm64 (Apple clang): 1378 of 1379. Left out, with the reason in
`generated/ffi/verified-<arch>.tsv`: on i686 five packed records that hold a Windows `in_addr`
(mingw aligns them to 4, LuaJIT to 1); on both `D2SkillsTxt`, a packed record of bitfield groups
whose later members LuaJIT places one byte early; and what embeds them. Another target (x86-64,
MSVC) declares none. The
TypeScript types (`redivivus:mod`'s `Pointer<"D2UnitStrc">`, `core/redivivus/engine-records.ts`)
type the fields of the 1347 records verified on both.

- A class with virtual functions is declared with an opaque `__vptr` first (where the Itanium C++
  ABI of every build that runs mods puts it); a class with one polymorphic base gets the base's
  members before its own (Itanium places a derived class's members in the base's tail padding, as
  one flat record does). The vtable's slots are never declared, and the TypeScript types leave the
  `__vptr` out. An interface with no data members, and a class with other bases, are left out.
- A mod must not `ffi.cdef` these names again: LuaJIT refuses to define a name twice, and the
  mod's patch fails. A record or typedef of its own under another name is fine.
- Every record and member is checked, not assumed: `generated/ffi/d2_lua_ffi_dump.gen.cpp`,
  built with the game's flags of a target (target `d2_lua_ffi_dump`), prints the compiler's
  `sizeof`, `alignof`, `offsetof` and member sizes and every bitfield's bits; LuaJIT's view of the
  declarations is compared field by field (`d2_lua_host_test --ffi-layout`). The host test compiles
  the dump in as well and checks every declared record again, in-process, on both targets.
- After a regen of `Source/`, `node tools/src/gen.ts` keeps declaring only records whose
  declaration is unchanged since it was verified, and says how many changed. Re-verify a target
  with its two programs (from a configured build directory of each), then run the generator:

  ```sh
  # arm64: the macOS build and the native host test
  cmake -S . -B build-mac -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mac-appleclang.cmake -DD2_XCODE="$(xcode-select -p)"
  cmake --build build-mac --target d2_lua_ffi_dump
  cmake -S Redivivus/Lua/test -B build-luatest && cmake --build build-luatest
  node Redivivus/Lua/tools/src/ffi-verify.ts --arch arm64 --dump build-mac/d2_lua_ffi_dump --host-test build-luatest/d2_lua_host_test
  # i686: the mingw build and host test, run under wine on a Mac or Linux
  cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
  cmake --build build --target d2_lua_ffi_dump
  cmake -S Redivivus/Lua/test -B build-luatest32 -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake && cmake --build build-luatest32
  node Redivivus/Lua/tools/src/ffi-verify.ts --arch i686 --dump build/d2_lua_ffi_dump.exe --host-test build-luatest32/d2_lua_host_test.exe
  node Redivivus/Lua/tools/src/gen.ts
  ```

- `tools/src/records.ts` reads the records (struct, union and class data members, arrays,
  bitfields, nested and anonymous members, `#pragma pack` and `packed`, the `#if` lines around a
  definition or a member, typedefs); `tools/src/ffi.ts` makes the declarations, the dump and the
  types. A template, a class with bases and a record that embeds one are not declared.

### How it works, and its limits

A mods build compiles every unit with a patch area at each function's entry, which an override
replaces with a jump to the function's generated thunk; the thunk calls the original just past the
area, so nothing is relocated, and a function nobody overrides only runs its area. Every patch is
journaled and put back when its state goes (a game ends, a reload) and, for whatever is left, before
the Mods screen restarts the game and at exit.

- i686 (and x86-64), Windows: `-fpatchable-function-entry=5,0` and functions on 16 bytes, five nops
  at each entry. The jump (`jmp rel32`) goes in with one locked 8-byte store while every other
  thread is suspended and none stands inside the five bytes; removing the last override stores the
  nops back. The thunk has the function's own calling convention (`__fastcall`, `__stdcall`,
  `__thiscall`, `__cdecl`).
- arm64, native macOS: `-fpatchable-function-entry=1,0`, one nop at each entry, which an override
  replaces with `B <thunk>` (the whole executable is within a branch's 128 MB); every convention is
  AAPCS64's. B and NOP are instructions arm64 lets a running thread meet while they are changed,
  but the text page is mapped read-and-execute and signed: it is made a private copy
  (`vm_protect` with `VM_PROT_COPY`), written, made executable again and its instruction cache
  invalidated while every other thread of the task is suspended. The writer runs from a page of
  its own and calls the kernel through pointers resolved before, with its signals blocked. The
  build is ad-hoc signed without the hardened runtime, which lets it run the written page; with the
  hardened runtime it would need the `com.apple.security.cs.allow-unsigned-executable-memory`
  entitlement.

- Inlining: the build is unoptimised, and no function of the registry has an inlined copy in it
  (the DWARF of the mods build: 87414 inlined copies, all of 2177 library and platform helpers such
  as `std::forward` and `D2_SeedRoll`). A function marked always_inline would be refused. What the
  original compiler inlined into the decompiled bodies (a helper whose body the source repeats at
  its call sites) is not a call in the tree either: overriding the helper does not reach those
  copies; override the caller.
- Static functions are reachable: each table is compiled into its own Source unit (the
  `.ov.cpp` `#include`s the unit), which takes the unit's place in a mods build.
- Cost: a function nobody overrides runs its nops (no difference measurable in the server's frame
  time); a patched one called on a thread whose state does not override it costs the thunk's check
  (6 ns on native arm64, 12 to 25 ns for i686 under emulation); an overridden call is one guarded
  entry into Lua. Native arm64 macOS, in the game: an identity override
  (`(next, ...a) => next(...a)`) of a four-integer function takes 200 ns a call against 2 ns
  unpatched (called 200000 times from a server tick); in the host test 152 ns. i686 where x86 is
  emulated (Wine on an Apple Mac, Windows on ARM): about 0.7 to 1.2 us. The host test's
  `--bench-override ROOT` measures it.
- The time budget of an entry is dated by the watchdog, which looks every quarter of a budget: an
  entry is stopped between one and one and a quarter budgets after it started, and arming one reads
  no clock.
- The registry is generated and committed; after a regen of `Source/` run `node tools/src/gen.ts`
  (the mods build fails at compile time when a signature changed).

## The world and monster AI (server)

In a game, the `Game` a mod's `server` export gets also reaches the world: `game.players()`,
`game.level(id)`, `game.findUnit(type, id)`, `game.unitsNear(point, radius)`,
`game.spawnMonster(id, at)`, `game.message(text)`. Levels, rooms and units are handles: the engine
object is looked up on every use, `valid` is false once it is gone (a monster also while dead or
while its room is unloaded; it comes back with its room under the same id), and any other member
of an invalid handle raises. Queries return iterators over a snapshot that skip units gone since.
Points are typed (`subtile(x, y)`, `tile(x, y)`); units stand on subtiles.

`game.registry.ai` takes over the monsters of an AI id (`MonsterAiId`): `register(id, script)` runs a
`function*` per monster, where a bare `yield` waits one think and `yield* monster.walkTo(p)` (idle,
runTo, walkToward, runToward, attack, castSkill, wander, flee) runs an action until the engine ends
it and gives its `Outcome`; `wrap(id, (next, monster, think) => ...)` wraps each think, `next()`
running one think of what is below. A script ends when its monster dies or is gone and starts over
when the engine attaches the AI again (spawned, room reloaded, revived, a curse wears off).
`yield* guard(() => target.valid, chase(monster, target))` runs a part of a script while a check
holds: the check runs before each step of the body, and once it fails the body is dropped where it
waits and the outcome is `Outcome.Interrupted` (an action it started runs on as the engine runs it).
The build hands the body over unstarted; it runs on a coroutine of its own that counts as the
script's, so its waits and actions are the script's.

## Files

|Path|What|
|-|-|
|`d2_lua_host.*`, `d2_lua_internal.h`|The sandboxed state: environments, the budget per entry, the memory limit, the owner stack, CallAs/ResumeAs (how the core enters mod code)|
|`d2_lua_core.*`|The core's loader: its environment, the natives table, per-mod instances of the public modules|
|`d2_lua_runtime.*`, `d2_lua_rt.h`|A state per side running a mod list: the resolver and namespaces, entries, games, storage save/restore, reload, source-mapped errors|
|`d2_lua_natives.cpp`|What generated glue builds on: argument checks, the tables the declarations fill|
|`d2_lua_handle.cpp`|Handle classes: engine objects named by (class, id), resolved on every access; the core can fill a class's member tables|
|`d2_lua_world.*`|The game world for a server state: the `D2LuaWorld` interface, the natives the world classes are built on (handle classes Player, Monster, Unit, Room, Level; scoped unit queries), a think's bookkeeping|
|`d2_lua_hooks.h`|The macros Source/ calls (AI lookup, tick, game end, unit freed, monster died, the game scope of a server frame and command, the main menu, palette loads, the font accessors); nothing with the option off|
|`d2_lua_override.*`, `d2_lua_override_gen.h`|Function overrides: the registry, the patcher, the dispatch a thunk runs, the templates the generated tables are built from|
|`generated/override/`|The override tables, one per Source unit (`<unit>.ov.cpp`, which `#include`s the unit), and their index|
|`d2_lua_ui.*`|The drawing backend interface (`D2LuaUi`) and its natives, the catalogue of installed mods, the mod list file|
|`builtin/`|The built-in redivivus mod's program: its `menu` export, the Mods screen (`builtin/mods`) and its game data|
|`engine/`|The game's build only: the world over a real `SGAMEDATA`, a server state per game, the AI overlay and the hooks' bodies (`d2_lua_engine.cpp`); the client state, the D2gfx backend, the main menu buttons and screens (`d2_lua_menu.cpp`)|
|`d2_lua_storage.cpp`|storage as bytes and back|
|`d2_lua_messages.cpp`|The message envelope, the transport, the in-process loopback|
|`d2_lua_settings.cpp`|The settings file, declarations checked and their values settled|
|`d2_lua_pattern.cpp`|`string.find/match/gmatch/gsub` for mods with a step counter that honours the deadline|
|`d2_lua_mods.*`, `d2_lua_json.*`|Discovery, `info.json`, dependencies (Factorio syntax), load order|
|`d2_lua_boot.*`|What the game runs at boot: discovery, load order, the settings stage, all logged|
|`core/`|The core: `redivivus/` (public modules), `internal/` (registries, events, scheduler, channels, ...), `native/` (the natives the core gets, and the test runner's world), `ui/` (the UI kit that `redivivus:ui` serves)|
|`ui/`|The UI kit's own package: the Mods screen and widget gallery, the Node pixel renderer (`ui-preview`), the kit's tests in Node and LuaJIT, golden images (its README)|
|`generated/`|Generated and committed: the glue, the embedded core (`d2_lua_core.gen.cpp`) and its runtime library's licence|
|`api/`|The `@redivivus/api` package: emitted declarations, the sandbox's Lua library as TypeScript, LuaLS files, the reference, the editor plugin|
|`tools/`|The generator (`src/gen.ts`), `rdvmod` (`src/cli.ts`), the TypeScriptToLua plugin, the MPQ library (`src/mpq`, copied from the mod portal; see its PROVENANCE), the selftest|
|`examples/`|`cheap-mana` (a function override), `first-mod` and `second-mod` (TypeScript), `lua-mod` (plain Lua), `ui-mod` (a TSX panel), `charger` (a monster AI), `fallen-shaman` and `mephisto` (stock AIs ported; mephisto twice, with step-level tests), `type-tests`|
|`test/`|The host test, its fixture mods, the adversarial escape suite, a stand-in engine for the world classes and the AI hook (`d2_lua_test_engine.cpp`)|

## Builds

|Target|Configure|Where the mods are|
|-|-|-|
|Windows i686|`cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_MODS=ON` (LuaJIT's 32-bit build tools run in docker on a Mac)|`mods\` beside `d2.exe`|
|macOS arm64|`cmake -S . -B build-mac -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mac-appleclang.cmake -DD2_XCODE="$(xcode-select -p)" -DREDIVIVUS_MODS=ON`, then `ninja -C build-mac d2_modern d2_modern_app`|`$D2_MODS_DIR`, else `mods/` beside the executable (outside a bundle) or beside `Diablo II.app`, else `~/Library/Application Support/Diablo II/mods`|
|Windows x86-64|refused at configure time: a 64-bit Windows build with mods has never been verified||

The native macOS build compiles the host's plain units as the host test does and the ones that
reach the engine (`d2_lua.cpp`, `engine/`) with the game's flags, the C++ library read before the
Win32 surface (`d2_lua_posix_prelude.h`); the Mods screen's restart and the mods directory go
through POSIX there (`d2_lua_posix.cpp`). With the option off both builds compile to the same
objects as without it.

## Commands

```
cd Redivivus/Lua/tools && npx pnpm@10 install          # packages, pinned in package.json / pnpm-lock.yaml
node Redivivus/Lua/tools/src/gen.ts [--check]          # regenerate (or check) every generated output
node Redivivus/Lua/tools/src/cli.ts build --out DIR MOD...
node Redivivus/Lua/tools/src/cli.ts check MOD...
node Redivivus/Lua/tools/src/cli.ts create DIR --name NAME [--ui]       # --ui: with a TSX panel
node Redivivus/Lua/tools/src/cli.ts pack [--out DIR] BUILT_MOD_DIR     # -> <name>_<version>.mpq
node Redivivus/Lua/tools/src/cli.ts pack --check FILE.mpq
node Redivivus/Lua/tools/src/selftest.ts --host-test BUILD/d2_lua_host_test[.exe]
BUILD/d2_lua_host_test[.exe] --bench-override .         # the cost of an overridden call
cmake -S Redivivus/Lua/test -B build-luatest [-DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake]
```

Node 22.18 or newer runs the tools' TypeScript directly; nothing is compiled first.

An editor gets the build's diagnostics through the plugin: `rdvmod tsconfig MOD` writes a
tsconfig naming `@redivivus/api/ls-plugin`, which tsserver loads from the mod project's
`node_modules` (`--allowLocalPluginLoads`, or the workspace TypeScript installed beside it).
