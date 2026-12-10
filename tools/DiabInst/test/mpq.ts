// mpq.ts: the little of the MPQ format (version 0) the harness needs - the hash function, the table
// cipher, and reading the hash and block tables.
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

export type Hdr = { hashPos: number; blockPos: number; hashN: number; blockN: number; sectorShift: number; archiveSize: number };
export type Hash = { slot: number; h1: number; h2: number; locale: number; platform: number; block: number };
export type Block = { offset: number; csize: number; size: number; flags: number };

export const readMpq = (mpq: Buffer) => {
  if (mpq.readUInt32LE(0) !== 0x1a51504d) throw new Error('no MPQ header at offset 0');
  const hdr: Hdr = {
    archiveSize: mpq.readUInt32LE(8), sectorShift: mpq.readUInt16LE(14),
    hashPos: mpq.readUInt32LE(16), blockPos: mpq.readUInt32LE(20), hashN: mpq.readUInt32LE(24), blockN: mpq.readUInt32LE(28),
  };
  const ht = Buffer.from(mpq.subarray(hdr.hashPos, hdr.hashPos + hdr.hashN * 16));
  decrypt(ht, hash('(hash table)', 3));
  const bt = Buffer.from(mpq.subarray(hdr.blockPos, hdr.blockPos + hdr.blockN * 16));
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

export const findBlock = (m: ReturnType<typeof readMpq>, name: string) => {
  const [h0, h1, h2] = [hash(name, 0), hash(name, 1), hash(name, 2)];
  const n = m.hdr.hashN;
  for (let i = 0, s = h0 % n; i < n; i++, s = (s + 1) % n) {
    const e = m.hashes[s];
    if (e.block === 0xffffffff) return -1;
    if (e.h1 === h1 && e.h2 === h2 && e.block !== 0xfffffffe) return e.block;
  }
  return -1;
};

// One row per used hash entry: the member's identity (name when known, else its two name hashes),
// its block's flags and sizes, and the sha256 of its stored bytes (as compressed/encrypted in the
// archive). Equal rows mean equal members, whatever their name.
export const memberTable = (mpq: Buffer, names: string[]) => {
  const m = readMpq(mpq);
  const byHash = new Map<string, string>();
  for (const n of names) byHash.set(`${hash(n, 1)}:${hash(n, 2)}`, n);
  const rows: string[] = [];
  for (const e of m.hashes) {
    if (e.block >= 0xfffffffe) continue;
    const b = m.blocks[e.block];
    const id = byHash.get(`${e.h1}:${e.h2}`) ?? `#${e.h1.toString(16).padStart(8, '0')}${e.h2.toString(16).padStart(8, '0')}`;
    const sha = b ? createHash('sha256').update(mpq.subarray(b.offset, b.offset + b.csize)).digest('hex') : '-';
    rows.push([id, e.locale.toString(16), b ? b.flags.toString(16) : 'no-block', b?.size ?? '-', b?.csize ?? '-', b?.offset ?? '-', sha].join('\t'));
  }
  rows.sort();
  return { hdr: m.hdr, rows };
};
