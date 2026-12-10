// ppc.ts: a minimal 32-bit PowerPC instruction decoder for the structural check.
//
//   decode(word, addr) -> Insn
//
// It decodes what the feature extraction needs: branches (b/bl/bc/bclr/bcctr with target, link
// bit and whether they are conditional), the immediate forms (addi/addis/li/lis/addic/ori/oris/
// andi./mulli/subfic), the D-form loads and stores (lwz/lbz/lhz/lha/stw/stb/sth, their update forms,
// lmw/stmw, the floating-point ones), compares with an immediate (cmpwi/cmplwi) and cmpw/cmplw,
// rlwinm (with its mask), mtctr/mtlr/mflr/mfctr and mr (or rA,rS,rS). Everything else decodes as
// `other`, never as an error.
//
// `writes` lists the general registers an instruction may write. For `other` it is a conservative
// guess (both the rD and the rA field), so a register tracker loses a value rather than keeping a
// stale one.

export type Insn = {
  addr: number;
  word: number;
  op: string;            // mnemonic (simplified: li/lis for addi/addis with rA=0, mr for or rA,rS,rS)
  rD?: number;           // destination (or source for stores: rS)
  rA?: number;
  rB?: number;
  imm?: number;          // sign- or zero-extended immediate as the instruction uses it
  target?: number;       // branch target (absolute), for b/bc
  link?: boolean;        // LK bit
  conditional?: boolean; // branch that does not always go
  mask?: number;         // rlwinm mask
  sh?: number;           // rlwinm shift
  spr?: number;          // mtspr/mfspr
  writes: number[];      // GPRs written
};

const sext16 = (x: number) => (x << 16) >> 16;
const fld = (w: number, hi: number, lo: number) => (w >>> (31 - lo)) & ((1 << (lo - hi + 1)) - 1); // IBM bit numbering

// The MB..ME mask of rlwinm/rlwimi (IBM bit numbering, wrapping when MB > ME).
export function rotMask(mb: number, me: number): number {
  let m = 0;
  for (let i = mb; ; i = (i + 1) & 31) { m |= 1 << (31 - i); if (i === me) break; }
  return m >>> 0;
}

// BO with bit 0x14 set in both "ignore CR" and "ignore CTR" positions always branches.
const alwaysBO = (bo: number) => (bo & 0x14) === 0x14;

const DFORM: Record<number, [string, 'load' | 'store' | 'fload' | 'fstore', boolean]> = {
  32: ['lwz', 'load', false], 33: ['lwzu', 'load', true], 34: ['lbz', 'load', false], 35: ['lbzu', 'load', true],
  36: ['stw', 'store', false], 37: ['stwu', 'store', true], 38: ['stb', 'store', false], 39: ['stbu', 'store', true],
  40: ['lhz', 'load', false], 41: ['lhzu', 'load', true], 42: ['lha', 'load', false], 43: ['lhau', 'load', true],
  44: ['sth', 'store', false], 45: ['sthu', 'store', true], 46: ['lmw', 'load', false], 47: ['stmw', 'store', false],
  48: ['lfs', 'fload', false], 49: ['lfsu', 'fload', true], 50: ['lfd', 'fload', false], 51: ['lfdu', 'fload', true],
  52: ['stfs', 'fstore', false], 53: ['stfsu', 'fstore', true], 54: ['stfd', 'fstore', false], 55: ['stfdu', 'fstore', true],
};

const DKIND = new Map(Object.values(DFORM).map(([op, kind]) => [op, kind]));
export const isLoad = (i: Insn) => { const k = DKIND.get(i.op); return k === 'load' || k === 'fload'; };
export const isStore = (i: Insn) => { const k = DKIND.get(i.op); return k === 'store' || k === 'fstore'; };
export const isDForm = (i: Insn) => DKIND.has(i.op);

// X-form stores: stwx stbx sthx stwbrx sthbrx stfsx stfdx stfsux stfdux stswi stwcx. stfiwx stbux sthux stwux
const STORE_X = new Set([151, 215, 407, 662, 918, 663, 727, 695, 759, 725, 150, 983, 247, 439, 183]);

export function decode(word: number, addr: number): Insn {
  const w = word >>> 0;
  const opcd = w >>> 26;
  const rD = fld(w, 6, 10), rA = fld(w, 11, 15), rB = fld(w, 16, 20);
  const uimm = w & 0xffff, simm = sext16(w & 0xffff);
  const base = { addr, word: w };
  switch (opcd) {
    case 18: { // b, ba, bl, bla
      const li = ((w & 0x03fffffc) << 6) >> 6;
      const aa = (w >>> 1) & 1, lk = w & 1;
      return { ...base, op: lk ? 'bl' : 'b', target: ((aa ? 0 : addr) + li) >>> 0, link: !!lk, conditional: false, writes: [] };
    }
    case 16: { // bc
      const bo = rD, bd = sext16(w & 0xfffc);
      const aa = (w >>> 1) & 1, lk = w & 1;
      return { ...base, op: lk ? 'bcl' : 'bc', rD: bo, rA, target: ((aa ? 0 : addr) + bd) >>> 0, link: !!lk, conditional: !alwaysBO(bo), writes: [] };
    }
    case 19: {
      const xo = fld(w, 21, 30), lk = w & 1, bo = rD;
      if (xo === 16) return { ...base, op: lk ? 'bclrl' : 'bclr', rD: bo, rA, link: !!lk, conditional: !alwaysBO(bo), writes: [] };
      if (xo === 528) return { ...base, op: lk ? 'bcctrl' : 'bcctr', rD: bo, rA, link: !!lk, conditional: !alwaysBO(bo), writes: [] };
      return { ...base, op: 'other', writes: [] }; // CR logic, isync, rfi: no GPR writes
    }
    case 14: return rA === 0 ? { ...base, op: 'li', rD, imm: simm, writes: [rD] } : { ...base, op: 'addi', rD, rA, imm: simm, writes: [rD] };
    case 15: return rA === 0 ? { ...base, op: 'lis', rD, imm: (simm << 16) | 0, writes: [rD] } : { ...base, op: 'addis', rD, rA, imm: (simm << 16) | 0, writes: [rD] };
    case 12: return { ...base, op: 'addic', rD, rA, imm: simm, writes: [rD] };
    case 13: return { ...base, op: 'addic.', rD, rA, imm: simm, writes: [rD] };
    case 7: return { ...base, op: 'mulli', rD, rA, imm: simm, writes: [rD] };
    case 8: return { ...base, op: 'subfic', rD, rA, imm: simm, writes: [rD] };
    // logical immediates: rS is in the rD field, the destination in rA
    case 24: return { ...base, op: 'ori', rD, rA, imm: uimm, writes: [rA] };
    case 25: return { ...base, op: 'oris', rD, rA, imm: (uimm << 16) >>> 0, writes: [rA] };
    case 26: return { ...base, op: 'xori', rD, rA, imm: uimm, writes: [rA] };
    case 27: return { ...base, op: 'xoris', rD, rA, imm: (uimm << 16) >>> 0, writes: [rA] };
    case 28: return { ...base, op: 'andi.', rD, rA, imm: uimm, writes: [rA] };
    case 29: return { ...base, op: 'andis.', rD, rA, imm: (uimm << 16) >>> 0, writes: [rA] };
    case 11: return { ...base, op: 'cmpwi', rD: rD >> 2, rA, imm: simm, writes: [] };   // crfD in rD
    case 10: return { ...base, op: 'cmplwi', rD: rD >> 2, rA, imm: uimm, writes: [] };
    case 21: case 20: case 23: { // rlwinm, rlwimi, rlwnm: rS in the rD field, rA destination
      const sh = rB, mb = fld(w, 21, 25), me = fld(w, 26, 30);
      const op = opcd === 21 ? 'rlwinm' : opcd === 20 ? 'rlwimi' : 'rlwnm';
      return { ...base, op: (w & 1) ? op + '.' : op, rD, rA, rB: opcd === 23 ? rB : undefined, sh: opcd === 23 ? undefined : sh, mask: rotMask(mb, me), writes: [rA] };
    }
    case 31: {
      const xo = fld(w, 21, 30);
      if (xo === 467 || xo === 339) {
        const spr = (fld(w, 11, 15)) | (fld(w, 16, 20) << 5);
        const names: Record<number, string> = { 8: 'lr', 9: 'ctr' };
        const nm = names[spr];
        if (xo === 467) return { ...base, op: nm ? 'mt' + nm : 'mtspr', rD, spr, writes: [] };
        return { ...base, op: nm ? 'mf' + nm : 'mfspr', rD, spr, writes: [rD] };
      }
      if (xo === 0) return { ...base, op: 'cmpw', rD: rD >> 2, rA, rB, writes: [] };
      if (xo === 32) return { ...base, op: 'cmplw', rD: rD >> 2, rA, rB, writes: [] };
      if (xo === 444 && rD === rB) return { ...base, op: (w & 1) ? 'mr.' : 'mr', rD: rA, rA: rD, writes: [rA] }; // mr rA,rS
      // stores (indexed, byte-reversed, string): no GPR write except the update forms
      if (STORE_X.has(xo)) {
        const upd = xo === 183 || xo === 247 || xo === 439 || xo === 695 || xo === 759;
        return { ...base, op: 'other', writes: upd ? [rA] : [] };
      }
      return { ...base, op: 'other', writes: [rD, rA] };
    }
  }
  const df = DFORM[opcd];
  if (df) {
    const [op, kind, upd] = df;
    const writes: number[] = [];
    if (kind === 'load') {
      if (op === 'lmw') for (let r = rD; r < 32; r++) writes.push(r);
      else writes.push(rD);
    }
    if (upd) writes.push(rA);
    return { ...base, op, rD, rA, imm: simm, writes };
  }
  // trap, sc, floating-point arithmetic (opcode 59/63: FPR only), unknown
  if (opcd === 59 || opcd === 63 || opcd === 3 || opcd === 17) return { ...base, op: 'other', writes: [] };
  return { ...base, op: 'other', writes: [rD, rA] };
}

// Decode a big-endian code buffer from `addr`.
export function decodeRange(buf: Uint8Array, off: number, len: number, addr: number): Insn[] {
  const out: Insn[] = [];
  for (let k = 0; k + 4 <= len; k += 4) {
    const o = off + k;
    const w = ((buf[o] << 24) | (buf[o + 1] << 16) | (buf[o + 2] << 8) | buf[o + 3]) >>> 0;
    out.push(decode(w, (addr + k) >>> 0));
  }
  return out;
}

// A short text form for debugging and the report.
export function fmt(i: Insn): string {
  const h = (x: number) => (x < 0 ? '-0x' + (-x).toString(16) : '0x' + x.toString(16));
  if (i.target !== undefined) return `${i.op} ${h(i.target)}`;
  if (i.op === 'li' || i.op === 'lis') return `${i.op} r${i.rD},${h(i.op === 'lis' ? i.imm! >> 16 : i.imm!)}`;
  if (isDForm(i)) return `${i.op} r${i.rD},${h(i.imm!)}(r${i.rA})`;
  if (i.imm !== undefined) return `${i.op} r${i.rD},r${i.rA},${h(i.imm)}`;
  return i.op;
}
