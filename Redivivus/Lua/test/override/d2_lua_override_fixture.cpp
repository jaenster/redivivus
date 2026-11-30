// See d2_lua_override_fixture.h. Built through its table (test/generated/d2_lua_override_fixture.ov.cpp),
// which #includes this file; on an x86 target with the patchable entries a mods build gives the game.
#if D2_FEATURE_MODS && D2_LUA_HOST_TEST
#include "Redivivus/Lua/test/override/d2_lua_override_fixture.h"

#include <stdarg.h>

int g_nFixtureCount = 0;

namespace TestShared {

int __fastcall Add(int a, int b) {
    return a + b;
}

int __stdcall Scale(int a) {
    return a * 3;
}

double __cdecl Half(double v) {
    return v / 2;
}

bool __stdcall IsEven(int a) {
    return (a & 1) == 0;
}

uint32_t __fastcall Wrap(uint32_t a) {
    return a;
}

FixtureThing* __stdcall Echo(FixtureThing* p) {
    return p;
}

FixtureThing* __fastcall Other(FixtureThing* p, FixtureThing* q) {
    return q ? q : p;
}

int __thiscall Read(FixtureThing* pThis, int k) {
    return pThis->aData[k & 3];
}

void __fastcall Count(int n) {
    g_nFixtureCount += n;
}

int __stdcall Recurse(int n) {
    return n <= 0 ? 0 : n + Recurse(n - 1);
}

int __cdecl Sum(int n, ...) {
    va_list ap;
    va_start(ap, n);
    int s = 0;
    for (int i = 0; i < n; i++) {
        s += va_arg(ap, int);
    }
    va_end(ap);
    return s;
}

int __fastcall Hot(int a) {
    return a + 1;
}

int __fastcall Plain(int a) {
    return a + 1;
}

int __stdcall CallsInlined(int a) {
    return Inlined(a) + 1;
}

int __stdcall Area(FixturePoint p) {
    return p.x * p.y;
}

FixturePoint __fastcall Swap(FixturePoint p, int k) {
    FixturePoint q = { p.y + k, p.x + k };
    return q;
}

int __stdcall Total(FixtureThing t) {
    return t.nValue + t.aData[0];
}

int __fastcall Fail(int a) {
    return a;
}

int __fastcall Slow(int a) {
    return a;
}

int __fastcall Yields(int a) {
    return a;
}

int __fastcall Chained(int a) {
    return a;
}

int Counter::Bump(int n) {
    nTotal += n;
    return nTotal;
}

int __fastcall Counter::BumpFast(int n) {
    nTotal += n;
    return nTotal;
}

int __stdcall Counter::BumpStd(int a, int b) {
    nTotal += a * b;
    return nTotal;
}

int Counter::Peek(int k) const {
    return nTotal + k;
}

int __stdcall Counter::Twice(int a) {
    return a * 2;
}

int __fastcall Records(D2SkillStrc* pSkill, D2DynamicPathStrc* pPath, D2RoomStrc* pRoom, D2StatListStrc* pList) {
    return (pSkill ? 1 : 0) + (pPath ? 2 : 0) + (pRoom ? 4 : 0) + (pList ? 8 : 0);
}

}  // namespace TestShared

namespace TestServer {

int __fastcall ServerOnly(int a) {
    return a;
}

D2UnitStrc* __fastcall Pick(D2UnitStrc* a, D2UnitStrc* b, int which) {
    return which ? b : a;
}

}  // namespace TestServer

namespace TestClient {

int __fastcall ClientOnly(int a) {
    return a;
}

}  // namespace TestClient

namespace TestShared {

int g_nFixtureShapesDestroyed = 0;

Shape::Shape(int n) : nSides(n) {
}

Shape::~Shape() {
    g_nFixtureShapesDestroyed++;
}

int Shape::Measure(int k) const {
    return nSides * k;
}

int __fastcall Shape::Grow(int n) {
    nSides += n;
    return nSides;
}

int Shape::Sides() const {
    return nSides;
}

Square::Square(int e) : Shape(4), nEdge(e) {
}

int Square::Measure(int k) const {
    return nEdge * nEdge + k;
}

}  // namespace TestShared
#endif
