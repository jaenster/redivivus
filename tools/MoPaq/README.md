# MoPaq: the Mopaq-API, 2003

Blizzard's Mopaq-API, the library that writes MPQ archives, as `BNUpdate.exe` v2.72 (2003-10-16,
the patcher Diablo II 1.10 to 1.14d ship) links it statically at 0x420a00-0x42436c. The binary
names two of its files, `C:\Src\Tools\MoPaq\src\MPQAPI.cpp` and `C:\Src\Tools\MoPaq\src\SIGN.CPP`,
and this directory is laid out the way those paths put it. It is the Diablo II era revision of the
API and the one the tree treats as `tools/MoPaq`. The other revisions are listed under
[Revisions](#revisions).

This is the library only. No command-line tool of that era survives in any binary we hold: the
`mopaq`, `modump`, `mocheck`, `moextract`, `mounpaq` and `mpqcmp` executables in the tree are 2024
builds and live in [`tools/MoPaq2024`](../MoPaq2024/README.md), with the 2024 library they link.

## Layout

|Path|What it is|
|-|-|
|`src/MPQAPI.cpp`|the archive writer: 41 functions, 0x420a00-0x4230b0. File name attested by its `__FILE__` path|
|`src/SIGN.CPP`|`SignFile` and its helper, 0x423f30-0x424410. File name attested by its `__FILE__` path, upper case as there|
|`src/Encrypt.cpp`|the name hash, the MPQ cipher and the PKWARE compressor call, 7 functions, 0x4230b0-0x4233a0. File name inferred from the same unit of the 2024 library (`encrypt.cpp`)|
|`src/md5c.cpp`|the RFC 1321 reference MD5, 6 functions, 0x4233a0-0x423eb0|
|`src/CRC.cpp`|the CRC-32 kept for `(attributes)`, 1 function, 0x423eb0-0x423f30. File name ours|
|`src/mpqimports.h`|ours: what the library calls outside itself (Storm, the PKWARE implode)|
|`src/pch.h`|ours: a stand-in for the precompiled header `md5c.cpp` includes|
|`h/mpqapi.h`|the API: `MPQCreateArchive`, `MPQCreateFileFromMemory`, `MPQCloseArchive`, ... File name and place as in the 2024 tree (`Tools\MoPaq\h`)|
|`h/md5.h`|`MD5_CTX` and the three MD5 calls|
|`h/storm/storm.h`|ours: the Storm calls the library makes, with the 2003 signatures and conventions, and Storm's argument checks (`VALIDATE`)|
|`h/storm/stpl.h`|ours: Storm's `TSLink` and `TSList` in their 2003 shape. The binary attests Storm's header as `..\..\..\storm\h\stpl.h`, in allocation tags of the patcher's `filelist.cpp`; the real header is not in the binaries|
|`test/`|the byte-for-byte test against the functions inside `BNUpdate.exe` (below)|

`md5c.cpp` is a file of this library, not borrowed: BNUpdate links it inside the library's address
range, between `Encrypt.cpp` and `SIGN.CPP`, and the 2024 build has it in the same `src` folder. Its
text is the same as the 2024 tree's copy; the functions are the same and in the same order.

Function, structure and constant names are ours unless the binary attests them. The binary attests
the two file names above and, by RTTI, `_LISTFILEENTRY` and `_ARCHIVE`. The API and unit names are
those of the 2024 library and of the 1.00 installer's copy, which keep the same functions; the rest
follow them. Each function carries its address as `// 2003 BNUpdate: <address>`, and every
statement that passes `__LINE__` is on the line the binary passes. Blizzard's bugs are kept and
marked where they occur.

## Building

```sh
# with the patcher, from the tree's root
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
cmake --build build --target MoPaqApi bnupdate
# the library alone
cmake -S tools/MoPaq -B build-mopaq -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
cmake --build build-mopaq
```

The target is the static library `MoPaqApi`, i686 only, built with `-Wall -Wextra -Werror`
(`md5c.cpp` with `-w`, as the 2024 tree builds it). A 64-bit configure skips it with a message.

The library has no Storm of its own. It declares the Storm calls it makes and the list templates it
uses (`h/storm/`); as in 2003, whatever links it supplies those functions and the PKWARE implode.
In the tree that is the patcher: its `compat/storm.h` and `common/stpl.h` add the rest of the Storm
it calls on top of `h/storm/`, its `compat/` maps every call onto the tree's 1.14d Storm, and its
`compat/Implode.cpp` supplies the implode.

## Verification

**Behaviour.** `test/run.sh` loads `BNUpdate.exe`'s image into a driver, runs the original
functions and the rebuild on BNUpdate's own call sequence over the members of the 1.10 and 1.14d
patches, and compares the archives byte for byte. All eight archives (fresh 1.10, 1.14d over it,
each with the shipped flags and with `-l`, each with the tree's implode and with the 2003 one) are
identical to the original's. The patcher's harness (`tools/Battle.net/Patcher/test`) covers the
library again as part of whole patch runs.

**Bytes.** The original was compiled by cl 12.00.9044 (VC6 SP5 with the Processor Pack), which is
not available. With VC6 RTM and SP3, the older compilers we have, 16 of the 51 functions of
`MPQAPI.cpp`, `Encrypt.cpp`, `CRC.cpp` and `SIGN.CPP` compile byte-identical and 70.2% of their
bytes match (`md5c.cpp` is not in that count). For comparison, the 2024 tree matches 325 of 325
functions with the compiler its originals were built with. The 2003 figure is a measurement with
the wrong compiler level, not a finished match.

## Revisions

Four copies of the Mopaq-API are reconstructed in the tree. Each is proven against its own binary;
none is derived from another at build time.

|Revision|Where|Reconstructed from|Verified by|
|-|-|-|-|
|2000|`tools/DiabInst/Mopaq2000`|`INSTALL.EXE` of the Diablo II 1.00 retail disc, 0x41b130-0x41d030: 46 functions linked (37 `MPQAPI.cpp`, 2 `Sign.cpp`, 7 `Encrypt.cpp`)|the installer's call sequence through the original functions and the rebuild, six archive pairs byte-identical; the DiabInst harness compares whole installs (`d2sfx.mpq` member by member)|
|2003, canonical here|`tools/MoPaq`|`BNUpdate.exe` v2.72, 0x420a00-0x42436c: 57 functions linked (41 `MPQAPI.cpp`, 7 `Encrypt.cpp`, 6 md5c, 1 CRC, 2 `SIGN.CPP`)|`test/run.sh`, eight archives byte-identical; the patcher harness; VC6 measurement above|
|Mac 1.00|`tools/StarInstaller/Mopaq`|the classic Mac OS Diablo II 1.00 installer (PowerPC). The same 37 `MPQAPI.cpp` functions as the 2000 copy, with byte swapping added|the structural check against the PowerPC code and the native behaviour test (`tools/StarInstaller/test`)|
|2024|`tools/MoPaq2024`|the 2024 release and debug builds of the tools, with their PDBs|325 of 325 functions byte-identical with the original compiler; the tools' harness against the 2024 executables|

The behaviour differences between them, taken from each copy's README:

|Point|2000 (installer)|2003 (patcher)|Mac 1.00|2024|
|-|-|-|-|-|
|Free space|first fit, carved from the front|exact-size reuse, else append|as 2000|exact-size reuse|
|Listfile upkeep|kept up to date unless the open flags lack both 0x24 and 1|dropped at close unless flag 0x80|as 2000|kept only with 0x80|
|Listfile read|bug: counts sectors from the allocated size and decrypts with the key of `(listfile)` whatever the name|both fixed|as 2000|fixed|
|`(attributes)`|not supported|read on open when asked; written only when the close asks (BNUpdate never does)|not supported|kept per archive flag|
|Block entries in memory|16 bytes|44 bytes (CRC, FILETIME, MD5)|16 bytes|44 bytes|
|PKWARE implode|present: flag 0x100 calls the implode directly, 0x200 goes through `SCompCompress` type 8 (the installer uses 0x200)|present, the same two paths (BNUpdate uses 0x100)|present|a stub that returns the input size without writing, so a PKWARE member is wrong|
|Calling convention|API `__stdcall`, internals `__fastcall` (`/Gr`)|API `__stdcall`, internals `__cdecl`|one PowerPC convention|`__cdecl`|
|API shape|`MPQCreateArchive(name, flags, maxfiles)`, `MPQCloseArchive(h, keyfile)`, ANSI paths|`MPQCreateArchive(name, flags, maxfiles, readAttributes, padding)`, `MPQCloseArchive(h, writeAttributes, keyfile)`, ANSI paths|as 2000; failures return `(HARCHIVE)-1`|`MPQCreateArchive(name, flags, minFiles, attribFlags, padding)`, UTF-8 names opened with `CreateFileW`|
|Signing|RSA (`Sign.cpp`)|RSA (`SIGN.CPP`)|a stub that always fails|RSA (`sign.cpp`)|

### 2000 against 2003

The two Windows copies were compared function by function, each pair checked against both original
binaries' disassembly, not only against the two reconstructions. 45 functions pair up by name and
role, and six have no counterpart:

|Class|`MPQAPI.cpp`|`Encrypt.cpp`|`Sign.cpp`|Total|
|-|-|-|-|-|
|identical (the same text but for `__fastcall`, which 2000 gets from `/Gr`)|21|7|2|30|
|cosmetic only (differences of the Storm list templates the two builds include)|3|-|-|3|
|really different|12|-|-|12|
|only in 2000|1|-|-|1|
|only in 2003|5|-|-|5|

Seven of the identical functions differ in the binary only by the block entry's size (0x10 against
0x2c). Of the five only in 2003, four are new (`ReadAdditionalAttributes`,
`WriteAdditionalAttributes`, and `BlockEntryFileToMem`/`BlockEntryMemToFile`, which widen and narrow
the block entries); `MPQSetLocale` is merely not linked in 2000, because the installer never calls
it, and the 2000 code still keeps the locale global it sets. Besides these, 2003 links the CRC
function and md5c's six for the attributes. Not counted on either side: the static list object's
initialiser and destructor thunks and the Storm list template instances, which differ only by the
template header and the optimisation level.

Really different, all in `MPQAPI.cpp`:

- `AllocateFileBlock`: 2000 takes the first free range large enough and carves it from the front (through `get_free_space`); 2003 reuses a free range only on an exact size match, else appends.
- `setup_archive`: the listfile is dropped unless flag 1 (2000) or unless flag 0x80 (2003); 2003 also reads `(attributes)` and holds 44-byte entries.
- `read_file`: 2003 fixes both listfile bugs: the sector count comes from the file size, not the allocated size, and the key from the file's own name, not always `(listfile)`.
- `write_list_file`: 2003 tests the suppress flag first and writes the list under locale 0.
- `MPQCloseArchive`: 2003 takes a third argument, can write `(attributes)` and always deletes the old one.
- `MPQCreateArchive`: 2003 takes five arguments.
- `setup_mpq_file_hdr`: 2003 can pad the archive's start (`padding`).
- `CompactBlockTable`: 2003 can append a block entry for `(attributes)`.
- `WriteBlockTable`: 2003 narrows a copy of the 44-byte entries to the 16 on disk before it encrypts; 2000 encrypts its table in place. The same bytes reach the disk.
- `ProcessBuffer`: 2003 computes the CRC and MD5 of each file.
- `AddFile`: 2003 stores them.
- `add_file_to_list`: 2003 leaves `(attributes)` out of the listfile.

Only in 2000: `get_free_space`, the first-fit search; 2003 does not have it, and neither does 2024.

What differs in behaviour without differing in source: the flags each caller passes (the installer
0x30201 and opens with 4 or 0; BNUpdate 0x101 and 0x20, plus 0x80 with `-l`), `MPQSetLocale`
(BNUpdate calls it), and the build (`/Gr` against `__cdecl`, the compiler version, the Storm list
header each build includes). The `__LINE__` values show the file itself grew between the two builds:
lines common to both moved down 200 to 700 lines, and `read_file`, `AddFile` and `write_list_file`
gained lines inside them. `SIGN.CPP` passes the same lines (92, 204) in both.

So the two copies are revisions of one `MPQAPI.cpp`, not one source: `Encrypt.cpp` and `Sign.cpp`
are the same, and 33 of the 45 paired functions are identical or differ only cosmetically, but the archive logic changed in 12 and
every 2003-only feature hangs on the 44-byte block entry. One source could still build both: a
switch that selects the 2000 behaviour would have to shrink the block entry to 16 bytes, compile out
the attribute functions, `MPQSetLocale`, CRC and md5c, bring `get_free_space` back, put `#if`
branches into the twelve functions above, give `MPQCreateArchive` and `MPQCloseArchive` their
2000 argument lists, make the internals `__fastcall` (or build with `/Gr`), and paper over the two
Storm list template shapes. That is the 2000 revision rebuilt inside the 2003 one; the two copies
stay separate here.
