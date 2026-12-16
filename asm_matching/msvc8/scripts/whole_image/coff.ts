// Expose order keys on private *copies* of VC8 x86 objects.
//
// No byte from the target executable is an input here. Keep the oracle's inputs
// intact and check every changed object against its original code sections.

import {
  CIntSet,
  Path,
  PyDict,
  ValueError,
  at as at_,
  b,
  bisect_right,
  brstrip,
  bslice,
  bytesEq,
  decode,
  eq,
  findall,
  format,
  fullmatch,
  getdefault,
  int,
  isdigit,
  repr,
  sorted,
  strip,
  struct,
  u32,
} from "./std.ts";

// Experimental alignments at the first page after crashy, the next page
// boundary in Fog, the D2Hell/BNClient transition and the first Direct3D
// COMDAT after the run of 285 import jumps.
export const ALIGN = new Map<number, number>([
  [0x4053f0, 4096],
  [0x408000, 4096],
  [0x517c30, 512],
  [0x517e40, 64],
  [0x6b1a00, 512],
]);
export const COMDAT = 0x1000;

// Member boundaries omitted by libmap. Inferred from relocation-independent
// runs of the KB971090 objects and the spans between neighboring members.
// Equal-sized / indistinguishable routines use the order of the native link.
// delete.obj is an extra five-byte thunk in the available link.
export const EXTRA_MEMBERS = new Map<string, number>([
  ["atox", 0x681e95],
  ["delete", 0x681eeb],
  ["fputc", 0x682058],
  ["memcpy", 0x6829c0],
  ["floor_pentium4", 0x683080],
  ["memmove", 0x683840],
  ["sqrt", 0x6879c0],
  ["log", 0x687a80],
  ["log10", 0x687e60],
  ["sin", 0x688550],
  ["cos", 0x688680],
  ["initsect", 0x68977b],
  ["rand_s", 0x68a05f],
  ["strtoq", 0x68a423],
  ["p4_memset", 0x68a740],
  ["p4_memcpy", 0x68c939],
  ["outputp", 0x68caa3],
  ["floor", 0x68ea71],
  ["write", 0x6927ae],
  ["inputs", 0x6945f9],
  ["log_pentium4", 0x6988e0],
  ["log10_pentium4", 0x699a70],
  ["vprintf", 0x699d00],
  ["sin_pentium4", 0x699e30],
  ["cos_pentium4", 0x69a000],
  ["dbghook", 0x69a28d],
  ["crtmbox", 0x69a295],
  ["atodbl", 0x69c1b3],
  ["outputformat", 0x69c3df],
  ["matherr", 0x69c68c],
  ["validate", 0x69d600],
  ["ctype", 0x69d81f],
  ["initcoll", 0x69e86b],
  ["strftime", 0x69e86e],
  ["lconv", 0x69f8f4],
  ["intrncvt", 0x6ab027],
  ["ldexp", 0x6af167],
]);

/** VC8 uses machine-independent, empty .drectve sections for weak aliases. */
export function directive_member(raw: Uint8Array): boolean {
  return (
    bytesEq(bslice(raw, 0, 4), b("\0\0\x01\0")) &&
    bytesEq(bslice(raw, 20, 28), b(".drectve")) &&
    bytesEq(bslice(raw, 36, 56), Buffer.alloc(20)) &&
    bytesEq(bslice(raw, 56, 60), struct.pack("<I", 0xa00))
  );
}

/** A COFF symbol record: (at, value, section, kind, storage, aux). */
export type SymbolEntry = [number, number, number, number, number, number];

/** bytearray.index(0, start) */
function indexZero(data: Uint8Array, start: number): number {
  const i = Buffer.from(data.buffer, data.byteOffset, data.length).indexOf(0, start);
  if (i < 0 || start > data.length) throw new ValueError("subsection not found");
  return i;
}

function bitLength(n: number): number {
  return n === 0 ? 0 : 32 - Math.clz32(n);
}

export class Object {
  data: Buffer;
  table: number;
  count: number;
  headers: number[];
  text: Map<number, number>;
  original: Buffer[];

  constructor(raw: Uint8Array) {
    this.data = Buffer.from(raw);
    const [machine, count, , table, symbols, opt] = struct.unpack_from("<HHIIIHH", raw);
    this.table = table;
    this.count = symbols;
    if (machine !== 0x14c && !directive_member(raw)) {
      throw new ValueError("Expected an x86 object or a VC8 weak alias");
    }
    if (opt || !this.table || this.table + 18 * this.count > raw.length) {
      throw new ValueError("Expected an ordinary x86 COFF object");
    }
    this.headers = [];
    for (let h = 20; h < 20 + count * 40; h += 40) this.headers.push(h);
    this.text = new Map();
    this.headers.forEach((h, k) => {
      if (bytesEq(brstrip(bslice(raw, h, h + 8), b("\0")), b(".text")) && this.uint(h + 16)) this.text.set(k + 1, h);
    });
    this.original = this.code();
  }

  uint(at: number): number {
    return struct.unpack_from("<I", this.data, at)[0];
  }

  put(at: number, value: number): void {
    struct.pack_into("<I", this.data, at, value);
  }

  code(): Buffer[] {
    return this.headers
      .filter((h) => this.uint(h + 36) & 0x20)
      .map((h) => bslice(this.data, this.uint(h + 20), this.uint(h + 20) + this.uint(h + 16)));
  }

  write(path: Path): void {
    if (!eq(this.code(), this.original)) throw new ValueError(`Code changed in ${path}`);
    path.parent.mkdir(true, true);
    path.write_bytes(this.data);
  }

  *symbols(): Generator<SymbolEntry> {
    let i = 0;
    while (i < this.count) {
      const at = this.table + i * 18;
      const [value, section, kind, storage, aux] = struct.unpack_from("<IhHBB", this.data, at + 8);
      yield [at, value, section, kind, storage, aux];
      i += 1 + aux;
    }
  }

  name(at: number): string {
    if (this.uint(at)) return decode(brstrip(bslice(this.data, at, at + 8), b("\0")), "latin1");
    const start = this.table + 18 * this.count + this.uint(at + 4);
    return decode(bslice(this.data, start, indexZero(this.data, start)), "latin1");
  }

  /** COFF symbol indices used by non-debug relocations. */
  references(skip_removed = false): Set<number> {
    const used = new Set<number>();
    for (const h of this.headers) {
      if (bytesEq(bslice(this.data, h, h + 6), b(".debug")) || (skip_removed && this.uint(h + 36) & 0x800)) continue;
      const [rel, , count] = struct.unpack_from("<IIH", this.data, h + 24);
      if (count === 65535) throw new ValueError("Relocation overflow");
      for (let i = 0; i < count; i++) used.add(this.uint(rel + i * 10 + 4));
    }
    return used;
  }

  publish(at: number, key: string): void {
    if (key.length > 8 || this.data[at + 16] !== 3) throw new ValueError(`Invalid private order key ${key}`);
    struct.pack_into("<8s", this.data, at, Buffer.from(key, "ascii"));
    this.data[at + 16] = 2; // IMAGE_SYM_CLASS_STATIC -> EXTERNAL, symbol index unchanged
  }

  /** Append a symbol without changing any existing index or section. */
  external(name: string, section = 0, offset = 0, kind = 0): number {
    const pos = this.table + 18 * this.count;
    const size = this.uint(pos);
    if (pos + size !== this.data.length) throw new ValueError("COFF string table is not the final record");
    const label = Buffer.concat([Buffer.from(name, "ascii"), Buffer.alloc(1)]);
    this.put(pos, size + label.length);
    this.data = Buffer.concat([
      this.data.subarray(0, pos),
      struct.pack("<IIIhHBB", 0, size, offset, section, kind, 2, 0),
      this.data.subarray(pos),
      label,
    ]);
    this.count += 1;
    this.put(12, this.count);
    return this.count - 1;
  }

  definition(section: number): number {
    const found = [...this.symbols()].filter(([, , s, , , aux]) => s === section && aux).map(([at]) => at);
    if (found.length !== 1) {
      throw new ValueError(
        found.length ? "too many values to unpack (expected 1)" : "not enough values to unpack (expected 1, got 0)",
      );
    }
    return found[0];
  }

  /** Remove a whole contribution, with no edits to its contents. */
  discard(section: number): void {
    const h = this.headers.at(section - 1)!;
    this.put(h + 36, u32(this.uint(h + 36) | 0x800));
    const flags = this.uint(h + 36);
    const key = flags & 0x80000000 ? b(".dropdat") : b(".droprdo");
    this.data.set(flags & 0x20 ? b(".discard") : key, h);
  }

  trim_zeros(section: number, size: number): void {
    const h = this.headers.at(section - 1)!;
    const start = this.uint(h + 20);
    const old = this.uint(h + 16);
    if (!start || !(0 < size && size <= old) || this.data.subarray(start + size, start + old).some((x) => x)) {
      throw new ValueError("Expected trailing zeros");
    }
    if (this.uint(h + 36) & 0x20) throw new ValueError("Cannot trim executable code");
    for (let j = 0; j < (this.uint(h + 32) & 65535); j++) {
      const [pos, , kind] = struct.unpack_from("<IIH", this.data, this.uint(h + 24) + 10 * j);
      if (kind !== 6 || pos + 4 > size) throw new ValueError("Truncated or unexpected data relocation");
    }
    this.put(h + 16, size);
    this.put(this.definition(section) + 18, size);
  }

  /**
   * Allow /ORDER on entire, otherwise indivisible runtime assembler sections.
   *
   * Give each plain .text section a unique, non-duplicate COMDAT key at
   * offset zero. Inserting a COFF symbol shifts later symbol indices. Fix
   * the indices in relocations and SafeSEH tables, never their targets.
   */
  split_asm(member: number, group: Buffer = b(".text")): Map<number, string> {
    const g = group.toString("latin1");
    const prefixes: Record<string, string> = { ".text": "_a", ".rdata": "_d", ".data": "_w" };
    if (!(g in prefixes)) throw new ValueError(repr(group));
    const prefix = prefixes[g];
    const sections = new Map<number, number>();
    this.headers.forEach((h, k) => {
      if (bytesEq(brstrip(bslice(this.data, h, h + 8), b("\0")), group) && this.uint(h + 16)) sections.set(k + 1, h);
    });
    const insert = new Map<number, Buffer>();
    const keys = new Map<number, string>();
    for (const [at, value, section, , storage, aux] of this.symbols()) {
      if (!sections.has(section) || value || storage !== 3 || aux !== 1) continue;
      const h = sections.get(section)!;
      if (this.uint(h + 36) & COMDAT || this.name(at) !== decode(group, "ascii")) continue;
      this.put(h + 36, u32(this.uint(h + 36) | COMDAT));
      this.data[at + 18 + 14] = 1; // IMAGE_COMDAT_SELECT_NODUPLICATES
      const key = prefix + format(member, "03x") + format(section, "03x");
      if (key.length !== 8) throw new ValueError("Too many assembler sections");
      insert.set(
        Math.floor((at - this.table) / 18) + 2,
        struct.pack("<8sIhHBB", Buffer.from(key), 0, section, g === ".text" ? 32 : 0, 2, 0),
      );
      keys.set(section, key);
    }
    if (!insert.size) return keys;
    const indices = sorted(insert.keys());

    const update = (at: number) => {
      const index = this.uint(at);
      if (index >= this.count) throw new ValueError("Invalid symbol index");
      this.put(at, index + bisect_right(indices, index));
    };

    for (const [at, , , kind, storage, aux] of this.symbols()) {
      if (!aux) continue;
      if (storage === 105 && aux === 1) {
        // IMAGE_SYM_CLASS_WEAK_EXTERNAL
        update(at + 18); // TagIndex of the fallback symbol
      } else if (storage !== 3 || kind !== 0 || aux !== 1) {
        throw new ValueError("Unexpected auxiliary symbol in assembler object");
      }
    }

    for (const h of this.headers) {
      const [name, size, offset, rel, , nr, nl] = struct.unpack_from("<8s8xIIIIHH", this.data, h);
      if (nl || nr === 0xffff) throw new ValueError("Unsupported line number or relocation table");
      for (let i = 0; i < nr; i++) update(rel + 10 * i + 4);
      if (bytesEq(brstrip(name, b("\0")), b(".sxdata"))) {
        for (let at = offset; at < offset + size; at += 4) update(at);
      }
    }
    for (const i of [...indices].reverse()) {
      const at = this.table + i * 18;
      this.data = Buffer.concat([this.data.subarray(0, at), insert.get(i)!, this.data.subarray(at)]);
    }
    this.count += insert.size;
    this.put(12, this.count);
    return keys;
  }
}

export function game_objects(
  objects: Iterable<[string, Path]>,
  targets: Map<number, [string, string]>,
  out: Path,
  compact = false,
): [Path[], Map<number, string>] {
  const lookup = new PyDict<[string, string], number>([...targets].map(([va, key]) => [key, va] as const));
  const result: Path[] = [];
  const aliases = new Map<number, string>();
  const aligned = new Set<number>();
  for (const [tu, path0] of objects) {
    let path = path0;
    if (path.name.endsWith(".il.obj")) {
      result.push(path);
      continue;
    }
    const obj = new Object(path.read_bytes());
    let changed = false;
    for (const [at, value, section, kind, storage] of obj.symbols()) {
      if (!obj.text.has(section) || value || kind !== 32 || (storage !== 2 && storage !== 3)) continue;
      const va = lookup.get([tu, obj.name(at)]);
      if (va === undefined || va === null) continue;
      const h = obj.text.get(section)!;
      const flags = obj.uint(h + 36);
      if (!(flags & COMDAT)) continue;
      // The rebuilt PKWARE pair has 4498 code bytes. Keep the entry
      // aligned, word-align the first two odd-sized routine boundaries
      // and pack the rest to reach the import jump run at 006b1344.
      // The optional archive build uses its own member boundaries.
      if (compact && 0x6b01b0 < va && va < 0x6b1344) {
        const alignment = va === 0x6b0330 || va === 0x6b05e0 ? 2 : 1;
        obj.put(h + 36, u32((flags & ~0xf00000) | (bitLength(alignment) << 20)));
        changed = true;
      }
      if (ALIGN.has(va)) {
        obj.put(h + 36, u32((flags & ~0xf00000) | (bitLength(ALIGN.get(va)!) << 20)));
        aligned.add(va);
        changed = true;
      }
      if (storage === 3) {
        if (aliases.has(va)) throw new ValueError(`Ambiguous function at ${format(va, "08x")}`);
        aliases.set(va, `_r${format(va, "06x")}`);
        obj.publish(at, aliases.get(va)!);
        changed = true;
      }
    }
    if (changed) {
      path = out.join(tu + ".obj");
      obj.write(path);
    }
    result.push(path);
  }
  const common = new CIntSet();
  // dict_keys & dict_keys walks the smaller view
  const [walk, other] = targets.size > ALIGN.size ? [ALIGN, targets] : [targets, ALIGN];
  for (const va of walk.keys()) if ((other as Map<number, unknown>).has(va)) common.add(va);
  const missing = common.difference(aligned);
  if (missing.size) throw new ValueError(`Unresolved alignment anchors ${repr(missing)}`);
  return [result, aliases];
}

export function* archive(path: Path): Generator<[string, Buffer]> {
  const data0 = path.read_bytes();
  if (!data0.subarray(0, 8).equals(b("!<arch>\n"))) throw new ValueError(`Invalid COFF library ${path}`);
  let pos = 8;
  let strings: Buffer = Buffer.alloc(0);
  while (pos < data0.length) {
    if (!bytesEq(bslice(data0, pos + 58, pos + 60), b("\x60\n"))) {
      throw new ValueError(`Invalid member header at ${format(pos, "#x")} in ${path}`);
    }
    let name = strip(decode(bslice(data0, pos, pos + 16), "ascii"));
    const field = strip(decode(bslice(data0, pos + 48, pos + 58), "latin1"), " \t\n\r\x0b\x0c");
    if (!name || !/^[0-9]+$/.test(field) || int(field) > data0.length - pos - 60) {
      throw new ValueError(`Invalid member size or name at ${format(pos, "#x")} in ${path}`);
    }
    const size = int(field);
    const data = bslice(data0, pos + 60, pos + 60 + size);
    pos += 60 + size + (size & 1);
    if (name === "//") strings = data;
    else if (name !== "/") {
      if (name.startsWith("/")) {
        if (!isdigit(name.slice(1)) || int(name.slice(1)) >= strings.length) {
          throw new ValueError(`Invalid long name index ${name} in ${path}`);
        }
        const off = int(name.slice(1));
        name = decode(bslice(strings, off, indexZero(strings, off)), "ascii");
      }
      yield [new Path(name.replace(/\/+$/, "")).name.toLowerCase(), data];
    }
  }
}

/** LINK lists a resolved weak name under the fallback's member in the map. */
export function linked_alias(raw: Uint8Array, addresses: Map<string, string>): boolean {
  const obj = new Object(raw);
  for (const [at, , section, , storage, aux] of obj.symbols()) {
    if (storage !== 105 || section || aux !== 1 || obj.uint(at + 22) !== 3) continue;
    const alias = obj.name(at);
    const index = obj.uint(at + 18);
    if (index >= obj.count) throw new ValueError(`Invalid weak fallback index for ${alias}`);
    const target = obj.name(obj.table + 18 * index);
    if (addresses.has(alias) && addresses.get(alias) === addresses.get(target)) return true;
  }
  return false;
}

/** Use members actually selected by the native link. Prefer the order in libmap. */
export function runtime_objects(
  lib: Path,
  native_map: string,
  libmap: Iterable<Record<string, string | null>>,
  directory: Path,
  extended = false,
): [Path[], string[]] {
  const libmapRows = [...libmap];
  const linked = [...new Set<string>(findall(/\blibcmt:(\w+\.obj)/, native_map.toLowerCase()))];
  const addresses = new Map<string, string>(
    findall(/^ 0001:\w+\s+(\S+)\s+(\w+)\s+f\s+libcmt:\w+\.obj\s*$/gim, native_map) as [string, string][],
  );
  const aliases: string[] = [];
  const members = new Map<string, Buffer[]>();
  for (const [name, raw] of archive(lib)) {
    if (directive_member(raw) && linked_alias(raw, addresses)) {
      aliases.push(name);
      getdefault(members, name, () => []).push(raw);
    }
    if (linked.includes(name) && raw[0] === 0x4c && raw[1] === 0x01 && struct.unpack_from("<H", raw, 2)[0]) {
      getdefault(members, name, () => []).push(raw);
    }
  }
  const known = libmapRows.map((row) => row["tu"]!.split("/").at(-1)!.toLowerCase() + ".obj");
  const order = [...new Set([...known.filter((name) => linked.includes(name)), ...linked])];
  const paths: Path[] = [];
  let names: string[] = [];
  const by_member = new Map<string, string[]>();
  [...order, ...aliases].forEach((name, number) => {
    let variants = getdefault(members, name, () => []);
    // Some VC8 archives also hold tiny directive-only members of the same name.
    if (variants.length > 1) variants = variants.filter((raw) => raw.includes(b(".text\0\0\0")));
    if (variants.length !== 1 || !fullmatch(/\w+\.obj/, name)) {
      throw new ValueError(`Cannot select one runtime member for ${name}`);
    }
    const obj = new Object(variants[0]);
    const keys = obj.split_asm(number);
    const local = new Map<number, number>();
    for (const [at, value, sec, kind, storage] of obj.symbols()) {
      if (!obj.text.has(sec) || keys.has(sec) || value) continue;
      if (storage === 2) keys.set(sec, obj.name(at));
      else if (storage === 3 && kind === 32 && !local.has(sec)) local.set(sec, at);
    }
    for (const sec of sorted(obj.text.keys())) {
      if (!keys.has(sec) && local.has(sec)) {
        keys.set(sec, `_c${format(names.length, "05d")}`);
        obj.publish(local.get(sec)!, keys.get(sec)!);
      }
      if (keys.has(sec)) {
        names.push(keys.get(sec)!);
        getdefault(by_member, name, () => []).push(keys.get(sec)!);
      }
    }
    obj.write(directory.join(name));
    paths.push(directory.join(name));
  });
  if (extended) {
    // Changing the archive itself changes symbol selection. Only change
    // the order file, leaving archive and private name order stable.
    const starts = new Map<string, number>([...EXTRA_MEMBERS].map(([k, v]) => [k + ".obj", v]));
    for (const row of libmapRows) {
      const key = row["tu"]!.split("/").at(-1)!.toLowerCase() + ".obj";
      if (!starts.has(key)) starts.set(key, int(row["start"]!, 16));
    }
    names = sorted(by_member.keys(), (member) => at_(starts, member)).flatMap((member) => by_member.get(member)!);
  }
  return [paths, names];
}
