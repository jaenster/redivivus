// test_mpq.ts: test 4, the Mac MPQ writer (Mopaq/MPQAPI.cpp through mpq_mac) against an
// independent reader (mpqread.ts), and against DiabInst's Mopaq2000 (mpq_win.exe under wine).
//
//   node test_mpq.ts --bin <build dir> --media <dir with DiabloIISounds.mpq> --work <dir>
//                    [--wine-prefix <prefix>]
//
// --work is scratch space outside the repo. With --wine-prefix (a throwaway prefix run.sh makes),
// the Windows writer runs the same scenarios in <prefix>/drive_c/work and the outputs are compared
// byte for byte; every difference must be one of KNOWN below, with its cause. Wine is run headless
// (WINEDEBUG=-all, no menu builder); run.sh owns the prefix and stops its wineserver.
//
// The member contents are generated here from a fixed seed. The CD key the installer replay stores
// is a fixed string that is not a valid key (the letter A is not in the key alphabet).
import { copyFileSync, existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { join } from 'node:path';
import { readMpq, readMember, findMember, hash, ReadError, type Archive, type SectorStats } from './mpqread.ts';

const args = new Map<string, string>();
for (let i = 2; i + 1 < process.argv.length; i += 2) args.set(process.argv[i].replace(/^--/, ''), process.argv[i + 1]);
const BIN = args.get('bin'), MEDIA = args.get('media'), WORK = args.get('work'), PREFIX = args.get('wine-prefix');
if (!BIN || !MEDIA || !WORK) {
  console.error('usage: test_mpq.ts --bin <dir> --media <dir> --work <dir> [--wine-prefix <prefix>]');
  process.exit(2);
}
const SOUNDS = join(MEDIA, 'DiabloIISounds.mpq');

let failures = 0;
function report(label: string, cases: number, mismatches: number, note = '') {
  console.log(`  ${label.padEnd(58)} ${String(cases).padStart(7)} cases, ${mismatches} mismatches${note ? ', ' + note : ''}`);
  if (mismatches) failures++;
}
function detail(msg: string) {
  console.log(`    ${msg}`);
}

// ---- inputs --------------------------------------------------------------------------------
let rng = 0x5eed1234;
const next = () => ((rng = (Math.imul(rng, 1103515245) + 12345) >>> 0) >>> 8) & 0xff;
const random = (n: number) => Buffer.from(Array.from({ length: n }, next));
const text = (n: number) => {
  const words = ['diablo', 'tristram', 'cain', 'rogue', 'encampment', 'blood', 'moor', '\r\n', ' ', 'the', 'of'];
  let s = '';
  while (s.length < n) s += words[next() % words.length] + ' ';
  return Buffer.from(s.slice(0, n), 'latin1');
};
const FAKE_KEY = 'AAAAAAAAAAAAAAAA';
const FAKE_OWNER = 'Test Owner';

type Op = ['create', string, number, number] | ['add', string, number, string] | ['delete', string] | ['close'];
type Scenario = {
  name: string;
  base?: string;                // archive to start from (copied)
  ops: Op[];
  results: string[];            // the expected result of each op, as the transcript prints it
  members: Map<string, { data: string; flags: number }>; // expected at the end
  deleted: string[];
  listed: Set<string> | null;   // the expected (listfile) names; null: none expected
  listedFromBase: boolean;      // the list also holds what the opened archive's list gave
};

const DATA = new Map<string, Buffer>([
  ['text10000', text(10000)],
  ['random5000', random(5000)],
  ['text4096', text(4096)],
  ['text4000', text(4000)],
  ['three', Buffer.from('abc')],
  ['one', Buffer.from('z')],
  ['empty', Buffer.alloc(0)],
  ['text20000', text(20000)],
  ['random3000', random(3000)],
]);

// Builds a scenario and what the API documents for it (Mopaq/MPQAPI.cpp): a new archive (flag 8)
// keeps no file list unless created with flag 1; opening one (flag 4) reads its list; a name added
// again replaces the member with file flag 1 and fails with a collision without it; an empty
// member is refused; at close the list is written, or deleted when empty.
class Builder {
  sc: Scenario;
  open = false;
  session: Set<string> | null = null; // the open archive's list, null when suppressed
  lastList: Set<string> | null = null;
  constructor(name: string, base?: string) {
    this.sc = { name, base, ops: [], results: [], members: new Map(), deleted: [], listed: null, listedFromBase: !!base };
  }
  create(flags: number, maxFiles = 16) {
    this.sc.ops.push(['create', ARCH, flags, maxFiles]);
    this.sc.results.push('ok');
    this.open = true;
    if (flags & 8) this.session = flags & 1 ? new Set() : null;
    else this.session = new Set(this.lastList ?? []);
    return this;
  }
  add(name: string, flags: number, data: string) {
    this.sc.ops.push(['add', name, flags, data]);
    const ok = data !== 'empty' && (!this.sc.members.has(name) || (flags & 1) !== 0);
    this.sc.results.push(ok ? '1' : '0');
    if (ok) {
      this.sc.members.set(name, { data, flags });
      this.session?.add(name);
      this.sc.deleted = this.sc.deleted.filter((n) => n !== name);
    }
    return this;
  }
  delete(name: string) {
    this.sc.ops.push(['delete', name]);
    const ok = this.sc.members.has(name);
    this.sc.results.push(ok ? '1' : '0');
    if (ok) {
      this.sc.members.delete(name);
      this.session?.delete(name);
      this.sc.deleted.push(name);
    }
    return this;
  }
  close() {
    this.sc.ops.push(['close']);
    this.sc.results.push('1');
    this.lastList = this.session && this.session.size ? this.session : null;
    this.sc.listed = this.lastList;
    this.open = false;
    return this;
  }
}

const ARCH = 'a.mpq';
const scenarios: Scenario[] = [];
{
  // The installer (StarInstallerFiles.cpp): per member, open the existing archive (flag 4, 16), add
  // with 0x30201, close; the CD key first, then the owner name.
  const b = new Builder('installer replay on DiabloIISounds.mpq', SOUNDS);
  b.create(0x4).add('data\\global\\sfx\\cursor\\wavindx.wav', 0x30201, 'enc-key').close();
  b.create(0x4).add('data\\global\\sfx\\cursor\\curindx.wav', 0x30201, 'enc-owner').close();
  scenarios.push(b.sc);
}
for (const flags of [0x30201, 0x30001, 0x201]) {
  // a new archive (keeping its list only for 0x30201), members of 0 to 20000 bytes, a delete, a
  // replace, a collision, then a second session on the reopened archive
  const b = new Builder(`new archive, flags 0x${flags.toString(16)}`);
  b.create(flags === 0x30201 ? 0x9 : 0x8);
  for (const [name, data] of [
    ['data\\text10000.txt', 'text10000'], ['data\\random5000.bin', 'random5000'], ['data\\Sub\\text4096.txt', 'text4096'],
    ['three.bin', 'three'], ['one.bin', 'one'], ['empty.bin', 'empty'], ['data\\gone.txt', 'text4000'],
  ]) b.add(name, flags, data);
  b.delete('data\\gone.txt').delete('data\\never.txt');
  b.add('data\\text10000.txt', flags, 'random3000');
  b.add('data\\Sub\\text4096.txt', flags & ~1, 'text4000');
  b.close();
  b.create(0x4).add('data\\later.txt', flags, 'text20000').add('data\\gone.txt', flags, 'text4000').close();
  scenarios.push(b.sc);
}
{
  // 0x100 (Mopaq's own Compress): one sector only. The Mac Compress frees its static work buffer on
  // every call, so a second call in one process would free it twice (bug kept in ENCRYPT.CPP).
  const b = new Builder('new archive, flags 0x30101 (one sector)');
  b.create(0x9).add('data\\text4000.txt', 0x30101, 'text4000').close();
  scenarios.push(b.sc);
}
{
  // a hash table smaller than 16 entries: Mopaq2000 raises maxFiles to 16, the Mac rounds 3 up to 4
  const b = new Builder('new archive, maxFiles 3');
  b.create(0x9, 3).add('one.bin', 0x30201, 'one').add('three.bin', 0x30201, 'three').close();
  scenarios.push(b.sc);
}
{
  const b = new Builder('failures: open a missing archive, add and close without a handle');
  b.sc.ops.push(['create', 'missing.mpq', 0x4, 16], ['add', 'x.bin', 0x30201, 'three'], ['close']);
  b.sc.results.push('fail', '0', '0');
  scenarios.push(b.sc);
}

// ---- running -------------------------------------------------------------------------------
const wineEnv = PREFIX
  ? { ...process.env, WINEPREFIX: PREFIX, WINEDEBUG: '-all', WINEDLLOVERRIDES: 'winemenubuilder.exe=d;mscoree,mshtml=', DISPLAY: '' }
  : undefined;
function runSide(side: 'mac' | 'win', argv: string[], dir: string) {
  if (side === 'mac')
    return execFileSync(join(BIN!, 'mpq_mac'), argv, { cwd: dir, env: { ...process.env, STARINSTALLER_SHIM_DELETE_PREFIX: dir }, stdio: ['ignore', 'pipe', 'pipe'] });
  return execFileSync('timeout', ['120', 'wine', 'C:\\work\\mpq_win.exe', ...argv], { env: wineEnv, stdio: ['ignore', 'pipe', 'pipe'] });
}

type Sides = { mac: string; win?: string }; // directories
const root: Sides = { mac: join(WORK, 'mac') };
if (PREFIX) root.win = join(PREFIX, 'drive_c', 'work');
for (const d of Object.values(root)) mkdirSync(d!, { recursive: true });
if (root.win) copyFileSync(join(BIN, 'mpq_win.exe'), join(root.win, 'mpq_win.exe'));

// the encoded strings: each side's own EncodeData (the Windows one with the real msvcrt rand)
const encoded: Record<string, Record<string, Buffer>> = {};
for (const side of ['mac', 'win'] as const) {
  const dir = root[side];
  if (!dir) continue;
  const path = (f: string) => (side === 'mac' ? join(dir, f) : `C:\\work\\${f}`);
  runSide(side, ['encode', '-', FAKE_KEY, path('enc-key')], dir);
  runSide(side, ['encode', '-', FAKE_OWNER, path('enc-owner')], dir);
  encoded[side] = { 'enc-key': readFileSync(join(dir, 'enc-key')), 'enc-owner': readFileSync(join(dir, 'enc-owner')) };
}
console.log('test 4: MPQ writer (Mopaq/MPQAPI.cpp; reader mpqread.ts; Windows: DiabInst Mopaq2000 under wine)');
if (root.win) {
  let mm = 0;
  for (const k of ['enc-key', 'enc-owner']) if (!encoded.mac[k].equals(encoded.win[k])) mm++;
  report('EncodeData for the replay: Mac against Windows (real msvcrt rand)', 2, mm);
}
for (const [k, v] of Object.entries(encoded.mac)) DATA.set(k, v);
for (const side of ['mac', 'win'] as const) {
  const dir = root[side];
  if (!dir) continue;
  for (const [k, v] of DATA) writeFileSync(join(dir, `${k}.dat`), side === 'mac' ? v : encoded.win?.[k] ?? v);
}

type Result = { transcript: string; archive: Buffer | null };
function runScenario(sc: Scenario, idx: number): Record<string, Result> {
  const out: Record<string, Result> = {};
  for (const side of ['mac', 'win'] as const) {
    const base = root[side];
    if (!base) continue;
    const dir = join(base, `s${idx}`);
    mkdirSync(dir, { recursive: true });
    const p = (f: string) => (side === 'mac' ? join(dir, f) : `C:\\work\\s${idx}\\${f}`);
    const dat = (k: string) => (side === 'mac' ? join(base, `${k}.dat`) : `C:\\work\\${k}.dat`);
    if (sc.base) copyFileSync(sc.base, join(dir, ARCH));
    const argv = [p('transcript.txt')];
    for (const op of sc.ops) {
      if (op[0] === 'create') argv.push('create', p(op[1]), op[2].toString(16), String(op[3]));
      else if (op[0] === 'add') argv.push('add', op[1], op[2].toString(16), dat(op[3]));
      else if (op[0] === 'delete') argv.push('delete', op[1]);
      else argv.push('close');
    }
    runSide(side, argv, dir);
    const a = join(dir, ARCH);
    out[side] = { transcript: readFileSync(join(dir, 'transcript.txt'), 'utf8'), archive: existsSync(a) ? readFileSync(a) : null };
  }
  return out;
}

const sha = (b: Uint8Array) => createHash('sha256').update(b).digest('hex');

// (a) the independent reader on one side's result
function checkArchive(sc: Scenario, side: string, buf: Buffer) {
  const m = readMpq(buf);
  let cases = 0, mm = 0;
  const stats: SectorStats = { stored: 0, implode: 0, other: new Map() };
  for (const [name, want] of sc.members) {
    cases++;
    const b = findMember(m, name);
    if (b < 0) { mm++; detail(`${side}: ${name} missing`); continue; }
    const blk = m.blocks[b];
    const data = DATA.get(want.data)!;
    // ValidateFlags keeps the content flags and MPQ_ALLOCATED is set; compression is dropped below 4 bytes
    const flagsWant = ((((data.length < 4 ? want.flags & ~0xff00 : want.flags) & 0x00030300) | 0x80000000) >>> 0);
    try {
      const got = readMember(buf, m, b, name, stats);
      if (!got.equals(data) || blk.flags !== flagsWant || blk.size !== data.length) {
        mm++;
        detail(`${side}: ${name}: flags ${blk.flags.toString(16)} (want ${flagsWant.toString(16)}), size ${blk.size}/${data.length}, content ${got.equals(data) ? 'equal' : 'differs'}`);
      }
    } catch (e) {
      mm++;
      detail(`${side}: ${name}: ${(e as Error).message}`);
    }
  }
  for (const name of sc.deleted) {
    cases++;
    if (findMember(m, name) >= 0) { mm++; detail(`${side}: deleted ${name} still present`); }
  }
  // the file list: exactly the expected names; after opening an existing archive, the expected
  // names plus what its list gave (reported, not judged here)
  const lb = findMember(m, '(listfile)');
  cases++;
  let extra: string[] = [];
  if (lb < 0) {
    if (sc.listed) { mm++; detail(`${side}: no (listfile)`); }
  } else if (!sc.listed) {
    mm++;
    detail(`${side}: a (listfile) where none is expected`);
  } else {
    try {
      const listed = readMember(buf, m, lb, '(listfile)', stats).toString('latin1').split(/\r\n/).filter(Boolean);
      const lower = new Set(listed.map((s) => s.toLowerCase()));
      const want = new Set([...sc.listed].map((s) => s.toLowerCase()));
      const missing = [...want].filter((n) => !lower.has(n));
      extra = listed.filter((n) => !want.has(n.toLowerCase()));
      if (missing.length || (extra.length && !sc.listedFromBase)) {
        mm++;
        detail(`${side}: (listfile) lacks ${missing.join(', ') || '-'}; also lists ${extra.slice(0, 3).join(', ') || '-'}`);
      }
    } catch (e) { mm++; detail(`${side}: (listfile): ${(e as Error).message}`); }
  }
  return { cases, mm, stats, extra, m };
}

// (a) for the replay: everything the original held is unchanged
function checkPreserved(orig: Buffer, side: string, buf: Buffer) {
  const o = readMpq(orig), n = readMpq(buf);
  const listBlock = findMember(o, '(listfile)');
  let cases = 0, mm = 0;
  for (const e of o.hashes) {
    if (e.block >= 0xfffffffe || e.block === listBlock) continue;
    cases++;
    const ob = o.blocks[e.block];
    const hit = n.hashes.find((x) => x.h1 === e.h1 && x.h2 === e.h2 && x.locale === e.locale && x.block < 0xfffffffe);
    const nb = hit && n.blocks[hit.block];
    if (!nb || nb.offset !== ob.offset || nb.size !== ob.size || nb.csize !== ob.csize || nb.flags !== ob.flags ||
        sha(orig.subarray(ob.offset, ob.offset + ob.csize)) !== sha(buf.subarray(nb.offset, nb.offset + nb.csize))) {
      mm++;
      if (mm <= 5) detail(`${side}: original member ${e.h1.toString(16)}:${e.h2.toString(16)} changed`);
    }
  }
  // and the original's data region (everything before the old file list) is byte-identical
  const lb = o.blocks[listBlock];
  cases++;
  if (sha(orig.subarray(0x20, lb.offset)) !== sha(buf.subarray(0x20, lb.offset))) { mm++; detail(`${side}: data before the old (listfile) changed`); }
  return { cases, mm };
}

// (b) where two archives differ, by region
function regions(buf: Buffer) {
  const r: { name: string; from: number; to: number }[] = [];
  try {
    const m = readMpq(buf);
    r.push({ name: 'header', from: 0, to: 0x20 });
    r.push({ name: 'hash table', from: m.hdr.hashPos, to: m.hdr.hashPos + 16 * m.hdr.hashN });
    r.push({ name: 'block table', from: m.hdr.blockPos, to: m.hdr.blockPos + 16 * m.hdr.blockN });
    m.blocks.forEach((b, i) => r.push({ name: `block ${i}`, from: b.offset, to: b.offset + b.csize }));
  } catch { /* not an archive */ }
  return r;
}
function nameOfBlock(m: Archive, i: number, names: string[]) {
  const e = m.hashes.find((x) => x.block === i);
  if (!e) return `block ${i}`;
  const n = names.find((s) => hash(s, 1) === e.h1 && hash(s, 2) === e.h2);
  return n ?? `block ${i}`;
}
function diffArchives(a: Buffer, b: Buffer, names: string[]): string[] {
  const out: string[] = [];
  if (a.length !== b.length) out.push(`size ${a.length} vs ${b.length}`);
  const ma = (() => { try { return readMpq(a); } catch { return null; } })();
  const seen = new Set<string>();
  for (let i = 0; i < Math.min(a.length, b.length); i++) {
    if (a[i] === b[i]) continue;
    const reg = regions(a).find((r) => i >= r.from && i < r.to);
    let label = reg ? reg.name : 'outside every region';
    if (reg && /^block \d+$/.test(reg.name) && ma) label = nameOfBlock(ma, Number(reg.name.slice(6)), names);
    if (!seen.has(label)) { seen.add(label); out.push(`${label} (first at 0x${i.toString(16)})`); }
  }
  return out;
}

// Differences between the Mac and the Windows writer, each with its cause. A difference that is not
// here fails the test; an entry that does not occur is reported.
const KNOWN: { scenario: RegExp; what: RegExp; why: string }[] = [
  {
    scenario: /maxFiles 3/, what: /^(size|header|hash table|block table) /,
    why: 'hash table size: the Mac MPQCreateArchive (0x10014208) rounds maxFiles up to a power of two (3 -> 4 entries); Mopaq2000 first raises it to 16 (MPQAPI.cpp max(maxFiles, 16)). The member data are the same; the tables, their offsets in the header and the file size differ',
  },
  {
    scenario: /^failures/, what: /^transcript: create .* -> -1 vs NULL$/,
    why: 'MPQCreateArchive failure value: the Mac returns -1 (MPQAPI_INVALID_HARCHIVE) where Mopaq2000 returns NULL; the Mac installer tests for NULL (StarInstallerFiles.cpp, bug kept)',
  },
];
const knownHits = new Set<number>();

// ---- the run -------------------------------------------------------------------------------
const orig = readFileSync(SOUNDS);
const allNames = [...new Set(scenarios.flatMap((s) => [...s.members.keys(), ...s.deleted])), '(listfile)'];
scenarios.forEach((sc, idx) => {
  console.log(`  scenario: ${sc.name}`);
  const res = runScenario(sc, idx);
  for (const side of Object.keys(res)) {
    const r = res[side];
    // each call's result as documented (the builder); a failed create prints NULL or -1
    const got = r.transcript.split('\n').filter((l) => l.includes(' -> ')).map((l) => l.split(' -> ')[1].split(' ')[0]);
    const want = sc.results;
    const bad = want.filter((w, i) => !(got[i] === w || (w === 'fail' && (got[i] === 'NULL' || got[i] === '-1'))));
    report(`${side}: call results`, want.length, bad.length + (got.length !== want.length ? 1 : 0));
    if (bad.length || got.length !== want.length) detail(`${side}: ${r.transcript.trim().replace(/\n/g, ' | ')}`);
    if (!sc.members.size) {
      report(`${side}: no archive is made`, 1, r.archive ? 1 : 0);
      continue;
    }
    if (!r.archive) { report(`${side}: archive written`, 1, 1); continue; }
    const c = checkArchive(sc, side, r.archive);
    report(`${side}: members read back by mpqread.ts`, c.cases, c.mm,
      `sectors ${c.stats.implode} imploded, ${c.stats.stored} stored`);
    if (sc.base) {
      const p = checkPreserved(orig, side, r.archive);
      report(`${side}: original members unchanged (stored bytes)`, p.cases, p.mm);
      const junk = c.extra.filter((n) => findMember(readMpq(orig), n) < 0);
      detail(`${side}: the new (listfile) also lists ${c.extra.length} names from the old one` +
        (junk.length ? ` (${junk.length} of them no member: ${junk.map((n) => JSON.stringify(n.slice(0, 12)) + (n.length > 12 ? `... (${n.length} bytes)` : '')).join(', ')})` : ''));
    }
  }
  if (res.win) {
    const diffs: string[] = [];
    if (res.mac.transcript !== res.win.transcript) {
      const ta = res.mac.transcript.split('\n'), tb = res.win.transcript.split('\n');
      for (let i = 0; i < Math.max(ta.length, tb.length); i++) {
        if (ta[i] === tb[i]) continue;
        const a = ta[i] ?? '', b = tb[i] ?? '';
        const ra = a.match(/^(.*) -> (\S+)(.*)$/), rb = b.match(/^(.*) -> (\S+)(.*)$/);
        diffs.push(ra && rb && ra[1] === rb[1] ? `transcript: ${ra[1]} -> ${ra[2]} vs ${rb[2]}` : `transcript: "${a}" vs "${b}"`);
      }
    }
    if (res.mac.archive && res.win.archive) diffs.push(...diffArchives(res.mac.archive, res.win.archive, allNames));
    else if (!!res.mac.archive !== !!res.win.archive) diffs.push('archive written on one side only');
    let unknown = 0;
    const byKnown = new Map<number, string[]>();
    for (const d of diffs) {
      const k = KNOWN.findIndex((x) => x.scenario.test(sc.name) && x.what.test(d));
      if (k < 0) { unknown++; detail(`DIFFERENCE ${d}`); }
      else { knownHits.add(k); byKnown.set(k, [...(byKnown.get(k) ?? []), d]); }
    }
    for (const [k, ds] of byKnown) detail(`known: ${ds.join('; ')}: ${KNOWN[k].why}`);
    report('Mac against Windows: transcript and archive bytes', 1 + (res.mac.archive?.length ?? 0), unknown,
      diffs.length - unknown ? `${diffs.length - unknown} known differences` : '');
  }
});
if (root.win) KNOWN.forEach((k, i) => { if (!knownHits.has(i)) detail(`known difference not seen: ${k.why}`); });
else console.log('  (no wine prefix: the Windows comparison did not run)');
console.log(failures ? 'FAIL' : 'ok');
process.exit(failures ? 1 : 0);
