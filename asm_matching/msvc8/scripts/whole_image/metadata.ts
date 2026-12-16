// Extract compiler data for types whose names or vtables live separately in the sources.

import * as coff from "./coff.ts";
import * as compare from "./compare.ts";
import * as initialized from "./initialized.ts";
import { adjacent } from "./tables.ts";
import * as zerofill from "./zerofill.ts";
import { find_lib, run } from "./build.ts";
import {
  DictReader,
  KeyError,
  Path,
  PyDict,
  Tuple,
  ValueError,
  at as at_,
  b as bl,
  brstrip,
  bslice,
  bytesEq,
  decode,
  environ,
  eq,
  findall,
  format,
  here,
  int,
  repr,
  sorted,
  struct,
} from "./std.ts";

type Obj = coff.Object;
/** (name, section, blob, refs) */
export type Record_ = [string, Buffer, Buffer, [number, string][]];

/** os.environ[name] */
function envreq(name: string): string {
  const v = environ[name];
  if (v === undefined) throw new KeyError(repr(name));
  return v;
}

/** bytes.startswith(prefix, start) */
function bstartswith(data: Uint8Array, prefix: Uint8Array, start = 0): boolean {
  const n = data.length;
  const s = start < 0 ? Math.max(n + start, 0) : start;
  if (s > n) return false;
  return bytesEq(bslice(data, s, s + prefix.length), prefix);
}

/**
 * Map RTTI records by following VC8's class hierarchy in each image.
 *
 * A locator points to a type and its class hierarchy. The hierarchy points
 * to an array of base descriptors. A descriptor shared by two classes must
 * always resolve to the same symbol. Only the names enter the order file.
 */
export function type_order(original: any, probe: any, text: string): string[] {
  const labels = new Map<number, string>();
  for (const [n, v] of findall(/^ 0002:\w+ +(\?\?_R[1-4]\S+) +(\w+) /m, text)) labels.set(int(v, 16), n);

  const ptr = (image: any, va: number): number => image.get_dword_at_rva(va - 0x400000);
  const typename = (image: any, va: number): Buffer => image.get_string_at_rva(ptr(image, va + 12) + 8 - 0x400000);

  const classes = new PyDict<Buffer, number>();
  for (const [va, name] of labels) {
    if (name.startsWith("??_R4")) classes.set(typename(probe, va), va);
  }
  const order = new Map<number, string>();
  for (const pos of sorted(compare.relocations(original) as Set<number>)) {
    const va = pos + 0x400000 - 12;
    if (
      !(0x6fffc0 <= va && va < 0x700a5c) ||
      !(0x705000 <= ptr(original, va + 12) && ptr(original, va + 12) < 0x74d000)
    ) {
      continue;
    }
    if (!(0x6fffc0 <= ptr(original, va + 16) && ptr(original, va + 16) < 0x700a5c)) continue;
    const src = classes.at(typename(original, va));
    const r3 = ptr(original, va + 16);
    const r3src = ptr(probe, src + 16);
    const r2 = ptr(original, r3 + 12);
    const r2src = ptr(probe, r3src + 12);
    const count = ptr(original, r3 + 8);
    if (!(0 < count && count === ptr(probe, r3src + 8) && ptr(probe, r3src + 8) <= 4)) {
      throw new ValueError(`Unexpected class hierarchy at ${format(va, "08x")}`);
    }
    order.set(va, at_(labels, src));
    order.set(r3, at_(labels, r3src));
    order.set(r2, at_(labels, r2src));
    for (let j = 0; j < count; j++) {
      const base = ptr(original, r2 + 4 * j);
      const key = at_(labels, ptr(probe, r2src + 4 * j));
      if (!order.has(base)) order.set(base, key);
      if (order.get(base) !== key) throw new ValueError(`Inconsistent base for ${key}`);
    }
  }
  const values = new Set(order.values());
  const wanted = new Set(labels.values());
  if (order.size !== 144 || values.size !== wanted.size || [...values].some((v) => !wanted.has(v))) {
    throw new ValueError("Incomplete RTTI order");
  }
  return sorted([...order.entries()]).map(([, name]) => name);
}

/** Make a data-only COFF object. Keep external names and DIR32 references. */
export function pack(records: Record_[]): Obj {
  const definitions = new Map<string, number>();
  records.forEach(([name], i) => definitions.set(name, 3 * i + 2));
  if (definitions.size !== records.length) throw new ValueError("Duplicate COFF names");
  const keys = new Set<string>();
  for (const [, , , refs] of records) for (const [, key] of refs) keys.add(key);
  const externals = sorted([...keys].filter((k) => !definitions.has(k)));
  const slots = new Map<string, number>(definitions);
  externals.forEach((key, i) => slots.set(key, 3 * records.length + i));
  const strings: Buffer[] = [];
  let stringsLength = 0;

  const symbol = (key: string, section: number): Buffer => {
    const offset = 4 + stringsLength;
    const label = Buffer.concat([Buffer.from(key, "ascii"), Buffer.alloc(1)]);
    strings.push(label);
    stringsLength += label.length;
    return struct.pack("<IIIhHBB", 0, offset, 0, section, 0, 2, 0);
  };

  const headers: Buffer[] = [];
  const symbols: Buffer[] = [];
  const data: Buffer[] = [];
  let dataLength = 0;
  const prefix = 20 + 40 * records.length;
  records.forEach(([name, section, blob, refs], k) => {
    const i = k + 1;
    if (![".data", ".rdata", ".rdata$r"].some((s) => bytesEq(section, bl(s)))) throw new ValueError(repr(section));
    const flags = bytesEq(section, bl(".data")) ? 0xc0301040 : 0x40301040;
    const at = prefix + dataLength;
    data.push(blob);
    dataLength += blob.length;
    headers.push(
      struct.pack(
        "<8sIIIIIIHHI",
        section,
        0,
        0,
        blob.length,
        at,
        refs.length ? at + blob.length : 0,
        0,
        refs.length,
        0,
        flags,
      ),
    );
    for (const [pos, target] of refs) {
      if (!(0 <= pos && pos <= blob.length - 4)) throw new ValueError(name);
      const rel = struct.pack("<IIH", pos, at_(slots, target), 6);
      data.push(rel);
      dataLength += rel.length;
    }
    symbols.push(struct.pack("<8sIhHBBIHHIhB3x", section, 0, i, 0, 3, 1, blob.length, refs.length, 0, 0, 0, 2));
    symbols.push(symbol(name, i));
  });
  for (const key of externals) symbols.push(symbol(key, 0));
  const symbolBytes = Buffer.concat(symbols);
  const header = struct.pack("<HHIIIHH", 0x14c, records.length, 0, prefix + dataLength, symbolBytes.length / 18, 0, 0);
  return new coff.Object(
    Buffer.concat([header, ...headers, ...data, symbolBytes, struct.pack("<I", 4 + stringsLength), ...strings]),
  );
}

/** Check each remaining table against the target before LINK receives it. */
export function table_records(pe: any): [Record_[], Map<string, number>] {
  const tables: Record_[] = [];
  const addresses = new Map<string, number>();
  for (const [key, target, blob] of adjacent() as Iterable<[string, number, Buffer]>) {
    if (addresses.has(key) || [...addresses.values()].includes(target)) throw new ValueError(`Duplicate array: ${key}`);
    addresses.set(key, target);
    if (!bytesEq(pe.get_data(target - 0x400000, blob.length), blob)) {
      throw new ValueError(`Check ${key}, ${blob.length} bytes`);
    }
    tables.push([key, target >= 0x705000 ? bl(".data") : bl(".rdata"), blob, []]);
  }
  return [tables, addresses];
}

/**
 * Keep the GUID COMDATs in their actual SDK objects.
 *
 * The installed x86 SDK has the required 84 public definitions in
 * three members. Link those sections under their original names.
 * Omit the other definitions and the SDK-specific debug records,
 * leaving the compiler's object metadata and GUIDs intact.
 */
export function sdk_guids(link: any, files: Map<number, [string, Obj]>, parts: initialized.Part[], pe: any): void {
  const targets = new PyDict<[string, string], number>();
  for (const row of DictReader(
    here(import.meta.url)
      .join("sdk-guids.tsv")
      .read_text("ascii"),
    "\t",
  )) {
    targets.set([row["library"]!, row["symbol"]!], int(row["target"]!, 16));
  }
  const used = new Set(parts.filter((p) => p.target).map((p) => p.target));
  const values = new Set(targets.values());
  if (values.size !== 84 || targets.size !== 84 || [...values].some((v) => used.has(v))) {
    throw new ValueError("Incomplete or overlapping SDK GUID layout");
  }
  for (const library of ["dxguid.lib", "uuid.lib"]) {
    for (const [member, raw] of coff.archive(find_lib(library))) {
      if (!bytesEq(bslice(raw, 0, 2), bl("L\x01"))) continue;
      const obj = new coff.Object(raw);
      const kept = new Set<number>();
      const tu = "guids/" + new Path(member).stem;
      const i = link.args.length;
      for (const [at, value, section, , storage, aux] of obj.symbols()) {
        if (section <= 0 || storage !== 2 || aux) continue;
        const name = obj.name(at);
        const target = targets.pop([library, name], null as unknown as number);
        if (target === null) continue;
        const h = obj.headers[section - 1];
        const start = obj.uint(h + 20);
        if (value || !start || obj.uint(h + 16) !== 16 || obj.uint(h + 32) || !(obj.uint(h + 36) & coff.COMDAT)) {
          throw new ValueError(`Expected a standalone GUID for ${name}`);
        }
        const blob = bslice(obj.data, start, start + 16);
        if (!bytesEq(pe.get_data(target - 0x400000, 16), blob)) {
          throw new ValueError(`SDK value differs at ${format(target, "08x")} for ${name}`);
        }
        kept.add(section);
        parts.push(new initialized.Part(i, tu, section, name, at, 0, 16, ".rdata", true, 2, blob, target, 16, name));
      }
      if (!kept.size) continue;
      obj.headers.forEach((h, k) => {
        const s = k + 1;
        if (kept.has(s)) return;
        if (bytesEq(bslice(obj.data, h, h + 6), bl(".rdata"))) obj.discard(s);
        else if (
          [".debug$S", ".debug$T", ".chks64", ".drectve"].some((n) =>
            bytesEq(brstrip(bslice(obj.data, h, h + 8), bl("\0")), bl(n)),
          )
        ) {
          obj.data.set(bl(".skipdbg"), h);
          obj.put(h + 36, 0x40000840);
        } else {
          throw new ValueError(`Unexpected section in ${member}`);
        }
      });
      link.args.push((link.out as Path).join("obj", tu + ".obj").toString());
      files.set(i, [tu, obj]);
    }
  }
  if (targets.size) {
    throw new ValueError(`Missing x86 SDK symbols: ${repr(sorted([...targets.keys()]).map((t) => Tuple.of(...t)))}`);
  }
}

/** Compile type metadata in isolation, keeping no code or export directives. */
export function add(link: any, files: Map<number, [string, Obj]>, parts: initialized.Part[]): void {
  const work = (link.out as Path).join("rtti");
  work.mkdir(false, true);
  const obj = work.join("records.obj");
  const src = here(import.meta.url).join("types.cpp");
  run(
    [envreq("VC8_NATIVE_CL"), "/nologo", "/c", "/O2", "/GR", "/Gy", "/MT", "/Fo" + obj.toString(), src],
    work.join("compile.log"),
    work,
  );
  let b = new coff.Object(obj.read_bytes());
  const [raw, pe] = compare.reference();
  const fixups: Set<number> = compare.relocations(pe);
  const existing = new Map<number, initialized.Part>();
  for (const p of parts) if (p.target) existing.set(p.target, p);
  const records: Record_[] = [];
  const addresses = new Map<string, number>();
  for (const [at, , s, , , aux] of b.symbols()) {
    if (s <= 0 || aux) continue;
    const key = b.name(at);
    if (!key.startsWith("??_R")) continue;
    const h = b.headers[s - 1];
    const sec = brstrip(bslice(b.data, h, h + 8), Buffer.alloc(1));
    const pos = b.uint(h + 20);
    let blob = bslice(b.data, pos, pos + b.uint(h + 16));
    const refs: [number, string][] = [];
    for (let j = 0; j < (b.uint(h + 32) & 65535); j++) {
      const [v, k, t] = struct.unpack_from("<IIH", b.data, b.uint(h + 24) + 10 * j);
      if (t !== 6) throw new ValueError(key);
      refs.push([v, b.name(b.table + k * 18)]);
    }
    if (key.startsWith("??_R0")) {
      // Treat pre-existing decorated name arrays as the trailing
      // field. Their symbols and all existing references stay valid.
      if (!eq(refs, [[0, "??_7type_info@@6B@"]])) throw new ValueError(key);
      const name = bslice(blob, 8);
      const sites = [...fixups].filter(
        (v) => 0x305000 <= v && v < 0x34c6c8 && bstartswith(raw, name, v + 8) && pe.get_dword_at_rva(v) === 0x6f28f8,
      );
      if (sites.length !== 1) throw new ValueError(key);
      const target = 0x400000 + sites[0];
      addresses.set(key, target);
      if (existing.has(target + 8)) {
        if (!bstartswith(existing.get(target + 8)!.blob, name)) throw new ValueError(key);
        blob = bslice(blob, 0, 8);
      }
    }
    records.push([key, sec, blob, refs]);
  }
  if (records.length !== 27 || addresses.size !== 27) throw new ValueError("Unexpected RTTI output");
  const [tables, locations] = table_records(pe);
  records.push(...tables);
  for (const [k, v] of locations) addresses.set(k, v);
  sdk_guids(link, files, parts, pe);
  // Include only zero-initializers from the checked BSS groups. The
  // final link validates their COFF spans and all seven map positions.
  for (const [target, [, size, name]] of zerofill.READ_ONLY as Map<number, [string, number, string]>) {
    if (!bytesEq(pe.get_data(target - 0x400000, size), Buffer.alloc(size))) {
      throw new ValueError(`Expected read-only zeros for ${name}`);
    }
    if (existing.has(target)) {
      if (existing.get(target)!.name !== name) throw new ValueError(`Unexpected alias for ${name}`);
      continue;
    }
    records.push([name, bl(".rdata"), Buffer.alloc(size), []]);
    addresses.set(name, target);
  }
  // These scalar records follow the DirectDraw GUIDs or sit between the
  // LTCG strings. They correspond to two size constants, IPv4 loopback
  // and IMAGE_FILE_MACHINE_I386.
  records.push(
    ["_crashLengths", bl(".rdata"), struct.pack("<II", 16, 1024), []],
    ["_crashLoopback", bl(".rdata"), Buffer.from([127, 0, 0, 1]), []],
    ["_crashMachine", bl(".rdata"), struct.pack("<I", 0x14c), []],
  );
  b = pack(records);
  const i = link.args.length;
  link.args.push(work.join("types.obj").toString());
  files.set(i, ["types", b]);
  for (const [at, , s, , , aux] of b.symbols()) {
    if (s <= 0 || aux || !addresses.has(b.name(at))) continue;
    const name = b.name(at);
    const h = b.headers[s - 1];
    const start = b.uint(h + 20);
    const blob = bslice(b.data, start, start + b.uint(h + 16));
    const sec = decode(brstrip(bslice(b.data, h, h + 8), Buffer.alloc(1)));
    parts.push(
      new initialized.Part(
        i,
        "types",
        s,
        name,
        at,
        0,
        blob.length,
        sec,
        true,
        2,
        blob,
        at_(addresses, name),
        blob.length,
        name,
      ),
    );
  }
}
