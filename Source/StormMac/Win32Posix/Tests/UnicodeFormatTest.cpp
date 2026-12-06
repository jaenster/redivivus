// D2Lang's wide formatter (UNICODE_FormatWideString, Source/D2Lang/Unicode/UNISYS.cpp) on a
// 64-bit target, run on the Win32Posix kernel.
//
//   ninja -C <modern build> d2_unicode_format_test && <modern build>/d2_unicode_format_test
//
// The formatter copies each piece (a %s argument, a %d or %u number, a %%) into the destination
// by the distance between the destination and the piece's source, then walks the source and
// stores at source + distance. On a 64-bit target the destination and a source can lie more
// than 2^31 bytes apart (a stack buffer and a string on the heap, a heap destination and the
// formatter's own number buffer on the stack): a distance held in 32 bits then lands the copy
// at an address whose upper half is the source's, not the destination's. Hovering a minipanel
// button builds its tooltip by formatting a heap key name into a stack buffer, and crashed this
// way on arm64 macOS (SIGBUS in UNICODE_FormatWideString).
//
// The test maps one page more than 2^32 bytes away from the stack and formats pointer and number
// arguments between the two in both directions. Exits nonzero when a check fails.
#if !defined(_WIN32) && D2_BACKEND_POSIX

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>

#include "Source/D2Lang/Unicode/UNISYS.h"
#include "Source/Fog/Src/ErrorManager.h"

// UNISYS.cpp's few neighbours, reduced to what the formatter asks of them.
namespace Fog::Src::ErrorManager {
void * __stdcall GetInstructionPointer() { return nullptr; }
void ERROR_UnrecoverableInternalError_Halt(char * szMessage, void * nAddress, int32_t nLine) {
    fprintf(stderr, "FAIL: D2Lang halted at line 0x%x\n", nLine);
    exit(2);
}
}  // namespace Fog::Src::ErrorManager

// The rest of UNISYS.cpp (the table loader, the possessive suffixes) links against these; the
// formatter only converts its numbers, so they halt if reached.
[[noreturn]] static void Unreached(const char* szWhat) {
    fprintf(stderr, "FAIL: %s reached\n", szWhat);
    exit(2);
}

namespace D2Lang {
uint16_t * __fastcall UTF8_ConvertToWideChar(uint16_t * wszText, char * szText, int32_t nMaxWideChars) {
    // The formatter passes ASCII digits only.
    int i = 0;
    for (; i < nMaxWideChars - 1 && szText[i]; ++i) {
        wszText[i] = (uint8_t)szText[i];
    }
    wszText[i] = 0;
    return wszText;
}
}  // namespace D2Lang
namespace D2Lang::Unicode::UNISYS {
uint16_t CharacterLookupTable[256];
// Defined in strtable.cpp, which this test does not link.
int32_t __fastcall STRING_GetWideStringLength(uint16_t *) { Unreached("STRING_GetWideStringLength"); }
}  // namespace D2Lang::Unicode::UNISYS
namespace D2Lang::StrTable::strtable {
int32_t __stdcall MISC_GetLanguageCode() { return 0; }
}  // namespace D2Lang::StrTable::strtable
namespace Fog::File {
void __stdcall CONTAINER_InitializeBuffer(void *, int32_t, int32_t, void (*)(void *)) { Unreached("CONTAINER_InitializeBuffer"); }
}  // namespace Fog::File
namespace Fog::Memory {
BOOL __fastcall FreeClientMemory(void *, char *, int32_t, int32_t) { Unreached("FreeClientMemory"); }
}  // namespace Fog::Memory
namespace Storm::Source::SMem {
void * __stdcall SMemAlloc(uint32_t, char *, uint32_t, uint32_t) { Unreached("SMemAlloc"); }
}  // namespace Storm::Source::SMem
extern "C" BOOL __stdcall SMemFree(void *, char *, int32_t, DWORD) { Unreached("SMemFree"); }
namespace Storm::Source::SSTR {
int UTF8_ToUTF16(uint16_t *, int, uint8_t *, int, int *, int *) { Unreached("UTF8_ToUTF16"); }
}  // namespace Storm::Source::SSTR
namespace D2Hell {
void * __fastcall D2FILE_AllocAndLoadD2File(D2PoolManagerStrc *, char *, uint32_t *, char *, int32_t) { Unreached("D2FILE_AllocAndLoadD2File"); }
}  // namespace D2Hell

using D2Lang::Unicode::UNISYS::UNICODE_FormatWideString;

namespace {

int g_nChecks = 0;
int g_nFailures = 0;

// Copies an ASCII string into a wide buffer (the formatter's strings are UTF-16).
void Widen(uint16_t* pDst, const char* szSrc) {
    while ((*pDst++ = (uint8_t)*szSrc++) != 0) {
    }
}

void CheckWide(const uint16_t* pwszGot, const char* szWant, const char* szWhat, int nLine) {
    ++g_nChecks;
    char szGot[256];
    int i = 0;
    for (; i < 255 && pwszGot[i]; ++i) {
        szGot[i] = pwszGot[i] < 0x80 ? (char)pwszGot[i] : '?';
    }
    szGot[i] = '\0';
    if (strcmp(szGot, szWant) != 0 && ++g_nFailures <= 20) {
        fprintf(stderr, "FAIL line %d: %s: got \"%s\", want \"%s\"\n", nLine, szWhat, szGot, szWant);
    }
}
#define CHECK_WIDE(got, want, what) CheckWide((got), (want), (what), __LINE__)

// A page at least 2^32 bytes from pNear, so the distance between the two does not fit 32 bits.
uint16_t* MapFarPage(void* pNear) {
    const uintptr_t nNear = (uintptr_t)pNear & ~(uintptr_t)0xffff;
    const uintptr_t aOffsets[] = {0x7800000000ull, 0x2000000000ull, 0x400000000ull};
    for (uintptr_t nOffset : aOffsets) {
        for (int nSign = 0; nSign < 2; ++nSign) {
            uintptr_t nHint = nSign ? nNear - nOffset : nNear + nOffset;
            void* p = mmap((void*)nHint, 0x10000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
            if (p == MAP_FAILED) {
                continue;
            }
            uintptr_t nDistance = (uintptr_t)p > nNear ? (uintptr_t)p - nNear : nNear - (uintptr_t)p;
            if (nDistance >= 0x100000000ull) {
                return (uint16_t*)p;
            }
            munmap(p, 0x10000);
        }
    }
    return nullptr;
}

}  // namespace

int main() {
    uint16_t wszStackDst[128];
    uint16_t* pFar = MapFarPage(wszStackDst);
    if (!pFar) {
        fprintf(stderr, "FAIL: no page could be mapped 2^32 bytes from the stack\n");
        return 1;
    }

    // Far strings, far from the stack destination.
    uint16_t* pwszFmtKey = pFar;            // the minipanel's "%s" key line
    uint16_t* pwszKeyName = pFar + 0x100;   // the key's name
    uint16_t* pwszFmtTwo = pFar + 0x200;
    uint16_t* pwszSecond = pFar + 0x300;
    uint16_t* pFarDst = pFar + 0x1000;      // a far destination for the stack sources
    const size_t nFarDstChars = 0x100;      // what the stack-source checks below may write there
    Widen(pwszFmtKey, " (%s)");
    Widen(pwszKeyName, "Shift+C");
    Widen(pwszFmtTwo, "%s hits %s for %d (%u%%)");
    Widen(pwszSecond, "Baal");

    // A heap string into a stack buffer: the minipanel tooltip's case.
    memset(wszStackDst, 0xcc, sizeof(wszStackDst));
    UNICODE_FormatWideString(30, wszStackDst, pwszFmtKey, pwszKeyName);
    CHECK_WIDE(wszStackDst, " (Shift+C)", "far %s into a stack buffer");

    // Two pointers, a %d, a %u and a %% into a stack buffer.
    memset(wszStackDst, 0xcc, sizeof(wszStackDst));
    UNICODE_FormatWideString(100, wszStackDst, pwszFmtTwo, pwszKeyName, pwszSecond, -42, 7u);
    CHECK_WIDE(wszStackDst, "Shift+C hits Baal for -42 (7%)", "far pointers and numbers into a stack buffer");

    // Stack strings into the far buffer: the %d, %u and %% pieces come from the formatter's own
    // stack buffers, so their distance to a far destination does not fit 32 bits either.
    uint16_t wszStackFmt[64];
    uint16_t wszStackArg[32];
    Widen(wszStackFmt, "%s is level %d, %u gold, 100%%");
    Widen(wszStackArg, "Sorceress");
    memset(pFarDst, 0xcc, nFarDstChars * sizeof(*pFarDst));
    UNICODE_FormatWideString(100, pFarDst, wszStackFmt, wszStackArg, 99, 4000000000u);
    CHECK_WIDE(pFarDst, "Sorceress is level 99, 4000000000 gold, 100%", "stack pieces into a far buffer");

    // Truncation keeps working: nMaxChars cuts the argument, appended to what follows the copied
    // text (the callers zero their buffers first, as the minipanel does).
    memset(wszStackDst, 0, sizeof(wszStackDst));
    UNICODE_FormatWideString(8, wszStackDst, pwszFmtKey, pwszKeyName);
    CHECK_WIDE(wszStackDst, " (Shift", "a %s cut at nMaxChars");

    munmap(pFar, 0x10000);
    printf("%s: %d checks, %d failures\n", g_nFailures ? "FAIL" : "OK", g_nChecks, g_nFailures);
    return g_nFailures ? 1 : 0;
}

#else
int main() { return 0; }
#endif
