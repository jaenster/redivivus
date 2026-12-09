// What the generated override tables (Redivivus/Lua/generated/override/, written by
// Redivivus/Lua/tools/src/overrides.ts from the tree's own functions) are made of: one entry per
// function of the compiled tree, built by templates from the function's own type, so the thunk
// that takes the native calling convention, the call of the original from Lua and the kinds of
// its parameters all come from the compiler, never from a hand-written signature.
//
// A table is included at the end of the unit that defines its functions (the generated wrapper
// "#include"s the Source unit first), so static functions are reachable too.
//
// No Lua header is included here: the units that include this are game units. Everything that
// touches Lua is in d2_lua_override.cpp, behind the D2LuaOv_* functions below.
#pragma once

#if D2_FEATURE_MODS
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <tuple>
#include <type_traits>
#include <utility>

struct lua_State;
struct D2UnitStrc;

// Why a function cannot be overridden (D2LuaOvEntry::nRefused); 0 for none.
enum D2LuaOvRefusal {
    D2LUA_OV_OK = 0,
    D2LUA_OV_VARIADIC = 1,       // takes "...": a thunk cannot pass the arguments on
    D2LUA_OV_BY_VALUE = 2,       // a parameter or the result is a record by value
    D2LUA_OV_INLINED = 3,        // always_inline: its call sites hold copies of the body
    D2LUA_OV_HEADER_STATIC = 4,  // static in a header: every unit has its own copy
    D2LUA_OV_MEMBER = 5,         // a member function (needs an object)
    D2LUA_OV_NO_ENTRY = 6,       // its entry has no patch area (found at run time)
    D2LUA_OV_TOO_MANY = 7,       // more parameters than a frame holds
    D2LUA_OV_ABSENT = 8,         // compiled out on this target (an #if around it): no entry at all
    D2LUA_OV_SPECIAL = 9,        // a constructor or destructor: several copies, inlined; no one entry
};

enum { D2LUA_OV_CDECL = 0, D2LUA_OV_STDCALL = 1, D2LUA_OV_FASTCALL = 2, D2LUA_OV_THISCALL = 3 };
enum { D2LUA_OV_MAX_ARGS = 24 };

// One overridable function. Built by D2LUA_OV / D2LUA_OV_REFUSED.
struct D2LuaOvEntry {
    const char* pszPath;    // the engine path: "D2Common.Skills.GetSkillLevel"
    void* pEntry;           // the function
    void* pThunk;           // the thunk its entry jumps to when overridden (null when refused)
    int (*pfnCall)(lua_State* L);  // the original, called from Lua (the last next())
    const char* pszKinds;   // result then parameters: v void, n number, b boolean, w unit, p pointer, r reference
    const char* pszPointees;  // the types the pointers (w p r, in order) point to, "|"-separated (the raw tier)
    uint8_t nConv;
    uint8_t nSide;          // D2LUA_SIDE_SERVER | D2LUA_SIDE_CLIENT
    uint8_t nRefused;       // D2LuaOvRefusal
    int* pId;               // where the registry writes the entry's id, which its thunk reads (null when refused)
};

// One generated table (a Source unit's functions). Each adds itself to the registry from a static
// constructor (D2LuaOvRegistrar), so the registry holds the tables of whatever units the target
// compiles. The ids are the registry's, handed out when it is built: a table holds no number that
// depends on another unit's functions.
struct D2LuaOvTable {
    const D2LuaOvEntry* pEntries;
    int nCount;
    D2LuaOvTable* pNext;
};
struct D2LuaOvRegistrar {
    explicit D2LuaOvRegistrar(D2LuaOvTable* pTable);
};

// The frame of one overridden call, on the thunk's stack.
struct D2LuaOvFrame {
    struct D2LuaOvState* pState;
    lua_State* L;
    D2LuaOvFrame* pPrev;
    int nId;
    int nBase;   // stack index below the pushed arguments
    int nArgs;
    int nDepth;  // the host's owner depth on entry
    // The pointers the call was given and the ones next() returned, with their C type: the only
    // pointers a mod of the typed tier may hand back.
    uintptr_t aArg[D2LUA_OV_MAX_ARGS];
    const void* aArgType[D2LUA_OV_MAX_ARGS];
    uintptr_t aSeen[8];
    const void* aSeenType[8];
    int nSeen;
    bool bTrusted;  // the layer reading or returning pointers now is of the raw tier: taken as they are
};

// --- the native side of a thunk (d2_lua_override.cpp) ----------------------------------------------
// Whether this thread's state for the function's side has an override of it; fills the frame.
bool D2LuaOv_Begin(D2LuaOvFrame* pFrame, int nId);
void D2LuaOv_PushNumber(D2LuaOvFrame* pFrame, double nValue);
void D2LuaOv_PushInteger(D2LuaOvFrame* pFrame, int64_t nValue);
void D2LuaOv_PushBool(D2LuaOvFrame* pFrame, bool bValue);
void D2LuaOv_PushPointer(D2LuaOvFrame* pFrame, int i, const void* p, const void* pType, bool bUnit);
// Run the chain on the pushed arguments; false when no override ran to the end (every one faulted):
// the caller then runs the original.
bool D2LuaOv_Invoke(D2LuaOvFrame* pFrame);
// The result the chain returned, converted; false (logged, the mod faulted) when it is not of the type.
bool D2LuaOv_ResultNumber(D2LuaOvFrame* pFrame, double* pnOut);
bool D2LuaOv_ResultInteger(D2LuaOvFrame* pFrame, int64_t* pnOut, int nBits);
bool D2LuaOv_ResultBool(D2LuaOvFrame* pFrame, bool* pbOut);
bool D2LuaOv_ResultPointer(D2LuaOvFrame* pFrame, void** ppOut, const void* pType, bool bUnit);
void D2LuaOv_End(D2LuaOvFrame* pFrame);
// A record by value, copied as a table of its fields (kind c): a new table pushed as the next
// argument (on the frame) or onto L (a result at the bottom), its fields set, and read back.
void D2LuaOv_PushRecordArg(D2LuaOvFrame* pFrame);
void D2LuaOv_NewRecord(lua_State* L);
void D2LuaOv_RecordSetNumber(lua_State* L, const char* pszField, double nValue);
void D2LuaOv_RecordSetInteger(lua_State* L, const char* pszField, int64_t nValue);
// The field of the table at index i: false when the value is no table or the field no number (an
// integer of nBits where nBits > 0). The result's failure faults the layer; an argument's raises.
bool D2LuaOv_RecordGet(lua_State* L, int i, const char* pszField, int nBits, double* pnNumber, int64_t* pnInteger);
bool D2LuaOv_ResultRecordFailed(D2LuaOvFrame* pFrame, const char* pszField);
void D2LuaOv_ArgRecordFailed(lua_State* L, D2LuaOvFrame* pFrame, int i, const char* pszField);

// --- the native side of next() at the bottom of a chain ----------------------------------------------
// The innermost frame of function nId on this state; raises when next() is called outside it.
D2LuaOvFrame* D2LuaOv_CallFrame(lua_State* L, int nId, int nArgs);
double D2LuaOv_ArgNumber(lua_State* L, D2LuaOvFrame* pFrame, int i);
int64_t D2LuaOv_ArgInteger(lua_State* L, D2LuaOvFrame* pFrame, int i, int nBits);
bool D2LuaOv_ArgBool(lua_State* L, D2LuaOvFrame* pFrame, int i);
void* D2LuaOv_ArgPointer(lua_State* L, D2LuaOvFrame* pFrame, int i, const void* pType, bool bUnit);
int D2LuaOv_ReturnNumber(lua_State* L, double nValue);
int D2LuaOv_ReturnInteger(lua_State* L, int64_t nValue);
int D2LuaOv_ReturnBool(lua_State* L, bool bValue);
int D2LuaOv_ReturnPointer(lua_State* L, D2LuaOvFrame* pFrame, const void* p, const void* pType, bool bUnit);
int D2LuaOv_ReturnNone(lua_State* L);

namespace D2LuaOv {

// The bytes a thunk's call of the original skips: the five at the entry that hold the jump to the
// thunk while the function is overridden.
#if defined(__i386__) || defined(__x86_64__)
constexpr int kSkip = 5;
#elif defined(__aarch64__) && (defined(__APPLE__) || defined(__linux__))
constexpr int kSkip = 4;  // the one nop (-fpatchable-function-entry=1,0)
#else
constexpr int kSkip = 0;
#endif

template <class P>
inline P Skip(P p) {
    return reinterpret_cast<P>(reinterpret_cast<uintptr_t>(p) + kSkip);
}

// A plain record passed by value: Record<T>::Each(r, v) calls v(name, member) for each of its data
// members (the generated tables specialise it for the records their functions take or return).
template <class T>
struct Record {
    static constexpr int kFields = 0;
};

// A unique address per C type: what a pointer is checked against when a mod hands it back.
template <class T>
struct TypeTag {
    static const char c;
};
template <class T>
const char TypeTag<T>::c = 0;

// arm64 Linux's va_list is a record (AAPCS64) where every other target's is a pointer, or an
// array that decays to one. It travels as the address of the thunk's own copy: an opaque pointer
// like the others, which next() reads the record back through.
template <class U>
constexpr bool kRecordVaList = std::is_class<U>::value && std::is_same<U, va_list>::value;

template <class T>
constexpr char KindOf() {
    if constexpr (std::is_reference<T>::value) {
        return 'r';
    } else {
        using U = typename std::remove_cv<T>::type;
        if constexpr (std::is_void<U>::value) {
            return 'v';
        } else if constexpr (std::is_same<U, bool>::value) {
            return 'b';
        } else if constexpr (std::is_integral<U>::value || std::is_enum<U>::value || std::is_floating_point<U>::value) {
            return 'n';
        } else if constexpr (std::is_pointer<U>::value) {
            using P = typename std::remove_cv<typename std::remove_pointer<U>::type>::type;
            return std::is_same<P, D2UnitStrc>::value ? 'w' : 'p';
        } else if constexpr (kRecordVaList<U>) {
            return 'p';
        } else if constexpr (std::is_class<U>::value || std::is_union<U>::value) {
            return Record<U>::kFields > 0 ? 'c' : 'x';
        } else {
            return 'x';
        }
    }
}

template <class R, class... A>
struct Kinds {
    static constexpr char s[] = { KindOf<R>(), KindOf<A>()..., 0 };
};
template <class R, class... A>
constexpr char Kinds<R, A...>::s[];

constexpr bool StrEq(const char* a, const char* b) {
    return *a == *b && (*a == 0 || StrEq(a + 1, b + 1));
}

constexpr bool AllSupported(const char* s) {
    return *s == 0 || (*s != 'x' && AllSupported(s + 1));
}

// How an integer of T travels: as an int64 (no floating point in the game's units, whose x87 code
// converts slowly), checked against T's width in d2_lua_override.cpp: a value of the width, signed
// or unsigned (the engine passes -1 through unsigned parameters and back), wrapped as C does.
template <class T>
struct Integer {
    using U = typename std::conditional<std::is_enum<T>::value, std::underlying_type<T>, std::common_type<T>>::type::type;
    static constexpr bool kFloat = std::is_floating_point<U>::value;
    static constexpr int kBits = (int)sizeof(U) * 8;
    static T From(int64_t n) {
        return (T)(U)(uint64_t)n;
    }
};

// Set a record's fields on the table at the top of L / read them from the table at index i.
template <class T>
inline void SetRecordFields(lua_State* L, T r) {
    Record<T>::Each(r, [L](const char* pszName, auto& x) {
        using X = typename std::remove_reference<decltype(x)>::type;
        if constexpr (Integer<X>::kFloat) {
            D2LuaOv_RecordSetNumber(L, pszName, (double)x);
        } else {
            D2LuaOv_RecordSetInteger(L, pszName, (int64_t)x);
        }
    });
}

template <class T>
inline const char* GetRecordFields(lua_State* L, int i, T* pOut) {
    const char* pszFailed = nullptr;
    Record<T>::Each(*pOut, [L, i, &pszFailed](const char* pszName, auto& x) {
        using X = typename std::remove_reference<decltype(x)>::type;
        if (pszFailed) {
            return;
        }
        double n = 0;
        int64_t k = 0;
        if (!D2LuaOv_RecordGet(L, i, pszName, Integer<X>::kFloat ? 0 : Integer<X>::kBits, &n, &k)) {
            pszFailed = pszName;
        } else if constexpr (Integer<X>::kFloat) {
            x = (X)n;
        } else {
            x = Integer<X>::From(k);
        }
    });
    return pszFailed;
}

// v is the thunk's own argument (Run's), which lives until the chain has run.
template <class T>
inline void Push(D2LuaOvFrame* f, int i, const T& v) {
    constexpr char k = KindOf<T>();
    if constexpr (k == 'n' && Integer<T>::kFloat) {
        D2LuaOv_PushNumber(f, (double)v);
    } else if constexpr (k == 'n') {
        D2LuaOv_PushInteger(f, (int64_t)v);
    } else if constexpr (k == 'b') {
        D2LuaOv_PushBool(f, v);
    } else if constexpr (kRecordVaList<typename std::remove_cv<T>::type>) {
        D2LuaOv_PushPointer(f, i, (const void*)&v, &TypeTag<typename std::remove_cv<T>::type>::c, false);
    } else if constexpr (k == 'w' || k == 'p') {
        D2LuaOv_PushPointer(f, i, (const void*)v, &TypeTag<typename std::remove_cv<T>::type>::c, k == 'w');
    } else if constexpr (k == 'r') {
        D2LuaOv_PushPointer(f, i, (const void*)&v, &TypeTag<T>::c, false);
    } else if constexpr (k == 'c') {
        D2LuaOv_PushRecordArg(f);
        SetRecordFields<typename std::remove_cv<T>::type>(f->L, v);
    }
}

template <class T>
struct Result {
    static bool Get(D2LuaOvFrame* f, T* pOut) {
        constexpr char k = KindOf<T>();
        if constexpr (k == 'n' && Integer<T>::kFloat) {
            double n;
            if (!D2LuaOv_ResultNumber(f, &n)) {
                return false;
            }
            *pOut = (T)n;
            return true;
        } else if constexpr (k == 'n') {
            int64_t n;
            if (!D2LuaOv_ResultInteger(f, &n, Integer<T>::kBits)) {
                return false;
            }
            *pOut = Integer<T>::From(n);
            return true;
        } else if constexpr (k == 'b') {
            return D2LuaOv_ResultBool(f, pOut);
        } else if constexpr (k == 'c') {
            const char* pszFailed = GetRecordFields<T>(f->L, -1, pOut);
            return pszFailed ? D2LuaOv_ResultRecordFailed(f, pszFailed) : true;
        } else {
            static_assert(k == 'w' || k == 'p', "a result is a number, a boolean or a pointer");
            void* p;
            if (!D2LuaOv_ResultPointer(f, &p, &TypeTag<typename std::remove_cv<T>::type>::c, k == 'w')) {
                return false;
            }
            *pOut = (T)p;
            return true;
        }
    }
};

// Run the chain for one call; *pOut gets the result. False: run the original.
template <class R, class... A>
inline bool Run(D2LuaOvFrame* f, R* pOut, A... a) {
    int i = 0;
    (void)i;
    (Push<A>(f, i++, a), ...);
    if (!D2LuaOv_Invoke(f)) {
        D2LuaOv_End(f);
        return false;
    }
    bool bOk = true;
    if constexpr (!std::is_void<R>::value) {
        bOk = Result<R>::Get(f, pOut);
    }
    D2LuaOv_End(f);
    return bOk;
}

// One argument of next() at the bottom of the chain, read from Lua index i + 1.
template <class T>
struct Arg {
    static T Get(lua_State* L, D2LuaOvFrame* f, int i) {
        constexpr char k = KindOf<T>();
        if constexpr (k == 'n' && Integer<T>::kFloat) {
            return (T)D2LuaOv_ArgNumber(L, f, i);
        } else if constexpr (k == 'n') {
            return Integer<T>::From(D2LuaOv_ArgInteger(L, f, i, Integer<T>::kBits));
        } else if constexpr (k == 'b') {
            return D2LuaOv_ArgBool(L, f, i);
        } else if constexpr (kRecordVaList<typename std::remove_cv<T>::type>) {
            return *(const T*)D2LuaOv_ArgPointer(L, f, i, &TypeTag<typename std::remove_cv<T>::type>::c, false);
        } else if constexpr (k == 'w' || k == 'p') {
            return (T)D2LuaOv_ArgPointer(L, f, i, &TypeTag<typename std::remove_cv<T>::type>::c, k == 'w');
        } else if constexpr (k == 'c') {
            typename std::remove_cv<T>::type r{};
            const char* pszFailed = GetRecordFields(L, i + 1, &r);
            if (pszFailed) {
                D2LuaOv_ArgRecordFailed(L, f, i, pszFailed);
            }
            return r;
        } else {
            static_assert(k == 'r', "an argument is a number, a boolean, a pointer or a reference");
            using P = typename std::remove_reference<T>::type;
            return *(P*)D2LuaOv_ArgPointer(L, f, i, &TypeTag<T>::c, false);
        }
    }
};

template <class T>
inline int Return(lua_State* L, D2LuaOvFrame* f, T v) {
    constexpr char k = KindOf<T>();
    if constexpr (k == 'n' && Integer<T>::kFloat) {
        return D2LuaOv_ReturnNumber(L, (double)v);
    } else if constexpr (k == 'n') {
        return D2LuaOv_ReturnInteger(L, (int64_t)v);
    } else if constexpr (k == 'b') {
        return D2LuaOv_ReturnBool(L, v);
    } else if constexpr (k == 'c') {
        D2LuaOv_NewRecord(L);
        SetRecordFields<typename std::remove_cv<T>::type>(L, v);
        return 1;
    } else {
        static_assert(k == 'w' || k == 'p', "a result is a number, a boolean or a pointer");
        return D2LuaOv_ReturnPointer(L, f, (const void*)v, &TypeTag<typename std::remove_cv<T>::type>::c, k == 'w');
    }
}

// next() at the bottom: read the arguments, run the original past its patch slot, push its result.
// Every argument is read (and checked, which may raise) before the call is made.
template <class P, class R, class... A, size_t... I>
inline int CallOriginal(lua_State* L, int nId, P pfn, std::index_sequence<I...>) {
    D2LuaOvFrame* f = D2LuaOv_CallFrame(L, nId, (int)sizeof...(A));
    std::tuple<A...> t( Arg<A>::Get(L, f, (int)I)... );
    if constexpr (std::is_void<R>::value) {
        pfn(std::get<I>(t)...);
        return D2LuaOv_ReturnNone(L);
    } else {
        R r = pfn(std::get<I>(t)...);
        return Return<R>(L, f, r);
    }
}

template <class F>
struct Sig;

#define D2LUA_OV_SIG(CC, CONV)                                                                             \
    template <class R, class... A>                                                                         \
    struct Sig<R(CC*)(A...)> {                                                                             \
        typedef R(CC* Fn)(A...);                                                                           \
        static constexpr int kConv = CONV;                                                                 \
        static constexpr const char* Kinds() { return D2LuaOv::Kinds<R, A...>::s; }                       \
        template <R(CC* F)(A...), int* ID> /* spelled out: a typedef here would lose the convention */      \
        static R CC Thunk(A... a) {                                                                        \
            D2LuaOvFrame f;                                                                                \
            if (D2LuaOv_Begin(&f, *ID)) {                                                                  \
                if constexpr (std::is_void<R>::value) {                                                    \
                    if (Run<R, A...>(&f, (R*)nullptr, a...)) {                                             \
                        return;                                                                            \
                    }                                                                                      \
                } else {                                                                                   \
                    typename std::remove_cv<R>::type r{};                                                  \
                    if (Run<typename std::remove_cv<R>::type, A...>(&f, &r, a...)) {                       \
                        return r;                                                                          \
                    }                                                                                      \
                }                                                                                          \
            }                                                                                              \
            return Skip(F)(a...);                                                                          \
        }                                                                                                  \
        template <R(CC* F)(A...), int* ID>                                                                 \
        static int Call(lua_State* L) {                                                                    \
            return CallOriginal<Fn, R, A...>(L, *ID, Skip(F), std::index_sequence_for<A...>{});           \
        }                                                                                                  \
    };

#if defined(__i386__)
D2LUA_OV_SIG(__attribute__((cdecl)), D2LUA_OV_CDECL)
D2LUA_OV_SIG(__attribute__((stdcall)), D2LUA_OV_STDCALL)
D2LUA_OV_SIG(__attribute__((fastcall)), D2LUA_OV_FASTCALL)
D2LUA_OV_SIG(__attribute__((thiscall)), D2LUA_OV_THISCALL)
#else
// Every convention is the platform's one: the attributes are ignored on this target.
D2LUA_OV_SIG(, D2LUA_OV_CDECL)
#endif
#undef D2LUA_OV_SIG

// A non-static member function: its thunk is a free function of the same convention with self
// first (thiscall's self in ecx, as a member's; every other convention passes this as a first
// argument), and the original is called the same way at its entry's address.
// The entry of a function from the bytes of its pointer: a plain function pointer, or a member
// function pointer of the Itanium C++ ABI (the function's address and the this adjustment; a
// virtual function has a vtable offset there instead, flagged in the address's low bit on x86 or
// the adjustment's on arm64, and no one entry to patch: null). Not a template on the pointer's
// type: GCC gives member pointer types that differ only in their calling convention one mangled
// name, so a template instantiated for both would be defined twice.
inline void* EntryOfBytes(const void* p, size_t n, bool bMember) {
    struct Rep {
        uintptr_t nPtr;
        intptr_t nAdj;
    } r = { 0, 0 };
    memcpy(&r, p, n < sizeof(r) ? n : sizeof(r));
    if (!bMember) {
        return reinterpret_cast<void*>(r.nPtr);
    }
#if defined(__aarch64__) || defined(__arm__)
    bool bVirtual = (r.nAdj & 1) != 0;
#else
    bool bVirtual = (r.nPtr & 1) != 0;
#endif
    return bVirtual ? nullptr : reinterpret_cast<void*>(r.nPtr);
}

// A member of a polymorphic class, virtual or not, from its pointer and the vtable of a class
// derived from its class (the generated table's probe, whose primary vtable starts with its base's
// slots): a virtual member's pointer holds its slot's offset from the vtable's address point, two
// pointers (offset to top, type info) past the vtable's start. A member reached through a this
// adjustment (a base other than the primary one) has no entry here: null.
inline void* EntryOfVirtual(const void* p, size_t n, const void* const* pVtable) {
    struct Rep {
        uintptr_t nPtr;
        intptr_t nAdj;
    } r = { 0, 0 };
    memcpy(&r, p, n < sizeof(r) ? n : sizeof(r));
#if defined(__aarch64__) || defined(__arm__)
    bool bVirtual = (r.nAdj & 1) != 0;
    intptr_t nAdj = r.nAdj >> 1;
    uintptr_t nOffset = r.nPtr;
#else
    bool bVirtual = (r.nPtr & 1) != 0;
    intptr_t nAdj = r.nAdj;
    uintptr_t nOffset = r.nPtr - 1;
#endif
    if (!bVirtual) {
        return reinterpret_cast<void*>(r.nPtr);
    }
    if (nAdj != 0) {
        return nullptr;
    }
    return const_cast<void*>(pVtable[2 + nOffset / sizeof(void*)]);
}

// The entry of a member from its pointer: through the probe's vtable when there is one.
inline void* EntryOfMember(const void* p, size_t n, const void* const* pVtable) {
    return pVtable ? EntryOfVirtual(p, n, pVtable) : EntryOfBytes(p, n, true);
}

// The class a member function pointer's type is of (the probe's base).
template <class P>
struct ClassOfPmf;
template <class C, class T>
struct ClassOfPmf<T C::*> {
    typedef C type;
};
template <class P>
using ClassOf = typename ClassOfPmf<typename std::remove_cv<P>::type>::type;

// VT: the probe's vtable for a member of a polymorphic class (D2LUA_OV_V), else null.
#define D2LUA_OV_MSIG(PCC, CC, CONV, CONST)                                                                    \
    template <class C, class R, class... A>                                                                    \
    struct Sig<R (PCC C::*)(A...) CONST> {                                                                     \
        typedef R(CC* Fn)(CONST C*, A...);                                                                     \
        typedef R (PCC C::*Pmf)(A...) CONST;                                                                   \
        static constexpr int kConv = CONV;                                                                     \
        static constexpr const char* Kinds() { return D2LuaOv::Kinds<R, CONST C*, A...>::s; }                 \
        template <Pmf F, int* ID, const void* const* VT = nullptr>                                             \
        static R CC Thunk(CONST C* self, A... a) {                                                             \
            D2LuaOvFrame f;                                                                                    \
            if (D2LuaOv_Begin(&f, *ID)) {                                                                      \
                if constexpr (std::is_void<R>::value) {                                                        \
                    if (Run<R, CONST C*, A...>(&f, (R*)nullptr, self, a...)) {                                 \
                        return;                                                                                \
                    }                                                                                          \
                } else {                                                                                       \
                    typename std::remove_cv<R>::type r{};                                                      \
                    if (Run<typename std::remove_cv<R>::type, CONST C*, A...>(&f, &r, self, a...)) {           \
                        return r;                                                                              \
                    }                                                                                          \
                }                                                                                              \
            }                                                                                                  \
            Pmf pmf = F;                                                                                       \
            return reinterpret_cast<Fn>(Skip(EntryOfMember(&pmf, sizeof(pmf), VT)))(self, a...);               \
        }                                                                                                      \
        template <Pmf F, int* ID, const void* const* VT = nullptr>                                             \
        static int Call(lua_State* L) {                                                                        \
            Pmf pmf = F;                                                                                       \
            return CallOriginal<Fn, R, CONST C*, A...>(L, *ID, reinterpret_cast<Fn>(Skip(EntryOfMember(&pmf, sizeof(pmf), VT))), \
                                                       std::index_sequence_for<CONST C*, A...>{});             \
        }                                                                                                      \
    };

#if defined(__i386__)
D2LUA_OV_MSIG(, __attribute__((thiscall)), D2LUA_OV_THISCALL, )
D2LUA_OV_MSIG(, __attribute__((thiscall)), D2LUA_OV_THISCALL, const)
D2LUA_OV_MSIG(__attribute__((fastcall)), __attribute__((fastcall)), D2LUA_OV_FASTCALL, )
D2LUA_OV_MSIG(__attribute__((fastcall)), __attribute__((fastcall)), D2LUA_OV_FASTCALL, const)
D2LUA_OV_MSIG(__attribute__((stdcall)), __attribute__((stdcall)), D2LUA_OV_STDCALL, )
D2LUA_OV_MSIG(__attribute__((stdcall)), __attribute__((stdcall)), D2LUA_OV_STDCALL, const)
#else
D2LUA_OV_MSIG(, , D2LUA_OV_CDECL, )
D2LUA_OV_MSIG(, , D2LUA_OV_CDECL, const)
#endif
#undef D2LUA_OV_MSIG

// A function's entry, of any type but a member's (EntryOfBytes).
template <class F>
inline void* Address(F f) {
    return reinterpret_cast<void*>(f);
}

}  // namespace D2LuaOv

// One entry. FN is the function (&Namespace::Name, or a cast that picks one overload), KINDS the
// kinds the generator read from the declaration: the build fails when the compiler sees others.
// SLOT is the entry's own int (initialised to -1), named after the function: the registry writes the
// entry's id there when it is built, and the thunk reads it.
#define D2LUA_OV_SIGOF(FN) D2LuaOv::Sig<typename std::remove_const<decltype(FN)>::type>
#define D2LUA_OV(SLOT, PATH, FN, SIDE, KINDS, POINTEES)                                                                \
    { PATH, D2LuaOv::EntryOfBytes(&FN, sizeof(FN), std::is_member_function_pointer<decltype(FN)>::value),             \
      D2LuaOv::Address(static_cast<typename D2LUA_OV_SIGOF(FN)::Fn>(&D2LUA_OV_SIGOF(FN)::template Thunk<FN, &SLOT>)), \
      &D2LUA_OV_SIGOF(FN)::template Call<FN, &SLOT>, KINDS, POINTEES, (uint8_t)D2LUA_OV_SIGOF(FN)::kConv, (uint8_t)(SIDE), 0, \
      &SLOT }
// A member of a polymorphic class: its entry found through VT, the vtable of the table's probe.
#define D2LUA_OV_V(SLOT, PATH, FN, VT, SIDE, KINDS, POINTEES)                                                               \
    { PATH, D2LuaOv::EntryOfVirtual(&FN, sizeof(FN), VT),                                                                   \
      D2LuaOv::Address(static_cast<typename D2LUA_OV_SIGOF(FN)::Fn>(&D2LUA_OV_SIGOF(FN)::template Thunk<FN, &SLOT, VT>)), \
      &D2LUA_OV_SIGOF(FN)::template Call<FN, &SLOT, VT>, KINDS, POINTEES, (uint8_t)D2LUA_OV_SIGOF(FN)::kConv, (uint8_t)(SIDE), 0, \
      &SLOT }
// The assembler's name of a symbol of the given (mangled) name: with the target's prefix ("_" on
// Mach-O and 32-bit Windows).
#define D2LUA_OV_STR2(X) #X
#define D2LUA_OV_STR(X) D2LUA_OV_STR2(X)
#define D2LUA_OV_SYMBOL(NAME) D2LUA_OV_STR(__USER_LABEL_PREFIX__) NAME
#define D2LUA_OV_CHECK(PATH, FN, KINDS)                                          \
    static_assert(D2LuaOv::StrEq(D2LUA_OV_SIGOF(FN)::Kinds(), KINDS),            \
                  "the override table and the declaration of " PATH " disagree on its kinds")
// A function that is listed but cannot be overridden (the reason is D2LuaOvRefusal).
#define D2LUA_OV_REFUSED(PATH, ENTRY, SIDE, KINDS, WHY) \
    { PATH, ENTRY, nullptr, nullptr, KINDS, nullptr, 0, (uint8_t)(SIDE), (uint8_t)(WHY), nullptr }
#endif
