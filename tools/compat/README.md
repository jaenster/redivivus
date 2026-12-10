# Shared Storm layer for the tools (ours, not original)

Every tool in `tools/` that links Storm links the tree's own **1.14d Storm** (`Source/Storm`), never
a newer one. This directory builds that Storm once and holds the one piece of code that sees its
headers. Nothing here is original.

|Part|What it is|
|-|-|
|`CMakeLists.txt`|The targets `ToolsStorm` (every unit of `Source/Storm`), `ToolsStormSupport` (Storm's globals in `Source/globals` and the EH vector iterators in `Redivivus/d2_crt_impl.cpp`) and `ToolsStorm114`, all compiled with the game build's flags, and the function `tools_d2_unit(<target>)` that gives those flags, defines and the tree root to a tool's own unit that includes `Source/Storm` headers|
|`storm114/`|`Storm114.h` and `Storm114.cpp`: the 1.14d calls under neutral names and types (`namespace storm114`). `Storm114.cpp` is the only unit that includes `Source/Storm` headers. It also runs Storm's C++ static initialisers (critical sections and list heads), which the game runs from `Redivivus/d2_static_init.cpp`|

Link it as `$<LINK_GROUP:RESCAN,ToolsStorm114,ToolsStorm,ToolsStormSupport>`: Storm's units and the
support units reference each other in both directions.

## Who uses it

|Tool|Its own Storm API, on top of `storm114`|
|-|-|
|`tools/MoPaq2024`, `tools/Signature`|the 2024 Storm, OsClient, `bc` and `blz` surface (`tools/MoPaq2024/compat`)|
|`tools/DiabInst`|the Storm 1.00 calls of `INSTALL.EXE` and `DIIUnin.exe` (`tools/DiabInst/compat`)|
|`tools/Battle.net/Patcher`|the 2003 Storm calls of `BNUpdate.exe` and the Prepatch stubs (`tools/Battle.net/Patcher/compat`, plus `compat/storm114/Patcher114.cpp`, built with `tools_d2_unit`)|

## Why here

`storm114` grew up inside the 2024 MoPaq tree, but the 2000 installer and the 2003 patcher need it as
much as the 2024 tools do. Kept under `tools/MoPaq2024`, every Diablo II era tool would depend on a
folder named after a 2024 build. What stays in `tools/MoPaq2024/compat` is only what is specific to
the 2024 API.
