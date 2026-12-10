# The patcher against the original

`run.sh` applies the shipped classic Diablo II patches (1.10 and 1.14d) to a real Diablo II 1.00
install (and runs the Lord of Destruction 1.10 patch's stub on it), and the Lord of Destruction patches
(1.10 and 1.14d) to a Lord of Destruction 1.07 install, under headless wine, once with the original patcher and once with a rebuilt one, and
compares what each run left behind: the processes started (command line, directory, environment,
exit code), the registry values the updater was started with, every dialog with its texts and the
button pressed, every file (sha256, size, time), `Patch_D2.mpq` member by member, the logs, the
uninstall data file and the registry.

The patcher is two programs. A patch executable (`D2Patch_110.exe`...) is the **Prepatch stub**
("Blizzard PrePatch v2.70", the first 0x29000 bytes) with an MPQ archive appended. The stub
authenticates its own archive, runs the archive's `prepatch.lst` (for 1.10: `extract BNUpdate.exe`,
`extract Patch.txt`, `execute BNUpdate`) and so starts **BNUpdate** ("Blizzard BNUpdate v2.72"),
which reads `patch.cmd`, `hdfiles.lst`, `patch.lst`, `delete.lst` and `revert.lst` from the same
archive and patches the install.

```sh
export PATCHER=/path/to/workdir          # outside the repo: wine prefixes and results live here
export DIABINST_DISCS=$DIABINST/disc100  # the extracted 1.00 discs (tools/DiabInst/test/README.md)
export MOEXTRACT=build-tools/tools/MoPaq2024/moextract.exe
export PATCHER_GAME107=/path/to/1.07/Game.exe
export PATCHER_LOD107=/path/to/lod-1.07-install  # optional: the LoD 1.07 fixture; without it the lod107 cases are skipped
# the noise floor: the originals on both sides (they are the --orig-* defaults, in $PATCHER_BIN)
tools/Battle.net/Patcher/test/run.sh --ours-stub $PATCHER_BIN/Prepatch-2003-classic.exe \
    --ours-stub-lod $PATCHER_BIN/Prepatch-2003-lod.exe --ours-bnupdate $PATCHER_BIN/BNUpdate-2003.exe \
    --out $PATCHER/out-noise
# the rebuild (the build paths are wherever the CMake build puts the two programs)
tools/Battle.net/Patcher/test/run.sh --ours-stub <build>/tools/Battle.net/Patcher/Prepatch.exe \
    --ours-stub-lod <build>/tools/Battle.net/Patcher/PrepatchLoD.exe \
    --ours-bnupdate <build>/tools/Battle.net/Patcher/BNUpdate.exe --out $PATCHER/out-ours
# a subset
tools/Battle.net/Patcher/test/run.sh ... --cases apply-110,prepatch-unpack
```

Inputs: `PATCHER_INPUTS` (default `$PATCHER/../scratch`) holds `D2Patch_110.mpq`,
`D2Patch_114d.mpq`, `LODPatch_110.mpq` and (for the lod107 cases) `LODPatch_114d.mpq`, the archives
carved from the patch executables at 0x29000 (to the end of the file); `PATCHER_BIN` (default `$PATCHER/../bin`) the original `Prepatch-2003-classic.exe` (the
first 0x29000 bytes of `D2Patch_114d.exe`), `Prepatch-2003-lod.exe` (the same of `LODPatch_114d.exe`;
`LODPatch_110.exe` has the same stub without the Authenticode directory) and `BNUpdate-2003.exe`;
`PATCHER_GAME107` a 1.07 `Game.exe` (file version 1.0.7.0) for the wrong-version cases;
`PATCHER_LOD107` the Lord of Destruction 1.07 fixture (below). No game file is in the repository. No network
is used and no CD key: the 1.00 install takes the fake key the DiabInst harness uses.

Each case takes 10 to 35 s per side; all seventeen cases on both sides take about 10 minutes, plus
about a minute once for the template, the base prefix and the 1.00 install.

|File|What it does|
|-|-|
|`run.sh`|builds the driver; makes the template prefix, the base prefix and the 1.00 install (each once); makes the test archives and extracts their control files; runs both sides; compares|
|`install100.ts`|the 1.00 install: the retail `INSTALL.EXE` driven through a Multiplayer install with the DiabInst harness's driver, step file and test `SETUP.MPQ`|
|`archives.ts`|the cases' archives: the two shipped ones and four edits of 1.10 (below)|
|`run.ts`|one side: per case a fresh clone of the 1.00 install, the runs, the capture|
|`cases.ts`|the cases, the driver rules every run gets, and the launch contract the `-bnupdate` cases recreate|
|`drive.c`|the driver (`i686-w64-mingw32-gcc`, runs in the same prefix): starts the program under test, records every process, window and dialog, answers the dialogs, snapshots the registry the updater starts with, terminates the game the updater starts at the end|
|`capture.ts`|the file and registry tables, each a diff against the 1.00 install|
|`mpq.ts`|MPQ tables and edits: the member table of `Patch_D2.mpq`, finding an archive after a stub, replacing or deleting a member|
|`compare.ts`|diffs two sides, writes `report.tsv`, and exits 1 on any difference that `known.tsv` does not explain|
|`known.tsv`|expected differences, with their causes|

## The 1.00 install

The patches are catch-all patches from the retail base: `patch.cmd` of both 1.10 and 1.14d accepts
any classic `Game.exe` below its own version except 1.07 (`FileVersionNotEqualTo 1.0.7.0`, mask
`ffff.ffff.ffff.0`, which is LoD's), and `ProductVersionLessThan 0.0.0.256`. What a patch needs from
the install, and where it gets it:

- `InstallPath` under `HKCU` and `HKLM\SOFTWARE\Blizzard Entertainment\Diablo II` (the 32-bit view,
  `Wow6432Node` in wine's `system.reg`): the stub reads it to know where to extract BNUpdate and
  where `Patch_D2.mpq` goes (`$(InstallPath)` in the control files)
- `Game.exe` and the other loose files `hdfiles.lst` names: each member is a binary delta against
  the 1.00 file (the member header carries the source CRC32 and size) or a full replacement
- `d2data.mpq` and `d2sfx.mpq`: the sources of the `patch.lst` deltas that go into `Patch_D2.mpq`
  (the stub passes them to BNUpdate as `SrcData`)
- `Diablo II.exe`: `SetLauncher`, started when the patch is done
- `$(WinDir)\DIIUnin.dat`, the installer's uninstall list: the 1.10 patch appends to it
  (`SetUninstall $(WinDir)\DIIUnin.dat`). 1.14d's `patch.cmd` names `$(InstallPath)\DIIUnin.dat`,
  which a 1.00 install does not have: BNUpdate logs `WARNING: can't open uninstall list file` and
  ends "succeeded with warnings". That is the original's behaviour, recorded like any other.

So the install is made by the real installer once, not assembled: `install100.ts` runs the retail
1.00 `INSTALL.EXE` from the extracted discs (read only, cloned) in a clone of the base prefix, the
way `tools/DiabInst/test` does (its driver, its `multi` step file, its test `SETUP.MPQ` with the
CD-key prompt replaced by `TESTNAME`/`AAAAAAAAAAAAAAAA`). Multiplayer size: `C:\D2Install` with
`d2data.mpq`, `d2char.mpq`, `d2sfx.mpq`, `d2speech.mpq`, the 1.00 DLLs, `Game.exe` (309379 bytes,
identical to `d2-patch-extract/1.00-classic-base/pe-files/Game.exe`), `Diablo II.exe`,
`D2VidTst.exe`; `C:\windows\DIIUnin.exe/.pif/.dat`; the `Blizzard Entertainment\Diablo II` and
`Uninstall\Diablo II` keys in HKLM and HKCU; `Battle.net\Configuration` "Server List". There is no
`patch_d2.mpq` in a 1.00 install (`DeleteFile "$(InstallPath)\patch_d2.mpq"` in `patch.cmd` finds
nothing). The result is kept as `$PATCHER/wineprefix-p-d2100` with the discs and `D:` removed again,
and every case starts from an APFS clone of it.

## The Lord of Destruction 1.07 install

The lod107 cases start from a Lord of Destruction 1.07 install that is assembled, not installed. The
fixture is a directory outside the repository, named by `PATCHER_LOD107`: `files/` (what goes under
`C:\`), `registry.tsv` (key, value, type, data, why) and `MANIFEST.tsv` (path, size, sha256,
source). `run.sh` builds `$PATCHER/wineprefix-p-lod107` from it once (again when the manifest
changes): a clone of the base prefix, the files copied in with their times, each registry value set
with `reg add ... /reg:32` (the 32-bit view, `Wow6432Node`), every file checked against the
manifest. With `PATCHER_LOD107` unset, or without a `MANIFEST.tsv` there, the prefix is removed and
`run.ts` skips every lod107 case with `skipped: no lod107 fixture`.

What the fixture must hold is what a LoD patch reads, from the stub, BNUpdate and the two patches'
control files:

|What|Why|
|-|-|
|`HKLM\Software\Blizzard Entertainment\Diablo II` `InstallPath` = `C:\D2Install`|the stub's `GetGameInstallPath` (`0x4023e0`, machine hive first) and BNUpdate's `BuildDiablo2List` (`0x405200`)|
|`d2exp.mpq`|`prepatch.lst`: `mustexist d2exp.mpq`; the first source archive (`SrcData`)|
|`d2char.mpq` with the 1.07 binaries as root members|the second source archive. Every binary is in `revert.lst`, so BNUpdate takes each delta's source from the source archives (`ProcessPatchLine`). A real install has them there because the installer's `do_files_backup.ins` copies them in; without them the 1.10 patch fails with `ERROR: unable to load file 'Bnclient.dll' from archive`. 1.14d ships every binary whole|
|the 25 binaries of `hdfiles.lst` (1.07)|the files patched; `Game.exe` for `FileVersionLessThan`, `Diablo II.exe` for `SetLauncher`|

Not in it: the other archives, `C:\windows\DIIUnin.dat` and the rest of the uninstall data, the
shortcuts, the HKCU values, the CD key. Only `SetUninstall $(WinDir)\DIIUnin.dat` would use any of
it: BNUpdate logs `WARNING: can't open uninstall list file` and ends "succeeded with warnings".

## The launch contract

Recorded from the original stub (case `prepatch-unpack`, where the driver terminates BNUpdate the
moment it is noted, and in every end-to-end run by the `regsnap` rule):

- The stub extracts `BNUpdate.exe` and `Patch.txt` into `$(InstallPath)` (`C:\D2Install`) and writes
  `prepatch.log` next to itself (`C:\patch\prepatch.log`, the module's directory, not the current one).
- It writes `HKCU\Software\Battle.net\Patch`:
  `Patches` REG_MULTI_SZ `C:\patch\D2Patch_110.exe` (the patch executable itself is the archive),
  `SrcData` REG_SZ `C:\D2Install\d2data.mpq;C:\D2Install\d2sfx.mpq`,
  `DstData` REG_SZ `C:\D2Install\Patch_D2.mpq`, `Launcher` REG_SZ `C:\D2Install\Diablo II.exe`,
  `KeepFiles` REG_DWORD 1 (BNUpdate leaves `BNUpdate.exe` and `Patch.txt` in the install).
  BNUpdate reads these (`0x402f50`, `0x403180`) and deletes the key when it is done: after a
  finished run it is gone, after `prepatch-unpack` it is still there.
- It starts BNUpdate with `CreateProcessA(NULL, "C:\D2Install\BNUpdate", NULL, NULL, FALSE,
  NORMAL_PRIORITY_CLASS, NULL, "C:\D2Install", ...)` (`0x4020b0`: the `execute` argument appended to
  the install path, no `.exe`, no arguments, the same environment), waits up to 2 s on it
  (`WaitForSingleObject(..., 2000)`), and exits 0. The stub passes BNUpdate no arguments (its
  `-q -l -p -s -d -r` switches go unused); BNUpdate reads its job from
  `HKCU\Software\Battle.net\Patch`.
- When BNUpdate is done (the result dialog's OK) it starts `"C:\D2Install\Diablo II.exe"` in
  `C:\D2Install\` and exits 0. The driver records that process and terminates it.

The `-bnupdate` cases recreate exactly this without the stub: `BNUpdate.exe` (the side's) and the
archive's `Patch.txt` in `C:\D2Install`, the patch executable (original stub + archive) in
`C:\patch`, the five registry values (`cases.ts`, `launchValues`), then the driver starts
`C:\D2Install\BNUpdate` in `C:\D2Install` the way the stub does. So a rebuilt BNUpdate is compared
on its own, while the end-to-end cases (whose BNUpdate is always the archive's original, because
replacing it would break the archive's signature) compare the stub.

## The stub and the archive

The original stub is exactly the PE image (its last section, `.rsrc`, ends at 0x29000); the archive
is the overlay. Storm looks for the MPQ header at every 512-byte boundary of the file, and the weak
signature (`(signature)`, checked with the 512-bit key in the stub's `BLIZZARDKEY` resource) covers
the archive from its header to its end, not the stub. Measured with the original stub:

- 512 zero bytes between stub and archive (`stub-pad200`): found, authenticated, the patch applies.
- 256 zero bytes (`stub-unaligned`): `ERROR: unable to open patch archive '...'`,
  `STORM_ERROR_NOT_ARCHIVE`, the error dialog, exit 1.

So `run.ts` builds each side's patch executable as the side's stub, zeros up to the next multiple of
512, then the archive, and a rebuilt stub of any size works unchanged. The archive cannot be edited:
`corrupt-flip` (one byte) and `corrupt-nosig` (the `(signature)` entry deleted) are both refused
with `ERROR: unable to authenticate archive` - an unsigned archive is refused too, so a stand-in
BNUpdate inside the archive is impossible without re-signing, and the launch is captured from
outside instead (the driver reads the new process's PEB).

## Cases

|Case|What|Original result|
|-|-|-|
|`apply-110`|1.10 on the 1.00 install, end to end|"The update has completed successfully.", the game started; 22 loose files patched or replaced, `D2game.dll` replaced by `D2Game.dll`, `Patch_D2.mpq` with 1140 members, `DIIUnin.dat` extended|
|`apply-110-bnupdate`|the same through the side's BNUpdate alone|the same|
|`apply-114d`|1.14d on the 1.00 install, end to end|success with the uninstall-list warning; `Game.exe` 3614696 bytes, 19 DLLs, `D2VidTst.exe` and `License.txt` deleted, `BlizzardError.exe` and `SystemSurvey.exe` added, `Patch_D2.mpq` with 1146 members|
|`apply-114d-bnupdate`|the same through the side's BNUpdate alone|the same|
|`twice-110`|1.10, then 1.10 again|second run: "This patch does not need to be applied to the game. The version of the game you have installed is more up to date than this patch." with `C:\D2Install\Game.exe` `1.0.10.39`; log `NOTE: patch not required ...`, `RESULT: Patch failed`|
|`twice-110-bnupdate`|the second run through the side's BNUpdate alone|the same|
|`game107-110`|`Game.exe` replaced by a 1.07 one|"This patch cannot be applied because it is for a different version of the game." `1.0.7.0`; `RESULT: Patch failed`; nothing patched|
|`game107-110-bnupdate`|the same, BNUpdate alone|the same|
|`corrupt-flip`|one byte of `patch.cmd`'s stored data flipped|stub: `ERROR: unable to authenticate archive`, error dialog, exit 1, nothing extracted|
|`corrupt-flip-bnupdate`|that archive given to BNUpdate alone|"Patching cannot be completed because the patch archive is corrupt.", then the error summary dialog; `ERROR: unable to authenticate archive 'C:\patch\D2Patch_110.exe'`|
|`corrupt-nosig`|the `(signature)` entry deleted|as `corrupt-flip`|
|`corrupt-nosig-bnupdate`|the unsigned archive to BNUpdate alone|as `corrupt-flip-bnupdate`|
|`prepatch-unpack`|the stub alone: BNUpdate terminated on sight|`BNUpdate.exe`, `Patch.txt`, `prepatch.log`, the `Battle.net\Patch` key; the stub exits 0|
|`stub-pad200`|archive 512 bytes further on|as `apply-110`|
|`stub-unaligned`|archive 256 bytes further on|`STORM_ERROR_NOT_ARCHIVE`, exit 1|
|`lod-mustexist-110`|the Lord of Destruction 1.10 patch (`LODPatch_110.exe`, the LoD stub) on the classic install|its `prepatch.lst` starts `mustexist d2exp.mpq`: `ERROR: 'C:\D2Install\d2exp.mpq' does not exist`, the failure dialog, exit 1; the log names `Diablo II Expansion`|
|`lod-apply-110`|the LoD 1.10 patch on the LoD 1.07 install, end to end (LoD stub, the archive's BNUpdate)|"The update has completed successfully." (the log: succeeded with the uninstall-list warning); the game started; the 1.07 binaries patched to the held 1.10 files (`D2Sound.dll` renamed `D2sound.dll`), `Patch_D2.mpq` made|
|`lod-apply-110-bnupdate`|the same through the side's BNUpdate alone, with the LoD stub's launch values|the same|
|`lod-twice-110`, `-bnupdate`|LoD 1.10 twice|second run: "more up to date", `Game.exe` `1.0.10.39`, `RESULT: Patch failed`|
|`lod-apply-114d`|the LoD 1.14d patch on the LoD 1.07 install, end to end|success with the uninstall-list warning; the loose DLLs deleted (`delete.lst`; the stub's own `delete` lines run first and warn about `D2CMPd.dll`, which no install has); `Game.exe` 1.14.3.71, `BlizzardError.exe`, `SystemSurvey.exe`|
|`lod-apply-114d-bnupdate`|the same through the side's BNUpdate alone|the same, without the stub's warning|
|`lod-twice-114d`, `-bnupdate`|LoD 1.14d twice|second run: "more up to date", `1.14.3.71`|
|`lod-110-114d`|LoD 1.10, then LoD 1.14d|both succeed; the result matches `lod-apply-114d`'s held-file comparison|
|`lod-classic110`, `-bnupdate`|the classic 1.10 patch on the LoD 1.07 install|"This patch cannot be applied because it is for a different version of the game." `1.0.7.0`|
|`lod-unpack-110`|the same with an empty `d2exp.mpq` in the install, BNUpdate terminated on sight|as `prepatch-unpack`, with `Patches` = `C:\patch\LODPatch_110.exe` and `SrcData` = `C:\D2Install\d2exp.mpq;C:\D2Install\d2char.mpq`|

BNUpdate exits 0 in every case, success or failure; the stub exits 1 on failure. The result is in
the dialogs and the log.

## What is captured (per case, per side: `out/<side>/<case>/`)

|File|Content|
|-|-|
|`run.json`|per run: kind, archive, the driver's exit code, whether the prefix settled; sha256 of the stub and BNUpdate under test|
|`transcript-<n>.txt`|the driver's record of run n: each process (`#1`, `#2`... in order) with its parent, command line, directory, image path and full environment; the `HKCU\Software\Battle.net\Patch` values when BNUpdate starts; every window (class, title) and dialog (each control's id, class, text; long texts as head + length + FNV-1a) and the button pressed; kills; exit codes|
|`files.tsv`|every file and directory added, changed or deleted under `C:\` (the harness's `C:\h` excluded): size, time (`<run>` when written during the run, else exact: BNUpdate stamps patched files with the FILETIME in the member header), read-only bit, sha256. This covers the install, `C:\patch`, `C:\windows\DIIUnin.dat` and the temp directory|
|`registry.tsv`|every key and value added, changed or deleted in HKLM (both views) and HKCU, from wine's `system.reg`/`user.reg`. Left out: what wine writes about the host on every start (`HKLM\System`, `HKLM\Hardware`, `MMDevices`, `HKCU\Software\Wine\Drivers`, the font cache)|
|`patch_d2-members.tsv`|`Patch_D2.mpq` per hash entry: name (from the archives' `patch.lst`) or hash pair, locale, flags, sizes, offset, sha256 of the stored bytes; the header in the first line|
|`patch_d2-extract.tsv`|every member extracted with the repo's `moextract.exe` and hashed|
|`files/`|copies of the changed files up to 256 KB (`bnupdate.log`, `prepatch.log`, `Patch.txt`, `DIIUnin.dat`...)|

## Isolation

- Own prefixes under `$PATCHER`: the template `wineprefix` (made by `wineboot` with
  `Graphics=null` and `Audio=""`), `wineprefix-p-base` (the template made safe: no `z:` drive, the
  shell folders the template links into the owner's home become plain folders, `D:` a CD-ROM),
  `wineprefix-p-d2100` (the 1.00 install), and `wineprefix-p-run`, cloned (`cp -c`) from the
  install before every case and deleted at the end. Both sides use the same `wineprefix-p-run`
  path one after the other, so wine's own environment variables (`WINEPREFIX`, `WINECONFIGDIR`...)
  are the same on both. Only `WINEPREFIX=<that prefix> wineserver -k` is ever used.
- Wine gets a clean environment (`env -i`): `PATH` (wine's directory, `/usr/bin`, `/bin`), `HOME`,
  `USER`, `LANG=en_US.UTF-8`, `WINEDEBUG=-all`, `WINEDLLOVERRIDES` disabling winemenubuilder,
  winebrowser, mscoree and mshtml. The programs' environment blocks are compared in full, so
  nothing of the caller's environment may reach them, and the locale fixes wine's
  `Control Panel\International`.
- Hard limits: 900 s per run (`CASE_TIMEOUT`), the driver's own 600 s, `wineserver -w` limited to
  120 s, `moextract` 600 s.

## The noise floor (original against original, 2026-12-10)

All 28 cases with the LoD 1.07 fixture, the originals on both sides: 20,027 comparisons, 19,970 SAME, 57 MASKED, 0 differences. Two earlier runs of the eleven lod107 cases each had one transcript difference, the parameters of the game process the updater starts read while wine was still replacing them ("parameters unreadable", "environment unreadable"); the driver now holds a new process suspended while it reads them, and the run above is after that change. The rebuild against the originals, all 28 cases: 20,027 comparisons, 19,938 SAME, 60 MASKED, 29 DIFF, every one of them `known.tsv`'s `input` (the side's patch executable or `BNUpdate.exe`).

The two `lod-*` cases, measured once with the original stubs on both sides: 35 comparisons, 34 SAME, 1 MASKED, 0 differences; the classic stub in place of the LoD one is caught (the log's product name, `SrcData`, the error dialog's log text). The fifteen classic cases: 16395 comparisons per run. Three full runs (each the originals on both sides): 16371, 16372 and 16372 SAME, the rest MASKED, 0 differences; the three runs' original sides against each other (run 2 against run 3): 0 differences. A sensitivity run with the 1.10 beta BNUpdate (v2.70) and the other 2003 Prepatch build as "ours" is caught: the window titles, the log headers, the registry snapshot and the patch executable differ (`$PATCHER/noise-floor.txt`). Everything not listed
below is byte-identical between two runs: every patched file and its time stamp, `Patch_D2.mpq` as a
whole and member by member, `DIIUnin.dat`, `Patch.txt`, the registry, the exit codes, the dialogs,
the command lines and environments.

|What|Why it differs between two runs|Mask|
|-|-|-|
|`bnupdate.log`, `prepatch.log` line 4/2|`Log created at  7:42 am on 12/10/2026`|that line, only in exactly that format|
|the log text in the error dialogs' edit box|the same line|the driver replaces it with `<time>` before hashing|
|transcript event order|the stub waits up to 2 s for BNUpdate, then exits, while BNUpdate opens its windows: which the driver notices first varies|events compared per process, each process's in order|
|a process's directory|wine stores the start directory as given and adds the final `\` while the process starts; the driver may read it before or after|the final `\`|
|the updater's main and progress windows|their controls are created and shown as the copy runs|recorded by class and title only|

`known.tsv` lists two expected differences, both the programs under test themselves: `C:\patch\D2Patch_*.exe` (the side's stub + the archive) and `C:\D2Install\BNUpdate.exe` in the `-bnupdate` cases.

Two runs must not share an out directory, and two `run.sh` must not run at the same time: both use
`wineprefix-p-run`.

## Requirements

wine 11 (`wine`, `wineserver`, `wineboot`), Node 22.18+, `i686-w64-mingw32-gcc`, the extracted 1.00
discs, the two carved archives, the repo's `moextract.exe`, a 1.07 `Game.exe`. Disk: the 1.00
install is about 750 MB, once; each case's clone costs almost nothing on APFS.
