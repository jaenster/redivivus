// The tree's record definitions, read from its headers (Source/**/*.h): every struct, union and
// class with its data members (types, arrays of any rank, bitfields, nested and anonymous members),
// the packing around it (#pragma pack(push, n)/pop, __attribute__((packed))), the preprocessor
// conditions it sits under, and the typedefs and enums beside them. Methods, operators, static
// members and access specifiers are ignored. A class with virtual functions gets its vtable pointer
// as a first member (__vptr, opaque: where the Itanium C++ ABI the game's builds use puts it), and a
// class with one base that has one gets the base's members first (Itanium lays a derived class's
// own members out after the base's data, in the base's tail padding too, as one flat record does).
// What it does not take (a template, a class with other bases, a member it cannot read) is kept with
// the reason, never guessed.
//
// Like cppscan.ts it relies on the shape the tree's generator writes (one member per line, plain
// declarators), not on being a C++ parser. ffi.ts turns the records into LuaJIT declarations; the
// compiler checks every layout it emits (ffi-verify.ts).
//
// Reused elsewhere: readRecords(root) for the whole tree, scalarFields(db, name) for the flat list
// of a record's scalar members (anonymous members and nested records walked, arrays kept whole).

import * as fs from "node:fs";
import * as path from "node:path";
import { blank } from "./cppscan.ts";

/** A type as a member, typedef or array element names it. */
export type TypeRef = {
    tag: "" | "struct" | "union" | "enum" | "class";
    name: string;        // "uint32_t", "unsigned int", "D2UnitStrc", "NS::X" (as written, leading :: dropped)
    ptr: number;         // pointer depth (a reference counts as a pointer: the same storage)
    dims: number[];      // array dimensions, outermost first
    fnptr: boolean;      // a pointer to a function (the type is the result's; ptr counts the declarator's stars)
    template: boolean;   // the name has template arguments
    inline?: RecordDef;  // a record defined in place (`struct { ... } x;`)
};

export type Member =
    | { kind: "field"; name: string; type: TypeRef; bits?: number; line: number; conds?: string[]; vptr?: boolean }
    | { kind: "anon"; record: RecordDef; line: number; conds?: string[] };  // an anonymous struct/union member
// conds: the #if lines a member sits under beyond its record's (the layout differs by configuration;
// the compiler's dump says which members a target has).

export type RecordDef = {
    name: string;        // C++ name, unqualified ("" for an anonymous one)
    cname: string;       // the name in C: the tag, Outer_Inner for a nested one, the typedef name for `typedef struct { } X`
    cppName: string;     // the name the compiler knows it by, qualified ("NS::Outer::Inner")
    kind: "struct" | "union";
    namespace: string[];
    file: string;        // tree-relative
    files: string[];     // every header holding a copy of it (one guarded definition repeated)
    line: number;
    pack: number;        // the #pragma pack value in force where it is defined (0: none)
    packed: boolean;     // __attribute__((packed)) on it
    conditions: string[];
    members: Member[];
    skip?: string;       // why it cannot be declared to LuaJIT
    polymorphic?: boolean;  // it has a vtable (virtual functions of its own or a base's); members[0] is the __vptr
    bases?: { name: string; virtual: boolean; template: boolean }[];  // the classes it derives from, as written
    text: string;        // the members as read, normalised (to tell two definitions of one name apart)
    variants?: RecordDef[];  // definitions of the name under different #if conditions, this one first
};

export type TypedefDef = {
    name: string;
    namespace: string[];
    file: string;
    line: number;
    conditions: string[];
    type: TypeRef;   // for a function pointer or function type: fnptr, ptr the declarator's stars
};

export type EnumDef = {
    name: string;
    namespace: string[];
    file: string;
    line: number;
    conditions: string[];
    underlying: string;  // "" when not fixed
    values: Map<string, number | string>;  // a value it could not evaluate keeps its text
};

export type RecordDb = {
    records: Map<string, RecordDef>;     // by cname: the definition used (the first, when every copy agrees)
    typedefs: Map<string, TypedefDef>;   // by name (the first)
    allTypedefs: TypedefDef[];           // every typedef read, in order (a name may have one per configuration)
    enums: Map<string, EnumDef>;         // by name (the first)
    skipped: { name: string; file: string; line: number; reason: string }[];  // templates and other unread definitions
    headers: string[];                   // the headers read, tree-relative, sorted
};

// The directories the Windows and the modern Mac builds both leave off the include path, and
// TelnetD, D2VideoTest and Launcher, opt-in programs of their own that are no part of the game.
export const EXCLUDED_HEADERS = /^Source\/(D2OpenGL|MacSpecific|StormMac|D2Rave|D2Uni|D2Server|TelnetD|D2VideoTest|Launcher)\//;

// --- tokens ----------------------------------------------------------------------------------------------

type Tok = { t: string; line: number; conds: string[]; pack: number };

const PUNCT3 = ["...", "<<=", ">>=", "->*"];
const PUNCT2 = ["::", "->", "++", "--", "<<", ">>", "<=", ">=", "==", "!=", "&&", "||", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", ".*", "##"];

// The preprocessor conditions whose lines a definition keeps: not the generator's include guards and
// module gates.
export function keptCondition(c: string): boolean {
    return !/D2_DEFINED_|_H_?\b|_INCLUDED|#ifndef D2_|D2_MODULE_LIBRARIES|RECON_FPTD_/.test(c) && c !== "#if 1";
}

function negate(cond: string): string {
    if (cond.startsWith("#ifdef ")) return `#if !defined(${cond.slice(7).trim()})`;
    if (cond.startsWith("#ifndef ")) return `#if defined(${cond.slice(8).trim()})`;
    return `#if !(${cond.replace(/^#if\s*/, "")})`;
}

function tokenize(src: string): Tok[] {
    const text = blank(src);
    const toks: Tok[] = [];
    const conds: string[] = [];
    let condsSnap: string[] = [];
    const packs: number[] = [];
    let pack = 0;
    let line = 1;
    let i = 0;
    const n = text.length;
    let lineStart = true;
    const snap = () => {
        condsSnap = conds.filter(keptCondition);
    };
    while (i < n) {
        const c = text[i];
        if (c === "\n") {
            line++;
            i++;
            lineStart = true;
            continue;
        }
        if (c === " " || c === "\t" || c === "\r" || c === "\f" || c === "\v") {
            i++;
            continue;
        }
        if (lineStart && c === "#") {
            let end = i;
            while (end < n) {
                if (text[end] === "\n" && text[end - 1] !== "\\") break;
                end++;
            }
            const raw = text.slice(i, end);
            const directive = raw.replace(/\\\n/g, " ").trim();
            line += (raw.match(/\n/g) ?? []).length;
            i = end;
            const d = /^#\s*(\w+)\s*(.*)$/.exec(directive);
            if (d) {
                const [, kw, restRaw] = d;
                const rest = restRaw.trim();
                if (kw === "if" || kw === "ifdef" || kw === "ifndef") conds.push(kw === "if" ? `#if ${rest}` : `#${kw} ${rest}`);
                else if (kw === "elif") conds.push(`${negate(conds.pop() ?? "#if 1")} && (${rest})`);
                else if (kw === "else") conds.push(negate(conds.pop() ?? "#if 1"));
                else if (kw === "endif") conds.pop();
                else if (kw === "pragma") {
                    const p = /^pack\s*\(\s*(push)?\s*,?\s*(\d+)?\s*\)/.exec(rest) ?? /^pack\s*\(\s*(pop)\s*\)/.exec(rest);
                    if (p) {
                        if (p[1] === "push") {
                            packs.push(pack);
                            if (p[2]) pack = Number(p[2]);
                        } else if (p[1] === "pop") pack = packs.pop() ?? 0;
                        else pack = p[2] ? Number(p[2]) : 0;
                    }
                }
                if (kw === "if" || kw === "ifdef" || kw === "ifndef" || kw === "elif" || kw === "else" || kw === "endif") snap();
            }
            continue;
        }
        lineStart = false;
        if (/[A-Za-z_$]/.test(c)) {
            let j = i + 1;
            while (j < n && /[\w$]/.test(text[j])) j++;
            toks.push({ t: text.slice(i, j), line, conds: condsSnap, pack });
            i = j;
            continue;
        }
        if (/[0-9]/.test(c) || (c === "." && /[0-9]/.test(text[i + 1] ?? ""))) {
            let j = i + 1;
            while (j < n && /[\w.']/.test(text[j])) j++;
            toks.push({ t: text.slice(i, j), line, conds: condsSnap, pack });
            i = j;
            continue;
        }
        if (c === '"' || c === "'") {
            let j = i + 1;
            while (j < n && text[j] !== c) {
                if (text[j] === "\n") line++;
                j++;
            }
            toks.push({ t: c + c, line, conds: condsSnap, pack });
            i = j + 1;
            continue;
        }
        const three = text.slice(i, i + 3);
        const two = text.slice(i, i + 2);
        const p = PUNCT3.includes(three) ? three : PUNCT2.includes(two) ? two : c;
        toks.push({ t: p, line, conds: condsSnap, pack });
        i += p.length;
    }
    return toks;
}

// --- the parser ---------------------------------------------------------------------------------------------

const BUILTIN_WORDS = new Set(["unsigned", "signed", "short", "long", "int", "char", "float", "double", "bool", "void", "wchar_t",
    "char16_t", "char32_t", "__int8", "__int16", "__int32", "__int64", "_Bool"]);
const QUALIFIERS = new Set(["const", "volatile", "mutable", "register", "__restrict", "restrict", "typename", "constexpr", "inline",
    "extern", "__unaligned", "__ptr32", "__ptr64", "D2_PACKED_BEGIN", "D2_PACKED_END"]);
const CONVS = new Set(["__cdecl", "__stdcall", "__fastcall", "__thiscall", "WINAPI", "CALLBACK", "APIENTRY", "STDCALL", "__vectorcall", "PASCAL"]);

export class RecordError extends Error {}

type Ctx = { file: string; ns: string[]; outer: string[]; db: RecordDb; all: RecordDef[]; allTypedefs: TypedefDef[]; allEnums: EnumDef[] };

class Parser {
    i = 0;
    readonly toks: Tok[];
    readonly ctx: Ctx;
    constructor(toks: Tok[], ctx: Ctx) {
        this.toks = toks;
        this.ctx = ctx;
    }

    peek(k = 0): string {
        return this.toks[this.i + k]?.t ?? "";
    }
    tok(): Tok {
        return this.toks[this.i] ?? { t: "", line: 0, conds: [], pack: 0 };
    }
    next(): string {
        return this.toks[this.i++]?.t ?? "";
    }
    eof(): boolean {
        return this.i >= this.toks.length;
    }
    expect(t: string): void {
        if (this.peek() !== t) throw new RecordError(`${this.ctx.file}:${this.tok().line}: expected '${t}', got '${this.peek()}'`);
        this.i++;
    }

    // Skip a balanced group starting at the current open token.
    skipGroup(): void {
        const open = this.peek();
        const close = open === "(" ? ")" : open === "[" ? "]" : open === "{" ? "}" : ">";
        let depth = 0;
        while (!this.eof()) {
            const t = this.next();
            if (t === open) depth++;
            else if (t === close) {
                depth--;
                if (depth === 0) return;
            }
        }
    }

    // Skip `<...>` of a template, counting nested angle brackets (>> closes two).
    skipAngles(): void {
        let depth = 0;
        while (!this.eof()) {
            const t = this.next();
            if (t === "<") depth++;
            else if (t === ">") depth--;
            else if (t === ">>") depth -= 2;
            else if (t === "(" || t === "[" || t === "{") {
                this.i--;
                this.skipGroup();
            }
            if (depth <= 0) return;
        }
    }

    // Skip one statement at the current scope: to a ';' at depth 0, or a brace block that ends a
    // function definition.
    skipStatement(): void {
        let sawParen = false;
        while (!this.eof()) {
            const t = this.peek();
            if (t === ";") {
                this.i++;
                return;
            }
            if (t === "}") return;  // the scope's end: the caller consumes it
            if (t === "(" || t === "[") {
                if (t === "(") sawParen = true;
                this.skipGroup();
                continue;
            }
            if (t === "{") {
                const prev = this.toks[this.i - 1]?.t ?? "";
                this.skipGroup();
                if (this.peek() === ";") {
                    this.i++;
                    return;
                }
                if (prev === "=" || prev === "," || prev === "return") continue;
                if (sawParen) return;
                continue;
            }
            this.i++;
        }
    }

    parseScope(untilBrace: boolean): void {
        while (!this.eof()) {
            const t = this.peek();
            if (t === "}") {
                if (untilBrace) {
                    this.i++;
                    return;
                }
                this.i++;
                continue;
            }
            if (t === ";") {
                this.i++;
                continue;
            }
            if (t === "namespace") {
                this.i++;
                const names: string[] = [];
                while (/^\w+$/.test(this.peek()) || this.peek() === "::") {
                    const w = this.next();
                    if (w !== "::") names.push(w);
                }
                if (this.peek() === "=") {
                    this.skipStatement();
                    continue;
                }
                if (this.peek() !== "{") {
                    this.skipStatement();
                    continue;
                }
                this.i++;
                const saved = this.ctx.ns;
                this.ctx.ns = [...saved, ...names];
                this.parseScope(true);
                this.ctx.ns = saved;
                continue;
            }
            if (t === "extern" && this.peek(1) === '""') {
                this.i += 2;
                if (this.peek() === "{") {
                    this.i++;
                    this.parseScope(true);
                }
                continue;
            }
            if (t === "template") {
                this.i++;
                if (this.peek() === "<") this.skipAngles();
                const start = this.tok();
                const kw = this.peek();
                if (kw === "struct" || kw === "class" || kw === "union") {
                    const name = /^\w+$/.test(this.peek(1)) ? this.peek(1) : "?";
                    // a definition (a body follows before the ';')
                    let k = this.i;
                    let isDef = false;
                    while (k < this.toks.length && this.toks[k].t !== ";") {
                        if (this.toks[k].t === "{") {
                            isDef = true;
                            break;
                        }
                        k++;
                    }
                    if (isDef) this.ctx.db.skipped.push({ name, file: this.ctx.file, line: start.line, reason: "a template" });
                }
                this.skipStatement();
                continue;
            }
            if (t === "typedef") {
                this.parseTypedef();
                continue;
            }
            if (t === "using") {
                this.parseUsing();
                continue;
            }
            if (t === "static_assert" || t === "WIN32POSIX_SIZE") {
                this.skipStatement();
                continue;
            }
            if (t === "struct" || t === "class" || t === "union" || t === "enum" || ((t === "D2_PACKED_BEGIN" || t === "D2_PACKED_END") && /^(struct|class|union)$/.test(this.peek(1)))) {
                if (t === "D2_PACKED_BEGIN" || t === "D2_PACKED_END") this.i++;
                const save = this.i;
                if (this.tryRecordOrEnumDeclaration()) continue;
                this.i = save;
                this.skipStatement();
                continue;
            }
            if (t === "D2_PACKED_BEGIN" || t === "D2_PACKED_END") {
                this.i++;
                continue;
            }
            this.skipStatement();
        }
    }

    // `using X = T;` as a typedef; `using namespace` and using-declarations skipped.
    parseUsing(): void {
        const start = this.tok();
        this.i++;
        if (/^\w+$/.test(this.peek()) && this.peek(1) === "=") {
            const name = this.next();
            this.i++;
            const declTokens: string[] = [];
            while (!this.eof() && this.peek() !== ";") {
                if (this.peek() === "(" || this.peek() === "<") {
                    // a function type or a template: not a layout
                    this.skipStatement();
                    return;
                }
                declTokens.push(this.next());
            }
            this.i++;
            const spec = this.typeSpec(declTokens);
            if (!spec) return;
            const ptr = spec.rest.filter((x) => x === "*" || x === "&").length;
            const td: TypedefDef = { name, namespace: [...this.ctx.ns], file: this.ctx.file, line: start.line, conditions: start.conds,
                type: { ...spec.type, ptr } };
            this.ctx.allTypedefs.push(td);
            return;
        }
        this.skipStatement();
    }

    // At 'struct'/'class'/'union'/'enum': a definition (with declarators or not), else nothing (false).
    tryRecordOrEnumDeclaration(): boolean {
        const start = this.tok();
        const kw = this.next();
        if (kw === "enum") {
            const e = this.parseEnumHead(start);
            if (!e) return false;
            if (this.peek() === ";") this.i++;
            else this.skipStatement();
            return true;
        }
        const head = this.recordHead();
        if (!head || this.peek() !== "{") return false;
        const rec = this.parseRecordBody(kw === "union" ? "union" : "struct", head.name, head, start);
        // declarators of a variable of the type: not our business
        if (this.peek() === ";") this.i++;
        else this.skipStatement();
        void rec;
        return true;
    }

    // After struct/class/union: attributes, the name, `final`, bases. Stops at '{' (or returns null).
    recordHead(): { name: string; packed: boolean; bases: boolean; qualified: boolean; baseList: { name: string; virtual: boolean; template: boolean }[] } | null {
        let packed = false;
        let name = "";
        let bases = false;
        const baseList: { name: string; virtual: boolean; template: boolean }[] = [];
        let qualified = false;
        for (;;) {
            const t = this.peek();
            if (t === "__attribute__") {
                this.i++;
                const s = this.i;
                this.skipGroup();
                if (this.toks.slice(s, this.i).some((x) => x.t === "packed" || x.t === "__packed__")) packed = true;
                continue;
            }
            if (t === "__declspec" || t === "alignas") {
                this.i++;
                this.skipGroup();
                continue;
            }
            if (t === "[" && this.peek(1) === "[") {
                this.skipGroup();
                continue;
            }
            if (QUALIFIERS.has(t)) {
                this.i++;
                continue;
            }
            break;
        }
        if (/^\w+$/.test(this.peek()) && this.peek() !== "final") {
            name = this.next();
            while (this.peek() === "::" && /^\w+$/.test(this.peek(1))) {
                qualified = true;
                this.i++;
                name = this.next();
            }
            if (this.peek() === "<") return null;  // a specialisation
        }
        if (this.peek() === "final") this.i++;
        if (this.peek() === ":") {
            bases = true;
            this.i++;
            let cur = { name: "", virtual: false, template: false };
            while (!this.eof() && this.peek() !== "{" && this.peek() !== ";") {
                const t = this.peek();
                if (t === "<") {
                    cur.template = true;
                    this.skipAngles();
                    continue;
                }
                this.i++;
                if (t === ",") {
                    baseList.push(cur);
                    cur = { name: "", virtual: false, template: false };
                } else if (t === "virtual") cur.virtual = true;
                else if (t !== "public" && t !== "private" && t !== "protected") cur.name += t;
            }
            baseList.push(cur);
        }
        if (this.peek() === "__attribute__") {
            this.i++;
            const s = this.i;
            this.skipGroup();
            if (this.toks.slice(s, this.i).some((x) => x.t === "packed" || x.t === "__packed__")) packed = true;
        }
        return { name, packed, bases, qualified, baseList };
    }

    // At '{' of a record. Parses the body and the closing '}' and attributes after it; leaves the
    // declarators.
    parseRecordBody(kind: "struct" | "union", name: string, head: { packed: boolean; bases: boolean; qualified: boolean; baseList?: RecordDef["bases"] }, start: Tok,
        nestedIn?: RecordDef, typedefName?: string): RecordDef {
        const outer = nestedIn ? [...this.ctx.outer] : [];
        const cname = nestedIn ? (name ? `${nestedIn.cname}_${name}` : "") : (name || typedefName || "");
        const cppBase = [...this.ctx.ns, ...outer];
        const rec: RecordDef = {
            name, cname, cppName: [...cppBase, name || typedefName || ""].filter(Boolean).join("::"),
            kind, namespace: [...this.ctx.ns], file: this.ctx.file, files: [this.ctx.file], line: start.line,
            pack: start.pack, packed: head.packed, conditions: start.conds, members: [], text: "",
        };
        if (head.bases) {
            rec.skip = "it has base classes";
            rec.bases = head.baseList;
        }
        if (head.qualified) rec.skip = "it is defined out of its enclosing class";
        this.expect("{");
        const savedOuter = this.ctx.outer;
        this.ctx.outer = [...outer, name || typedefName || ""];
        while (!this.eof() && this.peek() !== "}") {
            const s = this.i;
            this.parseMember(rec);
            if (this.i === s) this.i++;  // never stall
        }
        this.ctx.outer = savedOuter;
        if (rec.polymorphic) {
            // the vtable pointer first; a class with nothing else is left out, as an interface has no data to read
            if (!rec.members.length) rec.skip ??= "it has virtual functions";
            else if (!head.bases) rec.members.unshift(vptrMember(start.line));
        }
        this.expect("}");
        while (this.peek() === "__attribute__") {
            this.i++;
            const s = this.i;
            this.skipGroup();
            if (this.toks.slice(s, this.i).some((x) => x.t === "packed" || x.t === "__packed__")) rec.packed = true;
        }
        rec.text = membersText(rec);
        if (name || typedefName) this.ctx.all.push(rec);
        return rec;
    }

    // One member declaration of a record body.
    parseMember(rec: RecordDef): void {
        const start = this.tok();
        const t = this.peek();
        if ((t === "public" || t === "private" || t === "protected") && this.peek(1) === ":") {
            this.i += 2;
            return;
        }
        if (t === ";") {
            this.i++;
            return;
        }
        if (t === "D2_PACKED_BEGIN" || t === "D2_PACKED_END") {
            this.i++;
            return;
        }
        const before = rec.members.length;
        this.parseMemberAt(rec, start);
        if (start.conds !== rec.conditions && !sameConds(start.conds, rec.conditions)) {
            const extra = start.conds.slice(commonPrefix(start.conds, rec.conditions));
            if (start.conds.length < rec.conditions.length || !extra.length) rec.skip ??= "its members sit under other #if lines than it";
            for (let m = before; m < rec.members.length; m++) rec.members[m].conds = extra;
        }
    }

    parseMemberAt(rec: RecordDef, start: Tok): void {
        const t = this.peek();
        if (t === "static_assert" || t === "friend" || t === "using" || t === "typedef" || t === "static" || t === "template"
            || t === "explicit" || t === "operator" || t === "~") {
            if (t === "template") {
                this.i++;
                if (this.peek() === "<") this.skipAngles();
            }
            this.skipMemberStatement();
            return;
        }
        if (t === "virtual") {
            rec.polymorphic = true;
            this.skipMemberStatement();
            return;
        }
        if (t === "enum") {
            const s = this.i;
            this.i++;
            const e = this.parseEnumHead(start, true);
            if (e && this.peek() === ";") {
                this.i++;
                return;
            }
            if (e) {
                // `enum E { } x;` - a field of the enum's type
                const ref: TypeRef = { tag: "enum", name: e.name || "int", ptr: 0, dims: [], fnptr: false, template: false };
                this.declarators(rec, ref, start);
                return;
            }
            this.i = s;
        }
        if ((t === "struct" || t === "union" || t === "class") && this.isNestedDefinition()) {
            const kw = this.next();
            const head = this.recordHead()!;
            const nested = this.parseRecordBody(kw === "union" ? "union" : "struct", head.name, head, start, rec);
            if (this.peek() === ";") {
                this.i++;
                if (!head.name) rec.members.push({ kind: "anon", record: nested, line: start.line });
                return;
            }
            const ref: TypeRef = { tag: nested.kind, name: nested.cname, ptr: 0, dims: [], fnptr: false, template: false };
            if (!head.name) ref.inline = nested;
            this.declarators(rec, ref, start);
            return;
        }
        // A data member, a method, a constructor: read to ';' or a body.
        const s = this.i;
        let hasParen = false;
        let k = this.i;
        let depth = 0;
        while (k < this.toks.length) {
            const x = this.toks[k].t;
            if (x === "(" || x === "[") depth++;
            else if (x === ")" || x === "]") depth--;
            else if (depth === 0 && (x === ";" || x === "{" || x === "}")) break;
            if (x === "(" && depth === 1) hasParen = true;
            if (x === "operator") hasParen = true;
            k++;
        }
        const end = this.toks[k]?.t;
        if (hasParen && !this.isFunctionPointer(s, k)) {
            // a method, constructor or operator: skip it with its body (one that overrides is virtual)
            if (this.toks.slice(s, k).some((x) => x.t === "override" || x.t === "final")) rec.polymorphic = true;
            this.i = k;
            if (end === "{") {
                this.skipGroup();
                if (this.peek() === ";") this.i++;
            } else if (end === ";") this.i++;
            return;
        }
        if (end === "{") {
            // a default member initialiser in braces: `int x{0};`
            rec.skip ??= `member '${this.toks.slice(s, k).map((x) => x.t).join(" ")}' has a brace initialiser`;
            this.i = k;
            this.skipGroup();
            if (this.peek() === ";") this.i++;
            return;
        }
        const tokens = this.toks.slice(s, k).map((x) => x.t);
        this.i = end === ";" ? k + 1 : k;
        const spec = this.typeSpec(tokens);
        if (!spec) {
            rec.skip ??= `member '${tokens.join(" ")}' could not be read`;
            return;
        }
        for (const d of splitTop(spec.rest, ",")) {
            const f = this.declarator(spec.type, d);
            if (!f) {
                rec.skip ??= `member '${tokens.join(" ")}' could not be read`;
                continue;
            }
            if (f.type.template) rec.skip ??= `member ${f.name} has a template type (${f.type.name})`;
            rec.members.push({ kind: "field", name: f.name, type: f.type, bits: f.bits, line: start.line });
        }
    }

    skipMemberStatement(): void {
        while (!this.eof()) {
            const t = this.peek();
            if (t === ";") {
                this.i++;
                return;
            }
            if (t === "}") return;
            if (t === "(" || t === "[") {
                this.skipGroup();
                continue;
            }
            if (t === "{") {
                this.skipGroup();
                if (this.peek() === ";") this.i++;
                return;
            }
            this.i++;
        }
    }

    isNestedDefinition(): boolean {
        // struct [attrs] [Name] [: bases] {
        let k = this.i + 1;
        while (k < this.toks.length) {
            const t = this.toks[k].t;
            if (t === "{") return true;
            if (t === ";" || t === "(" || t === "*" || t === "&" || t === "," || t === "}" || t === "=") return false;
            k++;
        }
        return false;
    }

    // `ret (conv *name)(args)` between s and e.
    isFunctionPointer(s: number, e: number): boolean {
        const ts = this.toks.slice(s, e).map((x) => x.t);
        const open = ts.indexOf("(");
        if (open < 0) return false;
        let k = open + 1;
        while (CONVS.has(ts[k]) || ts[k] === "__attribute__") k++;
        return ts[k] === "*" || (ts[k] === "&" && false);
    }

    // The declarators of `rec`'s member after a type was read (an enum or a record defined in place).
    declarators(rec: RecordDef, base: TypeRef, start: Tok): void {
        const s = this.i;
        while (!this.eof() && this.peek() !== ";" && this.peek() !== "}") this.i++;
        const tokens = this.toks.slice(s, this.i).map((x) => x.t);
        if (this.peek() === ";") this.i++;
        for (const d of splitTop(tokens, ",")) {
            const f = this.declarator(base, d);
            if (!f) {
                rec.skip ??= `member '${tokens.join(" ")}' could not be read`;
                continue;
            }
            rec.members.push({ kind: "field", name: f.name, type: f.type, bits: f.bits, line: start.line });
        }
    }

    // The type specifier of a declaration's tokens: the type and the tokens of the declarators after it.
    typeSpec(tokens: string[]): { type: TypeRef; rest: string[] } | null {
        let k = 0;
        let tag: TypeRef["tag"] = "";
        const words: string[] = [];
        let name = "";
        let template = false;
        while (k < tokens.length) {
            const t = tokens[k];
            if (QUALIFIERS.has(t) || t === "__attribute__" && false) {
                k++;
                continue;
            }
            if (t === "__attribute__" || t === "__declspec" || t === "alignas") {
                // skip its parenthesised group
                k++;
                let depth = 0;
                while (k < tokens.length) {
                    if (tokens[k] === "(") depth++;
                    else if (tokens[k] === ")") {
                        depth--;
                        if (depth === 0) {
                            k++;
                            break;
                        }
                    }
                    k++;
                }
                continue;
            }
            if (t === "struct" || t === "union" || t === "enum" || t === "class") {
                tag = t;
                k++;
                continue;
            }
            if (BUILTIN_WORDS.has(t)) {
                if (name) break;
                words.push(t);
                k++;
                continue;
            }
            if (t === "::" || /^\w+$/.test(t)) {
                if (words.length || (name && t !== "::" && tokens[k - 1] !== "::")) break;
                // a (qualified) name
                if (t === "::") {
                    k++;
                    continue;
                }
                name = name && tokens[k - 1] === "::" ? `${name}::${t}` : t;
                k++;
                if (tokens[k] === "<") {
                    template = true;
                    let depth = 0;
                    while (k < tokens.length) {
                        if (tokens[k] === "<") depth++;
                        else if (tokens[k] === ">") depth--;
                        else if (tokens[k] === ">>") depth -= 2;
                        k++;
                        if (depth <= 0) break;
                    }
                    name += "<>";
                }
                continue;
            }
            break;
        }
        if (!words.length && !name) return null;
        let typeName = name;
        if (words.length) typeName = normBuiltin(words);
        return { type: { tag, name: typeName, ptr: 0, dims: [], fnptr: false, template }, rest: tokens.slice(k) };
    }

    // One declarator over a base type: `* * name [4][2] : 3 = init`, `(conv *name)(args)`, `&name`.
    declarator(base: TypeRef, d: string[]): { name: string; type: TypeRef; bits?: number } | null {
        let k = 0;
        let ptr = base.ptr;
        const skipQual = () => {
            while (k < d.length && (QUALIFIERS.has(d[k]) || CONVS.has(d[k]))) k++;
        };
        skipQual();
        while (k < d.length && (d[k] === "*" || d[k] === "&" || d[k] === "&&")) {
            ptr++;
            k++;
            skipQual();
        }
        if (d[k] === "(") {
            // a function pointer: ( conv * name [dims] ) ( args )
            k++;
            skipQual();
            if (d[k] === "__attribute__") return null;
            let stars = 0;
            while (d[k] === "*") {
                stars++;
                k++;
                skipQual();
            }
            if (!stars || !/^\w+$/.test(d[k] ?? "")) return null;
            const name = d[k++];
            const dims: number[] = [];
            while (d[k] === "[") {
                const close = d.indexOf("]", k);
                const v = evalConst(d.slice(k + 1, close));
                if (v === undefined) return null;
                dims.push(v);
                k = close + 1;
            }
            if (d[k] !== ")") return null;
            return { name, type: { ...base, ptr: stars, dims, fnptr: true } };
        }
        if (!/^\w+$/.test(d[k] ?? "")) {
            // an unnamed bitfield: `int : 3`
            if (d[k] === ":") {
                const v = evalConst(d.slice(k + 1));
                if (v === undefined) return null;
                return { name: "", type: { ...base, ptr }, bits: v };
            }
            return null;
        }
        const name = d[k++];
        const dims: number[] = [];
        while (d[k] === "[") {
            let depth = 0;
            let close = k;
            for (; close < d.length; close++) {
                if (d[close] === "[") depth++;
                else if (d[close] === "]" && --depth === 0) break;
            }
            const v = evalConst(d.slice(k + 1, close));
            if (v === undefined) return null;
            dims.push(v);
            k = close + 1;
        }
        let bits: number | undefined;
        if (d[k] === ":") {
            const eq = d.indexOf("=", k);
            bits = evalConst(d.slice(k + 1, eq < 0 ? d.length : eq));
            if (bits === undefined) return null;
            k = eq < 0 ? d.length : eq;
        }
        if (k < d.length && d[k] !== "=") return null;
        return { name, type: { ...base, ptr, dims }, bits };
    }

    parseTypedef(): void {
        const start = this.tok();
        this.i++;
        // typedef struct [attrs] [Name] { ... } declarators;
        const kw = this.peek();
        if ((kw === "struct" || kw === "union" || kw === "class") && this.isNestedDefinition()) {
            this.i++;
            const head = this.recordHead();
            if (!head) {
                this.skipStatement();
                return;
            }
            // the typedef name: the first plain declarator after the body
            let k = this.i;
            let depth = 0;
            for (; k < this.toks.length; k++) {
                const t = this.toks[k].t;
                if (t === "{") depth++;
                else if (t === "}" && --depth === 0) break;
            }
            let td = "";
            for (let j = k + 1; j < this.toks.length && this.toks[j].t !== ";"; j++) {
                const t = this.toks[j].t;
                if (/^\w+$/.test(t) && !QUALIFIERS.has(t) && t !== "__attribute__" && this.toks[j - 1].t !== "*") {
                    td = t;
                    break;
                }
            }
            const rec = this.parseRecordBody(kw === "union" ? "union" : "struct", head.name, head, start, undefined, head.name ? undefined : td);
            const base: TypeRef = { tag: rec.kind, name: rec.cname, ptr: 0, dims: [], fnptr: false, template: false };
            this.typedefDeclarators(base, start);
            return;
        }
        if (kw === "enum" && this.isNestedDefinition()) {
            this.i++;
            const e = this.parseEnumHead(start);
            const base: TypeRef = { tag: "enum", name: e?.name ?? "int", ptr: 0, dims: [], fnptr: false, template: false };
            this.typedefDeclarators(base, start, e);
            return;
        }
        const s = this.i;
        while (!this.eof() && this.peek() !== ";") {
            if (this.peek() === "{") {
                this.skipStatement();
                return;
            }
            this.i++;
        }
        const tokens = this.toks.slice(s, this.i).map((x) => x.t);
        this.i++;
        const spec = this.typeSpec(tokens);
        if (!spec) return;
        for (const d of splitTop(spec.rest, ",")) {
            const f = this.declarator(spec.type, d);
            if (!f) {
                // a function type (`typedef int F(int);`): a typedef of no layout of its own
                const fn = d.find((x) => /^\w+$/.test(x) && !QUALIFIERS.has(x) && !CONVS.has(x));
                if (fn && d.includes("(")) {
                    this.ctx.allTypedefs.push({ name: fn, namespace: [...this.ctx.ns], file: this.ctx.file, line: start.line, conditions: start.conds,
                        type: { tag: "", name: "void", ptr: 0, dims: [], fnptr: true, template: false } });
                }
                continue;
            }
            this.ctx.allTypedefs.push({ name: f.name, namespace: [...this.ctx.ns], file: this.ctx.file, line: start.line, conditions: start.conds, type: f.type });
        }
    }

    typedefDeclarators(base: TypeRef, start: Tok, e?: EnumDef | null): void {
        const s = this.i;
        while (!this.eof() && this.peek() !== ";") this.i++;
        const tokens = this.toks.slice(s, this.i).map((x) => x.t);
        this.i++;
        for (const d of splitTop(tokens.filter((t) => !QUALIFIERS.has(t)), ",")) {
            if (!d.length) continue;
            const f = this.declarator(base, d);
            if (!f) continue;
            if (e && !e.name && f.type.ptr === 0) {
                e.name = f.name;
                f.type.name = f.name;
                this.ctx.allEnums.push(e);
                continue;
            }
            if (f.type.ptr === 0 && !f.type.dims.length && f.type.name === f.name) continue;  // typedef struct X { } X;
            this.ctx.allTypedefs.push({ name: f.name, namespace: [...this.ctx.ns], file: this.ctx.file, line: start.line, conditions: start.conds, type: f.type });
        }
    }

    // After 'enum': [class|struct] [Name] [: type] [{ values }]. Returns the enum (name may be "").
    parseEnumHead(start: Tok, nested = false): EnumDef | null {
        if (this.peek() === "class" || this.peek() === "struct") this.i++;
        let name = "";
        if (/^\w+$/.test(this.peek())) name = this.next();
        let underlying = "";
        if (this.peek() === ":") {
            this.i++;
            const u: string[] = [];
            while (!this.eof() && this.peek() !== "{" && this.peek() !== ";") u.push(this.next());
            underlying = u.join(" ");
        }
        if (this.peek() !== "{") {
            return this.peek() === ";" || /^\w+$/.test(this.peek()) || this.peek() === "*" ? { name, namespace: [...this.ctx.ns], file: this.ctx.file, line: start.line,
                conditions: start.conds, underlying, values: new Map() } : null;
        }
        this.i++;
        const values = new Map<string, number | string>();
        let nextValue = 0;
        let nextKnown = true;
        while (!this.eof() && this.peek() !== "}") {
            const id = this.next();
            if (!/^\w+$/.test(id)) continue;
            let v: number | string | undefined;
            if (this.peek() === "=") {
                this.i++;
                const e: string[] = [];
                let depth = 0;
                while (!this.eof()) {
                    const t = this.peek();
                    if (depth === 0 && (t === "," || t === "}")) break;
                    if (t === "(") depth++;
                    if (t === ")") depth--;
                    e.push(this.next());
                }
                v = evalConst(e, values);
                if (v === undefined) v = e.join(" ");
            } else v = nextKnown ? nextValue : undefined;
            if (typeof v === "number") {
                nextValue = v + 1;
                nextKnown = true;
            } else nextKnown = false;
            values.set(id, v ?? "?");
            if (this.peek() === ",") this.i++;
        }
        this.expect("}");
        const e: EnumDef = { name, namespace: [...this.ctx.ns], file: this.ctx.file, line: start.line, conditions: start.conds, underlying, values };
        if (name && !nested) this.ctx.allEnums.push(e);
        else if (name) this.ctx.allEnums.push(e);
        return e;
    }
}

function commonPrefix(a: string[], b: string[]): number {
    let k = 0;
    while (k < a.length && k < b.length && a[k] === b[k]) k++;
    return k;
}

/** The members of a record as text: what two definitions of one name are compared by. */
export function membersText(r: RecordDef): string {
    const ty = (t: TypeRef): string => `${t.tag} ${t.name}${"*".repeat(t.ptr)}${t.dims.map((d) => `[${d}]`).join("")}${t.fnptr ? "(fn)" : ""}`
        + (t.inline ? `{${membersText(t.inline)}}` : "");
    return `${r.kind} pack${r.pack}${r.packed ? " packed" : ""} ` + r.members.map((m) => (m.conds?.length ? `#if ${m.conds.join(" && ")} ` : "")
        + (m.kind === "anon" ? `{${membersText(m.record)}}` : `${ty(m.type)} ${m.name}${m.bits !== undefined ? `:${m.bits}` : ""}`)).join("; ");
}

function sameConds(a: string[], b: string[]): boolean {
    return a.length === b.length && a.every((x, i) => x === b[i]);
}

function splitTop(tokens: string[], sep: string): string[][] {
    const out: string[][] = [];
    let cur: string[] = [];
    let depth = 0;
    for (const t of tokens) {
        if (t === "(" || t === "[" || t === "{" || t === "<") depth++;
        else if (t === ")" || t === "]" || t === "}" || t === ">") depth--;
        if (t === sep && depth === 0) {
            out.push(cur);
            cur = [];
        } else cur.push(t);
    }
    if (cur.length) out.push(cur);
    return out;
}

// "unsigned long int" -> "unsigned long"; the spellings LuaJIT and C share.
function normBuiltin(words: string[]): string {
    const w = words.filter((x) => x !== "signed" || words.length === 1 || words.includes("char"));
    const has = (x: string) => w.includes(x);
    const longs = w.filter((x) => x === "long").length;
    if (has("__int64")) return has("unsigned") ? "uint64_t" : "int64_t";
    if (has("__int32")) return has("unsigned") ? "uint32_t" : "int32_t";
    if (has("__int16")) return has("unsigned") ? "uint16_t" : "int16_t";
    if (has("__int8")) return has("unsigned") ? "uint8_t" : "int8_t";
    if (has("_Bool")) return "bool";
    for (const x of ["void", "bool", "float", "wchar_t", "char16_t", "char32_t"]) if (has(x)) return x;
    if (has("double")) return longs ? "long double" : "double";
    if (has("char")) return has("unsigned") ? "unsigned char" : words.includes("signed") ? "signed char" : "char";
    const u = has("unsigned") ? "unsigned " : "";
    if (has("short")) return `${u}short`;
    if (longs === 2) return `${u}long long`;
    if (longs === 1) return `${u}long`;
    return `${u}int`;
}

/** Evaluate an integer constant expression of tokens (numbers, + - * / % << >> | & ^ ~ parentheses, sizeof of a builtin, known enum values). */
export function evalConst(tokens: string[], known?: Map<string, number | string>): number | undefined {
    let k = 0;
    const SIZES: Record<string, number> = { char: 1, short: 2, int: 4, long: 4, float: 4, double: 8, uint8_t: 1, int8_t: 1, uint16_t: 2,
        int16_t: 2, uint32_t: 4, int32_t: 4, uint64_t: 8, int64_t: 8, BYTE: 1, WORD: 2, DWORD: 4 };
    const prim = (): number | undefined => {
        const t = tokens[k++];
        if (t === undefined) return undefined;
        if (t === "(") {
            // a cast to an integer type: (int) x
            if (/^(unsigned|signed|int|long|short|char|u?int\d+_t|BYTE|WORD|DWORD|size_t)$/.test(tokens[k] ?? "")) {
                let j = k;
                while (tokens[j] !== ")" && j < tokens.length) j++;
                if (tokens.slice(k, j).every((x) => /^(unsigned|signed|int|long|short|char|u?int\d+_t|BYTE|WORD|DWORD|size_t)$/.test(x))) {
                    k = j + 1;
                    return unary();
                }
            }
            const v = expr(0);
            if (tokens[k++] !== ")") return undefined;
            return v;
        }
        if (t === "-") {
            const v = unary();
            return v === undefined ? undefined : -v;
        }
        if (t === "+") return unary();
        if (t === "~") {
            const v = unary();
            return v === undefined ? undefined : ~v;
        }
        if (t === "!") {
            const v = unary();
            return v === undefined ? undefined : v ? 0 : 1;
        }
        if (t === "sizeof") {
            if (tokens[k] !== "(") return undefined;
            let j = k + 1;
            const ws: string[] = [];
            while (tokens[j] !== ")" && j < tokens.length) ws.push(tokens[j++]);
            k = j + 1;
            if (ws.length === 1 && SIZES[ws[0]] !== undefined) return SIZES[ws[0]];
            return undefined;
        }
        if (/^[0-9]/.test(t)) {
            const s = t.replace(/'/g, "").replace(/[uUlL]+$/, "");
            if (/^0[xX]/.test(s)) return Number.parseInt(s.slice(2), 16);
            if (/^0[bB]/.test(s)) return Number.parseInt(s.slice(2), 2);
            if (/^0[0-7]+$/.test(s)) return Number.parseInt(s.slice(1), 8);
            if (/^[0-9]+$/.test(s)) return Number(s);
            return undefined;
        }
        if (known && known.has(t)) {
            const v = known.get(t);
            return typeof v === "number" ? v : undefined;
        }
        return undefined;
    };
    const unary = (): number | undefined => prim();
    const PREC: Record<string, number> = { "|": 1, "^": 2, "&": 3, "<<": 5, ">>": 5, "+": 6, "-": 6, "*": 7, "/": 7, "%": 7 };
    const expr = (min: number): number | undefined => {
        let l = unary();
        for (;;) {
            const op = tokens[k];
            const p = PREC[op];
            if (p === undefined || p < min || l === undefined) return l;
            k++;
            const r = expr(p + 1);
            if (r === undefined) return undefined;
            switch (op) {
            case "|": l = Number(BigInt.asIntN(64, BigInt(l) | BigInt(r))); break;
            case "^": l = Number(BigInt.asIntN(64, BigInt(l) ^ BigInt(r))); break;
            case "&": l = Number(BigInt.asIntN(64, BigInt(l) & BigInt(r))); break;
            case "<<": l = Number(BigInt.asIntN(64, BigInt(l) << BigInt(r))); break;
            case ">>": l = Number(BigInt(l) >> BigInt(r)); break;
            case "+": l = l + r; break;
            case "-": l = l - r; break;
            case "*": l = l * r; break;
            case "/": if (!r) return undefined; l = Math.trunc(l / r); break;
            case "%": if (!r) return undefined; l = l % r; break;
            }
        }
    };
    const v = expr(0);
    return k === tokens.length ? v : undefined;
}

// --- the tree ------------------------------------------------------------------------------------------

function walk(dir: string, root: string, out: string[]): void {
    for (const e of fs.readdirSync(path.join(root, dir), { withFileTypes: true })) {
        const rel = path.posix.join(dir, e.name);
        if (e.isDirectory()) walk(rel, root, out);
        else out.push(rel);
    }
}

/** The headers the records are read from: every Source header both builds put on the include path. */
export function treeHeaders(root: string): string[] {
    const files: string[] = [];
    walk("Source", root, files);
    return files.filter((f) => f.endsWith(".h") && !EXCLUDED_HEADERS.test(f)).sort();
}

/** Parse one source text (a header) into the database. */
export function parseInto(db: RecordDb, file: string, src: string, all: RecordDef[], allTypedefs: TypedefDef[], allEnums: EnumDef[]): void {
    const ctx: Ctx = { file, ns: [], outer: [], db, all, allTypedefs, allEnums };
    const p = new Parser(tokenize(src), ctx);
    p.parseScope(false);
}

function emptyDb(): RecordDb {
    return { records: new Map(), typedefs: new Map(), allTypedefs: [], enums: new Map(), skipped: [], headers: [] };
}

/** Read the records, typedefs and enums of the given headers (tree-relative) under root. */
export function readRecordsOf(root: string, headers: string[]): RecordDb {
    const db = emptyDb();
    db.headers = headers;
    const all: RecordDef[] = [];
    const allTypedefs: TypedefDef[] = [];
    const allEnums: EnumDef[] = [];
    for (const h of headers) parseInto(db, h, fs.readFileSync(path.join(root, h), "utf8"), all, allTypedefs, allEnums);
    // One definition per name: the copies of a guarded definition agree, or the name is not declared.
    const byName = new Map<string, RecordDef[]>();
    for (const r of all) {
        if (!r.cname) continue;
        const a = byName.get(r.cname) ?? [];
        a.push(r);
        byName.set(r.cname, a);
    }
    for (const [name, defs] of [...byName].sort((a, b) => (a[0] < b[0] ? -1 : 1))) {
        const first = defs[0];
        const other = defs.find((d) => d.cppName !== first.cppName);
        if (other) {
            db.records.set(name, { ...first, skip: `the name is taken by ${first.cppName} (${first.file}) and ${other.cppName} (${other.file})` });
            continue;
        }
        // Copies that agree are one; copies that differ under other #if lines are variants (a target
        // compiles one of them); copies that differ under the same lines leave the name undeclared.
        const distinct: RecordDef[] = [];
        for (const d of defs) if (!distinct.some((x) => x.text === d.text && sameConds(x.conditions, d.conditions))) distinct.push(d);
        const texts = new Set(distinct.map((d) => d.text));
        if (texts.size === 1) {
            db.records.set(name, { ...first, files: [...new Set(defs.map((d) => d.file))] });
            continue;
        }
        const clash = distinct.find((d, i) => distinct.some((e, j) => j !== i && e.text !== d.text && sameConds(e.conditions, d.conditions)));
        if (clash) {
            const e = distinct.find((x) => x !== clash && x.text !== clash.text && sameConds(x.conditions, clash.conditions))!;
            db.records.set(name, { ...first, skip: `defined differently in ${clash.file}:${clash.line} and ${e.file}:${e.line}` });
            continue;
        }
        db.records.set(name, { ...distinct[0], variants: distinct });
    }
    resolveBases(db);
    // A header that defines a record's definition guard without defining the record claims the name:
    // the COM interface headers do so for the Vtbl structs their C++ classes replace. Where such a
    // header is included the record is never defined, so it is not declared at all.
    const definedIn = new Set(all.filter((r) => r.cname).map((r) => `${r.file}\t${r.cname}`));
    for (const h of headers) {
        const src = fs.readFileSync(path.join(root, h), "utf8");
        for (const m of src.matchAll(/^[ \t]*#[ \t]*define[ \t]+D2_DEFINED_(\w+)[ \t]*$/gm)) {
            const r = db.records.get(m[1]);
            if (r && !r.skip && !definedIn.has(`${h}\t${m[1]}`)) db.records.set(m[1], { ...r, skip: `${h} claims its definition guard and defines no such record` });
        }
    }
    db.allTypedefs = allTypedefs;
    for (const t of allTypedefs) if (!db.typedefs.has(t.name)) db.typedefs.set(t.name, t);
    for (const e of allEnums) if (e.name && !db.enums.has(e.name)) db.enums.set(e.name, e);
    return db;
}

function vptrMember(line: number): Member {
    return { kind: "field", name: "__vptr", type: { tag: "", name: "void", ptr: 1, dims: [], fnptr: false, template: false }, line, vptr: true };
}

// A polymorphic class with one base (not virtual, not a template) that is a polymorphic record of
// the tree: the base's members (its __vptr first) then its own, as the Itanium C++ ABI lays them out.
// A class whose base has no vtable keeps "it has base classes": the vtable pointer would come before
// the base, whose size (tail padding included) the flat record cannot hold.
function resolveBases(db: RecordDb): void {
    const done = new Set<RecordDef>();
    const resolve = (r: RecordDef, depth: number): void => {
        if (done.has(r) || depth > 16) return;
        done.add(r);
        const b = r.bases;
        if (!b || r.skip !== "it has base classes" || r.variants || b.length !== 1 || b[0].virtual || b[0].template) return;
        const base = db.records.get(lastName(b[0].name));
        if (!base || base === r) return;
        resolve(base, depth + 1);
        if (base.skip || base.variants || !base.polymorphic) return;
        const own = r.members.filter((m) => !(m.kind === "field" && m.vptr));
        db.records.set(r.cname, { ...r, skip: undefined, polymorphic: true, members: [...base.members, ...own],
            text: membersText({ ...r, members: [...base.members, ...own] }) });
    };
    for (const r of [...db.records.values()]) if (r.bases) resolve(db.records.get(r.cname)!, 0);
}

/** Read every record of the tree's headers. */
export function readRecords(root: string): RecordDb {
    return readRecordsOf(root, treeHeaders(root));
}

// --- views ----------------------------------------------------------------------------------------------

/** A scalar member of a record, with its path from the record ("a", "anonymous members walked", "x.y" for a nested record). */
export type ScalarField = { path: string; type: TypeRef; bits?: number };

/**
 * The scalar members of a record in declaration order: numbers, pointers and arrays of them, with
 * anonymous members and nested records (in place or by name) walked into. Undefined for a record
 * the database does not hold.
 */
export function scalarFields(db: RecordDb, name: string, depth = 0): ScalarField[] | undefined {
    const rec = db.records.get(name);
    if (!rec || depth > 16) return undefined;
    const out: ScalarField[] = [];
    const walkRec = (r: RecordDef, prefix: string, d: number): void => {
        for (const m of r.members) {
            if (m.kind === "anon") {
                walkRec(m.record, prefix, d);
                continue;
            }
            if (m.vptr) continue;
            const p = prefix + m.name;
            const t = m.type;
            if (t.ptr === 0 && !t.fnptr && t.inline) {
                if (t.dims.length) out.push({ path: p, type: t });
                else walkRec(t.inline, `${p}.`, d);
                continue;
            }
            const target = t.ptr === 0 && !t.fnptr && !t.dims.length ? resolveRecord(db, t) : undefined;
            if (target && d < 16) {
                walkRec(target, `${p}.`, d + 1);
                continue;
            }
            out.push({ path: p, type: t, bits: m.bits });
        }
    };
    walkRec(rec, "", depth);
    return out;
}

/** The record a type names by value, through typedefs, or undefined. */
export function resolveRecord(db: RecordDb, t: TypeRef, depth = 0): RecordDef | undefined {
    if (t.ptr || t.fnptr || depth > 12) return undefined;
    if (t.inline) return t.inline;
    const name = lastName(t.name);
    const r = db.records.get(name);
    if (r && t.tag !== "enum") return r;
    const td = db.typedefs.get(name);
    if (td && !t.tag && !td.type.dims.length) return resolveRecord(db, td.type, depth + 1);
    return undefined;
}

export function lastName(n: string): string {
    const parts = n.split("::");
    return parts[parts.length - 1];
}

// node src/records.ts [name...]: the counts, and the records named.
if (process.argv[1] && path.resolve(process.argv[1]) === path.resolve(import.meta.filename)) {
    const ROOT = path.resolve(import.meta.dirname, "../../../..");
    const db = readRecords(ROOT);
    const skippedRecords = [...db.records.values()].filter((r) => r.skip);
    console.log(`records: ${db.records.size} records (${skippedRecords.length} not declarable), ${db.typedefs.size} typedefs, ${db.enums.size} enums, `
        + `${db.skipped.length} templates and other definitions skipped, from ${db.headers.length} headers`);
    const reasons = new Map<string, number>();
    for (const r of skippedRecords) {
        const k = r.skip!.replace(/'.*'/, "'...'").replace(/\(.*\)/, "(...)").replace(/member \w+/, "member X").replace(/ in .*/, "").replace(/under .*/, "under #if");
        reasons.set(k, (reasons.get(k) ?? 0) + 1);
    }
    for (const [k, v] of [...reasons].sort((a, b) => b[1] - a[1])) console.log(`  ${v}  ${k}`);
    for (const n of process.argv.slice(2)) {
        if (n === "--skipped") {
            for (const r of skippedRecords) console.log(`  ${r.cname}: ${r.skip} (${r.file}:${r.line})`);
            continue;
        }
        console.log(JSON.stringify(db.records.get(n) ?? db.typedefs.get(n) ?? db.enums.get(n) ?? null, (k, v) => (v instanceof Map ? Object.fromEntries(v) : v), 2));
    }
}
