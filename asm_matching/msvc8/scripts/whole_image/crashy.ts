// Discard out-of-line copies of crashy functions that VC8 expanded at every call.
//
// The ordinary objects also supply the LTCG literals. Leave the IL inputs
// of the link intact and check the linked code as one contiguous range,
// including inter-function alignment and the error paths.

import * as coff from "./coff.ts";
import { type Path, ValueError, b, bslice, sorted, struct } from "./std.ts";

// Out-of-line copies left by /OPT:NOREF, even though all their uses were
// inlined. A global /OPT:REF would discard dozens of real game functions.
export const INLINE = ["??0CDbgHelpLock@NDebugHelp@crashy@@QAE@P"];

/**
 * Mark private inline definitions for removal before LTCG allocation.
 *
 * Supply ordinary COMDATs under their actual decorated names. VC8
 * prefers these to an IL emission when using SELECT_LARGEST. These
 * sections are all LNK_REMOVE. They have no live relocation graph.
 */
export function removed_copies(objects: Iterable<coff.Object>): Buffer {
  const found = new Map<string, Buffer>();
  for (const obj of objects) {
    for (const [at, v, s, t, c] of obj.symbols()) {
      if (!obj.text.has(s) || t !== 32 || c !== 2 || v) continue;
      const name = obj.name(at);
      if (!INLINE.some((p) => name.startsWith(p))) continue;
      const h = obj.text.get(s)!;
      if (!(obj.uint(h + 36) & coff.COMDAT)) throw new ValueError("Expected inline COMDAT: " + name);
      const p = obj.uint(h + 20);
      if (!found.has(name)) found.set(name, bslice(obj.data, p, p + obj.uint(h + 16)));
    }
  }
  if (found.size !== INLINE.length || !INLINE.every((p) => [...found.keys()].some((k) => k.startsWith(p)))) {
    throw new ValueError("Review the private crashy COMDAT set");
  }
  const heads: Buffer[] = [];
  const sections: Buffer[] = [];
  const symbols: Buffer[] = [];
  const strings: Buffer[] = [];
  const len = (parts: Buffer[]) => parts.reduce((n, x) => n + x.length, 0);
  const start = 20 + 40 * found.size;
  sorted(found.entries()).forEach(([name, code], k) => {
    const j = k + 1;
    const n = code.length;
    heads.push(struct.pack("<8sIIIIIIHHI", b(".discard"), 0, 0, n, start + len(sections), 0, 0, 0, 0, 0x60501820));
    sections.push(code);
    symbols.push(struct.pack("<8sIhHBBIHHIhB3x", b(".discard"), 0, j, 0, 3, 1, n, 0, 0, 0, 0, 6));
    symbols.push(struct.pack("<IIIhHBB", 0, 4 + len(strings), 0, j, 32, 2, 0));
    strings.push(Buffer.concat([Buffer.from(name, "ascii"), Buffer.alloc(1)]));
  });
  const header = struct.pack(
    "<HHIIIHH",
    332,
    found.size,
    0,
    start + len(sections),
    Math.floor(len(symbols) / 18),
    0,
    0,
  );
  return Buffer.concat([header, ...heads, ...sections, ...symbols, struct.pack("<I", 4 + len(strings)), ...strings]);
}

export function discard_inlines(link: { out: Path; args: string[] }, objects: Iterable<coff.Object>): void {
  const obj = link.out.join("crashy-inline.obj");
  obj.write_bytes(removed_copies(objects));
  link.args.push(String(obj));
}
