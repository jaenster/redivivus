// mpq.ts: the little of the MPQ format (version 0) the harness needs: the name hash, the table cipher,
// finding the archive in a file (a patch executable carries it after the Prepatch stub), reading the
// hash and block tables, the member table compare.ts diffs, and the edits that make the test
// archives (cases.ts): one member replaced, one member's entry deleted, bytes flipped.
// All offsets in the tables are relative to the archive header, as in the format.
import { createHash } from 'node:crypto';

const crypt = new Uint32Array(0x500);
{
  let seed = 0x00100001;
  for (let i = 0; i < 0x100; i++) {
    for (let j = i, k = 0; k < 5; k++, j += 0x100) {
      seed = (seed * 125 + 3) % 0x2aaaab;
      const hi = (seed & 0xffff) << 16;
      seed = (seed * 125 + 3) % 0x2aaaab;
      crypt[j] = (hi | (seed & 0xffff)) >>> 0;
    }
  }
}

export const hash = (s: string, type: number) => {
  let s1 = 0x7fed7fed, s2 = 0xeeeeeeee;
  for (const ch of s.toUpperCase()) {
    const c = ch.charCodeAt(0);
    s1 = (crypt[type * 0x100 + c] ^ ((s1 + s2) >>> 0)) >>> 0;
    s2 = (c + s1 + s2 + (s2 << 5) + 3) >>> 0;
  }
  return s1;
};

export const decrypt = (b: Buffer, key: number) => {
  let seed = 0xeeeeeeee;
  for (let i = 0; i < b.length >> 2; i++) {
    seed = (seed + crypt[0x400 + (key & 0xff)]) >>> 0;
    const v = (b.readUInt32LE(4 * i) ^ ((key + seed) >>> 0)) >>> 0;
    key = ((((~key << 0x15) >>> 0) + 0x11111111) | (key >>> 0x0b)) >>> 0;
    seed = (v + seed + (seed << 5) + 3) >>> 0;
    b.writeUInt32LE(v, 4 * i);
  }
};

export const encrypt = (b: Buffer, key: number) => {
  let seed = 0xeeeeeeee;
  for (let i = 0; i < b.length >> 2; i++) {
    seed = (seed + crypt[0x400 + (key & 0xff)]) >>> 0;
    const v = b.readUInt32LE(4 * i);
    b.writeUInt32LE((v ^ ((key + seed) >>> 0)) >>> 0, 4 * i);
    key = ((((~key << 0x15) >>> 0) + 0x11111111) | (key >>> 0x0b)) >>> 0;
    seed = (v + seed + (seed << 5) + 3) >>> 0;
  }
};

// Storm looks for the header at every 512-byte boundary; so does this
export const findArchive = (f: Buffer) => {
  for (let o = 0; o + 32 <= f.length; o += 0x200) if (f.readUInt32LE(o) === 0x1a51504d) return o;
  return -1;
};

export type Hdr = { base: number; hashPos: number; blockPos: number; hashN: number; blockN: number; sectorShift: number; archiveSize: number };
export type Hash = { slot: number; h1: number; h2: number; locale: number; platform: number; block: number };
export type Block = { offset: number; csize: number; size: number; flags: number };

export const readMpq = (f: Buffer) => {
  const base = findArchive(f);
  if (base < 0) throw new Error('no MPQ header');
  const hdr: Hdr = {
    base, archiveSize: f.readUInt32LE(base + 8), sectorShift: f.readUInt16LE(base + 14),
    hashPos: f.readUInt32LE(base + 16), blockPos: f.readUInt32LE(base + 20), hashN: f.readUInt32LE(base + 24), blockN: f.readUInt32LE(base + 28),
  };
  const ht = Buffer.from(f.subarray(base + hdr.hashPos, base + hdr.hashPos + hdr.hashN * 16));
  decrypt(ht, hash('(hash table)', 3));
  const bt = Buffer.from(f.subarray(base + hdr.blockPos, base + hdr.blockPos + hdr.blockN * 16));
  decrypt(bt, hash('(block table)', 3));
  const hashes: Hash[] = [];
  for (let s = 0; s < hdr.hashN; s++) {
    const e = s * 16;
    hashes.push({ slot: s, h1: ht.readUInt32LE(e), h2: ht.readUInt32LE(e + 4), locale: ht.readUInt16LE(e + 8), platform: ht.readUInt16LE(e + 10), block: ht.readUInt32LE(e + 12) });
  }
  const blocks: Block[] = [];
  for (let i = 0; i < hdr.blockN; i++) {
    const e = i * 16;
    blocks.push({ offset: bt.readUInt32LE(e), csize: bt.readUInt32LE(e + 4), size: bt.readUInt32LE(e + 8), flags: bt.readUInt32LE(e + 12) });
  }
  return { hdr, hashes, blocks, ht, bt };
};
export type Mpq = ReturnType<typeof readMpq>;

export const findSlot = (m: Mpq, name: string) => {
  const [h0, h1, h2] = [hash(name, 0), hash(name, 1), hash(name, 2)];
  const n = m.hdr.hashN;
  for (let i = 0, s = h0 % n; i < n; i++, s = (s + 1) % n) {
    const e = m.hashes[s];
    if (e.block === 0xffffffff) return -1;
    if (e.h1 === h1 && e.h2 === h2 && e.block !== 0xfffffffe) return s;
  }
  return -1;
};

// One row per used hash entry: the member's identity (name when known, else its two name hashes),
// its block's flags and sizes, and the sha256 of its stored bytes (as compressed/encrypted in the
// archive). Equal rows mean equal members, whatever their name. Members written by an MPQ writer
// that encrypts with a key derived from the block offset differ in stored bytes when the offsets
// differ; the offset column shows that.
export const memberTable = (f: Buffer, names: string[]) => {
  const m = readMpq(f);
  const byHash = new Map<string, string>();
  for (const n of names) byHash.set(`${hash(n, 1)}:${hash(n, 2)}`, n);
  const rows: string[] = [];
  for (const e of m.hashes) {
    if (e.block >= 0xfffffffe) continue;
    const b = m.blocks[e.block];
    const id = byHash.get(`${e.h1}:${e.h2}`) ?? `#${e.h1.toString(16).padStart(8, '0')}${e.h2.toString(16).padStart(8, '0')}`;
    const at = m.hdr.base + (b?.offset ?? 0);
    const sha = b ? createHash('sha256').update(f.subarray(at, at + b.csize)).digest('hex') : '-';
    rows.push([id, e.locale.toString(16), b ? b.flags.toString(16) : 'no-block', b?.size ?? '-', b?.csize ?? '-', b?.offset ?? '-', sha].join('\t'));
  }
  rows.sort();
  return { hdr: m.hdr, rows };
};

// ---------------------------------------------------------------- the test archives
// write the (edited) block or hash table back, encrypted, into a copy of the file
const putTable = (f: Buffer, at: number, plain: Buffer, key: string) => {
  const t = Buffer.from(plain);
  encrypt(t, hash(key, 3));
  t.copy(f, at);
};

// Replaces one member and leaves every other byte as it was: the new data is appended at the end,
// stored plain (no compression, no encryption), and the member's block entry points at it. The hash
// table is not touched; the old bytes stay as dead space. The archive size in the header grows.
export const replaceMember = (f: Buffer, name: string, data: Buffer) => {
  const m = readMpq(f);
  const s = findSlot(m, name);
  if (s < 0) throw new Error(`${name} is not in the archive`);
  const block = m.hashes[s].block;
  const out = Buffer.concat([f, data]);
  const at = f.length - m.hdr.base;
  m.bt.writeUInt32LE(at, block * 16);
  m.bt.writeUInt32LE(data.length, block * 16 + 4);
  m.bt.writeUInt32LE(data.length, block * 16 + 8);
  m.bt.writeUInt32LE(0x80000000, block * 16 + 12); // exists, stored plain
  putTable(out, m.hdr.base + m.hdr.blockPos, m.bt, '(block table)');
  out.writeUInt32LE(out.length - m.hdr.base, m.hdr.base + 8);
  return out;
};

// Marks one member's hash entry deleted (0xfffffffe), as an MPQ writer does when it removes a file
export const deleteMember = (f: Buffer, name: string) => {
  const m = readMpq(f);
  const s = findSlot(m, name);
  if (s < 0) throw new Error(`${name} is not in the archive`);
  const out = Buffer.from(f);
  m.ht.writeUInt32LE(0xfffffffe, s * 16 + 12);
  putTable(out, m.hdr.base + m.hdr.hashPos, m.ht, '(hash table)');
  return out;
};

// The archive-relative offset and size of a member's stored bytes
export const memberSpan = (f: Buffer, name: string) => {
  const m = readMpq(f);
  const s = findSlot(m, name);
  if (s < 0) throw new Error(`${name} is not in the archive`);
  const b = m.blocks[m.hashes[s].block];
  return { at: m.hdr.base + b.offset, size: b.csize, flags: b.flags };
};
