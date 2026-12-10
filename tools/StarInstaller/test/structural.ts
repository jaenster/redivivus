// structural.ts: compares every reconstructed StarInstaller function with the original's machine
// code, structurally (README.md).
//
//   node structural.ts --installer <Diablo_II_Installer_Fork0> --launcher <Diablo_II_Installer>
//                      [--src <tools/StarInstaller>] [--known <structural-known.tsv>]
//                      [--out <report.tsv>] [--work <dir>] [--keep-work] [--quiet]
//                      [--data-known <data-known.tsv>] [--globals <survey globals.tsv>]
//
// The binaries also come from SI_INSTALLER_PEF and SI_LAUNCHER_PEF. The installer path is the data
// fork that holds the installer application (container at offset 0) and the Storm fragment. LLVM
// comes from LLVM_BIN (default: the directory of clang++ on PATH, else /opt/homebrew/opt/llvm/bin).
// SI_CXXFLAGS adds compile flags.
//
// Steps:
// 1. Scan Source/*.cpp, Mopaq/*.cpp|*.CPP and Launcher/*.cpp for `// 1.00 Mac: <addr>` and
//    `// 1.00 Launcher: <addr>` comments. Each belongs to the next definition after it (comment
//    lines and blank lines in between are skipped); a definition whose declarator ends in `{` and
//    has a parameter list is a function, a prototype (`T f(...);`) a declaration, anything else
//    (`=` or `;`) a global. A declaration only names the address of a function our tree calls but
//    defines elsewhere or not yet; it is not checked and not counted as a duplicate.
// 2. Copy the sources into a work directory (headers are symlinked, so relative includes keep
//    working) and compile each unit for 32-bit big-endian PowerPC with clang:
//      -std=c++17 -O0 -fno-exceptions -fno-rtti -fsigned-char -g -ffunction-sections
//      -fno-asynchronous-unwind-tables -fno-builtin -fno-jump-tables -fno-threadsafe-statics
//      -fno-pic -fno-pie
//    -O0, because the check compares the source's calls and literals, and every clang
//    optimisation that changes those is one Metrowerks does not do: merging identical calls
//    (tail merging, SimplifyCFG hoisting/sinking), dropping branches it proves dead, turning tail
//    recursion into a loop, duplicating a loop condition (rotation), specialising static functions
//    for their callers, merging small literals into one global. -O0 also keeps the source's block
//    order, so most call lists compare `exact`. What -O0 does not do is inline: header helpers and
//    template members stay calls on our side. Those are normalised (Endian.h byte swaps, ctype) or
//    are callees without an address comment, which the `pending` rule leaves out (README.md).
//    -fno-builtin keeps clang from rewriting library calls (sprintf(s,"%s",x) into strcpy).
//    -fno-jump-tables keeps a switch (and the strings it selects) in the function.
//    -fno-threadsafe-statics: Metrowerks has no guard calls around function-local statics.
//    -fno-pic/-fno-pie (clang defaults to PIE on Linux targets): literals and calls are then
//    direct relocations in the function, not .got2 entries.
//    A function's calls to itself are left out on both sides (kept from the -O1 days, when clang
//    turned tail recursion into a loop; harmless at -O0).
//    In the copy, every marked function gets __attribute__((noinline)) at the start of its
//    declarator line (line numbers do not move), and a static one also `used`: a function the
//    original has out of line stays a call, an uncalled static function is not dropped, and
//    clang does not specialise a static one for its known callers (this matters only when
//    SI_CXXFLAGS raises the optimisation level).
//    The C library headers are the tree's compat/libc (-isystem); SI_LIBC_INCLUDE names another
//    directory; without either, a small set of declarations is written into the work directory.
// 3. Map each function to its address: the DWARF subprogram (llvm-dwarfdump) whose decl_file is
//    the unit and whose decl_line falls in the comment's declarator gives the symbol name; the ELF
//    symbol of that name gives the code.
// 4. Extract the features of both sides (features.ts) and compare (below), then gate.
// 5. The data check (data.ts): every marked global's initial bytes against the original's. Its
//    report goes to <out>-data.tsv beside the function report.

import { readFileSync, writeFileSync, readdirSync, existsSync, mkdirSync, mkdtempSync, symlinkSync, rmSync, statSync, realpathSync } from 'node:fs';
import { join, dirname, basename, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { tmpdir } from 'node:os';
import { fileURLToPath } from 'node:url';
import { loadPEF, type PEF } from './pef.ts';
import { checkData } from './data.ts';
import { originalLineArgs, objectLineArgs } from './lines.ts';
import {
  buildOriginal, acceptExtraStart, functionRange, addStarts, originalFeatures, readElf, objectFunctions, objectFeatures,
  normaliseHelper, IMPORT_ALIASES, LIBRARY_NAMES, LAUNCHER_LIBRARY_NAMES,
  type Original, type Features, type CallTarget, type Elf, type ElfSymbol,
} from './features.ts';

const HERE = dirname(fileURLToPath(import.meta.url));

// ---------------------------------------------------------------------------------------------
// Arguments
// ---------------------------------------------------------------------------------------------
const args = new Map<string, string>();
const flags = new Set<string>();
{
  const a = process.argv.slice(2);
  for (let i = 0; i < a.length; i++) {
    if (a[i] === '--keep-work' || a[i] === '--quiet') flags.add(a[i]);
    else if (a[i].startsWith('--') && i + 1 < a.length) args.set(a[i].slice(2), a[++i]);
    else { console.error(`unknown argument ${a[i]}`); process.exit(2); }
  }
}
const installerPath = args.get('installer') ?? process.env.SI_INSTALLER_PEF;
const launcherPath = args.get('launcher') ?? process.env.SI_LAUNCHER_PEF;
const srcDir = resolve(args.get('src') ?? join(HERE, '..'));
const knownPath = args.get('known') ?? join(HERE, 'structural-known.tsv');
const dataKnownPath = args.get('data-known') ?? join(HERE, 'data-known.tsv');
const outPath = args.get('out');
const quiet = flags.has('--quiet');
if (!installerPath || !launcherPath) {
  console.error('usage: structural.ts --installer <Diablo_II_Installer_Fork0> --launcher <Diablo_II_Installer> [--src <dir>] [--known <tsv>] [--out <tsv>] [--work <dir>] [--keep-work] [--quiet]');
  process.exit(2);
}

function llvmDir(): string {
  if (process.env.LLVM_BIN) return process.env.LLVM_BIN;
  const w = spawnSync('sh', ['-c', 'command -v clang++'], { encoding: 'utf8' });
  const p = w.stdout.trim();
  if (p) {
    const d = dirname(realpathSync(p));
    if (existsSync(join(d, 'llvm-dwarfdump'))) return d;
  }
  return '/opt/homebrew/opt/llvm/bin';
}
const LLVM = llvmDir();
for (const t of ['clang++', 'llvm-dwarfdump', 'llvm-cxxfilt'])
  if (!existsSync(join(LLVM, t))) { console.error(`${join(LLVM, t)} not found (set LLVM_BIN)`); process.exit(2); }

const hex = (a: number) => a.toString(16).padStart(8, '0');

// ---------------------------------------------------------------------------------------------
// The sources
// ---------------------------------------------------------------------------------------------
type Binary = 'mac' | 'launcher';
type Mark = {
  binary: Binary; addr: number; file: string; line: number;   // the comment (1-based line)
  kind: 'function' | 'global' | 'declaration'; declStart: number; declEnd: number; text: string;
  isStatic: boolean;
};

const UNIT_DIRS: [string, RegExp][] = [['Source', /\.cpp$/], ['Mopaq', /\.(cpp|CPP)$/], ['Launcher', /\.cpp$/]];
const TAG = /^\s*\/\/\s*1\.00 (Mac|Launcher):\s*([0-9a-fA-F]{8})\b/;

function listUnits(): string[] {
  const out: string[] = [];
  for (const [d, re] of UNIT_DIRS) {
    const p = join(srcDir, d);
    if (!existsSync(p)) continue;
    for (const f of readdirSync(p).sort()) if (re.test(f) && statSync(join(p, f)).isFile()) out.push(join(d, f));
  }
  return out;
}

// The declarator after a comment: skip blank and comment lines, then read up to the first `{` or
// `;` outside parentheses. Returns null when the file ends first.
function scanMarks(rel: string, text: string): { marks: Mark[]; problems: string[] } {
  const lines = text.split('\n');
  const marks: Mark[] = [];
  const problems: string[] = [];
  for (let i = 0; i < lines.length; i++) {
    const m = TAG.exec(lines[i]);
    if (!m) continue;
    let j = i + 1;
    let inBlock = false;
    for (; j < lines.length; j++) {
      const t = lines[j].trim();
      if (inBlock) { if (t.includes('*/')) inBlock = false; continue; }
      if (t === '' || t.startsWith('//')) continue;
      if (t.startsWith('/*')) { if (!t.includes('*/')) inBlock = true; continue; }
      break;
    }
    if (j >= lines.length) { problems.push(`${rel}:${i + 1}: address comment with no definition after it`); continue; }
    let decl = '';
    let depth = 0, end = -1, term = '';
    for (let k = j; k < lines.length && end < 0; k++) {
      const code = lines[k].replace(/\/\/.*$/, '').replace(/"(\\.|[^"\\])*"/g, '""').replace(/'(\\.|[^'\\])*'/g, "''");
      for (const c of code) {
        if (c === '(') depth++;
        else if (c === ')') depth--;
        else if (depth === 0 && (c === '{' || c === ';' || c === '=')) { term = c; end = k; break; }
        decl += c;
      }
      decl += ' ';
    }
    if (end < 0) { problems.push(`${rel}:${i + 1}: cannot find the definition after the address comment`); continue; }
    const d = decl.replace(/\s+/g, ' ').trim();
    const isFunction = term === '{' && d.includes('(') && !/^(struct|class|union|enum|namespace|extern "C")\b/.test(d);
    // a prototype (`T f(...);`): names the address of a function defined elsewhere (or not yet)
    const isDecl = term === ';' && /\w\s*\(.*\)\s*(const\s*)?$/.test(d) && !/\(\s*\*/.test(d);
    marks.push({
      binary: m[1] === 'Mac' ? 'mac' : 'launcher', addr: parseInt(m[2], 16), file: rel, line: i + 1,
      kind: isFunction ? 'function' : isDecl ? 'declaration' : 'global', declStart: j + 1, declEnd: end + 1, text: d, isStatic: /\bstatic\b/.test(d),
    });
  }
  return { marks, problems };
}

// ---------------------------------------------------------------------------------------------
// The work directory: a mirror of the source tree with the units copied (and patched) and
// everything else symlinked; plus the C library declarations.
// ---------------------------------------------------------------------------------------------
const LIBC: Record<string, string> = {
  'string.h': `void *memcpy(void *, const void *, size_t); void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t); void *memchr(const void *, int, size_t); int memcmp(const void *, const void *, size_t);
size_t strlen(const char *); char *strcpy(char *, const char *); char *strncpy(char *, const char *, size_t);
char *strcat(char *, const char *); char *strncat(char *, const char *, size_t); int strcmp(const char *, const char *);
int strncmp(const char *, const char *, size_t); char *strchr(const char *, int); char *strrchr(const char *, int);
size_t strspn(const char *, const char *); size_t strcspn(const char *, const char *); char *strstr(const char *, const char *);
char *strtok(char *, const char *);`,
  'stdio.h': `#include <stdarg.h>
int sprintf(char *, const char *, ...); int snprintf(char *, size_t, const char *, ...);
int vsprintf(char *, const char *, va_list); int vsnprintf(char *, size_t, const char *, va_list);
int sscanf(const char *, const char *, ...);`,
  'stdlib.h': `void exit(int); int atexit(void (*)(void)); int abs(int); long labs(long); int atoi(const char *); long atol(const char *);
long strtol(const char *, char **, int); unsigned long strtoul(const char *, char **, int); int rand(void); void srand(unsigned);
void *malloc(size_t); void free(void *); size_t wcstombs(char *, const wchar_t *, size_t); size_t mbstowcs(wchar_t *, const char *, size_t);
void qsort(void *, size_t, size_t, int (*)(const void *, const void *));`,
  'ctype.h': `int toupper(int); int tolower(int); int isalpha(int); int isdigit(int); int isalnum(int); int isspace(int);
int isupper(int); int islower(int); int isxdigit(int); int isprint(int); int ispunct(int); int iscntrl(int);`,
  'time.h': `typedef unsigned long time_t; typedef unsigned long clock_t; time_t time(time_t *); clock_t clock(void);`,
};
function writeLibc(dir: string) {
  mkdirSync(dir, { recursive: true });
  for (const [name, body] of Object.entries(LIBC)) {
    const guard = '_SI_LIBC_' + name.replace('.', '_').toUpperCase();
    writeFileSync(join(dir, name), `// C library declarations for the structural check (MSL is not available for this target).
#ifndef ${guard}
#define ${guard}
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
${body}
#ifdef __cplusplus
}
#endif
#endif
`);
  }
}

function mirror(src: string, dst: string, units: Set<string>, rel = '') {
  mkdirSync(dst, { recursive: true });
  for (const e of readdirSync(src, { withFileTypes: true })) {
    const r = rel ? join(rel, e.name) : e.name;
    if (r === 'test' || e.name.startsWith('.')) continue;
    if (units.has(r)) continue; // written by the caller
    const s = join(src, e.name), d = join(dst, e.name);
    if (e.isDirectory() && UNIT_DIRS.some(([u]) => u === r)) mirror(s, d, units, r);
    else symlinkSync(s, d);
  }
}

// `__attribute__((noinline))` (and `used` for a static function) at the start of a marked
// function's declarator line; `used` at the start of a marked global's, so that a global nothing
// in its unit references is still emitted for the data check.
function patchMarks(text: string, marks: Mark[]): string {
  const lines = text.split('\n');
  for (const m of marks) {
    if (m.kind === 'global' && !/^(struct|class|union|enum|typedef|namespace|extern)\b/.test(m.text)) {
      const k = m.declStart - 1;
      lines[k] = lines[k].replace(/^(\s*)/, '$1__attribute__((used)) ');
      continue;
    }
    if (m.kind !== 'function') continue;
    const k = m.declStart - 1;
    if (/^\s*template\b/.test(lines[k])) continue;
    const attr = m.isStatic ? '__attribute__((noinline, used)) ' : '__attribute__((noinline)) ';
    lines[k] = lines[k].replace(/^(\s*(?:extern\s+"C"\s+)?)/, `$1${attr}`);
  }
  return lines.join('\n');
}

// ---------------------------------------------------------------------------------------------
// DWARF: function definitions with their declaration position
// ---------------------------------------------------------------------------------------------
type Sub = { name: string; file: string; line: number };
function dwarfSubprograms(obj: string): Sub[] {
  const r = spawnSync(join(LLVM, 'llvm-dwarfdump'), ['--debug-info', obj], { encoding: 'utf8', maxBuffer: 1 << 28 });
  if (r.status !== 0) throw new Error(`llvm-dwarfdump ${obj}: ${r.stderr}`);
  type Die = { tag: string; at: Map<string, string> };
  const dies = new Map<number, Die>();
  let cur: Die | null = null;
  for (const l of r.stdout.split('\n')) {
    const h = /^(0x[0-9a-f]+):\s+(DW_TAG_\w+)/.exec(l);
    if (h) { cur = { tag: h[2], at: new Map() }; dies.set(parseInt(h[1], 16), cur); continue; }
    const a = /^\s+(DW_AT_\w+)\s+\((.*)\)\s*$/.exec(l);
    if (a && cur) cur.at.set(a[1], a[2]);
  }
  const str = (v: string | undefined) => { const m = v && /"((?:[^"\\]|\\.)*)"/.exec(v); return m ? m[1] : undefined; };
  const ref = (v: string | undefined) => (v ? parseInt(v, 16) : NaN);
  const out: Sub[] = [];
  for (const d of dies.values()) {
    if (d.tag !== 'DW_TAG_subprogram' || !d.at.has('DW_AT_low_pc')) continue;
    // name, file and line, following DW_AT_specification / DW_AT_abstract_origin for what is missing
    let name = str(d.at.get('DW_AT_linkage_name')) ?? undefined;
    let plain = str(d.at.get('DW_AT_name'));
    let file = str(d.at.get('DW_AT_decl_file'));
    let line = d.at.has('DW_AT_decl_line') ? parseInt(d.at.get('DW_AT_decl_line')!) : NaN;
    let x: Die | undefined = d;
    for (let hops = 0; hops < 4 && x; hops++) {
      const nx = x.at.get('DW_AT_specification') ?? x.at.get('DW_AT_abstract_origin');
      if (!nx) break;
      x = dies.get(ref(nx));
      if (!x) break;
      name ??= str(x.at.get('DW_AT_linkage_name'));
      plain ??= str(x.at.get('DW_AT_name'));
      file ??= str(x.at.get('DW_AT_decl_file'));
      if (isNaN(line) && x.at.has('DW_AT_decl_line')) line = parseInt(x.at.get('DW_AT_decl_line')!);
    }
    const n = name ?? plain;
    if (n && file && !isNaN(line)) out.push({ name: n, file, line });
  }
  return out;
}

function demangleAll(names: string[]): Map<string, string> {
  const m = new Map<string, string>();
  if (!names.length) return m;
  const r = spawnSync(join(LLVM, 'llvm-cxxfilt'), [], { input: names.join('\n') + '\n', encoding: 'utf8' });
  const outl = r.stdout.split('\n');
  names.forEach((n, i) => m.set(n, outl[i] ?? n));
  return m;
}
// "Foo::Bar(int, char*)" -> "Foo::Bar"; "operator new(unsigned int)" -> "operator new"
const baseName = (d: string) => {
  let depth = 0;
  for (let i = d.length - 1; i >= 0; i--) {
    if (d[i] === ')') depth++;
    else if (d[i] === '(') { depth--; if (depth === 0) return d.slice(0, i).trim(); }
  }
  return d.trim();
};

// ---------------------------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------------------------
const orig: Record<Binary, Original> = {
  mac: buildOriginal(loadPEF(new Uint8Array(readFileSync(installerPath)), 0)),
  launcher: buildOriginal(loadPEF(new Uint8Array(readFileSync(launcherPath)), 0)),
};
const LIB: Record<Binary, Record<number, string>> = { mac: LIBRARY_NAMES, launcher: LAUNCHER_LIBRARY_NAMES };

const units = listUnits();
const errors: string[] = [];   // gate
const notes: string[] = [];    // informative
const allMarks: Mark[] = [];
const unitText = new Map<string, string>();
for (const u of units) {
  const t = readFileSync(join(srcDir, u), 'latin1');
  unitText.set(u, t);
  const { marks, problems } = scanMarks(u, t);
  allMarks.push(...marks);
  errors.push(...problems);
}

// address checks: duplicates, function starts, global ranges
const byKey = new Map<string, Mark[]>();
for (const m of allMarks) {
  if (m.kind === 'declaration') continue;
  const k = `${m.binary}:${hex(m.addr)}`;
  byKey.set(k, [...(byKey.get(k) ?? []), m]);
}
for (const [k, ms] of byKey) if (ms.length > 1) errors.push(`duplicate address ${k}: ${ms.map(m => `${m.file}:${m.line}`).join(', ')}`);
const extraStarts: Record<Binary, number[]> = { mac: [], launcher: [] };
const badMark = new Set<Mark>();
for (const m of allMarks) {
  const o = orig[m.binary];
  const where = `${m.file}:${m.line}`;
  if (m.kind === 'declaration') {
    if (!o.derived.has(m.addr) && !acceptExtraStart(o, m.addr)) { errors.push(`${where}: declaration of ${m.binary} ${hex(m.addr)}, which is not a function start in the original`); badMark.add(m); }
  } else if (m.kind === 'function') {
    if (o.glue.has(m.addr) || m.addr === o.ptrGlue) { errors.push(`${where}: ${m.binary} ${hex(m.addr)} is linker glue, not a function of the program`); badMark.add(m); }
    else if (o.derived.has(m.addr)) { /* known start */ }
    else if (acceptExtraStart(o, m.addr)) { extraStarts[m.binary].push(m.addr); notes.push(`${where}: ${m.binary} ${hex(m.addr)} is not called or vectored in the original; accepted as a start by layout (the instruction before it ends a function)`); }
    else { errors.push(`${where}: ${m.binary} ${hex(m.addr)} is not a function start in the original`); badMark.add(m); }
  } else {
    const p = o.pef;
    if (!((m.addr >= p.dataBase && m.addr < p.dataEnd) || (m.addr >= o.codeProperEnd && m.addr < p.codeEnd))) {
      errors.push(`${where}: global ${m.binary} ${hex(m.addr)} is outside the data section and the literal pool`); badMark.add(m);
    }
  }
}
for (const b of ['mac', 'launcher'] as Binary[]) addStarts(orig[b], extraStarts[b]);
const reconstructed: Record<Binary, Set<number>> = { mac: new Set(), launcher: new Set() };
const globalsOf: Record<Binary, Set<number>> = { mac: new Set(), launcher: new Set() };
// names from the source text: the identifier before the parameter list -> address. Prototypes
// with an address name functions defined elsewhere; definitions are the fallback for a call into
// a unit whose object is missing (it did not compile), where the symbol table cannot help.
const declared = new Map<string, number>();
const defined = new Map<string, number>();
const dtorAddrs = new Set<number>(); // C++ destructors (Metrowerks' delete their object themselves)
const identOf = (text: string) => /([A-Za-z_~]\w*)\s*\(/.exec(text)?.[1];
for (const m of allMarks) {
  if (badMark.has(m)) continue;
  const id = m.kind !== 'global' ? identOf(m.text) : undefined;
  if (m.kind === 'declaration') {
    if (id) declared.set(id, m.addr);
    continue;
  }
  if (m.kind === 'function') {
    if (id && !defined.has(id)) defined.set(id, m.addr);
    if (id?.startsWith('~')) dtorAddrs.add(m.addr);
  }
  (m.kind === 'function' ? reconstructed : globalsOf)[m.binary].add(m.addr);
}

// compile
const work = args.get('work') ? resolve(args.get('work')!) : mkdtempSync(join(tmpdir(), 'si-structural-'));
// C library headers: SI_LIBC_INCLUDE, else the tree's compat/libc, else our own declarations
const treeLibc = existsSync(join(srcDir, 'compat', 'libc'));
const tree = join(work, 'tree'), objDir = join(work, 'obj');
const libcDir = process.env.SI_LIBC_INCLUDE ?? (treeLibc ? join(tree, 'compat', 'libc') : join(work, 'libc'));
rmSync(tree, { recursive: true, force: true });
mkdirSync(objDir, { recursive: true });
mirror(srcDir, tree, new Set(units));
if (!process.env.SI_LIBC_INCLUDE && !treeLibc) writeLibc(libcDir);
const CXXFLAGS = [
  '--target=powerpc-unknown-linux-gnu', '-std=c++17', '-O0', '-fno-exceptions', '-fno-rtti', '-fsigned-char',
  '-g', '-ffunction-sections', '-fno-asynchronous-unwind-tables', '-fno-builtin', '-fno-jump-tables', '-fno-pic', '-fno-pie',
  '-fno-threadsafe-statics', '-w',
  '-I', join(tree, 'Source'), '-I', join(tree, 'Mopaq'), '-I', join(tree, 'compat'), '-isystem', libcDir,
  ...['Source', 'Mopaq', 'Launcher'].map(d => `-fmacro-prefix-map=${join(tree, d)}/=`),
  ...(process.env.SI_CXXFLAGS ? process.env.SI_CXXFLAGS.split(/\s+/).filter(Boolean) : []),
];

type Obj = { unit: string; path: string; elf: Elf; funcs: Map<string, ElfSymbol>; subs: Sub[]; treePath: string };
const objs: Obj[] = [];
const failed: { unit: string; why: string }[] = [];
for (const u of units) {
  const marks = allMarks.filter(m => m.file === u);
  const tp = join(tree, u);
  writeFileSync(tp, patchMarks(unitText.get(u)!, marks), 'latin1');
  const o = join(objDir, u.replace(/[\/]/g, '_') + '.o');
  const r = spawnSync(join(LLVM, 'clang++'), [...CXXFLAGS, '-x', 'c++', '-c', tp, '-o', o], { encoding: 'utf8' });
  if (r.status !== 0) {
    const why = r.stderr.split('\n').filter(l => /error:/.test(l)).slice(0, 3).map(l => l.replace(tree + '/', '')).join(' | ') || r.stderr.slice(0, 300);
    failed.push({ unit: u, why });
    continue;
  }
  const elf = readElf(new Uint8Array(readFileSync(o)));
  objs.push({ unit: u, path: o, elf, funcs: objectFunctions(elf), subs: dwarfSubprograms(o), treePath: realpathSync(tp) });
}
for (const f of failed) errors.push(`${f.unit}: does not compile: ${f.why}`);

// map each mark to its symbol, and symbols to addresses
type Ours = { obj: Obj; sym: ElfSymbol };
const oursOf = new Map<Mark, Ours>();
const symAddr = new Map<string, number>();                 // external symbol -> address (both binaries)
const localAddr = new Map<Obj, Map<string, number>>();     // per object (static functions)
for (const ob of objs) {
  const lm = new Map<string, number>();
  localAddr.set(ob, lm);
  for (const m of allMarks.filter(x => x.file === ob.unit && x.kind === 'function' && !badMark.has(x))) {
    const sub = ob.subs.find(s => (s.file === ob.treePath || s.file.endsWith('/' + m.file)) && s.line >= m.declStart && s.line <= m.declEnd);
    if (!sub) { notes.push(`${m.file}:${m.line}: ${m.binary} ${hex(m.addr)} has no code in the object (not emitted)`); continue; }
    const sym = ob.funcs.get(sub.name);
    if (!sym) { notes.push(`${m.file}:${m.line}: ${m.binary} ${hex(m.addr)}: symbol ${sub.name} not in the object`); continue; }
    oursOf.set(m, { obj: ob, sym });
    // a constructor (C1/C2) or destructor (D0/D1/D2) has several symbols (complete/base object,
    // deleting): all are the one Metrowerks function
    // (only variants of the same kind: a constructor and the destructor of one class are two)
    const kind = /([CD])[0-2]E/.exec(sym.name)?.[1];
    const variants = kind ? (kind === 'C' ? ['C1E', 'C2E'] : ['D0E', 'D1E', 'D2E']).map(v => sym.name.replace(/[CD][0-2]E/, v)) : [sym.name];
    for (const v of variants) {
      const vs = ob.funcs.get(v);
      if (!vs && v !== sym.name) continue;
      lm.set(v, m.addr);
      if ((vs ?? sym).bind !== 0) symAddr.set(v, m.addr); // not STB_LOCAL
    }
  }
}
const allSyms = [...new Set(objs.flatMap(ob => ob.elf.symbols.map(s => s.name)).filter(Boolean))];
const demangled = demangleAll(allSyms);

// call keys
const keyOfOrig = (b: Binary, c: CallTarget): string | null => {
  if (c.kind === 'import') {
    const n = IMPORT_ALIASES[c.name] ?? c.name;
    const h = normaliseHelper(n);
    return h === undefined ? n : h;
  }
  if (c.kind === 'addr') {
    if (reconstructed[b].has(c.addr) || [...declared.values()].includes(c.addr)) return '@' + hex(c.addr);
    const lib = LIB[b][c.addr];
    if (lib) { const h = normaliseHelper(lib); return h === undefined ? lib : h; }
    return PENDING_MARK + hex(c.addr);
  }
  return c.name;
};
// Callees that are not reconstructed yet: on the original side an internal address no source
// marks (key `@?<addr>`), on ours a name that is no import, library function or helper (`=name`).
// A call list that is equal (as a multiset) once those are left out of both sides is `pending`,
// not `differ`.
const PENDING_MARK = '@?';
const externalNames = new Set<string>([
  ...(['mac', 'launcher'] as Binary[]).flatMap(b => orig[b].pef.imports.map(i => IMPORT_ALIASES[i.name] ?? i.name)),
  ...Object.values(LIBRARY_NAMES), ...Object.values(LAUNCHER_LIBRARY_NAMES),
]);
// Our functions without an address comment (`?name`) pair with them too: helpers the original
// has (template members, not yet marked) show up that way.
const isPendingKey = (k: string) => k.startsWith(PENDING_MARK) || k.startsWith('=') || k.startsWith('?');
const shownKey = (k: string) => k.startsWith(PENDING_MARK) ? '@' + k.slice(2) : k.startsWith('=') ? k.slice(1) : k;
// Metrowerks destructors take a flag and call operator delete themselves; `delete p` is one call
// to the destructor. Clang calls the destructor and then operator delete. So: in a destructor's
// own list the original's operator delete goes, and on our side an operator delete right after a
// destructor call (a marked one, or one of ours without an address) goes.
const isDtorKey = (k: string) => (k.startsWith('@') && dtorAddrs.has(parseInt(k.replace(/^@\??/, ''), 16))) || (k.startsWith('?') && k.includes('::~'));
const dropDtorDeletes = (l: string[]) => l.filter((k, i) => !(k === 'operator delete' && i > 0 && isDtorKey(l[i - 1])));
const keyOfOurs = (ob: Obj, c: CallTarget): string | null => {
  if (c.kind !== 'symbol') return null;
  const a = localAddr.get(ob)!.get(c.name) ?? symAddr.get(c.name);
  if (a !== undefined) return '@' + hex(a);
  const n = baseName(demangled.get(c.name) ?? c.name);
  const short = n.replace(/^.*::/, '');
  const d = declared.get(short) ?? (failed.length ? defined.get(short) : undefined);
  if (d !== undefined) return '@' + hex(d);
  const h = normaliseHelper(n);
  if (h !== undefined) return h;
  // a function of ours that carries no address comment
  if (objs.some(o2 => o2.funcs.has(c.name))) return '?' + n;
  return externalNames.has(n) ? n : '=' + n;
};

// Our call keys with every call to one of our functions without an address comment (`?name`)
// replaced by that function's own calls, recursively (at most four levels).
function expandHelpers(ob: Obj, cs: CallTarget[], depth: number): string[] {
  const out: string[] = [];
  for (const c of cs) {
    const k = keyOfOurs(ob, c);
    if (k === null) continue;
    const def = k.startsWith('?') && c.kind === 'symbol' && depth < 4 ? objs.find(o2 => o2.funcs.has(c.name)) : undefined;
    if (!def) { out.push(k); continue; }
    const f = objectFeatures(def.elf, def.funcs.get(c.name)!, (name, tail) => ({ kind: 'symbol', name, tail }));
    out.push(...expandHelpers(def, f.calls, depth + 1));
  }
  return out;
}

// Our line arguments (lines.ts), with our functions without an address comment expanded in place.
function ourLineArgs(ob: Obj, sym: ElfSymbol, depth: number): [string, string][] {
  return objectLineArgs(ob.elf, sym, n => baseName(demangled.get(n) ?? n), n => {
    if (depth >= 4 || keyOfOurs(ob, { kind: 'symbol', name: n, tail: false })?.startsWith('?') !== true) return null;
    const def = objs.find(o2 => o2.funcs.has(n));
    return def ? ourLineArgs(def, def.funcs.get(n)!, depth + 1) : null;
  });
}

// known differences
type Known = { key: string; field: string; reason: string; used: boolean };
const known: Known[] = [];
if (existsSync(knownPath)) {
  for (const l of readFileSync(knownPath, 'utf8').split('\n').slice(1)) {
    if (!l.trim() || l.startsWith('#')) continue;
    const [addr, field, reason] = l.split('\t');
    const a = addr.trim().toLowerCase();
    known.push({ key: a.includes(':') ? a : 'mac:' + a.padStart(8, '0'), field: field.trim(), reason: reason ?? '', used: false });
  }
}
const isKnown = (b: Binary, addr: number, field: string) => {
  const k = known.find(x => x.key === `${b}:${hex(addr)}` && x.field === field);
  if (k) k.used = true;
  return !!k;
};

// compare
type Row = {
  binary: Binary; addr: number; unit: string; where: string; name: string;
  calls: string; strings: string; jaccard: number | null;
  oc: string[]; uc: string[]; os: string[]; us: string[]; od: string[]; missingK: number[]; extraK: number[];
  oInd: number; uInd: number; oCond: number; uCond: number; gated: boolean; status: string;
  lines: string; ol: string[]; ul: string[];
};
let lineArgsCompared = 0;
const rows: Row[] = [];
const sameMultiset = (a: string[], b: string[]) => a.length === b.length && [...a].sort().join('\0') === [...b].sort().join('\0');
for (const m of allMarks) {
  if (m.kind !== 'function' || badMark.has(m)) continue;
  const o = orig[m.binary];
  const base = { binary: m.binary, addr: m.addr, unit: m.file, where: `${m.file}:${m.line}` };
  const ours = oursOf.get(m);
  const of: Features = originalFeatures(o, m.addr, globalsOf[m.binary]);
  const oc = of.calls.map(c => keyOfOrig(m.binary, c)).filter((x): x is string => x !== null);
  if (!ours) {
    rows.push({ ...base, name: '', calls: '-', strings: '-', jaccard: null, lines: '-', ol: [], ul: [], oc, uc: [], os: of.strings, us: [], od: of.optionalStrings, missingK: [], extraK: [],
      oInd: of.indirect, uInd: 0, oCond: of.condBranches, uCond: 0, gated: false, status: failed.some(f => f.unit === m.file) ? 'not compiled' : 'not emitted' });
    continue;
  }
  const uf = objectFeatures(ours.obj.elf, ours.sym, (name, tail) => ({ kind: 'symbol', name, tail }));
  const self = '@' + hex(m.addr);
  const uc = dropDtorDeletes(uf.calls.map(c => keyOfOurs(ours.obj, c)).filter((x): x is string => x !== null)).filter(k => k !== self);
  for (let k = oc.indexOf(self); k >= 0; k = oc.indexOf(self)) oc.splice(k, 1);
  if (dtorAddrs.has(m.addr)) {
    const n = (l: string[]) => l.filter(k => k === 'operator delete').length;
    if (n(oc) > n(uc)) oc.splice(oc.lastIndexOf('operator delete'), 1);
  }
  // pending: equal once the not-yet-reconstructed callees are left out of both sides (ours may
  // also have inlined one the original calls out of line)
  const pend = (l: string[]) => l.filter(k => !isPendingKey(k));
  // or: our helpers without an address replaced by their own calls (Metrowerks inlined them)
  const ucx = dropDtorDeletes(expandHelpers(ours.obj, uf.calls, 0)).filter(k => k !== self);
  const calls = oc.join('\0') === uc.join('\0') ? 'exact' : sameMultiset(oc, uc) ? 'same-set'
    : sameMultiset(pend(oc), pend(uc)) || sameMultiset(pend(oc), pend(ucx)) ? 'pending' : 'differ';
  // strings: every pool literal of the original must be referenced; ours may also reference the
  // original's data-section strings, nothing else
  const us = uf.strings;
  const strings = of.strings.every(s => us.includes(s)) && us.every(s => of.strings.includes(s) || of.optionalStrings.includes(s)) ? 'equal' : 'differ';
  const A = new Set(of.constants), B = new Set(uf.constants);
  const inter = [...A].filter(x => B.has(x)).length, uni = new Set([...A, ...B]).size;
  const jaccard = uni === 0 ? 1 : inter / uni;
  // the __LINE__ arguments of SMemAlloc/SMemFree, in call order (lines.ts)
  const [fs0, fe0] = functionRange(o, m.addr);
  const ol = originalLineArgs(o, fs0, fe0).map(([n, l]) => `${n}:${l}`);
  const ul = ourLineArgs(ours.obj, ours.sym, 0).map(([n, l]) => `${n}:${l}`);
  lineArgsCompared += Math.max(ol.length, ul.length);
  const lines = ol.join(' ') === ul.join(' ') && !ol.some(x => x.endsWith(':?')) ? 'equal' : 'differ';
  const linesGated = lines === 'differ' && !isKnown(m.binary, m.addr, 'lines');
  const callsGated = calls === 'differ' && !isKnown(m.binary, m.addr, 'calls');
  const stringsGated = strings === 'differ' && !isKnown(m.binary, m.addr, 'strings');
  rows.push({
    ...base, name: baseName(demangled.get(ours.sym.name) ?? ours.sym.name), calls, strings, jaccard, oc, uc, os: of.strings, us, od: of.optionalStrings,
    missingK: [...A].filter(x => !B.has(x)), extraK: [...B].filter(x => !A.has(x)),
    oInd: of.indirect, uInd: uf.indirect, oCond: of.condBranches, uCond: uf.condBranches,
    lines, ol, ul,
    gated: callsGated || stringsGated || linesGated,
    status: callsGated || stringsGated || linesGated ? 'FAIL' : (calls === 'differ' || strings === 'differ' || lines === 'differ') ? 'known' : 'ok',
  });
}
for (const k of known) if (!k.used) notes.push(`structural-known.tsv: ${k.key} ${k.field} matched nothing (stale?)`);

// coverage: the original's own functions without a reconstruction
const uncovered: { binary: Binary; addr: number }[] = [];
for (const b of ['mac', 'launcher'] as Binary[]) {
  const o = orig[b];
  for (const a of o.starts) {
    if (o.glue.has(a) || a === o.ptrGlue || a in LIB[b] || reconstructed[b].has(a)) continue;
    uncovered.push({ binary: b, addr: a });
  }
}

// the data check: marked globals against the original's initial bytes (data.ts)
const funcAddrOf = (ob: Obj, name: string): number | undefined => {
  const a = localAddr.get(ob)?.get(name) ?? symAddr.get(name);
  if (a !== undefined) return a;
  const short = baseName(demangled.get(name) ?? name).replace(/^.*::/, '');
  return declared.get(short) ?? defined.get(short);
};
const data = checkData({
  marks: allMarks.filter(m => m.kind === 'global' && !badMark.has(m)),
  objs, orig, llvm: LLVM, knownPath: dataKnownPath, surveyGlobals: args.get('globals'),
  funcAddr: (ob, name) => {
    // only a symbol that is a function somewhere (ours or a declared prototype)
    const isFunc = objs.some(o2 => o2.funcs.has(name)) || declared.has(baseName(demangled.get(name) ?? name).replace(/^.*::/, ''));
    return isFunc ? funcAddrOf(ob as Obj, name) : undefined;
  },
});
errors.push(...data.errors);
notes.push(...data.notes.filter(n => !n.startsWith('data check:')));
if (outPath) writeFileSync(outPath.replace(/\.tsv$/, '') + '-data.tsv', data.lines.join('\n') + '\n');

// ---------------------------------------------------------------------------------------------
// Output
// ---------------------------------------------------------------------------------------------
const fmtK = (x: number) => (x < 0 ? '-0x' + (-x).toString(16) : '0x' + x.toString(16));
const q = (s: string[]) => s.map(x => `"${x}"`).join(' ');
if (outPath) {
  const H = ['binary', 'address', 'source', 'name', 'status', 'calls', 'strings', 'const_jaccard', 'orig_calls', 'our_calls',
    'orig_strings', 'our_strings', 'orig_data_strings', 'const_missing', 'const_extra', 'indirect_orig', 'indirect_ours', 'cond_orig', 'cond_ours', 'lines', 'orig_lines', 'our_lines'];
  const lines = [H.join('\t')];
  for (const r of rows) lines.push([r.binary, hex(r.addr), r.where, r.name, r.status, r.calls, r.strings, r.jaccard === null ? '' : r.jaccard.toFixed(3),
    r.oc.map(shownKey).join(' '), r.uc.map(shownKey).join(' '), q(r.os), q(r.us), q(r.od), r.missingK.map(fmtK).join(' '), r.extraK.map(fmtK).join(' '),
    r.oInd, r.uInd, r.oCond, r.uCond, r.lines, r.ol.join(' '), r.ul.join(' ')].join('\t'));
  for (const u of uncovered) lines.push([u.binary, hex(u.addr), '', '', 'uncovered', '', '', '', '', '', '', '', '', '', '', '', '', '', '', '', '', ''].join('\t'));
  writeFileSync(outPath, lines.join('\n') + '\n');
}

if (!quiet) {
  for (const r of rows) {
    if (r.calls !== 'differ' && r.strings !== 'differ' && r.lines !== 'differ') continue;
    console.log(`${r.status === 'FAIL' ? 'FAIL' : 'known'} ${r.binary} ${hex(r.addr)} ${r.name} (${r.where})`);
    if (r.calls === 'differ') console.log(`  calls orig: ${r.oc.map(shownKey).join(' ')}\n  calls ours: ${r.uc.map(shownKey).join(' ')}`);
    if (r.lines === 'differ') console.log(`  lines orig: ${r.ol.join(' ')}\n  lines ours: ${r.ul.join(' ')}`);
    if (r.strings === 'differ') console.log(`  strings orig: ${q(r.os)}${r.od.length ? '  (data: ' + q(r.od) + ')' : ''}\n  strings ours: ${q(r.us)}`);
  }
  for (const n of notes) console.log('note: ' + n);
}
for (const e of errors) console.log('ERROR: ' + e);

// per-unit and total counts
const units2 = [...new Set(rows.map(r => r.unit))].sort();
const count = (rs: Row[]) => {
  const checked = rs.filter(r => r.jaccard !== null);
  const js = checked.map(r => r.jaccard!);
  return {
    marked: rs.length, checked: checked.length,
    exact: checked.filter(r => r.calls === 'exact').length, sameSet: checked.filter(r => r.calls === 'same-set').length,
    pending: checked.filter(r => r.calls === 'pending').length,
    cdiff: checked.filter(r => r.calls === 'differ').length, sEq: checked.filter(r => r.strings === 'equal').length,
    sDiff: checked.filter(r => r.strings === 'differ').length, j: js.length ? js.reduce((a, b) => a + b, 0) / js.length : NaN,
    fail: rs.filter(r => r.status === 'FAIL').length,
  };
};
console.log('\nunit\tfunctions\tchecked\tcalls exact/same-set/pending/differ\tstrings equal/differ\tmean const jaccard\tgated');
for (const u of units2) {
  const c = count(rows.filter(r => r.unit === u));
  console.log(`${u}\t${c.marked}\t${c.checked}\t${c.exact}/${c.sameSet}/${c.pending}/${c.cdiff}\t${c.sEq}/${c.sDiff}\t${isNaN(c.j) ? '-' : c.j.toFixed(3)}\t${c.fail}`);
}
const t = count(rows);
console.log(`total\t${t.marked}\t${t.checked}\t${t.exact}/${t.sameSet}/${t.pending}/${t.cdiff}\t${t.sEq}/${t.sDiff}\t${isNaN(t.j) ? '-' : t.j.toFixed(3)}\t${t.fail}`);
const own = (b: Binary) => orig[b].starts.filter(a => !orig[b].glue.has(a) && a !== orig[b].ptrGlue && !(a in LIB[b])).length;
console.log(`coverage: installer ${reconstructed.mac.size}/${own('mac')} own functions marked, launcher ${reconstructed.launcher.size}/${own('launcher')}; ` +
  `${uncovered.length} without a reconstruction${outPath ? ' (listed in the report)' : ''}; units not compiling: ${failed.length}`);

const lineRows = rows.filter(r => r.ol.length || r.ul.length);
console.log(`line arguments: ${lineArgsCompared} SMemAlloc/SMemFree line arguments compared in ${lineRows.length} functions, ${lineRows.filter(r => r.lines === 'differ').length} differ`);
console.log(data.notes.find(n => n.startsWith('data check:')) ?? '');

if (!flags.has('--keep-work') && !args.get('work')) rmSync(work, { recursive: true, force: true });
const gate = errors.length > 0 || rows.some(r => r.status === 'FAIL');
console.log(gate ? 'RESULT: FAIL' : 'RESULT: ok');
process.exit(gate ? 1 : 0);
