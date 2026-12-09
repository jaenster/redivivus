# DiabInst: the Diablo II uninstaller

`DIIUnin.exe` is the uninstaller that Blizzard's installer engine, DiabInst (`D:\D2\Tools\DiabInst`), copies into a Diablo II installation. The installer records every change it makes in an undo file. The uninstaller is started with that file's path:

1. It reads the undo file and undoes each record, newest first. It deletes the files and shortcuts the installer wrote, removes the directories it created, moves moved files back, and deletes registry keys and values.
2. It deletes the undo file.
3. It deletes itself. It writes `<exe>.bat`, which waits for the executable to exit, deletes it and the `.pif`, and then deletes itself. The batch file runs hidden.

Without `-q`, a dialog first offers the "DelOpt" deletions: the character profiles and saved games registered under `HKLM\SOFTWARE\Blizzard Entertainment\Diablo II\DelOpt<n>`. It then reports success or failure in a message box. With `-q` or `/q` it shows nothing and uses the defaults from string 501, which are all off. While the game runs (a "Diablo II" window or the `DIABLO_II_OK` event) it does nothing.

This is a reconstruction by hand from the disassembly of the 1.00 retail `DIIUnin.exe` (94 208 bytes, 2000-05-16, the same file as the 1.00 stress test's `DIISUnin.exe`). Blizzard's bugs are kept; each is marked where it occurs.

```sh
cmake -S . -B build-tools -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
cmake --build build-tools --target diiunin
```

It is off by default (`REDIVIVUS_TOOLS`). It never changes `d2.exe`. It builds with `-Wall -Wextra -Werror` and links Storm from the tree's 1.14d Storm through `tools/MoPaq/compat/storm114`.

## Variant

Every uninstaller that was checked attests the same five source files and has the same structure:

- 1.00 retail and stress test
- 1.00 beta (`DIIUnin`/`DIIBUnin`)
- LoD 1.07 (`diieunin`, 2000-05-01)
- the 1.04 shareware `DIIDUnin` (2000-12-06, plus its localized copies)

The 1.00 retail build is the target because it sits next to the 1.00 `INSTALL.EXE` that wrote its undo files. Its code is also the reference for the installer's shared units.

The 87 own functions Ghidra lists were compared against the other builds by masked bytes:

|Build|Own functions that differ|
|-|-|
|LoD 1.07|14|
|1.00 beta|16|
|shareware|9|

The Mac installer has no uninstaller and no undo code.

## Files

The uninstaller links some of the installer's own objects. MSVC 6 at `/O2` keeps only the functions that are referenced. A unit therefore keeps its place in the link, and the functions of the uninstaller's copy match the installer's byte for byte. That is how the units without a `__FILE__` were placed.

|File|1.00 range|Evidence|Name|
|-|-|-|-|
|`Error.cpp`|0x401000-0x4012d7|first in the link, as in `INSTALL.EXE` (0x401000-0x401c30)|inferred|
|`FileUtil.cpp`|0x4012e0-0x401db4|`__FILE__`, lines 1311 and 1340|attested|
|`MiscSupp.cpp`|0x401dc0-0x40217c|the same code lies between `MiscSupp.cpp` asserts in `INSTALL.EXE`|attested (installer)|
|`WinUtil.cpp`|0x402180-0x4025b2|`INSTALL.EXE` 0x4053b0-0x4056e0, between SafeSF and IScript|inferred|
|`CtrlUndo.cpp`, `DiskUndo.cpp`, `LinkUndo.cpp`, `MoveUndo.cpp`, `regundo.cpp`|0x4025c0-0x4030a3|`__FILE__` in `INSTALL.EXE`; `predefs.h` line 138 here|attested (installer)|
|`UndoFile.cpp`|0x4030c0-0x403754|`__FILE__`, lines 29-53|attested|
|`UninMain.cpp`|0x403760-0x40419e|`__FILE__`, line 259|attested|
|`predefs.h`|inline|`__FILE__`, line 138|attested|
|`DiabInst.h`, `Undo.h`|declarations|-|ours|
|`DIIUnin.rc`|resources|the exe's dialogs, strings and version block, without the icon|-|
|`compat/`|Storm, gem and STPL glue|-|ours|

Functions are in address order. There are two exceptions:

- **`ReadUndoRecord` in `UndoFile.cpp`.** Its allocations pass lines 29 to 53, which puts it first in the file. The binary has it last, which fits a static function emitted after the unit's other functions.
- **The `UninMain.cpp` helpers.** They come before `WinMain` for the same reason, and with them there `WinMain`'s report needs only seven blank lines to reach line 259.

Each `__LINE__` statement is on its original line. Blank lines stand in for code the uninstaller does not link.

CMake maps `__FILE__` to the bare file name. The error dialog therefore shows `FileUtil.cpp:1311` the way the original shows it from its full path.

## Names

|Source|Names|
|-|-|
|attested|`CUndo`, `CUndo::UNDO` (RTTI `.?AUUNDO@CUndo@@`); `ErrDlg` (its own format `ErrDlg: %d`); `WinMain`; the unit names above|
|inferred|every other function, class, member and constant. The record classes are named after their units.|

`notes.tsv`, kept outside the repo in `d2-surveys/diabinst/`, has every function with its address, size, unit, line evidence, name source and status.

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

Several things follow from the code:

- Records are linked at the head of the list as they are read, so the last record in the file is undone first.
- A file record carries only its path. Its two "keep" flags (0x20 and 0x100) are cleared on reading, so the uninstaller deletes every file it is given.
- Reading stops cleanly at the end of the file. An unknown type, a block of 4 KB or more, or a cut-off record fails the whole file, and then nothing is undone.

## Library code, not reconstructed

|Library|1.00 range|Handling|
|-|-|-|
|gem crash logger (`X:\dev\gem\source\Errlog.cpp`, `Imagesym.cpp`, `Version.cpp`)|0x4041a0-0x405860|`compat/gem.cpp`: empty init/shutdown|
|Storm, statically linked (SErr, SMem, SReg and helpers)|0x405890-0x407840|`compat/Storm.cpp` forwards to the tree's 1.14d Storm. The 1.14d `SErrGetErrorStr` is used for the 1.00 one|
|Storm STPL lists (`TSLink::NextLink` 0x403430, `TSLink::Unlink` 0x403460)|template code|`compat/stpl.h`, the 2000 shape|
|MSVC 6 CRT (`__chkstk`, `strrchr`, `strncpy`, `sprintf`, `_purecall`, `fopen`, `fprintf`, `fclose`, startup)|0x407840 onward|mingw CRT|

## Verification

No byte match was attempted, because MSVC 6 (cl 12.00) is not available.

The behaviour was compared under wine instead. The harness ran in a dedicated prefix with the null graphics driver. Each run used a throwaway install tree and registry, with the same undo files for the original and the rebuilt executable, in quiet mode. It compared the file tree, the registry export and the exit code.

The undo files covered:

- every record type, with keys both empty and not empty
- a tree delete
- a key that existed before
- a value that does not exist
- moves, including one onto an existing file
- both spellings of the quiet switch
- a missing file, a bad signature, an unknown type, a cut-off record, an empty file and an oversized block

The harness and its results are outside the repo, in `d2-surveys/diabinst/`.

## Open questions

- **Slot 2 of every record's vtable is the same jump thunk (0x4029a0, to 0x402640, `return FALSE`).** The installer has one such thunk per unit, each jumping to that unit's real forward action. It is rebuilt as an inline `Apply()` calling `DoApply()`. Both names are ours.
- **`FileExists` is called with three arguments (`path`, `""`, `0`) and reads only the first.** The other two may be the remains of an older signature.
- **The names of the units at 0x401000 and 0x402180 are not in either binary.**
- **The undo file's name is set by the install script (`uninstallfile`), which was not recovered.** The harness uses `uninst.dat`.
- **`LoadStr` tests the address of its own cache array (always true).** That test is left out.
- **The `.pif` string in the 1.00 data sits among the undo units' data rather than with `UninMain.cpp`'s other strings.** Its unit is not certain.
- **The `UNDO` allocation tag.** The 1.00 tag is the MSVC raw type name. Here it is GCC's name for the type, which Storm uses only for allocation tracking.
