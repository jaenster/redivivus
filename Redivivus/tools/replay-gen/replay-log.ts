// Redivivus' own code, not recovered from any Blizzard binary.
//
// Reads a replay log of any format (Redivivus/Replay/ReplayLog.h has them): the header, and the
// records as format 4 lays them out. Format 5's records are a zstd stream with deltas stored as
// their changes; they are decompressed and each delta rebuilt whole against the state before it,
// as Replay::ReadLog does. Written apart from ReplayLog.cpp, so the two check each other.

import { closeSync, fstatSync, openSync, readSync } from "node:fs";
import { constants, zstdDecompressSync } from "node:zlib";

export class R {
  at = 0;
  b: Buffer;
  end: number;
  constructor(b: Buffer, end = b.length) { this.b = b; this.end = end; }
  need(n: number) { if (this.at + n > this.end) throw new Error(`cut short at ${this.at}`); }
  u8() { this.need(1); return this.b[this.at++]; }
  u16() { this.need(2); const v = this.b.readUInt16LE(this.at); this.at += 2; return v; }
  u32() { this.need(4); const v = this.b.readUInt32LE(this.at); this.at += 4; return v; }
  u64() { this.need(8); const v = this.b.readBigUInt64LE(this.at); this.at += 8; return v; }
  str() { const n = this.u16(); this.need(n); const s = this.b.toString("latin1", this.at, this.at + n); this.at += n; return s; }
  raw(n: number) { this.need(n); const s = this.b.subarray(this.at, this.at + n); this.at += n; return s; }
  // Unsigned LEB128, and a signed number folded into it ((n << 1) ^ (n >> 63)).
  var() {
    let v = 0, mul = 1;
    for (;;) {
      const b = this.u8();
      v += (b & 0x7f) * mul;
      if (!(b & 0x80)) return v;
      mul *= 128;
      if (mul > 2 ** 63) throw new Error(`a var past 64 bits at ${this.at}`);
    }
  }
  zz() { const v = this.var(); return v % 2 ? -(v + 1) / 2 : v / 2; }
}

// Little-endian writing into pieces, joined once.
class W {
  parts: Buffer[] = [];
  small: number[] = [];
  private flush() { if (this.small.length) { this.parts.push(Buffer.from(this.small)); this.small = []; } }
  u8(v: number) { this.small.push(v & 0xff); }
  u16(v: number) { this.u8(v); this.u8(v >>> 8); }
  u32(v: number) { this.u8(v); this.u8(v >>> 8); this.u8(v >>> 16); this.u8(v >>> 24); }
  raw(b: Buffer) { this.flush(); this.parts.push(b); }
  done() { this.flush(); return Buffer.concat(this.parts); }
}

export interface Rec { tag: number; p: Buffer; len: number }
export interface Log {
  path: string;
  fileSize: number;
  format: number;            // the file's format
  version: number;           // the version its records follow (format 5: as converted from)
  hash: bigint;
  names: string[];
  config: [string, string][];
  schemaDesc: string;
  recs: Rec[];               // the end record left out
  ended: boolean;
  truncated: string;         // why and where a log with no end record stops
}

// Read in pieces: readFileSync refuses files over 2 GiB, and a long session writes larger logs.
function readAll(path: string): Buffer {
  const fd = openSync(path, "r");
  try {
    const size = fstatSync(fd).size;
    const b = Buffer.allocUnsafe(size);
    for (let at = 0; at < size;) {
      const n = readSync(fd, b, at, Math.min(size - at, 1 << 30), at);
      if (n <= 0) throw new Error(`${path}: read stopped at ${at} of ${size}`);
      at += n;
    }
    return b;
  } finally { closeSync(fd); }
}

interface Entry { rec: number; count: number; cap: number; parent: number; offset: number }

function getTable(p: R): Entry[] {
  const out: Entry[] = [];
  for (let i = 0, n = p.u32(); i < n; i++) out.push({ rec: p.u16(), count: p.u32(), cap: p.u32(), parent: p.u32(), offset: p.u32() });
  return out;
}

function putTable(w: W, t: Entry[]) {
  w.u32(t.length);
  for (const e of t) { w.u16(e.rec); w.u32(e.count); w.u32(e.cap); w.u32(e.parent); w.u32(e.offset); }
}

// The objects' table and last writings so far: what a format 5 delta is stored against.
class State {
  table: Entry[] = [];
  blobs: Buffer[] = [];

  frameZero(p: R) {
    p.u32();
    this.table = getTable(p);
    this.blobs = this.table.map(() => Buffer.from(p.raw(p.u32())));
  }

  outside(p: R) {
    for (let i = 0, n = p.u32(); i < n; i++) {
      const id = p.u32(), b = p.raw(p.u32());
      if (id < this.blobs.length) this.blobs[id] = Buffer.from(b);
    }
  }

  // A format 5 delta as format 4 lays it out.
  delta(p: R): Buffer {
    const w = new W();
    w.u32(p.u32());
    const form = p.u8();
    if (form === 1 || form === 2) {
      let next: Entry[];
      let base: number[];   // per new object, the old object whose writing is its base (-1: none)
      const old = this.table.length;
      if (form === 1) {
        next = getTable(p);
        base = next.map((_, k) => k < old ? k : -1);
      } else {
        const objects = p.var(), runs = p.var();
        next = []; base = [];
        let end = 0;
        for (let t = 0; t < runs; t++) {
          const h = p.var(), n = Math.floor(h / 2);
          if (h % 2) {
            for (let m = 0; m < n; m++) {
              base.push(next.length < old ? next.length : -1);
              next.push({ rec: p.var(), count: p.var(), cap: p.var(), parent: (p.var() + 0xffffffff) % 0x100000000, offset: p.var() });
            }
          } else {
            const from = end + p.zz();
            if (from < 0 || from + n > old) throw new Error(`a copied run past the last table (${from}+${n} of ${old})`);
            for (let m = 0; m < n; m++) { base.push(from + m); next.push(this.table[from + m]); }
            end = from + n;
          }
        }
        if (next.length !== objects) throw new Error(`table runs give ${next.length} objects, not ${objects}`);
      }
      this.blobs = base.map((b) => b >= 0 ? this.blobs[b] : Buffer.alloc(0));
      this.table = next;
      w.u8(1);
      putTable(w, next);
    } else if (form === 0) {
      w.u8(0);
    } else throw new Error(`delta table form ${form}`);
    const n = p.var();
    w.u32(n);
    let prev = -1;
    for (let i = 0; i < n; i++) {
      const id = prev + 1 + p.zz();
      prev = id;
      const kind = p.u8(), len = p.var();
      let b: Buffer;
      if (kind === 0) b = Buffer.from(p.raw(len));
      else if (kind === 1) {
        if (id >= this.blobs.length) throw new Error(`object #${id} stored as changes, past the table`);
        b = Buffer.alloc(len);
        this.blobs[id].copy(b, 0, 0, Math.min(len, this.blobs[id].length));
        let at = 0;
        for (let k = 0, runs = p.var(); k < runs; k++) {
          at += p.var();
          const m = p.var();
          if (at + m > len) throw new Error(`object #${id}: a run past its length`);
          p.raw(m).copy(b, at);
          at += m;
        }
      } else throw new Error(`object #${id}: writing form ${kind}`);
      w.u32(id); w.u32(len); w.raw(b);
      if (id < this.blobs.length) this.blobs[id] = b;
    }
    if (p.at !== p.end) throw new Error(`${p.end - p.at} bytes after the delta's writings`);
    return w.done();
  }
}

export function readLog(path: string): Log {
  const buf = readAll(path);
  const r = new R(buf);
  if (r.raw(8).toString("latin1") !== "D2RPLAY\0") throw new Error(`${path}: not a replay log`);
  const format = r.u32();
  if (format < 2 || format > 5) throw new Error(`${path}: log format ${format}, this tool reads 2 to 5`);
  const version = format >= 5 ? r.u32() : format;
  const hash = r.u64();
  const names: string[] = [];
  for (let i = 0, n = r.u32(); i < n; i++) names.push(r.str());
  const config: [string, string][] = [];
  for (let i = 0, n = r.u32(); i < n; i++) config.push([r.str(), r.str()]);
  // Format 4 on: the schema description (ReplaySchemaDesc.h), one item per line.
  let schemaDesc = "";
  if (format >= 4) { const n = r.u32(); schemaDesc = r.raw(n).toString("latin1"); }

  let body = buf.subarray(r.at);
  let streamCut = false;
  if (format >= 5) {
    try {
      body = zstdDecompressSync(body);
    } catch {
      // Cut short inside a frame: take what the whole blocks hold.
      body = zstdDecompressSync(body, { finishFlush: constants.ZSTD_e_flush });
      streamCut = true;
    }
  }
  const recs: Rec[] = [];
  const s = new R(body);
  const state = new State();
  let ended = false, whole = 0;
  while (s.at + 5 <= body.length) {
    const tag = s.u8(), len = s.u32();
    if (s.at + len > body.length) break;
    let p = s.raw(len);
    whole = s.at;
    if (tag === 10) { ended = true; break; }
    if (format >= 5) {
      if (tag === 9) p = state.delta(new R(p));
      else if (tag === 1) state.frameZero(new R(p));
      else if (tag === 11) state.outside(new R(p));
    }
    recs.push({ tag, p, len: p.length });
  }
  let truncated = "";
  if (!ended) {
    const part = body.length - whole;
    if (format < 5) {
      const end = r.at + whole;
      truncated = `no end record: ${recs.length} whole records to byte ${end}${part ? `, then ${part} bytes of a record cut short (left out)` : ""}`;
    } else {
      truncated = `no end record: ${recs.length} whole records (${whole} bytes of records)${part ? `, then ${part} bytes of a record cut short (left out)` : ""}${streamCut ? `, the compressed stream cut short at byte ${buf.length}` : ""}`;
    }
  }
  return { path, fileSize: buf.length, format, version, hash, names, config, schemaDesc, recs, ended, truncated };
}

// Two logs hold the same thing: the header (but the file's format) and the records, byte for byte.
// Empty when they do, else the first difference.
export function sameLog(a: Log, b: Log): string {
  if (a.version !== b.version) return `records version ${a.version} vs ${b.version}`;
  if (a.hash !== b.hash) return "schema hashes differ";
  if (a.names.join("\n") !== b.names.join("\n")) return "record names differ";
  if (JSON.stringify(a.config) !== JSON.stringify(b.config)) return "config pairs differ";
  if (a.schemaDesc !== b.schemaDesc) return "schema descriptions differ";
  if (a.ended !== b.ended) return `one has an end record, one not`;
  if (a.recs.length !== b.recs.length) return `${a.recs.length} records vs ${b.recs.length}`;
  for (let i = 0; i < a.recs.length; i++) {
    if (a.recs[i].tag !== b.recs[i].tag) return `record ${i}: tag ${a.recs[i].tag} vs ${b.recs[i].tag}`;
    if (!a.recs[i].p.equals(b.recs[i].p)) return `record ${i} (tag ${a.recs[i].tag}): payloads differ`;
  }
  return "";
}
