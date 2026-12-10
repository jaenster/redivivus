// Ours, not original: the Storm calls the 2003 Mopaq-API makes, under their Storm names and with the
// signatures BNUpdate.exe (2003-10-16, v2.72) calls them with, and Storm's argument checks.
//
// BNUpdate links a static Storm (0x4089f0-0x420a40). It is library code and is not reconstructed
// here: whatever links the Mopaq-API supplies these functions. In the tree that is the patcher
// (tools/Battle.net/Patcher/compat), which declares the rest of the Storm it calls on top of this
// header and forwards everything to the tree's own 1.14d Storm.
//
// Calling conventions are the 2003 library's: __stdcall, except SStrChrR, which the 2003 library
// passes in ecx/edx (__fastcall: read_file at 0x4215ad passes the string in ecx and '\\' in dl).
#pragma once
#include <windows.h>

#define STORMAPI __stdcall

// SMemAlloc's flag that zero-fills the block.
#define SMEM_FLAG_ZEROMEMORY 0x00000008

// SErr
void STORMAPI SErrSetLastError(DWORD errorcode);

// SMem
void *STORMAPI SMemAlloc(unsigned bytes, const char *filename, int linenumber, unsigned flags);
BOOL STORMAPI SMemFree(void *ptr, const char *filename, int linenumber, unsigned flags);

// SStr
LPSTR __fastcall SStrChrR(LPCSTR string, char ch);
DWORD STORMAPI SStrCopy(LPSTR dest, LPCSTR source, DWORD destsize);
DWORD STORMAPI SStrLen(LPCSTR string);

// SComp
BOOL STORMAPI SCompCompress(LPVOID dest, LPDWORD destsize, LPCVOID source, DWORD sourcesize, DWORD compressiontypes,
                            DWORD hint, DWORD optimization);
BOOL STORMAPI SCompDecompress(LPVOID dest, LPDWORD destsize, LPCVOID source, DWORD sourcesize);

// Storm's argument checks as the release build expands them: every check is evaluated, and if any
// fails the function sets ERROR_INVALID_PARAMETER and returns 0 (VALIDATEENDVOID: returns). The
// checks accumulate an all-ones mask, as the 2003 binaries show: `or reg,-1` for the start and
// `neg; sbb; and` per check (BNUpdate 0x401e40, 0x4041e0, 0x424a90; Prepatch 0x401d80).
// VALIDATEANDBLANK also stores 0 through a pointer that is given, so a caller's out value is
// cleared whether or not the call fails (`or eax,-1; test; jne; xor eax,eax; jmp; mov [ecx],0` at
// BNUpdate 0x4041e0 and 0x424940, Prepatch 0x4023e0).
#define VALIDATEBEGIN       { int storm_valid = -1;
#define VALIDATE(x)         storm_valid &= (x) ? -1 : 0;
#define VALIDATEANDBLANK(x) if (!(x)) storm_valid = 0; else *(x) = 0;
#define VALIDATEEND         if (!storm_valid) { SErrSetLastError(ERROR_INVALID_PARAMETER); return 0; } }
#define VALIDATEENDVOID     if (!storm_valid) { SErrSetLastError(ERROR_INVALID_PARAMETER); return; } }
