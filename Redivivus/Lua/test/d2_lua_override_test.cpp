// The host test's checks of function overrides (d2_lua_override.h) on the fixture's functions
// (test/override/): the registry, patching and restoring entries, next() and chains in dependency
// order, both tiers, faults, sides and threads, refusals, and that a hot override runs compiled.
// On a target that cannot patch (not x86) the fixture's thunks are called directly, which is what a
// patched entry jumps to; the byte checks are skipped there.
#if D2_FEATURE_MODS && D2_LUA_HOST_TEST
#include <stdio.h>
#include <string.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "Redivivus/Lua/d2_lua_internal.h"
#include "Redivivus/Lua/d2_lua_override.h"
#include "Redivivus/Lua/d2_lua_runtime.h"
#include "Redivivus/Lua/test/d2_lua_test_util.h"
#include "Redivivus/Lua/test/override/d2_lua_override_fixture.h"
#include "Redivivus/Lua/test/generated/d2_lua_ffi_fixture.gen.h"
#include "lua.hpp"

typedef std::chrono::steady_clock Clock;

namespace {

std::vector<std::string> Roots() {
    return { g_sTestRoot + "/Redivivus/Lua/test/override-mods" };
}

// How the fixture is called: through its entry where entries are patched, else through the thunk.
template <class P>
P Via(P pDirect, const char* pszPath) {
    if (D2LuaOv_CanPatch()) {
        return pDirect;
    }
    const D2LuaOvEntry* e = D2LuaOv_Find(pszPath);
    return e && e->pThunk ? (P)e->pThunk : pDirect;
}
#define FX(NS, NAME) Via(&NS::NAME, #NS "." #NAME)

bool EntryIs(const char* pszPath, const uint8_t* pExpect, size_t n, int nOffset) {
    const D2LuaOvEntry* e = D2LuaOv_Find(pszPath);
    if (!e) {
        return false;
    }
    const uint8_t* p = (const uint8_t*)e->pEntry + nOffset;
    if (memcmp(p, pExpect, n) == 0) {
        return true;
    }
#if !defined(__aarch64__)
    // clang pads an x86 entry with one five-byte nop where GCC writes five one-byte ones: the
    // same patch area (d2_lua_override.cpp HasPatchArea).
    static const uint8_t kOneByteNops[5] = { 0x90, 0x90, 0x90, 0x90, 0x90 };
    static const uint8_t kLongNop[4] = { 0x0F, 0x1F, 0x44, 0x00 };  // and its disp8
    return n == 5 && memcmp(pExpect, kOneByteNops, 5) == 0 && memcmp(p, kLongNop, 4) == 0;
#else
    return false;
#endif
}

// The patch area of this target: five nops (x86) or one (arm64, d503201f little-endian), and the
// first byte of what a patch puts there.
#if defined(__aarch64__)
const uint8_t kNops[4] = { 0x1f, 0x20, 0x03, 0xd5 };
const size_t kNopBytes = 4;
bool IsPatchJump(const void* p) {
    uint32_t n;
    memcpy(&n, p, sizeof(n));
    return (n & 0xfc000000u) == 0x14000000u;  // B
}
#else
const uint8_t kNops[5] = { 0x90, 0x90, 0x90, 0x90, 0x90 };
const size_t kNopBytes = 5;
bool IsPatchJump(const void* p) {
    return *(const uint8_t*)p == 0xE9;  // jmp rel32
}
#endif

struct Bound {
    D2LuaRuntime* pWasServer;
    D2LuaRuntime* pWasClient;
    Bound(D2LuaRuntime* pServer, D2LuaRuntime* pClient)
        : pWasServer(D2LuaOv_BindThread(D2LUA_SIDE_SERVER, pServer)), pWasClient(D2LuaOv_BindThread(D2LUA_SIDE_CLIENT, pClient)) {}
    ~Bound() {
        D2LuaOv_BindThread(D2LUA_SIDE_SERVER, pWasServer);
        D2LuaOv_BindThread(D2LUA_SIDE_CLIENT, pWasClient);
    }
};

D2LuaRuntime* Make(int nSide, const std::vector<std::string>& aOnly, const std::vector<std::string>& aRaw = {}) {
    return TestMakeRuntime(nSide, Roots(), aOnly, "", {}, {}, aRaw);
}

void RegistryTests() {
    printf("--- overrides: the registry\n");
    printf("  %s\n", D2LuaOv_Summary().c_str());
    printf("  this target %s patch entries\n", D2LuaOv_CanPatch() ? "can" : "cannot");
    const D2LuaOvEntry* e = D2LuaOv_Find("TestShared.Add");
    Check(e && strcmp(e->pszKinds, "nnn") == 0 && e->pThunk && e->nSide == (D2LUA_SIDE_SERVER | D2LUA_SIDE_CLIENT),
          "TestShared.Add: found by its engine path, kinds number(number, number), both sides");
#if defined(__i386__)
    Check(e && e->nConv == D2LUA_OV_FASTCALL && D2LuaOv_Find("TestShared.Scale")->nConv == D2LUA_OV_STDCALL &&
              D2LuaOv_Find("TestShared.Read")->nConv == D2LUA_OV_THISCALL && D2LuaOv_Find("TestShared.Half")->nConv == D2LUA_OV_CDECL,
          "  the conventions come from the functions' own types (fastcall, stdcall, thiscall, cdecl)");
#endif
    Check(D2LuaOv_Find("TestServer.Pick") && strcmp(D2LuaOv_Find("TestServer.Pick")->pszKinds, "wwwn") == 0 &&
              strcmp(D2LuaOv_Find("TestServer.Pick")->pszPointees, "D2UnitStrc|D2UnitStrc|D2UnitStrc") == 0,
          "TestServer.Pick: units in and out (w), their pointee names for the raw tier");
    Check(D2LuaOv_Find("TestShared.Sum") && D2LuaOv_Find("TestShared.Sum")->nRefused == D2LUA_OV_VARIADIC, "a variadic function is listed, refused");
    Check(D2LuaOv_Find("TestShared.Inlined") && D2LuaOv_Find("TestShared.Inlined")->nRefused == D2LUA_OV_INLINED,
          "an always_inline function is listed, refused as inlined");
    Check(D2LuaOv_Find("TestShared.Total") && D2LuaOv_Find("TestShared.Total")->nRefused == D2LUA_OV_BY_VALUE,
          "a record by value is listed, refused");
    Check(!D2LuaOv_Find("TestShared.NoSuch"), "an unknown path finds nothing");
    if (D2LuaOv_CanPatch()) {
        Check(EntryIs("TestShared.Add", kNops, kNopBytes, 0), "an entry nobody overrides: its nops at it");
    }
}

void TypedTests() {
    printf("--- overrides: the typed tier, one mod\n");
    ClearLog();
    D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovdouble" });
    Check(pRt != nullptr, "a server state with an overriding mod");
    if (!pRt) {
        return;
    }
    CheckLogged("[ovdouble] patch side 2 TestShared.Add nil", "patch(engine) ran once, before the game; engine.side; no raw tier");
    CheckLogged("[ovdouble] variadic false", "  overriding a variadic function raises");
    CheckLogged("variable argument list", "  with the reason");
    CheckLogged("[ovdouble] inlined false", "  overriding an inlined function raises");
    CheckLogged("inlined (always_inline) at its call sites", "  with the reason");
    CheckLogged("[ovdouble] byvalue false", "  overriding a function taking a record by value raises");
    CheckLogged("[ovdouble] server only true client only false", "a server state's engine has the server's functions, not the client's");
    CheckLogged("[ovdouble] unknown nil nil", "an unknown function or module is nil");
    if (D2LuaOv_CanPatch()) {
        Check(IsPatchJump(D2LuaOv_Find("TestShared.Add")->pEntry), "  the entry is patched: a jump to the thunk");
        Check(EntryIs("TestShared.Plain", kNops, kNopBytes, 0), "  an entry nobody overrides is not");
    }
    auto pAdd = FX(TestShared, Add);
    Check(pAdd(2, 3) == 5, "a thread bound to no state runs the original");
    {
        Bound b(pRt, nullptr);
        Check(pAdd(2, 3) == 10, "bound to the state: the override runs (next(a, b) * 2)");
        Check(FX(TestShared, Half)(3.0) == 1.75, "  a double in and out");
        Check(FX(TestShared, IsEven)(2) == false && FX(TestShared, IsEven)(3) == true, "  a bool in and out");
        Check(FX(TestShared, Wrap)(7) == 0xFFFFFFFFu && FX(TestShared, Wrap)(5) == 5, "  -1 returned for an unsigned result wraps");
        g_nFixtureCount = 0;
        FX(TestShared, Count)(3);
        Check(g_nFixtureCount == 6, "  void: next() called twice runs the original twice");
        int nRec = FX(TestShared, Recurse)(3);
        int nWant = D2LuaOv_CanPatch() ? 4006 : 1006;
        if (nRec != nWant) {
            printf("  Recurse(3) = %d, want %d\n", nRec, nWant);
        }
        Check(nRec == nWant, "  recursion: the original's own calls go through the patched entry (nested overrides)");
        FixtureThing a = { 1, { 10, 20, 30, 40 } }, c = { 2, { 0, 0, 0, 0 } };
        Check(FX(TestShared, Echo)(&a) == &a, "  an opaque pointer passes through");
        Check(FX(TestShared, Other)(&a, &c) == &a, "  pointers reordered by the mod: next(q, p)");
        Check(FX(TestShared, Read)(&a, 1) == 30, "  thiscall: the object and an argument");
        Check(FX(TestShared, CallsInlined)(2) == 111, "  a caller of an inlined function is overridable");
        int nOther = -1;
        std::thread t([&] { nOther = pAdd(2, 3); });
        t.join();
        Check(nOther == 5, "another thread, bound to no state, runs the original meanwhile");
    }
    Check(pAdd(2, 3) == 5, "unbound again: the original");
    ClearLog();
    TestStart(pRt, 1);
    CheckLogged("[ovdouble] late false", "an override outside patch(engine) raises");
    CheckLogged("overrides are made in patch(engine)", "  saying where they belong");
    D2LuaOvJournal j = D2LuaOv_JournalTotals();
    D2LuaRt_EndGame(pRt, 1);
    D2LuaRt_Destroy(pRt);
    if (D2LuaOv_CanPatch()) {
        Check(EntryIs("TestShared.Add", kNops, kNopBytes, 0) && D2LuaOv_PatchedCount() == 0,
              "the state destroyed: every entry it patched is restored (the nops back)");
        D2LuaOvJournal j2 = D2LuaOv_JournalTotals();
        Check(j2.nPatches == j2.nRestores && j.nPatches > 0, "  the journal: as many restores as patches");
        printf("  journal: %d patches, %d restores\n", j2.nPatches, j2.nRestores);
    }
    Check(pAdd(2, 3) == 5, "  and the function runs as before");
}

void ChainTests() {
    printf("--- overrides: chains in dependency order\n");
    ClearLog();
    D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovtop", "ovbase" });
    if (!pRt) {
        Check(0, "chain state");
        return;
    }
    Bound b(pRt, nullptr);
    ClearLog();
    int n = FX(TestShared, Scale)(2);
    Check(n == 70, "two mods: the dependent's override wraps its dependency's, next() reaching the original ((2*3+1)*10)");
    const char* pszLog = g_szTestLog;
    const char* p1 = strstr(pszLog, "top in 2");
    const char* p2 = strstr(pszLog, "base in 2");
    const char* p3 = strstr(pszLog, "base out 7");
    const char* p4 = strstr(pszLog, "top out 70");
    Check(p1 && p2 && p3 && p4 && p1 < p2 && p2 < p3 && p3 < p4, "  in order: top, base, original, base, top");
    Check(FX(TestShared, Chained)(5) == 14, "  next() with changed arguments ((5+1)+1)*2");
    D2LuaRt_Destroy(pRt);
}

void FaultTests() {
    printf("--- overrides: faults\n");
    FixtureThing a = { 1, { 0, 0, 0, 0 } }, c = { 2, { 0, 0, 0, 0 } };
    {
        ClearLog();
        D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovfault" });
        Bound b(pRt, nullptr);
        Check(FX(TestShared, Fail)(1) == 6, "an override that works");
        ClearLog();
        Check(FX(TestShared, Fail)(13) == 13, "an override that raises: the call falls back to the original");
        CheckLogged("its override of TestShared.Fail raised", "  logged");
        CheckLogged("unlucky", "  with the error");
        Check(D2LuaRt_IsFaulted(pRt, "ovfault"), "  the mod is faulted");
        Check(FX(TestShared, Fail)(1) == 1 && FX(TestShared, Echo)(&a) == &a, "  and every override of it is gone");
        D2LuaRt_Destroy(pRt);
    }
    {
        ClearLog();
        D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovfault" });
        Bound b(pRt, nullptr);
        ClearLog();
        Check(FX(TestShared, Echo)(&a) == &a, "a result of the wrong type (a string for a pointer): the original's result");
        CheckLogged("returned not a pointer of the call", "  logged as what it returned");
        Check(D2LuaRt_IsFaulted(pRt, "ovfault"), "  the mod is faulted");
        D2LuaRt_Destroy(pRt);
    }
    {
        ClearLog();
        D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovbadptr" });
        Bound b(pRt, nullptr);
        FX(TestShared, Echo)(&a);
        ClearLog();
        Check(FX(TestShared, Other)(&c, &c) == &c, "a pointer kept from another call handed to next(): refused, the original runs");
        CheckLogged("is a pointer this call was not given", "  next() says why");
        Check(D2LuaRt_IsFaulted(pRt, "ovbadptr"), "  the mod is faulted");
        D2LuaRt_Destroy(pRt);
    }
    {
        ClearLog();
        D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovspin" });
        Bound b(pRt, nullptr);
        Clock::time_point t0 = Clock::now();
        int n = FX(TestShared, Slow)(4);
        int nMs = (int)std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
        Check(n == 4 && nMs < (int)kTestBudgetMs * 4, "an override that never ends: stopped by the time budget, the original's result");
        printf("  stopped after %d ms\n", nMs);
        CheckLogged("ran past its time budget", "  the budget's fault");
        Check(D2LuaRt_IsFaulted(pRt, "ovspin"), "  the mod is faulted");
        D2LuaRt_Destroy(pRt);
    }
    {
        ClearLog();
        D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovspin" });
        Bound b(pRt, nullptr);
        Check(FX(TestShared, Yields)(5) == 5, "an override that yields: refused, the original runs");
        CheckLogged("yielded (an override runs to its end", "  logged");
        D2LuaRt_Destroy(pRt);
    }
    {
        ClearLog();
        D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovpatchfail" });
        Bound b(pRt, nullptr);
        CheckLogged("patch fails after one override", "a patch that raises is logged");
        Check(FX(TestShared, Plain)(1) == 2, "  and keeps none of its overrides");
        if (D2LuaOv_CanPatch()) {
            Check(EntryIs("TestShared.Plain", kNops, kNopBytes, 0), "  its entry is restored");
        }
        D2LuaRt_Destroy(pRt);
    }
    {
        ClearLog();
        D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovbadkey" });
        CheckLogged("the mod has no entry point 'pach'", "defineMod with a key that is no entry point: the mod does not load");
        D2LuaRt_Destroy(pRt);
    }
}

void SideTests() {
    printf("--- overrides: sides and threads\n");
    ClearLog();
    D2LuaRuntime* pClient = Make(D2LUA_SIDE_CLIENT, { "ovclient" });
    D2LuaRuntime* pServer = Make(D2LUA_SIDE_SERVER, { "ovhot" });
    CheckLogged("[ovclient] client engine 4 true true", "a client state's engine: side 4, the client's functions, not the server's");
    auto pAdd = FX(TestShared, Add);
    auto pClientOnly = FX(TestClient, ClientOnly);
    auto pServerOnly = FX(TestServer, ServerOnly);
    {
        Bound b(nullptr, pClient);
        Check(pAdd(1, 2) == 1003 && pClientOnly(1) == 3, "the client's thread: the client state's overrides");
        Check(pServerOnly(4) == 4, "  a server function on the client's thread runs the original");
    }
    {
        Bound b(pServer, pClient);
        Check(pAdd(1, 2) == 3, "a shared function inside a server scope uses the server state (no override there)");
        Check(pClientOnly(1) == 3, "  a client function there still uses the client state");
    }
    D2LuaRt_Destroy(pServer);
    D2LuaRt_Destroy(pClient);
}

// Entries patched and restored while another thread keeps calling through them (bound to no state,
// so it runs the original every time): it never stops in the middle of a jump.
void ConcurrentTests() {
    printf("--- overrides: patching while another thread runs the entry\n");
    if (!D2LuaOv_CanPatch()) {
        printf("SKIP no patching on this target\n");
        return;
    }
    std::atomic<bool> bStop{ false };
    std::atomic<long> nCalls{ 0 }, nWrong{ 0 };
    auto pHot = FX(TestShared, Hot);
    std::thread t([&] {
        while (!bStop) {
            for (int i = 0; i < 1000; i++) {
                if (pHot(i) != i + 1) {
                    nWrong++;
                }
            }
            nCalls += 1000;
        }
    });
    D2LuaOvJournal j0 = D2LuaOv_JournalTotals();
    for (int n = 0; n < 40; n++) {
        D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovhot" });
        D2LuaRt_Destroy(pRt);
    }
    bStop = true;
    t.join();
    D2LuaOvJournal j1 = D2LuaOv_JournalTotals();
    printf("  %ld calls on the other thread, %d patches and %d restores meanwhile\n", nCalls.load(), j1.nPatches - j0.nPatches,
           j1.nRestores - j0.nRestores);
    Check(nWrong == 0 && nCalls > 0 && j1.nPatches - j0.nPatches == 40, "  every call there ran the original; every patch was made");
}

void RawTests() {
    printf("--- overrides: the raw tier\n");
    ClearLog();
    D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovraw" }, { "ovraw" });
    CheckLogged("[ovraw] raw tier true", "a granted mod gets engine.unsafe");
    {
        Bound b(pRt, nullptr);
        FixtureThing a = { 7, { 10, 20, 30, 40 } };
        ClearLog();
        int n = FX(TestShared, Read)(&a, 1);
        CheckLogged("[ovraw] raw arg cdata 7 30", "  pointers arrive as cdata of their type, fields read through ffi");
        Check(n == 30 && a.nValue == 8, "  written through ffi, next() takes the cdata back");
        Check(FX(TestShared, Echo)(&a) == &a, "  a cdata result becomes the pointer");
    }
    D2LuaRt_Destroy(pRt);
    ClearLog();
    pRt = Make(D2LUA_SIDE_SERVER, { "ovraw" });
    CheckLogged("[ovraw] raw tier false", "without the grant engine.unsafe is nil");
    D2LuaRt_Destroy(pRt);
    ClearLog();
    pRt = Make(D2LUA_SIDE_SERVER, { "ovnoraw" });
    CheckLogged("[ovnoraw] no raw tier true nil false", "the engine is read-only and holds no raw tier");
    CheckLogged("[ovnoraw] pairs 0 false", "  pairs walks nothing, the metatable is locked");
    {
        Bound b(pRt, nullptr);
        FixtureThing a = { 7, { 0, 0, 0, 0 } };
        ClearLog();
        FX(TestShared, Echo)(&a);
        CheckLogged("[ovnoraw] opaque userdata false false nil nil", "a typed override's pointer cannot be read or indexed; no ffi, no jit");
    }
    D2LuaRt_Destroy(pRt);
}

// Plain records by value: copied to and from Lua as tables of their fields.
void RecordTests() {
    printf("--- overrides: records by value\n");
    const D2LuaOvEntry* e = D2LuaOv_Find("TestShared.Area");
    Check(e && strcmp(e->pszKinds, "nc") == 0 && e->nRefused == D2LUA_OV_OK, "a plain record by value is overridable (kind c)");
    if (!D2LuaOv_CanPatch()) {
        return;
    }
    ClearLog();
    D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovrecord" });
    {
        Bound b(pRt, nullptr);
        FixturePoint p = { 3, 4 };
        ClearLog();
        int n = TestShared::Area(p);
        CheckLogged("[ovrecord] area table 3 4", "  the record arrives as a table of its fields");
        Check(n == 40, "  next() takes a table back (a changed copy)");
        Check(p.x == 3 && p.y == 4, "  the caller's record is untouched");
        FixturePoint q = TestShared::Swap(p, 1);
        Check(q.x == 105 && q.y == 4, "  a record result: next() returns a table, the override's table becomes the result");
        ClearLog();
        FixturePoint r = { 1, 2 };
        Check(TestShared::Area(r) == 2, "  a table without a field: the mod faults, the original runs");
        CheckLogged("must be a record (a table) with a number of its type in field 'y'", "  logged with the field");
    }
    D2LuaRt_Destroy(pRt);
}

// Member functions: self first, in both tiers; a static member has none.
void MemberTests() {
    printf("--- overrides: member functions\n");
    const D2LuaOvEntry* e = D2LuaOv_Find("TestShared.Counter.Bump");
    Check(e && strcmp(e->pszKinds, "npn") == 0 && e->pEntry == [] {
              auto pmf = &TestShared::Counter::Bump;
              return D2LuaOv::EntryOfBytes(&pmf, sizeof(pmf), true);
          }(),
          "a member is listed with self as its first parameter (kinds npn), at its own entry");
    e = D2LuaOv_Find("TestShared.Counter.Twice");
    Check(e && strcmp(e->pszKinds, "nn") == 0, "a static member has no self");
    Check(D2LuaOv_CanPatch(), "  (the member checks run through patched entries)");
    if (!D2LuaOv_CanPatch()) {
        return;
    }
    ClearLog();
    D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovmember" });
    {
        Bound b(pRt, nullptr);
        TestShared::Counter c = { 1 };
        ClearLog();
        int n = c.Bump(5);
        CheckLogged("[ovmember] bump userdata 5", "  the object arrives as an opaque value (typed tier)");
        Check(n == 1011 && c.nTotal == 11, "  next(self, ...) runs the member on that object");
        Check(c.BumpFast(2) == 14 && c.nTotal == 14, "a __fastcall member: next with self and changed arguments");
        Check(c.BumpStd(2, 3) == 200 && c.nTotal == 20, "a __stdcall member: arguments reordered, the result changed");
        const TestShared::Counter& cc = c;
        Check(cc.Peek(1) == 28, "a const member");
        Check(TestShared::Counter::Twice(4) == 10, "a static member: no self");
        TestShared::Counter d = { 50 };
        ClearLog();
        d.BumpFast(99);
        Check(d.nTotal == 149 && c.nTotal == 20, "  next() given an object the call was not given: refused, the original runs on the call's own");
        CheckLogged("argument 1 of TestShared.Counter.BumpFast is a pointer this call was not given", "  logged as the override's fault");
        Check(d.BumpFast(1) == 150 && c.Bump(1) == 21, "  the faulted mod's overrides are gone: the originals");
    }
    D2LuaRt_Destroy(pRt);
    Check(D2LuaOv_PatchedCount() == 0, "the state destroyed: the members' entries are restored");
    ClearLog();
    pRt = Make(D2LUA_SIDE_SERVER, { "ovmemraw" }, { "ovmemraw" });
    {
        Bound b(pRt, nullptr);
        TestShared::Counter c = { 3 };
        ClearLog();
        int n = c.Bump(1);
        CheckLogged("[ovmemraw] raw self cdata 3", "the raw tier: self as a typed cdata pointer, fields read");
        Check(n == 104 && c.nTotal == 104, "  and written through it");
    }
    D2LuaRt_Destroy(pRt);
}

// A polymorphic class: virtual members overridden at their own bodies, reached through the vtable
// and by a qualified call; a derived class's override apart; constructors and destructors refused.
void VirtualTests() {
    printf("--- overrides: virtual member functions\n");
    const D2LuaOvEntry* e = D2LuaOv_Find("TestShared.Shape.Measure");
    TestShared::Shape tProbe(3);
    Check(e && strcmp(e->pszKinds, "npn") == 0 && e->pEntry != nullptr, "a virtual member is listed with self first, at an entry");
    Check(e && e->pEntry == (*reinterpret_cast<void* const* const*>(&tProbe))[2],
          "  its entry is the body the class's vtable holds (Measure follows the two destructor slots)");
    e = D2LuaOv_Find("TestShared.Square.Measure");
    Check(e && e->pEntry && e->pEntry != D2LuaOv_Find("TestShared.Shape.Measure")->pEntry, "  the derived class's override has its own entry");
    e = D2LuaOv_Find("TestShared.Shape.Constructor");
    Check(e && e->nRefused == D2LUA_OV_SPECIAL && strcmp(e->pszKinds, "vpn") == 0, "a constructor is listed, refused");
    e = D2LuaOv_Find("TestShared.Shape.Destructor");
    Check(e && e->nRefused == D2LUA_OV_SPECIAL, "  so is a destructor");
    // The records generator's declarations of the polymorphic classes against the compiler's layout.
    {
        lua_State* L = luaL_newstate();
        luaL_openlibs(L);
        lua_pushstring(L, kD2LuaFfiFixtureCdef);
        lua_setglobal(L, "cdef");
        const char* pszLayout =
            "local ffi = require('ffi'); ffi.cdef(cdef)\n"
            "return ffi.sizeof('struct Shape'), ffi.offsetof('struct Shape', 'nSides'), ffi.sizeof('struct Square'),\n"
            "    ffi.offsetof('struct Square', 'nSides'), ffi.offsetof('struct Square', 'nEdge'), ffi.offsetof('struct Square', '__vptr')";
        bool bRan = luaL_dostring(L, pszLayout) == 0;
        TestShared::Square tSquare(2);
        const char* p = reinterpret_cast<const char*>(&tSquare);
        auto at = [&](int i) { return (long)lua_tointeger(L, i); };
        Check(bRan && at(1) == (long)sizeof(TestShared::Shape) && at(2) == (long)((const char*)&tProbe.nSides - (const char*)&tProbe),
              "the raw tier declares a polymorphic class with the compiler's layout (the vtable pointer first)");
        Check(bRan && at(3) == (long)sizeof(TestShared::Square) && at(4) == (long)((const char*)&tSquare.nSides - p)
                  && at(5) == (long)((const char*)&tSquare.nEdge - p) && at(6) == 0,
              "  a derived class: the base's members first, its own after the base's data");
        lua_close(L);
    }
    if (!D2LuaOv_CanPatch()) {
        return;
    }
    ClearLog();
    D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovvirtual" });
    CheckLogged("[ovvirtual] special Constructor false true true", "  overriding a constructor raises, with the reason");
    CheckLogged("[ovvirtual] special Destructor false true true", "  and a destructor");
    {
        Bound b(pRt, nullptr);
        TestShared::Shape* pShape = new TestShared::Shape(3);
        TestShared::Shape* pSquare = new TestShared::Square(5);
        ClearLog();
        Check(pShape->Measure(2) == 1006, "a call through the vtable runs the override");
        CheckLogged("[ovvirtual] measure userdata 2", "  self arrives as an opaque value");
        Check(pShape->TestShared::Shape::Measure(1) == 1003, "  so does a qualified (direct) call of the body");
        Check(pSquare->Measure(1) == 52, "the derived class's own override: through the base's vtable slot, its own chain");
        Check(pSquare->TestShared::Shape::Measure(1) == 1004, "  the base's body called on it: the base's chain");
        Check(pShape->Grow(2) == 23 && pShape->nSides == 23, "a __fastcall virtual: next with a changed argument");
        Check(pShape->Sides() == 123, "a member of a polymorphic class that is not virtual");
        int nDestroyed = TestShared::g_nFixtureShapesDestroyed;
        delete pShape;
        delete pSquare;
        Check(TestShared::g_nFixtureShapesDestroyed == nDestroyed + 2, "  the destructors run untouched");
    }
    D2LuaRt_Destroy(pRt);
    ClearLog();
    pRt = Make(D2LUA_SIDE_SERVER, { "ovvirtraw" }, { "ovvirtraw" });
    {
        Bound b(pRt, nullptr);
        TestShared::Square tSquare(6);
        ClearLog();
        Check(tSquare.Grow(1) == 15 && tSquare.nSides == 15, "the raw tier: a derived object's base members written through self");
        CheckLogged("[ovvirtraw] raw self cdata 4", "  read through the declared record");
    }
    D2LuaRt_Destroy(pRt);
    TestShared::Shape tShape(3);
    TestShared::Shape* p = &tShape;
    Check(p->Measure(2) == 6 && p->Sides() == 3, "the state destroyed: the virtual bodies are restored");
}

// A hot override, through its patched entry, against the same body not overridden.
void HotTests(bool bBench) {
    printf("--- overrides: a hot override runs compiled\n");
    ClearLog();
    D2LuaRuntime* pRt = Make(D2LUA_SIDE_SERVER, { "ovhot" });
    lua_State* L = D2LuaRt_State(pRt);
    // jit.attach from the host (the mods have no jit): count traces started and stopped in the
    // override's chunk, and the aborts with their reasons.
    lua_getfield(L, LUA_REGISTRYINDEX, "_LOADED");
    lua_getfield(L, -1, "jit");
    lua_setglobal(L, "ov_jit");
    lua_pop(L, 1);
    // jit.util is preloaded, not loaded: the host opens no package library
    lua_getfield(L, LUA_REGISTRYINDEX, "_PRELOAD");
    lua_getfield(L, -1, "jit.util");
    if (lua_isfunction(L, -1)) {
        lua_call(L, 0, 1);
    }
    lua_setglobal(L, "ov_jitutil");
    lua_pop(L, 1);
    const char* pszAttach =
        "ov_trace = { start = 0, stop = 0, abort = 0, why = {}, lines = {} } local jit = ov_jit local util = ov_jitutil "
        "local cur = {} "
        "jit.attach(function(what, tr, func, pc, otr, oex) "
        "  local info = func and util.funcinfo(func) or {} "
        "  if what == 'start' then cur[tr] = info.source or '?' "
        "    if (info.source or ''):find('ovhot') then ov_trace.start = ov_trace.start + 1 ov_trace.lines[#ov_trace.lines + 1] = 'TRACE ' .. tr .. ' start ' .. tostring(info.loc) end "
        "  elseif what == 'stop' then if (cur[tr] or ''):find('ovhot') then ov_trace.stop = ov_trace.stop + 1 ov_trace.lines[#ov_trace.lines + 1] = 'TRACE ' .. tr .. ' stop' end "
        "  elseif what == 'abort' then if (cur[tr] or ''):find('ovhot') then ov_trace.abort = ov_trace.abort + 1 ov_trace.why[#ov_trace.why + 1] = tostring(otr) .. ' ' .. tostring(oex) end end "
        "end, 'trace')";
    if (luaL_dostring(L, pszAttach) != 0) {
        printf("  attach: %s\n", lua_tostring(L, -1));
        lua_pop(L, 1);
    }
    auto pHot = FX(TestShared, Hot);
    auto pPlain = FX(TestShared, Plain);
    long long nSum = 0;
    {
        Bound b(pRt, nullptr);
        for (int i = 0; i < 20000; i++) {
            nSum += pHot(i);
        }
    }
    Check(nSum == 20000LL * 19999 / 2 + 2 * 20000, "a hot override computes (next(a) + 1, 20000 calls)");
    luaL_dostring(L, "return ov_trace.start, ov_trace.stop, ov_trace.abort, table.concat(ov_trace.lines, '; '), table.concat(ov_trace.why, '; ')");
    int nStart = (int)lua_tointeger(L, -5), nStop = (int)lua_tointeger(L, -4), nAbort = (int)lua_tointeger(L, -3);
    printf("  traces in the override's chunk: %d started, %d stopped, %d aborted\n  %s\n", nStart, nStop, nAbort, lua_tostring(L, -2));
    if (nAbort) {
        printf("  aborts: %s\n", lua_tostring(L, -1));
    }
    lua_pop(L, 5);
    Check(nStop >= 1, "  LuaJIT compiled the override (a trace in its chunk)");
    if (bBench) {
        const int kN = 2000000;
        volatile int nSink = 0;
        Clock::time_point t0 = Clock::now();
        for (int i = 0; i < kN; i++) {
            nSink += pPlain(i);
        }
        double nPlain = std::chrono::duration<double, std::nano>(Clock::now() - t0).count() / kN;
        double nPatchedIdle = 0;
        {
            // a patched entry, called on a thread whose state has no override of it
            Bound b(nullptr, nullptr);
            t0 = Clock::now();
            for (int i = 0; i < kN; i++) {
                nSink += pHot(i);
            }
            nPatchedIdle = std::chrono::duration<double, std::nano>(Clock::now() - t0).count() / kN;
        }
        double nOver = 0;
        {
            Bound b(pRt, nullptr);
            t0 = Clock::now();
            for (int i = 0; i < kN / 4; i++) {
                nSink += pHot(i);
            }
            nOver = std::chrono::duration<double, std::nano>(Clock::now() - t0).count() / (kN / 4);
        }
        double nOverInterp = 0;
        {
            // the same with the JIT off: what the traces save (or cost, where a trace exits to call next())
            Bound b(pRt, nullptr);
            luaJIT_setmode(L, 0, LUAJIT_MODE_ENGINE | LUAJIT_MODE_OFF);
            t0 = Clock::now();
            for (int i = 0; i < kN / 4; i++) {
                nSink += pHot(i);
            }
            nOverInterp = std::chrono::duration<double, std::nano>(Clock::now() - t0).count() / (kN / 4);
            luaJIT_setmode(L, 0, LUAJIT_MODE_ENGINE | LUAJIT_MODE_ON);
        }
        printf("bench override: original %.1f ns/call, patched with no override on this thread %.1f ns/call, overridden %.1f ns/call "
               "(interpreted %.1f) (%d-bit)\n",
               nPlain, nPatchedIdle, nOver, nOverInterp, (int)sizeof(void*) * 8);
        // What one guarded entry into Lua costs on its own, the bulk of an overridden call.
        int nMod = D2LuaHost_ModId(L, "ovhot");
        luaL_dostring(L, "ov_empty = function(a) return a end");
        const int kE = kN / 8;
        t0 = Clock::now();
        for (int i = 0; i < kE; i++) {
            lua_getglobal(L, "ov_empty");
            lua_pushinteger(L, i);
            int nPushed = 0;
            D2LuaHost_CallAs(L, nMod, 1, &nPushed);
            lua_pop(L, nPushed);
        }
        double nCallAs = std::chrono::duration<double, std::nano>(Clock::now() - t0).count() / kE;
        lua_State* co = lua_newthread(L);
        lua_State* cs = lua_newthread(L);
        t0 = Clock::now();
        for (int i = 0; i < kE; i++) {
            lua_settop(co, 0);
            lua_getglobal(co, "ov_empty");
            lua_pushinteger(co, i);
            int nRes = 0;
            D2LuaHost_ResumeAs(cs, co, nMod, 1, &nRes);
        }
        double nResume = std::chrono::duration<double, std::nano>(Clock::now() - t0).count() / kE;
        t0 = Clock::now();
        for (int i = 0; i < kE; i++) {
            lua_getglobal(L, "ov_empty");
            lua_pushinteger(L, i);
            lua_pcall(L, 1, 1, 0);
            lua_pop(L, 1);
        }
        double nPcall = std::chrono::duration<double, std::nano>(Clock::now() - t0).count() / kE;
        lua_pop(L, 2);
        printf("bench entry: CallAs %.1f ns, ResumeAs %.1f ns, bare lua_pcall %.1f ns\n", nCallAs, nResume, nPcall);
        (void)nSink;
    }
    D2LuaRt_Destroy(pRt);
}

}  // namespace

// The units of a server state's world (d2_lua_test_engine.cpp runs this with its stand-in world).
void RunOverrideUnitTests(D2LuaRuntime* pRt, D2UnitStrc* pA, D2UnitStrc* pB) {
    Bound b(pRt, nullptr);
    ClearLog();
    D2UnitStrc* p = FX(TestServer, Pick)(pA, pB, 0);
    CheckLogged("[ovunit] pick userdata true true 0 function", "units arrive as the world's handles, valid, with their members (no server entry)");
    Check(p == pB, "  handles handed to next() in another order become those units");
    p = FX(TestServer, Pick)(pA, nullptr, 1);
    Check(p == pA, "  nil where the call was given null");
}

void RunOverrideTests(const char* pszRoot, bool bBench) {
    g_sTestRoot = pszRoot;
    RegistryTests();
    TypedTests();
    ChainTests();
    FaultTests();
    SideTests();
    ConcurrentTests();
    RawTests();
    RecordTests();
    MemberTests();
    VirtualTests();
    HotTests(bBench);
    if (D2LuaOv_CanPatch()) {
        Check(D2LuaOv_PatchedCount() == 0, "overrides: every state gone, no entry is patched");
    }
}
#endif
