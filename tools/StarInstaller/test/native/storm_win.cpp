// storm_win.cpp (test only): the Storm calls DiabInst's Mopaq2000 (MPQAPI.cpp, Encrypt.cpp,
// Sign.cpp) and Source/Crypt.cpp make, for the i686 driver that runs them under wine
// (mpq_driver.cpp built with i686-w64-mingw32-g++). Declarations are DiabInst's compat/storm.h
// and Mopaq2000/mpqimports.h. The semantics are those of storm_shim.cpp, the Mac side's shim, so
// that both writers see the same allocator fill and the same compressor (scomp_common.cpp):
// SMemAlloc zero-fills with flag 8 and fills with 0xA5 otherwise. The file calls are the real
// Win32 ones (wine's kernel32).
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h>
#include "storm.h"
#include "mpqimports.h"

#include "scomp_common.h"

uint32_t g_winLastSErr;

void STORMAPI SErrSetLastError(DWORD errorcode) {
    g_winLastSErr = errorcode;
}

void *STORMAPI SMemAlloc(unsigned bytes, const char *, int, unsigned flags) {
    void *p = malloc(bytes ? bytes : 1);
    if (p)
        memset(p, (flags & SMEM_FLAG_ZEROMEMORY) ? 0 : 0xA5, bytes);
    return p;
}

BOOL STORMAPI SMemFree(void *ptr, const char *, int, unsigned) {
    if (!ptr)
        return FALSE;
    free(ptr);
    return TRUE;
}

DWORD STORMAPI SStrCopy(LPSTR dest, LPCSTR source, DWORD destsize) {
    if (!dest || !source) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!destsize)
        return 0;
    DWORD i = 0;
    for (; i + 1 < destsize && source[i]; i++)
        dest[i] = source[i];
    dest[i] = 0;
    return i;
}

DWORD STORMAPI SStrLen(LPCSTR string) {
    return string ? (DWORD)strlen(string) : 0;
}

BOOL STORMAPI SCompCompress(LPVOID dest, LPDWORD destsize, LPCVOID source, DWORD sourcesize, DWORD compressiontypes,
                            DWORD hint, DWORD) {
    uint32_t size = *destsize;
    int r = ShimSCompCompress((uint8_t *)dest, &size, (const uint8_t *)source, sourcesize, compressiontypes, hint);
    if (r < 0) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *destsize = size;
    return TRUE;
}

BOOL STORMAPI SCompDecompress(LPVOID dest, LPDWORD destsize, LPCVOID source, DWORD sourcesize) {
    uint32_t size = *destsize;
    int r = ShimSCompDecompress((uint8_t *)dest, &size, (const uint8_t *)source, sourcesize);
    if (r < 0) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *destsize = size;
    return TRUE;
}

// Encrypt.cpp's Compress: implode by pointer, the tree's DCL (as compat/StormComp.cpp links it).
struct TCmpStruct;
namespace Storm::_3rdparty::PKWARE::implode {
uint32_t implode(uint32_t (*read_buf)(void *, uint32_t *, void *), void (*write_buf)(void *, uint32_t *, void *),
                 TCmpStruct *work_buf, void *param, uint32_t *type, uint32_t *dsize);
}
unsigned int implode(unsigned int (*read_buf)(char *buf, unsigned int *size, void *param),
                     void (*write_buf)(char *buf, unsigned int *size, void *param), char *work_buf, void *param,
                     unsigned int *type, unsigned int *dsize) {
    return Storm::_3rdparty::PKWARE::implode::implode((uint32_t(*)(void *, uint32_t *, void *))(void *)read_buf,
                                                      (void (*)(void *, uint32_t *, void *))(void *)write_buf,
                                                      (TCmpStruct *)work_buf, param, type, dsize);
}
