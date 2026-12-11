// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's event dispatcher (SEVT.CPP: register, dispatch, break the chain, push/pop state,
// unregister) and command-line parser (SCMD.CPP: bool/number/string flags and positional
// arguments). The server registers neither, so each case owns the state it makes and removes it.
#include "Source/Storm/Source/SCMD.h"
#include "Source/Storm/Source/SEVT.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace {

namespace E = Storm::Source::SEVT;

// Event ids no game code uses.
const uint32_t kStormTestEvent = 0x7e570001;
const uintptr_t kStormTestSub = 0x51;

int gnStormTestCallsA, gnStormTestCallsB, gnStormTestOrder;
int gnStormTestFirstA, gnStormTestFirstB;
void * gpStormTestSeen;

void __stdcall StormTestHandlerA(void * pData) {
    gnStormTestCallsA++;
    gnStormTestFirstA = ++gnStormTestOrder;
    gpStormTestSeen = pData;
}

void __stdcall StormTestHandlerB(void * pData) {
    gnStormTestCallsB++;
    gnStormTestFirstB = ++gnStormTestOrder;
    gpStormTestSeen = pData;
}

// Stops the remaining handlers for this dispatch.
void __stdcall StormTestHandlerBreak(void * pData) {
    gnStormTestCallsB++;
    gnStormTestFirstB = ++gnStormTestOrder;
    E::SEvtBreakHandlerChain(pData);
}

void StormTestResetCalls() {
    gnStormTestCallsA = gnStormTestCallsB = gnStormTestOrder = 0;
    gnStormTestFirstA = gnStormTestFirstB = 0;
    gpStormTestSeen = nullptr;
}

int gnStormTestCmdCallbacks;
BOOL __stdcall StormTestCmdCallback(CMDPARAMS *, char *) {
    gnStormTestCmdCallbacks++;
    return TRUE;
}

int gnStormTestUnknown;
int __stdcall StormTestUnknownArg(char * szArg) {
    gnStormTestUnknown++;
    return strcmp(szArg, "stray") == 0;
}

}  // namespace

TEST_CASE("storm: SEvtDispatch calls the handlers registered for the key and passes the data") {
    StormTestResetCalls();
    int nPayload = 0;
    REQUIRE(E::SEvtRegisterHandler(kStormTestEvent, kStormTestSub, 5, 0, StormTestHandlerA));
    REQUIRE(E::SEvtRegisterHandler(kStormTestEvent, kStormTestSub, 5, 0, StormTestHandlerB));
    REQUIRE(E::SEvtRegisterHandler(kStormTestEvent, kStormTestSub, 9, 0, StormTestHandlerA));
    CHECK(E::SEvtDispatch(kStormTestEvent, kStormTestSub, 5, &nPayload));
    CHECK(gnStormTestCallsA == 1);
    CHECK(gnStormTestCallsB == 1);
    CHECK(gpStormTestSeen == &nPayload);
    // A key, sub id or event with nothing registered dispatches to no one.
    StormTestResetCalls();
    CHECK(!E::SEvtDispatch(kStormTestEvent, kStormTestSub, 6, &nPayload));
    CHECK(!E::SEvtDispatch(kStormTestEvent, kStormTestSub + 1, 5, &nPayload));
    CHECK(!E::SEvtDispatch(kStormTestEvent + 1, kStormTestSub, 5, &nPayload));
    CHECK(gnStormTestCallsA + gnStormTestCallsB == 0);
    // Unregistering one handler leaves the other.
    CHECK(E::SEvtUnregisterHandler(kStormTestEvent, kStormTestSub, 5, StormTestHandlerA));
    CHECK(E::SEvtDispatch(kStormTestEvent, kStormTestSub, 5, &nPayload));
    CHECK(gnStormTestCallsA == 0);
    CHECK(gnStormTestCallsB == 1);
    CHECK(!E::SEvtUnregisterHandler(kStormTestEvent, kStormTestSub, 5, StormTestHandlerA));
    CHECK(E::SEvtUnregisterType(kStormTestEvent, kStormTestSub));
    StormTestResetCalls();
    CHECK(!E::SEvtDispatch(kStormTestEvent, kStormTestSub, 9, &nPayload));
    CHECK(!E::SEvtUnregisterType(kStormTestEvent, kStormTestSub));
    // A NULL handler or a non-zero reserved argument is refused.
    CHECK(!E::SEvtRegisterHandler(kStormTestEvent, kStormTestSub, 5, 0, nullptr));
    CHECK(!E::SEvtRegisterHandler(kStormTestEvent, kStormTestSub, 5, 1, StormTestHandlerA));
}

TEST_CASE("storm: SEvtBreakHandlerChain stops the handlers after the one that called it") {
    StormTestResetCalls();
    int nPayload = 0;
    REQUIRE(E::SEvtRegisterHandler(kStormTestEvent, kStormTestSub, 1, 0, StormTestHandlerA));
    REQUIRE(E::SEvtRegisterHandler(kStormTestEvent, kStormTestSub, 1, 0, StormTestHandlerBreak));
    CHECK(E::SEvtDispatch(kStormTestEvent, kStormTestSub, 1, &nPayload));
    // Whichever runs first, a break from the breaking handler means it ran and nothing ran after it.
    CHECK(gnStormTestCallsB == 1);
    if (gnStormTestFirstB == 1) {
        CHECK(gnStormTestCallsA == 0);
    } else {
        CHECK(gnStormTestCallsA == 1);
    }
    // The break applies to that dispatch only.
    StormTestResetCalls();
    CHECK(E::SEvtDispatch(kStormTestEvent, kStormTestSub, 1, &nPayload));
    CHECK(gnStormTestCallsB == 1);
    CHECK(E::SEvtUnregisterType(kStormTestEvent, kStormTestSub));
}

TEST_CASE("storm: SEvtPushState and SEvtPopState save and restore the handler set") {
    StormTestResetCalls();
    CHECK(!E::SEvtPushState(kStormTestEvent, kStormTestSub));  // nothing registered yet
    REQUIRE(E::SEvtRegisterHandler(kStormTestEvent, kStormTestSub, 2, 0, StormTestHandlerA));
    REQUIRE(E::SEvtPushState(kStormTestEvent, kStormTestSub));
    // The pushed copy keeps A; adding B after the push affects only the new state.
    REQUIRE(E::SEvtRegisterHandler(kStormTestEvent, kStormTestSub, 2, 0, StormTestHandlerB));
    CHECK(E::SEvtDispatch(kStormTestEvent, kStormTestSub, 2, nullptr));
    CHECK(gnStormTestCallsA == 1);
    CHECK(gnStormTestCallsB == 1);
    // Popping a pushed state reports FALSE: 004269c0 returns its result slot, which only the
    // last-state path (the SEvtUnregisterType call at 00426a27) writes.
    CHECK(!E::SEvtPopState(kStormTestEvent, kStormTestSub));
    StormTestResetCalls();
    CHECK(E::SEvtDispatch(kStormTestEvent, kStormTestSub, 2, nullptr));
    CHECK(gnStormTestCallsA == 1);
    CHECK(gnStormTestCallsB == 0);
    // Popping the only state removes the event type.
    CHECK(E::SEvtPopState(kStormTestEvent, kStormTestSub));
    CHECK(!E::SEvtDispatch(kStormTestEvent, kStormTestSub, 2, nullptr));
    CHECK(!E::SEvtUnregisterType(kStormTestEvent, kStormTestSub));
}

TEST_CASE("storm: SEvtRegisterHandler grows its tables across many events and keys") {
    StormTestResetCalls();
    for (uint32_t i = 0; i < 40; i++) {
        REQUIRE(E::SEvtRegisterHandler(kStormTestEvent + 0x100 + i, kStormTestSub, i, 0, StormTestHandlerA));
        REQUIRE(E::SEvtRegisterHandler(kStormTestEvent + 0x100, kStormTestSub, 1000 + i, 0, StormTestHandlerB));
    }
    for (uint32_t i = 0; i < 40; i++) {
        CHECK(E::SEvtDispatch(kStormTestEvent + 0x100 + i, kStormTestSub, i, nullptr));
        CHECK(E::SEvtDispatch(kStormTestEvent + 0x100, kStormTestSub, 1000 + i, nullptr));
    }
    CHECK(gnStormTestCallsA == 40);
    CHECK(gnStormTestCallsB == 40);
    for (uint32_t i = 0; i < 40; i++) {
        CHECK(E::SEvtUnregisterType(kStormTestEvent + 0x100 + i, kStormTestSub));
    }
}

TEST_CASE("storm: SCmdProcess sets bool, number and string flags and positional arguments") {
    namespace C = Storm::Source;
    uint32_t dwBits = 0x100;
    uint32_t nPort = 0;
    int32_t nDelta = 0;
    char aName[16] = {0};
    char aFile[32] = {0};
    gnStormTestCmdCallbacks = 0;
    gnStormTestUnknown = 0;
    // Flag type in bits 16-17 (0 bool, 0x10000 number, 0x20000 string); bit 0 marks a signed number.
    REQUIRE(C::SCmdRegisterArgument(0, 101, (char *)"debug", &dwBits, 4, 0x1, 0x1, StormTestCmdCallback));
    REQUIRE(C::SCmdRegisterArgument(0, 102, (char *)"quiet", &dwBits, 4, 0x2, 0x2, nullptr));
    REQUIRE(C::SCmdRegisterArgument(0x10000, 103, (char *)"port", &nPort, 4, 0, 0, nullptr));
    REQUIRE(C::SCmdRegisterArgument(0x10001, 104, (char *)"delta", &nDelta, 4, 0, 0, nullptr));
    REQUIRE(C::SCmdRegisterArgument(0x20000, 105, (char *)"name", aName, sizeof(aName), 0, 0, nullptr));
    // Bits 24-25 = 1: an optional positional argument.
    REQUIRE(C::SCmdRegisterArgument(0x1020000, 106, nullptr, aFile, sizeof(aFile), 0, 0, nullptr));
    // A name of 16 characters or more is refused.
    CHECK(!C::SCmdRegisterArgument(0, 107, (char *)"averyveryverylongname", nullptr, 0, 0, 0, nullptr));

    char szLine[] = "game.exe -debug -port 0x10 -delta=-5 -name:Bob save.d2s stray";
    CHECK(C::SCmdProcess(szLine, 1, StormTestUnknownArg, nullptr));
    CHECK((dwBits & 0x1) == 0x1);
    CHECK((dwBits & 0x100) == 0x100);  // bits outside the mask are left alone
    CHECK((dwBits & 0x2) == 0);
    CHECK(nPort == 16);  // strtoul base 0 reads hex
    CHECK(nDelta == -5);
    CHECK(strcmp(aName, "Bob") == 0);
    CHECK(strcmp(aFile, "save.d2s") == 0);
    CHECK(gnStormTestCmdCallbacks == 1);
    CHECK(gnStormTestUnknown == 1);
    CHECK(C::SCmdGetBool(101));
    CHECK(!C::SCmdGetBool(102));
    CHECK(C::SCmdGetNum(103) == 16);
    CHECK(C::SCmdGetNum(104) == -5);
    CHECK(C::SCmdCheckId(103) == 1);
    CHECK(C::SCmdCheckId(102) == 0);
    char aBuf[8];
    CHECK(C::SCmdGetString(105, aBuf, sizeof(aBuf)));
    CHECK(strcmp(aBuf, "Bob") == 0);
    CHECK(C::SCmdGetString(105, nullptr, 8) == 0);

    // A '-' after a bool flag clears it; an unknown flag stops processing.
    char szLine2[] = "-debug- -quiet";
    CHECK(C::SCmdProcess(szLine2, 0, nullptr, nullptr));
    CHECK((dwBits & 0x3) == 0x2);
    char szLine3[] = "-nosuchflag";
    CHECK(!C::SCmdProcess(szLine3, 0, nullptr, nullptr));
    char szLine4[] = "a b c";
    CHECK(!C::SCmdProcess(szLine4, 0, nullptr, nullptr));  // no positional slot left after the first
    CHECK(!C::SCmdProcess(nullptr, 0, nullptr, nullptr));

    C::SCmdDestroy();
    CHECK(C::SCmdGetNum(103) == 0);
}
