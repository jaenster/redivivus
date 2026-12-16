// Order runtime constants and later game literals using the x86 KB971090 objects.

import * as build from "./build.ts";
import * as coff from "./coff.ts";
import * as compare from "./compare.ts";
import * as ini from "./initialized.ts";
import { OUTPUT } from "./compare.ts";
import { reporter_constants } from "./debug_directory.ts";
import {
  Counter,
  CsvWriter,
  DictReader,
  KeyError,
  Path,
  PyError,
  ValueError,
  at as at_,
  b as bl,
  brstrip,
  bslice,
  bytesEq,
  environ,
  findall,
  format,
  getdefault,
  idx as idx_,
  int,
  max,
  min,
  pop,
  repr,
  shutil,
  sorted,
  sortInPlace,
  splitlines,
  strip,
  struct,
  unpack1,
  zip,
} from "./std.ts";

type Obj = coff.Object;
type Part = ini.Part;
/** (member, section, size, align, comdat, target, blob) */
type Constant = [string, number, number, number, boolean, number, Buffer];

export const FIRST = 0x6f2858;
export const END = 0x6ff938;
// Additional member starts observed between unambiguous contributions.
// Never take data for an initializer from the reference image.
export const ADDITIONAL = new Map<string, number>([
  ["sin_pentium4.obj", 0x6f7ee0],
  ["undname.obj", 0x6fa7f8],
  ["fpinit.obj", 0x6f2874],
  ["gs_report.obj", 0x6f28fc],
  ["frame.obj", 0x6f3104],
]);
// Each complete table starts one word before its public symbol. The
// deleting destructors and virtual functions identify these contributions.
export const VIRTUAL_TABLES = new Map<string, number>([
  ["type_info@@", 0x6f28f4],
  ["bad_exception@std@@", 0x6f3108],
  ["exception@std@@", 0x6f9118],
  ["bad_cast@std@@", 0x6f9138],
  ["bad_typeid@std@@", 0x6f9144],
  ["__non_rtti_object@std@@", 0x6f9150],
  ["DNameNode@@", 0x6fa978],
  ["charNode@@", 0x6fa988],
  ["pDNameNode@@", 0x6fa998],
  ["DNameStatusNode@@", 0x6fa9a8],
  ["pcharNode@@", 0x6fa9b8],
]);

/** os.environ[name] */
function envreq(name: string): string {
  const v = environ[name];
  if (v === undefined) throw new KeyError(repr(name));
  return v;
}

function removeprefix(s: string, p: string): string {
  return s.startsWith(p) ? s.slice(p.length) : s;
}

/** bytes.find(sub, start, end) */
function bfind(data: Uint8Array, sub: Uint8Array, start: number, end = data.length): number {
  const n = data.length;
  const s = start < 0 ? Math.max(n + start, 0) : start;
  const e = end < 0 ? Math.max(n + end, 0) : Math.min(end, n);
  if (s > n) return -1;
  const i = Buffer.from(data.buffer, data.byteOffset, e).indexOf(sub, s);
  return i >= 0 && i + sub.length <= e ? i : -1;
}

/** bytes.startswith(prefix, start) */
function bstartswith(data: Uint8Array, prefix: Uint8Array, start = 0): boolean {
  const n = data.length;
  const s = start < 0 ? Math.max(n + start, 0) : start;
  if (s > n) return false;
  return bytesEq(bslice(data, s, s + prefix.length), prefix);
}

class StopIteration extends PyError {}

function next_<T>(items: Iterable<T>): T {
  for (const x of items) return x;
  throw new StopIteration();
}

/** Return an address only for a unique match of all non-relocated runs. */
export function constant_address(ref: Buffer, b: Obj, h: number): number {
  const offset = b.uint(h + 20);
  const size = b.uint(h + 16);
  const data = bslice(b.data, offset, offset + size);
  const rel = b.uint(h + 24);
  const count = b.uint(h + 32) & 65535;
  const fields: number[] = [];
  for (let j = 0; j < count; j++) fields.push(b.uint(rel + j * 10));
  sortInPlace(fields);
  const segments: [number, Buffer][] = zip([0, ...fields.map((x) => x + 4)], [...fields, size])
    .filter(([a, z]) => z > a)
    .map(([a, z]) => [a, bslice(data, a, z)]);
  if (!segments.length) return 0;
  const [at, pattern] = max(segments, (x) => x[1].length);
  if (pattern.length < 4) return 0;
  let hit = bfind(ref, pattern, FIRST - 0x400000, 0x2fb000);
  let result = 0;
  while (hit >= 0) {
    const anchor = hit - at;
    if (segments.every(([x, y]) => bytesEq(bslice(ref, anchor + x, anchor + x + y.length), y))) {
      if (result) return 0;
      result = anchor + 0x400000;
    }
    hit = bfind(ref, pattern, hit + 1, 0x2fb000);
  }
  return result;
}

export function measure(members: string[], done: Set<string>): Map<string, Constant> {
  const [ref] = compare.reference();
  const rows = new Map<string, Constant>();
  members.forEach((member, idx) => {
    const b = new coff.Object(OUTPUT.join("crt", member).read_bytes());
    const keys = new Map<number, [string, number][]>();
    for (const [at, , s, , cl, aux] of b.symbols()) {
      if (s > 0 && !aux) getdefault(keys, s, () => []).push([b.name(at), cl]);
    }
    b.headers.forEach((h, k) => {
      const section = k + 1;
      const size = b.uint(h + 16);
      if (!size || !bytesEq(brstrip(bslice(b.data, h, h + 8), bl("\0")), bl(".rdata"))) return;
      const align = 1 << Math.max(((b.uint(h + 36) >>> 20) & 15) - 1, 0);
      const cm = !!(b.uint(h + 36) & coff.COMDAT);
      const [key, storage] = idx_(
        getdefault(keys, section, () => []),
        0,
      );
      let label: string;
      if (cm && storage === 2) {
        if (rows.has(key) || done.has(removeprefix(key, "_"))) return;
        label = key;
      } else {
        label = `_d${format(idx, "03x")}${format(section, "03x")}`;
      }
      let target = constant_address(ref, b, h);
      if (!cm) target = ADDITIONAL.get(member) ?? target;
      if (key.startsWith("??_7") && key.endsWith("6B@")) target = VIRTUAL_TABLES.get(key.slice(4, -3)) ?? target;
      const raw = b.uint(h + 20);
      const blob = bslice(b.data, raw, raw + size);
      // The five consecutive DLL notification codes have short,
      // non-unique byte strings. Check names, values and the full run.
      if (key.includes("@NativeDll@<CrtImplementationDetails>@@0IB")) {
        const events = ["ProcessDetach", "ProcessAttach", "ThreadAttach", "ThreadDetach", "ProcessVerifier"];
        const code = events.indexOf(key.slice(1).split("@")[0]);
        if (code < 0) throw new ValueError("tuple.index(x): x not in tuple");
        target = 0x6f28d0 + code * 4;
        if (
          !bytesEq(blob, struct.pack("<I", code)) ||
          !bytesEq(bslice(ref, 0x2f28d0, 0x2f28e4), struct.pack("<5I", 0, 1, 2, 3, 4))
        ) {
          throw new ValueError(`Unexpected CRT event ${key}`);
        }
      }
      if (key === "??_C@_0L@EGPHHEKN@?$DMellipsis?$DO?$AA@") {
        target = 0x6faa34;
        if (!bstartswith(ref, blob, target - 0x400000)) throw new ValueError("Unexpected CRT ellipsis string");
      }
      rows.set(label, [member, section, size, align, cm, target, blob]);
    });
  });
  return rows;
}

/**
 * Resolve short, repeated CRT strings by their users.
 *
 * The startup link already places CRT code at its final addresses.
 * Match only shared HIGHLOW sites in that interval. For read-only arrays
 * with a known address, the object's DIR32 references identify the
 * referenced strings even when there is no direct call-site reference.
 * A site is useful only if every byte of the compiler literal agrees.
 */
export function resolve_literals(link: any, rows: Map<string, Constant>): number {
  const [ref, original] = compare.reference();
  const probe = compare.read_pe((link.base as Path).join("Game.exe").read_bytes());
  const literal = new Map<string, Buffer>();
  for (const [k, v] of rows) if (k.startsWith("??_C@")) literal.set(k, v[v.length - 1] as Buffer);
  const names = new Map<number, string>();
  for (const [sym, addr] of findall(/^ 0002:\w+ +(\S+) +(\w+) /m, link.map)) {
    if (literal.has(sym)) names.set(int(addr, 16), sym);
  }
  const votes = new Map<string, Set<number>>();

  const suggest = (key: string, va: number): void => {
    if (literal.has(key) && FIRST <= va && va < 0x6fb000 && bstartswith(ref, literal.get(key)!, va - 0x400000)) {
      getdefault(votes, key, () => new Set()).add(va);
    }
  };

  const sites = (pe: any): Set<number> => {
    const out = new Set<number>();
    for (const block of pe.DIRECTORY_ENTRY_BASERELOC) {
      for (const x of block.entries) if (x.type === 3 && 0x281000 <= x.rva && x.rva < 0x2b0000) out.add(x.rva);
    }
    return out;
  };

  const probeSites = sites(probe);
  for (const rva of sites(original)) {
    if (!probeSites.has(rva)) continue;
    const key = names.get(probe.get_dword_at_rva(rva));
    if (key) suggest(key, original.get_dword_at_rva(rva));
  }
  const cache = new Map<string, Obj>();
  for (const [member, section, , , , va, blob] of rows.values()) {
    if (!va) continue;
    if (!cache.has(member)) cache.set(member, new coff.Object(OUTPUT.join("crt", member).read_bytes()));
    const obj = cache.get(member)!;
    const h = obj.headers[section - 1];
    for (let j = 0; j < (obj.uint(h + 32) & 65535); j++) {
      const [pos, index, kind] = struct.unpack_from("<IIH", obj.data, obj.uint(h + 24) + 10 * j);
      if (kind !== 6) continue;
      const key = obj.name(obj.table + 18 * index);
      const value = struct.unpack_from("<I", ref, va - 0x400000 + pos)[0] - struct.unpack_from("<I", blob, pos)[0];
      suggest(key, value);
    }
  }

  // The time-of-day and weekday strings also occur as suffixes.
  // Only one word-aligned copy of each belongs to the CRT.
  for (const [key, blob] of literal) {
    if ([bl("AM\0"), bl("PM\0"), bl("Sat\0")].some((x) => bytesEq(blob, x))) {
      for (let pos = FIRST; pos < 0x6fb000; pos += 4) suggest(key, pos);
    }
  }
  for (const [key, choices] of votes) {
    const va = unpack1(choices);
    const [member, s, size, align, cm, old, data] = at_(rows, key);
    if (old && old !== va) throw new ValueError(`Conflicting literal location for ${key}`);
    rows.set(key, [member, s, size, align, cm, va, data]);
  }
  return votes.size;
}

/** Seat non-overlapping anchors, then fit unpaired data into free intervals. */
export function allocate(runtime: Map<string, Constant>, game: Map<string, Part>): Map<string, [number, number]> {
  const sizes = new Map<string, [number, number, number]>();
  for (const [k, p] of game) {
    sizes.set(k, [p.size, FIRST <= p.target && p.target < END ? Math.min(8, p.target & -p.target) : 8, p.target]);
  }
  for (const [k, [, , size, align, , va]] of runtime) sizes.set(k, [size, align, va]);
  const spans: [number, string][] = [];
  const pending: string[] = [];
  for (const [k, [, , pos]] of sorted([...sizes.entries()], (x) => [x[1][2], -x[1][0]])) {
    if (
      !(FIRST <= pos && pos < END) ||
      (spans.length && spans[spans.length - 1][0] + sizes.get(spans[spans.length - 1][1])![0] > pos)
    ) {
      pending.push(k);
      continue;
    }
    spans.push([pos, k]);
  }
  const holes: [number, number][] = [];
  for (const [[x, k], [y]] of zip(spans, spans.slice(1))) {
    if (x + sizes.get(k)![0] < y) holes.push([x + sizes.get(k)![0], y]);
  }
  if (idx_(spans, 0)[0] > FIRST) holes.unshift([FIRST, spans[0][0]]);
  for (const k of sorted(pending, (n) => -sizes.get(n)![0])) {
    const [size, align] = sizes.get(k)!;
    const hole = min<[number, number] | null>(
      holes.filter((h) => ((h[0] + align - 1) & -align) + size <= h[1]),
      (h) => h![1] - h![0],
      null,
    );
    if (hole === null) throw new ValueError(`Cannot place constant ${k}`);
    const dest = (hole[0] + align - 1) & -align;
    hole[0] = dest + size;
    spans.push([dest, k]);
  }
  sortInPlace(spans);
  if (spans[0][0] !== FIRST) throw new ValueError("Missing initial runtime constant");
  const end = spans[spans.length - 1][0] + sizes.get(spans[spans.length - 1][1])![0];
  const result = new Map<string, [number, number]>();
  for (const [[x, k], [y]] of zip(spans, [...spans.slice(1), [end, ""] as [number, string]])) result.set(k, [x, y - x]);
  return result;
}

export function archive(
  link: any,
  members: string[],
  rows: Map<string, Constant>,
  plan: Map<string, [number, number]>,
): void {
  const vc = new Path(envreq("VC8_NATIVE_CL")).parent;
  const folder = (link.out as Path).join("constants");
  folder.mkdir(false, true);
  const library = folder.join("libcmt.lib");
  const paths: Path[] = [];
  const by_member = new Map<string, Map<number, string>>();
  for (const [name, [member, s]] of rows) getdefault(by_member, member, () => new Map()).set(s, name);
  members.forEach((member, idx) => {
    const src = OUTPUT.join("crt", member);
    if (!by_member.has(member)) {
      paths.push(src);
      return;
    }
    const obj = new coff.Object(src.read_bytes());
    const keys = obj.split_asm(idx, bl(".rdata"));
    const selected: Part[] = [];
    for (const [section, name] of by_member.get(member)!) {
      const [, , size, , cm, , blob] = at_(rows, name);
      const [va, span] = at_(plan, name);
      if (name.startsWith("_d") && !keys.has(section) && cm) {
        let found: number | undefined;
        for (const [at, v, sec, , c, aux] of obj.symbols()) {
          if (sec === section && !aux && !v && c === 3) {
            found = at;
            break;
          }
        }
        if (found === undefined) throw new StopIteration();
        obj.publish(found, name);
      }
      const part = new ini.Part(idx, member, section, name, 0, 0, size, ".rdata", true, 2, blob, va, 0, name);
      part.size = span;
      selected.push(part);
    }
    ini.write_data(obj, selected);
    obj.write(folder.join(member));
    paths.push(folder.join(member));
  });
  const pdb = OUTPUT.join("crt/libcmt.pdb");
  if (pdb.is_file()) shutil.copyfile(pdb, folder.join(pdb.name));
  build.run(
    [
      vc.join("lib.exe"),
      build.response(folder.join("archive.rsp"), ["/nologo", "/out:" + library.toString(), ...paths]),
    ],
    folder.join("archive.log"),
  );
  const i = (link.args as string[]).findIndex((v) => v.endsWith("libcmt.lib"));
  if (i < 0) throw new StopIteration();
  link.args[i] = library.toString();
}

/** The constants occupy the interval after the first compiler string pool. */
export function extend(link: any, parts: Part[], active: Part[]): [string, string[]] {
  const lines = splitlines(OUTPUT.join("crt/archive.rsp").read_text("ascii"));
  const members = lines.filter((x) => strip(x, '"').endsWith(".obj")).map((x) => new Path(strip(x, '"')).name);
  const done = new Set(
    active
      .filter((p) => (0 < p.target && p.target < FIRST) || p.target >= 0x705000)
      .map((p) => removeprefix(p.name, "_")),
  );
  const runtime = measure(members, done);
  const game = new Map<string, Part>();
  for (const p of ini.nameparts(parts)) {
    if (FIRST <= p.target && p.target < 0x6ff960 && p.sym !== "_gszSCMD_Delim_1") game.set(p.name, p);
  }
  const atl = next_(parts.filter((p) => p.name.startsWith("??_7Thank_you@Define_the_symbol__ATL_MIXED@@")));
  atl.target = 0x6faff8;
  game.set(atl.name, atl);
  for (const k of game.keys()) runtime.delete(k);
  // Both whitespace literals have an LTCG copy in the later string pool.
  // The character '!' also appears in the earlier chat command table.
  for (const k of ["??_C@_01CLKCMJKC@?5?$AA@", "??_C@_02PHMGELLB@?6?6?$AA@", "??_C@_01DCLJPIOD@?$CB?$AA@"])
    pop(runtime, k);
  resolve_literals(link, runtime);
  const plan = allocate(runtime, game);
  archive(link, members, runtime, plan);
  const last = next_(active.filter((p) => p.target === 0x6f2840));
  last.size = FIRST - last.target;
  const included = new Set<Part>(active);
  for (const [k, p] of game) {
    [p.target, p.size] = at_(plan, k);
    if (!included.has(p)) active.push(p);
  }
  const writer = new CsvWriter("\t", "\n");
  writer.writerow(["target", "span", "symbol"]);
  writer.writerows([...plan.entries()].map(([name, [va, span]]) => [format(va, "08x"), span, name]));
  (link.out as Path).join("constants.tsv").write_text(writer.value, "utf-8", "strict", "");
  return [removeprefix(last.name, "_"), [...plan.keys()].map((n) => removeprefix(n, "_"))];
}

/**
 * Place the crash reporter literals using the startup probe.
 *
 * For an ambiguous literal, accept a position only when the reference
 * actually has the complete matching string there.
 */
export function order_reporter(link: any): void {
  const [ref] = compare.reference();
  const raw = (link.base as Path).join("Game.exe").read_bytes();
  const votes = new Map<number, Counter<number>>();
  for (const row of DictReader((link.base as Path).join("targets.tsv").read_text("utf-8"), "\t")) {
    if (row["original_region"] === ".rdata") {
      getdefault(votes, int(row["linked_target"]!, 16), () => new Counter()).inc(
        int(row["original_target"]!, 16),
        int(row["references"]!),
      );
    }
  }
  const placements = new Map<number, string>();
  for (const [name, origin] of reporter_constants(link) as Iterable<[string, number, string]>) {
    if (!name.startsWith("??_C@")) continue;
    const start = origin - 0x400000;
    const wide = name.startsWith("??_C@_1") ? 2 : 1;
    let stop = start;
    while (stop < raw.length && !bytesEq(bslice(raw, stop, stop + wide), Buffer.alloc(wide))) stop += wide;
    if (stop >= raw.length) throw new ValueError("Unterminated compiler string");
    const blob = bslice(raw, start, stop + wide);
    let choices = getdefault(votes, origin, () => new Counter<number>())
      .most_common()
      .map(([t]) => t)
      .filter(
        (t) => 0x6ff8e8 <= t && t < 0x700d00 && bytesEq(bslice(ref, t - 0x400000, t - 0x400000 + blob.length), blob),
      );
    if (!choices.length) {
      const hit = bfind(ref, blob, 0x2ff8e8, 0x300d00);
      if (hit === -1 || bfind(ref, blob, hit + 1, 0x300d00) !== -1) continue;
      choices = [hit + 0x400000];
    }
    placements.set(choices[0], name);
  }
  if (placements.size !== 105) throw new ValueError("Check the crash reporter literal pool");

  // Compiler constants interleaved with the later crashy string pool.
  const gaps = new Map<number, string>([
    [0x6ff940, "crashLengths"],
    [0x6ff9b8, "crashLoopback"],
    [0x6ffbac, "crashMachine"],
  ]);
  const keys: string[] = [];
  for (const [addr, name] of sorted([...placements.entries()])) {
    if (addr === 0x6ff988) keys.push("??_7Report@crashy@@6B@");
    if (gaps.has(addr)) keys.push(gaps.get(addr)!);
    keys.push(name);
  }
  link.order.push(...keys);
  const writer = new CsvWriter("\t", "\n");
  writer.writerow(["target", "symbol"]);
  writer.writerows(sorted([...placements.entries()]).map(([addr, name]) => [format(addr, "08x"), name]));
  (link.out as Path).join("literals.tsv").write_text(writer.value, "utf-8", "strict", "");
}
