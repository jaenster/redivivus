// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's deferred read priorities (Src/AsyncData.cpp) with two synchronous reads of PlayerClass.txt
// (bAsync 0: the read happens in the call, no thread): nested deferral, a deferred priority that
// only rises, and freeing an entry that is not the head of the deferred list.
#include "Source/Fog/Src/AsyncData.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <string.h>

namespace {

namespace AsyncData = Fog::Src::AsyncData;

char gszFile[] = "fog_async_test.cpp";
char gszPlayerClass[] = "DATA\\GLOBAL\\EXCEL\\PlayerClass.txt";

// The packed fields, read by value (doctest binds its operands by reference).
int Priority(const D2AsyncData_Line0x128 * p) { return p->nPriority; }
int Saved(const D2AsyncData_Line0x128 * p) { return p->nPriorityBeforeDefer; }
bool Deferred(const D2AsyncData_Line0x128 * p) { return (p->dwFlags & 8) != 0; }
D2AsyncData_Line0x128 * NextDeferred(const D2AsyncData_Line0x128 * p) { return p->pNextDeferred; }

D2AsyncData_Line0x128 * Read() {
    return AsyncData::AllocAsyncDataLine0x128(nullptr, gszPlayerClass, 0, 0, 0, nullptr, nullptr, 0, gszFile, __LINE__);
}

}  // namespace

TEST_CASE("fog: nested priority deferral applies at the outermost end") {
    ENGINE_TEST_REQUIRE_DATA();
    D2AsyncData_Line0x128 * pA = Read();
    D2AsyncData_Line0x128 * pB = Read();
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    CHECK(Priority(pA) == 0);

    AsyncData::DeferPriorityUpdates(1);
    AsyncData::DeferPriorityUpdates(1);
    AsyncData::SetPriority(pA, -3);
    AsyncData::SetPriority(pB, -4);
    CHECK(Deferred(pA));
    CHECK(Saved(pA) == 0);
    // Each entry goes on the front: B, then A.
    CHECK(NextDeferred(pB) == pA);
    // While deferred a priority only rises (toward 0).
    AsyncData::SetPriority(pA, -1);
    CHECK(Priority(pA) == -1);
    AsyncData::SetPriority(pA, -7);
    CHECK(Priority(pA) == -1);
    CHECK(Saved(pA) == 0);

    // The inner end does nothing.
    AsyncData::DeferPriorityUpdates(0);
    CHECK(Deferred(pA));
    CHECK(Deferred(pB));

    // A is behind B on the list: freeing it unlinks it from B.
    AsyncData::Free(pA);
    CHECK(NextDeferred(pB) == nullptr);

    // The outer end applies and clears what is left.
    AsyncData::DeferPriorityUpdates(0);
    CHECK_FALSE(Deferred(pB));
    CHECK(Priority(pB) == -4);
    CHECK(Saved(pB) == 0);
    CHECK(NextDeferred(pB) == nullptr);
    // Not deferred now: the change applies at once.
    AsyncData::SetPriority(pB, -2);
    CHECK(Priority(pB) == -2);
    CHECK_FALSE(Deferred(pB));
    AsyncData::Free(pB);
}
