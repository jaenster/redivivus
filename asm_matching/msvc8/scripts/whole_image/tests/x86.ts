// A small 32-bit x86 interpreter with the part of the Unicorn interface the
// emulation tests use: mapped pages with protections, registers, code hooks
// and emu_start/emu_stop. It runs flat 32-bit user code only (no segments,
// no FPU, no system instructions). Where the architecture leaves a flag
// undefined, the value follows QEMU, the CPU model Unicorn is built on, so
// both emulators agree on every register. An instruction outside the
// implemented set raises UcError naming its bytes.

export const NAME = "x86.ts 1.0 (32-bit integer interpreter)";

export const UC_ARCH_X86 = 4;
export const UC_MODE_32 = 4;
export const UC_PROT_NONE = 0;
export const UC_PROT_READ = 1;
export const UC_PROT_WRITE = 2;
export const UC_PROT_EXEC = 4;
export const UC_PROT_ALL = 7;
export const UC_HOOK_CODE = 4;

// Register identifiers as in unicorn.x86_const.
export const x86_const = {
  UC_X86_REG_EAX: 19,
  UC_X86_REG_ECX: 22,
  UC_X86_REG_EDX: 24,
  UC_X86_REG_EBX: 21,
  UC_X86_REG_ESP: 30,
  UC_X86_REG_EBP: 20,
  UC_X86_REG_ESI: 29,
  UC_X86_REG_EDI: 23,
  UC_X86_REG_EIP: 26,
  UC_X86_REG_EFLAGS: 25,
} as const;

const REG_INDEX = new Map<number, number>([
  [19, 0],
  [22, 1],
  [24, 2],
  [21, 3],
  [30, 4],
  [20, 5],
  [29, 6],
  [23, 7],
]);

export const UC_ERR_ARG = 15;
export const UC_ERR_MAP = 11;
export const UC_ERR_READ_UNMAPPED = 6;
export const UC_ERR_WRITE_UNMAPPED = 7;
export const UC_ERR_FETCH_UNMAPPED = 8;
export const UC_ERR_WRITE_PROT = 12;
export const UC_ERR_READ_PROT = 13;
export const UC_ERR_FETCH_PROT = 14;
export const UC_ERR_INSN_INVALID = 10;
export const UC_ERR_EXCEPTION = 21;
export const UC_ERR_NOMEM = 1;

const MESSAGES: Record<number, string> = {
  [UC_ERR_ARG]: "Invalid argument (UC_ERR_ARG)",
  [UC_ERR_MAP]: "Invalid memory mapping (UC_ERR_MAP)",
  [UC_ERR_READ_UNMAPPED]: "Invalid memory read (UC_ERR_READ_UNMAPPED)",
  [UC_ERR_WRITE_UNMAPPED]: "Invalid memory write (UC_ERR_WRITE_UNMAPPED)",
  [UC_ERR_FETCH_UNMAPPED]: "Invalid memory fetch (UC_ERR_FETCH_UNMAPPED)",
  [UC_ERR_WRITE_PROT]: "Write to write-protected memory (UC_ERR_WRITE_PROT)",
  [UC_ERR_READ_PROT]: "Read from non-readable memory (UC_ERR_READ_PROT)",
  [UC_ERR_FETCH_PROT]: "Fetch from non-executable memory (UC_ERR_FETCH_PROT)",
  [UC_ERR_INSN_INVALID]: "Invalid instruction (UC_ERR_INSN_INVALID)",
  [UC_ERR_EXCEPTION]: "Unhandled CPU exception (UC_ERR_EXCEPTION)",
};

export class UcError extends Error {
  errno: number;
  constructor(errno: number, detail = "") {
    super((MESSAGES[errno] ?? `Unicorn error ${errno}`) + (detail ? `: ${detail}` : ""));
    this.errno = errno;
  }
}

type Hook = (uc: Uc, address: number, size: number, user: unknown) => void;

interface Page {
  data: Uint8Array;
  perms: number;
}

interface Insn {
  len: number;
  run: (c: Uc) => void;
}

// Flag bits
const CF = 0x1;
const PF = 0x4;
const AF = 0x10;
const ZF = 0x40;
const SF = 0x80;
const DF = 0x400;
const OF = 0x800;
const ARITH = CF | PF | AF | ZF | SF | OF;

const PARITY = new Uint8Array(256);
for (let i = 0; i < 256; i++) {
  let n = 0;
  for (let b = i; b; b >>= 1) n += b & 1;
  PARITY[i] = n & 1 ? 0 : PF;
}

const MASK = [0, 0xff, 0xffff, 0, 0xffffffff];
const SIGN = [0, 0x80, 0x8000, 0, 0x80000000];
const BITS = [0, 8, 16, 0, 32];

function sext(v: number, s: number): number {
  return s === 1 ? (v << 24) >> 24 : s === 2 ? (v << 16) >> 16 : v | 0;
}

export class Uc {
  readonly r = new Uint32Array(8);
  eip = 0;
  /** EFLAGS: arithmetic bits plus DF and the fixed bit 1. */
  flags = 2;
  private pages = new Map<number, Page>();
  private cache = new Map<number, Insn>();
  private hooks: { cb: Hook; begin: number; end: number; user: unknown }[] = [];
  private stopped = false;
  private lastPage = -1;
  private lastData: Uint8Array | null = null;
  private lastPerms = 0;

  constructor(arch = UC_ARCH_X86, mode = UC_MODE_32) {
    if (arch !== UC_ARCH_X86 || mode !== UC_MODE_32) throw new UcError(UC_ERR_ARG, "only 32-bit x86");
  }

  // -------------------------------------------------------------------------
  // Memory

  mem_map(address: number, size: number, perms = UC_PROT_ALL): void {
    if (size === 0 || address % 4096 || size % 4096 || address < 0 || address + size > 2 ** 32) {
      throw new UcError(UC_ERR_ARG);
    }
    for (let p = address; p < address + size; p += 4096) {
      if (this.pages.has(p >>> 12)) throw new UcError(UC_ERR_MAP);
    }
    for (let p = address; p < address + size; p += 4096) {
      this.pages.set(p >>> 12, { data: new Uint8Array(4096), perms });
    }
    this.lastPage = -1;
  }

  mem_write(address: number, data: Uint8Array): void {
    for (let i = 0; i < data.length; ) {
      const a = (address + i) >>> 0;
      const page = this.pages.get(a >>> 12);
      if (!page) throw new UcError(UC_ERR_WRITE_UNMAPPED);
      const off = a & 0xfff;
      const n = Math.min(4096 - off, data.length - i);
      page.data.set(data.subarray(i, i + n), off);
      this.invalidate(a, n);
      i += n;
    }
  }

  mem_read(address: number, size: number): Buffer {
    const out = Buffer.alloc(size);
    for (let i = 0; i < size; ) {
      const a = (address + i) >>> 0;
      const page = this.pages.get(a >>> 12);
      if (!page) throw new UcError(UC_ERR_READ_UNMAPPED);
      const off = a & 0xfff;
      const n = Math.min(4096 - off, size - i);
      out.set(page.data.subarray(off, off + n), i);
      i += n;
    }
    return out;
  }

  private invalidate(address: number, n: number): void {
    if (!this.cache.size) return;
    // Decoded instructions are at most 15 bytes long.
    for (let a = address - 15; a < address + n; a++) this.cache.delete(a >>> 0);
  }

  private page(a: number, need: number, fault: number, prot: number): Uint8Array {
    const p = a >>> 12;
    if (p === this.lastPage && this.lastPerms & need) return this.lastData!;
    const page = this.pages.get(p);
    if (!page) throw new UcError(fault, `0x${(a >>> 0).toString(16)}`);
    if (!(page.perms & need)) throw new UcError(prot, `0x${(a >>> 0).toString(16)}`);
    if (need !== UC_PROT_WRITE) {
      this.lastPage = p;
      this.lastData = page.data;
      this.lastPerms = page.perms;
    }
    return page.data;
  }

  rd8(a: number): number {
    a >>>= 0;
    return this.page(a, UC_PROT_READ, UC_ERR_READ_UNMAPPED, UC_ERR_READ_PROT)[a & 0xfff];
  }
  rd16(a: number): number {
    a >>>= 0;
    if ((a & 0xfff) <= 0xffe) {
      const d = this.page(a, UC_PROT_READ, UC_ERR_READ_UNMAPPED, UC_ERR_READ_PROT);
      const o = a & 0xfff;
      return d[o] | (d[o + 1] << 8);
    }
    return this.rd8(a) | (this.rd8(a + 1) << 8);
  }
  rd32(a: number): number {
    a >>>= 0;
    if ((a & 0xfff) <= 0xffc) {
      const d = this.page(a, UC_PROT_READ, UC_ERR_READ_UNMAPPED, UC_ERR_READ_PROT);
      const o = a & 0xfff;
      return (d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | (d[o + 3] << 24)) >>> 0;
    }
    return (this.rd16(a) | (this.rd16(a + 2) << 16)) >>> 0;
  }
  rd(a: number, s: number): number {
    return s === 4 ? this.rd32(a) : s === 1 ? this.rd8(a) : this.rd16(a);
  }
  wr8(a: number, v: number): void {
    a >>>= 0;
    const d = this.page(a, UC_PROT_WRITE, UC_ERR_WRITE_UNMAPPED, UC_ERR_WRITE_PROT);
    d[a & 0xfff] = v;
    if (this.cache.size) this.invalidate(a, 1);
  }
  wr16(a: number, v: number): void {
    this.checkWrite(a, 2);
    this.wr8(a, v & 0xff);
    this.wr8(a + 1, (v >>> 8) & 0xff);
  }
  wr32(a: number, v: number): void {
    a >>>= 0;
    if ((a & 0xfff) <= 0xffc) {
      const d = this.page(a, UC_PROT_WRITE, UC_ERR_WRITE_UNMAPPED, UC_ERR_WRITE_PROT);
      const o = a & 0xfff;
      d[o] = v;
      d[o + 1] = v >>> 8;
      d[o + 2] = v >>> 16;
      d[o + 3] = v >>> 24;
      if (this.cache.size) this.invalidate(a, 4);
      return;
    }
    this.checkWrite(a, 4);
    for (let i = 0; i < 4; i++) this.wr8(a + i, (v >>> (8 * i)) & 0xff);
  }
  /** A write that crosses a page faults before any byte is stored. */
  private checkWrite(a: number, n: number): void {
    for (let i = 0; i < n; i++) this.page((a + i) >>> 0, UC_PROT_WRITE, UC_ERR_WRITE_UNMAPPED, UC_ERR_WRITE_PROT);
  }
  wr(a: number, s: number, v: number): void {
    if (s === 4) this.wr32(a, v);
    else if (s === 1) this.wr8(a, v);
    else this.wr16(a, v);
  }
  private fetch8(a: number): number {
    a >>>= 0;
    return this.page(a, UC_PROT_EXEC, UC_ERR_FETCH_UNMAPPED, UC_ERR_FETCH_PROT)[a & 0xfff];
  }

  // -------------------------------------------------------------------------
  // Registers

  reg_read(id: number): number {
    const i = REG_INDEX.get(id);
    if (i !== undefined) return this.r[i];
    if (id === x86_const.UC_X86_REG_EIP) return this.eip >>> 0;
    if (id === x86_const.UC_X86_REG_EFLAGS) return this.flags >>> 0;
    throw new UcError(UC_ERR_ARG, `register ${id}`);
  }

  reg_write(id: number, value: number): void {
    const i = REG_INDEX.get(id);
    if (i !== undefined) this.r[i] = value >>> 0;
    else if (id === x86_const.UC_X86_REG_EIP) {
      this.eip = value >>> 0;
      this.redirected = true;
    } else if (id === x86_const.UC_X86_REG_EFLAGS) this.flags = ((value >>> 0) & (ARITH | DF | 0x300 | 0x3f0000)) | 2;
    else throw new UcError(UC_ERR_ARG, `register ${id}`);
  }

  // Byte and word registers: 0-3 are AL CL DL BL, 4-7 AH CH DH BH.
  getr(i: number, s: number): number {
    if (s === 4) return this.r[i];
    if (s === 2) return this.r[i] & 0xffff;
    return i < 4 ? this.r[i] & 0xff : (this.r[i - 4] >>> 8) & 0xff;
  }
  setr(i: number, s: number, v: number): void {
    if (s === 4) this.r[i] = v;
    else if (s === 2) this.r[i] = (this.r[i] & 0xffff0000) | (v & 0xffff);
    else if (i < 4) this.r[i] = (this.r[i] & 0xffffff00) | (v & 0xff);
    else this.r[i - 4] = (this.r[i - 4] & 0xffff00ff) | ((v & 0xff) << 8);
  }

  // -------------------------------------------------------------------------
  // Execution

  hook_add(type: number, cb: Hook, user: unknown = null, begin = 1, end = 0): number {
    if (type !== UC_HOOK_CODE) throw new UcError(UC_ERR_ARG, "only UC_HOOK_CODE");
    this.hooks.push({ cb, begin: begin >>> 0, end: end >>> 0, user });
    return this.hooks.length;
  }

  emu_stop(): void {
    this.stopped = true;
  }

  private redirected = false;

  /** Run from begin until EIP reaches until, `count` instructions run, or `timeout` microseconds pass. */
  emu_start(begin: number, until: number, timeout = 0, count = 0): void {
    this.eip = begin >>> 0;
    until >>>= 0;
    this.stopped = false;
    const deadline = timeout ? performance.now() + timeout / 1000 : 0;
    const hooks = this.hooks;
    let n = 0;
    for (;;) {
      const eip = this.eip;
      if (eip === until || this.stopped) return;
      if (count && n >= count) return;
      if (deadline && (n & 0xffff) === 0 && n && performance.now() > deadline) return;
      if (hooks.length) {
        this.redirected = false;
        for (const h of hooks) {
          if (h.begin <= h.end ? h.begin <= eip && eip <= h.end : true) {
            let size = 0;
            try {
              size = this.decode(eip).len;
            } catch {
              size = 0;
            }
            h.cb(this, eip, size, h.user);
          }
        }
        if (this.stopped) return;
        if (this.redirected && this.eip !== eip) continue;
      }
      let insn = this.cache.get(eip);
      if (insn === undefined) insn = this.decode(eip);
      this.eip = (eip + insn.len) >>> 0;
      insn.run(this);
      n++;
    }
  }

  /** Execute the instruction at EIP once (a rep prefix makes this one iteration). */
  step(): void {
    const eip = this.eip;
    const insn = this.cache.get(eip) ?? this.decode(eip);
    this.eip = (eip + insn.len) >>> 0;
    insn.run(this);
  }

  private decode(eip: number): Insn {
    const cached = this.cache.get(eip);
    if (cached) return cached;
    const insn = decodeAt(eip, (a) => this.fetch8(a));
    this.cache.set(eip, insn);
    return insn;
  }

  // -------------------------------------------------------------------------
  // Flags

  cond(cc: number): boolean {
    const f = this.flags;
    let v: boolean;
    switch (cc >> 1) {
      case 0:
        v = !!(f & OF);
        break;
      case 1:
        v = !!(f & CF);
        break;
      case 2:
        v = !!(f & ZF);
        break;
      case 3:
        v = !!(f & (CF | ZF));
        break;
      case 4:
        v = !!(f & SF);
        break;
      case 5:
        v = !!(f & PF);
        break;
      case 6:
        v = !(f & SF) !== !(f & OF);
        break;
      default:
        v = !!(f & ZF) || !(f & SF) !== !(f & OF);
        break;
    }
    return cc & 1 ? !v : v;
  }

  private setSZP(res: number, s: number): number {
    let f = PARITY[res & 0xff];
    if ((res & MASK[s]) === 0) f |= ZF;
    if (res & SIGN[s]) f |= SF;
    return f;
  }

  add(a: number, b: number, carry: number, s: number): number {
    const m = MASK[s];
    const t = a + b + carry;
    const res = s === 4 ? t >>> 0 : t & m;
    let f = this.setSZP(res, s);
    if (carry ? t > m : t > m) f |= CF;
    if ((a ^ res) & (b ^ res) & SIGN[s]) f |= OF;
    if ((a ^ b ^ res) & 0x10) f |= AF;
    this.flags = (this.flags & ~ARITH) | f;
    return res;
  }

  sub(a: number, b: number, borrow: number, s: number): number {
    const m = MASK[s];
    const t = a - b - borrow;
    const res = s === 4 ? t >>> 0 : t & m;
    let f = this.setSZP(res, s);
    if (borrow ? a <= b : a < b) f |= CF;
    if ((a ^ b) & (a ^ res) & SIGN[s]) f |= OF;
    if ((a ^ b ^ res) & 0x10) f |= AF;
    this.flags = (this.flags & ~ARITH) | f;
    return res;
  }

  logic(res: number, s: number): number {
    res = s === 4 ? res >>> 0 : res & MASK[s];
    this.flags = (this.flags & ~ARITH) | this.setSZP(res, s);
    return res;
  }

  alu(op: number, a: number, b: number, s: number): number {
    switch (op) {
      case 0:
        return this.add(a, b, 0, s);
      case 1:
        return this.logic(a | b, s);
      case 2:
        return this.add(a, b, this.flags & CF, s);
      case 3:
        return this.sub(a, b, this.flags & CF, s);
      case 4:
        return this.logic(a & b, s);
      case 5:
        return this.sub(a, b, 0, s);
      case 6:
        return this.logic(a ^ b, s);
      default:
        this.sub(a, b, 0, s);
        return a;
    }
  }

  incdec(a: number, dec: boolean, s: number): number {
    const m = MASK[s];
    const res = dec ? (a - 1) & m : (a + 1) & m;
    const r = s === 4 ? res >>> 0 : res;
    let f = (this.flags & CF) | this.setSZP(r, s);
    if (dec ? r === (SIGN[s] - 1) >>> 0 : r === SIGN[s]) f |= OF;
    if ((a ^ 1 ^ r) & 0x10) f |= AF;
    this.flags = (this.flags & ~ARITH) | f;
    return r;
  }

  /** Shifts and rotates, group 2. op is the ModRM reg field. */
  shift(op: number, v: number, count: number, s: number): number {
    const bits = BITS[s];
    const m = MASK[s];
    count &= 0x1f;
    if (op === 0 || op === 1) {
      // ROL / ROR: the count is reduced modulo the width, flags change for any non-zero count.
      if (!count) return v;
      const c = count % bits;
      let res = v;
      if (c) res = op === 0 ? ((v << c) | (v >>> (bits - c))) & m : ((v >>> c) | (v << (bits - c))) & m;
      res = s === 4 ? res >>> 0 : res;
      let f = this.flags & ~(CF | OF);
      const msb = (res >>> (bits - 1)) & 1;
      if (op === 0) {
        const cf = res & 1;
        f |= cf ? CF : 0;
        if (msb ^ cf) f |= OF;
      } else {
        f |= msb ? CF : 0;
        if (msb ^ ((res >>> (bits - 2)) & 1)) f |= OF;
      }
      this.flags = f;
      return res;
    }
    if (op === 2 || op === 3) {
      // RCL / RCR through the carry: modulo width + 1.
      const c = count % (bits + 1);
      if (!c) return v;
      const cfIn = this.flags & CF;
      let res: number;
      let cfOut: number;
      // Rotate the (bits + 1)-bit value {CF, v}.
      const w = BigInt(bits + 1);
      const full = (1n << w) - 1n;
      const val = BigInt(v) | (BigInt(cfIn) << BigInt(bits));
      const k = BigInt(c);
      const r2 = (op === 2 ? (val << k) | (val >> (w - k)) : (val >> k) | (val << (w - k))) & full;
      res = Number(r2 & BigInt(m));
      cfOut = Number((r2 >> BigInt(bits)) & 1n);
      res = s === 4 ? res >>> 0 : res;
      let f = this.flags & ~(CF | OF);
      if (cfOut) f |= CF;
      if (((v ^ res) >>> (bits - 1)) & 1) f |= OF;
      this.flags = f;
      return res;
    }
    if (!count) return v;
    let res: number;
    let src: number;
    if (op === 4 || op === 6) {
      // SHL / SAL. QEMU: CF is bit (width - 1) of the value shifted by count - 1, and OF is that bit
      // of (that value XOR the result), for every non-zero count.
      let srcTop: number;
      if (s === 4) {
        src = (v << (count - 1)) >>> 0;
        res = (v << count) >>> 0;
        srcTop = src >>> 31;
      } else {
        src = v * 2 ** (count - 1);
        res = (v * 2 ** count) % 2 ** bits;
        srcTop = Math.floor(src / 2 ** (bits - 1)) & 1;
      }
      let f = this.setSZP(res, s);
      if (srcTop) f |= CF;
      if (srcTop ^ ((res >>> (bits - 1)) & 1)) f |= OF;
      this.flags = (this.flags & ~ARITH) | f;
      return res;
    }
    if (op === 5) {
      src = v >>> (count - 1);
      res = (v >>> count) & m;
      if (count - 1 >= 32) src = 0;
      res = s === 4 ? res >>> 0 : res;
    } else {
      const sv = sext(v, s);
      src = sv >> Math.min(count - 1, 31);
      res = (sv >> Math.min(count, 31)) & m;
      res = s === 4 ? res >>> 0 : res;
    }
    let f = this.setSZP(res, s);
    if (src & 1) f |= CF;
    if (((src ^ res) >>> (bits - 1)) & 1) f |= OF;
    this.flags = (this.flags & ~ARITH) | f;
    return res;
  }

  push(v: number): void {
    const sp = (this.r[4] - 4) >>> 0;
    this.wr32(sp, v);
    this.r[4] = sp;
  }
  pop(): number {
    const v = this.rd32(this.r[4]);
    this.r[4] = (this.r[4] + 4) >>> 0;
    return v;
  }

  exception(detail: string): never {
    throw new UcError(UC_ERR_EXCEPTION, detail);
  }
}

// ---------------------------------------------------------------------------
// Decoder

type Fetch = (a: number) => number;
type Ea = (c: Uc) => number;

interface ModRM {
  mod: number;
  reg: number;
  rm: number;
  ea: Ea | null;
}

function unsupported(eip: number, bytes: number[]): never {
  const hex = bytes.map((b) => b.toString(16).padStart(2, "0")).join(" ");
  throw new UcError(UC_ERR_INSN_INVALID, `unimplemented instruction at 0x${eip.toString(16)}: ${hex}`);
}

function decodeAt(eip: number, fetch8: Fetch): Insn {
  let pos = eip;
  const seen: number[] = [];
  const u8 = () => {
    const b = fetch8(pos);
    pos = (pos + 1) >>> 0;
    seen.push(b);
    return b;
  };
  const u16 = () => u8() | (u8() << 8);
  const u32 = () => (u8() | (u8() << 8) | (u8() << 16) | (u8() << 24)) >>> 0;
  const s8 = () => (u8() << 24) >> 24;

  let opsize = 4;
  let rep = 0; // 0xf3 or 0xf2
  let op: number;
  for (;;) {
    op = u8();
    if (op === 0x66) opsize = 2;
    else if (op === 0xf3 || op === 0xf2) rep = op;
    else if (op === 0x26 || op === 0x2e || op === 0x36 || op === 0x3e) continue;
    else if (op === 0x64 || op === 0x65 || op === 0x67 || op === 0xf0) unsupported(eip, seen);
    else break;
    if (seen.length > 14) unsupported(eip, seen);
  }

  const modrm = (): ModRM => {
    const b = u8();
    const mod = b >> 6;
    const reg = (b >> 3) & 7;
    const rm = b & 7;
    if (mod === 3) return { mod, reg, rm, ea: null };
    let base = -1;
    let index = -1;
    let scale = 0;
    let disp = 0;
    if (rm === 4) {
      const sib = u8();
      scale = sib >> 6;
      index = (sib >> 3) & 7;
      base = sib & 7;
      if (index === 4) index = -1;
      if (base === 5 && mod === 0) {
        base = -1;
        disp = u32() | 0;
      }
    } else if (rm === 5 && mod === 0) {
      disp = u32() | 0;
    } else base = rm;
    if (mod === 1) disp = s8();
    else if (mod === 2) disp = u32() | 0;
    const mul = 1 << scale;
    let ea: Ea;
    if (base >= 0 && index >= 0) ea = (c) => (c.r[base] + c.r[index] * mul + disp) >>> 0;
    else if (base >= 0) ea = disp ? (c) => (c.r[base] + disp) >>> 0 : (c) => c.r[base];
    else if (index >= 0) ea = (c) => (c.r[index] * mul + disp) >>> 0;
    else {
      const k = disp >>> 0;
      ea = () => k;
    }
    return { mod, reg, rm, ea };
  };

  const imm = (s: number) => (s === 1 ? u8() : s === 2 ? u16() : u32());
  const simm8 = (s: number) => (s8() & MASK[s]) >>> 0;

  // Read and write an r/m operand.
  const rmGet = (m: ModRM, s: number) => {
    const ea = m.ea;
    const rm = m.rm;
    return ea ? (c: Uc) => c.rd(ea(c), s) : (c: Uc) => c.getr(rm, s);
  };
  // Read-modify-write: fn(c, old) returns the new value or undefined for no store.
  const rmw = (m: ModRM, s: number, fn: (c: Uc, v: number) => number | undefined): ((c: Uc) => void) => {
    const ea = m.ea;
    const rm = m.rm;
    if (ea) {
      return (c) => {
        const a = ea(c);
        const r = fn(c, c.rd(a, s));
        if (r !== undefined) c.wr(a, s, r);
      };
    }
    return (c) => {
      const r = fn(c, c.getr(rm, s));
      if (r !== undefined) c.setr(rm, s, r);
    };
  };

  let run: (c: Uc) => void;
  const done = (fn: (c: Uc) => void): Insn => ({ len: (pos - eip) >>> 0, run: fn });

  // ALU r/m,reg  reg,r/m  acc,imm  (00-3F, except prefixes and BCD)
  if (op < 0x40 && (op & 7) < 6) {
    const alu = op >> 3;
    const kind = op & 7;
    const s = kind & 1 ? opsize : 1;
    if (kind < 2) {
      const m = modrm();
      const reg = m.reg;
      run = rmw(m, s, (c, v) => {
        const r = c.alu(alu, v, c.getr(reg, s), s);
        return alu === 7 ? undefined : r;
      });
    } else if (kind < 4) {
      const m = modrm();
      const reg = m.reg;
      const get = rmGet(m, s);
      run = (c) => {
        const r = c.alu(alu, c.getr(reg, s), get(c), s);
        if (alu !== 7) c.setr(reg, s, r);
      };
    } else {
      const k = imm(s);
      run = (c) => {
        const r = c.alu(alu, c.getr(0, s), k, s);
        if (alu !== 7) c.setr(0, s, r);
      };
    }
    return done(run);
  }

  if (op >= 0x40 && op < 0x50) {
    const reg = op & 7;
    const dec = op >= 0x48;
    return done((c) => c.setr(reg, opsize, c.incdec(c.getr(reg, opsize), dec, opsize)));
  }
  if (op >= 0x50 && op < 0x58) {
    const reg = op & 7;
    if (opsize !== 4) unsupported(eip, seen);
    return done((c) => c.push(c.r[reg]));
  }
  if (op >= 0x58 && op < 0x60) {
    const reg = op & 7;
    if (opsize !== 4) unsupported(eip, seen);
    return done((c) => {
      const v = c.pop();
      c.r[reg] = v;
    });
  }
  if (op === 0x68 || op === 0x6a) {
    const k = op === 0x68 ? u32() : s8() >>> 0;
    return done((c) => c.push(k));
  }
  if (op === 0x69 || op === 0x6b) {
    const m = modrm();
    const get = rmGet(m, opsize);
    const k = op === 0x69 ? imm(opsize) : simm8(opsize);
    const reg = m.reg;
    return done((c) => c.setr(reg, opsize, imul2(c, get(c), k, opsize)));
  }
  if (op >= 0x70 && op < 0x80) {
    const d = s8();
    const target = (pos + d) >>> 0;
    const cc = op & 15;
    return done((c) => {
      if (c.cond(cc)) c.eip = target;
    });
  }
  if (op >= 0x80 && op <= 0x83) {
    const s = op & 1 ? opsize : 1;
    const m = modrm();
    const k = op === 0x83 ? simm8(s) : imm(s);
    const alu = m.reg;
    return done(
      rmw(m, s, (c, v) => {
        const r = c.alu(alu, v, k, s);
        return alu === 7 ? undefined : r;
      }),
    );
  }
  if (op === 0x84 || op === 0x85) {
    const s = op & 1 ? opsize : 1;
    const m = modrm();
    const get = rmGet(m, s);
    const reg = m.reg;
    return done((c) => {
      c.logic(get(c) & c.getr(reg, s), s);
    });
  }
  if (op === 0x86 || op === 0x87) {
    const s = op & 1 ? opsize : 1;
    const m = modrm();
    const reg = m.reg;
    return done(
      rmw(m, s, (c, v) => {
        const r = c.getr(reg, s);
        c.setr(reg, s, v);
        return r;
      }),
    );
  }
  if (op >= 0x88 && op <= 0x8b) {
    const s = op & 1 ? opsize : 1;
    const m = modrm();
    const reg = m.reg;
    if (op < 0x8a) {
      const ea = m.ea;
      const rm = m.rm;
      run = ea ? (c) => c.wr(ea(c), s, c.getr(reg, s)) : (c) => c.setr(rm, s, c.getr(reg, s));
    } else {
      const get = rmGet(m, s);
      run = (c) => c.setr(reg, s, get(c));
    }
    return done(run);
  }
  if (op === 0x8d) {
    const m = modrm();
    if (!m.ea) unsupported(eip, seen);
    const ea = m.ea;
    const reg = m.reg;
    return done((c) => c.setr(reg, opsize, ea(c)));
  }
  if (op === 0x8f) {
    const m = modrm();
    if (m.reg !== 0) unsupported(eip, seen);
    const ea = m.ea;
    const rm = m.rm;
    // The address uses ESP after the pop, as on hardware.
    return done((c) => {
      const v = c.pop();
      if (ea) c.wr32(ea(c), v);
      else c.r[rm] = v;
    });
  }
  if (op === 0x90) return done(() => {});
  if (op > 0x90 && op < 0x98) {
    const reg = op & 7;
    return done((c) => {
      const t = c.getr(reg, opsize);
      c.setr(reg, opsize, c.getr(0, opsize));
      c.setr(0, opsize, t);
    });
  }
  if (op === 0x98) {
    return done((c) => {
      if (opsize === 4) c.r[0] = ((c.r[0] << 16) >> 16) >>> 0;
      else c.setr(0, 2, ((c.r[0] << 24) >> 24) & 0xffff);
    });
  }
  if (op === 0x99) {
    return done((c) => {
      if (opsize === 4) c.r[2] = c.r[0] & 0x80000000 ? 0xffffffff : 0;
      else c.setr(2, 2, c.r[0] & 0x8000 ? 0xffff : 0);
    });
  }
  if (op === 0x9e)
    return done(
      (c) => (c.flags = (c.flags & ~(CF | PF | AF | ZF | SF)) | ((c.r[0] >>> 8) & 0xff & (CF | PF | AF | ZF | SF))),
    );
  if (op === 0x9f) return done((c) => c.setr(4, 1, (c.flags & 0xd5) | 2));
  if (op >= 0xa0 && op <= 0xa3) {
    const s = op & 1 ? opsize : 1;
    const a = u32();
    return done(op < 0xa2 ? (c) => c.setr(0, s, c.rd(a, s)) : (c) => c.wr(a, s, c.getr(0, s)));
  }
  if (op === 0xa8 || op === 0xa9) {
    const s = op & 1 ? opsize : 1;
    const k = imm(s);
    return done((c) => {
      c.logic(c.getr(0, s) & k, s);
    });
  }
  // String instructions: movs, cmps, stos, lods, scas. One iteration per step under rep.
  if ((op >= 0xa4 && op <= 0xa7) || (op >= 0xaa && op <= 0xaf)) {
    const s = op & 1 ? opsize : 1;
    const kind = op & 0xfe;
    const start = eip;
    const body = (c: Uc) => {
      const d = c.flags & DF ? -s : s;
      switch (kind) {
        case 0xa4:
          c.wr(c.r[7], s, c.rd(c.r[6], s));
          c.r[6] = (c.r[6] + d) >>> 0;
          c.r[7] = (c.r[7] + d) >>> 0;
          break;
        case 0xa6:
          c.sub(c.rd(c.r[6], s), c.rd(c.r[7], s), 0, s);
          c.r[6] = (c.r[6] + d) >>> 0;
          c.r[7] = (c.r[7] + d) >>> 0;
          break;
        case 0xaa:
          c.wr(c.r[7], s, c.getr(0, s));
          c.r[7] = (c.r[7] + d) >>> 0;
          break;
        case 0xac:
          c.setr(0, s, c.rd(c.r[6], s));
          c.r[6] = (c.r[6] + d) >>> 0;
          break;
        default:
          c.sub(c.getr(0, s), c.rd(c.r[7], s), 0, s);
          c.r[7] = (c.r[7] + d) >>> 0;
      }
    };
    if (!rep) return done(body);
    const compares = kind === 0xa6 || kind === 0xae;
    return done((c) => {
      if (c.r[1] === 0) return;
      body(c);
      c.r[1] = (c.r[1] - 1) >>> 0;
      if (c.r[1] === 0) return;
      if (compares && (rep === 0xf3 ? !(c.flags & ZF) : !!(c.flags & ZF))) return;
      c.eip = start;
    });
  }
  if (op >= 0xb0 && op < 0xb8) {
    const reg = op & 7;
    const k = u8();
    return done((c) => c.setr(reg, 1, k));
  }
  if (op >= 0xb8 && op < 0xc0) {
    const reg = op & 7;
    const k = imm(opsize);
    return done((c) => c.setr(reg, opsize, k));
  }
  if (op === 0xc0 || op === 0xc1 || (op >= 0xd0 && op <= 0xd3)) {
    const s = op & 1 ? opsize : 1;
    const m = modrm();
    const sh = m.reg;
    if (op === 0xc0 || op === 0xc1) {
      const k = u8();
      return done(rmw(m, s, (c, v) => c.shift(sh, v, k, s)));
    }
    if (op <= 0xd1) return done(rmw(m, s, (c, v) => c.shift(sh, v, 1, s)));
    return done(rmw(m, s, (c, v) => c.shift(sh, v, c.r[1] & 0xff, s)));
  }
  if (op === 0xc2 || op === 0xc3) {
    const n = op === 0xc2 ? u16() : 0;
    return done((c) => {
      c.eip = c.pop();
      c.r[4] = (c.r[4] + n) >>> 0;
    });
  }
  if (op === 0xc6 || op === 0xc7) {
    const s = op & 1 ? opsize : 1;
    const m = modrm();
    if (m.reg !== 0) unsupported(eip, seen);
    const k = imm(s);
    const ea = m.ea;
    const rm = m.rm;
    return done(ea ? (c) => c.wr(ea(c), s, k) : (c) => c.setr(rm, s, k));
  }
  if (op === 0xc9) {
    return done((c) => {
      c.r[4] = c.r[5];
      c.r[5] = c.pop();
    });
  }
  if (op === 0xcc) {
    return done((c) => c.exception(`int3 at 0x${eip.toString(16)}`));
  }
  if (op === 0xe8) {
    const d = u32();
    const target = (pos + d) >>> 0;
    const ret = pos;
    return done((c) => {
      c.push(ret);
      c.eip = target;
    });
  }
  if (op === 0xe9 || op === 0xeb) {
    const d = op === 0xe9 ? u32() | 0 : s8();
    const target = (pos + d) >>> 0;
    return done((c) => {
      c.eip = target;
    });
  }
  if (op === 0xe2) {
    const d = s8();
    const target = (pos + d) >>> 0;
    return done((c) => {
      c.r[1] = (c.r[1] - 1) >>> 0;
      if (c.r[1]) c.eip = target;
    });
  }
  if (op === 0xe3) {
    const d = s8();
    const target = (pos + d) >>> 0;
    return done((c) => {
      if (c.r[1] === 0) c.eip = target;
    });
  }
  if (op === 0xf5) return done((c) => (c.flags ^= CF));
  if (op === 0xf8) return done((c) => (c.flags &= ~CF));
  if (op === 0xf9) return done((c) => (c.flags |= CF));
  if (op === 0xfc) return done((c) => (c.flags &= ~DF));
  if (op === 0xfd) return done((c) => (c.flags |= DF));
  if (op === 0xf6 || op === 0xf7) {
    const s = op & 1 ? opsize : 1;
    const m = modrm();
    const get = rmGet(m, s);
    switch (m.reg) {
      case 0:
      case 1: {
        const k = imm(s);
        return done((c) => {
          c.logic(get(c) & k, s);
        });
      }
      case 2:
        return done(rmw(m, s, (_c, v) => (~v & MASK[s]) >>> 0));
      case 3:
        return done(rmw(m, s, (c, v) => c.sub(0, v, 0, s)));
      case 4:
        return done((c) => mul1(c, get(c), s, false));
      case 5:
        return done((c) => mul1(c, get(c), s, true));
      case 6:
        return done((c) => div1(c, get(c), s, false));
      default:
        return done((c) => div1(c, get(c), s, true));
    }
  }
  if (op === 0xfe || op === 0xff) {
    const s = op & 1 ? opsize : 1;
    const m = modrm();
    const r = m.reg;
    if (r === 0 || r === 1) return done(rmw(m, s, (c, v) => c.incdec(v, r === 1, s)));
    if (op === 0xff) {
      const get = rmGet(m, 4);
      const ret = pos;
      if (r === 2) {
        return done((c) => {
          const t = get(c);
          c.push(ret);
          c.eip = t;
        });
      }
      if (r === 4) return done((c) => (c.eip = get(c)));
      if (r === 6) return done((c) => c.push(get(c)));
    }
    unsupported(eip, seen);
  }
  if (op === 0x0f) {
    const op2 = u8();
    if (op2 >= 0x80 && op2 < 0x90) {
      const d = u32() | 0;
      const target = (pos + d) >>> 0;
      const cc = op2 & 15;
      return done((c) => {
        if (c.cond(cc)) c.eip = target;
      });
    }
    if (op2 >= 0x90 && op2 < 0xa0) {
      const m = modrm();
      const cc = op2 & 15;
      const ea = m.ea;
      const rm = m.rm;
      return done(ea ? (c) => c.wr8(ea(c), c.cond(cc) ? 1 : 0) : (c) => c.setr(rm, 1, c.cond(cc) ? 1 : 0));
    }
    if (op2 >= 0x40 && op2 < 0x50) {
      const m = modrm();
      const cc = op2 & 15;
      const get = rmGet(m, opsize);
      const reg = m.reg;
      // The source is read even when the condition is false, as on hardware.
      return done((c) => {
        const v = get(c);
        if (c.cond(cc)) c.setr(reg, opsize, v);
      });
    }
    if (op2 === 0xb6 || op2 === 0xb7 || op2 === 0xbe || op2 === 0xbf) {
      const src = op2 & 1 ? 2 : 1;
      const m = modrm();
      const get = rmGet(m, src);
      const reg = m.reg;
      const signed = op2 >= 0xbe;
      return done((c) => {
        const v = get(c);
        c.setr(reg, opsize, (signed ? sext(v, src) : v) & MASK[opsize]);
      });
    }
    if (op2 === 0xaf) {
      const m = modrm();
      const get = rmGet(m, opsize);
      const reg = m.reg;
      return done((c) => c.setr(reg, opsize, imul2(c, c.getr(reg, opsize), get(c), opsize)));
    }
    if (op2 === 0xbc || op2 === 0xbd) {
      const m = modrm();
      const get = rmGet(m, opsize);
      const reg = m.reg;
      const reverse = op2 === 0xbd;
      return done((c) => {
        const v = get(c);
        // QEMU: flags as a logic result of the source; the destination keeps its value for zero.
        c.logic(v, opsize);
        if (v === 0) return;
        let i: number;
        if (reverse) i = 31 - Math.clz32(v);
        else i = 31 - Math.clz32(v & -v);
        c.setr(reg, opsize, i);
      });
    }
    if (op2 >= 0xc8 && op2 < 0xd0) {
      const reg = op2 & 7;
      return done((c) => {
        const v = c.r[reg];
        c.r[reg] = ((v >>> 24) | ((v >>> 8) & 0xff00) | ((v << 8) & 0xff0000) | (v << 24)) >>> 0;
      });
    }
    unsupported(eip, seen);
  }
  unsupported(eip, seen);
}

function mul1(c: Uc, v: number, s: number, signed: boolean): void {
  // QEMU flags: CF = OF = upper half significant; ZF, SF and PF from the low half; AF clear.
  let lo: number;
  let hi: number;
  let over: boolean;
  if (s === 1) {
    const a = signed ? sext(c.r[0] & 0xff, 1) : c.r[0] & 0xff;
    const p = a * (signed ? sext(v, 1) : v);
    c.setr(0, 2, p & 0xffff);
    lo = p & 0xff;
    hi = (p >> 8) & 0xff;
    over = signed ? p !== sext(p & 0xff, 1) : hi !== 0;
  } else if (s === 2) {
    const a = signed ? sext(c.r[0] & 0xffff, 2) : c.r[0] & 0xffff;
    const p = a * (signed ? sext(v, 2) : v);
    lo = p & 0xffff;
    hi = (p >> 16) & 0xffff;
    c.setr(0, 2, lo);
    c.setr(2, 2, hi);
    over = signed ? p !== sext(lo, 2) : hi !== 0;
  } else {
    const a = signed ? BigInt(c.r[0] | 0) : BigInt(c.r[0]);
    const b = signed ? BigInt(v | 0) : BigInt(v >>> 0);
    const p = BigInt.asUintN(64, a * b);
    lo = Number(p & 0xffffffffn);
    hi = Number(p >> 32n);
    c.r[0] = lo;
    c.r[2] = hi;
    over = signed ? BigInt.asIntN(64, p) !== BigInt(lo | 0) : hi !== 0;
  }
  let f = PARITY[lo & 0xff];
  if ((lo & MASK[s]) === 0) f |= ZF;
  if (lo & SIGN[s]) f |= SF;
  if (over) f |= CF | OF;
  c.flags = (c.flags & ~ARITH) | f;
}

function imul2(c: Uc, a: number, b: number, s: number): number {
  let res: number;
  let over: boolean;
  if (s === 4) {
    const p = BigInt(a | 0) * BigInt(b | 0);
    res = Number(BigInt.asUintN(32, p));
    over = p !== BigInt(res | 0);
  } else {
    const p = sext(a, 2) * sext(b, 2);
    res = p & 0xffff;
    over = p !== sext(res, 2);
  }
  let f = PARITY[res & 0xff];
  if ((res & MASK[s]) === 0) f |= ZF;
  if (res & SIGN[s]) f |= SF;
  if (over) f |= CF | OF;
  c.flags = (c.flags & ~ARITH) | f;
  return res;
}

function div1(c: Uc, v: number, s: number, signed: boolean): void {
  // Flags are left unchanged, as QEMU does. A zero divisor or an overflowing quotient is #DE.
  if (v === 0) c.exception("divide error");
  if (s === 4) {
    const n = (BigInt(c.r[2]) << 32n) | BigInt(c.r[0]);
    let q: bigint;
    let r: bigint;
    if (signed) {
      const sn = BigInt.asIntN(64, n);
      const d = BigInt(v | 0);
      q = sn / d;
      r = sn % d;
      if (q > 0x7fffffffn || q < -0x80000000n) c.exception("divide error");
    } else {
      const d = BigInt(v >>> 0);
      q = n / d;
      r = n % d;
      if (q > 0xffffffffn) c.exception("divide error");
    }
    c.r[0] = Number(BigInt.asUintN(32, q));
    c.r[2] = Number(BigInt.asUintN(32, r));
    return;
  }
  let n: number;
  if (s === 1) n = c.r[0] & 0xffff;
  else n = (((c.r[2] & 0xffff) << 16) | (c.r[0] & 0xffff)) >>> 0;
  let q: number;
  let r: number;
  if (signed) {
    const sn = s === 1 ? sext(n, 2) : n | 0;
    const d = sext(v, s);
    q = Math.trunc(sn / d);
    r = sn - q * d;
    if (q > SIGN[s] - 1 || q < -SIGN[s]) c.exception("divide error");
  } else {
    q = Math.floor(n / v);
    r = n % v;
    if (q > MASK[s]) c.exception("divide error");
  }
  if (s === 1) c.setr(0, 2, ((r & 0xff) << 8) | (q & 0xff));
  else {
    c.setr(0, 2, q & 0xffff);
    c.setr(2, 2, r & 0xffff);
  }
}
