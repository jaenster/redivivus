# MoPaq compat layer (ours, not original)

The MPQ tools in `tools/MoPaq` and `tools/Signature` were written in 2024 against a Storm, an
OsClient, `bc` and `blz` that are not part of this tree. Everything in this directory is our own
code. It provides that 2024 surface, as far as the tools call it, on top of what the tree has:
Redivivus's own **1.14d Storm** (`Source/Storm`), Win32 and the C runtime. No newer Storm is used.

Every function follows what the 2024 callee does at the call sites the tools have. Where the
behaviour was not clear from the call site, it was read from the 2024 debug builds' disassembly and
PDBs (`mopaqd`, `moextractd`, `mpqcmpd`, `Signatured`). Where 1.14d differs, the 2024 behaviour wins
and the row below says so.

## Layout

|Part|What it is|
|-|-|
|`storm114/`|The only code that includes `Source/Storm` headers. It is built with the game's flags and exposes the 1.14d calls under neutral names (`namespace storm114`). It also runs Storm's C++ static initialisers (critical sections and list heads), which the game runs from `Redivivus/d2_static_init.cpp`.|
|`storm.h`, `Storm.cpp`, `SCmd.cpp`, `SFile.cpp`, `STPL.h`|The 2024 Storm API: SMem, SErr, SStr, SCmd, SComp, CRC, SFile, MD5 and the TSList templates.|
|`Os.h`, `Os.cpp`|The 2024 OsClient file and path calls, written over Win32.|
|`bc/`, `bc.cpp`, `StormStartup.h`|`bc`: wmain/`_bcMain`, BC_ASSERT/VALIDATE, path helpers, `bcFunction`, array and string helpers.|
|`blz/`|`blz` streams and `make_unique`, aliased to the standard library.|
|`Sha1.h`, `CryptRSA.h`, `SBig.h`, `Crypt.cpp`|Storm's `Sha1` and `Crypt::RSA`, over the 1.14d Storm's own Sha1 and CryptRSA.|
|`blast.cpp`|The zlib-contrib blast 1.3 entry, adapted onto the blast 1.2 in `3rdparty/blast`.|
|`seh.h`|`__try`/`__leave`/`__finally` for g++.|
|`cdecl_procs.*`|`__cdecl` trampolines for the CryptoAPI pointers in `src/sign.cpp`, used on x86 only.|
|`pch.h`, `Signature/pch.h`, `Signature/EnginePch.h`|Stand-ins for precompiled headers that were not recovered.|

## Function map

|Compat function|2024 callee it stands in for|How it maps onto the 1.14d Storm|
|-|-|-|
|`SMemAlloc`|SMemOsClient `SMemAlloc(u64, file, line, flags)`: a size of 0 is taken as 1, flag 8 zero-fills|`Storm::Source::SMem::SMemAlloc`|
|`SMemFree`|`SMemFree`: freeing NULL returns true|`SMemFree`; 1.14d returns false on NULL and sets an error, so compat handles NULL first|
|`SMemReAlloc`|`SMemReAlloc`: flag 8 ignored, NULL allocates, a size of 0 frees|`SMemReAlloc`, with the 2024 edge cases handled in compat|
|`operator new`/`delete` (all forms)|SMemNew: forwards to SMemAlloc/SMemFree with flags 0, retries through the new_handler|SMem as above|
|`SErrSetLastError`, `SErrGetLastError`|SErr|`SErrSetLastError`; the 1.14d last-error global|
|`SErrDisplayAppFatal(file, line, fmt, ...)`|Formats the text, shows the fatal box, exits with 1|`SErrDisplayError(0x85100084, file, line, text, 0, 1)` then `ExitProcess(1)`|
|`StormExitProcess`|`ExitProcess`|Win32|
|`SStrCopySafe`, `SStrCatSafe`, `SStrCopyAdv`|SStr.inl: truncating copies that return `strlen(src)` and advance `destsize`|CRT. `SStrCopyAdv` also has an `unsigned __int64&` overload, because `size_t` is 64 bits in 2024 and 32 here|
|`SStrPrintf`, `SStrVPrintf`|`_vsnprintf`, clamped to `n-1`, returns the count written|CRT|
|`SStrTokenize`|SStr tokenizer|`Storm::Source::SSTR::SStrTokenize`|
|`SStrToUnsigned`|Decimal digits from the first character; no sign, no whitespace; wraps on overflow|Written in compat (2024 SStr.cpp:790)|
|`SStrUpper`, `SStrCmpI`, `SStrNCmpI`, `SStrStrI`, `SStrChr(R)`, `SStrLen`|SStr.inl|CRT|
|`SCmdRegisterArgument`|2024 checks first: name shorter than 24 characters, a variable size, a name on flag arguments, a 4-byte bool. On failure it sets error 87 and returns 0|`Storm::Source::SCmdRegisterArgument` with a stdcall trampoline per registration (64 slots). The trampoline turns the 1.14d 28-byte `CMDPARAMS` into the 2024 `_CMDPARAMS` and calls the tool's cdecl callback|
|`SCmdProcessCommandLine`|Reads `GetCommandLineW` as UTF-8. Only `-` starts a flag; `SCMD_IGNORE_UNKNOWN_ARGS` skips unknown arguments|`Storm::Source::SCmdProcess` on the UTF-8 line. Tokens that were quoted or start with `/` are quoted again, so that 1.14d does not take `/x` as a flag. The extra and error callbacks go through stdcall trampolines|
|`SCompCompress`|`SCompCompressEx`: a chain of compressors. 2024 `PkwareCompress` is a stub that always fails, and a failed stage abandons the chain, so any request that includes PKWARE stores the data unchanged|`SComp::SCompCompress` for every other type. A request with PKWARE (`0x08`) is copied unchanged, as 2024 does; 1.14d would implode it|
|`SCompDecompress`|SComp|`SComp::SCompDecompress`|
|`CrcBuffer`|CRC.obj: CRC-32 in stages (1 init, 2 data, 4 finish)|Written in compat|
|`SFileOpenArchive`, `SFileCloseArchive`, `SFileOpenFile(Ex)`, `SFileOpenFileAsArchive`, `SFileCloseFile`, `SFileReadFile`, `SFileGetFileSize`, `SFileSetFilePointer`, `SFileLoadFileEx`, `SFileEnableDirectAccess`, `SFileSetBasePath`, `SFileSetLocale`, `SFileAuthenticateArchive`|SFile|The 1.14d functions of the same name, with casts|
|`SFileGetFileTime`|SFile|1.14d's internal `SFILE_GetFileTimestamp`, which behaves the same|
|`SFileGetFileCrc`|SFile: the `(attributes)` CRC of an archived file; 0 for a disk file|Read from the 1.14d block entry (`D2MPQBlockEntryStrc::dwCRC32`); 1.14d has no export for it|
|`SFileCalcFileCrc`|Opens the disk file (share 3), reads it in 0x8000-byte chunks, CRC-32; 0 on failure|Written in compat. The 1.14d one in `Source/Storm/Source/SFile.cpp` never returns its result|
|`SFileReopenFileNative`|Refuses an entry with any of the flags 0x1ff00. Otherwise opens the loose file, or the archive positioned at the entry's data|Path and offset come from the 1.14d file record (`szFilePath`, or archive path plus `nArchiveOffset + dwFilePos`). It opens with `OsCreateFile`|
|`MD5` class|SFileCommon.h, 16 bytes|Header only|
|`TSList`, `TSLink`, `LIST_IS_TERM`|STPL.H: terminator tagged with the low bit; `NewNode` zeroes and links|Header only|
|`Sha1::Initialize/Append/Finalize`|Storm Sha1.cpp, plain SHA-1|1.14d `Sha1_Initialize/Append/Finalize` (`Source/Storm/Source/Crypt.cpp`). An append of more than 4 GB goes in pieces|
|`Crypt::RSA::Prepare/Process`|CryptRSA.cpp: `data = data^exp mod n` in place (little-endian), returns whether the input was below the modulus|1.14d `CryptRSA_Prepare/Process`. The below-modulus check is written in compat, because 1.14d has no `SBigCompare` export|
|`OsCreateFile`, `OsCloseFile`, `OsReadFile`, `OsWriteFile`, `OsGetFileSize`, `OsSetFilePointer`, `OsGetFileTime`, `OsSetFileTime`, `OsGetFileAttributes`, `OsDeleteFile`, `OsFileExists`, `OsCopyFile`, `OsCreateDirectory`, `OsGetCurrentDirectory`, `OsGetFullPathName`, `OsPathReplaceExtension`, `OsIterateFiles`, `OsFOpen`, `OsGetAsyncTimeMsPrecise`|OsClient W32: UTF-8 paths, Win32 constants passed through, `OsReadFile` retried 3 times on error 0x6F8/8, `OsGetFileSize` returns its second argument on error, `OsIterateFiles` adds a `\` only to a non-empty directory and filters on `(attributes & mask) == value`|Win32 (none of these exist in 1.14d)|
|`wmain`, `_bcMain`|bc main.win32.inl: the arguments become UTF-8, then `bcMain(argc, argv)` runs; nothing else is set up|CRT `__p___argc`/`__p___wargv`|
|`BC_ASSERT`, `BC_ASSERT_MESSAGE`, `VALIDATEBEGIN`/`VALIDATE`/`VALIDATEEND`|bc debug.h. The release tools have the reports compiled out, but VALIDATE still tests and returns 0 with error 87|`MOPAQ_ASSERTS=ON` gives the assert-enabled build (the `*ae.exe` builds). The default is the release build|
|`bcNormalizePath`, `bcConcatPath`, `bcIsRootPath`|bc path.cpp: `/` separators; `.` and empty elements dropped; `..` folded; only a drive letter lowercased|Written in compat, step for step|
|`bcCountOf`, `bcClear`, `bcStrCmpI`, `bcFunction`|bc headers|Header only (`bcFunction` wraps `std::function`)|
|`blz::cout`, `cerr`, `endl`, `make_unique`|blz iostream/memory|`std::` equivalents, synchronised with stdio|
|`blast` (6 arguments)|zlib contrib blast 1.3|`3rdparty/blast` 1.2. Every caller passes NULL for `left` and `in`, and with NULL the two versions decode the same|

## Differences that remain

- `__finally` blocks (`seh.h`, used in `src/sign.cpp`) run on normal exit and on `__leave`, but not
  while an exception unwinds. If an access violation happens inside `SignFile`, the "Blizzard_Storm"
  key container and the file mapping are left behind; the 2024 build cleans them up.
- On x86, `src/sign.cpp` gets `__cdecl` trampolines from `GetProcAddress` (`cdecl_procs.cpp`). The
  source declares its CryptoAPI pointers without a calling convention, which only works on x64.
- The 2024 SFile turns `/` into `\` before it hashes a name; the 1.14d SFile hashes the name as given.
  mopaq stores nested names with `/`, so the originals cannot open them by name and the rebuild can;
  a Blizzard name stored with `\` opens under `/` in the originals only. Measured on Windows, see
  ../test/README.md.
- `SFileAuthenticateArchive` (1.14d) loads the weak-signature key from a `BLIZZARDKEY` resource the
  tools do not carry, so it reports "unable to authenticate" where 2024 reports a bad or authentic
  signature.
