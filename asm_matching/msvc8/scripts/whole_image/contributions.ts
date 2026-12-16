// Group already compiled VC8 COFF contributions before passing them to LIB/LINK.
//
// Only for ordinary i386 objects here. Object headers, primary symbols, section
// numbers, relocation indices and strings need different offsets after the join.
// Keep compiler bookkeeping with its own object. Never alter code or add a
// compiler/product symbol. Use the ordinary compiler for /GL objects.

import * as coff from "./coff.ts";
import { KeyError, ValueError, b, brstrip, bslice, bytesEq, eq, int, repr, sorted, struct, sum } from "./std.ts";

export function* relocation_list(obj: coff.Object, h: number): Generator<[number, number, number]> {
  const start = obj.uint(h + 24);
  const count = obj.uint(h + 32) & 0xffff;
  if (count === 65535 || (count && (!start || start + 10 * count > obj.table))) {
    throw new ValueError("Unsupported COFF relocation table");
  }
  for (let j = 0; j < count; j++) {
    const [offset, index, kind] = struct.unpack_from("<IIH", obj.data, start + 10 * j);
    if (index >= obj.count || offset + 4 > obj.uint(h + 16) || ![6, 7, 20].includes(kind)) {
      throw new ValueError("Unexpected relocation in an attached contribution");
    }
    yield [offset, index, kind];
  }
}

export type Contents = [boolean, Buffer, [number, number, string][]];

/** Compare named SELECT_ANY duplicates, including the symbolic references. */
export function contents(obj: coff.Object, section: number): Contents {
  const h = obj.headers.at(section - 1)!;
  const definition = obj.definition(section);
  if (!(obj.uint(h + 36) & coff.COMDAT) || obj.data[definition + 32] !== 2) {
    throw new ValueError("A duplicate definition is not a SELECT_ANY COMDAT");
  }
  const start = obj.uint(h + 20);
  const size = obj.uint(h + 16);
  if (!start || start + size > obj.table) throw new ValueError("Expected initialized COMDAT");
  const payload = bslice(obj.data, start, start + size);
  const code = Boolean(obj.uint(h + 36) & 0x20);
  const targets = [...relocation_list(obj, h)].map(
    ([off, index, t]) => [off, t, obj.name(obj.table + index * 18)] as [number, number, string],
  );
  return [code, payload, sorted(targets)];
}

export function same_definition(key: string, left: Contents, right: Contents): boolean {
  if (eq(left, right)) return true;
  // The layout pass places two type descriptors and a string with
  // different trailing zero alignment in their respective owners.
  // No other definition may differ, including all code padding.
  if (left[0] || right[0] || !eq(left[2], right[2]) || !(key.startsWith("??_R0") || key.startsWith("??_C@"))) {
    return false;
  }
  const [short, long] = sorted([left[1], right[1]], (x) => x.length);
  const pad = long.length - short.length;
  return (
    0 < pad &&
    pad <= 3 &&
    short.length > 0 &&
    short[short.length - 1] === 0 &&
    bytesEq(long, Buffer.concat([short, Buffer.alloc(pad)]))
  );
}

export function duplicates(base: coff.Object, other: coff.Object): [Set<number>, Map<number, number>] {
  const defs = new Map<string, [number, number]>();
  for (const [i, v, s, , c, aux] of base.symbols()) {
    if (!v && s > 0 && c === 2 && !aux) defs.set(base.name(i), [i, s]);
  }
  const paired = new Set<number>();
  const aliases = new Map<number, number>();
  for (const [i, value, section, , storage, aux] of other.symbols()) {
    if (storage !== 2 || value || section <= 0 || aux) continue;
    const key = other.name(i);
    if (!defs.has(key)) continue;
    const [original, previous] = defs.get(key)!;
    if (!same_definition(key, contents(base, previous), contents(other, section))) {
      throw new ValueError(`Conflicting definitions for ${key}`);
    }
    if (sum([...other.symbols()].map(([, , s, , , a]) => s === section && !a)) !== 1) {
      throw new ValueError(`Unexpected multiple labels on ${key}`);
    }
    paired.add(section);
    aliases.set(Math.floor((i - other.table) / 18), Math.floor((original - base.table) / 18));
  }
  return [paired, aliases];
}

export function select_sections(
  base: coff.Object,
  other: coff.Object,
  paired: Set<number>,
  allow_comdat: boolean,
): [Map<number, number>, Set<number>, Buffer[]] {
  const code = [...base.original];
  const live = new Map<number, number>();
  const active = new Set<number>();
  other.headers.forEach((h, k) => {
    const section = k + 1;
    const name = brstrip(bslice(other.data, h, h + 8), b("\0"));
    const flags = other.uint(h + 36);
    if (paired.has(section) || !other.uint(h + 16) || name.subarray(0, 6).equals(b(".debug"))) return;
    if (name.equals(b(".drectve")) || name.equals(b(".chks64")) || (flags & 0x800 && !name.equals(b(".discard")))) {
      return;
    }
    if (flags & 0x20) {
      if (!(flags & coff.COMDAT) || (!name.equals(b(".discard")) && !allow_comdat)) {
        throw new ValueError(`Unexpected code section ${repr(name)}`);
      }
      const start = other.uint(h + 20);
      code.push(bslice(other.data, start, start + other.uint(h + 16)));
    }
    if (other.uint(h + 32) >>> 16 || other.uint(h + 28)) throw new ValueError("Unexpected COFF line number table");
    live.set(section, base.headers.length + live.size + 1);
    for (const [, index] of relocation_list(other, h)) active.add(index);
  });
  return [live, active, code];
}

/** bytes.split() on ASCII whitespace */
function splitWords(data: Buffer): Buffer[] {
  const out: Buffer[] = [];
  let i = 0;
  const ws = (c: number) => c === 0x20 || (c >= 0x09 && c <= 0x0d);
  while (i < data.length) {
    while (i < data.length && ws(data[i])) i++;
    if (i >= data.length) break;
    let j = i;
    while (j < data.length && !ws(data[j])) j++;
    out.push(Buffer.from(data.subarray(i, j)));
    i = j;
  }
  return out;
}

export function combine_directives(
  base: coff.Object,
  other: coff.Object,
  headers: Buffer,
  block: Buffer[],
  end_of_headers: number,
): void {
  const blockLength = () => block.reduce((n, x) => n + x.length, 0);
  const directives = base.headers.filter((h) => bslice(base.data, h, h + 8).equals(b(".drectve")));
  for (const h of other.headers) {
    if (!bslice(other.data, h, h + 8).equals(b(".drectve"))) continue;
    const start = other.uint(h + 20);
    const original = bslice(other.data, start, start + other.uint(h + 16));
    if (!directives.length) {
      if (!splitWords(original).every((word) => word.subarray(0, 12).equals(b("/DEFAULTLIB:")))) {
        throw new ValueError("Cannot preserve non-default directives on this object");
      }
      continue;
    }
    if (directives.length !== 1) throw new ValueError(`too many values to unpack (expected 1)`);
    const primary = directives[0];
    const pos = base.uint(primary + 20);
    const prior = bslice(base.data, pos, pos + base.uint(primary + 16));
    const priorWords = splitWords(prior);
    const extras = splitWords(original).filter((opt) => !priorWords.some((w) => w.equals(opt)));
    if (extras.length) {
      const joined: Buffer[] = [];
      extras.forEach((x, k) => {
        if (k) joined.push(b(" "));
        joined.push(x);
      });
      const payload = Buffer.concat([prior, b(" "), ...joined, b(" ")]);
      struct.pack_into("<II", headers, primary + 16, payload.length, end_of_headers + blockLength());
      block.push(payload);
    }
  }
}

/** A growable byte buffer, as bytearray. */
class Bytes {
  parts: Buffer[] = [];
  length = 0;
  constructor(init?: Buffer) {
    if (init) this.extend(init);
  }
  extend(data: Uint8Array): void {
    const copy = Buffer.from(data);
    this.parts.push(copy);
    this.length += copy.length;
  }
  value(): Buffer {
    if (this.parts.length !== 1) {
      const all = Buffer.concat(this.parts);
      this.parts = [all];
    }
    return this.parts[0] ?? Buffer.alloc(0);
  }
}

export function append_symbols(
  other: coff.Object,
  live: Map<number, number>,
  active: Set<number>,
  indexes: Map<number, number>,
  symbols: Bytes,
  strings: Bytes,
): void {
  // A weak external has a second reference in its auxiliary record.
  const weak: [number, number][] = [];
  for (const [i, , s, , c, aux] of other.symbols()) {
    if (c === 105 && active.has(Math.floor((i - other.table) / 18))) {
      if (aux !== 1 || s) throw new ValueError("Unexpected weak external");
      active.add(other.uint(i + 18));
    }
  }
  for (const [i, v, s, , c, aux] of other.symbols()) {
    const index = Math.floor((i - other.table) / 18);
    if (indexes.has(index) || (!live.has(s) && !active.has(index))) continue;
    if (!live.has(s) && (s || (c !== 2 && c !== 105) || v)) {
      throw new ValueError(`Reference to dropped section from ${other.name(i)}`);
    }
    const symbol = bslice(other.data, i, i + 18 * (1 + aux));
    if (!other.uint(i)) {
      struct.pack_into("<I", symbol, 4, strings.length);
      strings.extend(Buffer.concat([Buffer.from(other.name(i), "latin1"), Buffer.alloc(1)]));
    }
    if (s > 0) struct.pack_into("<h", symbol, 12, live.get(s));
    if (aux && c === 105) weak.push([symbols.length + 18, other.uint(i + 18)]);
    else if (aux) {
      if (aux !== 1 || !live.has(s) || c !== 3 || v) throw new ValueError("Expected a single section definition");
      const assoc = struct.unpack_from("<h", symbol, 30)[0];
      if (assoc > 0) struct.pack_into("<h", symbol, 30, live.get(assoc));
    }
    indexes.set(index, Math.floor(symbols.length / 18));
    symbols.extend(symbol);
  }
  const all = symbols.value();
  for (const [at, index] of weak) {
    if (!indexes.has(index)) throw new KeyError(String(index));
    struct.pack_into("<I", all, at, indexes.get(index));
  }
}

export function append_section(
  other: coff.Object,
  h: number,
  indexes: Map<number, number>,
  strings: Bytes,
  end_of_headers: number,
  block: Bytes,
): Buffer {
  const rec = bslice(other.data, h, h + 40);
  if (rec[0] === 0x2f) {
    const i = other.table + 18 * other.count + int(brstrip(bslice(rec, 1, 8), b("\0")).toString("latin1"));
    const end = other.data.indexOf(0, i);
    if (end < 0) throw new ValueError("subsection not found");
    const label = bslice(other.data, i, end);
    const newname = Buffer.from("/" + String(strings.length), "ascii");
    if (newname.length > 8 || label[0] !== 0x2e) throw new ValueError("Unexpected long COFF section name");
    rec.fill(0, 0, 8);
    rec.set(newname, 0);
    strings.extend(Buffer.concat([label, Buffer.alloc(1)]));
  }
  const off = other.uint(h + 20);
  const length = other.uint(h + 16);
  if (off) {
    if (off + length > other.table) throw new ValueError("Section overlaps symbols");
    struct.pack_into("<I", rec, 20, end_of_headers + block.length);
    block.extend(bslice(other.data, off, off + length));
  } else if (!(other.uint(h + 36) & 0x80)) {
    throw new ValueError("Missing contribution data");
  }
  const has_refs = other.uint(h + 32) & 0xffff;
  struct.pack_into("<I", rec, 24, has_refs ? end_of_headers + block.length : 0);
  for (const [offset, idx, kind] of relocation_list(other, h)) {
    if (!indexes.has(idx)) throw new KeyError(String(idx));
    block.extend(struct.pack("<IIH", offset, indexes.get(idx), kind));
  }
  return rec;
}

/** Transfer auxiliary sections to the owning translation unit. */
export function attach(keeper: Buffer, src: Buffer, allow_comdat = false): Buffer {
  const base = new coff.Object(keeper);
  if (bslice(src, 8, 16).equals(Buffer.alloc(8))) {
    // The standalone .xdata interval terminator has no symbols or strings.
    if (!bslice(src, 20, 28).equals(b(".xdata$z")) || struct.unpack_from("<H", src, 2)[0] !== 1) {
      throw new ValueError("Unexpected object with no symbols");
    }
    src = Buffer.concat([bslice(src, 0, 8), struct.pack("<I", src.length), bslice(src, 12), struct.pack("<I", 4)]);
  }
  const other = new coff.Object(src);
  const [paired, indexes] = duplicates(base, other);
  const [live, active, expected] = select_sections(base, other, paired, allow_comdat);
  if (!live.size) return keeper;
  const delta = live.size * 40;
  const start = 20 + 40 * base.headers.length;
  const headers = bslice(base.data, 0, start);
  struct.pack_into("<H", headers, 2, base.headers.length + live.size);
  for (const h of base.headers) {
    for (const field of [20, 24, 28]) {
      const val = base.uint(h + field);
      if (val) {
        if (!(start <= val && val <= base.table)) throw new ValueError("Unexpected section table offset");
        struct.pack_into("<I", headers, h + field, val + delta);
      }
    }
  }
  const blockParts: Buffer[] = [bslice(base.data, start, base.table)];
  combine_directives(base, other, headers, blockParts, start + delta);
  const block = new Bytes(Buffer.concat(blockParts));
  const end = base.table + 18 * base.count;
  const symbols = new Bytes(bslice(base.data, base.table, end));
  const strings = new Bytes(bslice(base.data, end));
  if (strings.length !== base.uint(end)) throw new ValueError("Unexpected data after COFF string table");
  append_symbols(other, live, active, indexes, symbols, strings);
  const headerParts: Buffer[] = [headers];
  for (const section of live.keys()) {
    headerParts.push(append_section(other, other.headers.at(section - 1)!, indexes, strings, start + delta, block));
  }
  const allHeaders = Buffer.concat(headerParts);
  const allSymbols = symbols.value();
  const allStrings = strings.value();
  const allBlock = block.value();
  struct.pack_into("<II", allHeaders, 8, allHeaders.length + allBlock.length, Math.floor(allSymbols.length / 18));
  struct.pack_into("<I", allStrings, 0, allStrings.length);
  const result = Buffer.concat([allHeaders, allBlock, allSymbols, allStrings]);
  const attached = new coff.Object(result);
  if (
    !eq(attached.original, expected) ||
    !bytesEq(
      bslice(attached.data, attached.table, attached.table + 18 * base.count),
      bslice(base.data, base.table, end),
    )
  ) {
    throw new ValueError("Grouping changed code or the owner's COFF symbols");
  }
  return result;
}
