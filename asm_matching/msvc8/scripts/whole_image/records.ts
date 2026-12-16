// Place the last small VC8 data and RTTI records before the game's BSS.

import * as coff from "./coff.ts";
import * as metadata from "./metadata.ts";
import { run } from "./build.ts";
import {
  DictReader,
  KeyError,
  Path,
  PyError,
  ValueError,
  b as bl,
  brstrip,
  bslice,
  bytesEq,
  environ,
  eq,
  repr,
  sorted,
  struct,
  unpack1,
} from "./std.ts";

type Obj = coff.Object;

/** os.environ[name] */
function envreq(name: string): string {
  const v = environ[name];
  if (v === undefined) throw new KeyError(repr(name));
  return v;
}

function removeprefix(s: string, p: string): string {
  return s.startsWith(p) ? s.slice(p.length) : s;
}

function anyNonzero(data: Uint8Array): boolean {
  for (const x of data) if (x) return true;
  return false;
}

function ljust(data: Uint8Array, size: number): Buffer {
  if (data.length >= size) return Buffer.from(data);
  const out = Buffer.alloc(size);
  out.set(data);
  return out;
}

function listIndex<T>(items: T[], value: T): number {
  for (let i = 0; i < items.length; i++) if (eq(items[i], value)) return i;
  throw new ValueError(`${repr(value)} is not in list`);
}

class StopIteration extends PyError {}

function next_<T>(items: Iterable<T>): T {
  for (const x of items) return x;
  throw new StopIteration();
}

export function section_for(obj: Obj, name: string): number {
  const found: number[] = [];
  for (const [j, v, k, , , aux] of obj.symbols()) {
    if (k > 0 && !v && !aux && obj.name(j) === name) found.push(k);
  }
  return unpack1(found);
}

/**
 * Find the order key of one file-local symbol by its compiled name.
 *
 * The keys number the initialized contributions in link order. They
 * move whenever an earlier source file gains or loses a definition.
 */
export function private_key(link: any, symbol: string): string {
  const rows = DictReader((link.base as Path).join("parts.tsv").read_text("utf-8", "strict", ""), "\t");
  return unpack1(rows.filter((r) => r["source_symbol"]!.startsWith(symbol)).map((r) => r["order_key"]!));
}

export function compile_data(out: Path, source: Path, flags: string[]): Obj {
  const dest = out.join(source.stem + "-metadata.obj");
  run(
    [envreq("VC8_NATIVE_CL"), "/nologo", "/c", "/O2", "/Gy", "/MT", ...flags, "/Fo" + dest.toString(), source],
    dest.with_suffix(".log"),
    out,
  );
  return new coff.Object(dest.read_bytes());
}

/** Lay out compiler constants from this VC8 SDK's ATL Registry parser. */
export function atl(link: any): void {
  const key = "??_C@_05PDIKPLII@AppID?$AA@";
  const [i, , tu] = next_((link.units as [number, Path, string][]).filter((u) => u[2] === "Source/globals/globals"));
  const obj = new coff.Object(new Path(link.args[i]).read_bytes());
  obj.trim_zeros(section_for(obj, key), 8);
  link.save(i, tu, obj);
  const src = (link.out as Path).join("atl.cpp");
  src.write_text("#include <atlbase.h>\n", "ascii");
  const inc = new Path(envreq("VC8_NATIVE_CL")).parents[1].join("atlmfc/include");
  const b = compile_data(link.out, src, ["/I" + inc.toString(), "/EHsc", "/GF", "/DWIN32", "/D_WINDOWS", "/DNDEBUG"]);
  // The constants and the eight pointers occur in object order from Delete
  // through MAX_TYPE. The one-character "B" is already in the literal pool.
  const first = section_for(b, "??_C@_06JBKGCNBB@Delete?$AA@");
  const last = section_for(b, "?MAX_TYPE@CRegParser@ATL@@1HB");
  const shared = section_for(b, "??_C@_01HMGJMAIH@B?$AA@");
  const labels = new Map<number, string>();
  for (const [j, v, s, ty, , u] of b.symbols()) {
    if (first <= s && s <= last && !u && !v && ty !== 32) labels.set(s, b.name(j));
  }
  const origin = 0x6fad94;
  let cursor = origin;
  const entries: [string, number, Buffer, [number, string][]][] = [];
  for (const k of sorted(labels.keys())) {
    const h = b.headers[k - 1];
    const sec = brstrip(bslice(b.data, h, h + 8), bl("\0"));
    if (k === shared || !(bytesEq(sec, bl(".rdata")) || bytesEq(sec, bl(".data")))) continue;
    const align = 1 << Math.max(2, ((b.uint(h + 36) >>> 20) & 15) - 1);
    cursor = (cursor + align - 1) & -align;
    if (entries.length) {
      const [name, at, blob, refs] = entries[entries.length - 1];
      entries[entries.length - 1] = [name, at, ljust(blob, cursor - at), refs];
    }
    const start = b.uint(h + 20);
    const blob = bslice(b.data, start, start + b.uint(h + 16));
    const refs: [number, string][] = [];
    for (let j = 0; j < (b.uint(h + 32) & 65535); j++) {
      const [pos, idx, kind] = struct.unpack_from("<IIH", b.data, b.uint(h + 24) + j * 10);
      if (kind !== 6) throw new ValueError("Expected an x86 DIR32 pointer");
      refs.push([pos, b.name(b.table + 18 * idx)]);
    }
    entries.push([labels.get(k)!, cursor, blob, refs]);
    cursor += blob.length;
  }
  if (cursor !== 0x6fafc4 || entries.reduce((t, [, , , r]) => t + r.length, 0) !== 8) {
    throw new ValueError("Changed ATL data");
  }
  const dest = (link.out as Path).join("atlvalues.obj");
  metadata.pack(entries.map(([name, , z, refs]) => [name, bl(".rdata"), z, refs])).write(dest);
  const pos = listIndex(link.order, key) + 1;
  link.order.splice(pos, 0, ...entries.map(([name]) => removeprefix(name, "_")));
  link.args.push(dest.toString());
}

/** Put crashy::Report's type descriptor ahead of DebugHelp's nonzero storage. */
export function tail(link: any, early: Buffer, handle: string, pointers: [unknown, string][]): string {
  const name = "??_R0?AVReport@crashy@@@8";
  // The descriptor VC8 emits: the type_info vftable, a null spare
  // pointer and the decorated name, padded to the next record.
  const buf = ljust(
    Buffer.concat([Buffer.alloc(8), bl("."), Buffer.from(name.slice(5, -2), "ascii"), Buffer.alloc(1)]),
    28,
  );
  if (buf.length !== 28 || early.length !== 56) throw new ValueError("Unexpected VC8 type record");
  early.set(buf, 0);
  const refs: [number, string][] = [[0, "??_7type_info@@6B@"]];
  pointers.forEach(([, target], j) => refs.push([28 + 4 * j, target]));
  const obj = metadata.pack([[name, bl(".data"), early, refs]]);
  pointers.forEach(([symbol], j) => obj.external(symbol as string, 1, 28 + 4 * j));
  obj.external(handle, 1, 40);
  obj.data[obj.table + 32] = 6; // SELECT_LARGEST over the LTCG record of the same name
  const path = (link.out as Path).join("report.obj");
  obj.write(path);
  link.args.push(path.toString());
  return name;
}

export function read_only_tree(link: any, obj: Obj, sec: number): void {
  // The deflate extra-bit counts belong next to the preceding table.
  const lengths = private_key(link, "?extra_dbits@@3PAHA");
  obj.trim_zeros(section_for(obj, lengths), 120);
  const h = obj.headers[sec - 1];
  if (obj.uint(h + 16) !== 80 || obj.uint(h + 32) & 65535) throw new ValueError("Unexpected extra_blbits table");
  for (const at of [h, obj.definition(sec)]) struct.pack_into("<8s", obj.data, at, bl(".rdata"));
  obj.put(h + 36, 0x40301040);
  const counts = private_key(link, "?extra_blbits@@3PAHA");
  link.order.splice(listIndex(link.order, removeprefix(lengths, "_")) + 1, 0, removeprefix(counts, "_"));
}

/**
 * Audit every initialized section left out of the address order.
 *
 * Reject live unaccounted-for symbols instead of silently removing data.
 * The input contains small private variables and unused local statics
 * emitted by VC8 that would otherwise move the start of zero-fill.
 */
export function unplaced(link: any): void {
  const keyed = new Set<string>(link.order);
  const tree = private_key(link, "?extra_blbits@@3PAHA");
  const removed: string[] = [];
  const special: string[] = [];
  for (const [i, , tu] of link.units as [number, Path, string][]) {
    const obj = new coff.Object(new Path(link.args[i]).read_bytes());
    const secs = new Map<number, number>();
    obj.headers.forEach((h, k) => {
      if (bytesEq(bslice(obj.data, h, h + 6), bl(".data\0")) && obj.uint(h + 16) && !(obj.uint(h + 36) & 0x800)) {
        secs.set(k + 1, h);
      }
    });
    if (!secs.size) continue;
    const labels = new Map<number, string[]>();
    for (const s of secs.keys()) labels.set(s, []);
    for (const [at, , s, , , aux] of obj.symbols()) {
      if (secs.has(s) && !aux) labels.get(s)!.push(obj.name(at));
    }
    let used: Set<number> | null = null;
    let changed = false;
    for (const [s, h] of secs) {
      const names = labels.get(s)!;
      if (names.some((name) => keyed.has(removeprefix(name, "_")))) continue;
      const p = obj.uint(h + 20);
      if (!names.length && !(obj.uint(h + 32) & 65535) && !anyNonzero(bslice(obj.data, p, p + obj.uint(h + 16))))
        continue;
      if (tu.endsWith("/trees") && names.includes(tree)) {
        read_only_tree(link, obj, s);
        special.push("tree");
      } else {
        if (used === null) used = obj.references();
        for (const [at, , k] of obj.symbols()) {
          if (k === s && used.has(Math.floor((at - obj.table) / 18))) {
            throw new ValueError(`Live unordered data in ${tu} section ${s}: ${repr(names)}`);
          }
        }
        obj.discard(s);
        removed.push(`${tu}\t${s}\t${obj.uint(h + 16)}\t${names.join(",")}`);
      }
      changed = true;
    }
    if (changed) link.save(i, tu, obj);
  }
  (link.out as Path)
    .join("unused-data.tsv")
    .write_text("tu\tsection\tsize\tnames\n" + removed.join("\n") + "\n", "utf-8");
  if (removed.length !== 50 || !eq(special, ["tree"])) {
    throw new ValueError(`Unordered data changed: ${removed.length} removed, ${repr(special)}`);
  }
}
