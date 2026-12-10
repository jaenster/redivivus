// pef.ts: a classic Mac OS PEF container ("Joy!peff") loader, enough for the structural check.
//
//   loadPEF(bytes, offset = 0) -> PEF
//
// A file may hold several containers back to back (the installer's data fork holds the
// installer application at offset 0 and the Storm library fragment further on), so the parser
// takes the container's offset in the file. Section offsets inside a container are relative to it.
//
// Load addresses follow the layout Ghidra and the survey use, which is what the `// 1.00 Mac:`
// addresses in the sources refer to: code at 0x10000000, the data section directly after the code
// rounded up to 16, and one 4-byte pseudo slot per import after the data, again rounded up to 16.
// For the installer that is code 0x10000000, data (and the TOC base, r2) 0x1001a870, imports
// 0x10021a20.
//
// What is decoded:
// - the section table, with pattern-initialised data ("pidata") unpacked and zero-filled to the
//   section's total length
// - the loader section: main/init/term (section, offset), imported libraries and symbols (with
//   the library each symbol comes from), exported symbols
// - the relocation program, executed against the data section. Every relocated data word is
//   recorded with what it points at: code, data or an import (index plus addend), and the data
//   word is rewritten to the relocated value, as the Code Fragment Manager would.
//
// References: Apple, "Mac OS Runtime Architectures" (1997), chapter 8 "PEF Structure".

export type Section = {
  index: number;
  kind: number;          // 0 code, 1 unpacked data, 2 pattern data, 3 constant, 4 loader, ...
  defaultAddress: number;
  totalLength: number;
  unpackedLength: number;
  containerLength: number;
  containerOffset: number; // relative to the container start
};

export type Import = { library: string; name: string; symClass: string };
export type Export = { name: string; symClass: string; value: number; section: number };

// One relocated data word: `target` is the absolute relocated value.
export type Reloc =
  | { kind: 'code' | 'data'; target: number; addend: number }
  | { kind: 'import'; target: number; addend: number; importIndex: number };

export type PEF = {
  offset: number;
  sections: Section[];
  code: Uint8Array;
  codeBase: number;
  codeEnd: number;
  data: Uint8Array;        // relocated
  dataBase: number;
  dataEnd: number;
  importBase: number;      // import i lives at importBase + 4*i
  imports: Import[];
  exports: Export[];
  main: { section: number; offset: number } | null;
  init: { section: number; offset: number } | null;
  term: { section: number; offset: number } | null;
  relocs: Map<number, Reloc>; // data-section offset -> relocation
  toc: number;             // r2 for main: the second word of the main transition vector
};

export const CODE_BASE = 0x10000000;
const SYM_CLASS = ['code', 'data', 'tvect', 'toc', 'glue'];

const be32 = (b: Uint8Array, o: number) => ((b[o] << 24) | (b[o + 1] << 16) | (b[o + 2] << 8) | b[o + 3]) >>> 0;
const be16 = (b: Uint8Array, o: number) => (b[o] << 8) | b[o + 1];
const cstr = (b: Uint8Array, o: number) => {
  let e = o;
  while (e < b.length && b[e] !== 0) e++;
  return String.fromCharCode(...b.subarray(o, e));
};

// Pattern-initialised data (PEF "pidata"): a byte-code that expands into the section image.
// Opcodes (high 3 bits of the first byte, count in the low 5 bits or a following varint):
// 0 zero, 1 block copy, 2 repeated block, 3 interleaved repeat block, 4 interleaved repeat zero.
export function unpackPattern(src: Uint8Array, outLen: number): Uint8Array {
  const out = new Uint8Array(outLen);
  let o = 0, p = 0;
  const varint = () => {
    let v = 0;
    for (;;) {
      const b = src[p++];
      v = (v * 128) + (b & 0x7f);
      if (!(b & 0x80)) return v;
    }
  };
  const put = (bytes: Uint8Array) => { out.set(bytes.subarray(0, Math.max(0, outLen - o)), o); o += bytes.length; };
  const zero = (n: number) => { o += n; }; // out is already zero
  while (p < src.length && o < outLen) {
    const b = src[p++];
    const op = b >> 5;
    let cnt = b & 0x1f;
    if (cnt === 0) cnt = varint();
    if (op === 0) zero(cnt);
    else if (op === 1) { put(src.subarray(p, p + cnt)); p += cnt; }
    else if (op === 2) {
      const rep = varint();
      const blk = src.subarray(p, p + cnt); p += cnt;
      for (let i = 0; i <= rep; i++) put(blk);
    } else if (op === 3) {
      const custom = varint(), rep = varint();
      const common = src.subarray(p, p + cnt); p += cnt;
      for (let i = 0; i < rep; i++) { put(common); put(src.subarray(p, p + custom)); p += custom; }
      put(common);
    } else if (op === 4) {
      const custom = varint(), rep = varint();
      for (let i = 0; i < rep; i++) { zero(cnt); put(src.subarray(p, p + custom)); p += custom; }
      zero(cnt);
    } else throw new Error(`pidata: bad opcode ${op} at ${p - 1}`);
  }
  return out;
}

export function loadPEF(file: Uint8Array, offset = 0, codeBase = CODE_BASE): PEF {
  const d = file.subarray(offset);
  if (cstr(d.subarray(0, 4), 0) !== 'Joy!' || String.fromCharCode(...d.subarray(4, 8)) !== 'peff')
    throw new Error(`no PEF container at offset ${offset}`);
  if (String.fromCharCode(...d.subarray(8, 12)) !== 'pwpc') throw new Error('not a PowerPC PEF container');
  const nsec = be16(d, 32);
  const sections: Section[] = [];
  for (let i = 0; i < nsec; i++) {
    const o = 40 + i * 28;
    sections.push({
      index: i, kind: d[o + 24], defaultAddress: be32(d, o + 4), totalLength: be32(d, o + 8),
      unpackedLength: be32(d, o + 12), containerLength: be32(d, o + 16), containerOffset: be32(d, o + 20),
    });
  }
  const codeSec = sections.find(s => s.kind === 0);
  if (!codeSec) throw new Error('PEF: no code section');
  const dataSec = sections.find(s => s.kind === 1 || s.kind === 2);
  const loaderSec = sections.find(s => s.kind === 4);
  if (!loaderSec) throw new Error('PEF: no loader section');

  const code = d.slice(codeSec.containerOffset, codeSec.containerOffset + codeSec.containerLength);
  let data = new Uint8Array(0);
  if (dataSec) {
    const raw = d.subarray(dataSec.containerOffset, dataSec.containerOffset + dataSec.containerLength);
    data = new Uint8Array(dataSec.totalLength);
    if (dataSec.kind === 2) data.set(unpackPattern(raw, dataSec.totalLength));
    else data.set(raw.subarray(0, dataSec.totalLength));
  }
  const align16 = (x: number) => (x + 15) & ~15;
  const dataBase = align16(codeBase + code.length) >>> 0;
  const importBase = align16(dataBase + data.length) >>> 0;
  const sectAddr = (i: number) => {
    if (i === codeSec.index) return codeBase;
    if (dataSec && i === dataSec.index) return dataBase;
    throw new Error(`PEF: relocation against section ${i}`);
  };

  // ---- loader section ----
  const L = loaderSec.containerOffset;
  const h = (k: number) => be32(d, L + 4 * k);
  const [mainS, mainO, initS, initO, termS, termO] = [0, 1, 2, 3, 4, 5].map(h);
  const nlibs = h(6), nimps = h(7), nrelsec = h(8), relOff = h(9), strOff = h(10), hashOff = h(11), hashPow = h(12), nexp = h(13);
  const imports: Import[] = [];
  const libOf: string[] = [];
  for (let i = 0; i < nlibs; i++) {
    const o = L + 56 + i * 24;
    const name = cstr(d, L + strOff + be32(d, o));
    const count = be32(d, o + 12), first = be32(d, o + 16);
    for (let k = first; k < first + count; k++) libOf[k] = name;
  }
  const impOff = L + 56 + nlibs * 24;
  for (let i = 0; i < nimps; i++) {
    const v = be32(d, impOff + i * 4);
    imports.push({ library: libOf[i] ?? '?', symClass: SYM_CLASS[(v >>> 24) & 0xf] ?? '?', name: cstr(d, L + strOff + (v & 0xffffff)) });
  }
  // exports: hash table, key table (name length in the top 16 bits), symbol table (10 bytes each)
  const exports: Export[] = [];
  const keyOff = L + hashOff + (2 ** hashPow) * 4, symOff = keyOff + nexp * 4;
  for (let i = 0; i < nexp; i++) {
    const nlen = be32(d, keyOff + i * 4) >>> 16;
    const o = symOff + i * 10;
    const cn = be32(d, o);
    const so = L + strOff + (cn & 0xffffff);
    exports.push({
      name: String.fromCharCode(...d.subarray(so, so + nlen)), symClass: SYM_CLASS[(cn >>> 24) & 0xf] ?? '?',
      value: be32(d, o + 4), section: (be16(d, o + 8) << 16) >> 16,
    });
  }

  // ---- relocations ----
  const relocs = new Map<number, Reloc>();
  const word = (off: number) => be32(data, off);
  const setWord = (off: number, v: number) => { data[off] = v >>> 24; data[off + 1] = (v >>> 16) & 0xff; data[off + 2] = (v >>> 8) & 0xff; data[off + 3] = v & 0xff; };
  const kindOf = (addr: number): 'code' | 'data' => addr === codeBase ? 'code' : 'data';
  const relSect = (off: number, base: number) => {
    const v = word(off);
    const target = (base + v) >>> 0;
    relocs.set(off, { kind: kindOf(base), target, addend: v });
    setWord(off, target);
  };
  const relImport = (off: number, idx: number) => {
    const v = word(off);
    const target = (importBase + 4 * idx + v) >>> 0;
    relocs.set(off, { kind: 'import', target, addend: v, importIndex: idx });
    setWord(off, target);
  };

  // The interpreter state. Repeat instructions re-execute a run of earlier instructions, so the
  // program is executed by index range with the state shared.
  const st = { pos: 0, imp: 0, sectC: codeBase, sectD: dataBase };
  const run = (prog: number[], from: number, to: number) => {
    let i = from;
    while (i < to) {
      const at = i;
      const x = prog[i++];
      if (x >> 14 === 0) {                       // RelocBySectDWithSkip: skip words, relocate count by sectD
        const skip = (x >> 6) & 0xff, cnt = x & 0x3f;
        st.pos += skip * 4;
        for (let k = 0; k < cnt; k++) { relSect(st.pos, st.sectD); st.pos += 4; }
      } else if (x >> 13 === 0b010) {            // RelocGroup: a run of one kind
        const sub = (x >> 9) & 0xf, n = (x & 0x1ff) + 1;
        for (let k = 0; k < n; k++) {
          switch (sub) {
            case 0: relSect(st.pos, st.sectC); st.pos += 4; break;                                  // RelocBySectC
            case 1: relSect(st.pos, st.sectD); st.pos += 4; break;                                  // RelocBySectD
            case 2: relSect(st.pos, st.sectC); relSect(st.pos + 4, st.sectD); st.pos += 12; break;  // RelocTVector12
            case 3: relSect(st.pos, st.sectC); relSect(st.pos + 4, st.sectD); st.pos += 8; break;   // RelocTVector8
            case 4: relSect(st.pos, st.sectD); st.pos += 8; break;                                  // RelocVTable8
            case 5: relImport(st.pos, st.imp); st.imp++; st.pos += 4; break;                        // RelocImportRun
            default: throw new Error(`PEF reloc: group subopcode ${sub}`);
          }
        }
      } else if (x >> 13 === 0b011) {            // RelocSmIndex
        const sub = (x >> 9) & 0xf, idx = x & 0x1ff;
        if (sub === 0) { relImport(st.pos, idx); st.imp = idx + 1; st.pos += 4; }  // RelocSmByImport
        else if (sub === 1) st.sectC = sectAddr(idx);                               // RelocSmSetSectC
        else if (sub === 2) st.sectD = sectAddr(idx);                               // RelocSmSetSectD
        else if (sub === 3) { relSect(st.pos, sectAddr(idx)); st.pos += 4; }        // RelocSmBySection
        else throw new Error(`PEF reloc: small index subopcode ${sub}`);
      } else if (x >> 12 === 0b1000) {           // RelocIncrPosition
        st.pos += (x & 0xfff) + 1;
      } else if (x >> 12 === 0b1001) {           // RelocSmRepeat: the preceding blk instructions, rep times
        const blk = ((x >> 8) & 0xf) + 1, rep = (x & 0xff) + 1;
        for (let k = 0; k < rep; k++) run(prog, at - blk, at);
      } else if (x >> 10 === 0b101000) {         // RelocSetPosition
        st.pos = ((x & 0x3ff) * 65536) + prog[i++];
      } else if (x >> 10 === 0b101001) {         // RelocLgByImport
        const idx = ((x & 0x3ff) * 65536) + prog[i++];
        relImport(st.pos, idx); st.imp = idx + 1; st.pos += 4;
      } else if (x >> 10 === 0b101100) {         // RelocLgRepeat
        const blk = ((x >> 6) & 0xf) + 1, rep = ((x & 0x3f) * 65536) + prog[i++];
        for (let k = 0; k < rep; k++) run(prog, at - blk, at);
      } else if (x >> 10 === 0b101101) {         // RelocLgSetOrBySection
        const sub = (x >> 6) & 0xf, idx = ((x & 0x3f) * 65536) + prog[i++];
        if (sub === 0) { relSect(st.pos, sectAddr(idx)); st.pos += 4; }
        else if (sub === 1) st.sectC = sectAddr(idx);
        else if (sub === 2) st.sectD = sectAddr(idx);
        else throw new Error(`PEF reloc: large set/by-section subopcode ${sub}`);
      } else throw new Error(`PEF reloc: opcode ${x.toString(16)}`);
    }
  };
  const hdr = L + 56 + nlibs * 24 + nimps * 4;
  for (let r = 0; r < nrelsec; r++) {
    const o = hdr + r * 12;
    const sec = be16(d, o), cnt = be32(d, o + 4), first = be32(d, o + 8);
    if (!dataSec || sec !== dataSec.index) throw new Error(`PEF: relocations for section ${sec}, only the data section is supported`);
    const prog: number[] = [];
    const p = L + relOff + first;
    for (let k = 0; k < cnt; k++) prog.push(be16(d, p + 2 * k));
    st.pos = 0; st.imp = 0; st.sectC = codeBase; st.sectD = dataBase;
    run(prog, 0, prog.length);
  }

  const ent = (s: number, o: number) => (s === 0xffffffff ? null : { section: s | 0, offset: o });
  const main = ent(mainS, mainO);
  let toc = dataBase;
  if (main && dataSec && main.section === dataSec.index) toc = word(main.offset + 4);
  return {
    offset, sections, code, codeBase, codeEnd: codeBase + code.length, data, dataBase, dataEnd: dataBase + data.length,
    importBase, imports, exports, main, init: ent(initS, initO), term: ent(termS, termO), relocs, toc,
  };
}

// Offsets of every PEF container in a file (the "Joy!peff" tags, 16-byte aligned or not).
export function findContainers(file: Uint8Array): number[] {
  const out: number[] = [];
  for (let i = 0; i + 8 <= file.length; i++)
    if (file[i] === 0x4a && file[i + 1] === 0x6f && file[i + 2] === 0x79 && file[i + 3] === 0x21 &&
        file[i + 4] === 0x70 && file[i + 5] === 0x65 && file[i + 6] === 0x66 && file[i + 7] === 0x66) out.push(i);
  return out;
}

// Reading helpers over a loaded container's address space.
export function read32(p: PEF, addr: number): number | null {
  if (addr >= p.codeBase && addr + 4 <= p.codeEnd) return be32(p.code, addr - p.codeBase);
  if (addr >= p.dataBase && addr + 4 <= p.dataEnd) return be32(p.data, addr - p.dataBase);
  return null;
}

export function bytesAt(p: PEF, addr: number): { buf: Uint8Array; off: number } | null {
  if (addr >= p.codeBase && addr < p.codeEnd) return { buf: p.code, off: addr - p.codeBase };
  if (addr >= p.dataBase && addr < p.dataEnd) return { buf: p.data, off: addr - p.dataBase };
  return null;
}

// The NUL-terminated byte string at an address (at most 1024 bytes), or null.
export function cStringAt(p: PEF, addr: number): Uint8Array | null {
  const m = bytesAt(p, addr);
  if (!m) return null;
  let e = m.off;
  while (e < m.buf.length && m.buf[e] !== 0 && e - m.off < 1024) e++;
  if (e >= m.buf.length || m.buf[e] !== 0) return null;
  return m.buf.subarray(m.off, e);
}

// Self-check: node pef.ts <file> [offset]
if (import.meta.url === `file://${process.argv[1]}`) {
  const { readFileSync } = await import('node:fs');
  const f = new Uint8Array(readFileSync(process.argv[2]));
  const offs = process.argv[3] ? [Number(process.argv[3])] : findContainers(f);
  for (const off of offs) {
    const p = loadPEF(f, off);
    const counts: Record<string, number> = {};
    for (const r of p.relocs.values()) counts[r.kind] = (counts[r.kind] ?? 0) + 1;
    const hx = (x: number) => '0x' + x.toString(16);
    console.log(`container @${off}: code ${hx(p.codeBase)}+${hx(p.code.length)} data ${hx(p.dataBase)}+${hx(p.data.length)} imports ${hx(p.importBase)} x${p.imports.length} exports ${p.exports.length} toc ${hx(p.toc)}`);
    console.log(`  main ${JSON.stringify(p.main)} init ${JSON.stringify(p.init)} term ${JSON.stringify(p.term)} relocs ${p.relocs.size} ${JSON.stringify(counts)}`);
  }
}
