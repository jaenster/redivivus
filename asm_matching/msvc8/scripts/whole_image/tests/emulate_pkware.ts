// Compare only the original and rebuilt PKWARE routines in isolated x86 emulators.
// Neither Game.exe is launched. Both sides use synthetic streams and script callbacks.

import {
  ArgumentParser,
  Path,
  ValueError,
  bytesEq,
  dumps,
  eq,
  format,
  loads,
  print,
  runMain,
  sha256hex,
  struct,
  Struct,
} from "../std.ts";
import * as uc from "./x86.ts";
import { GOLD, ROOT, image_sections, text_section } from "./verify.ts";

const x86 = uc.x86_const;

// The x86 image uses identical RVAs and raw file offsets in .text and .data.
// No PE loader, game entry point, import table, or system calls are needed.
export const CODE = 0x6b01b0;
export const CODE_END = 0x6b1344;
export const TABLES = 0x74b618;
export const TABLE_END = 0x74be60;
export const IMAGE = 0x400000;
export const CMP_BYTES = 0x8dd8;
export const WORK = 0x1000000;
export const STK = 0x1100000;
export const PARAMS = 0x1200000;
export const READ = 0x1300000;
export const WRITE = READ + 0x10;
export const DONE = READ + 0x20;
export const IMPLODE = 0x6b0870;
export const EXPLODE = 0x6b01b0;
export const SP = STK + 0xf000;
export const CALLEE_SAVE = [x86.UC_X86_REG_EBX, x86.UC_X86_REG_ESI, x86.UC_X86_REG_EDI, x86.UC_X86_REG_EBP];
export const SENTINELS = [0x120dff66, 0x859cab20, 0x11223344, 0xff01021a];

export type Call = ["R", number, number] | ["W", number];

export interface CallOptions {
  mode?: number;
  window?: number;
  chunk?: number;
}

export class Codec {
  m: uc.Uc;
  chunk = 4096;
  input: Uint8Array = Buffer.alloc(0);
  index = 0;
  output: number[] = [];
  calls: Call[] = [];
  extent = 0;

  constructor(data: Uint8Array) {
    const m = (this.m = new uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_32));
    m.mem_map(CODE & ~0xfff, 0x2000, uc.UC_PROT_READ | uc.UC_PROT_EXEC);
    m.mem_write(CODE, data.subarray(CODE - IMAGE, CODE_END - IMAGE));
    m.mem_map(TABLES & ~0xfff, 0x1000, uc.UC_PROT_READ);
    m.mem_write(TABLES, data.subarray(TABLES - IMAGE, TABLE_END - IMAGE));
    for (const [base, n] of [
      [WORK, 0x9000],
      [STK, 0x10000],
      [PARAMS, 0x1000],
    ]) {
      m.mem_map(base, n, uc.UC_PROT_READ | uc.UC_PROT_WRITE);
    }
    // These addresses trap to the script. No guest code implements I/O.
    m.mem_map(READ, 0x1000, uc.UC_PROT_READ | uc.UC_PROT_EXEC);
    m.hook_add(uc.UC_HOOK_CODE, (vm, pc, size, unused) => this.callback(vm, pc, size, unused), null, READ, WRITE);
  }

  callback(m: uc.Uc, pc: number, _size: number, _unused: unknown): void {
    const sp = m.reg_read(x86.UC_X86_REG_ESP);
    const [addr, p, n, state] = struct.unpack("<4I", m.mem_read(sp, 16));
    const size = struct.unpack("<I", m.mem_read(n, 4))[0];
    if (state !== PARAMS || (pc !== READ && pc !== WRITE) || !(CODE <= addr && addr < CODE_END)) {
      throw new ValueError("Unexpected callback site or parameter");
    }
    if (!(WORK <= p && p <= p + size && p + size <= WORK + this.extent) || this.calls.length > 5000) {
      throw new ValueError(`Unexpected buffer ${format(p - WORK, "#x")} (${size})`);
    }
    let ret: number;
    if (pc === READ) {
      const src = this.input.subarray(this.index, this.index + Math.min(size, this.chunk));
      if (src.length) m.mem_write(p, src);
      this.index += src.length;
      ret = src.length;
      this.calls.push(["R", size, ret]);
    } else {
      for (const x of m.mem_read(p, size)) this.output.push(x);
      this.calls.push(["W", size]);
      ret = 0;
    }
    m.reg_write(x86.UC_X86_REG_EAX, ret);
    m.reg_write(x86.UC_X86_REG_ESP, sp + 4);
    m.reg_write(x86.UC_X86_REG_EIP, addr);
  }

  invoke(entry: number, ...arguments_: number[]): number {
    const m = this.m;
    const args = [DONE, ...arguments_];
    m.mem_write(SP, struct.pack(`<${args.length}I`, ...args));
    m.reg_write(x86.UC_X86_REG_ESP, SP);
    CALLEE_SAVE.forEach((reg, i) => m.reg_write(reg, SENTINELS[i]));
    for (const reg of [x86.UC_X86_REG_EAX, x86.UC_X86_REG_ECX, x86.UC_X86_REG_EDX]) m.reg_write(reg, 0xa5a5a5a5);
    m.reg_write(x86.UC_X86_REG_EFLAGS, 2);
    m.emu_start(entry, DONE, 5000000);
    if (m.reg_read(x86.UC_X86_REG_EIP) !== DONE || m.reg_read(x86.UC_X86_REG_ESP) !== SP + 4) {
      throw new ValueError("Unexpected return or timeout");
    }
    if (
      !eq(
        CALLEE_SAVE.map((r) => m.reg_read(r)),
        SENTINELS,
      )
    ) {
      throw new ValueError("Callee-saved registers changed");
    }
    return m.reg_read(x86.UC_X86_REG_EAX);
  }

  call(encode: boolean, buf: Uint8Array, mode = 0, window = 4096, chunk = 4096): [number, Buffer, number, Call[]] {
    const m = this.m;
    this.chunk = chunk;
    this.input = buf;
    this.index = 0;
    this.output = [];
    this.calls = [];
    this.extent = encode ? CMP_BYTES : 0x3134; // TCmpStruct or TDcmpStruct
    m.mem_write(WORK, Buffer.concat([Buffer.alloc(this.extent), Buffer.alloc(16, 0xab)]));
    m.mem_write(PARAMS + 8, struct.pack("<II", mode, window));
    const args = [READ, WRITE, WORK, PARAMS];
    if (encode) args.push(PARAMS + 8, PARAMS + 12);
    const status = this.invoke(encode ? IMPLODE : EXPLODE, ...args);
    if (!bytesEq(m.mem_read(WORK + this.extent, 16), Buffer.alloc(16, 0xab))) {
      throw new ValueError("Write outside work buffer");
    }
    return [status, Buffer.from(this.output), this.index, this.calls];
  }
}

// TCmpStruct fields. A search gets a sorted dictionary and a 516-byte lookahead.
export const WBUF = WORK + 0x27cc;
export const FIND_REP = 0x6b0d90;
export const SORT_BUFFER = 0x6b1290;
export const MAX_LEN = 516;

export function* dictionary_cases(): Generator<[number, Buffer]> {
  // Records are given as (distance to the text being encoded, length).
  // Two hash-colliding characters test the first-byte rejection.
  const word = Buffer.alloc(MAX_LEN);
  const unit = Buffer.from("ABCABCABD", "latin1");
  for (let i = 0; i < MAX_LEN; i++) word[i] = unit[i % unit.length];
  for (const size of [1024, 2048, 4096]) {
    const pos = size + 516;

    const sample = (rows: [number, number][], collision = false): [number, Buffer] => {
      const src = Buffer.alloc(pos + MAX_LEN, 23);
      word.copy(src, pos);
      for (const [distance, length] of rows) word.copy(src, pos - distance, 0, length);
      if (collision) {
        src[pos - 30] = word[0] + 5;
        src[pos - 29] = word[1] - 4;
      }
      return [size, src];
    };

    yield sample([]);
    yield sample([], true);
    yield sample([[size, 64]]); // one position too old
    yield sample([[size - 1, 64]], true);
    for (const n of [2, 3, 7, 8, 9, 10, 11, 12, 15, 63, 64, 127, 128, 255, 256, 257, 511, 515, 516]) {
      yield sample([[600, n]], true);
      if (size > 1024) {
        yield sample([
          [1250, n],
          [600, n],
        ]);
        if (n < MAX_LEN) {
          yield sample([
            [1250, n],
            [600, n + 1],
          ]);
        } else {
          yield sample(
            [
              [1250, n - 1],
              [600, n],
            ],
            true,
          );
        }
        yield sample([
          [1250, n],
          [600, n - 1],
        ]);
      }
    }
    // Candidates can overlap the incoming text.
    for (const period of [1, 2, 3, 9, 254, 255, 256, 257, 514]) {
      const src = Buffer.alloc(pos + MAX_LEN);
      for (let i = 0; i < src.length; i++) src[i] = i % period & 255;
      yield [size, src];
    }
  }
}

/** Slow search in dictionary order, independently of hashing or failure links. */
export function longest_match(size: number, src: Uint8Array): [number, number] {
  const pos = src.length - MAX_LEN;
  let length = 0;
  let distance = 0;
  for (let p = pos - size + 1; p < pos - 1; p++) {
    if (src[p] !== src[pos] || src[p + 1] !== src[pos + 1]) continue;
    let n = 2;
    while (n < MAX_LEN && src[p + n] === src[pos + n]) n++;
    if (n >= length) {
      length = n;
      distance = pos - p - 1;
      if (n === MAX_LEN) break;
    }
  }
  return [length, distance];
}

export function find(codec: Codec, size: number, src: Uint8Array): [[number, number], Buffer] {
  const m = codec.m;
  const pos = src.length - MAX_LEN;
  m.mem_write(WORK, Buffer.alloc(CMP_BYTES));
  m.mem_write(WORK + 0x18, struct.pack("<I", size));
  m.mem_write(WBUF, src);
  codec.invoke(SORT_BUFFER, WORK, WBUF, WBUF + pos + 1);
  const length = codec.invoke(FIND_REP, WORK, WBUF + pos);
  const distance = struct.unpack("<I", m.mem_read(WORK, 4))[0];
  return [[length, distance], m.mem_read(WORK, CMP_BYTES)];
}

export function dictionary_test(left: Codec, right: Codec): number {
  let count = 0;
  for (const [size, src] of dictionary_cases()) {
    const expected = longest_match(size, src);
    const [first, state] = find(left, size, src);
    const [second, other] = find(right, size, src);
    if (!eq(first, expected) || !eq(second, expected)) {
      const t = (x: number[]) => `(${x.join(", ")})`;
      throw new ValueError(
        `Dictionary case ${count}, ${size}: reference ${t(first)}, rebuilt ${t(second)}, search ${t(expected)}`,
      );
    }
    if (!bytesEq(state, other)) throw new ValueError(`Dictionary state differs in case ${count}`);
    count += 1;
  }
  return count;
}

export function patterns(): Buffer[] {
  // Same stream generator as the native roundtrip.cpp fixture.
  const text = Buffer.from("Over the winter hills and all along the coast,\r\n", "latin1");
  const noise = Buffer.alloc(65536);
  let seed = 127;
  for (let i = 0; i < 65536; i++) {
    seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
    noise[i] = seed >>> 24;
  }
  const history = Buffer.alloc(65536);
  noise.copy(history, 0, 0, 1024);
  for (let i = 1024; i < 65536; i++) history[i] = i % 113 === 0 ? noise[i] : history[i - 1024];
  const counting = Buffer.alloc(65536);
  for (let i = 0; i < 65536; i++) counting[i] = i & 255;
  const repeated = Buffer.alloc(65536);
  for (let i = 0; i < 65536; i++) repeated[i] = text[i % text.length];
  const mixed = Buffer.alloc(65536);
  for (let i = 0; i < 65536; i++) mixed[i] = (Math.floor(i / 37) ^ (i >> 8)) & 255;
  return [counting, noise, repeated, Buffer.alloc(65536), history, mixed];
}

export const SIZES = [
  1, 2, 3, 4, 7, 8, 9, 15, 16, 63, 64, 127, 255, 256, 257, 512, 515, 516, 517, 1023, 1024, 1025, 1535, 1536, 2047, 2048,
  2049, 3071, 3072, 4095, 4096, 4097, 4608, 8191, 8192, 8193, 16384, 32769, 65535,
];
export const META = new Struct("<9I");

export interface Totals {
  encode: number;
  decode: number;
  callback_events: number;
  work_bytes: number;
  dictionary_searches?: number;
  round_trips?: number;
  header_checks?: number;
  native_log_bytes?: number;
  native_log_sha256?: string;
}

export function compare_streams(original: Uint8Array, linked: Uint8Array): [Totals, Buffer] {
  const left = new Codec(original);
  const right = new Codec(linked);
  let count = 0;
  const streams: Buffer[] = [];
  const totals: Totals = { encode: 0, decode: 0, callback_events: 0, work_bytes: 0 };

  const exercise = (
    label: string,
    encode: boolean,
    data: Uint8Array,
    status = 0,
    kwargs: CallOptions = {},
  ): [Buffer, number, Call[]] => {
    const first = left.call(encode, data, kwargs.mode, kwargs.window, kwargs.chunk);
    const second = right.call(encode, data, kwargs.mode, kwargs.window, kwargs.chunk);
    const fields = ["status", "output", "input consumed", "callback sequence"];
    for (let i = 0; i < 4; i++) {
      if (!eq(first[i], second[i])) throw new ValueError(`${label}: ${fields[i]} differs`);
    }
    if (first[0] !== status) throw new ValueError(`${label}: unexpected status ${first[0]}`);
    const x = left.m.mem_read(WORK, left.extent);
    const y = right.m.mem_read(WORK, right.extent);
    if (!bytesEq(x, y)) {
      let off = 0;
      while (x[off] === y[off]) off++;
      throw new ValueError(`${label}: work buffer differs at +${format(off, "#x")}`);
    }
    if (encode) totals.encode += 1;
    else totals.decode += 1;
    totals.work_bytes += x.length;
    totals.callback_events += first[3].length;
    return [first[1], first[2], first[3]];
  };

  const configs: [number, number][] = [];
  for (const mode of [0, 1]) for (const window of [1024, 2048, 4096]) configs.push([mode, window]);
  for (const [mode, window] of configs) {
    const [buf, used, calls] = exercise(`empty ${mode} ${window}`, true, Buffer.alloc(0), 0, { mode, window });
    if (buf.length !== 4 || used || calls.length !== 2) throw new ValueError("Empty stream handling");
    streams.push(buf);
  }
  exercise("dictionary", true, Buffer.alloc(0), 1, { window: 512 });
  exercise("mode", true, Buffer.alloc(0), 2, { mode: 2 });
  const header = Buffer.from([0x00, 0x04, 0x00, 0x00]);
  for (let n = 0; n < 5; n++) exercise(`header ${n}`, false, header.subarray(0, n), 3);
  for (const [head, error] of [
    ["0003", 1],
    ["0107", 1],
    ["0204", 2],
    ["ff06", 2],
  ] as [string, number][]) {
    exercise(`header ${head}`, false, Buffer.concat([Buffer.from(head, "hex"), Buffer.alloc(3)]), error);
  }
  patterns().forEach((pattern, idx) => {
    print(`Comparing pattern ${idx + 1}/6`);
    for (const [mode, window] of configs) {
      SIZES.forEach((n, i) => {
        const desc = `pattern ${idx}, mode ${mode}, window ${window}, length ${n}`;
        const blob = pattern.subarray(0, n);
        const chunk = i % 2 ? 71 : 4096;
        const [enc, used, wr] = exercise("encode " + desc, true, blob, 0, { mode, window, chunk });
        const [dec, , rd] = exercise("decode " + desc, false, enc, 0, { chunk });
        if (!bytesEq(dec, blob) || used !== n) throw new ValueError("Round trip failed: " + desc);
        const counts: number[] = [];
        for (const calls of [wr, rd]) for (const k of ["R", "W"]) counts.push(calls.filter((c) => c[0] === k).length);
        streams.push(META.pack(idx, mode, window, n, enc.length, ...counts));
        streams.push(enc);
        count += 1;
      });
    }
  });
  print("Checking dictionary search against an exhaustive scan");
  totals.dictionary_searches = dictionary_test(left, right);
  totals.round_trips = count;
  totals.header_checks = 17;
  const all = Buffer.concat(streams);
  totals.native_log_bytes = all.length;
  totals.native_log_sha256 = sha256hex(all);
  return [totals, all];
}

function main(): void {
  const parser = new ArgumentParser(
    "Compare only the original and rebuilt PKWARE routines in isolated x86 emulators.\n" +
      "Neither Game.exe is launched. Both sides use synthetic streams and script callbacks.",
  );
  parser.add_argument("--out", { type: Path, default: ROOT.join("build-exe/whole-image") });
  parser.add_argument("--original", { type: Path, default: ROOT.join("reference/Game.exe") });
  parser.add_argument("--archive", { action: "store_true", help: "Check the with-archive build" });
  parser.add_argument("--historical", { action: "store_true", help: "Check the complete historical link" });
  const opts = parser.parse_args();
  if (opts.historical && opts.archive) parser.error("--historical already includes the archive");
  const original = (opts.original as Path).read_bytes();
  let path = (opts.out as Path).join(opts.archive ? "with-archive/packaged" : "packaged");
  if (opts.historical) path = (opts.out as Path).join("historical/packaged");
  const linked = path.join("Game.exe").read_bytes();
  if (sha256hex(original) !== GOLD) throw new ValueError("Incorrect reference");
  if (!eq(image_sections(original), image_sections(linked)) || !eq(text_section(linked), text_section(original))) {
    throw new ValueError("The experiment requires the original section ranges");
  }
  const stats = loads(path.join("comparison.json").read_text("utf-8"));
  if (sha256hex(linked) !== stats["linked_sha256"]) {
    throw new ValueError("Linked file does not match its comparison report");
  }
  const expected = (opts.out as Path).join("tests/layout/streams.bin").read_bytes();
  if (!bytesEq(expected, (opts.out as Path).join("tests/oracle/streams.bin").read_bytes())) {
    throw new ValueError("Native console logs disagree");
  }
  const [totals, streams] = compare_streams(original, linked);
  if (!bytesEq(streams, expected)) {
    let first = Math.min(streams.length, expected.length);
    for (let i = 0; i < first; i++) {
      if (streams[i] !== expected[i]) {
        first = i;
        break;
      }
    }
    throw new ValueError(`Emulated and native logs differ at byte ${first}`);
  }
  const report = {
    original_sha256: GOLD,
    linked_sha256: stats["linked_sha256"],
    emulator: uc.NAME,
    checked: ["status", "output", "bytes consumed", "callback order and byte counts", "complete final work buffer"],
    ...totals,
  };
  path.join("compression.json").write_text(dumps(report, { indent: 2 }) + "\n", "utf-8");
  print(`${format(totals.round_trips, ",")} round trips and ${totals.header_checks} header cases agreed`);
  print(
    `${format(totals.callback_events, ",")} callback events and ${format(totals.work_bytes, ",")} work bytes agreed`,
  );
  print(`${totals.dictionary_searches} dictionary searches agreed with the exhaustive scan`);
  print(`${format(streams.length, ",")} bytes also agree with both VC8 console logs`);
  print(totals.native_log_sha256);
}

runMain(import.meta.url, main);
