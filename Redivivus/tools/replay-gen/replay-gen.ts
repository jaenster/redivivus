// Redivivus' own code, not recovered from any Blizzard binary.
//
// The replay schema generator. Reads clang's record layouts of the TU the schema names (for
// i686 and x86_64 mingw) and the schema file, walks the state graph from the root through the
// embedded records and the walked pointer labels, and writes the field tables the replay
// serializer runs on (Redivivus/Replay/generated/ReplaySchema.gen.cpp). Every offset and size in
// the output is offsetof/sizeof of a field name, so each compiler supplies its own.
//
// It refuses to write while a reachable pointer (data, code, or a pointer held in an integer
// named like one) has no label, or a union holding pointers has no rule.
//
// It writes three files: the schema (ReplaySchema.gen.cpp: layouts only, no game symbols, so the
// recorder DLL can carry it), the function table (ReplayFunctions.gen.cpp, functions.ts) and the
// tree's host environment (ReplayTree.gen.cpp: the txt table expressions and the functions'
// addresses in this build).
//
//   node --experimental-strip-types Redivivus/tools/replay-gen/replay-gen.ts [--check] [--todo]
//        [--src <tree>] [--schema <file>] [--out <file>] [--clang <clang++>] [--sysroot-prefix <p>]
//
// --check  generates into memory and compares with the committed output: exit 0 when equal, 1 when
//          not (or the schema is incomplete), 77 when clang or the mingw sysroot is missing.
// --todo   lists every missing label and rule instead of failing on the first batch.

import { existsSync, readFileSync, writeFileSync, mkdtempSync, mkdirSync } from "node:fs";
import { join, dirname, resolve } from "node:path";
import { tmpdir } from "node:os";
import { fileURLToPath } from "node:url";
import { buildModel, evalConsts, TARGETS, type Field, type Rec } from "./layout.ts";
import { takenFunctions } from "./functions.ts";
import { parseSchema, normName, SchemaError, WALK_LABELS, SKIP_LABELS, SCALAR_LABELS, COMPARE_LABELS, type Label, type Len, type Schema, type When } from "./schema.ts";

const HERE = dirname(fileURLToPath(import.meta.url));
const args = process.argv.slice(2);
const opt = (k: string, d: string) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const SRC = resolve(opt("--src", join(HERE, "..", "..", "..")));
const SCHEMA = resolve(opt("--schema", join(SRC, "Redivivus/Replay/schema/game.schema")));
const OUT = resolve(opt("--out", join(SRC, "Redivivus/Replay/generated/ReplaySchema.gen.cpp")));
// Beside it: the function table (names and 1.14d addresses, for any host) and the tree's host
// (txt table bases and the function pointers, only for a binary that links the game code).
const OUT_FUNCS = join(dirname(OUT), "ReplayFunctions.gen.cpp");
const OUT_TREE = join(dirname(OUT), "ReplayTree.gen.cpp");
const CLANG = opt("--clang", process.env.REPLAY_GEN_CLANG || "/opt/homebrew/opt/llvm/bin/clang++");
const SYSROOT = opt("--sysroot-prefix", process.env.REPLAY_GEN_SYSROOT || "/opt/homebrew/Cellar/mingw-w64/13.0.0_2/toolchain-");
const CHECK = args.includes("--check");
const TODO = args.includes("--todo");
const GENERATOR_VERSION = 2;

function fail(msg: string, code = 1): never { process.stderr.write(`replay-gen: ${msg}\n`); process.exit(code); }

if (!existsSync(CLANG)) fail(`no clang at ${CLANG} (set REPLAY_GEN_CLANG)`, CHECK ? 77 : 1);
for (const t of TARGETS) if (!existsSync(SYSROOT + t)) fail(`no mingw sysroot at ${SYSROOT}${t} (set REPLAY_GEN_SYSROOT)`, CHECK ? 77 : 1);

let S: Schema;
try { S = parseSchema(SCHEMA); } catch (e) { if (e instanceof SchemaError) fail(`${SCHEMA}: ${e.message}`); throw e; }

const work = mkdtempSync(join(tmpdir(), "replay-gen-"));
const M = buildModel(S.includes, { clang: CLANG, sysrootPrefix: SYSROOT, src: SRC, workDir: work, defines: S.defines });
for (const t of TARGETS) if (M.errs[t]) fail(`the schema's TU does not compile for ${t}:\n${M.errs[t]}`);
const recs = M.recs;
if (!recs.has(S.root)) fail(`root ${S.root} is not in the layout dump`);

// ---------- the walk ----------
const problems: string[] = [];
const used = new Set<string>();     // labels and rules the walk looked at
const reach: string[] = [];         // walked records, in index order
const index = new Map<string, number>();
const need = (n: string) => { if (!index.has(n)) { index.set(n, reach.length); reach.push(n); } return index.get(n)!; };

const elem = (f: Field) => f.kind === "array" ? f.elemKind! : f.kind;
const PTRNAME = /^(p[A-Z]|lp[A-Z]|pp[A-Z]|ptr[A-Z_])/;
const intPtr = (f: Field) => elem(f) === "scalar" && PTRNAME.test(f.name.split(".").pop()!) && /int|long/.test(f.type) && !/\[/.test(f.type);

// Whether a record holds a data or code pointer anywhere inside (embedded records included).
const holdsPtrMemo = new Map<string, boolean>();
function holdsPtr(n: string): boolean {
  if (holdsPtrMemo.has(n)) return holdsPtrMemo.get(n)!;
  holdsPtrMemo.set(n, false);
  const R = recs.get(n);
  let v = false;
  for (const f of R ? R.fields : []) {
    const k = elem(f);
    if (k === "pointer" || k === "funcptr" || k === "vfptr" || intPtr(f)) v = true;
    else if ((k === "struct" || k === "union" || f.kind === "base") && f.target && holdsPtr(f.target)) v = true;
    if (v) break;
  }
  holdsPtrMemo.set(n, v);
  return v;
}

function labelOf(rec: string, f: Field): Label | undefined {
  const k = `${normName(rec)}.${f.name}`;
  const L = S.labels.get(k);
  if (L) used.add(k);
  return L;
}

const stripCv = (t: string) => t.replace(/^(const|volatile)\s+/, "").replace(/\s+(const|volatile)$/, "").trim();
const classifyElem = (f: Field) => (f.type.match(/^(.*?)\s*(?:\[\d+\])+$/)?.[1] ?? f.type);
const isRecTarget = (f: Field) => !!f.target && recs.has(f.target);

// A scalar field of rec named by a path through its embedded records (a.b.c).
function scalarPath(rec: string, path: string): boolean {
  const R = recs.get(rec);
  if (!R) return false;
  const direct = R.fields.find(g => g.name === path);
  if (direct) return elem(direct) === "scalar" && direct.kind !== "array";
  for (const g of R.fields) {
    if ((g.kind === "struct" || g.kind === "union") && path.startsWith(g.name + ".") && g.target) return scalarPath(g.target, path.slice(g.name.length + 1));
  }
  return false;
}

// The element record of an own_array of pointers: one pointer field `p`, labelled as the array's
// 'of' says. Emitted as `struct RpPtr<n> { T * p; }`.
const synthetic = new Map<string, { name: string; target: string }>();
function synth(kind: string, target: string, line: number): string {
  const key = `${kind}:${target}`;
  let e = synthetic.get(key);
  if (!e) {
    e = { name: `RpPtr${synthetic.size}`, target };
    synthetic.set(key, e);
    recs.set(e.name, { name: e.name, tag: "struct", size: { i686: 4, x86_64: 8 }, align: { i686: 4, x86_64: 8 },
      fields: [{ name: "p", type: `${target} *`, kind: "pointer", ptrDepth: 1, target, inUnion: false, off: { i686: 0, x86_64: 0 } }] });
    S.labels.set(`${e.name}.p`, { kind: kind as Label["kind"], line, note: "element of an own_array of pointers" });
  }
  return e.name;
}

// An array of scalars of rec (a length term field[i]).
function arrayPath(rec: string, path: string): boolean {
  const R = recs.get(rec);
  const f = R?.fields.find(g => g.name === path);
  return !!f && f.kind === "array" && f.elemKind === "scalar";
}

need(S.root);
for (let i = 0; i < reach.length; i++) {
  const n = reach[i];
  const R = recs.get(n)!;
  for (const f of R.fields) {
    const k = elem(f);
    const where = `${normName(n)}.${f.name}`;
    if (f.kind === "bitfield") { problems.push(`${where}: bitfield in a walked record (offsetof cannot name it)`); continue; }
    if (f.kind === "vfptr") continue;
    if (f.kind === "base" || k === "struct" || k === "union") {
      if (!f.target || !recs.has(f.target)) { problems.push(`${where}: embedded record ${f.target} has no layout`); continue; }
      if (/\((anonymous|unnamed)/.test(f.target)) { problems.push(`${where}: array of an unnamed record`); continue; }
      const L0 = labelOf(n, f);
      if (L0 && !SKIP_LABELS.includes(L0.kind) && !COMPARE_LABELS.includes(L0.kind)) { problems.push(`${where}: an embedded record takes only a skip label or identities`); continue; }
      if (L0 && COMPARE_LABELS.includes(L0.kind) && (k !== "struct" || !recs.get(f.target)!.fields.some(g => elem(g) === "pointer" && labelOf(f.target!, g)?.kind === "own_array" && !isRecTarget(g))))
        { problems.push(`${where}: identities needs an embedded record with an own_array of scalars`); continue; }
      const L = L0 && COMPARE_LABELS.includes(L0.kind) ? undefined : L0;
      if (L) continue;
      if (k === "union" && holdsPtr(f.target)) {
        const w = S.whens.get(where);
        if (!w) { problems.push(`${where}: union ${f.target} holds pointers and has no 'when' rule (or a skip label)`); continue; }
        used.add(where);
      }
      need(f.target);
      continue;
    }
    if (!(k === "pointer" || k === "funcptr" || intPtr(f))) {
      const L = labelOf(n, f);
      if (L && L.kind === "unread" && L.unreadIf && !scalarPath(n, L.unreadIf.field)) problems.push(`${where}: unread_if field '${L.unreadIf.field}' is not a scalar field of ${n}`);
    }
    if (k === "pointer" || k === "funcptr" || intPtr(f)) {
      const L = labelOf(n, f);
      if (!L) { problems.push(`${where}: ${f.type}: no label`); continue; }
      if (SCALAR_LABELS.includes(L.kind)) { problems.push(`${where}: ${L.kind} labels a value, not a pointer`); continue; }
      if (L.kind === "data") continue;
      if (L.first !== undefined || L.limit) {
        if (f.kind !== "array") problems.push(`${where}: first=/limit= need an array of pointers`);
        for (const t of L.limit?.terms ?? []) if ("field" in t && !scalarPath(n, t.field)) problems.push(`${where}: limit field '${t.field}' is not a scalar field of ${n}`);
      }
      if (L.unreadIf && !scalarPath(n, L.unreadIf.field)) problems.push(`${where}: unread_if field '${L.unreadIf.field}' is not a scalar field of ${n}`);
      if (L.poly) {
        if (!recs.has(L.poly.ifSet)) problems.push(`${where}: poly record ${L.poly.ifSet} has no layout`);
        else need(L.poly.ifSet);
        const base = L.as ?? f.target!;
        if (!scalarPath(base, L.poly.field)) problems.push(`${where}: poly field '${L.poly.field}' is not a scalar field of ${base}`);
      }
      if (L.of) {
        if (L.kind !== "own_array" || (f.ptrDepth ?? 1) !== 2) { problems.push(`${where}: 'of' needs own_array on a pointer to pointers`); continue; }
        const t = L.of.target ?? f.target!;
        if (WALK_LABELS.includes(L.of.kind) && !recs.has(t)) problems.push(`${where}: element record ${t} has no layout`);
        if (L.of.kind === "unit" && t !== S.unit?.rec) problems.push(`${where}: unit elements of ${t}`);
        need(synth(L.of.kind, t, L.line));
        for (const tt of L.len!.terms) if ("field" in tt && !scalarPath(n, tt.field)) problems.push(`${where}: length field '${tt.field}' is not a scalar field of ${n}`);
        for (const tt of L.used?.terms ?? []) if (!("field" in tt) || tt.indexed || !scalarPath(n, tt.field)) problems.push(`${where}: used= takes a scalar field of ${n}`);
        continue;
      }
      if (k === "funcptr" && !(L.kind === "func" || SKIP_LABELS.includes(L.kind))) problems.push(`${where}: a code pointer takes func or a skip label`);
      if (intPtr(f) && !SKIP_LABELS.includes(L.kind)) problems.push(`${where}: a pointer held in an integer takes a skip label`);
      if (k === "pointer" && WALK_LABELS.includes(L.kind)) {
        if ((f.ptrDepth ?? 1) > 1) { problems.push(`${where}: pointer to pointer cannot be walked (label it unit/txt/skip)`); continue; }
        if (L.as) {
          if (!recs.has(L.as) && !/^(u?int(8|16|32|64)_t|char|unsigned char|signed char|short|unsigned short|int|unsigned int|float|double)$/.test(L.as))
            problems.push(`${where}: 'as ${L.as}' is neither a record nor a fixed scalar`);
          if (recs.has(L.as)) need(L.as);
        } else if (isRecTarget(f)) need(f.target!);
        else if (f.target === "void") problems.push(`${where}: void * walked needs 'as <type>'`);
        if (L.kind === "own_array") for (const t of L.len!.terms) if ("field" in t && !(t.indexed ? arrayPath(n, t.field) : scalarPath(n, t.field)))
          problems.push(`${where}: length field '${t.field}' is not a scalar field of ${n}`);
        if (L.used) {
          if (!recs.has(L.as ?? f.target ?? "")) problems.push(`${where}: used= on an own_array of scalars (only records or pointers)`);
          for (const tt of L.used.terms) if (!("field" in tt) || tt.indexed || !scalarPath(n, tt.field)) problems.push(`${where}: used= takes a scalar field of ${n}`);
        }
        if (L.rows) {
          const g = R.fields.find(x => x.name === L.rows!.field);
          if (!g || g.kind !== "pointer" || !/^(int|unsigned int|int32_t|uint32_t)$/.test(stripCv(g.target ?? ""))) problems.push(`${where}: rows field '${L.rows.field}' is not a pointer to int of ${n}`);
          for (const t of L.rows.len.terms) if ("field" in t && !scalarPath(n, t.field)) problems.push(`${where}: row length field '${t.field}' is not a scalar field of ${n}`);
        }
      }
      if (k === "pointer" && L.kind === "unit" && f.target !== S.unit?.rec) problems.push(`${where}: unit label on a pointer to ${f.target}`);
      if (k === "pointer" && L.kind === "txt" && !S.txt.some(t => t.rec === f.target)) problems.push(`${where}: no txt table of ${f.target} in the schema`);
      continue;
    }
    // A plain value: only a skip label (left out of the state, e.g. what names the game to the host)
    // or a scalar label (written, not compared).
    const L = labelOf(n, f);
    if (L && !SKIP_LABELS.includes(L.kind) && !SCALAR_LABELS.includes(L.kind)) problems.push(`${where}: a value takes only a skip or a scalar label`);
  }
}
if (S.unit) need(S.unit.rec);
// Union rules: the discriminator and the members exist.
for (const [key, w] of S.whens) {
  if (!used.has(key)) continue;
  const owner = [...recs.keys()].find(k => normName(k) === w.owner)!;
  const R = recs.get(owner)!;
  const f = R.fields.find(g => g.name === w.field)!;
  const U = recs.get(f.target!)!;
  if (w.on && !scalarPath(owner, w.on)) problems.push(`${key}: discriminator '${w.on}' is not a scalar field of ${w.owner}`);
  for (const c of w.cases) for (const m of c.members) if (!U.fields.some(g => g.name === m)) problems.push(`${key}: '${m}' is not a member of ${U.name}`);
}
if (problems.length) {
  const list = TODO ? problems : problems.slice(0, 40);
  fail(`the schema is incomplete (${problems.length}):\n  ` + list.join("\n  ") + (list.length < problems.length ? `\n  ... (--todo lists all)` : ""));
}
const unusedLabels = [...S.labels.keys(), ...S.whens.keys()].filter(k => !used.has(k));
if (unusedLabels.length) process.stderr.write(`replay-gen: note: ${unusedLabels.length} labels name no walked field: ${unusedLabels.slice(0, 12).join(", ")}${unusedLabels.length > 12 ? ", ..." : ""}\n`);

// ---------- emit ----------
const cxx = (n: string) => n.replace(/^(struct|class|union)\s+/, "");
const esc = (s: string) => s.replace(/\\/g, "\\\\").replace(/"/g, '\\"');
function fnv(s: string): bigint {
  let h = 0xcbf29ce484222325n;
  for (const b of Buffer.from(s)) { h ^= BigInt(b); h = (h * 0x100000001b3n) & 0xffffffffffffffffn; }
  return h;
}
// Scalar labels (unread) are left out: they change the compare, not what a log holds, so a log
// recorded before one was added is read as before.
// So are compare-only labels of an embedded record (identities).
const scalarLabelLine = (l: string) => { const w = l.split(/\s+/); return /^[^.\s]+\.\S+$/.test(w[0]) && (SCALAR_LABELS.includes(w[1] as Label["kind"]) || COMPARE_LABELS.includes(w[1] as Label["kind"])); };
// Packet masks (packet ... unwritten) likewise change only the compare of the outgoing packets.
const packetLine = (l: string) => /^packet\s/.test(l);
// So do 'unread' after a pointer's label (written as before, not compared) and used= on an own_array
// of pointers that are not walked (the slots past it are no state: a reader skips them whatever a
// log holds there, null or the stale pointer an older recorder wrote).
const compareOnly = (l: string) => /^[^.\s]+\.\S+\s/.test(l) ? l.replace(/\s+used=\S+/, "").replace(/\s+unread_if=\S+/, "").replace(/\s+unread$/, "").replace(/\s+stale$/, "") : l;
const normSchema = S.text.split("\n").map(l => l.replace(/#.*$/, "").trim()).filter(Boolean).filter(l => !scalarLabelLine(l) && !packetLine(l)).map(compareOnly).join("\n");

const rules: { w: When; owner: string; text: string }[] = [];
const out: string[] = [];
const shape: string[] = [];
const counts: Record<string, number> = {};
const bump = (k: string) => { counts[k] = (counts[k] || 0) + 1; };

out.push("// Generated by Redivivus/tools/replay-gen/replay-gen.ts from Redivivus/Replay/schema/game.schema.");
out.push("// Do not edit: change the schema and regenerate (the replay_gen_check test fails when this is stale).");
out.push("#include \"Redivivus/Replay/ReplaySchema.h\"");
out.push("#include \"Redivivus/Replay/ReplayHost.h\"");
out.push("");
for (const h of S.includes) out.push(`#include "${h}"`);
out.push("");
out.push("#include <stddef.h>");
out.push("");
out.push("#if defined(__clang__)");
out.push("#pragma clang diagnostic ignored \"-Winvalid-offsetof\"");
out.push("#elif defined(__GNUC__)");
out.push("#pragma GCC diagnostic ignored \"-Winvalid-offsetof\"");
out.push("#endif");
out.push("");
out.push("#define RP_OFF(T, m) ((uint32_t)offsetof(T, m))");
out.push("#define RP_SIZE(T, m) ((uint32_t)sizeof(((T *)nullptr)->m))");
out.push("");
out.push("namespace Replay {");
out.push("namespace {");
out.push("");
out.push("using F = FieldDesc;");
out.push("constexpr FieldKind kScalar = FieldKind::Scalar, kPointer = FieldKind::Pointer, kFunc = FieldKind::Func,");
out.push("    kStruct = FieldKind::Struct, kUnion = FieldKind::Union, kSkip = FieldKind::Skip;");
out.push("");

const labelCxx: Record<string, string> = {
  own: "Label::Own", own_array: "Label::OwnArray", link: "Label::Link", backref: "Label::Backref", unit: "Label::Unit",
  txt: "Label::Txt", func: "Label::Func", infra: "Label::Infra", client: "Label::Client", undefined: "Label::Undefined",
  unread: "Label::Unread",
};

const DATA_TABLES = "D2Common::ITEMS::Items::sgptDataTable";
const exprs: string[] = [];          // C++ length expressions, by index (Schema::pfnExpr)
const NOLEN = "{0, 0, {{0, 0, 0}, {0, 0, 0}}, 0}";
function lenCxx(T: string, L: Len | undefined, where: string): string {
  if (!L) return NOLEN;
  if (L.terms.length > 2) fail(`${where}: at most two length terms`);
  const terms = L.terms.map(t => {
    if ("const" in t) return `{0, 0, ${t.const}u}`;
    if ("expr" in t) {
      const e = t.expr.replace(/%i/g, "nIndex").replace(/\$/g, `((const ${T} *)pOwner)`);
      let i = exprs.indexOf(e);
      if (i < 0) { i = exprs.length; exprs.push(e); }
      return `{3, 4, ${i}u}`;
    }
    if (t.indexed) return `{2, (uint8_t)sizeof(((${T} *)nullptr)->${t.field}[0]), RP_OFF(${T}, ${t.field})}`;
    return `{1, (uint8_t)RP_SIZE(${T}, ${t.field}), RP_OFF(${T}, ${t.field})}`;
  });
  while (terms.length < 2) terms.push("{0, 0, 0}");
  return `{${L.terms.length}, ${L.cstr ? 1 : 0}, {${terms.join(", ")}}, ${L.div ?? 0}u}`;
}

const labelCxxAll: Record<string, string> = { ...labelCxx, ref: "Label::Ref", data: "Label::Data", asset: "Label::Asset" };
const assetKinds: string[] = [];     // asset kinds, by index (FieldDesc::nTxt of an asset pointer)
// The i686 layout of every field (FieldLayout32): offset, element size and pointee element size as
// expressions, evaluated by clang for i686 after the walk (evalConsts), and whether the scalar is signed.
const probe: string[] = [];
const layout32: { at: number; signed: boolean }[][] = [];
const usingLines: string[] = [];
const SIGNED = /^(signed char|char|short|int|long|long long|__int64)$/;
for (const e of synthetic.values()) out.push(`struct ${e.name} { ${cxx(e.target)} * p; };`);
if (synthetic.size) out.push("");

reach.forEach((n, ri) => {
  const R = recs.get(n)!;
  const T = `R${ri}`;
  const rows: string[] = [];
  const lay: { at: number; signed: boolean }[] = [];
  layout32.push(lay);
  for (const f of R.fields) {
    const k = elem(f);
    const count = f.kind === "array" ? f.count! : 1;
    const dims = (f.dims || []).concat([0, 0, 0]).slice(0, 3);
    if ((f.dims || []).length > 3) fail(`${n}.${f.name}: more than 3 dimensions`);
    const name = esc(f.name);
    const off = f.kind === "base" ? "0" : `RP_OFF(${T}, ${f.name})`;
    const size = f.kind === "base" ? `(uint32_t)sizeof(${cxx(f.target!)})` : `RP_SIZE(${T}, ${f.name}) / ${count}`;
    let kind = "kScalar", label = "Label::None", target = -1, tsize = "0", rule = -1, txt = -1, len = NOLEN;
    let poly = "-1, 0, 0, 0", first = 0, limit = NOLEN, cap = NOLEN, rowsAt = "0", rowLen = NOLEN, unread = 0, used = NOLEN, unreadIf = "", unreadBytes = 0;
    if (f.kind === "base" && (f.off.i686 !== 0 || f.off.x86_64 !== 0)) fail(`${n}: base ${f.target} not at offset 0`);
    if (f.kind === "vfptr") { kind = "kSkip"; label = "Label::Infra"; }
    else if (f.kind === "base" || k === "struct" || k === "union") {
      const L = S.labels.get(`${normName(n)}.${f.name}`);
      if (L && COMPARE_LABELS.includes(L.kind)) { unread = 3; bump(L.kind); }
      if (L && !COMPARE_LABELS.includes(L.kind)) { kind = "kSkip"; label = labelCxxAll[L.kind]; bump(L.kind); }
      else {
        kind = k === "union" ? "kUnion" : "kStruct";
        target = index.get(f.target!)!;
        const w = S.whens.get(`${normName(n)}.${f.name}`);
        if (k === "union" && w) { rule = rules.length; rules.push({ w, owner: n, text: "" }); bump("when"); }
        else if (k === "union" && holdsPtr(f.target!)) fail(`${n}.${f.name}: unreachable`);
      }
    } else if (!(k === "pointer" || k === "funcptr" || intPtr(f))) {
      const L = S.labels.get(`${normName(n)}.${f.name}`);
      if (L) { kind = SCALAR_LABELS.includes(L.kind) ? "kScalar" : "kSkip"; label = labelCxxAll[L.kind]; bump(L.kind); }
      if (L && L.kind === "unread" && L.unreadIf) {
        unread = 2;
        unreadIf = `, RP_OFF(${T}, ${L.unreadIf.field}), (uint8_t)RP_SIZE(${T}, ${L.unreadIf.field}), ${L.unreadIf.mask >>> 0}u, ${L.unreadIf.value >>> 0}u`;
      }
      if (L && L.kind === "unread" && L.bytes) unreadBytes = L.bytes;
    } else {
      const L = S.labels.get(`${normName(n)}.${f.name}`)!;
      label = labelCxxAll[L.kind];
      bump(L.kind);
      if (L.kind === "data") kind = "kScalar";
      else if (SKIP_LABELS.includes(L.kind)) kind = "kSkip";
      else if (k === "funcptr") kind = "kFunc";
      else {
        kind = "kPointer";
        const idx = "[0]".repeat(f.kind === "array" ? (f.dims || []).length : 0);
        if (L.of) { const sn = synthetic.get(`${L.of.kind}:${L.of.target ?? f.target!}`)!.name; target = index.get(sn)!; tsize = `(uint32_t)sizeof(${sn})`; }
        else if (L.as) { tsize = `(uint32_t)sizeof(${cxx(L.as)})`; if (recs.has(L.as)) target = index.get(L.as)!; }
        else if (WALK_LABELS.includes(L.kind) && isRecTarget(f)) { target = index.get(f.target!)!; tsize = `(uint32_t)sizeof(${cxx(f.target!)})`; }
        else if (f.target !== "void" && (WALK_LABELS.includes(L.kind))) tsize = `(uint32_t)sizeof(*(((${T} *)nullptr)->${f.name}${idx}))`;
        if (L.kind === "unit") target = index.get(S.unit!.rec)!;
        if (L.kind === "txt") txt = S.txt.findIndex(t => t.rec === f.target);
        if (L.kind === "asset") { txt = assetKinds.indexOf(L.asset!); if (txt < 0) { txt = assetKinds.length; assetKinds.push(L.asset!); } }
        if (L.len) len = lenCxx(T, L.len, `${n}.${f.name}`);
        if (L.poly) {
          const base = cxx(L.as ?? f.target!);
          poly = `${index.get(L.poly.ifSet)}, RP_OFF(${base}, ${L.poly.field}), (uint8_t)RP_SIZE(${base}, ${L.poly.field}), ${L.poly.mask}u`;
        }
        if (L.first !== undefined) first = L.first;
        if (L.limit) limit = lenCxx(T, L.limit, `${n}.${f.name}`);
        if (L.cap) cap = lenCxx(T, L.cap, `${n}.${f.name}`);
        if (L.rows) { rowsAt = `RP_OFF(${T}, ${L.rows.field})`; rowLen = lenCxx(T, L.rows.len, `${n}.${f.name}`); }
        if (L.unread) { unread = 1; bump("unread"); }
        if (L.unreadIf) {
          unread = 2;
          bump("unread");
          unreadIf = `, RP_OFF(${T}, ${L.unreadIf.field}), (uint8_t)RP_SIZE(${T}, ${L.unreadIf.field}), ${L.unreadIf.mask >>> 0}u, ${L.unreadIf.value >>> 0}u`;
        }
        if (L.used) used = lenCxx(T, L.used, `${n}.${f.name}`);
        if (L.stale) { unread = 4; bump("stale"); }
      }
    }
    lay.push({ at: probe.length, signed: kind === "kScalar" && label !== "Label::Data" && SIGNED.test(stripCv(f.kind === "array" ? classifyElem(f) : (f.target ?? ""))) });
    probe.push(off, size, tsize);
    rows.push(`    {"${name}", ${off}, ${size}, ${count}, {${dims.join(", ")}}, ${kind}, ${label}, ${target}, ${tsize}, ${rule}, ${txt}, ${len}, ${poly}, ${first}, ${limit}, ${cap}, ${rowsAt}, ${rowLen}${unread || used !== NOLEN || unreadBytes ? `, ${unread}, ${used}${unreadIf || (unreadBytes ? ", 0, 0, 0u, 0u" : "")}${unreadBytes ? `, ${unreadBytes}` : ""}` : ""}},`);
    // A scalar label changes the compare, not what is written: the shape (and the hash a log is
    // read by) names such a field as a plain scalar.
    shape.push(`${n}.${f.name}:${kind}:${label === "Label::Unread" ? "Label::None" : label}:${target}:${count}`);
  }
  if (!rows.length) rows.push(`    {"<empty>", 0, 0, 0, {0, 0, 0}, kSkip, Label::None, -1, 0, -1, -1, ${NOLEN}, -1, 0, 0, 0, 0, ${NOLEN}, ${NOLEN}, 0, ${NOLEN}},`);
  out.push(`// ${ri}: ${n} (i686 ${R.size.i686}, x86_64 ${R.size.x86_64})`);
  out.splice(out.length - 1, 0, `using R${ri} = ${cxx(n)};`);
  usingLines.push(`using R${ri} = ${cxx(n)};`);
  out.push(`const F kFields${ri}[] = {`);
  out.push(...rows);
  out.push("};");
  if (R.size.i686 !== undefined) {
    out.push("#if defined(_WIN32) && defined(__i386__)");
    out.push(`static_assert(sizeof(${T}) == ${R.size.i686}, "${esc(n)}: the i686 layout moved; regenerate the replay schema");`);
    out.push("#endif");
  }
  out.push("");
});

rules.forEach((r, i) => {
  const R = recs.get(r.owner)!;
  const f = R.fields.find(g => g.name === r.w.field)!;
  const U = recs.get(f.target!)!;
  const cs = r.w.cases.flatMap(c => c.values.map(v => {
    const ix = c.members.map(m => U.fields.findIndex(g => g.name === m)).sort((a, b) => a - b);
    for (let j = 1; j < ix.length; j++) if (ix[j] !== ix[j - 1] + 1) fail(`${r.owner}.${r.w.field}: members ${c.members.join("+")} are not adjacent`);
    return `{${v}, ${ix[0]}, ${ix[ix.length - 1]}}`;
  }));
  out.push(`const UnionCase kCases${i}[] = {${cs.join(", ")}};  // ${r.owner}.${r.w.field}`);
});
out.push("");
const recSize32At = probe.length;
for (const n of reach) probe.push(`sizeof(${cxx(n)})`);
const txtSize32At = probe.length;
for (const t of S.txt) probe.push(`sizeof(${cxx(t.rec)})`);
const prelude = [
  ...S.includes.map(h => `#include "${h}"`), "#include <stddef.h>", "#include <stdint.h>",
  "#pragma clang diagnostic ignored \"-Winvalid-offsetof\"",
  "#define RP_OFF(T, m) ((uint32_t)offsetof(T, m))", "#define RP_SIZE(T, m) ((uint32_t)sizeof(((T *)nullptr)->m))",
  ...[...synthetic.values()].map(e => `struct ${e.name} { ${cxx(e.target)} * p; };`), ...usingLines,
].join("\n");
const c32 = evalConsts("i686", prelude, probe, { clang: CLANG, sysrootPrefix: SYSROOT, src: SRC, workDir: work, defines: S.defines });
if (!c32.ok) fail(`the i686 layout values do not compile:\n${c32.err}`);
const v32 = c32.values;
reach.forEach((n, ri) => {
  out.push(`const FieldLayout32 kLayout32_${ri}[] = {`);
  const lay = layout32[ri];
  if (!lay.length) out.push("    {0, 0, 0, 0},");
  for (const l of lay) out.push(`    {${v32[l.at]}, ${v32[l.at + 1]}, ${v32[l.at + 2]}, ${l.signed ? 1 : 0}},`);
  out.push("};");
});
out.push("");
out.push("const RecordDesc kRecords[] = {");
reach.forEach((n, ri) => {
  const R = recs.get(n)!;
  const flags = [S.always.has(n) ? "kRecordAlways" : "", R.tag === "union" ? "kRecordUnion" : ""].filter(Boolean).join(" | ") || "0";
  const nf = Math.max(1, R.fields.length);
  out.push(`    {"${esc(n)}", (uint32_t)sizeof(${cxx(n)}), kFields${ri}, ${R.fields.length ? nf : 0}, (uint8_t)(${flags}), kLayout32_${ri}, ${v32[recSize32At + ri]}u},`);
});
out.push("};");
out.push("");
out.push("const UnionRule kRules[] = {");
rules.forEach((r, i) => {
  const T = `R${index.get(r.owner)}`;
  out.push(`    {"${esc(r.w.on || "always")}", ${r.w.on ? `RP_OFF(${T}, ${r.w.on})` : "0"}, ${r.w.on ? `(uint8_t)RP_SIZE(${T}, ${r.w.on})` : "0"}, ${r.w.otherwise === "raw" ? 1 : 0}, kCases${i}, ${r.w.cases.reduce((a, c) => a + c.values.length, 0)}},`);
});
if (!rules.length) out.push("    {\"\", 0, 0, 0, nullptr, 0},");
out.push("};");
out.push("");
out.push("const TxtTableDesc kTxt[] = {");
S.txt.forEach((t, i) => out.push(`    {"${esc(t.name)}", "${esc(t.rec)}", (uint32_t)sizeof(${cxx(t.rec)}), ${v32[txtSize32At + i]}u},`));
if (!S.txt.length) out.push("    {\"\", \"\", 0, 0},");
out.push("};");
out.push("");
out.push(`const char * const kAssetKinds[] = {${assetKinds.map(k => `"${k}"`).join(", ") || "nullptr"}};`);
out.push("");
out.push("uint32_t Expr(uint32_t nExpr, uint32_t nIndex, const void * pOwner) {");
out.push("    (void)nIndex;");
out.push("    (void)pOwner;");
out.push("    switch (nExpr) {");
// The schema names D2Common's data tables by the tree's global; a host that is not this tree
// (the recorder DLL) gives them through ReplayHost.h, so the expressions ask the host.
exprs.forEach((e, i) => {
  if (!e.includes(DATA_TABLES)) return out.push(`    case ${i}: return (uint32_t)(${e});`);
  out.push(`    case ${i}: {`);
  out.push(`        const D2DataTableTxtStrc * pTables = (const D2DataTableTxtStrc *)HostDataTables();`);
  out.push(`        return pTables ? (uint32_t)(${e.split(DATA_TABLES).join("pTables")}) : 0;`);
  out.push(`    }`);
});
out.push("    default: return 0;");
out.push("    }");
out.push("}");
out.push("");
out.push("void UnitKey(const void * pUnit, uint32_t * pnType, uint32_t * pnGuid) {");
if (S.unit) {
  out.push(`    const ${cxx(S.unit.rec)} * p = (const ${cxx(S.unit.rec)} *)pUnit;`);
  out.push(`    *pnType = (uint32_t)p->${S.unit.type};`);
  out.push(`    *pnGuid = (uint32_t)p->${S.unit.guid};`);
} else out.push("    (void)pUnit; *pnType = 0; *pnGuid = 0;");
out.push("}");
out.push("");
out.push("}  // namespace");
out.push("");
const hash = fnv(`v${GENERATOR_VERSION}\n${normSchema}\n${shape.join("\n")}`);
// The hash this schema had before own arrays could be laid out in rows (rows=): a log recorded then
// wrote each such window as the elements that follow its start, and is read as such (ReplaySession.h).
const hashBeforeRows = fnv(`v${GENERATOR_VERSION}\n${normSchema.replace(/ rows=\S+/g, "")}\n${shape.join("\n")}`);
out.push("const Schema & GeneratedSchema() {");
out.push("    static const Schema s = {");
out.push(`        kRecords, ${reach.length}, kRules, ${rules.length}, kTxt, ${S.txt.length}, ${index.get(S.root)}, ${S.unit ? index.get(S.unit.rec) : -1},`);
out.push(`        0x${hash.toString(16).padStart(16, "0")}ull, HostTxtRange, UnitKey, Expr, kAssetKinds, ${assetKinds.length},`);
out.push(`        0x${hashBeforeRows.toString(16).padStart(16, "0")}ull};`);
out.push("    return s;");
out.push("}");
out.push("");
// The outgoing packet bytes 1.14d never writes (packet ... unwritten), by opcode.
out.push("const PacketMask * PacketMasks(uint32_t * pnCount) {");
if (S.packets.length) {
  const masks = [...S.packets].sort((x, y) => x.opcode - y.opcode || (x.when?.at ?? 0) - (y.when?.at ?? 0) || (x.when?.value ?? 0) - (y.when?.value ?? 0) || x.first - y.first);
  out.push("    static const PacketMask a[] = {");
  for (const m of masks) {
    out.push(`        {0x${m.opcode.toString(16).padStart(2, "0")}, ${m.kind === "bytes" ? "PacketMask::kBytes" : "PacketMask::kAfterNul"}, ${m.first}, ${m.last}, ${m.when ? m.when.at : 0}, ${m.when ? "0x" + m.when.value.toString(16).padStart(2, "0") : 0}},`);
  }
  out.push("    };");
  out.push(`    *pnCount = ${masks.length};`);
  out.push("    return a;");
} else {
  out.push("    *pnCount = 0;");
  out.push("    return nullptr;");
}
out.push("}");
out.push("");
out.push("}  // namespace Replay");
out.push("");
const text = out.join("\n");

// ---------- the function table and the tree's host ----------
const fns = takenFunctions(SRC);
const hex8 = (n: number) => "0x" + n.toString(16).padStart(8, "0");
const fo: string[] = [];
fo.push("// Generated by Redivivus/tools/replay-gen/replay-gen.ts (functions.ts) from the server modules' sources and maps.");
fo.push("// Do not edit: regenerate (the replay_gen_check test fails when this is stale).");
fo.push("//");
fo.push("// The functions a code-pointer field of the replay schema can hold, by 1.14d Game.exe address.");
fo.push("#include \"Redivivus/Replay/ReplayHost.h\"");
fo.push("");
fo.push("namespace Replay {");
fo.push("namespace {");
fo.push("");
fo.push("const FunctionName kFunctions[] = {");
for (const f of fns) fo.push(`    {"${esc(f.name)}", ${hex8(f.address)}},`);
fo.push("};");
fo.push("");
fo.push("}  // namespace");
fo.push("");
fo.push("const FunctionName * Functions(uint32_t * pnCount) {");
fo.push(`    *pnCount = ${fns.length};`);
fo.push("    return kFunctions;");
fo.push("}");
fo.push("");
fo.push("}  // namespace Replay");
fo.push("");
const textFuncs = fo.join("\n");

const to: string[] = [];
to.push("// Generated by Redivivus/tools/replay-gen/replay-gen.ts from Redivivus/Replay/schema/game.schema and functions.ts.");
to.push("// Do not edit: change the schema and regenerate (the replay_gen_check test fails when this is stale).");
to.push("//");
to.push("// This tree's side of the host environment (Redivivus/Replay/ReplayTreeHost.h): where its txt");
to.push("// tables are, and its function for each 1.14d address of the function table.");
to.push("#include \"Redivivus/Replay/ReplayTreeHost.h\"");
to.push("");
for (const h of [...S.includes, ...S.codeIncludes]) to.push(`#include "${h}"`);
for (const h of [...new Set(fns.map(f => f.header))].sort()) if (![...S.includes, ...S.codeIncludes].includes(h)) to.push(`#include "${h}"`);
to.push("");
to.push("namespace Replay {");
to.push("");
to.push("bool TreeTxtRange(uint32_t nTable, const void ** ppBase, uint32_t * pnCount) {");
to.push("    switch (nTable) {");
S.txt.forEach((t, i) => {
  to.push(`    case ${i}: {`);
  to.push(`        const void * pBase = (const void *)(${t.base});`);
  to.push(`        if (!pBase) return false;`);
  to.push(`        *ppBase = pBase;`);
  to.push(`        *pnCount = (uint32_t)(${t.count});`);
  to.push(`        return true;`);
  to.push(`    }`);
});
to.push("    default: return false;");
to.push("    }");
to.push("}");
to.push("");
to.push(`const void * TreeDataTables() {`);
to.push(`    return ${DATA_TABLES};`);
to.push("}");
to.push("");
to.push("namespace {");
to.push("");
to.push("const TreeFunction kTreeFunctions[] = {");
for (const f of fns) to.push(`    {reinterpret_cast<const void *>(&::${f.name}), ${hex8(f.address)}},`);
to.push("};");
to.push("");
to.push("}  // namespace");
to.push("");
to.push("const TreeFunction * TreeFunctions(uint32_t * pnCount) {");
to.push(`    *pnCount = ${fns.length};`);
to.push("    return kTreeFunctions;");
to.push("}");
to.push("");
to.push("}  // namespace Replay");
to.push("");
const textTree = to.join("\n");
const outputs: [string, string][] = [[OUT, text], [OUT_FUNCS, textFuncs], [OUT_TREE, textTree]];

const summary = `${reach.length} records, ${reach.reduce((a, n) => a + recs.get(n)!.fields.length, 0)} fields, ${rules.length} union rules; labels: ` +
  Object.entries(counts).sort().map(([k, v]) => `${k} ${v}`).join(", ");
if (CHECK) {
  for (const [path, body] of outputs) {
    const cur = existsSync(path) ? readFileSync(path, "utf8") : "";
    if (cur !== body) {
      const a = cur.split("\n"), b = body.split("\n");
      let i = 0; while (i < a.length && i < b.length && a[i] === b[i]) i++;
      fail(`${path} is stale: first difference at line ${i + 1}\n  committed: ${a[i] ?? "<end>"}\n  generated: ${b[i] ?? "<end>"}\nregenerate with: node --experimental-strip-types Redivivus/tools/replay-gen/replay-gen.ts`);
    }
  }
  console.log(`replay-gen: ${OUT} is current (${summary}; ${fns.length} functions)`);
} else {
  mkdirSync(dirname(OUT), { recursive: true });
  for (const [path, body] of outputs) writeFileSync(path, body);
  console.log(`replay-gen: wrote ${OUT} (${summary}; ${fns.length} functions)`);
}
