# Patcher compat: the 2003 Storm on top of the 1.14d one

BNUpdate.exe (2003-10-16, "v2.72") and the Prepatch stub (2003-09-10, "v2.70") each link a
static Storm (BNUpdate's is built 2003-10-11, like the 1.10f Storm.dll). That Storm is library
code and is not reconstructed. The patcher calls it through `storm.h` (which includes the Mopaq-API's `tools/MoPaq/h/storm/storm.h` for the calls the library makes too), and `Storm.cpp` forwards each call to the
tree's own 1.14d Storm (`Source/Storm`):

- most calls go through `tools/compat/storm114`;
- the calls that layer does not expose (SReg, SStrHashHT, SStrChr, SStrCmp, SMemDestroy,
  SErrDisplayError) go through `storm114/Patcher114.cpp`.

`Patcher114.cpp` is the only unit here that includes `Source/Storm` headers. Build it like the MoPaq
`storm114` unit, with `TOOLS_D2_FLAGS`, the D2 defines and the tree root on the include path. Link
`$<LINK_GROUP:RESCAN,ToolsStorm114,ToolsStorm,ToolsStormSupport>` the way `tools/DiabInst` does.

## Which calls the patcher makes

Both binaries call only what `storm.h` declares.

- BNUpdate calls SMem, SStr, SErr, SFile and SReg.
- The Prepatch calls a subset, plus StormInitialize/StormDestroy and SRegDeleteKey.
- The patcher's own copy of the Mopaq API also calls SCompCompress/SCompDecompress and the PKWARE
  implode. That copy is a separate unit.

The patcher never calls SFileReadFile, SFileGetFileSize or SFileSetFilePointer. It reads every member
with SFileLoadFileEx.

## Differences

|Function|2003|How it maps|
|-|-|-|
|SStrChr, SStrChrR|register convention (ecx = string, dl = char, `ret` with no stack args)|declared `__fastcall`; forwards to the 1.14d `__stdcall` exports|
|SStrStr, SStrStrI|register convention; return the first position where `search` matches over its full length, or NULL|written here with SStrLen + SStrCmp/SStrCmpI, because 1.14d has neither function|
|SStrDup|`(string, file, line)`; the block is allocated under the caller's file and line|written here, because the 1.14d SStrDup takes the string only|
|SStrPrintf|`__cdecl`. Calls `_vsnprintf`, or `vsprintf` when the size is 0x7fffffff; truncates to size-1 and terminates. Storm's own formatter is linked, but the switch that would select it is never set|same logic as 1.14d; forwards to `storm114::StrVPrintf`|
|SStrCmp, SStrCmpI, SStrCopy, SStrPack, SStrLen, SStrTokenize|same as 1.14d|forwarded|
|SStrHashHT|case- and slash-folded Jenkins lookup2 hash with seed 0|same as 1.14d; forwarded|
|SMemAlloc/Free/ReAlloc/Destroy|same entry points; 2003 tags blocks with the caller's file and line|forwarded|
|SErrDisplayError|6 args. The patcher passes `(SErrGetLastError(), text, -1, 0, 0, 1)`. Shows the dialog, writes a crash log under `Errors\`, then TerminateProcess|forwarded. The 1.14d version shows the dialog and terminates but has no log writer, so **the `Errors\` crash log is not reproduced**|
|SErrDestroy|frees the handler and message-source lists at exit|returns TRUE: 1.14d has no SErrDestroy, and nothing survives exit|
|SErrGetErrorStr, SErrGetLastError, SErrSetLastError|same as 1.14d|forwarded|
|SFileOpenArchive|header search on every 512-byte boundary from offset 0. Needs `MPQ\x1a` with header size >= 0x20 and fails when offset + 0x20 >= file size. Block file positions become absolute by adding the archive offset. Flag 1 is the CD check. Unaligned data gives last error 0x8510006c|same code in 1.14d; forwarded|
|SFileAuthenticateArchive|described in the next section|same as 1.14d; forwarded|
|SFileLoadFileEx|7 args. The buffer comes from SMemAlloc plus `extrabytes` zeroed bytes, and is freed by the caller with SMemFree|forwarded|
|SFileOpenFileEx, SFileOpenFileAsArchive, SFileCloseArchive, SFileCloseFile, SFileDestroy, SFileSetIoErrorMode|same as 1.14d|forwarded|
|SFileSetLocale|takes an `LCID` (DWORD)|1.14d takes 16 bits; the high word is dropped, and LANGIDs never use it|
|SRegGetBaseKey, SRegLoad*/SRegSave*|same as 1.14d (flag bits listed in `storm.h`). SRegSaveData's type is `((flags & 0x80) \| 0x60) >> 5`|forwarded|
|SRegDeleteKey|`(keyname, flags)`. Deletes in HKCU unless flag 4 and in HKLM unless flag 1. Success in either hive counts as success; otherwise the first nonzero error becomes the last error|written here over Win32, because 1.14d has only SRegDeleteValue|
|SCompCompress|7 args. Codecs: 0x40/0x80 ADPCM, 0x01 Huffman, 0x02 zlib (1.1.4, `__fastcall` build), 0x08 PKWARE. No bzip2|forwarded; 1.14d has the same five codecs|
|SCompDecompress|4 args. Wraps the internal 5-argument decompressor with a last argument of 0|forwarded; 1.14d's export has the 5-argument shape|
|StormInitialize|SStr tables and SErr options|calls SStrInitialize. The 1.14d static initialisers in `storm114` set up the rest|
|StormDestroy|every linked module's destroy, including SCmd and SEvt|calls FileDestroy and EvtDestroy. The other modules hold nothing the patcher created|
|SCmd|linked into the Prepatch only through StormDestroy; never called|not declared|

The 2003 argument checks behave like the 1.14d ones: every check is evaluated, and a failure sets
ERROR_INVALID_PARAMETER and returns 0. A few internal 2003 paths dereference without a check; none of
these is reachable from the patcher's call sites.

## Authentication

Both the 2003 SFileAuthenticateArchive and the 1.14d one do the following:

1. **Strong signature.** It is checked first, through SFileAuthenticateArchiveEx.
   - The key is a built-in 2048-bit RSA modulus with exponent 0x10001. The modulus is byte-identical
     in 2003 and 1.14d.
   - The check covers `archiveSize` bytes from the archive offset. The signature follows them, behind
     an `NGIS` tag.
   - A valid signature gives result 5. If it is missing or invalid, the weak check runs.
2. **Weak signature.** It is the `(signature)` member.
   - The result is 1 (error 0x4dc) when the member is missing.
   - The result is 2 when the member is compressed or encrypted (flags & 0x1ff00), is 8 bytes or
     shorter, or sits at position 0.
   - The result is 3 when the key index in its first dword is not 0.
   - Otherwise the result is 5 if the signature verifies, else 2.
   - The key is the `BLIZZARDKEY` resource (type 256) of the executable: an 84-byte CryptoAPI
     PUBLICKEYBLOB holding a 512-bit RSA key. 2003 finds it with `GetModuleHandle(NULL)`; 1.14d uses
     `StormGetInstance()`, which returns the same handle.
   - The provider is CryptoAPI ("Microsoft Base Cryptographic Provider v1.0").
   - The digest is MD5 over three spans:
     - from the archive offset up to the `(signature)` data;
     - zeros in place of the signature bytes;
     - the rest, up to archive offset + archive size.
   - CryptVerifySignature checks the signature bytes after their 8-byte header.

The callers in both BNUpdate and the Prepatch accept result 0 (not an archive) and results of 5 or
more. They reject results 1 to 4.

The executable stub is not covered by either signature. A rebuilt stub with the MPQ appended
therefore authenticates when three conditions hold:

- the stub carries the same `BLIZZARDKEY` resource;
- the MPQ starts on a 512-byte boundary;
- the MPQ bytes are unchanged.

The weak digest runs from the archive offset, so any padding before the MPQ is not covered either. All
the 2003 patch MPQs checked (D2Patch_110, D2Patch_114d) have only the weak signature. D2Patch_114d
also carries trailing data after `archiveSize`, which neither check reads.

Checked under wine with a test exe that links this layer and carries the `BLIZZARDKEY` resource:

|Input|Compat|Original Prepatch|
|-|-|-|
|D2Patch_110.mpq|opens, result 5, prepatch.lst matches (59 bytes), BNUpdate.exe extracts|n/a|
|D2Patch_110.exe (stub + MPQ, byte-identical to the shipped exe)|opens at 0x29000, result 5|"Prepatch successful"; extracts the same BNUpdate.exe (same MD5)|
|own exe + MPQ appended at a 512-byte boundary|result 5|n/a|
|own exe + MPQ 3 bytes off the boundary|open fails, 0x8510006c|n/a|
|one MPQ data byte flipped|result 2|"ERROR: unable to authenticate archive"|
|one stub byte flipped|result 5|n/a|
|D2Patch_114d.mpq|result 5, prepatch.lst 63 bytes|n/a|
