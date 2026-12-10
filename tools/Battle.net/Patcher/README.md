# Battle.net Patcher: BNUpdate and the Prepatch stub

The Battle.net patcher (`C:\Src\Battle.net\Patcher`) is Blizzard's patch installer. This directory rebuilds the two programs that Diablo II 1.10 to 1.14d ship, from their disassembly:

- `BNUpdate.exe`, "Blizzard BNUpdate v2.72 compiled on Oct 16 2003". It reads a patch archive, applies its binary deltas to the loose game files and to `Patch_D2.mpq`, and records what it created in the installer's undo file.
- The Prepatch stub, "Blizzard PrePatch v2.70 compiled on Sep  9 2003". It is the program part of every `D2Patch_110.exe` to `D2Patch_114d.exe`: the stub with the patch MPQ appended. It unpacks `BNUpdate.exe` from its own archive, writes the registry values BNUpdate reads, and starts it.

Blizzard's bugs are kept and marked where they occur.

## What is built

|Target|Output|Sources|
|-|-|-|
|`bnupdate`|`BNUpdate.exe`|`bnupdate/`, `common/`, `compat/`, `bnupdate/bnupdate.rc`, and the Mopaq-API `tools/MoPaq` (`MoPaqApi`)|
|`prepatch`|`Prepatch.exe`|`Prepatch/`, `common/`, `compat/`, `Prepatch/prepatch.rc`|
|`prepatch_lod`|`PrepatchLoD.exe`|the same, compiled with `PREPATCH_LOD`: the Lord of Destruction stub|

Both are 32-bit Windows programs built with i686 mingw-w64. i686 is required: the patch records, the patcher's structures and the Storm it calls are 32-bit. A 64-bit configure skips both targets with a message (`tools/Battle.net/Patcher is 32-bit only; skipped in this 64-bit build`); a configure for anything but mingw-w64 stops with an error. Both build with `-Wall -Wextra -Werror` and link statically.

The targets are off by default. From the tree's root:

```sh
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
cmake --build build --target bnupdate prepatch prepatch_lod
```

Standalone:

```sh
cmake -S tools/Battle.net/Patcher -B build-patcher -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
cmake --build build-patcher
```

Both link Storm, which is the tree's own 1.14d Storm (`Source/Storm`) through the shared `storm114` layer (`tools/compat`) and `compat/`. Nothing here changes `d2.exe`.

### Making a patch executable

A patch executable is the stub, zeros up to the next multiple of 512 bytes, then the patch MPQ. Storm looks for the MPQ header on every 512-byte boundary, so a rebuilt stub of any size works:

```sh
cp build/tools/Battle.net/Patcher/Prepatch.exe D2Patch_110.exe
size=$(wc -c < D2Patch_110.exe)
head -c $(( (512 - size % 512) % 512 )) /dev/zero >> D2Patch_110.exe
cat D2Patch_110.mpq >> D2Patch_110.exe
```

The shipped executables have the MPQ at 0x29000, where the stub's last section ends. The signature covers the archive, not the stub, so Blizzard's signed archive authenticates behind the rebuilt stub. An archive of your own does not: it must be signed with a key whose public half replaces `BLIZZARDKEY` in both programs. That was not tried.

## Layout

|Path|What it is|
|-|-|
|`bnupdate/`|BNUpdate's own units, `bnupdate.h`, `filelist.h` and `bnupdate.rc` (dialogs, string table, version block 2,72,0,0, `BLIZZARDKEY`)|
|`common/`|the units both programs link from `C:\Src\Battle.net\Patcher\common` (`logfile.cpp`, `util.cpp`, `registry.cpp`, `path.cpp`), the first object of both links (`shared.cpp`), `common.h`, and `stpl.h`: ours, Storm's explicit list and growable array in their 2003 shape, on top of the `TSLink` and `TSList` of the Mopaq-API (`tools/MoPaq/h/storm/stpl.h`)|
|`Prepatch/`|the stub's units, `prepatch.h` and `prepatch.rc` (the failure dialog, version block 2,70,0,0, `BLIZZARDKEY`, Storm's message table)|
|`compat/`|ours, not original: the 2003 Storm API over the 1.14d Storm (`storm.h`, which adds the patcher's calls to the Mopaq-API's `tools/MoPaq/h/storm/storm.h`; `Storm.cpp`, which implements both; `storm114/Patcher114.cpp`) and the PKWARE implode forwarder (`Implode.cpp`). [compat/README.md](compat/README.md) maps every call|
|`test/`|the wine harness that runs the original and the rebuild on real patches ([test/README.md](test/README.md))|

The resource scripts carry no art: the icons of both programs are Blizzard artwork and are left out. BNUpdate's message table belongs to its static Storm and is left out too. The 1.14c/1.14d copy of BNUpdate is the same code with an application manifest (`requireAdministrator`) and an Authenticode signature; the manifest is not carried. Compiled with windres, every resource equals the original byte for byte except two: windres upper-cases dialog 116's class name and writes an empty version string as one NUL.

`SIGN.CPP` keeps the original's upper-case extension. CMake compiles it as C++.

## How a patch reaches the game

The patcher is two programs because the stub is what a player downloads, and BNUpdate is what does the work.

1. **The stub** opens its own executable as an MPQ archive and authenticates it. It reads the game's `InstallPath` from `Software\Blizzard Entertainment\Diablo II` (user, then machine). It runs the archive's `prepatch.lst`; for 1.10:

   ```
   extract BNUpdate.exe
   extract Patch.txt
   execute BNUpdate
   ```

   It writes `HKCU\Software\Battle.net\Patch` and starts the collected command lines.
2. **BNUpdate** reads that key, opens the patch archives it names (here the patch executable itself), runs their control members, and patches the install. At the end it deletes the key and starts the launcher.

Battle.net does not use the stub. The game downloads the patch MPQ itself and starts BNUpdate; the stub's part is only the archive's authentication and the registry handoff.

### The registry handoff

BNUpdate has no file argument. Everything it is to patch arrives in `Software\Battle.net\Patch`:

|Value|Type|Written by the stub (1.10, classic)|Meaning|
|-|-|-|-|
|`Patches`|REG_MULTI_SZ|`C:\patch\D2Patch_110.exe`|the patch archives, each `file` or `container,inner`|
|`SrcData`|REG_SZ|`<InstallPath>\d2data.mpq;<InstallPath>\d2sfx.mpq`|the source archives of the deltas. A list that names a product's main archive (or is empty) may be replaced by that product's archive list (`game.cpp`)|
|`DstData`|REG_SZ|`<InstallPath>\Patch_D2.mpq`|the archive the patched members go into; its directory is `$(InstallPath)`|
|`Launcher`|REG_SZ|`<InstallPath>\Diablo II.exe`|started after a successful run|
|`KeepFiles`|REG_DWORD|1|keep the patch archives after the run|

`Patches2`, `SrcData2`, `DstData2` and so on describe further patch sets, run one after the other. BNUpdate's load wrappers try the machine hive first, then Storm's default search (user, then machine). The whole key is deleted from both hives at the end of every run, success or not.

The Lord of Destruction stub (`LODPatch_110` to `114d`) is the same code with two strings changed: the product name (the log's "This program patches ...") is `Diablo II Expansion` and `SrcData` is `d2exp.mpq;d2char.mpq`. The install path is read from the `Diablo II` key in both. `prepatch_lod` builds it from the same sources with `PREPATCH_LOD` defined (`Prepatch/patchreg.cpp`). A definition rather than a unit of its own, because both strings are `patchreg.cpp`'s own data (the product name follows the unit's +inf constant in `.rdata`, the file list is its `g_patchFiles` in `.data`); otherwise the two stubs have the same code apart from addresses into `.rdata`, the same resources and the same Rich header, and they were linked two minutes apart (2003-09-10 00:28:10 and 00:30:19). The LoD archive's `prepatch.lst` starts with `mustexist d2exp.mpq`.

### BNUpdate's command line

The stub starts BNUpdate with no arguments: `CreateProcessA(NULL, "<InstallPath>\BNUpdate", ...)` in the install directory, waits up to 2 s, and exits. The switches are for running it by hand:

|Switch|Effect|
|-|-|
|`-q`|quiet: no windows or dialogs, errors only logged, no log file written|
|`-l`|the archives it writes keep their `(listfile)` (MPQ open flag 0x80)|
|`-p<list>`|saved as `Patch\Patches` before the run|
|`-s<list>`|saved as `Patch\SrcData`|
|`-d<path>`|saved as `Patch\DstData`|
|`-r<path>`|saved as `Patch\Launcher`|

`-q` and `-l` are found anywhere in the command line, in any case. `-p`, `-s`, `-d` and `-r` match at the start or after a space; the value runs to the next ` -` and loses trailing blanks. They are saved as one-entry multi-strings straight through Storm, without logging a failure.

### One instance

BNUpdate exits at once when another BNUpdate runs (window class `BNUpdateWndClass`, event `BNUpdate Check For Other Instances`), bringing the other one's window to the front. The stub exits with code 0 when another stub or a BNUpdate runs.

### Exit codes

BNUpdate always returns 0; the result is in the log and the dialogs. The stub returns 1 when its run failed, else 0.

## The patch archive

A patch is one MPQ. Besides the members it delivers, it holds these control members, all optional unless marked:

|Member|Read by|When|Line format|
|-|-|-|-|
|`prepatch.lst`|stub|first|`Command arguments`, below|
|`mpqs.lst`|BNUpdate|start of the run, first archive only|an archive inside this one. Line n becomes patch set n, saved as `Patches` (line 1), `Patches2`, ... = `<this archive>,<line>`|
|`patch.txt`|BNUpdate|start of the run, last archive|the history text: copied to `$(InstallPath)\patch.txt` and shown in the success dialog|
|`patch.lst`|BNUpdate|pass 1 (required)|counted for the progress bar|
|`patch.cmd`|BNUpdate|pass 2|`Command arguments`, below|
|`delete.lst`|BNUpdate|pass 2|a path below the install directory, deleted at the commit|
|`revert.lst`|BNUpdate|pass 3|`name;source`: the member is patched from `source` in the original source archives, not from the patched `Patch_D2.mpq`|
|`hdfiles.lst`|BNUpdate|pass 3 (required, read twice)|`name;target`: the member is a file on disk at `target`. The second read checks that every existing target can be opened for writing|
|`patch.lst`|BNUpdate|pass 3 (required)|`[archive:]name;ptcmember;locale`: one new file, built from the `.ptc` member `ptcmember`|

Each script is loaded whole and split at any run of CR, LF and ^Z. Leading blanks and tabs are skipped; empty lines and lines starting with `*` or `#` are skipped. A handler that fails stops the run with `ERROR: %s on line %d of file %s in archive %s`. Arguments may be quoted. Paths may use `$(InstallPath)` (the directory of `DstData`) and `$(WinDir)`; any other variable is "bad variable usage". Numbers are read with `strtoul` base 0, so `0x` is hex and a leading `0` octal.

From 1.10:

```
hdfiles.lst   binkw32.dll;$(InstallPath)\binkw32.dll
revert.lst    data\global\AnimData.D2;data\global\AnimData.D2
patch.lst     data\global\AnimData.D2;AnimData.D2;0x0
patch.lst     binkw32.dll;binkw32.dll
```

### prepatch.lst

Every argument is relative to the game's install directory. A token ends at a tab, a line end, ^Z or a quote, not at a space. The commands are case-insensitive.

|Command|Effect|
|-|-|
|`Extract <member>`|writes the archive's member to the same name below the install directory, replacing what is there|
|`Delete <file>`|deletes the file; a failure is only a warning|
|`Backup <source> <folder>`|copies the file or directory `source` into `<folder>\<source>`, creating the folder; a missing source is a warning, an existing copy is kept|
|`MustExist <path>`|stops the run when the file or directory is missing|
|`Execute <command>`|collects `<install dir>\<command>` (unquoted) to be run later|

When the scripts are done, the stub runs each collected line with `CreateProcessA` in the install directory and gives it 2 seconds before the next; with no `Execute` line it runs `BNUPDATE.EXE`. It does not wait for BNUpdate to finish.

### patch.cmd

|Command|Effect|
|-|-|
|`FileVersionLessThan`, `FileVersionEqualTo`, `FileVersionNotEqualTo`|`"file" a.b.c.d m.m.m.m`: the file's version resource, ANDed with the mask, compared with `a.b.c.d`|
|`ProductVersionLessThan`, `ProductVersionEqualTo`, `ProductVersionNotEqualTo`|the same with the product version|
|`PatchVersion <text>`|the text into the log|
|`SetLauncher <file>`|the program started after success, for this run only|
|`SetUninstall <file>`|the installer's undo file the created files are appended to|
|`DeleteFile <file>`|deletes the file at once; a failure is not an error|
|`FailIfRunning`|does nothing in this build|
|`PrepWar3xBeta`|writes the Warcraft III expansion beta's gateway list|

A version check that does not hold means the patch is not for this install: a dialog says why ("more up to date than this patch", or "for a different version of the game"), `NOTE: patch not required` is logged, and the run stops without a script error and without the result dialog. Each of the four parts of a version is cut to 16 bits without an error. The 1.10 `patch.cmd`:

```
* set the product patch name
PatchVersion This patch upgrades Diablo II from version 1.00 or later to version 1.10.
* make sure that we don't patch version 1.10 or greater
FileVersionLessThan    "$(InstallPath)\Game.exe"    1.0.10.39    0xffff.0xffff.0xffff.0xffff
FileVersionNotEqualTo  "$(InstallPath)\Game.exe"    1.0.7.0    0xffff.0xffff.0xffff.0
ProductVersionLessThan "$(InstallPath)\Game.exe"    0.0.0.256  0.0.0.0xffff
SetLauncher "$(InstallPath)\Diablo II.exe"
SetUninstall $(WinDir)\DIIUnin.dat
* the patch_d2.mpq placed by the installer is too small, force complete rebuild
DeleteFile "$(InstallPath)\patch_d2.mpq"
```

## The archive check

Both programs authenticate every patch archive with Storm's `SFileAuthenticateArchive` before reading it, and accept result 0 (not an archive Storm checks) and results of 5 or more. Results 1 to 4 are refused with `ERROR: unable to authenticate archive`; an unsigned archive is refused too.

1. **Strong signature**, checked first: a 2048-bit RSA key built into Storm, exponent 0x10001. It covers the archive's `archiveSize` bytes from the archive offset; the signature follows them behind an `NGIS` tag. A valid one gives 5. A missing or bad one falls back to the weak check.
2. **Weak signature**, the `(signature)` member:
   - missing: result 1;
   - compressed or encrypted (flags & 0x1ff00), 8 bytes or shorter, or at position 0: result 2;
   - a key index other than 0 in its first dword: result 3;
   - otherwise 5 if it verifies, else 2.

   The key is the executable's own `BLIZZARDKEY` resource (type 256): an 84-byte CryptoAPI PUBLICKEYBLOB holding a 512-bit RSA key. The digest is MD5 over the archive from its offset to `(signature)`'s data, zeros in place of the signature, then the rest up to archive offset + `archiveSize`. `CryptVerifySignature` checks the signature bytes after their 8-byte header.

The executable stub is covered by neither, and neither is anything between the stub and the archive or after `archiveSize` (`D2Patch_114d` has trailing data there). The 2003 patch archives checked (`D2Patch_110`, `D2Patch_114d`) carry only the weak signature. So a rebuilt stub with the shipped MPQ appended authenticates as long as it has the same `BLIZZARDKEY` and the MPQ starts on a 512-byte boundary.

## Applying a patch

BNUpdate's run (`RunPatch`, `patch.cpp`):

1. The log header. The patch information: the Windows directory, `Patches` (missing: the "no patch information" dialog), `KeepFiles`, the history text, `mpqs.lst`, the first set's values.
2. With windows: a black full-screen main window, and a wait while the launcher cannot be opened for writing (the game is running; dialog "Waiting for the game to close...").
3. `patch.txt` into the install directory. The disk-space check: the patch archives' sizes plus 20 MB on the install drive, 5 MB more when Windows is on the same drive. A short drive shows a dialog that lets the player continue.
4. Each patch set in turn, until one is missing:
   - pass 1: count `patch.lst` lines for the progress range;
   - pass 2: `patch.cmd`, then `delete.lst`;
   - the source archives are opened and the temporary `Patch_D2.mpq` is made (below);
   - pass 3: `revert.lst`, `hdfiles.lst` (twice), `patch.lst`, with the progress window;
   - the commit: while a file to be written is still open, the "files open" dialog waits for it (the player may cancel); then every `delete.lst` file is deleted and every temporary file moved over its target. A failure throws all temporaries away, so a set is applied whole or not at all.
5. Always: the `Patch` key is deleted (and the patch archives, unless `KeepFiles`), the two log files go on the uninstall list. On success the uninstall list is written. With windows: the RESULT line, `bnupdate.log`, the result dialog. On success the launcher is started, then a 4-second sleep.

Every patch archive is opened (with its container, for a `container,inner` entry) and authenticated again by BNUpdate.

### One patch.lst line

`[archive:]name;ptcmember;locale`. The locale is set with `SFileSetLocale` and `MPQSetLocale` for the line (0x0 throughout 1.10). A line without a locale is a file on disk.

1. The `.ptc` member is loaded from the patch archive and its header read. A header that is not version 4 or less, or a new size of 0, is "corrupt".
2. Where the new file goes: to disk when `name` (or the `archive` prefix) is in the `hdfiles.lst` table, else into the temporary `Patch_D2.mpq`. With an `archive` prefix the member is rewritten inside a temporary copy of that existing archive (opened with `MPQCreateArchive(name, flags | 4, 0x10, TRUE, 0)`).
3. Where the old file comes from, unless the member stores the new file whole:
   - a disk file not in `revert.lst`: the file on disk;
   - otherwise the source archives under the `revert.lst` name (or `name`). They are searched in order: the existing `Patch_D2.mpq` (`DstData`), then `SrcData`. A name listed in `revert.lst` skips `Patch_D2.mpq`, so it is patched from the original `d2data.mpq`/`d2sfx.mpq` version. An archive on a CD-ROM drive that is not found is searched for on every CD-ROM drive, asking for the disc.
4. The delta is applied (`ptc.cpp`, below). A failure is "unable to apply patch".
5. A disk file is written under a temporary name in its own directory (`GetTempFileNameA`, prefix `PTC`; failing that `~PTC<n>.TMP` from 2112 in the current directory), in 256 KiB pieces, stamped with the header's FILETIME, and put on the uninstall list. It replaces its target at the commit.

### The .ptc delta

All integers are little-endian.

```
0x00  WORD   headersize     0x18
0x02  BYTE   version        4 to apply; up to 4 accepted when only reading the header
0x03  BYTE   flags          1: the new file follows the header whole
0x04  DWORD  crc            CRC-32 of the old file
0x08  DWORD  sourcesize     size of the old file
0x0c  DWORD  destsize       size of the new file
0x10  FILETIME filetime     time stamp of the new file
0x18  DWORD  opsize         (flags != 1)
0x1c  DWORD  fixupsize
0x20  BYTE   ops[opsize]
      BYTE   fixups[fixupsize]
```

The CRC is the reflected CRC-32 (polynomial 0xedb88320, preset and final complement ~0); BNUpdate keeps its own table for it (`crc.cpp`). Applying requires `headersize` 0x18, `version` 4, `sourcesize` equal to the old file's size and `crc` equal to its CRC. Then:

- **flags 1**: the `destsize` bytes after the header are the new file.
- **exactly 0x18 bytes**: success with nothing written.
- **otherwise**: two copies of the old file are used. `source` is the old file as it is. `delta` is a copy turned into WORD differences in place, from the top down:

  ```
  for (i = sourcesize - 2; i >= 2; i -= 2)      // unsigned i
      *(WORD *)(delta + i) -= *(WORD *)(delta + i - 2);
  ```

  On an odd size the WORDs sit at odd offsets and byte 0 is never touched.

**Ops.** Read until `opsize` bytes are used. `out` (write position) and `pos` (read position in the old file) start at 0.

```
op     = WORD
type   = op & 0xc000
length = op & 0x3fff                 bytes
if type is 0x4000 or 0x8000:  pos += signed varint
0x0000  copy `length` bytes that follow in the op stream to out
0x4000  copy `length` bytes from source + pos to out
0x8000  per WORD: *(WORD *)(out) = *(WORD *)(delta + pos) + *(WORD *)(out - 2); out += 2, pos += 2
0xc000  `length` zero bytes
```

Every type moves both `out` and `pos` on by `length` (0x0000 and 0xc000 too).

**Fixups.** Each fixup adds a 16-bit value to a WORD of the new file:

```
value = signed varint
if value != 0:
    offset = varint;  *(short *)(out + offset) += value
    while ((step = varint) != 0): offset += step; *(short *)(out + offset) += value
while ((step = varint) != 0):
    value += step
    offset = varint;  *(short *)(out + offset) += value
    while ((step = varint) != 0): offset += step; *(short *)(out + offset) += value
```

**Varints**, by the first byte `b0`:

|First byte|Bytes|Value|Bits|
|-|-|-|-|
|`0xxxxxxx`|1|`b0 & 0x7f`|7|
|`10xxxxxx`|2|`(b0 & 0x3f) \| b1 << 6`|14|
|`110xxxxx`|3|`(b0 & 0x1f) \| b1 << 5 \| b2 << 13`|21|
|`111xxxxx`|4|`(b0 & 0x1f) \| b1 << 5 \| b2 << 13 \| b3 << 21`|29|

The signed form sign-extends from the top bit of its width. Nothing is bounds-checked: the streams are trusted once the header and the CRC match.

### Patch_D2.mpq

The patched members go into a temporary copy of `DstData`, made before pass 3 with the same temporary-name rule as a disk file: `CopyFileA` to a `PTC` temporary next to it, or none when `DstData` does not exist or the patch deletes it. The 1.10 `patch.cmd` deletes `patch_d2.mpq` first, so 1.10 builds it new.

The copy is opened with the Mopaq-API: `MPQCreateArchive(temp, 0x20 | (-l ? 0x80 : 0), 0x4000, TRUE, 0)`.

- A new archive gets a hash table of 0x4000 entries, sector size 4096, format version 0 and its header at offset 0. An existing one keeps its hash table size.
- Each member is added with `MPQCreateFileFromMemory` and flags 0x101: the old member of that name is removed first, and every 4096-byte sector is PKWARE-imploded (binary, 4 KB dictionary); a sector that does not shrink is stored. `.MPQ`, `.SMK`, `.MP3` and `.W3M` members get flags 1 and are stored. Members are neither encrypted nor key-adjusted, and there is no zlib: Storm's zlib is linked only to read.
- A replaced member's block goes back to the free list. A new member reuses a free block only of exactly its size; otherwise it is appended. The first data position is the lower of the two table offsets, so new data overwrites the old tables.
- The close (`MPQCloseArchive(h, FALSE, NULL)`) deletes `(signature)` and `(attributes)`, and deletes `(listfile)` unless `-l` was given (then it is rewritten, PKWARE type 8, encrypted with the adjusted key, locale 0). It writes the hash table and the compacted block table and then the header. Nothing is signed.

At the commit the temporary replaces `Patch_D2.mpq`.

### The uninstall data

`SetUninstall` names an existing DiabInst undo file (1.10: `$(WinDir)\DIIUnin.dat`). After a successful run BNUpdate opens it, seeks to its end and appends the directories it created, then the files (including `prepatch.log` and `bnupdate.log`), each as `DWORD type` (1 file, 2 directory), `DWORD length`, the name with its NUL, then truncates the file there. These are the records `tools/DiabInst`'s uninstaller reads; it undoes the newest first, so the files go before their directories. A failed record is cut off again. A file that does not open logs `WARNING: can't open uninstall list file`. 1.14d's `patch.cmd` names `$(InstallPath)\DIIUnin.dat`, which a 1.00 install does not have, so 1.14d ends "succeeded with warnings".

### Logs and dialogs

- **The log** is gathered in memory and starts with the version line and `Log created at h:mm am on mm/dd/yyyy`. Lines start `ERROR:`, `WARNING:` or `NOTE:`. It ends with `RESULT: Patch successful`, `RESULT: Patch succeeded with warnings noted above` or `RESULT: Patch failed` (the stub: `Prepatch ...`). BNUpdate saves it as `bnupdate.log` in the install directory (not with `-q`); the stub as `prepatch.log` beside itself. A log with nothing after its header is not written.
- **BNUpdate's result dialog**: after success (0x77) the history text, after failure (0x76) the log, with "Show Details >>" folding the log box. On Windows 9x a text of 32 KB or more is cut at a line end and ends with "(truncated)" and a pointer to `Patch.txt`. A check box for the system-specifications survey is shown and ticked only for US English with a time-zone bias of 300 to 480 minutes; its state is saved as `Software\Battle.net\Optimize\SysDesc` when the dialog closes. Nothing in these programs reads it.
- **Error dialogs** 0x7d to 0x83 (a file, an archive or its authentication, a corrupt patch, a CD), each also logged. The stub shows its log in dialog 0x71 when it fails.

## The Prepatch stub

The 2003 stub is a 0x29000-byte PE image (its last section, `.rsrc`, ends there); the archive is the overlay. Its units:

1. `main.cpp`: the log header, the instance check, the archive list (the stub's own path), the result.
2. `patchreg.cpp`: the install path and the `Patch` key, from a table of `{registry value, ';' file list, value name}`.
3. `prepatch.cpp`: opens and authenticates each archive, runs `prepatch.lst`, then the collected command lines.
4. `resultdlg.cpp`: the failure dialog.

The stub does not link the Mopaq-API; it only reads archives through Storm.

## BNUpdate units

In link order, which is address order in the 2003 `BNUpdate.exe`. The range runs from the unit's first function to the next unit's. "Functions" counts every function in the range, the compiler's static initialisers and template instances included. Each unit includes a header that defines a `const float` from +inf; the compiler gives every unit a static initialiser for it and an .rdata copy of the constant. The order of those initialisers in the static-init table and of those constants in .rdata gives the number and order of the units independently of the code addresses; all three orders agree.

"Attested" means the name is in the binary as a `__FILE__` path, `C:\Src\Battle.net\Patcher\<dir>\<name>`, passed with a `__LINE__` to Storm's allocator. "Ours" means nothing in the binary names the unit.

|Unit|Range|Functions|Name|
|-|-|-|-|
|`common/shared.cpp`|0x401000-0x401060|5|ours. Identical code at identical addresses in both programs: the first object of both links. Its data (the window class and event names, the "delete"/"new" tags) opens .data|
|`bnupdate/cmd.cpp`|0x401060-0x4019c0|28|ours; the `cmd` prefix is attested by the error texts `cmdDeleteFile[1]` and `[2]`. The command table follows its +inf in .rdata|
|`bnupdate/crc.cpp`|0x4019c0-0x401a40|3|ours. Its 1 KiB table sits in .data between `cmd.cpp`'s and `created.cpp`'s data|
|`bnupdate/created.cpp`|0x401a40-0x401e40|16|ours. RTTI `UNINSTALLNODE`; two static lists|
|`bnupdate/disk.cpp`|0x401e40-0x402440|12|attested, lines 187, 196|
|`bnupdate/dlg.cpp`|0x402440-0x402630|8|ours. No strings; a unit by its static-init entry and .rdata constant. The disk-space dialog before it could open this unit instead of closing `disk.cpp`|
|`bnupdate/file.cpp`|0x402630-0x4040a0|55|attested, line 657. RTTI `DELETENODE`, `MOVENODE`, `CHECKNODE`|
|`bnupdate/filelist.cpp`|0x4040a0-0x405070|23|attested, lines 17, 137; `..\..\..\storm\h\stpl.h` lines 2601, 2616, 2617. RTTI `FILENAME`, `TSExplicitList<FILENAME,-572662307>`|
|`bnupdate/game.cpp`|0x405070-0x4055e0|12|ours. The product archive table follows its +inf|
|`bnupdate/history.cpp`|0x4055e0-0x4056a0|4|attested, line 15|
|`bnupdate/launch.cpp`|0x4056a0-0x4059d0|10|ours. The game-exit dialog|
|`bnupdate/main.cpp`|0x4059d0-0x405ba0|5|ours. `WinMain` and the command line|
|`bnupdate/mainwnd.cpp`|0x405ba0-0x405dd0|9|ours|
|`bnupdate/patch.cpp`|0x405dd0-0x4062c0|10|ours. The run, the log header, the RESULT lines|
|`bnupdate/pr.cpp`|0x4062c0-0x406810|7|attested, lines 158, 195|
|`bnupdate/process.cpp`|0x406810-0x406fc0|13|attested, lines 290, 398, 508-510|
|`bnupdate/progress.cpp`|0x406fc0-0x4072c0|8|ours. `BNUpdateProgWndClass`|
|`bnupdate/ptc.cpp`|0x4072c0-0x407b30|10|attested, lines 359-391. `PtcGetInfo` (0x407a80) follows the unit's +inf initialiser and could open `result.cpp`; it reads the PTC header, so it is kept here|
|`bnupdate/result.cpp`|0x407b30-0x407ed0|7|ours. "(truncated)", `Optimize`/`SysDesc` after its +inf|
|`bnupdate/srcfile.cpp`|0x407ed0-0x408570|14|attested, lines 26, 215, 240, 326, 352, 364, 365. RTTI `ARCHIVENODE`|
|`bnupdate/undo.cpp`|0x408570-0x408790|11|ours. The last own unit before the CRT|
|CRT, Storm, PKWARE, zlib|0x408790-0x420a00|-|library, not rebuilt (below)|
|`tools/MoPaq/src/MPQAPI.cpp`|0x420a00-0x4230b0|41|attested by its path in the binary, `C:\Src\Tools\MoPaq\src\MPQAPI.cpp`|
|`tools/MoPaq/src/Encrypt.cpp`|0x4230b0-0x4233a0|7|inferred: the name of the same unit in the later Mopaq-API (`tools/MoPaq2024/src/encrypt.cpp`). Two +inf initialisers of unknown unit sit at its end (0x423360, 0x423380)|
|`tools/MoPaq/src/md5c.cpp`|0x4233a0-0x423eb0|6|the RFC 1321 reference MD5, the same text as the 2024 tree's copy|
|`tools/MoPaq/src/CRC.cpp`|0x423eb0-0x423f30|1|ours|
|`tools/MoPaq/src/SIGN.CPP`|0x423f30-0x424410|2|attested by its path, `C:\Src\Tools\MoPaq\src\SIGN.CPP`|
|`common/logfile.cpp`|0x424410-0x424790|16|attested, lines 87, 96|
|`common/util.cpp`|0x424790-0x424a90|8|attested, lines 102, 134|
|`common/registry.cpp`|0x424a90-0x424d10|7|ours. Own +inf and static-init slot|
|`common/path.cpp`|0x424d10-0x424e30|6|ours. Own +inf and static-init slot; the stub links it before `util.cpp`, which is why it is a unit of its own|
|CRT helpers, imports, EH funclets|0x424e30-0x425193|-|library, not rebuilt (below)|

The Mopaq-API rows count the `// 2003 BNUpdate:` markers in each file; the list templates the Mopaq-API instantiates come from `tools/MoPaq/h/storm/stpl.h`.

`common/` was linked from a library: in BNUpdate it lands after Storm and the Mopaq-API, in the stub straight after the stub's own units, and its four units come in a different order in the two programs.

## Prepatch units

|Unit|Range|Functions|Name|
|-|-|-|-|
|`common/shared.cpp`|0x401000-0x401060|5|ours; the same bytes as in BNUpdate|
|`Prepatch/main.cpp`|0x401060-0x401300|8|ours. Its +inf and strings (the log header, the RESULT lines, the instance names) come before `prepatch.cpp`'s. It could equally be part of a second file of the original|
|`Prepatch/prepatch.cpp`|0x401300-0x402200|23|attested, lines 277, 511. Its +inf initialiser sits mid-unit (0x401610)|
|`Prepatch/patchreg.cpp`|0x402200-0x4026a0|8|ours. Own +inf; the dynamic initialiser of the registry table|
|`Prepatch/resultdlg.cpp`|0x4026a0-0x402930|6|ours. Own +inf; no strings|
|CRT glue|0x402930-0x4029a0|-|library|
|`common/logfile.cpp`|0x4029a0-0x402cf0|14|attested, lines 87, 96|
|`common/path.cpp`|0x402cf0-0x402dd0|5|ours|
|`common/util.cpp`|0x402dd0-0x402fe0|8|attested (as in BNUpdate)|
|`common/registry.cpp`|0x402fe0-0x4031f0|7|ours|
|Storm, PKWARE, zlib, CRT|0x4031f0 onward|-|library, not rebuilt (below)|

The linker kept a different subset of the common units in each program (`/OPT:REF`): `GetVersionInfo`, `LoadResourceString`, `RegLoadData`, `RegLoadValue` and `StripPath` only in BNUpdate, `GetExeName`, `GetExeDir`, `RegSaveString` and `RegSaveValue` only in the stub. Both are in the source; each function carries the addresses of the programs that link it. `LayoutResultDialog` is the same code in both programs (BNUpdate 0x407c50, Prepatch 0x402770) and is written in both units.

## How the files are reconstructed

- **Link order.** Each unit holds the functions of its address range, in address order, unless the `__LINE__` values put a function elsewhere; then the file says so. `MPQAPI.cpp` follows its lines (and the later Mopaq-API's order), since the addresses and the lines cannot both hold.
- **`__FILE__` and `__LINE__`.** Every statement that passes `__LINE__` is on the line the 2003 binary passes. Blank lines stand in for code the binary does not link. CMake maps `__FILE__` to the bare file name (`-fmacro-prefix-map`).
- **Compiler-generated code.** The +inf initialisers come from `common/common.h`; the static list objects give their own initialisers and atexit destructors; the function-local script tables in `pr.cpp` are statics in the order of their guard bits (1, 2, 4). Each unit's header comment lists them with their addresses.
- **Bugs.** Blizzard's bugs are kept and marked `Bug kept:` where they occur.
- **Names.** Each unit's header comment says whether its file name is attested or ours, and why.
- **Addresses.** Each function carries its address as `// 2003 BNUpdate: <address>` or `// 2003 Prepatch: <address>`, both where both programs link it. Globals carry theirs too.

## Names

Function, variable, field and parameter names are ours unless the binary attests them. Of the 310 functions catalogued in BNUpdate, 10 names are attested, 106 inferred and 194 ours; of the stub's 89, 5, 33 and 51. "Inferred" names are mostly the compiler's (static initialisers, atexit destructors), the members of Storm's list templates, and the stub's command handlers, named after BNUpdate's attested `cmdDeleteFile`.

Attested in the binaries:

- **Units, by `__FILE__`:** `bnupdate\disk.cpp`, `file.cpp`, `filelist.cpp`, `history.cpp`, `pr.cpp`, `process.cpp`, `ptc.cpp`, `srcfile.cpp`; `common\logfile.cpp`, `util.cpp`; `Prepatch\prepatch.cpp`; `..\..\..\storm\h\stpl.h`; `C:\Src\Tools\MoPaq\src\MPQAPI.cpp` and `SIGN.CPP`.
- **Types, by RTTI** (their raw names are Storm's allocation tags): `UNINSTALLNODE`, `DELETENODE`, `MOVENODE`, `CHECKNODE`, `ARCHIVENODE`, `FILENAME`, `TSExplicitList<FILENAME,-572662307>`; in the Mopaq-API `_LISTFILEENTRY` and `_ARCHIVE`. Their fields are ours.
- **Messages and tables:** `cmdDeleteFile` (its error texts), the twelve `patch.cmd` command names and the five `prepatch.lst` commands (their tables), `BNUpdateWndClass`, `BNUpdateProgWndClass` and `BNUpdate Check For Other Instances`, every log and dialog text.
- **`WinMain`** in both, by the entry chain.

## Libraries not rebuilt

|Library|BNUpdate|Prepatch|Here|
|-|-|-|-|
|MSVC 6 CRT|`MSVCRT.dll` imported; static glue 0x408790-0x4089f0, helpers 0x424e30-0x4250bc|static, 0x402930-0x4029a0 and 0x41b680-0x41bb00|the mingw CRT|
|Storm|0x4089f0-0x420a00: SMem, SStr, SErr, SFile, SReg, SComp, SSignature, SFile2, SRgn, SBig, CRC-32, SHA-1, the crash reporter|0x403240-0x41b680, the same build plus SCmd and SEvt; entry wrapper 0x4031f0 runs Storm's init and teardown around `WinMainCRTStartup`|`compat/Storm.cpp` forwards to the tree's 1.14d Storm; [compat/README.md](compat/README.md)|
|PKWARE DCL 1.11|explode 0x414ef0-0x415570, implode 0x4177a0-0x418280|explode 0x40ff40-0x4105c0, implode 0x412570-0x413600|`compat/Implode.cpp` forwards to the PKWARE implode the tree carries (`Source/Storm/3rdparty/PKWARE`)|
|zlib 1.1.4|deflate 0x418280-0x4198c0, inflate 0x4198c0-0x41a2e0, trees 0x41ce20-0x41e820, adler32 0x41e820-0x41e940, infblock to infutil 0x41e940-0x420a10|0x413600-0x414ad0, 0x417aa0-0x41b680|inside the 1.14d Storm (SComp)|
|`VERSION.dll` thunks|0x4250bc-0x4250d0|-|imported|
|C++ EH unwind funclets|0x4250d0-0x425193|-|the compiler's|

The 2003 `SErrDisplayError` writes a crash log under `Errors\` before it terminates; the 1.14d one does not, so that log is not reproduced. `SStrStr`, `SStrStrI`, the 3-argument `SStrDup` and `SRegDeleteKey` have no 1.14d counterpart and are written in `compat/Storm.cpp` from the 2003 code.

## The Mopaq-API

BNUpdate writes `Patch_D2.mpq` with a statically linked copy of the Mopaq-API. It sits between the 1.00 installer's copy (`tools/DiabInst/Mopaq2000`) and the 2024 descendant (`tools/MoPaq2024`): the later archive logic behind the older call shape. Neither tree reproduces BNUpdate's archives, so the 2003 copy is rebuilt from `BNUpdate.exe`. It is the tree's `tools/MoPaq`, where the binary's own paths put it; [its README](../../MoPaq/README.md) compares the four revisions in the tree, 2000 and 2003 function by function.

|Point|2003 (BNUpdate)|`tools/DiabInst/Mopaq2000`|`tools/MoPaq2024`|
|-|-|-|-|
|Compression|flag 0x100 implodes every sector|the same|its PKWARE compressor is a stub that returns the input size without copying, so the member is wrong|
|Free space|exact-size reuse, else append|first fit, carved from the front|exact-size reuse|
|Listfile|deleted at close unless flag 0x80|kept on any open-always archive|kept only with 0x80|
|`(attributes)`|read on open when asked; written only when the close asks (BNUpdate never does)|not supported|kept according to a per-archive flag; with BNUpdate's arguments it would write an `(attributes)` member and a spare block entry|
|Block entries in memory|44 bytes (CRC, FILETIME, MD5)|16 bytes|44 bytes|
|API|`__stdcall`, ANSI, `MPQCreateArchive(name, flags, maxfiles, readAttributes, padding)`, `MPQCloseArchive(h, writeAttributes, keyfile)`|`__stdcall`, 3- and 2-argument forms|`__cdecl`, UTF-8 names opened with `CreateFileW`|
|Internals|`__cdecl`|`__fastcall` (`/Gr`)|`__cdecl`|

Free-space placement alone moves every later member, so `Mopaq2000` cannot be switched into agreement; `tools/MoPaq2024` fails on the compression. The `__LINE__` values of `MPQAPI.cpp` lie 9 to 35 lines below the 2024 ones and in the same function order, so the file is laid out on the 2024 skeleton with the 2003 lines: all 23 lines passed to `SMemAlloc`/`SMemFree` are the binary's. `Encrypt.cpp` and `SIGN.CPP` are the `Mopaq2000` code built `__cdecl`; `SIGN.CPP` passes the same lines (92, 204) as the 2000 copy. `md5c.cpp` has the same text as the 2024 tree's copy and is compiled as that tree compiles it: the 2003 functions are the same and in the same order. `CRC.cpp` is ours.

The attribute flags (CRC only), the SComp type (8, PKWARE) and the optimisation (0) are globals with no setter linked, so they are constants in BNUpdate. `SIGN.CPP` is linked because `MPQCloseArchive` references it; BNUpdate never signs.

`tools/MoPaq/test/run.sh` loads `BNUpdate.exe`'s image into a driver (linked around a hole at 0x401000-0x447fff), runs the original functions and the rebuild on the same call sequence, and compares the archives byte for byte. Each chain ran with the shipped flags (0) and with `-l` (0x80), and the rebuild ran once with the tree's implode and once with the 2003 implode out of the image:

|Flags|Chain|Members|Size|Rebuild, tree implode|Rebuild, 2003 implode|
|-|-|-|-|-|-|
|0|fresh, from the 1.10 `patch.lst`|1140|6304442|identical|identical|
|0|1.14d `patch.lst` over the above|1146|12452153|identical|identical|
|0x80|fresh, from 1.10|1140|6311542|identical|identical|
|0x80|1.14d over the above|1146|12466364|identical|identical|

All eight archives are byte-identical to the original's. The tree's PKWARE implode gives the 2003 implode's bytes on every member. The `-l` chains also cover SComp type 8 through the 1.14d Storm for `(listfile)`, and reading the listfile of an existing archive.

## Blizzard's bugs kept

- `disk.cpp`: the free-space query looks up `GetDiskSpaceExA`, which kernel32 does not export, so the 64-bit call is never used and the plain call answers (capped at 2 GB on large drives by Windows 95/98).
- `disk.cpp`: `FormatKilobytes` stores the `,` before its room check, so a number that fills the buffer exactly writes one byte in front of it; the dialog's 32-byte buffers never get there.
- `disk.cpp`: the disk-space dialog shows only the low dword of the free space.
- `pr.cpp`: on every failure after an archive opened, its container stays open.
- `ptc.cpp`: the WORD-difference loop's bound is unsigned, so an old file of 0 or 1 bytes starts near 4 GB and writes outside the copy.
- `ptc.cpp`: op 0x8000 at the start of the stream adds the WORD before the output buffer, and an odd length never reaches 0 and runs off the buffers.
- `main.cpp`: a switch value is copied unbounded, so one of `MAX_PATH` characters or more overruns the stack.
- `main.cpp`: trimming a switch value has no lower bound; an empty value tests the byte before the buffer.
- `file.cpp`: the fallback temporary name `~PTC<n>.TMP` has no directory, so the commit's `MoveFileA` fails when the current directory is on another volume than the target.
- `file.cpp`: `mpqs.lst` lines are copied unbounded; a line longer than 520 bytes overruns the stack.
- `file.cpp`: when neither hive's `Patch` key opens, the user hive's warning is logged a second time with the machine hive's error.
- `file.cpp`: a files-open dialog that cannot be created counts as closed.
- `patchreg.cpp`: a `;`-terminated list item is copied with its own length as the size, so a long item overruns the buffer.
- `MPQAPI.cpp`: the first file starts at the lower of the two table offsets, so data behind the tables is overwritten.
- `MPQAPI.cpp`: `CompactBlockTable`'s first loop has no lower bound; a table with no file runs off its start.
- `MPQAPI.cpp`: `read_file` decrypts and uses the sector offset table even for a file that is neither encrypted nor compressed.
- `MPQAPI.cpp`: `ValidateFlags` drops the replace flag, so `AddFile` never sees it; the callers remove the old file first.
- `MPQAPI.cpp`: after signing, `(signature)` is deleted from the current directory.
- `SIGN.CPP`: the area zeroed before hashing is at `signaturelocation`, not at `startinglocation + signaturelocation` where the signature is written.

## Other builds

The rebuild is of BNUpdate v2.72 (2003) and PrePatch v2.70 (2003). The other builds differ as follows. "Own functions" are the patcher's units plus `logfile`/`util`; the counts compare each build with the 2003 build after masking call targets and absolute addresses (same/changed/new/removed).

|Build|Shipped in|Differences from the 2003 build|
|-|-|-|
|BNUpdate v2.23, May 18 2000|classic 1.01-1.03|Bare unit names (`Disk.cpp`), no `file.cpp`. Own code built with register arguments and no function alignment. Static CRT. Storm without zlib or strong signatures; the 2000 Mopaq-API (`MPQAPI.cpp`, `Sign.cpp`). Seven `patch.cmd` commands: no `DeleteFile`, no `...NotEqualTo`, no `FailIfRunning`/`PrepWar3xBeta`. One patch archive per run, no command line, default uninstall log `scunin.dat`. Own functions 21/8/196/166|
|BNUpdate v2.24, Dec 19 2000|classic 1.04b-1.06b|As v2.23 plus `DeleteFile`. Own functions 21/10/195/164|
|BNUpdate v2.24, Apr 3 2001 (debug)|the LoD 1.07 French install|A Debug build of a separate branch, with units no other build has (`crc32.cpp`, `dir.cpp`, `gamefix.cpp`, `launcher.cpp`, `uninreg.cpp`, `PATH.CPP`, `logreg.cpp`), localised strings and PTC trace messages. Commands as v2.24. Not comparable function by function|
|BNUpdate v2.26, Jun 18 2001|classic and LoD 1.08-1.09b|First build with full paths (`C:\Projects\Battle.net\Patcher\`), `__cdecl` code and the 2003 layout. Adds `FileVersionNotEqualTo`, `ProductVersionNotEqualTo`, the D2 archive names and Storm's crash reporter. Still one archive per run and weak signatures only. Own functions 85/57/48/53|
|BNUpdate v2.30, Nov 5 2001|classic and LoD 1.09d|v2.26 moved to `C:\Src\`, plus `file.cpp`, container archives (`mpqs.lst`, members extracted to disk), several patch archives per run (`Patches2`...), and the system-specs checkbox (`Optimize\SysDesc`). Own functions 86/58/48/51|
|BNUpdate v2.70, Jun 20 2003|LoD 1.10b and 1.10s betas|Same libraries and layout as v2.72. Missing from it: the delete-list check (an archive queued for deletion is still copied to the temporary archive) and reading `delete.lst` before the temporary archive is made (v2.70 reads it in the last pass); `-l` sets the launcher instead of keeping the `(listfile)`; no 32 KB `Patch.txt` truncation on Windows 9x; `(attributes)` written only on request. Own functions 183/7/4/5|
|BNUpdate v2.72, signed|classic and LoD 1.14c, 1.14d|Same code and data, byte for byte. Adds an RT_MANIFEST resource (`requireAdministrator`) and a Blizzard Authenticode signature|
|PrePatch v2.23, Jun 22 2000|stub of classic D2Patch_101-109d|Bare unit names, register-argument code, static CRT, weak signatures only. Commands `Extract`, `Execute`, `Delete` (no `Backup`, `MustExist`). Writes only `Patches`, `SrcData`, `DstData`, `Launcher`. No version block. Own functions 4/1/47/50|
|PrePatch v2.23, Apr 25 2001|stub of LODPatch_108-109d|A new build under the old version string: `C:\Projects\` paths, `__cdecl` code, Storm SErr. Same three commands. Uses `Diablo II Expansion` and `d2exp.mpq`. Own functions 21/18/8/16|
|PrePatch v2.70, Jul 1 2003|stub of LODPatch_110b_Beta_1, 110s_Beta_2|The 2003 code without Storm's global init and shutdown, so SCmd and SEvt are not linked. `logfile.cpp` is linked last. `MustExist` reports "Lord of Destruction Expansion Set required". Own functions 46/3/0/6|
|PrePatch v2.70, Sep 9 2003, LoD|stub of LODPatch_110-114d|Same code as the classic stub. Uses `Diablo II Expansion` and `d2exp.mpq;d2char.mpq` instead of `Diablo II` and `d2data.mpq;d2sfx.mpq`|

The delta format (`ptc.cpp`) and the archive check (`SFileAuthenticateArchive` results 1-4 are refused) are the same in every build. From 2003 on, Storm tries the strong signature first and falls back to the weak `(signature)`.

Every patch executable of an era carries the same stub. The 1.14a-1.14d stubs differ only in the PE checksum and the security directory of the appended Authenticode signature. Classic 1.01-1.09d keep the 2000 stub while the BNUpdate inside goes from v2.23 to v2.30.

## Verification

The originals were compiled by cl 12.00.9044 (VC6 SP5 with the Processor Pack; Rich header prodids 48 and 49), which is not available. Measured outside the tree with VC6 RTM and SP3 (`/O2 /G6 /GX /MD`, the same counts with both), 168 of the 323 annotated functions of BNUpdate, its Mopaq-API and the stub compile byte-identical (relocations masked) and 76.6% of their bytes match; most of the rest are differences of the newer compiler (loop alignment, `movzx` for `and`, tail calls, `imul` for `lea`, register choice). The LoD stub's functions measure the same as the classic one's. Behaviour was compared at two levels.

**Function level, in process.** A driver loads the original `BNUpdate.exe` (or the stub) into its own address space at its image base, binds its imports, and calls the original functions and the rebuilt ones on the same inputs:

- **The delta applier** (`ptc.cpp`, `crc.cpp`): every `.ptc` member of the 1.10 classic patch (1162) and of the 1.09d Lord of Destruction patch (102), applied to the real old files by both. All 1264 outputs identical, none failed.
- **The file-name tables and paths** (`filelist.cpp`, `game.cpp`, the path and disk helpers): 345,733 checks, 0 differences. They include the 1.10 `hdfiles.lst`, `patch.lst` and `revert.lst` (11,715 entries, the table at its largest), every lookup, the variable expansion and the source-list building.
- **The commands and the common units** (`cmd.cpp`, `main.cpp`'s switch parsing, `logfile.cpp`, `util.cpp`, `registry.cpp`, `path.cpp`): 117,783 cases, 0 differences, on the 1.10 and 1.14d `patch.cmd` and the `Game.exe` of 1.00, 1.10f, 1.13c and 1.14d installs.
- **The stub**: the original stub and the rebuild, each with the same MPQ appended, run under wine and compared by log, file tree and `Patch` key: the real 1.10 archive up to BNUpdate's start; seven `prepatch.lst` scripts that use every command and its errors (with authentication forced to pass on both sides, since the test archives are unsigned); a tampered archive; a missing `InstallPath`.
- **The Mopaq-API**: 8 of 8 archives identical (above).
- **Authentication through `compat/`**: the results of [compat/README.md](compat/README.md), including the original stub on the same inputs.

**Program level.** The harness in [test/README.md](test/README.md) applies the 1.10 and 1.14d patches to a real 1.00 install made by the retail installer, and the Lord of Destruction 1.10 and 1.14d patches to a Lord of Destruction 1.07 install assembled from a fixture, once with the original programs and once with the rebuilt ones, and compares every process, dialog, file, `Patch_D2.mpq` member, log, the undo file and the registry.

It ran 17 cases: the 1.10 and 1.14d patches end to end (rebuilt stub, the archive's own BNUpdate) and through BNUpdate alone (rebuilt BNUpdate, started as the stub starts it), each patch applied twice, the 1.10 patch on a Lord of Destruction 1.07 `Game.exe` (wrong version), a flipped archive byte and a deleted signature (both through the stub and through BNUpdate alone), the stub unpacking and starting BNUpdate, two archive-offset cases (padding of 0x200, an unaligned archive), and the Lord of Destruction 1.10 patch behind the rebuilt LoD stub (its `mustexist d2exp.mpq` failing on the classic install, and the unpack with a placeholder `d2exp.mpq`). Of 16,430 comparisons, 16,385 are identical and 28 are masked by the noise floor of the original against itself (the time line of the logs, and the order of events between the stub and BNUpdate). The other 17, one per case, are the program under test itself: the patch executable built from the rebuilt stub, or the rebuilt `BNUpdate.exe` placed in the install. Nothing else differs: every patched file and its time, `Patch_D2.mpq` as a whole and member by member, `DIIUnin.dat`, `Patch.txt`, the logs, the registry, the dialogs and their text, the command lines and the exit codes.

With the Lord of Destruction 1.07 fixture it runs 28 cases. The eleven new ones apply the LoD 1.10 and 1.14d patches end to end and through BNUpdate alone, each twice, 1.10 then 1.14d, and the classic 1.10 patch on the LoD install (wrong version). The original against itself: 20,027 comparisons, 19,970 identical, 57 masked, none different. The rebuild: 20,027 comparisons, 19,938 identical, 60 masked, 29 different, all of them the program under test (the eleven LoD cases alone: 3,597 comparisons, 12 of them the program under test). Both LoD patches succeed on both sides, with the warning that the fixture has no `DIIUnin.dat`; the patched binaries are byte-identical to the held loose files of LoD 1.10 (22 of 22) and 1.14d (`Game.exe`, `binkw32.dll`, `BNUpdate.exe`). The LoD 1.10 patch takes the source of every binary delta from `d2char.mpq`, where the 1.07 installer keeps a copy of each binary (`revert.lst`); the fixture carries them.

### Not verified

- **Byte identity of the programs.** Only per-function bytes were measured, with older VC6 compilers than the original; nothing was linked with MSVC.
- **Storm.** The programs run on the 1.14d Storm. The 2003 crash log under `Errors\` is not written.
- **Not covered by the harness:** patch sets beyond the first (`mpqs.lst` containers, `Patches2`...), `patch.lst` lines with an `archive:` prefix, the command-line switches as a whole run, `-q`, the disk-space, game-running and files-open dialogs, the CD-ROM search for a source archive, the Windows 9x truncation of the history text, `PrepWar3xBeta`. The shipped Diablo II patches use none of them.
- **The Lord of Destruction patch on an installed LoD.** The LoD install the harness patches is assembled, not made by the 1.07 installer: it has the archives, binaries and the one registry value the patches read, but no uninstall data (`SetUninstall` only warns), no shortcuts, no HKCU values and plain-stored binaries in `d2char.mpq`. Appending to a real `DIIUnin.dat` is covered by the classic 1.10 cases only.
- **The 1.14c/1.14d manifest.** The rebuilt `BNUpdate.exe` does not ask for elevation.
- **Signing.** `SIGN.CPP` is rebuilt but never runs in BNUpdate, and no archive was signed with it.

## Open questions

- **Unit names not in the binary:** `shared.cpp`, `cmd.cpp`, `crc.cpp`, `created.cpp`, `dlg.cpp`, `game.cpp`, `launch.cpp`, `main.cpp`, `mainwnd.cpp`, `patch.cpp`, `progress.cpp`, `result.cpp`, `undo.cpp`, `registry.cpp`, `path.cpp`, the stub's `main.cpp`, `patchreg.cpp` and `resultdlg.cpp`, and `CRC.cpp`. `registry.cpp` and `path.cpp` are separate objects by the link evidence but may have been one file split differently.
- **Two unit boundaries.** The disk-space dialog (0x402180-0x402440) may open `dlg.cpp` rather than close `disk.cpp`, and `PtcGetInfo` (0x407a80) may open `result.cpp` rather than close `ptc.cpp`. The static-init table and .rdata fix the number and order of units, not these two code boundaries.
- **`cmd.cpp`, `dlg.cpp`, `file.cpp`:** the dialog control ids and parameter blocks are ours.
- **`disk.cpp`:** `GetRootPath`'s buffer: `_splitpath` writes at most 3 bytes, `SStrPack` is given 4; the binary keeps it in the 4-byte slot of its first parameter.
- **`created.cpp`:** the uninstall kind "file" is the pooled literal whose bytes follow the end of `crc.cpp`'s table, which is why string dumps show "-file" at 0x42a85f. There is no `-file` switch.
- **`file.cpp`:** 0x403990 returns TRUE for the types that are compressed already and therefore stored (`.MPQ .SMK .MP3 .W3M`), so it is named `IsCompressedType`. `TimeElapsed` takes a deadline, not a start. 0x42f780 is the files-open format text. `s_hasContainers` (0x430dc4) is set when `mpqs.lst` exists and read nowhere.
- **`filelist.cpp`:** MSVC 6's `new` returns 0 when `SMemAlloc` fails and the binary stores that 0; with GCC the constructor would run on it. `SMemAlloc` does not return 0 in practice.
- **`game.cpp`:** the Lord of Destruction list is `d2exp.mpq` and `d2char.mpq` only, without the classic `d2data.mpq` and `d2sfx.mpq`, and the Frozen Throne list `war3x.mpq` and `war3xlocal.mpq` without `war3.mpq`; the table says so, whether it was meant is not known. The Diablo values (`DiabloCD`, `DiabloSpawn`) are read under the key `Archives`.
- **`pr.cpp`:** `SFileAuthenticateArchive`'s own return value is not checked; a failed call leaves the result as it was (uninitialised in the original too).
- **`process.cpp`:** the load-failure message names the `revert.lst` path even when the file was read from the disk path.
- **`progress.cpp`:** `CreateProgressWnd` returns whatever `UpdateWindow` left in eax; no caller reads it, so the original may be void.
- **`ptc.cpp`:** `PtcApplyOps` and `PtcApplyFixups` leave no meaningful value in eax and are written void.
- **`result.cpp`, `resultdlg.cpp`:** `WM_NCCALCSIZE` has its own case whose body is the default's; perhaps code compiled out. Nothing in BNUpdate reads `Optimize\SysDesc` back.
- **`srcfile.cpp`:** a name is copied before `CreateFileA` and freed after, for no visible reason. The CD-ROM search runs only when the archive's own drive is a CD-ROM drive; a missing archive on a hard disk fails at once.
- **`logfile.cpp`:** `LogCopyText` on a log that never grew copies from a NULL data pointer; Storm's `SStrCopy` rejects it and the 1-byte copy is returned unwritten. BNUpdate copies the log only after the header lines.
- **`prepatch.cpp`:** the handler names follow BNUpdate's attested `cmd` prefix; the stub has no name for them.
- **`patchreg.cpp`:** 32 zero bytes of initialised data between the `InstallPath` value name and the registry table (.data 0x41f770-0x41f790) are read by nothing; the same gap is in every stub since 2000. Not reproduced.
- **`MPQAPI.cpp`:** `attrib_flags`, `readAttributes`, `writeAttributes`, `MPQMD5` and `BLOCKENTRYFILE` are our names. `AddFile` leaves the CRC and MD5 uninitialised when the attribute flags do not ask for them; they are zeroed here, and nothing reads them unless `(attributes)` is written. `WriteAdditionalAttributes` always adds the file time; whether the source wrote it so or the compiler folded a constant is not decidable.
- **`Encrypt.cpp`:** the unit name is the 2024 one. The two +inf initialisers at 0x423360 and 0x423380 belong to an unknown unit; nothing in the Mopaq-API reads them.
- **`SIGN.CPP`:** only the calling convention differs from the 2000 copy; whether the source changed in between is not decidable.
- **Allocation tags.** The 2003 build passes MSVC raw type names (`.?AUMOVENODE@@`, `.D` for `char`) to Storm's allocator; here they are GCC's. Storm uses them only for its allocation statistics.
