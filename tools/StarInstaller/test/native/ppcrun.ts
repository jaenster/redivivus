// ppcrun.ts: runs a leaf-ish function of the original installer in a small PowerPC interpreter, so
// that a test can compare our code with what the binary itself computes.
//
//   runOriginal(pef, entry, args, mem?, glue?, follow?, zero?) -> { r3, calls, writes }
//
// Memory reads come from the loaded PEF (code, relocated data) under a byte overlay `mem` that holds
// the writes and whatever the caller seeds; it is updated in place, so several calls can share
// state. Ranges in `zero` read as zero until written (a surface); `views` are byte arrays mapped
// read-only (until written) at an address (an input file). The stack is a scratch area in the overlay. A `bl` to an
// address in `follow` is executed; any other is recorded (the callee's address, or the import's
// name through a glue stub) with r3 at the call, and execution goes on after it as if the callee
// returned with r3 unchanged.
// Only the instructions listed in `step` are implemented; anything else stops the run with an error
// naming it, so a function this cannot run fails loudly instead of computing something.
import { read32, type PEF } from '../pef.ts';
import { decode } from '../ppc.ts';

export type Run = { r3: number; calls: { target: string; r3: number }[]; writes: Map<number, number> };

const STACK_TOP = 0x7ff00000;

export function runOriginal(p: PEF, entry: number, args: number[], seed: Map<number, number> = new Map(), glue?: Map<number, string>,
  follow: Set<number> = new Set(), zero: [number, number][] = [], views: { at: number; bytes: Uint8Array }[] = []): Run {
  const mem = seed;
  const writes = new Map<number, number>();
  const r = new Array<number>(32).fill(0);
  r[1] = STACK_TOP;
  r[2] = p.toc;
  args.forEach((v, i) => (r[3 + i] = v >>> 0));
  let ctr = 0, lr = 0xdead0000, ca = 0;
  const cr = [0, 0, 0, 0, 0, 0, 0, 0]; // per field: bit 8 lt, 4 gt, 2 eq
  const calls: Run['calls'] = [];

  const rb = (a: number): number => {
    a >>>= 0;
    if (mem.has(a)) return mem.get(a)!;
    if (a >= p.codeBase && a < p.codeEnd) return p.code[a - p.codeBase];
    if (a >= p.dataBase && a < p.dataEnd) return p.data[a - p.dataBase];
    if (a >= STACK_TOP - 0x10000 && a < STACK_TOP + 0x100) return 0;
    for (const [lo, hi] of zero) if (a >= lo && a < hi) return 0;
    for (const v of views) if (a >= v.at && a < v.at + v.bytes.length) return v.bytes[a - v.at];
    throw new Error(`read outside the image at 0x${a.toString(16)}`);
  };
  const wb = (a: number, v: number) => { a >>>= 0; mem.set(a, v & 0xff); writes.set(a, v & 0xff); };
  const r8 = rb, r16 = (a: number) => (rb(a) << 8) | rb(a + 1), r32 = (a: number) => ((rb(a) << 24) | (rb(a + 1) << 16) | (rb(a + 2) << 8) | rb(a + 3)) >>> 0;
  const w16 = (a: number, v: number) => { wb(a, v >>> 8); wb(a + 1, v); };
  const w32 = (a: number, v: number) => { wb(a, v >>> 24); wb(a + 1, v >>> 16); wb(a + 2, v >>> 8); wb(a + 3, v); };
  const setCr = (f: number, a: number, b: number, signed: boolean) => {
    const x = signed ? a | 0 : a >>> 0, y = signed ? b | 0 : b >>> 0;
    cr[f] = x < y ? 8 : x > y ? 4 : 2;
  };
  const crBit = (bi: number) => (cr[bi >> 2] >> (3 - (bi & 3))) & 1;
  const taken = (bo: number, bi: number) => {
    let ok = true;
    if (!(bo & 0x04)) { ctr = (ctr - 1) >>> 0; ok = (bo & 0x02) ? ctr === 0 : ctr !== 0; }
    if (!(bo & 0x10)) ok = ok && crBit(bi) === ((bo & 0x08) ? 1 : 0);
    return ok;
  };

  let pc = entry;
  for (let steps = 0; steps < 1_000_000; steps++) {
    const word = read32(p, pc);
    if (word === null) throw new Error(`pc 0x${pc.toString(16)} outside the code`);
    const i = decode(word, pc);
    const opcd = word >>> 26;
    const ea = () => ((i.rA ? r[i.rA!] : 0) + i.imm!) >>> 0;
    let next = pc + 4;
    const rc0 = (v: number) => { cr[0] = (v | 0) < 0 ? 8 : (v | 0) > 0 ? 4 : 2; };
    if (opcd === 31 && i.op === 'other') {
      const xo = (word >>> 1) & 0x3ff, d = (word >>> 21) & 31, a = (word >>> 16) & 31, b = (word >>> 11) & 31;
      const ra0 = a ? r[a] : 0;
      let v: number | null = null, dest = d;
      switch (xo) {
        case 266: v = (r[a] + r[b]) >>> 0; break;                                     // add
        case 202: { const t = r[a] + ca; ca = t > 0xffffffff ? 1 : 0; v = t >>> 0; break; } // addze
        case 824: {                                                                   // srawi
          const sh = b, x = r[d] | 0;
          ca = x < 0 && sh > 0 && (x & ((1 << sh) - 1)) !== 0 ? 1 : 0;
          v = (x >> sh) >>> 0; dest = a; break;
        }
        case 792: {                                                                   // sraw
          const sh = r[b] & 63, x = r[d] | 0;
          const res = sh > 31 ? (x < 0 ? -1 : 0) : x >> sh;
          ca = x < 0 && (sh > 31 || (x & ((1 << sh) - 1)) !== 0) ? 1 : 0;
          v = res >>> 0; dest = a; break;
        }
        case 491: { const y = r[b] | 0, x = r[a] | 0; v = y === 0 ? 0 : Math.trunc(x / y) >>> 0; break; } // divw
        case 459: v = r[b] === 0 ? 0 : Math.floor(r[a] / r[b]) >>> 0; break;          // divwu
        case 235: v = Math.imul(r[a], r[b]) >>> 0; break;                             // mullw
        case 444: v = (r[d] | r[b]) >>> 0; dest = a; break;                           // or
        case 316: v = (r[d] ^ r[b]) >>> 0; dest = a; break;                           // xor
        case 24: v = (r[b] & 32) ? 0 : (r[d] << (r[b] & 31)) >>> 0; dest = a; break;  // slw
        case 536: v = (r[b] & 32) ? 0 : r[d] >>> (r[b] & 31); dest = a; break;       // srw
        case 151: w32((ra0 + r[b]) >>> 0, r[d]); pc = next; continue;                 // stwx
        case 215: wb((ra0 + r[b]) >>> 0, r[d]); pc = next; continue;                  // stbx
        case 407: w16((ra0 + r[b]) >>> 0, r[d]); pc = next; continue;                 // sthx
        case 279: v = r16((ra0 + r[b]) >>> 0); break;                                 // lhzx
        case 343: v = ((r16((ra0 + r[b]) >>> 0) << 16) >> 16) >>> 0; break;            // lhax
        case 40: v = (r[b] - r[a]) >>> 0; break;                                      // subf
        case 104: v = (-r[a]) >>> 0; break;                                           // neg
        case 922: v = ((r[d] << 16) >> 16) >>> 0; dest = a; break;                    // extsh
        case 954: v = ((r[d] << 24) >> 24) >>> 0; dest = a; break;                    // extsb
        case 28: v = (r[d] & r[b]) >>> 0; dest = a; break;                            // and
        case 87: v = r8((ra0 + r[b]) >>> 0); break;                                   // lbzx
        case 23: v = r32((ra0 + r[b]) >>> 0); break;                                  // lwzx
        case 534: { const x = r32((ra0 + r[b]) >>> 0); v = (((x & 0xff) << 24) | ((x & 0xff00) << 8) | ((x >>> 8) & 0xff00) | (x >>> 24)) >>> 0; break; } // lwbrx
        case 790: { const x = r16((ra0 + r[b]) >>> 0); v = ((x & 0xff) << 8) | (x >>> 8); break; } // lhbrx
      }
      if (v === null) throw new Error(`instruction 0x${word.toString(16)} (opcode 31, xo ${xo}) at 0x${pc.toString(16)} is not implemented`);
      r[dest] = v;
      if (word & 1) rc0(v);
      pc = next;
      continue;
    }
    switch (i.op.replace(/\.$/, '')) {
      case 'li': case 'lis': r[i.rD!] = i.imm! >>> 0; break;
      case 'addi': case 'addis': r[i.rD!] = (r[i.rA!] + i.imm!) >>> 0; break;
      case 'ori': r[i.rA!] = (r[i.rD!] | i.imm!) >>> 0; break;
      case 'mr': r[i.rD!] = r[i.rA!]; break;
      case 'lbz': r[i.rD!] = r8(ea()); break;
      case 'lhz': r[i.rD!] = r16(ea()); break;
      case 'lha': r[i.rD!] = ((r16(ea()) << 16) >> 16) >>> 0; break;
      case 'lwz': r[i.rD!] = r32(ea()); break;
      case 'stb': wb(ea(), r[i.rD!]); break;
      case 'sth': w16(ea(), r[i.rD!]); break;
      case 'stw': w32(ea(), r[i.rD!]); break;
      case 'stwu': { const a = ea(); w32(a, r[i.rD!]); r[i.rA!] = a; break; }
      case 'rlwinm': case 'rlwimi': {
        const v = r[i.rD!], sh = i.sh!;
        const rot = ((v << sh) | (v >>> ((32 - sh) & 31))) >>> 0;
        r[i.rA!] = i.op.startsWith('rlwinm') ? (rot & i.mask!) >>> 0 : ((rot & i.mask!) | (r[i.rA!] & ~i.mask!)) >>> 0;
        if (i.op.endsWith('.')) rc0(r[i.rA!]);
        break;
      }
      case 'mulli': r[i.rD!] = Math.imul(r[i.rA!], i.imm!) >>> 0; break;
      case 'addic': { const t = r[i.rA!] + (i.imm! >>> 0); ca = t > 0xffffffff ? 1 : 0; r[i.rD!] = t >>> 0; if (i.op.endsWith('.')) rc0(r[i.rD!]); break; }
      case 'andi': r[i.rA!] = (r[i.rD!] & i.imm!) >>> 0; rc0(r[i.rA!]); break;
      case 'lmw': { let a = ea(); for (let k = i.rD!; k < 32; k++, a += 4) r[k] = r32(a); break; }
      case 'stmw': { let a = ea(); for (let k = i.rD!; k < 32; k++, a += 4) w32(a, r[k]); break; }
      case 'lhau': { const a = ea(); r[i.rD!] = ((r16(a) << 16) >> 16) >>> 0; r[i.rA!] = a; break; }
      case 'stbu': { const a = ea(); wb(a, r[i.rD!]); r[i.rA!] = a; break; }
      case 'sthu': { const a = ea(); w16(a, r[i.rD!]); r[i.rA!] = a; break; }
      case 'mfctr': r[i.rD!] = ctr; break;
      case 'bcctr': if (!i.conditional || taken(i.rD!, i.rA!)) next = ctr; break;
      case 'lhzu': case 'lbzu': case 'lwzu': {
        const a = ea();
        r[i.rD!] = i.op === 'lbzu' ? r8(a) : i.op === 'lhzu' ? r16(a) : r32(a);
        r[i.rA!] = a;
        break;
      }
      case 'cmpwi': setCr(i.rD!, r[i.rA!], i.imm!, true); break;
      case 'cmplwi': setCr(i.rD!, r[i.rA!], i.imm!, false); break;
      case 'cmpw': setCr(i.rD!, r[i.rA!], r[i.rB!], true); break;
      case 'cmplw': setCr(i.rD!, r[i.rA!], r[i.rB!], false); break;
      case 'mtctr': ctr = r[i.rD!]; break;
      case 'mtlr': lr = r[i.rD!]; break;
      case 'mflr': r[i.rD!] = lr; break;
      case 'b': next = i.target!; break;
      case 'bc': if (taken(i.rD!, i.rA!)) next = i.target!; break;
      case 'bl': {
        const t = i.target!;
        if (follow.has(t)) { lr = pc + 4; next = t; break; }
        calls.push({ target: glue?.get(t) ?? '0x' + t.toString(16), r3: r[3] });
        break;
      }
      case 'bclr':
        if (!i.conditional || taken(i.rD!, i.rA!)) {
          if (lr === 0xdead0000) return { r3: r[3], calls, writes };
          next = lr;
        }
        break;
      default:
        throw new Error(`instruction 0x${word.toString(16)} (${i.op}, opcode ${opcd}) at 0x${pc.toString(16)} is not implemented`);
    }
    pc = next >>> 0;
  }
  throw new Error('no return within 1M instructions');
}
