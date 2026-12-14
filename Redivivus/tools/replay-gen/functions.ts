// Redivivus' own code, not recovered from any Blizzard binary.
//
// The functions a code-pointer field of the replay schema can hold, with their 1.14d Game.exe
// addresses. A function ID in a replay log is that address (Redivivus/Replay/ReplayHost.h), so a
// recording from the original Game.exe and one from this tree name functions the same way.
//
// The candidates are the server modules' functions (D2Game, D2Common) whose address is taken
// somewhere in their sources: the name appears in a .cpp other than as a call or a member access
// (an assignment to a callback field, a table initialiser, an argument). The address comes from the
// function's source map (<file>.cpp.map). Each place resolves to one mapped function: by its
// qualifier, else the function of that name mapped in the same file, else the only one of that
// name. A function kept must be declared in a header and not overloaded in its namespace, so the
// generated table can take its address.

import { readFileSync, existsSync } from "node:fs";
import { execFileSync } from "node:child_process";
import { join, dirname, basename } from "node:path";

export interface FunctionEntry {
  name: string;      // as the tree names it, namespace included
  address: number;   // 1.14d Game.exe
  header: string;    // a header that declares it
}

const MODULES = ["Source/D2Game", "Source/D2Common"];

function strip(s: string): string {
  return s.replace(/\/\*[\s\S]*?\*\//g, " ").replace(/\/\/.*$/gm, " ")
    .replace(/"(\\.|[^"\\\n])*"/g, '""').replace(/'(\\.|[^'\\\n])*'/g, "''");
}

function gitFiles(src: string, globs: string[]): string[] {
  const out = execFileSync("git", ["ls-files", ...globs], { cwd: src, maxBuffer: 64 << 20 }).toString().trim();
  return out ? out.split("\n") : [];
}

interface Mapped { name: string; ns: string; address: number; file: string }

export function takenFunctions(src: string): FunctionEntry[] {
  const byName = new Map<string, Mapped[]>();
  const perFile = new Map<string, Set<string>>();
  for (const m of gitFiles(src, MODULES.map(d => `${d}/*.cpp.map`))) {
    const d = JSON.parse(readFileSync(join(src, m), "utf8"));
    for (const f of d.functions) {
      if (!f.address || !/^[0-9a-fA-F]{8}$/.test(f.address)) continue;
      const e: Mapped = { name: f.name, ns: f.namespace || "", address: parseInt(f.address, 16), file: d.file };
      if (!byName.has(f.name)) byName.set(f.name, []);
      byName.get(f.name)!.push(e);
      if (!perFile.has(d.file)) perFile.set(d.file, new Set());
      perFile.get(d.file)!.add(f.name);
    }
  }

  // Each place a name's address is taken resolves to one mapped function: by its qualifier when it
  // has one, else the function of that name mapped in the same file, else the only one of that name.
  const resolve = (full: string, file: string): Mapped | undefined => {
    const parts = full.split("::");
    const cands = byName.get(parts[parts.length - 1])!;
    if (parts.length > 1) {
      const q = parts.slice(0, -1).join("::");
      const m = cands.filter(c => c.ns === q || c.ns.endsWith("::" + q));
      return m.length === 1 ? m[0] : undefined;
    }
    const own = cands.filter(c => c.file === file);
    if (own.length) return own.length === 1 ? own[0] : undefined;
    return cands.length === 1 ? cands[0] : undefined;
  };
  const taken = new Map<number, Mapped>();
  for (const c of gitFiles(src, MODULES.map(d => `${d}/*.cpp`))) {
    const t = strip(readFileSync(join(src, c), "utf8"));
    const re = /[A-Za-z_][A-Za-z0-9_]*(?:::[A-Za-z_][A-Za-z0-9_]*)*/g;
    let m: RegExpExecArray | null;
    while ((m = re.exec(t))) {
      const name = m[0].split("::").pop()!;
      if (!byName.has(name)) continue;
      let k = re.lastIndex;
      while (k < t.length && /\s/.test(t[k])) k++;
      if (t[k] === "(") continue;
      const before = t.slice(Math.max(0, m.index - 3), m.index).replace(/\s+$/, "");
      if (before.endsWith(".") || before.endsWith("->")) continue;
      const f = resolve(m[0], c);
      if (f) taken.set(f.address, f);
    }
  }

  // Headers by the names they declare as functions, and the namespaces they open.
  const headers = gitFiles(src, ["Source/*.h"]);
  const declaredIn = new Map<string, string[]>();
  const nsOf = new Map<string, Set<string>>();
  for (const h of headers) {
    const t = strip(readFileSync(join(src, h), "utf8"));
    for (const m of t.matchAll(/\b([A-Za-z_]\w*)\s*\(/g)) {
      if (!declaredIn.has(m[1])) declaredIn.set(m[1], []);
      const a = declaredIn.get(m[1])!;
      if (a[a.length - 1] !== h) a.push(h);
    }
    nsOf.set(h, new Set([...t.matchAll(/namespace\s+([A-Za-z_][\w:]*)\s*\{/g)].map(m => m[1])));
  }

  const out: FunctionEntry[] = [];
  const seen = new Set<number>();
  for (const pick of [...taken.values()].sort((x, y) => x.address - y.address)) {
    const name = pick.name;
    // An overloaded name in one namespace cannot have its address taken without a cast.
    if (byName.get(name)!.filter(c => c.ns === pick.ns).length > 1) continue;
    if (seen.has(pick.address)) continue;
    const hs = (declaredIn.get(name) || []).filter(h => !pick!.ns || nsOf.get(h)!.has(pick!.ns));
    if (!hs.length) continue;
    const same = join(dirname(pick.file), basename(pick.file, ".cpp") + ".h");
    const header = hs.includes(same) ? same : hs[0];
    if (!existsSync(join(src, header))) continue;
    seen.add(pick.address);
    out.push({ name: pick.ns ? `${pick.ns}::${name}` : name, address: pick.address, header });
  }
  return out.sort((a, b) => a.address - b.address);
}
