// common.h (ours): what C:\Src\Battle.net\Patcher\common\ gives both patcher programs - the first
// object of both links (shared.cpp, ours) and the four units both link from the common library:
// logfile.cpp and util.cpp (attested by __FILE__), registry.cpp and path.cpp (ours). Function names
// are ours. Where a function is in both programs its two addresses are given; the masked code is
// identical unless a comment says otherwise.
//
// Include root: tools/Battle.net/Patcher.
#pragma once
#include <windows.h>
#include "compat/storm.h"
#include "common/stpl.h"

// A variable some units never read. GCC would warn about it; MSVC 6 has no attribute for it.
#ifdef __GNUC__
#define PATCHER_UNUSED __attribute__((unused))
#else
#define PATCHER_UNUSED
#endif

// Every unit of both programs has its own copy of a float +inf, initialised at startup from a
// constant at the start of the unit's read-only data: a header every unit includes defines it. The
// rebuild keeps one per unit so each unit has its initialiser, as in the binaries.
static const union { DWORD bits; float value; } s_infbits = { 0x7f800000 };
PATCHER_UNUSED static float s_inf = s_infbits.value;

// The global operators go to SMem with the tags "new"/-1 and "delete"/-1. Both tag strings sit in
// shared.cpp's data, so both operators are defined there; operator new has no copy left in either
// binary (BNUpdate 0x4044d0 has it inlined, which a replacement operator new cannot be in C++).
void *operator new(size_t bytes);                               // inlined in 2003 BNUpdate 0x4044d0
void operator delete(void *ptr) noexcept;                       // 2003 BNUpdate: 0x401040; 2003 Prepatch: 0x401040
void operator delete(void *ptr, size_t bytes) noexcept;         // ours: the C++14 sized form forwards to it

// ---------------------------------------------------------------------------------------------
// shared.cpp - identical code at identical addresses in both programs
// ---------------------------------------------------------------------------------------------
const char *GetUpdateWndClassName();                            // 2003 BNUpdate: 0x401000; 2003 Prepatch: 0x401000
const char *GetUpdateInstanceEventName();                       // 2003 BNUpdate: 0x401010; 2003 Prepatch: 0x401010

// ---------------------------------------------------------------------------------------------
// logfile.cpp (attested, lines 87 and 96)
// ---------------------------------------------------------------------------------------------
// The log is a TSGrowableArray<char> (BNUpdate 0x43c8bc, Prepatch 0x423550) with chunk 0x800, plus a
// flag that stays 1 until anything is appended (BNUpdate 0x42ede8, Prepatch 0x420168).
void LogClear();                                                // 2003 BNUpdate: 0x424470; 2003 Prepatch: 0x4029e0
BOOL LogHasNoWarnings();                                        // 2003 BNUpdate: 0x4244c0; 2003 Prepatch: 0x402a30
void LogSetNoWarnings();                                        // 2003 BNUpdate: 0x4244d0; 2003 Prepatch: 0x402a40
void LogAppend(const char *text);                               // 2003 BNUpdate: 0x4244e0; 2003 Prepatch: 0x402a50
void __cdecl LogPrintf(const char *format, ...);                // 2003 BNUpdate: 0x424640; 2003 Prepatch: 0x402bb0
char *LogCopyText();                                            // 2003 BNUpdate: 0x424680; 2003 Prepatch: 0x402bf0
void LogFreeText(char *text);                                   // 2003 BNUpdate: 0x4246b0; 2003 Prepatch: 0x402c20
BOOL LogSave(const char *filename);                             // 2003 BNUpdate: 0x4246d0; 2003 Prepatch: 0x402c40

// ---------------------------------------------------------------------------------------------
// util.cpp (attested, lines 102 and 134). /OPT:REF keeps a different subset in each program.
// ---------------------------------------------------------------------------------------------
const char *ErrorString(DWORD error);                           // 2003 BNUpdate: 0x424790; 2003 Prepatch: 0x402dd0
void TrimLineEnd(char *text);                                   // 2003 BNUpdate: 0x4247f0; 2003 Prepatch: 0x402e30
const char *LastErrorString();                                  // 2003 BNUpdate: 0x424820; 2003 Prepatch: 0x402e60
BOOL GetVersionInfo(const char *filename, VS_FIXEDFILEINFO *info); // 2003 BNUpdate: 0x424830
BOOL GetExeName(char *buffer, DWORD buffersize);                // 2003 Prepatch: 0x402e70
BOOL GetExeDir(char *buffer, DWORD buffersize);                 // 2003 Prepatch: 0x402eb0
BOOL LoadResourceString(UINT id, char *buffer, int buffersize); // 2003 BNUpdate: 0x424940
BOOL CheckOtherInstance(const char *wndclass, const char *eventname, HANDLE *event); // 2003 BNUpdate: 0x424990; 2003 Prepatch: 0x402ee0

// ---------------------------------------------------------------------------------------------
// registry.cpp (ours). The load wrappers try flags | SREG_FLAG_MACHINEWIDE first, then flags, and
// log a failure, except a missing value when logmissing is FALSE.
// ---------------------------------------------------------------------------------------------
void LogRegistryError(const char *key, const char *value, BOOL saving); // 2003 BNUpdate: 0x424a90; 2003 Prepatch: 0x402fe0
BOOL RegLoadData(const char *key, const char *value, DWORD flags, void *buffer, DWORD buffersize, DWORD *bytes,
                 BOOL logmissing);                                   // 2003 BNUpdate: 0x424b40
BOOL RegLoadString(const char *key, const char *value, DWORD flags, char *buffer, unsigned buffersize,
                   BOOL logmissing);                                 // 2003 BNUpdate: 0x424bc0; 2003 Prepatch: 0x403090
BOOL RegLoadValue(const char *key, const char *value, DWORD flags, DWORD *result, BOOL logmissing); // 2003 BNUpdate: 0x424c40
BOOL RegSaveData(const char *key, const char *value, DWORD flags, const void *data, DWORD bytes); // 2003 BNUpdate: 0x424cb0; 2003 Prepatch: 0x403110
BOOL RegSaveString(const char *key, const char *value, DWORD flags, const char *string); // 2003 Prepatch: 0x403150
BOOL RegSaveValue(const char *key, const char *value, DWORD flags, DWORD data); // 2003 Prepatch: 0x403190

// ---------------------------------------------------------------------------------------------
// path.cpp (ours). The last three are __stdcall in the binaries (ret 4, ret 4, ret 0xc).
// ---------------------------------------------------------------------------------------------
char *FindFileName(const char *path);                           // 2003 BNUpdate: 0x424d10; 2003 Prepatch: 0x402cf0
void __stdcall StripPath(char *path);                           // 2003 BNUpdate: 0x424d40
void __stdcall StripFileName(char *path);                       // 2003 BNUpdate: 0x424d80; 2003 Prepatch: 0x402d20
void __stdcall AppendPath(char *path, const char *name, unsigned pathsize); // 2003 BNUpdate: 0x424db0; 2003 Prepatch: 0x402d50
