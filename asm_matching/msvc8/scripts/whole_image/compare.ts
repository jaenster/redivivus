// Compare literal x86 PE bytes, without applying relocations or normalizing operands.

import * as pefile from "./pe.ts";
import * as regions from "./regions.ts";
import {
  ArgumentParser,
  CsvWriter,
  DictReader,
  Float,
  Path,
  PyDict,
  PySet,
  SystemExit,
  ValueError,
  bslice,
  buf,
  bytesEq,
  decode,
  dumps,
  PyError,
  eq,
  format,
  fullmatch,
  getdefault,
  getenv,
  hashlib,
  int,
  print,
  repr,
  runMain,
  search,
  sha256hex,
  sorted,
  split,
  struct,
  sum,
  thisFile,
  type Row,
} from "./std.ts";

export { pefile };

const ROOT_ = thisFile(import.meta.url).parents[2];
export const REFERENCE = ROOT_.join("reference/Game.exe");
export const SHA256 = "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf";

/** Use a sibling directory for an independent build while retaining the default. */
export function output_directory(run: string): Path {
  const base = m.ROOT.join("build-exe");
  if (!fullmatch(/[A-Za-z0-9_-]+/, run) || !base.join(run).resolve().parent.equals(base.resolve())) {
    throw new ValueError("Expected a single run name under build-exe");
  }
  return base.join(run);
}

/** Data names that changed in the tree after the data audit. */
export function renames(): Map<string, string> {
  const text = thisFile(import.meta.url)
    .with_name("renames.tsv")
    .read_text("utf-8");
  const out = new Map<string, string>();
  for (const row of DictReader(text, "\t")) out.set(row["old"] as string, row["current"] as string);
  return out;
}

/** A table the oracle writes for one run from the tree as it is. */
export function run_table(name: string, output: Path | null = null): Path {
  return (output || m.OUTPUT).join("audit", `${name}.tsv`);
}

export function read_table(path: Path): Row[] {
  return DictReader(path.read_text("utf-8-sig", "strict", ""), "\t");
}

export function run_rows(name: string): Row[] {
  const path = run_table(name);
  if (!path.is_file()) {
    throw new ValueError(`Missing ${path}. build.py maps and audits the functions after the oracle build`);
  }
  return read_table(path);
}

/** The function map that build.py made for this run. */
export function function_rows(): Row[] {
  const path = run_table("funcmap");
  const rows = m.run_rows("funcmap");
  // A function of the original keeps its address under any name. The
  // layout needs every one that the tracked map pairs.
  const mapped = new Set(rows.map((row) => row["start"]));
  const lost = read_table(m.ROOT.join("evidence/funcmap.tsv"))
    .filter((row) => !mapped.has(row["start"]))
    .map((row) => row["start"] as string);
  if (lost.length) {
    throw new ValueError(`No function of the tree at ${lost.slice(0, 8).join(", ")}. See ${path}.unmapped`);
  }
  return rows;
}

/** A tracked evidence table, except the function map and datamap made for this run. */
export function evidence(name: string): Row[] {
  if (name === "funcmap") return function_rows();
  if (name === "datamap") return m.run_rows("datamap");
  return read_table(m.ROOT.join(`evidence/${name}.tsv`));
}

/**
 * The tracked data audit under today's names, and what only this run's audit pairs.
 *
 * The tracked audit follows the global renames in 0ea5f0eac. A name newer than
 * the tracked audit is paired by the run's own data audit, which build.py makes.
 */
export function data_symbols(): Row[] {
  const names = m.renames();
  let rows = m.evidence("data-audit");
  for (const row of rows) {
    const symbol = row["symbol"] as string;
    if (symbol.startsWith("_") || symbol.startsWith("?")) {
      const old = split(symbol.slice(1), "@", 1)[0];
      if (names.has(old)) row["symbol"] = symbol[0] + names.get(old) + symbol.slice(1 + old.length);
    }
  }
  const known = new Set(rows.filter((row) => row["symbol"]).map((row) => row["symbol"]));
  rows = rows.concat(m.run_rows("data-audit").filter((row) => row["symbol"] && !known.has(row["symbol"])));
  return rows;
}

export function read_pe(raw: Uint8Array): any {
  const image = new pefile.PE(raw, true);
  image.parse_data_directories([0, 1, 2, 5]);
  if (image.FILE_HEADER.Machine !== 0x14c || image.OPTIONAL_HEADER.ImageBase !== 0x400000) {
    throw new ValueError("Expected an x86 image based at 0x400000");
  }
  return image;
}

export function reference(): [Buffer, any] {
  const raw = REFERENCE.read_bytes();
  if (sha256hex(raw) !== SHA256) throw new ValueError(`Expected the 1.14d reference in ${REFERENCE}`);
  return [raw, read_pe(raw)];
}

function lowerAscii(data: Uint8Array): Buffer {
  const out = Buffer.from(data);
  for (let i = 0; i < out.length; i++) if (out[i] >= 0x41 && out[i] <= 0x5a) out[i] += 0x20;
  return out;
}

export function imports(pe: any): Map<number, [Buffer, Buffer | number]> {
  const out = new Map<number, [Buffer, Buffer | number]>();
  for (const group of pe.DIRECTORY_ENTRY_IMPORT) {
    for (const entry of group.imports) {
      out.set(entry.address, [lowerAscii(group.dll), entry.name && entry.name.length ? entry.name : entry.ordinal]);
    }
  }
  return out;
}

export function exports(pe: any): PyDict<[Buffer | null, number], number> {
  const out = new PyDict<[Buffer | null, number], number>();
  for (const entry of pe.DIRECTORY_ENTRY_EXPORT.symbols) out.set([entry.name, entry.ordinal], entry.address);
  return out;
}

export function* resources(pe: any): Generator<[[number | null, number | null, number | null], Buffer]> {
  for (const kind of pe.DIRECTORY_ENTRY_RESOURCE.entries) {
    for (const name of kind.directory.entries) {
      for (const language of name.directory.entries) {
        const data = language.data.struct;
        yield [[kind.id, name.id, language.id], pe.get_data(data.OffsetToData, data.Size)];
      }
    }
  }
}

export function function_map(text: string): Map<string, number[]> {
  const result = new Map<string, number[]>();
  for (const mm of text.matchAll(/^ 0001:\w+\s+(\S+)\s+(\w+) f\b/gm)) {
    getdefault(result, mm[1], () => []).push(int(mm[2], 16));
  }
  return result;
}

export function matches(left: ArrayLike<number>, right: ArrayLike<number>): number {
  const n = Math.min(left.length, right.length);
  let same = 0;
  for (let i = 0; i < n; i++) if (left[i] === right[i]) same++;
  return same;
}

function rfind(raw: Uint8Array, needle: string, start: number, end: number): number {
  if (end > raw.length) end = raw.length;
  if (end <= start) return -1;
  const i = buf(raw).subarray(start, end).lastIndexOf(needle, undefined, "latin1");
  return i < 0 ? -1 : start + i;
}

function anyByte(data: Uint8Array): boolean {
  for (const x of data) if (x) return true;
  return false;
}

/** The checksum of LINK's product block and the offset of the PE header behind it. */
export function product_block(raw: Uint8Array): [number, number] {
  const header = struct.unpack_from("<I", raw, 0x3c)[0];
  const marker = rfind(raw, "Rich", 0x80, header);
  if (marker < 0) throw new ValueError("Missing product block");
  const key = struct.unpack_from("<I", raw, marker + 4)[0];
  // LINK ends the block with one to three zero quadwords, chosen by the checksum.
  const padding = 8 * (((key >>> 5) % 3) + 1);
  if (header !== marker + 8 + padding || anyByte(bslice(raw, marker + 8, header))) {
    throw new ValueError("Unexpected padding after the product block");
  }
  return [key, header];
}

/**
 * Return the image with its PE header at the reference offset.
 *
 * A link with other objects than the original's has another product
 * checksum and possibly a different number of products. Only such a link
 * is adjusted. The original's own product block fixes the offset.
 */
export function at_reference_headers(ref: Uint8Array, raw: Uint8Array): Buffer {
  const [key, header] = product_block(raw);
  const [expected, target] = product_block(ref);
  if (header === target) return buf(raw);
  if (key === expected) throw new ValueError("Equal product blocks with different padding");
  const end = struct.unpack_from("<I", raw, header + 84)[0];
  const body = bslice(raw, header, end);
  const shift = target - header;
  let moved: Buffer;
  if (shift > 0) {
    if (anyByte(bslice(body, -shift))) throw new ValueError("No room to move the PE header");
    moved = Buffer.concat([bslice(raw, 0, header), Buffer.alloc(shift), bslice(body, 0, -shift)]);
  } else {
    if (rfind(raw, "Rich", 0x80, header) + 8 > target) {
      throw new ValueError("No room for the product block before the reference PE header");
    }
    moved = Buffer.concat([bslice(raw, 0, header + shift), body, Buffer.alloc(-shift)]);
  }
  return Buffer.concat([bslice(moved, 0, 0x3c), struct.pack("<I", target), bslice(moved, 0x40), bslice(raw, end)]);
}

export function relocations(image: any): Set<number> {
  const out = new Set<number>();
  for (const block of image.DIRECTORY_ENTRY_BASERELOC) {
    for (const item of block.entries) if (item.type === 3) out.add(item.rva);
  }
  return out;
}

/**
 * Compare both the location and the *unrelocated* contents of HIGHLOW cells.
 *
 * A missing site and an extra one count separately, even if they refer
 * to the same symbol. This report never normalizes the image.
 */
export function* fixup_changes(
  original: any,
  built: any,
  old_sites: Set<number>,
  new_sites: Set<number>,
): Generator<[number, number | null, number | null]> {
  for (const rva of sorted(new Set([...old_sites, ...new_sites]))) {
    const left = old_sites.has(rva) ? (original.get_dword_at_rva(rva) ?? null) : null;
    const right = new_sites.has(rva) ? (built.get_dword_at_rva(rva) ?? null) : null;
    if ((left === null && old_sites.has(rva)) || (right === null && new_sites.has(rva))) {
      throw new ValueError(`Unreadable relocation at RVA ${format(rva, "08x")}`);
    }
    if (left !== right) yield [rva, left, right];
  }
}

export function fixup_report(path: Path, changes: Iterable<(number | null)[]>): void {
  const writer = new CsvWriter("\t", "\n");
  try {
    writer.writerow(["rva", "original_value", "linked_value"]);
    for (const row of changes) writer.writerow(row.map((v) => (v === null ? "" : format(v, "08x"))));
  } finally {
    path.write_text(writer.value, "utf-8", "strict", "");
  }
}

function sectionName(s: any): Buffer {
  let e = s.Name.length;
  while (e > 0 && s.Name[e - 1] === 0) e--;
  return Buffer.from(s.Name.subarray(0, e));
}

function nameIs(s: any, name: string): boolean {
  return sectionName(s).toString("latin1") === name && sectionName(s).length === name.length;
}

/** Compare the actual forty-byte records at the same physical locations. */
export function same_section_headers(
  ref: Uint8Array,
  raw: Uint8Array,
  original: any,
  built: any,
  before_packaging = false,
): boolean {
  if (original.sections.length !== built.sections.length) return false;
  if (before_packaging) {
    if (!built.sections.some((s: any) => nameIs(s, ".rsrc"))) return false;
    const olds = [...regions.resource_sizes(original)];
    const news = [...regions.resource_sizes(built)];
    if (olds.length !== news.length) throw new ValueError("zip() arguments have different lengths");
    for (let i = 0; i < olds.length; i++) {
      const [o, n] = [olds[i], news[i]];
      if (o[0] !== n[0] || o[1] !== regions.PACKAGED_RESOURCE_SIZE || n[1] !== regions.LINKED_RESOURCE_SIZE)
        return false;
    }
  }
  const count = Math.min(original.sections.length, built.sections.length);
  for (let i = 0; i < count; i++) {
    const old = original.sections[i];
    const nw = built.sections[i];
    const start = old.get_file_offset();
    if (start !== nw.get_file_offset() || start + 40 > Math.min(ref.length, raw.length)) return false;
    if (before_packaging && nameIs(old, ".rsrc")) {
      // Already checked the virtual size. Compare the other 36 bytes literally.
      if (!bytesEq(bslice(ref, start, start + 8), bslice(raw, start, start + 8))) return false;
      if (!bytesEq(bslice(ref, start + 12, start + 40), bslice(raw, start + 12, start + 40))) return false;
    } else if (!bytesEq(bslice(ref, start, start + 40), bslice(raw, start, start + 40))) {
      return false;
    }
  }
  return true;
}

function field(obj: any, key: string): any {
  return obj instanceof Map ? obj.get(key) : obj[key];
}

export function require_exact_sections(report: any, ...names: string[]): void {
  for (const name of names) {
    const sections = field(report, "sections");
    const entry = field(sections, name);
    if (
      !eq(field(entry, "linked_offset"), field(entry, "original_offset")) ||
      !eq(field(entry, "linked_rva"), field(entry, "original_rva")) ||
      !eq(field(entry, "linked_size"), field(entry, "original_size")) ||
      !eq(field(entry, "same_file_offset"), field(entry, "original_size"))
    ) {
      throw new ValueError(`Section ${name} moved or differs in the file`);
    }
  }
}

/** Account for every differing byte, by region and 4 KiB page in the reference file. */
export function file_differences(
  directory: Path,
  ref: Uint8Array,
  raw: Uint8Array,
  original: any,
): Map<string, number> {
  const spans: [number, number, string][] = [[0, original.OPTIONAL_HEADER.SizeOfHeaders, "PE headers"]];
  for (const section of original.sections) {
    spans.push([section.PointerToRawData, section.SizeOfRawData, decode(sectionName(section))]);
  }
  // The security directory gives a file offset, unlike the other PE directories.
  const cert = original.OPTIONAL_HEADER.DATA_DIRECTORY[4];
  spans.push([cert.VirtualAddress, cert.Size, "certificate"]);
  if (raw.length > ref.length) spans.push([ref.length, raw.length - ref.length, "extra tail"]);

  const counts = new Map<string, number>();
  let cursor = 0;
  const writer = new CsvWriter("\t", "\n");
  try {
    writer.writerow(["region", "file_start", "file_end_exclusive", "different_bytes", "missing_bytes", "extra_bytes"]);
    for (const [offset, size, name] of spans) {
      if (cursor !== offset || counts.has(name)) throw new ValueError(`Unexpected reference layout at ${name}`);
      cursor += size;
      counts.set(name, 0);
      for (let start = offset; start < cursor; start += 4096) {
        const end = Math.min(cursor, start + 4096);
        const left = bslice(ref, start, end);
        const right = bslice(raw, start, end);
        const changed = Math.min(left.length, right.length) - matches(left, right);
        const missing = Math.max(0, left.length - right.length);
        const extra = Math.max(0, right.length - left.length);
        if (changed || missing || extra) {
          writer.writerow([name, format(start, "08x"), format(end, "08x"), changed, missing, extra]);
          counts.set(name, (counts.get(name) as number) + changed + missing + extra);
        }
      }
    }
  } finally {
    directory.join("file-differences.tsv").write_text(writer.value, "utf-8", "strict", "");
  }
  if (cursor !== Math.max(ref.length, raw.length)) throw new ValueError("Incomplete file coverage");
  return counts;
}

/** Counter keyed by (original, linked) address pairs. */
class PairCounter {
  d = new PyDict<[number, number], number>();
  inc(k: [number, number]): void {
    this.d.set(k, (this.d.get(k) ?? 0) + 1);
  }
  most_common(): [[number, number], number][] {
    return sorted([...this.d.entries()], (e) => e[1], true);
  }
}

function le4(x: number): Buffer {
  const out = Buffer.alloc(4);
  out.writeUInt32LE(x >>> 0);
  return out;
}

/** Rank observed address pairs. A shared relocation is evidence of a pointer, not identity. */
export function report_targets(path: Path, original: any, targets: PairCounter): Map<string, number> {
  const labels = new Map<number, string>();
  const text = m.ROOT.join("evidence/dataextent.tsv").read_text("utf-8-sig");
  for (const line of text.split(/(?<=\n)/)) {
    if (!line) continue;
    const fields = split(line, "\t", 4);
    if (fields.length >= 4 && fullmatch(/[0-9a-fA-F]{8}/, fields[0])) labels.set(int(fields[0], 16), fields[3]);
  }
  const iat = imports(original);

  const classify = (address: number): string => {
    if (iat.has(address)) return "imports";
    const rva = address - 0x400000;
    for (const section of original.sections) {
      const offset = rva - section.VirtualAddress;
      if (0 <= offset && offset < section.Misc_VirtualSize) {
        if (offset >= section.SizeOfRawData) return "zero-filled";
        return decode(sectionName(section));
      }
    }
    return "other";
  };

  const totals = new Map<string, number>();
  const writer = new CsvWriter("\t", "\n");
  try {
    writer.writerow([
      "original_target",
      "linked_target",
      "references",
      "different_bytes",
      "original_region",
      "original_label",
    ]);
    for (const [[x, y], count] of targets.most_common()) {
      const region = classify(x);
      const changed = count * (4 - matches(le4(x), le4(y)));
      totals.set(region, (totals.get(region) ?? 0) + changed);
      writer.writerow([format(x, "08x"), format(y, "08x"), count, changed, region, labels.has(x) ? labels.get(x) : ""]);
    }
  } finally {
    path.write_text(writer.value, "utf-8", "strict", "");
  }
  return totals;
}

export function* game_rows(pe: any): Generator<[number, number, Row]> {
  // These are the exclusions present in 1.14d's funcmap. Cross-check their
  // denominator with the oracle so a future mapping change cannot go unnoticed.
  const excluded = new Set<string | null>();
  for (const table of ["prebuilt", "runtime"]) for (const row of m.evidence(table)) excluded.add(row["start"]);
  for (const row of m.evidence("funcmap")) {
    const start = int(row["start"] as string, 16);
    const size = int(row["end"] as string, 16) - start;
    const symbol = row["symbol"] as string;
    if (excluded.has(row["start"]) || symbol.startsWith("__unwindfunclet$") || symbol.startsWith("__ehhandler$"))
      continue;
    if (size === 6 && bytesEq(pe.get_data(start - 0x400000, 2), Buffer.from([0xff, 0x25]))) continue;
    yield [start, size, row];
  }
}

export function compare_functions(original: any, built: any, link_map: string, report: Path): Record<string, unknown> {
  const symbols = function_map(link_map);
  let count = 0;
  let size_sum = 0;
  let same_va = 0;
  let exact = 0;
  let equal_bytes = 0;
  let unknown = 0;
  const original_game = hashlib.sha256();
  const linked_game = hashlib.sha256();
  let previous_end = 0;
  let same_file_positions = 0;
  const oldFix = m.relocations(original);
  const newFix = m.relocations(built);
  const common_fixups = new Set([...oldFix].filter((x) => newFix.has(x)));
  const targets = new PairCounter();
  let moved_bytes = 0;
  let fixup_only = 0;
  let fixup_diff = 0;
  let other_diff = 0;
  let residual_bytes = 0;
  const sites = new CsvWriter("\t", "\n");
  const writer = new CsvWriter("\t", "\n");
  try {
    sites.writerow(["function_va", "site_va", "different_bytes", "kind", "original_target", "linked_target", "name"]);
    writer.writerow([
      "original_va",
      "linked_va",
      "length",
      "different_at_original_va",
      "differences_in_shared_fixups",
      "name",
    ]);
    for (const [start, size, row] of sorted(m.game_rows(original), (item: any) => item[0])) {
      if (start < previous_end || size <= 0) {
        throw new ValueError(`Invalid or overlapping game function at ${format(start, "08x")}`);
      }
      previous_end = start + size;
      const name = row["symbol"] as string;
      const first = symbols.get(`_r${format(start, "06x")}`);
      const candidates = first && first.length ? first : (symbols.get(name) ?? []);
      const target = candidates.length === 1 ? candidates[0] : null;
      const rva = start - 0x400000;
      const left = buf(original.get_data(rva, size));
      const right = buf(built.get_data(rva, size));
      if (left.length !== size || right.length !== size) {
        throw new ValueError(`Function range unavailable at ${format(start, "08x")}`);
      }
      original_game.update(left);
      linked_game.update(right);
      same_file_positions += +(
        original.get_offset_from_rva(rva) === built.get_offset_from_rva(rva) &&
        original.get_offset_from_rva(rva + size - 1) === built.get_offset_from_rva(rva + size - 1)
      );
      const diff: number[] = [];
      for (let i = 0; i < size; i++) if (left[i] !== right[i]) diff.push(i);
      let in_fixups: number | null = null;
      if (target === start) {
        // Count only common HIGHLOW cells wholly inside this function.
        in_fixups = 0;
        const pending = new Set(diff);
        if (diff.length) {
          for (let i = 0; i < size - 3; i++) {
            const l4 = left.subarray(i, i + 4);
            const r4 = right.subarray(i, i + 4);
            if (common_fixups.has(rva + i) && !bytesEq(l4, r4)) {
              const x = l4.readUInt32LE(0);
              const y = r4.readUInt32LE(0);
              targets.inc([x, y]);
              const changed = 4 - matches(l4, r4);
              for (let k = i; k < i + 4; k++) pending.delete(k);
              sites.writerow([
                row["start"],
                format(start + i, "08x"),
                changed,
                "HIGHLOW",
                format(x, "08x"),
                format(y, "08x"),
                row["name"],
              ]);
              residual_bytes += changed;
              in_fixups += changed;
            }
          }
        }
        for (const i of sorted(pending)) {
          if (pending.has(i - 1)) continue;
          let end = i + 1;
          while (pending.has(end)) end += 1;
          sites.writerow([row["start"], format(start + i, "08x"), end - i, "other", "", "", row["name"]]);
          residual_bytes += end - i;
        }
        fixup_diff += in_fixups;
        other_diff += diff.length - in_fixups;
        fixup_only += +(0 < in_fixups && in_fixups === diff.length);
      } else {
        moved_bytes += diff.length;
      }
      writer.writerow([row["start"], target ? format(target, "08x") : "", size, diff.length, in_fixups, row["name"]]);
      count += 1;
      size_sum += size;
      same_va += +(target === start);
      unknown += +(target === null);
      exact += +(target === start && !diff.length);
      equal_bytes += size - diff.length;
    }
  } finally {
    report.write_text(writer.value, "utf-8", "strict", "");
    report.with_name("residuals.tsv").write_text(sites.value, "utf-8", "strict", "");
  }
  const summary = m.ROOT.join("evidence/audit.tsv.summary").read_text("utf-8");
  const totals = search(/Without the C runtime: \d+ of (\d+) functions MATCH [^\n]*?, \d+ of (\d+) bytes/, summary);
  if (!totals || count !== int(totals[1]) || size_sum !== int(totals[2])) {
    throw new ValueError(`Check exclusions against audit.tsv.summary (${count} functions, ${size_sum} bytes)`);
  }
  const byRegion = report_targets(report.with_name("targets.tsv"), original, targets);
  if (
    residual_bytes !== fixup_diff + other_diff ||
    sum(byRegion.values()) !== fixup_diff ||
    size_sum - equal_bytes !== moved_bytes + residual_bytes
  ) {
    throw new ValueError("Inconsistent byte accounting");
  }
  return {
    count,
    unlocated: unknown,
    same_address: same_va,
    same_file_positions,
    same_address_and_bytes: exact,
    identical:
      exact === same_file_positions &&
      same_file_positions === count &&
      bytesEq(original_game.digest(), linked_game.digest()),
    original_sha256: original_game.hexdigest(),
    linked_sha256: linked_game.hexdigest(),
    length: size_sum,
    equal_bytes_at_original_addresses: equal_bytes,
    percent_equal_at_original_addresses: new Float(divide(100 * equal_bytes, size_sum)),
    same_address_differ_only_in_shared_fixups: fixup_only,
    different_bytes_in_moved_or_unlocated_ranges: moved_bytes,
    different_bytes_in_shared_fixups: fixup_diff,
    different_fixup_bytes_by_target_region: byRegion,
    other_different_bytes_in_same_address_functions: other_diff,
  };
}

/**
 * Compare the entire carve at literal *file* positions, without symbols.
 *
 * Some runtime records in audit.tsv span several fragments, so use the
 * oracle's original function list. This includes unpaired functions too.
 * A range match alone makes no claim about symbol identity.
 */
export function count_ranges(
  ref: Uint8Array,
  raw: Uint8Array,
  start_va: number,
  origin: number,
  size: number,
  ranges: Iterable<[number, number]>,
  path: Path,
): Record<string, unknown> {
  let count = 0;
  let length = 0;
  let same = 0;
  let exact = 0;
  let previous = start_va;
  const original = hashlib.sha256();
  const linked = hashlib.sha256();
  const writer = new CsvWriter("\t", "\n");
  try {
    writer.writerow(["original_va", "file_offset", "length", "different_at_file_offset"]);
    for (const [lo, hi] of ranges) {
      if (!(previous <= lo && lo < hi && hi <= start_va + size)) {
        throw new ValueError(`Overlapping or invalid reference code at ${format(lo, "08x")}`);
      }
      previous = hi;
      const pos = origin + lo - start_va;
      const end = pos + hi - lo;
      const left = bslice(ref, pos, end);
      const right = bslice(raw, pos, end);
      if (left.length !== hi - lo) throw new ValueError("Truncated reference code");
      const different = left.length - (bytesEq(left, right) ? left.length : matches(left, right));
      writer.writerow([format(lo, "08x"), format(pos, "08x"), hi - lo, different]);
      original.update(left);
      linked.update(right);
      length += left.length;
      count += 1;
      same += left.length - different;
      exact += +(different === 0);
    }
  } finally {
    path.write_text(writer.value, "utf-8", "strict", "");
  }
  return {
    count,
    exact_at_file_offset: exact,
    length,
    equal_file_offsets: same,
    original_sha256: original.hexdigest(),
    linked_sha256: linked.hexdigest(),
  };
}

export function compare_carve(
  original: any,
  ref: Uint8Array,
  raw: Uint8Array,
  directory: Path,
): Record<string, unknown> {
  const texts = original.sections.filter((s: any) => nameIs(s, ".text"));
  if (texts.length !== 1) {
    throw new ValueError(
      texts.length ? "too many values to unpack (expected 1)" : "not enough values to unpack (expected 1, got 0)",
    );
  }
  const text = texts[0];
  const base = original.OPTIONAL_HEADER.ImageBase + text.VirtualAddress;
  const rows = DictReader(m.ROOT.join("build/ref/functions.tsv").read_text("utf-8-sig", "strict", ""), "\t");
  const ranges = (function* (): Generator<[number, number]> {
    for (const row of rows) yield [int(row["start"] as string, 16), int(row["end"] as string, 16)];
  })();
  const result = count_ranges(
    ref,
    raw,
    base,
    text.PointerToRawData,
    text.SizeOfRawData,
    ranges,
    directory.join("carve.tsv"),
  );
  const summary = m.ROOT.join("evidence/audit.tsv.summary").read_text("utf-8");
  const totals = search(/^original functions: (\d+) \((\d+) bytes of code\)/m, summary);
  if (!totals || result["count"] !== int(totals[1]) || result["length"] !== int(totals[2])) {
    throw new ValueError("Check the complete reference carve against audit.tsv.summary");
  }
  return result;
}

/**
 * Keep independent checks attached to the exact file they verified.
 *
 * A new link can change only the PDB and still have a different hash.
 * Re-running the comparison on the same bytes keeps the checks in place.
 */
export function archive_stale_reports(directory: Path, digest: string): void {
  const linked = /^\s*"linked_sha256": "([0-9a-f]{64})",?$/m;
  const checks: [string, RegExp][] = [
    ["verification.md", /^\* Local file `([0-9a-f]{64})`$/m],
    ["release-check.md", /^\*\*Unsigned build SHA-256\*\* `([0-9a-f]{64})`$/m],
    ["release-check.json", linked],
    ["compression.json", linked],
    ["operands.json", linked],
  ];
  for (const [name, pattern] of checks) {
    const path = directory.join(name);
    if (path.is_file()) {
      const found = search(pattern, path.read_text("utf-8"));
      if (found && found[1] !== digest) path.replace(path.with_suffix(".previous" + path.suffix));
    }
  }
}

function divide(a: number, b: number): number {
  if (b === 0) throw new PyError("division by zero");
  return a / b;
}

function intersectCount<T>(a: Iterable<T>, b: { has(x: T): boolean }): number {
  let n = 0;
  for (const x of a) if (b.has(x)) n++;
  return n;
}

export function compare(directory: Path): Record<string, any> {
  const [ref, original] = reference();
  const linked = directory.join("Game.exe").read_bytes();
  const raw = at_reference_headers(ref, linked);
  const built = read_pe(raw);
  const same = matches(ref, raw);
  const common = Math.min(ref.length, raw.length);
  const counts = file_differences(directory, ref, raw, original);
  if (sum(counts.values()) !== Math.max(ref.length, raw.length) - same) {
    throw new ValueError("Inconsistent file difference totals");
  }
  const spans = regions.regions(original, ref, built, raw, m.evidence("audit"), m.evidence("prebuilt"));
  const details = regions.write(directory.join("regions.tsv"), ref, raw, spans);
  if (sum(details.values()) !== sum(counts.values())) throw new ValueError("Inconsistent range totals");
  const old_fixups = m.relocations(original);
  const new_fixups = m.relocations(built);
  const changes = [...fixup_changes(original, built, old_fixups, new_fixups)];
  fixup_report(directory.join("fixups.tsv"), changes);
  const symmetric =
    [...old_fixups].filter((x) => !new_fixups.has(x)).length + [...new_fixups].filter((x) => !old_fixups.has(x)).length;
  const changed_values = changes.length - symmetric;
  const old_slots = imports(original);
  const new_slots = imports(built);
  const old_imp = new PySet(old_slots.values());
  const new_imp = new PySet(new_slots.values());
  const old_exp = exports(original);
  const new_exp = exports(built);
  const sections = new Map<string, Record<string, unknown>>();
  for (const old of original.sections) {
    const nw = built.sections.find((x: any) => bytesEq(x.Name, old.Name)) ?? null;
    const offset = old.PointerToRawData;
    const size = old.SizeOfRawData;
    const name = decode(sectionName(old));
    sections.set(name, {
      original_offset: offset,
      linked_offset: nw ? nw.PointerToRawData : null,
      original_rva: old.VirtualAddress,
      linked_rva: nw ? nw.VirtualAddress : null,
      original_size: size,
      linked_size: nw ? nw.SizeOfRawData : null,
      same_file_offset: matches(bslice(ref, offset, offset + size), bslice(raw, offset, offset + size)),
      same_section_offset: nw ? matches(old.get_data(), nw.get_data()) : 0,
    });
  }
  let slotsInCommon = 0;
  for (const [k, v] of old_slots) if (new_slots.has(k) && eq(new_slots.get(k), v)) slotsInCommon++;
  const moved_exports: string[] = [];
  for (const [[name, ordinal], rva] of old_exp) {
    const nv = new_exp.has([name, ordinal]) ? new_exp.get([name, ordinal]) : null;
    if (nv !== rva) moved_exports.push(decode(name as Buffer));
  }
  const stats: Record<string, any> = {
    original_sha256: SHA256,
    linked_sha256: sha256hex(linked),
    identical: bytesEq(ref, linked),
    linked_header_offset: struct.unpack_from("<I", linked, 0x3c)[0],
    original_bytes: ref.length,
    linked_bytes: raw.length,
    equal_file_offsets: same,
    different_in_common_prefix: common - same,
    missing_tail: ref.length - common,
    extra_tail: raw.length - common,
    percent_of_original: new Float(divide(100 * same, ref.length)),
    differing_bytes_by_reference_region: counts,
    differing_bytes_by_reference_detail: details,
    sections,
    same_section_headers: same_section_headers(ref, raw, original, built),
    vc8_resource_layout: same_section_headers(ref, raw, original, built, true),
    original_fixup_sites: old_fixups.size,
    linked_fixup_sites: new_fixups.size,
    same_fixup_sites_and_values: intersectCount(old_fixups, new_fixups) - changed_values,
    changed_values_at_shared_fixup_sites: changed_values,
    missing_fixup_sites: [...old_fixups].filter((x) => !new_fixups.has(x)).length,
    extra_fixup_sites: [...new_fixups].filter((x) => !old_fixups.has(x)).length,
    reference_certificate_bytes: original.OPTIONAL_HEADER.DATA_DIRECTORY[4].Size,
    linked_certificate_bytes: built.OPTIONAL_HEADER.DATA_DIRECTORY[4].Size,
    original_entry_rva: original.OPTIONAL_HEADER.AddressOfEntryPoint,
    linked_entry_rva: built.OPTIONAL_HEADER.AddressOfEntryPoint,
    imports_in_common: intersectCount(old_imp, new_imp),
    imports_at_original_slots: slotsInCommon,
    original_imports: old_imp.size,
    linked_imports: new_imp.size,
    exports_in_common: intersectCount(old_exp.keys(), new_exp),
    original_exports: old_exp.size,
    linked_exports: new_exp.size,
    moved_exports,
    same_resource_payloads: eq(new PyDict(resources(original)), new PyDict(resources(built))),
    reference_code_ranges: compare_carve(original, ref, raw, directory),
    game: compare_functions(
      original,
      built,
      directory.join("Game.map").read_text("latin1"),
      directory.join("functions.tsv"),
    ),
  };
  archive_stale_reports(directory, stats["linked_sha256"]);
  directory.join("comparison.json").write_text(dumps(stats, { indent: 2 }) + "\n", "utf-8");
  const game = stats["game"];
  print(
    `${directory.name}  ${format(same, ",")}/${format(ref.length, ",")} original file offsets ` +
      `(${format(new Float((100 * same) / ref.length), ".4f")}%)` +
      `  ${format(raw.length, ",")} bytes  ${format(game["same_address_and_bytes"], ",")} exact game functions` +
      `  ${format(game["length"] - game["equal_bytes_at_original_addresses"], ",")} different game bytes` +
      `  identical=${repr(stats["identical"])}`,
  );
  return stats;
}

/** The module attributes that tests replace, read through this object as Python reads module globals. */
export const m = {
  ROOT: ROOT_,
  OUTPUT: null as unknown as Path,
  game_rows,
  relocations,
  renames,
  evidence,
  run_rows,
};
m.OUTPUT = output_directory(getenv("REDIVIVUS_IMAGE_RUN", "whole-image") as string);

export const ROOT = m.ROOT;
export const OUTPUT = m.OUTPUT;

runMain(import.meta.url, () => {
  const parser = new ArgumentParser(
    "Compare literal x86 PE bytes, without applying relocations or normalizing operands.",
  );
  parser.add_argument("directory", { type: Path, help: "Build directory with Game.exe and Game.map" });
  parser.add_argument("--require-identical", {
    action: "store_true",
    help: "Exit 1 if any byte or the length differs",
  });
  parser.add_argument("--require-game-identical", {
    action: "store_true",
    help: "Exit 1 if any audited game function is missing, has moved or differs in any byte",
  });
  parser.add_argument("--require-code-identical", {
    action: "store_true",
    help: "Exit 1 if the complete .text section moves, changes size or differs at any offset",
  });
  const options = parser.parse_args();
  const report = compare(options.directory);
  if (options.require_code_identical) {
    try {
      require_exact_sections(report, ".text");
    } catch (error) {
      if (!(error instanceof ValueError)) throw error;
      throw new SystemExit(error.message);
    }
  }
  if (
    (options.require_identical && !report["identical"]) ||
    (options.require_game_identical && !report["game"]["identical"])
  ) {
    throw new SystemExit(1);
  }
});
