// Exercise the optional archive link with a VC8-built stand-in.
//
// The fixture has the member names and C symbols of IMPLODE.LIB, but its
// code is from this build. It must pass the functional tests and fail the
// retail comparison. No part of a retail executable is put in the fixture.

import { CACHE, run } from "../build.ts";
import * as coff from "../coff.ts";
import { OUTPUT, read_pe, reference, relocations } from "../compare.ts";
import * as dcl_archive from "../dcl_archive.ts";
import * as pkware from "../pkware.ts";
import {
  ArgumentParser,
  KeyError,
  Path,
  PyDict,
  ValueError,
  at,
  b,
  brstrip,
  bslice,
  concat,
  decode,
  eq,
  findall,
  format,
  int,
  print,
  repr,
  runMain,
  sorted,
  struct,
} from "../std.ts";
import { env, exercise } from "./test_pkware.ts";

const DOC = `Exercise the optional archive link with a VC8-built stand-in.

The fixture has the member names and C symbols of IMPLODE.LIB, but its
code is from this build. It must pass the functional tests and fail the
retail comparison. No part of a retail executable is put in the fixture.
`;

type Ref = [number, number, string];
type Content = [Buffer, Ref[]];
type Edge = [number, number];

const hex8 = (n: number) => format(n, "08x");

export function fixture(root: Path, out: Path): Path {
  const files: Path[] = [];
  for (const [member, keys] of dcl_archive.names_by_member()) {
    // The probe, like the original, declares the explode result as a full register.
    const folder = member === "explode.obj" ? out.join("probes/pkware") : CACHE.join("obj");
    const obj = new coff.Object(folder.join(pkware.SOURCE, member).read_bytes());
    const names = new Map<string, string>();
    for (const [k, v] of keys) names.set(v, k);
    for (const [at_, v, s, t, k] of obj.symbols()) {
      if (v === 0 && obj.text.has(s) && k === 2 && t === 32) {
        const name = obj.name(at_);
        if (!names.has(name)) throw new KeyError(repr(name));
        const symbol = names.get(name)!;
        names.delete(name);
        dcl_archive.rename(obj, at_, symbol);
        if (symbol === "_lmemcpy") obj.data[at_ + 16] = 3; // File-local in both members.
      }
    }
    if (names.size) throw new ValueError(`Missing compiler definitions for ${member}`);
    const dest = root.join("source", member);
    obj.write(dest);
    files.push(dest);
  }
  const archive = root.join("vc8-fixture.lib");
  const exe = new Path(env("VC8_NATIVE_CL")).with_name("lib.exe");
  run([exe, "/nologo", "/out:" + String(archive), ...files], root.join("lib.log"), root);
  return archive;
}

export function verify_console(directory: Path, contents: Map<string, Content>): void {
  // Use the fixture's actual LINK result as an independent positive
  // control for REL32 and DIR32 handling, including nonzero addends.
  const pe = read_pe(directory.join("roundtrip.exe").read_bytes());
  const text = directory.join("roundtrip.map").read_text("latin1");
  const addresses = new Map<string, number>();
  for (const [key, address] of findall(/^ 000[1-9]:\w+\s+(\S+)\s+(\w+)\s/m, text)) addresses.set(key, int(address, 16));
  const limits = new Map<number, number>();
  for (const [k, [body]] of contents) limits.set(at(addresses, k), at(addresses, k) + body.length);
  const sites = new Set([...relocations(pe)].map((r) => r + 0x400000));
  dcl_archive.validate(contents, addresses, limits, pe, sites);
  const name = [...contents].find(([, [, refs]]) => refs.some(([, kind]) => kind === 6))![0];
  const [body, refs] = contents.get(name)!;
  const [pos, , symbol] = refs.find((r) => r[1] === 6)!;
  const bad_body = concat(Buffer.from([body[0] ^ 1]), bslice(body, 1));
  const shifted = new Map(addresses);
  shifted.set(symbol, at(addresses, symbol) + 1);
  const fewer = new Set(sites);
  fewer.delete(at(addresses, name) + pos);
  const cases: [Content, Map<string, number>, Set<number>][] = [
    [[bad_body, refs], addresses, sites],
    [[body, refs], shifted, sites],
    [[body, refs], addresses, fewer],
  ];
  for (const [wrong, values, fixups] of cases) {
    try {
      dcl_archive.validate(new Map([[name, wrong]]), values, limits, pe, fixups);
    } catch (e) {
      if (e instanceof ValueError) continue;
      throw e;
    }
    throw new ValueError("DCL verifier accepted different code, table or fixup");
  }
  print("All 16 fixture functions and their relocations verified after LINK");
}

/** collections.Counter keyed by (caller, callee) pairs. */
class EdgeCounter extends PyDict<Edge, number> {
  inc(k: Edge): void {
    this.set(k, (this.get(k) ?? 0) + 1);
  }
  total(): number {
    let n = 0;
    for (const v of this.values()) n += v;
    return n;
  }
  /** Counter - Counter: positive differences only. */
  minus(other: EdgeCounter): EdgeCounter {
    const out = new EdgeCounter();
    for (const [k, v] of this) {
      const d = v - (other.get(k) ?? 0);
      if (d > 0) out.set(k, d);
    }
    return out;
  }
  __eq__(other: EdgeCounter): boolean {
    return eq(this, other);
  }
  __repr__(): string {
    if (!this.size) return "Counter()";
    const items = sorted([...this], (e) => e[1], true);
    return "Counter({" + items.map(([[s, t], n]) => `(${s}, ${t}): ${n}`).join(", ") + "})";
  }
}

/** Check both the final operands and the per-function direct call counts. */
export function verify_calls(base: Path, contents: Map<string, Content>, addresses: Map<string, number>): void {
  const linked = read_pe(base.join("Game.exe").read_bytes());
  const limits = new Map<number, number>();
  for (const [key, [body]] of contents) limits.set(at(addresses, key), at(addresses, key) + body.length);
  const sites = new Set([...relocations(linked)].map((rva) => rva + 0x400000));
  dcl_archive.validate(contents, addresses, limits, linked, sites);

  // The offsets of the direct CALL instructions in each original function.
  // Read the original destinations independently. Indirect callback calls
  // have no link-time target and are exercised by the stream tests.
  const calls = new Map<number, number[]>([
    [0x6b01b0, [0xbb, 0xc4, 0xda, 0xf1, 0x107, 0x123, 0x133, 0x14a, 0x153]],
    [0x6b0330, [0x1d, 0x4f, 0xb0]],
    [0x6b0430, [0x14, 0x47, 0x77, 0xaf, 0xd6, 0x10f, 0x139, 0x161, 0x191]],
    [0x6b05e0, [0x21, 0x47, 0x67]],
    [0x6b0870, [0x171, 0x184, 0x18d]],
    [
      0x6b0a10,
      [0x45, 0xd8, 0xea, 0x10e, 0x126, 0x17b, 0x1bf, 0x1ea, 0x220, 0x247, 0x2b5, 0x2d6, 0x2e9, 0x30a, 0x31f, 0x340],
    ],
    [0x6b10d0, [0x1f, 0x7e]],
    [0x6b1210, [0x52]],
  ]);

  const edge = (image: any, src: number, offset: number): Edge => {
    const [opcode, disp] = struct.unpack("<Bi", image.get_data(src + offset - 0x400000, 5));
    const target = src + offset + 5 + disp;
    if (opcode !== 0xe8 || !limits.has(target)) throw new ValueError(`Unexpected direct call at ${hex8(src + offset)}`);
    return [src, target];
  };

  const original = reference()[1];
  const expected = new EdgeCounter();
  for (const [src, offsets] of calls) for (const off of offsets) expected.inc(edge(original, src, off));
  const actual = new EdgeCounter();
  for (const [key, [, refs]] of contents) {
    for (const [pos, kind] of refs) if (kind === 20) actual.inc(edge(linked, at(addresses, key), pos - 1));
  }
  if (!eq(actual, expected)) {
    throw new ValueError(
      `Missing calls ${expected.minus(actual).__repr__()}, extra calls ${actual.minus(expected).__repr__()}`,
    );
  }
  print(`Verified ${actual.total()} direct calls across ${actual.size} caller/callee pairs`);
}

/**
 * Separate code and tables in the actual five VC8 contributions.
 *
 * Even a four-byte table alignment change should break this test.
 * The old two-member archive is not required for this control.
 */
export function verify_layout(base: Path, dest: Path): void {
  const [args, groups] = dcl_archive.inputs(base);
  const [addresses, tables, data] = dcl_archive.tables(base, groups);
  const functions = pkware.functions();
  const contents = new Map<string, Content>();
  for (const [group, [i, path]] of groups) {
    const obj = new coff.Object(path.read_bytes());
    const names = new Map<string, string>();
    for (const [at_, value, section, kind] of obj.symbols()) {
      if (obj.text.has(section) && kind === 32 && !value && functions.has(obj.name(at_))) {
        names.set(obj.name(at_), obj.name(at_));
      }
    }
    const owner = group === "implode" ? "implode.obj" : "explode.obj";
    for (const [k, v] of dcl_archive.bind(obj, names, at(tables, owner))) contents.set(k, v as Content);
    const target = dest.join("pkware", path.name);
    obj.write(target);
    args[i] = String(target);
  }
  if (!eq(new Set(contents.keys()), new Set(functions.keys()))) {
    throw new ValueError("Incomplete set of VC8 compression functions");
  }
  verify_calls(base, contents, new Map([...functions, ...addresses]));
  for (const [group, rows] of data) {
    const target = dest.join("pkware", group + "-tables.obj");
    dcl_archive.table_object(rows).write(target);
    args.push(String(target));
  }

  dcl_archive.relink(args, dest);
  const text = dest.join("Game.map").read_text("latin1");
  const linked = new Map<string, number>();
  for (const [k, v] of findall(/^ 0003:\w+\s+(\S+)\s+(\w+)\s/m, text)) linked.set(k, int(v, 16));
  if ([...addresses].some(([k, v]) => linked.get(k) !== v)) {
    throw new ValueError("A compiler table moved in the control link");
  }

  const sections = (path: Path): Map<string, [number, number, Buffer]> => {
    const buf = path.join("Game.exe").read_bytes();
    const image = read_pe(buf);
    const parts = new Map<string, [number, number, Buffer]>();
    for (const section of image.sections) {
      const name = decode(brstrip(section.Name, b("\0")), "ascii");
      if (name === ".text" || name === ".data" || name === ".reloc") {
        const off = section.PointerToRawData;
        parts.set(name, [off, section.VirtualAddress, bslice(buf, off, off + section.SizeOfRawData)]);
      }
    }
    if (parts.size !== 3) throw new ValueError("Missing section in the control link");
    return parts;
  };

  if (!eq(sections(base), sections(dest))) throw new ValueError("Separating code and tables changed the VC8 image");
  print("Rebound VC8 objects reproduce .text, .data and .reloc at the same offsets");
}

export function check(out: Path): void {
  const root = out.join("tests/archive");
  root.mkdir(true, true);
  const path = fixture(root, out);
  const [args, groups] = dcl_archive.inputs(out.join("layout"));
  const [, tables] = dcl_archive.tables(out.join("layout"), groups);
  const names = dcl_archive.names_by_member();
  const lib = dcl_archive.members(path);
  const contents = new Map<string, Content>();
  for (const [name, obj] of lib) {
    for (const [k, v] of dcl_archive.bind(obj, at(names, name), at(tables, name))) contents.set(k, v as Content);
  }
  const objs = dcl_archive.replace(args, groups, tables, lib, root, out.join("layout"));
  const streams = exercise(root.join("rebound"), objs, out.join("layout/pkware"));
  verify_console(root.join("rebound"), contents);
  const expected = exercise(
    root.join("ordinary"),
    sorted(names.keys()).map((m) => CACHE.join("obj", pkware.SOURCE, m)),
  );
  if (!eq(streams, expected)) throw new ValueError("Rebound library differs from the original project objects");
  print("Both VC8 members rebound and passed the stream checks");
  let rejected = false;
  try {
    dcl_archive.prepare(path, out.join("layout"));
  } catch (error) {
    if (!(error instanceof ValueError) || !error.message.includes("Wrong DCL size")) throw error;
    print("VC8 fixture correctly rejected as the retail archive");
    rejected = true;
  }
  if (!rejected) throw new ValueError("The VC8 fixture should not pass for the original archive");
  verify_layout(out.join("layout"), root.join("link"));
}

runMain(import.meta.url, () => {
  const parser = new ArgumentParser(DOC);
  parser.add_argument("--out", { type: Path, default: OUTPUT });
  check(parser.parse_args().out.resolve());
});
