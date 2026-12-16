// Redivivus' own code, not recovered from any Blizzard binary.
//
// Prints a replay log (Redivivus/Replay/ReplayLog.h has the format).
//
//   node --experimental-strip-types replay-dump.ts <log>              the header and a summary
//   node --experimental-strip-types replay-dump.ts <log> --frames     one line per frame
//   node --experimental-strip-types replay-dump.ts <log> --frame <n>  one frame in full (n: the
//                                                                     game frame, or #k for the k-th)
//   --objects   with no --frame: the frame-zero object table, record by record
//   --clocks    every clock read's caller (the 1.14d address it returned to, when the host logged
//               it), with how many reads and in how many frames
//   --unwritten every site of memory 1.14d took that nothing wrote (Redivivus/Replay/
//               ReplayUnwritten.h), with how many records and in how many frames
//   --same <log> whether two logs hold the same header and records (as format 4 lays them out),
//               whatever format each is in: a log converted to the current format against its
//               original (exit 1 when they differ)
//
// Every format is read (replay-log.ts); format 5 is decompressed and its deltas rebuilt whole.
//
// A log with no end record (the recorder's process exited or was killed) is read to its last whole
// record and reported as truncated; a frame it cut off before its delta is left out.

import { R, readLog, sameLog, type Rec } from "./replay-log.ts";

const TAGS: Record<number, string> = {
  1: "frame-zero", 2: "tick", 3: "packet-in", 4: "clock", 5: "file-read", 6: "shared",
  7: "packet-out", 8: "file-write", 9: "delta", 10: "end", 11: "outside", 12: "unwritten",
};
const CLOCKS: Record<number, string> = {
  1: "GetTickCount", 2: "timeGetTime", 3: "QueryPerformanceCounter", 5: "GetSystemTime", 6: "GetLocalTime", 7: "_time32",
};

interface Frame { game: number; recs: Rec[] }

function usage(): never {
  process.stderr.write("usage: replay-dump.ts <log> [--frames | --frame <n> | --objects | --clocks | --unwritten | --same <log>]\n");
  process.exit(2);
}

const args = process.argv.slice(2);
if (!args.length || args[0].startsWith("--")) usage();
let log;
try { log = readLog(args[0]); } catch (e) { process.stderr.write(`${(e as Error).message}\n`); process.exit(1); }
if (args[1] === "--same") {
  const other = readLog(args[2] ?? usage());
  const d = sameLog(log, other);
  if (d) { console.log(`differ: ${d}`); process.exit(1); }
  console.log(`same: ${log.recs.length} records, records version ${log.version}${log.ended ? "" : ", both cut short"} (format ${log.format}, ${log.fileSize} bytes; format ${other.format}, ${other.fileSize} bytes)`);
  process.exit(0);
}
const { format, version, hash, names, config, schemaDesc, recs, ended } = log;

const at = (x: Rec) => new R(x.p);

// Frames: a tick opens one, its delta closes it. Outside writes and shared globals logged before a
// tick are that frame's (they are set before its packets).
const frames: Frame[] = [];
let cur: Frame | null = null;
let before: Rec[] = [];
for (const x of recs) {
  if (x.tag === 2) { cur = { game: at(x).u32(), recs: before }; before = []; frames.push(cur); continue; }
  if (cur) cur.recs.push(x);
  else if (x.tag === 11 || x.tag === 6) before.push(x);
  if (x.tag === 9) cur = null;
}
// The frame a truncated log stops inside: its records are there, its delta is not.
let cutFrame: Frame | null = null;
if (!ended && frames.length && !frames[frames.length - 1].recs.some(x => x.tag === 9)) cutFrame = frames.pop() ?? null;
const hex = (b: Buffer, n = b.length) => [...b.subarray(0, n)].map(v => v.toString(16).padStart(2, "0")).join(" ");
const count = (f: Frame, tag: number) => f.recs.filter(x => x.tag === tag).length;

// Per object: u16 record, u32 count, u32 capacity, u32 parent object (0xFFFFFFFF none), u32 offset.
function table(p: R): { rec: number; count: number }[] {
  const out: { rec: number; count: number }[] = [];
  for (let i = 0, n = p.u32(); i < n; i++) { out.push({ rec: p.u16(), count: p.u32() }); p.u32(); p.u32(); p.u32(); }
  return out;
}
const recName = (i: number) => i === 0xffff ? "<bytes>" : names[i] ?? `#${i}`;

let zeroTable: { rec: number; count: number }[] = [];
let zeroFrame = 0;
const fz = recs.find(x => x.tag === 1);
if (fz) { const p = at(fz); zeroFrame = p.u32(); zeroTable = table(p); }

const mode = args[1];
if (!mode || mode === "--objects") {
  console.log(`log        ${args[0]} (${log.fileSize} bytes)`);
  console.log(`format     ${format}${format !== version ? ` (records version ${version})` : ""}, schema hash ${hash.toString(16).padStart(16, "0")}, ${names.length} record types`);
  for (const [k, v] of config) console.log(`config     ${k} = ${v}`);
  if (schemaDesc) console.log(`schema     described in the log: ${schemaDesc.split("\n").filter((l) => l.startsWith("f ")).length} fields`);
  const byTag = new Map<number, number>();
  for (const x of recs) byTag.set(x.tag, (byTag.get(x.tag) ?? 0) + 1);
  // The reader stops at the end record and keeps it out of recs; count it here so the line still shows it.
  if (ended) byTag.set(10, 1);
  console.log(`records    ${[...byTag].map(([t, n]) => `${TAGS[t] ?? t} ${n}`).join(", ")}`);
  console.log(`frame zero game frame ${zeroFrame}, ${zeroTable.length} objects`);
  if (frames.length) console.log(`frames     ${frames.length}, game frames ${frames[0].game}..${frames[frames.length - 1].game}`);
  if (frames.length) {
    // A gap: a frame whose game frame is not one after the last, or a frame with no delta.
    const gaps: string[] = [];
    for (let i = 1; i < frames.length; i++) if (frames[i].game !== frames[i - 1].game + 1) gaps.push(`${frames[i - 1].game}->${frames[i].game}`);
    const open = frames.filter(f => !f.recs.some(x => x.tag === 9)).map(f => String(f.game));
    console.log(`gaps       ${gaps.length}${gaps.length ? ` (${gaps.slice(0, 8).join(", ")}${gaps.length > 8 ? ", ..." : ""})` : ""}; frames with no delta ${open.length}${open.length ? ` (${open.slice(0, 8).join(", ")})` : ""}`);
  }
  if (!ended) {
    console.log(`truncated  ${log.truncated}; ${frames.length} whole frames${cutFrame ? `, frame ${cutFrame.game} cut off before its delta (left out)` : ""}`);
  }
  if (mode === "--objects") {
    const per = new Map<number, { objs: number; elems: number }>();
    for (const o of zeroTable) { const e = per.get(o.rec) ?? { objs: 0, elems: 0 }; e.objs++; e.elems += o.count; per.set(o.rec, e); }
    for (const [rec, e] of [...per].sort((a, b) => b[1].objs - a[1].objs)) console.log(`  ${String(e.objs).padStart(6)} x ${recName(rec)}${e.elems !== e.objs ? ` (${e.elems} elements)` : ""}`);
  }
} else if (mode === "--clocks") {
  const per = new Map<number, { reads: number; frames: Set<number> }>();
  for (const f of frames) for (const x of f.recs) {
    if (x.tag !== 4) continue;
    const p = at(x); p.u8(); p.u64();
    const caller = p.at < p.end ? p.u32() : 0;
    const e = per.get(caller) ?? { reads: 0, frames: new Set<number>() };
    e.reads++; e.frames.add(f.game); per.set(caller, e);
  }
  console.log("caller     reads  frames");
  for (const [c, e] of [...per].sort((a, b) => b[1].reads - a[1].reads)) console.log(`${c ? c.toString(16).padStart(8, "0") : "(none)  "} ${String(e.reads).padStart(7)} ${String(e.frames.size).padStart(7)}`);
} else if (mode === "--unwritten") {
  const per = new Map<number, { records: number; frames: Set<number>; size: number }>();
  for (const f of frames) for (const x of f.recs) {
    if (x.tag !== 12) continue;
    const p = at(x);
    const site = p.u32(), n = p.u32();
    const e = per.get(site) ?? { records: 0, frames: new Set<number>(), size: n };
    e.records++; e.frames.add(f.game); per.set(site, e);
  }
  console.log("site       bytes  records  frames");
  for (const [s, e] of [...per].sort((a, b) => a[0] - b[0])) console.log(`${s.toString(16).padStart(8, "0")} ${String(e.size).padStart(6)} ${String(e.records).padStart(8)} ${String(e.frames.size).padStart(7)}`);
} else if (mode === "--frames") {
  console.log("frame   in  clock  out  out-bytes  changed  table");
  for (const f of frames) {
    const out = f.recs.filter(x => x.tag === 7).reduce((s, x) => s + at(x).raw(8).readUInt32LE(4), 0);
    const d = f.recs.find(x => x.tag === 9);
    let changed = 0, tbl = "";
    if (d) {
      const p = at(d); p.u32();
      if (p.u8()) { tbl = String(table(p).length); }
      changed = p.u32();
    }
    console.log(`${String(f.game).padStart(5)} ${String(count(f, 3)).padStart(4)} ${String(count(f, 4)).padStart(6)} ${String(count(f, 7)).padStart(4)} ${String(out).padStart(10)} ${String(changed).padStart(8)}  ${tbl}`);
  }
} else if (mode === "--frame") {
  const want = args[2] ?? usage();
  const f = want.startsWith("#") ? frames[+want.slice(1)] : frames.find(x => x.game === +want);
  if (!f) { process.stderr.write(`no frame ${want}\n`); process.exit(1); }
  console.log(`game frame ${f.game}`);
  // The object table as the frames before this one left it.
  let objTable = zeroTable;
  for (const g of frames) {
    if (g === f) break;
    const d = g.recs.find(x => x.tag === 9);
    if (!d) continue;
    const q = at(d); q.u32();
    if (q.u8()) objTable = table(q);
  }
  for (const x of f.recs) {
    const p = at(x);
    switch (x.tag) {
      case 3: { const c = p.u32(), n = p.u32(); const b = p.raw(512); const form = p.at < p.end ? p.u8() : 0; console.log(`  packet-in  client ${c.toString(16)} size ${n}${form ? ` (dequeue mode ${form - 1})` : ""}: ${hex(b, Math.min(n, 64))}`); break; }
      case 4: { const c = p.u8(); const v = p.u64(); const caller = p.at < p.end ? p.u32() : 0; console.log(`  clock      ${CLOCKS[c] ?? c} = ${v}${caller ? ` (returned to ${caller.toString(16).padStart(8, "0")})` : ""}`); break; }
      case 12: { const s = p.u32(), n = p.u32(); console.log(`  unwritten  at ${s.toString(16).padStart(8, "0")}: ${hex(p.raw(n))}`); break; }
      case 11: { for (let i = 0, n = p.u32(); i < n; i++) { const id = p.u32(), k = p.u32(); p.raw(k); console.log(`  outside    object #${id} (${recName(objTable[id]?.rec ?? -1)}): ${k} bytes`); } break; }
      case 5: case 8: { const s = p.str(), n = p.u32(); console.log(`  ${TAGS[x.tag].padEnd(10)} ${s}: ${n} bytes`); break; }
      case 6: { for (let i = 0, n = p.u32(); i < n; i++) { const s = p.str(), k = p.u32(); console.log(`  shared     ${s}: ${hex(p.raw(k))}`); } break; }
      case 7: { const c = p.u32(), n = p.u32(); const b = p.raw(n); console.log(`  packet-out client ${c.toString(16)} ${n} bytes: ${hex(b, Math.min(n, 48))}${n > 48 ? " ..." : ""}`); break; }
      case 9: {
        p.u32();
        if (p.u8()) { objTable = table(p); console.log(`  delta      new object table: ${objTable.length} objects`); }
        const n = p.u32();
        console.log(`  delta      ${n} objects changed`);
        const per = new Map<string, number>();
        for (let i = 0; i < n; i++) { const id = p.u32(); const k = p.u32(); p.raw(k); const nm = recName(objTable[id]?.rec ?? -1); per.set(nm, (per.get(nm) ?? 0) + 1); }
        for (const [nm, k] of [...per].sort((a, b) => b[1] - a[1])) console.log(`    ${String(k).padStart(6)} x ${nm}`);
        break;
      }
      default: console.log(`  ${TAGS[x.tag] ?? `tag ${x.tag}`} (${x.len} bytes)`);
    }
  }
} else usage();
