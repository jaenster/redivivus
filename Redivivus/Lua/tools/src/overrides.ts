// The override registry: every named function of the compiled tree, read from the tree's own
// definitions, as
//   generated/override/<Source unit>.ov.cpp   the unit itself (#included) and its table: an entry
//                                             per function it defines, built by the templates of
//                                             d2_lua_override_gen.h from the function's own type
//   core/redivivus/engine-functions.ts        the engine object's types: engine.<module>.<namespace>.
//                                             <function> with override((next, ...args) => ...)
// A mods build compiles each Source unit through its .ov.cpp (CMakeLists.txt), so static functions
// are in reach and nothing outside the unit's own declarations is needed.
//
// Which functions: the ones each unit's source map (<unit>.cpp.map) lists, i.e. the functions the
// unit defines, plus the inline ones it owns from a header. What the generator reads of each: the
// namespace it is defined in, its parameters and their types, its calling convention, static,
// inline and always_inline, variadic. The kinds it derives (number, boolean, unit, pointer,
// reference, or a record by value) are checked by the compiler: every entry static_asserts them
// against what the templates see, so a wrong guess fails the build instead of a call.

import * as fs from "node:fs";
import * as path from "node:path";
import { blank, type FunctionHead, type Param, scan, type ScanResult, splitScope } from "./cppscan.ts";

export class OverrideError extends Error {}

// Units the Windows build does not compile (CMakeLists.txt filters the same directories).
const EXCLUDED = /^Source\/(D2OpenGL|MacSpecific|StormMac|D2Rave|D2Uni|D2Server|TelnetD|D2VideoTest|Launcher)\//;

// crashy's one object (3rdparty/crashy/crashyRoot.cpp) also holds Fog's crash, symbol, module and
// file helpers. Those keep their Fog engine paths; crashy's own report and process calls stay out of
// the registry, as before the unit held both.
const CRASHY_DIR = "3rdparty/crashy";
function unitModule(unit: string): string {
    return unit.startsWith(`${CRASHY_DIR}/`) ? "Fog" : unit.split("/")[1];
}
function crashyOwn(unit: string, mf: { namespace?: string }): boolean {
    if (!unit.startsWith(`${CRASHY_DIR}/`)) return false;
    const ns = mf.namespace ?? "";
    return !ns.startsWith("Fog::") || ns.startsWith("Fog::_3rdparty");
}

// The modules of a dedicated server (CMakeLists.txt D2_SERVER_MODULES) run on both sides; D2Game is
// the server's own; everything else is the client's.
const BOTH = new Set(["Fog", "Storm", "D2Hell", "D2Lang", "D2Net", "D2CMP", "D2Common"]);
const SERVER_ONLY = new Set(["D2Game"]);
export const SIDE_SERVER = 2;
export const SIDE_CLIENT = 4;

export function sideOfModule(module: string): number {
    if (SERVER_ONLY.has(module)) return SIDE_SERVER;
    if (BOTH.has(module)) return SIDE_SERVER | SIDE_CLIENT;
    return SIDE_CLIENT;
}

export const REFUSAL = {
    OK: 0, VARIADIC: 1, BY_VALUE: 2, INLINED: 3, HEADER_STATIC: 4, MEMBER: 5, NO_ENTRY: 6, TOO_MANY: 7, SPECIAL: 9,
} as const;
export const REFUSAL_TEXT: Record<number, string> = {
    1: "it takes a variable argument list (...), which a thunk cannot pass on",
    2: "a parameter or its result is a record passed by value",
    3: "it is inlined (always_inline) at its call sites, so an override would miss them",
    4: "it is static in a header: every unit that includes it has its own copy",
    5: "it is a member function the build has no plain address of (virtual)",
    7: "it has more parameters than an override frame holds",
    9: "it is a constructor or destructor: the compiler emits several copies of one (complete, base, deleting) and inlines them, so no one entry catches every call",
};
const MAX_ARGS = 24;

// --- types ---------------------------------------------------------------------------------------------

// Names the Windows headers and the C library define, which the tree's headers do not.
const SYSTEM_NUMBERS = new Set(("int unsigned signed char short long float double size_t ssize_t intptr_t uintptr_t ptrdiff_t "
    + "int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t __int8 __int16 __int32 __int64 wchar_t char16_t char32_t "
    + "BOOL BOOLEAN BYTE WORD DWORD QWORD DWORD64 DWORDLONG UINT ULONG LONG INT SHORT USHORT UCHAR CHAR WCHAR FLOAT DOUBLE TCHAR "
    + "DWORD_PTR UINT_PTR LONG_PTR ULONG_PTR INT_PTR SIZE_T WPARAM LPARAM LRESULT HRESULT ATOM COLORREF LCID LANGID MMRESULT "
    + "SOCKET u_long u_short u_int u_char LONGLONG ULONGLONG time_t clock_t off_t fpos_t errno_t HFILE MCIERROR MCIDEVICEID "
    + "FOURCC HCALL WINBOOL DWORD32 UINT32 INT32 UINT16 INT16 UINT8 INT8 UINT64 INT64 LCTYPE CALID CALTYPE NTSTATUS GLenum GLint "
    + "GLuint GLsizei GLfloat GLboolean GLbitfield GLclampf GLdouble GLubyte GLshort GLushort GLbyte GLclampd").split(/\s+/));
const SYSTEM_POINTERS = /^(H[A-Z0-9]+|LP[A-Z0-9_]+|P[A-Z][A-Z0-9_]*|FARPROC|NEARPROC|PROC|WNDPROC|DLGPROC|TIMERPROC|HOOKPROC|LPTHREAD_START_ROUTINE|va_list|REFIID|REFGUID|REFCLSID)$/;
const SYSTEM_RECORDS = new Set(["RECT", "POINT", "SIZE", "MSG", "GUID", "IID", "CLSID", "LARGE_INTEGER", "ULARGE_INTEGER", "FILETIME",
    "SYSTEMTIME", "CRITICAL_SECTION", "OVERLAPPED", "WIN32_FIND_DATAA", "PALETTEENTRY", "RGBQUAD", "BITMAPINFOHEADER", "sockaddr_in",
    "sockaddr", "in_addr", "fd_set", "timeval", "VARIANT", "DDSURFACEDESC", "DDSURFACEDESC2", "DDPIXELFORMAT", "WAVEFORMATEX", "tm", "FILE"]);

export type TypeIndex = { typedefs: Map<string, string>; enums: Set<string>; records: Set<string>;
    fields?: Map<string, Field[] | null> };
// A record's data members in order (null: not a plain record of scalars, e.g. one with an array or a
// union). A record passed by value whose members are all numbers or booleans is copied to and from
// Lua as a table of them (kind c).
export type Field = { name: string; type: string };

// The Win32 records the platform headers define (Windows' and Win32Posix's alike), by their typedef names.
const SYSTEM_FIELDS: Record<string, Field[]> = {
    POINT: [{ name: "x", type: "LONG" }, { name: "y", type: "LONG" }],
    SIZE: [{ name: "cx", type: "LONG" }, { name: "cy", type: "LONG" }],
    RECT: [{ name: "left", type: "LONG" }, { name: "top", type: "LONG" }, { name: "right", type: "LONG" }, { name: "bottom", type: "LONG" }],
    FILETIME: [{ name: "dwLowDateTime", type: "DWORD" }, { name: "dwHighDateTime", type: "DWORD" }],
    LARGE_INTEGER: [{ name: "QuadPart", type: "LONGLONG" }],
};

// The data members of every "struct Name { ... }" in a file: statements at the body's own level
// that are a type and a name. Constructors, methods and operators are skipped; an array, a bit
// field, a nested record or a union makes the record not plain.
export function readRecordFields(text: string, out: Map<string, Field[] | null>): void {
    const t = blank(text);
    const re = /\b(struct|union|class)\s+(\w+)\s*(?::[^{;]*)?\{/g;
    let m: RegExpExecArray | null;
    while ((m = re.exec(t))) {
        let depth = 1;
        let i = re.lastIndex;
        const start = i;
        while (i < t.length && depth > 0) {
            if (t[i] === "{") depth++;
            else if (t[i] === "}") depth--;
            i++;
        }
        if (out.has(m[2])) continue;
        if (m[1] === "union") {
            out.set(m[2], null);
            continue;
        }
        const body = t.slice(start, i - 1);
        const fields: Field[] = [];
        let plain = true;
        let d = 0;
        let stmt = "";
        for (const ch of body) {
            if (ch === "{") {
                d++;
                if (d === 1 && !/\)\s*(const)?\s*(:.*)?$/s.test(stmt.trim())) plain = false;  // a nested record
                continue;
            }
            if (ch === "}") {
                d--;
                if (d === 0) stmt = "";
                continue;
            }
            if (d > 0) continue;
            if (ch === ";") {
                const st = stmt.replace(/\s+/g, " ").trim().replace(/^(public|private|protected)\s*:\s*/, "");
                stmt = "";
                if (!st.length || /\(|\boperator\b|^(typedef|using|static|friend|enum|template)\b/.test(st)) continue;
                // "int x, y": one type, several names
                const parts = st.split(",").map((x) => x.trim());
                const f = /^(.*?[\s*&])(\w+)$/.exec(parts[0]);
                if (!f || /[\[:]/.test(st) || parts.slice(1).some((x) => !/^\w+$/.test(x))) {
                    plain = false;
                    continue;
                }
                for (const name of [f[2], ...parts.slice(1)]) fields.push({ name, type: f[1].trim() });
            } else stmt += ch;
        }
        out.set(m[2], plain && fields.length ? fields : null);
    }
}

// The plain record a by-value type names, with its scalar fields, or undefined.
export function plainRecord(type: string, idx: TypeIndex): { name: string; cpp: string; fields: Field[] } | undefined {
    const name = lastName(norm(type));
    const sys = SYSTEM_FIELDS[name];
    if (sys) return { name, cpp: `::${name}`, fields: sys };
    const fields = idx.fields?.get(name);
    if (!fields) return undefined;
    if (!fields.every((f) => "nb".includes(kindOf(f.type, idx)))) return undefined;
    return { name, cpp: `::${name}`, fields };
}

function norm(t: string): string {
    return t.replace(/\b(const|volatile|struct|class|union|enum|typename|__restrict|restrict)\b/g, " ")
        .replace(/::/g, "::").replace(/\s+/g, " ").replace(/\s*\*\s*/g, "*").replace(/\s*&\s*/g, "&").trim();
}

function lastName(t: string): string {
    const parts = t.split("::");
    return parts[parts.length - 1];
}

// The kind of a type as the templates see it: v void, b bool, n number, w pointer to a unit,
// p pointer, r reference, x a record by value (or something the generator cannot place).
export function kindOf(type: string, idx: TypeIndex, depth = 0): string {
    const raw = type.trim();
    if (/\(\s*[*&]\s*\)|\(\s*__\w+\s*\*\s*\)/.test(raw)) return /\(\s*&\s*\)/.test(raw) ? "r" : "p";
    const t = norm(raw);
    if (t.endsWith("&")) return "r";
    if (t.endsWith("*")) {
        const base = t.replace(/\*+$/, "");
        return t.endsWith("**") ? "p" : lastName(base) === "D2UnitStrc" ? "w" : "p";
    }
    if (t === "void") return "v";
    if (t === "bool") return "b";
    const words = t.split(" ");
    if (words.every((w) => SYSTEM_NUMBERS.has(w))) return "n";
    const name = lastName(t);
    if (depth < 12 && idx.typedefs.has(name)) {
        const target = idx.typedefs.get(name)!;
        if (target === "(*fn)") return "p";
        return kindOf(target, idx, depth + 1);
    }
    if (idx.enums.has(name)) return "n";
    if (SYSTEM_RECORDS.has(name) || idx.records.has(name)) return "x";
    if (SYSTEM_POINTERS.test(name) && name !== "HRESULT") return "p";
    return "x";
}

// --- the tree ------------------------------------------------------------------------------------------

type MapFunction = { name: string; address: string; namespace?: string; definedIn?: string; paramStorage?: [string, string][] };

export type Entry = {
    path: string;          // engine path, dotted
    unit: string;          // Source/... .cpp
    module: string;
    side: number;
    head: FunctionHead;
    cppNamespace: string[];
    kinds: string;         // result + params
    refused: number;
    paramNames: string[];
    paramTypes: string[];
    address: string;
    inHeader: string | undefined;  // the header defining it (inline functions)
    extraConditions?: string[];    // conditions its table entry adds (inheritedConditions)
    // A non-static member function: self comes first. vtable: a member of a polymorphic class, whose
    // entry (a virtual one's body) is found through the vtable of a class derived from it (probe).
    member?: { cls: string; isConst: boolean; vtable?: boolean };
    records?: Map<number, { name: string; cpp: string; fields: Field[] }>;  // kinds position -> the plain record copied there
};

// The class bodies of the headers: for each class (template or not) the names of its static member
// functions, which names are classes at all, the names of its virtual functions (declared virtual,
// override or final), the classes it derives from, and whether it is final.
type ClassInfo = { statics: Set<string>; virtuals: Set<string>; bases: string[]; final: boolean };
type ClassIndex = Map<string, ClassInfo>;

function readClasses(text: string, out: ClassIndex): void {
    const t = blank(text);
    // a packed record spells its attribute between the keyword and the name
    const re = /\b(?:class|struct)\s+(?:__attribute__\s*\(\([^)]*\)\)\s*)?(\w+)\s*(final\s*)?(?::([^{;]*))?\{/g;
    let m: RegExpExecArray | null;
    while ((m = re.exec(t))) {
        let depth = 1;
        let i = re.lastIndex;
        const start = i;
        while (i < t.length && depth > 0) {
            if (t[i] === "{") depth++;
            else if (t[i] === "}") depth--;
            i++;
        }
        const body = t.slice(start, i - 1);
        const info = out.get(m[1]) ?? { statics: new Set<string>(), virtuals: new Set<string>(), bases: [], final: false };
        if (m[2]) info.final = true;
        for (const b of (m[3] ?? "").replace(/<[^<>]*>/g, "").split(",")) {
            const name = b.replace(/\b(public|private|protected|virtual)\b/g, " ").trim().split("::").pop()!.trim();
            if (/^\w+$/.test(name) && !info.bases.includes(name)) info.bases.push(name);
        }
        // member declarations at the class's own level only
        const isVirtual = (st: string) => {
            const vm = /\bvirtual\b[^;(]*?(~?\w+)\s*\(/.exec(st) ?? /(~?\w+)\s*\([^;]*\)\s*(?:const\s*)?(?:noexcept\s*)?(?:override|final)\b/.exec(st);
            if (vm) info.virtuals.add(vm[1]);
        };
        let d = 0;
        let stmt = "";
        for (const ch of body) {
            if (ch === "{") {
                if (d === 0) isVirtual(stmt);
                d++;
            } else if (ch === "}") { d--; stmt = ""; continue; }
            if (d > 0) continue;
            if (ch === ";") {
                const sm = /\bstatic\b[^;]*?\b(\w+)\s*\(/.exec(stmt);
                if (sm) info.statics.add(sm[1]);
                isVirtual(stmt);
                stmt = "";
            } else stmt += ch;
        }
        out.set(m[1], info);
    }
}

// Whether a class has a vtable: virtual functions of its own or a base the index knows to have one.
function polymorphic(classes: ClassIndex | undefined, name: string, depth = 0): boolean {
    const c = classes?.get(name);
    if (!c || depth > 16) return false;
    return c.virtuals.size > 0 || c.bases.some((b) => polymorphic(classes, b, depth + 1));
}

function classBase(cls: string): string {
    return cls.replace(/<.*$/s, "").replace(/^::/, "").trim();
}

function normClass(cls: string): string {
    return cls.replace(/\s+/g, "").replace(/(^|[<,(])::/g, "$1");
}

// Whether a definition's class (as its head qualifies it) is the one a source map names: the same,
// or the map's namespace ends in it (a class the decompiler's namespace of that name became).
function classMatches(cls: string, want: string): boolean {
    return cls === want || want.endsWith(`::${cls}`);
}

function walk(dir: string, root: string, out: string[]): void {
    for (const e of fs.readdirSync(path.join(root, dir), { withFileTypes: true })) {
        const rel = path.posix.join(dir, e.name);
        if (e.isDirectory()) walk(rel, root, out);
        else out.push(rel);
    }
}

function readScan(file: string, cache: Map<string, ScanResult>): ScanResult {
    let s = cache.get(file);
    if (!s) {
        s = scan(fs.readFileSync(file, "utf8"));
        cache.set(file, s);
    }
    return s;
}

// The conditions a function's table entry repeats: everything but the generator's include guards.
function keptConditions(conds: string[]): string[] {
    return conds.filter((c) => !/D2_DEFINED_|_H_?\b|_INCLUDED|#ifndef D2_/.test(c) && c !== "#if 1");
}

function entryConditions(e: { head: FunctionHead; extraConditions?: string[] }): string[] {
    return [...keptConditions(e.head.conditions), ...(e.extraConditions ?? [])];
}

function sanitize(name: string): string {
    return name.replace(/<.*$/, (m) => "_" + m.replace(/[^A-Za-z0-9_]+/g, "_").replace(/^_+|_+$/g, "")).replace(/[^A-Za-z0-9_]/g, "_");
}

export type Registry = { entries: Entry[]; units: string[]; index: TypeIndex; unmatched: string[]; declared: Map<string, number>;
    sharedCopies: string[] };

/** Read the tree under root (the repository): every function of every Windows-built unit. */
export function readTree(root: string): Registry {
    const files: string[] = [];
    walk("Source", root, files);
    walk(CRASHY_DIR, root, files);
    const headers = files.filter((f) => f.endsWith(".h") && !EXCLUDED.test(f)).sort();
    const units = files.filter((f) => f.endsWith(".cpp") && !EXCLUDED.test(f) && files.includes(`${f}.map`)).sort();
    const cache = new Map<string, ScanResult>();
    const index: TypeIndex = { typedefs: new Map(), enums: new Set(), records: new Set() };
    // Inline definitions in headers, by name.
    const headerDefs = new Map<string, { file: string; head: FunctionHead }[]>();
    const classes: ClassIndex = new Map();
    index.fields = new Map();
    for (const h of headers) {
        const text = fs.readFileSync(path.join(root, h), "utf8");
        readClasses(text, classes);
        readRecordFields(text, index.fields);
    }
    for (const h of headers) {
        const s = readScan(path.join(root, h), cache);
        for (const [k, v] of s.typedefs) if (!index.typedefs.has(k)) index.typedefs.set(k, v);
        for (const e of s.enums) index.enums.add(e);
        for (const r of s.records) index.records.add(r);
        for (const f of s.functions) {
            if (!f.definition) continue;
            const a = headerDefs.get(f.name) ?? [];
            a.push({ file: h, head: f });
            headerDefs.set(f.name, a);
        }
    }
    // How many functions of each name the tree declares or defines: a name with several needs a cast
    // to the one an entry means.
    const declared = new Map<string, number>();
    const seenHeads = new Set<string>();
    const countHead = (f: FunctionHead) => {
        const sig = `${f.name}(${f.params.map((p) => norm(p.type)).join(",")})`;
        if (seenHeads.has(sig)) return;
        seenHeads.add(sig);
        declared.set(f.name, (declared.get(f.name) ?? 0) + 1);
    };
    for (const h of headers) for (const f of readScan(path.join(root, h), cache).functions) countHead(f);
    for (const u of units) for (const f of readScan(path.join(root, u), cache).functions) countHead(f);
    const entries: Entry[] = [];
    const unmatched: string[] = [];
    const taken = new Set<string>();  // header inline functions already registered (one unit owns each)
    for (const unit of units) {
        const s = readScan(path.join(root, unit), cache);
        for (const [k, v] of s.typedefs) if (!index.typedefs.has(k)) index.typedefs.set(k, v);
        for (const e of s.enums) index.enums.add(e);
        for (const r of s.records) index.records.add(r);
    }
    // Per unit, what the second pass needs: definitions its map does not list, to place functions a
    // unit's map lists but another unit defines (moved by a regen, the map not yet).
    type UnitCtx = { unit: string; module: string; defs: Map<string, FunctionHead[]>; unitDefs: Map<string, FunctionHead[]>;
        effective: Map<FunctionHead, string[]>; used: Set<FunctionHead> };
    const contexts: UnitCtx[] = [];
    const pending: { unit: string; mf: MapFunction }[] = [];
    const sharedCopies: string[] = [];
    const classOf = (h: FunctionHead) => normClass(splitScope(h.name).slice(0, -1).join("::"));
    for (const unit of units) {
        const module = unitModule(unit);
        const map = JSON.parse(fs.readFileSync(path.join(root, `${unit}.map`), "utf8")) as { functions: MapFunction[] };
        const s = readScan(path.join(root, unit), cache);
        const defs = new Map<string, FunctionHead[]>();
        for (const f of s.functions) {
            if (!f.definition) continue;
            const key = f.qualified ? splitScope(f.name).pop()! : f.name;
            // a constructor or destructor also by the name the decompiler gives one
            for (const k of f.special ? [key, f.special === "ctor" ? "Constructor" : "Destructor"] : [key]) {
                const a = defs.get(k) ?? [];
                a.push(f);
                defs.set(k, a);
            }
        }
        // Same-unit definitions by name, for the conditions a function's body inherits from what it calls.
        const unitDefs = new Map<string, FunctionHead[]>();
        for (const f of s.functions) {
            if (!f.definition) continue;
            const k = f.qualified ? splitScope(f.name).pop()! : f.name;
            const a = unitDefs.get(k) ?? [];
            a.push(f);
            unitDefs.set(k, a);
        }
        const effective = new Map<FunctionHead, string[]>();
        const used = new Set<FunctionHead>();
        contexts.push({ unit, module, defs, unitDefs, effective, used });
        for (const mf of map.functions) {
            if (crashyOwn(unit, mf)) continue;
            let candidates = (defs.get(mf.name) ?? []).filter((h) => !used.has(h));
            // A member: the definitions of its own class (the map names the class as the namespace).
            if (mf.namespace && candidates.some((h) => h.qualified)) {
                const want = normClass(mf.namespace);
                const own = candidates.filter((h) => h.qualified && classMatches(classOf(h), want));
                candidates = own;
            }
            let inHeader: string | undefined;
            if (!candidates.length) {
                const hs = (headerDefs.get(mf.name) ?? []).filter((x) => !taken.has(`${x.file}:${x.head.line}`));
                if (hs.length) {
                    // the header the map names, else the first definition
                    const want = mf.definedIn ? hs.find((x) => x.file.endsWith(mf.definedIn!.split("/").pop()!)) : undefined;
                    const pick = want ?? hs[0];
                    taken.add(`${pick.file}:${pick.head.line}`);
                    candidates = [pick.head];
                    inHeader = pick.file;
                }
            }
            if (!candidates.length) {
                pending.push({ unit, mf });
                continue;
            }
            // Several definitions of one name: pick by the parameter names the map recorded.
            let head = candidates[0];
            if (candidates.length > 1 && mf.paramStorage) {
                const names = mf.paramStorage.map((p) => p[0]);
                const exact = candidates.find((c) => c.params.length === names.length && c.params.every((p, i) => p.name === names[i]));
                const sameCount = candidates.find((c) => c.params.length === names.length);
                head = exact ?? sameCount ?? head;
            }
            used.add(head);
            const entry = makeEntry(unit, module, head, mf, inHeader, index, classes);
            entry.extraConditions = inheritedConditions(head, inHeader !== undefined, unitDefs, effective);
            entries.push(entry);
        }
    }
    // A function its unit's map lists but another unit defines, outside that unit's map: placed there.
    for (const { unit, mf } of pending) {
        const found: { ctx: UnitCtx; head: FunctionHead }[] = [];
        for (const ctx of contexts) {
            for (const h of ctx.defs.get(mf.name) ?? []) {
                if (ctx.used.has(h) || (h.qualified && mf.namespace && !classMatches(classOf(h), normClass(mf.namespace)))) continue;
                found.push({ ctx, head: h });
            }
        }
        if (found.length !== 1) {
            const name = `${unit}: ${mf.namespace ? `${mf.namespace}::` : ""}${mf.name}`;
            // The binary's second copy of a function the tree defines once (a template member both
            // the client and the game instantiated): the one definition's entry is its override.
            const one = found.length === 0 && contexts.some((ctx) => (ctx.defs.get(mf.name) ?? []).some((h) => ctx.used.has(h)
                && (!h.qualified || !mf.namespace || classMatches(classOf(h), normClass(mf.namespace)))));
            (one ? sharedCopies : unmatched).push(name);
            continue;
        }
        const { ctx, head } = found[0];
        ctx.used.add(head);
        const entry = makeEntry(ctx.unit, ctx.module, head, mf, undefined, index, classes);
        entry.extraConditions = inheritedConditions(head, false, ctx.unitDefs, ctx.effective);
        entries.push(entry);
    }
    // Engine paths: a name that two functions share in one namespace (static helpers of two units,
    // overloads) gets its address appended.
    const byPath = new Map<string, Entry[]>();
    for (const e of entries) {
        const a = byPath.get(e.path) ?? [];
        a.push(e);
        byPath.set(e.path, a);
    }
    for (const [, list] of byPath) {
        if (list.length > 1) for (const e of list) e.path = `${e.path}_${e.address}`;
    }
    // A path that is also a namespace prefix of another (a function named like a namespace) keeps
    // its name: lookup tries the function first.
    // By unit, then in source order; constructors and destructors (no entry of their own to patch)
    // after every function. No entry gets a number here: the ids are the registry's, handed out at
    // run time, so one unit's functions never renumber another unit's table.
    const special = (e: Entry) => (e.head.special ? 1 : 0);
    entries.sort((a, b) => special(a) - special(b) || (a.unit < b.unit ? -1 : a.unit > b.unit ? 1 : a.head.line - b.head.line));
    return { entries, units, index, unmatched, declared, sharedCopies };
}

// A function the compiler emits only because its table entry takes its address (static, or inline
// from a header) and that calls, directly or through other such functions, a function of its unit
// compiled only under conditions it does not sit under itself (a Win32-only helper): on a target
// without those the table would reference what is not there. Its entry gets those conditions too.
// effective: per definition, the conditions under which everything it reaches is there (memoised).
function inheritedConditions(head: FunctionHead, inHeader: boolean, unitDefs: Map<string, FunctionHead[]>,
                             effective = new Map<FunctionHead, string[]>()): string[] {
    if (!head.isStatic && !head.isInline && !inHeader) return [];
    return reach(head, unitDefs, effective, new Set()).filter((c) => !keptConditions(head.conditions).includes(c));
}

function reach(head: FunctionHead, unitDefs: Map<string, FunctionHead[]>, effective: Map<FunctionHead, string[]>,
               visiting: Set<FunctionHead>): string[] {
    const known = effective.get(head);
    if (known) return known;
    const out = [...keptConditions(head.conditions)];
    if (visiting.has(head)) return out;
    visiting.add(head);
    for (const name of head.calls ?? []) {
        const defs = (unitDefs.get(name) ?? []).filter((d) => d !== head);
        if (defs.length !== 1) continue;  // none (another unit's, always there), or one per branch
        const g = defs[0];
        // a callee that is emitted whatever calls it brings only its own conditions; one emitted
        // because this calls it brings everything it reaches
        const conds = g.isStatic || g.isInline ? reach(g, unitDefs, effective, visiting) : keptConditions(g.conditions);
        for (const c of conds) if (!out.includes(c)) out.push(c);
    }
    visiting.delete(head);
    effective.set(head, out);
    return out;
}

function makeEntry(unit: string, module: string, head: FunctionHead, mf: MapFunction, inHeader: string | undefined, index: TypeIndex,
                   classes?: ClassIndex): Entry {
    const ns = head.namespace;
    const qualifiedParts = head.qualified ? splitScope(head.name) : [head.name];
    const fname = qualifiedParts.pop()!;
    let nsParts = [...ns, ...qualifiedParts.map(sanitize)];
    // A qualified head of a class's member (not a namespace's function): self comes first unless
    // the class declares it static.
    let member: Entry["member"];
    if (head.qualified && qualifiedParts.length) {
        const cls = qualifiedParts.join("::");
        const clsName = classBase(qualifiedParts[qualifiedParts.length - 1]);
        const info = classes?.get(clsName);
        if (head.special) member = { cls, isConst: false };
        else if (info && !info.statics.has(fname) && !head.isStatic) member = { cls, isConst: head.constQualified === true };
        // a final class has no class derived from it to find its vtable through: a virtual member of
        // one has no entry (refused when the registry is built)
        if (member && !head.special && !info?.final && polymorphic(classes, clsName)) member.vtable = true;
    }
    // A member the source map places in a namespace that ends in its class (a function of the
    // decompiler's namespace made a member of the class of that name): the map's namespace names it,
    // so its engine path stays what it was.
    if (member && mf.namespace && qualifiedParts.length) {
        const want = normClass(mf.namespace);
        const cls = normClass(qualifiedParts.join("::"));
        if (want !== normClass([...ns, ...qualifiedParts].join("::")) && want.endsWith(`::${cls}`)) nsParts = splitScope(mf.namespace).map(sanitize);
    }
    const pathParts = nsParts[0] === module ? nsParts.slice(1) : nsParts;
    const types = [head.special ? "void" : head.ret, ...(member ? [""] : []), ...head.params.map((p) => p.type)];
    const records = new Map<number, { name: string; cpp: string; fields: Field[] }>();
    const kinds = types.map((t, i) => {
        if (member && i === 1) return "p";
        const k = kindOf(t, index);
        const rec = k === "x" ? plainRecord(t, index) : undefined;
        if (rec) records.set(i, rec);
        return rec ? "c" : k;
    }).join("");
    let refused: number = REFUSAL.OK;
    if (head.special) refused = REFUSAL.SPECIAL;
    else if (head.variadic) refused = REFUSAL.VARIADIC;
    else if (head.forceInline) refused = REFUSAL.INLINED;
    else if (inHeader && head.isStatic) refused = REFUSAL.HEADER_STATIC;
    else if (head.params.length + (member ? 1 : 0) > MAX_ARGS) refused = REFUSAL.TOO_MANY;
    else if (kinds.slice(1).includes("v") || kinds.includes("x")) refused = REFUSAL.BY_VALUE;
    return {
        path: [module, ...pathParts, head.special === "ctor" ? "Constructor" : head.special === "dtor" ? "Destructor" : fname].join("."),
        unit,
        module,
        side: sideOfModule(module),
        head,
        cppNamespace: ns,
        kinds,
        refused,
        paramNames: [...(member ? ["self"] : []), ...head.params.map((p, i) => tsName(p.name, i))],
        paramTypes: head.params.map((p) => p.type),
        address: mf.address,
        inHeader,
        member,
        records: records.size ? records : undefined,
    };
}

// The C types of the result and every parameter, in kinds order (self first for a member).
function kindTypes(e: Entry): string[] {
    return [e.head.ret, ...(e.member ? [`${e.member.isConst ? "const " : ""}${e.member.cls} *`] : []), ...e.paramTypes];
}

const TS_RESERVED = new Set(("break case catch class const continue debugger default delete do else enum export extends false finally for "
    + "function if import in instanceof new null return super switch this throw true try typeof var void while with yield let static "
    + "implements interface package private protected public await any boolean number string symbol type of next").split(" "));

function tsName(name: string, i: number): string {
    if (!name) return `arg${i + 1}`;
    return TS_RESERVED.has(name) ? `${name}_` : name;
}

// --- C++ -------------------------------------------------------------------------------------------------

const HEADER = "// Generated by Redivivus/Lua/tools/src/overrides.ts from the tree's own definitions. Do not edit;\n"
    + "// run node Redivivus/Lua/tools/src/gen.ts. A merge conflict here is resolved by taking either side\n"
    + "// and running it again.";

function cString(s: string): string {
    return JSON.stringify(s);
}

// Each entry's name in its unit's table (its constants, its id slot, its probe): from the function's
// own name, never from its position among the tree's functions, so a function added to or removed
// from one unit changes no other unit's table. Unique within the unit: a name two entries share
// (overloads, a definition per #if branch) gets the function's address, then a count.
function unitKeys(entries: Entry[]): Map<Entry, string> {
    const base = (e: Entry) => sanitize(e.head.name.replace(/::~/g, "::dtor_").replace(/::/g, "_")).replace(/_+$/, "") || "fn";
    const byBase = new Map<string, Entry[]>();
    for (const e of entries) {
        const k = base(e);
        byBase.set(k, [...(byBase.get(k) ?? []), e]);
    }
    const keys = new Map<Entry, string>();
    const used = new Set<string>();
    for (const [k, list] of byBase) {
        if (list.length === 1) {
            keys.set(list[0], k);
            used.add(k);
        }
    }
    for (const [k, list] of byBase) {
        if (list.length === 1) continue;
        for (const e of list) {
            let key = `${k}_${e.address.replace(/^0x/i, "").replace(/[^A-Za-z0-9]/g, "")}`;
            for (let n = 2; used.has(key); n++) key = `${k}_${e.address.replace(/^0x/i, "").replace(/[^A-Za-z0-9]/g, "")}_${n}`;
            keys.set(e, key);
            used.add(key);
        }
    }
    return keys;
}

function symbolOf(unit: string): string {
    return unit.replace(/^Source\//, "").replace(/\.cpp$/, "").replace(/[^A-Za-z0-9]/g, "_");
}

// The function as an expression in its own namespace: &Name, or a cast that picks the overload.
function addressExpr(e: Entry, overloaded: boolean): string {
    // a member always names its overload: the class may declare several of the name
    if (!overloaded && !e.member) return `&${e.head.name}`;
    const conv = e.head.conv ? `${e.head.conv} ` : "";
    if (e.member) {
        return `static_cast<${e.head.ret} (${conv}${e.member.cls}::*)(${e.paramTypes.join(", ")})${e.member.isConst ? " const" : ""}>(&${e.head.name})`;
    }
    const scope = e.head.qualified ? `${splitScope(e.head.name).slice(0, -1).join("::")}::` : "";
    return `static_cast<${e.head.ret} (${conv}*)(${e.paramTypes.join(", ")})>(&${scope}${splitScope(e.head.name).pop()})`;
}

function wrapConds(conds: string[], body: string[]): string[] {
    if (!conds.length) return body;
    const open = conds.map((c) => c.startsWith("#if") ? c : `#if ${c}`);
    return [...open, ...body, ...conds.map(() => "#endif")];
}

export function unitCpp(unit: string, entries: Entry[], declared: Map<string, number>): string {
    const sym = symbolOf(unit);
    const out: string[] = [HEADER, `#include ${cString(unit)}`, "#if D2_FEATURE_MODS", '#include "Redivivus/Lua/d2_lua_override_gen.h"', ""];
    // The plain records this unit's functions take or return by value: copied as tables of their fields.
    const recs = new Map<string, { cpp: string; fields: Field[] }>();
    for (const e of entries) {
        if (e.refused !== REFUSAL.OK) continue;
        for (const r of e.records?.values() ?? []) recs.set(r.cpp, r);
    }
    for (const [cpp, r] of [...recs].sort((a, b) => (a[0] < b[0] ? -1 : 1))) {
        out.push(`template <> struct D2LuaOv::Record<${cpp}> {`, `    static constexpr int kFields = ${r.fields.length};`,
            `    template <class V> static void Each(${cpp}& r, V&& v) { ${r.fields.map((f) => `v(${cString(f.name)}, r.${f.name});`).join(" ")} }`, "};");
    }
    if (recs.size) out.push("");
    // Names that need a cast: the same name defined twice in one namespace under the same conditions.
    const count = new Map<string, number>();
    for (const e of entries) {
        const k = `${e.cppNamespace.join("::")}::${e.head.name}|${entryConditions(e).join("&")}`;
        count.set(k, (count.get(k) ?? 0) + 1);
    }
    // One constant per function, in the function's own namespace, so its name and its parameter types
    // resolve as they do in the unit.
    const keys = unitKeys(entries);
    const key = (e: Entry) => keys.get(e)!;
    const scope = (e: Entry) => (e.cppNamespace.length ? `::${e.cppNamespace.join("::")}::` : "::");
    const ref = (e: Entry) => `${scope(e)}d2lua_ov_${key(e)}`;
    const slot = (e: Entry) => `${scope(e)}d2lua_ovid_${key(e)}`;
    const noAddress = (e: Entry) => e.refused === REFUSAL.VARIADIC || e.refused === REFUSAL.HEADER_STATIC || e.refused === REFUSAL.SPECIAL;
    for (const e of entries) {
        if (noAddress(e)) continue;
        const conds = entryConditions(e);
        const k = `${e.cppNamespace.join("::")}::${e.head.name}|${conds.join("&")}`;
        let decl = `constexpr auto d2lua_ov_${key(e)} = ${addressExpr(e, (count.get(k) ?? 0) > 1 || (declared.get(e.head.name) ?? 0) > 1)};`;
        // the slot the registry writes the entry's id into (D2LUA_OV), for an entry that has a thunk
        if (e.refused === REFUSAL.OK) decl += ` static int d2lua_ovid_${key(e)} = -1;`;
        const body = e.cppNamespace.length ? [`namespace ${e.cppNamespace.join("::")} { ${decl} }`] : [decl];
        out.push(...wrapConds(conds, body));
    }
    // A polymorphic class's members: a class derived from it (the probe) whose vtable this unit
    // emits (its key function is defined here) holds, in its slots, the bodies of the class's own
    // virtual functions, which a member function pointer cannot name. One probe per class, its base
    // the class a member's pointer is of; the vtable named by its mangled name (Itanium C++ ABI).
    const probes = new Map<string, string>();  // class (namespace-qualified) -> the vtable's constant
    const probeOf = (e: Entry) => `${e.cppNamespace.join("::")}::${e.member!.cls}|${entryConditions(e).join("&")}`;
    for (const e of entries) {
        if (!e.member?.vtable || noAddress(e) || probes.has(probeOf(e))) continue;
        const name = `D2LuaOvProbe_${sym}_${key(e)}`;
        const vt = `d2lua_ovvt_${key(e)}`;
        probes.set(probeOf(e), vt);
        out.push(...wrapConds(entryConditions(e), [
            `struct ${name} : D2LuaOv::ClassOf<decltype(${ref(e)})> {`,
            "    virtual void D2LuaOvKey();",
            "};",
            `void ${name}::D2LuaOvKey() {}`,
            `extern const void* const ${vt}[] __asm__(D2LUA_OV_SYMBOL("_ZTV${name.length}${name}"));`,
        ]));
    }
    const vtOf = (e: Entry) => (e.member?.vtable ? probes.get(probeOf(e)) : undefined);
    out.push("");
    // The kinds, checked.
    for (const e of entries) {
        const conds = entryConditions(e);
        if (e.refused === REFUSAL.OK) {
            out.push(...wrapConds(conds, [`D2LUA_OV_CHECK(${cString(e.path)}, ${ref(e)}, ${cString(e.kinds)});`]));
        } else if (e.refused === REFUSAL.BY_VALUE) {
            out.push(...wrapConds(conds, [`static_assert(!D2LuaOv::AllSupported(D2LUA_OV_SIGOF(${ref(e)})::Kinds()), ${cString(`${e.path} takes or returns a record by value`)});`]));
        }
    }
    out.push("", `static const D2LuaOvEntry s_aEntries[] = {`);
    for (const e of entries) {
        const conds = entryConditions(e);
        const side = e.side;
        let line: string;
        const vt = vtOf(e);
        if (e.refused === REFUSAL.OK && vt) {
            line = `    D2LUA_OV_V(${slot(e)}, ${cString(e.path)}, ${ref(e)}, ${vt}, ${side}, ${cString(e.kinds)}, ${cString(pointees(e))}),`;
        } else if (e.refused === REFUSAL.OK) {
            line = `    D2LUA_OV(${slot(e)}, ${cString(e.path)}, ${ref(e)}, ${side}, ${cString(e.kinds)}, ${cString(pointees(e))}),`;
        } else {
            const addr = noAddress(e) ? "nullptr" : vt ? `D2LuaOv::EntryOfVirtual(&${ref(e)}, sizeof(${ref(e)}), ${vt})`
                : `D2LuaOv::EntryOfBytes(&${ref(e)}, sizeof(${ref(e)}), std::is_member_function_pointer<decltype(${ref(e)})>::value)`;
            line = `    D2LUA_OV_REFUSED(${cString(e.path)}, ${addr}, ${side}, ${cString(e.kinds)}, ${e.refused}),`;
        }
        out.push(...wrapConds(conds, [line]));
    }
    out.push("    D2LUA_OV_REFUSED(nullptr, nullptr, 0, nullptr, 0),", "};");
    // The table adds itself to the registry before main: a target lists the tables of the units it
    // compiles, whichever they are.
    out.push(`static D2LuaOvTable s_tD2LuaOv_${sym} = { s_aEntries, (int)(sizeof(s_aEntries) / sizeof(s_aEntries[0])) - 1, nullptr };`,
        `static const D2LuaOvRegistrar s_tD2LuaOvRegistrar_${sym}(&s_tD2LuaOv_${sym});`, "#endif", "");
    return out.join("\n");
}

// The types the pointers of the result and the parameters point to, in kinds order (the raw tier
// makes its cdata types from them).
function pointees(e: Entry): string {
    const types = kindTypes(e);
    const out: string[] = [];
    for (let i = 0; i < e.kinds.length; i++) if ("wpr".includes(e.kinds[i])) out.push(pointee(types[i]));
    return out.join("|");
}

// --- TypeScript -------------------------------------------------------------------------------------------

function pointee(type: string): string {
    if (/\(/.test(type)) return "void";  // a function pointer
    const t = norm(type).replace(/[*&]+$/, "");
    const n = sanitize(splitScope(t).pop() ?? "");
    return n || "void";
}

function tsType(kind: string, type: string, shared: boolean, record?: { fields: Field[] }): string {
    switch (kind) {
    case "c":
        return `{ ${(record?.fields ?? []).map((f) => `${f.name}: number`).join("; ")} }`;
    case "n":
        return "number";
    case "b":
        return "boolean";
    case "v":
        return "void";
    case "w":
        return "U<T> | undefined";
    case "p":
        return `P<T, ${JSON.stringify(pointee(type))}> | undefined`;
    case "r":
        return `P<T, ${JSON.stringify(pointee(type) + "&")}>`;
    }
    return "never";
}

type NsNode = { children: Map<string, NsNode>; functions: Entry[] };

function tree(entries: Entry[]): Map<string, NsNode> {
    const roots = new Map<string, NsNode>();
    for (const e of entries) {
        const parts = e.path.split(".");
        let map = roots;
        let node: NsNode | undefined;
        for (const p of parts.slice(0, -1)) {
            node = map.get(p);
            if (!node) {
                node = { children: new Map(), functions: [] };
                map.set(p, node);
            }
            map = node.children;
        }
        node!.functions.push(e);
    }
    return roots;
}

function ifaceName(parts: string[]): string {
    return `NS_${parts.join("_")}`;
}

/** core/redivivus/engine-functions.ts: the engine object's types. */
export function engineTs(entries: Entry[]): string {
    const out: string[] = [
        "/**",
        " * The functions of the compiled game, as `patch(engine)` reaches them: `engine.<module>.<namespace>.<function>`,",
        " * named as in the source. Each one's `override` takes a function of `next` and the arguments;",
        " * `next(...)` runs what is below (other mods' overrides, at the bottom the original).",
        " * Generated by Redivivus/Lua/tools/src/overrides.ts from the tree's own definitions. Do not edit;",
        " * run node Redivivus/Lua/tools/src/gen.ts. A merge conflict here is resolved by taking either side",
        " * and running it again.",
        " * @side data server client",
        " */",
        "",
        "/** Which tier a namespace is seen through: the typed tiers of the two sides, or the raw one. */",
        "export interface TierServer { readonly tier: \"server\" }",
        "export interface TierClient { readonly tier: \"client\" }",
        "export interface TierRaw { readonly tier: \"raw\" }",
        "export type Tier = TierServer | TierClient | TierRaw;",
        "",
        "import type { Pointer } from \"./engine-records\";",
        "import type { Unit } from \"./server\";",
        "",
        "/** A pointer in the raw tier: LuaJIT FFI cdata of its C type; a pointer to a declared record reads and writes its fields (engine-records). */",
        "export type { Pointer };",
        "declare const opaqueBrand: unique symbol;",
        "/** A pointer of the engine's, passed through untouched: a mod can hand it on to `next` or return it, never make or read one. */",
        "export interface Opaque<N extends string> { readonly [opaqueBrand]: N }",
        "",
        "/** A unit as each tier hands it over: a server state's checked handle (redivivus:server), the client's opaque value, the raw tier's cdata. */",
        "export type U<T extends Tier> = T extends TierServer ? Unit : T extends TierRaw ? Pointer<\"D2UnitStrc\"> : Opaque<\"D2UnitStrc\">;",
        "export type P<T extends Tier, N extends string> = T extends TierRaw ? Pointer<N> : Opaque<N>;",
        "",
        "/** One function of the engine. */",
        "export interface EngineFunction<F extends (this: void, ...args: any[]) => any> {",
        "    /** Its engine path. */",
        "    readonly path: string;",
        "    /**",
        "     * Replace it for this state, from `patch` only. `fn` gets `next` (what is below: other mods'",
        "     * overrides, at the bottom the original) and the arguments, and returns the result.",
        "     */",
        "    override(this: void, fn: (this: void, next: F, ...args: Parameters<F>) => ReturnType<F>): void;",
        "}",
        "/** A function the registry lists but that cannot be overridden; `refused` says why. */",
        "export interface RefusedFunction {",
        "    readonly path: string;",
        "    readonly refused: string;",
        "}",
        "",
    ];
    const roots = tree(entries);
    const emitNode = (parts: string[], node: NsNode) => {
        out.push(`export interface ${ifaceName(parts)}<T extends Tier> {`);
        for (const [name] of [...node.children].sort((a, b) => (a[0] < b[0] ? -1 : 1))) {
            out.push(`    readonly ${JSON.stringify(name)}: ${ifaceName([...parts, name])}<T>;`);
        }
        const fns = [...node.functions].sort((a, b) => (a.path < b.path ? -1 : 1));
        for (const e of fns) {
            const fname = e.path.split(".").pop()!;
            if (node.children.has(fname)) continue;  // a namespace of the same name wins in the types
            if (e.refused !== REFUSAL.OK) {
                out.push(`    /** Cannot be overridden: ${REFUSAL_TEXT[e.refused] ?? "refused"}. */`);
                out.push(`    readonly ${JSON.stringify(fname)}: RefusedFunction;`);
                continue;
            }
            const shared = (e.side & SIDE_SERVER) !== 0 && (e.side & SIDE_CLIENT) !== 0;
            const types = kindTypes(e);
            // a member's object is never null
            const params = ["this: void", ...e.paramNames.map((n, i) => `${n}: ${e.member && i === 0
                ? tsType("p", types[1], shared).replace(/ \| undefined$/, "") : tsType(e.kinds[i + 1], types[i + 1], shared, e.records?.get(i + 1))}`)].join(", ");
            const ret = tsType(e.kinds[0], e.head.ret, shared, e.records?.get(0));
            out.push(`    readonly ${JSON.stringify(fname)}: EngineFunction<(${params}) => ${ret}>;`);
        }
        out.push("}");
        for (const [name, child] of [...node.children].sort((a, b) => (a[0] < b[0] ? -1 : 1))) emitNode([...parts, name], child);
    };
    const modules = [...roots.keys()].sort();
    for (const m of modules) emitNode([m], roots.get(m)!);
    const sideOf = (m: string) => sideOfModule(m);
    const fields = (tier: string, side: number) => modules.filter((m) => sideOf(m) & side).map((m) => `    readonly ${m}: ${ifaceName([m])}<${tier}>;`);
    out.push("", "/** The engine of a server state: the server's and the shared modules. */");
    out.push("export interface ServerModules {", ...fields("TierServer", SIDE_SERVER), "}");
    out.push("/** The engine of a client state: the client's and the shared modules. */");
    out.push("export interface ClientModules {", ...fields("TierClient", SIDE_CLIENT), "}");
    out.push("/** The raw tier of a server state: pointers as cdata. */");
    out.push("export interface RawServerModules {", ...fields("TierRaw", SIDE_SERVER), "}");
    out.push("/** The raw tier of a client state. */");
    out.push("export interface RawClientModules {", ...fields("TierRaw", SIDE_CLIENT), "}");
    out.push("");
    return out.join("\n");
}

// --- all outputs --------------------------------------------------------------------------------------------

export function overrideOutputs(root: string, lua: string): { outputs: Map<string, string>; registry: Registry } {
    const registry = readTree(root);
    const outputs = new Map<string, string>();
    const byUnit = new Map<string, Entry[]>();
    for (const e of registry.entries) {
        const a = byUnit.get(e.unit) ?? [];
        a.push(e);
        byUnit.set(e.unit, a);
    }
    const units = [...byUnit.keys()].sort();
    for (const u of units) {
        outputs.set(path.join(lua, "generated/override", u.replace(/\.cpp$/, ".ov.cpp")), unitCpp(u, byUnit.get(u)!, registry.declared));
    }
    outputs.set(path.join(lua, "core/redivivus/engine-functions.ts"), engineTs(registry.entries));
    return { outputs, registry };
}

// The host test's fixture (test/override/): the same generator over a unit written like the tree's,
// every function it and its header define, sides by namespace.
const FIXTURE_SIDES: Record<string, number> = { TestShared: SIDE_SERVER | SIDE_CLIENT, TestServer: SIDE_SERVER, TestClient: SIDE_CLIENT };

export function fixtureOutputs(root: string, lua: string): Map<string, string> {
    const unit = "Redivivus/Lua/test/override/d2_lua_override_fixture.cpp";
    const header = "Redivivus/Lua/test/override/d2_lua_override_fixture.h";
    const sc = scan(fs.readFileSync(path.join(root, unit), "utf8"));
    const sh = scan(fs.readFileSync(path.join(root, header), "utf8"));
    const index: TypeIndex = { typedefs: new Map([...sh.typedefs, ...sc.typedefs]), enums: new Set([...sh.enums, ...sc.enums]),
        records: new Set([...sh.records, ...sc.records]) };
    const heads = [...sc.functions.filter((f) => f.definition), ...sh.functions.filter((f) => f.definition)];
    const classes: ClassIndex = new Map();
    readClasses(fs.readFileSync(path.join(root, header), "utf8"), classes);
    index.fields = new Map();
    readRecordFields(fs.readFileSync(path.join(root, header), "utf8"), index.fields);
    const entries: Entry[] = heads.map((h) => {
        const module = h.namespace[0];
        const e = makeEntry(unit, module, h, { name: h.name, address: "0" }, undefined, index, classes);
        e.side = FIXTURE_SIDES[module] ?? (SIDE_SERVER | SIDE_CLIENT);
        return e;
    });
    const out = new Map<string, string>();
    out.set(path.join(lua, "test/generated/d2_lua_override_fixture.ov.cpp"), unitCpp(unit, entries, new Map()));
    return out;
}

export function summary(r: Registry): string {
    const by = new Map<number, number>();
    for (const e of r.entries) by.set(e.refused, (by.get(e.refused) ?? 0) + 1);
    const parts = [...by].sort((a, b) => a[0] - b[0]).map(([k, v]) => `${k === 0 ? "overridable" : REFUSAL_TEXT[k] ? Object.keys(REFUSAL).find((n) => (REFUSAL as any)[n] === k)!.toLowerCase() : k} ${v}`);
    return `overrides: ${r.entries.length} functions in ${r.units.length} units (${parts.join(", ")}); ${r.sharedCopies.length} listed copies `
        + `share another unit's one definition; ${r.unmatched.length} listed functions not found`;
}

// node src/overrides.ts [--list-unmatched]: the registry's numbers, nothing written.
if (process.argv[1] && path.resolve(process.argv[1]) === path.resolve(import.meta.filename)) {
    const ROOT = path.resolve(import.meta.dirname, "../../../..");
    const r = readTree(ROOT);
    console.log(summary(r));
    if (process.argv.includes("--list-unmatched")) {
        for (const u of r.unmatched) console.log(`  ${u}`);
        for (const u of r.sharedCopies) console.log(`  (one definition) ${u}`);
    }
    if (process.argv.includes("--list-refused")) for (const e of r.entries) if (e.refused) console.log(`  ${e.refused} ${e.path} ${e.kinds} (${e.paramTypes.join(", ")}) -> ${e.head.ret}`);
}
