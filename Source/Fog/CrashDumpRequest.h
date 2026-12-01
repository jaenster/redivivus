#pragma once

#include <cstdint>
#include "Source/D2Headers/d2_platform.h"

// The crash module's minidump request (Debug.cpp hands it to the dump thread). One definition,
// shared by Fog.h and Debug.h.
#ifndef D2_DEFINED_D2CrashDumpRequestStrc
#define D2_DEFINED_D2CrashDumpRequestStrc
D2_PACKED_BEGIN struct __attribute__((packed)) D2CrashDumpRequestStrc {
    /* 0x00 */ HANDLE hFile;
    /* 0x04 */ struct _EXCEPTION_POINTERS * pExceptionPointers;
    /* 0x08 */ DWORD dwThreadId;
    /* 0x0C */ char * szComment;
    /* 0x10 */ bool bSuccess;
    /* 0x11 */ uint8_t field_0x11[3];
}; D2_PACKED_END
#endif // D2_DEFINED_D2CrashDumpRequestStrc
