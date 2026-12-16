// Redivivus' own code, not recovered from any Blizzard binary.
//
// The replay schema file (Redivivus/Replay/schema/game.schema): its parser. The format is
// described at the top of that file.

import { readFileSync } from "node:fs";

export type LabelKind = "own" | "own_array" | "link" | "backref" | "unit" | "txt" | "func" | "ref" | "data" | "asset" | "infra" | "client" | "undefined" | "unread" | "identities";
export const ALL_LABELS: LabelKind[] = ["own", "own_array", "link", "backref", "unit", "txt", "func", "ref", "data", "asset", "infra", "client", "undefined", "unread", "identities"];
export const WALK_LABELS: LabelKind[] = ["own", "own_array", "link", "backref"];
export const SKIP_LABELS: LabelKind[] = ["infra", "client", "undefined"];
// Labels of a scalar field: written as it is, and left out of the compare (unread: a field 1.14d
// never reads and leaves uninitialised, so its bytes are whatever the allocator held).
export const SCALAR_LABELS: LabelKind[] = ["unread"];
// Labels of an embedded record that change only the compare (identities: its own_array cells hold
// pointers as ints, compared by which cells name the same thing).
export const COMPARE_LABELS: LabelKind[] = ["identities"];

// A length factor: a constant, a sibling field (field[i]: element i of a sibling array, i the index
// of the pointer in its array), or a C++ expression evaluated when the snapshot is taken (%i the
// pointer's index, $ the record holding the pointer).
export type LenTerm = { const: number } | { field: string; indexed?: boolean } | { expr: string };
export interface Len { cstr?: boolean; terms: LenTerm[]; div?: number }   // product of the terms, over div rounded up
// poly: the pointee's record is picked by a flag of it: (field & mask) != 0 -> ifSet, else the
// pointer's own (or 'as') record. of: own_array of pointers, each element labelled so.
export interface Poly { field: string; mask: number; ifSet: string }
// rows: an own_array laid out in rows (a window into a larger grid): field is the record's array of
// row starts (element offsets from the pointer, one per row), len the elements of one row.
export interface Rows { field: string; len: Len }
export interface Label { kind: LabelKind; asset?: string; len?: Len; as?: string; of?: { kind: LabelKind; target?: string }; poly?: Poly; first?: number; limit?: Len; cap?: Len; rows?: Rows; used?: Len; unread?: boolean; stale?: boolean; bytes?: number; unreadIf?: { field: string; mask: number; value: number }; line: number; note: string }
export interface Case { values: number[]; members: string[] }
// packet <opcode> [when <offset>=<value>] unwritten <spec>: bytes of an outgoing packet 1.14d never
// writes before it sends it (a stack buffer queued at a fixed size larger than what it fills), for
// every packet of the opcode or only those whose byte at offset holds value (a sub-type). spec:
// offsets and ranges (2,10 or 3-6), or after_nul=<first>-<last>: the string at first..last, the
// bytes after its NUL.
export interface PacketMask { opcode: number; when?: { at: number; value: number }; kind: "bytes" | "after_nul"; first: number; last: number; line: number; note: string }
export interface When { owner: string; field: string; on: string; cases: Case[]; otherwise: "skip" | "raw"; line: number }
export interface TxtTable { rec: string; name: string; base: string; count: string; line: number }
export interface UnitKey { rec: string; type: string; guid: string }

export interface Schema {
  text: string;
  includes: string[];
  codeIncludes: string[];               // headers only the generated code includes (for the txt expressions)
  defines: string[];
  root: string;
  labels: Map<string, Label>;          // "Rec.field"
  whens: Map<string, When>;            // "Rec.field"
  txt: TxtTable[];
  unit?: UnitKey;
  always: Set<string>;
  packets: PacketMask[];
}

export class SchemaError extends Error {}

// A record name as the schema spells it: template arguments without spaces or struct/class/union
// (TSLink<SGAMEDATA> for clang's TSLink<struct SGAMEDATA>).
export const normName = (n: string) => n.replace(/<[^>]*>/g, m => m.replace(/\b(struct|class|union)\s+/g, "").replace(/\s+/g, ""));

function parseLen(s: string, line: number): Len {
  if (s === "cstr") return { cstr: true, terms: [] };
  let div: number | undefined;
  const dm = s.match(/^(.*)\/(0x[0-9a-fA-F]+|\d+)$/);
  if (dm) { s = dm[1]; div = Number(dm[2]); if (!div) throw new SchemaError(`line ${line}: length divided by zero`); }
  const terms: LenTerm[] = s.split("*").map(t => t.trim()).map(t => {
    if (/^(0x[0-9a-fA-F]+|\d+)$/.test(t)) return { const: Number(t) };
    if (t.startsWith("@")) return { expr: t.slice(1) };
    if (t.endsWith("[i]")) return { field: t.slice(0, -3), indexed: true };
    return { field: t };
  });
  for (const t of terms) if ("field" in t && !/^[A-Za-z_][\w.]*$/.test(t.field)) throw new SchemaError(`line ${line}: bad length term '${t.field}'`);
  return div ? { terms, div } : { terms };
}

export function parseSchema(path: string): Schema {
  const text = readFileSync(path, "utf8");
  const s: Schema = { text, includes: [], codeIncludes: [], defines: [], root: "", labels: new Map(), whens: new Map(), txt: [], always: new Set(), packets: [] };
  text.split("\n").forEach((raw, i) => {
    const line = i + 1;
    const hash = raw.indexOf("#");
    const note = hash >= 0 ? raw.slice(hash + 1).trim() : "";
    const body = normName((hash >= 0 ? raw.slice(0, hash) : raw).trim());
    if (!body) return;
    const words = body.split(/\s+/);
    const dup = (m: Map<string, unknown>, k: string) => { if (m.has(k)) throw new SchemaError(`line ${line}: ${k} given twice`); };
    switch (words[0]) {
      case "include": s.includes.push(words[1].replace(/^"|"$/g, "")); return;
      case "codeinclude": s.codeIncludes.push(words[1].replace(/^"|"$/g, "")); return;
      case "define": s.defines.push(words[1]); return;
      case "root": s.root = words[1]; return;
      case "always": s.always.add(words[1]); return;
      case "unit": {
        const kv = Object.fromEntries(words.slice(2).map(w => w.split("=")));
        if (!kv.type || !kv.guid) throw new SchemaError(`line ${line}: unit needs type= and guid=`);
        s.unit = { rec: words[1], type: kv.type, guid: kv.guid };
        return;
      }
      case "txt": {
        const parts = body.slice(3).split("|").map(p => p.trim());
        const [rec, name] = parts[0].split(/\s+/);
        if (parts.length !== 3 || !rec || !name) throw new SchemaError(`line ${line}: txt <Rec> <name> | <base> | <count>`);
        s.txt.push({ rec, name, base: parts[1], count: parts[2], line });
        return;
      }
      case "packet": {
        const num = (t: string) => /^(0x[0-9a-fA-F]+|\d+)$/.test(t) ? Number(t) : NaN;
        const op = num(words[1] ?? "");
        let when: PacketMask["when"];
        if (words[2] === "when") {
          const m = (words[3] ?? "").match(/^(\w+)=(\w+)$/);
          const at = m ? num(m[1]) : NaN, value = m ? num(m[2]) : NaN;
          if (!(at >= 1 && at < 0x204 && value >= 0 && value < 0x100)) throw new SchemaError(`line ${line}: when <offset>=<byte value>`);
          when = { at, value };
          words.splice(2, 2);
        }
        if (!(op >= 0 && op < 0x100) || words[2] !== "unwritten" || words.length !== 4) {
          throw new SchemaError(`line ${line}: packet <opcode> [when <offset>=<value>] unwritten <offsets | after_nul=<first>-<last>>`);
        }
        if (!note) throw new SchemaError(`line ${line}: packet ${words[1]} needs its evidence after #`);
        const add = (kind: PacketMask["kind"], first: number, last: number) => {
          if (!(first >= 0 && last >= first && last < 0x204)) throw new SchemaError(`line ${line}: bad range ${first}-${last}`);
          s.packets.push({ opcode: op, when, kind, first, last, line, note });
        };
        const nul = words[3].match(/^after_nul=(\w+)-(\w+)$/);
        if (nul) { add("after_nul", num(nul[1]), num(nul[2])); return; }
        for (const part of words[3].split(",")) {
          const [a, b] = part.split("-");
          add("bytes", num(a), b === undefined ? num(a) : num(b));
        }
        return;
      }
      case "when": {
        // when Rec.field on <disc> v[,v]->member[+member] ... [else=skip|raw]
        // when Rec.field always <member>[+<member>]
        const key = words[1];
        const dot = key.indexOf(".");
        if (dot >= 0 && words[2] === "always" && words.length === 4) {
          dup(s.whens, key);
          s.whens.set(key, { owner: key.slice(0, dot), field: key.slice(dot + 1), on: "", cases: [{ values: [0], members: words[3].split("+") }], otherwise: "skip", line });
          return;
        }
        if (dot < 0 || words[2] !== "on") throw new SchemaError(`line ${line}: when Rec.field on <field> v->member ... (or always <member>)`);
        dup(s.whens, key);
        const w: When = { owner: key.slice(0, dot), field: key.slice(dot + 1), on: words[3], cases: [], otherwise: "skip", line };
        for (const c of words.slice(4)) {
          if (c.startsWith("else=")) {
            const v = c.slice(5);
            if (v !== "skip" && v !== "raw") throw new SchemaError(`line ${line}: else=skip or else=raw`);
            w.otherwise = v; continue;
          }
          const m = c.match(/^([-\w,]+)->([\w.+]+)$/);
          if (!m) throw new SchemaError(`line ${line}: bad case '${c}'`);
          w.cases.push({ values: m[1].split(",").map(Number), members: m[2].split("+") });
        }
        s.whens.set(key, w);
        return;
      }
    }
    // Rec.field <label> [len=...] [as <type>]
    const key = words[0];
    if (!/^[^.\s]+\.[^\s]+$/.test(key)) throw new SchemaError(`line ${line}: unknown line '${body}'`);
    dup(s.labels, key);
    const kind = words[1] as LabelKind;
    if (!ALL_LABELS.includes(kind)) throw new SchemaError(`line ${line}: unknown label '${words[1]}'`);
    const L: Label = { kind, line, note };
    // C++ expressions (len=@...) may hold spaces: the options are split on the words that start them.
    if (kind === "asset") {
      if (!/^\w+$/.test(words[2] ?? "")) throw new SchemaError(`line ${line}: asset <kind>`);
      L.asset = words[2];
      words.splice(2, 1);
    }
    const rest = words.slice(2).join(" ").split(/\s+(?=(?:len|limit|first|poly|cap|rows|used|unread_if|bytes)=|of\s|as\s|unread$|stale$)/);
    for (const w of rest.filter(Boolean)) {
      if (w.startsWith("len=")) L.len = parseLen(w.slice(4), line);
      else if (w.startsWith("limit=")) L.limit = parseLen(w.slice(6), line);
      else if (w.startsWith("cap=")) L.cap = parseLen(w.slice(4), line);
      else if (w.startsWith("used=")) L.used = parseLen(w.slice(5), line);
      else if (w === "unread") L.unread = true;
      else if (w === "stale") L.stale = true;
      else if (w.startsWith("bytes=")) {
        // bytes=<first>-<last> (or one byte): of each element of a scalar labelled unread.
        const m = w.slice(6).match(/^(\d)(?:-(\d))?$/);
        if (!m) throw new SchemaError(`line ${line}: bytes=<first>-<last>`);
        const a = Number(m[1]), b = m[2] === undefined ? a : Number(m[2]);
        if (b < a || b > 7) throw new SchemaError(`line ${line}: bytes=<first>-<last>, 0..7`);
        L.bytes = 0;
        for (let i = a; i <= b; i++) L.bytes |= 1 << i;
      }
      else if (w.startsWith("unread_if=")) {
        // <field>&<mask>: those bits set; <field>=<value>: the whole field equal.
        const m = w.slice(10).match(/^([A-Za-z_]\w*)([&=])(0x[0-9a-fA-F]+|\d+)$/);
        if (!m) throw new SchemaError(`line ${line}: unread_if=<field>&<mask> or <field>=<value>`);
        const v = Number(m[3]);
        L.unreadIf = m[2] === "&" ? { field: m[1], mask: v, value: v } : { field: m[1], mask: 0xffffffff, value: v };
      }
      else if (w.startsWith("first=")) L.first = Number(w.slice(6));
      else if (w.startsWith("rows=")) {
        const m = w.slice(5).match(/^([A-Za-z_]\w*):(.+)$/);
        if (!m) throw new SchemaError(`line ${line}: rows=<row starts field>:<row length>`);
        L.rows = { field: m[1], len: parseLen(m[2], line) };
      }
      else if (w.startsWith("poly=")) {
        const m = w.slice(5).match(/^([\w.]+)&(0x[0-9a-fA-F]+|\d+):(\S+)$/);
        if (!m) throw new SchemaError(`line ${line}: poly=<field>&<mask>:<Record>`);
        L.poly = { field: m[1], mask: Number(m[2]), ifSet: m[3] };
      } else if (w.startsWith("of ")) {
        const [k, t] = w.slice(3).trim().split(/\s+/);
        if (!ALL_LABELS.includes(k as LabelKind)) throw new SchemaError(`line ${line}: of <label>`);
        L.of = { kind: k as LabelKind, target: t };
      } else if (w.startsWith("as ")) L.as = w.slice(3).trim();
      else throw new SchemaError(`line ${line}: unexpected '${w}'`);
    }
    if (kind === "own_array" && !L.len) throw new SchemaError(`line ${line}: own_array needs len=`);
    if (L.rows && kind !== "own_array") throw new SchemaError(`line ${line}: rows= needs own_array`);
    if (L.used && (kind !== "own_array" || (L.of && WALK_LABELS.includes(L.of.kind)) || L.rows))
      throw new SchemaError(`line ${line}: used= needs an own_array of records or of pointers that are not walked`);
    if (L.unread && L.unreadIf) throw new SchemaError(`line ${line}: unread or unread_if=, not both`);
    if (kind === "unread" && L.unread) throw new SchemaError(`line ${line}: unread twice`);
    if ((L.unread || (L.unreadIf && kind !== "unread")) && (WALK_LABELS.includes(kind) || SKIP_LABELS.includes(kind) || kind === "data" || kind === "unread"))
      throw new SchemaError(`line ${line}: unread after a label needs a pointer that is written and not walked (ref, unit, txt, asset, func)`);
    if (L.bytes !== undefined && kind !== "unread") throw new SchemaError(`line ${line}: bytes= needs the scalar label unread`);
    if (L.stale && ((kind !== "ref" && kind !== "unit") || L.unread || L.unreadIf)) throw new SchemaError(`line ${line}: stale needs a ref or a unit, without unread`);
    if (!note && !SKIP_LABELS.includes(kind)) throw new SchemaError(`line ${line}: ${key} needs its evidence after '#'`);
    s.labels.set(key, L);
  });
  if (!s.root) throw new SchemaError("no root");
  return s;
}
