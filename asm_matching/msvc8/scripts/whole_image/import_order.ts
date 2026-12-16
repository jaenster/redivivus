// Feed VC8 the SDK's import library members in the observed resolution order.

import * as build from "./build.ts";
import * as compare from "./compare.ts";
import {
  at,
  b,
  bslice,
  bytesEq,
  decode,
  findall,
  groupby,
  int,
  KeyError,
  Path,
  PyDict,
  PySet,
  repr,
  sorted,
  str,
  struct,
  ValueError,
} from "./std.ts";

function splitBytes(data: Buffer, sep: number, maxsplit = -1): Buffer[] {
  const out: Buffer[] = [];
  let start = 0;
  for (;;) {
    if (maxsplit >= 0 && out.length === maxsplit) break;
    const i = data.indexOf(sep, start);
    if (i < 0) break;
    out.push(bslice(data, start, i));
    start = i + 1;
  }
  out.push(bslice(data, start));
  return out;
}

const DIRECTDRAW_HINTS = new PyDict<Buffer, number>([
  [b("_DirectDrawCreate@12"), 8],
  [b("_DirectDrawEnumerateA@8"), 11],
]);

/** Restore the two XP name hints in a private SDK import library.
 *
 * The NT 5.x export list includes CheckFullscreen ahead of both names.
 * On Vista and later both zero-based indexes decreased by one. Keep
 * IMPORT_OBJECT_NAME_UNDECORATE and the original stdcall names.
 * https://winexports.info/dlls/ddraw_dll/
 */
export function directdraw_member(member: Buffer): Buffer {
  // An archive header is 60 bytes. Descriptor and null-thunk objects
  // have full COFF headers. Only the short import records have hints.
  if (!bytesEq(bslice(member, 60, 64), b("\0\0\xff\xff"))) return member;
  const key = splitBytes(bslice(member, 80), 0, 1)[0];
  const target = DIRECTDRAW_HINTS.at(key);
  const [hint, kind] = struct.unpack_from("<HH", member, 76);
  if (kind !== 12 || (hint !== target - 1 && hint !== target))
    throw new ValueError(`Review DirectDraw import ${str(key)}`);
  return Buffer.concat([bslice(member, 0, 76), struct.pack("<H", target), bslice(member, 78)]);
}

/** Re-index a subset of a Microsoft import library.
 *
 * Two indexes map the same public symbols to members. The first is big
 * endian and in archive order. The second is little endian, alphabetic
 * and uses one-based indices into its member table. The DLLs used for
 * split runs have only short archive member names.
 */
export function subset(path: Path, targets: Iterable<string>, dest: Path): void {
  const data = path.read_bytes();
  if (!data.subarray(0, 8).equals(b("!<arch>\n"))) throw new ValueError(`Invalid COFF library ${str(path)}`);
  let off = 8;
  const members = new Map<number, Buffer>();
  while (off < data.length) {
    const size = int(decode(bslice(data, off + 48, off + 58), "latin-1"));
    const end = off + 60 + size + (size & 1);
    if (end > data.length || !bytesEq(bslice(data, off + 58, off + 60), b("\x60\n"))) {
      throw new ValueError(`Bad archive member in ${str(path)}`);
    }
    members.set(off, bslice(data, off, end));
    off = end;
  }
  const first = bslice(at(members, 8), 60);
  const n: number = struct.unpack_from(">I", first)[0];
  const positions: number[] = struct.unpack_from(`>${n}I`, first, 4);
  const symbols = splitBytes(bslice(first, 4 + n * 4), 0).slice(0, n);
  const want = new PySet<Buffer>([...targets].map((x) => Buffer.from(x, "ascii")));
  const have = new PySet<Buffer>(symbols);
  const missing = [...want].filter((x) => !have.has(x));
  if (missing.length) {
    throw new ValueError(`Unavailable import keys in ${str(path)}: {${missing.map(repr).join(", ")}}`);
  }
  if (symbols.length !== positions.length) {
    throw new ValueError(
      `zip() argument 2 is ${symbols.length < positions.length ? "longer" : "shorter"} than argument 1`,
    );
  }
  const isTaken = (key: Buffer) => {
    const s = key.toString("latin1");
    return (
      want.has(key) ||
      s.endsWith("_NULL_THUNK_DATA") ||
      s.endsWith("_DESCRIPTOR") ||
      s.startsWith("__IMPORT_DESCRIPTOR_")
    );
  };
  const take = new Set<number>();
  symbols.forEach((key, j) => {
    if (isTaken(key)) take.add(positions[j]);
  });
  const selected = sorted(take);
  if (path.stem.toLowerCase() === "ddraw") {
    for (const pos of selected) members.set(pos, directdraw_member(at(members, pos)));
  }
  const indices = new Map<number, number>(selected.map((pos, i) => [pos, i + 1]));
  const pairs: [Buffer, number][] = [];
  symbols.forEach((k, j) => {
    if (take.has(positions[j])) pairs.push([k, positions[j]]);
  });
  if (selected.some((i) => at(members, i)[0] === 0x2f))
    throw new ValueError(`Unexpected long member name in ${str(path)}`);

  const index = (blob: Buffer): Buffer => {
    const header = Buffer.concat([
      b("/               0           0     0     0       "),
      b(String(blob.length).padEnd(10)),
      b("\x60\n"),
    ]);
    return Buffer.concat([header, blob, b("\n".repeat(blob.length & 1))]);
  };

  const header = (start: number): Buffer => {
    const offsets = new Map<number, number>();
    for (const pos of selected) {
      offsets.set(pos, start);
      start += at(members, pos).length;
    }
    const by_name = sorted(pairs);
    const old = Buffer.concat([
      struct.pack(">I", pairs.length),
      ...pairs.map(([, i]) => struct.pack(">I", at(offsets, i))),
      ...pairs.map(([k]) => Buffer.concat([k, Buffer.alloc(1)])),
    ]);
    const fresh = Buffer.concat([
      struct.pack("<I", selected.length),
      ...[...offsets.values()].map((v) => struct.pack("<I", v)),
      struct.pack("<I", pairs.length),
      ...by_name.map(([, i]) => struct.pack("<H", at(indices, i))),
      ...by_name.map(([k]) => Buffer.concat([k, Buffer.alloc(1)])),
    ]);
    return Buffer.concat([b("!<arch>\n"), index(old), index(fresh)]);
  };

  dest.write_bytes(Buffer.concat([header(header(0).length), ...selected.map((i) => at(members, i))]));
}

type ImportKey = [Buffer, Buffer | number];

function aliasMap(args: string[]): Map<string, string> {
  const aliases = new Map<string, string>();
  for (const x of args) {
    if (!x.startsWith("/alternatename:")) continue;
    const rest = x.slice(x.indexOf(":") + 1);
    const i = rest.indexOf("=");
    if (i < 0) throw new ValueError("dictionary update sequence element has length 1; 2 is required");
    aliases.set(rest.slice(0, i), rest.slice(i + 1));
  }
  return aliases;
}

/** Read all four import jump runs, including the 21 at the end of .text.
 *
 * If a DLL is visited multiple times, expose only the members required
 * for each earlier visit. LINK emits the name records in extraction order
 * and performs its own sort for the address and lookup tables.
 */
export function place(link: any, original: any, probe: any): void {
  const labels = new Map<number, string>();
  for (const [n, va] of findall(/^ 0002:\w+ +(__imp__\S+) +(\w+) +/m, link.map)) labels.set(int(va, 16), n);
  const aliases = aliasMap(link.args);
  const keys = new PyDict<ImportKey, string>();
  for (const [va, name] of compare.imports(probe) as Map<number, ImportKey>) {
    const label = at(labels, va);
    keys.set(name, aliases.has(label) ? aliases.get(label)! : label);
  }
  const imports = compare.imports(original) as Map<number, ImportKey>;
  const sequence: ImportKey[] = [];
  for (const start of [0x406728, 0x6b00b4, 0x6b1344, 0x6c9b6a]) {
    let rva = start - 0x400000;
    while (bytesEq(original.get_data(rva, 2), b("\xff\x25"))) {
      sequence.push(at(imports, original.get_dword_at_rva(rva + 2)));
      rva += 6;
    }
  }
  const seqSet = new PySet<ImportKey>(sequence);
  const keySet = new PySet<ImportKey>(keys.keys());
  if (sequence.length !== imports.size || seqSet.size !== keySet.size || [...seqSet].some((x) => !keySet.has(x))) {
    throw new ValueError("Expected a jump for every imported function");
  }
  const libs = new Map<string, Path>();
  for (const x of link.args as string[]) {
    if (!x.endsWith(".lib")) continue;
    const p = new Path(x);
    libs.set(p.stem.toLowerCase(), p.is_absolute() ? p : build.find_lib(x));
  }
  const folder: Path = link.out.join("imports");
  folder.mkdir(false, true);
  const groups: [string, ImportKey[]][] = groupby(sequence, (w) => w[0]).map(([name, group]) => [
    decode(name as Buffer).split(".")[0],
    group,
  ]);
  const paths: string[] = [];
  groups.forEach(([lib, rows], j) => {
    if (!libs.has(lib)) throw new KeyError(repr(lib));
    let path = libs.get(lib)!;
    if (lib === "ddraw" || groups.slice(j + 1).some(([k]) => k === lib)) {
      path = folder.join(`${String(j).padStart(2, "0")}${lib}.lib`);
      subset(
        libs.get(lib)!,
        rows.map((x) => keys.at(x)),
        path,
      );
    }
    paths.push(str(path));
  });
  let pos = link.args.indexOf("kernel32.lib");
  if (pos < 0) throw new ValueError("'kernel32.lib' is not in list");
  link.args.splice(pos, 0, ...paths);
  link.args = link.args.filter((x: string) => !x.startsWith("/INCLUDE:__imp__"));
  pos = link.args.findIndex((x: string) => x.startsWith("/DEF:"));
  if (pos < 0) throw new Error("StopIteration");
  link.args.splice(pos, 0, ...sequence.map((k) => "/INCLUDE:" + keys.at(k)));
}
