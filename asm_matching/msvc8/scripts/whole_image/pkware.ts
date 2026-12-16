// Build the sixteen library functions in their own address ranges.
//
// This is the C++ control for the optional archive link in dcl_archive.py.
// These VC8 translations retain both private lmemcpy contributions and use
// the project's static tables. Matching boundaries does not imply matching
// instructions. The ordinary oracle and source tree are left untouched.

import * as coff from "./coff.ts";
import * as initialized from "./initialized.ts";
import { CACHE, run } from "./build.ts";
import { evidence, function_map } from "./compare.ts";
import { fingerprint } from "./unwind.ts";
import {
  at,
  DictReader,
  environ,
  eq,
  finditer,
  floordiv,
  format,
  int,
  KeyError,
  Path,
  pop,
  PyDict,
  repr,
  split,
  thisFile,
  u32,
  ValueError,
} from "./std.ts";

export const SOURCE = "Source/Storm/3rdparty/PKWARE";
export const BODIES = thisFile(import.meta.url).with_suffix(".inl");
// Group functions with the same frame and optimization settings. The
// two stream directions use independent lmemcpy implementations.
export const GROUPS = new Map<string, [string, Map<string, string>]>([
  ["explode", ["/O2 /Oy", new Map([["explode", "Expand DecodeLit DecodeDist WasteBits GenAscTabs"]])]],
  [
    "decode_tables",
    [
      "/O1 /Oy /Oi",
      new Map([
        ["explode", "GenDecodeTabs lmemcpy"],
        ["implode", "lmemcpy"],
      ]),
    ],
  ],
  ["implode", ["/O1 /Oy-", new Map([["implode", "implode OutputBits"]])]],
  [
    "streams",
    [
      "/O2 /Oy-",
      new Map([
        ["explode", "explode"],
        ["implode", "FlushBuf SortBuffer"],
      ]),
    ],
  ],
  ["buffer", ["/O2 /Oy", new Map([["implode", "lmemset WriteCmpData FindRep"]])]],
]);

function envAt(name: string): string {
  const v = environ[name];
  if (v === undefined) throw new KeyError(repr(name));
  return v;
}

function count(text: string, sub: string): number {
  return text.split(sub).length - 1;
}

function replaceAll(text: string, old: string, fresh: string): string {
  return text.split(old).join(fresh);
}

function strIndex(text: string, sub: string, start = 0): number {
  const i = text.indexOf(sub, start);
  if (i < 0) throw new ValueError("substring not found");
  return i;
}

/** The old library returns a status in EAX and writes all 32 bits.
 * Change the function declaration in the layout build along with both
 * callers. Only the mangled return type of explode changes.
 */
export function wide(symbol: string): string {
  if (symbol.startsWith("?explode@0PKWARE@")) return replaceAll(symbol, "@@YAEP6A", "@@YAIP6A");
  return symbol;
}

export function headers(path: Path): void {
  for (const stem of [SOURCE + "/explode", "Source/Storm/Storm"]) {
    const header = stem + ".h";
    const text = CACHE.join("src", header).read_bytes().toString("latin1");
    if (count(text, "uint8_t explode(") !== 1)
      throw new ValueError(`Check the current explode declaration in ${header}`);
    const dest = path.join(header);
    dest.parent.mkdir(true, true);
    dest.write_bytes(Buffer.from(replaceAll(text, "uint8_t explode(", "uint32_t explode("), "latin1"));
  }
}

type Refs = [number, number, string][];

export function check_caller(tu: string, file: Path): void {
  function* entries(path: Path): Generator<[string, [Buffer, Refs]]> {
    const obj = new coff.Object(path.read_bytes());
    for (const [at_, v, sec, ty] of obj.symbols()) {
      if (!v && obj.text.has(sec) && ty === 32) yield [obj.name(at_), fingerprint(obj, sec) as [Buffer, Refs]];
    }
  }

  const original = new Map(entries(CACHE.join("obj", tu + ".obj")));
  const current = new Map(entries(file));
  let n = 0;
  for (const [label, [raw, refs]] of original) {
    n += refs.filter(([, , name]) => name !== wide(name)).length;
    if (!eq(pop(current, label), [raw, refs.map(([off, kind, name]) => [off, kind, wide(name)])])) {
      throw new ValueError(`The new declaration changed ${label}`);
    }
  }
  if (n !== 1 || current.size) throw new ValueError(`Review callers of explode in ${tu}`);
}

export function probe(path: Path): Map<string, Path> {
  headers(path);
  const units = new Map<string, Path>();
  for (const tu of ["Source/Storm/Source/SComp", "Source/Storm/Source/SFile", SOURCE + "/explode"]) {
    const cpp = path.join(tu + ".cpp");
    cpp.parent.mkdir(true, true);
    const raw = CACHE.join("src", tu + ".cpp")
      .read_bytes()
      .toString("latin1");
    cpp.write_bytes(Buffer.from(replaceAll(raw, "uint8_t explode(", "uint32_t explode("), "latin1"));
    const obj = cpp.with_suffix(".obj");
    const flags = split(CACHE.join("obj", tu + ".flags").read_text());
    run(
      [
        envAt("VC8_NATIVE_CL"),
        "/I" + String(path),
        "@" + String(CACHE.join("cl.rsp")),
        ...flags,
        "/Fo" + String(obj),
        cpp,
      ],
      cpp.with_suffix(".log"),
      path,
    );
    if (tu !== SOURCE + "/explode") check_caller(tu, obj);
    units.set(tu, obj);
  }
  return units;
}

export function functions(): Map<string, number> {
  const expected = new Set(["explode", "implode"].map((stem) => `${SOURCE}/${stem}`));
  const addresses = new Map<string, number>();
  for (const r of evidence("funcmap")) {
    if (expected.has(r["tu"]!)) addresses.set(wide(r["symbol"]!), int(r["start"]!, 16));
  }
  if (addresses.size !== 16 || new Set(addresses.values()).size !== 16) {
    throw new ValueError("Expected sixteen separate compression functions");
  }
  return addresses;
}

export function* definitions(source: string): Generator<[string, string]> {
  for (const match of finditer(/^(?:static inline )?(?:void|int|uint32_t|uint8_t|BOOL) (\w+)\(/m, source)) {
    const start = match.index;
    yield [match[1], source.slice(start, strIndex(source, "\n}\n", start) + 2)];
  }
}

/** Keep the two loops in the translation but use the current chain
 * index in both. There are 8,708 entries, so the index fits in its
 * table's 16-bit type. A failure link of -1 means the empty prefix.
 */
export function find_rep(source: string): string {
  const limit = "(uintptr_t)(pbSrcPos - pCmpState->work_buff - pCmpState->dsize_bytes + 1)";
  const hash_expr = "(uint32_t)pbSrcPos[1] * 5 + (uint32_t)*pbSrcPos * 4";
  const edits: [string, string, number][] = [
    [
      "    uint32_t nNextHashIdx;",
      "    const uint32_t nMin = (uint32_t)(pbSrcPos - pCmpState->work_buff) - pCmpState->dsize_bytes + 1;",
      1,
    ],
    ["(uintptr_t)*pChainLinkEntry < " + limit, "*pChainLinkEntry < nMin", 2],
    [hash_expr, "nHash", 2],
    [
      "    uint32_t nHashIdx = (uint32_t)pCmpState->",
      "    const uint32_t nHash = pbSrcPos[1] * 5 + pbSrcPos[0] * 4;\n    uint16_t nHashIdx = pCmpState->",
      1,
    ],
    ["= (uint16_t)nHashIdx;", "= nHashIdx;", 1],
    ["((uint32_t)pCmpState->phash_offs[nHashIdx] + nCandidateLen)", "*pChainLinkEntry + nCandidateLen", 1],
    ["(int)(short int)pCmpState->offs09BC", "(int16_t)pCmpState->offs09BC", 1],
    ["uint16_t nKmpFailure;", "int16_t nKmpFailure;", 1],
    ["short int nKmpPos;", "int nKmpPos;", 1],
    ["(short int)nKmpFailure", "nKmpFailure", 4],
    [
      "nKmpFailure = pCmpState->offs09BC[nKmpFailure] , nKmpFailure == 0xffff)",
      "nKmpFailure = (int16_t)pCmpState->offs09BC[nKmpFailure]) == -1",
      2,
    ],
    ["              nNextHashIdx = nHashIdx;\n", "", 1],
    ["                nHashIdx = nNextHashIdx;\n", "", 3],
    ["nNextHashIdx = nHashIdx + 1;", "++nHashIdx;", 1],
    ["pCmpState->phash_offs + (nHashIdx + 1);", "pCmpState->phash_offs + nHashIdx;", 1],
    ["        nBestLen = 0;\n        return nBestLen;", "        return 0;", 1],
  ];
  for (const [old, fresh, n] of edits) {
    if (count(source, old) !== n) throw new ValueError(`Review the FindRep translation near ${repr(old)}`);
    source = replaceAll(source, old, fresh);
  }
  return source;
}

export function* sources(): Generator<[string, string, string]> {
  const files = new Map<string, [string, Map<string, string>]>();
  const changes = new Map(definitions(BODIES.read_text("ascii")));
  const copy_word = pop(changes, "lmemcpy");
  changes.set("GenAscTabs", pop(changes, "FillCodes") + "\n\n" + at(changes, "GenAscTabs"));
  changes.set("WriteCmpData", BODIES.with_name("pkware_writer.inl").read_text("ascii"));
  for (const stem of ["explode", "implode"]) {
    const src = CACHE.join("src", SOURCE, stem + ".cpp").read_text("latin1");
    const header = src.slice(0, strIndex(src, "namespace Storm {"));
    const bodies = new Map(definitions(src));
    // The old archive had a private copy in each object.
    if (!bodies.has("lmemcpy")) throw new ValueError(`Missing lmemcpy in ${stem}`);
    bodies.set("lmemcpy", copy_word);
    if (stem === "implode") bodies.set("FindRep", find_rep(at(bodies, "FindRep")));
    for (const name of [...bodies.keys()].filter((k) => changes.has(k))) {
      let replacement = pop(changes, name);
      const original = at(bodies, name);
      const marker = "    // DCL_TABLES";
      if (original.includes("D2_STATIC_GUARD(")) {
        if (count(replacement, marker) !== 1) throw new ValueError(`Missing tables in ${name}`);
        const stop = strIndex(original, "\n", original.lastIndexOf("D2_STATIC_GUARD("));
        replacement = replaceAll(replacement, marker, original.slice(strIndex(original, "\n") + 1, stop));
      }
      bodies.set(name, replacement);
    }
    files.set(stem, [header, bodies]);
  }
  if (changes.size) throw new ValueError(`Unused replacement functions: ${repr([...changes.keys()])}`);

  for (const [group, [flags, units]] of GROUPS) {
    const includes: string[] = [];
    const blocks: string[] = [];
    for (const [unit, names] of units) {
      let [preamble, bodies] = at(files, unit);
      if (unit === "explode" && !split(names).includes("explode")) {
        // Do not duplicate the one file-scope literal-length table.
        preamble = preamble.slice(0, strIndex(preamble, "static uint8_t gaCRT_PKWareLitLenBitsTableC"));
      }
      includes.push(preamble);
      const code = split(names)
        .map((n) => pop(bodies, n))
        .join("\n\n");
      blocks.push(
        "\nnamespace Storm { namespace _3rdparty { namespace PKWARE { namespace " +
          unit +
          " {\n\n" +
          code +
          "\n\n}}}}\n",
      );
    }
    yield [group, flags, [...includes, ...blocks].join("")];
  }
  for (const [stem, [, bodies]] of files) {
    if (bodies.size) throw new ValueError(`Unassigned functions in ${stem}: ${repr([...bodies.keys()])}`);
  }
}

export function compile_group(out: Path, group: string, flags: string, source: string): coff.Object {
  const cpp = out.join(group + ".cpp");
  cpp.write_bytes(Buffer.from(source, "latin1"));
  const obj = cpp.with_suffix(".obj");
  run(
    [envAt("VC8_NATIVE_CL"), "@" + String(CACHE.join("cl.rsp")), "/Y-", ...split(flags), "/Fo" + String(obj), cpp],
    cpp.with_suffix(".log"),
    out,
  );
  return new coff.Object(obj.read_bytes());
}

export function place(link: any): void {
  const path: Path = link.out.join("pkware");
  path.mkdir(true, true);
  const tables = new Map<string, Record<string, any>>();
  for (const row of DictReader(link.base.join("parts.tsv").read_text("latin1"), "\t")) {
    const target = int(row["target"]!, 16);
    if (0x74b618 <= target && target < 0x74be60) tables.set(row["source_symbol"]!, row);
  }
  if (tables.size !== 16) throw new ValueError("Review compression table boundaries");
  headers(path);
  const units = new Map<string, number>();
  for (const [i, , tu] of link.units) units.set(tu, i);
  const expected = functions();
  for (const [group, flags, src] of sources()) {
    let obj = compile_group(path, group, flags, src);
    const tu = SOURCE + "/" + group;
    const parts = [...initialized.pieces(0, tu, obj, new PyDict(), new Map(), new Map())];
    for (const piece of parts) {
      const row = pop(tables, piece.sym);
      piece.target = int(row["target"], 16);
      piece.size = int(row["span"]);
      piece.name = row["order_key"];
    }
    if (parts.length) {
      initialized.write_data(obj, parts);
      obj = new coff.Object(Buffer.from(obj.data));
    }
    const used = obj.references();
    for (const [at_, v, sec, ty, storage] of obj.symbols()) {
      if (!v && obj.text.has(sec) && ty === 32) {
        const name = obj.name(at_);
        if (storage === 3 && ["?WriteSymbol@", "?FinishOutput@", "?FillCodes@"].some((p) => name.startsWith(p))) {
          // All calls expanded. VC8 still emits a separate static
          // function for each inline definition under /Z7.
          if (used.has(floordiv(at_ - obj.table, 18)) || used.has(floordiv(obj.definition(sec) - obj.table, 18))) {
            throw new ValueError(`Unexpected out-of-line call to ${name}`);
          }
          obj.discard(sec);
          continue;
        }
        const address = pop(expected, name);
        if (address % 16 || !link.order.includes(name)) {
          throw new ValueError(`Unexpected function alignment or order: ${name}`);
        }
        const h = obj.text.get(sec)!;
        // The private memory helpers have no outside dependencies.
        // Catch a compiler-generated call to the CRT, even if the
        // call happens to fit in the available space.
        if ((name.startsWith("?lmemset@") || name.startsWith("?lmemcpy@")) && obj.uint(h + 32) & 65535) {
          throw new ValueError(`Unexpected references in ${name}`);
        }
        // Restore 16-byte alignment without touching instructions.
        obj.put(h + 36, u32((obj.uint(h + 36) & ~0xf00000) | 0x500000));
      }
    }
    const dest = path.join(group + ".obj");
    obj.write(dest);
    if (units.has(tu)) link.args[units.get(tu)!] = String(dest);
    else link.args.push(String(dest));
  }
  if (tables.size || expected.size) {
    throw new ValueError(`Missing compression symbols: ${repr([...tables.keys()])} ${repr([...expected.keys()])}`);
  }
}

export function verify(directory: Path): void {
  const actual = function_map(directory.join("Game.map").read_text("latin1"));
  for (const [name, address] of functions()) {
    const found = actual.get(name) ?? [];
    if (!eq(found, [address]))
      throw new ValueError(`Expected ${name} at ${format(address, "#x")}, found ${repr(found)}`);
  }
}
