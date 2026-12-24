// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's async data records (Src/AsyncData.cpp) on the synchronous path (bAsync 0, the read happens
// in the call): a missing file, a read at an offset into the caller's buffer, a completion callback
// that hands back a buffer of its own, and SetResult. Plus the error manager's small queries
// (Src/ErrorManager.cpp): the error state, the error-during-error check and the path strip. The
// reads need PlayerClass.txt from the game data.
#include "Source/Fog/Src/AsyncData.h"
#include "Source/Fog/Src/ErrorManager.h"
#include "Source/Fog/Memory.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace stormfog4 {

namespace AD = Fog::Src::AsyncData;
namespace EM = Fog::Src::ErrorManager;

char gszFogFile[] = "fog_asyncdata_test.cpp";
char gszPlayerClassTxt[] = "DATA\\GLOBAL\\EXCEL\\PlayerClass.txt";

// The packed fields, read by value.
uint32_t Flags(const D2AsyncData_Line0x128 * p) { return p->dwFlags; }

uint32_t gnSeenSize;
// Replaces the read with a pool block holding "ama" (the Amazon's code).
uint32_t __stdcall ReplaceResult(void * pRead, uint32_t nSize, D2AsyncDataCallbackStrc * pCallback) {
    gnSeenSize = nSize;
    char * p = (char *)Fog::Memory::Alloc(nullptr, 4, gszFogFile, __LINE__);
    memcpy(p, "ama", 4);
    (void)pRead;
    pCallback->pResultBuffer = p;
    pCallback->nResultSize = 3;
    return 1;
}

}  // namespace stormfog4

using namespace stormfog4;

TEST_CASE("fog: an async data read of a missing file returns null and a null record is not complete") {
    ENGINE_TEST_REQUIRE_DATA();
    char szMissing[] = "DATA\\GLOBAL\\EXCEL\\stormfog4_missing.txt";
    CHECK(AD::AllocAsyncDataLine0x128(nullptr, szMissing, 0, 0, 0, nullptr, nullptr, 0, gszFogFile, __LINE__) == nullptr);
    CHECK(AD::IsComplete(nullptr) == 0u);
}

TEST_CASE("fog: an async data read at an offset fills the caller's buffer and leaves it to the caller") {
    ENGINE_TEST_REQUIRE_DATA();
    // PlayerClass.txt starts "Player Class\tCode": offset 7, five bytes is "Class".
    char aBuf[8];
    memset(aBuf, 0, sizeof(aBuf));
    D2AsyncData_Line0x128 * p = AD::AllocAsyncDataLine0x128(nullptr, gszPlayerClassTxt, 0, 7, 5, aBuf, nullptr, -1, gszFogFile, __LINE__);
    REQUIRE(p != nullptr);
    CHECK(AD::IsComplete(p) == 1u);
    CHECK(AD::GetReadSize(p) == 5u);
    CHECK(AD::GetResult(p) == (void *)aBuf);
    CHECK(memcmp(aBuf, "Class", 5) == 0);
    // Bit 2 (the record owns the buffer) is clear; done (bit 1) is set; the tag is 0x41737960.
    CHECK((Flags(p) & 2) == 0u);
    CHECK((Flags(p) & 1) == 1u);
    CHECK((Flags(p) & 0xfffffff0u) == 0x41737960u);
    AD::Free(p);
    CHECK(memcmp(aBuf, "Class", 5) == 0);
}

TEST_CASE("fog: a completion callback's own buffer replaces the read and SetResult replaces it again") {
    ENGINE_TEST_REQUIRE_DATA();
    D2AsyncDataCallbackStrc tCallback;
    memset(&tCallback, 0, sizeof(tCallback));
    tCallback.pfnCallback = ReplaceResult;
    gnSeenSize = 0;
    D2AsyncData_Line0x128 * p = AD::AllocAsyncDataLine0x128(nullptr, gszPlayerClassTxt, 0, 0, 0, nullptr, &tCallback, 0, gszFogFile, __LINE__);
    REQUIRE(p != nullptr);
    // The callback saw the whole file; CancelAndCleanup freed the read and took the callback's.
    CHECK(gnSeenSize > 60u);
    CHECK(AD::GetReadSize(p) == 3u);
    CHECK(strcmp((const char *)AD::GetResult(p), "ama") == 0);
    CHECK(p->tCallback.pResultBuffer == nullptr);
    // SetResult frees the current buffer and keeps the new one, which Free then releases.
    char * pNew = (char *)Fog::Memory::Alloc(nullptr, 4, gszFogFile, __LINE__);
    memcpy(pNew, "sor", 4);
    AD::SetResult(p, pNew, 3);
    CHECK(AD::GetResult(p) == (void *)pNew);
    CHECK(AD::GetReadSize(p) == 3u);
    AD::Free(p);
}

TEST_CASE("fog: the error manager reports no error state and no error during error") {
    CHECK(EM::GetErrorState() == 0u);
    char szFile[] = "fog_asyncdata_test.cpp";
    char szReason[] = "none";
    CHECK(EM::CheckErrorDuringError(szFile, 1, szReason) == 0);
    // ".\Src\ErrorManager.cpp" is shorter than "Fog\Src\ErrorManager.cpp", so the strip offset is
    // 0 and the path comes back whole.
    char szPath[] = "..\\Source\\D2Game\\Game.cpp";
    CHECK(EM::StripPathPrefixToRelative(szPath) == szPath);
    char szShort[] = "a";
    CHECK(EM::StripPathPrefixToRelative(szShort) == szShort);
    // Flag 2 skips the debugger output and flag 1 is off, so nothing is written anywhere; 4 adds
    // the time and 8 reads the caps-lock key.
    EM::FormatDebugOutputVariadic(2 | 4 | 8, (char *)"stormfog4 %d %s\n", 7, "x");
    CHECK(EM::GetErrorState() == 0u);
}
