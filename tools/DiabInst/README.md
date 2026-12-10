# DiabInst: the Diablo II installer and uninstaller

DiabInst (`D:\D2\Tools\DiabInst`) is Blizzard's installer engine for Diablo II. This directory rebuilds the two programs of the 1.00 retail disc from their disassembly:

- `INSTALL.EXE`, the installer. It shows the setup screens described by the `.vis` visual scripts, runs the `.ins` install scripts, copies the game, writes the registry and the shortcuts, and records every change in an undo file.
- `DIIUnin.exe`, the uninstaller. It reads that undo file and reverses it.

Blizzard's bugs are kept and marked where they occur. The script languages are described in [Scripts.md](Scripts.md).

## What is built

|Target|Output|Sources|
|-|-|-|
|`diabinst`|`INSTALL.exe`|`Source/`, `Mopaq2000/`, `compat/`, `Install.rc`|
|`diiunin`|`DIIUnin.exe`|`Uninstall/`, `compat/Storm.cpp`, `compat/gem.cpp`, `DIIUnin.rc`|

Both are 32-bit Windows programs built with i686 mingw-w64. i686 is required, not a choice: the undo file stores registry root keys as dwords. Both build with `-Wall -Wextra -Werror` and link statically.

The targets are off by default. From the tree's root:

```sh
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
cmake --build build --target diabinst diiunin
```

Standalone:

```sh
cmake -S tools/DiabInst -B build-diabinst -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
cmake --build build-diabinst
```

Nothing here changes `d2.exe`. The installer is ANSI (the original imports only `*A` APIs), so `diabinst` is built without `UNICODE`.

## Layout

|Path|What it is|
|-|-|
|`Source/`|the installer's units and headers|
|`Uninstall/`|the uninstaller's units and headers|
|`Mopaq2000/`|the Mopaq-API that `INSTALL.EXE` links statically: `MPQAPI.cpp`, `Sign.cpp`, `Encrypt.cpp`, `mpqapi.h`, `sapi.h`, and `mpqimports.h` for its outside calls. Built as the static library `DiabInstMopaq2000`|
|`compat/`|ours, not original: Storm forwarders, the PKWARE glue, the gem stub, the STPL list templates and the binkw32 import definitions|
|`Install.rc`|the installer's dialogs, string table and version block (1,0,0,5, "Version 1.00")|
|`DIIUnin.rc`|the uninstaller's dialogs, strings and version block|

The two programs share units (the undo records, `FileUtil.cpp`, `MiscSupp.cpp`, `WinUtil.cpp`, `Error.cpp`, `UndoFile.cpp`). The uninstaller was linked from older revisions of those units, so `Uninstall/` keeps its own copies rather than sharing `Source/`. Its `FileUtil.cpp`, for example, passes lines 1311 and 1340 where the installer's passes 1404 and 1433.

The resource scripts carry no art. The installer's icon (group icon 100) and cursor (group cursor 1400) and the uninstaller's icon are Blizzard artwork and are not included; the executables have neither.

`LOGFILE.CPP` keeps the original's upper-case extension. CMake compiles it as C++.

## Installer units

In link order, which is address order in the 1.00 `INSTALL.EXE`. The range runs from the unit's first function to the next unit's. The function count is the number of `// 1.00 INSTALL: <address>` markers with a code address in the file. A function the linker folded with an identical one in another unit (some `GetSpace`/`AddSpace` methods of the undo records) is marked in both files and counted in both.

"Attested" means the name is in the binary as a `__FILE__` path, `D:\D2\Tools\DiabInst\Source\<name>`, passed with a `__LINE__` to Storm's allocator or the error reporter. "Inferred" and "ours" mean the binary does not name the unit.

|Unit|Range|Functions|Name|
|-|-|-|-|
|`Error.cpp`|0x401000-0x401c30|21|ours. First unit of the link in both programs; its `.data` runs unbroken to `FileUtil.cpp`'s first string|
|`FileUtil.cpp`|0x401c30-0x403890|20|attested, lines 30, 1404, 1433|
|`MiscSupp.cpp`|0x403890-0x404460|30|attested, lines 37-395|
|`Procs.cpp`|0x404460-0x404d20|14|attested, lines 105, 139|
|`SafeSF.cpp`|0x404d20-0x405030|6|attested, lines 67, 71|
|`WinUtil.cpp`|0x405030-0x405f90|24|inferred: the StarCraft beta installer has a `WinUtil.cpp`; 1.00 does not name it. Its strings start right after `SafeSF.cpp`'s file name|
|`IScript.cpp`|0x405f90-0x408c30|53|attested, lines 132, 439, 1171-1354|
|`VScript.cpp`|0x408c30-0x40b0d0|30|attested, lines 478, 489, 522, 542, 775|
|`VItems.cpp`|0x40b0d0-0x40c3c0|39|inferred: a unit of its own, because it ends with its own template instantiations as `VScript.cpp` does, and its strings sit between `VScript.cpp`'s RTTI names and `STable.cpp`'s data. The class names `TItem`, `TButton`, `TText`, `TCondition`, `TEvent` are attested by RTTI|
|`STable.cpp`|0x40c3c0-0x40ccc0|10|attested, lines 326, 410|
|`SymTab.cpp`|0x40ccc0-0x40cff0|9|attested, lines 22, 46, 49, 235, 240|
|`Script.cpp`|0x40cff0-0x40e830|44|attested, line 92|
|`Font.cpp`|0x40e830-0x40f390|15|ours. Between `Script.cpp` and `PalWork.cpp`; its one initialised variable sits between their strings|
|`PalWork.cpp`|0x40f390-0x40f710|7|attested, lines 129, 145|
|`MediaEx.cpp`|0x40f710-0x410a50|20|attested, lines 83, 118, 449|
|`ScreenStack.cpp`|0x410a50-0x411a30|21|ours. No `__FILE__`; its strings lie between `MediaEx.cpp`'s and `CtrlUndo.cpp`'s. The class name `ScreenStack` and its methods `build`, `pop`, `push`, `realize` are attested by the StarCraft beta installer's messages|
|`CtrlUndo.cpp`|0x411a30-0x411c00|9|attested, line 127|
|`DiskUndo.cpp`|0x411c00-0x412580|18|attested, lines 187-497|
|`LinkUndo.cpp`|0x412580-0x4129a0|9|attested, lines 95, 181|
|`MoveUndo.cpp`|0x4129a0-0x412d20|9|attested, lines 154, 164|
|`regundo.cpp`|0x412d20-0x413510|18|attested, lines 112, 246|
|`UndoFile.cpp`|0x413510-0x413bc0|12|attested by the uninstaller's copy (lines 29-53); the installer's copy passes no line|
|`UserDlg.cpp`|0x413bc0-0x414c70|25|ours. The CD-key dialog and the end-of-install prompts; the key alphabet table is its only `.rdata`|
|`Crypt.cpp`|0x414c70-0x415830|20|ours. The data cipher for encrypted archive members|
|`MpqUtil.cpp`|0x415830-0x4159b0|1|attested, lines 32, 50, 60|
|`DxSetup.cpp`|0x4159b0-0x415ef0|12|inferred: its strings and its one static lie between `MpqUtil.cpp`'s and `InstSys.cpp`'s. It cannot be the head of `InstSys.cpp` (that unit's first attested line, 43, is too early); it may be the tail of `MpqUtil.cpp`|
|`InstSys.cpp`|0x415ef0-0x4169a0|12|attested, lines 43-66, 211-238|
|`Explore.cpp`|0x4169a0-0x419320|68|attested, lines 566, 687|
|`LOGFILE.CPP`|0x419320-0x419a20|13|attested, lines 88, 97|
|gem crash logger|0x419a40 to the Mopaq-API|-|library, not rebuilt (below)|
|`Mopaq2000/MPQAPI.cpp`|0x41b130-0x41c959|37|attested by its path in the binary, `...\mopaq\src\MPQAPI.cpp`|
|`Mopaq2000/Sign.cpp`|0x41c959-0x41cdca|2|attested by its path, `...\mopaq\src\Sign.cpp`|
|`Mopaq2000/Encrypt.cpp`|0x41cdca-0x41d030|7|inferred: the name of the same unit in the later Mopaq-API (`tools/MoPaq2024/src/encrypt.cpp`)|
|Storm, SComp, MSVC CRT|0x41e1a0 onward|-|library, not rebuilt (below)|

`predefs.h` is attested too: its inline validation passes line 138 in many units.

## How the files are reconstructed

- **Link order.** Each unit holds the functions of its address range, in address order. Where the evidence says otherwise, the file says so: a static function that MSVC emitted after its first caller sits in the source where its `__LINE__` puts it, and template instantiations emitted at a unit's end belong to that unit.
- **`__FILE__` and `__LINE__`.** Every statement that passes `__LINE__` is on the line the 1.00 binary passes. Blank lines stand in for code neither binary links. CMake maps `__FILE__` to the bare file name (`-fmacro-prefix-map`), so the error dialog shows `FileUtil.cpp:1404` the way the original shows it from its full path.
- **Bugs.** Blizzard's bugs are kept. Each is marked `Bug kept:` or `Blizzard's bug, kept:` where it occurs.
- **Names.** Each unit's header comment says whether its file name is attested or ours, and why. Function, class and member names are ours unless the binary attests them (RTTI, `__FILE__`, its own messages).
- **Addresses.** Each function carries its 1.00 address as `// 1.00 INSTALL: <address>`, plus `1.00 DIIUnin: <address>` where the uninstaller links the same function. Globals carry theirs too.

## Libraries not rebuilt as DiabInst code

|Library|In the original|Here|
|-|-|-|
|MSVC 6 CRT|statically linked|the mingw CRT|
|Storm 1.00|statically linked (SErr, SMem, SFile, SStr, SMsg, SBmp, SEvt, SDraw, SVid, SComp, SRgn)|`compat/Storm.cpp` forwards to the tree's 1.14d Storm through `tools/compat/storm114`|
|PKWARE implode|inside Storm's SComp|`compat/StormComp.cpp`: `SCompCompress`/`SCompDecompress` go to the 1.14d SComp, which implodes type 8 as the 1.00 one does; implode is the PKWARE code the tree carries|
|Bink|`binkw32.dll` on the disc, imported|an import library generated with dlltool from `compat/binkw32.def`. The eight imports have the original's decorated names. No Bink code is built or linked|
|gem crash logger|statically linked|`compat/gem.cpp`: empty `GemInitialize`, `GemShutdown` and `GemInstallExceptionFilter`|

### Storm calls with no 1.14d counterpart

- **SDraw (8 functions) and SVid (4 functions)**, the movie player behind `playflic` and `playbink`, are stubs that fail cleanly, so the installer takes its no-movie path. They are `SDrawAutoInitialize`, `SDrawGetFrameWindow`, `SDrawClearSurface`, `SDrawDestroy`, `SDrawManualInitialize`, `SDrawRealizePalette`, `SDrawLockSurface`, `SDrawUnlockSurface`, `SVidInitialize`, `SVidPlayBegin`, `SVidPlayContinue` and `SVidPlayEnd`.
- **`SMsgDestroy` and `SRgnDestroy`** are called only at shutdown and are empty (they return TRUE). The 1.14d tree has no SMsg destroy entry and no SRgn; the installer calls no other SRgn function.
- **`SErrDestroy`** returns TRUE.
- **The call at 0x424070** that other notes call `SStrNCat` is `SStrPack`, the bounded append. It forwards to the 1.14d `SStrPack`, which does the same thing.
- **`SStrPrintf`** is ours: `vsprintf` when the size is 0x7fffffff, otherwise bounded and terminated.

### gem

gem changes nothing on a run that does not crash. `GemInitialize` reads one Storm registry value (which only chooses how a crash stack is printed), and the 1.00 `GemInstallExceptionFilter` re-installs a crash filter that writes `<exe>_<user>_<version>.ERR` after the process has already failed. The stubs skip that report. The gem library's own units (`Errlog.cpp`, `Imagesym.cpp`, `Version.cpp`) are not reconstructed or built.

## The Mopaq-API

The installer writes into MPQ archives in one place, `MpqAddData` (`MpqUtil.cpp`): it opens the archive with `MPQCreateArchive`, adds one member with `MPQCreateFileFromMemory`, and closes it unsigned. It uses this for the encrypted CD-key members and for the backup copies of files in `d2sfx.mpq`.

The tree's `tools/MoPaq2024` is the 2024 descendant of the same API, and `tools/MoPaq` the 2003 revision the patcher links ([its README](../MoPaq/README.md) compares the 2000 and 2003 copies function by function). Neither can reproduce the archives the installer writes, so the installer's own copy is rebuilt from `INSTALL.EXE` as `Mopaq2000/`. The differences that matter:

|Point|1.00 installer's Mopaq-API|`tools/MoPaq2024`|
|-|-|-|
|Compression|flag 0x200 PKWARE-implodes every sector (`SCompCompress` type 8)|its PKWARE compressor is a stub, so a PKWARE request is stored uncompressed|
|Listfile upkeep|reads `(listfile)` when opening an existing archive; keeps it up to date unless the open flags lack both 0x24 and 1|suppresses upkeep unless flag 0x80, so with the installer's flags it deletes `(listfile)`|
|Listfile read|*bug*: counts the list's sectors from its compressed size, so a list larger than one sector reads back as zeros. The close then rewrites `(listfile)` with only the names added since. The shipped installer therefore cuts `d2sfx.mpq`'s listfile down to the 31 names it adds|counts sectors from the file size (correct, and therefore not what the installer does)|
|Free space|first fit: takes the first free block large enough and carves it from the front|reuses a free block only when the size matches exactly; otherwise appends|
|API|`__stdcall`: `MPQCreateArchive(name, flags, maxfiles)`, `MPQCloseArchive(handle, keyfile)`|`__cdecl`: `MPQCreateArchive(name, flags, minFiles, attribFlags, padding)`; names are taken as UTF-8 and opened with `CreateFileW`, where the 1.00 code uses `CreateFileA` with the ANSI path|

Free-space placement alone changes every later member's offset, and with it each member's encryption key, so no set of switches makes the two agree.

`Mopaq2000/` keeps the 1.00 code's shape: its internal functions are `__fastcall` (the original was built with `/Gr`) and the API is `__stdcall`. Only the functions reachable from the three calls the installer makes are linked; blank lines stand for the rest. `Sign.cpp` is linked because `MPQCloseArchive` references it, but the installer never signs.

In its tests the rebuilt Mopaq-API writes archives byte-identical to the shipped code. The tests ran the installer's call sequence through the original functions inside `INSTALL.EXE` and through the rebuild, on a copy of the disc's `D2SFX.MPQ` and on a new archive, with the installer's flags (0x30201) and with compression off (0x30001), 0x30101 and 0x201. All six archive pairs were identical, with no structural differences.

## Startup

- **Command line.** The only switch is the CD path. If the whole command line (program name included) starts with `<cd>"`, the text up to the next `"` sets the CD root, which is cut at its last `\` or `:` (so pass a root with a trailing backslash, or a file inside it). `<cd>` followed by anything else exits with code 1. Without it the CD root is the executable's directory. There is no quiet, unattended or answer-file mode.
- **Finding the disc.** The installer probes for files, not volume labels. The Install disc is `setup.mpq` (which must open as an archive) plus `d2data.mpq`; the Play disc is `PlayD2.mpq` plus `d2music.mpq`; the Cinematics disc is `PlayD2.mpq` plus `d2video.mpq`. If none is found it shows the "Insert Disc" dialog. Files tagged `volume Install_260` in a script are found the same way: the tag's name only selects which disc to ask for.
- **Scripts.** `SetupDat\setup.vis` is read from `setup.mpq`, and the screen `main` is pushed.
- **Window.** The main window's class is `DiabloIISetup` and its first title "Diablo II Setup"; each screen then sets its own title. A registered message, `BLIZZARD_INSTALLER_REFRESH`, rebuilds and redraws the current screen.
- **One instance.** It exits with code 0 when the event `DIABLO_II_INSTALLER_OK` or `DIABLO_II_INSTALLER_INSTANCE` already exists, when the game is running (`DIABLO_II_OK`, or a "Diablo II" window), or when another `DiabloIISetup` window exists. It keeps `DIABLO_II_INSTALLER_OK` open while it runs; the uninstaller and the game test it.
- **Exit code.** The `WM_QUIT` code; 1 when startup fails.

## The CD key

The installer checks the CD key. The `Prompt CDKey` script command shows dialog 1303 (a name field and four four-character key fields) and accepts only an entry that passes these checks:

- **Name.** Not empty, at most 31 characters, and no `"` (the field refuses the character as it is typed). The message for a long name says 127; the check is 31.
- **Key.** Exactly 16 characters, each from `246789BCDEFGHJKMNPRTVWXZ` in either case.
- **Checksum.** The key is decoded, which also yields a check value. A checksum over the 16 decoded characters, read as hex digits, starting at 3 and stepping `h = h + (digit ^ 2h)` per character, must equal that check value in its low byte.
- **Product.** The decoded product code must be 6 or 7.

The script then stores the name and the key, as typed, in two symbols. `do_files_common.ins` writes them with the `encryptkey` file modifier as two members of `$(InstallPath)\d2sfx.mpq`: `data\global\sfx\cursor\wavindx.wav` holds the key and `data\global\sfx\cursor\curindx.wav` the name.

The encryption is obfuscation, not secrecy. The password is the same 19 bytes on every machine, drawn from `rand()` after `srand(0x150B)`. The cipher keys come from `rand()` after a second fixed seed and a SHA-like hash of the password, and each 64-byte block is whitened with the running hash and periodically run through IDEA. Anyone with the installer can decrypt the members.

## The uninstaller

The installer copies `DIIUnin.exe` into the installation and registers it with the undo file's path. When it runs:

1. It reads the undo file and undoes each record, newest first. It deletes the files and shortcuts the installer wrote, removes the directories it created, moves moved files back, and deletes registry keys and values.
2. It deletes the undo file.
3. It deletes itself. It writes `<exe>.bat`, which waits for the executable to exit, deletes it and the `.pif`, and then deletes itself. The batch file runs hidden.

Without `-q`, a dialog first offers the "DelOpt" deletions: the character profiles and saved games registered under `HKLM\SOFTWARE\Blizzard Entertainment\Diablo II\DelOpt<n>`. It then reports success or failure in a message box. With `-q` or `/q` it shows nothing and uses the defaults from string 501, which are all off. While the game runs (a "Diablo II" window or the `DIABLO_II_OK` event) it does nothing.

The target is the 1.00 retail `DIIUnin.exe` (94 208 bytes, 2000-05-16, the same file as the 1.00 stress test's `DIISUnin.exe`), because it sits next to the 1.00 `INSTALL.EXE` that wrote its undo files.

### Variant

Every uninstaller that was checked attests the same five source files and has the same structure:

- 1.00 retail and stress test
- 1.00 beta (`DIIUnin`/`DIIBUnin`)
- LoD 1.07 (`diieunin`, 2000-05-01)
- the 1.04 shareware `DIIDUnin` (2000-12-06, plus its localized copies)

Its 87 own functions were compared against the other builds by masked bytes:

|Build|Own functions that differ|
|-|-|
|LoD 1.07|14|
|1.00 beta|16|
|shareware|9|

The Mac installer has no uninstaller and no undo code.

### Uninstaller units

MSVC 6 at `/O2` keeps only the functions that are referenced, and a unit keeps its place in the link. The uninstaller's copy of a shared function therefore matches the installer's byte for byte where the two revisions agree, which is how the units without a `__FILE__` were placed.

|File|1.00 DIIUnin range|Evidence|Name|
|-|-|-|-|
|`Error.cpp`|0x401000-0x4012d7|first in the link, as in `INSTALL.EXE`|ours|
|`FileUtil.cpp`|0x4012e0-0x401db4|`__FILE__`, lines 1311 and 1340|attested|
|`MiscSupp.cpp`|0x401dc0-0x40217c|the same code lies between `MiscSupp.cpp` reports in `INSTALL.EXE`|attested (installer)|
|`WinUtil.cpp`|0x402180-0x4025b2|`INSTALL.EXE` 0x405030-0x405f90, between SafeSF and IScript|inferred|
|`CtrlUndo.cpp`, `DiskUndo.cpp`, `LinkUndo.cpp`, `MoveUndo.cpp`, `regundo.cpp`|0x4025c0-0x4030a3|`__FILE__` in `INSTALL.EXE`; `predefs.h` line 138 here|attested (installer)|
|`UndoFile.cpp`|0x4030c0-0x403754|`__FILE__`, lines 29-53|attested|
|`UninMain.cpp`|0x403760-0x40419e|`__FILE__`, line 259|attested|
|`predefs.h`|inline|`__FILE__`, line 138|attested|
|`DiabInst.h`, `Undo.h`|declarations|-|ours|

Two exceptions to address order:

- **`ReadUndoRecord` in `UndoFile.cpp`.** Its allocations pass lines 29 to 53, which puts it first in the file. The binary has it last, which fits a static function emitted after the unit's other functions.
- **The `UninMain.cpp` helpers.** They come before `WinMain` for the same reason; with them there, `WinMain`'s report needs only seven blank lines to reach line 259.

Attested names in the uninstaller: `CUndo`, `CUndo::UNDO` (RTTI `.?AUUNDO@CUndo@@`), `ErrDlg` (its own format `ErrDlg: %d`), `WinMain`, and the unit names above. Every other function, class, member and constant is ours; the record classes are named after their units.

Its library code: gem at 0x4041a0-0x405860 (empty stubs), Storm's SErr, SMem, SReg and helpers at 0x405890-0x407840 (forwarded to 1.14d Storm; the 1.14d `SErrGetErrorStr` stands in for the 1.00 one), the STPL list templates (`compat/stpl.h`, in their 1.00 shape), and the MSVC 6 CRT from 0x407840 (mingw CRT).

## The undo file

All integers are little-endian dwords. A *block* is a dword length followed by that many bytes. Strings are stored with their NUL. A block must be under 4096 bytes.

```
"Diablo II Uninstall Data File" 0x1a 0x00      31 bytes
record*                                         until the end of the file
```

|Type|Record|Fields after the type|Undo|
|-|-|-|-|
|0x001|file|block path|delete the file if it exists|
|0x002|directory|block path|`RemoveDirectory`, if it is a directory|
|0x003|shortcut|block path|delete the file if it exists|
|0x004|move|block original path, block moved-to path|move it back, if the moved-to path exists; never overwrites. Not written when the move did not happen|
|0x010|registry key|dword root, block subkey, dword flags|flag 1: keep; flag 4: delete the whole tree; otherwise delete it only if it is empty|
|0x020|registry value|dword root, block subkey, block value name, dword type, block old data|delete the value. The old data is not restored|
|0x100|control|dword code|nothing|

- Records are linked at the head of the list as they are read, so the last record in the file is undone first.
- A file record carries only its path. Its two "keep" flags (0x20 and 0x100) are cleared on reading, so the uninstaller deletes every file it is given.
- Reading stops cleanly at the end of the file. An unknown type, a block of 4 KB or more, or a cut-off record fails the whole file, and then nothing is undone.
- The installer writes the file named by the script's `UninstallFile` command. Files added into an MPQ archive and `DeleteFile` moves are not written to it.

## Verification

No byte match was attempted: MSVC 6 (cl 12.00) is not available. Behaviour was compared under wine instead; the harness is described in [test/README.md](test/README.md).

- **Uninstaller.** The original and the rebuild ran on the same undo files in quiet mode, each in a throwaway install tree and registry, and the file tree, the registry export and the exit code were compared. The undo files covered every record type, empty and non-empty keys, a tree delete, a key that existed before, a value that does not exist, moves (one onto an existing file), both spellings of the quiet switch, and the failure cases: a missing file, a bad signature, an unknown type, a cut-off record, an empty file and an oversized block.
- **Installer.** The original and the rebuilt `INSTALL.EXE` ran the same five cases, each in its own fresh wine prefix with the 1.00 discs on a CD drive: the CD-key dialog with fake input, Single Player with and without the desktop shortcut, Multiplayer (two disc changes) and Full (three). Each install was then removed with the other side's uninstaller: the rebuilt `DIIUnin.exe` on the original's install, the original on the rebuild's. Everything compared is byte-identical or differs only where two runs of the original differ (the log's time, the file times wine puts in `.lnk` files, the video test's own log, the copy dialog's progress text): the undo file, `d2sfx.mpq` as a whole and per member, every installed file, the registry, the shortcuts, the dialogs, the exit codes, the disc changes and the state after the uninstall.
- **Mopaq-API.** Byte-identical archives, as above, and inside `INSTALL.exe` (`d2sfx.mpq`).

## Open questions

- **Not covered by the harness:** the DirectX 7 prompt, the upgrade screens, and the movie screens.
- **Movies.** SDraw and SVid are stubs, so `playflic` and `playbink` play nothing. Rebuilding them would mean reconstructing Storm's 1.00 movie code (0x425bc0-0x4289e0, which matches the 1.00 `Storm.dll` exports), or a modern presenter.
- **Unit names not in either binary:** `Error.cpp`, `WinUtil.cpp`, `VItems.cpp`, `Font.cpp`, `ScreenStack.cpp`, `UserDlg.cpp`, `Crypt.cpp`, `DxSetup.cpp`. `DxSetup.cpp` may be the tail of `MpqUtil.cpp`; nothing in the binary decides it.
- **`g_bIgnoreDriveSpace`** is read by the drive space check but never written, so it stays 0. Kept as found.
- **The CD root override at 0x44b6c4** is read at startup but never written in 1.00.
- **Slot 2 of every undo record's vtable** in the uninstaller is the same jump thunk (to a `return FALSE`); the installer has one such thunk per unit, each jumping to that unit's forward action. It is rebuilt as an inline `Apply()` calling `DoApply()`. Both names are ours.
- **`FileExists` takes three arguments** and the uninstaller's older copy reads only the first. The other two may be the remains of an older signature.
- **The `.pif` string** in the uninstaller's data sits among the undo units' data rather than with `UninMain.cpp`'s other strings. Its unit is not certain.
- **The `UNDO` allocation tag.** The 1.00 tag is the MSVC raw type name. Here it is GCC's name for the type, which Storm uses only for allocation tracking.
