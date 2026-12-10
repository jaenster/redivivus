// run.ts: runs the cases for ONE side (one INSTALL.EXE) in that side's own wine prefix.
//
//   node run.ts --side <name> --exe <INSTALL.EXE> --stage <dir> --out <dir> [--unin <DIIUnin.exe>]
//               [--cases a,b,...]
//
// --stage holds what run.sh prepared (drive.exe, the test SETUP.MPQ). --unin is the uninstaller the
// cross-check runs; without it the one the install itself put in C:\windows runs.
// Per case it writes <out>/<case>/: run.json (exit codes, times, disc changes), transcript.txt (the
// driver's record of every dialog), install/ and, when the case uninstalls, uninstall/ - each with
// files.tsv, registry.tsv, links.tsv and files/ (copies of the small changed files); install/ also
// d2sfx-members.tsv and d2sfx-extract.tsv.
//
// The prefix is diabinst/wineprefix-h-<side>, re-cloned from diabinst/wineprefix-h-base before every
// case (APFS clones: cp -c), so no case sees another's leftovers and the two sides never share a
// prefix. Only that prefix's wineserver is ever killed.
import { spawn, spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, rmSync, writeFileSync, readFileSync, copyFileSync, symlinkSync, unlinkSync, readdirSync, lstatSync } from "node:fs";
import { join, resolve, dirname } from "node:path";
import { CASES } from './cases.ts';
import { scan, fileDiff, keepSmall, readReg, regDiff, parseLnk, sha256, writeTsv, type Entry } from './capture.ts';
import { memberTable } from './mpq.ts';

const HERE = dirname(new URL(import.meta.url).pathname);
const arg = (k: string, def?: string) => {
  const i = process.argv.indexOf('--' + k);
  if (i < 0) { if (def === undefined) { console.error(`--${k} missing`); process.exit(2); } return def; }
  return process.argv[i + 1];
};
const side = arg('side');
const exe = resolve(arg('exe'));
const stage = resolve(arg('stage'));
const outRoot = resolve(arg('out'));
const unin = arg('unin', '');
const want = arg('cases', '').split(',').filter(Boolean);
const DIAB = process.env.DIABINST ?? (() => { throw new Error('set DIABINST to the work directory (README.md)'); })();
const DISCS = process.env.DIABINST_DISCS ?? join(DIAB, 'disc100');
const BASE = join(DIAB, 'wineprefix-h-base');
const P = join(DIAB, `wineprefix-h-${side}`);
const C = join(P, 'drive_c');
const MOEXTRACT = process.env.MOEXTRACT ?? join(DIAB, 'build/tools/MoPaq2024/moextract.exe');
const CASE_SECS = Number(process.env.CASE_TIMEOUT ?? 900);
if (!/^[a-z0-9]+$/.test(side)) throw new Error('side must be [a-z0-9]+');

const ENV = {
  ...process.env,
  WINEPREFIX: P,
  WINEDEBUG: '-all',
  // no desktop integration (menus, .desktop files, the browser), no Mono/Gecko prompts
  WINEDLLOVERRIDES: 'winemenubuilder.exe,winebrowser.exe=d;mscoree,mshtml=',
  MVK_CONFIG_LOG_LEVEL: '0',
};
const wineSync = (args: string[], secs: number, cwd = C) =>
  spawnSync('timeout', [String(secs), 'wine', ...args], { env: ENV, cwd, encoding: 'latin1' });
const killPrefix = () => spawnSync('wineserver', ['-k'], { env: ENV });
const waitPrefix = (secs: number) => {
  const r = spawnSync('timeout', [String(secs), 'wineserver', '-w'], { env: ENV });
  if (r.status !== 0) killPrefix();
  return r.status === 0;
};
const sleep = (ms: number) => new Promise(r => setTimeout(r, ms));

// ---------------------------------------------------------------- the prefix and the discs
const DISC_SRC: Record<string, { dir: string; label: string }> = {
  install: { dir: 'disc-install', label: 'INSTALL' },
  play: { dir: 'disc-play', label: 'PLAYDISC' },
  cinematics: { dir: 'disc-cinematics', label: 'CINEMATICS' },
};

const freshPrefix = (disc: 'retail' | 'test') => {
  killPrefix();
  if (existsSync(P)) { spawnSync('chmod', ['-R', 'u+w', P]); rmSync(P, { recursive: true, force: true }); }
  if (spawnSync('cp', ['-cRp', BASE, P]).status !== 0) throw new Error('cannot clone the base prefix');
  // guards: no window or file may reach the owner's own desktop or disk
  const user = readdirSync(join(C, 'users')).find(u => u !== 'Public')!;
  for (const d of ['Desktop', 'Documents', 'Downloads', 'Music', 'Pictures', 'Videos'])
    if (lstatSync(join(C, 'users', user, d)).isSymbolicLink()) throw new Error(`base prefix: users\\${user}\\${d} is a symlink`);
  if (existsSync(join(P, 'dosdevices', 'z:'))) throw new Error('base prefix has a z: drive');
  if (!/"Graphics"="null"/.test(readFileSync(join(P, 'user.reg'), 'latin1'))) throw new Error('base prefix: no null graphics driver');
  const discs = join(P, 'discs');
  mkdirSync(discs);
  for (const [name, d] of Object.entries(DISC_SRC)) {
    const dst = join(discs, name);
    if (spawnSync('cp', ['-cRp', join(DISCS, d.dir), dst]).status !== 0) throw new Error(`cannot copy ${d.dir}`);
    spawnSync('chmod', ['-R', 'u+w', dst]);
    writeFileSync(join(dst, '.windows-label'), d.label);
  }
  const inst = join(discs, 'install');
  copyFileSync(exe, join(inst, 'INSTALL.EXE'));
  if (disc === 'test') copyFileSync(join(stage, 'SETUP-test.MPQ'), join(inst, 'SETUP.MPQ'));
  spawnSync('chmod', ['-R', 'a-w', discs]);
  spawnSync('chmod', ['u+w', discs]);
  setDisc('install');
  mkdirSync(join(C, 'h'));
  copyFileSync(join(stage, 'drive.exe'), join(C, 'h', 'drive.exe'));
};
const setDisc = (name: string) => {
  const l = join(P, 'dosdevices', 'd:');
  try { unlinkSync(l); } catch { /* first time */ }
  symlinkSync(`../discs/${name}`, l);
};

// ---------------------------------------------------------------- capture
let baseScan: Map<string, Entry> | null = null;
const baseReg = () => new Map([...readReg(join(BASE, 'system.reg'), 'HKLM'), ...readReg(join(BASE, 'user.reg'), 'HKCU')]);
const SFX_NAMES = [
  'data\\global\\sfx\\cursor\\wavindx.wav', 'data\\global\\sfx\\cursor\\curindx.wav',
  'binkw32.dll', 'Bnclient.dll', 'D2.LNG', 'D2Client.dll', 'D2CMP.dll', 'D2Common.dll', 'D2DDraw.dll', 'D2Direct3D.dll',
  'D2Gdi.dll', 'D2gfx.dll', 'D2Glide.dll', 'D2Lang.dll', 'D2MCPClient.dll', 'D2Multi.dll', 'D2Net.dll', 'D2Win.dll',
  'Diablo II.exe', 'Fog.dll', 'Storm.dll', 'D2Launch.dll', 'SmackW32.dll', 'D2sound.dll', 'D2VidTst.exe', 'D2game.dll',
  'ijl11.dll', 'Game.exe', 'License.txt', 'DIIUnin.exe', 'DIIUnin.pif', '(listfile)', '(attributes)', '(signature)',
];

const capture = (dir: string, t0: number, t1: number, withSfx: boolean) => {
  mkdirSync(dir, { recursive: true });
  baseScan ??= scan(join(BASE, 'drive_c'));
  const now = scan(C, ['h']);
  const fd = fileDiff(join(BASE, 'drive_c'), baseScan, C, now, t0, t1);
  writeTsv(join(dir, 'files.tsv'), 'op\tpath\tsize\tmtime\tmode\tsha256', fd.rows);
  keepSmall(C, fd.changed, join(dir, 'files'));
  const reg = new Map([...readReg(join(P, 'system.reg'), 'HKLM'), ...readReg(join(P, 'user.reg'), 'HKCU')]);
  writeTsv(join(dir, 'registry.tsv'), 'op\tkey\tvalue\tdata', regDiff(baseReg(), reg));
  const links = fd.changed.filter(p => /\.lnk$/i.test(p)).map(p => {
    const l = parseLnk(readFileSync(join(C, ...p.split('\\'))));
    return ['C:\\' + p, ...Object.entries(l).map(([k, v]) => `${k}=${v}`)].join('\t');
  });
  writeTsv(join(dir, 'links.tsv'), 'path\tfields', links);
  if (!withSfx) return;
  const sfx = fd.changed.find(p => /\\d2sfx\.mpq$/i.test(p));
  if (!sfx) { writeFileSync(join(dir, 'd2sfx-members.tsv'), 'no d2sfx.mpq written\n'); return; }
  const mt = memberTable(readFileSync(join(C, ...sfx.split('\\'))), SFX_NAMES);
  writeTsv(join(dir, 'd2sfx-members.tsv'), `# header ${JSON.stringify(mt.hdr)}\nname\tlocale\tflags\tsize\tcsize\toffset\tsha256(stored)`, mt.rows);
  // member by member, decompressed, with the repo's moextract (its listfile: the names above)
  const x = join(C, 'h', 'x');
  mkdirSync(x, { recursive: true });
  copyFileSync(MOEXTRACT, join(C, 'h', 'moextract.exe'));
  writeFileSync(join(C, 'h', 'sfx.lst'), SFX_NAMES.join('\r\n') + '\r\n');
  const r = wineSync(['C:\\h\\moextract.exe', 'C:\\' + sfx, 'C:\\h\\sfx.lst'], 600, x);
  const ext = scan(x);
  const rows = [...ext].filter(([, e]) => !e.dir).map(([p, e]) => [p, e.size, sha256(join(x, ...p.split('\\')))].join('\t')).sort();
  writeTsv(join(dir, 'd2sfx-extract.tsv'), `# moextract exit ${r.status}\nname\tsize\tsha256`, rows);
  rmSync(x, { recursive: true, force: true });
  waitPrefix(60);
};

// ---------------------------------------------------------------- one case
const runCase = async (c: (typeof CASES)[number]) => {
  const out = join(outRoot, c.name);
  rmSync(out, { recursive: true, force: true });
  mkdirSync(out, { recursive: true });
  freshPrefix(c.disc);
  writeFileSync(join(C, 'h', 'steps.txt'), c.steps.trim().replace(/\n/g, '\r\n') + '\r\n');
  const info: Record<string, unknown> = { side, case: c.name, exe, exeSha256: sha256(exe), disc: c.disc, swaps: [] as string[] };
  const t0 = Date.now();
  const inst = spawn('wine', ['D:\\INSTALL.EXE'], { env: ENV, cwd: C });
  let instOut = '';
  inst.stdout.on('data', d => { instOut += d; });
  inst.stderr.on('data', d => { instOut += d; });
  const instDone = new Promise<number | null>(r => inst.on('close', code => r(code)));
  await sleep(1000);
  const drv = spawn('wine', ['C:\\h\\drive.exe', 'C:\\h\\steps.txt', 'C:\\h\\transcript.txt'], { env: ENV, cwd: C, stdio: 'ignore' });
  const drvDone = new Promise<number | null>(r => drv.on('close', code => r(code)));
  let instCode: number | null | string = null, drvCode: number | null | string = null;
  instDone.then(v => { if (instCode === null) instCode = v; });
  drvDone.then(v => { if (drvCode === null) drvCode = v; });
  let driverDoneAt = 0;
  const req = join(C, 'h', 'swap.req');
  while (instCode === null || drvCode === null) {
    // the driver creates the request before it writes the disc name: an empty request is read again
    const d = existsSync(req) ? readFileSync(req, 'latin1').trim() : '';
    if (d) {
      if (DISC_SRC[d]) setDisc(d);
      (info.swaps as string[]).push(d);
      unlinkSync(req);
    }
    // once the driver is done (or gave up: exit 3) the installer gets 60 s (10 s) to end, then it is killed
    if (drvCode !== null && instCode === null && !driverDoneAt) driverDoneAt = Date.now();
    if (driverDoneAt && instCode === null && Date.now() - driverDoneAt > (drvCode === 0 ? 60000 : 10000)) { instCode = "killed"; killPrefix(); break; }
    if (Date.now() - t0 > CASE_SECS * 1000) {
      info.timeout = true;
      if (instCode === null) instCode = 'timeout';
      if (drvCode === null) drvCode = 'timeout';
      killPrefix();
      break;
    }
    await sleep(200);
  }
  await Promise.race([Promise.all([instDone, drvDone]), sleep(10000)]);
  info.installerExit = instCode;
  info.driverExit = drvCode;
  info.installerOutput = instOut.split('\n').filter(l => l && !/^\s*(\[mvk|VK_|\t)/.test(l)).slice(0, 40);
  info.settled = waitPrefix(120); // D2VidTst and friends
  const t1 = Date.now();
  info.seconds = Math.round((t1 - t0) / 1000);
  const tr = join(C, 'h', 'transcript.txt');
  if (existsSync(tr)) copyFileSync(tr, join(out, 'transcript.txt'));
  capture(join(out, 'install'), t0, t1, true);

  if (c.uninstall && !info.timeout) {
    const unexe = join(C, 'windows', 'DIIUnin.exe');
    info.uninstaller = unin ? resolve(unin) : 'installed';
    if (existsSync(unexe)) {
      if (unin) { spawnSync('chmod', ['u+w', unexe]); copyFileSync(resolve(unin), unexe); }
      info.uninstallerSha256 = sha256(unexe);
      const u0 = Date.now();
      const r = wineSync(['C:\\windows\\DIIUnin.exe', '-q', 'C:\\windows\\DIIUnin.dat'], 300);
      info.uninstallerExit = r.status === 124 ? 'timeout' : r.status;
      info.uninstallSettled = waitPrefix(120); // the self-deleting batch file
      capture(join(out, 'uninstall'), u0, Date.now(), false);
    } else {
      info.uninstallerExit = 'no C:\\windows\\DIIUnin.exe';
    }
  }
  killPrefix();
  writeFileSync(join(out, 'run.json'), JSON.stringify(info, null, 2) + '\n');
  console.log(`${side}\t${c.name}\tinstaller ${info.installerExit}\tdriver ${info.driverExit}\tuninstaller ${info.uninstallerExit ?? '-'}\t${info.seconds}s`);
};

const run = async () => {
  if (!existsSync(BASE)) throw new Error(`no base prefix ${BASE}: run.sh makes it`);
  mkdirSync(outRoot, { recursive: true });
  for (const c of CASES) if (!want.length || want.includes(c.name)) await runCase(c);
  if (existsSync(P)) { spawnSync('chmod', ['-R', 'u+w', P]); rmSync(P, { recursive: true, force: true }); }
};
run().catch(e => { killPrefix(); console.error(e); process.exit(1); });
