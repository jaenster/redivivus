// Redivivus' own code, not recovered from any Blizzard binary.
//
// The record layouts the replay generator reads: clang's own record-layout dump
// (-fdump-record-layouts-canonical -fdump-record-layouts-complete) of one translation unit,
// parsed into records and fields. Typedefs come resolved, anonymous members are inlined into
// their owner as `outer.inner` paths (or flat when the member has no name), and every field
// carries its offset for each target the dump was taken for.

import { spawnSync } from "node:child_process";
import { writeFileSync, mkdirSync } from "node:fs";
import { join } from "node:path";

export const TARGETS = ["i686", "x86_64"] as const;
export type Target = typeof TARGETS[number];

export type Kind = "scalar" | "array" | "pointer" | "funcptr" | "struct" | "union" | "bitfield" | "base" | "vfptr";

export interface Field {
  name: string;          // path inside the owner, named anonymous members joined with '.'
  type: string;          // canonical C type
  kind: Kind;
  elemKind?: Kind;       // arrays: the element's kind
  count?: number;        // arrays: total elements
  dims?: number[];       // arrays: each dimension, outermost first
  target?: string;       // the record pointed to or embedded (arrays: of the element), or the scalar type
  ptrDepth?: number;
  bits?: string;         // bitfields: "lo-hi"
  inUnion: boolean;      // under a union (the record itself or an anonymous union member)
  off: Partial<Record<Target, number>>;
}

export interface Rec {
  name: string;
  tag: string;           // struct, class or union
  size: Partial<Record<Target, number>>;
  align: Partial<Record<Target, number>>;
  fields: Field[];
}

interface Line { raw: string; off: number; bit?: string; depth: number; type: string; name: string; tags: string[] }

const ATTR = /\s*__attribute__\(\((?:[^()]|\([^()]*\))*\)\)/g;
export const stripAttr = (s: string) => s.replace(ATTR, "").trim();

export interface DumpOptions { clang: string; sysrootPrefix: string; src: string; workDir: string; defines: string[] }

// Runs the layout dump of a TU that includes `includes` for one target.
export function dump(t: Target, includes: string[], o: DumpOptions): { text: string; ok: boolean; err: string } {
  mkdirSync(o.workDir, { recursive: true });
  const probe = join(o.workDir, `probe-${t}.cpp`);
  writeFileSync(probe, includes.map(h => `#include "${h}"`).join("\n") + "\n");
  const argv = [
    `--target=${t}-w64-mingw32`, `--sysroot=${o.sysrootPrefix}${t}`, "-std=c++17", "-fms-extensions", "-w",
    // d2_platform.h defines _rotl16, which clang takes for an MS builtin on i686; its guard skips it.
    "-D__INTRINSIC_DEFINED__rotl16",
    ...o.defines.map(d => `-D${d}`),
    `-I${o.src}`, "-fsyntax-only",
    "-Xclang", "-fdump-record-layouts-canonical", "-Xclang", "-fdump-record-layouts-complete", probe,
  ];
  const r = spawnSync(o.clang, argv, { maxBuffer: 1 << 30, encoding: "utf8" });
  if (r.error) return { text: "", ok: false, err: String(r.error) };
  return { text: r.stdout, ok: r.status === 0, err: r.stderr };
}

// Evaluates integer constant expressions for one target: `prelude` (includes, aliases) is compiled
// with `extern "C" const unsigned rp_probe[] = {exprs}` to LLVM IR, and the array's initializer is
// read back. Exact sizeof/offsetof values of that target, whatever the host compiler is.
export function evalConsts(t: Target, prelude: string, exprs: string[], o: DumpOptions): { values: number[]; ok: boolean; err: string } {
  if (!exprs.length) return { values: [], ok: true, err: "" };
  mkdirSync(o.workDir, { recursive: true });
  const src = join(o.workDir, `consts-${t}.cpp`);
  writeFileSync(src, `${prelude}\nextern "C" const unsigned rp_probe[] = {\n${exprs.map(e => `  (unsigned)(${e}),`).join("\n")}\n};\n`);
  const argv = [
    `--target=${t}-w64-mingw32`, `--sysroot=${o.sysrootPrefix}${t}`, "-std=c++17", "-fms-extensions", "-w",
    "-D__INTRINSIC_DEFINED__rotl16",
    ...o.defines.map(d => `-D${d}`),
    `-I${o.src}`, "-S", "-emit-llvm", "-O0", "-o", "-", src,
  ];
  const r = spawnSync(o.clang, argv, { maxBuffer: 1 << 30, encoding: "utf8" });
  if (r.error || r.status !== 0) return { values: [], ok: false, err: r.error ? String(r.error) : r.stderr.split("\n").filter(l => /error/.test(l)).slice(0, 8).join("\n") };
  const m = r.stdout.match(/@rp_probe = [^\n]*?\[(\d+) x i32\] (zeroinitializer|\[([^\]]*)\])/);
  if (!m || +m[1] !== exprs.length) return { values: [], ok: false, err: "rp_probe not found in the IR" };
  const values = m[2] === "zeroinitializer" ? exprs.map(() => 0) : m[3].split(",").map(s => +s.trim().replace(/^i32\s+/, ""));
  if (values.length !== exprs.length || values.some(v => !Number.isFinite(v))) return { values: [], ok: false, err: "rp_probe initializer not read" };
  return { values, ok: true, err: "" };
}

function splitTypeName(s: string): { type: string; name: string; tags: string[] } {
  const tags: string[] = [];
  let m: RegExpMatchArray | null;
  while ((m = s.match(/\s\((base|virtual base|primary base|primary virtual base|empty|vtable pointer|vfptr|vbptr)\)\s*$/))) {
    tags.unshift(m[1]); s = s.slice(0, m.index);
  }
  if (s.endsWith(" ") || s.endsWith(")") && /anonymous at|unnamed/.test(s.slice(s.lastIndexOf("(")))) return { type: s.trim(), name: "", tags };
  if (tags.some(t => t.includes("base"))) return { type: s.trim(), name: "", tags };
  const mm = s.match(/^(.*\S)\s+([A-Za-z_]\w*)$/);
  if (!mm) return { type: s.trim(), name: "", tags };
  return { type: mm[1], name: mm[2], tags };
}

function parseDump(text: string): Map<string, { tag: string; lines: Line[]; size: number; align: number }> {
  const out = new Map<string, { tag: string; lines: Line[]; size: number; align: number }>();
  const blocks = text.split("*** Dumping AST Record Layout").slice(1);
  for (const b of blocks) {
    const rows = b.split("\n").filter(l => l.includes("|"));
    const lines: Line[] = [];
    let size = -1, align = -1;
    for (const r of rows) {
      const bar = r.indexOf("|");
      const left = r.slice(0, bar).trim();
      const right = r.slice(bar + 2);
      const sm = right.match(/\[sizeof=(\d+),.*align=(\d+)/);
      if (sm) { size = +sm[1]; align = +sm[2]; continue; }
      if (!left) continue;
      const om = left.match(/^(\d+)(?::(\d+-\d+))?$/);
      if (!om) continue;
      const ind = right.match(/^ */)![0].length;
      const tn = splitTypeName(right.slice(ind));
      lines.push({ raw: right.slice(ind).replace(/\s\((empty|base)\)\s*$/, "").trim(), off: +om[1], bit: om[2], depth: ind / 2, type: tn.type, name: tn.name, tags: tn.tags });
    }
    if (!lines.length) continue;
    const head = lines[0].raw.match(/^(struct|class|union)\s+(.*)$/);
    if (!head) continue;
    if (!out.has(head[2])) out.set(head[2], { tag: head[1], lines, size, align });
  }
  return out;
}

export const isAnon = (t: string) => /\((anonymous|unnamed)( (struct|union))?( at [^)]*)?\)\s*$/.test(t);

export function classify(type: string): Omit<Field, "name" | "inUnion" | "off"> {
  const t = stripAttr(type);
  if (/\(\*+(\[\d+\])*\)/.test(t)) {
    const am = t.match(/\(\*+((?:\[\d+\])+)\)/);
    if (am) {
      const dims = [...am[1].matchAll(/\[(\d+)\]/g)].map(x => +x[1]);
      return { type, kind: "array", elemKind: "funcptr", count: dims.reduce((a, x) => a * x, 1), dims };
    }
    return { type, kind: "funcptr" };
  }
  const arr = t.match(/^(.*?)\s*((?:\[\d+\])+)$/);
  if (arr) {
    const dims = [...arr[2].matchAll(/\[(\d+)\]/g)].map(x => +x[1]);
    const e = classify(arr[1]);
    return { type, kind: "array", elemKind: e.kind, count: dims.reduce((a, x) => a * x, 1), dims, target: e.target, ptrDepth: e.ptrDepth };
  }
  const p = t.match(/^(.*?)\s*((?:\*\s*(?:const\s*|volatile\s*)*)+)$/);
  if (p) {
    const depth = (p[2].match(/\*/g) || []).length;
    const base = p[1].replace(/^(const|volatile)\s+/, "").replace(/\s+(const|volatile)$/, "");
    const sm = base.match(/^(struct|class|union)\s+(.*)$/);
    return { type, kind: "pointer", ptrDepth: depth, target: sm ? sm[2] : base };
  }
  const sm = t.replace(/^(const|volatile)\s+/, "").match(/^(struct|class|union)\s+(.*)$/);
  if (sm) return { type, kind: sm[1] === "union" ? "union" : "struct", target: sm[2] };
  return { type, kind: "scalar", target: t.replace(/^(const|volatile)\s+/, "") };
}

// The fields of one record: its depth-1 members, anonymous members inlined.
function recordFields(lines: Line[], isUnion: boolean): (Field & { _off: number })[] {
  const fields: (Field & { _off: number })[] = [];
  const stack: { depth: number; prefix: string; inUnion: boolean }[] = [{ depth: 0, prefix: "", inUnion: isUnion }];
  let skipBelow = Infinity;
  for (let i = 1; i < lines.length; i++) {
    const L = lines[i];
    if (L.depth > skipBelow) continue;
    skipBelow = Infinity;
    while (stack.length > 1 && L.depth <= stack[stack.length - 1].depth) stack.pop();
    const ctx = stack[stack.length - 1];
    if (L.depth !== ctx.depth + 1) continue;
    if (L.tags.includes("vtable pointer") || L.tags.includes("vfptr")) {
      fields.push({ name: ctx.prefix + "__vfptr", type: "void **", kind: "vfptr", inUnion: ctx.inUnion, off: {}, _off: L.off });
      continue;
    }
    const c = classify(L.type);
    const isBase = L.tags.some(t => t.includes("base"));
    const anon = (c.kind === "struct" || c.kind === "union") && isAnon(L.type) && !isBase;
    if (anon) {
      stack.push({ depth: L.depth, prefix: ctx.prefix + (L.name ? L.name + "." : ""), inUnion: ctx.inUnion || c.kind === "union" });
      continue;
    }
    const f: Field & { _off: number } = {
      name: ctx.prefix + (L.name || (isBase ? `__base${fields.filter(x => x.kind === "base").length || ""}` : "<unnamed>")),
      ...c, inUnion: ctx.inUnion, off: {}, _off: L.off,
    };
    if (isBase) f.kind = "base";
    if (L.bit) { f.bits = L.bit; f.elemKind = f.kind; f.kind = "bitfield"; }
    fields.push(f);
    if (c.kind === "struct" || c.kind === "union" || f.kind === "base") skipBelow = L.depth;
  }
  return fields;
}

export interface Model { recs: Map<string, Rec>; errs: Partial<Record<Target, string>>; texts: Partial<Record<Target, string>> }

export function buildModel(includes: string[], o: DumpOptions): Model {
  const recs = new Map<string, Rec>();
  const errs: Partial<Record<Target, string>> = {};
  const texts: Partial<Record<Target, string>> = {};
  for (const t of TARGETS) {
    const d = dump(t, includes, o);
    if (!d.ok) errs[t] = d.err.split("\n").filter(l => /error/.test(l)).slice(0, 8).join("\n") || d.err.slice(0, 2000);
    texts[t] = d.text;
    for (const [name, r] of parseDump(d.text)) {
      const fs = recordFields(r.lines, r.tag === "union");
      let R = recs.get(name);
      if (!R) {
        R = { name, tag: r.tag, size: {}, align: {}, fields: fs.map(({ _off, ...f }) => ({ ...f, off: {} })) };
        recs.set(name, R);
      }
      R.size[t] = r.size; R.align[t] = r.align;
      const byName = new Map(R.fields.map(f => [f.name, f]));
      for (const f of fs) { const g = byName.get(f.name); if (g) g.off[t] = f._off; }
    }
  }
  return { recs, errs, texts };
}
