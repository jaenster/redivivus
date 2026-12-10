// vcrand.ts <installer> <native_test>: establishes Storm's vc_rand/vc_srand from the binary and
// checks storm_shim.cpp's model of them.
//
// The installer's Crypt.cpp (RandomString, EncodeData's padding) draws from vc_rand, an export of
// the Storm fragment linked into the installer (the second PEF container). Its constants are not
// in the reconstructed source; storm_shim.h states them. This reads both exports' transition
// vectors, runs their PowerPC code in a small interpreter (only the instructions they use; anything
// else stops the run), and derives the generator from what the code does:
//   next = (state * MUL + ADD) mod 2^32, result = (next >> SHIFT) & MASK
// ADD from state 0, MUL from state 1, SHIFT/MASK from the result bits, the initial state from the
// data the fragment loads with. Then it compares sequences from five seeds with `native_test lcg`.
import { readFileSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { findContainers, loadPEF, read32, type PEF } from '../pef.ts';
import { decode } from '../ppc.ts';

const [installer, nativeTest] = process.argv.slice(2);
if (!installer || !nativeTest) {
  console.error('usage: vcrand.ts <installer> <native_test>');
  process.exit(2);
}
const file = new Uint8Array(readFileSync(installer));
const containers = findContainers(file);
if (containers.length < 2) throw new Error(`expected two PEF containers, found ${containers.length}`);
const storm = loadPEF(file, containers[1]);

function tvect(p: PEF, name: string): { code: number; toc: number } {
  const e = p.exports.find((x) => x.name === name);
  if (!e) throw new Error(`${name} is not exported`);
  const at = p.dataBase + e.value;
  return { code: read32(p, at)!, toc: read32(p, at + 4)! };
}

// Runs from `pc` until blr; registers r3.. as given; memory is the fragment's data plus writes.
function run(p: PEF, pc: number, toc: number, args: number[], mem: Map<number, number>): number {
  const r = new Array(32).fill(0);
  r[2] = toc;
  args.forEach((v, i) => (r[3 + i] = v >>> 0));
  const load = (a: number) => (mem.has(a) ? mem.get(a)! : read32(p, a)!);
  for (let steps = 0; steps < 64; steps++, pc += 4) {
    const word = read32(p, pc)!;
    const i = decode(word, pc);
    const opcd = word >>> 26, xo = (word >>> 1) & 0x3ff;
    if (i.op === 'li') r[i.rD!] = i.imm! >>> 0;
    else if (i.op === 'lis') r[i.rD!] = i.imm! >>> 0;
    else if (i.op === 'addi') r[i.rD!] = (r[i.rA!] + i.imm!) >>> 0;
    else if (i.op === 'addis') r[i.rD!] = (r[i.rA!] + i.imm!) >>> 0;
    else if (i.op === 'lwz') r[i.rD!] = load((r[i.rA!] + i.imm!) >>> 0);
    else if (i.op === 'stw') mem.set((r[i.rA!] + i.imm!) >>> 0, r[i.rD!]);
    else if (i.op === 'mr') r[i.rD!] = r[i.rA!];
    else if (i.op === 'rlwinm') {
      const v = r[i.rD!], sh = i.sh!;
      r[i.rA!] = ((((v << sh) | (v >>> ((32 - sh) & 31))) >>> 0) & i.mask!) >>> 0;
    } else if (opcd === 31 && xo === 235) { // mullw rD,rA,rB
      const rD = (word >>> 21) & 31, rA = (word >>> 16) & 31, rB = (word >>> 11) & 31;
      r[rD] = Math.imul(r[rA], r[rB]) >>> 0;
    } else if (i.op === 'bclr' && !i.conditional) return r[3];
    else throw new Error(`unexpected instruction ${word.toString(16)} at 0x${pc.toString(16)}`);
  }
  throw new Error('no blr within 64 instructions');
}

const rand = tvect(storm, 'vc_rand');
const srand = tvect(storm, 'vc_srand');
console.log(`vc_rand: code 0x${rand.code.toString(16)} toc 0x${rand.toc.toString(16)}; vc_srand: code 0x${srand.code.toString(16)}`);

// The state word: the one vc_srand writes.
const probe = new Map<number, number>();
run(storm, srand.code, srand.toc, [0x12345678], probe);
if (probe.size !== 1 || [...probe.values()][0] !== 0x12345678) throw new Error('vc_srand does not store its argument');
const stateAddr = [...probe.keys()][0];
const init = read32(storm, stateAddr)!;

const step = (state: number) => {
  const mem = new Map([[stateAddr, state >>> 0]]);
  const result = run(storm, rand.code, rand.toc, [], mem);
  return { result, next: mem.get(stateAddr)! };
};
const add = step(0).next;
const mul = (step(1).next - add) >>> 0;
// SHIFT and MASK: the result bits as a function of the new state, read off single-bit states.
let shift = -1, mask = 0;
for (let b = 0; b < 32; b++) {
  // the state whose successor has only bit b set: solve state*mul + add = 1<<b (mul is odd)
  let inv = mul;
  for (let k = 0; k < 5; k++) inv = Math.imul(inv, (2 - Math.imul(mul, inv)) >>> 0) >>> 0;
  const state = Math.imul((((1 << b) >>> 0) - add) >>> 0, inv) >>> 0;
  const s = step(state);
  if (s.next !== ((1 << b) >>> 0)) throw new Error('successor solve failed');
  if (s.result) {
    if (shift < 0) shift = b;
    mask |= s.result;
  }
}
console.log(`state at 0x${stateAddr.toString(16)} (initial ${init}); next = state * ${mul} + ${add}; result = (next >> ${shift}) & 0x${mask.toString(16)}`);

let cases = 0, mismatches = 0;
const native = execFileSync(nativeTest, ['lcg'], { encoding: 'utf8' }).trim().split('\n');
const consts = native[0].match(/^mul (\d+) add (\d+) shift (\d+) mask (\d+) init (\d+)$/);
if (!consts) throw new Error(`unexpected native_test lcg output: ${native[0]}`);
const shim = consts.slice(1).map(Number);
const derived = [mul, add, shift, mask, init];
['mul', 'add', 'shift', 'mask', 'init'].forEach((name, k) => {
  cases++;
  if (shim[k] !== derived[k]) {
    mismatches++;
    console.log(`    MISMATCH ${name}: binary ${derived[k]}, storm_shim.h ${shim[k]}`);
  }
});
for (const line of native.slice(1)) {
  const m = line.match(/^seed (\d+): (.*)$/);
  if (!m) throw new Error(`unexpected line ${line}`);
  const state = Number(m[1]) >>> 0;
  const mem = new Map([[stateAddr, 0]]);
  run(storm, srand.code, srand.toc, [state], mem);
  for (const want of m[2].split(' ').map(Number)) {
    const got = run(storm, rand.code, rand.toc, [], mem);
    cases++;
    if (got !== want) {
      mismatches++;
      console.log(`    MISMATCH seed ${m[1]}: binary ${got}, shim ${want}`);
    }
  }
}
console.log(`  vc_rand/vc_srand: binary against storm_shim  ${cases} cases, ${mismatches} mismatches`);
if (mul === 214013 && add === 2531011 && shift === 16 && mask === 0x7fff && init === 1)
  console.log('  (the MSVC rand()/srand() generator, initial seed 1)');
process.exit(mismatches ? 1 : 0);
