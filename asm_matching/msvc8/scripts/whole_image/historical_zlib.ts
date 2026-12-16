// Compile the upstream C release with VC8 and check it against the nine ordered Storm objects.
//
// These are alternate inputs for the whole-image experiment only. Keep the
// project's tables and decorated names. Five extra one-byte project functions
// have no counterpart in the C sources.

import { gunzipSync } from "node:zlib";

import * as build from "./build.ts";
import * as coff from "./coff.ts";
import * as compare from "./compare.ts";
import * as contributions from "./contributions.ts";
import * as dcl_archive from "./dcl_archive.ts";
import {
  KeyError,
  Path,
  PyDict,
  PyError,
  PySet,
  ValueError,
  at,
  bslice,
  bytesEq,
  eq,
  format,
  repr,
  sorted,
  str,
  struct,
  unpack1,
} from "./std.ts";

function environ(name: string): string {
  const v = process.env[name];
  if (v === undefined) throw new KeyError(repr(name));
  return v;
}

function listIndex<T>(items: T[], x: T): number {
  const i = items.findIndex((k) => eq(k, x));
  if (i < 0) throw new ValueError(`${repr(x)} is not in list`);
  return i;
}

// ---------------------------------------------------------------------------
// The part of tarfile that reading a gzip-compressed archive needs.

export class ReadError extends PyError {
  get pyType(): string {
    return "tarfile.ReadError";
  }
}

const BLOCK = 512;
const REGULAR_TYPES = new Set(["0", "\0", "7", "S"]);
const GNU_TYPES = new Set(["L", "K", "S"]);
const SUPPORTED_TYPES = new Set(["0", "\0", "1", "2", "5", "6", "7", "3", "4", "L", "K", "S"]);

export interface TarMember {
  name: string;
  type: string;
  size: number;
  offset_data: number;
  isreg(): boolean;
  isdir(): boolean;
}

class HeaderError extends Error {
  kind: "empty" | "truncated" | "eof" | "invalid";
  constructor(kind: "empty" | "truncated" | "eof" | "invalid", message: string) {
    super(message);
    this.kind = kind;
  }
}

/** tarfile's nts(): the bytes up to the first NUL, decoded. */
function nts(field: Buffer): string {
  const z = field.indexOf(0);
  return decodeName(z < 0 ? field : field.subarray(0, z));
}

/** utf-8 with surrogateescape, as tarfile decodes names on POSIX. */
function decodeName(data: Buffer): string {
  try {
    return new TextDecoder("utf-8", { fatal: true }).decode(data);
  } catch {
    let out = "";
    let i = 0;
    while (i < data.length) {
      let ok = false;
      for (let n = 1; n <= 4 && i + n <= data.length; n++) {
        try {
          out += new TextDecoder("utf-8", { fatal: true }).decode(data.subarray(i, i + n));
          i += n;
          ok = true;
          break;
        } catch {
          // a longer sequence or an escaped byte
        }
      }
      if (!ok) {
        out += String.fromCharCode(0xdc00 + data[i]);
        i++;
      }
    }
    return out;
  }
}

/** tarfile's nti(): an octal or base-256 number field. */
function nti(field: Buffer): number {
  if (field[0] === 0o200 || field[0] === 0o377) {
    let n = 0n;
    for (let i = 0; i < field.length - 1; i++) n = (n << 8n) + BigInt(field[i + 1]);
    if (field[0] === 0o377) n = -(256n ** BigInt(field.length - 1) - n);
    return Number(n);
  }
  const text = nts(field).trim() || "0";
  if (!/^[+-]?[0-7]+(_[0-7]+)*$/.test(text)) throw new HeaderError("invalid", "invalid header");
  return parseInt(text.replace(/_/g, ""), 8);
}

function checksums(header: Buffer): [number, number] {
  let unsigned = 256;
  let signed = 256;
  for (let i = 0; i < BLOCK; i++) {
    if (i >= 148 && i < 156) continue;
    unsigned += header[i];
    signed += header[i] >= 128 ? header[i] - 256 : header[i];
  }
  return [unsigned, signed];
}

function frombuf(header: Buffer): { name: string; type: string; size: number; linkname: string } {
  if (header.length === 0) throw new HeaderError("empty", "empty header");
  if (header.length !== BLOCK) throw new HeaderError("truncated", "truncated header");
  if (header.every((c) => c === 0)) throw new HeaderError("eof", "end of file header");
  const chksum = nti(header.subarray(148, 156));
  if (!checksums(header).includes(chksum)) throw new HeaderError("invalid", "bad checksum");
  let name = nts(header.subarray(0, 100));
  let type = String.fromCharCode(header[156]);
  const size = nti(header.subarray(124, 136));
  const linkname = nts(header.subarray(157, 257));
  const prefix = nts(header.subarray(345, 500));
  if (type === "\0" && name.endsWith("/")) type = "5";
  if (type === "5") name = name.replace(/\/+$/, "");
  if (prefix && !GNU_TYPES.has(type)) name = prefix + "/" + name;
  return { name, type, size, linkname };
}

function paxRecords(data: Buffer): Map<string, string> {
  const out = new Map<string, string>();
  let pos = 0;
  while (pos < data.length && data[pos] !== 0) {
    const space = data.indexOf(0x20, pos);
    if (space < 0) throw new HeaderError("invalid", "invalid header");
    const length = parseInt(data.subarray(pos, space).toString("latin1"), 10);
    if (!(length > 0)) throw new HeaderError("invalid", "invalid header");
    const record = data.subarray(space + 1, pos + length - 1);
    const eqAt = record.indexOf(0x3d);
    if (eqAt < 0) throw new HeaderError("invalid", "invalid header");
    out.set(decodeName(record.subarray(0, eqAt)), decodeName(record.subarray(eqAt + 1)));
    pos += length;
  }
  return out;
}

/** tarfile.open(path, "r:gz"): every member, in archive order. */
export class TarFile {
  data: Buffer;
  members: TarMember[] = [];

  constructor(archive: Path) {
    const raw = archive.read_bytes();
    if (raw.length < 2 || raw[0] !== 0x1f || raw[1] !== 0x8b) throw new ReadError("not a gzip file");
    try {
      this.data = gunzipSync(raw);
    } catch (e: any) {
      throw new ReadError(e.message);
    }
    this.load();
  }

  private load(): void {
    let offset = 0;
    let pending: Map<string, string> = new Map();
    let longname: string | null = null;
    for (;;) {
      const start = offset;
      let h: ReturnType<typeof frombuf>;
      try {
        h = frombuf(this.data.subarray(offset, offset + BLOCK));
      } catch (e) {
        if (!(e instanceof HeaderError)) throw e;
        if (e.kind === "eof") break;
        if (start === 0) throw new ReadError(e.kind === "empty" ? "empty file" : e.message);
        break;
      }
      offset += BLOCK;
      const blocks = Math.ceil(h.size / BLOCK) * BLOCK;
      if (h.type === "L" || h.type === "K") {
        const body = this.data.subarray(offset, offset + h.size);
        offset += blocks;
        if (h.type === "L") longname = nts(body);
        continue;
      }
      if (h.type === "x" || h.type === "g") {
        const records = paxRecords(this.data.subarray(offset, offset + h.size));
        offset += blocks;
        if (h.type === "x") pending = records;
        continue;
      }
      let name = h.name;
      let size = h.size;
      if (longname !== null) name = longname;
      if (pending.has("path")) name = pending.get("path")!;
      if (pending.has("size")) size = parseInt(pending.get("size")!, 10);
      longname = null;
      pending = new Map();
      const type = h.type;
      if (type === "5") name = name.replace(/\/+$/, "");
      const member: TarMember = {
        name,
        type,
        size,
        offset_data: offset,
        isreg: () => REGULAR_TYPES.has(type),
        isdir: () => type === "5",
      };
      this.members.push(member);
      if (REGULAR_TYPES.has(type) || !SUPPORTED_TYPES.has(type)) offset += Math.ceil(size / BLOCK) * BLOCK;
    }
  }

  /** getmember(name): the last member of that name. */
  getmember(name: string): TarMember {
    const key = name.replace(/\/+$/, "");
    for (let i = this.members.length - 1; i >= 0; i--) {
      if (this.members[i].name === key) return this.members[i];
    }
    throw new KeyError(repr(`filename ${repr(name)} not found`));
  }

  /** extractfile(member).read() */
  extractfile(member: TarMember): Buffer {
    return bslice(this.data, member.offset_data, member.offset_data + member.size);
  }
}

// ---------------------------------------------------------------------------

/** Read only regular source files out of the previously hash-checked tarball. */
export function sources(archive: Path, folder: Path): void {
  folder.mkdir(false, true);
  const files = new Map<string, Buffer>();
  for (const p of build.REPO.join("3rdparty/zlib").iterdir()) {
    if (p.suffix === ".c" || p.suffix === ".h") files.set(p.name, p.read_bytes());
  }
  if (files.size !== 16) throw new ValueError("Unexpected project zlib inventory");
  const tar = new TarFile(archive);
  for (const name of sorted(new Set([...files.keys(), "deflate.c", "trees.c", "deflate.h", "trees.h"]))) {
    const item = tar.getmember("zlib-1.2.8/" + name);
    if (!item.isreg()) throw new ValueError(`Expected zlib source: ${name}`);
    const data = tar.extractfile(item);
    if (files.has(name) && !bytesEq(data, files.get(name)!)) {
      throw new ValueError(`Project and archived zlib disagree on ${name}`);
    }
    folder.join(name).write_bytes(data);
  }
}

export function compile_unit(name: string, work: Path): coff.Object {
  const source = work.join("src", name + ".c");
  const output = work.join(name + ".obj");
  build.run(
    [
      environ("VC8_NATIVE_CL"),
      "/nologo",
      "/c",
      "/MT",
      "/W1",
      "/Z7",
      "/O2",
      "/Oy-",
      "/Ob2",
      "/GS",
      "/Gy",
      "/DWIN32",
      "/DNDEBUG",
      "/D_WINDOWS",
      "/Gr",
      "/Fo" + str(output),
      source,
    ],
    output.with_suffix(".log"),
    work,
  );
  return new coff.Object(output.read_bytes());
}

export function functions(obj: coff.Object): Map<string, number> {
  const result = new Map<number, string>();
  for (const [i, value, s, t, , aux] of obj.symbols()) {
    if (t === 32 && obj.text.has(s) && !aux && !value) {
      if (result.has(s)) throw new ValueError(`Multiple labels for ${obj.name(i)}`);
      result.set(s, obj.name(i));
    }
  }
  if (new Set(result.values()).size !== result.size) throw new ValueError("Duplicate zlib function name");
  return new Map([...result].map(([s, k]) => [k, s]));
}

export function cname(name: string): string {
  if (name.startsWith("@")) {
    const rest = name.slice(1);
    const i = rest.lastIndexOf("@");
    return i < 0 ? rest : rest.slice(0, i);
  }
  return name.startsWith("_") ? name.slice(1) : name;
}

export type Ref = [number, string, number, number, number, number, number];

export function* refs(obj: coff.Object, section: number): Generator<[number, Ref]> {
  const h = obj.headers[section - 1];
  let j = 0;
  for (const [offset, index, kind] of contributions.relocation_list(obj, h)) {
    const sym = obj.table + 18 * index;
    const addend = obj.uint(obj.uint(h + 20) + offset);
    const [value, owner, , storage] = struct.unpack_from("<IhHB", obj.data, sym + 8) as number[];
    yield [offset, [kind, obj.name(sym), addend, value, owner, storage, obj.uint(h + 24) + 10 * j + 4]];
    j++;
  }
}

export function body(obj: coff.Object, section: number): Buffer {
  const h = obj.headers[section - 1];
  const start = obj.uint(h + 20);
  const size = obj.uint(h + 16);
  let code = bslice(obj.data, start, start + size);
  for (const [off] of refs(obj, section)) {
    if (off + 4 <= code.length) code.fill(0, off, off + 4);
    else code = Buffer.concat([code.subarray(0, Math.min(off, code.length)), Buffer.alloc(4)]);
  }
  return code;
}

export type Pair = [string, number, string];

export function pair_functions(
  unit: string,
  rows: Record<string, string | null>[],
  old: coff.Object,
  neu: coff.Object,
): Map<number, Pair> {
  const before = functions(old);
  const after = functions(neu);
  const names = new Map([...after.keys()].map((n) => [cname(n), n]));
  if (names.size !== after.size) throw new ValueError(`Ambiguous C names in ${unit}`);
  const pairs = new Map<number, Pair>();
  const keep = new Set<string>();
  for (const row of rows) {
    const name = (row["name"] as string).split("::").at(-1)!;
    const symbol = row["symbol"] as string;
    const key = before.has(symbol) ? symbol : "_r" + (row["start"] as string).replace(/^0+/, "");
    if (!before.has(key)) throw new KeyError(repr(key));
    const section = before.get(key)!;
    before.delete(key);
    if (!names.has(name)) {
      if (unit !== "trees" || !bytesEq(body(old, section), Buffer.from([0xc3]))) {
        throw new ValueError(`Missing C function ${unit}:${name}`);
      }
      keep.add(name);
      continue;
    }
    const sym = names.get(name)!;
    names.delete(name);
    pairs.set(at(after, sym), [key, section, sym]);
  }
  const extra = unit === "trees" ? new Set([2, 3, 4, 5, 6].map((i) => `tr_static_init${i}`)) : new Set<string>();
  if (before.size || names.size || !eq(keep, extra)) throw new ValueError(`Unexpected functions in ${unit}`);
  return pairs;
}

export type Choice = [string, number, number];

export function* targets(
  old: coff.Object,
  neu: coff.Object,
  pairs: Map<number, Pair>,
): Generator<[[string, boolean], Choice]> {
  const choices = new PyDict<[string, boolean], PySet<Choice>>();
  for (const [source, [label, ordered]] of pairs) {
    const previous = new Map(refs(old, ordered));
    if (!bytesEq(body(neu, source), body(old, ordered))) {
      throw new ValueError(`Different instruction bytes in ${label}`);
    }
    for (const [off, [t, name, add, value, owner]] of refs(neu, source)) {
      if (!previous.has(off)) throw new KeyError(repr(off));
      const [kind, target, prior, oldvalue, oldowner, storage] = previous.get(off)!;
      previous.delete(off);
      if (kind !== t) throw new ValueError(`Different relocation type in ${label} at ${format(off, "#x")}`);
      if (pairs.has(owner)) {
        if (oldowner !== pairs.get(owner)![1] || value + add !== oldvalue + prior) {
          throw new ValueError(`Different internal target in ${label} at ${format(off, "#x")}`);
        }
      } else {
        if (old.text.has(oldowner)) {
          throw new ValueError(`Unexpected reference into code at ${label}+${format(off, "#x")}`);
        }
        choices.setdefault([name, owner > 0], new PySet()).add([target, (prior - add) >>> 0, storage]);
      }
    }
    if (previous.size) throw new ValueError(`Extra references in ${label}`);
  }
  // Upstream sees one 8 KiB array. The project has eight consecutive
  // 1 KiB tables. Use the first one for all references with C addends.
  for (const [key, found] of choices) {
    let options = found;
    const [name] = key;
    if (name === "_crc_table") {
      const deltas = new Set([...options].map(([, delta]) => delta));
      const wanted = new Set([0, 1, 2, 3, 4, 5, 6, 7].map((i) => (-1024 * i) >>> 0));
      if (options.size !== 8 || !eq(deltas, wanted)) throw new ValueError("Different crc_table partition");
      options = new PySet([...options].filter((x) => x[0] === "_gdwCrc32Table0"));
    }
    const [target, delta, storage] = unpack1(options);
    if (delta !== (name === "_bl_order" ? 116 : 0)) throw new ValueError(`Unknown table subobject ${name}+${delta}`);
    yield [key, [target, delta, storage]];
  }
}

export function omit(obj: coff.Object, section: number): void {
  // VC8 diagnoses mismatched section flags even on unused contributions.
  // Keep buckets separate by their actual characteristics.
  obj.discard(section);
  const h = obj.headers[section - 1];
  obj.data.set(Buffer.from(format(obj.uint(h + 36), "08x"), "ascii"), h);
}

/** Translate symbols and relocation indices. Never adjust a code addend. */
export function bind(unit: string, old: coff.Object, neu: coff.Object, pairs: Map<number, Pair>): void {
  const redirect = new PyDict(targets(old, neu, pairs));
  const replaced = new Set([...pairs.values()].map(([, section]) => section));
  for (const [symAt, value, section, typ, storage, aux] of [...neu.symbols()]) {
    if (pairs.has(section) && !value && typ === 32 && !aux) {
      const [label, , symbol] = pairs.get(section)!;
      if (symbol !== neu.name(symAt)) throw new ValueError("Unexpected C definition");
      dcl_archive.rename(neu, symAt, label);
      neu.data[symAt + 16] = 2;
    } else if (section > 0 && !pairs.has(section) && storage === 2) {
      neu.data[symAt + 16] = 3;
    }
  }
  const aliases = new PyDict<[string, number], string>();
  const imports = new Map<string, number>();
  for (const section of pairs.keys()) {
    for (const [, [, name, , , owner, , index]] of [...refs(neu, section)]) {
      if (pairs.has(owner)) continue;
      let [target, delta, storage] = redirect.at([name, owner > 0]);
      if (storage !== 2 || delta) {
        if (!aliases.has([target, delta])) {
          const [value, s] = unpack1(
            [...old.symbols()]
              .filter(([i, , s, , , aux]) => !aux && s > 0 && old.name(i) === target)
              .map(([, v, s]) => [v, s] as [number, number]),
          );
          if (replaced.has(s) || value + delta >= old.uint(old.headers[s - 1] + 16)) {
            throw new ValueError(`Invalid table alias ${target}`);
          }
          const label = `_zc_${unit}_${aliases.size}`;
          old.external(label, s, value + delta);
          aliases.set([target, delta], label);
        }
        target = aliases.at([target, delta]);
      }
      if (!imports.has(target)) imports.set(target, neu.external(target));
      neu.put(index, imports.get(target)!);
    }
  }
  for (const [i, , s, , c] of [...neu.symbols()]) {
    const name = neu.name(i);
    if (s === 0 && c === 2 && redirect.has([name, false])) {
      const [target] = redirect.at([name, false]);
      if (name !== target) dcl_archive.rename(neu, i, target);
    }
  }
  for (let section = 1; section <= neu.headers.length; section++) {
    if (!pairs.has(section)) omit(neu, section);
  }
  // References from existing data tables to the replaced functions.
  const exported = new Map<string, number>();
  old.headers.forEach((h, j) => {
    const s = j + 1;
    if (replaced.has(s) || bytesEq(old.data.subarray(h, h + 6), Buffer.from(".debug")) || old.uint(h + 36) & 0x800) {
      return;
    }
    for (const [, [, name, , , owner, , index]] of [...refs(old, s)]) {
      if (replaced.has(owner)) {
        if (!exported.has(name)) exported.set(name, old.external(name));
        old.put(index, exported.get(name)!);
      }
    }
  });
  for (const [symAt, value, s, typ, c] of [...old.symbols()]) {
    if (replaced.has(s) && c === 2) {
      if (typ !== 32 || value) throw new ValueError(`Unknown zlib code label ${old.name(symAt)}`);
      old.data[symAt + 16] = 3;
    }
  }
  old.headers.forEach((h, j) => {
    const s = j + 1;
    if (replaced.has(s) || bytesEq(old.data.subarray(h, h + 6), Buffer.from(".debug"))) omit(old, s);
  });
  if (!eq(neu.code(), neu.original) || !eq(old.code(), old.original)) {
    throw new ValueError(`Modified instructions in ${unit}`);
  }
}

export const NOTICES: Map<string, Map<string, string>> = new Map([
  [
    "deflate",
    new Map([
      ["_deflate_copyright", "?deflate_copyright@deflate@zlib@_3rdparty@Storm@@3QBDB"],
      ["?my_version@?1??deflateInit2_@@9@9", "?my_version@deflate@zlib@_3rdparty@Storm@@3QBDB"],
    ]),
  ],
  ["inftrees", new Map([["_inflate_copyright", "?inflate_copyright@inftrees@zlib@_3rdparty@Storm@@3QBDB"]])],
]);

export function notice(obj: coff.Object, symbol: string): Buffer {
  const [value, s] = unpack1(
    [...obj.symbols()]
      .filter(([i, , s, , , aux]) => !aux && s > 0 && obj.name(i) === symbol)
      .map(([, v, s]) => [v, s] as [number, number]),
  );
  const start = obj.uint(obj.headers[s - 1] + 20) + value;
  const end = obj.data.indexOf(0, start);
  if (end < 0) throw new ValueError("subsection not found");
  return bslice(obj.data, start, end + 1);
}

/** Require the tree's notices to be what the C compile emits. */
export function notices(unit: string, neu: coff.Object): number {
  const table = NOTICES.get(unit);
  if (table === undefined) return 0;
  const tree = new coff.Object(build.CACHE.join("obj", "Source/Storm/3rdparty/zlib/" + unit + ".obj").read_bytes());
  for (const [symbol, key] of table) {
    if (!bytesEq(notice(neu, symbol), notice(tree, key))) {
      throw new ValueError(`The C compile disagrees with the notice ${key}`);
    }
  }
  return table.size;
}

export function replace(args: string[], dest: Path, inputs: Path): Map<string, number> {
  const folder = dest.join("zlib");
  folder.mkdir(false, true);
  sources(inputs.join("zlib-1.2.8.tar.gz"), folder.join("src"));
  const byunit = new Map<string, Record<string, string | null>[]>();
  for (const row of compare.m.evidence("funcmap")) {
    if ((row["tu"] as string).includes("/zlib/")) {
      const unit = (row["tu"] as string).split("/").at(-1)!;
      if (!byunit.has(unit)) byunit.set(unit, []);
      byunit.get(unit)!.push(row);
    }
  }
  const totals = new Map<string, number>();
  let checked = 0;
  for (const [unit, rows] of byunit) {
    const path = unpack1(args.map((arg) => new Path(arg)).filter((p) => p.name === unit + ".obj"));
    const old = new coff.Object(path.read_bytes());
    const neu = compile_unit(unit, folder);
    checked += notices(unit, neu);
    const pairs = pair_functions(unit, rows, old, neu);
    totals.set(unit, pairs.size);
    bind(unit, old, neu, pairs);
    const output = folder.join("zc_" + unit + ".obj");
    const replaced: string[] = [];
    if (unit === "trees") {
      const tables = folder.join("project", path.name);
      old.write(tables);
      replaced.push(str(tables));
    }
    if (unit === "trees" || unit === "adler32") neu.write(output);
    else output.write_bytes(contributions.attach(Buffer.from(neu.data), Buffer.from(old.data)));
    replaced.push(str(output));
    const index = listIndex(args, str(path));
    args.splice(index, 1, ...replaced);
  }
  const total = [...totals.values()].reduce((x, y) => x + y, 0);
  if (totals.size !== 9 || total !== 87 || checked !== 3) {
    throw new ValueError(`Unexpected C function inventory ${repr(totals)}`);
  }
  return totals;
}
