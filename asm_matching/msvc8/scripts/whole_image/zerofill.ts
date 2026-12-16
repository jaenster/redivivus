// Plan zero-fill storage and emit a COFF object holding the resulting symbols.

import * as coff from "./coff.ts";
import * as compare from "./compare.ts";
import * as records from "./records.ts";
import * as build from "./build.ts";
import * as exception_order from "./exception_order.ts";
import * as initialized from "./initialized.ts";
import * as runtime from "./runtime.ts";
import { evidence } from "./compare.ts";
import {
  at,
  b,
  bisect_right,
  bslice,
  bytesEq,
  brstrip,
  Counter,
  CsvWriter,
  DictReader,
  environ,
  eq,
  findall,
  floordiv,
  format,
  fullmatch,
  getdefault,
  idx,
  int,
  KeyError,
  Path,
  print,
  PyDict,
  range,
  repr,
  shutil,
  sorted,
  splitlines,
  strip,
  struct,
  sum,
  Tuple,
  u32,
  unpack1,
  ValueError,
  zip,
} from "./std.ts";

// These compiler zero-initializers have read-only addresses in 1.14d.
// The four-byte send header shares the existing two-NUL string and its
// alignment padding. The other six get their own named contributions.
export const READ_ONLY = new Map<number, [string, number, string]>([
  [0x6def80, ["?gaBnSendRawBytesHeader@", 4, "??_C@_01LOCGONAA@?$AA?$AA@"]],
  [0x6e0498, ["_gaTableNullSub15_Data", 4, "_z6e0498"]],
  [0x6e0550, ["?gaTableNullSub22_Data@", 1, "_z6e0550"]],
  [0x6e0568, ["?gaTableNullSub23_Data@", 1, "_z6e0568"]],
  [0x6eb7c8, ["?gCoord_Dummy@", 8, "_z6eb7c8"]],
  [0x6eb7d4, ["_gnPathCalcDirectionVectorX_Pad0", 4, "_z6eb7d4"]],
  [0x6eb7d8, ["_gnPathCalcDirectionVectorY_Pad0", 4, "_z6eb7d8"]],
]);

/** A symbol row: (value, name, symbol offset, address, audit kind). */
export type SymbolRow = [number, string, number, number | null, string];

export class Part {
  tu: string;
  sec: number;
  definition: number;
  symbols: any[];
  start: number;
  size: number;
  symbol: string;
  addr: number | null;
  kind: string;
  fixed: boolean;
  hits: number;
  dest: number;
  omit: boolean;

  constructor(
    tu: string,
    sec: number,
    definition: number,
    symbols: any[],
    start: number,
    size: number,
    symbol: string,
    addr: number | null,
    kind: string,
    fixed = false,
    hits = 0,
    dest = 0,
    omit = false,
  ) {
    this.tu = tu;
    this.sec = sec;
    this.definition = definition;
    this.symbols = symbols;
    this.start = start;
    this.size = size;
    this.symbol = symbol;
    this.addr = addr;
    this.kind = kind;
    this.fixed = fixed;
    this.hits = hits;
    this.dest = dest;
    this.omit = omit;
  }

  __eq__(other: unknown): boolean {
    if (!(other instanceof Part)) return false;
    const keys = [
      "tu",
      "sec",
      "definition",
      "symbols",
      "start",
      "size",
      "symbol",
      "addr",
      "kind",
      "fixed",
      "hits",
      "dest",
      "omit",
    ] as const;
    return keys.every((k) => eq(this[k], other[k]));
  }

  __repr__(): string {
    return (
      `Part(tu=${repr(this.tu)}, sec=${repr(this.sec)}, definition=${repr(this.definition)}, ` +
      `symbols=${repr(this.symbols.map((row) => (Array.isArray(row) ? Tuple.of(...row) : row)))}, start=${repr(this.start)}, size=${repr(this.size)}, ` +
      `symbol=${repr(this.symbol)}, addr=${repr(this.addr)}, kind=${repr(this.kind)}, fixed=${repr(this.fixed)}, ` +
      `hits=${repr(this.hits)}, dest=${repr(this.dest)}, omit=${repr(this.omit)})`
    );
  }
}

function envAt(name: string): string {
  const v = environ[name];
  if (v === undefined) throw new KeyError(repr(name));
  return v;
}

/** Find missing placements supported by multiple absolute operands.
 *
 * With initialized data in place each named BSS symbol in the probe
 * has an address. Project each access to the base of its owning object.
 * Only use agreeing observations from functions at the original VA.
 */
export function predictions(link: any, parts: Part[]): void {
  const [ref, original] = compare.reference();
  const data: Buffer = link.base.join("Game.exe").read_bytes();
  const current = compare.read_pe(data);
  const oldSites: Set<number> = compare.m.relocations(original);
  const newSites: Set<number> = compare.m.relocations(current);
  const common = new Set([...oldSites].filter((x) => newSites.has(x)));
  const maps: Map<string, number[]> = compare.function_map(link.map);
  const addresses = new Map<string, Set<number>>();
  for (const [name, va] of findall(/^ 0003:\w+ +(\S+) +(\w+) /m, link.map)) {
    getdefault(addresses, name, () => new Set<number>()).add(int(va, 16));
  }
  const owners = new Map<number, Part>();
  for (const part of parts) {
    const values = getdefault(addresses, part.symbol, () => new Set<number>());
    if (values.size === 1) owners.set(values.values().next().value as number, part);
  }
  const starts = sorted(owners.keys());
  const votes = new Map<number, Counter<number>>();
  for (const [va, size, row] of compare.m.game_rows(original) as Iterable<[number, number, any]>) {
    const first = maps.get(`_r${format(va, "06x")}`);
    const positions = first && first.length ? first : maps.get(row["symbol"]);
    if (!eq(positions ?? null, [va])) continue;
    const rva = va - 0x400000;
    for (const pos of range(rva, rva + size - 3)) {
      if (!common.has(pos)) continue;
      const x: number = struct.unpack_from("<I", ref, pos)[0];
      const y: number = struct.unpack_from("<I", data, pos)[0];
      if (!(0x74d000 <= x && x < 0x995000)) continue;
      const i = bisect_right(starts, y) - 1;
      if (i < 0) continue;
      const base = starts[i];
      if (y - base < owners.get(base)!.size) getdefault(votes, base, () => new Counter<number>()).inc(x - (y - base));
    }
  }
  for (const [base, counts] of votes) {
    const p = owners.get(base)!;
    const [addr, hits] = counts.most_common(1)[0];
    if (!p.addr && hits >= 2 && hits * 4 >= sum(counts.values()) * 3) p.addr = addr;
    p.hits = counts.of(p.addr as number);
  }
}

export function* places(
  tu: string,
  b_: coff.Object,
  bytu: PyDict<[string, string], any[]>,
  pairs: PyDict<[string, string], number>,
  data_map: Map<string, number>,
): Generator<Part> {
  const sections = new Map<number, number>();
  b_.headers.forEach((h, j) => {
    if (bytesEq(brstrip(bslice(b_.data, h, h + 8), b("\0")), b(".bss$G")) && b_.uint(h + 16)) sections.set(j + 1, h);
  });
  const sy = new Map<number, SymbolRow[]>([...sections.keys()].map((s) => [s, []]));
  const defs = new Map<number, number>();
  for (const [at_, v, s, , , aux] of b_.symbols()) {
    if (!sections.has(s)) continue;
    if (aux) {
      defs.set(s, at_);
      continue;
    }
    const sym = b_.name(at_);
    let key = sym;
    if (sym.startsWith("?sgtDataTable@Parts@")) {
      key = "?sgtDataTable@MonsterTbls@DATATBLS@D2Common@@3UD2DataTableTxtStrc@@A";
    }
    const audit = bytu.get([tu, key]) ?? [];
    let addr: number | null = pairs.has([tu, key]) ? pairs.get([tu, key])! : null;
    if (data_map.has(key)) addr = data_map.get(key)!;
    sy.get(s)!.push([v, sym, at_, addr, audit.length ? audit[0]["kind"] : ""]);
  }
  for (const [s, h] of sections) {
    const size = b_.uint(h + 16);
    const rows = sorted(sy.get(s)!);
    if (!rows.length || rows[0][0]) throw new ValueError(`Unnamed BSS in ${tu}`);
    let j = 0;
    while (j < rows.length) {
      const [v, n, , a, k] = rows[j];
      let take = 1;
      if (n.startsWith("?sgtDataTable@Parts@")) {
        // The six source fragments belong to a single table.
        if (idx(rows, j + 5)[0] !== v + 0xba8) throw new ValueError("Unexpected sgtDataTable layout");
        take = 6;
      }
      while (j + take < rows.length && rows[j + take][0] === v) take += 1;
      const end = j + take < rows.length ? rows[j + take][0] : size;
      yield new Part(tu, s, at(defs, s), rows.slice(j, j + take), v, end - v, n, a, k);
      j += take;
    }
  }
}

/** Every retained group needs a real, non-overlapping address. */
export function plan(pieces: Part[], start: number, out: Path): Part[] {
  for (const item of pieces) {
    if (
      !item.addr ||
      item.size <= 0 ||
      !(start <= item.addr && item.addr < item.addr + item.size && item.addr + item.size <= 0x995000)
    ) {
      throw new ValueError(`No valid BSS address for ${item.symbol}`);
    }
    item.dest = item.addr;
  }
  const active = sorted(pieces, (p) => p.dest);
  if (!active.length || active[0].dest !== start) throw new ValueError("Unoccupied start of BSS");
  for (const [lower, upper] of zip(active, active.slice(1))) {
    if (lower.dest + lower.size > upper.dest)
      throw new ValueError(`BSS overlap between ${lower.symbol} and ${upper.symbol}`);
  }
  print(`All ${active.length} retained BSS groups have distinct addresses`);
  const writer = new CsvWriter("\t", "\n");
  writer.writerow(["address", "size", "target", "tu", "symbol", "references"]);
  writer.writerows(active.map((p) => [format(p.dest, "08x"), p.size, format(p.addr, "08x"), p.tu, p.symbol, p.hits]));
  out.join("placements.tsv").write_text(writer.value, "utf-8", "strict", "");
  return active;
}

/** Identify compiler anchors and duplicate zero definitions.
 *
 * An interior label does not need another array. An unreferenced
 * placeholder for RTTI, a resource or a literal needs no writable
 * storage. Keep the labels in their discarded sections, never bind
 * them to unrelated free addresses. aggregate checks references.
 */
export function unused_storage(link: any, pieces: Part[], audit: Iterable<any>): Part[] {
  const recs = new PyDict<[string, string], any>();
  for (const r of audit) if (r["section"] === ".data" || r["section"] === ".rdata") recs.set([r["tu"], r["symbol"]], r);
  const init: [number, number, string][] = DictReader(
    link.base.join("parts.tsv").read_text("latin1", "strict", ""),
    "\t",
  ).map((r) => [int(r["target"]!, 16), int(r["span"]!), r["order_key"]!]);
  // Each of these addresses is already occupied by a real definition.
  const occupied = new Map<string, [number, string]>([
    [
      "?MPQ_d2kfixup_mpq@D2WinArchive@Src@D2Win@@3PAUD2FogArchiveStrc@@A",
      [0x7d5620, "?MPQ_d2kfixup@D2WinArchive@Src@D2Win@@3PAUD2FogArchiveStrc@@A"],
    ],
    ["?UINT_0096d6a8@@3IA", [0x96d6a8, "__wpgmptr"]],
    ["?ExceptionList@@3PAXA", [0x749de0, "___security_cookie"]],
  ]);
  const rows: [string, string, string, string, string][] = [];
  for (const p of pieces) {
    const key = p.symbol;
    let owner = "";
    let base = 0;
    let reason: string;
    if (fullmatch(/_keep_[0-9a-f]{8}/, key) && p.size === 4 && !p.addr) {
      reason = "translation anchor";
    } else if (!p.addr && key === "?IMAGE_RESOURCE_DIRECTORY_00995000@@3PAEA") {
      reason = "resource directory";
    } else if (!p.addr && key.startsWith("?RTTI_Type_Descriptor@")) {
      reason = "RTTI placeholder";
      let name = idx(key.split("@"), 1);
      if (name === "SFile") name = "ARCHIVEREC@SFile@Storm";
      owner = "??_R0?AU" + name + "@@@8";
    } else if (occupied.has(key)) {
      [base, owner] = occupied.get(key)!;
      const row = recs.get([p.tu, key]);
      const claim = p.addr || (row ? int(row["address"], 16) : null);
      if (p.size !== 4 || claim !== base) throw new ValueError(`Conflicting claim changed for ${key}`);
      reason = "duplicate address";
    } else if (!p.addr && recs.has([p.tu, key])) {
      const row = recs.at([p.tu, key]);
      const addr = int(row["address"], 16);
      const match = unpack1(
        init
          .filter(([a, length]) => a <= addr && addr < a + length)
          .map(([a, , label]) => [a, label] as [number, string]),
      );
      [base, owner] = match;
      if (row["kind"] === "interior" && addr > base) reason = `interior label +${addr - base}`;
      else if (base === addr && owner.startsWith("__real@")) reason = "compiler literal";
      else throw new ValueError(`Unknown initialized storage for ${key}`);
    } else {
      continue;
    }
    if (p.hits || p.fixed || p.symbols.length !== 1) throw new ValueError(`Expected an unused label for ${key}`);
    p.omit = true;
    rows.push([p.tu, key, reason, owner, base ? format(base, "08x") : ""]);
  }
  const w = new CsvWriter("\t", "\n");
  w.writerow(["tu", "symbol", "reason", "owner", "base"]);
  w.writerows(rows);
  link.out.join("unused-storage.tsv").write_text(w.value, "utf-8", "strict", "");
  return pieces.filter((p) => !p.omit);
}

export function verify_storage_owners(directory: Path, text: string): void {
  const actual = new Map<string, Set<number>>();
  for (const [name, va] of findall(/^ 000[23]:\w+ +(\S+) +(\w+) /m, text)) {
    getdefault(actual, name, () => new Set<number>()).add(int(va, 16));
  }
  for (const row of DictReader(directory.join("unused-storage.tsv").read_text("utf-8", "strict", ""), "\t")) {
    const owner = row["owner"];
    if (owner) {
      const found = getdefault(actual, owner, () => new Set<number>());
      if (found.size !== 1 || (row["base"] && !found.has(int(row["base"], 16)))) {
        throw new ValueError(`Unverified owner of ${row["symbol"]}`);
      }
    }
    if (actual.has(row["symbol"]!)) throw new ValueError(`LINK retained discarded storage for ${row["symbol"]}`);
  }
}

export function redundant_resource(part: Part): boolean {
  return (
    part.tu === "Source/globals/globals" &&
    ["?Rsrc_Icon_", "?Rsrc_GroupIcon_", "?Rsrc_Version_"].some((x) => part.symbol.startsWith(x))
  );
}

// The D2Hell classification table ends at EARLY. The final descriptor,
// three pointers and a process handle occupy the next 56 bytes. Since
// .data has file alignment, the beginning of the zero-fill symbols still
// maps to file-backed zeroes in the last page.
export const EARLY = 0x74c6c8;
export const BSS_START = 0x74c700;
export const MESSAGE = 0x74c848;
export const PROCESS_HANDLE = 0x74c6f0;

/** An entry of the files list: (link argument index or null, unit, object, parts). */
export type FileEntry = [number | null, string, coff.Object, Part[]];

/** Export compiler storage as file-backed and zero-fill COFF contributions.
 *
 * Every relocation keeps its input symbol index. A previously local
 * symbol gets a private-to-this-link external name. Its definition now
 * lives in the aggregate, leaving an undefined external in the source.
 * Only the process handle and three string pointers have a nonzero
 * initializer in the first range.
 */
export function aggregate(files: FileEntry[], link: any, planned: Part[]): Map<string, number> {
  const start = BSS_START;
  const last = planned[planned.length - 1];
  const size = last.dest + last.size - start;
  const symbols: Buffer[] = [];
  const strings: Buffer[] = [];
  let stringsLength = 0;
  const names = new Set<string>();
  const log: [string, number][] = [];
  const early = Buffer.alloc(BSS_START - EARLY);
  let handle: string | null = null;
  let pointers: [string, string][] = [];
  // The three unread string pointers and the process handle are
  // the only nonzero crashy storage. They follow the type descriptor.
  const stored = [
    "?gszInternalCheckHost@@3PBDB",
    "?gszMiniDumpThreadName@@3PBDB",
    "?gszMiniDumpName@@3PBDB",
    "?ghCurrentProcessHandle@@3PAXA",
  ];
  for (const [, tu, b_] of files) {
    if (tu !== "3rdparty/crashy/src/win/CrashStorage") continue;
    const found = new Map<string, [number, number]>();
    for (const [at_, v, s, , cl] of b_.symbols()) if (s > 0 && cl === 2) found.set(b_.name(at_), [at_, v]);
    if (
      !eq(
        stored.filter((n) => found.has(n)).map((n) => found.get(n)![1]),
        [0, 4, 8, 12],
      )
    ) {
      throw new ValueError("Unexpected crashy pointer storage");
    }
    const at0 = at(found, stored[stored.length - 1])[0];
    const h = idx(b_.headers, struct.unpack_from("<h", b_.data, at0 + 12)[0] - 1);
    if (b_.uint(h + 16) !== 16 || b_.uint(h + 32) !== 3 || !bytesEq(bslice(b_.data, h, h + 5), b(".data"))) {
      throw new ValueError("Unexpected process handle storage");
    }
    pointers = [];
    for (const j of range(3)) {
      const [pos, index, kind] = struct.unpack_from("<IIH", b_.data, b_.uint(h + 24) + j * 10);
      if (kind !== 6 || pos !== 4 * j) throw new ValueError("Expected an x86 DIR32 pointer");
      pointers.push([stored[j], b_.name(b_.table + 18 * index)]);
    }
    handle = stored[stored.length - 1];
    const pos = b_.uint(h + 20);
    early.set(bslice(b_.data, pos + 12, pos + 16), PROCESS_HANDLE - EARLY);
    b_.put(h + 36, u32(b_.uint(h + 36) | 0x800));
    b_.data.set(b(".dropdat"), h);
    for (const n of stored) struct.pack_into("<Ih", b_.data, at(found, n)[0] + 8, 0, 0);
  }
  if (!handle) throw new ValueError("Missing process handle");
  const descriptor: string = records.tail(link, early, handle, pointers);
  log.push([handle, PROCESS_HANDLE], [descriptor, EARLY]);
  let key: string | undefined;
  for (const p of DictReader(link.base.join("parts.tsv").read_text("utf-8"), "\t")) {
    if (p["target"] === "0074c5c8") {
      const k = p["order_key"]!;
      key = k.startsWith("_") ? k.slice(1) : k;
      break;
    }
  }
  if (key === undefined) throw new Error("StopIteration");
  const anchor = link.order.indexOf(key);
  if (anchor < 0) throw new ValueError(`${repr(key)} is not in list`);
  link.order.splice(anchor + 1, 0, descriptor);
  for (const [i, tu, b_, pieces] of files) {
    const seen = new Set<number>();
    const refs = b_.references();
    for (const part of pieces) {
      const h = 20 + 40 * (part.sec - 1);
      if (!seen.has(h)) {
        seen.add(h);
        if (refs.has(floordiv(part.definition - b_.table, 18)) || [20, 24, 28, 32].some((k) => b_.uint(h + k))) {
          throw new ValueError("Unexpected section reference or data in BSS");
        }
        b_.data.set(b(".dropbss"), h);
        b_.put(h + 16, 0);
        b_.put(h + 36, 0xc0000880);
        struct.pack_into("<8s", b_.data, part.definition, b(".dropbss"));
        b_.data.fill(0, part.definition + 18, part.definition + 36);
      }
      for (const [v, name0, at_] of part.symbols as SymbolRow[]) {
        let name = name0;
        if (part.omit || redundant_resource(part)) {
          if (refs.has(floordiv(at_ - b_.table, 18))) throw new ValueError(`Reference to discarded variable ${name}`);
          if (part.omit) {
            // A reference from another object must fail to link.
            b_.data[at_ + 16] = 3;
          }
          // Leave the label in its discarded section. An unused
          // undefined external would still need a definition.
          b_.put(at_ + 8, 0);
          continue;
        }
        if (part.addr !== null && READ_ONLY.has(part.addr)) {
          const [prefix, span, roKey] = READ_ONLY.get(part.addr)!;
          if (!name.startsWith(prefix) || part.size !== span || v !== part.start) {
            throw new ValueError(`Unexpected zero-initializer for ${name}`);
          }
          if (b_.data[at_ + 16] === 3) b_.publish(at_, roKey);
          else link.args.push(`/alternatename:${name}=${roKey}`);
          struct.pack_into("<Ih", b_.data, at_ + 8, 0, 0);
          continue;
        }
        const addr = part.dest + v - part.start;
        if (b_.data[at_ + 16] === 3) {
          name = `_b${String(names.size).padStart(5, "0")}`;
          b_.publish(at_, name);
        }
        if (names.has(name)) throw new ValueError(`Duplicate external ${name}`);
        names.add(name);
        if (!(start <= addr && addr < start + size)) throw new ValueError("Unmapped storage");
        struct.pack_into("<Ih", b_.data, at_ + 8, 0, 0);
        symbols.push(struct.pack("<IIIhHBB", 0, 4 + stringsLength, addr - start, 1, 0, 2, 0));
        const label = Buffer.concat([Buffer.from(name, "latin1"), Buffer.alloc(1)]);
        strings.push(label);
        stringsLength += label.length;
        log.push([name, addr]);
      }
    }
    if (i === null) b_.write(link.out.join("obj", tu + ".obj"));
    else link.save(i, tu, b_);
  }
  let obj = struct.pack("<HHIIIHH", 0x14c, 1, 0, 60, names.size, 0, 0);
  obj = Buffer.concat([
    obj,
    struct.pack("<8sIIIIIIHHI", b(".bss"), 0, 0, size, 0, 0, 0, 0, 0, 0xc0600080),
    ...symbols,
    struct.pack("<I", stringsLength + 4),
    ...strings,
  ]);
  const dest = link.out.join("storage.obj");
  const storage = new coff.Object(obj);
  const commons = place_commons(storage);
  storage.write(dest);
  // Making the feature bits explicit would drop both library members.
  // Keep their initializers and feature detection code.
  link.args.push("/INCLUDE:__sse2_mathfcns_init", "/INCLUDE:___sse2_available_init");
  return new Map([...new Map(log), ...commons]);
}

/** Give the archive's tentative definitions explicit zero-fill addresses.
 *
 * The original order follows the CRT data references, with the floating-
 * point feature flags following the stdio buffer. The only unreferenced
 * word in the small-block heap group is its initialization flag.
 */
export function place_commons(b_: coff.Object): Map<string, number> {
  const fields = `__debugger_hook_dummy ___setlc_active ___unguarded_readlc_active ___sbh_initialized
 ___sbh_cntHeaderList ___sbh_pHeaderList ___sbh_threshold ___sbh_pHeaderScan ___sbh_sizeHeaderList
 ___sbh_indGroupDefer __pmatherr ___active_heap __nhandle ___pioinfo ___piob __bufin __nstream
 ___use_sse2_mathfcns ___sse2_available __acmdln ___env_initialized ___onexitend ___onexitbegin
 ___mbctype_initialized ___dyn_tls_init_callback`
    .split(/\s+/)
    .filter((x) => x);
  const h = b_.headers[0];
  const base = 0x74c700;
  let pos = b_.uint(h + 16) + base;
  if (pos !== 0x993b20) throw new ValueError(format(pos, "#x"));
  const out = new Map<string, number>();
  for (const name of fields) {
    if (name === "___pioinfo" || name === "__bufin") pos = (pos + 31) & -32;
    b_.external(name, 1, pos - base);
    out.set(name, pos);
    pos += name === "___pioinfo" ? 256 : name === "__bufin" ? 4096 : 4;
  }
  if (pos !== 0x994ca4) throw new ValueError(format(pos, "#x"));
  b_.put(h + 16, pos - base);
  return out;
}

export function place(link: any): Map<string, number> {
  const rows: any[] = compare.data_symbols();
  const bytu = new PyDict<[string, string], any[]>();
  for (const r of rows) {
    if (r["section"] === ".bss" && r["symbol"]) bytu.setdefault([r["tu"], r["symbol"]], []).push(r);
  }
  const pairs = new PyDict<[string, string], number>();
  for (const k of rows) if (k["section"] === ".bss") pairs.set([k["tu"], k["symbol"]], int(k["address"], 16));
  const data_map = new Map<string, number>();
  for (const k of evidence("datamap") as any[]) {
    if (!k["other_addresses"] || int(k["uses"]) >= 2) data_map.set(k["symbol"], int(k["address"], 16));
  }
  const allsy = new Map<string, number[]>();
  for (const r of rows) {
    if (r["section"] === ".bss" && r["symbol"]) getdefault(allsy, r["symbol"], () => []).push(int(r["address"], 16));
  }
  const counts = new Counter<string>();
  let allparts: Part[] = [];
  const files: FileEntry[] = [];
  for (const [i, f, tu] of link.units as [number, Path, string][]) {
    const b_ = new coff.Object(f.read_bytes());
    const pieces = [...places(tu, b_, bytu, pairs, data_map)];
    if (pieces.length) {
      files.push([i, tu, b_, pieces]);
      allparts.push(...pieces);
      for (const p of pieces) counts.inc(p.symbol);
    }
  }
  for (const item of allparts) {
    if (!item.addr && counts.of(item.symbol) === 1 && (allsy.get(item.symbol) ?? []).length === 1) {
      item.addr = allsy.get(item.symbol)![0];
    }
  }
  // The seed is reached only via gpArcaneStarsSeed. Its DIR32 pointer
  // at 00712c4c puts it after the 256 colors and before the cloud positions.
  const seed = unpack1(allparts.filter((p) => p.symbol === "?gArcaneStarSeed@@3UD2SeedStrc@@A"));
  if (seed.size !== 8 || seed.tu !== "Source/D2Client/Game/View") throw new ValueError("Unexpected Arcane Stars seed");
  seed.addr = 0x7b5788;
  seed.fixed = true;
  // A symbol's COFF span can include alignment before its neighbor.
  // Require agreement on both independent source and target extents.
  const sizes: Map<number, [number, number]> = initialized.extents();
  for (const item of allparts) {
    const extent = item.addr === null ? undefined : sizes.get(item.addr);
    if (!extent || item.kind !== "data" || item.symbols.length !== 1) continue;
    if (extent[0] === extent[1] && 0 < item.size - extent[0] && item.size - extent[0] < 16 && extent[0] > 0) {
      item.size = extent[0];
    }
  }
  predictions(
    link,
    files.flatMap(([, , , pieces]) => pieces),
  );
  const paths = crt_storage(link, files);
  allparts = files.flatMap(([, , , parts]) => parts).filter((p) => !redundant_resource(p));
  // D2Common.h declares the four room counters as the last 16 bytes
  // of D2DataTableTxtStrc. Activate.cpp gives them separate names.
  const table = unpack1(allparts.filter((p) => p.symbol.startsWith("?sgtDataTable@Parts@")));
  const counters = allparts.filter(
    (p) => p.tu === "Source/D2Common/Drlg/Activate" && p.symbol.startsWith("_gnStats") && p.size === 4,
  );
  const counterAddrs = new Set(counters.map((p) => p.addr));
  const wanted = range(0x96c8b8, 0x96c8c8, 4);
  if (
    table.addr !== 0x96bc30 ||
    table.size !== 0xc98 ||
    counterAddrs.size !== wanted.length ||
    !wanted.every((a) => counterAddrs.has(a))
  ) {
    throw new ValueError("Review the room counters");
  }
  table.size -= 16;
  for (const item of [table, ...counters]) item.fixed = true;
  const message = unpack1(allparts.filter((p) => p.symbol.startsWith("?gszFogCrashReportCustomMessage@")));
  if (message.addr !== MESSAGE || message.size !== 4096) throw new ValueError("Unexpected crash report message buffer");
  // Preserve the first run of globals. The message buffer immediately
  // follows the startup variables, with no linker-private gap between.
  for (const item of allparts) {
    if (item.addr && BSS_START <= item.addr && item.addr <= MESSAGE) item.fixed = true;
  }
  const readonly = allparts.filter((p) => p.addr !== null && READ_ONLY.has(p.addr)).map((p) => p.addr);
  if (!eq(sorted(readonly), sorted(READ_ONLY.keys()))) throw new ValueError("Changed read-only zero-initializers");
  const remaining = allparts.filter((p) => !p.dest && !(p.addr !== null && READ_ONLY.has(p.addr)));
  const planned = plan(unused_storage(link, remaining, rows), BSS_START, link.out);
  const ret = aggregate(files, link, planned);
  save_archive(link, paths);
  return ret;
}

export function verify(directory: Path, planned: Map<string, number>): void {
  const text = directory.join("Game.map").read_text("latin1");
  const actual = new Map<string, number>();
  for (const [name, va] of findall(/^ 0003:\w+ +(\S+) +(\w+) +(?:storage|report|types)\.obj\s*$/m, text)) {
    actual.set(name, int(va, 16));
  }
  verify_storage_owners(directory, text);
  // The linker also lists weak aliases (e.g. the combined data table).
  const moved = [...planned].filter(([k, v]) => actual.get(k) !== v).map(([k]) => k);
  if (moved.length) {
    throw new ValueError(`LINK moved ${moved.length} data symbols, starting with ${repr(moved.slice(0, 4))}`);
  }
  const raw = directory.join("Game.exe").read_bytes();
  const ro = new Map<string, number>();
  for (const [name, va] of findall(/^ 0002:\w+ +(\S+) +(\w+) /m, text)) ro.set(name, int(va, 16));
  for (const [target, [, size, roKey]] of READ_ONLY) {
    const off = target - 0x400000;
    if (ro.get(roKey) !== target || !bytesEq(bslice(raw, off, off + size), Buffer.alloc(size))) {
      throw new ValueError(`Incorrect location or content for ${roKey}`);
    }
  }
}

/** Keep whole CRT member BSS blocks in member order, including data-only members. */
export function crt_storage(link: any, files: FileEntry[]): Path[] {
  const lib = (link.args as string[]).find((v) => v.endsWith("libcmt.lib"));
  if (lib === undefined) throw new Error("StopIteration");
  const folder = new Path(lib).parent;
  const members = splitlines(folder.join("archive.rsp").read_text())
    .filter((v) => strip(v, '"').endsWith(".obj"))
    .map((v) => new Path(strip(v, '"')));
  const order = `crt0dat wincrt0 fpinit printf gs_report tidtable crt0msg mlock invarg
    hooks winsig rand_s inithelp initcrit handler _file stdargv a_env heapinit
    libm_error crtheap _newmode sbheap mbctype setlocal nlsdata2 _sftbuf typname
    a_map tzset eh3valid crtmbox w_loc a_loc ncommode outputformat a_str lconv
    undname w_str txtmode a_cmp w_map`
    .split(/\s+/)
    .filter((x) => x);
  const parts = new Map<string, [Part, number]>();
  const out: Path[] = [];
  let definition: number | undefined;
  for (const member of members) {
    const b_ = new coff.Object(member.read_bytes());
    const blocks: Part[] = [];
    const tu = "libcmt/" + member.stem;
    b_.headers.forEach((h, j) => {
      const sec = j + 1;
      const size = b_.uint(h + 16);
      if (!size || !bytesEq(brstrip(bslice(b_.data, h, h + 8), b("\0")), b(".bss"))) return;
      const rows: SymbolRow[] = [];
      for (const [at_, v, s, , , aux] of b_.symbols()) {
        if (s !== sec) continue;
        if (aux) definition = at_;
        else rows.push([v, b_.name(at_), at_, null, ""]);
      }
      const sortedRows = sorted(rows);
      rows.splice(0, rows.length, ...sortedRows);
      if (!rows.length || rows[0][0] || blocks.length) throw new ValueError(tu);
      const align = 2 ** Math.max(0, ((b_.uint(h + 36) >>> 20) & 15) - 1);
      if (definition === undefined) throw new Error("cannot access local variable 'definition'");
      const piece = new Part(tu, sec, definition, rows, 0, size, rows[0][1], null, "data", true);
      parts.set(member.stem, [piece, align]);
      blocks.push(piece);
    });
    if (blocks.length) {
      files.push([null, tu, b_, blocks]);
      out.push(link.out.join("obj", tu + ".obj"));
    } else {
      out.push(member);
    }
  }
  if (order.length !== parts.size || !order.every((m) => parts.has(m))) throw new ValueError("Unexpected CRT storage");
  let pos = 0x96d670;
  for (const member of order) {
    const [p, al] = parts.get(member)!;
    p.addr = (pos + al - 1) & -al;
    pos = p.addr + p.size;
  }
  if (pos !== 0x96e274) throw new ValueError(format(pos, "#x"));
  return out;
}

export function save_archive(link: any, paths: Path[]): void {
  const folder: Path = link.out.join("obj/libcmt");
  runtime.initialized_crt(paths, folder, link.order);
  exception_order.runtime(link, paths, folder);
  runtime.c_initializers(paths, folder);
  const lib = folder.join("libcmt.lib");
  const exe = new Path(envAt("VC8_NATIVE_CL")).with_name("lib.exe");
  build.run(
    [exe, build.response(folder.join("archive.rsp"), ["/nologo", "/out:" + String(lib), ...paths])],
    folder.join("archive.log"),
  );
  const i = (link.args as string[]).findIndex((v) => v.endsWith("libcmt.lib"));
  if (i < 0) throw new Error("StopIteration");
  const pdb = new Path(link.args[i]).with_suffix(".pdb");
  if (pdb.is_file()) shutil.copyfile(pdb, folder.join("libcmt.pdb"));
  link.args[i] = String(lib);
  // With the definition of __outputformat in storage.obj the archive
  // member would no longer be selected. It also owns two CRT functions.
  link.args.push("/INCLUDE:__get_output_format");
}
