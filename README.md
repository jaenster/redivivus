# Redivivus

[![Discord](https://img.shields.io/badge/Discord-join%20the%20chat-5865F2?logo=discord&logoColor=white)](https://discord.gg/MHK2Dg9)
[![redivivus.app](https://img.shields.io/badge/redivivus.app-site-8f2b2b)](https://redivivus.app)

[![Byte-matched build: branch byte-match](https://img.shields.io/badge/byte--matched%20build-branch%20byte--match-1565c0?style=for-the-badge)](https://github.com/jaenster/redivivus/tree/byte-match)
[![Test coverage](https://img.shields.io/badge/test%20coverage-85.11%25-2e7d32?style=for-the-badge)](Redivivus/tools/coverage.sh)

Redivivus is Diablo II: Lord of Destruction 1.14d recovered as C++ source that builds. It is
not a remake or a lookalike engine: it is the shipped 1.14d program, reverse-engineered function
by function and rebuilt, so the game logic is the original's. On top of that it runs on systems
the original never did, and its game server can run on its own.

It is a single-player project, made to study and preserve the game. Online play on
Battle.net is outside its scope.

**Bring your own game.** This repository contains no game data and no Blizzard binaries, and no
builds are distributed. You need your own, legally owned Diablo II: Lord of Destruction (1.14);
Redivivus reads the MPQ archives from your installation.

At this commit (Ghidra database v2139):

- Builds strict (`-std=c++17`, no `-fpermissive`) and links with no undefined symbol.
- Single player works. A full playthrough has been completed on the Visual C++ 2005 build.
- The byte-matched build, where every function compiles with Visual C++ 2005 SP1 to the same bytes as 1.14d (14,887 of 14,887), is the [`byte-match`](https://github.com/jaenster/redivivus/tree/byte-match) branch. Main is where the game is developed; it keeps 1.14d's behaviour, wire and save format, but no longer its exact bytes.
- A 64-bit build links (mingw x86-64, strict); its dedicated server loads the game data and shuts down cleanly under Wine. 7 pointer-width casts left, from 7,955.
- The game server is also a library with a C API (`redivivus_server`, [docs/server-api.md](docs/server-api.md)): a host brings its own realm through callbacks. Built for Linux, macOS and Windows (mingw); the Linux tarball ships the header, the libraries and a pkg-config file.

## What it does

|Part|What you get|
|-|-|
|The game|`d2.exe`, a drop-in for `Game.exe`: single player works, and a full playthrough has been completed on the Visual C++ 2005 build|
|Dedicated server|`d2host`, the game server with no window or sound, for Windows, Linux and macOS. It runs in a slim container|
|Server library|The same server as a library with a C API, so a host program brings its own realm: [docs/server-api.md](docs/server-api.md)|
|Renderers|The original DirectDraw, Direct3D, Glide and GDI modes on Windows; D2OpenGL (`-opengl`, opt-in on Windows, the default on Linux); a software renderer on SDL3 for macOS, iOS and Linux|
|Videos on new systems|Bink and Smacker videos play through FFmpeg where the original video DLLs do not exist (64-bit Windows, macOS). On Linux they are skipped for now|
|Extras|Opt-in rebuilds of the launcher (`Diablo II.exe`), the 1.07 beta telnet console, the video test, the installer, the Battle.net patcher and Blizzard's MPQ tools|
|Crash reports|A crash writes a report with a stack trace next to the executable: [docs/crash-reports.md](docs/crash-reports.md)|

There is no mod system in this tree.

## Platforms

|Platform|What builds|State|CI|
|-|-|-|-|
|Windows 32-bit (mingw)|game, server|the reference build; plays|builds from a clean clone|
|Windows, Visual Studio 2022 / 2026|game, server|for stepping through the source in the debugger|builds x86 and x64 debug|
|macOS arm64|`Diablo II.app`, server|works|builds, runs the tests|
|iOS and iPadOS 15+ (arm64)|`Redivivus.app`, unsigned `.ipa`|plays in the simulator with touch controls; not yet run on a device|builds, starts it in the simulator|
|Linux x86_64 and arm64 (clang)|game, server, server library|works; the server starts in a slim container|builds, runs the tests, packs a tarball and an AppImage|
|Windows 64-bit (mingw)|game, server|works; passes the engine and map tests under Wine|links the server|
|Visual C++ 2005 SP1|objects only|the byte-matching measurement, on the [`byte-match`](https://github.com/jaenster/redivivus/tree/byte-match) branch|on `byte-match`|
|Original Mac i386 compiler|objects only|compiles the Mac-only code; the comparison with the Mac release is on `byte-match`|none|

What each build produces, its toolchain and its exact status: [docs/build-targets.md](docs/build-targets.md).

## Building

The usual build is the 32-bit Windows one, with a mingw-w64 cross compiler, CMake and Ninja,
from macOS, Linux or Windows:

```sh
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
cmake --build build
```

Copy `build/d2.exe` next to `Game.exe` in your Diablo II folder and run `d2.exe -w`.

On Linux the game also comes as one file. Put `redivivus-linux-x86_64.AppImage` (or `arm64`) in the
folder with the `.mpq` files of your own Diablo II 1.14d install, make it executable and start it.
It needs glibc 2.35 (Ubuntu 22.04 or later) and OpenGL. No game data is included.
`cmake/appimage/build.sh` builds it, in Docker.

|Guide|For|
|-|-|
|[docs/building.md](docs/building.md)|the Windows build, step by step, and running it|
|[docs/building-msvc.md](docs/building-msvc.md)|Visual Studio|
|[docs/building-x64.md](docs/building-x64.md)|the 64-bit Windows build and the video DLL replacements|
|[docs/build-targets.md](docs/build-targets.md)|macOS, iOS, Linux, the server and every other target|
|[docs/original-compilers.md](docs/original-compilers.md)|building with the compilers that built the original|
|[docs/testing.md](docs/testing.md)|the test programs|

It can still crash, rarely. Please attach the crash report to an
[issue](https://github.com/jaenster/redivivus/issues).

## Byte matching

How do we know the source is faithful? Each function was compiled with the compiler Blizzard
used, Visual C++ 2005 SP1, and its machine code compared with the shipped `Game.exe` until all
14,887 matched. That build, its oracle and the figures live on the [`byte-match`](https://github.com/jaenster/redivivus/tree/byte-match) branch,
which is maintained. Main started from it and now fixes bugs, so its bytes drift; its behaviour,
its network protocol and its save files stay 1.14d's.

The names, types and structure layouts are reconstructions from the Ghidra databases; the
function bodies are maintained in this tree.
How the tree is laid out: [docs/layout.md](docs/layout.md). How it came about:
[redivivus.app/about](https://redivivus.app/about).

## Contributing

Fixes to the game are welcome as pull requests against main; the rules (1.14d behaviour, which bugs
are fixed outright and which behind an option, wire and save compatibility) are in CONTRIBUTING.md.
A function body that compiles to the original goes to the `byte-match` branch. A fix to a declaration (a wrong type, a missing parameter) is reported with the
*Correction* issue form and applied to the Ghidra databases and the tree together. The rules, the tools and which door a finding takes:
[CONTRIBUTING.md](CONTRIBUTING.md).

## Credits

- Much of the 1.14d reverse-engineering comes from [blizzhackers](https://blizzhackers.dev),
  dzik in particular.
- The byte-match oracle (`asm_matching/` on the `byte-match` branch) is Niehztog's, and Nugwa628 found many of the
  difference classes it measures.
- [D2MOO](https://github.com/ThePhrozenKeep/D2MOO) supplied many of the structure layouts
  this work started from in 2021, though it went another direction since.

## License

MIT, see [LICENSE](LICENSE). Vendored code keeps its own license: `3rdparty/libbacktrace/`.

The `.cpp.map` files map every function and line back to its address in 1.14d `Game.exe`. They
are part of this work under the same license: if you use them, credit Redivivus and link here.

Diablo and Blizzard Entertainment are trademarks of Blizzard Entertainment, Inc. This
project is not affiliated with or endorsed by Blizzard.
