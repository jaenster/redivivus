// test_data.ts: the native tests on real data (README.md, "Tests on real data").
//
//   node test_data.ts --bin <build dir> --media <disc folder> --binary <Diablo_II_Installer_Fork0>
//                     [--rsrc <the installer's resource fork>] --work <dir>
//
// Each test runs a reconstructed function through `native_test` (data_test.cpp) on data from the
// disc's archives or the installer's resource fork, and compares what it computes with
//   - an independent reading of the same data written here from the file formats (RIFF, 'vers',
//     the StarCraft .fnt), and
//   - the original function itself, run on the same input in a PowerPC interpreter (ppcrun.ts)
//     over the installer's own code and data.
// Without --rsrc the tests that need the resource fork (ParseDecimal on the page strings, the
// installer's own 'vers') are skipped and say so.
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { loadPEF, bytesAt, cStringAt } from '../pef.ts';
import { buildOriginal } from '../features.ts';
import { readMpq, findMember, readMember, readMemberPrefix } from './mpqread.ts';
import { runOriginal } from './ppcrun.ts';

// ---------------------------------------------------------------------------------------------
// Arguments, reporting
// ---------------------------------------------------------------------------------------------
const args = new Map<string, string>();
{
  const a = process.argv.slice(2);
  for (let i = 0; i + 1 < a.length; i += 2) args.set(a[i].replace(/^--/, ''), a[i + 1]);
}
for (const k of ['bin', 'media', 'binary', 'work'])
  if (!args.get(k)) { console.error('usage: test_data.ts --bin <dir> --media <dir> --binary <Fork0> [--rsrc <Fork1>] --work <dir>'); process.exit(2); }
const BIN = join(args.get('bin')!, 'native_test');
const MEDIA = args.get('media')!;
const WORK = args.get('work')!;
mkdirSync(WORK, { recursive: true });

const pef = loadPEF(new Uint8Array(readFileSync(args.get('binary')!)), 0);
const orig = buildOriginal(pef);
const hex8 = (x: number) => (x >>> 0).toString(16).padStart(8, '0');
const toHex = (b: Uint8Array) => Buffer.from(b).toString('hex');

let failed = false;
type Tally = { what: string; cases: number; mismatches: number; shown: number };
const tally = (what: string): Tally => ({ what, cases: 0, mismatches: 0, shown: 0 });
const check = (t: Tally, ok: boolean, detail: () => string) => {
  t.cases++;
  if (ok) return;
  t.mismatches++;
  if (t.shown++ < 8) console.log(`    MISMATCH ${t.what}: ${detail()}`);
};
const end = (t: Tally) => {
  console.log(`  ${t.what.padEnd(58)} ${String(t.cases).padStart(7)} cases, ${t.mismatches} mismatches`);
  if (t.mismatches) failed = true;
};
const native = (...a: string[]): string => {
  const r = spawnSync(BIN, a, { encoding: 'utf8', maxBuffer: 1 << 28 });
  if (r.status !== 0) throw new Error(`native_test ${a[0]} exited ${r.status}: ${r.stderr}`);
  return r.stdout;
};

// The original's functions this uses (survey names; the sources carry the same addresses).
const A = {
  FindRiffChunk: 0x100088ac, ParseWaveFile: 0x10008910, InstallTypeToFlags: 0x1000a59c, FatalError: 0x100003ac,
  CompareVersRecords: 0x10006450, ResetInstallState: 0x10002b28, ParseDecimal: 0x1000d2dc,
  TextDrawGlyph: 0x1000e778, TextBlitGlyphRLE: 0x1000e7b0, TextGetCharWidth: 0x1000e8e8, TextResetClip: 0x1000e998,
  TextSetSurface: 0x1000e9b8, TextSetFont: 0x1000e9d4, TextSetColor: 0x1000ea74, TextFindLineEnd: 0x1000eb14,
  TextDrawLine: 0x1000edac, TextDrawLines: 0x1000f020, TextAdjustVertical: 0x1000f248, TextDrawInRect: 0x1000f298,
};
// The original's data the tests read (survey, globals.tsv).
const D = {
  installFiles: 0x1001b230, macToPc: 0x1001f6eb, textWordWrap: 0x1001f6ea, textFont: 0x1001afbc,
  colorTables: 0x10020398, penX: 0x100203cc, dirtyRect: 0x100203d0, clipRect: 0x100203d8,
};
const BUF = 0x60000000, CELL = 0x61000000, CELL2 = 0x61000010, CELL3 = 0x61000020;

const seedBytes = (m: Map<number, number>, at: number, b: Uint8Array) => { for (let i = 0; i < b.length; i++) m.set(at + i, b[i]); };
const seed32 = (m: Map<number, number>, at: number, v: number) => seedBytes(m, at, Uint8Array.of(v >>> 24, v >>> 16, v >>> 8, v));
const seed16 = (m: Map<number, number>, at: number, v: number) => seedBytes(m, at, Uint8Array.of(v >>> 8, v));
const mem8 = (m: Map<number, number>, a: number) => m.get(a) ?? bytesAt(pef, a)!.buf[bytesAt(pef, a)!.off];
const mem32 = (m: Map<number, number>, a: number) => ((mem8(m, a) << 24) | (mem8(m, a + 1) << 16) | (mem8(m, a + 2) << 8) | mem8(m, a + 3)) >>> 0;
const mem16s = (m: Map<number, number>, a: number) => (((mem8(m, a) << 8) | mem8(m, a + 1)) << 16) >> 16;

// ---------------------------------------------------------------------------------------------
// Resource forks
// ---------------------------------------------------------------------------------------------
type Resource = { id: number; name: string | null; data: Buffer };
function parseResourceFork(b: Buffer): Map<string, Resource[]> {
  const dataOff = b.readUInt32BE(0), mapOff = b.readUInt32BE(4);
  const typeList = mapOff + b.readUInt16BE(mapOff + 24), nameList = mapOff + b.readUInt16BE(mapOff + 26);
  const out = new Map<string, Resource[]>();
  const ntypes = b.readUInt16BE(typeList) + 1;
  for (let t = 0; t < ntypes; t++) {
    const e = typeList + 2 + 8 * t;
    const type = b.toString('latin1', e, e + 4), n = b.readUInt16BE(e + 4) + 1, refs = typeList + b.readUInt16BE(e + 6);
    const list: Resource[] = [];
    for (let k = 0; k < n; k++) {
      const r = refs + 12 * k;
      const id = b.readInt16BE(r), nameOff = b.readInt16BE(r + 2), off = b.readUInt32BE(r + 4) & 0xffffff;
      const len = b.readUInt32BE(dataOff + off);
      const name = nameOff === -1 ? null : b.toString('latin1', nameList + nameOff + 1, nameList + nameOff + 1 + b[nameList + nameOff]);
      list.push({ id, name, data: b.subarray(dataOff + off + 4, dataOff + off + 4 + len) });
    }
    out.set(type, list);
  }
  return out;
}
const pascalList = (d: Buffer): Buffer[] => {
  const n = d.readUInt16BE(0), out: Buffer[] = [];
  for (let k = 0, p = 2; k < n; k++) { out.push(d.subarray(p + 1, p + 1 + d[p])); p += 1 + d[p]; }
  return out;
};

const resources = readMpq(readFileSync(join(MEDIA, 'InstallerResources.mpq')));
const resourcesBuf = readFileSync(join(MEDIA, 'InstallerResources.mpq'));
const tomeBuf = readFileSync(join(MEDIA, 'InstallerTome.mpq'));
const tome = readMpq(tomeBuf);
const rsrc = args.get('rsrc') ? parseResourceFork(readFileSync(args.get('rsrc')!)) : null;

// =============================================================================================
// 1. RIFF: FindRiffChunk / ParseWaveFile on the four SetupDat\Audio members
// =============================================================================================
// The model, from the RIFF format: after the 12-byte RIFF/WAVE header, chunks of an 8-byte header
// (tag, little-endian size) and a body, padded to an even size. FindRiffChunk's contract (its
// comment): *remaining drops by every header and skipped body; NULL when a header or a skipped body
// does not fit.
type Find = { off: number; size: number; rem: number };
const tagOf = (s: string) => ((s.charCodeAt(0) << 24) | (s.charCodeAt(1) << 16) | (s.charCodeAt(2) << 8) | s.charCodeAt(3)) >>> 0;
function modelFind(b: Uint8Array, start: number, rem: number, id: number): Find {
  let pos = start;
  for (;;) {
    if (rem < 8) return { off: -1, size: 0, rem };
    rem -= 8;
    const tag = ((b[pos] << 24) | (b[pos + 1] << 16) | (b[pos + 2] << 8) | b[pos + 3]) >>> 0;
    const size = (b[pos + 4] | (b[pos + 5] << 8) | (b[pos + 6] << 16) | (b[pos + 7] << 24)) >>> 0;
    pos += 8;
    if (tag === id) return { off: pos, size, rem };
    const padded = size + (size & 1);
    if (rem < padded) return { off: -1, size: 0, rem };
    rem -= padded;
    pos += padded;
  }
}
function modelParse(b: Uint8Array, n: number): string {
  if (n < 12) return '-1';
  const le16 = (o: number) => b[o] | (b[o + 1] << 8), le32 = (o: number) => (le16(o) | (le16(o + 2) << 16)) >>> 0;
  if (Buffer.from(b.subarray(0, 4)).toString('latin1') !== 'RIFF' || Buffer.from(b.subarray(8, 12)).toString('latin1') !== 'WAVE') return '-1';
  const fmt = modelFind(b, 12, n - 12, tagOf('fmt '));
  if (fmt.off < 0 || fmt.size < 16 || fmt.rem < fmt.size) return '-1';
  const data = modelFind(b, fmt.off + fmt.size, fmt.rem - fmt.size, tagOf('data'));
  if (data.off < 0 || data.rem < data.size) return '-1';
  const f = fmt.off;
  return [data.off, data.size, le16(f), le16(f + 2), le32(f + 4), le32(f + 8), le16(f + 12), le16(f + 14), 0].join(' ');
}
// The original on the same bytes.
function origFind(b: Uint8Array, n: number, id: number): string {
  const m = new Map<number, number>();
  seed32(m, CELL, n - 12); seed32(m, CELL2, 0xa5a5a5a5);
  try {
    const r = runOriginal(pef, A.FindRiffChunk, [BUF + 12, CELL, id, CELL2], m, orig.glue, new Set(), [], [{ at: BUF, bytes: b.subarray(0, n) }]);
    const off = r.r3 ? r.r3 - BUF : -1;
    return `${off} ${off >= 0 ? mem32(m, CELL2) : 0} ${mem32(m, CELL)}`;
  } catch (e) { return `original: ${(e as Error).message}`; }
}
function origParse(b: Uint8Array, n: number): string {
  const m = new Map<number, number>();
  seed32(m, CELL, n);
  seedBytes(m, CELL2, new Uint8Array(0x12).fill(0xa5));
  try {
    const r = runOriginal(pef, A.ParseWaveFile, [BUF, CELL, CELL2], m, orig.glue, new Set([A.FindRiffChunk]), [], [{ at: BUF, bytes: b.subarray(0, n) }]);
    if (!r.r3) return '-1';
    const u16 = (o: number) => (mem8(m, CELL2 + o) << 8) | mem8(m, CELL2 + o + 1);
    return [r.r3 - BUF, mem32(m, CELL), u16(0), u16(2), mem32(m, CELL2 + 4), mem32(m, CELL2 + 8), u16(12), u16(14), u16(16)].join(' ');
  } catch (e) { return `original: ${(e as Error).message}`; }
}

function testWav() {
  console.log('\n-- RIFF: FindRiffChunk, ParseWaveFile on SetupDat\\Audio\\*.wav (InstallerResources.mpq)');
  const files: { name: string; path: string; data: Buffer }[] = [];
  mkdirSync(join(WORK, 'wav'), { recursive: true });
  for (const n of ['StartSetup', 'ClickItem', 'ClickBattleNet', 'HoverItem']) {
    const member = `SetupDat\\Audio\\${n}.wav`;
    const blk = findMember(resources, member);
    if (blk < 0) throw new Error(`${member} is not in InstallerResources.mpq`);
    const { data, readable } = readMemberPrefix(resourcesBuf, resources, blk, member);
    const parsed = modelParse(data, data.length).split(' ').map(Number);
    console.log(`  ${member}: ${data.length} bytes, ${readable} decoded (the rest are ADPCM sectors, zero here); fmt ${parsed.slice(2, 8).join('/')} data at ${parsed[0]}, ${parsed[1]} bytes`);
    if (parsed[0] > readable) throw new Error(`${member}: the headers are not in the decoded part`);
    const path = join(WORK, 'wav', `${n}.wav`);
    writeFileSync(path, data);
    files.push({ name: `${n}.wav`, path, data });
  }
  const out = native('wav', ...files.map(f => f.path)).trim().split('\n');
  const tn = tally('RIFF: ours against the RIFF model'), to = tally('RIFF: ours against the original (interpreted)');
  for (const l of out) {
    const w = l.split(' ');
    const f = files.find(x => x.name === w[0])!;
    const n = Number(w[1]);
    const ours = w.slice(w[2] === 'find' ? 4 : 3).join(' ');
    let model: string, original: string;
    if (w[2] === 'find') {
      const id = tagOf(w[3].padEnd(4, ' '));
      const mf = n < 12 ? { off: -1, size: 0, rem: 0 } : modelFind(f.data, 12, n - 12, id);
      model = `${mf.off} ${mf.off >= 0 ? mf.size : 0} ${mf.rem}`;
      original = n < 12 ? model : origFind(f.data, n, id);
    } else {
      model = modelParse(f.data.subarray(0, n), n);
      original = origParse(f.data, n);
    }
    check(tn, ours === model, () => `${w[0]} length ${n} ${w[2]} ${w[2] === 'find' ? w[3] : ''}: ours ${ours}, model ${model}`);
    check(to, ours === original, () => `${w[0]} length ${n} ${w[2]} ${w[2] === 'find' ? w[3] : ''}: ours ${ours}, original ${original}`);
  }
  end(tn); end(to);
}

// =============================================================================================
// 2. InstallTypeToFlags against the install table's masks
// =============================================================================================
function testInstallType() {
  console.log('\n-- InstallTypeToFlags (types 1-6) against the install table at 0x1001b230');
  const tOrig = tally('InstallTypeToFlags: ours against the original'), tSet = tally('InstallTypeToFlags: records selected, against the products');
  const tBad = tally('InstallTypeToFlags: invalid types reach FatalError');
  const ours = new Map<number, number>();
  for (const l of native('insttype').trim().split('\n')) {
    const m = /^type (-?\d+) flags 0x([0-9a-f]+)$/.exec(l)!;
    ours.set(Number(m[1]), parseInt(m[2], 16));
  }
  // the records, from the original's data: flags at +0x10, the source name at +0x08
  const records = Array.from({ length: 26 }, (_, i) => {
    const at = D.installFiles + 0xb4 * i;
    const str = (o: number) => { const p = mem32(new Map(), at + o); const s = p ? cStringAt(pef, p) : null; return s ? Buffer.from(s).toString('latin1') : ''; };
    return { i, flags: mem32(new Map(), at + 0x10), volume: str(0), destination: str(4), source: str(8), fileName: str(12) };
  });
  // What each product needs, from the page texts (STR# 2003 ISel, 2006 Upgr): 1 single player
  // (the game), 2 multiplayer (+ Battle.net updater, the Play disc's graphics), 3 full (+ the
  // Cinematics disc's movies), 4 single -> multi, 5 single -> full, 6 multi -> full; Draw- and
  // InputSprocket come with a game install (1-3), and so does everything stored into the Sounds
  // archive (the CD key, the owner name, copies of the game, Storm and BNUpdate files). Disc records
  // go with what is copied from the disc.
  const need = (r: typeof records[0]): number[] => {
    const s = `${r.volume} ${r.source} ${r.fileName}`;
    if (/Diablo II Sounds$/.test(r.destination)) return [1, 2, 3];
    if (/Install Disc/.test(s)) return [1, 2, 3, 4, 5];       // the Tome is on it; 6 copies nothing from it
    if (/BNUpdate/.test(s)) return [2, 3, 4, 5];
    if (/Play Disc|Graphics/.test(s)) return [2, 3, 4, 5];
    if (/Cinematics|Movies/.test(s)) return [3, 5, 6];
    return [1, 2, 3];
  };
  for (let t = 1; t <= 6; t++) {
    const r = runOriginal(pef, A.InstallTypeToFlags, [t], new Map(), orig.glue);
    check(tOrig, r.r3 === ours.get(t) && r.calls.length === 0, () => `type ${t}: ours 0x${hex8(ours.get(t) ?? 0)}, original 0x${hex8(r.r3)} ${r.calls.map(c => c.target).join(',')}`);
    for (const rec of records) {
      const selected = (rec.flags & (ours.get(t) ?? 0)) !== 0;   // ComputeInstallSize/InstallThreadProc: mask & flags
      check(tSet, selected === need(rec).includes(t), () => `type ${t} record ${rec.i} (${rec.source || rec.volume}, flags 0x${hex8(rec.flags)}): ${selected ? 'selected' : 'not selected'}`);
    }
  }
  for (const t of [-1, 0, 7, 8, 100, 0x7fffffff, -0x80000000]) {
    const r = spawnSync(BIN, ['insttype', String(t)], { encoding: 'utf8' });
    const o = runOriginal(pef, A.InstallTypeToFlags, [t], new Map(), orig.glue);
    const msg = o.calls[0] ? cStringAt(pef, o.calls[0].r3) : null;
    const origFatal = o.calls.length === 1 && o.calls[0].target === '0x' + A.FatalError.toString(16) && !!msg && Buffer.from(msg).toString('latin1') === 'Unknown install type';
    check(tBad, r.status !== 0 && /STUB REACHED: \S*FatalError/.test(r.stderr) && origFatal, () => `type ${t}: ours exit ${r.status} ${r.stderr.trim()}, original ${o.calls.map(c => c.target).join(',')}`);
  }
  end(tOrig); end(tSet); end(tBad);
}

// =============================================================================================
// 3. CompareVersRecords on real 'vers' resources, ResetInstallState
// =============================================================================================
// The documented order of a NumVersion (Apple, Inside Macintosh / TN 1132): major, then the
// minor/bug byte, then the stage (development 0x20 < alpha 0x40 < beta 0x60 < final 0x80), then
// the non-release revision: the four bytes as one unsigned big-endian number.
const modelVers = (a: number, b: number) => (a >>> 0) > (b >>> 0) ? 1 : (a >>> 0) < (b >>> 0) ? -1 : 0;

function testVers() {
  console.log("\n-- CompareVersRecords on the 'vers' resources");
  const real: { what: string; v: number }[] = [];
  const addVers = (what: string, fork: Map<string, Resource[]>) => {
    for (const r of fork.get('vers') ?? []) {
      const d = r.data;
      const short = d.subarray(7, 7 + d[6]).toString('latin1');
      real.push({ what: `${what} vers ${r.id} "${short}"`, v: d.readUInt32BE(0) });
    }
  };
  for (const n of ['RF.Diablo II', 'RF.Storm', 'RF.BNUpdate', 'RF.DrawSprocketLib', 'RF.InputSprocket Extension']) {
    const blk = findMember(tome, n);
    if (blk < 0) throw new Error(`${n} is not in InstallerTome.mpq`);
    addVers(`Tome ${n}`, parseResourceFork(readMember(tomeBuf, tome, blk, n)));
  }
  if (rsrc) addVers('installer', rsrc);
  else console.log('  (no --rsrc: the installer\'s own vers resources are not included)');
  for (const r of real) console.log(`  ${hex8(r.v)}  ${r.what}`);
  const pairs: [number, number][] = [];
  for (const a of real) for (const b of real) pairs.push([a.v, b.v]);
  const realPairs = pairs.length;
  // every combination of boundary bytes, and random pairs
  const vals: number[] = [];
  for (const ma of [0, 1, 0xff]) for (const mi of [0, 0x10, 0x11]) for (const st of [0x20, 0x60, 0x80, 0xff]) for (const nr of [0, 1, 0xff])
    vals.push(((ma << 24) | (mi << 16) | (st << 8) | nr) >>> 0);
  for (const a of vals) for (const b of vals) pairs.push([a, b]);
  let s = 0x2545f491;
  const rnd = () => { s ^= s << 13; s ^= s >>> 17; s ^= s << 5; return s >>> 0; };
  for (let k = 0; k < 20000; k++) { const a = rnd(); pairs.push([a, k & 1 ? rnd() : (a ^ (1 << (rnd() & 31))) >>> 0]); }
  const path = join(WORK, 'vers.txt');
  writeFileSync(path, pairs.map(([a, b]) => `${hex8(a)} ${hex8(b)}`).join('\n') + '\n');
  const out = native('vers', path).trim().split('\n');
  const tm = tally('CompareVersRecords: ours against the NumVersion order'), to = tally('CompareVersRecords: ours against the original');
  const tr = tally('CompareVersRecords: of which real resources');
  out.forEach((l, k) => {
    const [a, b, r] = l.split(' ');
    const x = parseInt(a, 16), y = parseInt(b, 16), ours = Number(r);
    const m = new Map<number, number>();
    seed32(m, CELL, x); seed32(m, CELL2, y);
    const o = runOriginal(pef, A.CompareVersRecords, [CELL, CELL2], m, orig.glue).r3 | 0;
    check(tm, ours === modelVers(x, y), () => `${a} vs ${b}: ours ${ours}, model ${modelVers(x, y)}`);
    check(to, ours === o, () => `${a} vs ${b}: ours ${ours}, original ${o}`);
    if (k < realPairs) check(tr, ours === o && ours === modelVers(x, y), () => `${a} vs ${b}`);
  });
  end(tm); end(to); end(tr);
}

function testReset() {
  console.log('\n-- ResetInstallState on 0xA5-filled state');
  const regions: [number, number][] = [[0x1001af10, 0x24]];
  for (let i = 0; i < 26; i++) regions.push([D.installFiles + 0xb4 * i + 0x24, 0x90]);
  regions.push([0x1001c478, 1120], [0x1001c8d8, 1120], [0x1001cd38, 70], [0x1001cd80, 70], [0x1001cdc6, 256]);
  const m = new Map<number, number>();
  for (const [a, n] of regions) seedBytes(m, a, new Uint8Array(n).fill(0xa5));
  const r = runOriginal(pef, A.ResetInstallState, [], m, orig.glue);
  const dump = new Map<string, string>();
  const lines: [string, number, number][] = [];
  for (let k = 0; k < 9; k++) lines.push([hex8(0x1001af10 + 4 * k), 0x1001af10 + 4 * k, 4]);
  for (const [a, n] of regions.slice(1)) lines.push([hex8(a), a, n]);
  for (const [name, a, n] of lines) dump.set(name, Array.from({ length: n }, (_, i) => mem8(m, a + i).toString(16).padStart(2, '0')).join(''));
  const t = tally('ResetInstallState: ours against the original');
  const ours = native('reset').trim().split('\n');
  for (const l of ours) {
    const [name, bytes] = l.split(' ');
    check(t, dump.get(name) === bytes, () => `${name}: ours ${bytes.slice(0, 40)}..., original ${dump.get(name)?.slice(0, 40)}...`);
  }
  check(t, ours.length === lines.length, () => `${ours.length} regions dumped, ${lines.length} expected`);
  const inside = (a: number) => regions.some(([s, n]) => a >= s && a < s + n) || a >= 0x7fe00000;
  const stray = [...r.writes.keys()].filter(a => !inside(a));
  check(t, stray.length === 0, () => `the original writes outside the state: ${stray.slice(0, 4).map(hex8).join(' ')}`);
  check(t, r.calls.length === 0, () => `the original calls ${r.calls.map(c => c.target).join(',')}`);
  const cleared = [...dump.values()].join('').match(/00/g)?.length ?? 0;
  console.log(`  ${lines.length} regions, ${[...dump.values()].join('').length / 2} bytes compared (${cleared} cleared by the original)`);
  end(t);
}

// =============================================================================================
// 4. ParseDecimal on the page STR# strings
// =============================================================================================
function testDecimal() {
  console.log('\n-- ParseDecimal on the page strings (STR# 2000-2006 of the resource fork)');
  if (!rsrc) { console.log('  skipped: no --rsrc'); return; }
  const strs: { page: string; idx: number; s: Buffer }[] = [];
  for (const r of rsrc.get('STR#') ?? []) if (r.id >= 2000 && r.id <= 2006) pascalList(r.data).forEach((s, k) => strs.push({ page: `${r.id} ${r.name}`, idx: k + 1, s }));
  // the tags, read as survey.md describes them
  const TAGS = new Set(['POS', 'CLK', 'URL', 'APP', 'INS', 'REQ', 'ESC', 'HOT', 'BIG', 'MED', 'SML', 'BLU', 'YEL']);
  let tags = 0, numbers = 0;
  const unknown: string[] = [];
  const cases: [Buffer, number, boolean][] = [];
  for (const { s } of strs) {
    for (let i = 0; i <= s.length; i++) cases.push([s, i, false]);
    for (const m of s.toString('latin1').matchAll(/<(\w{3})([^>]*)>/g)) {
      tags++;
      if (!TAGS.has(m[1])) unknown.push(m[0]);
      if (['POS', 'INS', 'REQ'].includes(m[1])) {
        // the numbers: after the tag and one separator, and (POS) after the first number and one separator
        let at = m.index! + 5;
        cases.push([s, at, true]); numbers++;
        if (m[1] === 'POS') { while (/\d/.test(String.fromCharCode(s[at]))) at++; cases.push([s, at + 1, true]); numbers++; }
      }
    }
  }
  console.log(`  ${strs.length} strings on 7 pages, ${tags} tags (${unknown.length ? 'unknown: ' + unknown.join(' ') : 'all of the 13 kinds survey.md lists'}), ${numbers} tag numbers`);
  const path = join(WORK, 'decimal.txt');
  writeFileSync(path, cases.map(([s, i]) => `${toHex(s)} ${i}`).join('\n') + '\n');
  const out = native('decimal', path).trim().split('\n');
  const tm = tally('ParseDecimal: ours against leading digits'), to = tally('ParseDecimal: ours against the original'), tt = tally('ParseDecimal: of which tag numbers');
  out.forEach((l, k) => {
    const [, off, v, endAt] = l.split(' ').map(Number);
    const [s, i, isTag] = cases[k];
    let e = i, val = 0;
    while (e < s.length && s[e] >= 0x30 && s[e] <= 0x39) val = (val * 10 + s[e++] - 0x30) | 0;
    const m = new Map<number, number>();
    seedBytes(m, BUF, Uint8Array.from([...s, 0]));
    seed32(m, CELL, BUF + i);
    const o = runOriginal(pef, A.ParseDecimal, [CELL], m, orig.glue);
    const oEnd = mem32(m, CELL) - BUF;
    check(tm, v === val && endAt === e && off === i, () => `"${s.toString('latin1')}" at ${i}: ours ${v} to ${endAt}, model ${val} to ${e}`);
    check(to, v === (o.r3 | 0) && endAt === oEnd, () => `"${s.toString('latin1')}" at ${i}: ours ${v} to ${endAt}, original ${o.r3 | 0} to ${oEnd}`);
    if (isTag) check(tt, v === val && v === (o.r3 | 0) && endAt === e && endAt === oEnd, () => `"${s.toString('latin1')}" at ${i}`);
  });
  end(tm); end(to); end(tt);
}

// =============================================================================================
// 5. The text engine with the real fonts
// =============================================================================================
type Font = { name: string; file: Buffer; low: number; high: number; maxW: number; maxH: number; glyph: (c: number) => { w: number; h: number; x: number; y: number; data: number } | null };
function readFont(name: string): Font {
  const member = `SetupDat\\Font\\${name}.fnt`;
  const file = readMember(resourcesBuf, resources, findMember(resources, member), member);
  if (file.toString('latin1', 0, 4) !== 'FONT') throw new Error(`${member}: no FONT magic`);
  const low = file[4], high = file[5];
  return {
    name, file, low, high, maxW: file[6], maxH: file[7],
    glyph: (c: number) => {
      if (c < low || c > high) return null;
      const off = file.readUInt32LE(8 + 4 * (c - low));
      return off ? { w: file[off], h: file[off + 1], x: file[off + 2], y: file[off + 3], data: off + 4 } : null;
    },
  };
}
// The MacRoman -> code page 437 map, from the original's data.
const MAP = (() => { const m = bytesAt(pef, D.macToPc)!; return m.buf.subarray(m.off, m.off + 256); })();
// The engine's settings after TextSetFont (Font.cpp and DiabInst's FontSelect): spacing 1, line gap
// 3, tab stop twice the widest glyph (a byte), the font's height as the line height.
const SPACING = 1, GAP = 3;
const tabOf = (f: Font) => (f.maxW << 1) & 0xff;
function modelWidth(f: Font, ch: number): number {
  const c = MAP[ch];
  if ([1, 2, 3, 4, 5, 6, 7, 10, 12, 13, 0x12, 0x13, 0x14, 0x1a].includes(c)) return 0;
  if (c === 9) return tabOf(f);
  if (c === 32) return f.maxW >> 1;
  const g = f.glyph(c);
  return g ? g.w + SPACING + g.x : 0;
}
// A line from the pen: '\n' ends it after itself, '\f' at itself; without wrapping the character
// that passes the clip's right edge ends it, with wrapping the word that does (spaces, tabs and the
// alignment codes separate words; colour codes and '\r' between words do not count).
function modelFindLineEnd(f: Font, s: Uint8Array, i: number, wrap: boolean, left: number, right: number, pen: number): { end: number; pen: number } {
  const tab = () => { pen -= (pen - left) % tabOf(f); pen += tabOf(f); };
  if (!wrap) {
    for (; s[i]; i++) {
      const c = s[i];
      if (c === 32) pen += f.maxW >> 1;
      else if (c === 9) tab();
      else if (c === 10) return { end: i + 1, pen };
      else if (c === 12) return { end: i, pen };
      else if (c !== 0x1a && c !== 0x12 && c !== 0x13) { pen += modelWidth(f, c); if (pen > right) return { end: i, pen }; }
    }
    return { end: i, pen };
  }
  while (s[i]) {
    for (; s[i]; i++) {
      const c = s[i];
      if (c < 8) continue;
      if (c === 32) pen += f.maxW >> 1;
      else if (c === 9) tab();
      else if (c === 10) return { end: i + 1, pen };
      else if (c === 12) return { end: i, pen };
      else if (c !== 0x1a && c !== 13 && c !== 0x12 && c !== 0x13) break;
    }
    const wordX = pen;
    if (wordX > right) return { end: i, pen };
    const word = i;
    for (; s[i] && ![32, 9, 10, 12, 0x1a, 0x12, 0x13].includes(s[i]); i++) pen += modelWidth(f, s[i]);
    if (pen > right) return { end: word, pen: wordX };
  }
  return { end: i, pen };
}
// Left-aligned drawing into a 592x432 surface with colour table 0 (values 0x10 + colour). Glyph
// data, StarCraft .fnt: each byte skips byte >> 3 transparent pixels (row-major over the glyph's
// width x height), then draws one pixel of colour byte & 7 unless that is 0.
const W = 592, H = 432;
function modelDraw(f: Font, s: Uint8Array, x: number, y: number, right: number, bottom: number): { rest: number; surface: Uint8Array } {
  const surface = new Uint8Array(W * H);
  let i = 0;
  if (x >= 0 && y >= 0 && x <= right && y + f.maxH <= bottom) {
    let penX = x, penY = y;
    while (s[i]) {
      const start = penX;
      const { end } = modelFindLineEnd(f, s, i, true, 0, right, penX);
      penX = start;
      for (; i < end; i++) {
        const c = s[i];
        if (c === 0 || c === 12) break;
        if (c === 10 || c === 13 || c === 0x1a) continue;
        if (c === 32) { penX += f.maxW >> 1; continue; }
        const g = f.glyph(MAP[c]);
        if (!g) continue;
        let p = 0, k = g.data;
        while (p < g.w * g.h) {
          const b = f.file[k++];
          p += b >> 3;
          if (p >= g.w * g.h) break;
          if (b & 7) { surface[(penY + g.y + Math.floor(p / g.w)) * W + penX + g.x + (p % g.w)] = 0x10 + (b & 7); p++; }
        }
        penX += g.x + g.w + SPACING;
      }
      penX = 0;
      penY += GAP + f.maxH;
      if (s[i] === 12) { i++; break; }
      if (penY + f.maxH > bottom) break;
    }
  }
  return { rest: s[i] ? i : -1, surface };
}

// The original engine: the font as FontLoad leaves it on the PowerPC (offsets turned into 32-bit
// pointers), at FONT; the surface at SURF.
const FONT = 0x62000000, SURF = 0x63000000, TEXT = 0x64000000;
const FONT_FUNCS = new Set([A.TextDrawGlyph, A.TextBlitGlyphRLE, A.TextGetCharWidth, A.TextResetClip, A.TextSetSurface, A.TextSetFont,
  A.TextSetColor, A.TextFindLineEnd, A.TextDrawLine, A.TextDrawLines, A.TextAdjustVertical, A.TextDrawInRect]);
function originalEngine(f: Font): Map<number, number> {
  const m = new Map<number, number>();
  const img = Uint8Array.from(f.file);
  for (let c = f.low; c <= f.high; c++) {
    const at = 8 + 4 * (c - f.low), off = f.file.readUInt32LE(at);
    const p = off ? FONT + off : 0;
    img[at] = p >>> 24; img[at + 1] = (p >>> 16) & 0xff; img[at + 2] = (p >>> 8) & 0xff; img[at + 3] = p & 0xff;
  }
  seedBytes(m, FONT, img);
  for (let k = 0; k < 6; k++) for (let j = 0; j < 8; j++) m.set(D.colorTables + 8 * k + j, 0x10 * (k + 1) + j);
  const run = (fn: number, a: number[]) => runOriginal(pef, fn, a, m, orig.glue, FONT_FUNCS, [[SURF, SURF + W * H]]);
  run(A.TextSetSurface, [SURF, W, H]);
  run(A.TextSetFont, [0]);
  run(A.TextSetFont, [FONT]);
  return m;
}

function testFont() {
  console.log('\n-- the text engine with SetupDat\\Font\\font16/16x/32.fnt (TextGetCharWidth, TextFindLineEnd, TextDrawInRect)');
  // texts: the visible text of every page string, the license text (STR# 1000), and random ones
  const pageTexts: Buffer[] = [];
  if (rsrc) for (const r of rsrc.get('STR#') ?? []) if ((r.id >= 2000 && r.id <= 2006) || r.id === 1000 || r.id === 3002)
    for (const s of pascalList(r.data)) pageTexts.push(Buffer.from(s.toString('latin1').replace(/<[^>]*>/g, ''), 'latin1'));
  if (!rsrc) pageTexts.push(Buffer.from('Install Diablo II\nOptions\nUpgrade Installation\nView Readme\nExit Installer', 'latin1'));
  let s = 0x1234567;
  const rnd = (n: number) => { s ^= s << 13; s ^= s >>> 17; s ^= s << 5; return (s >>> 0) % n; };
  const randomText = (len: number, alphabet: number[]) => Buffer.from(Array.from({ length: len }, () => alphabet[rnd(alphabet.length)]));
  const printable = [...Array.from({ length: 95 }, (_, k) => 32 + k), ...Array.from({ length: 128 }, (_, k) => 128 + k)];
  const anyByte = [...printable, 9, 10, 12, 13, 1, 2, 3, 7, 0x12, 0x13, 0x1a, 32, 32, 32];
  const t = {
    wn: tally('TextGetCharWidth: ours against the .fnt model'), wo: tally('TextGetCharWidth: ours against the original'),
    fn: tally('TextFindLineEnd: ours against the model'), fo: tally('TextFindLineEnd: ours against the original'),
    dn: tally('TextDrawInRect: ours against the model (rest, pixels)'), do: tally('TextDrawInRect: ours against the original (rest, dirty, pixels)'),
  };
  let pixels = 0, drawn = 0;
  for (const name of ['font16', 'font16x', 'font32']) {
    const f = readFont(name);
    const base = originalEngine(f);
    // cases
    const find: [number, number, number, number, Buffer][] = [];
    const texts = [...pageTexts, ...Array.from({ length: 60 }, () => randomText(1 + rnd(120), anyByte))];
    for (const tx of texts) for (const wrap of [0, 1]) for (const right of [40, 150, 591]) {
      const left = rnd(3) === 0 ? 20 : 0;
      find.push([wrap, left, right, left + rnd(Math.max(1, right - left)), tx]);
    }
    // drawing: only characters the font has a glyph for (the line drawer looks glyphs up without a
    // range check), spaces and line feeds; inside the surface
    const drawable = printable.filter(c => c === 32 || (MAP[c] >= f.low && f.glyph(MAP[c]) !== null));
    const clean = (b: Buffer) => Buffer.from([...b].filter(c => c === 10 || drawable.includes(c)));
    const draw: [number, number, number, number, Buffer][] = [];
    for (const tx of pageTexts.slice(0, 40)) draw.push([10 + rnd(40), 10 + rnd(60), [150, 300, 560][rnd(3)], [120, 431][rnd(2)], clean(tx)]);
    for (let k = 0; k < 12; k++) draw.push([rnd(100), rnd(200), 300 + rnd(250), 200 + rnd(231), Buffer.from(randomText(40 + rnd(200), [...drawable, 32, 32, 10]))]);
    const casesPath = join(WORK, `${name}.cases`), surfPath = join(WORK, `${name}.surfaces`);
    writeFileSync(casesPath, [...find.map(([w, l, r, p, tx]) => `find ${w} ${l} ${r} ${p} ${toHex(tx)}`),
      ...draw.map(([x, y, r, b, tx]) => `draw ${x} ${y} ${r} ${b} ${toHex(tx)}`)].join('\n') + '\n');
    const fntPath = join(WORK, `${name}.fnt`);
    writeFileSync(fntPath, f.file);
    const out = native('font', fntPath, casesPath, surfPath).trim().split('\n');
    const surfaces = readFileSync(surfPath);
    let li = 0;
    // widths
    const runO = (m: Map<number, number>, fn: number, a: number[]) => runOriginal(pef, fn, a, m, orig.glue, FONT_FUNCS, [[SURF, SURF + W * H]]);
    for (let c = 0; c < 256; c++) {
      const w = Number(out[li++].split(' ')[2]);
      const ow = runO(base, A.TextGetCharWidth, [c]).r3;
      check(t.wn, w === modelWidth(f, c), () => `${name} char 0x${c.toString(16)}: ours ${w}, model ${modelWidth(f, c)}`);
      check(t.wo, w === ow, () => `${name} char 0x${c.toString(16)}: ours ${w}, original ${ow}`);
    }
    const st = out[li++];
    const wantState = `state tab ${tabOf(f)} spacing ${SPACING} gap ${GAP} flags 0x11 height ${f.maxH}`;
    check(t.wn, st === wantState, () => `${name}: ours "${st}", model "${wantState}"`);
    // line ends
    for (const [wrap, left, right, pen, tx] of find) {
      const [, e, p] = out[li++].split(' ').map(Number);
      const s0 = Uint8Array.from([...tx, 0]);
      const md = modelFindLineEnd(f, s0, 0, wrap === 1, left, right, pen);
      const m = base;
      m.set(D.textWordWrap, wrap);
      seed16(m, D.clipRect, left); seed16(m, D.clipRect + 4, right); seed32(m, D.penX, pen);
      seedBytes(m, TEXT, s0);
      const o = runO(m, A.TextFindLineEnd, [TEXT]);
      const oe = o.r3 - TEXT, op = mem32(m, D.penX) | 0;
      const what = () => `${name} wrap ${wrap} clip ${left}..${right} pen ${pen} "${tx.toString('latin1').slice(0, 40)}"`;
      check(t.fn, e === md.end && p === md.pen, () => `${what()}: ours ${e}/${p}, model ${md.end}/${md.pen}`);
      check(t.fo, e === oe && p === op, () => `${what()}: ours ${e}/${p}, original ${oe}/${op}`);
    }
    // drawing
    draw.forEach(([x, y, right, bottom, tx], k) => {
      const [, rest, dl, dt, dr, db] = out[li++].split(' ').map(Number);
      const ours = surfaces.subarray(k * W * H, (k + 1) * W * H);
      const s0 = Uint8Array.from([...tx, 0]);
      const md = modelDraw(f, s0, x, y, right, bottom);
      const m = base;
      runO(m, A.TextSetFont, [0]); runO(m, A.TextSetFont, [FONT]);
      seed16(m, D.clipRect + 4, right); seed16(m, D.clipRect + 6, bottom);
      seedBytes(m, TEXT, s0);
      const o = runO(m, A.TextDrawInRect, [x, y, TEXT]);
      const orest = o.r3 ? o.r3 - TEXT : -1;
      const od = [0, 2, 4, 6].map(q => mem16s(m, D.dirtyRect + q));
      let diffModel = 0, diffOrig = 0;
      for (let q = 0; q < W * H; q++) {
        if (ours[q]) pixels++;
        if (ours[q] !== md.surface[q]) diffModel++;
        if (ours[q] !== (m.get(SURF + q) ?? 0)) diffOrig++;
      }
      drawn++;
      for (const q of o.writes.keys()) if (q >= SURF && q < SURF + W * H) m.delete(q);
      const what = `${name} at ${x},${y} clip ${right}x${bottom} "${tx.toString('latin1').slice(0, 40)}"`;
      check(t.dn, rest === md.rest && diffModel === 0, () => `${what}: rest ours ${rest} model ${md.rest}, ${diffModel} pixels differ`);
      check(t.do, rest === orest && [dl, dt, dr, db].join() === od.join() && diffOrig === 0,
        () => `${what}: rest ours ${rest} original ${orest}, dirty ours ${[dl, dt, dr, db]} original ${od}, ${diffOrig} pixels differ`);
    });
    console.log(`  ${name}: chars ${f.low}-${f.high}, widest ${f.maxW}, height ${f.maxH}; ${find.length} line-end cases, ${draw.length} drawings`);
  }
  for (const k of Object.values(t)) end(k);
  console.log(`  ${drawn} drawings, ${pixels} pixels set in ours`);
}

testWav();
testInstallType();
testVers();
testReset();
testDecimal();
testFont();
console.log(failed ? '\ntest_data: FAILED' : '\ntest_data: all passed');
process.exit(failed ? 1 : 0);
