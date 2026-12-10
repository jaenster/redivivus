# INSTALL.EXE against the original

`run.sh` runs the Diablo II 1.00 retail disc installer (`INSTALL.EXE`, DiabInst) and a rebuilt one
through the same install paths under headless wine. It then compares what each left behind: the
dialogs, the exit codes, every file (sha256), every registry key and value, the shortcuts,
`d2sfx.mpq` member by member, and what the uninstaller leaves afterwards.

```sh
export DIABINST=/path/to/workdir          # outside the repo: wine prefixes and discs live here
export MOEXTRACT=build-tools/tools/MoPaq2024/moextract.exe
# the noise floor: the original against itself
tools/DiabInst/test/run.sh --orig $DIABINST/disc100/disc-install/INSTALL.EXE \
    --ours $DIABINST/disc100/disc-install/INSTALL.EXE --out $DIABINST/out-noise
# the rebuild (and the rebuilt uninstaller for the cross-check on the original side)
tools/DiabInst/test/run.sh --orig $DIABINST/disc100/disc-install/INSTALL.EXE \
    --ours build-tools/tools/DiabInst/INSTALL.exe \
    --unin-orig build-tools/tools/DiabInst/DIIUnin.exe --out $DIABINST/out-ours
# a subset
tools/DiabInst/test/run.sh ... --cases cdkey-dialog,single-nodesk
```

`DIABINST_DISCS` (default `$DIABINST/disc100`) holds the extracted discs, `WINE_TEMPLATE` (default
`$DIABINST/wineprefix`) the wine prefix the base is cloned from; it must use the null graphics
driver (`HKCU\Software\Wine\Drivers` `Graphics=null`).

Each case takes about 20 s per side. All five cases on both sides take about 4 minutes.

|File|What it does|
|-|-|
|`run.sh`|builds the driver, makes the base prefix (once), makes the test `SETUP.MPQ`, runs both sides, compares|
|`run.ts`|one side: for each case, a fresh prefix and discs, the installer and the driver, disc changes, capture, the uninstall cross-check|
|`cases.ts`|the cases as driver step files|
|`drive.c`|the driver (`i686-w64-mingw32-gcc`, runs in the same prefix): window and dialog automation, and the transcript|
|`capture.ts`|the file, registry and shell-link tables, each a diff against the base prefix|
|`mpq.ts`, `mpq-patch.ts`|MPQ tables. The member table for `d2sfx.mpq`, and the one-member replacement that makes the test `SETUP.MPQ`|
|`compare.ts`|diffs two sides, writes `report.tsv`, and exits 1 on any difference that `known.tsv` does not explain|
|`known.tsv`|expected differences, with their causes. It is empty: the original's noise floor is fully masked (below)|

## Cases

|Case|Disc|What|
|-|-|-|
|`cdkey-dialog`|retail|Install, Single Player, Agree, then the CD-key dialog with fake input: an empty name gives "Invalid Name", a 4-character key gives "too short", and the 16-character key `AAAAAAAAAAAAAAAA` gives "invalid CD-Key". Then Cancel, Finished, Exit. Nothing is installed|
|`single-nodesk`|test|Single Player install into `C:\D2Install`, no desktop shortcut, then uninstall|
|`single-desk`|test|the same with the desktop shortcut|
|`multi`|test|Multiplayer: `d2char.mpq` from the Play disc, two disc changes|
|`full`|test|Full: Play and Cinematics discs (`d2video.mpq`), three disc changes, with the desktop shortcut|

Every install case runs the same sequence. The size screen (hotkeys `i`, then `s`/`m`/`u`), the
licence (Agree), the directory (`C:\D2Install`), the desktop question, and the copy. Then the video
test, which is `D2VidTst.exe` started by the installer, a separate process (Cancel). Then the ReadMe
question, always No: Yes would start a browser. Then Exit (`x`). The installer has no quiet or
scripted mode: the only command-line form is `<cd>"path"` (`../README.md`).

## Isolation

- One prefix per side, `$DIABINST/wineprefix-h-orig` and `-h-ours`, cloned (`cp -c`, APFS clones,
  instant) from `$DIABINST/wineprefix-h-base` before every case, and deleted afterwards. Only
  `WINEPREFIX=<that prefix> wineserver -k` is ever used.
- The base is made once from the template prefix, which has `Graphics=null`, so no window ever
  shows. It has no `z:` drive. The shell folders that the template links into the user's home
  (`Desktop`, `Documents`...) become plain folders, because the desktop-shortcut case writes
  `Desktop\Diablo II.lnk`. Audio is off (`Drivers\Audio=""`): the installer plays `.wav` files.
  `WINEDLLOVERRIDES` disables winemenubuilder (no macOS menu entries from the `.lnk` files) and
  winebrowser.
- `WINEDEBUG=-all`. Hard limits: 900 s per case (`CASE_TIMEOUT`), 60 s for the installer to end
  after the driver finishes (10 s after the driver gives up), 300 s for the uninstaller, and
  `wineserver -w` limited to 120 s.

## The discs

The discs are extracted once into `$DIABINST_DISCS/disc-install`, `disc-play` and
`disc-cinematics`, from the three ISOs of the Windows 1.00 retail set
(`bsdtar` for Install and Cinematics, `7z` for the hybrid Mac/PC Play disc) and made read-only.
A copy of the Install disc without `SUPPORT\` is not enough: the installer then asks for the Install
disc for each support file. Per case, each prefix gets clones under `discs/`. `D:` is a symlink to
one of them, of type `cdrom` (`HKLM\Software\Wine\Drives`), and has a `.windows-label` (INSTALL,
PLAYDISC, CINEMATICS). The side's `INSTALL.EXE` is put in the Install disc's root, which makes it
the CD root. `run.sh` also needs `InstFirst.ins` extracted from the Install disc's `SETUP.MPQ` into
`$DIABINST_DISCS/setupmpq/SetupDat/` (`moextract`) to make the test archive.

The installer never reads a volume label. `volume Install_260` in a
FileBlock only means: when the file does not open, show "Insert Disc" with the disc named by the
part before `_`. For that dialog the driver writes `C:\h\swap.req` (install/play/cinematics).
`run.ts` points `D:` at that disc and deletes the request, and the driver presses OK. The order of
the changes is recorded (`run.json` `swaps`) and compared.

## The CD key

The CD-key dialog (1303) validates its input. `0x414430` checks the name: it must be non-empty (604), shorter than 32 characters
(605, although the text says 127), and contain no `"` (606). `0x4144d0` checks the key: exactly 16
characters (602), a character-class check (`0x4146a0`), the 16-character checksum (601), and the
decoded product code, which must be 6 or 7 (607). So no obviously fake key gets past it. The
harness does not generate keys, does not patch the check, and does not use real keys.

Instead, the scripts are data:

- The `cdkey-dialog` case runs the shipped disc. It records the three rejections with fake input
  and cancels.
- The install cases run a test disc. Its `SETUP.MPQ` is the shipped one with one member replaced:
  `SetupDat\instfirst.ins` has `Prompt CDKey DiabloIICDName DiabloIICDKey;` replaced by
  `String DiabloIICDName = "TESTNAME"; String DiabloIICDKey = "AAAAAAAAAAAAAAAA";`. Every other byte
  of the archive is the shipped one. `mpq-patch.ts` appends the new script stored plain and points
  the member's block entry at it. The hash table is unchanged; the old bytes stay as dead space.
  mopaq cannot do this, because it stores added names with `/`, which hash to another slot.
- The installer does not authenticate `SETUP.MPQ`. It opens it with `SFileOpenArchive(path, 0, 0)`
  . The only `(signature)` use is in the MPQ-writing code (`0x41c260`, used when the
  installer closes the `d2sfx.mpq` it creates), and the patched archive is accepted.
- Both sides run from the same test disc, so `EncryptKey` and `creatempq` still run, on the fake
  values (`data\global\sfx\cursor\wavindx.wav` and `curindx.wav` in `d2sfx.mpq`).

## What is captured (per case, per side: `out/<side>/<case>/`)

|File|Content|
|-|-|
|`run.json`|installer, driver and uninstaller exit codes, disc changes, timeout flag, sha256 of the exe under test|
|`transcript.txt`|every step and every dialog the driver saw: title, and each control's id, class and text (long texts as head + length + FNV-1a)|
|`install/files.tsv`|every file and directory added, changed or deleted under `C:\` (the harness's `C:\h` excluded): size, time (`<run>` when written during the run, else exact), read-only bit, sha256. This covers the install tree, `C:\windows\DIIUnin.exe/.pif/.dat`, the Start Menu and Desktop `.lnk` files, and any `wininit.ini`|
|`install/registry.tsv`|every key and value added, changed or deleted in HKLM (both views: `Wow6432Node` is the 32-bit one) and HKCU, read from wine's `system.reg`/`user.reg` against the base. This includes `Blizzard Entertainment`, `Battle.net`, both `Uninstall\Diablo II` keys and `RunOnce`. Left out: what wine writes about the host on every start (`HKLM\System`, `HKLM\Hardware`, `MMDevices`, `HKCU\Software\Wine\Drivers`)|
|`install/links.tsv`|each changed `.lnk` parsed: flags, show command, hotkey, icon, local base path, working dir, arguments, icon location|
|`install/d2sfx-members.tsv`|`d2sfx.mpq` per hash entry: name (when known) or hash pair, locale, flags, sizes, offset, sha256 of the stored bytes; header in the first line|
|`install/d2sfx-extract.tsv`|the members the installer adds, extracted with the repo's `moextract.exe` and hashed|
|`install/files/`|copies of the changed files up to 128 KB (`DIIUnin.dat`, `Install.log`, `.lnk`, `.pif`...)|
|`uninstall/`|the same three tables after `C:\windows\DIIUnin.exe -q C:\windows\DIIUnin.dat`, which is the installed original, or `--unin-orig`/`--unin-ours` copied over it|

## The noise floor (original against original, 2026-12-10)

Five cases, 1096 comparisons, 1064 byte-identical, 32 identical after these masks, 0 other
differences:

|What|Why it differs between two runs|Mask|
|-|-|-|
|`Install.log` line 1|`Log created MM-DD-YYYY at hh:mm(am/pm).`|the time|
|`.lnk` files|wine's `IShellLink::Save` stores the target's file times in the ID list|the ID list bytes. `links.tsv` still compares its size and every string field|
|`D2Debug.txt`|written by `D2VidTst.exe`, not by the installer: date, time and measured CPU MHz|those|
|transcript|the copy dialog's current-file line, and the order in which concurrent dialogs are noticed (the copy thread against an Insert Disc prompt, the video test process against the ReadMe question)|`<progress>`. Steps are compared in order, dialogs as a set. Insert Disc prompts are compared through the `swap` steps only: wine can reuse the previous prompt's window handle, and the driver then does not note the new one|

Everything else is identical between two runs: `d2sfx.mpq` byte for byte (no timestamps in it),
`DIIUnin.dat` byte for byte, all registry values, every installed file, the exit codes and the disc
changes. Installed files are written read-write, with the time of the run.

A run of the original installer on both sides, with the original `DIIUnin.exe` on one and the
rebuilt `build/tools/DiabInst/DIIUnin.exe` on the other (single-nodesk, single-desk, full). The
two leave the same state: 818 comparisons, 0 differences. Both remove every installed file and
key. Both keep the `Battle.net\Configuration` "Server List" values (HKLM and HKCU), which the
uninstaller does not undo. Both delete the user's (empty) `Desktop` folder after the desktop
shortcut case, because `DIIUnin.dat` records `C:\users\<u>\Desktop` as a directory to remove.

## The rebuild (2026-12-10)

The original against the rebuilt `INSTALL.exe` of `diabinst`, all five cases, with the cross uninstall. The original
install is undone by the rebuilt `DIIUnin.exe` (`--unin-orig`), and the rebuilt install by the
original `DIIUnin.exe` that it installed itself. Result, in each of two runs: 1096 comparisons, 1063 or 1064
identical, the rest identical after the noise-floor masks, 0 differences. That includes `DIIUnin.dat`, `d2sfx.mpq`
(the whole file and every member), every installed file, the registry, the links, the dialog
transcripts, the exit codes, the disc changes, and the state after the uninstall.

Two runs must not share an out directory, and two `run.sh` must not run at the same time: the
side prefixes are named `orig` and `ours`.

## Requirements

wine 11 (`wine`, `wineserver`), Node 22.18+, `i686-w64-mingw32-gcc`, the extracted discs, and the
repo's `moextract.exe`. Disk: each case clones about 1.6 GB of discs and a 300 MB prefix, which
costs almost nothing on APFS. The installed tree (up to 1.5 GB) is real data and is deleted after
the case.
