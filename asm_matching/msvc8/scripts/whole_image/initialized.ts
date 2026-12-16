// Plan initialized data using symbol evidence and unique literal matches.
//
// Only compiler outputs supply content. An address deduced from the target
// can change placement and alignment, never a symbol's value or initializer.

import * as coff from "./coff.ts";
import * as compare from "./compare.ts";
import * as constants from "./constants.ts";
import * as metadata from "./metadata.ts";
import { CACHE, run } from "./build.ts";
import { ROOT, evidence } from "./compare.ts";
import {
  Counter,
  CsvWriter,
  DictReader,
  Path,
  PyDict,
  PySet,
  Tuple,
  KeyError,
  PyError,
  ValueError,
  at as at_,
  b as bl,
  brstrip,
  bsetslice,
  bslice,
  bytesEq,
  csv_reader,
  decode,
  environ,
  eq,
  findall,
  format,
  fullmatch,
  getdefault,
  here,
  idx as idx_,
  int,
  isdigit,
  print,
  repr,
  search,
  sorted,
  sortInPlace,
  struct,
  u32,
  unpack1,
  zip,
} from "./std.ts";

type Obj = coff.Object;
type Row = Record<string, string | null>;

function anyNonzero(data: Uint8Array): boolean {
  for (const x of data) if (x) return true;
  return false;
}

/** bytes.find(sub, start, end) */
function bfind(data: Uint8Array, sub: Uint8Array, start: number, end = data.length): number {
  const n = data.length;
  let s = start < 0 ? Math.max(n + start, 0) : start;
  let e = end < 0 ? Math.max(n + end, 0) : Math.min(end, n);
  if (s > n) return -1;
  const i = Buffer.from(data.buffer, data.byteOffset, e).indexOf(sub, s);
  return i >= 0 && i + sub.length <= e ? i : -1;
}

/** bytes.startswith(prefix, start) */
function bstartswith(data: Uint8Array, prefix: Uint8Array, start = 0): boolean {
  const n = data.length;
  let s = start < 0 ? Math.max(n + start, 0) : start;
  if (s > n) return false;
  return bytesEq(bslice(data, s, s + prefix.length), prefix);
}

function ljust(data: Uint8Array, size: number): Buffer {
  if (data.length >= size) return Buffer.from(data);
  const out = Buffer.alloc(size);
  out.set(data);
  return out;
}

function removeprefix(s: string, p: string): string {
  return s.startsWith(p) ? s.slice(p.length) : s;
}

class StopIteration extends PyError {}

function next_<T>(items: Iterable<T>): T {
  for (const x of items) return x;
  throw new StopIteration();
}

function listIndex<T>(items: T[], value: T): number {
  for (let i = 0; i < items.length; i++) if (eq(items[i], value)) return i;
  throw new ValueError(`${repr(value)} is not in list`);
}

/** A growable bytearray. */
class Bytes {
  buf = Buffer.alloc(256);
  length = 0;
  private room(n: number): void {
    if (this.length + n <= this.buf.length) return;
    let size = this.buf.length * 2;
    while (size < this.length + n) size *= 2;
    const next = Buffer.alloc(size);
    this.buf.copy(next, 0, 0, this.length);
    this.buf = next;
  }
  append(x: number): void {
    this.room(1);
    this.buf[this.length++] = x;
  }
  extend(data: Uint8Array): void {
    this.room(data.length);
    this.buf.set(data, this.length);
    this.length += data.length;
  }
  value(): Buffer {
    return Buffer.from(this.buf.subarray(0, this.length));
  }
}

function lowbit(x: number): number {
  return x & -x;
}

function bitLength(n: number): number {
  return n === 0 ? 0 : 32 - Math.clz32(n);
}

/**
 * Addresses of definitions that are newer than the data audit, or that it lists elsewhere.
 *
 * This includes symbols whose decorated names changed after the audit
 * and ranges that the audit divides differently from the tree.
 */
export function placements(): PyDict<[string, string], [number, number]> {
  const text = here(import.meta.url)
    .join("placements.tsv")
    .read_text("utf-8");
  return new PyDict(
    DictReader(text, "\t").map(
      (row) =>
        [
          [row["unit"]!, row["symbol"]!],
          [int(row["address"]!, 16), int(row["size"]!)],
        ] as const,
    ),
  );
}

export const PLACED = placements();

/**
 * The address a generated name such as INT_0070cb84 carries.
 *
 * The data audit pairs such names by the same rule.
 */
export function embedded_address(symbol: string): number {
  const name = symbol.startsWith("?") ? symbol.slice(1).split("@")[0] : removeprefix(symbol, "_");
  const found = search(/_(00[67][0-9a-f]{5}|[67][0-9a-f]{5}|00[89][0-9a-f]{5}|[89][0-9a-f]{5})(?:$|_)/, name);
  return found ? int(found[1], 16) : 0;
}

export function addr(
  tu: string,
  n: string,
  table: PyDict<[string, string], Row>,
  unique: Map<string, Row[]>,
  byname: Map<string, number>,
  external = true,
): [number, number] {
  if (PLACED.has([tu, n])) return PLACED.at([tu, n]);
  let row = table.get([tu, n]);
  if (!row && getdefault(unique, n, () => []).length === 1 && (n.startsWith("?") || n.length > 13)) {
    row = unique.get(n)![0];
  }
  if (row) return [int(row["address"]!, 16), int(row["ours_size"]!)];
  let a = byname.get(n) ?? 0;
  if (0x6cc77c <= a && a < 0x74d000) return [a, 0];
  // External names only: the file-static FLOAT_006d9108 of SoundHdr is not
  // in the image, where a pooled literal holds its value.
  a = external ? embedded_address(n) : 0;
  if (0x6cc77c <= a && a < 0x74d000) return [a, 0];
  return [0, 0];
}

export class Part {
  obj: number;
  tu: string;
  s: number;
  sym: string;
  at: number;
  pos: number;
  length: number;
  section: string;
  comdat: boolean;
  oldcls: number;
  blob: Buffer;
  target: number;
  extent: number;
  name: string;
  size: number;

  constructor(
    obj: number,
    tu: string,
    s: number,
    sym: string,
    at: number,
    pos: number,
    length: number,
    section: string,
    comdat: boolean,
    oldcls: number,
    blob: Buffer,
    target: number,
    extent: number,
    name: string,
    size = 0,
  ) {
    this.obj = obj;
    this.tu = tu;
    this.s = s;
    this.sym = sym;
    this.at = at;
    this.pos = pos;
    this.length = length;
    this.section = section;
    this.comdat = comdat;
    this.oldcls = oldcls;
    this.blob = blob;
    this.target = target;
    this.extent = extent;
    this.name = name;
    this.size = size;
    this.size = this.length;
    if (
      this.target &&
      !this.comdat &&
      this.extent &&
      this.extent < this.size &&
      !anyNonzero(bslice(this.blob, this.extent))
    ) {
      this.size = this.extent;
    }
  }

  private fields(): unknown[] {
    return [
      this.obj,
      this.tu,
      this.s,
      this.sym,
      this.at,
      this.pos,
      this.length,
      this.section,
      this.comdat,
      this.oldcls,
      this.blob,
      this.target,
      this.extent,
      this.name,
      this.size,
    ];
  }

  __eq__(other: unknown): boolean {
    return other instanceof Part && eq(this.fields(), other.fields());
  }

  __repr__(): string {
    const names = [
      "obj",
      "tu",
      "s",
      "sym",
      "at",
      "pos",
      "length",
      "section",
      "comdat",
      "oldcls",
      "blob",
      "target",
      "extent",
      "name",
      "size",
    ];
    const values = this.fields();
    return `Part(${names.map((n, i) => `${n}=${repr(values[i])}`).join(", ")})`;
  }
}

export function* pieces(
  i: number,
  tu: string,
  b: Obj,
  table: PyDict<[string, string], Row>,
  unique: Map<string, Row[]>,
  byname: Map<string, number>,
): Generator<Part> {
  const sect = new Map<number, [number, string]>();
  const data = new Map<number, [number, number, number, string][]>();
  b.headers.forEach((h, k) => {
    const s = k + 1;
    const name = decode(brstrip(bslice(b.data, h, h + 8), bl("\0")), "latin1");
    if ((name === ".data" || name === ".rdata") && b.uint(h + 16)) sect.set(s, [h, name]);
  });
  for (const [at, v, s, , cl, aux] of b.symbols()) {
    if (sect.has(s) && !aux && (cl === 2 || cl === 3)) getdefault(data, s, () => []).push([v, at, cl, b.name(at)]);
  }
  for (const [s, vals] of data) {
    const [h, name] = sect.get(s)!;
    sortInPlace(vals);
    const cm = !!(b.uint(h + 36) & 4096);
    // VC8's RTTI locator occupies the first word of a virtual table
    // contribution. Its public symbol points four bytes into the section.
    if (cm && vals.length === 1 && vals[0][0] === 4 && vals[0][3].startsWith("??_7")) {
      const [, at, cl, n] = vals[0];
      const pos = b.uint(h + 20);
      const size = b.uint(h + 16);
      if (b.uint(h + 32) * 4 !== size) throw new ValueError(`Review the virtual table ${n}`);
      yield new Part(i, tu, s, n, at, 0, size, name, cm, cl, bslice(b.data, pos, pos + size), 0, 0, n);
      continue;
    }
    if (vals[0][0] || (cm && vals.length > 1)) continue;
    for (let ix = 0; ix < vals.length; ix++) {
      const [pos, at, cl, n] = vals[ix];
      const end = ix + 1 < vals.length ? vals[ix + 1][0] : b.uint(h + 16);
      const p = b.uint(h + 20) + pos;
      const [ad, sz] = addr(tu, n, table, unique, byname, cl === 2);
      yield new Part(i, tu, s, n, at, pos, end - pos, name, cm, cl, bslice(b.data, p, p + end - pos), ad, sz, n);
    }
  }
}

/** Resolve duplicate literals using measured HIGHLOW operand pairs. */
export function assign_strings(parts: Part[], link: any, audit: Row[], raw: Buffer): void {
  const base: Path = link.base;
  const origin: string = link.map;
  const rep = new PyDict<Buffer, number[]>();
  for (const row of audit) {
    if (row["kind"] === "strlit") {
      const loc = int(row["address"]!, 16);
      rep.setdefault(bslice(raw, loc - 0x400000, loc - 0x400000 + int(row["ours_size"]!)), []).push(loc);
    }
  }
  const native = base.join("Game.exe").read_bytes();
  const symbols = new Map<string, number>();
  for (const [k, v] of findall(/^ 0002:\w+ +(\?\?_(?:C@|7)\S+) +(\w+) /m, origin)) symbols.set(k, int(v, 16));
  const votes = new Map<number | null, Counter<number>>();
  const vote = (k: number | null | undefined) => getdefault(votes, k ?? null, () => new Counter<number>());
  for (const r of DictReader(base.join("targets.tsv").read_text("utf-8"), "\t")) {
    if (r["original_region"] === ".rdata") {
      vote(int(r["linked_target"]!, 16)).inc(int(r["original_target"]!, 16), int(r["references"]!));
    }
  }
  for (const p of parts) {
    if (p.sym.startsWith("??_7")) {
      const choices = vote(symbols.get(p.sym));
      if (choices.size === 1 && next_(choices.keys()) < 0x6f4000) p.target = next_(choices.keys()) - 4;
      continue;
    }
    if (!p.sym.startsWith("??_C@")) continue;
    const linked = symbols.get(p.sym);
    const choices = vote(linked)
      .most_common()
      .map(([a]) => a)
      .filter((a) => bytesEq(bslice(raw, a - 0x400000, a - 0x400000 + p.length), p.blob));
    if (choices.length) p.target = choices[0];
    else if (rep.setdefault(p.blob, []).length === 1) p.target = rep.at(p.blob)[0];
    else {
      const start = bfind(raw, p.blob, 0x2cc77c, 0x305000);
      if (start >= 0 && bfind(raw, p.blob, start + 1, 0x305000) < 0) p.target = start + 0x400000;
    }
    if (linked && !bytesEq(bslice(native, linked - 0x400000, linked - 0x400000 + p.length), p.blob)) p.target = 0;
  }
}

export function gather(link: any): [Map<number, [string, Obj]>, Part[]] {
  const [raw] = compare.reference();
  const audit: Row[] = compare.data_symbols();
  const table = new PyDict<[string, string], Row>();
  for (const r of audit) {
    if (r["symbol"] && (r["section"] === ".rdata" || r["section"] === ".data") && r["kind"] !== "interior") {
      table.set([r["tu"]!, r["symbol"]], r);
    }
  }
  const unique = new Map<string, Row[]>();
  for (const [[, n], r] of table) getdefault(unique, n, () => []).push(r);
  const byname = new Map<string, number>();
  for (const r of evidence("datamap") as Row[]) {
    if (!r["other_addresses"]) byname.set(r["symbol"]!, int(r["address"]!, 16));
  }
  const files = new Map<number, [string, Obj]>();
  let parts: Part[] = [];
  for (const [i, f, tu] of link.units as [number, Path, string][]) {
    const b = new coff.Object(f.read_bytes());
    files.set(i, [tu, b]);
    parts = parts.concat([...pieces(i, tu, b, table, unique, byname)]);
  }
  const defined = new PySet<[string, string]>(parts.map((p) => [p.tu, p.sym] as [string, string]));
  const stale = sorted([...PLACED.keys()].filter((k) => !defined.has(k)));
  if (stale.length) {
    throw new ValueError(
      `placements.tsv names symbols that no unit defines: ${repr(stale.map((t) => Tuple.of(...t)))}`,
    );
  }
  assign_strings(parts, link, audit, raw);
  // The 1.0f next to ErrorManager's 10.0, two doubles used by
  // UpdateParticles and the 100.0f shared by the two sound routines.
  // Match each complete literal before placing it.
  const numbers = new Map<string, number>([
    ["__real@3f800000", 0x6cd048],
    ["__real@3feb333340000000", 0x6d6e60],
    ["__real@3fc3333340000000", 0x6d6e68],
    ["__real@42c80000", 0x6deb10],
  ]);
  for (const p of parts) {
    if (p.sym.startsWith("??_C@_08PIGKAOD@")) p.target = 0x6fcc4c;
    if (p.sym.startsWith("?gaMonsterEquipTable@D2Game@@")) {
      if (p.blob.length !== 96 || !bstartswith(raw, p.blob, p.target - 0x400000)) {
        throw new ValueError("Unexpected monster equipment table");
      }
    }
    if (numbers.has(p.sym)) {
      p.target = numbers.get(p.sym)!;
      if (!bstartswith(raw, p.blob, p.target - 0x400000)) {
        throw new ValueError(`Unexpected floating-point value for ${p.sym}`);
      }
    }
    // The OS name and the debugger use distinct "unknown" literals.
    // Keep ErrorManager's own COMDAT instead of folding it with Debug.cpp.
    if (p.tu === "Source/Fog/Src/ErrorManager" && p.sym.startsWith("??_C@") && bytesEq(p.blob, bl("unknown\0"))) {
      p.name = p.sym = "_unk_os";
      struct.pack_into("<8s", at_(files, p.obj)[1].data, p.at, Buffer.from(p.name, "ascii"));
      p.target = 0x6ccce0;
    }
  }
  // A type descriptor has a relocated vftable followed by a spare
  // pointer and a mangled type name. Match only the immutable name.
  for (const p of parts) {
    if (p.target || p.section !== ".data" || p.length < 8) continue;
    const skip = p.sym.startsWith("??_R0") ? 8 : 0;
    const pattern = brstrip(bslice(p.blob, skip), bl("\0"));
    if (pattern.length < 8) continue;
    const start = bfind(raw, pattern, 0x305000, 0x34d000);
    if (start >= 0 && bfind(raw, pattern, start + 1, 0x34d000) < 0) p.target = start + 0x400000 - skip;
  }
  return [files, parts];
}

export function order_key(p: Part, idx: number): string {
  return p.oldcls === 3 || !p.comdat ? `_u${format(idx, "05d")}` : p.name;
}

export function nameparts(parts: Part[]): Part[] {
  const seen = new Set<string>();
  const target: Part[] = [];
  parts.forEach((p, idx) => {
    if (p.comdat && p.oldcls === 2) {
      if (seen.has(p.name)) return;
      seen.add(p.name);
    }
    p.name = order_key(p, idx);
    target.push(p);
  });
  return target;
}

export function extents(): Map<number, [number, number]> {
  const result = new Map<number, [number, number]>();
  const text = ROOT.join("evidence/dataextent.tsv").read_text("utf-8-sig");
  for (const row of csv_reader(text, "\t")) {
    if (row.length && fullmatch(/[0-9a-fA-F]{8}/, row[0]) && isdigit(idx_(row, 1)) && isdigit(idx_(row, 2))) {
      result.set(int(row[0], 16), [int(row[1]), int(row[2])]);
    }
  }
  return result;
}

/**
 * Whether a definition of this Ghidra size and extent fills the room.
 *
 * An object pads a definition to the alignment of the next one in the
 * same file, so a following definition of another object may start a
 * few bytes before the padded end. Allow less than a word of padding
 * after the exact size.
 */
export function padded(extent: [number, number] | null | undefined, room: number): boolean {
  return (
    extent !== null && extent !== undefined && extent[0] === extent[1] && room - 4 < extent[0] && extent[0] <= room
  );
}

export function derive(parts: Part[]): Part[] {
  const ps = nameparts(parts);
  const sizes = extents();
  // The strings, constants and initialized globals are /ORDER keys.
  // Don't cross into the CRT table and import descriptors at the tail.
  const active: Part[] = [];
  // The VC8 runtime's writable sections go between the last two ranges.
  for (const [lo, hi] of [
    [0x6cc77c, 0x6f4000],
    [0x705000, 0x749de0],
    [0x74b618, 0x74c6c8],
  ]) {
    const span = sorted(
      ps.filter((p) => lo <= p.target && p.target < hi),
      (p) => [p.target, !(p.name.startsWith("??_C@") || p.name.startsWith("__real@42c80000")), -p.size],
    );
    const pick: Part[] = [];
    for (const p of span) {
      if (pick.length && pick[pick.length - 1].target + pick[pick.length - 1].size > p.target) {
        const prev = pick[pick.length - 1];
        const room = p.target - prev.target;
        if (
          room < 1 ||
          prev.size - room > 15 ||
          (!padded(sizes.get(prev.target), room) &&
            !((prev.target === 0x74c044 && room === 20) || (prev.target === 0x731bbd && room === 3))) ||
          anyNonzero(bslice(prev.blob, room))
        ) {
          continue;
        }
        prev.size = room;
      }
      pick.push(p);
    }
    if (idx_(pick, 0).target !== lo) throw new ValueError("Unexpected first data anchor");
    for (const [x, y] of zip(pick, pick.slice(1))) x.size = y.target - x.target;
    if (lo >= 0x705000) {
      const last = pick[pick.length - 1];
      if (last.target !== 0x749da4 && last.target !== 0x74c5c8) {
        throw new ValueError("Unexpected last game data anchor");
      }
      last.size = hi - last.target;
    }
    active.push(...pick);
  }
  const act = new Set<Part>(active);
  for (const x of ps) {
    const named = x.section === ".data" || x.sym === "_gszSpriteCacheItemsFormat";
    if (!act.has(x) && 0x6cc77c <= x.target && x.target < 0x705000 && named) {
      x.size = x.length;
      active.push(x);
    }
  }
  print(`${active.length} initialized symbols selected`);
  const split = new PySet<[number, number]>(active.filter((x) => !x.comdat).map((x) => [x.obj, x.s]));
  const ordered = new Set<Part>(active);
  const left = ps.filter((x) => split.has([x.obj, x.s]) && !ordered.has(x));
  for (const x of left) {
    x.target = 0;
    x.size = x.length;
  }
  return active.concat(left);
}

/**
 * Create orderable subsections for contributions LINK would keep together.
 *
 * Reuse a COMDAT header if possible. For plain data put the new section
 * definitions and keys before the old symbols so the first external in
 * each new section is its order key. Rebase every symbol index below.
 */
export function write_data(b: Obj, items: Part[]): Obj {
  const extra: [number, number, number, number, number, Buffer][] = [];
  const symbols: Buffer[] = [];
  const blobs = new Bytes();
  const adj = new Map<number, Part[]>();
  for (const part of items) getdefault(adj, part.s, () => []).push(part);
  const existing: [number, number, number, number, number, number, Buffer][] = [];
  for (const [s, parts] of adj) {
    const h = 20 + (s - 1) * 40;
    const rel = b.uint(h + 24);
    const nr = b.uint(h + 32) & 65535;
    const flags = b.uint(h + 36);
    const cm = !!(flags & 4096);
    const src: [number, number, number][] = [];
    for (let i = 0; i < nr; i++) src.push(struct.unpack_from("<IIH", b.data, rel + 10 * i) as [number, number, number]);
    const rem = src.slice();
    for (const item of parts) {
      const name = item.name;
      const pos = item.pos;
      const size = item.size;
      const newsec = b.headers.length + extra.length + 1;
      if (!size || anyNonzero(bslice(item.blob, size))) throw new ValueError(`Truncating live bytes in ${name}`);
      const seq = src.filter(([v]) => pos <= v && v < pos + item.length).map(([v, k, t]) => [v - pos, k, t]);
      for (const row of seq) {
        const target = [row[0] + pos, row[1], row[2]];
        const j = rem.findIndex((r) => eq(r, target));
        if (j < 0) throw new ValueError("list.remove(x): x not in list");
        rem.splice(j, 1);
      }
      while (blobs.length % 4) blobs.append(0);
      const rp = blobs.length;
      blobs.extend(ljust(bslice(item.blob, 0, size), size));
      const rc = seq.length ? blobs.length : 0;
      for (const [v, k, tp] of seq) {
        if (v + 4 > size) throw new ValueError(`Relocation straddles ${name}`);
        blobs.extend(struct.pack("<IIH", v, k, tp));
      }
      const secname = !item.target
        ? Buffer.from(item.section, "utf8")
        : item.target < 0x705000
          ? bl(".rdata")
          : bl(".data");
      const perm = bytesEq(secname, bl(".rdata")) ? 0x40001040 : 0xc0001040;
      const align = item.target ? Math.min(16, lowbit(item.target)) : Math.min(8, lowbit(item.pos || 8));
      const newflags = u32(perm | (bitLength(align) << 20));
      if (cm) {
        if (pos) throw new ValueError(`Interior COMDAT symbol ${name}`);
        if (item.oldcls === 3) b.publish(item.at, name);
        existing.push([h, rp, size, rc, seq.length, newflags, secname]);
      } else {
        struct.pack_into("<Ih", b.data, item.at + 8, 0, newsec);
        extra.push([rp, size, rc, seq.length, newflags, secname]);
        symbols.push(
          struct.pack(
            "<8sIhHBBIHHIhB3x8sIhHBB",
            secname,
            0,
            newsec,
            0,
            3,
            1,
            size,
            seq.length,
            0,
            0,
            0,
            1,
            Buffer.from(name, "utf8"),
            0,
            newsec,
            0,
            2,
            0,
          ),
        );
      }
    }
    if (!cm) {
      // All old ranges and their relocations now have exactly one home.
      if (rem.length || parts.reduce((t, item) => t + item.length, 0) !== b.uint(h + 16)) {
        throw new ValueError("Partial section split");
      }
      b.put(h + 16, 0);
      b.put(h + 32, 0);
    }
  }
  // Keep the section definition's auxiliary record consistent.
  const origdef = new Map<number, number>();
  for (const [at, , s, , c, aux] of b.symbols()) if (aux && adj.has(s) && c === 3) origdef.set(s, at);
  for (const s of adj.keys()) {
    const h = 20 + (s - 1) * 40;
    if (!(b.uint(h + 36) & 4096)) {
      b.put(at_(origdef, s) + 18, b.uint(h + 16));
      struct.pack_into("<H", b.data, at_(origdef, s) + 22, b.uint(h + 32));
    }
  }
  const delta = 40 * extra.length;
  const symraw = b.table;
  for (const h of b.headers) {
    for (const j of [20, 24, 28]) if (b.uint(h + j)) b.put(h + j, b.uint(h + j) + delta);
  }

  const head = (rp: number, size: number, rc: number, n: number, fl: number, nam: Buffer) =>
    struct.pack("<8sIIIIIIHHI", nam, 0, 0, size, symraw + delta + rp, n ? symraw + delta + rc : 0, 0, n, 0, fl);

  for (const [h, rp, size, rc, n, fl, nam] of existing) {
    b.data.set(head(rp, size, rc, n, fl, nam), h);
    const at = at_(origdef, Math.floor((h - 20) / 40) + 1);
    struct.pack_into("<8s", b.data, at, nam);
    b.put(at + 18, size);
  }
  const newHeads = Buffer.concat(extra.map((x) => head(...x)));
  let shift = 0;
  if (symbols.length) {
    shift = 3 * symbols.length;
    for (const [at, , s, ty, cl, aux] of b.symbols()) {
      if (!aux) continue;
      if (cl === 105) b.put(at + 18, b.uint(at + 18) + shift);
      else if (cl !== 3) throw new ValueError(repr(Tuple.of(s, ty, cl, aux)));
    }
  }
  const blobValue = blobs.value();
  b.data = bsetslice(b.data, symraw, symraw, Buffer.concat([blobValue, ...symbols]));
  b.put(8, symraw + delta + blobValue.length);
  b.put(12, b.count + 3 * symbols.length);
  struct.pack_into("<H", b.data, 2, b.headers.length + extra.length);
  const end = 20 + b.headers.length * 40;
  b.data = bsetslice(b.data, end, end, newHeads);
  if (symbols.length) {
    for (let h = 20; h < end + delta; h += 40) {
      const rel = b.uint(h + 24);
      const n = b.uint(h + 32) & 65535;
      for (let j = 0; j < n; j++) {
        const idx = rel + 10 * j + 4;
        b.put(idx, b.uint(idx) + shift);
      }
      if (bytesEq(brstrip(bslice(b.data, h, h + 8), Buffer.alloc(1)), bl(".sxdata"))) {
        const a = b.uint(h + 20);
        for (let idx = a; idx < a + b.uint(h + 16); idx += 4) b.put(idx, b.uint(idx) + shift);
      }
    }
  }
  return b;
}

/**
 * Recover the multiplicity of the header-style language name table.
 *
 * Count only complete runs of 15 HIGHLOW sites whose targets name the
 * 15 literal strings from globals.cpp in order. Existing source tables
 * include one 32-element array holding two instances. Compile the
 * remaining instances with CL and let LINK resolve the strings.
 */
export function language_tables(link: any, files: Map<number, [string, Obj]>, parts: Part[]): void {
  const source = CACHE.join("src/Source/globals/globals.cpp").read_text("latin1");
  const match = search(/char \* (gaLanguageNames_00705000)\[15\] = \{[^}]+\};/, source);
  if (match === null) throw new ValueError("Language table declaration missing");
  const template = match[0];
  const words = (findall(/\(char\*\)"([^"]+)"/, template) as string[]).map((x) => Buffer.from(x, "ascii"));
  if (words.length !== 15) throw new ValueError("Language initializer changed");
  const [, pe] = compare.reference();
  const relocs: Set<number> = compare.relocations(pe);

  const matches = (rva: number): boolean => {
    for (let i = 0; i < words.length; i++) {
      const slot = rva + 4 * i;
      if (!relocs.has(slot)) return false;
      const addr = pe.get_dword_at_rva(slot);
      if (!(0x6cc77c <= addr && addr <= 0x6cc81c)) return false;
      const text = pe.get_string_at_rva(addr - 0x400000);
      if (!(text instanceof Uint8Array) || !bytesEq(text, words[i])) return false;
    }
    return true;
  };

  const found = new Set<number>();
  for (const rva of relocs) if (0x305000 <= rva && rva < 0x349de0 && matches(rva)) found.add(0x400000 + rva);
  const have = new Set<number>();
  for (const part of parts) {
    const rest = part.sym.slice(1);
    if (rest.startsWith("gaLanguageNames_") || rest.startsWith("gaLanguageNames@?1??WriteCrashReportProcessInfo@")) {
      have.add(part.target);
    }
  }
  const pair = next_(parts.filter((p) => p.sym.startsWith("?gaszLanguageNames@")));
  have.add(pair.target);
  have.add(pair.target + 64);
  if (found.size !== 308 || have.size !== 33 || [...have].some((x) => !found.has(x))) {
    throw new ValueError("Review the language table evidence");
  }
  // ErrorManager has its own copy of "Unknown". The other instance lies
  // between "14" and "English with Korean Chat" in the language pool.
  for (const p of parts) {
    if (bytesEq(p.blob, bl("Unknown\0")) && p.sym.startsWith("??_C@")) {
      if (p.tu === "Source/Fog/Src/ErrorManager") {
        // The process-report uses take the private string,
        // while the static language table takes the common literal.
        // VC8 pooled both in this TU. Split only the one DIR32 cell.
        const b = at_(files, p.obj)[1];
        const lang = next_(parts.filter((q) => q.target === 0x706618 && q.obj === p.obj));
        const h = b.headers[lang.s - 1];
        const off = lang.pos + 13 * 4;
        const cells: number[] = [];
        for (let at = b.uint(h + 24); at < b.uint(h + 24) + 10 * (b.uint(h + 32) & 65535); at += 10) {
          if (b.uint(at) === off) cells.push(at);
        }
        const cell = unpack1(cells);
        if (
          b.uint(cell + 4) * 18 + b.table !== p.at ||
          struct.unpack_from("<H", b.data, cell + 8)[0] !== 6 ||
          !bytesEq(bslice(lang.blob, 13 * 4, 14 * 4), Buffer.alloc(4))
        ) {
          throw new ValueError("Unexpected language table pointer");
        }
        b.put(cell + 4, b.external(p.sym));
        p.name = p.sym = "_unk_err";
        struct.pack_into("<8s", b.data, p.at, Buffer.from(p.name, "ascii"));
        p.target = 0x6ccbe8;
      } else {
        p.target = 0x6cc780;
      }
    }
  }
  const names = new Map<string, number>();
  for (const va of sorted([...found].filter((x) => !have.has(x))))
    names.set(`gaLanguageNames_${format(va, "08x")}`, va);
  const cpp = link.out.join("languages.cpp") as Path;
  cpp.write_text([...names.keys()].map((name) => template.split(match[1]).join(name)).join("\n") + "\n", "ascii");
  const obj = cpp.with_suffix(".obj");
  run(
    [
      new Path(envreq("VC8_NATIVE_CL")),
      "@" + CACHE.join("cl.rsp").toString(),
      "/Y-",
      "/GL-",
      "/GF",
      "/Fo" + obj.toString(),
      cpp,
    ],
    cpp.with_suffix(".log"),
    link.out,
  );
  const b = new coff.Object(obj.read_bytes());
  const i = link.args.length;
  link.args.push(obj.toString());
  files.set(i, ["languages", b]);
  const added: Part[] = [];
  for (const p of pieces(i, "languages", b, new PyDict(), new Map(), new Map())) {
    if (p.section !== ".data") continue;
    const name = p.sym.slice(1).split("@")[0];
    p.target = at_(names, name);
    p.extent = 4 * words.length;
    if (p.length < p.extent || anyNonzero(p.blob) || p.length - p.extent >= 16) throw new ValueError(name);
    p.size = p.extent;
    added.push(p);
  }
  const addedTargets = new Set(added.map((p) => p.target));
  const wanted = [...found].filter((x) => !have.has(x));
  if (
    b.code().some((c) => c.length > 0) ||
    addedTargets.size !== wanted.length ||
    wanted.some((x) => !addedTargets.has(x))
  ) {
    throw new ValueError("Unexpected translation of language tables");
  }
  print(`${found.size} verified language tables including ${added.length} additional definitions`);
  parts.push(...added);
  const writer = new CsvWriter("\t", "\n");
  writer.writerow(["address", "source"]);
  writer.writerows(sorted(found).map((va) => [format(va, "08x"), have.has(va) ? "tree" : "repeated initializer"]));
  (link.out.join("languages.tsv") as Path).write_text(writer.value, "utf-8", "strict", "");
}

/** os.environ[name] */
function envreq(name: string): string {
  const v = environ[name];
  if (v === undefined) throw new KeyError(repr(name));
  return v;
}

// Audited read-only strings also emitted as named arrays. Limit folding
// to these specific addresses. A short scalar can look like a string.
export const POOL = new Set<number>([
  0x6cf098, 0x6cf09c, 0x6daa8c, 0x6d6454, 0x6e025c, 0x6e026c, 0x6e0394, 0x6e3580, 0x6e63f8, 0x6e9ac4, 0x6e0260,
  0x6e0270, 0x6e364c, 0x6e3664, 0x6e644c, 0x6cef6c, 0x6e028c, 0x6e02b4, 0x6d39e8, 0x6d39d0, 0x6d39bc, 0x6d39a8,
  0x6cd5fc, 0x6d4214, 0x6e35d4, 0x6fcc4c,
]);

export function pooled_literals(active: Part[]): Map<string, string> {
  const literals = new Map<number, Part>();
  for (const p of active) {
    if (p.sym.startsWith("??_C@") && (POOL.has(p.target) || p.target === 0x6d421c)) literals.set(p.target, p);
  }
  const duplicates = new Map<string, string>();
  for (const p of active) {
    if (!literals.has(p.target) || (p.section !== ".data" && p.sym !== "_gszSpriteCacheItemsFormat")) continue;
    const literal = literals.get(p.target)!;
    if (
      !bytesEq(brstrip(p.blob, bl("\0")), brstrip(literal.blob, bl("\0"))) ||
      !(literal.blob.length && literal.blob[literal.blob.length - 1] === 0) ||
      literal.size < p.size
    ) {
      throw new ValueError(`Check the size and content of ${p.sym}`);
    }
    duplicates.set(p.name, literal.name);
  }
  const sound = next_(active.filter((p) => p.sym === "?gnSoundQuality_Low@@3MA"));
  const hundred = next_(active.filter((p) => p.sym === "__real@42c80000"));
  if (
    sound.target !== hundred.target ||
    !bytesEq(bslice(sound.blob, 0, 4), hundred.blob) ||
    anyNonzero(bslice(sound.blob, 4))
  ) {
    throw new ValueError("Sound quality and compiler literal differ");
  }
  duplicates.set(sound.name, hundred.name);
  const intensity = next_(active.filter((p) => p.sym.startsWith("?gaIntensityTableConstant@D2GFX@")));
  const factor = next_(active.filter((p) => p.sym === "__real@408f400000000000"));
  if (intensity.target !== factor.target || !bytesEq(intensity.blob, factor.blob)) {
    throw new ValueError("D2GFX intensity and double literal differ");
  }
  duplicates.set(intensity.name, factor.name);
  if (duplicates.size !== POOL.size + 5) throw new ValueError("Changed literal pool aliases");
  return duplicates;
}

/** Give named data and its identical pooled literal a single definition. */
export function alias_literals(link: any, obj: Obj, aliases: Map<string, string>): void {
  const sections = new Map<number, string>();
  for (const [at, , s, , , aux] of obj.symbols()) {
    if (s > 0 && !aux && aliases.has(obj.name(at))) sections.set(s, obj.name(at));
  }
  for (const [sec, name] of sections) {
    const h = 20 + 40 * (sec - 1);
    if (!(obj.uint(h + 36) & coff.COMDAT) || obj.uint(h + 32)) throw new ValueError("Expected a single plain literal");
    obj.put(h + 36, u32(obj.uint(h + 36) | 0x800));
    obj.data.set(bl(".removed"), h);
    for (const [at, v, s, , cl, aux] of obj.symbols()) {
      if (s !== sec || aux || obj.name(at) === name) continue;
      if (cl === 3) obj.publish(at, "_v" + name.slice(2));
      if (v) throw new ValueError("Interior literal reference");
      link.args.push("/alternatename:" + obj.name(at) + "=" + at_(aliases, name));
      struct.pack_into("<Ih", obj.data, at + 8, 0, 0);
    }
  }
}

/**
 * Place the full 9 by 9 table introduced in 191d21424.
 *
 * The older audit starts at the centre. CL now adds 40 integers to the
 * base at each use. The last word in the preceding size table is also
 * the first word of the steps. Keep the original COFF spans to check
 * for relocations, and let the longer array supply the shared word.
 */
export function path_steps(parts: any[]): void {
  const steps = unpack1(parts.filter((p) => p.sym === "_gaPathDirectionStepDeltas"));
  const sizes = unpack1(parts.filter((p) => p.sym === "_gaUnitTypeInteractSizes"));
  const start = 0x6eb490 - 40 * 4;
  const count = 81 * 4;
  if (
    (steps.target !== start && steps.target !== 0x6eb490) ||
    sizes.target !== start - 20 ||
    steps.blob.length < count ||
    anyNonzero(bslice(steps.blob, count)) ||
    !bytesEq(bslice(sizes.blob, 20, 24), bslice(steps.blob, 0, 4)) ||
    anyNonzero(bslice(sizes.blob, 24))
  ) {
    throw new ValueError("Unexpected overlap before the path steps");
  }
  const values: number[] = struct.unpack_from("<81i", steps.blob);
  const reversed = values.slice().reverse();
  if (values[40] || values.some((x, i) => x !== -reversed[i])) {
    throw new ValueError("Unexpected symmetry in the path steps");
  }
  steps.target = start;
  steps.size = steps.extent = count;
  sizes.blob = bslice(sizes.blob, 0, 20);
  sizes.size = 20;
}

export function place(link: any): void {
  const [files, parts] = gather(link);
  path_steps(parts);
  language_tables(link, files, parts);
  metadata.add(link, files, parts);
  // This reconstruction-only version stamp has no counterpart in 1.14d.
  const version = next_(parts.filter((p) => p.sym === "?g_szGhidraVersion@@3QBDB"));
  const [tu, stamp] = at_(files, version.obj);
  if (tu !== "Redivivus/ghidra_version" || version.target || stamp.references().size) {
    throw new ValueError("Live version stamp");
  }
  stamp.discard(version.s);
  link.save(version.obj, tu, stamp);
  const active = derive(parts);
  const [after, extra] = constants.extend(link, parts, active);
  const selected = new Set<Part>(active);
  const missing = parts
    .filter((p) => (p.tu === "types" || p.tu.startsWith("guids/")) && p.target && !selected.has(p))
    .map((p) => p.sym);
  if (missing.length) throw new ValueError(`Unplaced layout records: ${repr(missing)}`);
  const aliases = pooled_literals(active);
  const chat = next_(active.filter((p) => p.sym.startsWith("?cChatCmdExclaim@")));
  if (chat.target !== 0x6d7280 || !bytesEq(chat.blob, bl("!\0\0\0")))
    throw new ValueError("Chat command prefix changed");
  aliases.set(chat.name, "??_C@_01DCLJPIOD@?$CB?$AA@");
  // Named copies at overlapping locations retain writable storage when
  // they cannot be pooled. Only the chosen literal occupies the original VA.
  const unplaced = [
    "?szOOGPasswordDialogTimeFmt@",
    "_gnMonsterGroupSizeThreshold",
    "?szKOR@_FONT@",
    "?gnStringTruncateConstant@",
    "_gaCubeRecipeItemTypeFlags_",
    "_gDelim_A_Act",
    "_gDelim_n_NpcClass",
    "?gbExpansionInitialized@",
    "?gbChatDlgUpdateMarker@",
    "?gnSymbolSearchPathSeparator@",
    "?gaItemTypeTxtIndexData@",
    "_s_ENVIRONMENT_Env_cpp",
    "?gDebugSpaceString@",
  ];
  for (const p of active) {
    if (p.section === ".data" && unplaced.some((u) => p.sym.startsWith(u)) && 0 < p.target && p.target < 0x705000) {
      p.target = 0;
    }
  }
  for (const [va, symbol] of [
    [0x6cef18, "__real@41f0000000000000"],
    [0x6dd538, "__real@4060000000000000"],
  ] as [number, string][]) {
    const recovered = next_(active.filter((p) => p.target === va));
    const literal = next_(parts.filter((p) => p.name === symbol));
    if (!bytesEq(bslice(recovered.blob, 0, 8), literal.blob) || literal.blob.length !== 8) {
      throw new ValueError("Unexpected floating-point literal");
    }
    recovered.target = 0;
    literal.target = va;
    active.splice(listIndex(active, recovered), 0, literal);
  }
  const planned = new Map<number, Part[]>();
  for (const p of active) getdefault(planned, p.obj, () => []).push(p);
  for (const [i, slices] of planned) {
    const [tu, b0] = at_(files, i);
    let b = b0;
    write_data(b, slices);
    if (slices.some((p) => aliases.has(p.name))) {
      b = new coff.Object(b.data);
      alias_literals(link, b, aliases);
    }
    // The standalone link already has the actual manifest in .rsrc.
    // Exclude the redundant, unreferenced data label from globals.cpp.
    if (tu === "Source/globals/globals") {
      const check = new coff.Object(b.data);
      for (const [at, , s] of check.symbols()) {
        if (s <= 0 || !check.name(at).startsWith("?Rsrc_Manifest_")) continue;
        const h = 20 + 40 * (s - 1);
        if (!(check.uint(h + 36) & coff.COMDAT) || check.references().has(Math.floor((at - check.table) / 18))) {
          throw new ValueError("Expected a separate unused manifest contribution");
        }
        b.put(h + 36, u32(b.uint(h + 36) | 0x800));
        b.data.set(bl(".dropdat"), h);
      }
    }
    link.save(i, tu, b);
  }
  const keys = active
    .filter(
      (p) =>
        (p === chat || !aliases.has(p.name)) && ((0 < p.target && p.target < constants.FIRST) || p.target >= 0x705000),
    )
    .map((p) => removeprefix(aliases.get(p.name) ?? p.name, "_"));
  // gs_cookie.obj supplies both initializers. This is only a placement
  // constraint, just like the ones on game data.
  const firstAfterCrt = next_(active.filter((p) => p.target === 0x74b618));
  const insert = listIndex(keys, removeprefix(firstAfterCrt.name, "_"));
  keys.splice(insert, 0, "__security_cookie", "__security_cookie_complement");
  const pos = listIndex(keys, after) + 1;
  keys.splice(pos, 0, ...extra);
  link.order.push(...new Set(keys));
  constants.order_reporter(link);
  const writer = new CsvWriter("\t", "\n");
  writer.writerow(["target", "span", "order_key", "source_symbol"]);
  writer.writerows(active.map((p) => [format(p.target, "08x"), p.size, p.name, p.sym]));
  (link.out.join("parts.tsv") as Path).write_text(writer.value, "utf-8", "strict", "");
}
