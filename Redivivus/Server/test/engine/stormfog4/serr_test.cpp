// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's error module (SERR.CPP) past the display cases in storm2: the type-name undecoration
// when it does and does not apply, the assertion code with no custom text, SErrDestroy dropping
// every handler, and a resource leak report with the registry's "Debug Memory" option unset. Every
// display asks "terminate?" and a handler answers FALSE, so nothing ends the process; the Blizzard
// error function is set for the case and put back to null (the server never sets one). No tables.
#include "Source/Storm/Source/SErr.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <string>

// Defined in SERR.CPP without a header declaration (nothing in 1.14d calls it).
namespace Storm::Source::SErr {
BOOL __stdcall SErrDestroy();
}

namespace stormfog4 {

namespace E = Storm::Source::SErr;

int gnHandlerA, gnHandlerB, gnBlizzard;
std::string gsFull, gsObject;

BOOL __stdcall HandlerA(uint32_t, char *, void *, int32_t, char *) {
    gnHandlerA++;
    return FALSE;
}
BOOL __stdcall HandlerB(uint32_t, char *, void * pObject, int32_t, char *) {
    gnHandlerB++;
    gsObject = pObject ? (const char *)pObject : "";
    return FALSE;
}
void __fastcall Blizzard(const char *, const char * szFull, const char ** const, uint32_t, uint32_t, bool) {
    gnBlizzard++;
    gsFull = szFull ? szFull : "";
}

void ResetSeen() {
    gnHandlerA = gnHandlerB = gnBlizzard = 0;
    gsFull.clear();
    gsObject.clear();
}

}  // namespace stormfog4

using namespace stormfog4;

TEST_CASE("storm: SErrDisplayError undecorates only a .?AU name with an @ and strips trailing underscores") {
    ResetSeen();
    E::SErrRegisterHandler(HandlerB);
    ::SErrSetBlizzardErrorFunction(Blizzard);
    // UndecorateObjectName: at least 6 characters, '.' first and 'U' fourth, and an '?' or '@'
    // after them; the name is cut there, trailing '_' dropped, and the original appended.
    const struct {
        const char * szIn;
        const char * szLine;
    } aCases[] = {
        {".?AUUNIT__@@", "Object:\tUNIT (.?AUUNIT__@@)\n"},
        {".?AUSOUND", "Object:\t.?AUSOUND\n"},     // no '?' or '@' after the prefix
        {".?AV@@", "Object:\t.?AV@@\n"},           // a class ('V'), not a struct
        {".?AU", "Object:\t.?AU\n"},               // too short
        {"WND", "Object:\tWND\n"},
    };
    for (auto & k : aCases) {
        CAPTURE(k.szIn);
        char sz[32];
        strcpy(sz, k.szIn);
        CHECK(E::SErrDisplayError(0x85100083, sz, -2, nullptr, 1, 1) == 1);
        CHECK(gsFull.find(k.szLine) != std::string::npos);
    }
    // -3 (a handle) undecorates too.
    char szHandle[] = ".?AUHSFILE@@";
    CHECK(E::SErrDisplayError(0x85100083, szHandle, -3, nullptr, 1, 1) == 1);
    CHECK(gsFull.find("Handle:\tHSFILE (.?AUHSFILE@@)\n") != std::string::npos);
    CHECK(gsObject == "HSFILE (.?AUHSFILE@@)");
    // The assertion code with no custom text has an empty "Expr:" line.
    CHECK(E::SErrDisplayError(0x85100000, nullptr, 0, nullptr, 1, 1) == 1);
    CHECK(gsFull.find("Expr:\t\n\n") != std::string::npos);
    CHECK(gnHandlerB == 7);
    CHECK(gnBlizzard == 7);
    E::SErrUnregisterHandler(HandlerB);
    ::SErrSetBlizzardErrorFunction(nullptr);
}

TEST_CASE("storm: SErrDestroy drops every handler and SErr starts again afterwards") {
    ResetSeen();
    E::SErrRegisterHandler(HandlerA);
    E::SErrRegisterHandler(HandlerA);
    CHECK(E::SErrRegisterMessageSource(0x7e6, nullptr, 0) == 1);
    CHECK(E::SErrDestroy() == 1);
    // A second destroy has nothing left to do.
    CHECK(E::SErrDestroy() == 1);
    E::SErrRegisterHandler(HandlerB);
    ::SErrSetBlizzardErrorFunction(Blizzard);
    CHECK(E::SErrDisplayError(0x8510007f, nullptr, 0, nullptr, 1, 1) == 1);
    CHECK(gnHandlerA == 0);
    CHECK(gnHandlerB == 1);
    // Unregistering a handler that is not there changes nothing.
    E::SErrUnregisterHandler(HandlerA);
    CHECK(E::SErrDisplayError(0x8510007f, nullptr, 0, nullptr, 1, 1) == 1);
    CHECK(gnHandlerB == 2);
    E::SErrUnregisterHandler(HandlerB);
    ::SErrSetBlizzardErrorFunction(nullptr);
    E::SErrPrepareAppFatal(nullptr, 0);
}

TEST_CASE("storm: a resource leak is not reported while the Debug Memory option is unset") {
    // SErrReportNamedResourceLeak reads HKCU "...\Internal" "Debug Memory" once; nothing writes
    // it, so the report goes nowhere.
    ResetSeen();
    E::SErrRegisterHandler(HandlerA);
    ::SErrSetBlizzardErrorFunction(Blizzard);
    char szLeak[] = "SFILE handle";
    char szName[] = "d2data.mpq";
    E::SErrReportNamedResourceLeak(szLeak, szName);
    E::SErrReportResourceLeak(szLeak);
    CHECK(gnHandlerA == 0);
    CHECK(gnBlizzard == 0);
    E::SErrUnregisterHandler(HandlerA);
    ::SErrSetBlizzardErrorFunction(nullptr);
}
