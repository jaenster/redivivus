// Resolve COFF order and section layout in disposable VC8 links.
//
// Run after build.py --ordered-only. The actual LINK results of the probes
// supply symbol sizes, import permutations and the untagged BSS prefix.

import * as coff from "./coff.ts";
import * as compare from "./compare.ts";
import * as crashy from "./crashy.ts";
import * as d2hell from "./d2hell.ts";
import * as debug_directory from "./debug_directory.ts";
import * as exception_order from "./exception_order.ts";
import * as import_order from "./import_order.ts";
import * as data from "./initialized.ts";
import * as metadata from "./metadata.ts";
import * as pkware from "./pkware.ts";
import * as records from "./records.ts";
import * as regions from "./regions.ts";
import * as supplement from "./supplement.ts";
import * as unwind from "./unwind.ts";
import * as zerofill from "./zerofill.ts";
import { CACHE, KB971090, ORDERED, response, run } from "./build.ts";
import { OUTPUT, evidence } from "./compare.ts";
import {
  at,
  b,
  brstrip,
  bslice,
  bytesEq,
  encode,
  environ,
  eq,
  findall,
  floordiv,
  format,
  int,
  KeyError,
  loads,
  Path,
  print,
  PyDict,
  repr,
  runMain,
  search,
  sorted,
  splitlines,
  strip,
  struct,
  u32,
  unpack1,
  ValueError,
  zip,
} from "./std.ts";

export const PROBES = OUTPUT.join("probes");
export const HEAD_END = 0x4053f0;
export const FUNCTION = /^ 0001:\w+ +(\S+) +(\w+) f +(?:i )?([^\r\n]+)/m;

function envAt(name: string): string {
  const v = environ[name];
  if (v === undefined) throw new KeyError(repr(name));
  return v;
}

function listIndex<T>(items: T[], x: T): number {
  const i = items.indexOf(x);
  if (i < 0) throw new ValueError(`${repr(x)} is not in list`);
  return i;
}

function nextIndex<T>(items: T[], pred: (x: T) => boolean): number {
  const i = items.findIndex(pred);
  if (i < 0) throw new Error("StopIteration");
  return i;
}

/** A report field from a Map or a plain object. */
function field(report: any, key: string): any {
  return report instanceof Map ? report.get(key) : report[key];
}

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

const SECTION_NAME = (obj: coff.Object, h: number) => brstrip(bslice(obj.data, h, h + 8), b("\0"));

/** Start each experiment from another link's response file, never its binary. */
export class Link {
  base: Path;
  out: Path;
  map: string;
  args: string[];
  objects: [number, Path][];
  modules: string[];
  units: [number, Path, string][];
  order: string[];

  constructor(base: Path, out: Path, replacements: Map<string, Path> | null = null) {
    this.base = base;
    this.out = out;
    out.mkdir(true, true);
    this.map = base.join("Game.map").read_text("latin1");
    this.args = splitlines(base.join("link.rsp").read_text("ascii")).map((x) => strip(x, '"'));
    this.objects = [];
    this.args.forEach((x, i) => {
      if (
        x.endsWith(".obj") &&
        !(x.endsWith("languages.obj") || x.endsWith("\\obj\\types.obj")) &&
        !new Path(x).parent.equals(base.join("obj/guids"))
      ) {
        this.objects.push([i, new Path(x)]);
      }
    });
    const units = splitlines(OUTPUT.join("modules.tsv").read_text("utf-8-sig")).map((row) => {
      const cells = row.split("\t");
      if (cells.length < 2) throw new ValueError("list index out of range");
      return cells[1];
    });
    this.modules = units;
    if (this.objects.length !== units.length + 4) throw new ValueError("Unexpected object count in response file");
    if (replacements) {
      const known = new Set(units);
      if ([...replacements.keys()].some((k) => !known.has(k))) throw new ValueError("Unknown replacement units");
      units.forEach((tu, j) => {
        if (replacements.has(tu)) {
          const i = this.objects[j][0];
          this.objects[j] = [i, replacements.get(tu)!];
          this.args[i] = String(replacements.get(tu));
        }
      });
    }
    this.units = zip(this.objects, units)
      .filter(([[, f]]) => !f.name.endsWith(".il.obj"))
      .map(([[i, f], tu]) => [i, f, tu] as [number, Path, string]);
    const option = this.args.find((x) => x.startsWith("/ORDER:@"));
    if (option === undefined) throw new Error("StopIteration");
    this.order = splitlines(new Path(option.slice(8)).read_text("latin1"));
  }

  save(i: number | null, tu: string, obj: coff.Object): void {
    const f = this.out.join("obj", tu + ".obj");
    obj.write(f);
    this.args[i as number] = String(f);
  }

  link(): void {
    print(`Linking ${this.out.name}`);
    const order = this.out.join("Game.order");
    order.write_text(this.order.join("\n") + "\n", "latin1");
    const index = nextIndex(this.args, (x) => x.startsWith("/ORDER:@"));
    this.args[index] = "/ORDER:@" + String(order);
    const exe = new Path(envAt("VC8_NATIVE_CL")).with_name("link.exe");
    const log = this.out.join("link.log");
    const messages: string = run([exe, response(this.out.join("link.rsp"), this.args)], log, this.out);
    if (search(/LNK\d+/, messages)) throw new ValueError(`Unexpected LINK warning in ${String(log)}`);
  }
}

/** Unordered contributions between StringLength and .text$x. */
export function tail_symbols(text: string, ordered: Iterable<string> = []): [number, string, string][] {
  const found = search(/^ 0001:(\w+) \w+H \.text\$x /m, text);
  if (!found) throw new TypeError("'NoneType' object is not subscriptable");
  const end = 0x401000 + int(found[1], 16);
  // A preliminary link can move an entire alignment group. Use its
  // actual last ordered entry, not that entry's address in the final PE.
  const symbols: [string, string, string][] = findall(FUNCTION, text);
  const last = unpack1(
    symbols.filter(([name]) => name.startsWith("?StringLength@D2Hell@")).map(([, va]) => int(va, 16)),
  );
  const keys = new Set(ordered);
  return sorted(
    symbols
      .filter(([name, va]) => last < int(va, 16) && int(va, 16) < end && !keys.has(name))
      .map(([name, va, src]) => [int(va, 16), name, strip(src)] as [number, string, string]),
  );
}

/** Drop private and unordered functions once their last caller is gone. */
export function discard_unused_text(obj: coff.Object, candidates: Set<string>): number {
  let pending = new Set<number>();
  for (const [at_, value, sec, kind, storage, aux] of obj.symbols()) {
    if (
      obj.text.has(sec) &&
      !value &&
      !aux &&
      kind === 32 &&
      (storage === 3 || (storage === 2 && candidates.has(obj.name(at_))))
    ) {
      pending.add(sec);
    }
  }
  let removed = 0;
  while (pending.size) {
    // A relocation can name the section symbol, the function, or a local label.
    const used = obj.references(true);
    const live = new Set<number>();
    for (const index of used) live.add(struct.unpack_from("<h", obj.data, obj.table + 18 * index + 12)[0]);
    const unused = [...pending].filter((s) => !live.has(s));
    if (!unused.length) break;
    for (const sec of unused) obj.discard(sec);
    removed += unused.length;
    pending = new Set([...pending].filter((s) => !unused.includes(s)));
  }
  return removed;
}

/** Keep referenced names that cross an object boundary or have multiple definitions.
 *
 * A reference to a function defined only in the same object belongs to
 * discard_unused_text. That caller may itself be removed.
 */
export function shared_references(objects: Iterable<coff.Object>): Set<string> {
  const defined = new Set<string>();
  const shared = new Set<string>();
  const referenced = new Set<string>();
  for (const obj of objects) {
    const used = obj.references();
    for (const [at_, , section, , storage] of obj.symbols()) {
      if (storage !== 2) continue;
      const name = obj.name(at_);
      if (section <= 0 || defined.has(name)) shared.add(name);
      if (section > 0) defined.add(name);
      if (used.has(floordiv(at_ - obj.table, 18))) referenced.add(name);
    }
  }
  return new Set([...shared].filter((x) => referenced.has(x)));
}

/** Prune out-of-line copies left over by /OPT:NOREF.
 *
 * Keep the game order keys and all non-debug COFF references from
 * retained sections. LINK checks undefined externals, including those
 * from the IL and the libraries.
 */
export function discard_unused(link: Link): void {
  const live = shared_references(
    (function* () {
      for (const [, path] of link.objects) if (!path.name.endsWith(".il.obj")) yield new coff.Object(path.read_bytes());
    })(),
  );
  const candidates = new Set<string>();
  for (const [, name, src] of tail_symbols(link.map, link.order)) {
    if (
      !live.has(name) &&
      !src.includes("CIL") &&
      !src.includes(".il.") &&
      !src.toLowerCase().includes(".dll") &&
      !name.startsWith("?Static")
    ) {
      candidates.add(name);
    }
  }
  let removed = 0;
  for (const [i, path, tu] of link.units) {
    const obj = new coff.Object(path.read_bytes());
    const count = discard_unused_text(obj, candidates);
    if (count) {
      link.save(i, tu, obj);
      removed += count;
    }
  }
  print(`${removed} unreferenced text contributions removed from layout copies`);
}

/** Represent the compiler's straight call list as a .CRT$XCU pointer array.
 *
 * Accept only a chain of relocated calls ending with a tail call. The
 * order and targets come entirely from the compiled d2_static_init.obj.
 */
export function ctor_table(f: Path, out: Path): Path {
  const b_ = new coff.Object(f.read_bytes());
  const sym = new Map<number, string>();
  for (const [at_] of b_.symbols()) sym.set(floordiv(at_ - b_.table, 18), b_.name(at_));
  const h = b_.headers.find((h) => bytesEq(bslice(b_.data, h, h + 8), b(".text\0\0\0")));
  if (h === undefined) throw new Error("StopIteration");
  const r = b_.uint(h + 24);
  const n = b_.uint(h + 32) & 65535;
  const src = b_.uint(h + 20);
  const calls = Buffer.concat([...Array(Math.max(n - 1, 0)).fill(b("\xe8\0\0\0\0")), b("\xe9\0\0\0\0")]);
  if (!n || !bytesEq(bslice(b_.data, src, src + b_.uint(h + 16)), calls)) {
    throw new ValueError("Unrecognized initializer calls");
  }
  const strings: Buffer[] = [];
  let stringsLength = 0;
  const symbols: Buffer[] = [];
  const rels: Buffer[] = [];
  for (let i = 0; i < n; i++) {
    const [pos, index, ty] = struct.unpack_from("<IIH", b_.data, r + 10 * i);
    if (pos !== 5 * i + 1 || ty !== 20) throw new ValueError("Unrecognized initializer relocation");
    symbols.push(struct.pack("<IIIhHBB", 0, 4 + stringsLength, 0, 0, 32, 2, 0));
    const label = Buffer.concat([encode(at(sym, index)), Buffer.alloc(1)]);
    strings.push(label);
    stringsLength += label.length;
    rels.push(struct.pack("<IIH", i * 4, i, 6));
  }
  const head = Buffer.concat([
    struct.pack("<HHIIIHH", 332, 1, 0, 60 + 14 * n, n, 0, 0),
    struct.pack("<8sIIIIIIHHI", b(".CRT$XCU"), 0, 0, n * 4, 60, 60 + 4 * n, 0, n, 0, 0x40300040),
  ]);
  const raw = Buffer.concat([
    head,
    Buffer.alloc(4 * n),
    ...rels,
    ...symbols,
    struct.pack("<I", stringsLength + 4),
    ...strings,
  ]);
  const p = out.join("startup.obj");
  p.write_bytes(raw);
  return p;
}

export function place_head(link: Link): void {
  const names: Map<string, number[]> = compare.function_map(link.map);
  const early = new Map<number, string>();
  for (const r of evidence("funcmap") as any[]) {
    if (int(r["start"], 16) < HEAD_END) early.set(int(r["start"], 16), r["symbol"]);
  }
  if (early.size !== 109 || [...early.values()].some((k) => (names.get(k) ?? []).length !== 1)) {
    throw new ValueError("Missing or ambiguous crashy symbols");
  }
  const pos = listIndex(link.order, "??3@YAXPAX@Z");
  link.order.splice(0, pos, ...sorted(early.entries()).map(([, k]) => (k.startsWith("_") ? k.slice(1) : k)));
  for (const [i, f] of link.objects) {
    if (f.name === "d2_static_init.obj") link.args[i] = String(ctor_table(f, link.out));
  }
  for (const [i, f, tu] of link.units) {
    const b_ = new coff.Object(f.read_bytes());
    for (const [at_, , s, ty] of b_.symbols()) {
      if (b_.text.has(s) && ty === 32 && b_.name(at_) === "??3@YAXPAX@Z") {
        // With the complete crashy order, restore 16-byte alignment.
        const h = b_.text.get(s)!;
        b_.put(h + 36, u32((b_.uint(h + 36) & ~0xf00000) | 0x500000));
        link.save(i, tu, b_);
        return;
      }
    }
  }
  throw new ValueError("Storm alignment anchor missing");
}

/** Fold verified COMDAT pairs without a global /OPT:ICF pass.
 *
 * Each pair is in one object and has byte-identical code and COFF
 * relocations. The linker must still keep physically distinct instances
 * of many other COMDATs with identical contents.
 */
export function fold_equal(link: Link): void {
  const cases = new Map<string, [string, string]>([
    ["Source/Storm/Source/SSTR", ["?pow@@YANNH@Z", "?PowDoubleInt@SSTR@"]],
    ["Source/D2Client/UI/SkillDesc", ["?SKILLDESC_AddWeaponDamageRatio@", "_r4e9660"]],
  ]);
  for (const [i, , tu] of link.units) {
    if (!cases.has(tu)) continue;
    const obj = new coff.Object(new Path(link.args[i]).read_bytes());

    const contribution = (prefix: string): [number, number, [Buffer, Buffer]] => {
      const found: [number, number][] = [];
      for (const [at_, v, s, t] of obj.symbols()) {
        if (!v && t === 32 && s > 0 && obj.name(at_).startsWith(prefix)) found.push([floordiv(at_ - obj.table, 18), s]);
      }
      const [index, sec] = unpack1(found);
      const h = obj.headers[sec - 1];
      if (!bytesEq(bslice(obj.data, h, h + 5), b(".text")) || !(obj.uint(h + 36) & coff.COMDAT)) {
        throw new ValueError(prefix);
      }
      const a = obj.uint(h + 20);
      const r = obj.uint(h + 24);
      return [
        index,
        h,
        [bslice(obj.data, a, a + obj.uint(h + 16)), bslice(obj.data, r, r + 10 * (obj.uint(h + 32) & 65535))],
      ];
    };

    const [source, old, first] = contribution(cases.get(tu)![0]);
    const [target, , second] = contribution(cases.get(tu)![1]);
    if (!eq(first, second)) throw new ValueError("COMDATs no longer identical in " + tu);
    for (const h of obj.headers) {
      for (let j = 0; j < (obj.uint(h + 32) & 65535); j++) {
        const pos = obj.uint(h + 24) + j * 10 + 4;
        if (obj.uint(pos) === source) obj.put(pos, target);
      }
    }
    obj.put(old + 36, u32(obj.uint(old + 36) | 0x800));
    obj.data.set(b(".discard"), old);
    link.save(i, tu, obj);
  }
}

/** Keep UI class metadata between the two adjacent sets of tables. */
export function order_types(link: Link): void {
  const entry = link.args.find((k) => k.endsWith("\\obj\\types.obj"));
  if (entry === undefined) throw new Error("StopIteration");
  link.args.splice(listIndex(link.args, entry), 1);
  const index = nextIndex(link.args, (v) => v.endsWith("\\WardenClient.obj"));
  link.args.splice(index + 1, 0, entry);
  // A local debug database with a short basename keeps the beginning
  // of .rdata$r aligned to the observed complete-object locator.
  for (const option of ["/PDB:", "/PDBALTPATH:"]) {
    link.args[listIndex(link.args, option + "Game.pdb")] = option + "D2.pdb";
  }
}

/** Order the initialization and cleanup routines after the EH handlers.
 *
 * Use a subsection for each order key so we can interleave ordinary .text
 * and compiler-generated .text$yc and .text$yd functions. Out-of-line
 * helpers remain in the image after this run.
 */
export function place_initializers(link: Link): void {
  const tags = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
  const symbols: Map<string, number[]> = compare.function_map(link.map);
  const init = new Map<string, number>();
  for (const row of evidence("funcmap") as any[]) {
    if (int(row["start"], 16) >= 0x6ca6f0) init.set(row["symbol"], int(row["start"], 16));
  }
  const order = new Map<string, Buffer>();
  [...init.keys()].forEach((n, j) => order.set(n, b(".text$" + (j < 62 ? "y" : "z") + tags[j % 62])));
  const excess = new Set<string>();
  for (const [, n] of tail_symbols(link.map, link.order)) {
    if (!init.has(n) && (symbols.get(n) ?? []).length === 1) excess.add(n);
  }
  // Each handler shares a section with its unwind funclets. Order each
  // group by the handler's VA. The CRT's CallUnexpected handler belongs
  // at 006ca4fc (runtime.py), between Ignorelist and the final three.
  const handlers = new Map<number, string>();
  for (const row of evidence("funcmap") as any[]) {
    if (row["symbol"].startsWith("__ehhandler$") && int(row["start"], 16) < 0x6ca570) {
      handlers.set(int(row["start"], 16), row["symbol"]);
    }
  }
  if (handlers.size !== 53) throw new ValueError("Unexpected exception handler set");
  const byAddress = sorted(handlers.entries());
  const prefix = byAddress.filter(([addr]) => addr < 0x6c9d30).map(([, name]) => name);
  const middle = byAddress.filter(([addr]) => 0x6c9d30 <= addr && addr < 0x6ca500).map(([, name]) => name);
  const tail = byAddress.filter(([addr]) => 0x6ca500 < addr).map(([, name]) => name);
  prefix.forEach((n, j) => order.set(n, b(".text$v" + tags[j])));
  middle.forEach((n, j) => order.set(n, b(".text$w" + tags[j])));
  const finals = [b(".text$ww"), b(".text$wx"), b(".text$wy")];
  if (tail.length !== finals.length) {
    throw new ValueError(`zip() argument 2 is ${tail.length < finals.length ? "longer" : "shorter"} than argument 1`);
  }
  tail.forEach((n, j) => order.set(n, finals[j]));
  const done = new Set<string>();
  for (const [i, , tu] of link.units) {
    const obj = new coff.Object(new Path(link.args[i]).read_bytes());
    const defs = new Map<number, number>();
    const sections = new Map<number, Buffer>();
    for (const [at_, , s, ty, , aux] of obj.symbols()) {
      if (s <= 0) continue;
      if (aux) defs.set(s, at_);
      if (ty !== 32) continue;
      const name = obj.name(at_);
      if (order.has(name)) {
        sections.set(s, order.get(name)!);
        done.add(name);
      } else if (excess.has(name) && obj.text.has(s)) {
        sections.set(s, b(".text$zz"));
      }
    }
    obj.headers.forEach((h, j) => {
      const key = SECTION_NAME(obj, h);
      if (bytesEq(key, b(".text$yc")) || bytesEq(key, b(".text$yd"))) {
        if (!sections.has(j + 1)) sections.set(j + 1, b(".text$zx"));
      }
    });
    for (const [s, key] of sections) {
      struct.pack_into("<8s", obj.data, 20 + (s - 1) * 40, key);
      struct.pack_into("<8s", obj.data, at(defs, s), key);
    }
    if (sections.size) link.save(i, tu, obj);
  }
  if (order.size !== done.size || [...order.keys()].some((k) => !done.has(k))) {
    throw new ValueError("Changed exception or startup subsections");
  }
  // Leave the support library's vector destructor after the handlers.
  // Its 0x45 bytes otherwise displace the first ordered group by 0x50.
  const found = link.objects.find(([, p]) => p.name === "d2_crt_impl.obj");
  if (found === undefined) throw new Error("StopIteration");
  const [i, path] = found;
  const obj = new coff.Object(path.read_bytes());
  const section = unpack1(
    [...obj.symbols()].filter(([at_]) => obj.name(at_) === "__eh_vector_destructor_iterator_@16").map(([, , s]) => s),
  );
  const h = at(obj.text, section);
  if (obj.uint(h + 16) !== 0x45) throw new ValueError("Unexpected vector destructor size");
  const definition = unpack1([...obj.symbols()].filter(([, , s, , , aux]) => s === section && aux).map(([at_]) => at_));
  for (const pos of [h, definition]) struct.pack_into("<8s", obj.data, pos, b(".text$zz"));
  link.save(i, "d2_crt_impl", obj);
}

type ImportKey = [Buffer, Buffer | number];

/** Make every import reachable during the initialized-data probe. */
export function include_imports(link: Link, original: any): void {
  const native = compare.read_pe(link.base.join("Game.exe").read_bytes());
  const labels = new Map<number, string>();
  for (const [n, va] of findall(/^ 0002:\w+ +(__imp__\S+) +(\w+) +/m, link.map)) labels.set(int(va, 16), n);
  const aliases = aliasMap(link.args);
  const keys = new PyDict<ImportKey, string>();
  for (const [va, name] of compare.imports(native) as Map<number, ImportKey>) {
    const label = at(labels, va);
    keys.set(name, aliases.has(label) ? aliases.get(label)! : label);
  }
  const wanted = sorted((compare.imports(original) as Map<number, ImportKey>).entries()).map(([, name]) => name);
  if (wanted.length !== new Set(keys.values()).size) throw new ValueError("Incomplete import order");
  link.args = link.args.filter((x) => !x.startsWith("/INCLUDE:"));
  const pos = nextIndex(link.args, (x) => x.startsWith("/DEF:"));
  link.args.splice(pos, 0, ...wanted.map((n) => "/INCLUDE:" + keys.at(n)));
}

export function tag_bss(link: Link): void {
  for (const [i, , tu] of link.units) {
    const b_ = new coff.Object(new Path(link.args[i]).read_bytes());
    const sections = new Set<number>();
    b_.headers.forEach((h, j) => {
      if (bytesEq(SECTION_NAME(b_, h), b(".bss")) && b_.uint(h + 16)) {
        sections.add(j + 1);
        struct.pack_into("<8s", b_.data, h, b(".bss$G"));
      }
    });
    if (sections.size) {
      for (const [at_, , s, , , aux] of b_.symbols()) {
        if (sections.has(s) && aux) struct.pack_into("<8s", b_.data, at_, b(".bss$G"));
      }
      link.save(i, tu, b_);
    }
  }
}

/** Keep .idata at its reference RVA without manufacturing missing RTTI.
 *
 * Keep the zero-filled interval between the exception tables and
 * import directory. Its bytes are included in the file measurement.
 */
export function align_imports(original: any, pilot: any, out: Path): string {
  const target: number = original.OPTIONAL_HEADER.DATA_DIRECTORY[1].VirtualAddress;
  const actual: number = pilot.OPTIONAL_HEADER.DATA_DIRECTORY[1].VirtualAddress;
  const gap = target - actual;
  if (!(0 < gap && gap < 0x1000) || gap % 8)
    throw new ValueError(`Unexpected gap before the import tables: ${format(gap, "#x")}`);
  const obj = Buffer.concat([
    struct.pack("<HHIIIHH", 0x14c, 1, 0, 0, 0, 0, 0),
    struct.pack("<8sIIIIIIHHI", b(".xdata$z"), 0, 0, gap, 60, 0, 0, 0, 0, 0x40300040),
  ]);
  const path = out.join("interval.obj");
  path.write_bytes(Buffer.concat([obj, Buffer.alloc(gap)]));
  return String(path);
}

export function finish(root: Path = OUTPUT): any {
  const original = compare.reference()[1];
  const final = new Link(root.join("probes/initialized"), root.join("layout"));
  const probe = compare.read_pe(final.base.join("Game.exe").read_bytes());
  if (
    !eq(
      probe.sections.slice(0, 3).map((s: any) => s.VirtualAddress),
      original.sections.slice(0, 3).map((s: any) => s.VirtualAddress),
    )
  ) {
    throw new ValueError("Probe section bases differ");
  }
  import_order.place(final, original, probe);
  final.order.push(...metadata.type_order(original, probe, final.map));
  const planned = zerofill.place(final);
  exception_order.game(final);
  supplement.runtime(final);
  unwind.share(final);
  supplement.completion_thunk(final);
  supplement.constructors(final);
  pkware.place(final);
  records.atl(final);
  records.unplaced(final);
  const [names, objects] = debug_directory.inputs(final);
  crashy.discard_inlines(final, objects);
  debug_directory.place(final, names, objects);
  final.args.splice(final.objects[0][0], 0, String(final.out.join("storage.obj")));
  // LINK consumes Game.res directly. The Win32 resource update in the
  // packaging step supplies the final packing and directory sizes.
  final.args.push(align_imports(original, probe, final.out));
  debug_directory.fresh_pdb(final.out);
  final.link();
  pkware.verify(final.out);
  zerofill.verify(final.out, planned);
  const result = compare.compare(final.out);
  const image = compare.read_pe(final.out.join("Game.exe").read_bytes());
  exception_order.verify(final.out, original, image);
  debug_directory.verify(final, original, image);
  return verify_result(result, original, image);
}

export function verify_result(result: any, original: any, image: any): any {
  if (!field(result, "same_section_headers") && !field(result, "vc8_resource_layout")) {
    throw new ValueError("Section sizes, addresses or characteristics changed");
  }
  compare.require_exact_sections(result, ".data");
  regions.check_layout(result);
  if (!eq(compare.imports(original), compare.imports(image))) throw new ValueError("Import slots moved");
  if (!eq(compare.exports(original), compare.exports(image))) throw new ValueError("Export addresses moved");
  if (
    !field(result, "same_resource_payloads") ||
    field(result, "linked_certificate_bytes") ||
    field(field(result, "game"), "unlocated")
  ) {
    throw new ValueError("Unexpected resource, certificate or symbol changes");
  }
  // The old CRT wrapper used to resolve to the image base. Check the
  // actual call as well as every CRT instruction and exception table.
  for (const [lo, hi] of [
    [0x1000, 0x2b01b0],
    [0x2b1344, 0x2cc000],
  ]) {
    if (!bytesEq(image.get_data(lo, hi - lo), original.get_data(lo, hi - lo))) {
      throw new ValueError(`Unexpected mismatch at RVA ${format(lo, "#x")}..${format(hi, "#x")}`);
    }
  }
  // Every absolute relocation, including the contents of the data
  // tables, must agree. Only the replacement for the old IMPLODE.LIB
  // has a different instruction layout and thus different operand RVAs.
  if (field(result, "changed_values_at_shared_fixup_sites")) {
    throw new ValueError("Mismatched relocation values. See fixups.tsv");
  }
  const left: Set<number> = compare.m.relocations(original);
  const right: Set<number> = compare.m.relocations(image);
  const different = [...left].filter((x) => !right.has(x)).concat([...right].filter((x) => !left.has(x)));
  if (different.some((rva) => !(0x2b01b0 <= rva && rva <= 0x2b1344 - 4))) {
    throw new ValueError("Relocations moved outside of PKWARE. See fixups.tsv");
  }
  if (!field(field(result, "game"), "identical")) {
    throw new ValueError("Game function bytes or file positions changed. See residuals.tsv");
  }
  return result;
}

export function main(): any {
  const replacements = pkware.probe(PROBES.join("pkware"));
  replacements.set(d2hell.UNIT, CACHE.join("obj", d2hell.UNIT + ".obj"));
  const targets = new Map<number, [string, string]>();
  for (const row of evidence("funcmap") as any[]) {
    if (replacements.has(row["tu"])) targets.set(int(row["start"], 16), [row["tu"], row["symbol"]]);
  }
  for (const [k, v] of d2hell.PRIVATE) targets.set(k, v);
  const [paths] = coff.game_objects([...replacements.entries()], targets, PROBES.join("support-order"));
  const keys = [...replacements.keys()];
  if (keys.length !== paths.length) {
    throw new ValueError(`zip() argument 2 is ${paths.length > keys.length ? "longer" : "shorter"} than argument 1`);
  }
  const scratch = new Map<string, Path>(keys.map((k, j) => [k, paths[j]]));
  const trim = new Link(ORDERED, PROBES.join("trim"), scratch);
  trim.order = trim.order.map((name) => pkware.wide(name));
  d2hell.order(trim);
  discard_unused(trim);
  d2hell.align_root(trim);
  trim.link();
  const grouped = new Link(trim.out, PROBES.join("startup"));
  place_head(grouped);
  grouped.link();
  compare.compare(grouped.out);
  return from_startup(OUTPUT);
}

/** Place the initialized data on the startup objects, then finish the layout. */
export function from_startup(root: Path): any {
  const initialized = new Link(PROBES.join("startup"), root.join("probes/initialized"));
  const hashes = loads(OUTPUT.join("tools.json").read_text("utf-8"));
  for (const [k, v] of KB971090) {
    if (!(k in hashes)) throw new KeyError(repr(k));
    if (hashes[k] !== v) throw new ValueError("The final layout needs the KB971090 libraries");
  }
  data.place(initialized);
  fold_equal(initialized);
  place_initializers(initialized);
  // Keep the ordinary game BSS identifiable in this probe.
  tag_bss(initialized);
  include_imports(initialized, compare.reference()[1]);
  order_types(initialized);
  initialized.link();
  const result = finish(root);
  if (field(field(result, "differing_bytes_by_reference_detail"), "Embedded data")) {
    throw new ValueError("The embedded module data did not match after linking");
  }
  return result;
}

runMain(import.meta.url, () => {
  main();
});
