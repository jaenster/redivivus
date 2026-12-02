// The functions the host test overrides, written the way the tree writes its own (namespaces, one
// definition head per line, the calling conventions), so the generator reads them as it reads the
// game: test/generated/d2_lua_override_fixture.ov.cpp is their table. TestShared runs on both sides,
// TestServer on the server's, TestClient on the client's.
#pragma once

#if D2_FEATURE_MODS && D2_LUA_HOST_TEST
#include <stdint.h>

#if !defined(_WIN32)
#if defined(__i386__)
#define __fastcall __attribute__((fastcall))
#define __stdcall __attribute__((stdcall))
#define __thiscall __attribute__((thiscall))
#define __cdecl __attribute__((cdecl))
#else
#define __fastcall
#define __stdcall
#define __thiscall
#define __cdecl
#endif
#endif
#ifndef D2_FORCEINLINE
#define D2_FORCEINLINE inline __attribute__((always_inline))
#endif

struct D2UnitStrc;
struct D2SkillStrc;
struct D2DynamicPathStrc;
struct D2RoomStrc;
struct D2StatListStrc;
struct FixtureThing {
    int nValue;
    int aData[4];
};
struct FixturePoint {
    int x, y;
};

extern int g_nFixtureCount;

namespace TestShared {
int __fastcall Add(int a, int b);
int __stdcall Scale(int a);
double __cdecl Half(double v);
bool __stdcall IsEven(int a);
uint32_t __fastcall Wrap(uint32_t a);
FixtureThing* __stdcall Echo(FixtureThing* p);
FixtureThing* __fastcall Other(FixtureThing* p, FixtureThing* q);
int __fastcall Read(FixtureThing* pThis, int, int k);
void __fastcall Count(int n);
int __stdcall Recurse(int n);
int __cdecl Sum(int n, ...);
int __fastcall Hot(int a);
int __fastcall Plain(int a);
D2_FORCEINLINE int Inlined(int a) {
    return a * 5;
}
int __stdcall CallsInlined(int a);
int __stdcall Area(FixturePoint p);
FixturePoint __fastcall Swap(FixturePoint p, int k);
int __stdcall Total(FixtureThing t);
int __fastcall Fail(int a);
int __fastcall Slow(int a);
int __fastcall Yields(int a);
int __fastcall Chained(int a);

// Member functions: a default (thiscall on i686) one, others with their own convention, a const
// one, and a static one (no self).
class Counter {
public:
    int nTotal;
    int Bump(int n);
    int __fastcall BumpFast(int n);
    int __stdcall BumpStd(int a, int b);
    int Peek(int k) const;
    static int __stdcall Twice(int a);
};
// A polymorphic class: virtual members (one a derived class overrides too), a member that is not
// virtual, and a constructor and destructor, all defined out of the class.
class Shape {
public:
    int nSides;
    explicit Shape(int n);
    virtual ~Shape();
    virtual int Measure(int k) const;
    virtual int __fastcall Grow(int n);
    int Sides() const;
};
class Square : public Shape {
public:
    int nEdge;
    explicit Square(int e);
    int Measure(int k) const override;
};
extern int g_nFixtureShapesDestroyed;
// The engine's records through the raw tier's declared layouts (d2_lua_ffi_test.cpp).
int __fastcall Records(D2SkillStrc* pSkill, D2DynamicPathStrc* pPath, D2RoomStrc* pRoom, D2StatListStrc* pList);
}  // namespace TestShared

namespace TestServer {
int __fastcall ServerOnly(int a);
D2UnitStrc* __fastcall Pick(D2UnitStrc* a, D2UnitStrc* b, int which);
}  // namespace TestServer

namespace TestClient {
int __fastcall ClientOnly(int a);
}  // namespace TestClient
#endif
