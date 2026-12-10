// compare.ts <orig-dir> <ours-dir> [known.tsv] [report.tsv]
// Compares two sides that run.ts wrote, case by case: each run's driver result (run.json), each
// run's transcript (processes, command lines, directories, environments, exit codes, the updater's
// launch registry, windows and dialogs with their texts and the button pressed), every changed file
// (files.tsv: added/modified/deleted, size, time, read-only bit, sha256), every changed registry key
// and value (registry.tsv), and Patch_D2.mpq member by member (patch_d2-members.tsv: stored bytes per
// hash entry; patch_d2-extract.tsv: moextract's output). Writes report.tsv and prints the rows that
// are not SAME. Exit status 1 when a difference is not listed in known.tsv.
//
// Masks, each for a stated reason (verdict MASKED when only a mask makes two sides equal):
//   bnupdate.log, prepatch.log   the "Log created at h:mm am on mm/dd/yy" line is the time of the
//                                run; the mask requires exactly that format
//   transcript order             the stub and the updater run at the same time (the stub waits up to
//                                2 s for the updater, then ends), so the order in which the driver
//                                notices one's exit and the other's windows is not fixed: events are
//                                compared per process, each process's in order
//   cwd without its final \      wine stores the directory a process is started in as given and
//                                adds the backslash a little later, while the process starts; the
//                                driver may read it before or after
import { readFileSync, existsSync, readdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [A, B, knownFile, reportFile] = process.argv.slice(2);
if (!B) {
  console.error('usage: compare.ts <orig-dir> <ours-dir> [known.tsv] [report.tsv]');
  process.exit(2);
}
type Known = { re: RegExp; cls: string; why: string };
const known: Known[] = [];
if (knownFile && existsSync(knownFile)) {
  for (const l of readFileSync(knownFile, 'utf8').split('\n')) {
    if (!l.trim() || l.startsWith('#')) continue;
    const [re, cls, why] = l.split('\t');
    known.push({ re: new RegExp(re), cls, why: why ?? '' });
  }
}
type Verdict = 'SAME' | 'MASKED' | 'DIFF' | 'ONLY';
type Row = { key: string; verdict: Verdict; detail: string };
const rows: Row[] = [];
const push = (key: string, verdict: Verdict, detail = '') => rows.push({ key, verdict, detail });
const rd = (p: string) => existsSync(p) ? readFileSync(p, 'latin1') : null;

// The transcript as one block per event (a line and its indented continuation), grouped by the
// process it belongs to: #n in the event line; `press` and `registry` go with the process of the
// event before them (the dialog pressed, the process whose start took the snapshot). The rules echo
// stays on top, and lines of no process (done, TIMEOUT) at the bottom.
const canon = (t: string) => {
  const lines = t.replace(/\r\n/g, '\n').replace(/^(  cwd "[^"]*?)\\"$/gm, '$1"').split('\n').filter(Boolean);
  const head: string[] = [], tail: string[] = [];
  const procs = new Map<string, string[]>();
  let owner = '', blk: string[] | null = null, where: string[] | null = null;
  const close = () => { if (blk && where) where.push(blk.join('\n')); blk = null; where = null; };
  for (const l of lines) {
    if (l.startsWith(' ') && blk) { blk.push(l); continue; }
    close();
    if (l.startsWith('> ')) { head.push(l); continue; }
    const m = l.match(/#(\d+)/);
    if (m) owner = m[1];
    if ((m || l.startsWith('press ') || l.startsWith('registry ')) && owner) {
      if (!procs.has(owner)) procs.set(owner, []);
      blk = [l]; where = procs.get(owner)!;
      continue;
    }
    blk = [l]; where = tail;
  }
  close();
  return head.join('\n') + '\n' + [...procs].sort((a, b) => Number(a[0]) - Number(b[0])).map(([n, ev]) => `--- process #${n}\n${ev.join('\n')}`).join('\n') + '\n--- end\n' + tail.join('\n');
};

const LOG_TIME = /^Log created at [ \d]\d:\d\d [ap]m on \d\d\/\d\d\/\d\d\d\d$/m;
const FILE_MASKS: [RegExp, (t: string) => string][] = [
  [/\\(bnupdate|prepatch)\.log$/i, t => t.replace(LOG_TIME, 'Log created at <time>')],
];

const tsv = (p: string, keyCols: number) => {
  const m = new Map<string, string[]>();
  const t = rd(p);
  if (t === null) return null;
  for (const l of t.split('\n').slice(1)) {
    if (!l || l.startsWith('#') || l.startsWith('name\t')) continue;
    const f = l.split('\t');
    m.set(f.slice(0, keyCols).join('\t'), f.slice(keyCols));
  }
  return m;
};
const firstDiff = (a: string, b: string) => {
  const la = a.split('\n'), lb = b.split('\n');
  let i = 0;
  while (i < la.length && la[i] === lb[i]) i++;
  return `line ${i + 1}: "${(la[i] ?? '<eof>').slice(0, 160)}" vs "${(lb[i] ?? '<eof>').slice(0, 160)}"`;
};

const cases = [...new Set([...(existsSync(A) ? readdirSync(A) : []), ...(existsSync(B) ? readdirSync(B) : [])])].sort();
for (const c of cases) {
  const ja = rd(join(A, c, 'run.json')), jb = rd(join(B, c, 'run.json'));
  if (!ja || !jb) { push(`${c}:run`, 'ONLY', `run.json only in ${ja ? 'orig' : 'ours'}`); continue; }
  const ra = JSON.parse(ja), rb = JSON.parse(jb);
  const n = Math.max(ra.runs.length, rb.runs.length);
  for (let i = 0; i < n; i++) {
    for (const f of ['kind', 'archive', 'driverExit', 'settled']) {
      const va = JSON.stringify(ra.runs[i]?.[f] ?? null), vb = JSON.stringify(rb.runs[i]?.[f] ?? null);
      push(`${c}:run${i + 1}:${f}`, va === vb ? 'SAME' : 'DIFF', va === vb ? va : `${va} vs ${vb}`);
    }
    const ta = rd(join(A, c, `transcript-${i + 1}.txt`)) ?? '', tb = rd(join(B, c, `transcript-${i + 1}.txt`)) ?? '';
    if (ta === tb) push(`${c}:run${i + 1}:transcript`, 'SAME');
    else if (canon(ta) === canon(tb)) push(`${c}:run${i + 1}:transcript`, 'MASKED');
    else push(`${c}:run${i + 1}:transcript`, 'DIFF', firstDiff(canon(ta), canon(tb)));
  }

  const pa = join(A, c), pb = join(B, c);
  // files: key = path; op, size, mtime, mode, sha
  const fa = tsv(join(pa, 'files.tsv'), 2) ?? new Map(), fb = tsv(join(pb, 'files.tsv'), 2) ?? new Map();
  const byPath = (m: Map<string, string[]>) => new Map([...m].map(([k, v]) => { const [op, p] = k.split('\t'); return [p, [op, ...v]]; }));
  const xa = byPath(fa), xb = byPath(fb);
  for (const p of [...new Set([...xa.keys(), ...xb.keys()])].sort()) {
    const key = `${c}:file:${p}`;
    const va = xa.get(p), vb = xb.get(p);
    if (!va || !vb) { push(key, 'ONLY', `${(va ?? vb)![0]} only in ${va ? 'orig' : 'ours'}`); continue; }
    const [opA, sizeA, timeA, modeA, shaA] = va, [opB, sizeB, timeB, modeB, shaB] = vb;
    const parts: string[] = [];
    if (opA !== opB) parts.push(`op ${opA}/${opB}`);
    if (timeA !== timeB) parts.push(`mtime ${timeA}/${timeB}`);
    if (modeA !== modeB) parts.push(`mode ${modeA}/${modeB}`);
    let verdict: Verdict = 'SAME';
    if (shaA !== shaB) {
      const mask = FILE_MASKS.find(([re]) => re.test(p));
      const rel = p.replace(/^C:\\/, '').split('\\');
      const ca = rd(join(pa, 'files', ...rel)), cb = rd(join(pb, 'files', ...rel));
      if (mask && ca !== null && cb !== null && mask[1](ca) === mask[1](cb)) verdict = 'MASKED';
      else parts.push(`size ${sizeA}/${sizeB}, sha ${shaA.slice(0, 12)}/${shaB.slice(0, 12)}` + (ca !== null && cb !== null ? `, ${firstDiff(ca, cb)}` : ''));
    }
    if (parts.length) verdict = 'DIFF';
    push(key, verdict, parts.join('; '));
  }
  // registry: key = op key value
  const ga = tsv(join(pa, 'registry.tsv'), 3) ?? new Map(), gb = tsv(join(pb, 'registry.tsv'), 3) ?? new Map();
  for (const k of [...new Set([...ga.keys(), ...gb.keys()])].sort()) {
    const [op, rk, rv] = k.split('\t');
    const key = `${c}:reg:${rk}${rv ? ' ' + rv : ''}`;
    const va = ga.get(k), vb = gb.get(k);
    if (!va || !vb) { push(key, 'ONLY', `${op} only in ${va ? 'orig' : 'ours'}: ${(va ?? vb)![0]}`); continue; }
    push(key, va[0] === vb[0] ? 'SAME' : 'DIFF', va[0] === vb[0] ? '' : `${va[0]} vs ${vb[0]}`);
  }
  // Patch_D2.mpq, member by member
  for (const [f, cols] of [['patch_d2-members.tsv', 2], ['patch_d2-extract.tsv', 1]] as const) {
    const ma = tsv(join(pa, f), cols), mb = tsv(join(pb, f), cols);
    if (!ma && !mb) continue;
    const hdrA = (rd(join(pa, f)) ?? '').split('\n')[0], hdrB = (rd(join(pb, f)) ?? '').split('\n')[0];
    push(`${c}:${f}:header`, hdrA === hdrB ? 'SAME' : 'DIFF', hdrA === hdrB ? hdrA : `${hdrA} vs ${hdrB}`);
    for (const k of [...new Set([...(ma?.keys() ?? []), ...(mb?.keys() ?? [])])].sort()) {
      const key = `${c}:${f.replace('.tsv', '')}:${k.replace('\t', ' ')}`;
      const va = ma?.get(k), vb = mb?.get(k);
      if (!va || !vb) { push(key, 'ONLY', `only in ${va ? 'orig' : 'ours'}`); continue; }
      const same = va.join('\t') === vb.join('\t');
      push(key, same ? 'SAME' : 'DIFF', same ? '' : `${va.join(' ')} vs ${vb.join(' ')}`);
    }
  }
}

const out: string[] = ['key\tverdict\tclass\tdetail'];
const count: Record<string, number> = {};
let unexplained = 0;
for (const r of rows) {
  const ok = r.verdict === 'SAME' || r.verdict === 'MASKED';
  const k = ok ? undefined : known.find(x => x.re.test(r.key));
  const cls = k ? k.cls : ok ? '' : 'UNEXPLAINED';
  if (cls === 'UNEXPLAINED') unexplained++;
  count[r.verdict] = (count[r.verdict] ?? 0) + 1;
  out.push([r.key, r.verdict, cls, r.detail + (k?.why ? ` [${k.why}]` : '')].join('\t'));
  if (r.verdict !== 'SAME') console.log(`${r.verdict.padEnd(6)} ${cls.padEnd(12)} ${r.key}  ${r.detail.slice(0, 300)}`);
}
if (reportFile) writeFileSync(reportFile, out.join('\n') + '\n');
console.log(`\n${cases.length} cases, ${rows.length} comparisons: ` + Object.entries(count).map(([v, n]) => `${n} ${v}`).join(', ') + `; ${unexplained} unexplained`);
process.exit(unexplained ? 1 : 0);
