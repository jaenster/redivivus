# Compare a linked VC8 x86 image with Game.exe

There are four different tests in this checkout.

* The [object audit](../../README.md) identifies the function compiled
  from each source and allows relocatable operands to move.
* The game check in [compare.py](compare.py) requires the same symbol
  address, the same file position and every byte in the original function
  range, including absolute operands and call displacements.
* The code check compares the entire on-disk `.text` section at its original
  position and RVA. It includes the runtime, compression library, jump
  tables, import thunks and padding between functions.
* The whole-file check requires exactly the same length and contents,
  from the DOS header through the certificate at the end of the file.

The [measured build](#measured-build) with the [Win32 PKWARE library](#win32-pkware-library)
passes the first three tests. The fresh unsigned file from LINK differs
from the release only in what a new link cannot know: three timestamps,
the debug database identifier, the checksum and the publisher's signature.
The layout build is a local experiment guided by the reference. It uses
generated data, COFF symbol and section changes, and several passes of
LINK. Its results apply to that process. [What the source tree still
lacks](#what-the-source-tree-still-lacks) lists every input that is not
yet ordinary source. The ordinary module-order link is measured separately.
None of the tests here runs the game or establishes runtime equivalence.

One run ends with two products. `historical/packaged/Game.exe` is the
fresh unsigned link with its own PDB. `archival/Game.exe` is the
[archival reconstruction](#archival-reconstruction): the same link with
the historical link time, the original debug database identifier and the
original publisher record. It has **all 3,618,792 bytes** of the published
file, and `archival/Game.pdb` is the build's own symbol file under that
identifier. The archive reproduces one specific existing distribution.
Its result does not apply to an ordinary build of the source tree.

## Run on Windows

Use a native VS2005 SP1 x86 environment as in the Windows oracle workflow.
Set `VC8_NATIVE_ROOT`, `VC8_NATIVE_CL`, `INCLUDE`, `LIB` and `PATH` for
the compiler, Platform SDK and VC8 IDE DLLs. Put VC8 first in `LIB`. If
the DirectX libraries are absent, append a Windows SDK x86 library
directory with `dsound.lib`, `ddraw.lib` and `dxguid.lib`. The layout
also reads `uuid.lib` from the Platform SDK and compiles the VC8 ATL
headers under `VC/atlmfc/include`. Use Python
3.10 or newer with `pefile`. Set `VC8_ORACLE` or pass `--oracle` if
`oracle-zig.exe` is outside the usual `zig/zig-out/bin` directory.

Place your own verified 1.14d executable at
`asm_matching/msvc8/reference/Game.exe`. The script checks its SHA-256.
The oracle uses its ordinary ignored `build/` cache. Other results go to
`asm_matching/msvc8/build-exe/whole-image`, referred to below as the
output directory. Keep the reference,
compiler libraries, generated sources and binaries local.

For the final layout, use the x86 `libcmt.lib` and `libcpmt.lib` from
[Microsoft KB971090](https://www.catalog.update.microsoft.com/ScopedViewInline.aspx?updateid=c1bcdbbd-fd17-4032-9446-2c730a1b7f63).
The package and both libraries have known hashes in the
[toolchain evidence](../../evidence/toolchain.md). The files can be
extracted without installing the update. With 7-Zip, open the verified
x86 INTL executable, extract the MSP and then its `PCW_CAB_VS_10837`
stream. Open the stream as a CAB. Extract the x86 `FL_libcmt_lib` and
`FL_libcpmt_lib` files and their matching PDBs. Use the standard short
names in a separate directory. The script verifies both library hashes
before using a directory supplied this way.

From the repository root in PowerShell, run

```powershell
$tools = "asm_matching/msvc8/scripts/whole_image"
$out = "asm_matching/msvc8/build-exe/whole-image"
python -B "$tools/build.py" --crt-dir "$out/kb971090" --force
python -B "$tools/compare.py" "$out/packaged" --require-game-identical
python -B "$tools/compare.py" "$out/packaged" --require-identical
```

The two comparison commands only regenerate reports. The first exits
with status 1 for a missing, moved or changed game function. The second
exits with status 1 for any file difference. Omit the flags to report a
partial match without failing. Only `identical: true` at the top level of
`comparison.json` means that the whole file matches.

To build both the C++ control and the variant with the matching library,
add `--pkware` to the build command above. For an existing complete build,
only a relink is necessary. See [Win32 PKWARE library](#win32-pkware-library).
Use [both optional inputs](#earlier-release-input) before the final
[historical link](#historical-linker-inputs).

The game and global definitions share a single oracle run and precompiled
header with one compiler worker. Omit `--force` to reuse the normal
oracle cache. The default checks for the two libraries under
`$out/kb971090` and otherwise uses the VC8 environment. With other
libraries it stops at `ordered/`. Use `--native-only` or
`--ordered-only` for a shorter run. A run overwrites results only for
the stages it executes. This layout is specific to the translation,
compiler and reference. Investigate failed checks when any of these change.

### Run the complete experiment

[reproduce.py](reproduce.py) runs the steps below in sequence in a native
VC8 environment. Install Python with `pefile`, `lief` and `unicorn` for
this route. It compiles and runs the console tests and emulates selected
routines. It never launches an installed or reconstructed game. Use a
distinct name for each run. The compiler cache is shared, so finish one
run before starting another.

Use an existing, verified local set of these inputs. There are no downloads
in the builder.

| Path relative to the input directory | Contents |
|---|---|
| `kb971090/` | x86 VC8 CRT libraries and PDBs described above |
| `pkware-dcl-1.11/IMPLODE.LIB` | [Two matching Win32 compression members](#win32-pkware-library) |
| `compiler-inputs/` | [Six SDK libraries and the upstream zlib archive](#historical-linker-inputs) |
| `patch-inputs/LODPatch_114c.exe` | [Previous release](#earlier-release-input) with the unchanged icon images |
| `patch-inputs/LODPatch_114d.exe` | [Original release](#archival-reconstruction) for archival metadata only |

The separately installed `Game.exe` is the comparison target. Its sibling
`patch_d2.mpq` is optional. Omit `--tables` to skip the installed table cases.
Set `$game` to the game directory, `$tools` as above and `$inputs` to the
parent of the four input directories.

```powershell
$tools = "asm_matching/msvc8/scripts/whole_image"
$inputs = "asm_matching/msvc8/build-exe/whole-image"
python -B "$tools/reproduce.py" --run first --inputs "$inputs" --original "$game/Game.exe" --tables "$game/patch_d2.mpq"
python -B "$tools/reproduce.py" --run second --inputs "$inputs" --original "$game/Game.exe" --tables "$game/patch_d2.mpq" --repeat first
```

Each command makes a clean build, checks the unsigned file and saves the
exact release with its PDB under `build-exe/<run>/archival`. The second
also checks the fresh outputs of the two runs against each other. It
verifies the earlier run's stages too, so that run must come from the
same version of these scripts. Both
runs have an unsigned `historical/packaged/Game.exe` and separate
`verification.md` and `release-check.md` reports. `--no-archive` compares
the archival stream in memory and writes no release file. `--incremental`
recompiles only the sources that changed since the last build of the
shared cache. The optional `--from-layout` starts from an already
finished `build.py` run with both inputs and the **same** precompiled
header cache. Keep all generated files, archived inputs, private
libraries and checks local.

## Verification

`build.py` maps and audits the functions of this checkout into
`audit/funcmap.tsv` and `audit/current.tsv` of the run as soon as the
oracle build ends. Every later step reads that map and the audit's
`audit/datamap.tsv`, the address of each global that aligned code uses,
so a function or such a global renamed in the tree needs no stand-in. It
also runs the data audit into `audit/data-audit.tsv`, which pairs the
definitions named after the tracked `evidence/data-audit.tsv` was made. The tracked
`evidence/funcmap.tsv` only lists the addresses that the run's map must
pair again. Anonymous namespace names can differ between directories:
a map from another checkout can name the constructor at `00402fe0`
differently and make an 86-byte function appear missing. To repeat the
audit by hand, with `VC8_ORACLE` set to the executable, run

```powershell
New-Item -ItemType Directory -Force "$out/audit" | Out-Null
& $env:VC8_ORACLE map --root asm_matching/msvc8 --out "$out/audit/funcmap.tsv"
& $env:VC8_ORACLE audit --root asm_matching/msvc8 --funcmap "$out/audit/funcmap.tsv" --out "$out/audit/current.tsv"
& $env:VC8_ORACLE data audit --root asm_matching/msvc8 --obj asm_matching/msvc8/build/obj --obj "$out/globals/obj/Source/globals=Source/globals" --datamap "$out/audit/datamap.tsv" --out "$out/audit/data-audit.tsv"
python -I -B "$tools/tests/verify.py" "$out/packaged" --audit "$out/audit/current.tsv" --summary
python -I -B "$tools/tests/test_compare.py"
```

[verify.py](tests/verify.py) uses only the Python standard library by default. It
derives the game ranges from the ordinary audit, reads the two PE images
independently, verifies the digests of the original function sets and
recounts the file differences. It checks every section header, recounts
each section and compares all of `.text` outside the prebuilt library,
including the gaps between functions. With `--library` it requires the
whole code section and the complete set of relocation sites and values.
It also parses the HIGHLOW blocks
and checks every relocation site, stored value and target count. Pass
`--original` with the path of a second installation to check against it
directly. The script fails on a changed game digest or an inconsistent
report and prints the file result
even when the whole file differs. [test_compare.py](tests/test_compare.py)
exercises malformed and truncated inputs, moved entries, changed pointers
and unaccounted file ranges with small synthetic examples.

For a separate read-only check, add `--authenticode` to the verification
command above. This option uses LIEF (tested with 0.17.6). It verifies
the reference signature's recorded digest and both PE checksums. It
also reports the SHA-256 hashes of the [Authenticode-covered content](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format#process-for-generating-the-authenticode-pe-image-hash)
and counts the differing bytes in that content. The strict whole-file
score still includes every byte. To check signer trust on Windows, run
`Get-AuthenticodeSignature -LiteralPath "path\to\Game.exe"` separately.

For a repeatability check, save the complete `packaged` directory in a
fresh location, build again and pass the saved directory with `--repeat`.
For a complete second run with its own inputs, audit and reports, set
`$env:REDIVIVUS_IMAGE_RUN = "second-run"` before invoking the builder
and set `$out = "asm_matching/msvc8/build-exe/second-run"`. Give the
builder explicit paths to the same KB971090 directory, library and
update as the first run. The run name selects a sibling of
`whole-image` under the ignored `build-exe/` directory. Use
`Remove-Item Env:REDIVIVUS_IMAGE_RUN` to return to the default.
The single compiler cache is shared. Finish native tests for one run
before forcing the next.

```powershell
Copy-Item -LiteralPath "$out/packaged" -Destination "$out/first-run" -Recurse
python -B "$tools/build.py" --crt-dir "$out/kb971090" --force
python -I -B "$tools/tests/verify.py" "$out/packaged" --repeat "$out/first-run" --audit "$out/audit/current.tsv" --summary
```

The checker verifies both files against 1.14d independently. It then counts
every difference between the two builds. It fails if their lengths differ or
any byte changes outside the three timestamps, checksum and PDB GUID. A
change to the PDB age or path also fails. These fields still count in
full against the original. Use a distinct directory name for each saved run.

For the compiled controls, keep the same native environment. Put the
verified KB971090 directory first in `LIB` for the separate link steps.

```powershell
$kb = (Resolve-Path "$out/kb971090").Path
$env:LIB = "$kb;$env:LIB"
python -I -B "$tools/tests/test_compare_bytes.py"
python -I -B "$tools/tests/test_pkware.py"
python -I -B "$tools/tests/test_archive.py"
```

* [test_compare_bytes.py](tests/test_compare_bytes.py) compiles the
  tree's byte comparison alone and compares its x86 form with all 133
  bytes in both the layout build and the reference. It then tests that
  form and the portable C++ form separately for equality, alignments,
  lengths and individual differences.
* [test_pkware.py](tests/test_pkware.py) links the ordinary objects
  and the actual layout objects into separate console programs. They
  exercise copy and fill, stable bucket sorting, decode tables, headers
  and 1,404 compression and decompression cases. The streams, sizes and callback counts must
  agree. These comparisons are against the project's VC8 implementation.
* [test_archive.py](tests/test_archive.py) builds a two-member VC8 stand-in.
  It checks the functions, relocation sites and targets after linking a
  console program, tests the compressed streams, then requires the archive
  to fail the check for the retail code. A separate full-size link splits
  the five compiler objects into code and table contributions. The
  resulting `.text`, `.data` and `.reloc` sections must be identical
  to the unsplit control at the same addresses and file offsets. The
  test also resolves every direct library call in the layout. It checks
  the number of calls from each function to each destination against
  1.14d, even when VC8 places those calls at different offsets.

To compare the old and rebuilt compression libraries directly, run the
optional [isolated x86 test](tests/emulate_pkware.py) after the native
controls. It uses the Python package `unicorn` (tested with 2.1.4).

```powershell
python -I -B "$tools/tests/emulate_pkware.py" --out "$out"
```

Pass `--archive` to either `emulate_pkware.py` or `emulate_operands.py`
to use the link in `with-archive/packaged`. The native controls are shared.

The test loads just the two compression library ranges and their tables
into separate emulators. Each emulator has private working memory,
a stack, and Python stream callbacks. No game process is launched.
The same synthetic inputs as the native controls exercise both modes,
all three dictionary sizes, partial reads, empty streams and header
errors. The test compares return values, every output byte, input
consumption, callback order and sizes, and the entire working buffer after
each call. It also recreates the native stream log and compares it with
both console logs. Separate dictionary tests call the bucket sort and
match finder directly. An exhaustive search checks both the match length
and the selected distance for collisions, equal matches, overlaps and
matches at the size limit. A passing test writes `packaged/compression.json` with
the two file hashes and the log digest. Its scope is limited to these
cases. It never changes the file comparison. Run the independent checker
again with `--summary` to include the same build's compression results in
the report. A comparison with a new executable moves stale independent
reports to `verification.previous.md`, `compression.previous.json` and
`operands.previous.json`.

## What each build measures

* **native/** links the project's VC8 objects in module order. It uses
  separate `Source/globals` objects, three CRT and static initializer
  support files from `Redivivus/`, the PCH and real compiler IL from the
  `/GL` units. LINK performs whole-program optimization. This is the
  control for the layout experiment.
* **ordered/** gives private functions external order keys in copies of
  the COFF objects. LINK uses the run's function map, D2Hell source boundaries,
  `libmap.tsv`, CRT members selected by the native link and three runs of
  import jumps. The link retains the original `CharNextA` import.
* **layout/** is the direct VC8 LINK result. The links under **probes/**
  identify the positions of compiled functions, strings, types, initialized
  data, import slots and zero-initialized storage. The build uses the
  reference for symbol ordering and layout, checks placement in the
  resulting map, then compares raw output. See [layout.py](layout.py).
* **packaged/** measures a separate Windows packaging step.
  [package_resources.py](package_resources.py) uses UpdateResourceW to
  embed the link's own manifest again in a copy of the image. VC8
  EDITBIN `/RELEASE` recalculates the checksum. The Windows resource writer
  supplies directory versions, code pages and padding. The script checks
  the size, checksum and payloads. Outside the resource section the
  only permitted changes are `SizeOfInitializedData`, `CheckSum` and
  the two fields reporting resource size. Both the resource directory
  size and the virtual size of `.rsrc` change from 6,552 to 6,536.
  The on-disk section stays at the same offset and occupies 8,192 bytes.
  After packaging, all 40 bytes of each section header must match.
* **with-archive/** contains another `layout` and `packaged` pair. It
  uses the matching library for the 16 prebuilt routines. The VC8 C++
  control remains available for a separate comparison.
* **historical/** links the archive build again with the historical
  compiler and SDK inputs. The closest unsigned image is
  **historical/packaged/Game.exe**.
* **archival/** contains the verified archival image, the build's PDB
  under the release identifier, the [byte provenance](#archival-reconstruction)
  and a strict comparison against the installed retail file. It is
  absent after `--no-archive`.

The project supplies the vendor import definitions. Every link uses
the module definition and resource script in
[Source/Game](../../../../Source/Game) and the objects'
`__declspec(dllexport)` declarations. The six icon images come from
the earlier release with `--interface-patch` and from the reference
without it. LINK accepts `Game.res` directly. The Windows
resource writer repacks the payloads in directory order on four-byte
boundaries when it updates the manifest. The unsigned build never transplants code,
data sections, relocation blocks, the debug ID or signing certificate
from 1.14d. The resource packaging step takes all inputs from the local
link. Only the separate archival check uses the original PDB identity
and publisher record.

## What the source tree still lacks

The identical file is a result of this experiment. The source tree is
its largest input. This section lists every other input, so that each
can be judged on its own.

### Inputs that were never source

These are outside the tree because they were outside Blizzard's source
as well: vendor files and the release's own identifiers. Built from the
named files, their parts of the image are identical.

| Input | Where it comes from |
|---|---|
| The sixteen compression routines | The builder's own `IMPLODE.LIB` from the PKWARE Data Compression Library. [pkware.inl](pkware.inl) and [pkware_writer.inl](pkware_writer.inl) are a C++ control only. |
| C runtime, zlib and import libraries | The KB971090 runtime, the zlib 1.2.8 C release and the period SDK libraries, placed by the four `historical_*.py` modules. |
| Four XACT class and interface IDs | They lie among `dxguid.lib`'s identifiers at `006ff628`, and the Windows 10 SDK's library lacks them. [tables.py](tables.py) supplies their public values. |
| Six icon images | Blizzard's artwork, kept out of the tree. [Game.rc](../../../../Source/Game/Game.rc) names them `Game.ico`, `Diablo2.ico` and `Expansion.ico`. [release_interface.py](release_interface.py) writes those files from the three icon groups of the 1.14c update, or of the reference without `--interface-patch`. |
| Link time, debug identifier, checksum and signature | Copied from the release by the optional [archival reconstruction](#archival-reconstruction). The count varies slightly between links because some bytes of the new timestamps, identifier or checksum can coincide with the original. The archival report lists the differences by field in `unsigned_build.differing_or_missing`. `--no-archive` leaves the step out, and the unsigned link is always kept. |

### Steps that stand in for missing source

Each row is a candidate for a later change to the tree.

| Step | What it does now | What the tree would need |
|---|---|---|
| One call to the palette converter | [palette.py](palette.py) resolves the call in `BuildAllPaletteTables` to the shared converter in the object copy. The tree calls a private copy with the opposite loop direction, chosen for the caller's argument order. | The original loads ECX before EDX for its single call to `00604df0`. A direct `__fastcall` call loads EDX first. VC8 loads ECX first for a declared `__fastcall` callee only where it merges the call with a call to the same function on another path: each of the image's other such sites is the target of a cross jump or a merged tail. This is the converter's only call, in straight-line code, so no spelling of a direct call gives that order. The converter was then most likely file-local with the RGB pointer first, and about 300 file-local forms made VC8 choose other registers than the original's. The source form is unknown. |
| Copies of inline helpers | [layout.py](layout.py) removes unused function sections that the original lacks. Each build logs the count under `unreferenced text contributions removed from layout copies`. It repeats the reference check after removing unused callers, since their callees may now be unused too. All but the copies of two ordinary functions are out-of-line copies of inline helpers. [crashy.py](crashy.py) removes five more copies from the whole-program units. | The original was linked with `/OPT:NOREF` and without `/OPT:ICF`: it keeps 367 unreferenced COMDAT functions of the C runtime and 337 unreferenced inline and template functions of the game. So its compiler never emitted these copies. The helpers model code that the original had at the call site, or a real function that it expanded. The two ordinary functions are the palette converter's private copy (above) and a file-static helper of the skill description that its one caller expands. |
| The crashy units | [crashy.py](crashy.py) compiles four units as the tree has them, once as IL for the link and once as ordinary objects, and gives the link the out-of-line inline copies from the ordinary objects so that it can remove them. It changes no source text. | The same as for the copies of inline helpers: the original's compiler never emitted them. The helpers have external linkage only so that this step finds their copies by name. |
| Data with no definition in the tree | [records.py](records.py) (ATL parser constants), [metadata.py](metadata.py) and [types.cpp](types.cpp) (type descriptors that the sources name only through `typeid` or a template), and the repeated language name table in [initialized.py](initialized.py). | Definitions beside their neighbors, as was done for the Warden block and the game tables. The language table needs the original's division into source files, [as described below](#data-and-debug-information). |
| Names and owners | [renames.tsv](renames.tsv) for 58 data symbols that no aligned code names, [owners.tsv](owners.tsv) for 33 global fragments, [sdk-guids.tsv](sdk-guids.tsv) for 84 SDK identifiers and [placements.tsv](placements.tsv) for the 38 definitions that neither data audit pairs at their address and size: newer definitions whose name the Ghidra export lacks, ranges it lists at another address or divides differently, and older decorated names. The run's own function map, datamap and data audit supply every other current name, and an external name such as `INT_0070cb84` gives its own address, as the data audit reads it. | Ghidra names and extents for these definitions. The run's data audit takes its names and extents from a Ghidra export, `evidence/dataextent.tsv`, so a definition that no aligned code uses, that the export does not name and whose name does not carry its address still needs a row. |
| Link order and addresses of functions, data and zero-filled storage | The function and data maps, applied with `/ORDER` and section names by [layout.py](layout.py), [coff.py](coff.py), [initialized.py](initialized.py), [zerofill.py](zerofill.py), [constants.py](constants.py), [exception_order.py](exception_order.py) and [import_order.py](import_order.py). The ordinary module-order link matches about 8% of the original file positions. See `native/comparison.json` for the measured count. | The original's object and library order. The record cannot fully identify it. |

## How to audit the layout

### Code and exceptions

[coff.py](coff.py) checks that the instruction bytes in each object copy
survive symbol and section edits. [crashy.py](crashy.py) compiles the
four LTCG sources in both forms. [unwind.py](unwind.py) checks fingerprints
before sharing cleanup functions and updates the unwind
references. [exception_order.py](exception_order.py)
orders 60 game and 99 runtime records by COFF subsection name. It verifies
all 159 addresses, the following import directory and every byte of the
exception range from VA `00700a70` up to `0070244c`.

`Source/D2Hell/D2HellRoot.cpp` defines the D2Hell functions outside the
game census: the fault dialogs with their return values, the out-of-line
list members and list initialization, the byte comparison, and ten text
and path helpers after `StringLength` that no code calls. [d2hell.py](d2hell.py)
gives them their link order. [supplement.py](supplement.py) substitutes
the CRT's own vector iterators.

The directory helper at `005170e7` is a private inline function of the
same file. `sFindMPQOnCd` at `00517128` expands it, and VC8 still emits
the copy that no code calls, with its argument in EAX. The file is an
ordinary compile: `D2FileOpenAndReadFile` at `00517015` has no caller
either and keeps its declared registers, which a whole-program compile
would not.

The byte comparison at `00517a36` sits between `D2MemCopyRows` and
`D2MemFindLowestSetBit`. It falls outside the reference function list.
Commit `999d2c32f` restored the hand-written x86 blocks of both neighbors.
The comparison has the same spills of fastcall arguments to the frame as
the row copy, followed by the same one-, two- and three-byte prefixes.
Here the word operation is `repe cmpsd`. If there are no words, the
comparison retains the zero flag set by the count shift. The x86 block
uses that loop with C++ returns. VC8 emits the frame, both return values
and the epilogue. The tree's portable form compares whole words in a
loop. The full section check covers this routine even though the game
census does not.

Earlier versions of this experiment recompiled 25 units from temporary
copies with corrected operands. Those corrections are now in the source
tree, one commit per function: the screen height first in the
panel-bottom sums of six UI units, the order of independent resets,
arithmetic and framebuffer operands, and the socket port conversion
directions. The object audit masks relocation targets, so all 56
functions already counted as MATCH while 267 of their operands named
another global or import. [palette.py](palette.py) is what remains of
that step. It shares the palette converter at the COFF call site after
checking both source loops, their register conventions, compiler
fingerprints and dependencies. The caller's instructions stay as compiled.

Two of the corrections change behavior. In `sSetSelectedUnitI`, the jump
at `00466fc8` skips the Y store and leaves the X store unconditional. The
two getters independently identify the fields. In `UIDrawCursorWithItem`,
the horizontal clamp at `004686cd` uses `gnCursorType` at `007a6ab4`.
Before the correction the source had the opposite selection destinations
and clamped against `MouseX` at `007a6ab0`. Neither change has been
tested in a running game.

[emulate_operands.py](tests/emulate_operands.py) isolates those two
branches in the original, native and packaged files. With the corrections
in the tree the native link agrees with the original as well. Run it with
`python -I -B "$tools/tests/emulate_operands.py" --out "$out"` in the
same Python environment as the compression emulator. The test identifies
the fields using the getters, cursor initializer and HIGHLOW records of
each image. It checks all combinations of the four selection conditions,
then varies cursor positions, offsets and clip bounds. It evaluates
the proposed source expressions independently against the reference
and records the differences in `packaged/operands.json`. These synthetic
states can expose a difference without establishing that a particular
input occurs during gameplay. The original has five direct calls to
the selection routine. A scan of the reference code found no direct
call or jump to `004685c0` and no HIGHLOW pointer to that address.
The cursor result is evidence about the branch, with no known caller.

For a check using installed monster data, optionally add the local
`patch_d2.mpq` to the same command.

```powershell
python -I -B "$tools/tests/emulate_operands.py" --out "$out" --patch "C:\path\to\patch_d2.mpq"
```

[installed_tables.py](tests/installed_tables.py) checks the archive
digest before reading four unencrypted table members at known offsets.
It requires the original and rebuilt codecs to reproduce every stored
sector, including the bit stream, and to agree on callback behavior
and the final work buffers. The test joins MonStats and MonStats2 by
the signed `MonStatsEx` index and compares the binary flags with
the corresponding text columns. It then supplies each record to the
three selection branches, starting from the two initial values in the
files. Only counts, class IDs, hashes and a sample result are saved in
`operands.json`. Run the independent checker with `--summary` again to
include this result. Neither archive contents nor game assets are needed
for the default synthetic tests beyond the two executable inputs and
the ordinary control.

### Libraries

[import_order.py](import_order.py) follows four contiguous runs of import
jumps. It rebuilds the indexes of private subsets of the SDK import
libraries and restores the two DirectDraw hints for the
[older export list](https://winexports.info/dlls/ddraw_dll/). LINK
generates the jumps, name and lookup tables and import addresses.
[runtime.py](runtime.py) orders the CRT data and C initializer arrays.
[constants.py](constants.py) places compiler constants and strings.

[pkware.py](pkware.py) recompiles the 16 library functions in five groups,
keeping each private copy routine and all 15 compiled tables. It changes
the return type of `explode` in the scratch declarations and callers to
the full 32-bit status. It verifies that both callers retain their
instructions and that all 16 function starts are at the original
addresses. Both copy routines and the fill use fixed-size copies for
unaligned words. The build rejects calls from these routines into the
CRT.

### Win32 PKWARE library

The [Arx Fatalis source release](https://github.com/OpenSourcedGames/Arx-Fatalis/blob/8b2c3f02d947a178bd49a6f58bc861fe74959945/Sources/lib/otherlibs/IMPLODE.LIB)
contains a matching Win32 `IMPLODE.LIB`. Its [PKZIP notice](https://github.com/OpenSourcedGames/Arx-Fatalis/blob/8b2c3f02d947a178bd49a6f58bc861fe74959945/ARX_SOURCES_README.txt#L26-L40)
lists the PKWARE grant separately from the game's GPL. Keep the library
and notice together under the ignored `$out/pkware-dcl-1.11` directory.
The build does not download or redistribute either file.

| Pinned input | Bytes | SHA-256 |
|---|---:|---|
| `IMPLODE.LIB` | 41,344 | `96f062c932474721b0390b4dd5abd4802e93f3393a60be8b14dd2cf9f7df7490` |
| `ARX_SOURCES_README.txt` | 7,518 | `ff87586f6f9a7e068e7339f5a6997fd609c420b8e2b8caed8565710f87b53e99` |

The [prebuilt evidence](../../evidence/prebuilt.tsv) labels the original
input 1997. The COFF headers of the two matching cdecl members in this
archive are dated February 27, 1995. The match identifies the code of
those members. It cannot establish which archive Blizzard used.

In the same VC8 environment, the following command does both builds.

```powershell
$lib = "$out/pkware-dcl-1.11/IMPLODE.LIB"
python -B "$tools/build.py" --crt-dir "$out/kb971090" --force --pkware "$lib"
```

For an existing layout built with the current PCH, use
`python -B "$tools/dcl_archive.py" "$lib" --out "$out"` instead. Keep the
same KB971090 directory first in `LIB` for this standalone command. Run
the [ordinary audit](#verification) on the same checkout, then verify
the generated files.

```powershell
$checked = "$out/with-archive/packaged"
python -I -B "$tools/tests/verify_library.py" "$lib"
python -B "$tools/compare.py" "$checked" --require-code-identical
python -I -B "$tools/tests/verify.py" "$checked" --library "$lib" --control "$out/packaged" --audit "$out/audit/current.tsv" --summary
python -B "$tools/compare.py" "$checked" --require-identical
```

The code check passes. The final command still exits 1 for the entire
file. The optional `--control` verifies the C++ package independently
and limits differences between the two builds to the compression span,
the corresponding relocations and build metadata. To repeat the same
archive link with `--library`, save the sibling
`archive.sha256` next to the first `packaged` directory as well.

[verify_library.py](tests/verify_library.py) checks both unmodified COFF
members against the reference before any symbol renaming. It resolves 46
relative calls and 20 absolute addresses in memory. The 4,397 instruction
bytes and both initialized data sections (2,307 bytes) agree.

[dcl_archive.py](dcl_archive.py) binds the two members' code to the
project's 15 tables, using the two VC8 objects from the initialized
probe. It retains their data definitions and discards their code. This
keeps the compiler records of the two original translation units in the
link. Repacking all the tables as synthetic objects shifts the PE header
by 16 bytes. The library copies receive public order keys, alignment
and external references to the tables. The instruction bytes and original
relocation addends are checked before linking. The final comparison covers
all 4,500 bytes in the library span, including 103 bytes of padding.

### Earlier release input

[release_data.py](release_data.py) accepts a local copy of the
[Blizzard 1.14c LoD update](http://ftp.blizzard.com/pub/diablo2exp/patches/PC/LODPatch_114c.exe).
Verify the file before use. The legacy download URL uses HTTP. Check
the SHA-256 below and use Windows to check the publisher. The script
does no downloading and never runs the update or the game. Both hashes
must match before the builder uses any data.

| Local input | SHA-256 |
|---|---|
| `LODPatch_114c.exe` | `c3c0c9ad732403a466189b7b40aece0b9e2df119d08d2a5f526f81da7542ea2f` |
| 1.14c `Game.exe` (1.14.2.70) inside that patch | `ad13296ae56b921987f1088e22d01d4edd4a56c0bd15af186549de87a03af29c` |

The oracle unpacks the earlier executable into a temporary directory
and removes it after reading. No code or data section of that file
reaches the link. The complete 4,786-byte module block at `006d74b0`
is compiled from the array in
[WardenClient.cpp](../../../../Source/D2Client/Warden/WardenClient.cpp).
Earlier versions of this experiment took its last 4,601 bytes from
1.14c, because the source array stopped after 185 bytes.

[release_interface.py](release_interface.py) compiles
[Game.rc](../../../../Source/Game/Game.rc) with the VC8 `rc.exe` tool
and passes [Game.def](../../../../Source/Game/Game.def) to LINK. The
resource script holds the version record and refers to
[Game.manifest](../../../../Source/Game/Game.manifest). Only the six
icon images come from this verified update: the script writes each
icon group the resource script names as an `.ico` file in RC's working
directory. RC numbers the images in the order of the three `ICON`
statements, as in the release. The step checks that the version record
names the bundle build in
[mac-modern.cmake](../../../../cmake/mac-modern.cmake) and the commit ID
logged by [ErrorManager.cpp](../../../../Source/Fog/Src/ErrorManager.cpp).
As in 1.14c, the binary product version ends in 256 while the display
string ends in 257 and a seven-character build ID. The exports are the
earlier 23 public names and the single callback documented in
[SErr.h](../../../../Source/Storm/Source/SErr.h). The objects export all
24: the `BNGatewayAccess` class in
[BNGatewayAccess.h](../../../../Source/D2Client/BNGatewayAccess.h), its
compiler-made copy assignment included, `rInitialWindowRect` in
[D2GFX.cpp](../../../../Source/D2gfx/Src/D2GFX.cpp) and the global
`SErrSetBlizzardErrorFunction` in
[SErr.cpp](../../../../Source/Storm/Source/SErr.cpp), whose callback
type takes read-only strings. The module definition only names the
module. LINK numbers all 24 in name order, as in the release.

`interface.json` stores the input and compiler digests. The verifier
parses the compiled `.res` records, checks all 11 payloads against the
local and original PE resources, and confirms only the version record
changed from the earlier release. It also checks all 24 export names,
ordinals and addresses, that the names are the earlier 23 and the Storm
callback, and that LINK received the tree's module definition. No
icon, executable, patch, library or certificate payload is included in
these tools.

To run the build by hand, keep the library and update in ignored
directories and use the same VC8 environment as above.

```powershell
$lib = "$out/pkware-dcl-1.11/IMPLODE.LIB"
$update = "$out/patch-inputs/LODPatch_114c.exe"
Get-FileHash -Algorithm SHA256 -LiteralPath $update
Get-AuthenticodeSignature -LiteralPath $update
python -B "$tools/build.py" --crt-dir "$out/kb971090" --force --pkware "$lib" --interface-patch "$update"
```

Run the [ordinary object audit](#verification) on this build. For the
optional behavior tests, run the compiled controls first and then run
both emulators with `--archive`. To verify the full result,
use the following commands. Set `VC8_ORACLE` or pass `--oracle` to the
verifier as well as the builder when the oracle lives elsewhere.

```powershell
$checked = "$out/with-archive/packaged"
python -B "$tools/compare.py" "$checked" --require-game-identical --require-code-identical
python -I -B "$tools/tests/verify.py" "$checked" --library "$lib" --control "$out/packaged" --interface-patch "$update" --audit "$out/audit/current.tsv" --summary --authenticode
python -B "$tools/compare.py" "$checked" --require-identical
```

The control isolates the library. With the update the verifier also
checks the resources and exports and rejects any difference outside
the compiler and linker record, three timestamps, the PDB GUID, checksum,
certificate directory and certificate table. The oracle and pefile
independently decode the toolchain record. The strict whole-file test
still checks every field and returns 1 for any difference.

### Historical linker inputs

[historical.py](historical.py) links the archive build once more with
the original compiler family and older SDK inputs. Use it after the
[earlier release build](#earlier-release-input), before changing the
oracle cache. Keep the ordinary and archive results as controls. Set
`$inputs` to the directory containing the following files. The links
identify the versions measured here. They are external inputs. Use
copies you are entitled to use and keep the libraries out of Git.

| Local input | SHA-256 |
|---|---|
| [ijl11.lib](https://github.com/seperaGG/d2hausos-tools/blob/45a4e774fd915c280e489db1ea4bbbac18a0e602/intel-ijl-1.1/ijl11.lib) | `ba187eb00a12d0d90593cbcd994686a618ab7839f1599f7ab7d16ddc9c3d16b6` |
| [binkw32.lib](https://github.com/1dot13/source/blob/c8ccd76c68395e455db22320ce37fb5d9c046253/binkw32.lib) | `f6d5cc98686c461ac37ee197b5ab337e7d39a0af46b4d8349411e35d5c2ceb81` |
| [smackw32.lib](https://github.com/tankyc/ja2_source/blob/f11393728c97153fa860c0249175c05533f23f57/SMACKW32.LIB) | `719c0a1a0fe2e3987c0c2efce16252fb4bcb7fbc7ad1bfc75520d1afa7772311` |
| [ddraw.lib](https://github.com/9176324/WinDDK/blob/1ed3987db6e72d1fb9c6298fddf0c080b8f591e1/3790.1830/lib/wnet/i386/ddraw.lib) | `171fc10b66fa936a5a4cbccd3310085b543d1581401d3b7a1785f3e0374f4f01` |
| [dsound.lib](https://github.com/9176324/WinDDK/blob/1ed3987db6e72d1fb9c6298fddf0c080b8f591e1/3790.1830/lib/wnet/i386/dsound.lib) | `336756940ac86cb2819f41196cd144b14ea68929617dcb4a558fa760790daba0` |
| [dxguid.lib](https://github.com/9176324/WinDDK/blob/1ed3987db6e72d1fb9c6298fddf0c080b8f591e1/3790.1830/lib/wnet/i386/dxguid.lib) | `98e23d29daeba370db94213b5d609dfb1a8e1a13839a2a9ec23b9e7da0b4d0c6` |
| [zlib-1.2.8.tar.gz](https://zlib.net/fossils/zlib-1.2.8.tar.gz) | `36658cb768a54c1d4dec43c3116c27ed893e88b02ecfcb44f2166f9c0b7f2a0d` |

The script verifies the seven digests and the VC8 and CRT versions.
It neither downloads dependencies nor runs a game executable. An installed
DDK is unnecessary. Supply the three i386 libraries from the same release.
Run the commands below from the same environment as the original build.
Here `$out` is the directory with the existing results, and `$crt` holds
the verified CRT files.

```powershell
$inputs = "$out/compiler-inputs"
$crt = "$out/kb971090"
python -B "$tools/historical.py" --root "$out" --inputs "$inputs" --crt-dir "$crt"
$checked = "$out/historical/packaged"
python -B "$tools/compare.py" "$checked" --require-game-identical --require-code-identical
python -I -B "$tools/tests/test_historical.py"
python -I -B "$tools/tests/verify.py" "$checked" --library "$lib" --control "$out/packaged" --interface-patch "$update" --audit "$out/audit/current.tsv" --summary --authenticode
python -B "$tools/compare.py" "$checked" --require-identical
```

The last command is deliberately strict. It returns 1 on an unsigned
build. Add `--repeat` and the other run's `historical/packaged` directory
to the verifier to check reproducibility. Build, audit and run the
historical link in the first directory before forcing the next build.
For the optional x86 emulation commands use `--historical` by itself
in place of `--archive`.

#### How the tool records arise

All changes to the linker inputs precede the final VC8 link. The
packaging pass still uses the Win32 resource writer and EDITBIN.
Neither step copies the original Rich block or supplies product IDs.

* [historical_crt.py](historical_crt.py) gives 101 symbols in 43
  uninitialized data blocks back to their KB971090 library members.
  It requires contiguous placement with the original alignment and
  verifies 2,424 symbol addresses in the resulting map. Compiling four
  users with the project compatibility macro for `vsnprintf` removed
  preserves all 217 code blocks. The ordered objects use that public
  spelling at the same eight calls. VC8 resolves the weak alias through
  its own `vsnprintf.obj`.
* [historical_zlib.py](historical_zlib.py) checks all 16 project C and
  header files against the zlib 1.2.8 release. The archive also has
  `deflate.c`, `trees.c` and their two headers. VC8 compiles nine C
  files with `/Gr`. The script checks 87 functions against the project
  objects before rebinding names. The C sources see one array of eight
  CRC tables and an order table inside a larger project record. Every
  code relocation must have the same position and kind. The project
  supplies the ordered data and five additional one-byte functions in
  `trees`. All final code bytes, including addresses, must agree.
* [historical_sdk.py](historical_sdk.py) verifies the GUID definitions
  in the SDK and DDK against the layout inputs. It keeps 70 DirectX
  definitions and compiles 14 from the Windows headers. The older
  import libraries supply descriptors and thunks. The Bink library
  needs seven name hints recalculated from the project's sorted DEF
  names. Only a private copy changes. The Smacker hints already agree.
* [historical_groups.py](historical_groups.py) rebuilds two of the three
  whole-program logging fragments as one translation unit. That leaves
  the twelve whole-program objects of the record. LIB creates four
  indexed archives. The builder checks each member against the input,
  uses the actual anonymous
  constructor name in the order file and excludes 20 units with no live
  payload. [owners.tsv](owners.tsv) groups 17 global data fragments and
  16 template fragments with units in the same modules. The link has the
  512 C++ objects of the record. Nine additional sections or groups from
  earlier layout steps go with their data owners.
* [contributions.py](contributions.py) updates section and symbol indices,
  long names, weak aliases, auxiliary records and relocations. It rejects
  conflicting duplicate definitions and checks every retained code section.
  Three duplicated string or type records have different amounts of
  trailing zero alignment. No code difference is allowed.

The counts describe objects as presented to LINK. Several inputs contain
material from more than one compilation. The [module grouping](owners.tsv)
is one experimentally verified solution. Reproducing all 14 recorded
entries, their order and the checksum does not identify a unique original
source tree. See also the repository's [toolchain evidence](../../evidence/toolchain.md).

In these links LINK lists the products in reverse order of first use,
and it reads the objects on its command line before any library member.
The whole-program entry stands between the C objects and the older
import libraries, so the first object of that kind came from a library.
The block ends with one to three zero quadwords:
`8 * ((checksum >> 5) % 3 + 1)` bytes. A link with other object counts
can therefore start its PE header at `0x110`, `0x118` or `0x120`.
[compare.py](compare.py) compares such an intermediate link with its
headers moved to the reference offset, and [tests/verify.py](tests/verify.py)
does the same with its own code for the two controls it reads. The final
link gets no such step. Its block must equal the original's.

Each `inputs.json` records source and control digests, library membership,
excluded units and the resulting product counts. The independent verifier
compares these images with their archive controls byte by byte. The only
permitted changes are in the toolchain record and the fresh link's
timestamps, checksum and PDB identifier. The earlier data control then
isolates the 1.14c block while holding the toolchain record fixed.

### Archival reconstruction

The release comparison is separate from the compiler experiment.
[verify_release.py](tests/verify_release.py) first compares the fresh
unsigned file against an installed 1.14d copy. It checks the new local
PDB, checksums, historical input control and unchanged bytes. It then
validates the local [1.14d update](../fetch_reference.sh) with the patch
digest in the repository and uses the project's read-only MPQ reader.
The decompressed member must have the known full release digest.
The check retains the original PDB identifier and publisher record.
The rest of the temporary member is discarded.

| Verified input | SHA-256 |
|---|---|
| `LODPatch_114d.exe` | `5ee5b6f09c338324db14ea3ec03a4b8a9b36e4eea249bb12f1fb592558d6434d` |
| Published and separately installed `Game.exe` | `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf` |

The [toolchain evidence](../../evidence/toolchain.md) gives the link
time, 2016-05-31 19:02:20 UTC. It agrees with the three timestamps in
the archive. The archived CodeView GUID is specific to the original
debug database. Neither a fresh identifier nor a new signature can be
predicted from the game sources.

| Byte source in the release comparison | Bytes |
|---|---:|
| Local compiler, linker and resource packaging | 3,612,632 |
| Documented time in three header fields | 12 |
| Original PDB GUID | 16 |
| Recomputed checksum, security directory, certificate header and padding | 22 |
| Original PKCS #7 record | 6,110 |
| **Whole file** | **3,618,792** |

The checker first verifies [Authenticode coverage](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format#authenticode-pe-image-hash)
and requires the original signed-content digest and an independent SHA-256.
It then checks the archive's exact publisher record and recomputes the PE
checksum. It compares every reconstructed span against the installation and
requires the published whole-file SHA-256. An unsigned file may already
agree on individual bytes within the release fields. The table attributes
entire fields and the strict file comparison still counts those agreements.

```powershell
$release = "$inputs/patch-inputs/LODPatch_114d.exe"
$checked = "$out/historical/packaged"
python -I -B "$tools/tests/verify_release.py" "$checked" --original "$game/Game.exe" --patch "$release"
```

The read-only command writes reports. It leaves both executables and
the local PDB alone. [recover_archive.py](recover_archive.py) saves the
completely checked image under a separate ignored folder, and
`reproduce.py` runs it unless `--no-archive` is given. It accepts only
the published release length and SHA-256. It never signs a new file or
overwrites a different executable. It also runs the address and code
checks again with the fresh link's map. No original game bytes,
signature, library, update or executable are shipped with the scripts.

The export also writes `archival/Game.pdb`. It is the fresh link's own
symbol file with the 16 bytes of its identifier replaced by the release's,
so a debugger accepts it for the archival image. No other byte of the
PDB changes, and the build's own PDB stays beside the unsigned file. The
names, types and line information in it are this project's. The archived
identifier belongs to Blizzard's release, whose own PDB was never
published.

```powershell
python -B "$tools/recover_archive.py" --root "$out" --original "$game/Game.exe" --patch "$release"
python -B "$tools/compare.py" "$out/archival" --require-identical --require-code-identical --require-game-identical
$rebuilt = (Get-Item -LiteralPath "$out/archival/Game.exe").FullName
$installed = (Get-Item -LiteralPath "$game/Game.exe").FullName
& "$env:SystemRoot/System32/fc.exe" /B $installed $rebuilt
Get-AuthenticodeSignature -LiteralPath $installed, $rebuilt, "$checked/Game.exe"
```

### Data and debug information

[initialized.py](initialized.py) uses the data audit, [symbol renames](renames.tsv), the run's datamap,
data extents and common relocations to place globals. It splits
contributions at symbols, checks relocation boundaries and identifies
complete language tables from their strings and relocations. Additional
instances use the existing initializer compiled by CL. Some writable
contributions move to read-only sections or share literal storage.
In `EquipFromClassTable`, the 96-byte table begins 540 eight-byte
entries beyond the base encoded in the instruction.

[zerofill.py](zerofill.py) groups actual zero-initialized storage and uses
interior labels on documented arrays and fields. It compiles crashy data
declarations separately from their temporary IL users. It checks the map
and the seven zero-initialized symbols with read-only addresses.
The planner rejects any retained group without a valid, non-overlapping
address. `layout/placements.tsv` lists the retained groups.
`layout/unused-storage.tsv` lists discarded compiler anchors and
redundant definitions. Any surviving reference to one of them fails the
build. The map must contain the named owners of shared storage at their
expected locations. Matching addresses and initializers alone cannot
prove what each label or alias means.

[metadata.py](metadata.py) compiles [types.cpp](types.cpp) for type
information, follows class relationships in the probe and orders 144
object locators, hierarchies, base arrays and descriptors.
[sdk-guids.tsv](sdk-guids.tsv) identifies 84 GUIDs by library and symbol.
Each comes from an installed SDK object and must match in all 16 bytes.
[records.py](records.py) compiles ATL metadata. The explode copyright
notice at `0074b9e8` is a definition in the tree's explode unit, beside
its tables. It differs from the implode notice at `0074be60` by one
period.

The zlib units define the three zlib notices as the C release does: the
deflate notice at `006d0238`, the version string at `006d02f8` after the
configuration table, and the inflate notice at `006d3878`. No code reads
them. [historical_zlib.py](historical_zlib.py) requires each to be the
bytes that VC8 emits for the zlib 1.2.8 C release.
[tables.py](tables.py) writes four XACT identifiers, which belong to a
vendor library.

The language name table is fifteen string pointers that end with
"Unknown" and "14". The image has 308 copies in `.data`. VC8 keeps a
`static` array of string pointers in every object whose source defines
it, used or not, so one definition in a shared header would produce
this. If the header came before a file's own data, each copy marks where
the data of one original source file begins. The tree divides its sources differently: by the data audit, 21 copies
fall inside the data of a single tree unit, and runs of up to fourteen
copies have no data between them. The tree defines 33 copies under
separate names, and [initialized.py](initialized.py) compiles the other
275 from the same initializer. A header definition would need the
original's 308 source files.

The other tables that earlier versions of these scripts supplied are now
definitions in the tree: arrays that were declared too short, counts and
tables that no code reads, and records that a symbol entered part of the
way through. Each stands beside its neighbors in the unit that owns
them, or in `Source/globals` where the owner is not known or where a new
global changes that unit's code. The names of the unread ones describe
their content or carry their address. What the original source called
them is unknown. An external name that carries the address places its
definition, as it does in the data audit. The run's own data audit pairs
the definitions whose name the Ghidra export has, which the tracked audit
predates. [placements.tsv](placements.tsv) gives the addresses of the others
and of the five whose object is longer than the original's range. It also
gives the addresses of 16 older definitions whose decorated names
changed after the audit, or whose range the audit divides differently.

The five 256-entry tables at `007420d8` are written out in
`Source/D2CMP/Draw.cpp`. Sixteen to nineteen control points per table
reproduce every value by integer interpolation, so they were probably
drawn as curves. Their use is unknown.

The product table at `006d8788` holds a count and eight 176-byte rows.
Two are filled, with the tags D2DV and D2XP that the Bnclient sources
also use. The field meanings are inferred. The size and pointer at
`006d8d0c` refer to the 4,786-byte embedded module.

[debug_directory.py](debug_directory.py) arranges compiler contributions
around the LINK-generated debug directory. It gives the 106 strings and
one vftable from the LTCG translation orderable counterparts. The PDB is
a real local file at `../diablo2/Diablo2/Exe/Release/Game.pdb`, relative
to the link directory. The previous generated database moves to
`Game.previous.pdb` before the final link. LINK writes a fresh PDB and
the CodeView record. The builder verifies the GUID and age in that record
against the PDB info stream. The
[alternate path option](https://learn.microsoft.com/en-us/cpp/build/reference/pdbaltpath-use-alternate-pdb-path?view=msvc-170)
records the [documented release path](../../evidence/toolchain.md)
in the EXE. Only the relative local PDB path is used for writing.
The identifier and build timestamps remain part of the measurement.

## Reading the reports

Each stage has `Game.exe`, `Game.map` and the following reports. The link
directories have `link.rsp` and `link.log`. The packaged directory uses
the layout map and has an `editbin.log`. Tool hashes are in `tools.json`
at the output root.

* **comparison.json** includes SHA-256, lengths, PE and resource checks
  and byte counts. The percentage divides equal bytes at identical file
  offsets by the original length, including zeros and padding. Missing
  and extra tails are reported separately. A linked file with appended
  bytes can score 100% at original offsets and still fail the strict test.
  `same_section_offset` is a separate diagnostic that aligns sections.
* **regions.tsv** partitions every byte, including both tails and gaps
  between named ranges. Counts for each region and for
  **file-differences.tsv**, grouped by section and file page, must sum to
  the direct mismatch count. End offsets are exclusive.
* **functions.tsv** lists every game function checked against the map.
  An absent address means the symbol was missing or ambiguous.
  **residuals.tsv** gives differing sites within same-address game
  functions. **targets.tsv** groups differing absolute operands by the
  address pair. Moved and unlocated functions have separate counts.
* **carve.tsv** checks every function range from the reference at its
  original file offset. This wider census does not require a symbol in the
  output map. It includes the CRT and prebuilt code. Gaps between ranges
  contribute only to the file and section results.
* **fixups.tsv** lists every HIGHLOW operand whose location or actual
  stored value differs. A moved operand gives a missing site and an extra
  site. The number of changed bytes in `.reloc` can differ from both.

## Measured build

Run the independent checker with `--summary` to write
`verification.md` in the measured directory. The summary shows the
exact game counts and hashes, the wider reference census and the
remaining file differences for that particular build. The report
belongs with the generated files because the timestamps, debug GUID
and checksum can change each time LINK runs.

The packaged experiment reproduces the audited game-function ranges,
the section headers, the complete `.data` and `.rsrc` sections and the
import and export addresses. The ordinary module-order control is
measured independently in `native/comparison.json`.

The C++ control's remaining code differences and moved relocation sites
lie in the compression library. With the two matching objects, all
2,928,640 bytes of `.text`, all 15,919 original code ranges and all
63,121 HIGHLOW sites and values agree. The complete `.reloc` section
also agrees. One clean run measured the following three unsigned files.
Build timestamps, PDB identifiers and PE checksums can vary between runs.

| Build | Compression code | Historical inputs | Same original positions | Whole file |
|---|---|---|---:|---:|
| `packaged` | Project C++ | No | 3,608,690 | 99.7208% |
| `with-archive/packaged` | Win32 archive | No | 3,612,506 | 99.8263% |
| `historical/packaged` | Win32 archive | Yes | 3,612,638 | 99.8299% |

The reference has 3,618,792 bytes. In the last row 34 bytes differed
in the two files' common range. Of those, 12 were in timestamps, 16
in the PDB GUID, two in the checksum and
four in the certificate directory. The entire 6,120-byte certificate
table is absent in the unsigned build. This leaves 28 differences in
the content covered by Authenticode. None of the original per-build
identifiers or signing data are written to the unsigned output.

Using the additional historical records, the separately verified
[archival reproduction](#archival-reconstruction) matched all 3,618,792
bytes including the certificate table and both ends of the file.
Windows FC reported zero differences and Get-AuthenticodeSignature
recognized the same Blizzard signer as in the installed release.
