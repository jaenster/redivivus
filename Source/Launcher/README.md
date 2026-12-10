# Launcher

`Diablo II.exe`, the program the Start menu and the installer's shortcut run. It starts
`Game.exe` with its own arguments and waits. When `Game.exe` signals that it got going, the
launcher quits and leaves the game running. When `Game.exe` ends first, the launcher reads its
exit code, shows a "CD-ROM drive error." message and offers Retry and Cancel. It has no window,
no registry access, no file access of its own and nothing about Battle.net or the video test.

Reconstructed by hand from the LoD 1.07 enUS build (2001-05-01). That build is the one every
later enUS release ships: the 1.13c folder and the 1.14b installer's data block carry the same
bytes, the latter with an Authenticode signature added. No patch replaced it. Its code is the
same compile as the classic 1.00 build's; only the resources changed.

Opt-in: `-DREDIVIVUS_LAUNCHER=ON` builds `Diablo II.exe` (target `launcher`). It links nothing
of the tree, only the C runtime, kernel32 and user32. The folder is filtered out of the game
sources, the Lua generator's scans and the modern Mac and Linux header globs, and the VC8 oracle
lists it in `NOT_GAME`.

## Builds

Every copy found was hashed and grouped. The `.text` section splits them into five compiles. A
and E have the same `WinMain` and differ only in the C runtime.

|Code|Builds (PE date)|Compile|What differs from A|
|-|-|-|-|
|A|classic 1.00 enUS (2000-05-06), LoD 1.07 beta (2001-04-23), **LoD 1.07 enUS (2001-05-01, canonical)**, LoD 1.07 JP (2001-05-22), LoD CHT (2001-05-29)|optimised, VC6 static CRT|-|
|B|classic 1.00 DE, FR, ES, IT, PL (2000-05-19 to 06-16), LoD 1.07 FR (2001-05-15) and PL (2001-05-18)|unoptimised, string functions called, not inlined|nothing in behaviour. A counter at `[ebp-4]` counts the loop's passes and is never read|
|C|classic KR 1.03 (2000-06-09), JP (2000-09-15), CHT (2000-09-25)|as B|**at most three launch attempts.** The loop's fourth pass returns at once, silently, with the last result|
|D|LoD 1.07 DE (2001-05-14), IT (2001-05-15)|unoptimised with inlined string functions; a newer VC6 CRT|nothing in behaviour|
|E|LoD 1.07 ES (2001-05-15)|`WinMain` byte for byte as A; the newer CRT of D|nothing in behaviour|

The newer CRT of D and E adds `GetVersionExA` and `GetEnvironmentVariableA` to the imports.
Both are only its heap selection (`__MSVCRT_HEAP_SELECT`), nothing of the launcher's.

Between the enUS builds:

- 1.00 to the LoD 1.07 beta: the strings say "Expansion Disc" where they said "Play Disc";
  FileVersion string "1, 0, 0, 2" (the binary FILEVERSION stays 1,0,0,1); a new 32x32 icon. The
  beta has no 16x16 icon.
- The LoD 1.07 beta to the 1.07 release: the 16x16 icon is back. The code and the strings are
  the same.
- The import hints differ between all three (another SDK import library). The code does not.

The full survey, one row per file with hashes, sizes, dates, versions, signatures and resource
languages, is kept outside the repo, in `d2-surveys/launcher/builds.tsv`.

## What it does

`WinMain`, step by step:

1. `CreateEventA(NULL, FALSE, FALSE, "DIABLO_II_OK")`. When `GetLastError()` is
   `ERROR_ALREADY_EXISTS`, another launcher is waiting. The launcher then closes its handle
   and returns 0 without starting anything. The installer and the uninstaller
   (`tools/DiabInst`) probe the same event to tell whether the game is running.
2. Loads string 1 (`Game.exe`) and string 7 (`Diablo II.exe`).
3. Builds the command line. `GetCommandLineA()` is copied when it contains a `"`. Otherwise
   the buffer ends up as a lone `"` (see the bugs below). The new line is that buffer up to the
   first occurrence of `Diablo II.exe` (case-sensitive), then `Game.exe`, then `" `, then the
   command tail the CRT passed as `lpCmdLine`. From
   `"C:\Diablo II\Diablo II.exe" -w` that gives `"C:\Diablo II\Game.exe" -w`.
4. `CreateProcessA(NULL, line, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)`. Handles are
   inherited, the environment and the working directory are the launcher's. When it fails:
   a message box with string 9 ("unable to find Game.exe") and caption string 2, Retry/Cancel.
   Cancel returns the `CreateProcessA` error code; Retry starts again at step 2.
5. `WaitForMultipleObjects` on the process and the event, no timeout. `Game.exe` opens
   `DIABLO_II_OK` and sets it early in `PreInitApplication` (`Source/Game/Main.cpp`). When the
   event wins, the launcher returns 1.
6. When the process ends first: `GetExitCodeProcess`, and a Retry/Cancel box with caption
   string 2 and the text by exit code: 1 string 4 (no CD-ROM drive), 2 string 5 (no disc),
   5 string 6 (insert the disc), 0, 3, 4 and 6 to 12 string 3 (verify the disc), anything else
   string 8 ("failed to run"). Retry starts `Game.exe` again; Cancel returns 0.

Any other wait result (`WAIT_FAILED`) starts `Game.exe` again without a message. The event
handle is closed on every way out.

The exit codes would come from the copy protection wrapped around `Game.exe` up to 1.11b:
two extra sections, `.cms_t` and `.cms_d` from 1.00 to 1.09d, `.uako` and `.mnkam` in 1.10 to
1.11b, none from 1.12 on. That they come from there, and what each means, is inferred from the
launcher's own strings. The wrapper itself is not read here. The 1.14d `Game.exe` sets the
event near the start of `PreInitApplication`, so there only a failure before that point
reaches the exit-code path.

## Files

|File|1.07 range|Name|
|-|-|-|
|`Launcher.cpp`|`WinMain` 00401000-004013a4 (switch tables 00401388 and 00401398); data `gszPrefix` 004064b0 and the literals at 00406030-00406044|ours|
|`Launcher.h`|the resource ids|ours|
|`Launcher.rc`|the string table and the version block|ours|

There is no source path, PDB path, assert string or RTTI in any build. The only names in the
binary are the version resource's (`OriginalFilename` `Diablo II.exe`, `InternalName`
`Diablo II`, `ProductName` `Blizzard North Diablo II`). The 1.00 stress test and the 1.04
shareware builds also have a `Diablo II.exe`, but that is the game itself
(`C:\D2\Source\Game\CommonMain.cpp`), not this program. The 1.14d `Game.exe` holds only the
event side, and the Mac builds have no launcher. So the folder name `Launcher` is ours.

## Names

|Source|Names|
|-|-|
|attested|`WinMain` (the CRT contract); the event name `DIABLO_II_OK` (a literal, also in `Game.exe` and the installer)|
|ours|`gszPrefix`, the locals, the resource id names in `Launcher.h`, the file names|

## Library and compiler code, not reconstructed

The 1.07 build links the VC6 static C runtime (`libc.lib`) from 004013b0 to 0040406b. That
covers `_mbsnbcat` 004013b0, `_mbsstr` 0040146d and the entry point `WinMainCRTStartup`
004014e3, then the multibyte code-page setup (00401622-00401a3f), the string routines, exit
and atexit, the environment and argument parsing, the stdio handle setup, the SEH helpers
(`_except_handler3` 00402678), the runtime error messages, the small-block heap
(004032a5-00403aed), `__crtMessageBoxA` and the `RtlUnwind` thunk at 00404066. The
per-function list with names and ranges is kept outside the repo, in
`d2-surveys/launcher/notes.tsv`. The rebuilt program uses mingw-w64's CRT instead, so its
`_mbsstr`, `_mbsnbcat`, `strcpy` and `strcat` come from the C runtime DLL.

## Storm and Fog

None. The launcher imports only kernel32 and user32, so there is nothing to map onto the
tree's 1.14d modules.

## Resources

`Launcher.rc` carries strings 1 to 9 and the version block, all under English (US). The string
table compiles to the original's bytes. The version block has every field and value of the
original's but compiles 16 bytes longer: windres lays it out differently from Blizzard's
resource compiler, as for `D2VideoTest`. The icon (group 101: a 32x32 256-colour and a 16x16
16-colour image) is Blizzard artwork and not in the tree. `-DREDIVIVUS_LAUNCHER_ICON=<file.ico>`
puts an icon of your own into group 101; without it the executable has no icon. There are no
dialogs: the messages are `MessageBoxA` boxes.

## Blizzard's bugs, kept

- **A command line without `"`.** The code meant to put the line in quotes does three
  `strcpy`s in a row. That leaves a lone `"`, the search for `Diablo II.exe` in it fails, and the
  new line becomes `"Game.exe" <tail>`: `Game.exe` relative to the current directory and the
  application directory.
- **A failed search for `Diablo II.exe`.** This happens when the line has no `"` (above), or the
  program was started under another name, a short name or in another case. `_mbsnbcat` is then
  given the null pointer minus the buffer as its count, a huge count, so the whole command line
  is appended. `"C:\D2\D2.exe" -w` becomes `"C:\D2\D2.exe" -wGame.exe" -w`. That starts the
  launcher again, which finds the event and returns 0 at once. The first launcher then sees a
  process that ended with code 0 and shows the "verify the disc" box.
- **Exit code 0 gets a CD message.** Only the event tells the launcher that the game ran. A
  `Game.exe` that ends with 0 before it opens the event (the stand-in in the comparison below,
  or a `Game.exe` the protection stopped) gets the "verify the disc" box.
- `STARTUPINFO.cb` is left 0.
- The process and thread handles are never closed, not even before a retry.
- A wait that fails starts `Game.exe` again, silently and without limit.
- Each buffer is `MAX_PATH` bytes, and nothing checks the lengths. A command line longer than
  that overruns the stack.

## Verified by running

The original 1.07 build and the rebuilt one ran in turn under wine 11.0. They used the same
headless prefix (null graphics driver, no audio device, no `z:` drive), the same install
directory and the same environment. In place of `Game.exe` ran a stand-in that records each
start's command line, working directory, environment and whether the event exists, and then
sets the event or exits with a chosen code. A driver started the launcher with the case's
command line and working directory, wrote down each message box (caption, text, buttons),
answered it and wrote down the exit code. For each case the comparison took five things: the
driver's transcript, the stand-in's log, the launcher's own Windows calls with their arguments
(a wine relay trace, pointers masked), the registry diff and the file diff of `C:`.

All 21 cases gave identical results on all five, 105 of 105:

- **The event set:** plain; with `-w -direct -txt -skiptobnet`; with a quoted argument; with a
  long tail; started from another directory (the game inherits it). Each starts `Game.exe`
  once, with `"<dir>\Game.exe" <tail>`, and returns 1.
- **No `"` in the command line:** `C:\lt\d2\D2.exe -w -ns` gives `"Game.exe" -w -ns`.
  Unquoted with a space in the path is also covered, but wine quotes such a path itself, so
  the launcher sees it quoted.
- **Another case or another name** (`diablo ii.exe`, `D2.exe`): the launcher starts itself
  with `"...\D2.exe" -wGame.exe" -w`. That copy returns 0, and the first shows the "verify the
  disc" box and returns 0 on Cancel.
- **Exit codes** 0, 1, 2, 3, 5, 12, 13 and -1: the message each code picks, and 0 on Cancel.
- **Retry:** exit 2, Retry, exit 5, Retry, then the event: three starts, two boxes, returns 1.
- **No `Game.exe`:** the "unable to find Game.exe" box twice (Retry, then Cancel), returns 2.
- **A second instance** while the first waits on a running game: the second returns 0 at once
  and starts nothing.
- **Blizzard registry keys present** (`InstallPath`, `CmdLine`) and absent: no difference.
  Neither build reads or writes the registry or creates a file.

The harness (a shell script, the driver and the stand-in in C) is kept outside the repo, in
`d2-surveys/launcher/harness/`.

Known differences that the comparison does not see, all from the C runtime:
- The rebuilt program imports the C runtime DLL. The original links the VC6 CRT statically,
  so its own CRT makes the startup calls (heap, environment, code page). The comparison
  leaves out `GetCommandLineA`, which the original's CRT also calls.
- The size, the import table and the icon.

## Not verified

- A real `Game.exe` from 1.00 to 1.11 under its copy protection, with and without a disc. The
  exit codes 1, 2 and 5 were produced by the stand-in, not by the protection.
- A double-byte code page (the Japanese and Chinese builds). There the original's `_mbsstr` and
  `_mbsnbcat` walk lead bytes; the comparison ran under code page 1252 only.
- Windows itself. Every run was under wine.
- The `WAIT_FAILED` path, which nothing in the comparison can provoke.
- A command line longer than `MAX_PATH`, which overruns the stack in both.

## Open questions

`Launcher.cpp`
- `gszPrefix` is four bytes of uninitialised data that nothing writes, copied in front of the
  new command line. Four bytes would hold a drive root like `D:\`. It may be the remnant of
  a drive lookup that was removed before 1.00, but no build shows one.
- The meaning of the exit codes 1, 2 and 5 is read from the strings only. Which component
  of the copy protection returns them is not established.
- The Korean, Japanese and Chinese classic builds stop after three attempts (code C); every
  later build has no limit. Whether that was a fix or a regional request is not known.
