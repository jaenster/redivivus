# Redivivus

> **This is the `byte-match` branch: the byte-matched build.** Every function compiles with
> Visual C++ 2005 SP1 to the same bytes as 1.14d, and the figures below are measured here. It is
> maintained, and byte-matching pull requests go here. The game itself is developed on
> [`main`](https://github.com/jaenster/redivivus/tree/main), which fixes bugs and no longer keeps the exact bytes.

[![Discord](https://img.shields.io/badge/Discord-join%20the%20chat-5865F2?logo=discord&logoColor=white)](https://discord.gg/MHK2Dg9)
[![redivivus.app](https://img.shields.io/badge/redivivus.app-site-8f2b2b)](https://redivivus.app)

[![Functions identical to 1.14d](https://img.shields.io/badge/functions%20identical-100.00%25-2e7d32?style=for-the-badge)](BYTE-MATCHING.md)
[![Code bytes identical](https://img.shields.io/badge/code%20bytes%20identical-100.00%25-1565c0?style=for-the-badge)](BYTE-MATCHING.md)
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
- Functions whose machine code is identical to 1.14d, compiled with Visual C++ 2005 SP1: 14,887 of 14,887 (100.00%), of which 3,205 hand-written.
- Code bytes identical: 2,612,819 of 2,612,819 (100.00%).
- A 64-bit build links (mingw x86-64, strict); its dedicated server loads the game data and shuts down cleanly under Wine. 7 pointer-width casts left, from 7,955.
- The game server is also a library with a C API (`redivivus_server`, [docs/server-api.md](docs/server-api.md)): a host brings its own realm through callbacks. Built for Linux, macOS and Windows (mingw); the Linux tarball ships the header, the libraries and a pkg-config file.

## What it does

|Part|What you get|
|-|-|
|The game|`d2.exe`, a drop-in for `Game.exe`: single player works, and a full playthrough has been completed on the Visual C++ 2005 build|
|Dedicated server|`d2host`, the game server with no window or sound, for Windows, Linux and macOS. It runs in a slim container|
|Server library|The same server as a library with a C API, so a host program brings its own realm: [docs/server-api.md](docs/server-api.md)|
|Renderers|The original DirectDraw, Direct3D, Glide and GDI modes on Windows; D2OpenGL (`-opengl`, opt-in on Windows, the default on Linux); a software renderer on SDL3 for macOS and Linux|
|Videos on new systems|Bink and Smacker videos play through FFmpeg where the original video DLLs do not exist (64-bit, macOS, Linux)|
|Extras|Opt-in rebuilds of the launcher (`Diablo II.exe`), the 1.07 beta telnet console, the video test, the installer, the Battle.net patcher and Blizzard's MPQ tools|
|Crash reports|A crash writes a report with a stack trace next to the executable: [docs/crash-reports.md](docs/crash-reports.md)|

There is no mod system in this tree.

## Platforms

|Platform|What builds|State|CI|
|-|-|-|-|
|Windows 32-bit (mingw)|game, server|the reference build; plays|builds from a clean clone|
|Windows, Visual Studio 2022 / 2026|game, server|for stepping through the source in the debugger|builds x86 and x64 debug|
|macOS arm64|`Diablo II.app`, server|reaches Act 1, saves and loads; some 64-bit bugs left|builds, runs the tests|
|Linux x86_64 and arm64 (clang)|game, server, server library|builds; the server starts in a slim container|builds, runs the tests, packs a tarball|
|Windows 64-bit (mingw)|game, server|an experiment, not a release: the game plays under Wine, not yet tested on Windows|links the server|
|Visual C++ 2005 SP1|objects only|the byte-matching measurement, see below|compiles every file, compares on `byte-match`|
|Original Mac i386 compiler|objects only|compares the Mac-only code with the Mac release|none|

What each build produces, its toolchain and its exact status: [docs/build-targets.md](docs/build-targets.md).

## Building

The usual build is the 32-bit Windows one, with a mingw-w64 cross compiler, CMake and Ninja,
from macOS, Linux or Windows:

```sh
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
cmake --build build
```

Copy `build/d2.exe` next to `Game.exe` in your Diablo II folder and run `d2.exe -w`.

|Guide|For|
|-|-|
|[docs/building.md](docs/building.md)|the Windows build, step by step, and running it|
|[docs/building-msvc.md](docs/building-msvc.md)|Visual Studio|
|[docs/building-x64.md](docs/building-x64.md)|the 64-bit experiment and the video DLL replacements|
|[docs/build-targets.md](docs/build-targets.md)|macOS, Linux, the server and every other target|
|[docs/original-compilers.md](docs/original-compilers.md)|building with the compilers that built the original|
|[docs/testing.md](docs/testing.md)|the test programs|

It can still crash, rarely. Please attach the crash report to an
[issue](https://github.com/jaenster/redivivus/issues).

## Byte matching

How do we know the source is faithful? Each function is compiled with the compiler Blizzard
used, Visual C++ 2005 SP1, and its machine code is compared with the shipped `Game.exe`. The
figures above come from that comparison. What is compared, what is left out, and the chart:
[BYTE-MATCHING.md](BYTE-MATCHING.md).

The names, types and structure layouts are reconstructions from the Ghidra databases; the
function bodies are maintained in this tree and checked against the original's machine code.
How the tree is laid out: [docs/layout.md](docs/layout.md). How it came about:
[redivivus.app/about](https://redivivus.app/about).

## Contributing

A function body that compiles to the original is welcome as a pull request, one function per commit.
A fix to a declaration (a wrong type, a missing parameter) is sent as a proposal against the Ghidra
databases and applied with you as the git author. The rules, the tools and which door a finding takes:
[CONTRIBUTING.md](CONTRIBUTING.md).

## Credits

- Much of the 1.14d reverse-engineering comes from [blizzhackers](https://blizzhackers.dev),
  dzik in particular.
- The byte-match oracle in `asm_matching/` is Niehztog's, and Nugwa628 found many of the
  difference classes it measures.
- [D2MOO](https://github.com/ThePhrozenKeep/D2MOO) supplied many of the structure layouts
  this work started from in 2021, though it went another direction since.

## License

MIT, see [LICENSE](LICENSE). Vendored code keeps its own license: `3rdparty/libbacktrace/`.

The `.cpp.map` files map every function and line back to its address in 1.14d `Game.exe`. They
are part of this work under the same license: if you use them, credit Redivivus and link here.

Diablo and Blizzard Entertainment are trademarks of Blizzard Entertainment, Inc. This
project is not affiliated with or endorsed by Blizzard.
