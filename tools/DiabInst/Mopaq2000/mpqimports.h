// What the Mopaq-API (MPQAPI.cpp, Sign.cpp, Encrypt.cpp) calls outside itself.
//
// Storm: INSTALL.EXE links a static Storm (0x41e1a0-0x431b50). It is not rebuilt; these are the calls
// as the 1.00 call sites make them (all __stdcall), wired to the tree's 1.14d Storm through
// tools/MoPaq2024/compat/storm114 by ../compat/Storm.cpp and ../compat/StormComp.cpp. SMemAlloc, SMemFree,
// SErrSetLastError and the VALIDATE macros come from ../compat/storm.h.
//
// PKWARE: the Data Compression Library implode (0x41d030 in INSTALL.EXE) that Encrypt.cpp's Compress
// calls. Not rebuilt; the tree has it as Source/Storm/3rdparty/PKWARE/implode.cpp.
#pragma once
#include <windows.h>
#include "storm.h"

// 1.00 INSTALL: 00423dc0. Copies at most destsize - 1 characters and a terminator; returns the
// number of characters copied.
DWORD STORMAPI SStrCopy(LPSTR dest, LPCSTR source, DWORD destsize);
// 1.00 INSTALL: 00423fe0
DWORD STORMAPI SStrLen(LPCSTR string);
// 1.00 INSTALL: 0042ec80. Compression type 8 is PKWARE implode.
BOOL STORMAPI SCompCompress(LPVOID dest, LPDWORD destsize, LPCVOID source, DWORD sourcesize, DWORD compressiontypes,
                            DWORD hint, DWORD optimization);
// 1.00 INSTALL: 0042ee40
BOOL STORMAPI SCompDecompress(LPVOID dest, LPDWORD destsize, LPCVOID source, DWORD sourcesize);

#define SCOMP_TYPE_PKWARE 0x08

// PKWARE DCL (pklib.h): the work buffer size, the literal coding, and implode. 1.00 INSTALL: 0041d030
#define CMP_BUFFER_SIZE 36312
#define CMP_BINARY      0
unsigned int implode(unsigned int (*read_buf)(char *buf, unsigned int *size, void *param),
                     void (*write_buf)(char *buf, unsigned int *size, void *param), char *work_buf, void *param,
                     unsigned int *type, unsigned int *dsize);
