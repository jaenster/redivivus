# MoPaq and Signature against the originals

`run.sh` runs the 2024 executables and the rebuilt ones on the same inputs and compares what each
wrote, byte for byte: archives, extracted trees, signed files, keys, stdout and stderr, exit codes.

```sh
# build the rebuilt tools (i686, the target)
cmake -S . -B build32 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
cmake --build build32 --target mopaq modump mocheck moextract mounpaq mpqcmp mpqcrc Signature

# under wine
tools/MoPaq/test/run.sh --orig <dir with the 2024 .exe files> --ours build32 --out /tmp/mopaq-cmp
# on a Parallels Windows VM (the out directory must be in the folder shared into the guest)
tools/MoPaq/test/run.sh --orig <dir> --ours build32 --out ~/code/<somewhere> --vm "Windows 11" \
    --real <dir with the 1.14d Patch_D2.mpq, d2data.mpq, ver-IX86-1.mpq>
```

|File|What it does|
|-|-|
|`gen-inputs.ts`|the inputs, from a fixed seed: text, random and empty files, a file of exactly one sector, one over 16 MB, two PCM `.wav` files, a name with spaces, a non-ASCII name, nested folders, order, hardlink, response and list files, and two throwaway 512-bit RSA keys made fresh each run (one in Signature's key format, one as the CryptoAPI blob `mopaq -s` reads)|
|`cases.cmd`|every case, run once per build in its own copy of the inputs: mopaq with each option and the combinations below, then modump, mocheck, moextract, mounpaq, mpqcmp and mpqcrc on the original mopaq's archives, then the Blizzard archives, then every Signature action|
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
`bin\orig` against `bin\ours` in echoed paths, the time `modump -v` took, the numbers `Signature
Random` and `MakeKey` draw (same shape and length required, key files the same size), and `mopaq -C`
archives (same size required; see below).

## Results on Windows, 2026-12-09

Windows 11 (ARM64, the x64 originals and the i686 rebuild both emulated), the 2024 release builds
against the rebuild of `origin/main` plus the commit that adds this harness. 300 cases and the 250 files
they wrote: 550 comparisons. 368 byte-identical, 97 identical after the masks above, 85 different. All
85 are explained, none is a defect in the reconstruction:

|Class|Rows|Where|Cause|
|-|-|-|-|
|1.14d Storm|71|moextract on every archive with a subfolder, mpqcmp `-l`-less runs, mounpaq probes|`/` in names, below|
|1.14d Storm|2|mocheck on a signed archive and on `ver-IX86-1.mpq`|`SFileAuthenticateArchive`, below|
|original bug|10|mpqcmp|the x64 original faults, below|
|original bug|2|mopaq, non-ASCII name|signed-char hash index, below|

### `/` in archived names

mopaq stores the names it finds by recursion or `-r` with `/` (`sub/a1.txt`, `in/sub/deep/b2.txt`), and
hashes them as written (Mopaq-API `Hash` upper-cases and nothing else). The probes (`u09`..`u14`) show
what the two SFiles do with a name:

|Stored|Asked|2024 SFile|1.14d SFile|
|-|-|-|-|
|`sub/a1.txt`|`sub/a1.txt`|not found|found|
|`sub/a1.txt`|`sub\a1.txt`|not found|not found|
|`data\global\excel\armor.txt` (Patch_D2.mpq)|`data\global\excel\armor.txt`|found|found|
|`data\global\excel\armor.txt`|`data/global/excel/armor.txt`|found|not found|

So the 2024 SFile turns `/` into `\` before it hashes a name, and the 1.14d `SFILE_Hash`
(Source/Storm/Source/SFile.cpp) hashes the name as given. With the originals, a name mopaq stored with
`/` cannot be opened by name at all: moextract prints `Can't find file` for each one and goes on. The
rebuild opens it, then moextract cannot create the file because the subfolder does not exist (it
creates folders only at `\`), and it stops there with exit code 1. mpqcmp's `+`/`-` lists differ for the
same reason. The 2024 behaviour could be reproduced in `compat/SFile.cpp` by turning `/` into `\` in the
names `SFileOpenFile`, `SFileOpenFileEx`, `SFileOpenFileAsArchive` and `SFileLoadFileEx` pass on; that
is left for now.

### SFileAuthenticateArchive

The 1.14d `SFileAuthenticateArchive` reads the weak-signature public key from a `BLIZZARDKEY` resource
of type 256 in the Storm module. The tools carry no such resource, so it returns 0 (unable to
authenticate) where the 2024 Storm, which has the key built in, returns 2 (bad signature) for the
archive `mopaq -s` signed with the test key and 5 (authentic Blizzard file) for `ver-IX86-1.mpq`. For
`Patch_D2.mpq` and `d2data.mpq` both report the same.

### mpqcmp: the x64 original faults

The 2024 `mpqcmp.exe` (and `mpqcmpd`/`mpqcmpae`) dies with an access violation in nearly every
comparison: Fault offset 0x386e in the release build, `MpqCmp::s_ScanListFile`, mpqcmp.cpp line 704
by the debug build's PDB (`if ((be1->flags & 0xFF00) && suffix)`). The loop marks every hash entry it has
matched with block 0xFFFFFFFF, and line 703 indexes the block table with it before line 727 checks for
that marker. On x64 the unsigned index is zero-extended, so the read lands 64 GB past the table. In the
i686 rebuild the same index wraps to 16 bytes before the table, the read succeeds, and the comparison
goes on to the right answer. The rebuild built for x64 faults the same way (under wine), so this is the original
source's defect, not the reconstruction's.

### Non-ASCII names

Mopaq-API `Hash` indexes `s_hashsource[hashtype][origchar]` with a signed `char`. For a byte of 0x80 or
more the index is negative: hash types 1 and 2 (the two check values) read the previous row of the
table and agree, hash type 0 (the hash-table slot) reads memory before the table, which holds different
data in every build. The file lands in a different slot, so the archives differ in the hash table only.
The 2024 SFile indexes with an unsigned byte, so neither build's reader finds such a file by name.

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
