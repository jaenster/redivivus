// Independently check the physical game ranges with Node's standard library.
//
// Use the ordinary object audit, not funcmap, the link map's symbol selection,
// or pefile. Also cross-check the whole-file totals, including unmatched tails.

import * as compare from "../compare.ts";
import * as pe from "../pe.ts";
import * as release_data from "../release_data.ts";
import * as release_interface from "../release_interface.ts";
import * as std from "../std.ts";
import {
  ArgumentParser,
  Float,
  Path,
  PyDict,
  PySet,
  ValueError,
  b,
  bslice,
  bytesEq,
  eq,
  format,
  getenv,
  hashlib,
  print,
  repr,
  runMain,
  sha256hex,
  sorted,
  struct,
  subprocess,
  thisFile,
  type Bytes,
} from "../std.ts";
import * as lief from "./authenticode.ts";
import { inspect as inspect_library } from "./verify_library.ts";

export const ROOT = thisFile(import.meta.url).parents[3];
export const GOLD = "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf";
export const GAME = "ace7f8f53ecf1a36a5f08faa968f0c45f8b4fcec5128356c4096ee729ab9d172";

// The report's typography: an en dash, a middle dot and a right single quotation mark.
const EN_DASH = String.fromCharCode(0x2013);
const MIDDLE_DOT = String.fromCharCode(0xb7);
const APOSTROPHE = String.fromCharCode(0x2019);

type Sections = PyDict<Bytes, [number, number, number]>;
type Field = [string, number, number];

/** obj[key] for a Map, PyDict or plain object, raising KeyError. */
function field(obj: any, key: unknown): any {
  if (obj instanceof Map || obj instanceof PyDict) return std.at(obj as Map<unknown, unknown>, key);
  if (obj !== null && typeof obj === "object" && (key as string) in obj) return obj[key as string];
  throw new std.KeyError(repr(key));
}

function items(obj: any): [any, any][] {
  if (obj instanceof Map || obj instanceof PyDict) return [...obj.entries()];
  return Object.entries(obj);
}

function has(obj: any, key: string): boolean {
  if (obj instanceof Map || obj instanceof PyDict) return obj.has(key);
  return obj !== null && typeof obj === "object" && key in obj;
}

/** bytes.rfind(sub, start, end) */
function rfind(data: Uint8Array, sub: Uint8Array, start: number, end: number): number {
  const s = Math.max(0, Math.min(start, data.length));
  const e = Math.max(s, Math.min(end, data.length));
  const i = std.buf(data).subarray(s, e).lastIndexOf(std.buf(sub));
  return i < 0 ? -1 : i + s;
}

function anyNonZero(data: Uint8Array): boolean {
  for (const x of data) if (x) return true;
  return false;
}

/** sum(x != y for x, y in zip(a, b)) */
function differing(x: Uint8Array, y: Uint8Array): number {
  const n = Math.min(x.length, y.length);
  let count = 0;
  for (let i = 0; i < n; i++) if (x[i] !== y[i]) count++;
  return count;
}

function u32(data: Uint8Array, offset: number): number {
  return struct.unpack_from("<I", data, offset)[0];
}

const n = (x: unknown) => format(x, ",");
const pct = (part: number, whole: number) => format(new Float((100 * part) / whole), ".4f");

/** Read the raw ranges from PE32 section headers without using pefile. */
export function image_sections(image: Uint8Array): [number, Sections] {
  const header = u32(image, 60);
  const [signature, machine, count] = struct.unpack_from("<4sHH", image, header);
  if (!bytesEq(signature, b("PE\0\0")) || machine !== 0x14c) throw new ValueError("Expected an x86 PE file");
  const size = struct.unpack_from("<H", image, header + 20)[0];
  const opt = header + 24;
  if (size < 144 || struct.unpack_from("<H", image, opt)[0] !== 0x10b) {
    throw new ValueError("Expected PE32 with a base relocation directory");
  }
  const sections: Sections = new PyDict();
  for (let i = 0; i < count; i++) {
    const [raw, , rva, length, start] = struct.unpack_from("<8s4I", image, opt + size + 40 * i);
    const name = std.brstrip(raw, b("\0"));
    if (sections.has(name) || start + length > image.length) {
      throw new ValueError(`Truncated or duplicate section ${repr(name)}`);
    }
    sections.set(name, [rva, start, length]);
  }
  return [opt, sections];
}

/**
 * Give an intermediate link the PE header offset of the reference.
 *
 * LINK ends its toolchain record with one to three zero quadwords, chosen
 * by the record's checksum. Only a link with another checksum may start
 * its PE header elsewhere. The section contents do not move.
 */
export function at_reference_headers(reference: Uint8Array, image: Uint8Array): Bytes {
  if (bytesEq(bslice(image, 60, 64), bslice(reference, 60, 64))) return std.buf(image);
  const found: [number, number][] = [];
  for (const raw of [reference, image]) {
    const header = u32(raw, 60);
    const marker = rfind(raw, b("Rich"), 0x80, header);
    if (marker < 0) throw new ValueError("Missing toolchain record");
    const key = u32(raw, marker + 4);
    if (header !== marker + 8 + 8 * (((key >>> 5) % 3) + 1) || anyNonZero(bslice(raw, marker + 8, header))) {
      throw new ValueError("Unexpected padding after the toolchain record");
    }
    found.push([key, header]);
  }
  const [[expected, target], [key, header]] = found;
  if (key === expected) throw new ValueError("Equal toolchain records with different padding");
  const end = u32(image, header + 84);
  const body = bslice(image, header, end);
  const shift = target - header;
  let moved: Bytes;
  if (shift > 0) {
    if (anyNonZero(bslice(body, -shift))) throw new ValueError("No room to move the PE header");
    moved = std.concat(bslice(image, 0, header), Buffer.alloc(shift), bslice(body, 0, -shift));
  } else {
    if (rfind(image, b("Rich"), 0x80, header) + 8 > target) {
      throw new ValueError("No room for the toolchain record before the reference PE header");
    }
    moved = std.concat(bslice(image, 0, header + shift), body, Buffer.alloc(-shift));
  }
  return std.concat(bslice(moved, 0, 60), struct.pack("<I", target), bslice(moved, 64), bslice(image, end));
}

export function text_section(image: Uint8Array): [number, number, number] {
  const [opt, sections] = image_sections(image);
  const base = u32(image, opt + 28);
  const [rva, pos, size] = sections.at(b(".text"));
  return [base + rva, pos, size];
}

/** Count all section bytes including inter-function padding and import jumps. */
export function verify_sections(left: Uint8Array, right: Uint8Array, stats: any): void {
  const [opt, sections] = image_sections(left);
  if (!eq(image_sections(right), [opt, sections])) throw new ValueError("Changed section offsets or extents");
  const start = opt + struct.unpack_from("<H", left, opt - 4)[0];
  const end = start + 40 * sections.size;
  if (!bytesEq(bslice(left, start, end), bslice(right, start, end)) || !field(stats, "same_section_headers")) {
    throw new ValueError("Different section headers");
  }
  const actual = new Map<string, Map<string, number>>();
  for (const [name, [rva, off, length]] of sections) {
    const x = bslice(left, off, off + length);
    const y = bslice(right, off, off + length);
    const count = Math.min(x.length, y.length) - differing(x, y);
    const label = std.decode(name, "ascii");
    if (!eq(length - count, field(field(stats, "differing_bytes_by_reference_region"), label))) {
      throw new ValueError(`Incorrect section difference count for ${label}`);
    }
    actual.set(
      label,
      new Map([
        ["original_rva", rva],
        ["linked_rva", rva],
        ["original_offset", off],
        ["linked_offset", off],
        ["original_size", length],
        ["linked_size", length],
        ["same_file_offset", count],
        ["same_section_offset", count],
      ]),
    );
  }
  if (!eq(actual, field(stats, "sections"))) throw new ValueError("Section results disagree");

  // The prebuilt run includes the gaps between 16 functions and the
  // last alignment byte before the next import thunk. Verify both
  // flanking ranges literally, including the uncensused D2Hell code.
  const [base, pos, size] = text_section(left);
  const lo = pos + 0x6b01b0 - base;
  const hi = pos + 0x6b1344 - base;
  if (!(pos <= lo && lo < hi && hi <= pos + size)) throw new ValueError("Prebuilt run outside .text");
  if (
    !bytesEq(bslice(left, pos, lo), bslice(right, pos, lo)) ||
    !bytesEq(bslice(left, hi, pos + size), bslice(right, hi, pos + size))
  ) {
    throw new ValueError("Unexpected .text difference outside the prebuilt run");
  }
  if (bytesEq(bslice(left, lo, hi), bslice(right, lo, hi))) {
    print(`All ${n(size)} .text bytes identical, including the prebuilt library and padding`);
  } else {
    print(`${n(size - (hi - lo))} .text bytes outside the prebuilt library identical`);
  }
}

export function file_position(sections: Sections, rva: number, size: number): number {
  for (const [addr, off, length] of sections.values()) {
    if (addr <= rva && rva + size <= addr + length) return off + rva - addr;
  }
  throw new ValueError(`Unbacked RVA ${format(rva, "08x")}`);
}

/** Locate per-link fields without trusting either file under test. */
export function link_fields(reference: Uint8Array): Field[] {
  const [opt, sections] = image_sections(reference);
  const export_rva = u32(reference, opt + 96);
  const [debug_rva, size] = struct.unpack_from("<II", reference, opt + 96 + 6 * 8);
  const debug = file_position(sections, debug_rva, 28);
  const exp = file_position(sections, export_rva, 40);
  const codeview = u32(reference, debug + 24);
  if (size !== 28 || !bytesEq(bslice(reference, codeview, codeview + 4), b("RSDS"))) {
    throw new ValueError("Expected one CodeView header");
  }
  return [
    ["PE timestamp", opt - 16, 4],
    ["PE checksum", opt + 64, 4],
    ["debug timestamp", debug + 4, 4],
    ["export timestamp", exp + 4, 4],
    ["PDB GUID", codeview + 4, 16],
  ];
}

/** Reject changes outside the named ranges. Never modify either input or its score. */
export function changed_fields(first: Uint8Array, second: Uint8Array, fields: Field[]): Map<string, number> {
  if (first.length !== second.length) throw new ValueError("Compared files have different lengths");
  const names = new Map<number, string>();
  for (const [name, offset, k] of fields) {
    if (offset < 0 || k < 1 || offset + k > first.length) throw new ValueError(`Out of bounds field ${name}`);
    for (let i = offset; i < offset + k; i++) {
      if (names.has(i)) throw new ValueError(`Overlapping fields at ${format(i, "#x")}`);
      names.set(i, name);
    }
  }
  const changed = new Map<string, number>();
  for (let i = 0; i < first.length; i++) {
    if (first[i] !== second[i]) {
      const name = names.get(i);
      if (name === undefined) throw new ValueError(`Unexpected change at file position ${format(i, "#x")}`);
      changed.set(name, (changed.get(name) ?? 0) + 1);
    }
  }
  return changed;
}

/** Allow only fresh link times, checksum and PDB GUID between two builds. */
export function repeat_changes(reference: Uint8Array, first: Uint8Array, second: Uint8Array): Map<string, number> {
  return changed_fields(first, second, link_fields(reference));
}

/** Rebuild the fixed product table independently from the tags and row offsets. */
export function product_records(reference: Uint8Array, image: Uint8Array): string {
  const table = Buffer.alloc(4 + 8 * 176);
  struct.pack_into("<I", table, 0, 2);
  [b("D2DV"), b("D2XP")].forEach((tag, row) => {
    const start = 4 + 176 * row;
    struct.pack_into("<4sIHH", table, start, Buffer.from(tag).reverse(), 1, 1, 11);
    struct.pack_into("<I4s4s", table, start + 72, 1, b("68x"), b("niW"));
  });
  const pos = file_position(image_sections(reference)[1], 0x2d8788, table.length);
  if (
    !(
      bytesEq(bslice(reference, pos, pos + table.length), table) &&
      bytesEq(table, bslice(image, pos, pos + table.length))
    )
  ) {
    throw new ValueError("Different product record contents or padding");
  }
  return sha256hex(table);
}

/** Count the entire record of either link, up to and including its checksum. */
export function toolchain_field(reference: Uint8Array, control: Uint8Array): Field {
  const header = u32(reference, 60);
  const markers = [reference, control].map((data) => rfind(data, b("Rich"), 0x80, header));
  if (markers.some((pos) => pos < 0x90 || std.mod(pos, 8) || pos + 8 > header)) {
    throw new ValueError("Invalid toolchain record");
  }
  return ["Toolchain record", 0x80, Math.max(...markers) + 8 - 0x80];
}

/** For the complete input set, require every non-metadata byte to match in place. */
export function packaging_delta(
  reference: Uint8Array,
  built: Uint8Array,
  require_toolchain = false,
): Map<string, number> {
  const [opt] = image_sections(reference);
  const security = opt + 96 + 4 * 8;
  const [start, length] = struct.unpack_from("<II", reference, security);
  if (start !== built.length || length !== 6120 || reference.length !== start + length) {
    throw new ValueError("Expected the original's single certificate tail and an unsigned build");
  }
  if (anyNonZero(bslice(built, security, security + 8))) {
    throw new ValueError("Unexpected certificate directory in the local file");
  }
  if (!bytesEq(bslice(reference, 0x100, 0x104), b("Rich")) || opt < 0x108 + 24) {
    throw new ValueError("Unexpected toolchain record in the reference");
  }
  const fields: Field[] = [...link_fields(reference), ["Certificate directory", security, 8]];
  if (!require_toolchain) fields.push(toolchain_field(reference, built));
  const changes = changed_fields(bslice(reference, 0, start), built, fields);
  changes.set("Certificate table", length);
  return changes;
}

type ToolKey = [number, string, number];

/** Read tool names via the project's decoder. Check every record with pefile. */
export function tool_records(oracle: Path, path: Path): PyDict<ToolKey, [number, number]> {
  const decoded: Buffer = subprocess.check_output([oracle.resolve(), "rich", path.resolve()], { timeout: 30 });
  // A bytes pattern: \s, \S and \d are ASCII only.
  const ws = "[ \\t\\n\\r\\f\\v]";
  const rows = std.findall(
    new RegExp(`^${ws}*0x([0-9a-f]{4})${ws}+([^ \\t\\n\\r\\f\\v]+)${ws}+([0-9]+)${ws}+([0-9]+)`, "m"),
    decoded.toString("latin1"),
  ) as string[][];
  const rich = new pe.PE(path.read_bytes(), true).parse_rich_header();
  const values: number[] = [...field(rich, "values")];
  const result = new PyDict<ToolKey, [number, number]>();
  const words: number[] = [];
  rows.forEach(([tool, name, build, count], i) => {
    const key: ToolKey = [std.int(tool, 16), name, std.int(build)];
    if (result.has(key)) throw new ValueError("Duplicate toolchain entry");
    result.set(key, [i + 1, std.int(count)]);
    words.push(std.int(tool, 16) * 65536 + std.int(build), std.int(count));
  });
  if (!words.length || !eq(words, values)) throw new ValueError("The two toolchain record decoders disagree");
  return result;
}

export function toolchain_report(oracle: Path, original: Path, local: Path): string[] {
  const [left, right] = [original, local].map((path) => tool_records(oracle, path));
  const rows = [
    "",
    "## Toolchain records",
    "",
    "The project decoder and pefile agree on the tool IDs, builds, order and counts. " +
      "The counts describe linker inputs, not a count of game functions. " +
      "The record layout and checksum affect the whole encoded block.",
    "",
    "| Product | Tool | Build | 1.14d order | 1.14d count | Local order | Local count |",
    "|---|---|---:|---:|---:|---:|---:|",
  ];
  for (const key of sorted(new PySet([...left.keys(), ...right.keys()]))) {
    const [product, name, build] = key;
    const [i, ref_count] = left.get(key) ?? [EN_DASH, 0];
    const [j, local_count] = right.get(key) ?? [EN_DASH, 0];
    rows.push(`| ${format(product, "#06x")} | ${name} | ${build} | ${i} | ${ref_count} | ${j} | ${local_count} |`);
  }
  return rows;
}

export function read_fixups(image: Uint8Array): Map<number, number> {
  const [opt, sections] = image_sections(image);
  const [directory, size] = struct.unpack_from("<2I", image, opt + 96 + 5 * 8);
  const start = file_position(sections, directory, size);
  const table = std.buf(image).subarray(start, start + size);
  const values = new Map<number, number>();
  let pos = 0;
  while (pos < size) {
    if (size - pos < 8) throw new ValueError("Truncated relocation block");
    const [page, length] = struct.unpack_from("<2I", table, pos);
    if (page & 4095 || length < 8 || length % 4 || pos + length > size) {
      throw new ValueError("Malformed relocation block");
    }
    for (const [entry] of struct.iter_unpack("<H", table.subarray(pos + 8, pos + length))) {
      const kind = entry >> 12;
      if (!kind) continue; // IMAGE_REL_BASED_ABSOLUTE pads the block.
      const rva = page + (entry & 4095);
      if (kind !== 3 || values.has(rva)) {
        throw new ValueError(`Unexpected or duplicate fixup at RVA ${format(rva, "08x")}`);
      }
      values.set(rva, u32(image, file_position(sections, rva, 4)));
    }
    pos += length;
  }
  return values;
}

export function verify_fixups(directory: Path, left: Uint8Array, right: Uint8Array, stats: any): void {
  const original = read_fixups(left);
  const linked = read_fixups(right);
  const common = [...original.keys()].filter((k) => linked.has(k));
  let changed = 0;
  for (const site of common) if (original.get(site) !== linked.get(site)) changed++;
  const counts: [string, number][] = [
    ["original_fixup_sites", original.size],
    ["linked_fixup_sites", linked.size],
    ["same_fixup_sites_and_values", common.length - changed],
    ["changed_values_at_shared_fixup_sites", changed],
    ["missing_fixup_sites", original.size - common.length],
    ["extra_fixup_sites", linked.size - common.length],
  ];
  if (counts.some(([key, k]) => !eq(field(stats, key), k))) throw new ValueError("Relocation summary disagrees");
  const differences: [number, number | null, number | null][] = [];
  for (const site of sorted(new Set([...original.keys(), ...linked.keys()]))) {
    const x = original.has(site) ? original.get(site)! : null;
    const y = linked.has(site) ? linked.get(site)! : null;
    if (x !== y) differences.push([site, x, y]);
  }
  const rows = std.csv_reader(directory.join("fixups.tsv").read_text("utf-8", "strict", ""), "\t");
  if (!rows.length) throw new std.PyError("StopIteration");
  const reported = rows.slice(1).map((row) => row.map((x) => (x ? std.int(x, 16) : null)));
  if (!eq(rows[0], ["rva", "original_value", "linked_value"]) || !eq(differences, reported)) {
    throw new ValueError("Reported fixup sites or contents disagree");
  }
  if (changed || differences.some(([rva]) => !(0x2b01b0 <= rva && rva <= 0x2b1344 - 4))) {
    throw new ValueError("Unexpected change in a relocated operand");
  }
  if (!eq(sorted(original.values()), sorted(linked.values()))) {
    throw new ValueError("Relocated targets or their multiplicities differ");
  }
  print(
    `${n(common.length)}/${n(original.size)} fixups at identical sites with identical contents, same target counts`,
  );
}

export function* game_ranges(audit: Path): Generator<[number, number]> {
  for (const row of std.DictReader(audit.read_text("utf-8-sig", "strict", ""), "\t")) {
    const start = std.int(row["start"]!, 16);
    const end = std.int(row["end"]!, 16);
    // The audit includes the CRT and IMPLODE.LIB. Two other
    // functions are direct import jumps (GetCurrentThreadId and
    // GetTickCount). The rest of the import jump run is absent.
    if ((0x681a48 <= start && start < 0x6b1344) || start === 0x401690 || start === 0x4112b0) continue;
    if (std.startswith(row["name"]!, ["_ehhandler$", "_unwindfunclet$"])) continue;
    if (row["status"] !== "MATCH") throw new ValueError(`Ordinary audit failed at ${format(start, "08x")}`);
    yield [start, end];
  }
}

export function digest(image: Uint8Array, ranges: Iterable<[number, number]>): [number, string] {
  const [base, pos, size] = text_section(image);
  let previous = base;
  let length = 0;
  const sha = hashlib.sha256();
  for (const [start, end] of ranges) {
    if (!(previous <= start && start < end && end <= base + size)) {
      throw new ValueError(`Invalid or overlapping range at ${format(start, "08x")}`);
    }
    const offset = pos + start - base;
    length += end - start;
    sha.update(bslice(image, offset, offset + end - start));
    previous = end;
  }
  return [length, sha.hexdigest()];
}

/** Recount the complete partition directly from the two local files. */
export function verify_regions(directory: Path, left: Uint8Array, right: Uint8Array, stats: any): void {
  let cursor = 0;
  const totals = new Map<string, number>();
  const longest = Math.max(left.length, right.length);
  for (const row of std.DictReader(directory.join("regions.tsv").read_text("utf-8", "strict", ""), "\t")) {
    const start = std.int(row["file_start"]!, 16);
    const end = std.int(row["file_end_exclusive"]!, 16);
    if (start !== cursor || !(start < end && end <= longest)) {
      throw new ValueError(`Invalid region partition at ${format(cursor, "#x")}`);
    }
    const x = bslice(left, start, end);
    const y = bslice(right, start, end);
    const common = Math.min(x.length, y.length);
    const changed = differing(x, y);
    const actual = [common - changed, changed, x.length - common, y.length - common];
    if (
      !eq(
        actual,
        ["same", "different", "missing", "extra"].map((key) => std.int(row[key]!)),
      )
    ) {
      throw new ValueError(`Stale byte counts at file position ${format(start, "#x")}`);
    }
    const name = row["region"]!;
    totals.set(name, (totals.get(name) ?? 0) + actual[1] + actual[2] + actual[3]);
    cursor = end;
  }
  if (cursor !== longest || !eq(totals, field(stats, "differing_bytes_by_reference_detail"))) {
    throw new ValueError("Incomplete or inconsistent byte partition");
  }
}

/** Check all reference ranges, including functions without a symbol. */
export function verify_carve(directory: Path, left: Uint8Array, right: Uint8Array, stats: any): void {
  const [base, pos] = text_section(left);
  const ranges: [number, number][] = [];
  let matches = 0;
  let equal = 0;
  for (const row of std.DictReader(directory.join("carve.tsv").read_text("utf-8", "strict", ""), "\t")) {
    const va = std.int(row["original_va"]!, 16);
    const off = std.int(row["file_offset"]!, 16);
    const length = std.int(row["length"]!);
    if (off !== va - base + pos) throw new ValueError(`Inconsistent file position for ${format(va, "08x")}`);
    ranges.push([va, va + length]);
    const delta = differing(bslice(left, off, off + length), bslice(right, off, off + length));
    if (delta !== std.int(row["different_at_file_offset"]!)) {
      throw new ValueError(`Code range at ${format(va, "08x")} has a different count`);
    }
    matches += delta ? 0 : 1;
    equal += length - delta;
  }
  const expected: [number, string] = [2765476, "a95b4efedcab99ef09188c7c6bef4169912b69d5e99ea3484a9a7b478cfb24da"];
  if (ranges.length !== 15919 || !eq(digest(left, ranges), expected)) {
    throw new ValueError("Reference code range set changed");
  }
  const totals = new Map<string, unknown>([
    ["count", ranges.length],
    ["exact_at_file_offset", matches],
    ["length", expected[0]],
    ["equal_file_offsets", equal],
    ["original_sha256", expected[1]],
    ["linked_sha256", digest(right, ranges)[1]],
  ]);
  if (!eq(field(stats, "reference_code_ranges"), totals)) throw new ValueError("Reference code range totals disagree");
  print(`${n(matches)}/${n(ranges.length)} original code ranges identical at physical offsets`);
}

/** Require a successful link of the specified archive and its entire code range. */
export function verify_archive(directory: Path, stats: any, library: any): void {
  const recorded = std.strip(directory.parent.join("archive.sha256").read_text("ascii"));
  if (recorded !== field(library, "sha256")) {
    throw new ValueError("The archive digest differs from the local link input");
  }
  for (const name of [".text", ".data", ".rsrc", ".reloc"]) {
    const entry = field(field(stats, "sections"), name);
    if (!eq(field(entry, "same_file_offset"), field(entry, "original_size"))) {
      throw new ValueError(`Archive build differs in ${name}`);
    }
  }
  if (
    !(
      eq(field(stats, "original_fixup_sites"), field(stats, "same_fixup_sites_and_values")) &&
      eq(field(stats, "same_fixup_sites_and_values"), field(stats, "linked_fixup_sites"))
    )
  ) {
    throw new ValueError("Archive build moved a relocation or changed its value");
  }
  const ranges = field(stats, "reference_code_ranges");
  if (!eq(field(ranges, "count"), field(ranges, "exact_at_file_offset"))) {
    throw new ValueError("Archive build failed the complete code census");
  }
}

/**
 * Read the two local files with LIEF and check the signed reference digest.
 *
 * Restricted to the verified 1.14d layout with all raw sections contiguous
 * and only a certificate following the last one. Neither image is modified.
 */
export function signature_check(directory: Path, stats: any, original: Path): [number, string[]] {
  const left = original.read_bytes();
  const right = directory.join("Game.exe").read_bytes();
  if (sha256hex(left) !== GOLD || sha256hex(right) !== field(stats, "linked_sha256")) {
    throw new ValueError("Files changed since the byte check");
  }
  const retail: any = lief.PE.parse(left);
  const local: any = lief.PE.parse(right);
  if (!retail || !local || !retail.has_signatures || local.has_signatures) {
    throw new ValueError("Expected the signed reference and an unsigned local build");
  }
  for (const image of [retail, local]) {
    if (image.compute_checksum() !== image.optional_header.checksum) throw new ValueError("Incorrect PE checksum");
    let end = image.optional_header.sizeof_headers;
    for (const section of image.sections) {
      if (section.pointerto_raw_data !== end) throw new ValueError("Unexpected gap in the physical section layout");
      end += section.sizeof_raw_data;
    }
    if (end !== right.length) throw new ValueError("Unexpected data after the final section");
  }
  const flags = lief.PE.Signature;
  if (retail.verify_signature(flags.VERIFICATION_CHECKS.HASH_ONLY) !== flags.VERIFICATION_FLAGS.OK) {
    throw new ValueError("The original signature's recorded image digest failed");
  }
  const details = field(stats, "differing_bytes_by_reference_detail");
  if (!eq(field(details, "Certificate table"), left.length - right.length) || field(stats, "extra_tail")) {
    throw new ValueError("Unexpected certificate extent");
  }
  const remaining =
    field(stats, "different_in_common_prefix") - field(details, "Certificate directory") - field(details, "CheckSum");
  const hashes = [retail, local].map((image) => std.buf(image.authentihash_sha256).toString("hex"));
  if ((hashes[0] === hashes[1]) !== (remaining === 0)) {
    throw new ValueError("Authenticode hashes disagree with the content comparison");
  }
  print(`Verified the recorded reference digest. ${n(remaining)} differing bytes in covered content`);
  return [remaining, hashes];
}

/** Isolate the library change, allowing LINK to generate fresh build metadata. */
export function compare_control(directory: Path, control: Path): Map<string, number> {
  const after = directory.join("Game.exe").read_bytes();
  const before = at_reference_headers(after, control.join("Game.exe").read_bytes());
  if (before.length !== after.length) {
    throw new ValueError("Compression control and archive link have different lengths");
  }
  // The archive's report describes its own record, which can be shorter
  // than the control's. Measure both, as in the whole-file comparison.
  const [, start, size] = toolchain_field(after, before);
  const fields: Field[] = [["Rich header", start, size]];
  const allowed = new Set(["PKWARE", "Relocations", "TimeDateStamp", "PDB identity", "CheckSum"]);
  for (const row of std.DictReader(directory.join("regions.tsv").read_text("utf-8", "strict", ""), "\t")) {
    const name = row["region"]!;
    if (allowed.has(name)) {
      const lo = std.int(row["file_start"]!, 16);
      const hi = std.int(row["file_end_exclusive"]!, 16);
      fields.push([name, lo, hi - lo]);
    }
  }
  const result = new Map<string, number>([...allowed, "Rich header"].map((k) => [k, 0]));
  for (const [k, v] of changed_fields(before, after, fields)) result.set(k, v);
  return result;
}

export function build_root(directory: Path): Path {
  let root = directory.parent;
  for (const name of ["historical", "with-archive"]) {
    if (root.name === name) root = root.parent;
  }
  return root;
}

/** Isolate the new SDK and grouping inputs from the archive link. */
export function check_historical_input(directory: Path, reference: Uint8Array, built: Uint8Array): Map<string, number> {
  const base = build_root(directory).join("with-archive/packaged");
  const control = base.join("Game.exe").read_bytes();
  const before = at_reference_headers(reference, control);
  const manifest = std.loadsMap(directory.parent.join("inputs.json").read_text("utf-8"));
  if (
    field(manifest, "baseline_sha256") !== sha256hex(control) ||
    field(manifest, "linked_sha256") !== sha256hex(built)
  ) {
    throw new ValueError("The historical build inventory belongs to different files");
  }
  if (
    !bytesEq(bslice(built, 0, 0x120), bslice(reference, 0, 0x120)) ||
    !bytesEq(bslice(built, 0x100, 0x104), b("Rich"))
  ) {
    throw new ValueError("Historical link changed the DOS stub or toolchain record");
  }
  const fields: Field[] = [...link_fields(reference), toolchain_field(reference, before)];
  const changes = changed_fields(before, built, fields);
  packaging_delta(reference, built, true);
  return changes;
}

type ResKey = [number, number, number];

/** Parse numeric Win32 .res records before CVTRES, including the required null header. */
export function compiled_resources(raw: Uint8Array): PyDict<ResKey, Bytes> {
  const records = new PyDict<ResKey, Bytes>();
  let pos = 0;
  while (pos < raw.length) {
    if (raw.length - pos < 32) throw new ValueError("Truncated resource header");
    const [size, header, a, kind, bb, name, , , lang] = struct.unpack_from("<IIHHHHIHHII", raw, pos);
    const stop = pos + header + size;
    if (a !== 65535 || bb !== 65535 || header !== 32 || stop + std.mod(-size, 4) > raw.length) {
      throw new ValueError("Invalid Win32 resource record");
    }
    const key: ResKey = [kind, name, lang];
    if (records.has(key) || (!pos && (!eq(key, [0, 0, 0]) || size))) {
      throw new ValueError("Duplicate resource or missing null header");
    }
    records.set(key, bslice(raw, pos + 32, stop));
    pos = stop + std.mod(-size, 4);
  }
  const nul: Bytes | null = records.has([0, 0, 0]) ? records.pop([0, 0, 0]) : null;
  if (nul === null || nul.length !== 0) throw new ValueError("Missing null resource");
  return records;
}

/** Corroborate the optional RC and export inputs with both PE images. */
export function check_interface(root: Path, earlier: any, reference: Uint8Array, local: Uint8Array): any {
  const hashes = std.loadsMap(root.join("interface.json").read_text("ascii"));
  if (field(hashes, "patch") !== release_data.PATCH_SHA256 || field(hashes, "member") !== release_data.IMAGE_SHA256) {
    throw new ValueError("The recorded input must be the known earlier release");
  }
  for (const name of ["Game.res", "Game.def"]) {
    if (field(hashes, name) !== sha256hex(root.join(name).read_bytes())) {
      throw new ValueError(`Changed interface input ${name}`);
    }
  }
  const [version, commit] = release_interface.build_id(ROOT.parents[1]);
  if (field(hashes, "version") !== [...version].map(std.str).join(".") || field(hashes, "build") !== commit) {
    throw new ValueError("The recorded version disagrees with this checkout");
  }
  const a = compare.read_pe(reference);
  const bImage = compare.read_pe(local);
  const rc = compiled_resources(root.join("Game.res").read_bytes());
  const resourceDict = (image: any) => new PyDict<ResKey, Bytes>(compare.resources(image) as any);
  if (rc.size !== 11 || !(eq(resourceDict(a), rc) && eq(rc, resourceDict(bImage)))) {
    throw new ValueError("RC output differs from the PE resources");
  }
  const old = resourceDict(earlier);
  const changedKeys = new PySet(
    [...rc.entries()].filter(([key, value]) => !eq(old.at(key), value)).map(([key]) => key),
  );
  if (!eq(new PySet(rc.keys()), new PySet(old.keys())) || !eq(changedKeys, new PySet([[16, 1, 1033]]))) {
    throw new ValueError("Expected exactly one new version resource");
  }
  const exports: any = compare.exports(bImage);
  if (exports.size !== 24 || !eq(compare.exports(a), exports)) {
    throw new ValueError("Different exports or export addresses");
  }
  // The 1.14c names and the single callback documented in SErr.h.
  const names = [...(compare.exports(earlier) as any).keys()].map((k: any) => k[0]);
  const callback = b("?SErrSetBlizzardErrorFunction@@YIXP6IXPBD0QAPBDII_N@Z@Z");
  if (!eq(new PySet([...exports.keys()].map((k: any) => k[0])), new PySet([...names, callback]))) {
    throw new ValueError("Expected the earlier exports and the Storm error callback");
  }
  const module = ROOT.parents[1].join(String(release_interface.SOURCE), "Game.def");
  if (!bytesEq(root.join("Game.def").read_bytes(), module.read_bytes())) {
    throw new ValueError("Different module definition");
  }
  print("Verified 11 compiled resources and 24 exports from the earlier release and project");
  return hashes;
}

export class ReleaseChecks {
  products: string;
  patch: string;
  member: string;
  remaining: Map<string, number> | null;
  tools: string[];
  interface: any;
  constructor(
    products: string,
    patch: string,
    member: string,
    remaining: Map<string, number> | null,
    tools: string[],
    iface: any,
  ) {
    this.products = products;
    this.patch = patch;
    this.member = member;
    this.remaining = remaining;
    this.tools = tools;
    this.interface = iface;
    Object.freeze(this);
  }
}

/** Keep measured numbers beside the files and out of the source tree. */
export function write_summary(
  directory: Path,
  stats: any,
  original: Path,
  repeat: [any, Map<string, number>] | null = null,
  library: any = null,
  signature: [number, string[]] | null = null,
  control: [any, Map<string, number>] | null = null,
  release: ReleaseChecks | null = null,
): void {
  const game = field(stats, "game");
  const carve = field(stats, "reference_code_ranges");
  const text = field(field(stats, "sections"), ".text");
  const size = field(stats, "original_bytes");
  const exact = field(stats, "equal_file_offsets");
  const total = field(stats, "different_in_common_prefix") + field(stats, "missing_tail") + field(stats, "extra_tail");
  const off = field(text, "original_offset");
  const end = field(text, "original_offset") + field(text, "original_size");
  const text_sha = sha256hex(bslice(original.read_bytes(), off, end));
  const linked_text_sha = sha256hex(bslice(directory.join("Game.exe").read_bytes(), off, end));
  const result = field(stats, "identical") ? "identical" : "different";
  const iface = release ? release.interface : null;
  const source = iface
    ? "The project's resource script and export list compile with the earlier update's icons. "
    : "The resource and export inputs are documented separately in the build instructions. ";
  let scope = "This is an unsigned, reference-guided layout experiment. " + source;
  if (field(stats, "linked_certificate_bytes")) {
    scope = "This image contains release signing data. ";
    if (directory.name === "archival" && field(stats, "identical")) {
      const info = std.loadsMap(directory.join("provenance.json").read_text("utf-8"));
      if (
        field(field(info, "archival_comparison"), "sha256") !== GOLD ||
        field(field(info, "unsigned_build"), "identical")
      ) {
        throw new ValueError("Inconsistent release provenance");
      }
      scope =
        "This is an [archival reconstruction](README.md) with the original link time, " +
        "debug identity and publisher record. The [fresh local build]" +
        "(../historical/packaged/verification.md) is unsigned and differs from this file. ";
    }
  }
  const rows: string[] = [
    "# VC8 x86 file comparison with 1.14d",
    "",
    `**The files are ${result}.** ${n(exact)} of ${n(size)} original file offsets agree ` +
      `(${pct(exact, size)}%). The linked file is ${n(field(stats, "linked_bytes"))} bytes long.`,
    "",
    `There are ${n(field(stats, "different_in_common_prefix"))} changed bytes in the overlapping files, ` +
      `${n(field(stats, "missing_tail"))} missing bytes and ${n(field(stats, "extra_tail"))} extra bytes.`,
    "",
    "| Independently checked | Exact | Total |",
    "|---|---:|---:|",
    "| Game functions at the same address and file offset | " +
      `${n(field(game, "same_address_and_bytes"))} | ${n(field(game, "count"))} |`,
    "| Literal bytes in those functions | " +
      `${n(field(game, "equal_bytes_at_original_addresses"))} | ${n(field(game, "length"))} |`,
    "| Entire `.text` section including alignment and library code | " +
      `${n(field(text, "same_file_offset"))} | ${n(field(text, "original_size"))} |`,
    "| All original code ranges at the same file offset | " +
      `${n(field(carve, "exact_at_file_offset"))} | ${n(field(carve, "count"))} |`,
    "| HIGHLOW operands at the same site with the same value | " +
      `${n(field(stats, "same_fixup_sites_and_values"))} | ${n(field(stats, "original_fixup_sites"))} |`,
    "",
    "The wider code census includes compiler support, the runtime and the prebuilt library. " +
      "Every file byte outside those ranges still counts. The relocation check includes the " +
      "actual stored addresses, with no normalization.",
    "",
    eq(field(text, "same_file_offset"), field(text, "original_size"))
      ? "Every byte of `.text` matches at its original file position, including all library code and padding."
      : "All bytes in `.text` outside the PKWARE library match at their original file positions.",
    "This includes the hand-written x86 comparison routine at `00517a36` between two audited functions.",
    "",
    "## Differences by location",
    "",
    "| Reference region | Changed, missing or extra bytes |",
    "|---|---:|",
  ];
  const details = field(stats, "differing_bytes_by_reference_detail");
  for (const [label, count] of sorted(items(details), (x) => -x[1])) {
    if (count) rows.push(`| ${label} | ${n(count)} |`);
  }
  rows.push(
    `| **Total** | **${n(total)}** |`,
    "",
    scope + "No game process was started. These checks establish byte equality only in the reported ranges.",
    "",
    "## SHA-256",
    "",
    `* Reference file \`${field(stats, "original_sha256")}\``,
    `* Local file \`${field(stats, "linked_sha256")}\``,
    `* Concatenated game function bytes in both files \`${GAME}\``,
    `* Reference \`.text\` \`${text_sha}\``,
    `* Local \`.text\` \`${linked_text_sha}\``,
    "",
    `[Detailed report](comparison.json) ${MIDDLE_DOT} [All file regions](regions.tsv) ${MIDDLE_DOT} ` +
      `[Game functions](functions.tsv) ${MIDDLE_DOT} [All code ranges](carve.tsv) ${MIDDLE_DOT} ` +
      "[Relocation changes](fixups.tsv)",
  );
  if (directory.parent.name === "historical") {
    const changes = check_historical_input(directory, original.read_bytes(), directory.join("Game.exe").read_bytes());
    rows.push(
      "",
      "## Historical linker inputs",
      "",
      "VC8 LINK produced the same 14 records in the same order, including their counts " +
        "and the encoded checksum. The full DOS stub agrees byte for byte. " +
        "The [input inventory](../inputs.json) accounts for a change of " +
        `${changes.get("Toolchain record") ?? 0} bytes in the record relative to the ordinary archive ` +
        "control. No other bytes changed outside the timestamps, checksum and PDB GUID.",
      "",
      "This build uses a reference-guided layout, regrouped COFF sections, historical import " +
        "libraries and 87 upstream C functions in nine zlib units. One grouping reproduces the " +
        "observed counts. The counts alone cannot identify the original source layout.",
    );
  }
  if (iface !== null && iface !== undefined) {
    rows.push(
      "",
      "## Compiled resources and public interface",
      "",
      "The resource compiler produced the same 11 payloads as the installed 1.14d file. " +
        "Six icons in three icon groups came from the 1.14c update. The version record, " +
        "manifest and export list are Source/Game files. The version record names file " +
        `version ${field(iface, "version")} and build ID ${field(iface, "build")} from this ` +
        "checkout. All 24 exports agree in name, ordinal and address: the 23 previous " +
        "public names and one additional Storm export.",
      "",
      `* Resource compiler SHA-256 ${field(iface, "rc.exe")}`,
      `* Compiled resource file SHA-256 ${field(iface, "Game.res")}`,
      `* Module definition SHA-256 ${field(iface, "Game.def")}`,
    );
  }
  if (signature !== null) {
    const [differ, hashes] = signature;
    rows.push(
      "",
      "## Signed content",
      "",
      "LIEF verified the digest stored in the reference signature and both PE checksums. " +
        "This digest check makes no trust decision about the signer. The local build is unsigned.",
      "",
      "The [Authenticode-covered content](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format" +
        "#process-for-generating-the-authenticode-pe-image-hash) " +
        `differs in **${n(differ)} bytes**. This separate diagnostic leaves the strict comparison unchanged.`,
      "",
      `* Reference Authenticode SHA-256 \`${hashes[0]}\``,
      `* Local Authenticode SHA-256 \`${hashes[1]}\``,
    );
  }
  if (library !== null) {
    rows.push(
      "",
      "## Win32 compression library",
      "",
      `The link used \`IMPLODE.LIB\` with SHA-256 \`${field(library, "sha256")}\`.`,
      "The separate COFF check resolved the archive's original calls and address references. " +
        "It also compared each member's initialized data with the installed reference. " +
        `The executable uses the project${APOSTROPHE}s 15 compiled lookup tables.`,
      "",
      "| Member | COFF time (UTC) | Functions | Code bytes | Data bytes | Calls | Addresses |",
      "|---|---|---:|---:|---:|---:|---:|",
    );
    for (const [name, entry] of sorted(items(field(library, "members")))) {
      const stamp = String(field(entry, "timestamp")).slice(0, 19).replace("T", " ");
      rows.push(
        `| \`${name}\` | ${stamp} | ${field(entry, "functions")} | ` +
          `${n(field(entry, "code"))} | ${n(field(entry, "data"))} | ${field(entry, "calls")} | ` +
          `${field(entry, "pointers")} |`,
      );
    }
    rows.push(
      "",
      "All 4,397 instruction bytes and all 103 alignment bytes in the linked library span agree. " +
        "The full `.data`, `.rsrc` and `.reloc` sections also agree.",
    );
  }
  if (control !== null) {
    const [other, changes] = control;
    const before = field(other, "equal_file_offsets");
    rows.push(
      "",
      "## C++ compression control",
      "",
      `The control with the same layout and C++ compression code matches ${n(before)} of ` +
        `${n(size)} file positions (${pct(before, size)}%). Replacing the 16 routines ` +
        `resolved ${n(field(changes, "PKWARE"))} differing code and padding bytes and ` +
        `${n(field(changes, "Relocations"))} relocation bytes. All other changes between those ` +
        "two local files are confined to the linker record, timestamps, PDB identity and checksum.",
      "",
      `* C++ control file \`${field(other, "linked_sha256")}\``,
    );
  }
  if (release !== null) {
    const delta = release.remaining;
    rows.push(
      "",
      "## Embedded module and product records",
      "",
      "The complete 4,786-byte module block at 006d74b0 is compiled from the array in " +
        "`Source/D2Client/Warden/WardenClient.cpp`. No data byte comes from another release. " +
        "The [Blizzard 1.14c update](http://ftp.blizzard.com/pub/diablo2exp/patches/PC/LODPatch_114c.exe) " +
        "supplies only the icons, the manifest and the export names.",
      "",
      `* 1.14c patch SHA-256 \`${release.patch}\``,
      `* Earlier executable SHA-256 \`${release.member}\``,
      "",
      "The two product records and unused slots are compiled from the table in the same file. The verifier " +
        "reconstructed all 1,412 bytes from the D2DV and D2XP tags and field offsets. " +
        `Their combined SHA-256 is \`${release.products}\`.`,
    );
    if (delta !== null) {
      rows.push(
        "",
        "## Independent check of the remaining differences",
        "",
        "A direct file comparison rejected any change outside the following fields. " +
          "The PDB age and path agree. Every byte in the rest of the file agrees, including " +
          "the gaps between sections and all data outside the debug records.",
        "",
        "| Field | Differing or missing bytes |",
        "|---|---:|",
        ...[...delta.entries()].map(([label, value]) => `| ${label} | ${n(value)} |`),
        `| **Total** | **${n(std.sum(delta.values()))}** |`,
      );
    }
    rows.push(...release.tools);
  }
  if (repeat !== null) {
    const [other, changed] = repeat;
    const count = std.sum(changed.values());
    const breakdown = [...changed.entries()].map(([name, k]) => `${name} (${k})`).join(", ") || "none";
    rows.push(
      "",
      "## Second build",
      "",
      "Both builds passed the same game checks. Comparing the two local files directly " +
        `found ${count} changed bytes across ${n(field(stats, "linked_bytes"))} positions. ` +
        `The changed fields were ${breakdown}. ` +
        "Every byte in `.text`, including the compression library, was stable. " +
        "Each comparison against 1.14d still counts all file differences.",
      "",
      `* Second local file \`${field(other, "linked_sha256")}\``,
      `* Original file offsets equal in that build ${n(field(other, "equal_file_offsets"))} of ${n(size)}`,
    );
  }
  const compression = directory.join("compression.json");
  if (compression.exists()) {
    const report = std.loadsMap(compression.read_text("utf-8"));
    if (["original_sha256", "linked_sha256"].some((k) => !eq(field(report, k), field(stats, k)))) {
      throw new ValueError("Compression tests belong to different files");
    }
    rows.push(
      "",
      "## Separate behavior check",
      "",
      "The [isolated x86 comparison](compression.json) of these two files passed " +
        `${n(field(report, "round_trips"))} compression and decompression round trips and ` +
        `${n(field(report, "header_checks"))} header cases. Outputs, statuses, input consumption, ` +
        `${n(field(report, "callback_events"))} callback events and ${n(field(report, "work_bytes"))} bytes ` +
        "of final work buffers agreed. The stream log also matched both VC8 console controls. " +
        `A separate exhaustive scan agreed with ${field(report, "dictionary_searches")} dictionary searches.`,
      "",
      "These synthetic cases cover the PKWARE routines. They do not establish byte identity or test gameplay.",
    );
  }
  const operands = directory.join("operands.json");
  if (operands.exists()) {
    const report = std.loadsMap(operands.read_text("utf-8"));
    if (["original_sha256", "linked_sha256"].some((k) => !eq(field(report, k), field(stats, k)))) {
      throw new ValueError("Operand tests belong to different files");
    }
    const root = build_root(directory);
    const native_dir = "../".repeat(directory.relative_to(root).parts.length) + "native";
    const native = directory.join(native_dir, "Game.exe").read_bytes();
    if (sha256hex(native) !== field(report, "native_sha256")) {
      throw new ValueError("Operand tests belong to a different native link");
    }
    const ref = original.read_bytes();
    const equal = Math.min(ref.length, native.length) - differing(ref, native);
    rows.push(
      "",
      "## Ordinary link",
      "",
      `The [module-order control](${native_dir}/comparison.json) matches ${n(equal)} of ` +
        `${n(size)} original file positions (${pct(equal, size)}%). A function moved ` +
        "by the linker can have the same instructions and lose every matching offset. " +
        "The whole-file result at the top uses the experimental layout and packaging steps.",
      "",
      "## Selection and cursor checks",
      "",
      "The [isolated branch tests](operands.json) used synthetic inputs and the actual " +
        "global addresses from each image. These tests do not show how often the inputs " +
        "occur during play.",
      "",
      "| Branch | Cases | Native differences | Packaged differences |",
      "|---|---:|---:|---:|",
    );
    for (const name of ["selection", "cursor"]) {
      const block = field(report, name);
      rows.push(
        `| ${name[0].toUpperCase() + name.slice(1)} | ${field(block, "cases")} | ` +
          `${field(block, "native_differences")} | ${field(block, "packaged_differences")} |`,
      );
    }
    if (has(report, "installed")) {
      const real = field(report, "installed");
      rows.push(
        "",
        "## Installed monster tables",
        "",
        `The original and packaged routines each reproduced all ${n(field(real, "sectors"))} compressed ` +
          `sectors (${n(field(real, "compressed"))} bytes) of the four MonStats and MonStats2 files ` +
          `in the local patch. The decoded tables contain ${n(field(real, "expanded"))} bytes. ` +
          "The selection fields in the text and binary records agreed.",
        "",
        "Starting from the two initial values of 19, the selection branch was tested with " +
          `${n(field(real, "cases"))} installed monster records. The packaged branch differed on ` +
          `${n(field(real, "packaged_differences"))} records. The ordinary link differed on ` +
          `${n(field(real, "native_difference_ids").length)}, including ` +
          `${n(field(real, "enabled_differences"))} marked enabled. ` +
          "This test enters the branch directly. It does not determine whether a player can " +
          "select a given monster.",
        "",
        `* Local patch SHA-256 \`${field(real, "patch_sha256")}\``,
      );
    }
  }
  directory.join("verification.md").write_text(rows.join("\n") + "\n", "utf-8");
}

export function verify(directory: Path, original: Path, audit: Path): any {
  const left = original.read_bytes();
  const linked = directory.join("Game.exe").read_bytes();
  const right = at_reference_headers(left, linked);
  if (sha256hex(left) !== GOLD) throw new ValueError("Incorrect 1.14d reference");
  if (!eq(text_section(left), text_section(right))) throw new ValueError("Different .text positions or sizes");
  const ranges = sorted(game_ranges(audit));
  if (ranges.length !== 14887 || !eq(digest(left, ranges), [2612819, GAME])) {
    throw new ValueError("Reference game function set changed");
  }
  if (!eq(digest(right, ranges), [2612819, GAME])) throw new ValueError("Different game function bytes");
  const mapped = std
    .DictReader(directory.join("functions.tsv").read_text("utf-8"), "\t")
    .filter((row) => row["original_va"] === row["linked_va"] && std.int(row["different_at_original_va"]!) === 0)
    .map((row) => [std.int(row["original_va"]!, 16), std.int(row["original_va"]!, 16) + std.int(row["length"]!)]);
  if (!eq(mapped, ranges)) throw new ValueError("Map-based ranges or reported addresses differ from the audit");

  const diff = differing(left, right);
  const stats = std.loadsMap(directory.join("comparison.json").read_text("utf-8"));
  const missing_tail = Math.max(0, left.length - right.length);
  const extra_tail = Math.max(0, right.length - left.length);
  const checks: [string, unknown][] = [
    ["original_sha256", GOLD],
    ["linked_sha256", sha256hex(linked)],
    ["original_bytes", left.length],
    ["linked_bytes", right.length],
    ["equal_file_offsets", Math.min(left.length, right.length) - diff],
    ["different_in_common_prefix", diff],
    ["missing_tail", missing_tail],
    ["extra_tail", extra_tail],
    ["identical", bytesEq(left, linked)],
  ];
  for (const [key, value] of checks) {
    if (!eq(field(stats, key), value)) throw new ValueError(`Reported ${key} is stale or incorrect`);
  }
  const regionValues = items(field(stats, "differing_bytes_by_reference_region")).map((e) => e[1]);
  if (std.sum(regionValues) !== diff + Math.abs(left.length - right.length)) {
    throw new ValueError("File difference categories do not balance");
  }
  verify_sections(left, right, stats);
  verify_regions(directory, left, right, stats);
  verify_carve(directory, left, right, stats);
  verify_fixups(directory, left, right, stats);
  const expected_game: [string, unknown][] = [
    ["count", ranges.length],
    ["same_address_and_bytes", ranges.length],
    ["same_address", ranges.length],
    ["same_file_positions", ranges.length],
    ["unlocated", 0],
    ["length", 2612819],
    ["equal_bytes_at_original_addresses", 2612819],
    ["original_sha256", GAME],
    ["linked_sha256", GAME],
    ["identical", true],
  ];
  const game = field(stats, "game");
  if (expected_game.some(([key, k]) => !eq(field(game, key), k))) throw new ValueError("Game range summary disagrees");
  if (directory.parent.name === "historical") {
    const changes = check_historical_input(directory, left, right);
    print("Verified the exact linker record and its separate control", changes);
  }
  print(`${directory.name}  ${n(ranges.length)} functions  ${n(2612819)} game bytes  SHA-256 ${GAME}`);
  print(`${n(diff)} differing common bytes, ${n(missing_tail)} missing, ${n(extra_tail)} extra`);
  print(`Entire file identical: ${repr(bytesEq(left, right))}`);
  return stats;
}

function main(): void {
  const parser = new ArgumentParser(
    "Independently check the physical game ranges with Node's standard library.\n\n" +
      "Use the ordinary object audit, not funcmap, the link map's symbol selection,\n" +
      "or pefile. Also cross-check the whole-file totals, including unmatched tails.",
  );
  parser.add_argument("directory", { type: Path });
  parser.add_argument("--original", { type: Path, default: ROOT.join("reference/Game.exe") });
  parser.add_argument("--audit", { type: Path, default: ROOT.join("evidence/audit.tsv") });
  parser.add_argument("--authenticode", {
    action: "store_true",
    help: "Check the signed content with LIEF, read-only",
  });
  parser.add_argument("--library", { type: Path, help: "Verify the local IMPLODE.LIB and require all code bytes" });
  parser.add_argument("--summary", { action: "store_true", help: "Write verification.md next to the checked files" });
  parser.add_argument("--repeat", { type: Path, help: "Independently verify and compare a second build directory" });
  parser.add_argument("--control", { type: Path, help: "Compare the archive link with the C++ packaged directory" });
  parser.add_argument("--interface-patch", {
    type: Path,
    help: "Verified original Blizzard 1.14c update: check the resources, exports and every remaining byte",
  });
  parser.add_argument("--oracle", {
    type: Path,
    default: getenv("VC8_ORACLE") ?? ROOT.join("zig/zig-out/bin/oracle-zig.exe"),
  });
  const options = parser.parse_args();
  if (options.control && !options.library) parser.error("--control requires --library");
  const result = verify(options.directory, options.original, options.audit);
  const signature = options.authenticode ? signature_check(options.directory, result, options.original) : null;
  let library: any = null;
  if (options.library) {
    library = inspect_library(options.library, options.original);
    verify_archive(options.directory, result, library);
    print("Archive members, full code, writable data, resources and relocations verified");
  }
  let repeat: [any, Map<string, number>] | null = null;
  if (options.repeat) {
    const [first, second] = [options.directory, options.repeat].map((root: Path) => root.join("Game.exe"));
    if (first.samefile(second)) parser.error("Use a separate executable for --repeat");
    const other = verify(options.repeat, options.original, options.audit);
    if (options.authenticode) signature_check(options.repeat, other, options.original);
    if (library !== null) verify_archive(options.repeat, other, library);
    const changes = repeat_changes(options.original.read_bytes(), first.read_bytes(), second.read_bytes());
    print(`Repeat builds differ in ${std.sum(changes.values())} bytes`, changes);
    repeat = [other, changes];
  }
  let control: [any, Map<string, number>] | null = null;
  if (options.control) {
    if (options.control.join("Game.exe").samefile(options.directory.join("Game.exe"))) {
      parser.error("Use the separate C++ package for --control");
    }
    const baseline = verify(options.control, options.original, options.audit);
    const delta = compare_control(options.directory, options.control);
    print("Verified C++ control differences", delta);
    control = [baseline, delta];
  }
  let release: ReleaseChecks | null = null;
  if (options.interface_patch) {
    const earlier = release_data.read_release(options.interface_patch, options.oracle, options.directory);
    const reference = options.original.read_bytes();
    const local = options.directory.join("Game.exe").read_bytes();
    const products = product_records(reference, local);
    print("Verified separate product table");
    let delta: Map<string, number> | null = null;
    if (library !== null) {
      delta = packaging_delta(reference, local, options.directory.parent.name === "historical");
      if (std.sum(delta.values()) !== field(result, "original_bytes") - field(result, "equal_file_offsets")) {
        throw new ValueError("Unexpected whole-file difference total");
      }
      print("All remaining differences accounted for", delta);
    }
    const records = toolchain_report(options.oracle, options.original, options.directory.join("Game.exe"));
    const root = build_root(options.directory);
    let iface: any = null;
    if (root.join("interface.json").is_file()) iface = check_interface(root, earlier, reference, local);
    release = new ReleaseChecks(products, release_data.PATCH_SHA256, release_data.IMAGE_SHA256, delta, records, iface);
  }
  if (options.summary) {
    write_summary(options.directory, result, options.original, repeat, library, signature, control, release);
  }
}

runMain(import.meta.url, main);
