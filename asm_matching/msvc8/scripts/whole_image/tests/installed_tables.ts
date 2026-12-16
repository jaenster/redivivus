// Exercise the codec and selection branch on a local 1.14d patch archive.
//
// Only the four specified unencrypted table members are read. No table data
// is persisted. These positions are specific to the archive identified below.

import { Counter, DictReader, Path, ValueError, bytesEq, eq, int, sha256hex, splitlines, struct } from "../std.ts";
import { Codec, WORK } from "./emulate_pkware.ts";

export const PATCH = "531bad76d520eea8cb0601bea5a40e1ec52f51fe7b94a6892dc483d18170c607";

// data/global/excel members, using the archive index format in zig/src/mpq.zig.
// (file offset, stored size including sector table, expanded size)
export const MEMBERS = new Map<string, [number, number, number]>([
  ["monstats.bin", [3975532, 64349, 311220]],
  ["monstats2.bin", [4132421, 12744, 187576]],
  ["monstats.txt", [4039881, 92540, 432634]],
  ["monstats2.txt", [4145165, 15139, 138542]],
]);

export function tables(
  path: Path,
  original: Uint8Array,
  linked: Uint8Array,
): [Map<string, Buffer>, Record<string, unknown>] {
  const archive = path.read_bytes();
  if (sha256hex(archive) !== PATCH) {
    throw new ValueError(`The optional patch table check requires patch_d2.mpq with SHA-256 ${PATCH}`);
  }

  const ref = new Codec(original);
  const test = new Codec(linked);
  const counts = new Counter<string>();

  const compare = (encode: boolean, buf: Uint8Array): Buffer => {
    const left = ref.call(encode, buf);
    const right = test.call(encode, buf);
    const [status, data, consumed, calls] = left;
    if (!eq(left, right) || status || consumed !== buf.length) {
      throw new ValueError("Library result, consumption or callback mismatch in patch sector");
    }
    if (ref.extent !== test.extent || !bytesEq(ref.m.mem_read(WORK, ref.extent), test.m.mem_read(WORK, test.extent))) {
      throw new ValueError("Different final work buffer for a patch sector");
    }
    counts.inc("callbacks", calls.length);
    counts.inc("work_bytes", ref.extent);
    return data;
  };

  const expand = (start: number, stored: number, size: number): Buffer => {
    const block = archive.subarray(start, start + stored);
    const sectors = Math.floor((size + 4095) / 4096);
    const pos: number[] = struct.unpack_from(`<${sectors + 1}I`, block);
    if (pos[0] !== 4 * pos.length || pos[pos.length - 1] !== block.length) {
      throw new ValueError("Unexpected patch table extent");
    }
    const data: Buffer[] = [];
    let length = 0;
    for (let i = 0; i + 1 < pos.length; i++) {
      const chunk = block.subarray(pos[i], pos[i + 1]);
      if (chunk[0] !== 0x00 || chunk[1] !== 0x06 || chunk.length < 2) {
        throw new ValueError("Expected a binary-mode sector with a 4 KiB dictionary");
      }
      const raw = compare(false, chunk);
      if (raw.length !== Math.min(size - length, 4096) || !bytesEq(compare(true, raw), chunk)) {
        throw new ValueError("The recompressed sector differs from patch_d2.mpq");
      }
      counts.inc("sectors", 1);
      counts.inc("compressed", chunk.length);
      counts.inc("expanded", raw.length);
      data.push(raw);
      length += raw.length;
    }
    return Buffer.concat(data);
  };

  const members = new Map<string, Buffer>();
  for (const [name, spec] of MEMBERS) members.set(name, expand(...spec));
  return [members, { patch_sha256: PATCH, ...Object.fromEntries(counts) }];
}

export type Monster = [Buffer, Buffer, boolean, boolean, boolean];

/** Join MonStats with MonStats2, and compare the four flags to the text files. */
export function* records(members: Map<string, Buffer>): Generator<Monster> {
  const rows = (name: string, size: number): [Buffer, Record<string, string | null>][] => {
    const sheet = splitlines(members.get(name + ".txt")!.toString("latin1"));
    const text = DictReader(sheet.join("\n"), "\t").filter(
      (row) => !["", "expansion"].includes(row["Id"]!.toLowerCase()),
    );
    const data = members.get(name + ".bin")!;
    const count = struct.unpack_from("<I", data)[0];
    if (data.length !== 4 + count * size || count !== text.length) {
      throw new ValueError(`Inconsistent row counts in ${name}`);
    }
    const starts: number[] = [];
    for (let p = 4; p < data.length; p += size) starts.push(p);
    if (starts.length !== text.length) throw new ValueError("zip() arguments have different lengths");
    return starts.map((p, i) => [Buffer.from(data.subarray(p, p + size)), text[i]]);
  };

  // MonStatsGetMonStats2 uses the signed MonStatsEx index at offset 0x18.
  const extended = rows("monstats2", 0x134);
  for (const [stats, row] of rows("monstats", 0x1a8)) {
    const index = struct.unpack_from("<h", stats, 0x18)[0];
    if (!(0 <= index && index < extended.length)) throw new ValueError("Invalid MonStatsEx index");
    const [flags, other] = extended[index];
    const actual = [stats[0xd] & 1, stats[0x4c], (flags[5] >> 1) & 1, (flags[6] >> 1) & 1];
    const expected = [row["npc"], row["Align"], other["isAtt"], other["inert"]].map((s) => (s ? int(s) : 0));
    if (!eq(actual, expected) || row["MonStatsEx"]!.toLowerCase() !== other["Id"]!.toLowerCase()) {
      throw new ValueError("Text and binary monster fields disagree");
    }
    const [npc, align, attackable, inert] = expected;
    const selected = !npc && align !== 1 && !!attackable;
    yield [stats, flags, selected, selected && !inert, row["enabled"] === "1"];
  }
}
