// Check a Win32 PKWARE library against 1.14d without the compiler or a linker.
//
// Use the members' original symbol names, section order and data definitions.
// Reconstruct addresses only in memory for this test. No bytes are written
// to the library, game, project sources or linker inputs.

import * as coff from "../coff.ts";
import {
  ArgumentParser,
  DictReader,
  Path,
  ValueError,
  at,
  b,
  brstrip,
  bslice,
  bytesEq,
  eq,
  format,
  int,
  print,
  runMain,
  sha256hex,
  struct,
  utcIso,
} from "../std.ts";
import { GOLD, ROOT, file_position, image_sections } from "./verify.ts";

export const DATA = new Map<string, number>([
  ["explode.obj", 0x74b618],
  ["implode.obj", 0x74bab0],
]);
// Complete initialized contributions, including the notice in each member,
// followed by the sizes and relocation counts of the eight functions.
export const EXTENTS = new Map<string, [number, number, number, number]>([
  ["explode.obj", [1170, 1676, 24, 9]],
  ["implode.obj", [1137, 2721, 22, 11]],
]);

/** set(a) == set(b) */
function sameSet<T>(a: Iterable<T>, b: Iterable<T>): boolean {
  const left = new Set(a);
  const right = new Set(b);
  return left.size === right.size && [...left].every((x) => right.has(x));
}

export function read_rows(name: string): any[] {
  return DictReader(ROOT.join("evidence", name).read_text("utf-8-sig", "strict", ""), "\t");
}

export function inspect(path: Path, original: Path): any {
  const raw = original.read_bytes();
  if (sha256hex(raw) !== GOLD) {
    throw new ValueError("Wrong 1.14d reference");
  }
  const [opt, sections] = image_sections(raw);
  const image_base: number = struct.unpack_from("<I", raw, opt + 28)[0];

  function require_data(va: number, content: Uint8Array): void {
    const off = file_position(sections, va - image_base, content.length);
    if (!bytesEq(bslice(raw, off, off + content.length), content)) {
      throw new ValueError(`Member mismatch at ${format(va, "08x")}`);
    }
  }

  const rows = read_rows("prebuilt.tsv");
  const ends = new Map<number, number>();
  for (const r of read_rows("audit.tsv")) ends.set(int(r["start"], 16), int(r["end"], 16));
  const result = new Map<string, any>();
  for (const [member, payload] of coff.archive(path)) {
    if (!DATA.has(member)) {
      continue;
    }
    if (result.has(member)) {
      throw new ValueError(`Duplicate ${member}`);
    }
    const obj = new coff.Object(payload);
    const stamp = utcIso(obj.uint(4));
    const addresses = new Map<string, number>();
    for (const r of rows) if (r["object"] === member) addresses.set(r["symbol"], int(r["start"], 16));
    if (addresses.size !== 8 || obj.text.size !== 8) {
      throw new ValueError(`Unexpected number of sections in ${member}`);
    }
    const data_sections: number[] = [];
    obj.headers.forEach((h, k) => {
      if (bytesEq(brstrip(bslice(payload, h, h + 8), b("\0")), b(".data"))) data_sections.push(k + 1);
    });
    if (data_sections.length !== 1) {
      throw new ValueError("Expected a single initialized data section");
    }
    const data_section = data_sections[0];
    const dh = obj.headers[data_section - 1];
    const [start, span] = [obj.uint(dh + 20), obj.uint(dh + 16)];
    if (!start || span !== at(EXTENTS, member)[0] || start + span > payload.length || obj.uint(dh + 32) & 65535) {
      throw new ValueError("Unexpected PKWARE data format");
    }
    require_data(at(DATA, member), bslice(payload, start, start + span));
    let nbytes = 0;
    let calls = 0;
    let pointers = 0;
    const checked = new Set<number>();
    const functions = new Set<string>();
    for (const [symbol, value, sec, kind, , aux] of obj.symbols()) {
      if (aux || kind !== 32 || !obj.text.has(sec)) {
        continue;
      }
      const name = obj.name(symbol);
      if (!addresses.has(name) || value || checked.has(sec) || functions.has(name)) {
        throw new ValueError(`Unexpected definition in ${member}: ${name}`);
      }
      const va = at(addresses, name);
      checked.add(sec);
      functions.add(name);
      const h = at(obj.text, sec);
      const [size, pos] = [obj.uint(h + 16), obj.uint(h + 20)];
      if (size !== at(ends, va) - va || !pos || pos + size > payload.length) {
        throw new ValueError(`Wrong extent at ${format(va, "08x")}`);
      }
      nbytes += size;
      const code = bslice(payload, pos, pos + size);
      let last = 0;
      for (let j = 0; j < (obj.uint(h + 32) & 65535); j++) {
        const [off, index, how] = struct.unpack_from("<IIH", payload, obj.uint(h + 24) + j * 10);
        if (off < last || off + 4 > size || index >= obj.count) {
          throw new ValueError(`Bad relocation in ${name}`);
        }
        last = off + 4;
        const sym = obj.table + index * 18;
        const addend: number = struct.unpack_from("<I", code, off)[0];
        const [offset, target] = struct.unpack_from("<Ih", payload, sym + 8);
        let operand: number;
        if (how === 20 && obj.text.has(target) && !offset) {
          // REL32 is relative to the end of the call.
          const other = obj.name(sym);
          if (!addresses.has(other)) {
            throw new ValueError(`Unexpected call from ${name} to ${other}`);
          }
          const dest = at(addresses, other);
          operand = dest - (va + last) + addend;
          calls += 1;
        } else if (how === 6 && target === data_section && offset + addend < span) {
          operand = at(DATA, member) + offset + addend;
          pointers += 1;
        } else {
          throw new ValueError(`Unexpected relocation at ${format(va + off, "08x")}`);
        }
        struct.pack_into("<I", code, off, operand >>> 0);
      }
      require_data(va, code);
    }
    if (!sameSet(functions, addresses.keys()) || !sameSet(checked, obj.text.keys())) {
      throw new ValueError(`Missing code in ${member}`);
    }
    if (!eq([span, nbytes, calls, pointers], at(EXTENTS, member))) {
      throw new ValueError(`Changed contributions or fixup counts in ${member}`);
    }
    result.set(member, {
      sha256: sha256hex(payload),
      timestamp: stamp,
      functions: checked.size,
      code: nbytes,
      data: span,
      calls: calls,
      pointers: pointers,
    });
  }
  if (!sameSet(result.keys(), DATA.keys())) {
    throw new ValueError("Expected cdecl explode.obj and implode.obj");
  }
  return { sha256: sha256hex(path.read_bytes()), members: result };
}

function main(): void {
  const parser = new ArgumentParser(
    "Check a Win32 PKWARE library against 1.14d without the compiler or a linker.\n\n" +
      "Use the members' original symbol names, section order and data definitions.\n" +
      "Reconstruct addresses only in memory for this test. No bytes are written\n" +
      "to the library, game, project sources or linker inputs.\n",
  );
  parser.add_argument("library", { type: Path });
  parser.add_argument("--original", { type: Path, default: ROOT.join("reference/Game.exe") });
  const opts = parser.parse_args();
  const report = inspect(opts.library, opts.original);
  print("Archive SHA-256", report.sha256);
  for (const [key, row] of report.members) {
    print(
      `${key} ${row.timestamp}  ${row.functions} functions  ${format(row.code, ",")} code and ` +
        `${format(row.data, ",")} data bytes identical  ${row.calls} calls  ${row.pointers} addresses`,
    );
  }
}

runMain(import.meta.url, main);
