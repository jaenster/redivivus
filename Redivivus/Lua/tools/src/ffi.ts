// The raw tier's record layouts: the tree's records (records.ts) as LuaJIT C declarations, each
// one checked against the compiler on every target it is declared for.
//
//   generated/ffi/d2_lua_ffi_dump.gen.cpp   the compiler's side: includes the tree's headers and
//                                           prints sizeof/alignof of every record, offsetof and
//                                           sizeof of every member, the bits of every bitfield,
//                                           and what each typedef name a member uses is (a
//                                           "fact": integer, float, pointer, record ... and its
//                                           size). Built with the game's flags of a target
//                                           (target d2_lua_ffi_dump, cmake/lua-layout-dump.cmake).
//   generated/ffi/verified-<arch>.tsv       what ffi-verify.ts found on that target: the facts and,
//                                           per record, ok or why not. Written by ffi-verify.ts
//                                           only; the generator reads it.
//   generated/ffi/d2_lua_ffi.gen.cpp        the declarations of the records verified on the target
//                                           the unit is compiled for (__i386__, __aarch64__; none
//                                           elsewhere), which the raw tier declares once per state
//   core/redivivus/engine-records.ts        the raw tier's types: an interface per record verified
//                                           on both targets, and Pointer<N>, which resolves to it
//
// A record's declaration depends on the target only through the facts (a typedef name is the
// compiler's integer of that size, or a record), so the text is made from the tree and the facts
// alone; the verified list keeps a hash of each record's text, and a record whose text changed
// since it was verified is left out until ffi-verify.ts runs again.

import * as crypto from "node:crypto";
import * as fs from "node:fs";
import * as path from "node:path";
import { cLiteral } from "./core.ts";
import { lastName, type Member, readRecords, readRecordsOf, type RecordDb, type RecordDef, type TypeRef } from "./records.ts";

export class FfiError extends Error {}

export type Arch = "i686" | "arm64";
export const ARCHES: Arch[] = ["i686", "arm64"];
const ARCH_MACRO: Record<Arch, string> = { i686: "defined(__i386__)", arm64: "defined(__aarch64__)" };

// Headers a target's build never includes, and the condition the dump includes them under.
const HEADER_GATES: { re: RegExp; cond: string; why: string }[] = [
    { re: /^Source\/(D2DDraw|D2Direct3D|D2Gdi|D2Glide)\//, cond: "defined(_WIN32)", why: "a Windows renderer" },
    { re: /^Source\/(D2CMP\/tagPALETTEENTRY|D2Net\/in_addr|D2Net\/sockaddr)\.h$/, cond: "!D2_BACKEND_POSIX", why: "Win32Posix declares it" },
];

function headerGate(file: string): string | undefined {
    return HEADER_GATES.find((g) => g.re.test(file))?.cond;
}

// The names LuaJIT declares itself (lj_ctype.c), which a cdef may not declare again, and the C
// builtins the tree spells.
const LJ_PREDEFINED = new Set(["int8_t", "int16_t", "int32_t", "int64_t", "uint8_t", "uint16_t", "uint32_t", "uint64_t", "intptr_t",
    "uintptr_t", "ptrdiff_t", "size_t", "wchar_t", "va_list", "__builtin_va_list", "__gnuc_va_list"]);
const C_BUILTINS = new Set(["void", "bool", "char", "signed char", "unsigned char", "short", "unsigned short", "int", "unsigned int", "long",
    "unsigned long", "long long", "unsigned long long", "float", "double", "long double", "wchar_t"]);
const BUILTIN_MAP: Record<string, string> = { char16_t: "uint16_t", char32_t: "uint32_t" };
// Sizes of the builtins on each target (the fact a typed field gets when it names one directly).
const BUILTIN_SIZE: Record<Arch, Record<string, number>> = {
    i686: { long: 4, "unsigned long": 4, "long double": 12, wchar_t: 2, size_t: 4, intptr_t: 4, uintptr_t: 4, ptrdiff_t: 4 },
    arm64: { long: 8, "unsigned long": 8, "long double": 8, wchar_t: 4, size_t: 8, intptr_t: 8, uintptr_t: 8, ptrdiff_t: 8 },
};

function isBuiltin(name: string): boolean {
    return C_BUILTINS.has(name) || LJ_PREDEFINED.has(name) || name in BUILTIN_MAP;
}

// --- the dump -------------------------------------------------------------------------------------------

/** One row the dump prints and the probe compares: a member's offset and size, or a bitfield's bits. */
type LayoutRow = { kind: "F" | "B"; path: string; conds: string[] };

function layoutRows(r: RecordDef, prefix = "", conds: string[] = [], out: LayoutRow[] = []): LayoutRow[] {
    for (const m of r.members) {
        const c = m.conds?.length ? [...conds, ...m.conds] : conds;
        if (m.kind === "anon") {
            layoutRows(m.record, prefix, c, out);
            continue;
        }
        if (!m.name || m.vptr) continue;  // an unnamed bitfield (padding); the vtable pointer (no member of C++'s)
        const p = prefix + m.name;
        if (m.bits !== undefined) {
            out.push({ kind: "B", path: p, conds: c });
            continue;
        }
        out.push({ kind: "F", path: p, conds: c });
        if (m.type.inline && m.type.ptr === 0 && !m.type.dims.length) layoutRows(m.type.inline, `${p}.`, c, out);
    }
    return out;
}

/** Every member of a record, nested and anonymous ones too, numbered in declaration order. */
export function memberIds(r: RecordDef, out: Map<Member, number> = new Map()): Map<Member, number> {
    for (const m of r.members) {
        out.set(m, out.size);
        if (m.kind === "anon") memberIds(m.record, out);
        else if (m.type.inline) memberIds(m.type.inline, out);
    }
    return out;
}

// The members under their own #if lines, with every line that applies (a nested member's too).
function conditionalMembers(r: RecordDef, ids: Map<Member, number>, conds: string[] = [], out: { id: number; conds: string[] }[] = []): { id: number; conds: string[] }[] {
    for (const m of r.members) {
        const c = m.conds?.length ? [...conds, ...m.conds] : conds;
        if (m.conds?.length) out.push({ id: ids.get(m)!, conds: c });
        if (m.kind === "anon") conditionalMembers(m.record, ids, c, out);
        else if (m.type.inline) conditionalMembers(m.type.inline, ids, c, out);
    }
    return out;
}

/** The names a record's members use that are neither builtins nor a record of the tree: what the dump states facts of. */
function factNames(db: RecordDb, r: RecordDef, scope: string[], out: Map<string, string[]> = new Map(), conds: string[] = []): Map<string, string[]> {
    const add = (n: string, c: string[]) => {
        const prev = out.get(n);
        // a name used under several conditions: the fact is stated where the fewest apply
        if (!prev || c.length < prev.length) out.set(n, c);
    };
    for (const m of r.members) {
        const c = m.conds?.length ? [...conds, ...m.conds] : conds;
        if (m.kind === "anon") {
            factNames(db, m.record, scope, out, c);
            continue;
        }
        const t = m.type;
        if (t.inline) {
            factNames(db, t.inline, [...scope, t.inline.cname].filter(Boolean), out, c);
            continue;
        }
        if (t.fnptr || t.template) continue;
        if (isBuiltin(t.name)) continue;
        if (t.tag && t.tag !== "enum") continue;  // `struct X`: a record, by tag
        // a record found through the enclosing records is a nested one: no name of its own at namespace scope
        if (t.tag !== "enum" && findRecord(db, t.name, scope) && !db.records.has(lastName(t.name))) continue;
        if (db.records.get(lastName(t.name))?.namespace.length) continue;
        if (!/^[A-Za-z_]\w*$/.test(t.name)) continue;
        add(t.name, c);
    }
    return out;
}

function findRecord(db: RecordDb, name: string, scope: string[]): RecordDef | undefined {
    const n = lastName(name);
    for (let i = scope.length - 1; i >= 0; i--) {
        const r = db.records.get(`${scope[i]}_${n}`);
        if (r) return r;
    }
    return db.records.get(n);
}

function cppString(s: string): string {
    return JSON.stringify(s);
}

function condLines(conds: string[]): { open: string[]; close: string[] } {
    return { open: conds.map((c) => c), close: conds.map(() => "#endif") };
}

// The record a typedef names, by value through other typedefs.
function typedefRecord(db: RecordDb, t: TypeRef, depth = 0): RecordDef | undefined {
    if (t.ptr || t.fnptr || t.dims.length || depth > 12) return undefined;
    if (t.inline) return t.inline.cname ? db.records.get(t.inline.cname) : undefined;
    if (t.tag === "enum") return undefined;
    const r = db.records.get(lastName(t.name));
    if (r) return r;
    const td = db.typedefs.get(lastName(t.name));
    return td ? typedefRecord(db, td.type, depth + 1) : undefined;
}

/** The dump program: every record's layout as the compiler sees it, one tab-separated row per fact. */
export function dumpCpp(db: RecordDb): string {
    const out: string[] = [
        "// Generated by Redivivus/Lua/tools/src/ffi.ts from the tree's headers. Do not edit; run",
        "// node Redivivus/Lua/tools/src/gen.ts.",
        "//",
        "// The compiler's side of the raw tier's layout check: built with the game's flags of a target",
        "// (target d2_lua_ffi_dump, cmake/lua-layout-dump.cmake), it prints what that compiler makes of",
        "// every record of the tree, one tab-separated row each:",
        "//   R <record> <variant> <struct|union> <sizeof> <alignof>",
        "//   F <record> <variant> <member path> <offsetof> <sizeof>",
        "//   B <record> <variant> <member path> <first bit> <bits>       (a bitfield, set to all ones)",
        "//   S <name> <kind> <sizeof> <alignof> <element kind> <element size>   (a typedef name a member uses)",
        "//   A <name> <record> <1 when the name is that record>",
        "//   M <record> <variant> <member number>   (a member under its own #if lines that this target has)",
        "//   I <the compiler's version>",
        "// kinds: i signed, u unsigned, f float, b bool, p pointer, a array, r record, c incomplete, v void, n function.",
        "// tools/src/ffi-verify.ts compares the rows with LuaJIT's view of the same declarations.",
        "#include <cstdarg>",
        "#include <cstdio>",
        "#include <cstdlib>",
        "#include <cstddef>",
        "#include <cstring>",
        "#include <type_traits>",
        "",
    ];
    const plain = db.headers.filter((h) => !h.endsWith(".data.h"));
    const data = db.headers.filter((h) => h.endsWith(".data.h"));
    for (const h of [...plain, ...data]) {
        const gate = headerGate(h);
        if (gate) out.push(`#if ${gate}`, `#include "${h}"`, "#endif");
        else out.push(`#include "${h}"`);
    }
    out.push(
        "",
        "namespace d2_lua_ffi_dump {",
        "typedef void (*Emit)(const char* pszLine, void* pUser);",
        "static Emit s_pfnEmit;",
        "static void* s_pUser;",
        "static void Row(const char* pszFormat, ...) {",
        "    char sz[1024];",
        "    va_list ap;",
        "    va_start(ap, pszFormat);",
        "    vsnprintf(sz, sizeof(sz), pszFormat, ap);",
        "    va_end(ap);",
        "    s_pfnEmit(sz, s_pUser);",
        "}",
        "static unsigned long U(size_t n) { return (unsigned long)n; }",
        "template <class T, class = void> struct Complete : std::false_type {};",
        "template <class T> struct Complete<T, decltype(void(sizeof(T)))> : std::true_type {};",
        "template <class T> char KindOf() {",
        "    if constexpr (std::is_void<T>::value) return 'v';",
        "    else if constexpr (std::is_function<T>::value) return 'n';",
        "    else if constexpr (std::is_pointer<T>::value || std::is_member_pointer<T>::value || std::is_null_pointer<T>::value) return 'p';",
        "    else if constexpr (std::is_same<typename std::remove_cv<T>::type, bool>::value) return 'b';",
        "    else if constexpr (std::is_floating_point<T>::value) return 'f';",
        "    else if constexpr (std::is_enum<T>::value) return std::is_signed<typename std::underlying_type<T>::type>::value ? 'i' : 'u';",
        "    else if constexpr (std::is_integral<T>::value) return std::is_signed<T>::value ? 'i' : 'u';",
        "    else if constexpr (std::is_array<T>::value) return 'a';",
        "    else if constexpr (!Complete<T>::value) return 'c';",
        "    else return 'r';",
        "}",
        "template <class T> void Fact(const char* pszName) {",
        "    typedef typename std::remove_cv<T>::type V;",
        "    size_t nSize = 0, nAlign = 0, nElem = 0;",
        "    char cElem = '-';",
        "    if constexpr (!std::is_void<V>::value && !std::is_function<V>::value) {",
        "        if constexpr (Complete<V>::value) {",
        "            nSize = sizeof(V);",
        "            nAlign = alignof(V);",
        "        }",
        "    }",
        "    if constexpr (std::is_array<V>::value) {",
        "        typedef typename std::remove_cv<typename std::remove_all_extents<V>::type>::type E;",
        "        cElem = KindOf<E>();",
        "        nElem = sizeof(E);",
        "    }",
        "    Row(\"S\\t%s\\t%c\\t%lu\\t%lu\\t%c\\t%lu\", pszName, KindOf<V>(), U(nSize), U(nAlign), cElem, U(nElem));",
        "}",
        "template <class N, class T> void Alias(const char* pszName, const char* pszRecord) {",
        "    Row(\"A\\t%s\\t%s\\t%d\", pszName, pszRecord, std::is_same<typename std::remove_cv<N>::type, T>::value ? 1 : 0);",
        "}",
        "// A bitfield's bits: set it to all ones in a zeroed record and look which bits changed.",
        "template <class T, class F> void Bits(const char* pszRecord, int nVariant, const char* pszPath, F fnSet) {",
        "    unsigned char* p = (unsigned char*)calloc(1, sizeof(T));",
        "    fnSet((T*)p);",
        "    long nFirst = -1, nLast = -1;",
        "    for (size_t i = 0; i < sizeof(T) * 8; i++) {",
        "        if (p[i / 8] & (1u << (i % 8))) {",
        "            if (nFirst < 0) nFirst = (long)i;",
        "            nLast = (long)i;",
        "        }",
        "    }",
        "    free(p);",
        "    Row(\"B\\t%s\\t%d\\t%s\\t%ld\\t%ld\", pszRecord, nVariant, pszPath, nFirst, nFirst < 0 ? 0L : nLast - nFirst + 1);",
        "}",
        "struct Reg {",
        "    void (*pfn)();",
        "    Reg* pNext;",
        "};",
        "static Reg* s_pFirst;",
        "static Reg* s_pLast;",
        "struct Add {",
        "    Reg tReg;",
        "    explicit Add(void (*pfn)()) {",
        "        tReg.pfn = pfn;",
        "        tReg.pNext = nullptr;",
        "        if (s_pLast) s_pLast->pNext = &tReg;",
        "        else s_pFirst = &tReg;",
        "        s_pLast = &tReg;",
        "    }",
        "};",
        "}  // namespace d2_lua_ffi_dump",
        "// The rows of one record's function (T the record, N its name, V the variant).",
        "#define D2FFI_F(path) Row(\"F\\t%s\\t%d\\t%s\\t%lu\\t%lu\", N, V, #path, U(__builtin_offsetof(T, path)), U(sizeof(((T*)0)->path)))",
        "#define D2FFI_B(path) Bits<T>(N, V, #path, [](T* p) { p->path = (decltype(p->path))~0ull; })",
        "#define D2FFI_M(n) Row(\"M\\t%s\\t%d\\t%d\", N, V, n)",
        "#define D2FFI_S(name) Fact<name>(#name)",
        "",
    );
    // Typedef names that name a record: an A row in that record's function, under the typedef's lines.
    const aliasesOf = new Map<string, { name: string; conds: string[]; file: string; ns: string[] }[]>();
    const seenAlias = new Set<string>();
    for (const td of db.allTypedefs) {
        const r = typedefRecord(db, td.type);
        if (!r || !r.cname || td.name === r.cname) continue;
        const key = `${td.name}\t${r.cname}\t${td.conditions.join("&")}\t${td.file}`;
        if (seenAlias.has(key)) continue;
        seenAlias.add(key);
        const a = aliasesOf.get(r.cname) ?? [];
        a.push({ name: td.name, conds: td.conditions, file: td.file, ns: td.namespace });
        aliasesOf.set(r.cname, a);
    }
    let fn = 0;
    for (const [cname, base] of [...db.records].sort((a, b) => (a[0] < b[0] ? -1 : 1))) {
        if (base.skip) continue;
        const variants = base.variants ?? [base];
        variants.forEach((rec, v) => {
            const gates = rec.files.map(headerGate);
            const gate = gates.some((g) => g === undefined) ? [] : [`#if ${[...new Set(gates)].map((g) => `(${g})`).join(" || ")}`];
            const { open, close } = condLines([...gate, ...rec.conditions]);
            const id = `R${fn++}`;
            out.push(`// ${cname}${variants.length > 1 ? ` (variant ${v})` : ""}: ${rec.file}:${rec.line}`, ...open);
            out.push(`static void ${id}() {`);
            out.push("    using namespace d2_lua_ffi_dump;");
            if (rec.namespace.length) out.push(`    using namespace ::${rec.namespace.join("::")};`);
            out.push(`    typedef ::${rec.cppName} T;`, `    const char* const N = ${cppString(cname)};`, `    const int V = ${v};`);
            out.push(`    Row("R\\t%s\\t%d\\t%s\\t%lu\\t%lu", N, V, ${cppString(rec.kind)}, U(sizeof(T)), U(alignof(T)));`);
            for (const row of layoutRows(rec)) {
                const c = condLines(row.conds);
                out.push(...c.open);
                out.push(`    D2FFI_${row.kind}(${row.path});`);
                out.push(...c.close);
            }
            for (const m of conditionalMembers(rec, memberIds(rec))) {
                const c = condLines(m.conds);
                out.push(...c.open, `    D2FFI_M(${m.id});`, ...c.close);
            }
            for (const [name, conds] of [...factNames(db, rec, [rec.cname])].sort((a, b) => (a[0] < b[0] ? -1 : 1))) {
                const c = condLines(conds);
                out.push(...c.open, `    D2FFI_S(${name});`, ...c.close);
            }
            for (const a of aliasesOf.get(cname) ?? []) {
                const g = headerGate(a.file);
                const c = condLines([...(g ? [`#if ${g}`] : []), ...a.conds.filter((x) => !rec.conditions.includes(x))]);
                const qual = a.ns.length ? `::${a.ns.join("::")}::${a.name}` : `::${a.name}`;
                out.push(...c.open, `    Alias<${qual}, T>(${cppString(a.name)}, N);`, ...c.close);
            }
            out.push("}", `static d2_lua_ffi_dump::Add s_t${id}(&${id});`, ...close, "");
        });
    }
    out.push(
        "/** Every row, in order, to fnEmit. */",
        "void D2LuaFfiDump(void (*pfnEmit)(const char* pszLine, void* pUser), void* pUser) {",
        "    d2_lua_ffi_dump::s_pfnEmit = pfnEmit;",
        "    d2_lua_ffi_dump::s_pUser = pUser;",
        "#if defined(__VERSION__)",
        "    d2_lua_ffi_dump::Row(\"I\\t%s\", __VERSION__);",
        "#endif",
        "    for (d2_lua_ffi_dump::Reg* p = d2_lua_ffi_dump::s_pFirst; p; p = p->pNext) p->pfn();",
        "}",
        "",
        "#if D2_LUA_FFI_DUMP_MAIN",
        "static void PrintRow(const char* pszLine, void*) {",
        "    fputs(pszLine, stdout);",
        "    fputc('\\n', stdout);",
        "}",
        "",
        "int main() {",
        "    D2LuaFfiDump(PrintRow, nullptr);",
        "    return fflush(stdout) == 0 ? 0 : 1;",
        "}",
        "#endif",
        "",
    );
    return out.join("\n");
}

// --- what a dump says ----------------------------------------------------------------------------------------

export type Fact = { kind: string; size: number; align: number; elemKind: string; elemSize: number };

export type DumpData = {
    records: Map<string, { variant: number; kind: string; size: number; align: number }[]>;
    facts: Map<string, Fact>;
    aliases: Map<string, string>;           // typedef name -> the record it is
    members: Set<string>;                   // "record\t#n": the conditional members compiled
};

export function parseDump(text: string): DumpData {
    const d: DumpData = { records: new Map(), facts: new Map(), aliases: new Map(), members: new Set() };
    for (const line of text.split(/\r?\n/)) {
        if (!line) continue;
        const f = line.split("\t");
        switch (f[0]) {
        case "R": {
            const a = d.records.get(f[1]) ?? [];
            a.push({ variant: Number(f[2]), kind: f[3], size: Number(f[4]), align: Number(f[5]) });
            d.records.set(f[1], a);
            break;
        }
        case "F":
        case "B":  // compared by the probe
            break;
        case "S":
            d.facts.set(f[1], { kind: f[2], size: Number(f[3]), align: Number(f[4]), elemKind: f[5], elemSize: Number(f[6]) });
            break;
        case "A":
            if (f[3] === "1") d.aliases.set(f[1], f[2]);
            break;
        case "I":
            break;
        case "M":
            d.members.add(`${f[1]}\t#${f[3]}`);
            break;
        default:
            throw new FfiError(`dump: an unknown row '${line.slice(0, 80)}'`);
        }
    }
    return d;
}

// --- declarations ----------------------------------------------------------------------------------------------

/** What a target's declarations are made from: the facts, which variant of each record it compiles, which conditional members it has. */
export type ArchInfo = {
    arch: Arch;
    facts: Map<string, Fact>;
    aliases: Map<string, string>;
    variants: Map<string, number>;          // record -> the variant compiled
    kinds: Map<string, string>;             // record -> struct | union, as compiled
    present: Set<string>;                   // "record\t#n": the conditional members compiled (memberIds)
};

function canonical(kind: string, size: number): string | undefined {
    if (kind === "i" || kind === "u") {
        const bits = size * 8;
        if (![8, 16, 32, 64].includes(bits)) return undefined;
        return `${kind === "u" ? "u" : ""}int${bits}_t`;
    }
    if (kind === "f") return size === 4 ? "float" : size === 8 ? "double" : undefined;
    if (kind === "b") return size === 1 ? "bool" : undefined;
    return undefined;
}

/** The typedef a fact makes: `typedef uint32_t DWORD;`. Undefined for a name no declaration is made for. */
function factTypedef(name: string, f: Fact): string | undefined {
    if (LJ_PREDEFINED.has(name) || C_BUILTINS.has(name)) return undefined;
    switch (f.kind) {
    case "i":
    case "u":
    case "f":
    case "b": {
        const c = canonical(f.kind, f.size);
        return c ? `typedef ${c} ${name};` : undefined;
    }
    case "p":
        return `typedef void *${name};`;
    case "v":
    case "n":
        return `typedef void ${name};`;
    case "c":
        return `typedef struct ${name}__incomplete ${name};`;
    case "a": {
        const e = canonical(f.elemKind, f.elemSize);
        if (e && f.elemSize) return `typedef ${e} ${name}[${f.size / f.elemSize}];`;
        if (f.elemKind === "p" && f.elemSize) return `typedef void *${name}[${f.size / f.elemSize}];`;
        return `typedef struct __attribute__((aligned(${f.align}))) { uint8_t opaque[${f.size}]; } ${name};`;
    }
    case "r":
        // a record of the system's (the tree does not define it for this target): its bytes, aligned as it is
        return `typedef struct __attribute__((aligned(${f.align}))) { uint8_t opaque[${f.size}]; } ${name};`;
    }
    return undefined;
}

type Emitted = { text: string; deps: Set<string>; tags: Map<string, string> };

class Emitter {
    readonly db: RecordDb;
    readonly info: ArchInfo;
    ids: Map<Member, number> = new Map();
    constructor(db: RecordDb, info: ArchInfo) {
        this.db = db;
        this.info = info;
    }

    // The record of a name as compiled on this target (the variant it compiles), or undefined.
    variant(cname: string): RecordDef | undefined {
        const base = this.db.records.get(cname);
        if (!base) return undefined;
        const v = this.info.variants.get(cname);
        if (v === undefined) return base;
        return (base.variants ?? [base])[v] ?? base;
    }

    // The specifier of a member's type, and what it needs declared first.
    spec(t: TypeRef, scope: string[], cname: string, path: string, e: Emitted, depth: number): string {
        if (t.fnptr) return "void";
        if (t.template) throw new FfiError(`member ${path} has a template type`);
        if (t.inline) return this.body(t.inline, [...scope, t.inline.cname].filter(Boolean), cname, `${path}.`, e, depth + 1);
        const byValue = t.ptr === 0;
        if (BUILTIN_MAP[t.name]) return BUILTIN_MAP[t.name];
        if (isBuiltin(t.name)) {
            if (t.name === "void" && byValue) throw new FfiError(`member ${path} is void`);
            return t.name;
        }
        const name = lastName(t.name);
        if (t.tag && t.tag !== "enum") {
            const r = findRecord(this.db, name, scope);
            if (r) return this.recordRef(r, byValue, path, e);
            if (byValue) throw new FfiError(`member ${path} embeds ${t.tag} ${name}, which the tree does not define`);
            const kind = t.tag === "union" ? "union" : "struct";
            e.tags.set(name, kind);
            return `${kind} ${name}`;
        }
        if (t.tag !== "enum") {
            const r = findRecord(this.db, name, scope);
            if (r) {
                // by value, a record this target does not compile (or that is not declared) is the system's: its fact
                const f = this.info.facts.get(name);
                const usable = this.info.kinds.has(r.cname) && !r.skip;
                if (!byValue || usable || !f || !factTypedef(name, f) || f.kind !== "r") return this.recordRef(r, byValue, path, e);
                return name;
            }
        }
        const alias = this.info.aliases.get(name);
        if (alias && this.info.kinds.has(alias)) {
            if (byValue) e.deps.add(alias);
            return name;
        }
        const f = this.info.facts.get(name);
        if (f && factTypedef(name, f)) {
            if (byValue && (f.kind === "v" || f.kind === "n" || f.kind === "c")) throw new FfiError(`member ${path} has the type ${name}, which is ${f.kind === "c" ? "incomplete" : "not an object type"}`);
            return name;
        }
        if (!byValue) return "void";
        throw new FfiError(`member ${path}: the dump states nothing of ${name}`);
    }

    intSize(t: TypeRef): number | undefined {
        const n = lastName(t.name);
        if (/^u?int64_t$/.test(n) || n === "long long" || n === "unsigned long long") return 8;
        const f = this.info.facts.get(n);
        return f && (f.kind === "i" || f.kind === "u") ? f.size : undefined;
    }

    recordRef(r: RecordDef, byValue: boolean, path: string, e: Emitted): string {
        if (r.skip && byValue) throw new FfiError(`member ${path} embeds ${r.cname}, which is not declared: ${r.skip}`);
        const kind = this.info.kinds.get(r.cname) ?? r.kind;
        if (byValue) {
            if (!this.info.kinds.has(r.cname)) throw new FfiError(`member ${path} embeds ${r.cname}, which this target does not compile`);
            e.deps.add(r.cname);
        } else e.tags.set(r.cname, kind);
        return `${kind} ${r.cname}`;
    }

    member(m: Member, scope: string[], cname: string, prefix: string, e: Emitted, depth: number, indent: string): string | undefined {
        // a member under its own #if lines: there when the target's dump said so
        if (m.conds?.length && !this.info.present.has(`${cname}\t#${this.ids.get(m)}`)) return undefined;
        if (m.kind === "anon") return `${indent}${this.body(m.record, scope, cname, prefix, e, depth + 1)};`;
        const t = m.type;
        const s = this.spec(t, scope, cname, prefix + m.name, e, depth);
        const stars = "*".repeat(t.ptr);
        const dims = t.dims.map((d) => `[${d}]`).join("");
        // a bitfield as wide as its type is laid out as the plain member (LuaJIT takes no 64-bit bitfield)
        const full = m.bits === 64 && t.ptr === 0 && !t.dims.length && this.intSize(t) === 8;
        const bits = m.bits !== undefined && !full ? ` : ${m.bits}` : "";
        return `${indent}${s} ${stars}${m.name}${dims}${bits};`;
    }

    // `struct [attrs] { members }` of a record (no name: the caller places it).
    body(r: RecordDef, scope: string[], cname: string, prefix: string, e: Emitted, depth: number): string {
        if (depth > 16) throw new FfiError("records nested too deep");
        const indent = "";
        const lines = r.members.map((m) => this.member(m, scope, cname, prefix, e, depth, indent))
            .filter((x): x is string => x !== undefined);
        // a C++ record with no data member is one byte; in C it would be none
        if (!lines.length && depth === 0) lines.push(`${indent}uint8_t __empty;`);
        return `${r.kind}${r.packed ? " __attribute__((packed))" : ""} {\n${lines.join("\n")}\n}`;
    }

    /** The declaration of a record on this target: `struct X { ... };`, with its packing. */
    record(cname: string): Emitted {
        const r = this.variant(cname);
        if (!r) throw new FfiError("not a record of the tree");
        if (r.skip) throw new FfiError(r.skip);
        this.ids = memberIds(r);
        const e: Emitted = { text: "", deps: new Set(), tags: new Map() };
        const body = this.body(r, [r.cname], cname, "", e, 0);
        const kind = this.info.kinds.get(cname) ?? r.kind;
        const head = body.replace(/^(struct|union)/, `${kind}`).replace(/^(struct|union)( __attribute__\(\(packed\)\))? \{/, `$1$2 ${cname} {`);
        let text = `${head};`;
        if (r.pack) text = `#pragma pack(push, ${r.pack})\n${text}\n#pragma pack(pop)`;
        e.deps.delete(cname);
        e.text = text;
        return e;
    }
}

export function hashText(text: string): string {
    return crypto.createHash("sha256").update(text).digest("hex").slice(0, 16);
}

export type ArchDecls = {
    prelude: string;                        // typedefs and forward declarations
    records: Map<string, Emitted>;          // every record the target compiles that could be declared
    failed: Map<string, string>;            // the rest, with why
    order: string[];                        // declarable records, each after what it embeds
};

/** The declarations of every record a target compiles, from the tree and the target's facts. */
export function archDecls(db: RecordDb, info: ArchInfo): ArchDecls {
    const em = new Emitter(db, info);
    const records = new Map<string, Emitted>();
    const failed = new Map<string, string>();
    for (const cname of [...info.kinds.keys()].sort()) {
        try {
            records.set(cname, em.record(cname));
        } catch (e) {
            if (!(e instanceof FfiError)) throw e;
            failed.set(cname, e.message);
        }
    }
    // A record that embeds one that cannot be declared cannot be either.
    for (let changed = true; changed;) {
        changed = false;
        for (const [cname, e] of records) {
            for (const d of e.deps) {
                if (!records.has(d)) {
                    failed.set(cname, `it embeds ${d}${failed.has(d) ? ` (${failed.get(d)})` : ""}`);
                    records.delete(cname);
                    changed = true;
                    break;
                }
            }
        }
    }
    const order = topo(records);
    // the prelude: the facts' typedefs, a forward declaration of every record, the typedefs that name records
    const pre: string[] = [];
    const aliasNames = new Set([...info.aliases].filter(([, r]) => info.kinds.has(r)).map(([n]) => n));
    for (const [name, f] of [...info.facts].sort((a, b) => (a[0] < b[0] ? -1 : 1))) {
        if (aliasNames.has(name) || info.kinds.has(name)) continue;
        const t = factTypedef(name, f);
        if (t) pre.push(t);
    }
    const tags = new Map<string, string>();
    for (const [cname, kind] of info.kinds) tags.set(cname, kind);
    for (const e of records.values()) for (const [t, k] of e.tags) if (!tags.has(t)) tags.set(t, k);
    for (const [t, k] of [...tags].sort((a, b) => (a[0] < b[0] ? -1 : 1))) pre.push(`${k} ${t};`);
    for (const n of [...aliasNames].sort()) {
        const r = info.aliases.get(n)!;
        pre.push(`typedef ${info.kinds.get(r)} ${r} ${n};`);
    }
    return { prelude: pre.join("\n") + "\n", records, failed, order };
}

function topo(records: Map<string, Emitted>): string[] {
    const out: string[] = [];
    const state = new Map<string, number>();
    const visit = (n: string) => {
        const s = state.get(n);
        if (s === 2) return;
        if (s === 1) throw new FfiError(`records embed each other: ${n}`);
        state.set(n, 1);
        for (const d of [...records.get(n)!.deps].sort()) if (records.has(d)) visit(d);
        state.set(n, 2);
        out.push(n);
    };
    for (const n of [...records.keys()].sort()) visit(n);
    return out;
}

/** What a target's dump says, as the declarations need it. */
export function archInfoFromDump(arch: Arch, d: DumpData): { info: ArchInfo; notes: Map<string, string> } {
    const notes = new Map<string, string>();
    const variants = new Map<string, number>();
    const kinds = new Map<string, string>();
    for (const [cname, rs] of d.records) {
        const vs = new Set(rs.map((r) => r.variant));
        if (vs.size > 1 || rs.length > 1) {
            notes.set(cname, "the target compiles two definitions of it");
            continue;
        }
        variants.set(cname, rs[0].variant);
        kinds.set(cname, rs[0].kind);
    }
    const present = new Set(d.members);
    return { info: { arch, facts: d.facts, aliases: d.aliases, variants, kinds, present }, notes };
}

// --- the verified lists --------------------------------------------------------------------------------------------

export type Verified = {
    arch: Arch;
    header: string[];
    info: ArchInfo;
    verdicts: Map<string, { hash: string; why: string }>;  // record -> "ok" or the reason, for the text of that hash
};

export function verifiedPath(lua: string, arch: Arch): string {
    return path.join(lua, "generated/ffi", `verified-${arch}.tsv`);
}

/** The verified list as text. */
export function verifiedTsv(v: Verified): string {
    const out: string[] = [...v.header.map((h) => `# ${h}`)];
    for (const [name, f] of [...v.info.facts].sort((a, b) => (a[0] < b[0] ? -1 : 1))) out.push(["S", name, f.kind, f.size, f.align, f.elemKind, f.elemSize].join("\t"));
    for (const [name, r] of [...v.info.aliases].sort((a, b) => (a[0] < b[0] ? -1 : 1))) out.push(["A", name, r].join("\t"));
    for (const [cname, variant] of [...v.info.variants].sort((a, b) => (a[0] < b[0] ? -1 : 1))) out.push(["C", cname, variant, v.info.kinds.get(cname)].join("\t"));
    for (const p of [...v.info.present].sort()) out.push(["M", ...p.split("\t")].join("\t"));
    for (const [cname, x] of [...v.verdicts].sort((a, b) => (a[0] < b[0] ? -1 : 1))) out.push(["V", cname, x.hash, x.why].join("\t"));
    return out.join("\n") + "\n";
}

export function readVerified(file: string, arch: Arch): Verified | undefined {
    if (!fs.existsSync(file)) return undefined;
    const info: ArchInfo = { arch, facts: new Map(), aliases: new Map(), variants: new Map(), kinds: new Map(), present: new Set() };
    const v: Verified = { arch, header: [], info, verdicts: new Map() };
    for (const line of fs.readFileSync(file, "utf8").split(/\r?\n/)) {
        if (!line) continue;
        if (line.startsWith("# ")) {
            v.header.push(line.slice(2));
            continue;
        }
        const f = line.split("\t");
        switch (f[0]) {
        case "S": info.facts.set(f[1], { kind: f[2], size: Number(f[3]), align: Number(f[4]), elemKind: f[5], elemSize: Number(f[6]) }); break;
        case "A": info.aliases.set(f[1], f[2]); break;
        case "C": info.variants.set(f[1], Number(f[2])); info.kinds.set(f[1], f[3]); break;
        case "M": info.present.add(`${f[1]}\t${f[2]}`); break;
        case "V": v.verdicts.set(f[1], { hash: f[2], why: f.slice(3).join("\t") }); break;
        default: throw new FfiError(`${file}: an unknown row '${line.slice(0, 80)}'`);
        }
    }
    return v;
}

/** The records of a target's declarations that its verified list holds as ok, for their current text, with everything they embed. */
export function verifiedSet(decls: ArchDecls, v: Verified | undefined): { ok: string[]; stale: string[]; dropped: Map<string, string> } {
    const ok = new Set<string>();
    const stale: string[] = [];
    const dropped = new Map<string, string>();
    if (!v) return { ok: [], stale, dropped };
    for (const cname of decls.order) {
        const x = v.verdicts.get(cname);
        if (!x) continue;
        const e = decls.records.get(cname)!;
        if (x.hash !== hashText(e.text)) {
            stale.push(cname);
            continue;
        }
        if (x.why !== "ok") continue;
        const missing = [...e.deps].find((d) => !ok.has(d));
        if (missing) {
            dropped.set(cname, `it embeds ${missing}, which is not verified`);
            continue;
        }
        ok.add(cname);
    }
    return { ok: decls.order.filter((n) => ok.has(n)), stale, dropped };
}

// --- the generated unit ------------------------------------------------------------------------------------------

const PART_LIMIT = 48 * 1024;

function archParts(decls: ArchDecls, ok: string[]): string[] {
    const parts: string[] = [decls.prelude];
    let cur = "";
    for (const n of ok) {
        const t = decls.records.get(n)!.text + "\n";
        if (cur.length + t.length > PART_LIMIT && cur) {
            parts.push(cur);
            cur = "";
        }
        cur += t;
    }
    if (cur) parts.push(cur);
    return parts;
}

function ffiUnit(perArch: Map<Arch, { parts: string[]; count: number }>): string {
    const out: string[] = [
        "// Generated by Redivivus/Lua/tools/src/ffi.ts from the tree's headers and generated/ffi/verified-*.tsv.",
        "// Do not edit; run node Redivivus/Lua/tools/src/gen.ts (and tools/src/ffi-verify.ts for a target).",
        "//",
        "// The LuaJIT declarations of the records whose layout ffi-verify.ts found the same as the compiler's",
        "// on the target this unit is compiled for, which the raw tier declares once per state",
        "// (D2LuaCore_OvFfi). Each part is complete declarations, declared by one ffi.cdef.",
        `// ${ARCHES.map((a) => `${a}: ${perArch.get(a)?.count ?? 0} records`).join(", ")}; none on any other target.`,
        "#if D2_FEATURE_MODS",
        '#include "Redivivus/Lua/d2_lua_override.h"',
        "",
    ];
    ARCHES.forEach((a, i) => {
        const p = perArch.get(a) ?? { parts: [], count: 0 };
        out.push(`${i === 0 ? "#if" : "#elif"} ${ARCH_MACRO[a]}`);
        p.parts.forEach((text, k) => out.push(`static const char kPart${k}[] =`, ...cLiteral(text), "    ;"));
        out.push(`static const char* const kParts[] = { ${p.parts.map((_, k) => `kPart${k}, `).join("")}nullptr };`, `static const int kRecords = ${p.count};`);
    });
    out.push("#else", "static const char* const kParts[] = { nullptr };", "static const int kRecords = 0;", "#endif", "",
        "const char* const* D2LuaFfi_Cdefs(int* pnRecords) {", "    if (pnRecords) {", "        *pnRecords = kRecords;", "    }", "    return kParts;", "}",
        "#endif", "");
    return out.join("\n");
}

// --- TypeScript ----------------------------------------------------------------------------------------------------

const TS_HELPERS = new Set(["CData", "CArray", "CInt64", "Pointer", "EngineRecords", "PrimitivePointee"]);
const PRIMITIVE_POINTEES = ["void", "char", "short", "int", "long", "float", "double", "bool", "int8_t", "int16_t", "int32_t", "int64_t",
    "uint8_t", "uint16_t", "uint32_t", "uint64_t", "size_t", "intptr_t", "uintptr_t"];

function tsName(cname: string): string {
    return TS_HELPERS.has(cname) ? `${cname}_` : cname;
}

function tsProp(name: string): string {
    return /^[A-Za-z_$][\w$]*$/.test(name) ? name : JSON.stringify(name);
}

class TsEmitter {
    readonly db: RecordDb;
    readonly infos: ArchInfo[];
    readonly names: Set<string>;
    constructor(db: RecordDb, infos: ArchInfo[], names: Set<string>) {
        this.db = db;
        this.infos = infos;
        this.names = names;
    }

    // The size of an integer type on each target, or undefined for a type that is not one.
    intSizes(t: TypeRef): number[] | undefined {
        const out: number[] = [];
        for (const info of this.infos) {
            const n = t.name;
            if (BUILTIN_MAP[n]) out.push(BUILTIN_MAP[n] === "uint16_t" ? 2 : 4);
            else if (/^u?int(8|16|32|64)_t$/.test(n)) out.push(Number(/(\d+)/.exec(n)![1]) / 8);
            else if (BUILTIN_SIZE[info.arch][n] !== undefined) out.push(BUILTIN_SIZE[info.arch][n]);
            else if (n === "long long" || n === "unsigned long long") out.push(8);
            else if (C_BUILTINS.has(n)) out.push(n.includes("char") ? 1 : n.includes("short") ? 2 : 4);
            else {
                const f = info.facts.get(lastName(n));
                if (!f || (f.kind !== "i" && f.kind !== "u")) return undefined;
                out.push(f.size);
            }
        }
        return out;
    }

    scalar(t: TypeRef, scope: string[]): string {
        if (t.fnptr) return 'Pointer<"void">';
        if (t.ptr > 0) {
            if (t.ptr > 1) return 'Pointer<"void">';
            const n = lastName(t.name);
            const r = t.tag !== "enum" ? findRecord(this.db, n, scope) : undefined;
            if (r) return `Pointer<${JSON.stringify(r.cname)}>`;
            return `Pointer<${JSON.stringify(BUILTIN_MAP[n] ?? (C_BUILTINS.has(n) ? n.replace(/^unsigned /, "u").replace(/ /g, "_") : n))}>`;
        }
        if (t.inline) return this.objectType(t.inline, [...scope, t.inline.cname].filter(Boolean), "    ");
        const name = lastName(t.name);
        if (name === "bool") return "boolean";
        if (name === "float" || name === "double" || name === "long double") return "number";
        if (t.tag !== "enum") {
            const r = findRecord(this.db, name, scope);
            if (r) return this.names.has(r.cname) ? tsName(r.cname) : "CData";
            const alias = this.infos[0].aliases.get(name);
            if (alias && this.infos.every((i) => i.aliases.get(name) === alias) && this.names.has(alias)) return tsName(alias);
        }
        const kinds = this.infos.map((i) => i.facts.get(name)?.kind);
        if (kinds.every((k) => k === "f")) return "number";
        if (kinds.every((k) => k === "b")) return "boolean";
        if (kinds.every((k) => k === "p")) return 'Pointer<"void">';
        const sizes = this.intSizes(t);
        if (!sizes) return "CData";
        if (sizes.every((s) => s === 8)) return "CInt64";
        if (sizes.some((s) => s === 8)) return "number | CInt64";
        return "number";
    }

    fieldType(t: TypeRef, scope: string[]): string {
        let s = this.scalar(t, scope);
        for (let i = 0; i < t.dims.length; i++) s = `CArray<${s}>`;
        return s;
    }

    members(r: RecordDef, scope: string[], indent: string, out: string[]): void {
        for (const m of r.members) {
            if (m.conds?.length) continue;  // a member some target lacks is left out of the types
            if (m.kind === "anon") {
                this.members(m.record, scope, indent, out);
                continue;
            }
            if (!m.name || m.vptr) continue;  // the vtable pointer is the engine's, never a mod's to read
            const t = m.bits !== undefined ? (lastName(m.type.name) === "bool" ? "boolean" : "number") : this.fieldType(m.type, scope);
            out.push(`${indent}${tsProp(m.name)}: ${t};`);
        }
    }

    objectType(r: RecordDef, scope: string[], indent: string): string {
        const lines: string[] = [];
        this.members(r, scope, indent + "    ", lines);
        return `{\n${lines.join("\n")}\n${indent}}`;
    }
}

/** core/redivivus/engine-records.ts: the raw tier's record types. */
export function recordsTs(db: RecordDb, infos: ArchInfo[], both: string[]): string {
    const names = new Set(both);
    const te = new TsEmitter(db, infos, names);
    const out: string[] = [
        "/**",
        " * The engine's records as the raw tier (`engine.unsafe`) reads and writes them: a record pointer",
        " * is LuaJIT FFI cdata of the record's declared type, its fields typed here. Only records whose",
        " * layout was verified against the compiler on every target (Redivivus/Lua/generated/ffi/) are",
        " * declared; a pointer to any other is cdata of an incomplete type.",
        " * Generated by Redivivus/Lua/tools/src/ffi.ts. Do not edit; run node Redivivus/Lua/tools/src/gen.ts.",
        " * @side data server client",
        " */",
        "",
        "declare const cdataBrand: unique symbol;",
        "/** A LuaJIT FFI value with no closer type here (a record of the system's, a boxed 64-bit integer). */",
        "export interface CData { readonly [cdataBrand]: true }",
        "/** A 64-bit integer field: LuaJIT reads it as a boxed integer; a number may be stored. */",
        "export type CInt64 = CData;",
        "/** A C array: indexed from 0, not bounds-checked. */",
        "export interface CArray<T> { [index: number]: T }",
        "declare const pointerBrand: unique symbol;",
        "type PointerName<N extends string> = N extends `${infer B}&` ? B : N;",
        `type PrimitivePointee = ${PRIMITIVE_POINTEES.map((p) => JSON.stringify(p)).join(" | ")};`,
        "/**",
        " * A pointer in the raw tier: LuaJIT FFI cdata. A pointer to a declared record reads and writes its",
        " * fields (`p.nUnitGUID`, `p[1]` the next record); a pointer to a number indexes as an array; a",
        " * null pointer is cdata too (compare it with `nil`, it is not falsy).",
        " */",
        "export type Pointer<N extends string> = { readonly [pointerBrand]: N } & (PointerName<N> extends keyof EngineRecords",
        "    ? EngineRecords[PointerName<N>] & { [index: number]: EngineRecords[PointerName<N>] }",
        "    : PointerName<N> extends PrimitivePointee ? { [index: number]: number } : { [field: string]: any });",
        "",
    ];
    for (const n of both) {
        const r = db.records.get(n)!;
        const v = infos[0].variants.get(n);
        const rec = v !== undefined && r.variants ? r.variants[v] : r;
        const lines: string[] = [];
        te.members(rec, [rec.cname], "    ", lines);
        out.push(`/** ${rec.kind} ${n} (${rec.file}). */`, `export interface ${tsName(n)} {`, ...lines, "}");
    }
    out.push("", "/** Every declared record, by its name and by the typedef names that name it. */", "export interface EngineRecords {");
    for (const n of both) out.push(`    ${tsProp(n)}: ${tsName(n)};`);
    const aliases = infos.length === 0 ? [] : [...infos[0].aliases].filter(([a, r]) => names.has(r) && infos.every((i) => i.aliases.get(a) === r) && !names.has(a)).sort();
    for (const [a, r] of aliases) out.push(`    ${tsProp(a)}: ${tsName(r)};`);
    out.push("}", "");
    return out.join("\n");
}

// --- all outputs --------------------------------------------------------------------------------------------------

export type FfiSummary = { records: number; perArch: Map<Arch, { compiled: number; ok: number; stale: number }>; both: number };

/** Every output of the raw tier's layouts, and what they hold. */
export function ffiOutputs(root: string, lua: string, db = readRecords(root)): { outputs: Map<string, string>; summary: FfiSummary } {
    const outputs = new Map<string, string>();
    outputs.set(path.join(lua, "generated/ffi/d2_lua_ffi_dump.gen.cpp"), dumpCpp(db));
    const perArch = new Map<Arch, { parts: string[]; count: number }>();
    const summary: FfiSummary = { records: db.records.size, perArch: new Map(), both: 0 };
    const oks: Map<Arch, Set<string>> = new Map();
    const infos: ArchInfo[] = [];
    for (const arch of ARCHES) {
        const file = verifiedPath(lua, arch);
        const v = readVerified(file, arch);
        if (v) outputs.set(file, fs.readFileSync(file, "utf8"));
        if (!v) {
            perArch.set(arch, { parts: [], count: 0 });
            summary.perArch.set(arch, { compiled: 0, ok: 0, stale: 0 });
            oks.set(arch, new Set());
            continue;
        }
        infos.push(v.info);
        const decls = archDecls(db, v.info);
        const set = verifiedSet(decls, v);
        perArch.set(arch, { parts: archParts(decls, set.ok), count: set.ok.length });
        summary.perArch.set(arch, { compiled: v.info.kinds.size, ok: set.ok.length, stale: set.stale.length });
        oks.set(arch, new Set(set.ok));
    }
    outputs.set(path.join(lua, "generated/ffi/d2_lua_ffi.gen.cpp"), ffiUnit(perArch));
    // The types: records ok on every target, whose declaration is one and the same.
    let both: string[] = [];
    if (infos.length === ARCHES.length) {
        both = [...oks.get(ARCHES[0])!].filter((n) => ARCHES.every((a) => oks.get(a)!.has(n))
            && new Set(infos.map((i) => i.variants.get(n))).size === 1).sort();
    }
    summary.both = both.length;
    outputs.set(path.join(lua, "core/redivivus/engine-records.ts"), recordsTs(db, infos, both));
    return { outputs, summary };
}

// The host test's fixture (test/override/d2_lua_override_fixture.h): its polymorphic classes as the
// raw tier would declare them, which the test holds to the compiler's layout of the same classes.
// Their members are ints and the vtable pointer, so no target's facts are needed.
export function fixtureFfiOutputs(root: string, lua: string): Map<string, string> {
    const header = "Redivivus/Lua/test/override/d2_lua_override_fixture.h";
    const db = readRecordsOf(root, [header]);
    const names = [...db.records.values()].filter((r) => r.polymorphic && !r.skip).map((r) => r.cname).sort();
    const info: ArchInfo = { arch: "arm64", facts: new Map(), aliases: new Map(), variants: new Map(), kinds: new Map(names.map((n) => [n, "struct"])),
        present: new Set() };
    const decls = archDecls(db, info);
    for (const [n, why] of decls.failed) throw new FfiError(`${header}: ${n}: ${why}`);
    const text = decls.order.map((n) => decls.records.get(n)!.text).join("\n") + "\n";
    const out = [
        "// Generated by Redivivus/Lua/tools/src/ffi.ts from Redivivus/Lua/test/override/d2_lua_override_fixture.h. Do not",
        "// edit; run node Redivivus/Lua/tools/src/gen.ts.",
        "//",
        "// The fixture's polymorphic classes as the raw tier declares a record: the vtable pointer first,",
        "// a base's members before a derived class's own.",
        "#pragma once",
        "static const char kD2LuaFfiFixtureCdef[] =",
        ...cLiteral(text),
        "    ;",
        `static const char* const kD2LuaFfiFixtureRecords[] = { ${[...decls.order.map((n) => JSON.stringify(n)), "nullptr"].join(", ")} };`,
        "",
    ];
    return new Map([[path.join(lua, "test/generated/d2_lua_ffi_fixture.gen.h"), out.join("\n")]]);
}

export function summaryText(s: FfiSummary): string {
    const archs = ARCHES.map((a) => {
        const x = s.perArch.get(a)!;
        return `${a} ${x.ok} of ${x.compiled}${x.stale ? ` (${x.stale} changed since verified: run tools/src/ffi-verify.ts --arch ${a})` : ""}`;
    });
    return `ffi: ${s.records} records read; verified ${archs.join(", ")}; ${s.both} typed for both`;
}

/** The probe's input for a target: the declarations, one block per record, after the prelude. */
export function probeCdef(decls: ArchDecls): string {
    const out = ["--- prelude", decls.prelude.trimEnd()];
    for (const n of decls.order) out.push(`--- ${n}`, decls.records.get(n)!.text);
    return out.join("\n") + "\n";
}
