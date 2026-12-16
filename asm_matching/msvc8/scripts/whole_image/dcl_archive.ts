// Optional matching x86 PKWARE archive supplied locally by the builder.
//
// Use the member functions in place of the VC8 equivalents, with the same
// compiled tables and C++ call sites. No part of the reference is a linker
// input here. Check the existing instructions, types of references, targets
// and addends before allowing an archive into the local diagnostic build.

import { run, response } from "./build.ts";
import * as coff from "./coff.ts";
import * as compare from "./compare.ts";
import { evidence, reference, relocations } from "./compare.ts";
import * as debug_directory from "./debug_directory.ts";
import * as layout from "./layout.ts";
import * as metadata from "./metadata.ts";
import * as package_resources from "./package_resources.ts";
import * as pkware from "./pkware.ts";
import * as records from "./records.ts";
import {
  ArgumentParser,
  DictReader,
  KeyError,
  Path,
  ValueError,
  at,
  b,
  bslice,
  bytesEq,
  environ,
  eq,
  floordiv,
  int,
  print,
  repr,
  runMain,
  sha256hex,
  sorted,
  splitlines,
  str,
  strip,
  struct,
  u32,
} from "./std.ts";
import { fingerprint } from "./unwind.ts";

const DOC = `Optional matching x86 PKWARE archive supplied locally by the builder.

Use the member functions in place of the VC8 equivalents, with the same
compiled tables and C++ call sites. No part of the reference is a linker
input here. Check the existing instructions, types of references, targets
and addends before allowing an archive into the local diagnostic build.
`;

type Ref = [number, number, string];
type Content = [Buffer, Ref[]];

function keysOf(m: Map<any, any> | Record<string, unknown>): Set<unknown> {
  return new Set(m instanceof Map ? m.keys() : Object.keys(m));
}

function startsWith(data: Uint8Array, prefix: Uint8Array): boolean {
  return data.length >= prefix.length && bytesEq(data.subarray(0, prefix.length), prefix);
}

/** zip(a, b, strict=True) */
function zipStrict<A, B>(a: readonly A[], c: readonly B[]): [A, B][] {
  if (a.length !== c.length) {
    throw new ValueError(
      a.length > c.length
        ? "zip() argument 2 is shorter than argument 1"
        : "zip() argument 2 is longer than argument 1",
    );
  }
  return a.map((x, i) => [x, c[i]]);
}

export function members(path: Path): Map<string, coff.Object> {
  const wanted = new Set(evidence("prebuilt").map((row: any) => row["object"] as string));
  const files = new Map<string, coff.Object>();
  for (const [name, payload] of coff.archive(path)) {
    if (!wanted.has(name)) continue;
    if (files.has(name)) throw new ValueError(`Ambiguous ${name} in ${str(path)}`);
    files.set(name, new coff.Object(payload));
  }
  if (!eq(new Set(files.keys()), wanted)) {
    throw new ValueError(`${str(path)} must contain both ${repr(sorted(wanted))}`);
  }
  return files;
}

/** Extend just the COFF string table. Symbol numbers stay stable. */
export function rename(obj: coff.Object, at_: number, name: string): void {
  const table = obj.table + obj.count * 18;
  const size = obj.uint(table);
  if (table + size !== obj.data.length) throw new ValueError("Unrecognized COFF string table");
  obj.data = Buffer.concat([obj.data, Buffer.from(name, "ascii"), Buffer.from([0])]);
  obj.put(table, obj.data.length - table);
  struct.pack_into("<II", obj.data, at_, 0, size);
}

export function definitions(obj: coff.Object, names: Map<string, string>): Map<number, [number, string]> {
  const sections = new Map<number, [number, string]>();
  for (const [at_, value, sec, , storage] of obj.symbols()) {
    const name = obj.name(at_);
    if (value || !obj.text.has(sec) || !names.has(name)) continue;
    if (sections.has(sec) || (storage !== 2 && storage !== 3)) {
      throw new ValueError(`Unexpected COFF definition for ${name}`);
    }
    sections.set(sec, [at_, names.get(name) as string]);
  }
  if (
    sections.size !== names.size ||
    !eq(new Set(sections.keys()), new Set(obj.text.keys())) ||
    !eq(new Set([...sections.values()].map(([, key]) => key)), new Set(names.values()))
  ) {
    throw new ValueError("Expected the eight separate .text sections of each original DCL member");
  }
  return sections;
}

/** Identify the member's data label by its own compiled initializer. */
export function table_at(obj: coff.Object, at_: number, tables: Map<string, Buffer>): string {
  const [off, sec] = struct.unpack_from("<Ih", obj.data, at_ + 8);
  if (!(1 <= sec && sec <= obj.headers.length) || obj.text.has(sec)) {
    throw new ValueError(`Invalid definition of ${obj.name(at_)}`);
  }
  const header = obj.headers[sec - 1];
  const start = obj.uint(header + 20);
  const size = obj.uint(header + 16);
  if (!start || off >= size || start + size > obj.data.length) {
    throw new ValueError(`Unbacked DCL data at ${obj.name(at_)}`);
  }
  const data = bslice(obj.data, start + off, start + size);
  const matches = [...tables].filter(([, raw]) => raw.length && startsWith(data, raw)).map(([name]) => name);
  if (matches.length !== 1) throw new ValueError(`Ambiguous or unknown DCL table at ${obj.name(at_)}`);
  return matches[0];
}

/**
 * Give the eight existing COMDATs their C++ order keys.
 *
 * No instructions or relocation fields in .text are changed. A local
 * reference to a table becomes an undefined reference to the corresponding
 * VC8 table. The original COFF addends remain part of the byte check.
 */
export function bind(obj: coff.Object, names: Map<string, string>, tables: Map<string, Buffer>): Map<string, Content> {
  const sections = definitions(obj, names);
  const externals = new Map<string, number>();
  for (const [sec, [at_, key]] of sections) {
    const h = obj.text.get(sec) as number;
    const flags = obj.uint(h + 36);
    if (!(flags & coff.COMDAT) || !(flags & 0x20)) throw new ValueError(`Expected a code COMDAT for ${key}`);
    obj.put(h + 36, u32((flags & ~0xf00000) | 0x500000));
    rename(obj, at_, key);
    struct.pack_into("<HB", obj.data, at_ + 14, 32, 2);
  }
  for (const sec of sections.keys()) {
    const h = obj.text.get(sec) as number;
    const n = obj.uint(h + 32) & 65535;
    for (let i = 0; i < n; i++) {
      const rel = obj.uint(h + 24) + i * 10;
      const [pos, idx, kind] = struct.unpack_from("<IIH", obj.data, rel);
      if (idx >= obj.count || pos + 4 > obj.uint(h + 16)) throw new ValueError("Out-of-bounds DCL relocation");
      const target = obj.table + 18 * idx;
      if (kind === 6) {
        // DIR32
        const key = table_at(obj, target, tables);
        if (!externals.has(key)) externals.set(key, obj.external(key));
        obj.put(rel + 4, externals.get(key) as number);
      } else if (kind === 20) {
        // REL32, to an entry in this member
        const [value, other] = struct.unpack_from("<Ih", obj.data, target + 8);
        if (value || (other && !sections.has(other))) throw new ValueError(`Unknown DCL call to ${obj.name(target)}`);
        if (other) obj.put(rel + 4, floordiv(at(sections, other)[0] - obj.table, 18));
      } else {
        throw new ValueError(`Unsupported DCL relocation ${kind}`);
      }
    }
  }
  // Use only the code. In particular, omit old default-library directives,
  // debug sections, and the data we just identified in the project.
  obj.headers.forEach((h, i) => {
    const sec = i + 1;
    if (!sections.has(sec)) {
      obj.discard(sec);
      // Keep incompatible section characteristics in distinct
      // namespaces, even on sections marked for removal.
      obj.data.write(
        obj
          .uint(h + 36)
          .toString(16)
          .padStart(8, "0"),
        h,
        8,
        "ascii",
      );
    }
  });
  // LINK still checks an external definition on a discarded section.
  // Keep such labels local so two members cannot define a table twice.
  for (const [at_, , sec, , cls] of obj.symbols()) {
    if (sec > 0 && !sections.has(sec) && cls === 2) obj.data[at_ + 16] = 3;
  }
  if (!eq(obj.original, obj.code())) throw new ValueError("DCL member text changed");
  const out = new Map<string, Content>();
  for (const [s, [, key]] of sections) out.set(key, fingerprint(obj, s) as Content);
  return out;
}

/**
 * Resolve each member in memory for comparison only. LINK resolves
 * the original relocation records again when it produces the image.
 */
export function validate(
  contents: Map<string, Content>,
  addresses: Map<string, number>,
  limits: Map<number, number>,
  original: any,
  fixups: Set<number>,
): void {
  for (const [key, [body, refs]] of contents) {
    const start = at(addresses, key);
    if (body.length !== at(limits, start) - start) {
      throw new ValueError(`Wrong DCL size at ${start.toString(16).padStart(8, "0")}: ${body.length} bytes`);
    }
    const staged = Buffer.from(body);
    const cells = new Set<number>();
    let last = 0;
    for (const [pos, kind, target] of refs) {
      if (pos < last || pos + 4 > body.length || (kind !== 6 && kind !== 20)) {
        throw new ValueError(`Unexpected reference at ${(start + pos).toString(16).padStart(8, "0")}`);
      }
      last = pos + 4;
      if (!addresses.has(target)) throw new ValueError(`Unknown DCL target ${target}`);
      let value = (addresses.get(target) as number) + struct.unpack_from("<I", body, pos)[0];
      if (kind === 20) value -= start + pos + 4;
      else cells.add(start + pos);
      struct.pack_into("<I", staged, pos, value >>> 0);
    }
    const limit = at(limits, start);
    if (!eq(cells, new Set([...fixups].filter((addr) => start <= addr && addr < limit)))) {
      throw new ValueError(`Wrong DCL fixups at ${start.toString(16).padStart(8, "0")}`);
    }
    if (!bytesEq(staged, original.get_data(start - 0x400000, body.length))) {
      throw new ValueError(`Library differs from the original DCL at ${start.toString(16).padStart(8, "0")}`);
    }
  }
}

export function names_by_member(): Map<string, Map<string, string>> {
  const keys = new Map<number, string>();
  for (const [name, va] of pkware.functions()) keys.set(va, name);
  const names = new Map<string, Map<string, string>>();
  for (const row of evidence("prebuilt")) {
    const member = row["object"] as string;
    if (!names.has(member)) names.set(member, new Map());
    (names.get(member) as Map<string, string>).set(row["symbol"] as string, at(keys, int(row["start"] as string, 16)));
  }
  return names;
}

/** Read exactly the compiled tables used by this particular native link. */
export function inputs(directory: Path): [string[], Map<string, [number, Path]>] {
  const args = splitlines(directory.join("link.rsp").read_text("ascii")).map((line) => strip(line, '"'));
  const groups = new Map<string, [number, Path]>();
  args.forEach((arg, i) => {
    if (arg.toLowerCase().endsWith(".obj")) {
      const path = new Path(arg);
      if (path.parent.name.toLowerCase() === "pkware" && keysOf(pkware.GROUPS).has(path.stem)) {
        if (groups.has(path.stem)) throw new ValueError(`Duplicate input for ${path.stem}`);
        groups.set(path.stem, [i, path]);
      }
    }
  });
  if (!eq(new Set(groups.keys()), keysOf(pkware.GROUPS))) {
    throw new ValueError("Run the VC8 whole-image build before the optional archive link");
  }
  return [args, groups];
}

type TableRecord = [string, Buffer, number];

export function tables(
  directory: Path,
  groups: Map<string, [number, Path]>,
): [Map<string, number>, Map<string, Map<string, Buffer>>, Map<string, TableRecord[]>] {
  const expected = new Map<string, number>();
  const text = directory.parent.join("probes/initialized/parts.tsv").read_text("latin1");
  for (const r of DictReader(text, "\t")) {
    const target = int(r["target"] as string, 16);
    if (0x74b618 <= target && target < 0x74be60) expected.set(r["order_key"] as string, target);
  }
  if (expected.size !== 16) throw new ValueError("Unexpected set of compression tables");
  const by_group = new Map<string, TableRecord[]>();
  const by_member = new Map<string, Map<string, Buffer>>([
    ["explode.obj", new Map()],
    ["implode.obj", new Map()],
  ]);
  for (const [group, [, path]] of groups) {
    const obj = new coff.Object(path.read_bytes());
    for (const [at_, v, s, , storage] of obj.symbols()) {
      if (v || s <= 0 || storage !== 2) continue;
      const name = obj.name(at_);
      if (!expected.has(name)) continue;
      const h = obj.headers[s - 1];
      if (!bytesEq(obj.data.subarray(h, h + 5), b(".data")) || obj.uint(h + 32) & 65535) {
        throw new ValueError(`Expected a literal DCL table at ${name}`);
      }
      const [raw] = fingerprint(obj, s) as Content;
      const who = (expected.get(name) as number) < 0x74bab0 ? "explode.obj" : "implode.obj";
      const mine = by_member.get(who) as Map<string, Buffer>;
      if (mine.has(name)) throw new ValueError(`Duplicate DCL table ${name}`);
      if (!by_group.has(group)) by_group.set(group, []);
      (by_group.get(group) as TableRecord[]).push([name, raw, obj.uint(h + 36)]);
      mine.set(name, raw);
    }
  }
  const union = new Set<string>();
  for (const m of by_member.values()) for (const k of m.keys()) union.add(k);
  if (!eq(union, new Set(expected.keys()))) throw new ValueError("Incomplete compiler table set");
  return [expected, by_member, by_group];
}

export function prepare(
  path: Path,
  directory: Path,
): [string[], Map<string, [number, Path]>, Map<string, Map<string, Buffer>>, Map<string, coff.Object>] {
  const [args, groups] = inputs(directory);
  const [addresses, initializers] = tables(directory, groups);
  for (const [k, v] of pkware.functions()) addresses.set(k, v);
  const names = names_by_member();
  const lib = members(path);
  const contents = new Map<string, Content>();
  for (const [name, obj] of lib) {
    for (const [k, v] of bind(obj, at(names, name), at(initializers, name))) contents.set(k, v);
  }
  const limits = new Map<number, number>();
  for (const row of evidence("audit")) {
    const start = int(row["start"] as string, 16);
    if (0x6b01b0 <= start && start < 0x6b1344) limits.set(start, int(row["end"] as string, 16));
  }
  const [, original] = reference();
  const sites = new Set<number>();
  for (const r of relocations(original)) if (0x2b01b0 <= r && r < 0x2b1344) sites.add(r + 0x400000);
  validate(contents, addresses, limits, original, sites);
  return [args, groups, initializers, lib];
}

/** Preserve even the first table's alignment at the block boundary. */
export function table_object(recs: TableRecord[]): coff.Object {
  const obj = metadata.pack(recs.map(([name, raw]) => [name, b(".data"), raw, []]));
  for (const [h, [, , flags]] of zipStrict(obj.headers, recs)) {
    if (u32(flags & ~0xf00000) !== u32(obj.uint(h + 36) & ~0xf00000)) {
      throw new ValueError("Unexpected table section characteristics");
    }
    obj.put(h + 36, flags);
  }
  return obj;
}

/** Take only the table definitions from a single ordinary VC8 object. */
export function source_tables(path: Path, expected: Map<string, Buffer>): coff.Object {
  const obj = new coff.Object(path.read_bytes());
  for (const [key, raw] of expected) {
    const sec = records.section_for(obj, key);
    const hdr = obj.headers[sec - 1];
    if (!bytesEq(obj.data.subarray(hdr, hdr + 5), b(".data")) || obj.uint(hdr + 32) & 65535) {
      throw new ValueError(`Not a literal table: ${key}`);
    }
    // The initialized probe leaves room for the two library notices.
    // The final layout already has the notices as separate contributions.
    obj.trim_zeros(sec, raw.length);
    if (!bytesEq((fingerprint(obj, sec) as Content)[0], raw)) throw new ValueError(`Changed compression table ${key}`);
  }
  for (const sec of obj.text.keys()) obj.discard(sec);
  for (const [at_, , sec, , storage] of obj.symbols()) {
    if (obj.text.has(sec) && storage === 2) obj.data[at_ + 16] = 3;
  }
  return obj;
}

/** Link code from the two archive members and tables from their two project units. */
export function replace(
  args: string[],
  groups: Map<string, [number, Path]>,
  tables_by_member: Map<string, Map<string, Buffer>>,
  lib: Map<string, coff.Object>,
  out: Path,
  base: Path,
): Path[] {
  const objdir = out.join("pkware");
  const source = base.parent.join("probes/initialized/obj", pkware.SOURCE);
  const paths: Path[] = [];
  for (const [member, obj] of sorted(lib, (item) => item[0])) {
    let dest = objdir.join(member);
    obj.write(dest);
    paths.push(dest);
    const data = source_tables(source.join(member), at(tables_by_member, member));
    dest = objdir.join(new Path(member).stem + "-tables.obj");
    data.write(dest);
    paths.push(dest);
  }
  const indices = sorted([...groups.values()].map(([i]) => i));
  if (indices.length !== 5 || paths.length !== 4) throw new ValueError("Unexpected compression input count");
  for (const [i, path] of zipStrict(indices.slice(0, -1), paths)) args[i] = str(path);
  args.splice(indices[indices.length - 1], 1);
  return paths;
}

/** Use the same VC8 command line apart from the replacement members. */
export function relink(args: (string | Path)[], dest: Path): void {
  dest.mkdir(true, true);
  debug_directory.fresh_pdb(dest);
  const cl = environ["VC8_NATIVE_CL"];
  if (cl === undefined) throw new KeyError(repr("VC8_NATIVE_CL"));
  const linker = new Path(cl).with_name("link.exe");
  const log = run([linker, response(dest.join("link.rsp"), args)], dest.join("link.log"), dest);
  if (log.includes("warning LNK"))
    throw new ValueError(`Unexpected archive link warning in ${str(dest.join("link.log"))}`);
  pkware.verify(dest);
}

/** Relink in a separate output tree. The verified VC8 build stays intact. */
export function link_archive(path: Path, out: Path): void {
  const base = out.join("layout");
  const [args, groups, table_data, lib] = prepare(path, base);
  const root = out.join("with-archive");
  const dest = root.join("layout");
  replace(args, groups, table_data, lib, dest, base);
  print("Linking two cdecl archive members with 15 tables from the two VC8 project objects");
  relink(args, dest);
  const raw = dest.join("Game.exe").read_bytes();
  const built = compare.read_pe(raw);
  const [, original] = reference();
  const report = compare.compare(dest);
  debug_directory.verify({ out: dest }, original, built);
  layout.verify_result(report, original, built);
  if (!bytesEq(built.get_data(0x2b01b0, 4500), original.get_data(0x2b01b0, 4500))) {
    throw new ValueError("Linked DCL contributions or padding differ");
  }
  compare.require_exact_sections(report, ".text", ".reloc");
  if (!eq(relocations(original), relocations(built))) throw new ValueError("DCL placement changed the relocation set");
  package_resources.main(root);
  root.join("archive.sha256").write_text(sha256hex(path.read_bytes()) + "\n", "ascii");
}

runMain(import.meta.url, () => {
  const parser = new ArgumentParser(DOC);
  parser.add_argument("library", { type: Path, help: "Local licensed x86 IMPLODE.LIB" });
  parser.add_argument("--out", { type: Path, default: compare.OUTPUT, help: "Existing whole-image build directory" });
  const options = parser.parse_args();
  link_archive(options.library.resolve(), options.out.resolve());
});
