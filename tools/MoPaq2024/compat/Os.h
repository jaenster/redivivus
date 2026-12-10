// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// The 2024 OsClient file and path calls (OsClient.dir: src/W32/OsFile.cpp, src/OsFile.cpp, Path.obj,
// Time.obj), with the PDB signatures. The 1.14d Storm has none of them; compat/Os.cpp implements each
// over Win32 the way the 2024 W32 layer does (compat/README.md).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "bc/function.h"

#ifndef OSAPI
#define OSAPI __cdecl
#endif

struct HOSFILE__ { int unused; };
typedef HOSFILE__ *HOSFILE;
#define HOSFILE_INVALID ((HOSFILE)(intptr_t)-1)

// The OsClient constants carry the Win32 values; the calls pass them through unchanged.
#define OS_GENERIC_READ              0x80000000
#define OS_FILE_SHARE_READ           0x00000001
#define OS_CREATE_NEW                1
#define OS_CREATE_ALWAYS             2
#define OS_OPEN_EXISTING             3
#define OS_OPEN_ALWAYS               4
#define OS_TRUNCATE_EXISTING         5
#define OS_FILE_ATTRIBUTE_HIDDEN     0x00000002
#define OS_FILE_ATTRIBUTE_SYSTEM     0x00000004
#define OS_FILE_ATTRIBUTE_DIRECTORY  0x00000010
#define OS_FILE_ATTRIBUTE_NORMAL     0x00000080
#define OS_FILE_FLAG_SEQUENTIAL_SCAN 0x08000000
#define OS_FILE_CURRENT              1
#define OS_INVALID_SET_FILE_POINTER  ((unsigned __int64)-1)

// A Win32 FILETIME held as one 64-bit value (100 ns ticks since 1601).
struct OSFILETIME {
    unsigned __int64 m_value;
};

struct OS_FILE_DATA64 {
    unsigned __int64 size;
    unsigned long attributes;
    char name[260];
};

HOSFILE OSAPI OsCreateFile(const char *filename, unsigned long access, unsigned long sharemode,
                           unsigned long disposition, unsigned long attributes);
void OSAPI OsCloseFile(HOSFILE file);
int OSAPI OsReadFile(HOSFILE file, void *buffer, unsigned long bytes, unsigned long *bytesread);
int OSAPI OsWriteFile(HOSFILE file, const void *buffer, unsigned long bytes, unsigned long *byteswritten);
unsigned __int64 OSAPI OsGetFileSize(HOSFILE file, unsigned __int64 errorresult);
unsigned __int64 OSAPI OsSetFilePointer(HOSFILE file, __int64 distance, unsigned long method);
int OSAPI OsGetFileTime(HOSFILE file, OSFILETIME *creation, OSFILETIME *access, OSFILETIME *write);
int OSAPI OsGetFileTime(const char *filename, OSFILETIME *creation, OSFILETIME *access, OSFILETIME *write);
int OSAPI OsSetFileTime(HOSFILE file, const OSFILETIME *creation, const OSFILETIME *access,
                        const OSFILETIME *write);
unsigned long OSAPI OsGetFileAttributes(const char *filename);
int OSAPI OsDeleteFile(const char *filename);
int OSAPI OsFileExists(const char *filename);
int OSAPI OsCopyFile(const char *source, const char *dest, int failifexists);
int OSAPI OsCreateDirectory(const char *pathname, int recursive, int failifexists);
int OSAPI OsGetCurrentDirectory(unsigned long buffersize, char *buffer);
bool OSAPI OsGetFullPathName(const char *path, char *buffer, size_t buffersize);
void OSAPI OsPathReplaceExtension(char *dest, size_t destsize, const char *source, const char *extension);
bool OSAPI OsIterateFiles(const char *directory, const char *pattern,
                          bcFunction<bool(const OS_FILE_DATA64 &), 4> callback, unsigned long attributemask,
                          unsigned long attributes);
FILE *OSAPI OsFOpen(const char *filename, const char *mode);
unsigned long OSAPI OsGetAsyncTimeMsPrecise();
