// Isolate two address-dependent branches in the already linked images.
//
// Use synthetic inputs and optionally the monster records in the installed patch.
// Stop before the surrounding code can draw or call another routine.

import {
  ArgumentParser,
  DictReader,
  Path,
  PyDict,
  ValueError,
  bytesEq,
  dumps,
  eq,
  format,
  int,
  loads,
  print,
  product,
  runMain,
  sha256hex,
  sorted,
  struct,
  sum,
  u32,
} from "../std.ts";
import * as compare from "../compare.ts";
import * as uc from "./x86.ts";
import { records, tables, type Monster } from "./installed_tables.ts";

const x86 = uc.x86_const;

export const SELECT = 0x466de0;
export const DRAW = 0x4685c0;
export const STACK = 0x1000000;
export const STATS = STACK + 0x1000;
export const FLAGS = STACK + 0x2000;

type Pair = [number, number];

export class Branch {
  start: number;
  end: number;
  refs: number[];
  vm: uc.Uc;

  constructor(image: any, sites: Set<number>, va: number, offset: number, stop: number, operands: number[]) {
    const pe = image;
    const address = va + offset;
    this.start = address;
    this.end = va + stop;
    const rva = address - 0x400000;
    const code: Buffer = pe.get_data(rva, stop - offset);
    // Operands must be actual HIGHLOW entries in this block. Resolve
    // the values from the file being tested, including its own addends.
    const inside = new Set<number>();
    for (const site of sites) if (rva <= site && site < rva + code.length) inside.add(site - rva);
    if (!eq(inside, new Set(operands))) {
      throw new ValueError(`Different instruction layout at ${format(address, "08x")}`);
    }
    this.refs = operands.map((off) => struct.unpack_from("<I", code, off)[0]);
    const m = (this.vm = new uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_32));
    m.mem_map(
      u32(address & ~4095),
      u32((this.end + 4095) & ~4095) - u32(address & ~4095),
      uc.UC_PROT_EXEC | uc.UC_PROT_READ,
    );
    m.mem_write(address, code);
    m.mem_map(STACK, 0x3000, uc.UC_PROT_READ | uc.UC_PROT_WRITE);
    for (const page of sorted(new Set(this.refs.map((v) => u32(v & ~4095))))) {
      m.mem_map(page, 4096, uc.UC_PROT_READ | uc.UC_PROT_WRITE);
    }
  }

  run(): void {
    this.vm.reg_write(x86.UC_X86_REG_ESP, STACK + 0xff0);
    this.vm.emu_start(this.start, this.end, 0, 32);
    if (this.vm.reg_read(x86.UC_X86_REG_EIP) !== this.end) throw new ValueError("Branch did not reach its join");
  }

  put(p: number, v: number): void {
    this.vm.mem_write(p, struct.pack("<i", v));
  }

  get(p: number): number {
    return struct.unpack("<i", this.vm.mem_read(p, 4))[0];
  }
}

export interface Results {
  selection: [number[], Pair][];
  cursor: [number[], Pair][];
  installed: Pair[];
}

export function controls(data: Uint8Array, addresses: Map<number, number>, monsters: Monster[] = []): Results {
  const pe = compare.read_pe(data);
  const sites = compare.relocations(pe);
  const at = (va: number) => (addresses.has(va) ? addresses.get(va)! : va);

  const getter = (va: number): number => {
    const r = at(va) - 0x400000;
    const code: Buffer = pe.get_data(r, 6);
    if (code[0] !== 0xa1 || code[5] !== 0xc3 || !sites.has(r + 1)) {
      throw new ValueError(`Review the getter at ${format(va, "08x")}`);
    }
    return struct.unpack_from("<I", code, 1)[0];
  };

  const selection = new Branch(pe, sites, at(SELECT), 0x1c9, 0x1f6, [2, 19, 35, 41]);
  const mouse = new Branch(pe, sites, at(DRAW), 0xe0, 0x125, [1, 7, 15, 32, 54]);
  const [gx, gy] = [getter(0x466dc0), getter(0x466dd0)];
  const [mask1, mask2, conditional, always] = selection.refs;
  if (gx === gy || !eq(new Set([gx, gy]), new Set([conditional, always]))) {
    throw new ValueError("Selection stores do not target the getters");
  }
  for (const p of [mask1, mask2]) selection.vm.mem_write(p, pe.get_data(p - 0x400000, 4));
  const [mx, my] = [getter(0x468730), getter(0x468740)];
  // UIInitCursor stores its incoming argument in gnCursorType before the first call.
  const init = at(0x4680b0) - 0x400000;
  if (!bytesEq(pe.get_data(init + 11, 2), Buffer.from([0x89, 0x0d])) || !sites.has(init + 13)) {
    throw new ValueError("Review the cursor initializer");
  }
  const cursor: number = pe.get_dword_at_rva(init + 13);
  const [first, second, vertical, height, width] = mouse.refs;
  if (!eq(new Set([first, second]), new Set([mx, cursor])) || vertical !== my || new Set(mouse.refs).size !== 5) {
    throw new ValueError("Cursor globals do not match the getter and initializer");
  }
  if (
    !eq(
      [gx, gy].map((p) => pe.get_dword_at_rva(p - 0x400000)),
      [19, 19],
    )
  ) {
    throw new ValueError("Selection initializers have changed");
  }

  const select = (class_id: number, stats: Uint8Array, flags: Uint8Array): Pair => {
    const m = selection.vm;
    selection.put(gx, 19);
    selection.put(gy, 19);
    m.reg_write(x86.UC_X86_REG_EDI, STATS);
    m.reg_write(x86.UC_X86_REG_EAX, FLAGS);
    m.reg_write(x86.UC_X86_REG_ESI, class_id);
    m.mem_write(STATS, stats);
    m.mem_write(FLAGS, flags);
    selection.run();
    return [selection.get(gx), selection.get(gy)];
  };

  const results: Results = { selection: [], cursor: [], installed: [] };
  for (const [reject, align, targetable, flag] of product([0, 1], [0, 1], [0, 1], [0, 1])) {
    const stats = Buffer.alloc(0x1a8);
    stats[0xd] = reject;
    stats[0x4c] = align;
    const flags = Buffer.alloc(0x134);
    flags[5] = targetable * 2;
    flags[6] = flag * 2;
    const values = select(42, stats, flags);
    results.selection.push([[reject, align, targetable, flag], values]);
  }
  monsters.forEach(([stats, flags], class_id) => results.installed.push(select(class_id, stats, flags)));
  for (const [w, h] of [
    [0, 0],
    [640, 480],
    [800, 600],
  ]) {
    const xs = sorted(new Set([-16, -1, 0, 1, 300, 600, w - 1, w, w + 1]));
    const ys = sorted(new Set([-1, 0, 1, h - 1, h, h + 1]));
    for (const [x, y, k] of product(xs, ys, [0, 1, 8])) {
      for (const [p, v] of [
        [mx, x],
        [my, y],
        [cursor, k],
        [width, w],
        [height, h],
      ]) {
        mouse.put(p, v);
      }
      mouse.run();
      const pos = [x86.UC_X86_REG_ESI, x86.UC_X86_REG_EDI].map((r) => mouse.vm.reg_read(r) | 0) as Pair;
      results.cursor.push([[x, y, k, w, h], pos]);
    }
  }
  return results;
}

const tuple = (t: readonly number[]) => (t.length === 1 ? `(${t[0]},)` : `(${t.join(", ")})`);

function strictZip<A, B>(a: A[], b: B[]): [A, B][] {
  if (a.length !== b.length) {
    throw new ValueError(`zip() argument 2 is ${b.length < a.length ? "shorter" : "longer"} than argument 1`);
  }
  return a.map((x, i) => [x, b[i]]);
}

export function check(out: Path, original: Path, patch: Path | null = null, archive = false, historical = false): void {
  let packaged = out.join(archive ? "with-archive/packaged" : "packaged");
  if (historical) packaged = out.join("historical/packaged");
  const reference = original.read_bytes();
  if (sha256hex(reference) !== compare.SHA256) throw new ValueError("Wrong 1.14d reference");
  let monsters: Monster[] = [];
  const report: Record<string, any> = { original_sha256: compare.SHA256 };
  if (patch) {
    const linked = packaged.join("Game.exe").read_bytes();
    const stats = loads(packaged.join("comparison.json").read_text("utf-8"));
    if (sha256hex(linked) !== stats["linked_sha256"]) throw new ValueError("The packaged comparison is stale");
    let members;
    [members, report["installed"]] = tables(patch, reference, linked);
    monsters = [...records(members)];
  }
  const results = new Map<string, Results>([["original", controls(reference, new Map(), monsters)]]);
  for (const label of ["native", "packaged"]) {
    const folder = label === "packaged" ? packaged : out.join(label);
    const data = folder.join("Game.exe").read_bytes();
    report[label === "packaged" ? "linked_sha256" : "native_sha256"] = sha256hex(data);
    const starts = new Map<number, number>();
    for (const r of DictReader(folder.join("functions.tsv").read_text("utf-8"), "\t")) {
      if (r["linked_va"]) starts.set(int(r["original_va"]!, 16), int(r["linked_va"], 16));
    }
    if ([0x466dc0, 0x466dd0, SELECT, 0x4680b0, DRAW, 0x468730, 0x468740].some((va) => !starts.has(va))) {
      throw new ValueError("The link map lacks one of the control symbols");
    }
    results.set(label, controls(data, starts, monsters));
  }
  const original_ = results.get("original")!;
  // Derive the expected results from the two source expressions without
  // relying on what the emulators happened to return. In particular, a
  // zero upper bound must retain the branch order of the original.
  for (const [[reject, align, mask1, mask2], value] of original_.selection) {
    const eligible = !reject && !align && !!mask1;
    const expected = [eligible ? 42 : 19, eligible && !mask2 ? 42 : 19];
    if (!eq(value, expected)) throw new ValueError("The proposed selection assignments do not explain the original");
  }
  for (const [[x, y, k, w, h], value] of original_.cursor) {
    const horizontal = x + k < k ? k : Math.min(x + k, w - k - 1);
    const vertical = y < 0 ? 0 : Math.min(y, h - 1);
    if (!eq(value, [horizontal, vertical])) {
      throw new ValueError("The proposed cursor expression does not explain the original");
    }
  }
  const fields = (r: Results) => [r.selection, r.cursor, r.installed];
  if (!eq(fields(results.get("packaged")!), fields(original_))) {
    throw new ValueError("Experimental operands changed the branch output");
  }
  const inputs: Record<string, string[]> = {
    selection: ["stats[0x0d] bit 0", "alignment", "stats2[5] bit 1", "stats2[6] bit 1"],
    cursor: ["MouseX", "MouseY", "gnCursorType", "horizontal extent", "vertical extent"],
  };
  report["selection_initial"] = { class_id: 42, old_x: 19, old_y: 19 };
  for (const [label, sample] of [
    ["selection", [0, 0, 1, 1]],
    ["cursor", [600, 1, 1, 800, 600]],
  ] as ["selection" | "cursor", number[]][]) {
    const left = original_[label];
    const right = results.get("native")![label];
    const differences = sum(strictZip(left, right).map(([a, b]) => !eq(a, b)));
    print(`${label}: ${left.length} comparisons, differences in native ${differences}, packaged 0`);
    const lookup = (rows: [number[], Pair][]) => new PyDict(rows).at(sample);
    report[label] = {
      cases: left.length,
      native_differences: differences,
      packaged_differences: 0,
      input: Object.fromEntries(strictZip(inputs[label], sample)),
      output_fields: ["X", "Y"],
      original: lookup(left),
      native: lookup(right),
      packaged: lookup(results.get("packaged")![label]),
    };
    print(`  ${tuple(sample)}: original and packaged ${tuple(lookup(left))}, native ${tuple(lookup(right))}`);
  }
  if (monsters.length) {
    const control = original_.installed;
    const differences: number[] = [];
    monsters.forEach(([, , write_x, write_y], i) => {
      if (!eq(control[i], [write_x ? i : 19, write_y ? i : 19])) {
        throw new ValueError(`Original disagrees with the selection flags for class ${i}`);
      }
      if (!eq(results.get("native")!.installed[i], control[i])) differences.push(i);
    });
    const installed = report["installed"];
    Object.assign(installed, {
      cases: monsters.length,
      native_difference_ids: differences,
      enabled_differences: sum(differences.map((i) => monsters[i][4])),
      packaged_differences: 0,
    });
    if (differences.length) {
      const sample = differences[0];
      const example: Record<string, unknown> = { class_id: sample };
      for (const [k, v] of results) example[k] = v.installed[sample];
      installed["example"] = example;
    }
    print(
      `Installed tables: ${monsters.length} records, ${differences.length} native differences, ` +
        `0 packaged differences, ${installed["sectors"]} sectors reproduced`,
    );
  }
  report["scope"] = "Isolated branches only. No test of reachability or gameplay.";
  packaged.join("operands.json").write_text(dumps(report, { indent: 2 }) + "\n", "utf-8");
}

function main(): void {
  const parser = new ArgumentParser(
    "Isolate two address-dependent branches in the already linked images.\n\n" +
      "Use synthetic inputs and optionally the monster records in the installed patch.\n" +
      "Stop before the surrounding code can draw or call another routine.",
  );
  parser.add_argument("--out", { type: Path, default: compare.m.OUTPUT });
  parser.add_argument("--original", { type: Path, default: compare.REFERENCE });
  parser.add_argument("--patch", { type: Path, help: "Optional local 1.14d patch_d2.mpq for real monster records" });
  parser.add_argument("--archive", { action: "store_true", help: "Check the with-archive build" });
  parser.add_argument("--historical", { action: "store_true", help: "Check the complete historical link" });
  const args = parser.parse_args();
  if (args.historical && args.archive) parser.error("--historical already includes the archive");
  check(args.out, args.original, args.patch, args.archive, args.historical);
}

runMain(import.meta.url, main);
