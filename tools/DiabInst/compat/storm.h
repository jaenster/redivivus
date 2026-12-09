// Ours, not original: the four Storm calls the uninstaller makes, under their Storm names.
//
// DIIUnin.exe links a static Storm (SErr, SMem, SReg and their helpers, 0x405890-0x407840 in the
// 1.00 build). It is library code and is not reconstructed here; Storm.cpp forwards these calls to
// the tree's own 1.14d Storm (Source/Storm) through tools/MoPaq/compat/storm114.
#pragma once
#include <windows.h>

#define STORMAPI __stdcall

// SMemAlloc's flag that zero-fills the block (the uninstaller's list nodes pass it).
#define SMEM_FLAG_ZEROMEMORY 0x00000008

void *STORMAPI SMemAlloc(unsigned bytes, const char *filename, int linenumber, unsigned flags);
BOOL STORMAPI SMemFree(void *ptr, const char *filename, int linenumber, unsigned flags);
void STORMAPI SErrSetLastError(DWORD errorcode);
BOOL STORMAPI SErrGetErrorStr(DWORD errorcode, LPSTR buffer, DWORD bufferchars);

// Storm's argument checks as the release build expands them: every check is evaluated, and if any
// fails the function sets ERROR_INVALID_PARAMETER and returns 0.
#define VALIDATEBEGIN { int storm_valid = 1;
#define VALIDATE(x)   storm_valid &= ((x) != 0);
#define VALIDATEEND   if (!storm_valid) { SErrSetLastError(ERROR_INVALID_PARAMETER); return 0; } }
