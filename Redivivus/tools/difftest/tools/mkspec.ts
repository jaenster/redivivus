// Build the per-function spec the difftest host runs.
//
// For each candidate 1.14d function it joins four sources on the 1.14d address:
//
//   d2fn snapshot   the Ghidra bundle (read-only cache, `d2fn show`): parameter
//                   storage, callees, globals, flags and the original asm
//   the tree        the header declaration (`// 1.14d: <addr>`): the convention and
//                   the types OUR build was compiled with, and the source map that
//                   names the function's namespace
//   nm              where the function and the globals sit in our exe
//   objdump         our function's asm, for its `ret N` and its data references
//
// The original's ABI comes from Ghidra's storage and is checked against the asm:
// the `ret N` must pop exactly the stack parameters, and a register the asm reads
// before writing must be a parameter. Ours comes from the header and is checked
// against our `ret N`. Anything that cannot be placed exactly is reported as
// untestable with the reason, never guessed.
//
//   node mkspec.ts --ours <d2-difftest.exe> --out <spec.txt> [--pick auto|<file>] [--n 50]
//
// Writes <spec.txt> for the host and <spec.txt>.tsv listing every candidate
// considered with its verdict.
//
// Text is matched the way the Python original matched it (str methods and `re` over
// Unicode text): `S` below is Python's whitespace, and `.` is spelled [^\n].
import { execFileSync } from 'node:child_process';
import { existsSync, readdirSync, readFileSync, renameSync, statSync, writeFileSync, openSync, closeSync } from 'node:fs';
import { homedir } from 'node:os';
import { dirname, join, relative, resolve } from 'node:path';

const HOME = homedir();
const TREE = resolve(dirname(new URL(import.meta.url).pathname), '..', '..', '..', '..');
const SNAP = (process.env.D2FN_SNAPSHOT ?? `${HOME}/.cache/d2fn-v2/snapshot`) + '/fn';
// The oracle's audit.tsv (with datamap.tsv beside it) is on the byte-match branch:
// --audit <byte-match checkout>/asm_matching/msvc8/evidence/audit.tsv, or D2_AUDIT_TSV.
const AUDIT = process.env.D2_AUDIT_TSV ?? `${TREE}/asm_matching/msvc8/evidence/audit.tsv`;
const NM = 'i686-w64-mingw32-nm';
const OBJDUMP = 'i686-w64-mingw32-objdump';

const GLOB_MAX = 0x8000; // must match host/difftest.c

// ------------------------------------------------------------------ Python's text semantics

/** Python's whitespace (str.isspace, and \s in a str pattern), as a class body. */
const S = '\\t\\n\\v\\f\\r \\x1c-\\x1f\\x85\\xa0\\u1680\\u2000-\\u200a\\u2028\\u2029\\u202f\\u205f\\u3000';
const re = (src: string, flags = '') => new RegExp(src.replace(/\\s/g, `[${S}]`).replace(/\\S/g, `[^${S}]`), flags);
const WS = re('\\s');
const isSpace = (ch: string) => ch.length > 0 && WS.test(ch);
const strip = (s: string) => s.replace(re('^\\s+|\\s+$', 'g'), '');
/** str.split() with no separator, at most maxsplit splits. */
function pySplit(s: string, maxsplit = -1): string[] {
    const out: string[] = [];
    let i = 0;
    while (i < s.length && isSpace(s[i])) i++;
    while (i < s.length) {
        if (maxsplit >= 0 && out.length === maxsplit) {
            out.push(s.slice(i));
            return out;
        }
        let j = i;
        while (j < s.length && !isSpace(s[j])) j++;
        out.push(s.slice(i, j));
        i = j;
        while (i < s.length && isSpace(s[i])) i++;
    }
    return out;
}
/** str.splitlines() */
const splitlines = (s: string) => {
    const parts = s.split(/\r\n|[\n\r\v\f\x1c\x1d\x1e\x85\u2028\u2029]/);
    if (parts.length && parts[parts.length - 1] === '') parts.pop();
    return parts;
};
/** Lines of a text file as `for line in open(path)` yields them, newlines kept. */
const fileLines = (path: string) => readFileSync(path, 'utf8').replace(/\r\n?/g, '\n').split(/(?<=\n)/).filter((l) => l !== '');
const rstripNl = (l: string) => l.replace(/\n+$/, '');

/** int(s, base): surrounding whitespace, a sign, a 0x prefix in base 16, underscores. */
function pyInt(s: string, base: 10 | 16): number {
    const body = base === 16 ? '(?:0[xX]_?)?([0-9a-fA-F]+(?:_[0-9a-fA-F]+)*)' : '([0-9]+(?:_[0-9]+)*)';
    const m = re(`^\\s*([+-]?)${body}\\s*$`).exec(s);
    if (!m) throw new Error(`invalid literal for int() with base ${base}: '${s}'`);
    const v = parseInt(m[2].replace(/_/g, ''), base);
    return m[1] === '-' ? -v : v;
}
const tryInt = (s: string, base: 10 | 16): number | null => {
    try {
        return pyInt(s, base);
    } catch {
        return null;
    }
};

/** Python's truth value of a JSON value. */
const truthy = (v: unknown): boolean => {
    if (v === undefined || v === null || v === false || v === 0 || v === '') return false;
    if (Array.isArray(v)) return v.length > 0;
    if (typeof v === 'object') return Object.keys(v as object).length > 0;
    return true;
};
/** str(v) */
function pystr(v: unknown): string {
    if (v === undefined || v === null) return 'None';
    if (v === true) return 'True';
    if (v === false) return 'False';
    if (typeof v === 'number') return Number.isInteger(v) ? String(v) : floatRepr(v);
    if (typeof v === 'string') return v;
    if (Array.isArray(v)) return '[' + v.map(pyrepr).join(', ') + ']';
    return '{' + Object.entries(v as object).map(([k, x]) => pyrepr(k) + ': ' + pyrepr(x)).join(', ') + '}';
}
function pyrepr(v: unknown): string {
    if (typeof v === 'string') return "'" + v.replace(/\\/g, '\\\\').replace(/'/g, "\\'") + "'";
    return pystr(v);
}
function floatRepr(x: number): string {
    if (!Number.isFinite(x)) return Number.isNaN(x) ? 'nan' : x > 0 ? 'inf' : '-inf';
    const [mant, e] = x.toExponential().split('e');
    const exp = Number(e);
    const neg = mant.startsWith('-');
    const digits = mant.replace('-', '').replace('.', '');
    let s: string;
    if (exp < -4 || exp >= 16) s = digits[0] + (digits.length > 1 ? '.' + digits.slice(1) : '') + 'e' + (exp < 0 ? '-' : '+') + String(Math.abs(exp)).padStart(2, '0');
    else if (exp < 0) s = '0.' + '0'.repeat(-exp - 1) + digits;
    else if (digits.length <= exp + 1) s = digits + '0'.repeat(exp + 1 - digits.length) + '.0';
    else s = digits.slice(0, exp + 1) + '.' + digits.slice(exp + 1);
    return (neg ? '-' : '') + s;
}
/** sorted() of strings or numbers. */
const cmp = (a: string | number, b: string | number) => (a < b ? -1 : a > b ? 1 : 0);
const sorted = <T extends string | number>(xs: Iterable<T>) => [...xs].sort(cmp);
/** os.path.splitext(p)[0] */
function splitextRoot(p: string): string {
    const sep = p.lastIndexOf('/');
    const dot = p.lastIndexOf('.');
    if (dot > sep) {
        for (let i = sep + 1; i < dot; i++) if (p[i] !== '.') return p.slice(0, dot);
    }
    return p;
}
type Bundle = Record<string, any>;
/** d.get(k, default) */
const pget = (d: Bundle, k: string, dflt: unknown) => (Object.prototype.hasOwnProperty.call(d, k) ? d[k] : dflt);
const hex8 = (v: number) => (v >>> 0).toString(16).padStart(8, '0');
const pyHex8 = (v: number) => (v < 0 ? '-' + (-v).toString(16).padStart(7, '0') : v.toString(16).padStart(8, '0'));

/** glob.glob(f'{tree}/**\/*{ext}', recursive=True): directories depth first in directory order,
 * hidden names skipped, symlinked directories followed. */
function globRecursive(tree: string, ext: string): string[] {
    const out: string[] = [];
    const list = (dir: string) => {
        try {
            return readdirSync(dir, { withFileTypes: true });
        } catch {
            return [];
        }
    };
    const isDir = (dir: string, e: { name: string; isDirectory(): boolean; isSymbolicLink(): boolean }) => {
        if (e.isDirectory()) return true;
        if (!e.isSymbolicLink()) return false;
        try {
            return statSync(join(dir, e.name)).isDirectory();
        } catch {
            return false;
        }
    };
    const dirs: string[] = [''];
    const walk = (rel: string) => {
        const abs = rel ? `${tree}/${rel}` : tree;
        for (const e of list(abs)) {
            if (e.name.startsWith('.') || !isDir(abs, e)) continue;
            const r = rel ? `${rel}/${e.name}` : e.name;
            dirs.push(r);
            walk(r);
        }
    };
    walk('');
    for (const rel of dirs) {
        const abs = rel ? `${tree}/${rel}` : tree;
        for (const e of list(abs)) {
            if (!e.name.startsWith('.') && e.name.endsWith(ext)) out.push(`${abs}/${e.name}`);
        }
    }
    return out;
}

// ------------------------------------------------------------------ types

function splitParams(s: string): string[] {
    const out: string[] = [];
    let depth = 0;
    let cur = '';
    for (const ch of s) {
        if ('(<['.includes(ch)) depth += 1;
        else if (')>]'.includes(ch)) depth -= 1;
        if (ch === ',' && depth === 0) {
            out.push(strip(cur));
            cur = '';
        } else cur += ch;
    }
    if (strip(cur)) out.push(strip(cur));
    return out.filter((p) => p !== 'void');
}

const ONE = new Set(['char', 'int8_t', 'uint8_t', 'byte', 'BYTE', 'bool', 'undefined1', 'uchar', 'unsigned char',
    'signed char', 'CHAR', 'UCHAR', 'BOOLEAN']);
const TWO = new Set(['short', 'int16_t', 'uint16_t', 'WORD', 'ushort', 'undefined2', 'unsigned short', 'wchar_t',
    'USHORT', 'SHORT']);
const EIGHT = new Set(['int64_t', 'uint64_t', 'longlong', 'ulonglong', '__int64', 'long long', 'unsigned long long',
    'undefined8', 'LONGLONG', 'ULONGLONG', 'QWORD', '__time64_t']);
const UNSIGNED = /\b(u|unsigned|uint\w*|DWORD|WORD|BYTE|UINT|ULONG|size_t|uchar|ushort|uint)\b/;
const QUALIFIERS = /\b(const|volatile|struct|enum|union|class)\b/g;

type Gen = [string, number] | [null, string];

/** (gen, size) for a C type string, or (null, reason). */
function classify(t0: string, structs: Set<string>): Gen {
    let t = t0.replace(QUALIFIERS, ' ');
    t = strip(t.replace(re('\\s+', 'g'), ' '));
    if (t.includes('(')) return ['ptr', 4]; // function pointer
    if (t.includes('*') || t.includes('&') || t.includes('[')) {
        const base = strip(t.replace(/\*/g, '').replace(/&/g, ''));
        if (['char', 'CHAR', 'uchar', 'unsigned char', 'int8_t', 'uint8_t', 'BYTE', 'byte'].includes(base) && t.split('*').length - 1 === 1) return ['str', 4];
        return ['ptr', 4];
    }
    if (t === 'float' || t === 'FLOAT') return ['f32', 4];
    if (t === 'double' || t === 'long double') return ['f64', 8];
    if (EIGHT.has(t)) return [null, `64-bit parameter ${t}`];
    if (t === 'bool') return ['bool', 1];
    if (ONE.has(t)) return [UNSIGNED.test(t) || ['byte', 'BYTE', 'undefined1'].includes(t) ? 'uint' : 'int', 1];
    if (TWO.has(t)) return [UNSIGNED.test(t) || ['undefined2', 'wchar_t'].includes(t) ? 'uint' : 'int', 2];
    if (structs.has(t)) return [null, `struct ${t} by value`];
    return [UNSIGNED.test(t) ? 'uint' : 'int', 4];
}

function retKind(t0: string, structs: Set<string>): [string | null, number] {
    let t = t0.replace(/\b(const|volatile|struct|enum|union|class|static|inline)\b/g, ' ');
    t = strip(t.replace(re('\\s+', 'g'), ' '));
    if (t === 'void') return ['v', 0];
    if (t.includes('*')) return ['p', 4];
    if (t === 'bool') return ['b', 1];
    if (t === 'float') return ['f', 4];
    if (t === 'double' || t === 'long double') return ['d', 8];
    if (EIGHT.has(t)) return ['q', 8];
    if (ONE.has(t)) return [UNSIGNED.test(t) || ['byte', 'BYTE'].includes(t) ? 'u' : 'i', 1];
    if (TWO.has(t)) return [UNSIGNED.test(t) ? 'u' : 'i', 2];
    if (structs.has(t)) return [null, 0];
    return ['i', 4];
}

// ------------------------------------------------------------------ the tree

const DECL = re('^\\s*(?:static\\s+|extern\\s+|inline\\s+)*([^\\n]+?)\\s*\\b(__fastcall|__stdcall|__thiscall|__cdecl)?\\s*' +
    '([A-Za-z_]\\w*)\\s*\\(([^\\n]*)\\)\\s*;\\s*//\\s*1\\.14d:\\s*([0-9a-f]{8})');
// The same declaration without the address comment, which the published tree leaves out;
// such a declaration is joined to its address through the .cpp.map entry's name.
const DECL_BARE = re('^(?:static\\s+|extern\\s+|inline\\s+)*([^\\n]+?)\\s*\\b(__fastcall|__stdcall|__thiscall|__cdecl)?\\s*' +
    '([A-Za-z_]\\w*)\\s*\\(([^\\n]*)\\)\\s*;\\s*(?://[^\\n]*)?$');
const STRUCT = re('\\b(?:struct|union|class)\\s+([A-Za-z_]\\w*)\\s*(?::[^{;]*)?\\{', 'g');
const TYPEDEF = re('typedef\\s+(?:struct|union)\\s+\\w*\\s*\\{[^}]*\\}\\s*(\\w+)', 'g');

type Decl = { ret: string; cc: string; name: string; params: string[]; header: string };

/** 1.14d addr -> header declaration, name -> declarations without an address, and the set of
 * struct names. */
function readTreeDecls(tree: string): [Map<string, Decl[]>, Map<string, Decl[]>, Set<string>] {
    const decls = new Map<string, Decl[]>();
    const byname = new Map<string, Decl[]>();
    const structs = new Set<string>();
    for (const path of globRecursive(tree, '.h')) {
        if (path.includes('/asm_matching/') || path.includes('/thirdparty/')) continue;
        let text: string;
        try {
            text = readFileSync(path, 'utf8').replace(/\r\n?/g, '\n');
        } catch {
            continue;
        }
        for (const m of text.matchAll(STRUCT)) structs.add(m[1]);
        for (const m of text.matchAll(TYPEDEF)) structs.add(m[1]);
        for (const line of splitlines(text)) {
            if (!line.includes('(') || isSpace(line.slice(0, 1)) || ['#', '//', 'return', 'typedef'].some((p) => line.startsWith(p))) continue;
            const m1 = line.includes('// 1.14d:') ? DECL.exec(line) : null;
            let ret: string, cc: string | undefined, name: string, params: string, addr: string | null;
            if (m1) {
                [, ret, cc, name, params, addr] = m1;
            } else {
                const m2 = DECL_BARE.exec(line);
                if (!m2) continue;
                [, ret, cc, name, params] = m2;
                addr = null;
            }
            const d: Decl = { ret: strip(ret), cc: (cc || '__cdecl').replace(/^_+|_+$/g, ''), name, params: splitParams(params), header: relative(resolve(tree), resolve(path)) };
            if (addr) {
                if (!decls.has(addr)) decls.set(addr, []);
                decls.get(addr)!.push(d);
            } else {
                if (!byname.has(name)) byname.set(name, []);
                byname.get(name)!.push(d);
            }
        }
    }
    return [decls, byname, structs];
}

/** The one declaration of `name`, preferring the header beside its .cpp. */
function declByName(byname: Map<string, Decl[]>, name: string, cpp: string): Decl[] {
    const ds = byname.get(name) ?? [];
    const beside = ds.filter((d) => splitextRoot(d.header) === splitextRoot(cpp));
    if (beside.length === 1) return beside;
    if (ds.length && new Set(ds.map((d) => JSON.stringify([d.ret, d.cc, d.params]))).size === 1) return ds.slice(0, 1);
    return ds;
}

type SrcMap = [unknown, string, string];

function readSourceMaps(tree: string): Map<string, SrcMap> {
    const fn = new Map<string, SrcMap>();
    for (const path of globRecursive(tree, '.cpp.map')) {
        if (path.includes('/asm_matching/')) continue;
        let doc: Record<string, unknown>;
        try {
            doc = JSON.parse(readFileSync(path, 'utf8'));
        } catch {
            continue;
        }
        for (const f of (doc.functions ?? []) as Record<string, unknown>[]) {
            if (truthy(f.address)) fn.set((f.address as string).toLowerCase(), [pget(f, 'namespace', ''), f.name as string, pget(doc, 'file', '') as string]);
        }
    }
    return fn;
}

// ------------------------------------------------------------------ our exe

function qualifiedName(sym0: string): string | null {
    let sym = sym0;
    if (sym.startsWith('@')) sym = sym.slice(1); // GCC's __fastcall decoration: @name@bytes
    if (sym.startsWith('__')) sym = sym.slice(1);
    if (!sym.startsWith('_ZN')) return null;
    let i = 3;
    const comps: string[] = [];
    while (i < sym.length) {
        while (i < sym.length && 'LK'.includes(sym[i])) i++;
        let j = i;
        while (j < sym.length && sym[j] >= '0' && sym[j] <= '9') j++;
        if (j === i) break;
        const n = Number(sym.slice(i, j));
        comps.push(sym.slice(j, j + n));
        i = j + n;
    }
    return comps.length ? comps.join('::') : null;
}

function collapse(q: string): string {
    const out: string[] = [];
    for (const part of q.split('::')) if (!out.length || out[out.length - 1] !== part) out.push(part);
    return out.join('::');
}

type Sym = [string, number, string]; // symbol, address, kind
type Addr = [number, string, string];

function push<K, V>(m: Map<K, V[]>, k: K, v: V) {
    if (!m.has(k)) m.set(k, []);
    m.get(k)!.push(v);
}

function readNm(exe: string): [Map<string, Sym[]>, Map<string, Sym[]>, Addr[]] {
    const out = execFileSync(NM, ['--defined-only', exe], { encoding: 'utf8', maxBuffer: 1 << 30 });
    const qual = new Map<string, Sym[]>();
    const plain = new Map<string, Sym[]>();
    const addrs: Addr[] = [];
    for (const line of splitlines(out)) {
        const bits = pySplit(line, 2);
        if (bits.length !== 3) continue;
        const va = tryInt(bits[0], 16);
        if (va === null) continue;
        const [, kind, sym] = bits;
        addrs.push([va, sym, kind]);
        const q = qualifiedName(sym);
        if (q) {
            push(qual, q, [sym, va, kind]);
            const c = collapse(q);
            if (c !== q) push(qual, c, [sym, va, kind]);
        } else if (sym.startsWith('_')) {
            push(plain, sym.slice(1).split('@')[0], [sym, va, kind]);
        }
    }
    addrs.sort((a, b) => cmp(a[0], b[0]) || cmp(a[1], b[1]) || cmp(a[2], b[2]));
    return [qual, plain, addrs];
}

function bisectLeft(xs: number[], v: number): number {
    let lo = 0;
    let hi = xs.length;
    while (lo < hi) {
        const mid = (lo + hi) >> 1;
        if (xs[mid] < v) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

function bisectRight(xs: number[], v: number): number {
    let lo = 0;
    let hi = xs.length;
    while (lo < hi) {
        const mid = (lo + hi) >> 1;
        if (v < xs[mid]) hi = mid;
        else lo = mid + 1;
    }
    return lo;
}

let addrKeys: number[] = [];

function symExtent(addrs: Addr[], va: number): number {
    if (addrKeys.length !== addrs.length) addrKeys = addrs.map((a) => a[0]);
    let i = bisectRight(addrKeys, va);
    while (i < addrs.length && addrs[i][0] === va) i++;
    return i < addrs.length ? addrs[i][0] : va + 0x1000;
}

/** Our exe's .text disassembled once (objdump over a DWARF-laden exe is slow per call),
 * indexed by address. */
class OurText {
    addr: number[] = [];
    text: string[] = [];
    constructor(exe: string) {
        const cache = exe + '.difftest-asm.txt';
        const mtime = (p: string) => statSync(p, { bigint: true }).mtimeNs;
        if (!existsSync(cache) || mtime(cache) < mtime(exe)) {
            const fd = openSync(cache + '.tmp', 'w');
            try {
                execFileSync(OBJDUMP, ['-d', '-M', 'intel', '--no-show-raw-insn', '-j', '.text', exe], { stdio: ['ignore', fd, 'inherit'] });
            } finally {
                closeSync(fd);
            }
            renameSync(cache + '.tmp', cache);
        }
        const pat = re('^\\s*([0-9a-f]+):\\s+([^\\n]*)$');
        for (const line of fileLines(cache)) {
            const m = pat.exec(line.replace(/\n$/, ''));
            if (m) {
                this.addr.push(parseInt(m[1], 16));
                this.text.push(strip(m[2]));
            }
        }
    }

    range(start: number, end: number): [number, string][] {
        const i = bisectLeft(this.addr, start);
        const j = bisectLeft(this.addr, end);
        const out: [number, string][] = [];
        for (let k = i; k < j; k++) out.push([this.addr[k], this.text[k]]);
        return out;
    }
}

/** Global name -> 1.14d address from the VC8 oracle's datamap (MSVC names). */
function readDatamap(path: string): Map<string, number> {
    const out = new Map<string, number>();
    if (!existsSync(path)) return out;
    for (const line of fileLines(path)) {
        const c = rstripNl(line).split('\t');
        if (c.length < 2 || !c[0].startsWith('?')) continue;
        const name = c[0].slice(1).split('@')[0];
        const v = tryInt(c[1], 16);
        if (v !== null && !out.has(name)) out.set(name, v);
    }
    return out;
}

// ------------------------------------------------------------------ original asm

/** The instruction text of a snapshot asm line: `addr  bytes  INSN`. */
function insn(line: string): string {
    const s = strip(line);
    const sep = re('\\s{2,}', 'g');
    const f: string[] = [];
    let last = 0;
    let m: RegExpExecArray | null;
    while (f.length < 2 && (m = sep.exec(s))) {
        f.push(s.slice(last, m.index));
        last = m.index + m[0].length;
    }
    f.push(s.slice(last));
    return f.length === 3 ? f[2] : f[f.length - 1];
}

function origRetPop(asm: string[]): Set<number> {
    const pops = new Set<number>();
    for (const line of asm) {
        const m = re('^RET\\b\\s*(0x[0-9a-f]+)?').exec(insn(line));
        if (m) pops.add(m[1] ? parseInt(m[1], 16) : 0);
    }
    return pops;
}

const R32: Record<string, string> = {
    EAX: 'eax', AX: 'eax', AL: 'eax', AH: 'eax', ECX: 'ecx', CX: 'ecx', CL: 'ecx', CH: 'ecx',
    EDX: 'edx', DX: 'edx', DL: 'edx', DH: 'edx', EBX: 'ebx', BX: 'ebx', BL: 'ebx', BH: 'ebx',
    ESI: 'esi', SI: 'esi', EDI: 'edi', DI: 'edi',
};
const SETS = new Set(['MOV', 'LEA', 'MOVZX', 'MOVSX', 'POP', 'SETZ', 'SETNZ', 'SETL', 'SETG', 'SETLE', 'SETGE',
    'SETA', 'SETB', 'SETBE', 'SETAE', 'SETC', 'SETNC', 'SETS', 'SETNS']);

const union = <T>(...xs: Iterable<T>[]) => {
    const s = new Set<T>();
    for (const x of xs) for (const v of x) s.add(v);
    return s;
};
const minus = <T>(a: Iterable<T>, b: Set<T>) => new Set([...a].filter((v) => !b.has(v)));

/** Registers the first basic block reads before it writes them: the original's register
 * inputs, on the straight-line path from the entry. */
function origRegInputs(asm: string[]): Set<string> {
    let written = new Set<string>();
    let read = new Set<string>();
    const regsIn = (s: string) => new Set([...s.matchAll(/\b(E?[ABCD]X|[ABCD][LH]|E?[SD]I)\b/g)].map((m) => R32[m[1]]));
    for (const line of asm) {
        const m = re('^([A-Z]+)\\s*([^\\n]*)').exec(insn(line));
        if (!m) continue;
        const op = m[1];
        const ops = m[2];
        if (op === 'PUSH' && !ops.includes('[')) continue; // a leaf pushes only to save a register
        if (op === 'RET' || op === 'JMP' || op.startsWith('J')) {
            // stop at the first branch: past it the straight-line view is wrong
            read = union(read, minus(regsIn(ops), written));
            break;
        }
        const comma = ops.indexOf(',');
        const dst = comma < 0 ? ops : ops.slice(0, comma);
        const src = comma < 0 ? '' : ops.slice(comma + 1);
        if (['XOR', 'SUB', 'SBB'].includes(op) && strip(dst) === strip(src) && !dst.includes('[')) {
            written = union(written, regsIn(dst));
            continue;
        }
        let memRegs = new Set<string>();
        for (const mm of ops.matchAll(/\[([^\]]*)\]/g)) memRegs = union(memRegs, regsIn(mm[1]));
        read = union(read, minus(union(memRegs, regsIn(src)), written));
        if (!SETS.has(op)) read = union(read, minus(minus(regsIn(dst), written), memRegs));
        if (!dst.includes('[')) written = union(written, regsIn(dst));
        if (op === 'CDQ') {
            written.add('edx');
            read = union(read, minus(['eax'], written));
        }
        if (['MUL', 'IMUL', 'DIV', 'IDIV'].includes(op) && !ops.includes(',')) {
            read = union(read, minus(['eax'], written));
            written = union(written, ['eax', 'edx']);
        }
    }
    return read;
}

const BAD_ORIG = /\b(CALL|RDTSC|CPUID|INT|IN|OUT|HLT|LOCK|CMPXCHG|XCHG|FS:|SYSENTER)\b|FS:/i;

// ------------------------------------------------------------------ assembling

const SUBREG: Record<string, string> = { AX: 'eax', AL: 'eax', CX: 'ecx', CL: 'ecx', DX: 'edx', DL: 'edx', BX: 'ebx', BL: 'ebx', SI: 'esi', DI: 'edi' };

type Loc = [string, number] | ['stack', number, number];

function storageToLoc(st: string): Loc | null {
    let m = /^(E[A-Z]{2}):(\d+)/.exec(st);
    if (m) return [m[1].toLowerCase(), Number(m[2])];
    m = /^([A-Z]{2}):(\d+)$/.exec(st);
    if (m && m[1] in SUBREG) return [SUBREG[m[1]], Number(m[2])];
    m = /^Stack\[0x([0-9a-f]+)\]:(\d+)/.exec(st);
    if (m) return ['stack', Number(m[2]), parseInt(m[1], 16)];
    return null;
}

/** Where OUR build passes each parameter, per the convention GCC honours. */
function ourLocs(cc: string, gens: [string, number][]): [string[], number] {
    const locs: string[] = [];
    let regs: string[] = [];
    if (cc === 'fastcall') regs = ['ecx', 'edx'];
    else if (cc === 'thiscall') regs = ['ecx'];
    let stack = 0;
    for (const [gen, size] of gens) {
        if (regs.length && gen !== 'f32' && gen !== 'f64' && size <= 4) locs.push(regs.shift()!);
        else {
            locs.push('stack');
            stack += gen === 'f64' ? 8 : 4;
        }
    }
    const pop = ['stdcall', 'fastcall', 'thiscall'].includes(cc) ? stack : 0;
    return [locs, pop];
}

type Param = { name: string; gen: string; size: number; oloc: string; ostack: number | null; gsize: number };
type Glob = { ova: number; uva: number; size: number; rand: number; name: string };
type Spec = {
    addr: string; name: string; ova: number; uva: number; rk: string; rs: number; ocleanup: number; ucleanup: number;
    params: Param[]; ulocs: string[]; globs: Glob[]; status: string; ucalls: string[]; size: number;
};
type Row = { addr: string; name: string; status: string; size: unknown; verdict?: string; why?: string; ours?: string; cc?: string; ucalls?: string };
type Args = { ours: string; out: string; tree: string; audit: string; n: number; controls: number; max_size: number; pick: string };

const sortedNums = (s: Set<number>) => '[' + sorted(s).join(', ') + ']';

function build(args: Args): [Row[], Spec[]] {
    const [decls, byname, structs] = readTreeDecls(args.tree);
    const smap = readSourceMaps(args.tree);
    const [qual, plain, addrs] = readNm(args.ours);
    const text = new OurText(args.ours);
    const datamap = readDatamap(join(dirname(args.audit), 'datamap.tsv'));
    const last = new Map<string, Sym[]>();
    for (const [k, v] of qual) {
        const key = k.slice(k.lastIndexOf('::') < 0 ? 0 : k.lastIndexOf('::') + 2);
        if (!last.has(key)) last.set(key, []);
        last.get(key)!.push(...v);
    }
    const audit = new Map<string, { end: string; name: string; status: string; sim: string }>();
    for (const line of fileLines(args.audit)) {
        const c = rstripNl(line).split('\t');
        if (c[0] === 'start') continue;
        if (c.length < 10) throw new Error('list index out of range');
        audit.set(c[0], { end: c[1], name: c[2], status: c[9], sim: c[8] });
    }

    const rows: Row[] = [];
    const specs: Spec[] = [];
    for (const fname of sorted(readdirSync(SNAP))) {
        if (!fname.endsWith('.json')) continue;
        const addr = fname.slice(0, 8);
        let b: Bundle;
        try {
            b = JSON.parse(readFileSync(join(SNAP, fname), 'utf8'));
        } catch (e) {
            if (e instanceof SyntaxError) continue;
            throw e;
        }
        const a = audit.get(addr);
        const row: Row = { addr, name: `${truthy(b.ns) ? pystr(b.ns) : ''}::${pystr(b.name)}`.replace(/^:+/, ''), status: a?.status ?? '-', size: pget(b, 'size', 0) };
        rows.push(row);
        const no = (reason: string) => {
            row.verdict = 'untestable';
            row.why = reason;
        };

        if (b.class !== 'game') { no(`class ${pystr(b.class)}`); continue; }
        const asm: string[] = truthy(b.asm) ? b.asm : [];
        if (truthy(b.callees) || asm.some((l) => re('\\sCALL\\s').test(l))) { no('not a leaf: calls'); continue; }
        const f: Bundle = truthy(b.flags) ? b.flags : {};
        const FLAGS = ['seh', 'indirectCalls', 'sharedTail', 'interiorEntry', 'tailTargets'];
        if (FLAGS.some((k) => truthy(f[k]))) { no('flags: ' + FLAGS.filter((k) => truthy(f[k])).join(',')); continue; }
        if (truthy(f.varargs)) { no('varargs'); continue; }
        const bad = asm.map(insn).filter((i) => BAD_ORIG.test(i));
        if (bad.length) { no('instruction: ' + [...bad[0]].slice(0, 40).join('')); continue; }
        const bsize = pget(b, 'size', 0);
        if (!(6 <= bsize && bsize <= args.max_size)) { no(`size ${pystr(b.size)}`); continue; }
        let d = decls.get(addr);
        if (!d && smap.has(addr)) d = declByName(byname, smap.get(addr)![1], smap.get(addr)![2]);
        if (!d || !d.length) { no('no header declaration in the tree'); continue; }
        if (d.length > 1) { no('several header declarations'); continue; }
        const decl = d[0];
        const sm = smap.get(addr);
        if (!sm) { no('no source map entry'); continue; }
        const [ns, name] = sm;
        const key = truthy(ns) ? `${pystr(ns)}::${name}` : name;
        const orList = (...ls: (Sym[] | undefined)[]) => ls.find((l) => l && l.length) ?? ls[ls.length - 1] ?? [];
        let hits = orList(qual.get(key), qual.get(collapse(key)), truthy(ns) ? [] : (plain.get(name) ?? []));
        hits = hits.filter((h) => 'Tt'.includes(h[2]));
        if (new Set(hits.map((h) => h[1])).size !== 1) { no(`our symbol: ${hits.length} matches for ${key}`); continue; }
        const uva = hits[0][1];
        let gparams: Bundle[] = truthy(b.params) ? b.params : [];
        if (gparams.length !== decl.params.length) { no(`signature drift: Ghidra v1054 has ${gparams.length} params, tree ${decl.params.length}`); continue; }

        // Pair Ghidra's parameters with the header's. The snapshot is older than the
        // tree, so a parameter may have been renamed or the list reordered: pair by
        // name when every name matches, positionally when no shared name moved and
        // the pointer-ness of each pair agrees (a rename), and refuse a reorder.
        const hnames = decl.params.map((tp) => re('([A-Za-z_]\\w*)\\s*$').exec(tp)?.[1] ?? '');
        const gnames: string[] = gparams.map((gp) => (truthy(gp.name) ? gp.name : ''));
        const same = (x: string[], y: string[]) => x.length === y.length && x.every((v, i) => v === y[i]);
        if (same(sorted(hnames), sorted(gnames)) && !same(hnames, gnames) && new Set(hnames).size === hnames.length) {
            gparams = hnames.map((n) => gparams[gnames.indexOf(n)]);
        } else if (hnames.some((n, i) => gnames.includes(n) && gnames.indexOf(n) !== i)) {
            // a name both lists share sits at different positions: reordered
            no(`signature drift: Ghidra v1054 (${gnames.join(',')}) vs tree (${hnames.join(',')})`);
            continue;
        }
        if (gparams.some((gp, i) => (truthy(gp.type) ? gp.type : '').includes('*') !== (decl.params[i].includes('*') || decl.params[i].includes('(')))) {
            no('signature drift: pointer-ness differs between Ghidra v1054 and the tree');
            continue;
        }

        // parameter classes from OUR declared types; sizes must agree with Ghidra's storage
        const ps: Param[] = [];
        let why: string | null = null;
        for (let i = 0; i < gparams.length; i++) {
            const gp = gparams[i];
            const tp = decl.params[i];
            const tname = re('[\\w*&]\\s+[A-Za-z_]\\w*$').test(tp) || re('\\*\\s*[A-Za-z_]\\w*$').test(tp) ? tp.replace(re('\\s*\\b[A-Za-z_]\\w*\\s*$'), '') : tp;
            const [gen, size] = classify(tname, structs);
            if (gen === null) { why = size as string; break; }
            const storage = pget(gp, 'storage', '');
            const loc = storageToLoc(storage);
            if (!loc) { why = `storage ${pystr(gp.storage)}`; break; }
            ps.push({ name: truthy(gp.name) ? gp.name : 'p', gen, size: size as number, oloc: loc[0], ostack: loc[0] === 'stack' ? (loc as [string, number, number])[2] : null, gsize: loc[1] });
        }
        if (why !== null) { no(why); continue; }
        const [rk, rs] = retKind(decl.ret, structs);
        if (rk === null) { no(`returns struct ${decl.ret}`); continue; }

        // original: stack parameters in Ghidra's order must be contiguous from +4
        const st = ps.filter((p) => p.oloc === 'stack').sort((x, y) => cmp(x.ostack!, y.ostack!));
        let off = 4;
        let ok = true;
        for (const p of st) {
            if (p.ostack !== off) { ok = false; break; }
            off += p.gen === 'f64' ? 8 : 4;
        }
        if (!ok) { no('original stack parameters not contiguous'); continue; }
        const opop = off - 4;
        const pops = origRetPop(asm);
        const conv = pget(b, 'convention', '');
        const isOnly = (s: Set<number>, v: number) => s.size === 1 && s.has(v);
        if (pops.size && !isOnly(pops, opop) && !isOnly(pops, 0)) { no(`original ret pops ${sortedNums(pops)} but stack params are ${opop} bytes`); continue; }
        if (isOnly(pops, 0) && opop && !['__cdecl', 'unknown', ''].includes(conv)) { no(`original ret 0 with ${opop} stack bytes under ${pystr(conv)}`); continue; }
        const ocleanup = pops.size === 1 ? [...pops][0] : -1;
        // a register the original reads first must be one Ghidra places a parameter in
        const inputs = origRegInputs(asm);
        const placed = new Set(ps.filter((p) => p.oloc !== 'stack').map((p) => p.oloc));
        const stray = minus(inputs, placed);
        if (stray.size) { no(`original reads ${sorted(stray).join(',')} before writing it, Ghidra has no parameter there`); continue; }

        const [ulocs, upop] = ourLocs(decl.cc, ps.map((p) => [p.gen, p.size]));
        const uend = symExtent(addrs, uva);
        const uasm = text.range(uva, Math.min(uend, uva + 0x4000));
        const uret = new Set<number>();
        for (const [, t] of uasm) {
            const m = /^ret\s*(?:0x([0-9a-f]+))?$/.exec(t);
            if (m) uret.add(m[1] ? parseInt(m[1], 16) : 0);
        }
        if (uret.size && !isOnly(uret, upop)) { no(`ours ret pops ${sortedNums(uret)}, ${decl.cc} with these params pops ${upop}`); continue; }
        const ucalls = sorted(new Set(uasm.filter(([, t]) => t.startsWith('call')).map(([, t]) => {
            const k = t.indexOf('<');
            return (k < 0 ? t : t.slice(k + 1)).replace(/>+$/, '');
        })));

        // globals: every data item the original touches, paired by name with ours
        const globs0: Glob[] = [];
        let gwhy: string | null = null;
        const items = new Map<string, Bundle>();
        for (const g of truthy(b.globals) ? b.globals : []) items.set(g.addr, { addr: g.addr, label: g.name, size: g.size });
        for (const g of truthy(b.data) ? b.data : []) {
            if (!items.has(g.addr)) items.set(g.addr, {});
            Object.assign(items.get(g.addr)!, { addr: g.addr, label: g.label, size: g.size });
        }
        for (const g of items.values()) {
            const v = pyInt(g.addr, 16);
            g.writable = 0x705000 <= v && v < 0x995000;
        }
        for (const g of [...items.values()].sort((x, y) => cmp(x.addr, y.addr))) {
            const label: string = truthy(g.label) ? g.label : '';
            if (!label || (['s_', 'u_', 'DAT_', 'PTR_'].some((p) => label.startsWith(p)) && !truthy(g.writable))) {
                // a string or constant read through its address: both images hold their own copy
                continue;
            }
            const isData = (h: Sym) => 'DdBbRr'.includes(h[2]);
            let gh = orList(plain.get(label), last.get(label) ?? []).filter(isData);
            let fieldOff = 0;
            if (!gh.length && label.includes('.')) {
                // a field of a struct global: the emitter may have split it out
                // (`base_field`), otherwise it is base + the field's offset
                const dot = label.indexOf('.');
                const base = label.slice(0, dot);
                const field = label.slice(dot + 1);
                gh = (plain.get(`${base}_${field.replace(/\./g, '_')}`) ?? []).filter(isData);
                if (!gh.length && datamap.has(base)) {
                    gh = orList(plain.get(base), last.get(base) ?? []).filter(isData);
                    fieldOff = pyInt(g.addr, 16) - datamap.get(base)!;
                }
            }
            if (fieldOff) gh = gh.map((h) => [h[0], h[1] + fieldOff, h[2]] as Sym);
            if (new Set(gh.map((h) => h[1])).size !== 1) {
                if (truthy(g.writable)) {
                    gwhy = `writable global ${label} has ${gh.length} counterparts in ours`;
                    break;
                }
                continue;
            }
            const gva = gh[0][1];
            const gsize = Math.trunc(Number(truthy(g.size) ? g.size : 4));
            const size = Math.min(gsize, fieldOff ? symExtent(addrs, gva - fieldOff) - gva : symExtent(addrs, gva) - gva, GLOB_MAX);
            globs0.push({ ova: pyInt(g.addr, 16), uva: gva, size: Math.max(size, 1), rand: truthy(g.writable) ? 1 : 0, name: label });
        }
        if (gwhy !== null) { no(gwhy); continue; }
        // A label inside another global's extent (Ghidra's stray interior labels:
        // gLightmapCellData at gaLightMapCells+4) is the same bytes on the original
        // side; filling it separately would desynchronise the two images.
        globs0.sort((x, y) => cmp(x.ova, y.ova) || cmp(-x.size, -y.size));
        const globs: Glob[] = [];
        for (const g of globs0) {
            if (globs.some((k) => k.ova <= g.ova && g.ova < k.ova + k.size)) continue;
            globs.push(g);
        }

        row.verdict = 'testable';
        row.ours = hex8(uva);
        row.cc = `${truthy(conv) ? pystr(conv) : '?'} -> ${decl.cc}`;
        row.ucalls = ucalls.join(',');
        specs.push({ addr, name: key, ova: pyInt(addr, 16), uva, rk, rs, ocleanup, ucleanup: uret.size ? upop : -1, params: ps, ulocs, globs, status: row.status, ucalls, size: bsize });
    }
    return [rows, specs];
}

const INTEREST = /SEED|RAND|Rand|Seed|DRLG|Drlg|Str|str|Bit|bit|Math|Calc|Txt|TXT|Hash|Crc|CRC|Coord|Abs|Clamp|Min|Max|Sqrt|Div|Mul|Dist|Pos|Get|Is|Has|Count|Index/i;

/** Up to `controls` VC8 MATCH functions as the control group, the rest not MATCH,
 * preferring pure work: no globals, our build calls nothing. */
function pick(specs: Spec[], n: number, controls: number): Spec[] {
    const score = (s: Spec): [number, number, string] => {
        let k = 0;
        if (!s.globs.length) k += 4;
        if (!s.ucalls.length) k += 2;
        if (INTEREST.test(s.name)) k += 2;
        if (s.params.some((p) => p.gen === 'ptr' || p.gen === 'str')) k += 1; // memory effects are where silent bugs show
        return [-k, -s.size, s.addr];
    };
    const byScore = (x: Spec, y: Spec) => {
        const a = score(x);
        const b = score(y);
        return cmp(a[0], b[0]) || cmp(a[1], b[1]) || cmp(a[2], b[2]);
    };
    const match = specs.filter((s) => s.status === 'MATCH').sort(byScore);
    const other = specs.filter((s) => s.status !== 'MATCH').sort(byScore);
    // spread over modules rather than taking the first run of one file
    const spread = (lst: Spec[], k: number) => {
        const seen = new Map<string, number>();
        const out: Spec[] = [];
        const rest: Spec[] = [];
        for (const s of lst) {
            const mod = s.name.split('::')[0];
            ((seen.get(mod) ?? 0) < Math.max(2, Math.floor(k / 6)) ? out : rest).push(s);
            seen.set(mod, (seen.get(mod) ?? 0) + 1);
        }
        return [...out, ...rest].slice(0, k);
    };
    return [...spread(match, controls), ...spread(other, n - Math.min(controls, match.length))];
}

function writeSpec(path: string, chosen: Spec[]): void {
    const out: string[] = ['# difftest spec, generated by tools/mkspec.ts\n'];
    chosen.forEach((s, i) => {
        out.push(`F ${i + 1} ${s.name}\n`);
        out.push(`A ${pyHex8(s.ova)} ${pyHex8(s.uva)} ${s.rk} ${s.rs} ${s.ocleanup} ${s.ucleanup}\n`);
        s.params.forEach((p, k) => {
            if (k < s.ulocs.length) out.push(`P ${p.name} ${p.gen} ${p.size} ${p.oloc} ${s.ulocs[k]}\n`);
        });
        for (const g of s.globs) out.push(`G ${pyHex8(g.ova)} ${pyHex8(g.uva)} ${g.size} ${g.rand} ${g.name}\n`);
        out.push('E\n');
    });
    writeFileSync(path, out.join(''));
}

const USAGE = 'usage: mkspec.ts [-h] --ours OURS --out OUT [--tree TREE] [--audit AUDIT] [--n N] [--controls CONTROLS] [--max-size MAX_SIZE] [--pick PICK]\n';

function parseArgs(argv: string[]): Args {
    const opts = ['--ours', '--out', '--tree', '--audit', '--n', '--controls', '--max-size', '--pick'];
    const vals: Record<string, string> = {};
    const usage = (msg: string): never => {
        process.stderr.write(USAGE + `mkspec.ts: error: ${msg}\n`);
        process.exit(2);
    };
    for (let i = 0; i < argv.length; i++) {
        const a = argv[i];
        if (a === '-h' || a === '--help') {
            process.stdout.write(USAGE);
            process.exit(0);
        }
        const eq = a.indexOf('=');
        const name = a.startsWith('--') && eq > 0 ? a.slice(0, eq) : a;
        const hits = opts.filter((o) => o === name).length ? [name] : opts.filter((o) => name.startsWith('--') && o.startsWith(name));
        if (hits.length !== 1) usage(hits.length ? `ambiguous option: ${a}` : `unrecognized arguments: ${a}`);
        let v: string;
        if (a.startsWith('--') && eq > 0) v = a.slice(eq + 1);
        else {
            if (i + 1 >= argv.length || (argv[i + 1].startsWith('-') && argv[i + 1].length > 1 && Number.isNaN(Number(argv[i + 1])))) usage(`argument ${hits[0]}: expected one argument`);
            v = argv[++i];
        }
        vals[hits[0]] = v;
    }
    for (const r of ['--ours', '--out']) if (!(r in vals)) usage(`the following arguments are required: ${r}`);
    const int = (k: string, d: number) => {
        if (!(k in vals)) return d;
        const v = tryInt(vals[k], 10);
        return v === null ? usage(`argument ${k}: invalid int value: '${vals[k]}'`) : v;
    };
    return {
        ours: vals['--ours'], out: vals['--out'], tree: vals['--tree'] ?? TREE, audit: vals['--audit'] ?? AUDIT,
        n: int('--n', 50), controls: int('--controls', 15), max_size: int('--max-size', 400), pick: vals['--pick'] ?? 'auto',
    };
}

function main(): void {
    const args = parseArgs(process.argv.slice(2));
    const [rows, specs] = build(args);
    let chosen: Spec[];
    if (args.pick === 'auto') {
        chosen = pick(specs, args.n, args.controls);
    } else {
        const lines = fileLines(args.pick).filter((l) => strip(l) && !l.startsWith('#')).map((l) => pySplit(l));
        const zfill = (a: string) => (/^[+-]/.test(a) ? a[0] + a.slice(1).padStart(7, '0') : a.padStart(8, '0'));
        const norm = (a: string) => zfill(a.toLowerCase().replace(/0x/g, ''));
        const want = lines.map((l) => norm(l[0]));
        const by = new Map(specs.map((s) => [s.addr, s]));
        chosen = [];
        for (const l of lines) {
            const w = norm(l[0]);
            if (!by.has(w)) continue;
            const s: Spec = { ...by.get(w)! };
            if (l.length >= 3 && l[1] === 'vs' && by.has(norm(l[2]))) {
                // negative control: the original of one function against our build
                // of another with the same signature; the harness must call it different
                const other = by.get(norm(l[2]))!;
                Object.assign(s, {
                    uva: other.uva, ulocs: other.ulocs, ucleanup: other.ucleanup,
                    name: `${s.name}__vs__${other.name.slice(other.name.lastIndexOf('::') < 0 ? 0 : other.name.lastIndexOf('::') + 2)}`,
                });
            }
            chosen.push(s);
        }
        const missing = want.filter((w) => !by.has(w));
        if (missing.length) {
            const why = new Map(rows.map((r) => [r.addr, r.why ?? '']));
            for (const w of missing) process.stderr.write(`not testable: ${w} ${why.has(w) ? why.get(w) : 'not in snapshot'}\n`);
        }
    }
    writeSpec(args.out, chosen);
    const ch = new Set(chosen.map((s) => s.addr));
    const tsv = ['addr\tname\tvc8\tsize\tverdict\twhy\tours\tconvention\tours_calls\tchosen\n'];
    for (const r of rows) {
        tsv.push([r.addr, r.name, r.status, pystr(r.size), r.verdict ?? '', r.why ?? '', r.ours ?? '', r.cc ?? '', r.ucalls ?? '', ch.has(r.addr) ? 'yes' : ''].join('\t') + '\n');
    }
    writeFileSync(args.out + '.tsv', tsv.join(''));
    const nTest = rows.filter((r) => r.verdict === 'testable').length;
    process.stdout.write(`${rows.length} functions in the snapshot, ${nTest} testable, ${chosen.length} chosen ` +
        `(${chosen.filter((s) => s.status === 'MATCH').length} VC8 MATCH)\n`);
}

main();
