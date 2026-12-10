# How the tree is laid out

The tree is organised by the module names the game itself uses (`D2Client`, `D2Common`,
`D2Game`, `D2Win`, `D2gfx`, `Fog`, ...), and inside each module by the folders Blizzard's own
source paths show where the binaries record them (for example `D2Game/Quests/`, `D2Win/Src/`).

|Directory|What is in it|
|-|-|
|`Source/<module>/`|Blizzard's modules, one directory each, generated|
|`Source/Storm/`|Storm, Blizzard's own library, generated|
|`Source/StormMac/`|Storm's Mac layer, built only for the Mac comparison (`cmake/mac.cmake`)|
|`Source/TelnetD/`|the 1.07 beta telnet console DLL, reconstructed by hand, built with `-DREDIVIVUS_TELNETD=ON` (`Source/TelnetD/README.md`)|
|`Source/D2VideoTest/`|the 1.13d video test (`D2VidTst.exe`), reconstructed by hand, its own opt-in target `d2videotest`|
|`Source/Launcher/`|`Diablo II.exe`, the stub that starts `Game.exe`, reconstructed by hand from the LoD 1.07 build, built with `-DREDIVIVUS_LAUNCHER=ON` (`Source/Launcher/README.md`)|
|`Source/D2Headers/`|the shared headers `d2_platform.h` and `d2_enums.h`|
|`Source/globals/`|the game's global data, generated|
|`3rdparty/crashy/`|the crash-report library, generated|
|`Redivivus/`|hand-written support code: the host glue, tracing, the crash handler|
|`Redivivus/Lua/`|the mod host and its runtime, built with `-DREDIVIVUS_MODS=ON` (`Redivivus/Lua/README.md`)|
|`3rdparty/libbacktrace/`, `3rdparty/implibs/`|vendored code and the import-library definitions|
|`3rdparty/luajit/`|LuaJIT 2.1, vendored unmodified for the mod host (`3rdparty/luajit/PROVENANCE`)|
|`tools/MoPaq/`|Blizzard's Mopaq-API (the MPQ writer) as the 2003 patcher links it, built with `-DREDIVIVUS_TOOLS=ON` (`tools/MoPaq/README.md` lists every revision in the tree)|
|`tools/MoPaq2024/`, `tools/Signature/`|the 2024 MPQ tools, their Mopaq-API and the map signer, built with `-DREDIVIVUS_TOOLS=ON` against the tree's Storm|
|`tools/compat/`|ours: the tree's 1.14d Storm built once for the tools, and `storm114`, the one layer that sees its headers|
|`tools/DiabInst/`|the Diablo II 1.00 installer `INSTALL.EXE` and uninstaller `DIIUnin.exe`, built with `-DREDIVIVUS_TOOLS=ON` (`tools/DiabInst/README.md`)|
|`tools/StarInstaller/`|the classic Mac OS Diablo II 1.00 installer (StarInstaller, PowerPC) and its launcher, compiled to object files only with `-DREDIVIVUS_TOOLS=ON` (`tools/StarInstaller/README.md`)|
|`tools/Battle.net/Patcher/`|the Battle.net patcher of 1.10-1.14d, `BNUpdate.exe` and the `Prepatch` stub of the patch executables, built with `-DREDIVIVUS_TOOLS=ON` (`tools/Battle.net/Patcher/README.md`)|
|`project.json`|the module table (below)|

## Modules

Each module builds into its own static library, and the executable links them whole in the
order of the 1.14d link. 1.14d merged the separate DLLs of earlier versions into one
`Game.exe`; the libraries are those DLLs again, linked the way 1.14d links them.

`project.json` holds the module table: each module's directory, kind, the modules it may use
with the evidence for each (the 1.13d DLL import tables), documented exceptions, the link order,
and whether the module is strict. `Source/modules.cmake` is generated from it, and the configure
step fails when the two disagree.

Includes are rooted at the tree: `#include "Source/D2Common/Items/Items.h"`. Every file
includes what it uses and forward-declares types it only points at.

## The module gates

The build writes `build/module-gates.tsv`: every include that crosses a module boundary the
original 1.13d imports did not allow, per pair of modules, and `build/module-gates-summary.tsv`,
one row per module. A strict module fails the build on such an include instead of reporting it,
so once a module has none it cannot gain one again. The goal is every module strict.
