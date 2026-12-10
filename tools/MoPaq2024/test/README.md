# MoPaq and Signature against the originals

`run.sh` runs the 2024 executables and the rebuilt ones on the same inputs and compares what each
wrote, byte for byte: archives, extracted trees, signed files, keys, stdout and stderr, exit codes.

```sh
# build the rebuilt tools (i686, the target)
cmake -S . -B build32 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
cmake --build build32 --target mopaq modump mocheck moextract mounpaq mpqcmp mpqcrc Signature
# and mpqcmp for x86_64, to compare it with the x64 original (see "mpqcmp" below)
cmake -S . -B build64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-x86_64.cmake -DREDIVIVUS_TOOLS=ON
cmake --build build64 --target mpqcmp

# under wine
tools/MoPaq2024/test/run.sh --orig <dir with the 2024 .exe files> --ours build32 --ours64 build64 --out /tmp/mopaq-cmp
# on a Parallels Windows VM (the out directory must be in the folder shared into the guest)
tools/MoPaq2024/test/run.sh --orig <dir> --ours build32 --ours64 build64 --out ~/code/<somewhere> --vm "Windows 11" \
    --real <dir with the 1.14d Patch_D2.mpq, d2data.mpq, ver-IX86-1.mpq>
```

|File|What it does|
|-|-|
|`gen-inputs.ts`|the inputs, from a fixed seed: text, random and empty files, a file of exactly one sector, one over 16 MB, two PCM `.wav` files, a name with spaces, a non-ASCII name, nested folders, order, hardlink, response and list files, and two throwaway 512-bit RSA keys made fresh each run (one in Signature's key format, one as the CryptoAPI blob `mopaq -s` reads)|
|`cases.cmd`|every case, run once per build in its own copy of the inputs: mopaq with each option and the combinations below, then modump, mocheck, moextract, mounpaq, mpqcmp and mpqcrc on the original mopaq's archives, then the Blizzard archives, then every Signature action. With `--ours64`, the rebuilt side of every mpqcmp case runs the x86_64 mpqcmp|
|`compare.ts`|compares the two sides and writes `report.tsv`; exits 1 on a difference `known.tsv` does not explain|
|`known.tsv`|every expected difference with its class and cause|

The cases cover: mopaq default, wildcard, `-R`, `-r` with and without `-R` (nested folders), `-Z`,
`-c-`, `-e-`, `-x-`, `-b-`, `-l-`, `-C`, `-z0`/`-z1`/`-z2`/`-z3` on real audio, per-extension `-c`/`-e`
flags, `-h`, `-L` per file, `-O1`/`-O2`, `-P`, `-p`, `-o`, `-n`, a response file, `-a`, `-d`, `-t`,
`-f`/`-ff`/`-fc`, `-q`, `-v`, the 17 MB file with and without zlib, `-s` signing, an archive with a
file added after signing, archives inside archives, a non-ASCII name and two error cases. The readers
run on 31 of those archives; mpqcmp with `-c-`, `-d-`, `-o`, `-v`, `-r-`, `-l`; modump with `-d0`..`-d4`,
`-v`, `-r`, `-x`, `-l`; mounpaq with `-c`, `-l`, `-v`, `-q`; moextract with an external listfile. Signature
runs all nine actions, and each build verifies what the other signed and signs with the key the other
made.

Masked before comparing, each for the reason given in `compare.ts`: the `__DATE__` in the banners,
`bin\orig` against `bin\ours` (or `bin\ours64`) in echoed paths, the time `modump -v` took, the numbers `Signature
Random` and `MakeKey` draw (same shape and length required, key files the same size), and `mopaq -C`
archives (same size required; see below).

## Results on Windows, 2026-12-10

Windows 11 (ARM64, the x64 originals and the i686 and x64 rebuilds all emulated), the 2024 release builds
against the rebuild of this branch, mpqcmp from the x86_64 build. 300 cases and the 250 files they
wrote: 550 comparisons. 448 byte-identical, 100 identical after the masks above, 2 different. Both are
explained and neither is a defect in the reconstruction:

|Class|Rows|Where|Cause|
|-|-|-|-|
|original bug|2|mopaq, non-ASCII name (`w43.mpq`, `w44.mpq`)|signed-char hash index, below|

Under wine (same inputs): 547 comparisons, 445 byte-identical, 95 after masks, 7 different. The same 2
rows, plus 5 that are identical on Windows (`known.tsv` class `wine`): three modump and two mpqcmp runs
that fault after printing, where wine loses the original's unflushed stdout and not the rebuild's.

The previous run (2026-12-09, before the fixes below) had 85 different rows: 71 for `/` in names, 2 for
`SFileAuthenticateArchive`, 10 for the x64 mpqcmp fault and the same 2 non-ASCII rows.

### `/` in archived names

mopaq stores the names it finds by recursion or `-r` with `/` (`sub/a1.txt`, `in/sub/deep/b2.txt`), and
hashes them as written (Mopaq-API `Hash` upper-cases and nothing else). The probes (`u09`..`u14`) show
what the two SFiles do with a name:

|Stored|Asked|2024 SFile|1.14d SFile|Rebuild|
|-|-|-|-|-|
|`sub/a1.txt`|`sub/a1.txt`|not found|found|not found|
|`sub/a1.txt`|`sub\a1.txt`|not found|not found|not found|
|`data\global\excel\armor.txt` (Patch_D2.mpq)|`data\global\excel\armor.txt`|found|found|found|
|`data\global\excel\armor.txt`|`data/global/excel/armor.txt`|found|not found|found|

The 2024 SFile hashes a name through `NormalizationTable`, which upper-cases `a`-`z` and turns `/` into
`\` (`NormalizationTablePreserveSeparators` keeps `/`, but only for search flag 0x10000, which no tool
passes). The 1.14d `SFILE_Hash` (Source/Storm/Source/SFile.cpp) upper-cases only. `compat/SFile.cpp`
turns `/` into `\` in the names `SFileOpenFile`, `SFileOpenFileEx`, `SFileOpenFileAsArchive` and
`SFileLoadFileEx` pass on, so the rebuild behaves as 2024 in all four probes: moextract reports `Can't
find file` for every name mopaq stored with `/` and goes on, and mpqcmp lists them the same way.
`Source/Storm` is unchanged.

### SFileAuthenticateArchive

Both the 1.14d and the 2024 `SFileAuthenticateArchive` read the weak-signature public key from a
`BLIZZARDKEY` resource of type 256 in the module `StormGetInstance` returns, which is the executable.
The 2024 `mocheck.exe` carries it (its PDB lists `mocheck.res`); the other 2024 tools do not, and none
of them calls the function. `mocheck/mocheck.rc` gives the rebuilt mocheck the same resources: the key,
an 84-byte CryptoAPI `PUBLICKEYBLOB` (512-bit RSA), and the string table entry 1 the original has. The
key is the same 84 bytes as the `BLIZZARDKEY` resource of the 1.13c `Storm.dll`. The 1.14d `Game.exe`,
which links Storm in, has no `BLIZZARDKEY` resource and the key is nowhere in its image, so the 1.14d
game and the tree's `d2.exe` both report 0 (unable to authenticate) for every archive; BnClient accepts
0. With the resource, the rebuilt mocheck reports 2 (bad signature) for the archive `mopaq -s` signed
with the test key and 5 (authentic Blizzard file) for `ver-IX86-1.mpq`, as the originals do.

### mpqcmp: the x64 original faults

The 2024 `mpqcmp.exe` (and `mpqcmpd`/`mpqcmpae`) dies with an access violation in nearly every
comparison: Fault offset 0x386e in the release build, `MpqCmp::s_ScanListFile`, mpqcmp.cpp line 704
by the debug build's PDB (`if ((be1->flags & 0xFF00) && suffix)`). The loop marks every hash entry it has
matched with block 0xFFFFFFFF, and line 703 indexes the block table with it before line 727 checks for
that marker. On x64 the unsigned index is zero-extended, so the read lands 64 GB past the table. All
2024 builds of the tools are x64; there is no 32-bit original to compare the i686 rebuild with.

So the harness compares mpqcmp x64 against x64 (`--ours64`): the rebuilt x64 mpqcmp faults at the same
place, with the same exit code (0xC0000005) and the same output before it, in the ten `c` cases where the
original faults, and gives the same output in the rest (`c04`, `c08`, the Blizzard archives).

The i686 rebuild does not fault: there the same index wraps to 16 bytes before the block table, the
read succeeds, and the comparison goes on to the right answer (`No differences found (12 files
checked)` for `c01`, the `+`/`-` lists for the others). That was measured on 2026-12-09 and is the
reason the ten rows differed then.

### Non-ASCII names

Mopaq-API `Hash` indexes `s_hashsource[hashtype][origchar]` with a signed `char`. For a byte of 0x80 or
more the index is negative: hash types 1 and 2 (the two check values) read the previous row of the
table and agree, hash type 0 (the hash-table slot) reads the 512 bytes before the table. In the 2024
`mopaq.exe` those bytes are the end of SLog's `s_defaultdir` (`wchar_t[260]`, `.data` offset 0xB750,
module `SLog.obj`, ending 0xC8 bytes before `s_hashsource`), which only `SLogSetDefaultDirectory` writes
and nothing in mopaq calls: they read zero, deterministically, and the name `naïve üñi.txt` lands in
slot 5 of 16. In the rebuild the same bytes are mopaq's own `ShowStatus` buffer (the last status line),
and the name lands in slot 7. The archives differ in the hash table only. Placing a zero-filled object
before the table would make them agree, but that is copying a neighbour of the original's link layout,
not source, so the rows stay in `known.tsv`. The 2024 SFile indexes with an unsigned byte, so neither
build's reader finds such a file by name.

### Same in both, and worth knowing

- `mopaq -C` (compatible compression) writes uninitialised heap for every compressed sector: the
  deprecated `Compress()` returns a size without writing its output. The original's own `-C` archive
  does not extract to its inputs (mocheck: "Files don't match"). The rebuild does the same.
- `modump` on an archive without a listfile faults in `DumpFileData_v0` at modump.cpp:1390: `HashToName`
  returns NULL for a name it does not know and `name[0]` reads it. Both builds. Under wine only, the
  original loses the stdout it had not flushed and the rebuild does not (three `wine` rows in
  `known.tsv`); on Windows the output is identical.
- `moextract -v <archive>` fails with "Unable to open list file '(listfile)'": the flag only works after
  the archive name. Both builds.
- `mopaq -r -R in\*` adds the files of a subfolder twice and reports a hash collision. Both builds.
- Under wine `Signature MakeKey` and `Random` fail in both builds: there is no default CryptoAPI key
  container. On Windows `run.sh` creates one for SYSTEM when there is none and deletes it afterwards;
  then both work, the output has the same shape, and each build verifies files the other signed with
  keys the other made.
