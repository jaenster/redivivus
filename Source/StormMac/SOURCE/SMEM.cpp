// Storm's SMem, 1.14d Intel Mac build (DiabloII_macho): the allocation entry points over the
// Win32-on-Mac layer's heap. Band 00018b0b..00018cdb. The Windows twin is
// Source/Storm/Source/SMem.cpp; this one has no heap manager of its own.
#include "Source/StormMac/Win32Mac/Source/Win32/Win32Mac.h"

#if !defined(_WIN32) && D2_MAC_CARBON

#include <stdint.h>

#include "Source/StormMac/H/StormApi.h"

// 1.14d mac: 0001e325
void* MemReAlloc(void* pMem, size_t nSize);
// 1.14d mac: 0000ffaa
int SErrDisplayError(uint32_t errorcode, const char* filename, int32_t linenumber, const char* description,
                     int32_t recoverable, UINT exitcode);
// 1.14d mac: 0002a41f
void ExitProcess(UINT uExitCode);

#define SMEM_FLAG_ZEROMEMORY 0x08
#define SMEM_FLAG_NOMOVE 0x10
#define ERROR_NOT_ENOUGH_MEMORY 8

// 1.14d mac: 003f0944
static bool s_bInitialized;
// 1.14d mac: 003f0948
// "Internal" / "Debug Memory" and "Protect Memory" of the registry.
int g_nDebugMemory;
// 1.14d mac: 003f094c
int g_nProtectMemory;

static void SMEM_DisplayOutOfMemoryError(const char* szFile, int nLine, uint32_t nBytes);

// 1.14d mac: 00018b0b
void* Storm::Source::SMem::SMemAlloc(uint32_t bytes, const char* filename, uint32_t linenumber, uint32_t flags) {
    uint32_t dwProtect = (flags >> 18) & 0x400;
    uint32_t dwAllocFlags = dwProtect + 0x100;
    if (!(flags & SMEM_FLAG_ZEROMEMORY)) {
        dwAllocFlags = dwProtect;
    }
    void* pMemory = MemAlloc(bytes, dwAllocFlags);
    if (!pMemory) {
        if (*filename != '\0') {
            SMEM_DisplayOutOfMemoryError(filename, linenumber, bytes);
        } else {
            SMEM_DisplayOutOfMemoryError("SMemAlloc()", -1, bytes);
        }
    }
    return pMemory;
}

// 1.14d mac: 00018b75
static void SMEM_DisplayOutOfMemoryError(const char* szFile, int nLine, uint32_t nBytes) {
    char szBuffer[256];
    SStrPrintf(szBuffer, sizeof(szBuffer), "%d bytes", nBytes);
    SErrDisplayError(ERROR_NOT_ENOUGH_MEMORY, szFile, nLine, szBuffer, 0, 1);
    ExitProcess(1);
}

// 1.14d mac: 00018c12
void* Storm::Source::SMem::SMemReAlloc(void* ptr, uint32_t bytes, const char* filename, int linenumber, uint32_t flags) {
    if (ptr && (flags & SMEM_FLAG_NOMOVE)) {
        return NULL;
    }
    return MemReAlloc(ptr, bytes);
}

// 1.14d mac: 00018c2d
int SMemDestroy(void) {
    s_bInitialized = false;
    return 1;
}

// 1.14d mac: 00018c44
int Storm::Source::SMem::SMemFree(void* ptr, const char* filename, int linenumber, uint32_t flags) {
    MemFree(ptr, 0);
    return 1;
}

// 1.14d mac: 00018c67
void Storm::Source::SMem::SMemInitialize(void) {
    if (!s_bInitialized) {
        SRegLoadValue("Internal", "Debug Memory", 0, &g_nDebugMemory);
        SRegLoadValue("Internal", "Protect Memory", 0, &g_nProtectMemory);
        s_bInitialized = true;
    }
}

#endif  // D2_OS_MAC
