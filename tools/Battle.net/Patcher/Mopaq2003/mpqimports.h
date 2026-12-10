// What the Mopaq-API (MPQAPI.cpp, Encrypt.cpp, SIGN.CPP) calls outside itself.
//
// Storm: BNUpdate links a static Storm (0x4089f0-0x420a40), not rebuilt. The calls (SErrSetLastError,
// SMemAlloc, SMemFree, SStrChrR, SStrCopy, SStrLen, SCompCompress, SCompDecompress, VALIDATE) are the
// patcher's compat/storm.h, with the 2003 conventions: SStrChrR is __fastcall (read_file at 0x4215ad
// passes the string in ecx and '\\' in dl), the rest __stdcall.
//
// What compat/storm.h does not declare is here: the PKWARE implode, Storm's object new and delete,
// and the compression type constant.
#pragma once
#include <windows.h>
#include <stddef.h>
#include "compat/storm.h"

// SComp's PKWARE codec, the type ProcessBuffer passes (0x42e91c).
#define SCOMP_TYPE_PKWARE 0x08

// PKWARE Data Compression Library (pklib.h): the work buffer size, the literal coding, and implode,
// __cdecl. 2003 BNUpdate: 0x4177a0, inside the static Storm. Not rebuilt; the tree has it as
// Source/Storm/3rdparty/PKWARE/implode.cpp.
#define CMP_BUFFER_SIZE 36312
#define CMP_BINARY      0
unsigned int implode(unsigned int (*read_buf)(char *buf, unsigned int *size, void *param),
                     void (*write_buf)(char *buf, unsigned int *size, void *param), char *work_buf, void *param,
                     unsigned int *type, unsigned int *dsize);

// Storm's new and delete for its objects (CSMemObject, storm.h): "new (__FILE__, __LINE__)" passes the
// caller's file and line, delete frees with the tag "delete" and line -1 (MPQCreateArchive 0x420cd6).
// Given to the classes that use them rather than replacing the global operators.
struct CSMemObject {
    static void *operator new(size_t bytes, const char *filename, int linenumber) {
        return SMemAlloc((unsigned)bytes, filename, linenumber, 0);
    }
    static void operator delete(void *ptr, const char *, int) {
        if (ptr)
            SMemFree(ptr, "delete", -1, 0);
    }
    static void operator delete(void *ptr) {
        if (ptr)
            SMemFree(ptr, "delete", -1, 0);
    }
};
