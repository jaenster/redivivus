// run.ts: runs the cases for ONE side (one Prepatch stub and one BNUpdate.exe) in the run prefix.
//
//   node run.ts --side <name> --stub <Prepatch stub> --stub-lod <LoD Prepatch stub> --bnupdate <BNUpdate.exe>
//               --stage <dir> --out <dir> [--cases a,b,...]
//
// --stage holds what run.sh prepared: drive.exe, archives/ (archives.ts), x/<archive>/ (the control
// files, BNUpdate.exe and Patch.txt extracted from the shipped archives with moextract), and
// moextract.exe. Per case it writes <out>/<case>/: run.json (per run: the driver's exit code, the
// time, a timeout flag), transcript-<n>.txt (the driver's record of run n: processes with their
// command lines, directories, environments and exit codes, the registry the updater was started
// with, every window and dialog), and the tables of capture.ts: files.tsv, registry.tsv,
// patch_d2-members.tsv and patch_d2-extract.tsv (when Patch_D2.mpq exists), and files/ (copies of
// the small changed files).
//
// The prefix is $PATCHER/wineprefix-p-run, re-cloned before every case (APFS clones: cp -c) from
// $PATCHER/wineprefix-p-d2100, or for the lod107 cases from $PATCHER/wineprefix-p-lod107 (run.sh
// builds it from the PATCHER_LOD107 fixture; without it those cases are skipped). Both sides use the same path one after the other, so the environment
// wine hands the programs (WINEPREFIX, WINECONFIGDIR...) is the same on both. Only that prefix's
// wineserver is ever killed. Wine gets a clean environment: PATH (wine's own directory and /usr/bin,
// /bin), HOME, USER, LANG=en_US.UTF-8 and the WINE* settings, nothing else of the caller's.
import { spawn, spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, rmSync, writeFileSync, readFileSync, copyFileSync, readdirSync, lstatSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { CASES, BASE_RULES, launchValues, type Run } from './cases.ts';
import { scan, fileDiff, keepSmall, readReg, regDiff, sha256, writeTsv, type Entry } from './capture.ts';
import { memberTable } from './mpq.ts';

const arg = (k: string, def?: string) => {
  const i = process.argv.indexOf('--' + k);
  if (i < 0) { if (def === undefined) { console.error(`--${k} missing`); process.exit(2); } return def; }
  return process.argv[i + 1];
};
const side = arg('side');
const stub = resolve(arg('stub'));
const stubLod = resolve(arg('stub-lod'));
const bnupdate = resolve(arg('bnupdate'));
const stage = resolve(arg('stage'));
const outRoot = resolve(arg('out'));
const want = arg('cases', '').split(',').filter(Boolean);
const PATCHER = process.env.PATCHER ?? (() => { throw new Error('set PATCHER to the work directory (README.md)'); })();
const ORIG_STUB = process.env.PATCHER_ORIG_STUB ?? (() => { throw new Error('PATCHER_ORIG_STUB (run.sh sets it)'); })();
const ORIG_STUB_LOD = process.env.PATCHER_ORIG_STUB_LOD ?? (() => { throw new Error('PATCHER_ORIG_STUB_LOD (run.sh sets it)'); })();
const GAME107 = process.env.PATCHER_GAME107 ?? '';
const BASES = { d2100: join(PATCHER, 'wineprefix-p-d2100'), lod107: join(PATCHER, 'wineprefix-p-lod107') };
let BASE = BASES.d2100;
const P = join(PATCHER, 'wineprefix-p-run');
const C = join(P, 'drive_c');
const CASE_SECS = Number(process.env.CASE_TIMEOUT ?? 900);
if (!/^[a-z0-9]+$/.test(side)) throw new Error('side must be [a-z0-9]+');

const wineDir = dirname(spawnSync('/usr/bin/which', ['wine'], { encoding: 'utf8' }).stdout.trim());
const ENV = {
  PATH: `${wineDir}:/usr/bin:/bin`, HOME: process.env.HOME, USER: process.env.USER, LANG: 'en_US.UTF-8',
  WINEPREFIX: P, WINEDEBUG: '-all',
  // no desktop integration (menus, .desktop files, the browser), no Mono/Gecko prompts
  WINEDLLOVERRIDES: 'winemenubuilder.exe,winebrowser.exe=d;mscoree,mshtml=',
  MVK_CONFIG_LOG_LEVEL: '0',
};
const killPrefix = () => spawnSync('wineserver', ['-k'], { env: ENV });
const waitPrefix = (secs: number) => {
  const r = spawnSync('timeout', [String(secs), 'wineserver', '-w'], { env: ENV });
  if (r.status !== 0) killPrefix();
  return r.status === 0;
};

// ---------------------------------------------------------------- the prefix
const freshPrefix = () => {
  killPrefix();
  if (existsSync(P)) { spawnSync('chmod', ['-R', 'u+w', P]); rmSync(P, { recursive: true, force: true }); }
  if (spawnSync('cp', ['-cRp', BASE, P]).status !== 0) throw new Error('cannot clone the install prefix ' + BASE);
  // guards: no window or file may reach the owner's own desktop or disk
  const user = readdirSync(join(C, 'users')).find(u => u !== 'Public')!;
  for (const d of ['Desktop', 'Documents', 'Downloads', 'Music', 'Pictures', 'Videos'])
    if (lstatSync(join(C, 'users', user, d)).isSymbolicLink()) throw new Error(`prefix: users\\${user}\\${d} is a symlink`);
  if (existsSync(join(P, 'dosdevices', 'z:'))) throw new Error('prefix has a z: drive');
  if (!/"Graphics"="null"/.test(readFileSync(join(P, 'user.reg'), 'latin1'))) throw new Error('prefix: no null graphics driver');
  mkdirSync(join(C, 'h'));
  mkdirSync(join(C, 'patch'));
  copyFileSync(join(stage, 'drive.exe'), join(C, 'h', 'drive.exe'));
};

// the patch executable: a stub, zeros up to the next 512-byte boundary, the archive
const patchExe = (stubFile: string, archive: string) => {
  const s = readFileSync(stubFile);
  const pad = (0x200 - (s.length & 0x1ff)) & 0x1ff;
  return Buffer.concat([s, Buffer.alloc(pad), readFileSync(join(stage, 'archives', `${archive}.mpq`))]);
};
// the LoD archives (lod*) run behind the LoD stub, under the LoD patch executable's name
const isLod = (archive: string) => archive.startsWith('lod');
const exeName = (archive: string) => isLod(archive) ? `LODPatch_${archive.split('-')[0].slice(3)}.exe` : `D2Patch_${archive.split('-')[0]}.exe`;
const base = (archive: string) => archive.split('-')[0];
const hex = (s: string) => Buffer.from(s, 'latin1').toString('hex');

const rulesFor = (r: Run) => {
  let rules = BASE_RULES + (r.rules ? r.rules + '\n' : '');
  const exe = exeName(r.archive);
  if (r.kind === 'patch') {
    writeFileSync(join(C, 'patch', exe), patchExe(isLod(r.archive) ? stubLod : stub, r.archive));
    rules += `launch "C:\\patch" "C:\\patch\\${exe}"\n`;
  } else {
    // what the stub leaves for BNUpdate (README.md, "The launch contract")
    writeFileSync(join(C, 'patch', exe), patchExe(isLod(r.archive) ? ORIG_STUB_LOD : ORIG_STUB, r.archive));
    copyFileSync(bnupdate, join(C, 'D2Install', 'BNUpdate.exe'));
    copyFileSync(join(stage, 'x', base(r.archive), 'Patch.txt'), join(C, 'D2Install', 'Patch.txt'));
    for (const [n, t, v] of launchValues(exe, isLod(r.archive))) rules += `regset HKCU\\Software\\Battle.net\\Patch "${n}" ${t} ${hex(v)}\n`;
    rules += 'launch "C:\\D2Install" C:\\D2Install\\BNUpdate\n';
  }
  return rules;
};

// ---------------------------------------------------------------- capture
let baseScan: Map<string, Entry> | null = null, baseScanOf = '';
const baseReg = () => new Map([...readReg(join(BASE, 'system.reg'), 'HKLM'), ...readReg(join(BASE, 'user.reg'), 'HKCU')]);
// the member names of Patch_D2.mpq: the first column of each archive's patch.lst
const patchNames = () => {
  const names = new Set<string>(['(listfile)', '(attributes)', '(signature)']);
  for (const a of ['110', '114d', 'lod110', 'lod114d']) {
    const f = join(stage, 'x', a, 'patch.lst');
    if (!existsSync(f)) continue;
    for (const l of readFileSync(f, 'latin1').split(/\r?\n/)) if (l.trim()) names.add(l.split(';')[0].trim());
  }
  return [...names];
};

const capture = (dir: string, t0: number, t1: number) => {
  mkdirSync(dir, { recursive: true });
  if (baseScanOf !== BASE) { baseScan = scan(join(BASE, 'drive_c')); baseScanOf = BASE; }
  const now = scan(C, ['h']);
  const fd = fileDiff(join(BASE, 'drive_c'), baseScan!, C, now, t0, t1);
  writeTsv(join(dir, 'files.tsv'), 'op\tpath\tsize\tmtime\tmode\tsha256', fd.rows);
  keepSmall(C, fd.changed, join(dir, 'files'));
  const reg = new Map([...readReg(join(P, 'system.reg'), 'HKLM'), ...readReg(join(P, 'user.reg'), 'HKCU')]);
  writeTsv(join(dir, 'registry.tsv'), 'op\tkey\tvalue\tdata', regDiff(baseReg(), reg));
  const pd = fd.changed.find(p => /^D2Install\\patch_d2\.mpq$/i.test(p));
  if (!pd) return;
  const names = patchNames();
  const mt = memberTable(readFileSync(join(C, ...pd.split('\\'))), names);
  writeTsv(join(dir, 'patch_d2-members.tsv'), `# header ${JSON.stringify(mt.hdr)}\nname\tlocale\tflags\tsize\tcsize\toffset\tsha256(stored)`, mt.rows);
  // member by member, decompressed, with the repo's moextract (its listfile: the names above)
  const x = join(C, 'h', 'x');
  mkdirSync(x, { recursive: true });
  copyFileSync(join(stage, 'moextract.exe'), join(C, 'h', 'moextract.exe'));
  writeFileSync(join(C, 'h', 'patch_d2.lst'), names.join('\r\n') + '\r\n');
  const r = spawnSync('timeout', ['600', 'wine', 'C:\\h\\moextract.exe', 'C:\\' + pd, 'C:\\h\\patch_d2.lst'], { env: ENV, cwd: x, encoding: 'latin1' });
  const ext = scan(x);
  const rows = [...ext].filter(([, e]) => !e.dir).map(([p, e]) => [p, e.size, sha256(join(x, ...p.split('\\')))].join('\t')).sort();
  writeTsv(join(dir, 'patch_d2-extract.tsv'), `# moextract exit ${r.status}\nname\tsize\tsha256`, rows);
  rmSync(x, { recursive: true, force: true });
  waitPrefix(60);
};

// ---------------------------------------------------------------- one case
const runOnce = async (r: Run, n: number, out: string, info: Record<string, unknown>[]) => {
  for (const f of ['transcript.txt', 'rules.txt']) rmSync(join(C, 'h', f), { force: true });
  writeFileSync(join(C, 'h', 'rules.txt'), rulesFor(r).trim().replace(/\n/g, '\r\n') + '\r\n');
  const t0 = Date.now();
  const drv = spawn('timeout', [String(CASE_SECS), 'wine', 'C:\\h\\drive.exe', 'C:\\h\\rules.txt', 'C:\\h\\transcript.txt'], { env: ENV, cwd: C, stdio: 'ignore' });
  const code = await new Promise<number | null>(res => drv.on('close', c => res(c)));
  const settled = waitPrefix(120);
  const tr = join(C, 'h', 'transcript.txt');
  if (existsSync(tr)) copyFileSync(tr, join(out, `transcript-${n}.txt`));
  info.push({ kind: r.kind, archive: r.archive, driverExit: code === 124 ? 'timeout' : code, settled, seconds: Math.round((Date.now() - t0) / 1000) });
};

const runCase = async (c: (typeof CASES)[number]) => {
  const out = join(outRoot, c.name);
  rmSync(out, { recursive: true, force: true });
  mkdirSync(out, { recursive: true });
  BASE = BASES[c.base ?? 'd2100'];
  freshPrefix();
  if (c.prep === 'game107') {
    if (!GAME107 || !existsSync(GAME107)) throw new Error('PATCHER_GAME107: a 1.07 Game.exe (README.md)');
    copyFileSync(GAME107, join(C, 'D2Install', 'Game.exe'));
  }
  // an empty file under the LoD archive's name: the LoD stub's "mustexist d2exp.mpq" only asks whether it exists
  if (c.prep === 'lodexp') writeFileSync(join(C, 'D2Install', 'd2exp.mpq'), '');
  const runs: Record<string, unknown>[] = [];
  const t0 = Date.now();
  for (const [i, r] of c.runs.entries()) await runOnce(r, i + 1, out, runs);
  const t1 = Date.now();
  capture(out, t0, t1);
  killPrefix();
  const info = { side, case: c.name, stub, stubSha256: sha256(stub), stubLod, stubLodSha256: sha256(stubLod), bnupdate, bnupdateSha256: sha256(bnupdate), runs, seconds: Math.round((t1 - t0) / 1000) };
  writeFileSync(join(out, 'run.json'), JSON.stringify(info, null, 2) + '\n');
  console.log(`${side}\t${c.name}\t${runs.map(r => `${r.kind}:${r.driverExit}`).join(' ')}\t${info.seconds}s`);
};

const run = async () => {
  if (!existsSync(BASE)) throw new Error(`no 1.00 install prefix ${BASE}: run.sh makes it`);
  mkdirSync(outRoot, { recursive: true });
  for (const c of CASES) {
    if (want.length && !want.includes(c.name)) continue;
    if (c.base && !existsSync(BASES[c.base])) { console.log(`${side}\t${c.name}\tskipped: no ${c.base} fixture (set PATCHER_LOD107, README.md)`); continue; }
    await runCase(c);
  }
  killPrefix();
  if (existsSync(P)) { spawnSync('chmod', ['-R', 'u+w', P]); rmSync(P, { recursive: true, force: true }); }
};
run().catch(e => { killPrefix(); console.error(e); process.exit(1); });
