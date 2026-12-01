// A test of Storm's codecs (Source/Storm/Source/SComp.cpp) on a 64-bit target, run on the
// Win32Posix kernel: SCompDecompress on what an MPQ sector holds, the leading method byte and
// the codec's stream behind it.
//
//   ninja -C <modern build> d2_scomp_test && <modern build>/d2_scomp_test
//
// The zlib case (method 0x02) is the one an archive written by a modern tool (StormLib,
// mpqmin) has: a sector inflated by SCOMP_InflateZlibStackArena. Storm hands zlib's init the
// size of its z_stream, which zlib checks against its own; with the 32-bit size written in, a
// 64-bit build refused every zlib member and the data load halted. The sectors here are made
// by the reference coders (zlib, and StormLib's implode for PKWARE, method 0x08, the retail
// archives' codec), not by Storm's, so a decoder fault cannot hide behind a matching encoder
// fault. Round trips through SCompCompress cover Storm's deflate besides. Exits nonzero when a
// check fails.
#if !defined(_WIN32) && D2_BACKEND_POSIX

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Source/Storm/Source/SComp.h"
#include "Source/Storm/Source/SMem.h"
#include "Source/Storm/Source/SErr.h"
#include "Source/Storm/Source/SReg.h"
#include "Source/Storm/Source/SSTR.h"

// SComp's and SMem's few Storm neighbours, reduced to what they ask of them.
uint32_t gnSSystemOption3 = 0;

namespace Storm::Source::SErr {
static DWORD g_dwLastError = 0;
void __stdcall SErrSetLastError(DWORD dwErrCode) { g_dwLastError = dwErrCode; }
int __stdcall SErrDisplayError(uint32_t nErrorCode, char * pStackTrace, int32_t nTraceFlags, char * pCustomMsg, int32_t nMessageFlags, UINT nExitCode) {
    fprintf(stderr, "SErrDisplayError 0x%08x %s:%d\n", nErrorCode, pStackTrace ? pStackTrace : "", nTraceFlags);
    if (!nMessageFlags) {
        ExitProcess(2);
    }
    return 0;
}
void __stdcall SErrReportResourceLeak(char * szMessage) { fprintf(stderr, "leak %s\n", szMessage); }
}  // namespace Storm::Source::SErr

namespace Storm::Source::SReg {
BOOL __stdcall SRegLoadValue(char * pTree, char * pKey, uint8_t byFlags, int32_t * pnOut) { return 0; }
}  // namespace Storm::Source::SReg

namespace Storm::Source::SSTR {
uint32_t __stdcall SStrLen(char * szText) { return (uint32_t)strlen(szText); }
uint32_t __stdcall SStrCopy(char * szBufferOutput, char * szBufferInput, int32_t nBufferOutputLength) {
    snprintf(szBufferOutput, (size_t)nBufferOutputLength, "%s", szBufferInput);
    return (uint32_t)strlen(szBufferOutput);
}
uint32_t __stdcall SStrHash(char * pszText, uint8_t bCaseSensitive, uint32_t nSeed) {
    uint32_t nHash = 2166136261u ^ nSeed;
    for (; *pszText; pszText++) {
        nHash = (nHash ^ (uint8_t)*pszText) * 16777619u;
    }
    return nHash;
}
}  // namespace Storm::Source::SSTR

using namespace Storm::Source::SComp;

namespace {

int g_nChecks = 0;
int g_nFailures = 0;

void Check(bool bOk, const char* szWhat, int nLine) {
    ++g_nChecks;
    if (!bOk && ++g_nFailures <= 20) {
        fprintf(stderr, "FAIL line %d: %s\n", nLine, szWhat);
    }
}
#define CHECK(x) Check((x), #x, __LINE__)

// The plain text of the zlib vector: 1000 bytes of the line below, repeated.
const char kLine[] = "Diablo II 1.14d: a member of an MPQ archive compressed with zlib, as mpqmin writes it. ";
const uint32_t kPlainSize = 1000;

void FillPlain(uint8_t* pOut) {
    for (uint32_t i = 0; i < kPlainSize; i++) {
        pOut[i] = (uint8_t)kLine[i % (sizeof(kLine) - 1)];
    }
}

// The sector: the method byte 0x02, then zlib.compress(plain, 9) of the reference zlib.
const uint8_t kZlibSector[] = {
    0x02,
    0x78, 0xda, 0xed, 0xcc, 0xb1, 0x09, 0x80, 0x30, 0x10, 0x05, 0xd0, 0x55, 0xfe, 0x00, 0x12, 0x10,
    0xac, 0xac, 0x6d, 0x52, 0x08, 0x3a, 0xc2, 0x25, 0x9e, 0x78, 0xe0, 0x99, 0x98, 0x04, 0x03, 0x4e,
    0xef, 0x1a, 0x16, 0x79, 0x03, 0xbc, 0x49, 0xc8, 0x9d, 0x01, 0xd6, 0xa2, 0x37, 0xfd, 0xb0, 0x8d,
    0x20, 0x28, 0xab, 0xe3, 0x84, 0xb0, 0x83, 0x2e, 0xcc, 0xcb, 0x0a, 0x4a, 0xfe, 0x90, 0x87, 0xe1,
    0x83, 0xc6, 0xc4, 0x39, 0xf3, 0x86, 0x2a, 0xe5, 0xc0, 0x7b, 0x8a, 0xeb, 0x40, 0x19, 0x1a, 0x6f,
    0x95, 0x0b, 0x35, 0x49, 0xe1, 0x0c, 0x29, 0x06, 0x53, 0x6b, 0x5b, 0xdb, 0xda, 0xff, 0xb4, 0x1f,
    0xdf, 0xcb, 0x51, 0x1f,
};

// The same plain text as a PKWARE sector: the method byte 0x08, then StormLib's
// SCompImplode of it (binary, 4 KB dictionary).
const uint8_t kPkwareSector[] = {
    0x08,
    0x00, 0x04, 0x88, 0xa4, 0x09, 0x23, 0x86, 0xcd, 0x1b, 0x10, 0x49, 0x92, 0x80, 0x88, 0xe1, 0x22,
    0x06, 0x0d, 0x32, 0x3a, 0x40, 0x84, 0x01, 0xd1, 0xa6, 0x4c, 0x1b, 0x31, 0x65, 0xe4, 0x80, 0x78,
    0x63, 0xb6, 0x35, 0x37, 0x20, 0x9a, 0x40, 0x89, 0xda, 0x96, 0x9c, 0x31, 0x68, 0xd2, 0xd8, 0x29,
    0x03, 0x62, 0xcc, 0x9b, 0x36, 0x70, 0xe4, 0x94, 0x99, 0x33, 0xa7, 0x0c, 0x19, 0x10, 0x77, 0xd2,
    0xd0, 0x41, 0x03, 0x42, 0x0f, 0x9b, 0x34, 0x62, 0x58, 0xd6, 0xcf, 0xdc, 0x5a, 0x81, 0x13, 0xa7,
    0x4d, 0xda, 0x3a, 0xbb, 0x23, 0xb7, 0xb1, 0xf5, 0x05, 0xb2, 0x0d, 0x17, 0x20, 0x01, 0xfc, 0xd1,
    0x02, 0x0a, 0xa3, 0x05, 0xfc, 0x03,
};

void TestReferenceSector(const uint8_t* pSector, uint32_t nSectorSize, const char* szName) {
    uint8_t aPlain[kPlainSize];
    FillPlain(aPlain);
    uint32_t aSrc[256];
    memcpy(aSrc, pSector, nSectorSize);
    uint32_t aOut[kPlainSize / 4];
    memset(aOut, 0xcc, sizeof(aOut));
    uint32_t nOutSize = kPlainSize;
    BOOL bOk = SCompDecompress(aOut, &nOutSize, aSrc, nSectorSize, nullptr);
    BOOL bSame = bOk && nOutSize == kPlainSize && memcmp(aOut, aPlain, kPlainSize) == 0;
    CHECK(bOk);
    CHECK(nOutSize == kPlainSize);
    CHECK(bSame);
    printf("%s sector: %u bytes -> %u, %s\n", szName, nSectorSize, nOutSize, bSame ? "as made" : "DIFFERS");
}

// Text-like bytes, so the codec shrinks them and keeps its method bit.
void FillSample(uint8_t* pOut, uint32_t nSize, uint32_t nSeed) {
    uint32_t nState = nSeed;
    for (uint32_t i = 0; i < nSize; i++) {
        nState = nState * 1103515245u + 12345u;
        pOut[i] = (uint8_t)("abcdefgh   \n"[(nState >> 16) % 12]);
    }
}

void TestRoundTrip(uint32_t nMethod, uint32_t nSize) {
    uint32_t* pPlain = (uint32_t*)malloc(nSize);
    uint8_t* pPacked = (uint8_t*)malloc(nSize + 64);
    uint32_t* pOut = (uint32_t*)malloc(nSize);
    FillSample((uint8_t*)pPlain, nSize, nMethod * 31 + nSize);

    uint32_t nPacked = nSize + 64;
    CHECK(SCompCompress(pPacked, &nPacked, pPlain, nSize, nMethod, 0, 0));
    CHECK(nPacked < nSize);
    CHECK(pPacked[0] == nMethod);

    uint32_t nOutSize = nSize;
    memset(pOut, 0xcc, nSize);
    CHECK(SCompDecompress(pOut, &nOutSize, (uint32_t*)pPacked, nPacked, nullptr));
    CHECK(nOutSize == nSize);
    CHECK(memcmp(pOut, pPlain, nSize) == 0);
    printf("method 0x%02x: %u bytes -> %u -> %u\n", nMethod, nSize, nPacked, nOutSize);

    free(pPlain);
    free(pPacked);
    free(pOut);
}

}  // namespace

int main() {
    Storm::Source::SMem::SMemInitialize();
    StaticInit_CriticalSection_00779214();

    TestReferenceSector(kZlibSector, sizeof(kZlibSector), "zlib");
    TestReferenceSector(kPkwareSector, sizeof(kPkwareSector), "PKWARE");
    // 4096 is an MPQ sector of the retail archives; 65536 is past zlib's 32 KB window.
    TestRoundTrip(0x02, 4096);
    TestRoundTrip(0x02, 65536);

    printf("%d checks, %d failures\n", g_nChecks, g_nFailures);
    return g_nFailures ? 1 : 0;
}

#endif
