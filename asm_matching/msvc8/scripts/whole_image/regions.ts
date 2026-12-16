// Account for residuals at physical offsets in the verified 1.14d file.
//
// The names say which reference ranges contain each difference. An intermediate
// link's product record can extend into the reference's zero padding. The report
// includes the gaps between named ranges and both file tails.

import {
  Counter,
  CsvWriter,
  type Path,
  ValueError,
  at,
  b,
  bslice,
  bytesEq,
  format,
  int,
  repr,
  sorted,
  struct,
} from "./std.ts";

export const OUTSIDE = "Outside named ranges";
export const EXTRA = "Extra linked tail";
export const DCL = "PKWARE";
export const INIT_SIZE = "SizeOfInitializedData";
export const RESOURCES = "Resources";
export const LINKED_RESOURCE_SIZE = 6552;
export const PACKAGED_RESOURCE_SIZE = 6536;

export type Region = [number, number, string, string];

/** dict[key] on a plain object or a Map. */
function field(d: any, key: string): any {
  if (d instanceof Map) return at(d, key);
  return d[key];
}

function one<T>(items: T[]): T {
  if (items.length !== 1) {
    throw new ValueError(
      items.length ? "too many values to unpack (expected 1)" : "not enough values to unpack (expected 1, got 0)",
    );
  }
  return items[0];
}

/** The two PE fields that reflect the resource writer's packing. */
export function resource_sizes(pe: any): [number, number, string][] {
  const section = one((pe.sections as any[]).filter((s) => trimName(s.Name).equals(b(".rsrc"))));
  const directory = pe.OPTIONAL_HEADER.DATA_DIRECTORY[2];
  return [
    [directory.get_field_absolute_offset("Size"), directory.Size, "Resource directory size"],
    [section.get_field_absolute_offset("Misc_VirtualSize"), section.Misc_VirtualSize, "Virtual size"],
  ];
}

function trimName(name: Uint8Array): Buffer {
  let e = name.length;
  while (e > 0 && name[e - 1] === 0) e--;
  return Buffer.from(name.subarray(0, e));
}

/** Include the end marker and XOR checksum, leaving LINK's padding out. */
export function toolchain_extent(pe: any, data: Uint8Array): [number, number] {
  const rich = pe.parse_rich_header();
  const header = pe.DOS_HEADER.e_lfanew;
  const raw_data: Buffer = field(rich, "raw_data");
  const start = Buffer.from(data.buffer, data.byteOffset, data.length).subarray(0, header).indexOf(raw_data);
  if (start < 0) throw new ValueError("subsection not found");
  const end = start + raw_data.length + 8;
  if (end > header || !bytesEq(bslice(data, end - 8, end), Buffer.concat([b("Rich"), field(rich, "key")]))) {
    throw new ValueError("Unexpected end of the toolchain record");
  }
  return [start, end];
}

export function* toolchain_regions(original: any, ref: Uint8Array, built: any, raw: Uint8Array): Generator<Region> {
  const [start, end] = toolchain_extent(original, ref);
  const [linked_start, linked_end] = toolchain_extent(built, raw);
  if (linked_start !== start) throw new ValueError("Different DOS stub lengths");
  yield [start, end, "Rich header", ""];
  if (linked_end > end) yield [end, linked_end, "Rich header", "Linked record in reference padding"];
}

/** Yield (file start, exclusive end, group, detail) for disjoint ranges. */
export function* regions(
  original: any,
  ref: Uint8Array,
  built: any,
  raw: Uint8Array,
  audit: Iterable<any>,
  prebuilt: Iterable<any>,
): Generator<Region> {
  const header = original.OPTIONAL_HEADER;
  yield* toolchain_regions(original, ref, built, raw);
  for (const [fld, name, size] of [
    [original.FILE_HEADER, "TimeDateStamp", 4],
    [header, INIT_SIZE, 4],
    [header, "CheckSum", 4],
  ] as [any, string, number][]) {
    const off = fld.get_field_absolute_offset(name);
    yield [off, off + size, name, "PE header"];
  }
  const security = header.DATA_DIRECTORY[4];
  let off = security.get_file_offset();
  yield [off, off + 8, "Certificate directory", ""];
  yield [security.VirtualAddress, security.VirtualAddress + security.Size, "Certificate table", ""];

  const offset = (va: number): number => original.get_offset_from_rva(va - header.ImageBase);

  yield [offset(0x517a36), offset(0x517abb), "D2MemCompareBytes", ""];
  // The census ends are exclusive. Count each original tail separately,
  // including the one byte before the first import thunk.
  const lengths = new Map<number, number>();
  for (const row of audit) lengths.set(int(row["start"], 16), int(row["end"], 16));
  const library = sorted([...prebuilt].map((row) => [int(row["start"], 16), row["ghidra_name"]] as [number, string]));
  if (
    library.length !== 16 ||
    library[0][0] !== 0x6b01b0 ||
    library.reduce((n, [s]) => n + at(lengths, s) - s, 0) !== 4397
  ) {
    throw new ValueError("Review the prebuilt library extents");
  }
  for (let i = 0; i < library.length; i++) {
    const [start, label] = library[i];
    const end = at(lengths, start);
    const next_start = i + 1 < library.length ? library[i + 1][0] : 0x6b1344;
    if (!(start < end && end <= next_start))
      throw new ValueError(`Overlapping library range at ${format(start, "#x")}`);
    yield [offset(start), offset(end), DCL, label];
    if (end !== next_start) yield [offset(end), offset(next_start), DCL, "Alignment after " + label];
  }

  const debug = original.get_offset_from_rva(header.DATA_DIRECTORY[6].VirtualAddress);
  const [kind, size, , codeview] = struct.unpack_from("<IIII", ref, debug + 12);
  if (kind !== 2 || size < 24 || !bytesEq(bslice(ref, codeview, codeview + 4), b("RSDS"))) {
    throw new ValueError("Expected a CodeView record in the reference");
  }
  yield [debug + 4, debug + 8, "TimeDateStamp", "Debug directory"];
  yield [codeview + 4, codeview + 24, "PDB identity", "GUID and age"];
  yield [codeview + 24, codeview + size, "PDB path", ""];
  off = original.DIRECTORY_ENTRY_EXPORT.struct.get_field_absolute_offset("TimeDateStamp");
  yield [off, off + 4, "TimeDateStamp", "Export directory"];
  // The part of the 4,786-byte module block after the 185 bytes that the
  // source array had before it was completed. Kept as its own region.
  yield [offset(0x6d74b0 + 185), offset(0x6d74b0 + 4786), "Embedded data", ""];
  yield [offset(0x6d8788), offset(0x6d8d0c), "Product table", "D2DV and D2XP"];

  for (const [o, s, label] of resource_sizes(original)) {
    if (s !== PACKAGED_RESOURCE_SIZE) throw new ValueError(`Unexpected original ${label}`);
    yield [o, o + 4, RESOURCES, label];
  }
  for (const section of original.sections) {
    if (trimName(section.Name).equals(b(".rsrc"))) {
      const o = section.PointerToRawData;
      yield [o, o + section.SizeOfRawData, RESOURCES, ""];
    }
  }
  for (const block of original.DIRECTORY_ENTRY_BASERELOC) {
    const page = block.struct.VirtualAddress;
    if (page === 0x2b0000 || page === 0x2b1000) {
      const o = block.struct.get_file_offset();
      yield [o, o + block.struct.SizeOfBlock, "Relocations", `RVA page ${format(page, "08x")}`];
    }
  }
}

export function* partition(ranges: Iterable<Region>, size: number, built: number): Generator<Region> {
  let cursor = 0;
  for (const [start, end, group, description] of sorted(ranges)) {
    if (!(cursor <= start && start < end && end <= size)) {
      throw new ValueError(`Invalid or overlapping ${group} extent ${format(start, "#x")}..${format(end, "#x")}`);
    }
    if (cursor < start) yield [cursor, start, OUTSIDE, ""];
    yield [start, end, group, description];
    cursor = end;
  }
  if (cursor < size) yield [cursor, size, OUTSIDE, ""];
  if (built > size) yield [size, built, EXTRA, ""];
}

/** Report every range, including exact matches. Never realign the files. */
export function write(path: Path, ref: Uint8Array, raw: Uint8Array, ranges: Iterable<Region>): Map<string, number> {
  const totals = new Counter<string>();
  const writer = new CsvWriter("\t", "\n");
  try {
    writer.writerow(["file_start", "file_end_exclusive", "region", "detail", "same", "different", "missing", "extra"]);
    for (const [start, end, group, description] of partition(ranges, ref.length, raw.length)) {
      const left = bslice(ref, start, end);
      const right = bslice(raw, start, end);
      const common = Math.min(left.length, right.length);
      let same = 0;
      if (bytesEq(left, right)) same = common;
      else for (let k = 0; k < common; k++) if (left[k] === right[k]) same++;
      const changed = common - same;
      const missing = left.length - common;
      const extra = right.length - common;
      writer.writerow([format(start, "08x"), format(end, "08x"), group, description, same, changed, missing, extra]);
      totals.inc(group, changed + missing + extra);
    }
  } finally {
    path.write_text(writer.value, "utf-8", "strict", "");
  }
  return new Map(totals);
}

/** Reject new differences outside the measured ranges in a final build. */
export function check_layout(report: any, packaged = false): void {
  const differences = field(report, "differing_bytes_by_reference_detail");
  const get = (name: string) => (differences instanceof Map ? differences.get(name) : differences[name]);
  const required = [OUTSIDE, EXTRA, "D2MemCompareBytes", "Product table"];
  if (packaged) required.push(INIT_SIZE, RESOURCES);
  const unexpected = new Map<string, unknown>();
  for (const name of required) if (get(name)) unexpected.set(name, get(name));
  if (unexpected.size) throw new ValueError(`Unexpected file differences: ${repr(unexpected)}. See regions.tsv`);
}
