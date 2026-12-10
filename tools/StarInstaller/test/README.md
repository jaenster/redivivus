# StarInstaller structural check

`structural.ts` compares every reconstructed function in `Source/`, `Mopaq/` and `Launcher/` with the
original's PowerPC machine code. It runs Node 22.18+ directly (type stripping), needs no npm packages
and no CMake configure, and parses the original binaries itself.

```sh
B=.../installers/mac/classic/1.00
node tools/StarInstaller/test/structural.ts \
    --installer $B/Diablo_II_Installer_Fork0 --launcher $B/Diablo_II_Installer \
    --out /tmp/structural.tsv
```

The binaries can also come from `SI_INSTALLER_PEF` and `SI_LAUNCHER_PEF`. `LLVM_BIN` names the LLVM
directory (`clang++`, `llvm-dwarfdump`, `llvm-cxxfilt`; default: the one of `clang++` on PATH, else
`/opt/homebrew/opt/llvm/bin`). `SI_CXXFLAGS` adds compile flags, `--work <dir>` keeps the copied tree and
the objects. `--globals <survey globals.tsv>` adds the survey's globals to the data check's extents
(reported only). With `--out <f>.tsv` the data check's rows go to `<f>-data.tsv`. Exit status 1 is a
failed gate.

|File|What it does|
|-|-|
|`pef.ts`|PEF container loader: sections, pattern-initialised data, imports/exports, main/init/term, the relocation program applied to the data section|
|`ppc.ts`|a minimal PowerPC decoder (branches, immediates, D-form loads/stores, compares, rlwinm, mtctr/mtlr/mflr); everything else is `other`|
|`features.ts`|function boundaries, glue stubs and per-function features of the original; the same features from our ELF objects; the library and helper tables|
|`structural.ts`|the driver: scans the address comments, compiles, maps, compares, gates|
|`lines.ts`|the `__LINE__` arguments of the SMemAlloc/SMemFree calls on both sides|
|`data.ts`|the data check: marked globals against the original's initial bytes|
|`structural-known.tsv`|accepted differences: `address`, `field` (`calls`, `strings` or `lines`), `reason`. A bare address is the installer; `launcher:<addr>` the launcher|
|`data-known.tsv`|accepted data differences: `address`, `reason` (empty)|

## How a function is matched

Each `// 1.00 Mac: <addr>` or `// 1.00 Launcher: <addr>` comment belongs to the next definition after
it. A definition ending in `{` with a parameter list is a function, a prototype (`T f(...);`) names the
address of a function defined elsewhere (so calls to it compare as that address), anything else is a
global. Each unit is compiled for 32-bit big-endian PowerPC (see "The compile"); the DWARF subprogram
whose declaration line falls in the commented declarator gives the symbol. The constructor symbols
(C1/C2) share one address and the destructor symbols (D0/D1/D2) share another; a constructor and the
destructor of one class stay apart. When a unit does not
compile, calls into it still resolve by the name before the parameter list of its address comments.

## The compile

```
--target=powerpc-unknown-linux-gnu -std=c++17 -O0 -fno-exceptions -fno-rtti -fsigned-char -g
-ffunction-sections -fno-asynchronous-unwind-tables -fno-builtin -fno-jump-tables
-fno-threadsafe-statics -fno-pic -fno-pie
```

plus `-I` for `Source/`, `Mopaq/`, `compat/` and `-isystem compat/libc` (the tree's C library headers).

The check compares calls and literals, so the compile has to keep one call per source call and every
literal in a string section. **-O0** is the only level that does so. At -O1 and above clang merges
identical calls on different paths (tail merging, SimplifyCFG hoisting and sinking), deletes a branch
it proves dead (a test of a weak import), turns tail recursion into a loop, duplicates a loop condition
by rotation, specialises a static function for its callers and (GlobalMerge) moves small literals into
one `.rodata` global; each of those made a correct function compare `differ`. Most can be switched off
with `-mllvm` options, but not all (no option stops tail-recursion elimination), and every new clang
release can add one. -O0 also keeps the source's block order, so most lists compare `exact` rather than
`same-set`. What -O0 does not do is inline. Header helpers and template members (Storm's `TSList`)
then stay calls where Metrowerks expanded them; those are normalised (the `Endian.h` byte swaps, ctype),
or they are our functions without an address comment, which the `pending` rule handles. The constant
Jaccard is slightly lower at -O0 (frame-pointer offsets are filtered as stack offsets).

`-fno-builtin` keeps clang from rewriting library calls (`sprintf(s, "%s", x)` into `strcpy`),
`-fno-jump-tables` keeps a switch and the strings it selects in the function, `-fno-threadsafe-statics`
drops the guard calls Metrowerks never makes, `-fno-pic -fno-pie` make literals and calls direct
relocations (clang defaults to PIE on Linux targets, which goes through `.got2`).

Every marked function gets `__attribute__((noinline))` (and a `static` one also `used`) in the compiled
copy, so it is neither inlined, dropped nor specialised when `SI_CXXFLAGS` raises the level.
`SI_CXXFLAGS=-O1` works for experiments; expect the merges above.

On the original side the function starts come from the binary (transition vectors, `bl` targets, the
24-byte cross-TOC glue stubs and `__ptr_glue`, the main entry). For the installer they agree with the
survey's 621 functions exactly. An address the sources claim that the binary does not show as a start
is accepted only when the instruction before it ends a function.

## What is compared

|Field|Verdicts|Gated|
|-|-|-|
|calls: direct calls in address order, an unconditional branch out of the function counted as a (tail) call|`exact`, `same-set` (same multiset, other order), `pending`, `differ`|`differ`|
|strings: the literals referenced|`equal`, `differ`|`differ`|
|lines: the `__LINE__` argument of each SMemAlloc/SMemFree call, in call order (below)|`equal`, `differ`|`differ`|
|constants: immediates of li/lis/addi/ori/oris/cmpwi/cmplwi that are not addresses or stack/TOC offsets, without 0/1/-1|Jaccard, missing/extra|no|
|indirect calls, conditional branches|counts, in the report|no|

Also gated: a duplicate address, an address that is not a function start (or is glue), a global outside
the data section and literal pool, a unit that does not compile. Reported only: functions without code in
the object, the original's own functions without a reconstruction (coverage), stale `structural-known.tsv`
rows.

Calls compare as addresses when the callee is reconstructed (or declared with an address), as import
names through the glue (Toolbox, Storm), and as C names for the statically linked MSL and third-party
code (`LIBRARY_NAMES` in `features.ts`, from the survey). Compiler helpers are normalised in one place
(`normaliseHelper`): `__ptr_glue`, register save/restore, `memcpy`/`memset` (clang's struct copies) and
64-bit shifts, float conversions, the ctype functions and the `Endian.h` byte swaps are dropped, 64-bit
division and modulo are renamed to a common name. A function's calls to itself are left out on both
sides.

`pending`: calls whose callee has no reconstruction yet (an original address no comment claims; one of
our functions without an address comment, such as a template member; a name neither imported nor
in the library table) are left out of both lists; if the rest is the same multiset the verdict is
`pending`, not gated. The same holds after replacing each call to one of our unmarked functions by
that function's own calls (Metrowerks inlined it).

Destructors: a Metrowerks destructor takes a flag and calls `operator delete` itself, so `delete p` is
one call. Clang calls the destructor, then `operator delete`. An `operator delete` straight after a
destructor call on our side is dropped, and so is the original's last `operator delete` inside a
destructor when ours has fewer.

Strings: Metrowerks puts literals in a per-unit pool in the code section reached through a TOC slot plus
`addi`. Pool references are found by a forward data-flow pass over the basic blocks (a register keeps
a value only where every path agrees). Required: a pool address offset by `addi`, or passed as a call
argument or stored. Optional (ours may reference it or not): a pool base that is passed on unchanged but
also offset elsewhere, a pool string loaded from a data record (type names of Storm's lists), and
strings the original addresses r2-relative in the data section (literals, const arrays or local-array
initialisers, which we cannot tell apart). Ours may reference nothing outside required and optional.
Pascal literals (`"\p..."`) compare in one canonical form on both sides; in the pool they have no
terminating NUL.

## Line arguments

SMemAlloc and SMemFree take the caller's `__FILE__` and `__LINE__` (r4, r5); the binary attests the
line of every such call, so a source line that moves (a comment added above a call) is a defect that
calls and strings cannot see. `lines.ts` takes, for each call to SMemAlloc, SMemFree or SMemReAlloc
in a function, the value in r5 at the call: the last instruction before it (after the previous call)
that writes r5 must be `li r5,<n>`, or `mr r5,rS` of a register set so (clang -O0 shares one zero);
anything else is `?`, which never compares equal. Original: the `bl` to the import's glue stub. Ours:
the call relocation naming the function, with our functions without an address comment (Storm's
`TSList::NewNode`, whose `-2` Metrowerks inlined) expanded where they are called. The lists compare
in order and gate. The sources pass `__LINE__` to nothing else (grep), so no other callee is covered.
One run: 42 line arguments in 19 functions, all equal. A comment line added above the last SMemFree
of `AddFile` fails the run (`SMemFree:1377` against `SMemFree:1378`).

## Data check

`data.ts`, run by `structural.ts` on the same objects: every global the sources mark (a
`// 1.00 Mac:` or `// 1.00 Launcher:` comment before a definition that is not a function) is
compared with the original's initial bytes. In the compiled copy each marked global gets
`__attribute__((used))`, so a static nothing references is still emitted.

- Ours: the global's symbol (DWARF `DW_TAG_variable` whose declaration line is in the commented
  declarator, then its linkage name in the ELF symbol table), `size` bytes of its section; `.bss` is
  zero.
- The original: the unpacked, relocated data section at the address (or the code section's literal
  pool, where Metrowerks keeps const data).
- A word our object relocates (`R_PPC_ADDR32`) is a pointer and compares as a target: the original
  must relocate the same word, and point to the same function (directly or through its transition
  vector), to the same marked global plus the same offset, to a string with the same text (a Pascal
  literal: length byte and text; a C literal: text and NUL), or to an object of ours without an
  address whose content compares the same way (recursively). Every other byte compares as a byte.
- Gated: any difference not in `data-known.tsv`, and a marked global with no data symbol. Reported
  only: a symbol size other than the extent to the original's next global (the next marked global,
  the next survey global with `--globals`, the section end).

One run: 96 marked globals (all installer; the launcher marks none), 96 checked, 22431 bytes and 104
pointers (all strings: the 26 records of the install table at 0x1001b230 hold 4 each) compared, 0
differences. That covers the install table, the CD-key map `s_KeyMap` 0x1001d5ec, the MacRoman to
CP437 map 0x1001f6eb, `g_TextWordWrap` = 1, `g_HoverItem` = -1, `s_PutFileWhere`, the MPQ names
`sgszSigName`/`sgszListName` and the zero-initialised state. 22 size differences are reported (with the
survey's globals.tsv); none is a defect: alignment padding after a smaller global (a `Boolean` before
a word, `FSSpec` 70 in a 72-byte slot, an 11-byte name), gaps that hold unmarked data (the
PageDrawChar template at 0x1001af94, the guard words at 0x1001afdc/0x1001afe0), and survey entries
that are references into a larger object (`g_ProgressStatus`+1, `g_TextColorTables[3]`,
`g_TextDirtyRect.right`, `s_hashsource`+0x400, a field of `archivelist`) or the -8 base of a copy
loop (0x1001cd30 before `g_TempFolder` in ReserveInstallFiles, 0x1001d348 before 0x1001d350 in
LaunchURLWithInternetConfig). Changing one byte of `s_KeyMap`, one string of the install table, one icon coordinate, or
`g_TextWordWrap` fails the run.

It proves that every marked global starts with the original's bytes and points where the original
points. It does not prove the layout of a global the sources leave unmarked, run-time writes, or that
two globals the original keeps apart are apart in ours (only the start address is compared); and the
constant tables of the code (switch targets, literal pools of functions) are not globals.

## What it proves and what it does not

It shows that a reconstructed function makes the same calls (to the same functions, mostly in the same
order), references the same string literals and uses most of the same constants as the disassembly.

It does not show data flow, argument values, control flow beyond the branch count, struct layouts, or
byte equality: Metrowerks and clang allocate registers, lay out blocks and materialise constants
differently, so constants are informative only. A call order that differs (`same-set`) is often block
layout, not a source difference. Calls through function pointers are counted, not resolved.

# Native behaviour test

`native/` runs the reconstructed units on the host and compares what they compute with DiabInst's
Windows counterparts (the 1.00 INSTALL.EXE reconstruction), with the original binary, and with an
independent MPQ reader. `run.sh` builds and runs all of it; the structural check above stays separate
(`run.sh --structural <launcher>` also runs it).

```sh
STARINSTALLER_MEDIA=.../starinstaller/media/disc100 \
STARINSTALLER_BINARY=.../installers/mac/classic/1.00/Diablo_II_Installer_Fork0 \
  tools/StarInstaller/test/run.sh [--rsrc <Fork_1>] [--work <dir outside the repo>] \
    [--structural .../1.00/Diablo_II_Installer]

The media folder needs DiabloIISounds.mpq, InstallerResources.mpq and InstallerTome.mpq. `--rsrc`
(or `STARINSTALLER_RSRC`) is the installer's resource fork; by default `<binary>` with `Fork0` ->
`Fork1`, else the survey's `Fork_1` two folders above the media folder; without it the tests that
read it are skipped and say so. `--structural` takes the disc application `Diablo_II_Installer`, whose
data fork is the launcher PEF.
```

Needs a host C++17 compiler (`CXX`, default `c++`; on macOS `/usr/bin/c++`, whose linker reads the
current SDK), Node 22.18+, and for the Windows side of test 4 `i686-w64-mingw32-g++` and wine. Wine
runs headless in a clone (`cp -cR`) of `STARINSTALLER_WINEPREFIX` (default
`d2-surveys/diabinst/wineprefix-h-base`: null graphics driver, no audio, no z: drive) made in the work
directory, with `WINEDEBUG=-all` and the menu builder off; at the end `wineserver -k` runs for that
clone only and the clone is deleted. Without wine the comparison is skipped and says so. Exit status 1
is a mismatch anywhere.

## How it is built

`native/build.sh` compiles `Source/Crypt.cpp`, `Source/CDKey.cpp`, `Mopaq/ENCRYPT.CPP`,
`Mopaq/MPQAPI.cpp` and `Mopaq/Sign.cpp` unchanged with `-std=c++17 -Wall -Wextra -Werror
-fsigned-char` and the build's include dirs. What they import comes from shims:

|File|What it is|
|-|-|
|`storm_shim.cpp`|the Mac Storm calls on POSIX: SMem (flag 8 zero-fills; other blocks are filled with 0xA5, a deterministic stand-in for uninitialised memory, the same on both sides), SStr, SErr, the Win32-style file layer over `open`/`lseek`/`ftruncate`, `vc_rand`/`vc_srand`, and the by-value `implode` of `Libraries.h`|
|`scomp_common.cpp`|SComp's framing for method 8 (PKWARE implode), shared by both writers so that the MPQ comparison isolates the Mopaq code. Methods with a bit outside 0x01/0x08/0x40/0x80 fail without writing, as the Mac Storm SCompDecompress (0x10010fa0, table 0x10029e94) does; any other method aborts the test|
|`pkware.cpp`|the tree's DCL (`Source/Storm/3rdparty/PKWARE`), included unchanged. On a 64-bit host `pkshim/layout32.h` gives implode's work structure its 32-bit layout (see "Harness findings")|
|`win_units.cpp`, `winshim/`|DiabInst `Source/Crypt.cpp`, `Source/UserDlg.cpp` and `Mopaq2000/Encrypt.cpp` included inside `namespace win`, with the MSVC `rand` modelled; `-fwrapv` for the x86 build's wrapping arithmetic|
|`storm_win.cpp`|the same Storm semantics for DiabInst's Mopaq2000, built with `i686-w64-mingw32-g++` into `mpq_win.exe` (Mopaq2000's `HASHENTRY` holds an `unsigned long`, 8 bytes on LP64, so it cannot run natively here)|
|`mpq_driver.cpp`|one driver, built as `mpq_mac` (Mac units) and `mpq_win.exe` (Mopaq2000): a list of create/add/delete/close calls, one transcript line per call|

|`data_test.cpp`|the real-data commands of `native_test`: includes `StarInstallerFiles.cpp`, `StarInstallerPage.cpp` and `Font.cpp` unchanged (their file-static functions and state), and links `StarInstaller.cpp`, compiled with `-Dmain=StarInstaller_main` (its `main` is the installer's)|
|`test_data.ts`, `ppcrun.ts`|the real-data driver, and a small PowerPC interpreter that runs the original's functions on the same inputs|

Every symbol the objects need that nothing defines (the Toolbox calls of the dialog and page code,
UserDlg's window calls, the units not linked) gets an `abort()` stub, found at build time by linking a
probe program: 205 for `native_test`, none for `mpq_mac`. A test that reaches one dies.

## The tests

Counts are those of one run (seed fixed; `STARINSTALLER_SEED` changes it).

|Test|Compares|Cases|Proves|Does not prove|
|-|-|-|-|-|
|1 Crypt|`Source/Crypt.cpp` against DiabInst `Source/Crypt.cpp`: EncodedSize, RandomString, EncodeData (installer shape and 1..1100-byte inputs, several passwords), IdeaMul, IdeaInverse (all 65537 inputs), key expansion/inversion/cipher, ShaTransform, ShaProcess|1.51M, 0 mismatches; 14 known (below)|the Mac cipher, hash and padding compute what the Windows ones do, bit for bit, including EncodeData's random padding|anything about the PowerPC build (a little-endian host, see "Endianness"); RandomString's seeding by time, which never reaches the output|
|2 CD key|`CheckNameAndCDKey` against UserDlg's `CheckName`/`CheckCDKey`/`DecodeCDKey` (failure ids mapped to STR# 2199 indexes and the message argument), plus HexChar, HexValue, KeyCharValue, IsKeyAlphabet, DecodeKey|4.80M, 0 mismatches|the same accept/reject decision and the same alert for names, lengths 0..24, 4M random keys, 466k mutations of valid ones and 11656 checksum-valid keys over all 256 product codes. Valid keys exist only in memory; none is printed or written|the dialog (Toolbox) code around it|
|3 MPQ hash and cipher|`Mopaq/ENCRYPT.CPP` against Mopaq2000 `Encrypt.cpp`: Hash (5 types, 300k names, high bytes), Encrypt/Decrypt 0..2048 bytes, Compress (flag 0x100) once|425k, 0 mismatches|the table hash and the block cipher are the same functions|Compress beyond one call per process (the kept double free)|
|vc_rand|`vcrand.ts` reads `vc_rand`/`vc_srand` from the Storm fragment (second PEF container), runs their PowerPC code in a small interpreter and derives the generator; then compares it with `storm_shim.h` and with `native_test lcg` for 5 seeds|45, 0 mismatches|the shim's generator is the binary's|nothing about callers|
|4 MPQ writer|`mpq_mac` on scenarios, read back by `mpqread.ts`/`explode.ts` (written from the format, not from either Mopaq), and the same scenarios through `mpq_win.exe` under wine, byte for byte|7 scenarios, every call result, every member, 2329 original members; 0 mismatches, 5 known region differences in 2 scenarios|see below|see below|

Test 4's scenarios: the installer's own sequence on a copy of `DiabloIISounds.mpq` (open with flag 4
and 16 entries, add `wavindx.wav` with 0x30201 from EncodeData of a fixed invalid key, close; again
for `curindx.wav` with a test owner name); new archives with member flags 0x30201, 0x30001 and 0x201
(0 to 20000 bytes, a delete, a delete of a missing member, a replace, a collision without flag 1,
then a second session on the reopened archive); 0x30101 (one sector, see the Compress bug); a hash
table of 3 entries; and the failure path (open a missing archive).

It proves: every call returns what the API documents (empty member refused, collision 0x8520006a,
missing member 0x85200066); every member reads back with an independent reader to its input, with
the expected block flags (compression dropped below 4 bytes, MPQ_ALLOCATED set); deleted members are
gone; the file list is exactly the expected names (none for a new archive without flag 1); in the
replay all 2329 original hash entries keep their block, flags and stored bytes, and the data before
the old file list is byte-identical; and the Mac and Windows writers produce byte-identical archives
and transcripts except for the two known differences:

|Scenario|Difference|Cause|
|-|-|-|
|failure path|the failed `MPQCreateArchive` returns -1 on the Mac, NULL on Windows|the Mac returns `MPQAPI_INVALID_HARCHIVE`; the Mac installer tests for NULL (bug kept in `StarInstallerFiles.cpp`)|
|maxFiles 3|header, hash table, block table, file size|the Mac rounds maxFiles to a power of two (4 entries; 0x10014208 calls RoundUpToNextPowerOf2 directly); Mopaq2000 raises it to 16 first. Member data are identical|

It does not prove: the real Storm compressor (both writers use the same shim, so compressed bytes are
compared through the same DCL); SComp methods other than 8 (the original members are compared by their stored bytes; the reader
itself could decode only 9 of the 2328 sound members, the rest use methods 0x41/0x81);
signing (`SignFile` is a stub that fails; `MPQCloseArchive` with a key file is not run); the read-only
and 0x20/0x40 open flags; or anything about the Mac file system (the shim's file layer is POSIX).

The replay also shows the kept `read_file` bug end to end: the old file list (107356 bytes in 14317,
27 sectors) is read as 4 sectors from the wrong offset, SCompDecompress refuses the garbage method
bytes without writing, and the list buffer keeps whatever the allocation held. With the shim's 0xA5
fill that is one 259-byte junk name, written to the new list beside the two new names; the original
2328 names are lost. DiabInst's Mopaq2000 does exactly the same (byte-identical output).

## Tests on real data

`native/test_data.ts`, run by `run.sh` after test 3. Each test runs the reconstructed function in
`native_test` on real data and compares the result two ways: with a reading of the same data written
in TypeScript from the file format (RIFF, 'vers', StarCraft .fnt), and with the original function
itself, run on the same input in `ppcrun.ts`: the installer's own PowerPC code and data, with a byte
overlay for the inputs. The interpreter implements only the instructions these functions use and
stops on any other, and does not follow a call unless told to (it records it). Counts of one run:

|Test|Data|Cases|Proves|Does not prove|
|-|-|-|-|-|
|RIFF: `FindRiffChunk`, `ParseWaveFile`|the four `SetupDat\Audio\*.wav` of InstallerResources.mpq (StartSetup, ClickItem, ClickBattleNet, HoverItem), whole, every truncation below 256 bytes, short by 1/2/8|4160 vs the RIFF model, 4160 vs the original, 0 mismatches|the chunk walk (`*remaining`, the found body and size, NULL when a header or body does not fit) and the parsed format (1 or 2 channels, 22050/44100 Hz, 16 bit; data at 44) are the original's, also on cut files|the samples: only sector 0 of the three ADPCM-compressed members (SComp 0x41/0x81) is decoded, the rest is zero (the functions read only the headers); odd chunk sizes (the real files have none: the model pads, the code does not)|
|`InstallTypeToFlags`|the install table of the original (flags at +0x10)|6 vs the original; 156 record selections (26 x 6) vs the products; 7 invalid types|the masks are the original's; with the table's high bytes, type 1 selects the game, 2 adds BNUpdate and the Play disc's Graphics, 3 also the movies, 4-6 exactly the differences (the product split is read from STR# 2003/2006; records stored into the Sounds archive count as the game); an invalid type calls FatalError("Unknown install type") on both sides (ours dies in the stub)|what RunInstall does with the mask|
|`CompareVersRecords`|vers 1 and 2 of RF.Diablo II, RF.Storm, RF.BNUpdate, RF.DrawSprocketLib, RF.InputSprocket Extension (InstallerTome.mpq) and the installer's own; 11664 boundary pairs; 20000 random|31785 vs the NumVersion order, 31785 vs the original, 0 mismatches (121 pairs of real resources)|the order is the documented one|CompareFileVersions around it (file access)|
|`ResetInstallState`|every byte of the install state filled with 0xA5|40 regions, 6416 bytes; the original writes nothing else and calls nothing|ours clears exactly what the original clears (457 bytes), and keeps the rest|-|
|`ParseDecimal`|the 42 strings of STR# 2000-2006 (132 tags, all of the 13 kinds in survey.md), at every offset|2367 vs leading digits, 2367 vs the original; 96 of them the numbers of `<POS>`, `<INS>`, `<REQ>`|the page numbers parse as the original parses them|the tag parser around it (below)|
|Font: `TextGetCharWidth`, `TextFindLineEnd`, `TextDrawInRect`|font16/16x/32.fnt; the text of STR# 1000, 2000-2006 and 3002 and random strings (with tabs, line and form feeds, colour and alignment codes); clip widths 40/150/591|widths 768 + 3 settings; line ends 2970; drawings 156 (271317 pixels), each vs the model and vs the original, 0 mismatches|widths (through the original's MacRoman map), word wrap and its absence, the pen after a line, the RLE glyph blit and the line layout are the original's, pixel for pixel, with the same rest pointer and dirty rectangle|`FontLoad` (below); centred and right-aligned text and the measuring pass (flags 0x02/0x04/0x20/0x40 are not set by any caller tested); colour codes while drawing; characters without a glyph while drawing (the line drawer has no range check, see Font.cpp)|

The model and the native side were checked against a deliberate change: with `g_TextSpacing` 2 and
one comparison in CompareVersRecords altered, 616 widths, 2009 line ends, 124 drawings and 137 version
pairs fail.

Left out, and why:

- **The page tag parser (`PageLoad`).** It recognises a tag by reading the 32-bit word at `<` and
  masking off the first byte, which works only in big-endian byte order (the same holds for the
  `<CLK>` page code): on this little-endian host (and on i686 under wine) no tag matches. Running it
  needs a big-endian host (qemu-user does not exist on macOS; Docker's emulation did not answer here).
  ParseDecimal, the only separable part, is tested above on every number the tags hold. A
  GetIndString shim would not change this, so none was written.
- **`FontLoad`.** It writes a pointer into each 4-byte offset slot, which on a 64-bit host overruns
  the table; the test builds the same header with host-sized pointers instead (`hostFont` in
  data_test.cpp). An i686 build under wine could run it unchanged; that has not been done.

## Endianness

Both units go through `compat/Endian.h` (`SwapLE16`/`SwapLE32`, `SwapDwordsLE`, `SwapWordsLE`) where
the 68k/PowerPC build swaps: the hash and block tables, the sector offset table, IDEA's words and
SHA's input. On a little-endian host every swap is the identity, so these tests prove the arithmetic
and the logic, not the placement of the swaps: a missing or doubled swap is invisible here. That needs
a big-endian host (for example qemu-user on ppc or s390x), which has not been run. The structural
check shows the swap calls the original makes; it does not show their arguments.

## Harness findings

- The tree's `Source/Storm/3rdparty/PKWARE/implode.cpp` only works with 4-byte pointers: it keeps
  Game.exe's field offsets as constants (FindRep's `0x27cb`, line 972; SortBuffer's `0xd834`, line
  1263; the `0x1fcb` clear count, line 1229), and on LP64 the three pointer fields at 0x9b0 move
  everything after them. Natively 1754 of 3000 round trips failed; `pkshim/layout32.h` restores the
  32-bit layout for the test. The i686 build needs nothing.
- Storm 1.00's `SMemAlloc` (0x1000cf3c) zero-fills only with flag 8 and fills with 0xEE only with its
  debug flag; otherwise the block is uninitialised. `read_file`'s comment ("reads back as zeros") holds
  only when the allocator hands out zeroed memory.
- The ShaProcess bit-count carry differs between the originals only when `count[0]` crosses
  0x7fffffff (INSTALL.EXE 0x41556c compares the sum signed; the Mac carries when `bytes*8` is negative):
  14 cases, counted as known, unreachable for the installer's inputs.
