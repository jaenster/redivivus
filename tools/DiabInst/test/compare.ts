// compare.ts <orig-dir> <ours-dir> [known.tsv] [report.tsv]
// Compares two sides that run.ts wrote, case by case: the exit codes and disc changes (run.json),
// the dialog transcript, and for the install and the uninstall phase every changed file
// (files.tsv: added/modified/deleted, size, time, read-only bit, sha256), every changed registry
// key and value (registry.tsv), every shell link's fields (links.tsv), and d2sfx.mpq member by
// member (d2sfx-members.tsv: stored bytes per hash entry; d2sfx-extract.tsv: moextract's output).
// Writes report.tsv and prints the rows that are not SAME. Exit status 1 when a difference is not
// listed in known.tsv.
//
// Masks, each for a stated reason (verdict MASKED when only a mask makes two sides equal):
//   progress text     the copy dialog's current-file line is whatever file was being copied when
//                     the driver looked
//   Install.log       its first line is the date and time the log was made
//   *.lnk             the ID list holds the target's file times (wine's shell link writer)
//   D2Debug.txt       written by D2VidTst.exe (the video test the installer starts, not the installer):
//                     date and time, measured CPU speed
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

// The order in which the driver notices dialogs is not compared, only the steps (in order) and the
// set of dialogs: the copy runs on a second thread and the video test is a separate process, so
// e.g. the progress dialog and an Insert Disc prompt, or the ReadMe question and the video test,
// can be noticed in either order. The order that matters is enforced by the steps themselves (each
// `dialog` step waits for its title).
// Insert Disc dialogs are left out of the set: the `swap` steps (and run.json) record each one in
// order, and wine may give a new prompt the window handle of the one before, which the driver
// then does not note as a new dialog.
const maskTranscript = (t: string) => {
  const steps: string[] = [], blocks: string[] = [];
  let cur: string[] | null = null;
  for (const l of t.replace(/\r\n/g, '\n').replace(/(ctl 2004 Static ")[^"]*"/g, '$1<progress>"').split('\n')) {
    if (l.startsWith('dialog "Insert Disc"')) { cur = []; continue; }
    if (l.startsWith('dialog ')) { cur = [l]; blocks.push(''); continue; }
    if (cur && cur.length === 0 && l.startsWith('  ')) continue;
    if (cur && l.startsWith('  ')) { cur.push(l); blocks[blocks.length - 1] = cur.join('\n'); continue; }
    cur = null;
    steps.push(l);
  }
  return steps.join('\n') + '\n--- dialogs seen\n' + [...new Set(blocks)].sort().join('\n');
};
const FILE_MASKS: [RegExp, (t: string) => string][] = [
  [/\\Install\.log$/i, t => t.replace(/^Log created \d\d-\d\d-\d{4} at +\d\d?:\d\d[ap]m\./m, 'Log created <time>.')],
  // wine's IShellLink::Save puts the target's file times in the ID list; links.tsv still compares
  // the ID list's size and every string field
  [/\.lnk$/i, t => t.length < 0x4e ? t : t.slice(0, 0x4e) + `<idlist ${t.charCodeAt(0x4c) | (t.charCodeAt(0x4d) << 8)}>` + t.slice(0x4e + (t.charCodeAt(0x4c) | (t.charCodeAt(0x4d) << 8)))],
  [/\\D2Debug\.txt$/i,t => t.replace(/^\d\d\.\d\d\.\d\d \d\d:\d\d:\d\d /gm, '<time> ').replace(/Speed: Approx\. \d+ MHz/, 'Speed: <mhz>')],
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
  return `line ${i + 1}: "${(la[i] ?? '<eof>').slice(0, 120)}" vs "${(lb[i] ?? '<eof>').slice(0, 120)}"`;
};

const cases = [...new Set([...(existsSync(A) ? readdirSync(A) : []), ...(existsSync(B) ? readdirSync(B) : [])])].sort();
for (const c of cases) {
  const ja = rd(join(A, c, 'run.json')), jb = rd(join(B, c, 'run.json'));
  if (!ja || !jb) { push(`${c}:run`, 'ONLY', `run.json only in ${ja ? 'orig' : 'ours'}`); continue; }
  const ra = JSON.parse(ja), rb = JSON.parse(jb);
  for (const f of ['installerExit', 'driverExit', 'timeout', 'swaps', 'uninstallerExit']) {
    const va = JSON.stringify(ra[f] ?? null), vb = JSON.stringify(rb[f] ?? null);
    push(`${c}:run:${f}`, va === vb ? 'SAME' : 'DIFF', va === vb ? va : `${va} vs ${vb}`);
  }
  // the dialogs
  const ta = rd(join(A, c, 'transcript.txt')) ?? '', tb = rd(join(B, c, 'transcript.txt')) ?? '';
  if (ta === tb) push(`${c}:transcript`, 'SAME');
  else if (maskTranscript(ta) === maskTranscript(tb)) push(`${c}:transcript`, 'MASKED');
  else push(`${c}:transcript`, 'DIFF', firstDiff(maskTranscript(ta), maskTranscript(tb)));

  for (const phase of ['install', 'uninstall']) {
    const pa = join(A, c, phase), pb = join(B, c, phase);
    if (!existsSync(pa) && !existsSync(pb)) continue;
    if (!existsSync(pa) || !existsSync(pb)) { push(`${c}:${phase}`, 'ONLY', `only in ${existsSync(pa) ? 'orig' : 'ours'}`); continue; }
    // files: key = path; op, size, mtime, mode, sha
    const fa = tsv(join(pa, 'files.tsv'), 2)!, fb = tsv(join(pb, 'files.tsv'), 2)!;
    const byPath = (m: Map<string, string[]>) => new Map([...m].map(([k, v]) => { const [op, p] = k.split('\t'); return [p, [op, ...v]]; }));
    const xa = byPath(fa), xb = byPath(fb);
    for (const p of [...new Set([...xa.keys(), ...xb.keys()])].sort()) {
      const key = `${c}:${phase}:file:${p}`;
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
    const ga = tsv(join(pa, 'registry.tsv'), 3)!, gb = tsv(join(pb, 'registry.tsv'), 3)!;
    for (const k of [...new Set([...ga.keys(), ...gb.keys()])].sort()) {
      const [op, rk, rv] = k.split('\t');
      const key = `${c}:${phase}:reg:${rk}${rv ? ' ' + rv : ''}`;
      const va = ga.get(k), vb = gb.get(k);
      if (!va || !vb) { push(key, 'ONLY', `${op} only in ${va ? 'orig' : 'ours'}: ${(va ?? vb)![0]}`); continue; }
      push(key, va[0] === vb[0] ? 'SAME' : 'DIFF', va[0] === vb[0] ? '' : `${va[0]} vs ${vb[0]}`);
    }
    // links
    const la = tsv(join(pa, 'links.tsv'), 1)!, lb = tsv(join(pb, 'links.tsv'), 1)!;
    for (const k of [...new Set([...la.keys(), ...lb.keys()])].sort()) {
      const key = `${c}:${phase}:lnk:${k}`;
      const va = la.get(k), vb = lb.get(k);
      if (!va || !vb) { push(key, 'ONLY', `only in ${va ? 'orig' : 'ours'}`); continue; }
      const same = va.join('\t') === vb.join('\t');
      push(key, same ? 'SAME' : 'DIFF', same ? va.join(' ') : `${va.join(' ')} vs ${vb.join(' ')}`);
    }
    // d2sfx.mpq, member by member
    for (const [f, cols] of [['d2sfx-members.tsv', 2], ['d2sfx-extract.tsv', 1]] as const) {
      const ma = tsv(join(pa, f), cols), mb = tsv(join(pb, f), cols);
      if (!ma && !mb) continue;
      const hdrA = (rd(join(pa, f)) ?? '').split('\n')[0], hdrB = (rd(join(pb, f)) ?? '').split('\n')[0];
      push(`${c}:${phase}:${f}:header`, hdrA === hdrB ? 'SAME' : 'DIFF', hdrA === hdrB ? hdrA : `${hdrA} vs ${hdrB}`);
      for (const k of [...new Set([...(ma?.keys() ?? []), ...(mb?.keys() ?? [])])].sort()) {
        const key = `${c}:${phase}:${f.replace('.tsv', '')}:${k.replace('\t', ' ')}`;
        const va = ma?.get(k), vb = mb?.get(k);
        if (!va || !vb) { push(key, 'ONLY', `only in ${va ? 'orig' : 'ours'}`); continue; }
        const same = va.join('\t') === vb.join('\t');
        push(key, same ? 'SAME' : 'DIFF', same ? '' : `${va.join(' ')} vs ${vb.join(' ')}`);
      }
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
