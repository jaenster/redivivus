// data.ts: the data check of the structural run (README.md, "Data check").
//
// Every global the sources mark with `// 1.00 Mac: <addr>` (or `// 1.00 Launcher: <addr>`) is
// compared with the original's initial bytes at that address:
// - our bytes: the global's symbol in the compiled PowerPC object (.data, .rodata, .bss, ...), its
//   symbol size long; a .bss symbol is all zero
// - the original's bytes: the unpacked and relocated data section (pef.ts), or the code section's
//   literal pool where Metrowerks keeps const data
// - a word our object relocates (R_PPC_ADDR32) is a pointer and compares as a target, not as bytes:
//   the original must relocate the same word, and its target must be
//     a function: that function's address (directly, or a transition vector whose first word is it)
//     a marked global: that global's address plus the same offset
//     a string literal: a string with the same text (a Pascal literal compares its length byte and
//       text, a C literal its text and the terminating NUL)
//     any other object of ours (an unmarked table, a compound literal): the same content, compared
//       the same way, recursively
// - every other byte compares as a byte
//
// Sizes: the symbol size must equal the extent to the original's next global (the next marked
// global, the next entry of the survey's globals table when given, or the end of the section).
// A difference is reported, not gated; content is gated.
//
// Known differences: data-known.tsv (`address`, `reason`; `launcher:<addr>` for the launcher).

import { spawnSync } from 'node:child_process';
import { existsSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { bytesAt, read32 } from './pef.ts';
import { R_PPC, escapeBytes, type Elf, type ElfSymbol, type Original } from './features.ts';

export type Binary = 'mac' | 'launcher';
export type DataMark = { binary: Binary; addr: number; file: string; line: number; declStart: number; declEnd: number; text: string };
export type DataObj = { unit: string; path: string; treePath: string; elf: Elf };

type Var = { name: string; linkage?: string; file: string; line: number };

const hex = (a: number) => a.toString(16).padStart(8, '0');

// DW_TAG_variable entries with a location (globals and function-local statics).
function dwarfVariables(llvm: string, obj: string): Var[] {
  const r = spawnSync(join(llvm, 'llvm-dwarfdump'), ['--debug-info', obj], { encoding: 'utf8', maxBuffer: 1 << 28 });
  if (r.status !== 0) throw new Error(`llvm-dwarfdump ${obj}: ${r.stderr}`);
  type Die = { tag: string; at: Map<string, string> };
  const dies = new Map<number, Die>();
  let cur: Die | null = null;
  for (const l of r.stdout.split('\n')) {
    const h = /^(0x[0-9a-f]+):\s+(DW_TAG_\w+)/.exec(l);
    if (h) { cur = { tag: h[2], at: new Map() }; dies.set(parseInt(h[1], 16), cur); continue; }
    const a = /^\s+(DW_AT_\w+)\s+\((.*)\)?\s*$/.exec(l);
    if (a && cur && !cur.at.has(a[1])) cur.at.set(a[1], a[2]);
  }
  const str = (v: string | undefined) => { const m = v && /"((?:[^"\\]|\\.)*)"/.exec(v); return m ? m[1] : undefined; };
  const out: Var[] = [];
  for (const d of dies.values()) {
    if (d.tag !== 'DW_TAG_variable' || !d.at.has('DW_AT_location')) continue;
    let name = str(d.at.get('DW_AT_name')), linkage = str(d.at.get('DW_AT_linkage_name'));
    let file = str(d.at.get('DW_AT_decl_file'));
    let line = d.at.has('DW_AT_decl_line') ? parseInt(d.at.get('DW_AT_decl_line')!) : NaN;
    const spec = d.at.get('DW_AT_specification');
    if (spec) {
      const x = dies.get(parseInt(spec, 16));
      if (x) {
        name ??= str(x.at.get('DW_AT_name')); linkage ??= str(x.at.get('DW_AT_linkage_name'));
        file ??= str(x.at.get('DW_AT_decl_file'));
        if (isNaN(line) && x.at.has('DW_AT_decl_line')) line = parseInt(x.at.get('DW_AT_decl_line')!);
      }
    }
    if (name && file && !isNaN(line)) out.push({ name, linkage, file, line });
  }
  return out;
}

export type DataResult = { errors: string[]; notes: string[]; lines: string[]; gated: boolean };

export function checkData(p: {
  marks: DataMark[];                      // the global marks (kind 'global'), without bad ones
  objs: DataObj[];
  orig: Record<Binary, Original>;
  funcAddr: (obj: DataObj, sym: string) => number | undefined; // a function symbol -> its address
  llvm: string;
  knownPath: string;
  surveyGlobals?: string;                 // the survey's globals.tsv (installer), for the extents
}): DataResult {
  const errors: string[] = [], notes: string[] = [], lines: string[] = [];

  // known differences
  const known = new Map<string, { reason: string; used: boolean }>();
  if (existsSync(p.knownPath)) {
    for (const l of readFileSync(p.knownPath, 'utf8').split('\n').slice(1)) {
      if (!l.trim() || l.startsWith('#')) continue;
      const [a, reason] = l.split('\t');
      const k = a.trim().toLowerCase();
      known.set(k.includes(':') ? k : 'mac:' + k.padStart(8, '0'), { reason: reason ?? '', used: false });
    }
  }

  // boundaries for the extents
  const bounds: Record<Binary, number[]> = { mac: [], launcher: [] };
  for (const m of p.marks) bounds[m.binary].push(m.addr);
  if (p.surveyGlobals && existsSync(p.surveyGlobals)) {
    for (const l of readFileSync(p.surveyGlobals, 'utf8').split('\n').slice(1)) {
      const a = parseInt(l.split('\t')[0], 16);
      if (!isNaN(a)) bounds.mac.push(a);
    }
  }
  for (const b of ['mac', 'launcher'] as Binary[]) {
    const o = p.orig[b];
    bounds[b].push(o.pef.dataEnd, o.pef.codeEnd, o.pef.dataBase);
    bounds[b] = [...new Set(bounds[b])].sort((x, y) => x - y);
  }
  const extentOf = (b: Binary, a: number) => (bounds[b].find(x => x > a) ?? a) - a;

  // each mark -> its symbol
  type Placed = { mark: DataMark; obj: DataObj; sym: ElfSymbol };
  const placed: Placed[] = [];
  const varsOf = new Map<DataObj, Var[]>();
  for (const ob of p.objs) varsOf.set(ob, dwarfVariables(p.llvm, ob.path));
  const globalAddr = new Map<string, { binary: Binary; addr: number }>();               // external data symbol -> mark
  const localAddr = new Map<DataObj, Map<string, { binary: Binary; addr: number }>>(); // per object
  let notEmitted = 0;
  for (const m of p.marks) {
    const ob = p.objs.find(o => o.unit === m.file);
    if (!ob) continue; // the unit did not compile; the structural check gates that
    const v = varsOf.get(ob)!.find(x => (x.file === ob.treePath || x.file.endsWith('/' + m.file)) && x.line >= m.declStart && x.line <= m.declEnd);
    const name = v ? (v.linkage ?? v.name) : undefined;
    const sym = name !== undefined ? ob.elf.symbols.find(s => s.name === name && s.shndx > 0 && s.shndx < 0xff00 && (s.type === 1 || s.type === 0)) : undefined;
    if (!sym) {
      notEmitted++;
      errors.push(`${m.file}:${m.line}: global ${m.binary} ${hex(m.addr)} has no data symbol in the object${v ? ` (${name})` : ''}`);
      continue;
    }
    placed.push({ mark: m, obj: ob, sym });
    if (!localAddr.has(ob)) localAddr.set(ob, new Map());
    localAddr.get(ob)!.set(sym.name, { binary: m.binary, addr: m.addr });
    if (sym.bind !== 0) globalAddr.set(sym.name, { binary: m.binary, addr: m.addr });
  }

  let bytesCompared = 0, pointers = 0, stringPtrs = 0, funcPtrs = 0, dataPtrs = 0, nested = 0;
  type Diff = { at: number; what: string };

  // The bytes of our object in section `sec` from `off`, `len` long, against the original at
  // `oaddr`. Returns the differences (offsets relative to the start).
  const compare = (b: Binary, ob: DataObj, sec: number, off: number, len: number, oaddr: number, depth: number): Diff[] => {
    const o = p.orig[b];
    const diffs: Diff[] = [];
    const s = ob.elf.sections[sec];
    const rel = (ob.elf.relocs.get(sec) ?? []).filter(r => r.offset >= off && r.offset < off + len);
    const relAt = new Map(rel.map(r => [r.offset, r]));
    const om = bytesAt(o.pef, oaddr);
    if (!om || om.off + len > om.buf.length) return [{ at: 0, what: `original ${hex(oaddr)}+${len} is outside the sections` }];
    const inData = om.buf === o.pef.data;
    for (let i = 0; i < len;) {
      const r = relAt.get(off + i);
      if (r) {
        pointers++;
        const want = describeTarget(b, ob, r.sym, r.addend, r.type);
        const oOff = om.off + i;
        const orel = inData ? o.pef.relocs.get(oOff) : undefined;
        if (!orel) diffs.push({ at: i, what: `ours points to ${want.label}; the original has no pointer here (0x${hex(read32(o.pef, oaddr + i) ?? 0)})` });
        else {
          const why = want.check(orel.target, depth);
          if (why) diffs.push({ at: i, what: why });
        }
        i += 4;
        continue;
      }
      bytesCompared++;
      const ours = s.data[off + i] ?? 0, theirs = om.buf[om.off + i];
      if (ours !== theirs) diffs.push({ at: i, what: `byte 0x${ours.toString(16).padStart(2, '0')}, original 0x${theirs.toString(16).padStart(2, '0')}` });
      i++;
    }
    return diffs;
  };

  // What a relocation of ours points at, and a check of the original's pointer target against it.
  const describeTarget = (b: Binary, ob: DataObj, symIdx: number, addend: number, type: number): { label: string; check: (t: number, depth: number) => string | null } => {
    const o = p.orig[b];
    const sym = ob.elf.symbols[symIdx];
    if (type !== R_PPC.ADDR32) return { label: `relocation type ${type}`, check: () => `relocation type ${type} in data` };
    const fail = (label: string) => ({ label, check: () => `ours points to ${label}, which this check cannot place` });
    // a function
    if (sym.type === 2 || (sym.shndx === 0 && p.funcAddr(ob, sym.name) !== undefined)) {
      const fa = p.funcAddr(ob, sym.name);
      if (fa === undefined) return fail(`function ${sym.name} (no address comment)`);
      return {
        label: `function ${hex(fa)}`,
        check: t => { funcPtrs++; return t === fa + addend || (addend === 0 && read32(o.pef, t) === fa) ? null : `ours points to function ${hex(fa)} (${sym.name}), the original to ${hex(t)}${read32(o.pef, t) !== null ? ` (word 0x${hex(read32(o.pef, t)!)})` : ''}`; },
      };
    }
    // a marked global (by symbol), in this object or another
    const marked = localAddr.get(ob)?.get(sym.name) ?? (sym.bind !== 0 || sym.shndx === 0 ? globalAddr.get(sym.name) : undefined);
    if (marked && sym.type !== 3) {
      const ga = marked.addr + addend;
      return { label: `global ${hex(ga)}`, check: t => { dataPtrs++; return t === ga ? null : `ours points to global ${hex(marked.addr)}+${addend} (${sym.name}), the original to ${hex(t)}`; } };
    }
    if (sym.shndx === 0 || sym.shndx >= 0xff00) return fail(`undefined symbol ${sym.name}`);
    // section + offset
    const sec = ob.elf.sections[sym.shndx];
    const toff = (sym.type === 3 ? 0 : sym.value) + addend;
    if (/^\.rodata\.str/.test(sec.name) || /^\.L\.str/.test(sym.name)) {
      let e = toff;
      while (e < sec.data.length && sec.data[e] !== 0) e++;
      const s = sec.data.subarray(toff, e);
      // a Pascal literal: its length byte counts the rest
      const pascal = s.length >= 1 && s[0] === s.length - 1;
      const want = pascal ? s : sec.data.subarray(toff, e + 1);
      const label = `string "${escapeBytes(s)}"`;
      return {
        label,
        check: t => {
          stringPtrs++;
          const m = bytesAt(o.pef, t);
          if (!m) return `ours points to ${label}, the original to ${hex(t)} (outside the sections)`;
          const got = m.buf.subarray(m.off, m.off + want.length);
          return got.length === want.length && got.every((x, k) => x === want[k]) ? null
            : `ours points to ${label}, the original to ${hex(t)} "${escapeBytes(got)}"`;
        },
      };
    }
    // an object of ours without an address: compare its content
    const cover = ob.elf.symbols.find(x => x.shndx === sym.shndx && (x.type === 1 || x.type === 0) && x.size > 0 && toff >= x.value && toff < x.value + x.size && x.name);
    const start = cover ? cover.value : toff;
    const size = cover ? cover.size : 4;
    const label = cover ? `object ${cover.name}+${toff - cover.value}` : `${sec.name}+${toff}`;
    if (!cover) return fail(label);
    return {
      label,
      check: (t, depth) => {
        nested++;
        if (depth > 3) return `ours points to ${label}: nesting too deep`;
        const d = compare(b, ob, sym.shndx, start, size, t - (toff - start), depth + 1);
        return d.length ? `ours points to ${label}, the original to ${hex(t)}: ${d.slice(0, 3).map(x => `+${x.at} ${x.what}`).join('; ')}` : null;
      },
    };
  };

  let checked = 0, failed = 0, knownCount = 0, sizeDiff = 0, totalBytes = 0;
  lines.push(['binary', 'address', 'source', 'symbol', 'section', 'size', 'original_extent', 'result', 'first_differences'].join('\t'));
  for (const { mark: m, obj: ob, sym } of placed.sort((x, y) => x.mark.addr - y.mark.addr)) {
    checked++;
    const ext = extentOf(m.binary, m.addr);
    const secName = ob.elf.sections[sym.shndx].name;
    if (sym.size !== ext) { sizeDiff++; notes.push(`data: ${m.binary} ${hex(m.addr)} ${sym.name} (${m.file}:${m.line}): size ${sym.size}, the original's extent to the next global ${ext}`); }
    const before = bytesCompared;
    const d = compare(m.binary, ob, sym.shndx, sym.value, sym.size, m.addr, 0);
    totalBytes += bytesCompared - before;
    const k = known.get(`${m.binary}:${hex(m.addr)}`);
    let result = 'equal';
    if (d.length) {
      if (k) { k.used = true; knownCount++; result = 'known'; }
      else { failed++; result = 'DIFFER'; errors.push(`data: ${m.binary} ${hex(m.addr)} ${sym.name} (${m.file}:${m.line}): ${d.length} difference(s): ${d.slice(0, 4).map(x => `+0x${x.at.toString(16)} ${x.what}`).join('; ')}`); }
    }
    lines.push([m.binary, hex(m.addr), `${m.file}:${m.line}`, sym.name, secName, sym.size, ext, result, d.slice(0, 4).map(x => `+0x${x.at.toString(16)} ${x.what}`).join('; ')].join('\t'));
  }
  for (const [k, v] of known) if (!v.used) notes.push(`data-known.tsv: ${k} matched nothing (stale?)`);
  const summary = `data check: ${p.marks.length} marked globals, ${checked} checked, ${notEmitted} without a symbol; ${totalBytes} bytes compared, ` +
    `${pointers} pointers (${stringPtrs} strings, ${funcPtrs} functions, ${dataPtrs} globals, ${nested} other objects); ` +
    `${failed} differ, ${knownCount} known; ${sizeDiff} size differences (reported only)`;
  lines.push('# ' + summary);
  notes.push(summary);
  return { errors, notes, lines, gated: failed > 0 || notEmitted > 0 };
}
