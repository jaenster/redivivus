// Group module fragments and libraries before the final VC8 link.
//
// The ordered groups are one solution for these compiler inputs. The record
// alone cannot identify the original source file or archive boundaries.

import * as build from "./build.ts";
import * as coff from "./coff.ts";
import * as contributions from "./contributions.ts";
import * as import_order from "./import_order.ts";
import {
  DictReader,
  IndexError,
  KeyError,
  Path,
  PyDict,
  PyError,
  PySet,
  ValueError,
  at,
  b,
  bslice,
  bytesEq,
  eq,
  here,
  int,
  repr,
  shutil,
  sorted,
  splitlines,
  str,
  struct,
  unpack1,
  zip,
} from "./std.ts";

export const HERE = here(import.meta.url);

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

function next<T>(items: Iterable<T>, pred: (x: T) => boolean): T {
  for (const x of items) if (pred(x)) return x;
  throw new PyError("StopIteration");
}

/** zip(..., strict=True) */
function zipStrict<A, B>(a: A[], b: B[]): [A, B][] {
  if (a.length !== b.length) {
    throw new ValueError(
      a.length > b.length
        ? "zip() argument 2 is shorter than argument 1"
        : "zip() argument 2 is longer than argument 1",
    );
  }
  return zip(a, b);
}

/** bytes.split() on ASCII whitespace */
function bsplitWs(data: Buffer): Buffer[] {
  const out: Buffer[] = [];
  let i = 0;
  const ws = (c: number) => c === 0x20 || (c >= 0x09 && c <= 0x0d);
  while (i < data.length) {
    while (i < data.length && ws(data[i])) i++;
    if (i >= data.length) break;
    let j = i;
    while (j < data.length && !ws(data[j])) j++;
    out.push(bslice(data, i, j));
    i = j;
  }
  return out;
}

function bsplit(data: Buffer, sep: number): Buffer[] {
  const out: Buffer[] = [];
  let start = 0;
  for (;;) {
    const i = data.indexOf(sep, start);
    if (i < 0) {
      out.push(bslice(data, start));
      return out;
    }
    out.push(bslice(data, start, i));
    start = i + 1;
  }
}

export function select(args: string[], name: string): [number, string] {
  return unpack1(args.map((k, i) => [i, k] as [number, string]).filter(([, k]) => new Path(k).name === name));
}

/** Match the ordinary module list in order, including repeated basenames. */
export function modules(args: string[], root: Path): Map<string, Path> {
  const entries = splitlines(root.join("modules.tsv").read_text("utf-8")).map((line) => {
    const parts = line.split("\t");
    if (parts.length < 2) throw new IndexError("list index out of range");
    return parts[1];
  });
  const objects = args.filter((k) => k.endsWith(".obj")).map((k) => new Path(k));
  const first = next(
    objects.map((x, i) => [i, x] as [number, Path]),
    ([, x]) => x.name === "inspectorreport.il.obj",
  )[0];
  const paths = objects
    .slice(first)
    .filter((p) => p.name !== "types.obj")
    .slice(0, entries.length);
  if (entries.length !== 527 || paths.length !== new Set(entries).size || new PySet(paths).size !== paths.length) {
    throw new ValueError("Unexpected module list");
  }
  for (const [unit, p] of zip(entries, paths)) {
    const name = unit === "Source/Storm/3rdparty/PKWARE/implode" ? "explode-tables" : new Path(unit).name;
    if (p.name.split(".")[0] !== name) throw new ValueError(`Expected ${unit} at ${str(p)}`);
  }
  return new Map(zip(entries, paths));
}

/** Omit inactive units whose only live section repeats default libraries. */
export function skip_empty(args: string[], units: Map<string, Path>): string[] {
  const empty = new PySet(["Source/globals/D2Win", "Redivivus/ghidra_version"].map((n) => at(units, n)));
  const defaults = new PySet([
    b('/DEFAULTLIB:"libcpmt"'),
    b('/DEFAULTLIB:"uuid.lib"'),
    b('/DEFAULTLIB:"LIBCMT"'),
    b('/DEFAULTLIB:"OLDNAMES"'),
  ]);
  const skipped = new PySet<Path>();
  for (const arg of args) {
    const p = new Path(arg);
    if (p.suffix !== ".obj" || p.name === "oracle_pch.obj" || p.name.endsWith(".il.obj")) continue;
    const data = p.read_bytes();
    if (!bytesEq(data.subarray(0, 2), b("L\x01")) || !struct.unpack_from("<I", data, 8)[0]) continue;
    const obj = new coff.Object(data);
    if (
      obj.headers.some(
        (h) =>
          obj.uint(h + 16) &&
          !(obj.uint(h + 36) & 0x800) &&
          !bytesEq(data.subarray(h, h + 6), b(".debug")) &&
          !bytesEq(data.subarray(h, h + 6), b(".drect")),
      )
    ) {
      continue;
    }
    if (!empty.has(p) && [...obj.symbols()].some(([, , , , c]) => c === 2 || c === 105)) continue;
    const directives = obj.headers
      .filter((h) => bytesEq(data.subarray(h, h + 8), b(".drectve")))
      .map((h) => bslice(data, obj.uint(h + 20), obj.uint(h + 20) + obj.uint(h + 16)));
    if (directives.length !== 1 || !bsplitWs(directives[0]).every((d) => defaults.has(d))) {
      throw new ValueError(`Unexpected directives in inactive unit ${p.name}`);
    }
    skipped.add(p);
  }
  if (skipped.size !== 20 || ![...empty].every((p) => skipped.has(p))) {
    throw new ValueError(`Unexpected inactive units: ${repr(sorted([...skipped].map((p) => p.name)))}`);
  }
  args.splice(0, args.length, ...args.filter((k) => !skipped.has(new Path(k))));
  return sorted([...skipped].map((p) => p.name));
}

/** Ask VC8 LIB to build an indexed archive. Check the index and each member. */
export function archive(dest: Path, name: string, items: Path[]): [Path, [Path, string[]][]] {
  const folder = dest.join("groups", name);
  folder.mkdir(true, true);
  const lib = folder.join(name + ".lib");
  const exe = new Path(environ("VC8_NATIVE_CL")).with_name("lib.exe");
  const files: Path[] = [];
  const seen = new Set<string>();
  for (let src of items) {
    if (seen.has(src.name)) {
      const copy = folder.join(String(seen.size) + "-" + src.name);
      shutil.copyfile(src, copy);
      src = copy;
    }
    seen.add(src.name);
    files.push(src);
  }
  const cmd = build.response(folder.join("archive.rsp"), ["/nologo", "/machine:x86", "/out:" + str(lib), ...files]);
  const log = build.run([exe, cmd], folder.join("archive.log"), folder);
  if (log.includes("warning LNK")) {
    throw new ValueError(`Unexpected archive warning in ${name}: ${log.slice(0, 150)}`);
  }
  const raw = lib.read_bytes();
  if (!raw.subarray(0, 10).equals(b("!<arch>\n/ "))) throw new ValueError(`Missing COFF archive index for ${name}`);
  const count = struct.unpack_from(">I", raw, 68)[0] as number;
  const positions = struct.unpack_from(`>${count}I`, raw, 72) as number[];
  const end = 68 + int(raw.subarray(56, 66).toString("latin1"));
  const symbols = bsplit(bslice(raw, 72 + count * 4, end), 0).slice(0, count);
  const by = new Map<number, string[]>();
  for (const [offset, word] of zipStrict(positions, symbols)) {
    if (!word.subarray(0, 5).equals(b("??_C@"))) {
      if (!by.has(offset)) by.set(offset, []);
      by.get(offset)!.push(word.toString("latin1"));
    }
  }
  const members: [Path, string[]][] = [];
  for (const [p, start] of zipStrict(files, sorted(by.keys(), null, true))) {
    const data = p.read_bytes();
    if (
      int(raw.subarray(start + 48, start + 58).toString("latin1")) !== data.length ||
      !bytesEq(raw.subarray(start + 60, start + 60 + data.length), data)
    ) {
      throw new ValueError(`Unexpected archive member for ${str(p)}`);
    }
    members.push([p, by.get(start)!]);
  }
  return [lib, members];
}

export function packages(args: string[], dest: Path): Map<string, string[]> {
  const crt = select(args, "libcmt.lib")[1];
  const first = select(args, "00kernel32.lib")[1];
  const descriptor = dest.join("kernel-header.lib");
  import_order.subset(new Path(first), [], descriptor);
  const objects = args.filter((v) => v.endsWith(".obj")).map((v) => new Path(v));
  const groups = new Map<string, Path[]>([
    ["Crash", objects.filter((p) => p.name.endsWith(".il.obj"))],
    ["Z", objects.filter((p) => p.name.startsWith("zc_"))],
    ["Direct", objects.filter((p) => p.name === "dxguid.obj")],
    ["Dcl", objects.filter((p) => p.name === "explode.obj" || p.name === "implode.obj")],
  ]);
  if (
    !eq(
      [...groups.values()].map((g) => g.length),
      [12, 9, 1, 2],
    )
  ) {
    throw new ValueError("Unexpected library groups");
  }
  const grouped = new PySet<Path>();
  for (const members of groups.values()) for (const p of members) grouped.add(p);
  args.splice(0, args.length, ...args.filter((v) => v !== crt && !grouped.has(new Path(v))));
  args.splice(listIndex(args, first), 0, str(descriptor));
  const include = next(
    args.map((k, i) => [i, k] as [number, string]),
    ([, k]) => k.startsWith("/INCLUDE:"),
  )[0];
  const inserts = new Map<string, string>();
  const pending: string[] = [];
  for (const [key, files] of groups) {
    const [lib, labels] = archive(dest, key, files);
    inserts.set(key, str(lib));
    if (key !== "Crash") {
      for (const [, names] of labels) {
        const anchor = names.find((k) => !(k.startsWith("??") || k.startsWith("__") || k.startsWith("@"))) ?? names[0];
        pending.push("/INCLUDE:" + anchor);
      }
    }
  }
  const atIndex = next(
    args.map((x, i) => [i, x] as [number, string]),
    ([, x]) => x.endsWith("binkw32.lib"),
  )[0];
  args.splice(atIndex, 0, at(inserts, "Dcl"), at(inserts, "Direct"));
  args.push(at(inserts, "Crash"), at(inserts, "Z"), crt);
  args.splice(include, 0, ...pending, "/INCLUDE:__NULL_IMPORT_DESCRIPTOR");
  return new Map([...groups].map(([k, items]) => [k, items.map((p) => p.name)]));
}

export function recover_units(args: string[], dest: Path, units: Map<string, Path>): void {
  // The first layout represents linker data and template instantiations
  // as independent objects. Attach each to an existing owner.
  const owners = dest.join("units");
  owners.mkdir(false, true);
  const placed = new PyDict<Path, Path>();

  const group = (donor: Path | string, unit: Path | string, allow_comdat = false) => {
    const original = new Path(unit);
    let target = placed.get(original);
    if (target === undefined) {
      target = owners.join(String(placed.size), original.name);
      target.parent.mkdir(false, true);
    }
    const current = placed.has(original) ? placed.get(original)! : original;
    const assembled = contributions.attach(current.read_bytes(), new Path(donor).read_bytes(), allow_comdat);
    target.write_bytes(assembled);
    args[listIndex(args, str(current))] = str(target);
    const d = args.indexOf(str(donor));
    if (d < 0) throw new ValueError("list.remove(x): x not in list");
    args.splice(d, 1);
    placed.set(original, target);
  };

  for (const [owner, parts] of [
    ["globals", ["storage", "types", "startup", "atlvalues", "interval"]],
    ["crashy", ["literals", "crashy-inline"]],
    ["CrashStorage", ["report"]],
  ] as [string, string[]][]) {
    const original = select(args, owner + ".obj")[1];
    for (const name of parts) group(select(args, name + ".obj")[1], original);
  }
  const pairs = DictReader(HERE.join("owners.tsv").read_text("utf-8"), "\t");
  if (pairs.length !== 33 || new Set(pairs.map((item) => item["fragment"])).size !== 33) {
    throw new ValueError("Unexpected fragment inventory");
  }
  for (const row of pairs) {
    // Template fragments, and a global fragment that defines an object of
    // a dllexport class (Bnclient's gateway access), carry pick-any code
    // COMDATs; LINK keeps one copy of each. Other code stays an error.
    group(at(units, row["fragment"] as string), at(units, row["unit"] as string), true);
  }
}
