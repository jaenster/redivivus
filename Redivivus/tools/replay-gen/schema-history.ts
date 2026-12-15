// Redivivus' own code, not recovered from any Blizzard binary.
//
// The schemas old replay logs were recorded with. A log of format version 4 carries its schema's
// description in its header (ReplaySchemaDesc.h); one of version 2 or 3 carries only the hash and
// the record names. For those, this tool reads the generated schema of the commit that had that
// hash (git show <commit>:Redivivus/Replay/generated/ReplaySchema.gen.cpp) and writes its
// description, in the i686 layout every such log was written in (the 32-bit recorder's), into
// Redivivus/Replay/generated/ReplaySchemaHistory.gen.cpp. The reader then matches records and
// fields by name against the current schema (ReplayMigrate.h).
//
//   node --experimental-strip-types Redivivus/tools/replay-gen/schema-history.ts [--check] [--print <commit>]
//
// --check  generates into memory and compares with the committed output (exit 0 equal, 1 not, 77
//          when the commits are not in this checkout).
// --print  writes the description of one commit's generated schema to stdout.
//
// A schema hash that a log in use was recorded with goes into HISTORY with the first commit that
// generated it. The current schema is never listed: a log of it needs no description.

import { execFileSync } from "node:child_process";
import { readFileSync, writeFileSync } from "node:fs";
import { join, dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const HERE = dirname(fileURLToPath(import.meta.url));
const SRC = resolve(join(HERE, "..", "..", ".."));
const GEN = "Redivivus/Replay/generated/ReplaySchema.gen.cpp";
const OUT = join(SRC, "Redivivus/Replay/generated/ReplaySchemaHistory.gen.cpp");
const args = process.argv.slice(2);

// hash -> a commit on main whose generated schema had it (and the i686 layouts, FieldLayout32).
const HISTORY: Array<{ hash: string; commit: string; what: string }> = [
  { hash: "3271bbc7242192a6", commit: "fc916824d", what: "D2ClientStrc with a pointer at 0x48C (the act1-town recording)" },
  { hash: "6456708a8e3956d0", commit: "ddca1cf68", what: "D2PlayerBasicsData in place, windows written as runs" },
  { hash: "14480c82e1c21085", commit: "9f21ef11c", what: "windows by rows, a tile's coord-list pointer walked (the fresh-sorc and rec4 recordings)" },
];

// Splits s at commas outside braces, brackets, parentheses and strings.
function splitTop(s: string): string[] {
  const out: string[] = [];
  let depth = 0, cur = "", str = false;
  for (let i = 0; i < s.length; i++) {
    const c = s[i];
    if (str) {
      cur += c;
      if (c === "\\") { cur += s[++i]; continue; }
      if (c === '"') str = false;
      continue;
    }
    if (c === '"') { str = true; cur += c; continue; }
    if (c === "{" || c === "(" || c === "[") depth++;
    if (c === "}" || c === ")" || c === "]") depth--;
    if (c === "," && depth === 0) { out.push(cur.trim()); cur = ""; continue; }
    cur += c;
  }
  if (cur.trim()) out.push(cur.trim());
  return out;
}

function inner(line: string): string {
  const a = line.indexOf("{"), b = line.lastIndexOf("}");
  return line.slice(a + 1, b);
}

const KIND: Record<string, string> = { kScalar: "S", kPointer: "P", kFunc: "F", kStruct: "T", kUnion: "U", kSkip: "K" };

// The description (ReplaySchemaDesc.h) of a generated schema's text, in the i686 layout.
export function describe(gen: string): string[] {
  const lines = gen.split("\n");
  const fields = new Map<number, string[][]>();
  const layouts = new Map<number, string[][]>();
  const cases = new Map<number, string[][]>();
  let records: string[][] = [], rules: string[][] = [], txt: string[][] = [], assets: string[] = [];
  let hash = "";
  for (let i = 0; i < lines.length; i++) {
    const l = lines[i];
    let m: RegExpMatchArray | null;
    const block = (): string[][] => {
      const rows: string[][] = [];
      for (i++; i < lines.length && !lines[i].startsWith("};"); i++) rows.push(splitTop(inner(lines[i])));
      return rows;
    };
    if ((m = l.match(/^const F kFields(\d+)\[\] = \{/))) fields.set(+m[1], block());
    else if ((m = l.match(/^const FieldLayout32 kLayout32_(\d+)\[\] = \{/))) layouts.set(+m[1], block());
    else if ((m = l.match(/^const UnionCase kCases(\d+)\[\] = \{(.*)\};/))) {
      cases.set(+m[1], splitTop(m[2]).map((c) => splitTop(inner(c))));
    } else if (l.startsWith("const RecordDesc kRecords[] = {")) records = block();
    else if (l.startsWith("const UnionRule kRules[] = {")) rules = block();
    else if (l.startsWith("const TxtTableDesc kTxt[] = {")) txt = block();
    else if ((m = l.match(/^const char \* const kAssetKinds\[\] = \{(.*)\};/))) assets = splitTop(m[1]).map((s) => JSON.parse(s));
    else if ((m = l.match(/^\s+0x([0-9a-f]{16})ull, \w*TxtRange/))) hash = m[1];
  }
  const out: string[] = [`d ${hash} 32 ${records.length}`];
  records.forEach((r, ri) => {
    const name = JSON.parse(r[0]);
    const nf = +r[3];
    const flags = flagsOf(r[4]) || +(r[4].match(/\((\d+)\)$/)?.[1] ?? 0);
    out.push(`r ${name} ${parseInt(r[6])} ${flags} ${nf}`);
    const F = fields.get(ri) ?? [];
    const L = layouts.get(ri) ?? [];
    for (let k = 0; k < nf; k++) {
      const f = F[k], y = L[k];
      const rows = f.length > 20 && /^\{[1-9]/.test(f[20]) ? 1 : 0;
      out.push(["f", JSON.parse(f[0]), KIND[f[5]], f[6].replace("Label::", "").toLowerCase(), f[3], y[0], y[1], f[7], y[2], f[9], y[3], rows, f[16]].join(" "));
    }
  });
  rules.forEach((u) => {
    const ci = +u[4].replace("kCases", "");
    const cs = (cases.get(ci) ?? []).map((c) => `${c[0]}:${c[1]}:${c[2]}`);
    out.push(`u ${JSON.parse(u[0])} ${u[3]} ${cs.length} ${cs.join(" ")}`.trimEnd());
  });
  txt.forEach((t) => out.push(`t ${JSON.parse(t[0])} ${parseInt(t[3])}`));
  out.push(`a ${assets.length} ${assets.join(" ")}`.trimEnd());
  return out;
}

function flagsOf(s: string): number {
  let n = 0;
  if (s.includes("kRecordAlways")) n |= 1;
  if (s.includes("kRecordUnion")) n |= 2;
  return n;
}

// --check exits 77 (skipped) when the commits are not there (a tree without its history).
function show(commit: string): string {
  try {
    return execFileSync("git", ["-C", SRC, "show", `${commit}:${GEN}`], { encoding: "utf8", maxBuffer: 1 << 28, stdio: ["ignore", "pipe", "ignore"] });
  } catch {
    process.stderr.write(`schema-history: no ${GEN} at ${commit} (no git history here)\n`);
    process.exit(args.includes("--check") ? 77 : 1);
  }
}

const esc = (s: string) => s.replace(/\\/g, "\\\\").replace(/"/g, '\\"');

function emit(): string {
  const o: string[] = [
    "// Generated by Redivivus/tools/replay-gen/schema-history.ts from the generated schemas of earlier commits.",
    "// Do not edit: add a hash to the tool's HISTORY and regenerate.",
    '#include "Redivivus/Replay/ReplaySchemaDesc.h"',
    "",
    "namespace Replay {",
    "namespace {",
    "",
  ];
  const entries: string[] = [];
  HISTORY.forEach((h, i) => {
    const d = describe(show(h.commit));
    if (!d[0].startsWith(`d ${h.hash} `)) throw new Error(`${h.commit} has schema ${d[0]}, not ${h.hash}`);
    o.push(`// ${h.hash}: ${h.what} (${h.commit})`);
    o.push(`const char * const kLines${i}[] = {`);
    for (const l of d) o.push(`    "${esc(l)}",`);
    o.push("};", "");
    entries.push(`    {0x${h.hash}ull, kLines${i}, ${d.length}},`);
  });
  o.push("const HistoricalSchema kHistory[] = {", ...entries, "};", "", "}  // namespace", "");
  o.push("const HistoricalSchema * HistoricalSchemas(uint32_t * pnCount) {");
  o.push("    *pnCount = (uint32_t)(sizeof(kHistory) / sizeof(kHistory[0]));");
  o.push("    return kHistory;");
  o.push("}", "", "}  // namespace Replay", "");
  return o.join("\n");
}

if (args[0] === "--print") {
  process.stdout.write(describe(show(args[1])).join("\n") + "\n");
} else if (args[0] === "--check") {
  const want = emit();
  let have = "";
  try { have = readFileSync(OUT, "utf8"); } catch { /* missing */ }
  if (want !== have) { process.stderr.write(`schema-history: ${OUT} is stale\n`); process.exit(1); }
} else {
  writeFileSync(OUT, emit());
}
