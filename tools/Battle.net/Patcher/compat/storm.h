// Ours, not original: the Storm calls BNUpdate.exe (2003-10-16, v2.72) and the 2003 Prepatch stub make,
// under their Storm names and with the signatures the 2003 binaries call them with.
//
// Both binaries link a static Storm (BNUpdate 0x4089f0-0x420a40, Prepatch 0x403240-0x41b680). It is
// library code and is not reconstructed here; Storm.cpp forwards these calls to the tree's own 1.14d
// Storm (Source/Storm) through tools/MoPaq2024/compat/storm114 and compat/storm114/Patcher114.
// README.md lists each function, what the 2003 one does and how it maps.
//
// Calling conventions are the 2003 library's. Everything is __stdcall except SStrPrintf (__cdecl) and
// SStrChr, SStrChrR, SStrStr and SStrStrI, which the 2003 library passes in ecx/edx (__fastcall);
// the 1.14d Storm exports SStrChr and SStrChrR as __stdcall.
#pragma once
#include <windows.h>

#define STORMAPI __stdcall

typedef HANDLE HSARCHIVE;
typedef HANDLE HSFILE;

// SMemAlloc's flag that zero-fills the block.
#define SMEM_FLAG_ZEROMEMORY 0x00000008

// SFileAuthenticateArchive results (*authresult).
#define SFILE_AUTH_UNCHECKED        0           // the handle was not an archive
#define SFILE_AUTH_NO_SIGNATURE     1           // no strong signature and no "(signature)" file
#define SFILE_AUTH_BAD_SIGNATURE    2           // a signature that does not verify
#define SFILE_AUTH_UNKNOWN_KEY      3           // "(signature)" names a key index this Storm does not have
#define SFILE_AUTH_SIGNED           5           // weak signature with BLIZZARDKEY, or the strong signature

// SReg flags.
#define SREG_FLAG_USERSPECIFIC      0x00000001  // HKEY_CURRENT_USER only
#define SREG_FLAG_BATTLENET         0x00000002  // under Software\Battle.net\ (else Software\Blizzard Entertainment\)
#define SREG_FLAG_MACHINEWIDE       0x00000004  // HKEY_LOCAL_MACHINE only (save: write to HKEY_LOCAL_MACHINE)
#define SREG_FLAG_FLUSHTODISK       0x00000008
#define SREG_FLAG_ABSOLUTE          0x00000010  // the key name is not under a base key

typedef BOOL (STORMAPI *SFILEERRORPROC)(LPCSTR filename, DWORD errorcode, DWORD retrycount);

// Storm
void STORMAPI StormInitialize();
BOOL STORMAPI StormDestroy();

// SErr
BOOL STORMAPI SErrDestroy();
BOOL STORMAPI SErrDisplayError(DWORD errorcode, LPCSTR filename, int linenumber, LPCSTR description,
                               BOOL recoverable, UINT exitcode);
BOOL STORMAPI SErrGetErrorStr(DWORD errorcode, LPSTR buffer, DWORD bufferchars);
DWORD STORMAPI SErrGetLastError();
void STORMAPI SErrSetLastError(DWORD errorcode);

// SMem
void *STORMAPI SMemAlloc(unsigned bytes, const char *filename, int linenumber, unsigned flags);
BOOL STORMAPI SMemDestroy();
BOOL STORMAPI SMemFree(void *ptr, const char *filename, int linenumber, unsigned flags);
void *STORMAPI SMemReAlloc(void *ptr, unsigned bytes, const char *filename, int linenumber, unsigned flags);

// SStr
LPSTR __fastcall SStrChr(LPCSTR string, char ch);
LPSTR __fastcall SStrChrR(LPCSTR string, char ch);
int STORMAPI SStrCmp(LPCSTR string1, LPCSTR string2, DWORD maxchars);
int STORMAPI SStrCmpI(LPCSTR string1, LPCSTR string2, DWORD maxchars);
DWORD STORMAPI SStrCopy(LPSTR dest, LPCSTR source, DWORD destsize);
LPSTR STORMAPI SStrDup(LPCSTR string, const char *filename, int linenumber);
DWORD STORMAPI SStrHashHT(LPCSTR string);
DWORD STORMAPI SStrLen(LPCSTR string);
DWORD STORMAPI SStrPack(LPSTR dest, LPCSTR append, DWORD destsize);
DWORD __cdecl SStrPrintf(LPSTR dest, DWORD destsize, LPCSTR format, ...);
LPCSTR __fastcall SStrStr(LPCSTR string, LPCSTR search);
LPCSTR __fastcall SStrStrI(LPCSTR string, LPCSTR search);
void STORMAPI SStrTokenize(LPCSTR *string, LPSTR buffer, DWORD bufferchars, LPCSTR whitespace, BOOL *quoted);

// SFile
BOOL STORMAPI SFileAuthenticateArchive(HSARCHIVE archive, DWORD *authresult);
BOOL STORMAPI SFileCloseArchive(HSARCHIVE archive);
BOOL STORMAPI SFileCloseFile(HSFILE file);
BOOL STORMAPI SFileDestroy();
BOOL STORMAPI SFileLoadFileEx(HSARCHIVE archive, LPCSTR filename, LPVOID *buffer, DWORD *bytes, DWORD extrabytes,
                              DWORD searchscope, LPOVERLAPPED overlapped);
BOOL STORMAPI SFileOpenArchive(LPCSTR archivename, int priority, DWORD flags, HSARCHIVE *handle);
BOOL STORMAPI SFileOpenFileAsArchive(HSARCHIVE archive, LPCSTR filename, int priority, DWORD flags,
                                     HSARCHIVE *handle);
BOOL STORMAPI SFileOpenFileEx(HSARCHIVE archive, LPCSTR filename, DWORD searchscope, HSFILE *handle);
BOOL STORMAPI SFileSetIoErrorMode(DWORD mode, SFILEERRORPROC callback);
void STORMAPI SFileSetLocale(LCID lcid);

// SReg
BOOL STORMAPI SRegDeleteKey(LPCSTR keyname, DWORD flags);
BOOL STORMAPI SRegGetBaseKey(DWORD flags, LPSTR buffer, DWORD buffersize);
BOOL STORMAPI SRegLoadData(LPCSTR keyname, LPCSTR valuename, DWORD flags, LPVOID buffer, DWORD buffersize,
                           DWORD *bytesread);
BOOL STORMAPI SRegLoadString(LPCSTR keyname, LPCSTR valuename, DWORD flags, LPSTR buffer, DWORD bufferchars);
BOOL STORMAPI SRegLoadValue(LPCSTR keyname, LPCSTR valuename, DWORD flags, DWORD *value);
BOOL STORMAPI SRegSaveData(LPCSTR keyname, LPCSTR valuename, DWORD flags, LPCVOID data, DWORD bytes);
BOOL STORMAPI SRegSaveString(LPCSTR keyname, LPCSTR valuename, DWORD flags, LPCSTR string);
BOOL STORMAPI SRegSaveValue(LPCSTR keyname, LPCSTR valuename, DWORD flags, DWORD value);

// SComp, called by the patcher's copy of the Mopaq-API (MPQAPI.cpp), not by the patcher's own units.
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
