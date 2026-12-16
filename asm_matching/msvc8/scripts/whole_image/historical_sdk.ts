// Verified historical import libraries, Windows GUIDs and public import names.

import * as build from "./build.ts";
import * as coff from "./coff.ts";
import * as import_order from "./import_order.ts";
import {
  KeyError,
  Path,
  PySet,
  ValueError,
  at,
  b,
  brstrip,
  bslice,
  bytesEq,
  decode,
  eq,
  findall,
  int,
  pop,
  repr,
  sha256hex,
  sorted,
  splitlines,
  str,
  struct,
  unpack1,
} from "./std.ts";

export const DIGESTS: Map<string, string> = new Map([
  ["ijl11.lib", "ba187eb00a12d0d90593cbcd994686a618ab7839f1599f7ab7d16ddc9c3d16b6"],
  ["binkw32.lib", "f6d5cc98686c461ac37ee197b5ab337e7d39a0af46b4d8349411e35d5c2ceb81"],
  ["smackw32.lib", "719c0a1a0fe2e3987c0c2efce16252fb4bcb7fbc7ad1bfc75520d1afa7772311"],
  ["ddraw.lib", "171fc10b66fa936a5a4cbccd3310085b543d1581401d3b7a1785f3e0374f4f01"],
  ["dsound.lib", "336756940ac86cb2819f41196cd144b14ea68929617dcb4a558fa760790daba0"],
  ["dxguid.lib", "98e23d29daeba370db94213b5d609dfb1a8e1a13839a2a9ec23b9e7da0b4d0c6"],
  ["zlib-1.2.8.tar.gz", "36658cb768a54c1d4dec43c3116c27ed893e88b02ecfcb44f2166f9c0b7f2a0d"],
]);

function environ(name: string): string {
  const v = process.env[name];
  if (v === undefined) throw new KeyError(repr(name));
  return v;
}

export function verify_inputs(folder: Path): void {
  for (const [name, expected] of DIGESTS) {
    const p = folder.join(name);
    if (!p.is_file() || sha256hex(p.read_bytes()) !== expected) {
      throw new ValueError(`Missing or unexpected historical input ${str(p)}`);
    }
  }
}

// Python's \s and \S for str patterns over ASCII text.
const S = "[\\s\\x1c-\\x1f\\x85]";
const NS = "[^\\s\\x1c-\\x1f\\x85]";

/**
 * Old long-format libraries carry a 16-bit name hint per .idata$6.
 *
 * Use the project's actual sorted names. Preserve every byte of the
 * input library on disk. Only a private linker copy sees these hints.
 */
export function import_hints(path: Path, prefix: string, args: string[]): Buffer {
  const data = Buffer.from(path.read_bytes());
  const definition = build.REPO.join("3rdparty/implibs", path.stem + ".def").read_text("ascii");
  const names = findall(new RegExp(`==${S}*(${NS}+)`, "gu"), definition) as string[];
  const marks = sorted([...new PySet(names.map((n) => Buffer.from(n, "ascii")))], null);
  const wanted = new PySet<Buffer>();
  for (const k of args) {
    if (k.startsWith("/INCLUDE:__imp___" + prefix))
      wanted.add(Buffer.from(k.split("__imp__").slice(1).join("__imp__"), "ascii"));
  }
  const counts = new Map([
    ["Bink", 9],
    ["Smack", 6],
  ]);
  if (wanted.size !== at(counts, prefix) || !data.subarray(0, 8).equals(b("!<arch>\n"))) {
    throw new ValueError(`Unexpected ${prefix} library`);
  }
  let pos = 8;
  let changes = 0;
  const found = new PySet<Buffer>();
  while (pos < data.length) {
    const size = int(data.subarray(pos + 48, pos + 58).toString("latin1"));
    const start = pos + 60;
    if (start + size > data.length || !bytesEq(data.subarray(pos + 58, start), b("\x60\n"))) {
      throw new ValueError("Invalid import member");
    }
    if (bytesEq(data.subarray(start, start + 2), b("L\x01"))) {
      const count = struct.unpack_from("<H", data, start + 2)[0] as number;
      const off = start + 20 + (struct.unpack_from("<H", data, start + 16)[0] as number);
      for (let h = off; h < off + 40 * count; h += 40) {
        if (!bytesEq(data.subarray(h, h + 8), b(".idata$6"))) continue;
        const [length, raw] = struct.unpack_from("<II", data, h + 16) as [number, number];
        if (length < 3 || raw + length > size) throw new ValueError("Bad import name table");
        const nameAt = start + raw;
        const name = brstrip(bslice(data, nameAt + 2, nameAt + length), b("\0"));
        if (wanted.has(name)) {
          const hint = marks.findIndex((x) => bytesEq(x, name));
          if (hint < 0) throw new ValueError(`${repr(name)} is not in list`);
          if (hint !== struct.unpack_from("<H", data, nameAt)[0]) changes += 1;
          struct.pack_into("<H", data, nameAt, hint);
          found.add(name);
        }
      }
    }
    pos = start + size + (size & 1);
  }
  const expectedChanges = new Map([
    ["Bink", 7],
    ["Smack", 0],
  ]);
  if (!eq(found, wanted) || pos !== data.length || changes !== at(expectedChanges, prefix)) {
    throw new ValueError(`Unexpected import name differences in ${str(path)}`);
  }
  return data;
}

function afterImp(k: string): string {
  const i = k.indexOf("__imp__");
  if (i < 0) throw new ValueError("list index out of range");
  return k.slice(i + "__imp__".length);
}

/** Use the symbols of three real SDK libraries in place of local DEF aliases. */
export function vendor_libraries(args: string[], inputs: Path, dest: Path): void {
  const folder = dest.join("vendor");
  folder.mkdir(false, true);
  const index = unpack1(args.map((k, i) => [i, k] as [number, string]).filter(([, k]) => k.startsWith("/ORDER:@")))[0];
  let order = splitlines(new Path(args[index].slice(8)).read_text("latin1"));
  const ijl = new Map([
    ["ijlFree", "ijlFree@4"],
    ["ijlWrite", "ijlWrite@8"],
    ["ijlInit", "ijlInit@4"],
  ]);
  if (order.filter((n) => ijl.has(n)).length !== 3) throw new ValueError("Unexpected IJL names");
  order = order.map((k) => (ijl.has(k) ? ijl.get(k)! : k));
  args.splice(
    0,
    args.length,
    ...args
      .filter((k) => !k.startsWith("/alternatename:__imp__ijl"))
      .map((k) =>
        k.toLowerCase().endsWith("ijl11.lib")
          ? str(inputs.join("ijl11.lib"))
          : k.startsWith("/INCLUDE:__imp__ijl")
            ? "/INCLUDE:__imp__" + at(ijl, afterImp(k))
            : k,
      ),
  );
  for (const [name, prefix] of [
    ["binkw32.lib", "Bink"],
    ["smackw32.lib", "Smack"],
  ]) {
    const target = folder.join(name);
    target.write_bytes(import_hints(inputs.join(name), prefix, args));
    args.splice(
      0,
      args.length,
      ...args
        .filter((k) => !k.startsWith("/alternatename:__imp__" + prefix))
        .map((k) =>
          k.toLowerCase().endsWith(name)
            ? str(target)
            : k.startsWith("/INCLUDE:")
              ? k.split("__imp___" + prefix).join("__imp__" + prefix)
              : k,
        ),
    );
    order = order.map((k) => (k.startsWith("_" + prefix) ? k.slice(1) : k));
  }
  const p = dest.join("Game.order");
  p.write_text(order.map((k) => k + "\n").join(""), "latin1");
  const i = unpack1(args.map((k, j) => [j, k] as [number, string]).filter(([, k]) => k.startsWith("/ORDER:@")))[0];
  args[i] = "/ORDER:@" + str(p);
}

export function guid_inventory(paths: Path[]): Map<string, [number, Buffer]> {
  const result = new Map<string, [number, Buffer]>();
  for (const p of paths) {
    const obj = new coff.Object(p.read_bytes());
    for (const [i, value, s, , storage, aux] of obj.symbols()) {
      if (s <= 0 || storage !== 2 || aux) continue;
      const h = obj.headers[s - 1];
      const flags = obj.uint(h + 36);
      if (flags & 0x800) continue;
      const name = obj.name(i);
      if (value || result.has(name) || obj.uint(h + 16) < 16) throw new ValueError(`Unexpected GUID label ${name}`);
      const start = obj.uint(h + 20);
      result.set(name, [flags, bslice(obj.data, start, start + 16)]);
    }
  }
  return result;
}

export function place_guids(obj: coff.Object, expected: Map<string, [number, Buffer]>, direct: boolean): void {
  const keep = new Set<number>();
  for (const [i, value, section, , storage, aux] of obj.symbols()) {
    if (section <= 0 || storage !== 2 || aux) continue;
    const name = obj.name(i);
    if (direct && !expected.has(name)) continue;
    const h = obj.headers[section - 1];
    const start = obj.uint(h + 20);
    const [flags, guid] = pop(expected, name);
    if (
      obj.uint(h + 16) !== 16 ||
      value ||
      obj.uint(h + 32) ||
      obj.uint(h + 36) !== 0x40301040 ||
      !bytesEq(obj.data.subarray(start, start + 16), guid)
    ) {
      throw new ValueError(`Different GUID data for ${name}`);
    }
    obj.data.set(b(".rdata$a"), h);
    obj.put(h + 36, direct ? 0x40401040 : flags);
    keep.add(section);
  }
  if (expected.size) throw new ValueError(`Missing SDK GUIDs ${repr([...expected.keys()])}`);
  if (direct) {
    obj.headers.forEach((h, j) => {
      const s = j + 1;
      if (keep.has(s)) return;
      const head = obj.data.subarray(h, h + 8);
      if (bytesEq(obj.data.subarray(h, h + 6), b(".rdata"))) obj.discard(s);
      else if (bytesEq(head, b(".drectve")) || bytesEq(head, b(".debug$S")) || bytesEq(head, b(".debug$T"))) {
        obj.data.set(b(".skipdbg"), h);
        obj.put(h + 36, 0x40000840);
      } else {
        throw new ValueError("Unexpected contribution in dxguid.obj");
      }
    });
  }
}

export function sdk_libraries(args: string[], inputs: Path, dest: Path): void {
  const folder = dest.join("sdk");
  folder.mkdir(false, true);
  for (const name of ["ddraw.lib", "dsound.lib", "dxguid.lib"]) {
    args.forEach((arg, i) => {
      if (!arg.toLowerCase().endsWith(name)) return;
      const earlier = new Path(arg);
      if (earlier.name.toLowerCase() === name) {
        args[i] = str(inputs.join(name));
      } else {
        if (earlier.name.toLowerCase() !== "09ddraw.lib" && earlier.name.toLowerCase() !== "21ddraw.lib") {
          throw new ValueError(`Unexpected import subgroup ${str(earlier)}`);
        }
        const keys: string[] = [];
        for (const [, x] of coff.archive(earlier)) {
          if (bytesEq(x.subarray(0, 4), b("\0\0\xff\xff"))) {
            const rest = x.subarray(20);
            const z = rest.indexOf(0);
            keys.push(decode(z < 0 ? rest : rest.subarray(0, z), "ascii"));
          }
        }
        if (keys.length !== 1) throw new ValueError(`Unexpected DirectDraw import keys ${repr(keys)}`);
        import_order.subset(inputs.join(name), keys, folder.join(earlier.name));
        args[i] = str(folder.join(earlier.name));
      }
    });
  }
  const idx = unpack1(
    args.map((a, i) => [i, a] as [number, string]).filter(([, a]) => new Path(a).name === "dxguid.obj"),
  )[0];
  let expected = guid_inventory([new Path(args[idx])]);
  if (expected.size !== 70) throw new ValueError("Unexpected DirectX GUID inventory");
  const raw = unpack1(
    [...coff.archive(inputs.join("dxguid.lib"))]
      .filter(([key]) => new Path(key).name === "dxguid.obj")
      .map(([, d]) => d),
  );
  const dx = new coff.Object(raw);
  place_guids(dx, expected, true);
  dx.write(folder.join("dxguid.obj"));
  args[idx] = str(folder.join("dxguid.obj"));

  // INITGUID asks the VC8 Platform SDK headers to emit their constants.
  const src = folder.join("windows.cpp");
  src.write_text("#include <initguid.h>\n#include <windows.h>\n", "ascii");
  const out = folder.join("windows.obj");
  build.run(
    [
      environ("VC8_NATIVE_CL"),
      "/nologo",
      "/c",
      "/MT",
      "/O2",
      "/GS",
      "/Gy",
      "/DWIN32",
      "/DNDEBUG",
      "/D_WINDOWS",
      "/Fo" + str(out),
      src,
    ],
    src.with_suffix(".log"),
    folder,
  );
  const obj = new coff.Object(out.read_bytes());
  const previous: Path[] = [];
  let index = -1;
  for (const name of ["cguid_i.obj", "shguids.obj"]) {
    index = unpack1(args.map((k, i) => [i, k] as [number, string]).filter(([, k]) => new Path(k).name === name))[0];
    previous.push(new Path(args.splice(index, 1)[0]));
  }
  expected = guid_inventory(previous);
  if (expected.size !== 14) throw new ValueError("Unexpected Platform SDK GUID inventory");
  place_guids(obj, expected, false);
  obj.write(folder.join("platform.obj"));
  args.splice(index, 0, str(folder.join("platform.obj")));
}
