#!/usr/bin/env node
// lint-literal-sizes: count decompiler-folded size literals that should be sizeof/offsetof.
//
//  (a) literal sizes passed to memset/memcpy/memmove/ZeroMemory/CopyMemory/FillMemory,
//      SMemZero/SMemFill/SMemCopy/SMemAlloc/SMemReAlloc, D2_ALLOC_AT/D2_ALLOC_POOL_AT/
//      D2_REALLOC_POOL_AT and Fog::Memory::Alloc*Memory (a literal >= 2 outside sizeof()).
//  (b) byte-offset pointer arithmetic whose result is reinterpreted as another type:
//      (T*)((char*)p + 0x24), *(T*)((uint8_t*)&x + 8), (T*)((intptr_t)p + 0x10), ((char*)p)[0x24],
//      and (T*)(n + 0x20) where this file declares n as a pointer-width integer (intptr_t n).
//  (c) byte strides: (char*)p + i * 0x18, and `p += 0x18` on a pointer this file declares as a
//      byte pointer (char/uint8_t/BYTE/unsigned char).
//  (d) an integer used as a pointer, the 64-bit truncation class:
//      (T*)(n + 0x18) / *(int32_t*)(nParam + 0x18) where n is integer-named (Hungarian n/dw/u/i/w/l
//      prefix, or a Ghidra iVar/uVar/param_N) or declared in this file with an integer type and
//      never as a pointer or an array (pointer-width intptr_t names stay in (b)); and a pointer loaded through
//      a 32-bit integer: (T*)(uintptr_t)*(uint32_t*)(...) or (T*)*(DWORD*)(...). On 32-bit these
//      are the same bytes; on 64-bit the address is cut to 32 bits. The fix is the real pointer
//      type for the variable or the field it was loaded from.
//  (e) a buffer size passed as a literal to a string/IO call where the buffer argument is an array
//      declared with that length (or that length - 1): strncpy(sz, s, 0x400) on char sz[0x400],
//      win2Unicode(wsz, sz, 0x80) on uint16_t wsz[0x80]. The fix is _countof(sz) / sizeof(sz)
//      (minus one where the call keeps room for the terminator).
//  (f) a loop bound written as a literal that equals the declared length of an array the loop
//      indexes with its counter: for (i = 0; i < 0x10; i++) a[i] ... on T a[0x10]. The fix is
//      _countof(a).
//  Array lengths come from declarations with a literal (or #define'd literal) length anywhere in the
//  scanned tree; a name this file declares itself is judged by this file's declarations only.
//
// usage (from the repository root):
//   node Redivivus/tools/lint/literal-sizes.mjs [root] [--verbose] [--class a|b|c|d|e|f]
//   node Redivivus/tools/lint/literal-sizes.mjs --baseline Redivivus/tools/lint/literal-sizes.baseline.tsv
//       the gate: exit 1 if any file's count went above its baseline row (a file with no row
//       has a baseline of 0), so the total can only go down
//   node Redivivus/tools/lint/literal-sizes.mjs --write-baseline Redivivus/tools/lint/literal-sizes.baseline.tsv
//       after a change that lowered counts, so the lower numbers become the new ceiling
// root defaults to the current directory; scans root/Source, root/Redivivus and root/3rdparty
// (the vendored code the oracle compiles: crashy, zlib, blast, Storm's PKWARE; not test or
// tooling libraries such as doctest, stb, libbacktrace).
// The fix for a hit: sizeof(T), offsetof(T, field), the real field, array indexing or _countof, with
// static_assert(sizeof(void*) != 4 || sizeof(T) == 0xNN) next to the type. A byte offset into a raw
// buffer (packet, file image) that really is one stays and keeps its row in the baseline.
import fs from 'node:fs';
import path from 'node:path';

const argv = process.argv.slice(2);
let root = '.', baseline = null, writeBaseline = null, verbose = false, onlyCls = null;
for (let i = 0; i < argv.length; i++) {
  const a = argv[i];
  if (a === '--baseline') baseline = argv[++i];
  else if (a === '--write-baseline') writeBaseline = argv[++i];
  else if (a === '--verbose' || a === '-v') verbose = true;
  else if (a === '--class') onlyCls = argv[++i];
  else if (a === '-h' || a === '--help') { console.log(fs.readFileSync(new URL(import.meta.url)).toString().split('\n').filter((l) => l.startsWith('//')).map((l) => l.slice(3)).join('\n')); process.exit(0); }
  else root = a;
}

function walk(dir, acc) {
  let ents;
  try { ents = fs.readdirSync(dir, { withFileTypes: true }); } catch { return acc; }
  for (const e of ents) {
    const p = path.join(dir, e.name);
    if (e.isDirectory()) { if (!/^(crt|CRT|vc6|doctest|stb|libbacktrace|implibs)$/.test(e.name)) walk(p, acc); }
    else if (/\.(cpp|h|hpp|inl|c)$/.test(e.name)) acc.push(p);
  }
  return acc;
}

function strip(src) {
  const o = src.split('');
  const n = src.length;
  const blank = (a, b) => { for (let k = a; k < b; k++) if (o[k] !== '\n') o[k] = ' '; };
  let i = 0;
  while (i < n) {
    const c = src[i], d = src[i + 1];
    if (c === '/' && d === '/') { const e = src.indexOf('\n', i); const end = e < 0 ? n : e; blank(i, end); i = end; continue; }
    if (c === '/' && d === '*') { const e = src.indexOf('*/', i + 2); const end = e < 0 ? n : e + 2; blank(i, end); i = end; continue; }
    if (c === '"' || c === "'") { let j = i + 1; while (j < n && src[j] !== c && src[j] !== '\n') { if (src[j] === '\\') j++; j++; } blank(i + 1, j); i = j + 1; continue; }
    i++;
  }
  // preprocessor lines (macro definitions already spell sizeof)
  const lines = o.join('').split('\n');
  let cont = false;
  for (let k = 0; k < lines.length; k++) if (cont || /^\s*#/.test(lines[k])) { cont = /\\\s*$/.test(lines[k]); lines[k] = ' '.repeat(lines[k].length); }
  return lines.join('\n');
}

// #define NAME <literal>, for array lengths spelled with a macro
const DEFINES = new Map([['MAX_PATH', 260], ['_MAX_PATH', 260]]);
function collectDefines(raw) {
  const re = /^\s*#\s*define\s+([A-Za-z_]\w*)\s+\(?\s*(0[xX][0-9a-fA-F]+|[0-9]+)[uUlL]*\s*\)?\s*$/gm;
  let m;
  while ((m = re.exec(raw))) if (!DEFINES.has(m[1])) DEFINES.set(m[1], /^0[xX]/.test(m[2]) ? parseInt(m[2], 16) : parseInt(m[2], 10));
}

const LIT = '(?:0[xX][0-9a-fA-F]+|[0-9]+)(?:[uU]?[lL]{0,2}|[lL]{1,2}[uU]?)?';
const litVal = (t) => { t = t.replace(/[uUlL]+$/, ''); return /^0[xX]/.test(t) ? parseInt(t, 16) : parseInt(t, 10); };
const BYTE_T = '(?:const\\s+)?(?:char|signed\\s+char|unsigned\\s+char|uint8_t|int8_t|BYTE|byte|u8|undefined1|uchar|UCHAR)';
const INT_T = '(?:intptr_t|uintptr_t|INT_PTR|UINT_PTR|DWORD_PTR|LONG_PTR|ULONG_PTR|size_t|int|unsigned\\s+int|uint|DWORD|uint32_t|int32_t|long|ULONG)';
const BYTE_PTR_RE = new RegExp(`^${BYTE_T}\\s*\\*$`);

function matchParen(s, open) {
  let depth = 0;
  for (let k = open; k < s.length; k++) {
    const ch = s[k];
    if (ch === '(' || ch === '[' || ch === '{') depth++;
    else if (ch === ')' || ch === ']' || ch === '}') { depth--; if (depth === 0) return k; }
  }
  return -1;
}
function splitArgs(s, open, close) {
  const args = [];
  let depth = 0, st = open + 1;
  for (let k = open + 1; k < close; k++) {
    const ch = s[k];
    if (ch === '(' || ch === '[' || ch === '{') depth++;
    else if (ch === ')' || ch === ']' || ch === '}') depth--;
    else if (ch === ',' && depth === 0) { args.push(s.slice(st, k)); st = k + 1; }
  }
  args.push(s.slice(st, close));
  return args;
}
function postfixEnd(s, i) {
  let k = i;
  while (/\s/.test(s[k])) k++;
  const start = k;
  if (s[k] === '&' || s[k] === '*') { k++; while (/\s/.test(s[k])) k++; }
  if (s[k] === '(') { const e = matchParen(s, k); if (e < 0) return -1; k = e + 1; }
  else { const m = /^(?:::)?[A-Za-z_]\w*(?:::[A-Za-z_~]\w*)*/.exec(s.slice(k, k + 400)); if (!m) return -1; k += m[0].length; }
  for (;;) {
    const r = /^\s*(->|\.)\s*([A-Za-z_]\w*)/.exec(s.slice(k, k + 200));
    if (r) { k += r[0].length; continue; }
    let j = k; while (s[j] === ' ' || s[j] === '\t') j++;
    if (s[j] === '[' || (s[j] === '(' && /[\w\]]$/.test(s.slice(start, k)))) { const e = matchParen(s, j); if (e < 0) break; k = e + 1; continue; }
    break;
  }
  return k;
}
function sizeHasLiteral(expr) {
  // N * sizeof(T) and sizeof(T) * N spell what the size means: a count of elements
  let e = expr.replace(new RegExp(`(?<![\\w.])${LIT}\\s*\\*\\s*(?=sizeof\\b)`, 'g'), (t) => ' '.repeat(t.length));
  e = e.replace(/\bsizeof\s*\(/g, (t) => t);
  {
    const re = /\bsizeof\s*\(/g;
    let m, out = e;
    while ((m = re.exec(e))) {
      const c = matchParen(e, m.index + m[0].length - 1);
      if (c < 0) break;
      const r = new RegExp(`^\\s*\\*\\s*${LIT}(?![\\w.])`).exec(e.slice(c + 1));
      if (r) out = out.slice(0, c + 1) + ' '.repeat(r[0].length) + out.slice(c + 1 + r[0].length);
    }
    e = out;
  }
  for (;;) {
    const m = /\bsizeof\s*\(/.exec(e);
    if (!m) break;
    const c = matchParen(e, m.index + m[0].length - 1);
    if (c < 0) break;
    e = e.slice(0, m.index) + ' '.repeat(c + 1 - m.index) + e.slice(c + 1);
  }
  const re = new RegExp(`(?<![\\w.])(${LIT})(?![\\w.])`, 'g');
  let m;
  while ((m = re.exec(e))) if (litVal(m[1]) >= 2) return m[1];
  return null;
}

const SIZE_ARG = {
  memset: 2, memcpy: 2, memmove: 2, ZeroMemory: 1, RtlZeroMemory: 1, CopyMemory: 2, MoveMemory: 2, FillMemory: 1,
  SMemZero: 1, SMemFill: 1, SMemCopy: 2, SMemMove: 2, SMemAlloc: 0, SMemReAlloc: 1,
  D2_ALLOC_AT: 0, D2_ALLOC_POOL_AT: 1, D2_REALLOC_POOL_AT: 2, AllocClientMemory: 0, AllocServerMemory: 1, ReAllocServerMemory: 2,
};

function lintFile(s, localDims) {
  const hits = [];
  const starts = [0];
  for (let k = 0; k < s.length; k++) if (s[k] === '\n') starts.push(k + 1);
  const lineOf = (p) => { let lo = 0, hi = starts.length - 1; while (lo < hi) { const m = (lo + hi + 1) >> 1; if (starts[m] <= p) lo = m; else hi = m - 1; } return lo + 1; };
  const seen = new Set();
  const hit = (cls, pos, lit, what) => { const ln = lineOf(pos); const key = `${cls}:${pos}`; if (seen.has(key)) return; seen.add(key); hits.push({ cls, line: ln, lit, what }); };

  // (a)
  {
    const re = new RegExp(`\\b(${Object.keys(SIZE_ARG).join('|')})\\s*\\(`, 'g');
    let m;
    while ((m = re.exec(s))) {
      const pre = s.slice(Math.max(0, m.index - 40), m.index);
      if (/(?:\bvoid\s*\*?|\bBOOL|\bint|\bLPVOID)\s*(?:__\w+\s+)?$/.test(pre) && !/(=|return|\(|,)\s*$/.test(pre)) continue; // declaration
      const open = m.index + m[0].length - 1;
      const close = matchParen(s, open);
      if (close < 0) continue;
      const args = splitArgs(s, open, close);
      const ai = SIZE_ARG[m[1]];
      if (args.length <= ai) continue;
      const lit = sizeHasLiteral(args[ai]);
      if (lit) hit('a', m.index, lit, m[1]);
    }
  }
  // (b)/(c) byte casts
  {
    const re = new RegExp(`\\(\\s*${BYTE_T}\\s*\\*\\s*\\)`, 'g');
    let m;
    while ((m = re.exec(s))) {
      const opStart = m.index + m[0].length;
      const opEnd = postfixEnd(s, opStart);
      if (opEnd < 0) continue;
      const op = s.slice(opStart, opEnd).trim();
      if (!op || /^\d/.test(op)) continue;
      const tail = s.slice(opEnd, opEnd + 120);
      const before = s.slice(Math.max(0, m.index - 80), m.index);
      const outer = /\(\s*((?:const\s+)?(?:struct\s+|class\s+)?[A-Za-z_][\w:<>]*\s*\*+)\s*\)\s*\(\s*$/.exec(before);
      const outerNonByte = outer && !BYTE_PTR_RE.test(outer[1].replace(/\*+$/, '*').trim());
      let r;
      if ((r = new RegExp(`^\\s*\\+\\s*\\(?\\s*(?:[A-Za-z_][\\w.\\->]*\\s*\\*\\s*(${LIT})|(${LIT})\\s*\\*\\s*[A-Za-z_][\\w.\\->]*)(?![\\w.])`).exec(tail))) {
        const t = r[1] || r[2];
        if (litVal(t) >= 2) hit('c', m.index, t, `(byte*)${op} + i*${t}`);
        continue;
      }
      if ((r = new RegExp(`^\\s*[+-]\\s*(${LIT})(?![\\w.*])(?!\\s*\\*)`).exec(tail))) {
        if (litVal(r[1]) === 0) continue;
        if (outerNonByte || /^&/.test(op)) hit('b', m.index, r[1], `(byte*)${op} +- ${r[1]}`);
        continue;
      }
      if (/\(\s*$/.test(s.slice(Math.max(0, m.index - 2), m.index))) {
        const rr = new RegExp(`^\\s*\\)\\s*\\[\\s*(${LIT})\\s*\\]`).exec(tail);
        if (rr && litVal(rr[1]) > 0) hit('b', m.index, rr[1], `((byte*)${op})[${rr[1]}]`);
      }
    }
  }
  // (b) (T*)((intptr_t)p + LIT)
  {
    const re = new RegExp(`\\(\\s*(?:const\\s+)?(?:struct\\s+|class\\s+)?[A-Za-z_][\\w:<>]*\\s*\\*+\\s*\\)\\s*\\(\\s*\\(\\s*${INT_T}\\s*\\)`, 'g');
    let m;
    while ((m = re.exec(s))) {
      const opStart = m.index + m[0].length;
      const opEnd = postfixEnd(s, opStart);
      if (opEnd < 0) continue;
      const r = new RegExp(`^\\s*[+-]\\s*(${LIT})(?![\\w.])\\s*\\)`).exec(s.slice(opEnd, opEnd + 60));
      if (r && litVal(r[1]) > 0) hit('b', m.index, r[1], 'int-cast address arithmetic');
      const r2 = new RegExp(`^\\s*\\+\\s*\\(?\\s*[A-Za-z_][\\w.\\->]*\\s*\\*\\s*(${LIT})(?![\\w.])`).exec(s.slice(opEnd, opEnd + 60));
      if (r2 && litVal(r2[1]) >= 2) hit('c', m.index, r2[1], 'int-cast index stride');
    }
  }
  // (b) (T*)(n + LIT) on a pointer-width integer this file declares (intptr_t n): a pointer
  //     carried in an integer and walked by 1.14d's field offsets
  {
    const intPtrs = new Set();
    const dre = /\b(?:intptr_t|uintptr_t|INT_PTR|UINT_PTR|DWORD_PTR|LONG_PTR|ULONG_PTR)\s+([A-Za-z_]\w*)\s*(?=[=;,)])/g;
    let m;
    while ((m = dre.exec(s))) intPtrs.add(m[1]);
    const re = new RegExp(`\\(\\s*(?:const\\s+)?(?:struct\\s+|class\\s+)?[A-Za-z_][\\w:<>]*\\s*\\*+\\s*\\)\\s*\\(\\s*([A-Za-z_]\\w*)\\s*[+-]\\s*(${LIT})(?![\\w.])\\s*\\)`, 'g');
    while ((m = re.exec(s))) if (intPtrs.has(m[1]) && litVal(m[2]) > 0) hit('b', m.index, m[2], `int-held pointer ${m[1]} + ${m[2]}`);
  }
  // (c) p += LIT on a byte pointer declared in this file
  {
    const bytePtrs = new Set();
    const dre = new RegExp(`\\b${BYTE_T}\\s*\\*\\s*([A-Za-z_]\\w*)\\s*(?=[=;,)\\[])`, 'g');
    let m;
    while ((m = dre.exec(s))) bytePtrs.add(m[1]);
    const re = new RegExp(`(?<![\\w.>])([A-Za-z_]\\w*)\\s*(?:\\+=|-=)\\s*(${LIT})(?![\\w.])\\s*;`, 'g');
    while ((m = re.exec(s))) if (bytePtrs.has(m[1]) && litVal(m[2]) >= 2) hit('c', m.index, m[2], `${m[1]} += ${m[2]}`);
    const re2 = new RegExp(`(?<![\\w.>])([A-Za-z_]\\w*)\\s*=\\s*\\1\\s*([+-])\\s*(${LIT})(?![\\w.])\\s*;`, 'g');
    while ((m = re2.exec(s))) if (bytePtrs.has(m[1]) && litVal(m[3]) >= 2) hit('c', m.index, m[3], `${m[1]} = ${m[1]} ${m[2]} ${m[3]}`);
  }
  // (d) an integer used as a pointer
  {
    const intPtrs = new Set(), intVars = new Set(), ptrVars = new Set();
    let m;
    const pre = /\b(?:intptr_t|uintptr_t|INT_PTR|UINT_PTR|DWORD_PTR|LONG_PTR|ULONG_PTR)\s+([A-Za-z_]\w*)\s*(?=[=;,)])/g;
    while ((m = pre.exec(s))) intPtrs.add(m[1]);
    const ire = new RegExp(`\\b(?:const\\s+)?(?:${INT_T}|int16_t|uint16_t|short|WORD|BOOL)\\s+([A-Za-z_]\\w*)\\s*(?=[=;,)])`, 'g');
    while ((m = ire.exec(s))) intVars.add(m[1]);
    const pdre = /\b[A-Za-z_][\w:<>]*\s*\*+\s*(?:const\s+)?([A-Za-z_]\w*)\s*(?=[=;,)\[])/g;
    while ((m = pdre.exec(s))) ptrVars.add(m[1]);
    const arrVars = new Set();
    const are = /\b[A-Za-z_][\w:<>]*\s+([A-Za-z_]\w*)\s*\[[^\]]*\]\s*(?=[=;,)\[])/g;
    while ((m = are.exec(s))) arrVars.add(m[1]);
    const ptrNamed = (n) => /^(?:p|pp|lp|a|ab|sz|wsz|psz|h)[A-Z0-9_]/.test(n);
    const intNamed = (n) => /^(?:n|dw|u|i|w|l|ul)[A-Z0-9]/.test(n) || /^(?:[iu]Var\d+|param_\d+|in_E[A-Z]X|extraout_E[A-Z]X)$/.test(n);
    const re = new RegExp(`\\(\\s*(?:const\\s+)?(?:struct\\s+|class\\s+)?[A-Za-z_][\\w:<>]*\\s*\\*+\\s*\\)\\s*\\(\\s*([A-Za-z_]\\w*)\\s*[+-]\\s*(${LIT})(?![\\w.])\\s*\\)`, 'g');
    while ((m = re.exec(s))) {
      const n = m[1];
      if (intPtrs.has(n) || ptrVars.has(n) || arrVars.has(n) || ptrNamed(n) || litVal(m[2]) === 0) continue;
      if (intNamed(n) || intVars.has(n)) hit('d', m.index, m[2], `integer ${n} + ${m[2]} as a pointer`);
    }
    const tre = new RegExp(`\\(\\s*(?:const\\s+)?(?:struct\\s+|class\\s+)?[A-Za-z_][\\w:<>]*\\s*\\*+\\s*\\)\\s*(?:\\(\\s*(?:uintptr_t|intptr_t|size_t|DWORD_PTR|ULONG_PTR|UINT_PTR|INT_PTR|LONG_PTR)\\s*\\)\\s*)?\\*\\s*\\(\\s*(?:const\\s+)?(?:uint32_t|int32_t|DWORD|int|unsigned\\s+int|UINT|ULONG|uint|undefined4)\\s*\\*\\s*\\)`, 'g');
    while ((m = tre.exec(s))) hit('d', m.index, '-', 'pointer loaded through a 32-bit integer');
  }
  // (e) buffer-size literal in string/IO calls
  {
    const re = new RegExp(`(?<![\\w.])(${Object.keys(STRIO).join('|')})\\s*\\(`, 'g');
    let m;
    while ((m = re.exec(s))) {
      const open = m.index + m[0].length - 1;
      const close = matchParen(s, open);
      if (close < 0) continue;
      const args = splitArgs(s, open, close);
      const [bufIdx, sizeIdx] = STRIO[m[1]];
      if (args.length <= Math.max(...bufIdx, sizeIdx)) continue;
      const lm = new RegExp(`^\\s*\\(?\\s*(${LIT})\\s*\\)?\\s*$`).exec(args[sizeIdx]);
      if (!lm) continue;
      const v = litVal(lm[1]);
      if (v < 2) continue;
      for (const bi of bufIdx) {
        const dims = bufferDims(args[bi], localDims);
        if (dims && (dims.has(v) || dims.has(v + 1))) { hit('e', m.index, lm[1], `${m[1]} on a [${dims.has(v) ? v : v + 1}] buffer`); break; }
      }
    }
  }
  // (f) loop bound literal equal to the length of an array indexed by the counter
  {
    const re = new RegExp(`\\b(for\\s*\\([^;()]*(?:\\([^;()]*\\)[^;()]*)*;|while\\s*\\()\\s*([A-Za-z_]\\w*)\\s*(<=?)\\s*(${LIT})(?![\\w.])\\s*[;)]`, 'g');
    let m;
    while ((m = re.exec(s))) {
      const iv = m[2];
      const n = litVal(m[4]) + (m[3] === '<=' ? 1 : 0);
      if (n < 2) continue;
      const hdrOpen = s.indexOf('(', m.index);
      const hdrClose = matchParen(s, hdrOpen);
      if (hdrClose < 0) continue;
      let k = hdrClose + 1;
      while (/\s/.test(s[k])) k++;
      let bodyEnd;
      if (s[k] === '{') bodyEnd = matchParen(s, k);
      else { bodyEnd = s.indexOf(';', k); }
      if (bodyEnd < 0) continue;
      const body = s.slice(k, bodyEnd + 1);
      const are = new RegExp(`([A-Za-z_]\\w*)((?:\\s*\\[[^\\[\\]]*\\])*)\\s*\\[\\s*${iv}\\s*\\]`, 'g');
      let a;
      while ((a = are.exec(body))) {
        const depth = (a[2].match(/\[/g) || []).length;
        const d = arrayDims(a[1], depth, localDims);
        if (d && d.has(n)) { hit('f', m.index, m[4], `${iv} < ${m[4]} indexes ${a[1]}[${n}]`); break; }
      }
    }
  }
  return onlyCls ? hits.filter((h) => h.cls === onlyCls) : hits;
}

// (e) the calls, with [buffer argument indexes] and the size argument index
const STRIO = {
  strncpy: [[0], 2], strncat: [[0], 2], wcsncpy: [[0], 2], strncmp: [[0, 1], 2], _strnicmp: [[0, 1], 2], strnicmp: [[0, 1], 2],
  _snprintf: [[0], 1], snprintf: [[0], 1], _vsnprintf: [[0], 1], vsnprintf: [[0], 1], _snwprintf: [[0], 1],
  lstrcpyn: [[0], 2], lstrcpynA: [[0], 2], lstrcpynW: [[0], 2], memcmp: [[0, 1], 2], fgets: [[0], 1],
  GetModuleFileName: [[1], 2], GetModuleFileNameA: [[1], 2], GetWindowText: [[1], 2], GetWindowTextA: [[1], 2],
  GetClassNameA: [[1], 2], GetCurrentDirectoryA: [[1], 0], GetTempPathA: [[1], 0], GetWindowsDirectoryA: [[0], 1],
  GetSystemDirectoryA: [[0], 1], GetPrivateProfileStringA: [[3], 4], LoadStringA: [[2], 3], GetDlgItemTextA: [[2], 3],
  ReadFile: [[1], 2], WriteFile: [[1], 2], recv: [[1], 2], send: [[1], 2],
  SStrCopy: [[0], 2], SStrPack: [[0], 2], SStrNCat: [[0], 2], SStrCmp: [[0, 1], 2], SStrCmpI: [[0, 1], 2],
  SStrPrintf: [[0], 1], SStrVPrintf: [[0], 1], SRegLoadString: [[3], 4], SRegLoadData: [[3], 4], SFileReadFile: [[1], 2],
  toUnicode: [[0], 2], win2Unicode: [[0], 2], unicode2Win: [[0], 2], Utf8ToUnicode: [[0], 2],
};

// the array a buffer argument names: (char*)&p->szName[0] -> szName, with the indexing depth
function bufferDims(arg, localDims) {
  let e = arg.trim();
  for (;;) {
    const c = /^\(\s*(?:const\s+)?(?:struct\s+)?[A-Za-z_][\w:]*\s*\**\s*\)\s*/.exec(e);
    if (c) { e = e.slice(c[0].length); continue; }
    if (/^\(.*\)$/s.test(e) && matchParen(e, 0) === e.length - 1) { e = e.slice(1, -1).trim(); continue; }
    break;
  }
  let addr = false;
  if (e[0] === '&') { addr = true; e = e.slice(1).trim(); }
  if (/[+\-*\/?:]/.test(e.replace(/->/g, '.'))) return null;
  const m = /([A-Za-z_]\w*)((?:\s*\[[^\[\]]*\])*)\s*$/.exec(e);
  if (!m) return null;
  let depth = (m[2].match(/\[/g) || []).length;
  if (addr) { if (depth === 0) return null; depth--; if (!/\[\s*0\s*\]\s*$/.test(m[2])) return null; }
  return arrayDims(m[1], depth, localDims);
}
function arrayDims(name, depth, localDims) {
  const key = depth ? `${name}#${depth}` : name;
  if (localDims.has(name)) return localDims.get(key) || null;
  return GLOBAL_DIMS.get(key) || null;
}
// declarations T name[N][M]... with literal or #define'd lengths; a name this file declares as a
// pointer (T *name) gets an empty entry, so a same-named array elsewhere does not lend it a length
function collectDims(s, into) {
  {
    const pre = /\b[A-Za-z_][\w:<>]*\s*\*+\s*(?:const\s+)?([A-Za-z_]\w*)\s*(?=[=;,)])/g;
    let p;
    while ((p = pre.exec(s))) if (!into.has(p[1])) into.set(p[1], new Set());
  }
  const DIM = `\\[\\s*(?:(${LIT})|([A-Za-z_]\\w*))\\s*\\]`;
  const re = new RegExp(`([A-Za-z_]\\w*)\\s*((?:${DIM}\\s*)+)(?=[;=,)])`, 'g');
  let m;
  while ((m = re.exec(s))) {
    // a declaration: the name follows a type (T name[N], T *name[N], struct S name[N])
    const pre = s.slice(Math.max(0, m.index - 60), m.index);
    const t = /([A-Za-z_][\w:<>]*)(\s*[*&]+\s*|\s+)$/.exec(pre);
    if (!t || /^(?:return|case|delete|sizeof|new|goto|else|do|throw)$/.test(t[1])) continue;
    const dre = new RegExp(DIM, 'g');
    let d, depth = 0;
    while ((d = dre.exec(m[2]))) {
      const v = d[1] ? litVal(d[1]) : DEFINES.get(d[2]);
      if (v === undefined) { depth++; continue; }
      const key = depth ? `${m[1]}#${depth}` : m[1];
      if (!into.has(key)) into.set(key, new Set());
      into.get(key).add(v);
      if (!into.has(m[1])) into.set(m[1], new Set());
      depth++;
    }
  }
}
let GLOBAL_DIMS = new Map();

const files = walk(path.join(root, 'Source'), []).concat(walk(path.join(root, 'Redivivus'), []), walk(path.join(root, '3rdparty'), [])).sort();
const counts = {};
const tot = { a: 0, b: 0, c: 0, d: 0, e: 0, f: 0 };
const stripped = new Map();
for (const f of files) { const raw = fs.readFileSync(f, 'utf8'); collectDefines(raw); stripped.set(f, strip(raw)); }
const localOf = new Map();
for (const f of files) { const l = new Map(); collectDims(stripped.get(f), l); localOf.set(f, l); for (const [k, v] of l) { if (!GLOBAL_DIMS.has(k)) GLOBAL_DIMS.set(k, new Set()); for (const x of v) GLOBAL_DIMS.get(k).add(x); } }
for (const f of files) {
  const rel = path.relative(root, f);
  const hits = lintFile(stripped.get(f), localOf.get(f));
  if (!hits.length) continue;
  counts[rel] = hits.length;
  for (const h of hits) tot[h.cls]++;
  if (verbose) for (const h of hits) console.log(`${rel}:${h.line}\t${h.cls}\t${h.lit}\t${h.what}`);
}
const total = tot.a + tot.b + tot.c + tot.d + tot.e + tot.f;
if (!verbose && !baseline) for (const [f, n] of Object.entries(counts).sort((x, y) => y[1] - x[1])) console.log(`${n}\t${f}`);
console.log(`TOTAL\t${total}\ta=${tot.a}\tb=${tot.b}\tc=${tot.c}\td=${tot.d}\te=${tot.e}\tf=${tot.f}\tfiles=${Object.keys(counts).length}`);

if (writeBaseline) {
  fs.writeFileSync(writeBaseline, Object.entries(counts).sort().map(([f, n]) => `${n}\t${f}`).join('\n') + '\n');
}
if (baseline) {
  const base = {};
  for (const l of fs.readFileSync(baseline, 'utf8').split('\n')) { const m = /^(\d+)\t(.+)$/.exec(l); if (m) base[m[2]] = +m[1]; }
  let bad = 0, down = 0;
  for (const [f, n] of Object.entries(counts)) {
    const b = base[f] ?? 0;
    if (n > b) { console.log(`UP\t${f}\t${b} -> ${n}`); bad++; }
    else if (n < b) down++;
  }
  for (const f of Object.keys(base)) if (!(f in counts)) down++;
  console.log(bad ? `FAIL: ${bad} file(s) gained literal sizes` : `OK: no file gained literal sizes (${down} went down; refresh the baseline with --write-baseline)`);
  process.exit(bad ? 1 : 0);
}
