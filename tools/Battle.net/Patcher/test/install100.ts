// install100.ts: makes the patch cases' starting point once: a real Diablo II 1.00 install, made by
// running the retail 1.00 INSTALL.EXE (Multiplayer size) in a clone of the base prefix, exactly the
// way the DiabInst harness does (tools/DiabInst/test: its driver, its `multi` step file, its test
// SETUP.MPQ with the CD-key prompt replaced by fixed fake values).
//
//   node install100.ts --stage <dir>
//
// --stage holds what run.sh prepared: diabinst-drive.exe (tools/DiabInst/test/drive.c) and
// SETUP-test.MPQ. The result is $PATCHER/wineprefix-p-d2100: the base prefix plus the install in
// C:\D2Install, C:\windows\DIIUnin.{exe,pif,dat} and the installer's registry values, with the discs
// and the D: drive taken out again. Every case clones it (README.md, "The 1.00 install").
import { spawn, spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, rmSync, writeFileSync, readFileSync, copyFileSync, symlinkSync, unlinkSync, renameSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { CASES } from '../../../DiabInst/test/cases.ts';

const arg = (k: string) => {
  const i = process.argv.indexOf('--' + k);
  if (i < 0) { console.error(`--${k} missing`); process.exit(2); }
  return process.argv[i + 1];
};
const stage = resolve(arg('stage'));
const PATCHER = process.env.PATCHER ?? (() => { throw new Error('set PATCHER to the work directory (README.md)'); })();
const DISCS = process.env.DIABINST_DISCS ?? (() => { throw new Error('set DIABINST_DISCS to the extracted 1.00 discs (README.md)'); })();
const BASE = join(PATCHER, 'wineprefix-p-base');
const P = join(PATCHER, 'wineprefix-p-install');
const OUT = join(PATCHER, 'wineprefix-p-d2100');
const C = join(P, 'drive_c');
const wineDir = dirname(spawnSync('/usr/bin/which', ['wine'], { encoding: 'utf8' }).stdout.trim());
const ENV = {
  PATH: `${wineDir}:/usr/bin:/bin`, HOME: process.env.HOME, USER: process.env.USER, LANG: 'en_US.UTF-8', WINEPREFIX: P, WINEDEBUG: '-all',
  WINEDLLOVERRIDES: 'winemenubuilder.exe,winebrowser.exe=d;mscoree,mshtml=',
};
const kill = () => spawnSync('wineserver', ['-k'], { env: ENV });
const sleep = (ms: number) => new Promise(r => setTimeout(r, ms));
const DISC: Record<string, [string, string]> = {
  install: ['disc-install', 'INSTALL'], play: ['disc-play', 'PLAYDISC'], cinematics: ['disc-cinematics', 'CINEMATICS'],
};
const setDisc = (name: string) => {
  const l = join(P, 'dosdevices', 'd:');
  try { unlinkSync(l); } catch { /* first time */ }
  symlinkSync(`../discs/${name}`, l);
};

const main = async () => {
  if (existsSync(OUT)) { console.log(`${OUT} exists`); return; }
  kill();
  if (existsSync(P)) { spawnSync('chmod', ['-R', 'u+w', P]); rmSync(P, { recursive: true, force: true }); }
  if (spawnSync('cp', ['-cRp', BASE, P]).status !== 0) throw new Error('cannot clone the base prefix');
  mkdirSync(join(P, 'discs'));
  for (const [name, [dir, label]] of Object.entries(DISC)) {
    const dst = join(P, 'discs', name);
    if (spawnSync('cp', ['-cRp', join(DISCS, dir), dst]).status !== 0) throw new Error(`cannot copy ${dir}`);
    spawnSync('chmod', ['-R', 'u+w', dst]);
    writeFileSync(join(dst, '.windows-label'), label);
  }
  copyFileSync(join(stage, 'SETUP-test.MPQ'), join(P, 'discs', 'install', 'SETUP.MPQ'));
  spawnSync('chmod', ['-R', 'a-w', join(P, 'discs')]);
  spawnSync('chmod', ['u+w', join(P, 'discs')]);
  setDisc('install');
  mkdirSync(join(C, 'h'));
  copyFileSync(join(stage, 'diabinst-drive.exe'), join(C, 'h', 'drive.exe'));
  const steps = CASES.find(c => c.name === 'multi')!.steps;
  writeFileSync(join(C, 'h', 'steps.txt'), steps.trim().replace(/\n/g, '\r\n') + '\r\n');

  const t0 = Date.now();
  const inst = spawn('wine', ['D:\\INSTALL.EXE'], { env: ENV, cwd: C, stdio: 'ignore' });
  let instCode: number | null | string = null, drvCode: number | null | string = null;
  inst.on('close', c => { instCode ??= c; });
  await sleep(1000);
  const drv = spawn('wine', ['C:\\h\\drive.exe', 'C:\\h\\steps.txt', 'C:\\h\\transcript.txt'], { env: ENV, cwd: C, stdio: 'ignore' });
  drv.on('close', c => { drvCode ??= c; });
  const req = join(C, 'h', 'swap.req');
  while (instCode === null || drvCode === null) {
    const d = existsSync(req) ? readFileSync(req, 'latin1').trim() : '';
    if (d) { if (DISC[d]) setDisc(d); unlinkSync(req); }
    if (Date.now() - t0 > 900000) { kill(); throw new Error('the 1.00 install timed out'); }
    await sleep(200);
  }
  spawnSync('timeout', ['120', 'wineserver', '-w'], { env: ENV });
  kill();
  const tr = readFileSync(join(C, 'h', 'transcript.txt'), 'latin1');
  if (drvCode !== 0 || !existsSync(join(C, 'D2Install', 'Game.exe'))) {
    console.error(tr);
    throw new Error(`the 1.00 install failed (installer ${instCode}, driver ${drvCode})`);
  }
  writeFileSync(join(PATCHER, 'install100-transcript.txt'), tr);
  rmSync(join(C, 'h'), { recursive: true, force: true });
  unlinkSync(join(P, 'dosdevices', 'd:'));
  spawnSync('chmod', ['-R', 'u+w', join(P, 'discs')]);
  rmSync(join(P, 'discs'), { recursive: true, force: true });
  renameSync(P, OUT);
  console.log(`1.00 install made in ${Math.round((Date.now() - t0) / 1000)} s: ${OUT}`);
};
main().catch(e => { kill(); console.error(e); process.exit(1); });
