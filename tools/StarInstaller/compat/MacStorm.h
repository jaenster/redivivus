// MacStorm.h - ours, not Blizzard's or Apple's header.
//
// What the StarInstaller imports from Blizzard's Mac Storm shared library (the "Storm" CFM
// fragment), declared only for what the installer uses. Mac Storm exports the Storm API (S*)
// plus a Win32 compatibility layer (CreateFile, ReadFile, critical sections, ...) and a few
// Mac-only helpers; the installer calls all three.
//
// Sources for the signatures:
// - S* calls: the tree's Storm (Source/Storm/Storm.h, Source/Storm/Source/SComp.h,
//   Source/StormMac/H/StormApi.h), with fixed-width types.
// - Win32 layer: the documented Win32 prototypes, with our own typedefs. Mac Storm takes ANSI
//   names and exports the plain names (CreateFile, not CreateFileA). ZeroMemory and CopyMemory
//   are real exported functions there, not macros.
// - Mac-only helpers: the tree's reconstruction of Storm's Mac layer (Source/StormMac), and where
//   that has nothing, the installer's own call sites in Ghidra. Those are marked `// inferred:`.
//
// Storm also exports the Metrowerks-mangled global allocation operators, which the installer
// imports: `__nw__FUl` is `operator new(unsigned long)` and `__dl__FPv` is
// `operator delete(void*)`. In C++ they are the ordinary global operators, so nothing is
// declared for them here.
//
// On PowerPC there is one calling convention; STORMAPI is empty.
#pragma once

#include <stdint.h>
#include <stdarg.h>
#include <stddef.h>
// A Windows C library declares _stricmp itself, with its own import attributes (below).
#if defined(_WIN32)
#include <string.h>
#endif

#include "MacToolbox.h"

#ifndef STORMAPI
#define STORMAPI
#endif

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================================
// Win32-shaped types
// ============================================================================================

typedef uint32_t DWORD;
typedef uint16_t WORD;
typedef int32_t LONG;
typedef int32_t BOOL;
typedef uint8_t BYTE;
typedef uint32_t UINT;
typedef void *HANDLE;
typedef DWORD *LPDWORD;
typedef LONG *PLONG;
typedef void *LPVOID;
typedef const void *LPCVOID;
typedef char *LPSTR;
typedef const char *LPCSTR;
typedef BYTE *LPBYTE;

#ifndef MAX_PATH
#define MAX_PATH 260
#endif

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define INVALID_FILE_SIZE ((DWORD)0xFFFFFFFF)
#define INVALID_SET_FILE_POINTER ((DWORD)0xFFFFFFFF)

enum {
    GENERIC_READ = (int32_t)0x80000000,
    GENERIC_WRITE = 0x40000000,
    FILE_SHARE_READ = 0x00000001,
    FILE_SHARE_WRITE = 0x00000002,
    CREATE_NEW = 1,
    CREATE_ALWAYS = 2,
    OPEN_EXISTING = 3,
    OPEN_ALWAYS = 4,
    TRUNCATE_EXISTING = 5,
    FILE_ATTRIBUTE_READONLY = 0x00000001,
    FILE_ATTRIBUTE_NORMAL = 0x00000080,
    FILE_FLAG_SEQUENTIAL_SCAN = 0x08000000,
    FILE_BEGIN = 0,
    FILE_CURRENT = 1,
    FILE_END = 2
};

enum {
    ERROR_SUCCESS = 0,
    ERROR_FILE_NOT_FOUND = 2,
    ERROR_PATH_NOT_FOUND = 3,
    ERROR_ACCESS_DENIED = 5,
    ERROR_INVALID_HANDLE = 6,
    ERROR_NOT_ENOUGH_MEMORY = 8,
    ERROR_HANDLE_EOF = 38,
    ERROR_INVALID_PARAMETER = 87,
    ERROR_DISK_FULL = 112,
    ERROR_ALREADY_EXISTS = 183
};

// MessageBox style flags FPMessageBox takes.
enum {
    MB_OK = 0x00000000,
    MB_OKCANCEL = 0x00000001,
    MB_YESNO = 0x00000004,
    MB_ICONHAND = 0x00000010,
    MB_ICONERROR = 0x00000010,
    MB_ICONQUESTION = 0x00000020,
    MB_ICONEXCLAMATION = 0x00000030,
    MB_ICONINFORMATION = 0x00000040,
    IDOK = 1,
    IDCANCEL = 2,
    IDYES = 6,
    IDNO = 7
};

struct SECURITY_ATTRIBUTES {
    DWORD nLength;
    LPVOID lpSecurityDescriptor;
    BOOL bInheritHandle;
};
typedef struct SECURITY_ATTRIBUTES SECURITY_ATTRIBUTES;
typedef SECURITY_ATTRIBUTES *LPSECURITY_ATTRIBUTES;

struct OVERLAPPED {
    DWORD Internal;
    DWORD InternalHigh;
    DWORD Offset;
    DWORD OffsetHigh;
    HANDLE hEvent;
};
typedef struct OVERLAPPED OVERLAPPED;
typedef OVERLAPPED *LPOVERLAPPED;

// unsure: Mac Storm 1.00's own CRITICAL_SECTION layout is not recovered; this is the documented
// 32-bit Win32 shape (24 bytes). The installer only passes its address.
struct CRITICAL_SECTION {
    void *DebugInfo;
    LONG LockCount;
    LONG RecursionCount;
    HANDLE OwningThread;
    HANDLE LockSemaphore;
    DWORD SpinCount;
};
typedef struct CRITICAL_SECTION CRITICAL_SECTION;
typedef CRITICAL_SECTION *LPCRITICAL_SECTION;

// ============================================================================================
// Data
// ============================================================================================

// The QuickDraw globals live in Storm on this build; the installer imports `qd` from it.
extern QDGlobals qd;

// ============================================================================================
// Storm API
// ============================================================================================

typedef void *HSARCHIVE;
typedef void *HSFILE;

// SMemAlloc's flag that zero-fills the block.
#define SMEM_FLAG_ZEROMEMORY 0x00000008

typedef BOOL (STORMAPI *SFILEERRORPROC)(LPCSTR filename, DWORD errorcode, DWORD retrycount);

// SErr
void STORMAPI SErrSetLastError(DWORD errorcode);

// SMem
void *STORMAPI SMemAlloc(uint32_t bytes, const char *filename, uint32_t linenumber, uint32_t flags);
BOOL STORMAPI SMemFree(void *ptr, const char *filename, int32_t linenumber, DWORD flags);

// SFile
BOOL STORMAPI SFileOpenArchive(const char *archivename, uint32_t priority, uint32_t flags, HSARCHIVE *handle);
BOOL STORMAPI SFileCloseArchive(HSARCHIVE archive);
BOOL STORMAPI SFileOpenFile(const char *filename, HSFILE *handle);
BOOL STORMAPI SFileCloseFile(HSFILE file);
DWORD STORMAPI SFileGetFileSize(HSFILE file, LPDWORD filesizehigh);
BOOL STORMAPI SFileReadFile(HSFILE file, void *buffer, uint32_t bytestoread, uint32_t *bytesread,
                            LPOVERLAPPED overlapped);
DWORD STORMAPI SFileSetFilePointer(HSFILE file, int32_t distancetomove, int32_t *distancetomovehigh,
                                   DWORD movemethod);
BOOL STORMAPI SFileSetIoErrorMode(int32_t mode, SFILEERRORPROC callback);

// SStr
uint32_t STORMAPI SStrCopy(char *dest, const char *source, int32_t destsize);
uint32_t STORMAPI SStrLen(const char *string);

// SBmp
BOOL STORMAPI SBmpLoadImage(const char *filename, uint8_t *palette, uint8_t *buffer, uint32_t buffersize,
                            uint32_t *width, uint32_t *height, uint32_t *bitdepth);

// SComp. SCOMP_TYPE_PKWARE is the PKWARE implode method bit.
#define SCOMP_TYPE_PKWARE 0x08
BOOL STORMAPI SCompCompress(uint8_t *dest, uint32_t *destsize, uint32_t *source, uint32_t sourcesize,
                            uint32_t methodmask, uint32_t level, uint32_t userdata);
// Four parameters on the Mac: Storm 1.00's SCompDecompress (0x10010fa0 in its fragment) never reads
// r7, and MPQAPI.cpp's call (0x10013b38) does not set it. The Windows Storm has a fifth, userdata.
BOOL STORMAPI SCompDecompress(uint32_t *dest, uint32_t *destsize, uint32_t *source, uint32_t sourcesize);

// SReg
int32_t STORMAPI SRegLoadData(char *subkey, char *valuename, int32_t flags, LPBYTE data, DWORD bufsize,
                              LPDWORD datalen);
BOOL STORMAPI SRegSaveData(char *subkey, LPCSTR valuename, uint32_t flags, BYTE *data, DWORD datalen);

// ============================================================================================
// Win32 compatibility layer
// ============================================================================================

HANDLE CreateFile(LPCSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode,
                  LPSECURITY_ATTRIBUTES lpSecurityAttributes, DWORD dwCreationDisposition,
                  DWORD dwFlagsAndAttributes, HANDLE hTemplateFile);
BOOL ReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD nNumberOfBytesToRead, LPDWORD lpNumberOfBytesRead,
              LPOVERLAPPED lpOverlapped);
BOOL WriteFile(HANDLE hFile, LPCVOID lpBuffer, DWORD nNumberOfBytesToWrite, LPDWORD lpNumberOfBytesWritten,
               LPOVERLAPPED lpOverlapped);
DWORD SetFilePointer(HANDLE hFile, LONG lDistanceToMove, PLONG lpDistanceToMoveHigh, DWORD dwMoveMethod);
DWORD GetFileSize(HANDLE hFile, LPDWORD lpFileSizeHigh);
BOOL SetEndOfFile(HANDLE hFile);
BOOL CloseHandle(HANDLE hObject);
BOOL DeleteFile(LPCSTR lpFileName);
void SetLastError(DWORD dwErrCode);
void Sleep(DWORD dwMilliseconds);
void ZeroMemory(void *Destination, DWORD Length);
void CopyMemory(void *Destination, const void *Source, DWORD Length);
void EnterCriticalSection(LPCRITICAL_SECTION lpCriticalSection);
void LeaveCriticalSection(LPCRITICAL_SECTION lpCriticalSection);
#if !defined(_WIN32)
int _stricmp(const char *string1, const char *string2);
#endif

// ============================================================================================
// Mac-only Storm helpers
// ============================================================================================

// Storm's allocator underneath SMemAlloc and the Win32 heap; flag 0x100 zero-fills.
void *MemAlloc(size_t size, DWORD flags);

// Fatal-error report: formats the message, shows it with FPMessageBox, returns whether it was fatal.
BOOL FPvfatal(const char *format, va_list args);
// MessageBox stand-in; uType takes the MB_* flags above, returns an ID* value.
int FPMessageBox(const char *text, const char *caption, DWORD flags);

// The installer's preferences file. The installer calls it with an FSSpec out-parameter and tests
// the result for noErr.
// inferred: OSErr result, single FSSpec* parameter (installer call site 0x100091f8).
OSErr GetApplicationPrefsFileFSSpec(FSSpec *spec);

// Builds a C path for a Pascal file name in (vRefNum, dirID). The installer passes
// (out buffer, Pascal name, vRefNum, dirID, 0, 0) and ignores the result.
// inferred: all six parameters and the BOOL result (installer call site 0x10009600).
BOOL MakeFilepath(char *outPath, ConstStr255Param fileName, SInt16 vRefNum, SInt32 dirID, int32_t arg5,
                  int32_t arg6);

// Storm's cooperative "thin threads".
typedef void (*THINTHREADPROC)(void *param);
// inferred: the installer calls NewThinThread(proc, 0, &params, 0x8000, 0, 0x80) and keeps the
// result for DeleteThinThread; parameter names and the meaning of the two flag words are guesses
// (installer call site 0x10005ff0).
HANDLE NewThinThread(THINTHREADPROC proc, uint32_t arg2, void *param, uint32_t stackSize, uint32_t arg5,
                     uint32_t flags);
// inferred: takes the NewThinThread result; result unused by the installer.
void DeleteThinThread(HANDLE thread);
// The tree's D2Uni/D2Rave declare it as void(int) and always pass 0.
void YieldToThinThread(int32_t thread);

// Pumps Storm's DirectSound emulation. inferred: one numeric argument (the installer passes 1000),
// no result used (installer call site 0x10009a60).
void DirectSoundTickle(uint32_t milliseconds);

// The MSVC-compatible rand/srand Storm ships so seeded sequences match Windows.
// inferred: the CRT shape; the installer seeds with 0x4fa7 and uses the low byte of each result.
int vc_rand(void);
void vc_srand(unsigned int seed);

// Metrowerks runtime: runs the destructors registered for global objects (called at exit).
// inferred: void(void), the shape of the Metrowerks runtime routine of this name.
void __Storm_destroy_global_chain(void);

#ifdef __cplusplus
}
#endif
