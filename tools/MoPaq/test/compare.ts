// compare.ts <stage-dir> [known.tsv]
// Compares the two sides cases.cmd left in <stage>/work/orig and <stage>/work/ours: per case the exit
// code, stdout and stderr (masked, below), and every file either side wrote under out/ or x/.
// Prints one line per case or file and a summary; writes <stage>/report.tsv. Exit status 1 when a
// difference is not listed in known.tsv.
//
// Masks, each for a stated reason:
//   build date      the banners print __DATE__ ("Dec 17 2024" against the rebuild's own date)
//   side names      bin\orig vs bin\ours (or bin\ours64), work\orig vs work\ours in echoed paths
//   elapsed time    modump -v ends with the wall-clock time it took
//   random by design  Signature Random and MakeKey print fresh random numbers: both must print hex of
//                   the same shape and length; MakeKey's key files must have the same size
//   mopaq -C        the deprecated Compress() reports a size without writing the output buffer, so every
//                   compressed sector holds uninitialised heap in both builds (the original's own -C
//                   archive does not extract to its inputs). w12 is compared by size only.
import { readdirSync, readFileSync, existsSync, statSync, writeFileSync } from 'node:fs';
import { join, relative } from 'node:path';

const stage = process.argv[2];
const knownFile = process.argv[3];
if (!stage) {
  console.error('usage: compare.ts <stage-dir> [known.tsv]');
  process.exit(2);
}
const O = join(stage, 'work', 'orig');
const R = join(stage, 'work', 'ours');

type Known = { re: RegExp; cls: string; why: string };
const known: Known[] = [];
if (knownFile && existsSync(knownFile)) {
  for (const l of readFileSync(knownFile, 'utf8').split('\n')) {
    if (!l.trim() || l.startsWith('#')) continue;
    const [re, cls, why] = l.split('\t');
    known.push({ re: new RegExp(re), cls, why: why ?? '' });
  }
}
const classify = (key: string) => known.find(k => k.re.test(key));

const RANDOM_CASES = /^s0[123]_/;
const maskText = (t: string, key: string) => {
  t = t.replace(/\r\n/g, '\n')
    .replace(/\b(Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec) [ 0-3]\d \d{4}\b/g, '<DATE>')
    .replace(/(bin|work)([\\/])(orig|ours(?:64)?)\b/gi, '$1$2<side>')
    .replace(/Elapsed time [0-9:.]+/g, 'Elapsed time <t>');
  if (RANDOM_CASES.test(key)) t = t.replace(/[0-9A-F]{16,}/g, m => `<hex:${m.length}>`);
  return t;
};

type Row = { key: string; what: string; verdict: 'SAME' | 'MASKED' | 'DIFF' | 'ONLY'; detail: string };
const rows: Row[] = [];
const push = (key: string, what: string, verdict: Row['verdict'], detail = '') => rows.push({ key, what, verdict, detail });

// ------------------------------------------------------------------ exit codes and text
const logs = existsSync(join(O, 'log')) ? readdirSync(join(O, 'log')) : [];
const cases = [...new Set(logs.filter(f => f.endsWith('.rc')).map(f => f.slice(0, -3)))].sort();
const rd = (p: string) => existsSync(p) ? readFileSync(p, 'latin1') : null;
for (const c of cases) {
  const parts: string[] = [];
  let verdict: Row['verdict'] = 'SAME';
  for (const ext of ['rc', 'out', 'err']) {
    const a = rd(join(O, 'log', `${c}.${ext}`));
    const b = rd(join(R, 'log', `${c}.${ext}`));
    if (a === null || b === null) { verdict = 'ONLY'; parts.push(`${ext}: missing on ${a === null ? 'orig' : 'ours'}`); continue; }
    if (a === b) continue;
    if (maskText(a, c) === maskText(b, c)) { if (verdict === 'SAME') verdict = 'MASKED'; continue; }
    verdict = 'DIFF';
    if (ext === 'rc') parts.push(`rc ${a.trim()} vs ${b.trim()}`);
    else {
      const la = maskText(a, c).split('\n'), lb = maskText(b, c).split('\n');
      let i = 0;
      while (i < la.length && la[i] === lb[i]) i++;
      parts.push(`${ext} line ${i + 1}: "${(la[i] ?? '<eof>').slice(0, 100)}" vs "${(lb[i] ?? '<eof>').slice(0, 100)}"`);
    }
  }
  push(c, 'run', verdict, parts.join('; '));
}

// ------------------------------------------------------------------ files written
const walk = (d: string, base = d, acc: string[] = []) => {
  if (!existsSync(d)) return acc;
  for (const e of readdirSync(d)) {
    const p = join(d, e);
    if (statSync(p).isDirectory()) walk(p, base, acc); else acc.push(relative(base, p));
  }
  return acc;
};
const filesO = new Set([...walk(join(O, 'out'), O), ...walk(join(O, 'x'), O)]);
const filesR = new Set([...walk(join(R, 'out'), R), ...walk(join(R, 'x'), R)]);
for (const f of [...new Set([...filesO, ...filesR])].sort()) {
  const key = 'file:' + f.replace(/\\/g, '/');
  if (!filesO.has(f) || !filesR.has(f)) { push(key, 'file', 'ONLY', `only in ${filesO.has(f) ? 'orig' : 'ours'}`); continue; }
  const a = readFileSync(join(O, f)), b = readFileSync(join(R, f));
  if (a.equals(b)) { push(key, 'file', 'SAME'); continue; }
  if (/made(512|1024)\.bin$/.test(f) && a.length === b.length) { push(key, 'file', 'MASKED', `random key, ${a.length} bytes each`); continue; }
  const diffs: number[] = [];
  for (let i = 0; i < Math.max(a.length, b.length); i++) if (a[i] !== b[i]) diffs.push(i);
  if (/out\/w12\.mpq$/.test(key) && a.length === b.length) {
    push(key, 'file', 'MASKED', `-C: same size, ${diffs.length} bytes differ (uninitialised in both)`);
    continue;
  }
  push(key, 'file', 'DIFF', `sizes ${a.length}/${b.length}, ${diffs.length} bytes differ, first at 0x${(diffs[0] ?? 0).toString(16)}`);
}

// ------------------------------------------------------------------ report
const out: string[] = ['key\twhat\tverdict\tclass\tdetail'];
const count: Record<string, number> = {};
let unexplained = 0;
for (const r of rows) {
  const k = r.verdict === 'SAME' || r.verdict === 'MASKED' ? undefined : classify(r.key);
  const cls = k ? k.cls : r.verdict === 'SAME' || r.verdict === 'MASKED' ? '' : 'UNEXPLAINED';
  if (cls === 'UNEXPLAINED') unexplained++;
  count[r.verdict] = (count[r.verdict] ?? 0) + 1;
  out.push([r.key, r.what, r.verdict, cls, r.detail + (k?.why ? ` [${k.why}]` : '')].join('\t'));
  if (r.verdict !== 'SAME') console.log(`${r.verdict.padEnd(6)} ${cls.padEnd(12)} ${r.key}  ${r.detail}${k?.why ? `  [${k.why}]` : ''}`);
}
writeFileSync(join(stage, 'report.tsv'), out.join('\n') + '\n');
const total = rows.length;
console.log(`\n${cases.length} cases, ${total - cases.length} files: ${total} comparisons, ` +
  Object.entries(count).map(([v, n]) => `${n} ${v}`).join(', ') + `; ${unexplained} unexplained`);
process.exit(unexplained ? 1 : 0);
