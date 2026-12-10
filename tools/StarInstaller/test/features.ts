// features.ts: per-function structural features, from the original PEF and from our ELF objects.
//
// Both sides reduce a function to the same record (Features):
//   calls      the direct calls in address order, each a CallTarget (an import name, an internal
//              address, or for our objects a symbol); an unconditional branch out of the function
//              to another function's start is a tail call and counts as a call
//   strings    the string literals the function references
//   constants  integer immediates of li/lis/addi/ori/oris/cmpwi/cmplwi that are values of the
//              source, not addresses: r1- and r2-based addi, offsets added to a register that holds
//              an address, and relocated instructions are left out, as are 0, 1 and -1. A lis
//              followed by ori/addi on the same register is one constant.
//   indirect   calls through a pointer: bl __ptr_glue (Metrowerks) or bctrl
//   condBranches  conditional branches (bc, conditional bclr/bcctr)
//
// The original side (buildOriginal, originalFeatures):
// - Function starts come from the binary itself: transition-vector targets (a relocated code word
//   followed by a relocated data word holding the TOC base), bl targets, the linker glue stubs and
//   __ptr_glue, and the main entry. The caller may add more (the addresses the sources claim) when
//   the layout allows a start there (acceptExtraStart). A function ends where the next start begins,
//   trailing zero words trimmed. The code proper ends after the last function; the rest of the code
//   section is the read-only literal pool.
// - Glue stub: `lwz r12,d(r2); stw r2,20(r1); lwz r0,0(r12); lwz r2,4(r12); mtctr r0; bctr` (24 bytes).
//   It is named after the import its TOC slot d is relocated to.
// - String literals: Metrowerks pools a unit's literals in the code section and reaches them via a
//   TOC slot that points at the pool (or at one literal), plus an addi offset. Registers are tracked
//   through the function (values reset at branch targets, except non-volatile registers written once,
//   as the survey's analyze.py does). A literal is referenced when a pool address that came from a TOC
//   load is formed by addi, passed in r3-r10 to a call, or stored with stw. A pointer loaded from a
//   data table is not a literal reference (our side would load it from .data too).
//
// Our side (readElf, objectFunctions, objectFeatures): the relocatable ELF that clang emits with
// -ffunction-sections. Calls are the R_PPC_REL24/PLTREL24/LOCAL24PC relocations (bl and tail b);
// strings are relocations into .rodata.str* sections; instructions carrying a relocation are
// addresses and give no constants.
//
// Normalisation (one place, NORMALISE below): helpers that one compiler calls and the other expands
// inline, or calls under another name, are mapped to a common name or dropped from the call lists.

import { decode, decodeRange, isLoad, isStore, type Insn } from './ppc.ts';
import { type PEF, cStringAt, read32 } from './pef.ts';

// ---------------------------------------------------------------------------------------------
// Tables
// ---------------------------------------------------------------------------------------------

// Statically linked library code in the installer: Metrowerks MSL C and runtime (class `msl` in the
// survey's funcs.tsv) and the third-party code linked into the app (class `other`: PKWARE DCL
// implode, the Internet Config glue, MoreFiles FSpGetFullPath, and the alias helpers). The original
// calls these by internal address; our sources call them by name. A call to one of these addresses
// compares by this name unless the address itself is reconstructed (then both sides compare as
// addresses). Names with `?` in the survey are descriptive and kept without the `?`; they are never
// called from reconstructed code.
export const LIBRARY_NAMES: Record<number, string> = {
  // MSL runtime (startup, 64-bit helpers)
  0x10000000: '__zero_back_chain', 0x10000010: '__start', 0x10000050: '__run_atexit_and_destroy_globals',
  0x10000078: '__div2u', 0x10000168: '__div2i', 0x1000029c: '__mod2u',
  // third-party code
  0x10000384: 'MemAlloc_wrapper', 0x10008578: 'PBXGetVolInfoSyncGlue', 0x100085f8: 'CreateAliasFile',
  0x100087e8: 'MakeAliasFileToTarget', 0x1000cb24: 'FSpGetFullPath',
  0x10010a24: 'implode', 0x10010cdc: 'WriteCmpData', 0x100110dc: 'FindRep', 0x100114f0: 'OutputBits',
  0x100115f0: 'FlushBuf', 0x10011694: 'SortBuffer', 0x10011760: 'pk_memcpy', 0x100117e4: 'pk_memset',
  0x10011868: 'ICStart', 0x1001195c: 'ICStop', 0x100119ec: 'ICGetComponentInstance', 0x100119f8: 'ICFindConfigFile',
  0x10011a68: 'ICGetPref', 0x10011af0: 'ICParseURL', 0x10011b90: 'ICLaunchURL',
  // MSL C (ctype, mbstring, mem, printf, string, strtoul, time, exit)
  0x10014b44: 'toupper', 0x10014b64: 'wcstombs', 0x10014ba0: 'memcpy', 0x10014e74: 'memmove', 0x1001513c: 'memset',
  0x1001516c: 'memchr', 0x10015198: '__fill_mem', 0x1001525c: 'parse_format', 0x10015a80: 'long2str',
  0x10015cc8: 'longlong2str', 0x10015fb4: '__round_decimal', 0x100160e4: 'float2str', 0x10016720: '__pformatter',
  0x10017408: '__StringWrite', 0x10017474: 'vsnprintf', 0x100174e0: 'vsprintf', 0x1001750c: 'sprintf',
  0x10017554: '__StringRead', 0x100175e4: 'strlen', 0x10017604: 'strcpy', 0x10017620: 'strncpy', 0x10017664: 'strcat',
  0x10017690: 'strcmp', 0x100176c4: 'strchr', 0x100176f4: 'strspn', 0x100177a8: 'strcspn', 0x1001785c: '__strtoul',
  0x10017b94: 'strtol', 0x10017c3c: 'time', 0x10017c74: '__get_time', 0x10017ca8: '__call_atexit', 0x10017d0c: 'exit',
  0x10017db4: '__exit',
};

// The launcher's Metrowerks runtime (class `msl` in the survey's funcs-launcher.tsv; the names are
// descriptive). Only main (0x1000001c) is the launcher's own code.
export const LAUNCHER_LIBRARY_NAMES: Record<number, string> = {
  0x10000000: '__sinit', 0x100004c0: '__register_fragment', 0x10000514: '__destroy_global_chain',
  0x10000568: '__zero_back_chain', 0x10000578: '__get_TOC', 0x10000584: '__start', 0x100005ec: 'exit',
};

// Compiler- and linker-inserted helpers. `null` drops the call from both sides' call lists (it says
// nothing about the source); a string renames it to a name both compilers share.
// - __ptr_glue: Metrowerks' indirect-call stub; counted as an indirect call instead.
// - register save/restore helpers (_savegpr_*/_restgpr_* and the FPR forms): prologue/epilogue code.
// - memcpy/memset: clang calls them for struct copies and zero-initialisation that Metrowerks
//   expands inline. An explicit memcpy/memset in the source is dropped too; that is the price.
// - 64-bit division: Metrowerks __div2u/__div2i/__mod2u/__mod2i, clang __udivdi3/__divdi3/
//   __umoddi3/__moddi3. Renamed to one name each, since both come from a 64-bit / or % in the source.
// - 64-bit shifts, multiplies and int<->float conversions: either compiler may expand them inline.
// - ctype: MSL's isdigit/toupper/... are macros over a character table in most units (inline
//   lookups, no call), functions in our libc headers. Dropped on both sides.
// - ByteSwap16/ByteSwap32: our Endian.h helpers for the byte swaps Metrowerks emits inline. They
//   are `static inline` and normally inlined; should one stay a call, it is dropped.
export function normaliseHelper(name: string): string | null | undefined {
  if (/^_(save|rest)(gpr|fpr)_\d+(_x|_l|_t)?$/.test(name) || /^__(save|restore)_(gpr|fpr)/.test(name)) return null;
  const table: Record<string, string | null> = {
    __ptr_glue: null, memcpy: null, memset: null,
    __div2u: '(udiv64)', __udivdi3: '(udiv64)', __div2i: '(sdiv64)', __divdi3: '(sdiv64)',
    __mod2u: '(umod64)', __umoddi3: '(umod64)', __mod2i: '(smod64)', __moddi3: '(smod64)',
    __shl2i: null, __shr2u: null, __shr2i: null, __ashldi3: null, __lshrdi3: null, __ashrdi3: null, __muldi3: null,
    __floatdidf: null, __floatundidf: null, __floatdisf: null, __floatundisf: null,
    __fixdfdi: null, __fixunsdfdi: null, __fixsfdi: null, __fixunssfdi: null,
    isalnum: null, isalpha: null, iscntrl: null, isdigit: null, isgraph: null, islower: null, isprint: null,
    ispunct: null, isspace: null, isupper: null, isxdigit: null, tolower: null, toupper: null,
    ByteSwap16: null, ByteSwap32: null,
    __cvt_fp2unsigned: null, __cvt_ull_dbl: null, __cvt_sll_dbl: null, __cvt_dbl_ull: null, __cvt_dbl_sll: null,
  };
  return name in table ? table[name] : undefined;
}

// Import names as Metrowerks mangles them (Storm exports the global allocation operators) mapped
// to the demangled base name clang's symbols give.
export const IMPORT_ALIASES: Record<string, string> = {
  __nw__FUl: 'operator new', __dl__FPv: 'operator delete', __nwa__FUl: 'operator new[]', __dla__FPv: 'operator delete[]',
};

// ---------------------------------------------------------------------------------------------
// Feature record
// ---------------------------------------------------------------------------------------------

// A direct call as seen in the code: an import (through glue), an internal address, or (ours) a
// symbol name. The driver turns each into a comparable key.
export type CallTarget =
  | { kind: 'import'; name: string; tail: boolean }
  | { kind: 'addr'; addr: number; tail: boolean }
  | { kind: 'symbol'; name: string; tail: boolean };

export type Features = {
  calls: CallTarget[];
  strings: string[];       // escaped text, in first-reference order, unique
  optionalStrings: string[];   // original only: optional strings (r2-relative data-section strings, unused pool bases)
  constants: number[];     // signed 32-bit, in order (with repeats)
  indirect: number;
  condBranches: number;
};

// Printable form of a literal's bytes (Mac Roman bytes >= 0x80 and control bytes as \xNN).
export function escapeBytes(b: Uint8Array): string {
  let s = '';
  for (const c of b) {
    if (c === 0x5c) s += '\\\\';
    else if (c === 0x22) s += '\\"';
    else if (c === 10) s += '\\n';
    else if (c === 13) s += '\\r';
    else if (c === 9) s += '\\t';
    else if (c >= 32 && c < 127) s += String.fromCharCode(c);
    else s += '\\x' + c.toString(16).padStart(2, '0');
  }
  return s;
}

// The constant filter shared by both sides. `isAddr(i)` marks instructions that produce an
// address (a TOC load or r2-based addi in the original, a relocated instruction in ours); their
// destination counts as an address register, and offsets added to an address register are not
// constants.
// `fp`: a frame-pointer register (clang at -O0 addresses locals through r31); its offsets are
// stack offsets like r1's.
export function collectConstants(insns: Insn[], isAddr: (i: Insn) => boolean, fp = -1): number[] {
  const out: number[] = [];
  const addrRegs = new Set<number>();
  // reg -> a lis value awaiting ori/addi: its index in out, its value, and whether a low half has
  // already been combined into it (then a further combination is a constant of its own)
  const pendingLis = new Map<number, { idx: number; hi: number; used: boolean }>();
  const combine = (reg: number, f: (hi: number) => number) => {
    const p = pendingLis.get(reg)!;
    if (p.used) out.push(f(p.hi) | 0); else { out[p.idx] = f(p.hi) | 0; p.used = true; }
  };
  const keep = (v: number) => { const x = v | 0; return x !== 0 && x !== 1 && x !== -1; };
  for (const i of insns) {
    let dest: number | undefined;
    let destAddr = false;
    let lisIdx: number | undefined;
    if (isAddr(i)) {
      dest = i.writes[0];
      destAddr = true;
    } else if (i.op === 'li') {
      dest = i.rD; out.push(i.imm! | 0);
    } else if (i.op === 'lis') {
      dest = i.rD; lisIdx = out.length; out.push(i.imm! | 0);
    } else if (i.op === 'addi') {
      dest = i.rD;
      if (i.rA === 1 || i.rA === fp || i.rA === 2 || addrRegs.has(i.rA!)) destAddr = i.rA === 2 || addrRegs.has(i.rA!);
      else if (pendingLis.has(i.rA!)) combine(i.rA!, hi => hi + i.imm!);
      else out.push(i.imm! | 0);
    } else if (i.op === 'addis') {
      dest = i.rD; destAddr = addrRegs.has(i.rA!);
    } else if (i.op === 'ori' || i.op === 'oris') {
      dest = i.rA;
      if (i.op === 'ori' && pendingLis.has(i.rD!)) combine(i.rD!, hi => hi | i.imm!);
      else if (!addrRegs.has(i.rD!)) out.push(i.imm! | 0);
      else destAddr = true;
    } else if (i.op === 'cmpwi' || i.op === 'cmplwi') {
      out.push(i.imm! | 0);
    } else if (i.op === 'mr' || i.op === 'mr.') {
      dest = i.rD; destAddr = addrRegs.has(i.rA!);
    }
    for (const r of i.writes) { addrRegs.delete(r); pendingLis.delete(r); }
    if (dest !== undefined) {
      if (destAddr) addrRegs.add(dest);
      if (lisIdx !== undefined) pendingLis.set(dest, { idx: lisIdx, hi: out[lisIdx], used: false });
    }
    if (i.link || i.op === 'bl') for (const r of [0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12]) { addrRegs.delete(r); pendingLis.delete(r); }
  }
  return out.filter(keep);
}

const countCond = (insns: Insn[]) => insns.filter(i => i.conditional).length;

// ---------------------------------------------------------------------------------------------
// The original
// ---------------------------------------------------------------------------------------------

export type Original = {
  pef: PEF;
  insns: Map<number, Insn>;           // code proper, by address
  codeProperEnd: number;              // start of the literal pool
  glue: Map<number, string>;          // stub address -> import name
  ptrGlue: number | null;
  tvecTargets: Map<number, number>;   // code address -> transition vector address
  blTargets: Set<number>;
  starts: number[];                   // sorted function starts (derived + accepted extra)
  derived: Set<number>;               // starts the binary itself shows
  entry: number | null;
};

const insnAt = (o: { insns: Map<number, Insn> }, a: number) => o.insns.get(a);

export function buildOriginal(pef: PEF): Original {
  const insns = new Map<number, Insn>();
  for (const i of decodeRange(pef.code, 0, pef.code.length, pef.codeBase)) insns.set(i.addr, i);
  const toc = pef.toc;
  const glue = new Map<number, string>();
  let ptrGlue: number | null = null;
  for (let a = pef.codeBase; a + 24 <= pef.codeEnd; a += 4) {
    const s = [0, 1, 2, 3, 4, 5].map(k => insns.get(a + 4 * k)!);
    if (s[0].op === 'lwz' && s[0].rD === 12 && s[0].rA === 2 && s[1].op === 'stw' && s[1].rD === 2 && s[1].rA === 1 && s[1].imm === 20 &&
        s[2].op === 'lwz' && s[2].rD === 0 && s[2].rA === 12 && s[2].imm === 0 && s[3].op === 'lwz' && s[3].rD === 2 && s[3].rA === 12 && s[3].imm === 4 &&
        s[4].op === 'mtctr' && s[5].op === 'bcctr' && !s[5].conditional && !s[5].link) {
      const off = (pef.toc - pef.dataBase) + s[0].imm!;
      const r = pef.relocs.get(off);
      const name = r && r.kind === 'import' ? pef.imports[r.importIndex].name : `toc+0x${s[0].imm!.toString(16)}`;
      glue.set(a, name);
    }
  }
  for (let a = pef.codeBase; a + 20 <= pef.codeEnd; a += 4) {
    const s = [0, 1, 2, 3, 4].map(k => insns.get(a + 4 * k)!);
    if (s[0].op === 'lwz' && s[0].rD === 0 && s[0].rA === 12 && s[0].imm === 0 && s[1].op === 'stw' && s[1].rD === 2 && s[1].rA === 1 &&
        s[2].op === 'mtctr' && s[3].op === 'lwz' && s[3].rD === 2 && s[3].rA === 12 && s[3].imm === 4 && s[4].op === 'bcctr' && !s[4].link) ptrGlue = a;
  }
  // transition vectors: a code relocation followed by a data relocation whose value is the TOC base
  const tvecTargets = new Map<number, number>();
  for (const [off, r] of pef.relocs) {
    const nx = pef.relocs.get(off + 4);
    if (r.kind === 'code' && nx && nx.kind === 'data' && nx.target === toc) tvecTargets.set(r.target, pef.dataBase + off);
  }
  let entry: number | null = null;
  if (pef.main) {
    const v = read32(pef, pef.dataBase + pef.main.offset);
    if (v !== null) entry = v;
  }
  const blTargets = new Set<number>();
  for (const i of insns.values()) if (i.op === 'bl' && i.target! >= pef.codeBase && i.target! < pef.codeEnd) blTargets.add(i.target!);

  // the end of the code proper: from the last known start to its first unconditional terminator
  const known = new Set<number>([...glue.keys(), ...tvecTargets.keys(), ...blTargets]);
  if (ptrGlue !== null) known.add(ptrGlue);
  if (entry !== null) known.add(entry);
  let last = Math.max(...known);
  let codeProperEnd = pef.codeEnd;
  for (let a = last; a < pef.codeEnd; a += 4) {
    const i = insns.get(a)!;
    if ((i.op === 'bclr' || i.op === 'bcctr') && !i.conditional && !i.link) { codeProperEnd = a + 4; break; }
  }
  const derived = new Set([...known].filter(a => a < codeProperEnd));
  const o: Original = { pef, insns, codeProperEnd, glue, ptrGlue, tvecTargets, blTargets, starts: [], derived, entry };
  o.starts = [...derived].sort((x, y) => x - y);
  return o;
}

const isTerminator = (i: Insn | undefined) =>
  !!i && ((i.op === 'bclr' || i.op === 'bcctr') && !i.conditional && !i.link || i.op === 'b');

// Can `a` start a function although the binary shows no call or vector to it (a function reached
// only by a tail branch, or not at all)? Only when the instruction before it ends a function (an
// unconditional blr/bctr/b, or zero padding) and no branch inside the enclosing function lands on it.
export function acceptExtraStart(o: Original, a: number): boolean {
  if (a & 3 || a <= o.pef.codeBase || a >= o.codeProperEnd || o.derived.has(a)) return o.derived.has(a);
  const prev = o.insns.get(a - 4);
  if (!(isTerminator(prev) || prev?.word === 0)) return false;
  const lo = o.starts.filter(s => s < a).pop() ?? o.pef.codeBase;
  const hi = o.starts.find(s => s > a) ?? o.codeProperEnd;
  for (let x = lo; x < hi; x += 4) {
    const i = o.insns.get(x)!;
    if ((i.op === 'b' || i.op === 'bc') && i.target === a) return false;
  }
  return true;
}

export function addStarts(o: Original, extra: number[]) {
  o.starts = [...new Set([...o.starts, ...extra])].sort((x, y) => x - y);
}

// [start, end) of the function at `a` (trailing zero words trimmed).
export function functionRange(o: Original, a: number): [number, number] {
  const k = o.starts.indexOf(a);
  let e = k >= 0 && k + 1 < o.starts.length ? o.starts[k + 1] : o.codeProperEnd;
  if (e > o.codeProperEnd) e = o.codeProperEnd;
  while (e > a + 4 && o.insns.get(e - 4)?.word === 0) e -= 4;
  return [a, e];
}

// A tracked register value. lit: the value came from a TOC slot (a literal reference); base: it
// is the slot's value itself, not yet offset by an addi.
type Val = { kind: 'imm' | 'addr'; v: number; lit: boolean; base: boolean };
const sameVal = (x: Val, y: Val) => x.kind === y.kind && x.v === y.v && x.lit === y.lit && x.base === y.base;

// Metrowerks also takes r2-relative addresses of strings in the data section (`addi rX,r2,off`):
// "(listfile)" in MPQAPI.cpp, "INF"/"NaN" in MSL, and the templates of local char arrays
// ("DF. "/"RF. "). Some are literals, some are const arrays or initialisers, which on our side are
// not .rodata.str references. They are optional strings: our side may reference them or not. An
// address the sources mark as a global (`globals`) is never one.
const printable = (b: Uint8Array) => b.length > 0 && b.some(c => c >= 32 && c < 127) &&
  b.every(c => (c >= 32 && c < 127) || c === 9 || c === 10 || c === 13 || c >= 0xa0);

// The text of a literal, with Pascal strings in one canonical form `\p<text>` on both sides.
// Metrowerks pools Pascal literals ("\p...") without a terminating NUL, so the C string read at
// one runs into the next literal; clang's carry a NUL. A string is Pascal when its first byte is a
// length that fits (below 0x20 and within the bytes read, or exactly the bytes read). The original
// also forms `str+1` (the text after the length byte) as a constant: an address whose preceding
// byte is such a length gives the same canonical text. `prev` is that preceding byte (original only).
export function literalText(b: Uint8Array, prev = 0): string {
  const n = b[0];
  if (b.length >= 1 && n >= 1 && ((n < 0x20 && n <= b.length - 1) || n === b.length - 1))
    return '\\p' + escapeBytes(b.subarray(1, 1 + n));
  if (prev >= 1 && prev < 0x20 && prev <= b.length) return '\\p' + escapeBytes(b.subarray(0, prev));
  return escapeBytes(b);
}

export function originalFeatures(o: Original, start: number, globals: Set<number> = new Set()): Features {
  const { pef } = o;
  const [a0, a1] = functionRange(o, start);
  const inPool = (x: number) => x >= o.codeProperEnd && x < pef.codeEnd;
  const toc = pef.toc;
  const at = (a: number) => o.insns.get(a)!;

  // basic blocks: leaders are the entry, in-function branch targets, the instruction after a
  // branch, and jump-table targets (relocated code pointers into the function)
  const leaders = new Set<number>([a0]);
  for (let a = a0; a < a1; a += 4) {
    const i = at(a);
    if ((i.op === 'b' || i.op === 'bc') && i.target! >= a0 && i.target! < a1) leaders.add(i.target!);
    if ((i.op === 'b' || i.op === 'bc' || i.op === 'bclr' || i.op === 'bcctr') && a + 4 < a1) leaders.add(a + 4);
  }
  for (const r of pef.relocs.values()) if (r.kind === 'code' && r.target > a0 && r.target < a1) leaders.add(r.target);
  const starts = [...leaders].sort((x, y) => x - y);
  const blockEnd = new Map<number, number>();
  starts.forEach((s, k) => blockEnd.set(s, k + 1 < starts.length ? starts[k + 1] : a1));
  const succs = (s: number): number[] => {
    const e = blockEnd.get(s)!;
    const last = at(e - 4);
    const out: number[] = [];
    const inRange = (t: number) => t >= a0 && t < a1;
    if (last.op === 'b') { if (inRange(last.target!)) out.push(last.target!); return out; }
    if (last.op === 'bc' && inRange(last.target!)) out.push(last.target!);
    if ((last.op === 'bclr' || last.op === 'bcctr') && !last.conditional && !last.link) return out;
    if (e < a1) out.push(e);
    return out;
  };

  // results, filled only in the final pass
  const calls: CallTarget[] = [];
  const required: string[] = [];
  const optional: string[] = [];
  const baseArgs: number[] = [];       // pool bases seen as call arguments or stored
  const addiBases = new Set<number>(); // pool bases that an addi offsets
  let indirect = 0;
  const textAt = (x: number) => {
    const b = cStringAt(pef, x);
    if (!b) return null;
    const prev = inPool(x - 1) ? pef.code[x - 1 - pef.codeBase] : 0;
    return literalText(b, prev);
  };
  const push = (l: string[], t: string | null) => { if (t !== null && !l.includes(t)) l.push(t); };
  const callTarget = (t: number, tail: boolean): CallTarget | null => {
    if (o.glue.has(t)) return { kind: 'import', name: o.glue.get(t)!, tail };
    if (t === o.ptrGlue) return null;
    return { kind: 'addr', addr: t, tail };
  };
  // a literal used by value (call argument, stored): offset ones were recorded at their addi
  // A pool string loaded from a data table (the type-name records of Storm's TSList templates:
  // "_LISTFILEENTRY", "_ARCHIVE") is optional: our side may pass the literal directly.
  const used = (v: Val | undefined, emit: boolean) => {
    if (!emit || !v || v.kind !== 'addr' || !inPool(v.v)) return;
    if (!v.lit) push(optional, textAt(v.v));
    else if (v.base) baseArgs.push(v.v); else push(required, textAt(v.v));
  };

  // one instruction's effect on the register state; with emit, also record the features
  const step = (i: Insn, st: Map<number, Val>, emit: boolean) => {
    let handled: number | undefined;
    let nv: Val | undefined;
    switch (i.op) {
      case 'li': case 'lis':
        handled = i.rD; nv = { kind: 'imm', v: i.imm! >>> 0, lit: false, base: false }; break;
      case 'addi': case 'addis': {
        handled = i.rD;
        if (i.rA === 2) {
          const x = (toc + i.imm!) >>> 0;
          nv = { kind: 'addr', v: x, lit: false, base: false };
          if (emit && i.op === 'addi' && x >= pef.dataBase && !globals.has(x)) {
            const b = cStringAt(pef, x);
            if (b && printable(b)) push(optional, escapeBytes(b));
          }
        } else if (i.rA !== 1) {
          const s = st.get(i.rA!);
          if (s) nv = { kind: s.kind, v: (s.v + i.imm!) >>> 0, lit: s.lit, base: false };
          if (emit && s && s.lit && s.base) addiBases.add(s.v);
          if (emit && nv && nv.lit && i.op === 'addi' && inPool(nv.v)) push(required, textAt(nv.v));
        }
        break;
      }
      case 'ori': case 'oris': {
        handled = i.rA;
        const s = st.get(i.rD!);
        if (s && s.kind === 'imm') nv = { kind: 'imm', v: (s.v | i.imm!) >>> 0, lit: false, base: false };
        break;
      }
      case 'mr': case 'mr.':
        handled = i.rD; nv = st.get(i.rA!); break;
      case 'bl': case 'b': {
        if (i.op === 'b' && i.target! >= a0 && i.target! < a1) break;
        if (emit) {
          const t = callTarget(i.target!, i.op === 'b');
          if (t) calls.push(t); else indirect++;
          for (let r = 3; r <= 10; r++) used(st.get(r), emit);
        }
        break;
      }
      case 'bcctrl': if (emit) indirect++; break;
      default:
        if (isLoad(i) || isStore(i)) {
          let addr: number | undefined;
          if (i.rA === 2) addr = (toc + i.imm!) >>> 0;
          else if (i.rA !== 0) { const s = st.get(i.rA!); if (s && s.kind === 'addr') addr = (s.v + i.imm!) >>> 0; }
          if (i.op === 'lwz') {
            handled = i.rD;
            if (addr !== undefined && addr >= pef.dataBase && addr < pef.dataEnd) {
              const r = pef.relocs.get(addr - pef.dataBase);
              if (r) nv = { kind: 'addr', v: r.target, lit: i.rA === 2, base: i.rA === 2 };
            }
          }
          if (i.op === 'stw') used(st.get(i.rD!), emit);
        }
    }
    for (const r of i.writes) if (r !== handled) st.delete(r);
    if (handled !== undefined) { if (nv) st.set(handled, nv); else st.delete(handled); }
    if (i.op === 'bl' || i.op === 'bcctrl' || i.op === 'bclrl') for (const r of [0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12]) st.delete(r);
  };

  // forward dataflow to a fixpoint: a register keeps a value at a block start only when every
  // incoming path agrees on it
  const inState = new Map<number, Map<number, Val>>([[a0, new Map()]]);
  const work = [a0];
  for (let guard = 0; work.length && guard < 50 * starts.length; guard++) {
    const s = work.shift()!;
    const st = new Map(inState.get(s)!);
    for (let a = s; a < blockEnd.get(s)!; a += 4) step(at(a), st, false);
    for (const t of succs(s)) {
      const old = inState.get(t);
      if (!old) { inState.set(t, new Map(st)); work.push(t); continue; }
      let changed = false;
      for (const [r, v] of old) { const w = st.get(r); if (!w || !sameVal(v, w)) { old.delete(r); changed = true; } }
      if (changed && !work.includes(t)) work.push(t);
    }
  }
  // the final pass, in address order (blocks no path reaches, e.g. switch cases reached only
  // through bctr when the table is not relocated, start with no known values)
  for (const s of starts) {
    const st = new Map(inState.get(s) ?? []);
    for (let a = s; a < blockEnd.get(s)!; a += 4) step(at(a), st, true);
  }
  // a pool base passed on unchanged is the pool's first literal, unless the function only uses
  // the base to reach other literals (then it is a leftover argument register: optional)
  for (const x of baseArgs) push(addiBases.has(x) ? optional : required, textAt(x));
  const strings = required;
  const optionalStrings = optional.filter(t => !required.includes(t));

  const body: Insn[] = [];
  for (let a = a0; a < a1; a += 4) body.push(at(a));
  const isAddr = (i: Insn) => (i.op === 'lwz' && i.rA === 2) || ((i.op === 'addi' || i.op === 'addis') && i.rA === 2);
  return { calls, strings, optionalStrings, constants: collectConstants(body, isAddr), indirect, condBranches: countCond(body) };
}

// ---------------------------------------------------------------------------------------------
// Our objects: ELF32 big-endian relocatable files
// ---------------------------------------------------------------------------------------------

export type ElfSection = { index: number; name: string; type: number; offset: number; size: number; link: number; info: number; data: Uint8Array };
export type ElfSymbol = { index: number; name: string; value: number; size: number; type: number; bind: number; shndx: number };
export type ElfReloc = { offset: number; type: number; sym: number; addend: number };
export type Elf = { sections: ElfSection[]; symbols: ElfSymbol[]; relocs: Map<number, ElfReloc[]> }; // relocs by target section index

export const R_PPC = { ADDR32: 1, ADDR16_LO: 4, ADDR16_HI: 5, ADDR16_HA: 6, REL24: 10, REL14: 11, PLTREL24: 18, LOCAL24PC: 23 };
const CALL_RELOCS = new Set([R_PPC.REL24, R_PPC.PLTREL24, R_PPC.LOCAL24PC]);

export function readElf(buf: Uint8Array): Elf {
  if (buf[0] !== 0x7f || buf[1] !== 0x45 || buf[4] !== 1 || buf[5] !== 2) throw new Error('not a 32-bit big-endian ELF file');
  const u32 = (o: number) => ((buf[o] << 24) | (buf[o + 1] << 16) | (buf[o + 2] << 8) | buf[o + 3]) >>> 0;
  const u16 = (o: number) => (buf[o] << 8) | buf[o + 1];
  const shoff = u32(0x20), shentsize = u16(0x2e), shnum = u16(0x30), shstrndx = u16(0x32);
  const raw = [];
  for (let i = 0; i < shnum; i++) {
    const o = shoff + i * shentsize;
    raw.push({ name: u32(o), type: u32(o + 4), offset: u32(o + 16), size: u32(o + 20), link: u32(o + 24), info: u32(o + 28) });
  }
  const strAt = (sec: { offset: number }, off: number) => {
    let e = sec.offset + off;
    while (buf[e]) e++;
    return new TextDecoder('latin1').decode(buf.subarray(sec.offset + off, e));
  };
  const sections: ElfSection[] = raw.map((s, i) => ({
    index: i, name: strAt(raw[shstrndx], s.name), type: s.type, offset: s.offset, size: s.size, link: s.link, info: s.info,
    data: s.type === 8 ? new Uint8Array(s.size) : buf.subarray(s.offset, s.offset + s.size), // SHT_NOBITS
  }));
  const symbols: ElfSymbol[] = [];
  const symtab = sections.find(s => s.type === 2);
  if (symtab) {
    const strtab = sections[symtab.link];
    for (let k = 0; k * 16 < symtab.size; k++) {
      const o = symtab.offset + k * 16;
      const info = buf[o + 12];
      symbols.push({ index: k, name: strAt(strtab, u32(o)), value: u32(o + 4), size: u32(o + 8), type: info & 0xf, bind: info >> 4, shndx: u16(o + 14) });
    }
  }
  const relocs = new Map<number, ElfReloc[]>();
  for (const s of sections) {
    if (s.type !== 4 && s.type !== 9) continue; // SHT_RELA, SHT_REL
    const ent = s.type === 4 ? 12 : 8;
    const list: ElfReloc[] = [];
    for (let k = 0; k * ent < s.size; k++) {
      const o = s.offset + k * ent;
      const info = u32(o + 4);
      list.push({ offset: u32(o), type: info & 0xff, sym: info >>> 8, addend: s.type === 4 ? (u32(o + 8) | 0) : 0 });
    }
    relocs.set(s.info, [...(relocs.get(s.info) ?? []), ...list].sort((x, y) => x.offset - y.offset));
  }
  return { sections, symbols, relocs };
}

// The function symbols of an object, by name.
export function objectFunctions(elf: Elf): Map<string, ElfSymbol> {
  const m = new Map<string, ElfSymbol>();
  for (const s of elf.symbols) if (s.type === 2 && s.shndx > 0 && s.shndx < 0xff00) m.set(s.name, s);
  return m;
}

// Features of one function symbol. `symbolTarget(name)` turns a called symbol into a CallTarget
// (the driver resolves reconstructed functions to their original address).
export function objectFeatures(elf: Elf, fn: ElfSymbol, symbolTarget: (name: string, tail: boolean) => CallTarget): Features {
  const sec = elf.sections[fn.shndx];
  const lo = fn.value, hi = fn.value + fn.size;
  const body = decodeRange(sec.data, lo, fn.size, lo);
  const rel = (elf.relocs.get(fn.shndx) ?? []).filter(r => r.offset >= lo && r.offset < hi);
  const relocated = new Set<number>();
  for (const r of rel) relocated.add(r.offset & ~3);
  const calls: CallTarget[] = [];
  const strings: string[] = [];
  for (const r of rel) {
    const sym = elf.symbols[r.sym];
    if (CALL_RELOCS.has(r.type)) {
      const insn = decode(((sec.data[r.offset & ~3] << 24) | (sec.data[(r.offset & ~3) + 1] << 16) | (sec.data[(r.offset & ~3) + 2] << 8) | sec.data[(r.offset & ~3) + 3]) >>> 0, r.offset & ~3);
      // a call to a local function is relocated against its section (STT_SECTION) plus an offset:
      // name it by the function symbol at that offset
      let name = sym.name;
      if (sym.type === 3) {
        const f = elf.symbols.find(x => x.type === 2 && x.shndx === sym.shndx && x.value === r.addend);
        name = f ? f.name : elf.sections[sym.shndx].name;
      }
      calls.push(symbolTarget(name, insn.op === 'b'));
      continue;
    }
    // a string literal: a reference into a mergeable string section
    if (sym.shndx > 0 && sym.shndx < elf.sections.length) {
      const ts = elf.sections[sym.shndx];
      if (ts.name.startsWith('.rodata.str')) {
        const off = sym.value + r.addend;
        let e = off;
        while (e < ts.data.length && ts.data[e] !== 0) e++;
        const s = literalText(ts.data.subarray(off, e));
        if (!strings.includes(s)) strings.push(s);
      }
    }
  }
  const indirect = body.filter(i => i.op === 'bcctrl').length;
  const fp = body.some(i => i.op === 'mr' && i.rD === 31 && i.rA === 1) ? 31 : -1;
  return { calls, strings, optionalStrings: [], constants: collectConstants(body, i => relocated.has(i.addr), fp), indirect, condBranches: countCond(body) };
}
