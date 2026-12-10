# StarInstaller: the Mac Diablo II 1.00 installer

StarInstaller is Blizzard's installer for the classic Mac OS release of Diablo II. This directory rebuilds, from its disassembly, the "Diablo II Installer" application on the Mac 1.00 Install disc (HFS volume dated 2000-06-22). It is PowerPC code built with Metrowerks CodeWarrior C++ (Pro 5 or later: the linked MSL `printf` parser knows the AltiVec `v` modifier).

Blizzard's bugs are kept and marked where they occur. The code has never run as a program here: it compiles to object files and nothing more (see [What is built](#what-is-built)).

## The application

The disc's "Diablo II Installer" is two programs.

- **The launcher.** The file's data fork is a 3296-byte PEF with one function of its own, `main`. If a copy of the installer already runs (a process with the launcher's own name) it brings that to the front and quits. Otherwise it writes its resources `'Fork'` 0 and 1 out as the data and resource forks of a new application with its own name, creator `D2In`, in "Cleanup At Startup" on the system disk, launches it and quits. The Finder deletes the copy at the next startup. Any failure shows DLOG 5100 ("The installer cannot start up.").
- **The installer.** `'Fork'` 0 (298001 bytes) is a data fork holding two PEF containers: the installer at offset 0 (0x1cc2a bytes) and the Storm shared library at 0x1cc30 (0x2bfe1 bytes). The copy's `cfrg` 0 names both, so the Code Fragment Manager resolves the installer's Storm imports from the same file. `'Fork'` 1 (106180 bytes) is the installer's resource fork: 119 resources of 37 types.

The installer has 621 functions: code 0x10000000-0x1001a870, data 0x1001a870 (0x71ac bytes), 282 imports (InterfaceLib 225, Storm 48, AppearanceLib 6, ThreadsLib, DisplayLib and MathLib 1 each). Its main vector is `__start`; there is no init or term routine. There are no traceback tables, no exports and no vtables.

### The name

`StarInstaller` is attested: the binary passes `StarInstaller.cpp`, `StarInstallerFiles.cpp` and `StarInstallerPage.cpp` as `__FILE__` to Storm's allocator. It descends from the StarCraft installer: its `FMem` 1000 resource (Storm's memory pools) is named "Starcraft Installer memory configuration", and its text is drawn with StarCraft `.fnt` bitmap fonts (`SetupDat\Font\font16.fnt`, `font16x.fnt`, `font32.fnt`).

### Relation to DiabInst

`tools/DiabInst` is the Windows 1.00 installer. The two share code, but the Mac installer is a different program.

- **Shared:** the Mopaq-API archive writer, the data cipher that encrypts the CD key (`Crypt.cpp`), the CD-key check, and the `.fnt` text renderer.
- **Different:** there are no scripts. The install is one static table of 26 records compiled into the data section, and the screens are `STR#` resources with inline tags instead of `.vis` files. There is no undo file and no uninstaller.

|StarInstaller|DiabInst counterpart|
|-|-|
|`Source/Crypt.cpp`|`Source/Crypt.cpp`, function for function, plus two byte-swap helpers|
|`Source/CDKey.cpp` (the key check)|`Source/UserDlg.cpp`: `CheckName`, `CheckCDKey`, `DecodeCDKey` in one function|
|`Source/Font.cpp`|`Source/Font.cpp`, function for function, plus `TextSetSurface` and a MacRoman to PC character map; no `TextWidth`, `TextPrintf`|
|`Source/StarInstallerFiles.cpp`, encrypted add|`Source/DiskUndo.cpp`'s `encryptkey` add and `Source/MpqUtil.cpp`'s `MpqAddData`|
|the install table (`StarInstallerFiles.cpp`)|the `.ins` scripts (`Source/IScript.cpp`)|
|the `STR#` pages (`StarInstallerPage.cpp`)|the `.vis` scripts (`Source/VScript.cpp`, `Source/VItems.cpp`)|
|`Mopaq/MPQAPI.cpp`, `Mopaq/ENCRYPT.CPP`, `Mopaq/Sign.cpp`|`Mopaq2000/MPQAPI.cpp`, `Mopaq2000/Encrypt.cpp`, `Mopaq2000/Sign.cpp`|
|`Mopaq/stpl.h`|`Mopaq2000/sapi.h` (Storm's list templates)|
|-|the undo units, `UndoFile.cpp`, the uninstaller|

## What is built

|Target|Output|Sources|
|-|-|-|
|`starinstaller`|object files (a CMake object library)|`Source/`, `Mopaq/`, `Launcher/`|

22 translation units, compiled with `-Wall -Wextra -Werror -fsigned-char` (Metrowerks treats plain `char` as signed). `__FILE__` is mapped to the bare file name (`-fmacro-prefix-map`), as the original passes it.

Nothing links and nothing runs. This is classic Mac OS Toolbox code: it needs the Toolbox (InterfaceLib and the other system fragments), the Code Fragment Manager to load it and Mac Storm to import from. None of these exists here, and `compat/` only declares them. The build proves that the sources are complete, consistent C++ against those declarations. The behaviour of a few units is tested on the host (see [Verification](#verification)).

The target is off by default. From the tree's root, with the repo's i686 toolchain:

```sh
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
cmake --build build --target starinstaller
```

Standalone, for 32-bit big-endian PowerPC (the original's byte order and word size) with an LLVM clang that has the PowerPC target (Homebrew `llvm`; `-DSI_CLANG=<path>` overrides):

```sh
cmake -S tools/StarInstaller -B build-starinstaller-ppc -DCMAKE_TOOLCHAIN_FILE=cmake/powerpc-clang.cmake
cmake --build build-starinstaller-ppc
```

A relative toolchain path is looked up in the build directory, then in the source directory. Any other C++17 compiler builds the standalone project too. Nothing here changes `d2.exe`.

## The compat layer

`compat/` is ours. It holds declarations only, never implementations, and none of it is Apple's, Metrowerks' or Blizzard's headers.

|File|What it is|
|-|-|
|`MacToolbox.h`|the Toolbox functions, structures and constants the installer uses, written from Apple's public documentation. Structures have 68k alignment (2-byte packing), as CodeWarrior's `align=mac68k` lays them out on PowerPC; field offsets are annotated for the 32-bit target. `pascal` is empty (PowerPC has one calling convention); UPPs are routine-descriptor pointers. Unclear points are marked `unsure:`|
|`MacStorm.h`|what the installer imports from Mac Storm: the Storm API (`S*`), Storm's Win32 compatibility layer (`CreateFile`, `ReadFile`, critical sections, `CopyMemory`/`ZeroMemory` as real functions) and Mac-only helpers. `qd` comes from Storm too. Storm's `__nw__FUl` and `__dl__FPv` are the global `operator new` and `delete`|
|`Libraries.h`|the statically linked third-party code that is not rebuilt: PKWARE implode, the Internet Config glue, two MoreFiles routines|
|`Endian.h`|little-endian to host conversions (`SwapLE16`, `SwapLE32`, `ReadLE16`, `ReadLE32`)|
|`libc/`|the C library declarations the installer uses from MSL, for the bare PowerPC compile only, which has no C library headers|

**Byte order.** The installer only ever ran on big-endian PowerPC, but every on-disk structure it touches is little-endian, as on Windows: MPQ headers and tables, sector offsets, RIFF/WAVE chunks, `.fnt` glyph offsets, the `'REV:'` trailer. The binary swaps each with `lwbrx`/`lhbrx`/`stwbrx`. The sources write those swaps as little-endian to host conversions. On PowerPC they are the same swap; on a little-endian host they are the identity, so the code keeps its meaning there and can be tested. The original's two out-of-line swap helpers (`SwapWordsLE`, `SwapDwordsLE` in `Crypt.cpp`) remain reconstructed functions.

## Layout

|Path|What it is|
|-|-|
|`Source/`|the installer's own units, and `StarInstaller.h`, the declarations they share|
|`Mopaq/`|the Mopaq-API as the installer links it: `MPQAPI.cpp`, `ENCRYPT.CPP`, `Sign.cpp`, `mpqapi.h`, and `stpl.h` (Storm's list templates in their Mac 1.00 shape)|
|`Launcher/`|`Launcher.cpp`, the launcher's `main`|
|`compat/`|ours: Toolbox, Storm, library and C library declarations, the byte-order helpers (above)|
|`cmake/powerpc-clang.cmake`|the standalone PowerPC toolchain|
|`test/`|the structural check against the binary and the native behaviour tests ([test/README.md](test/README.md))|

`ENCRYPT.CPP` keeps the original's upper-case name; CMake compiles it as C++. The resource fork (dialogs, strings, icons, fonts) is Blizzard data and is not included. It is described below.

## Units

In link order, which is address order in the 1.00 installer. The range runs from the unit's first function to the next unit's. The function count is the number of `// 1.00 Mac: <address>` comments on function definitions in the file.

"Attested" means the binary passes the file name as `__FILE__` with a `__LINE__` to `SMemAlloc` or `SMemFree`; the lines are listed. "Ours" means nothing in the binary names the unit; the reason it is a unit of its own is given. Only five units allocate memory, so only five are attested.

Several boundaries come from the Lord of Destruction 1.07 installer. It was built with a newer CodeWarrior that emits each unit's functions in reverse source order and closes each unit with an `__sinit` stub, so its units can be read off the code. Where 1.00 shows no boundary, the LoD layout gives one (assuming the source order of each file did not change).

|Unit|Range|Functions|Name|
|-|-|-|-|
|MSL runtime|0x10000000-0x10000384|6|library, not rebuilt (`__start`, `__div2u`, ...)|
|`AppShell.cpp`|0x10000384-0x10000480|2|ours. First unit after the runtime; no strings, no allocation|
|`UIUtil.cpp`|0x10000480-0x10000720|6|ours. Its globals sit just before the install table in the data|
|`Crypt.cpp`|0x10000720-0x100027a4|22|ours, the name of the Windows counterpart. No strings; may be the head of `StarInstallerFiles.cpp`|
|`InstallerErrors.cpp`|0x100027a4-0x10002b28|5|ours. Its one literal, `"  (%d)"`, is the first of the literal pool and precedes the install table's strings|
|`StarInstallerFiles.cpp`|0x10002b28-0x10006508|33|attested, lines 262, 277, 301, 317, 359, 375, 412, 594, 1252, 1356|
|`ProgressDialog.cpp`|0x10006508-0x10006960|7|ours. Nothing in 1.00 separates it from `StarInstallerFiles.cpp`; in LoD it is a unit of its own, bounded by the Files unit's `__sinit` and its own|
|`TextDialog.cpp`|0x10006960-0x10007488|16|ours. The first unit to use the global past the progress dialog's|
|`LaunchURL.cpp`|0x10007488-0x100077ec|1|ours. In LoD it is in neither the TextDialog run nor the Options run; its empty Pascal literal and its initialiser have TOC entries of their own|
|`StarInstallerOptions.cpp`|0x100077ec-0x10008578|7|inferred from LoD 1.07, whose counterpart of `RunInstallOptionsDialog` passes this name as `__FILE__` (lines 144 and 242). 1.00 passes none here|
|MoreFiles `PBXGetVolInfoSyncGlue`|0x10008578-0x100085f8|-|library, not rebuilt|
|`AliasUtil.cpp`|0x100085f8-0x100088ac|2|ours. In LoD these functions come after the Options unit's `__sinit`, so they are not part of it|
|`StarInstaller.cpp`|0x100088ac-0x1000ac0c|32|attested, lines 269, 283, 295, 296|
|`DialogHelpers.cpp`|0x1000ac0c-0x1000b068|8|ours. In LoD, `StarInstaller.cpp` ends at its `__sinit` and these helpers follow it|
|`CDKey.cpp`|0x1000b068-0x1000c154|13|ours. No strings; placed by its data (the key alphabet, the saved texts)|
|`FinderEvents.cpp`|0x1000c154-0x1000cb24|14|ours. Placed by contiguity and its data block|
|MoreFiles `FSpGetFullPath`|0x1000cb24-0x1000cd30|-|library, not rebuilt|
|`AppEvents.cpp`|0x1000cd30-0x1000cfc4|8|ours. Placed by contiguity; its globals follow `StarInstaller.cpp`'s|
|`StarInstallerPage.cpp`|0x1000cfc4-0x1000e778|22|attested, lines 254, 260, 754, 796|
|`Font.cpp`|0x1000e778-0x1000f490|14|ours. A closed call graph after the page code, file I/O injected by the page, data after the page's, and a unit of its own in DiabInst. Medium: its zero-initialised data is not in code order|
|`DlgUtil.cpp`|0x1000f490-0x10010a24|21|ours. Its only literal is `"\r\r"`|
|PKWARE implode|0x10010a24-0x10011868|-|library, not rebuilt (8 functions)|
|Internet Config glue|0x10011868-0x10011c24|-|library, not rebuilt (7 functions)|
|`Mopaq/ENCRYPT.CPP`|0x10011c24-0x100120c4|7|attested, lines 163, 188, 193|
|`Mopaq/MPQAPI.cpp`|0x100120c4-0x10014b24|37 + 8|attested, lines 204, 205, 348, 370, 840, 866, 901, 939, 941, 947, 951, 1018, 1026, 1047, 1357, 1374, 1377. The 8 are template members and implicit constructors and destructors Metrowerks emitted at 0x10014870 (listed at the end of the file)|
|`Mopaq/Sign.cpp`|0x10014b24-0x10014b44|1|ours, the name of the Windows copy (attested there). A stub|
|MSL C library|0x10014b44-0x10017e38|-|library, not rebuilt (33 functions: ctype, `wcstombs`, mem, `printf`, string, `strtoul`/`strtol`, `time`, `exit`)|
|linker glue|0x10017e38-0x1001985c|-|278 cross-TOC import stubs and `__ptr_glue`|

**Totals.** 286 of the installer's functions are reconstructed: 233 in `Source/` and 53 in `Mopaq/` (7 + 45 + 1). 56 are library code (MSL 39, PKWARE 8, Internet Config 7, MoreFiles 2) and 279 are linker glue: 621 in all. The launcher adds `main`; its other 45 functions are the Metrowerks runtime (10) and glue (35). There is no application framework: no PowerPlant, no classes with vtables. The one user class with code is `TFinderEvent` (`FinderEvents.cpp`).

**Libraries not rebuilt.** The MSL runtime and C library, PKWARE implode (its tables come from resource `pKtB` 4000; its only caller is `ENCRYPT.CPP`'s `Compress`), the Internet Config glue (only caller: `LaunchURL.cpp`), the MoreFiles routines, the Storm fragment (imported; its own code is not reconstructed), and the launcher's runtime. `compat/` declares what their callers need.

## How the files are reconstructed

- **Addresses.** Each function carries its 1.00 address as `// 1.00 Mac: <address>` (lower-case hex), the launcher's as `// 1.00 Launcher: <address>`. Globals carry theirs too, in address order. Template members carry theirs in `stpl.h`.
- **Address order.** Each unit holds the functions of its range in address order, which for Metrowerks is source order. Each file's header says what the unit holds, its range, whether its name is attested and why it is a unit of its own.
- **`__FILE__` and `__LINE__`.** In the five attested units every `SMemAlloc`/`SMemFree` passes `__FILE__` and `__LINE__`, and sits on the line the binary passes. Blank lines stand for code the binary does not have.
- **Bugs.** Blizzard's bugs are kept. Each is marked `Bug kept:` where it occurs.
- **`unsure:`** marks a reading the instructions allow but do not decide.
- **Pascal strings** are written as C literals with the length byte spelled out (`(const unsigned char *)"\x07Helper\xA5"`). Four-character codes are written in hex with the characters in a comment.
- **Callbacks** reached through transition vectors (UPPs, the thread entry, Apple event handlers) keep the exact signatures the Toolbox calls them with.
- **Names.** Below.

## Names

The binary attests very little. It has no traceback tables (which would carry function names), no exports and no RTTI apart from Storm's list templates. What it attests:

- **Unit names**, from `__FILE__`: `StarInstallerFiles.cpp`, `StarInstaller.cpp`, `StarInstallerPage.cpp`, `ENCRYPT.CPP`, `MPQAPI.cpp`; and `StarInstallerOptions.cpp` from the LoD 1.07 installer.
- **Type names**, from the Metrowerks type records Storm's list nodes use: `_LISTFILEENTRY`, `_ARCHIVE`, `TSLinkedNode<_LISTFILEENTRY>`, `TSLinkedNode<_ARCHIVE>`.
- **Import names**: every Toolbox and Storm call (the glue stubs carry them).
- **Resource names and contents**: dialog and string list names, the page codes (`Main`, `Optn`, ...), the creators `D2In` (the installer) and `Dbl2` with type `D2pq` (the game's archives).

Everything else is a counterpart's name or ours:

|Name source|Functions|Which|
|-|-|-|
|DiabInst counterpart|77|`Crypt.cpp` (20), the key check in `CDKey.cpp` (`HexChar`, `HexValue`, `KeyCharValue`, `IsKeyAlphabet`, `DecodeKey`), `ENCRYPT.CPP` (7), `MPQAPI.cpp` (44, the template members by their Storm names) and `SignFile`|
|ours|212|the rest of the installer's own code (208 and the launcher's `main`), `TSGetLink`, and PKWARE's two memory helpers|
|MSL|50|the runtime and C library functions, in both programs|
|library documentation and imports|328|PKWARE implode (6), Internet Config (7), MoreFiles (2), and the glue stubs named by their imports (313)|

Local variables, fields, constants and the names of functions local to a unit are ours.

## The install

### Startup

`main` (0x1000ab38) sets up the menus, installs the Apple event handlers and Storm's file-error hook, and checks the system: Mac OS 8.1, Color QuickDraw, the Thread Manager, Sound Manager 3.1, Display Manager 2.0 (`STR#` 1000 items 3-7). It finds the Install disc by volume name, opens `Support\Installer Resources` and `Support\Installer Tome` on it as MPQ archives (DLOG 3007 "Insert CD" when they are missing), loads the four `SetupDat\Audio\*.wav` into Sound Manager channels, plays `StartSetup.wav`, creates the main window and runs the event loop.

`Installer Resources` is the Windows 1.00 `setup.mpq` (scripts, Windows binaries, audio, images, fonts); the Mac installer reads only its `SetupDat\Audio`, `SetupDat\Images` and `SetupDat\Font` members. `Installer Tome` holds exactly ten members (below).

### Pages

The main window (`WIND` 3000) is 592x432. Its background is `SetupDat\Images\Install.pcx`, a 600x440 picture with its 4-pixel border cropped. A page is a `STR#` resource found by its four-character name; each string is one item, text mixed with tags:

|Tag|Meaning|
|-|-|
|`<POS x,y>`|where the text that follows is drawn|
|`<CLK page>`|clicking goes to that page; `Quit` ends the installer|
|`<URL text>`|clicking opens the URL through Internet Config|
|`<APP path>`|clicking launches that application|
|`<INS n>`|clicking runs install type n|
|`<REQ n>`|the item exists only if n shares a bit with the install state|
|`<ESC>`|the Escape key activates the item|
|`<HOT>`|the next character is the item's key|
|`<BIG>`, `<MED>`, `<SML>`|font32, font16x, font16|
|`<BLU>`, `<YEL>`|colour codes 2 and 3|

The pages are `Main` (2000), `Optn` (2001), `Cont` (2002), `ISel` (2003), `Cash` (2004), `Tech` (2005) and `Upgr` (2006). The install state is a mask of the "Diablo II Files" sub-folders that exist: 1 the base files, 2 Graphics as well, 4 Movies as well.

A tag is recognised by reading the 32-bit word at its `<` and masking off the first byte, and page codes are compared the same way. That only works in PowerPC byte order; the code relies on it.

### Install types

|Type|Page item|Record mask|Installs|
|-|-|-|-|
|1|Single Player Install|0xC8000000|the game, Storm, Game Data, Speech, Sounds, the key and name, the Sprockets|
|2|Multiplayer Install|0xC4000000|type 1, plus BNUpdate and Graphics (Play disc)|
|3|Full Install|0xC2000000|type 2, plus Movies (Cinematics disc)|
|4|Upgrade from Single Player to Multi Player|0x10000000|BNUpdate and Graphics|
|5|Upgrade from Single Player to Full|0x30000000|BNUpdate, Graphics and Movies|
|6|Upgrade from Multi Player to Full|0x20000000|Movies|

### The flow

`RunInstall` (`StarInstaller.cpp`):

1. Types 1-3: the read-me (DLOG 1001), then Install Options (DLOG 3002: the folder, chosen with Standard File's `CustomPutFile`, and the Diablo II, InputSprocket and DrawSprocket check boxes). Types 4-6 install into the location saved by an earlier install.
2. The space check: the size of every record in the mask, plus 10 MB when any of the mask bits 0x02-0x20 is set, against the volume's free space.
3. `DoInstall`: for types 1-3 the license (DLOG 1000) and the CD key (DLOG 2100).
4. The install engine (`StarInstallerFiles.cpp`). `ReserveInstallFiles` resolves every target and creates it at its full size first, which is the real disk-space check. A Storm thin thread then runs `InstallThreadProc` behind the progress dialog (DLOG 3001), copying in 128 KB chunks and yielding to the dialog after each. On success `CommitInstall` moves staged system files into place and writes the install log; on failure or Cancel `RollbackInstall` deletes everything the install created.
5. The location is saved with `SRegSaveData("Diablo II Mac", "Install Location")`.
6. The Finder opens the folder with the installed items selected; then Registration (DLOG 3004) and Installation Complete (DLOG 3006, or 3005 when a restart is needed).

### The install table

The table is the install script: `InstallFileEntry g_InstallFiles[26]` at 0x1001b230, 0xb4 bytes per record (`StarInstaller.h`). A record has a volume, a destination folder or archive, a source, a file name, flags, a Finder icon position, creator and type, a fixed size for files on discs not yet inserted, and runtime state.

|Flag|Meaning|
|-|-|
|0x1|the source is a member of the Installer Tome; otherwise a file on the CD, copied with both forks|
|0x2|the destination is a member of the archive named by the record (0x4: added raw rather than compressed and encrypted)|
|0x10, 0x20|a system file for Control Panels or Extensions, staged in a temporary folder and moved in by `CommitInstall` when it is newer (`'vers'` 1, then the dates)|
|0x40|register the application in the desktop database and make an alias|
|0x100|installing it needs a restart|
|0x200, 0x400|the member is the encrypted CD key, the encrypted owner name|
|0x2000|a disc record: ask for that disc and reopen the archives|
|high byte|the install-type mask|

The 26 records: the Install disc; the data and resource forks of Diablo II, Storm and BNUpdate into "Diablo II Files"; DrawSprocketLib and the InputSprocket Extension into Extensions; Game Data, Speech and Sounds from the CD; the CD key and the owner name, and the forks of Diablo II, Storm and BNUpdate again, as members of "Diablo II Sounds"; the Play disc and Graphics; the Cinematics disc and Movies.

**Tome members.** A member `DF.x` or `RF.x` is written to the data or resource fork of the Mac file `x`, so two records make one file. The Tome holds exactly `DF.`/`RF.` of Diablo II, Storm, BNUpdate, DrawSprocketLib and InputSprocket Extension. A `DF.` member of at least 32 bytes may end in a little-endian `'REV:'` trailer: the magic, the creation date, flags, type, creator, the modification date and time. Its flags say which of type and creator, dates and Finder flags (in the flags' high 16 bits) are valid; a trailer is not file data. After the copy the installer applies them to the file.

### The resource fork

|Resource|What it is|
|-|-|
|`cfrg` 0|the two code fragments in the data fork: the installer and `Storm`|
|`CODE` 0, 1; `ALRT`/`DITL` 999|a 68k stub that says the installer needs a PowerPC|
|`WIND` 3000, `wctb` 3000|the main window|
|`STR#` 2000-2006|the pages|
|`STR#` 1000|the installer's messages: system requirements, errors, progress texts, the log's name and header, the registration URL|
|`STR#` 2199|the CD-key errors|
|`STR#` 2100, 3002; `hdlg` 2100, 3002|balloon help for the CD-key and options dialogs|
|`DLOG`/`DITL` 1000, 1001; `TEXT`/`styl` 1000, 1001|the license and the read-me|
|`DLOG`/`DITL` 2100|the CD-key dialog: a name field and four key groups|
|`DLOG`/`DITL` 3001, 3002, 3004, 3005, 3006, 3007|progress, options, registration, complete (with and without restart), insert CD|
|`dctb`, `dlgx`, `actb`|dialog colour tables and Appearance extensions|
|`CDEF` 1000, `CNTL` 2103, 30021|the balloon-help toggle button (68k control definition)|
|`MBAR` 128, `MENU` 128-130|Apple, File, Edit|
|`pKtB` 4000, `pKcR` 4000|PKWARE DCL 1.11 tables; the CRC table is not referenced|
|`FMem` 1000, `WRes` 201, `STR#` 300, `DLOG`/`DITL` 200, `FOND`/`NFNT` 1000/2000|read by Storm: memory pools, its window resource, the preferences file name, its message box, its Arial and Times fonts|
|`BNDL`, `FREF`, icon families, `D2In` 0|the Finder: creator `D2In`, document type `Smpq`|
|`vers` 1, 2; `SIZE` -1|"1.1", "Installer 1.1"; 6000K|
|`ALRT`/`DITL` 128, `DITL` 210, 211, 641, 2735|leftovers nothing uses|

### The CD key

The CD-key dialog (DLOG 2100) takes a name and a key in four groups of four. `CheckNameAndCDKey` accepts the same entries as the Windows installer: a name of 1 to 31 characters without `"`; a key of 16 characters from the key alphabet whose decoded checksum matches; and a product code of 6 or 7. A failure is shown from `STR#` 2199.

The installer stores the key and the name, as typed, encrypted with `Crypt.cpp`'s cipher, as two members of the "Diablo II Sounds" archive in the install folder: `data\global\sfx\cursor\wavindx.wav` holds the key and `curindx.wav` the name (archive flags 0x30201, compressed and encrypted). The data cipher is the Windows one, with the same fixed-seed password (19 bytes from Storm's MSVC-compatible `rand` after `srand(0x150b)`), so the encrypted data is byte-identical to what the Windows installer produces for the same input. It is obfuscation, not secrecy: anyone with the installer can decrypt them.

No real CD key is in this directory, its tests or this document.

## The Mopaq-API

The installer writes into an archive for the key and name members and the Tome members added to "Diablo II Sounds". `Mopaq/` is the Mopaq-API it links, the same Blizzard code as the Windows 1.00 installer's (`tools/DiabInst/Mopaq2000`): the 37 functions of `MPQAPI.cpp` are those of the Windows copy, one for one, in the same source order, and the line gaps inside each function match except where byte swaps were inserted. The function, structure and constant names are the Windows copy's. Nothing is shared with `tools/MoPaq2024` at build time.

The differences from the Windows copy (`Mopaq/MPQAPI.cpp`'s header has them function by function):

|Point|Mac 1.00|Windows 1.00 (`Mopaq2000`)|
|-|-|-|
|Calling convention|one PowerPC convention|`__stdcall` API, `__fastcall` internals|
|Byte order|every on-disk structure stays little-endian: the header fields, the hash and block tables and the sector offset tables are swapped on read and write; `Encrypt`/`Decrypt` swap the buffer around the cipher|native|
|File calls|Storm's Win32 layer; `CreateFile` failure is tested as 0|Win32|
|`MPQCreateArchive`|a null name or an open failure returns `(HARCHIVE)-1`; `maxFiles` is not raised to 16, only rounded to a power of two|`NULL`; raises `maxFiles` to 16|
|`Compress`|the 36312-byte implode work buffer is a function-local static allocated on the first call|on the stack|
|`add_free_block`|real recursion|turned into a loop|
|Lists|Storm's list walk; nodes freed with Storm's global `delete`|`sapi.h` allocator|
|`SignFile`|a stub that always fails|RSA signing|
|Line numbers|shifted where swaps were inserted (`~_ARCHIVE` 204/205, `setup_archive` 348/370, `write_list_file` 840/866, `read_list_file` 901, `read_file` 939-1026, `ProcessBuffer` 1047, `AddFile` 1357-1377)|189/190, 318/337, 771/797, 832, 870-954, 973, 1283-1303|

Everything else, the bugs included, is the Windows behaviour: first-fit free space, the list-file upkeep and its misread. The differences from `tools/MoPaq2024` listed in [the DiabInst README](../DiabInst/README.md#the-mopaq-api) therefore hold for the Mac copy too.

## Blizzard's bugs, kept

Each is marked `Bug kept:` in the file.

- **`AppShell.cpp`**: `FatalError`'s debugger path never sets its exit flag; `BlockMove` copies 256 bytes of the format string whatever its length.
- **`Crypt.cpp`**: the SHA rotate is an arithmetic shift on signed words, so it is not a rotate when the top bit is set; an empty password reads past its terminator.
- **`StarInstallerFiles.cpp`**:
  - `ExtractMpqFileToFork` does not test `FSpOpenRF`'s result.
  - `CreateTempStagingFolder` writes the tens digit only from attempt 11; with all 100 names taken it returns `noErr` with the folder unset, which `InstallThreadProc` then copies.
  - `MoveToSystemFolder` deletes the wrong spec when the Trash already holds that name.
  - `CopyFileBothForks` returns `noErr` without copying when its buffer cannot be allocated.
  - `RegisterAppInDesktopDB` ignores its folder-and-name match, and leaks five of six icon handles per type.
  - The install log leaks the path handle on an append failure.
  - `InstallThreadProc` tests the target archive against `NULL`, which the Mac `MPQCreateArchive` never returns on failure.
- **`StarInstallerOptions.cpp`**: `GetDialogItemText` may write 256 bytes into 128-byte buffers; `SelectFolderFilter` uses `yourDataPtr` (NULL) instead of `theDialog`.
- **`AliasUtil.cpp`**: the alias handle leaks when `AddResource` fails; a failed `CloseResFile` is closed again.
- **`StarInstaller.cpp`**:
  - `LoadSoundFromArchive` does not close the file when a read fails.
  - `PlaySound` ignores `ParseWaveFile`'s result, and passes the sample rate to `FixRatio` as 16 bits.
  - Opening the archives copies the paths before testing them for NULL, and leaves the result unset without a resources path.
  - `InsertDiscFilter`'s tick count is never set, so every null event rescans the volumes.
  - `DoInstall` passes the name and key uninitialised for the add-on installs.
  - Loading the install location leaves the result unset when nothing is stored.
  - `DoMenuCommand` looks the Apple menu up as menu 1, which does not exist.
- **`DialogHelpers.cpp`**: `EndModalMenus` writes `|=` where `&` was meant, so every menu ends up enabled.
- **`CDKey.cpp`**: the key buffer's size is not checked; the saved texts are read back as `Str255` into 16-byte buffers (the filter keeps both safe).
- **`FinderEvents.cpp`**: with no Finder process found the event goes to signature 0.
- **`StarInstallerPage.cpp`**: `<SML>` text is measured with font16x; text before an item's first `<POS>` is measured from the previous item's position.
- **`TextDialog.cpp`**: the user-item descriptor leaks when the dialog does not load; `TEGetHeight` is handed NULL when there is no text; the `TEXT` handle is loaded again instead of the `styl` one.
- **`LaunchURL.cpp`**: with no URL `ICStop` is called on an unset instance; the handle `ICParseURL` fills is never disposed.
- **`DlgUtil.cpp`**: `AlertAppearance` leaves the button fields unset for a `showCancel` other than 0 or 1.
- **`ENCRYPT.CPP`**: `Hash` indexes before its row for characters above 0x7f; `Compress` frees its static buffer on every return and reuses it.
- **`MPQAPI.cpp`**:
  - The archive list is never constructed on the Mac (no fragment init routine), so linking the first archive writes to address 0. Here the constructor runs.
  - `setup_archive` starts the first file at the lower table offset.
  - `CompactBlockTable`'s first loop has no lower bound.
  - `AllocateFileBlock` returns 0, a valid index, when nothing is free.
  - `read_file` counts sectors from the compressed size, so a list file of more than one sector is lost; it always uses the list file's key; it decrypts the offset table of any file; it tests the block size, not `outsize`.
  - `ValidateFlags` drops the replace flag.
  - `MPQCloseArchive` deletes `(signature)` from the current directory.

## Variants

The same installer exists in three other builds. Each was compared function by function against 1.00 English with masked byte comparison.

|Variant|Difference from 1.00 English|
|-|-|
|1.00 French|334 functions the same, 8 changed: a 27th record (`Support:Diablo II Patch`), Tome members under a `103b` prefix (game 1.03b), and a registration step that `STR#` 1000 item 33 can switch off. The libraries are identical|
|1.00 Japanese|the French changes with prefix `103c`, plus Japanese text: the `.fnt` renderer (`Font.cpp` and the page's font callbacks) is replaced by QuickDraw text with double-byte Shift-JIS in Osaka; `DoMenuCommand` looks up menu 128. 303 the same, 24 changed or equivalent, 1 added, 15 removed|
|Lord of Destruction 1.07|a rebuild with a newer CodeWarrior (below)|
|Lord of Destruction 1.07 Japanese|LoD 1.07 English with 8 small fixes, among them two `SMemFree` calls in `StarInstaller.cpp` (lines 1802 and 1808) for a buffer the English build leaks|

**Lord of Destruction 1.07.** 430 functions: 99 the same, 37 equivalent, 126 changed, 88 added, 80 removed. Much of "changed" is the compiler: it inlines static functions, emits each unit's functions in reverse source order and closes each unit with an `__sinit` stub. That last property is what made this build useful for 1.00: it shows where units end, and it is where the boundaries of `ProgressDialog.cpp`, `LaunchURL.cpp`, `AliasUtil.cpp` and `DialogHelpers.cpp` come from (assuming the order inside each file was kept). In it the counterpart of `RunInstallOptionsDialog` passes `__FILE__` `StarInstallerOptions.cpp` with lines 144 and 242, which names the 1.00 options unit. The two match by flow (close the archives, check the disc, reopen, DLOG 3002, `SelectInstallFolder`, the error alert) and by literal pool, and the LoD unit is the reversed image of 0x100077ec-0x10008577. The program itself changed too:

- The table has 35 records, for the expansion's data, speech, movies and music.
- A second key with products 10 and 12 is stored in "Diablo II Graphics" as `data\global\chars\am\cof\amblxbow.cof`.
- The main page is an install-type menu with a new `<NRQ>` tag.
- It has an Appearance-based UI.
- Internet Config comes from InternetConfigLib instead of the static glue.
- Balloon help, the read-me dialog and the system-file install (`CompareVersRecords`) are gone.
- The Mopaq-API is newer.
- The launcher extracts `'Frk9'` resources and reports its errors.

This pressing is the UK one (Vivendi Universal, Reading).

## Verification

In short: the code is reconstructed from the disassembly of the 1.00 PEFs, and it compiles under strict warnings for both the root build and big-endian PowerPC. The pure-logic parts are tested against independent implementations. It has **not** been compared with the original by running it. Classic Mac OS PowerPC code needs the Toolbox and the Code Fragment Manager, neither exists here, and running it in an emulator was out of scope. No byte match was attempted either, because Metrowerks CodeWarrior is not available.

What is checked is described in [test/README.md](test/README.md), which has the current counts:

- **Structural check** (`test/structural.ts`). Every reconstructed function, compiled for big-endian PowerPC, is compared with the original's machine code: direct calls in order, the string literals referenced, and (reported only) constants and branch counts. It reads the original PEFs itself, finds the same 621 function starts as the survey, and gates on calls and strings. It proves that each function calls the same functions and references the same literals. It does not prove data flow, argument values, control flow, struct layouts or byte equality.
- **Native behaviour tests** (`test/run.sh`). `Crypt.cpp`, `CDKey.cpp`, `ENCRYPT.CPP`, `MPQAPI.cpp` and `Sign.cpp` are compiled unchanged for the host and run against DiabInst's Windows counterparts.
  - The cipher, hash and padding: 1.51M cases, no mismatch.
  - The CD-key decision and alert: 4.80M cases. Valid keys exist only in memory and are never printed.
  - The MPQ hash and cipher: 425k cases.
  - The MPQ writer: seven scenarios, among them the installer's own sequence on a copy of "Diablo II Sounds". Each is read back with an independent reader and compared byte for byte with `Mopaq2000` built for Windows and run under headless wine. The two writers agree except where the Mac code differs by design (the failed open's return value, and `maxFiles` not raised to 16).
- **`vc_rand`.** The generator behind the cipher's password and padding is taken from the binary: the test runs the Storm fragment's `vc_rand`/`vc_srand` PowerPC code in an interpreter and shows that it is the MSVC generator the shim uses. So the byte equality with Windows holds for the real Mac Storm.

Not verified:

- Nothing ran on a Mac or an emulator, and nothing links. The launcher, the page code, the dialogs, the Finder events and the install engine are checked only structurally.
- Byte order was tested only on a little-endian host, where every swap is the identity. A missing or doubled swap is invisible there; that needs a big-endian run, which has not been done.
- The real Storm compressor: both MPQ writers use the same PKWARE implode in the tests.
- Byte equality of the compiled code with the original.

## Incomplete or unsure functions

Every function in the 1.00 own-code range is written; none is a stub. The places below are marked `unsure:` in the source, or deviate from the binary on purpose.

- **`Crypt.cpp`**: `ShaProcess` writes the bit-count carry test the way the Mac compiled it; the source form is a guess.
- **`StarInstallerOptions.cpp`**: `UpdateInstallOptionsText` divides the 64-bit free count signed (`__div2i`); the original type is unsure. `SelectInstallFolder` loads `'vers'` 1 twice, and why is unclear. The structural check knows about one calls difference here (the original calls `__div2i` where clang shifts).
- **`LaunchURL.cpp`**: `LaunchURLWithInternetConfig` maps error -5004, which comes from an unknown manager.
- **`StarInstaller.cpp`**: `InitSound` ends with a call that passes NULL.
- **`CDKey.cpp`**: `CheckNameAndCDKey` uses a `goto` for the failure tail that the four paths share.
- **`FinderEvents.cpp`**: the `'mfdr'` signature, and the meaning of the first field in the `'fwin'` object.
- **`AppEvents.cpp`**: the I/O critical section is never initialised.
- **`StarInstallerPage.cpp`**:
  - `PageLoad` sets `x` and `y` to 0. The original leaves them uninitialised until the first `<POS>`, and the root build's `-Werror` refuses that. This is a deviation.
  - `InstallerWindowCreate`: whether the colour-table fill was one loop or two.
  - The structural check knows about one strings difference (the `"\r\n"` static that the original initialises at run time).
- **`AppShell.cpp`**: `FatalError` reads `AllocMemory` through a volatile pointer, so the compiler keeps the NULL test that the original keeps.
- **`Mopaq/stpl.h`**: the list-iteration macro is not recovered. The expansion is reproduced, including the node-size subtraction from the marker.
- **`MPQAPI.cpp`**: the 8 out-of-line template members are defined in `stpl.h` and carry no address comments of their own; they are listed by address at the end of `MPQAPI.cpp`.
- **Not reconstructed (library)**: the MSL runtime and C library, PKWARE implode, the Internet Config glue, the MoreFiles routines, the linker glue and the Storm fragment.

## Open questions

Per file:

- **`AppShell.cpp`**: why `FatalError` tests its own unit's `AllocMemory` against NULL.
- **`Crypt.cpp`**: a unit of its own or the head of `StarInstallerFiles.cpp`. `SwapWordsLE` stores through `extsh`, so its element may be `short`.
- **`InstallerErrors.cpp`**: may be the head of `StarInstallerFiles.cpp`. `GetCurrentProcessInfo`, its last function, is outside the unit's run in LoD, so it may be a unit of its own.
- **`StarInstallerFiles.cpp`**:
  - Whether `CompareVersRecords` closes this unit or opens `ProgressDialog.cpp`; LoD dropped it.
  - The record state byte is written with single-bit inserts, which suggests C bit-fields.
  - The large gaps between attested lines (412 to 594, 594 to 1252) are blank padding.
  - `g_InstallUnused24` is only cleared and the second temp folder is deleted but never set: leftovers.
- **`ProgressDialog.cpp`**: the bytes done and total are stored but never read in 1.00.
- **`TextDialog.cpp`**: item hit -9999 ends the dialog like item 1; nothing seen produces it.
- **`LaunchURL.cpp`**: the `ICLaunchURL` error -5004 maps to "no helper"; which manager defines it is unknown. The owner of the 8 zero bytes before its initialiser is unknown.
- **`StarInstallerOptions.cpp`**: `SelectInstallFolder` loads `'vers'` 1 twice after `CustomPutFile` and quits when it is missing; what that guards against is unclear. The 64-bit free byte count is divided signed; its original type is unsure.
- **`AliasUtil.cpp`**: Blizzard's code or adapted sample code; nothing in the binary decides it.
- **`StarInstaller.cpp`**: `InitSound` ends with `LoadSoundFromArchive(NULL)`, a leftover or an unrolled list. `'sysv'` is compared in its low 16 bits.
- **`CDKey.cpp`**:
  - It may be the tail of `StarInstaller.cpp`.
  - The four failure paths share one tail; `goto` or merged returns in the source is unknown.
  - The product table {6, 7} may be a local initialiser or a named static.
  - An invalid key is reported with the note alert type.
- **`FinderEvents.cpp`**: which Finder replacement has the signature `'mfdr'`. The meaning of the leading value in the `'fwin'` object, and that object's official name.
- **`AppEvents.cpp`**: the I/O-error critical section is never initialised, and whether Mac Storm's `EnterCriticalSection` works on a zeroed one is unknown. `g_Quit` could belong here rather than to `StarInstaller.cpp`.
- **`StarInstallerPage.cpp`**:
  - `FontFileFreeCallback` passes NULL and 0 as file and line, the only such call.
  - Which page functions were file-static.
  - The colour-table fill may have been two nested loops.
- **`Font.cpp`**:
  - The boundary is medium.
  - LoD emits the two glyph blitters ahead of the reversed Font run, a weak hint that they are a unit of their own.
  - Flag 0x40 is bottom alignment, not measuring (`kTextFlagMeasure` is a misnomer); flags 0x01 and 0x10 are never tested.
  - `TextDrawLine` has no range check below the font's first character.
- **`DlgUtil.cpp`**: the menu state's `editFlags` also carries the Apple menu's enable bits. `MovableModalDialog`'s idle and menu callbacks are always NULL in 1.00. `IsAppearancePresent`'s guard byte suggests a function-local static.
- **`ENCRYPT.CPP`**: whether the PKWARE callbacks' size was `unsigned short` or `unsigned int`. `s_hashinitialized` is 4 bytes here, `bool` in DiabInst. `Compress`'s buffer as a function-local static is the likely source form.
- **`MPQAPI.cpp`**:
  - The list walk is Storm's iteration macro expanded; the macro itself is not recovered (`stpl.h`'s `TSITERATE_*` reproduce the expansion).
  - Whether the Windows source also tests `get_free_block`'s flags twice (MSVC would fold it).
  - `~_ARCHIVE` clears the block table before the hash table, opposite to the Windows reconstruction.
  - `sgLcid` sits in initialised data without an explicit initialiser.
  - The roles of 0x10014a44 (`TSGetLink`) and 0x10014a48 (`TSLink::~TSLink`) are readings.
- **`Launcher.cpp`**: `main` sets no return value (written as `int main` returning 0); `qd` is runtime data in the original and is defined here.

Global:

- Of the 18 own units in `Source/`, only three names are attested in 1.00 and one more in LoD. The rest are ours, and some may be parts of their neighbours.
- Install flag 0x80, set only on the game's resource fork, is never tested.
- One member of `Installer Resources` (6 bytes) is unnamed.
- The Storm fragment is not reconstructed. The English 1.00 fragment (180193 bytes) differs from the French and Japanese ones (180022 bytes); the difference was not examined.
