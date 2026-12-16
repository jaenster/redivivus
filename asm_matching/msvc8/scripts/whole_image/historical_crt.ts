// Restore KB971090 common data owners and verify the CRT formatting calls.

import * as build from "./build.ts";
import * as coff from "./coff.ts";
import { relocation_list } from "./contributions.ts";
import {
  DictReader,
  IndexError,
  KeyError,
  Path,
  PyDict,
  ValueError,
  at,
  bytesEq,
  b,
  eq,
  findall,
  format,
  fullmatch,
  int,
  pop,
  repr,
  shutil,
  sortInPlace,
  splitlines,
  str,
  struct,
  unpack1,
} from "./std.ts";

export const BSS_START = 0x74c700;
export const FORMAT_USERS: Map<string, number> = new Map([
  ["Source/Fog/Src/ErrorManager", 5],
  ["Source/Fog/Src/LogManager", 1],
  ["Source/Storm/Source/SSTR", 1],
  ["Source/Bnclient/Bnet", 1],
]);

/** The module attributes tests replace. */
export const m = { FORMAT_USERS };

// Python's \s and \S for str patterns, over the Latin-1 text of a map file.
const S = "[\\s\\x1c-\\x1f\\x85]";
const NS = "[^\\s\\x1c-\\x1f\\x85]";
const W = "[\\p{L}\\p{N}_]";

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

type Block = [number, number, number, Path, coff.Object, coff.Object, number, [number, string, number][]];

export function find_section(
  obj: coff.Object,
  original: coff.Object,
  member: Path,
  placement: Record<string, string | null>,
  addresses: Map<string, number>,
): Block {
  // The first layout flattened libcmt storage into storage.obj. Recover
  // the section number and offsets from the individual compiler object.
  const [section, header] = unpack1(
    [...obj.headers.entries()]
      .map(([i, h]) => [i + 1, h] as [number, number])
      .filter(([, h]) => bytesEq(obj.data.subarray(h, h + 8), b(".dropbss"))),
  );
  const old = original.headers[section - 1];
  if (old === undefined) throw new IndexError("range object index out of range");
  const size = original.uint(old + 16);
  if (
    old !== header ||
    !bytesEq(original.data.subarray(old, old + 4), b(".bss")) ||
    size !== int(placement["size"] as string)
  ) {
    throw new ValueError(`Unexpected CRT common block ${str(member)}`);
  }
  const shift = ((original.uint(old + 36) >>> 20) & 15) - 1;
  if (shift < 0) throw new ValueError("negative shift count");
  const alignment = 2 ** shift;
  const address = int(placement["address"] as string, 16);
  const unresolved = new Map<string, [number, number]>();
  for (const [symAt, value, s, , storage, aux] of obj.symbols()) {
    if (s === 0 && storage === 2 && !value && !aux) {
      const name = obj.name(symAt);
      if (addresses.has(name) && address <= addresses.get(name)! && addresses.get(name)! < address + size) {
        unresolved.set(name, [symAt, addresses.get(name)! - address]);
      }
    }
  }
  const rows: [number, string, number][] = [];
  for (const [symAt, value, s, , storage, aux] of original.symbols()) {
    if (s !== section || aux) continue;
    let name: string;
    if (storage === 2) name = original.name(symAt);
    else if (storage === 3) {
      name = unpack1(
        [...unresolved.entries()].filter(([k, [, v]]) => v === value && fullmatch(/_b[0-9]+/u, k)).map(([k]) => k),
      );
    } else {
      throw new ValueError(`Unknown CRT storage class for ${str(member)}`);
    }
    const [end, newval] = pop(unresolved, name);
    if (newval !== value) throw new ValueError(`Wrong offset for ${str(member)}:${name}`);
    rows.push([end, name, value]);
  }
  if (unresolved.size) {
    throw new ValueError(`Unknown storage symbols in ${str(member)}: ${repr([...unresolved.keys()])}`);
  }
  return [address, size, alignment, member, obj, original, section, rows];
}

/** Group the ordinary program's uninitialized storage before and after the CRT. */
export function storage_fragments(
  stored: coff.Object,
  addresses: Map<string, number>,
  crt_start: number,
  crt_end: number,
  owned: Set<string>,
): coff.Object {
  const parts: Buffer[] = [struct.pack("<HHIIIHH", 0x14c, 2, 0, 100, addresses.size - owned.size, 0, 0)];
  const pieces: [Buffer, number, number][] = [
    [b(".bss$A"), crt_start - BSS_START, 0xc0600080],
    [b(".bss$Z"), BSS_START + stored.uint(36) - crt_end, 0xc0300080],
  ];
  for (const [name, span, flags] of pieces) {
    parts.push(struct.pack("<8sIIIIIIHHI", name, 0, 0, span, 0, 0, 0, 0, 0, flags));
  }
  const strings: Buffer[] = [];
  let stringsLength = 0;
  for (const [name, address] of addresses) {
    if (owned.has(name)) continue;
    const section = address < crt_start ? 1 : 2;
    const relative = address - (section === 1 ? BSS_START : crt_end);
    parts.push(struct.pack("<IIIhHBB", 0, stringsLength + 4, relative, section, 0, 2, 0));
    const label = Buffer.concat([Buffer.from(name, "latin1"), Buffer.alloc(1)]);
    strings.push(label);
    stringsLength += label.length;
  }
  return new coff.Object(Buffer.concat([...parts, struct.pack("<I", stringsLength + 4), ...strings]));
}

export function restore_storage(root: Path, work: Path, args: string[], dest: Path): Map<string, number> {
  const archive = unpack1(args.map((a) => new Path(a)).filter((p) => p.name === "libcmt.lib"));
  const unquote = (k: string) => k.replace(/^"+|"+$/g, "");
  const members = splitlines(archive.parent.join("archive.rsp").read_text("ascii"))
    .filter((k) => unquote(k).endsWith(".obj"))
    .map((k) => new Path(unquote(k)));
  const stored = new coff.Object(work.join("storage.obj").read_bytes());
  const addresses = new Map<string, number>();
  for (const [i, v, s, , c, aux] of stored.symbols()) {
    if (s === 1 && c === 2 && !aux) addresses.set(stored.name(i), v + BSS_START);
  }
  const where = new Map<string, Record<string, string | null>>();
  for (const r of DictReader(work.join("placements.tsv").read_text("utf-8"), "\t")) {
    if ((r["tu"] as string).startsWith("libcmt/")) where.set((r["tu"] as string).split("/").at(-1)!, r);
  }
  const blocks: Block[] = [];
  for (const p of members) {
    const candidate = root.join("crt", p.name);
    if (p.equals(candidate)) continue;
    const obj = new coff.Object(p.read_bytes());
    if (!obj.headers.some((h) => bytesEq(obj.data.subarray(h, h + 8), b(".dropbss")))) continue;
    blocks.push(find_section(obj, new coff.Object(candidate.read_bytes()), p, at(where, p.stem), addresses));
  }
  sortInPlace(blocks, (block) => block[0]);
  const aliases = members.filter((p) => coff.directive_member(p.read_bytes())).map((p) => p.name);
  if (!eq(aliases, ["vsnprintf.obj"]) || members.length - aliases.length !== 266 || blocks.length !== 43) {
    throw new ValueError("Unexpected CRT inventory");
  }
  if (addresses.size !== 2361 || new Set(addresses.values()).size !== addresses.size) {
    throw new ValueError("Unexpected storage inventory or duplicate address");
  }
  const begin = blocks[0][0];
  let end = begin;
  for (const [address, size, alignment, p] of blocks) {
    if (address !== ((end + alignment - 1) & -alignment)) {
      throw new ValueError(`Non-contiguous CRT blocks at ${str(p)}`);
    }
    end = address + size;
  }
  const owned = new Set<string>();
  for (const block of blocks) for (const [, name] of block[7]) owned.add(name);
  const inBlock = new Set([...addresses].filter(([, v]) => begin <= v && v < end).map(([n]) => n));
  if (begin !== 0x96d670 || end !== 0x96e274 || owned.size !== 101 || !eq(owned, inBlock)) {
    throw new ValueError("Unexpected symbols in the CRT block");
  }

  const common = dest.join("crt");
  common.mkdir(false, true);
  const replacements = new PyDict<Path, Path>();
  blocks.forEach(([, , , p, obj, original, section, rows], index) => {
    const h = obj.headers[section - 1];
    const prefix = Buffer.from(`.bss$C${format(index, "02d")}`, "ascii");
    const old = original.definition(section);
    const current = obj.definition(section);
    if (obj.name(current) !== ".dropbss") throw new ValueError(`Unexpected definition in ${str(p)}`);
    obj.data.set(original.data.subarray(h, h + 40), h);
    obj.data.set(prefix, h);
    obj.data.set(original.data.subarray(old, old + 36), current);
    obj.data.set(prefix, current);
    for (const [symAt, , value] of rows) struct.pack_into("<Ih", obj.data, symAt + 8, value, section);
    obj.write(common.join(p.name));
    replacements.set(p, common.join(p.name));
  });
  storage_fragments(stored, addresses, begin, end, owned).write(dest.join("storage.obj"));
  const original = unpack1(args.filter((k) => new Path(k).name === "storage.obj"));
  args[listIndex(args, original)] = str(dest.join("storage.obj"));
  const lib = common.join("libcmt.lib");
  args[listIndex(args, str(archive))] = str(lib);
  if (archive.with_suffix(".pdb").exists()) shutil.copyfile(archive.with_suffix(".pdb"), lib.with_suffix(".pdb"));
  const files = members.map((x) => (replacements.has(x) ? replacements.get(x)! : x));
  const exe = new Path(environ("VC8_NATIVE_CL")).with_name("lib.exe");
  build.run(
    [exe, build.response(common.join("archive.rsp"), ["/nologo", "/out:" + str(lib), ...files])],
    common.join("archive.log"),
    common,
  );
  return addresses;
}

export function verify_storage(directory: Path, addresses: Map<string, number>): void {
  const text = directory.join("Game.map").read_text("latin1");
  const pattern = new RegExp(`^ 0003:${W}+ +(${NS}+) +(${W}+) +(?:globals\\.obj|libcmt:${NS}+\\.obj)${S}*$`, "gmu");
  const rows = findall(pattern, text) as [string, string][];
  const actual = new Map<string, number>();
  for (const [k, v] of rows) actual.set(k, int(v, 16));
  const moved = [...addresses].filter(([name, value]) => actual.get(name) !== value).map(([name]) => name);
  if (moved.length) throw new ValueError(`Moved or missing uninitialized data: ${repr(moved.slice(0, 10))}`);
}

export function format_refs(path: Path): [number, number, number][] {
  const obj = new coff.Object(path.read_bytes());
  const out: [number, number, number][] = [];
  for (const [section, h] of obj.text) {
    for (const [off, index, kind] of relocation_list(obj, h)) {
      if (obj.name(obj.table + index * 18) === "_vsnprintf") out.push([section, off, kind]);
    }
  }
  return out;
}

/** Check the public REL32 calls in the compiler objects and the ordered copies. */
export function verify_format_users(args: string[], cache: Path): void {
  for (const [unit, count] of m.FORMAT_USERS) {
    const source = cache.join("obj", unit + ".obj");
    const refs = format_refs(source);
    // LogManager.obj occurs in two modules. Only Fog calls vsnprintf.
    const ordered: [number, number, number][][] = [];
    for (const k of args) {
      if (new Path(k).name !== source.name) continue;
      const r = format_refs(new Path(k));
      if (r.length) ordered.push(r);
    }
    if (refs.length !== count || refs.some(([, , kind]) => kind !== 0x14) || !eq(ordered, [refs])) {
      throw new ValueError(`${unit}: unexpected vsnprintf call sites`);
    }
  }
}
