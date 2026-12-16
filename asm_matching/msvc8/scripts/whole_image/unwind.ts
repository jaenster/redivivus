// Give the unwind tables their original, shared cleanup functions.

import * as coff from "./coff.ts";
import { evidence } from "./compare.ts";
import { Path, ValueError, at, b, bslice, eq, int, sorted, struct } from "./std.ts";

export type Fingerprint = [Buffer, [number, number, string][]];

/** Require equal code and matching references, including every addend. */
export function fingerprint(obj: coff.Object, sec: number): Fingerprint {
  const h = obj.headers.at(sec - 1)!;
  const start = obj.uint(h + 20);
  const refs: [number, number, string][] = [];
  for (let i = 0; i < (obj.uint(h + 32) & 65535); i++) {
    const [pos, idx, kind] = struct.unpack_from("<IIH", obj.data, obj.uint(h + 24) + i * 10);
    refs.push([pos, kind, obj.name(obj.table + 18 * idx)]);
  }
  return [bslice(obj.data, start, start + obj.uint(h + 16)), sorted(refs)];
}

export function aliases(): Map<string, string> {
  const name = new Map<number, string>(evidence("funcmap").map((r: any) => [int(r["start"], 16), r["symbol"]]));
  const m = new Map<string, string>([
    ["??3@YAXPAX0@Z", at(name, 0x40eb30)],
    ["??1SBigScoped@SSignature@Source@Storm@@QAE@XZ", at(name, 0x41d330)],
    ["??1CQServerLock@Src@Fog@@QAE@XZ", at(name, 0x6be530)],
  ]);
  for (const [item, cleanup, array] of [
    ["SGAMEDATA", 0x44fbe0, 0x450090],
    ["CELLIST", 0x602aa0, 0x603240],
    ["StringEntryNode", 0x60edb0, 0x60f930],
    ["MappingEntryNode", 0x60f190, 0x610080],
  ] as [string, number, number][]) {
    const inner = `?$TSExplicitList@U${item}@@$0?CCCCCCCD@@`;
    m.set("??1" + inner + "@QAE@XZ", at(name, cleanup));
    m.set("??1?$TSGrowableArray@V" + inner + "@@@QAE@XZ", at(name, array));
  }
  return m;
}

export function share(link: any): void {
  const targets = aliases();
  const keys = new Set<string>([...targets.keys(), ...targets.values()]);
  const selected = new Set<number>();
  const objects = new Map<number, [string, coff.Object, Map<string, number>]>();
  const signatures = new Map<string, Fingerprint>();
  const patterns = [...keys].map((n) => Buffer.from(n, "ascii"));
  for (const [idx, , tu] of link.units as [number, unknown, string][]) {
    const raw = new Path(link.args[idx]).read_bytes();
    if (!patterns.some((k) => raw.includes(k))) continue;
    const obj = new coff.Object(raw);
    const names = new Map<string, number>();
    for (const [j, v, s, , , aux] of obj.symbols()) {
      if (v || aux) continue;
      const key = obj.name(j);
      if (keys.has(key)) {
        names.set(key, Math.floor((j - obj.table) / 18));
        if (s > 0 && !(obj.uint(obj.headers.at(s - 1)! + 36) & 0x800)) {
          const sig = fingerprint(obj, s);
          if (!signatures.has(key)) signatures.set(key, sig);
          if (!eq(signatures.get(key), sig)) throw new ValueError(`Different definitions of ${key}`);
        }
      }
    }
    if ([...targets.keys()].some((key) => names.has(key))) objects.set(idx, [tu, obj, names]);
  }
  for (const [key, target] of targets) {
    if (!eq(at(signatures, key), at(signatures, target)))
      throw new ValueError(`Different helpers: ${key} vs ${target}`);
  }
  let used = 0;
  for (const [idx, [tu, obj, names]] of objects) {
    const redirect = new Map<number, string>();
    for (const [src, dst] of targets) {
      if (!names.has(src)) continue;
      const k = names.get(src)!;
      const pos = obj.table + 18 * k;
      const sec = struct.unpack_from("<h", obj.data, pos + 12)[0];
      if (sec > 0 && bslice(obj.data, obj.headers.at(sec - 1)!, obj.headers.at(sec - 1)! + 8).equals(b(".text$zz"))) {
        obj.discard(sec);
        selected.add(idx);
      }
      redirect.set(k, dst);
    }
    for (const h of obj.headers) {
      if (bslice(obj.data, h, h + 6).equals(b(".debug")) || obj.uint(h + 36) & 0x800) continue;
      for (let j = 0; j < (obj.uint(h + 32) & 65535); j++) {
        const pos = obj.uint(h + 24) + j * 10 + 4;
        const src = obj.uint(pos);
        if (!redirect.has(src)) continue;
        const prefix = bslice(obj.data, h, h + 7);
        if (!prefix.equals(b(".text$v")) && !prefix.equals(b(".text$w")))
          throw new ValueError(`Non-unwind call in ${tu}`);
        const dst = redirect.get(src)!;
        if (!names.has(dst)) names.set(dst, obj.external(dst, 0, 0, 32));
        obj.put(pos, names.get(dst)!);
        selected.add(idx);
        used += 1;
      }
    }
    if (selected.has(idx)) link.save(idx, tu, obj);
  }
  // Both ClientModeInGame and stpl_SGAMEDATA own the same two unwind calls.
  // LINK coalesces their COMDAT, leaving 17 call sites in the image.
  if (used !== 19) throw new ValueError(`Expected 19 unwind references, got ${used}`);
}
