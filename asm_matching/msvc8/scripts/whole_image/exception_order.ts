// Order VC8 exception data in the final link using COFF subsection names.

import * as coff from "./coff.ts";
import * as compare from "./compare.ts";
import {
  IndexError,
  KeyError,
  Path,
  ValueError,
  b,
  bslice,
  bytesEq,
  eq,
  findall,
  format,
  getdefault,
  int,
  struct,
  u32,
} from "./std.ts";

export const MAGIC = struct.pack("<I", 0x19930522);

function one<T>(items: T[]): T {
  if (items.length !== 1) {
    throw new ValueError(
      items.length ? "too many values to unpack (expected 1)" : "not enough values to unpack (expected 1, got 0)",
    );
  }
  return items[0];
}

/** bytes.find(sub, start, end) */
function find(data: Uint8Array, sub: Uint8Array, start: number, end: number): number {
  const view = Buffer.from(data.buffer, data.byteOffset, Math.min(end, data.length));
  if (start > view.length) return -1;
  return view.indexOf(sub, start);
}

export type Block = [number, number, string, Buffer];

/** Yield each original .xdata$x, with its section symbol and public labels. */
export function* blocks(obj: coff.Object): Generator<Block> {
  const sections = new Map<number, number>();
  obj.headers.forEach((h, k) => {
    if (bslice(obj.data, h, h + 8).equals(b(".xdata$x"))) sections.set(k + 1, h);
  });
  if (!sections.size) return;
  const labels = new Map<number, string[]>();
  const records = new Map<number, number>();
  for (const [at, , s, , , aux] of obj.symbols()) {
    if (!sections.has(s)) continue;
    if (aux) {
      if (obj.name(at) !== ".xdata$x") throw new ValueError("Unexpected exception section definition");
      records.set(s, at);
    } else {
      getdefault(labels, s, () => []).push(obj.name(at));
    }
  }
  for (const [s, h] of sections) {
    const start = obj.uint(h + 20);
    if (!records.has(s)) throw new KeyError(String(s));
    const label = getdefault(labels, s, () => []);
    if (!label.length) throw new IndexError("list index out of range");
    yield [h, records.get(s)!, label[0], bslice(obj.data, start, start + obj.uint(h + 16))];
  }
}

/** Only change the section name. Leave data, COMDAT associations and relocations intact. */
export function order(obj: coff.Object, h: number, definition: number, target: number): void {
  const table = obj.table + obj.count * 18;
  const off = obj.uint(table);
  if (obj.data.length !== table + off || !(0x700a70 <= target && target < 0x702208)) {
    throw new ValueError(`Unexpected COFF string table or exception address ${format(target, "08x")}`);
  }
  const label = Buffer.from(`.xdata$${format(target, "08x")}\0`, "ascii");
  obj.data = Buffer.concat([obj.data, label]);
  obj.put(table, off + label.length);
  struct.pack_into("<8s", obj.data, h, Buffer.from(`/${off}`, "ascii"));
  struct.pack_into("<II", obj.data, definition, 0, off);
  // Splitting .xdata$x removes LINK's 8-byte group alignment from the
  // first record. Keep the alignment of the unsplit contribution.
  if (target === 0x700a70) obj.put(h + 36, u32((obj.uint(h + 36) & ~0xf00000) | 0x400000));
}

export function game(link: any): void {
  const [raw, pe] = compare.reference();
  // A handler ends with the address of its FuncInfo record in EAX
  // followed by a jump. Use that record as the anchor for its section.
  const addresses = new Map<string, number>();
  for (const r of compare.m.evidence("funcmap") as any[]) {
    const sym: string = r["symbol"];
    const start = int(r["start"], 16);
    const end = int(r["end"], 16);
    if (!sym.startsWith("__ehhandler$") || start >= 0x6ca570) continue;
    const data: Buffer = Buffer.from(pe.get_data(start - 0x400000, end - start));
    const candidates: number[] = [];
    for (let i = 0; i < data.length - 5; i++) {
      if (data[i] !== 0xb8 || data[i + 5] !== 0xe9) continue;
      const v = data.readUInt32LE(i + 1);
      if (0x700a70 <= v && v < 0x702208) candidates.push(v);
    }
    const info = one(candidates);
    if (!bytesEq(bslice(raw, info - 0x400000, info - 0x400000 + MAGIC.length), MAGIC)) throw new ValueError(sym);
    addresses.set(sym.replace("__ehhandler$", "__ehfuncinfo$"), info);
  }
  // SEH scope tables are referenced from their own prologues. The
  // three ATL records form a pointer chain starting at 006b1a37.
  const spans = new Map<string, [number, number]>([
    ["__sehtable$?EnqueueFormattedLogMessage@", [0x700c98, 28]],
    ["__sehtable$?WardenDecryptModule@", [0x7011a0, 12]],
    ["__sehtable$?ReadVersionResource@", [0x7011b0, 12]],
    ["__sehtable$?D2FileGetSignerOrganization@", [0x7011c0, 28]],
    ["__TI1?AVCAtlException@", [0x7020b4, 16]],
    ["__CTA1?AVCAtlException@", [0x7020c4, 8]],
    ["__CT??_R0?AVCAtlException@", [0x7020cc, 28]],
  ]);
  const seen = new Map<number, [string, Buffer]>();
  for (const [i, , tu] of link.units as [number, unknown, string][]) {
    const obj = new coff.Object(new Path(link.args[i]).read_bytes());
    let found = false;
    for (const [h, definition, sym, blob] of blocks(obj)) {
      let target: number;
      if (addresses.has(sym)) {
        const pos = blob.indexOf(MAGIC);
        if (pos < 0) throw new ValueError("subsection not found");
        target = addresses.get(sym)! - pos;
      } else {
        const [t, size] = one([...spans].filter(([key]) => sym.startsWith(key)).map(([, v]) => v));
        target = t;
        if (blob.length !== size) throw new ValueError(sym);
      }
      if (!seen.has(target)) seen.set(target, [sym, blob]);
      if (!eq(seen.get(target), [sym, blob])) throw new ValueError(`Conflicting exception records: ${sym}`);
      order(obj, h, definition, target);
      found = true;
    }
    if (found) link.save(i, tu, obj);
  }
  if (seen.size !== 60 || addresses.size !== 53) throw new ValueError("Incomplete game exception records");
}

/** Map scope tables by resolving local labels against the probe text. */
export function runtime(link: any, paths: Path[], folder: Path): void {
  const [raw] = compare.reference();
  const labels = new Map<string, number>(
    (findall(/^ 0001:\w+ +(\S+) +(\w+) /gm, link.map) as [string, string][]).map(([n, v]) => [n, int(v, 16)]),
  );
  // The two gaps between SEH groups in frame.obj contain the handler
  // for CallUnexpected and type metadata for std::bad_exception.
  const frame = new Map<string, [number, number]>([
    ["__ehfuncinfo$?CallUnexpected@", [0x7019a4, 88]],
    ["__TI2?AVbad_exception@", [0x701a64, 16]],
    ["__CTA2?AVbad_exception@", [0x701a74, 12]],
    ["__CT??_R0?AVbad_exception@", [0x701a80, 28]],
    ["__CT??_R0?AVexception@", [0x701a9c, 28]],
  ]);
  const seen = new Set<number>();
  paths.forEach((path, i) => {
    const obj = new coff.Object(path.read_bytes());
    const sections = [...blocks(obj)];
    if (!sections.length) return;
    const functions = new Map<number, number>();
    for (const [at, v, s, ty, , aux] of obj.symbols()) {
      if (!aux && !v && ty === 32 && s > 0 && labels.has(obj.name(at))) functions.set(s, labels.get(obj.name(at))!);
    }
    for (const [h, definition, sym, blob] of sections) {
      let target: number;
      if (sym.startsWith("__sehtable$")) {
        // Compare resolved bytes in memory only. Send the original
        // relocation-bearing record to LIB and LINK.
        const resolved = Buffer.from(blob);
        for (let j = 0; j < (obj.uint(h + 32) & 65535); j++) {
          const [p, idx, kind] = struct.unpack_from("<IIH", obj.data, obj.uint(h + 24) + 10 * j);
          const at = obj.table + idx * 18;
          const [val, sec] = struct.unpack_from("<Ih", obj.data, at + 8);
          if (kind !== 6 || !functions.has(sec)) throw new ValueError(`Unknown scope label in ${sym}`);
          const addend = struct.unpack_from("<I", blob, p)[0];
          struct.pack_into("<I", resolved, p, functions.get(sec)! + val + addend);
        }
        const match = find(raw, resolved, 0x301408, 0x3020b4);
        if (match < 0 || find(raw, resolved, match + 1, 0x3020b4) >= 0) {
          throw new ValueError(`No unique placement for ${sym}`);
        }
        target = match + 0x400000;
      } else {
        const [t, size] = one([...frame].filter(([key]) => sym.startsWith(key)).map(([, v]) => v));
        target = t;
        if (path.stem !== "frame" || blob.length !== size) throw new ValueError(sym);
      }
      order(obj, h, definition, target);
      seen.add(target);
    }
    paths[i] = folder.join(path.name);
    obj.write(paths[i]);
  });
  if (seen.size !== 99) throw new ValueError("Incomplete runtime scope tables");
}

/** Check every ordered record and the following import directory independently. */
export function verify(directory: Path, original: any, linked: any): void {
  const rows = findall(/^ 0002:(\w+) +\w+H \.xdata\$(00\w+)/gm, directory.join("Game.map").read_text("latin1")) as [
    string,
    string,
  ][];
  const base = linked.OPTIONAL_HEADER.ImageBase + linked.sections[1].VirtualAddress;
  if (rows.length !== 159 || rows.some(([pos, target]) => base + int(pos, 16) !== int(target, 16))) {
    throw new ValueError("LINK moved an ordered exception table");
  }
  if (
    original.OPTIONAL_HEADER.DATA_DIRECTORY[1].VirtualAddress !==
    linked.OPTIONAL_HEADER.DATA_DIRECTORY[1].VirtualAddress
  ) {
    throw new ValueError("Import directory moved after ordering exception records");
  }
  // Include the first six handlers and the compiler-generated LTCG tail.
  const start = 0x300a70;
  const end = 0x30244c;
  if (!bytesEq(original.get_data(start, end - start), linked.get_data(start, end - start))) {
    throw new ValueError("Exception records differ in the verified range");
  }
}
