// Let VC8 emit the debug directory between the CRT arrays and the first literal.
//
// LINK appends its directory after all /ORDER contributions in plain .rdata.
// Keep just the first, unordered four-byte literal there. Place the ordered
// contributions in .rdata$a, before .rdata$debug (CodeView) and .rdata$r (RTTI).
// No debug record, identifier, timestamp or executable bytes are supplied here.

import * as build from "./build.ts";
import * as coff from "./coff.ts";
import * as metadata from "./metadata.ts";
import {
  Path,
  ValueError,
  b,
  bslice,
  buf,
  bytesEq,
  environ,
  eq,
  floordiv,
  KeyError,
  RuntimeError,
  split,
  int,
  repr,
  shutil,
  splitlines,
  struct,
} from "./std.ts";

export const PDB = new Path("../diablo2/Diablo2/Exe/Release/Game.pdb");
// Record the historical symbol location without writing outside the build.
// LINK generates the identifier and age from the actual local PDB.
export const SYMBOL_LOCATION = "d:\\" + PDB.parts.slice(1).join("\\");
export const FIRST = "??_C@_02JODNFKLN@14?$AA@";
export const EMPTY = "??_C@_00CNPNBAHC@?$AA@";
export const REPORT = "??_7Report@crashy@@6B@";

export const MSF = b("Microsoft C/C++ MSF 7.00\r\n\x1aDS\0\0\0");

function anyByte(data: Uint8Array): boolean {
  for (const x of data) if (x) return true;
  return false;
}

/** Return the file offset of the PDB info stream in a VC8 multi-stream file. */
export function info_stream(data: Uint8Array): number {
  if (data.length < 56 || !bytesEq(buf(data).subarray(0, MSF.length), MSF)) {
    throw new ValueError("Expected a VC8 MSF 7.00 database");
  }
  const [size, , blocks, length, , index] = struct.unpack_from("<6I", data, 32);
  if (![512, 1024, 2048, 4096].includes(size) || blocks * size !== data.length) {
    throw new ValueError("Invalid PDB page size or count");
  }

  const page = (n: number): Buffer => {
    if (n >= blocks) throw new ValueError("Invalid PDB page reference");
    return bslice(data, n * size, (n + 1) * size);
  };

  const count = floordiv(length + size - 1, size);
  if (length < 16 || count * 4 > size) throw new ValueError("Unexpected PDB stream directory size");
  const pages = struct.unpack_from(`<${count}I`, page(index));
  const directory = bslice(Buffer.concat(pages.map((n: number) => page(n))), 0, length);
  const [streams, first, second] = struct.unpack_from("<3I", directory);
  // The directory holds every stream size followed by the page lists.
  // Stream zero can be absent. Stream one starts with Version, Signature,
  // Age and GUID. All four fit in its first page.
  const skip = first === 0xffffffff ? 0 : floordiv(first + size - 1, size);
  const offset = 4 * (1 + streams + skip);
  if (streams < 2 || !(28 <= second && second <= data.length) || offset + 4 > length) {
    throw new ValueError("Missing PDB info stream");
  }
  const first_page = struct.unpack_from("<I", directory, offset)[0];
  if (first_page >= blocks) throw new ValueError("Invalid PDB page reference");
  return first_page * size;
}

/** Read the GUID and age that a CodeView record must repeat. */
export function pdb_identity(data: Uint8Array): [Buffer, number] {
  const [version, , age, guid] = struct.unpack_from("<III16s", data, info_stream(data));
  if (version !== 20000404 || !age || !anyByte(guid)) throw new ValueError("Invalid VC8 PDB identity");
  return [guid, age];
}

/**
 * Return the same database under another GUID. Nothing else changes.
 *
 * A debugger pairs an image with a PDB by the GUID and age in the image's
 * CodeView record. The age stays as LINK wrote it.
 */
export function with_identity(data: Uint8Array, guid: Uint8Array): Buffer {
  const [, age] = pdb_identity(data);
  if (guid.length !== 16 || !anyByte(guid)) throw new ValueError("Expected a 16-byte debug identifier");
  const at = info_stream(data) + 12;
  const renamed = Buffer.concat([bslice(data, 0, at), guid, bslice(data, at + 16)]);
  if (!eq(pdb_identity(renamed), [guid, age]) || renamed.length !== data.length) {
    throw new ValueError("The PDB info stream did not take the identifier");
  }
  return renamed;
}

/** Keep the previous generated file aside so LINK creates a new database. */
export function fresh_pdb(out: Path): void {
  const pdb = out.join(PDB);
  pdb.parent.mkdir(true, true);
  if (!pdb.resolve().is_relative_to(out.resolve().parent)) throw new ValueError("Debug output outside the local build");
  if (pdb.exists()) {
    pdb_identity(pdb.read_bytes());
    pdb.replace(pdb.with_suffix(".previous.pdb"));
  }
}

export function check_pdb(out: Path, image: any, info: any): void {
  const [guid, age] = pdb_identity(out.join(PDB).read_bytes());
  const codeview = image.get_data(info.AddressOfRawData, 24);
  if (age !== 1 || !bytesEq(codeview, struct.pack("<4s16sI", b("RSDS"), guid, age))) {
    throw new ValueError("CodeView does not identify a fresh local PDB");
  }
}

export function* reporter_objects(link: any): Generator<[string, Path]> {
  const n = Math.min(link.objects.length, link.modules.length);
  for (let k = 0; k < n; k++) {
    const [i] = link.objects[k];
    const tu: string = link.modules[k];
    if (tu.startsWith("3rdparty/crashy/src/")) yield [tu, new Path(link.args[i])];
  }
}

/** Read the strings and vftable from the units of the crash reporter. */
export function* reporter_constants(link: any): Generator<[string, number, string]> {
  const owners = new Set<string>();
  for (const [, path] of reporter_objects(link)) owners.add(path.name);
  const entries = [...(link.map as string).matchAll(/^ 0002:\w+ +(\?\?_[C7]\S+) +(\w+) +(\S+)\s*$/gm)];
  for (const e of entries) {
    const [, name, va, source] = e;
    if (owners.has(source)) yield [name, int(va, 16), source];
  }
}

/** Use an ordinary object directly or compile its /GL- counterpart. */
export function* ordinary(link: any, sources: Set<string>): Generator<any> {
  for (const [tu, path] of reporter_objects(link)) {
    if (!sources.has(path.name)) continue;
    if (!path.name.endsWith(".il.obj")) {
      yield new coff.Object(path.read_bytes());
      continue;
    }
    const src = build.CACHE.join("src", tu + ".cpp");
    const obj = link.out.join("literals", tu + ".obj");
    obj.parent.mkdir(true, true);
    const opts = split(build.CACHE.join("obj", tu + ".flags").read_text());
    if (!opts.includes("/GL") || !opts.includes("/Y-")) throw new ValueError(`Unexpected crashy options for ${tu}`);
    opts.splice(opts.indexOf("/GL"), 1);
    build.run(
      [
        environ["VC8_NATIVE_CL"] as string,
        "@" + String(build.CACHE.join("cl.rsp")),
        ...opts,
        "/GL-",
        "/Gy",
        "/Fo" + String(obj),
        src,
      ],
      obj.with_suffix(".log"),
      obj.parent,
    );
    yield new coff.Object(obj.read_bytes());
  }
  // The IL empty string is also used in ErrorManager's language table.
  const unit = link.units.find((u: any) => u[2] === "Source/Fog/Src/ErrorManager");
  if (!unit) throw new RuntimeError("generator raised StopIteration");
  yield new coff.Object(new Path(link.args[unit[0]]).read_bytes());
}

/** Share ordinary VC8 objects between the inline and literal passes. */
export function inputs(link: any): [Set<string>, any[]] {
  const pairs: [string, string][] = [];
  for (const [name, , src] of reporter_constants(link)) pairs.push([name, src]);
  const names = new Set(pairs.map(([name]) => name));
  if (names.size !== 107 || !names.has(REPORT) || !names.has(EMPTY)) {
    throw new ValueError("Review crash reporter read-only data");
  }
  return [names, [...ordinary(link, new Set(pairs.map(([, p]) => p)))]];
}

type Entry = [string, Buffer, Buffer, [number, string][]];

/** Give the compiler's 106 strings and one vftable orderable sections. */
export function literals(link: any, names: Set<string>, objects: any[]): any {
  const records = new Map<string, Entry>();
  const flags = new Map<string, number>();
  for (const obj of objects) {
    for (const [at, offset, sec, , storage, aux] of obj.symbols()) {
      if (sec <= 0 || storage !== 2 || aux) continue;
      const name: string = obj.name(at);
      if (!names.has(name)) continue;
      const h = obj.headers[sec - 1];
      if (!bytesEq(bslice(obj.data, h, h + 8), b(".rdata\0\0")) || !(obj.uint(h + 36) & coff.COMDAT)) {
        throw new ValueError(`Unexpected literal ${name}`);
      }
      const start = obj.uint(h + 20);
      const blob = bslice(obj.data, start, start + obj.uint(h + 16));
      const nr = obj.uint(h + 32) & 65535;
      const refs: [number, string][] = [];
      if (name === REPORT) {
        if (offset !== 4 || blob.length !== 8 || nr !== 2 || anyByte(blob)) {
          throw new ValueError("Expected locator and destructor in Report vftable");
        }
        let target = 0;
        let key = "";
        for (let j = 0; j < nr; j++) {
          const [pos, slot, kind] = struct.unpack_from("<IIH", obj.data, obj.uint(h + 24) + 10 * j);
          target = obj.table + 18 * slot;
          key = obj.name(target);
          if (kind !== 6 || pos !== 4 * j) throw new ValueError(key);
          refs.push([pos, key]);
        }
        // Keep the weak vector-to-scalar deleting destructor alias
        // carried by VC8's ordinary vftable object.
        if (!bytesEq(bslice(obj.data, target + 16, target + 18), b("\x69\x01")) || obj.uint(target + 22) !== 2) {
          throw new ValueError("Expected VC8 weak external");
        }
        const fallback = obj.name(obj.table + 18 * obj.uint(target + 18));
        if (!key.startsWith("??_EReport@") || fallback !== key.replaceAll("??_E", "??_G")) {
          throw new ValueError("Changed Report destructor alias");
        }
        link.args.push("/alternatename:" + key + "=" + fallback);
      } else if (nr || offset || !blob.length || blob[blob.length - 1] !== 0 || !name.startsWith("??_C@")) {
        throw new ValueError(name);
      }
      flags.set(name, obj.uint(h + 36));
      const entry: Entry = [name, b(".rdata"), blob, refs];
      if (!records.has(name)) records.set(name, entry);
      if (!eq(records.get(name), entry)) throw new ValueError("Conflicting literal " + name);
    }
  }
  const keys = new Set(records.keys());
  const sameKeys = keys.size === names.size && [...keys].every((k) => names.has(k));
  if (!sameKeys || !bytesEq(records.get(EMPTY)?.[2] ?? Buffer.alloc(0), b("\0"))) {
    if (sameKeys && !records.has(EMPTY)) throw new KeyError(repr(EMPTY));
    const missing = new Set([...names].filter((n) => !keys.has(n)));
    throw new ValueError(`Missing LTCG literals: ${repr(missing)}`);
  }
  const data = metadata.pack([...records.values()]);
  let sec = 1;
  for (const key of records.keys()) {
    // In particular the empty string in the language list is byte-aligned.
    data.put(data.headers[sec - 1] + 36, flags.get(key) as number);
    const definition = data.definition(sec);
    data.data[definition + 32] = 6; // SELECT_LARGEST, as for the inline /GL definitions
    if (key === REPORT) {
      // The public vftable starts after the complete-object locator.
      data.put(definition + 36 + 8, 4);
    }
    sec++;
  }
  return data;
}

/** Select the subsection by name, retaining all original alignment bits. */
export function group(obj: any): boolean {
  const sections = new Map<number, number>();
  let i = 1;
  for (const h of obj.headers) {
    if (bytesEq(bslice(obj.data, h, h + 8), b(".rdata\0\0")) && obj.uint(h + 16) && !(obj.uint(h + 36) & 0x800)) {
      sections.set(i, h);
    }
    i++;
  }
  if (!sections.size) return false;
  const names = new Map<number, string>();
  const definitions = new Map<number, number>();
  for (const [at, offset, sec, , storage, aux] of obj.symbols()) {
    if (!sections.has(sec) || offset) continue;
    if (storage === 2 && !aux) names.set(sec, obj.name(at));
    if (storage === 3 && aux === 1) definitions.set(sec, at);
  }
  let changed = false;
  for (const [sec, h] of sections) {
    const name = names.has(sec) ? names.get(sec) : null;
    if (name === FIRST) continue;
    if (name === "__real@00000000") {
      // Unused literal in the ordinary objects. A live reference
      // must fail here, even if there is another zero elsewhere.
      const used = obj.references();
      for (const [at, , s] of obj.symbols()) {
        if (s === sec && used.has(floordiv(at - obj.table, 18))) throw new ValueError("Referenced zero constant");
      }
      obj.discard(sec);
    } else {
      if (!definitions.has(sec)) throw new KeyError(String(sec));
      for (const k of [h, definitions.get(sec) as number]) obj.data.set(b(".rdata$a"), k);
    }
    changed = true;
  }
  return changed;
}

export function runtime(link: any, work: Path): void {
  // The ordered CRT library contains the same kind of contributions.
  // Re-index just our scratch copy, leaving the SDK and the probes alone.
  const idx = link.args.findIndex((v: string) => v.endsWith("libcmt.lib"));
  if (idx < 0) throw new Error("StopIteration");
  const old = new Path(link.args[idx]);
  const lines = splitlines(old.parent.join("archive.rsp").read_text()).slice(2);
  const paths = lines.map((x) => new Path(stripQuotes(x)));
  for (let j = 0; j < paths.length; j++) {
    const f = paths[j];
    const obj = new coff.Object(f.read_bytes());
    if (group(obj)) {
      paths[j] = work.join("crt", f.name);
      obj.write(paths[j]);
    }
  }
  const lib = work.join(old.name);
  const args = ["/nologo", "/out:" + String(lib), ...paths];
  build.run(
    [new Path(environ["VC8_NATIVE_CL"] as string).with_name("lib.exe"), build.response(work.join("archive.rsp"), args)],
    work.join("lib.log"),
  );
  if (old.with_suffix(".pdb").is_file()) shutil.copy2(old.with_suffix(".pdb"), work);
  link.args[idx] = String(lib);
}

function stripQuotes(s: string): string {
  let a = 0;
  let e = s.length;
  while (a < e && s[a] === '"') a++;
  while (e > a && s[e - 1] === '"') e--;
  return s.slice(a, e);
}

function listIndex(list: string[], value: string): number {
  const i = list.indexOf(value);
  if (i < 0) throw new ValueError(`${repr(value)} is not in list`);
  return i;
}

export function place(link: any, names: Set<string>, objects: any[]): void {
  const work = link.out.join("rdata");
  work.mkdir(false, true);
  link.args[listIndex(link.args, "/PDB:D2.pdb")] = "/PDB:" + String(PDB);
  link.args[listIndex(link.args, "/PDBALTPATH:D2.pdb")] = "/PDBALTPATH:" + SYMBOL_LOCATION;
  const at = link.order.indexOf(FIRST);
  if (at < 0) throw new ValueError("list.remove(x): x not in list");
  link.order.splice(at, 1);
  const data = literals(link, names, objects);
  if (!group(data)) throw new ValueError("Empty compiler literal object");
  const extra = work.join("literals.obj");
  data.write(extra);
  for (let i = 0; i < link.args.length; i++) {
    const v: string = link.args[i];
    if (!v.endsWith(".obj") || v.endsWith(".il.obj")) continue;
    const path = new Path(v);
    const raw = path.read_bytes();
    if (!(raw[0] === 0x4c && raw[1] === 0x01 && raw.length >= 2)) continue; // MSVC /bigobj or resource intermediary
    const obj = new coff.Object(raw);
    if (group(obj)) {
      const target = work.join(String(i), path.name);
      obj.write(target);
      link.args[i] = String(target);
    }
  }
  runtime(link, work);
  link.args.splice(link.objects[0][0], 0, String(extra));
}

export function verify(link: any, original: any, image: any): void {
  image.parse_data_directories([6]);
  const actual = image.OPTIONAL_HEADER.DATA_DIRECTORY[6];
  const expected = original.OPTIONAL_HEADER.DATA_DIRECTORY[6];
  if (actual.VirtualAddress !== expected.VirtualAddress || actual.Size !== expected.Size) {
    throw new ValueError("Debug directory moved");
  }
  const entries = image.DIRECTORY_ENTRY_DEBUG;
  if (entries.length !== 1) {
    throw new ValueError(
      entries.length ? "too many values to unpack (expected 1)" : "not enough values to unpack (expected 1, got 0)",
    );
  }
  const entry = entries[0];
  const info = entry.struct;
  if (info.Type !== 2 || info.SizeOfData !== 64 || info.AddressOfRawData !== 0x2fff80) {
    throw new ValueError("Unexpected CodeView record");
  }
  if (info.TimeDateStamp !== image.FILE_HEADER.TimeDateStamp || !link.out.join(PDB).is_file()) {
    throw new ValueError("Missing local debug information");
  }
  if (!bytesEq(entry.entry.PdbFileName, Buffer.concat([Buffer.from(SYMBOL_LOCATION, "ascii"), Buffer.from([0])]))) {
    throw new ValueError("Unexpected CodeView symbol path");
  }
  check_pdb(link.out, image, info);
}
