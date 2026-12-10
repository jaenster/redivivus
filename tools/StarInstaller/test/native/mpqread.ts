// mpqread.ts: an MPQ (format 0) member reader independent of both writers under test. Tables and
// the cipher come from DiabInst's test/mpq.ts (written from the format, not from either Mopaq);
// decompression is explode.ts. It reads what the installer's archives hold: plain, encrypted
// (MPQ_ENCRYPTED 0x10000, key Hash(basename, 3)), position-keyed (MPQ_ENCRYPTED_FIXLOC 0x20000,
// key (key + offset) ^ size), and compressed by sector (0x100: DCL implode per sector; 0x200:
// SComp, a method byte then the method's data; only method 8, implode, is read here).
//
// The sector size is the header's (512 << sectorShift). A compressed member starts with a table of
// sector offsets (sectors + 1 words, encrypted with key - 1); a sector whose stored size equals
// its size is stored as is. Encryption covers whole 32-bit words; trailing bytes are plain.
import { hash, decrypt, readMpq } from '../../../DiabInst/test/mpq.ts';
import { explode } from './explode.ts';

export type Archive = ReturnType<typeof readMpq>;
export { readMpq, hash };

export class ReadError extends Error {}

export const MPQ_PKWARE = 0x100, MPQ_SCOMP = 0x200, MPQ_COMPRESSED = 0xff00;
export const MPQ_ENCRYPTED = 0x10000, MPQ_FIXLOC = 0x20000;

export function basename(name: string): string {
  const k = Math.max(name.lastIndexOf('\\'), name.lastIndexOf('/'), name.lastIndexOf(':'));
  return name.slice(k + 1);
}

export function memberKey(name: string, offset: number, size: number, flags: number): number {
  let key = hash(basename(name), 3);
  if (flags & MPQ_FIXLOC) key = ((key + offset) >>> 0 ^ size) >>> 0;
  return key;
}

// Decrypts the whole 32-bit words of `b` in place.
function decryptWords(b: Buffer, key: number) {
  const n = b.length & ~3;
  if (n) decrypt(b.subarray(0, n), key);
}

export type SectorStats = { stored: number; implode: number; other: Map<number, number> };

// The member's bytes; `stats` counts how its sectors were stored. Throws ReadError for what this
// reader does not read (an SComp method other than 8) and for malformed data.
export function readMember(mpq: Buffer, m: Archive, block: number, name: string, stats?: SectorStats, prefix?: { readable: number }): Buffer {
  const b = m.blocks[block];
  if (!b) throw new ReadError(`no block ${block}`);
  const sector = 512 << m.hdr.sectorShift;
  const raw = Buffer.from(mpq.subarray(b.offset, b.offset + b.csize));
  if (raw.length !== b.csize) throw new ReadError('block past the end of the archive');
  const key = memberKey(name, b.offset, b.size, b.flags);
  const enc = (b.flags & MPQ_ENCRYPTED) !== 0;
  const count = Math.ceil(b.size / sector);
  const out = Buffer.alloc(b.size);
  if (!(b.flags & MPQ_COMPRESSED)) {
    if (b.csize !== b.size) throw new ReadError(`plain member with csize ${b.csize} != size ${b.size}`);
    for (let i = 0; i < count; i++) {
      const s = raw.subarray(i * sector, Math.min(b.size, (i + 1) * sector));
      if (enc) decryptWords(s, (key + i) >>> 0);
      s.copy(out, i * sector);
      if (stats) stats.stored++;
    }
    if (prefix) prefix.readable = b.size;
    return out;
  }
  const table = Buffer.from(raw.subarray(0, (count + 1) * 4));
  if (enc) decryptWords(table, (key - 1) >>> 0);
  for (let i = 0; i < count; i++) {
    const from = table.readUInt32LE(4 * i), to = table.readUInt32LE(4 * i + 4);
    if (to < from || to > raw.length) throw new ReadError(`sector ${i}: bad offsets ${from}..${to}`);
    const s = Buffer.from(raw.subarray(from, to));
    if (enc) decryptWords(s, (key + i) >>> 0);
    const want = Math.min(sector, b.size - i * sector);
    let data: Uint8Array;
    if (s.length === want) {
      data = s;
      if (stats) stats.stored++;
    } else if (b.flags & MPQ_SCOMP) {
      if (s[0] !== 8 && prefix) { prefix.readable = i * sector; return out; }
      if (s[0] !== 8) {
        if (stats) stats.other.set(s[0], (stats.other.get(s[0]) ?? 0) + 1);
        throw new ReadError(`sector ${i}: SComp method 0x${s[0].toString(16)} (only 8 is read)`);
      }
      data = explode(s.subarray(1));
      if (stats) stats.implode++;
    } else if (b.flags & MPQ_PKWARE) {
      data = explode(s);
      if (stats) stats.implode++;
    } else throw new ReadError(`sector ${i}: compression flags 0x${(b.flags & MPQ_COMPRESSED).toString(16)}`);
    if (data.length !== want) throw new ReadError(`sector ${i}: ${data.length} bytes, expected ${want}`);
    out.set(data, i * sector);
  }
  if (prefix) prefix.readable = b.size;
  if (table.readUInt32LE(4 * count) !== b.csize) throw new ReadError(`last offset ${table.readUInt32LE(4 * count)} != csize ${b.csize}`);
  return out;
}

// The member's size and the bytes of its sectors up to the first one this reader cannot decode (the
// rest zero): the headers of a .wav whose samples are ADPCM-compressed (SComp 0x41/0x81).
export function readMemberPrefix(mpq: Buffer, m: Archive, block: number, name: string): { data: Buffer; readable: number } {
  const prefix = { readable: 0 };
  const data = readMember(mpq, m, block, name, undefined, prefix);
  return { data, readable: prefix.readable };
}

// The block index of `name` (any locale), or -1.
export function findMember(m: Archive, name: string): number {
  const h0 = hash(name, 0), h1 = hash(name, 1), h2 = hash(name, 2);
  const n = m.hdr.hashN;
  for (let i = 0, s = h0 % n; i < n; i++, s = (s + 1) % n) {
    const e = m.hashes[s];
    if (e.block === 0xffffffff) return -1;
    if (e.h1 === h1 && e.h2 === h2 && e.block !== 0xfffffffe) return e.block;
  }
  return -1;
}
