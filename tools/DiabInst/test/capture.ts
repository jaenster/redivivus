// capture.ts: what a run left behind, as text tables compare.ts can diff. Everything is a difference
// against the base prefix the run started from, so a table lists exactly what the program changed.
import { readdirSync, lstatSync, readFileSync, existsSync, mkdirSync, copyFileSync, writeFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { createHash } from 'node:crypto';

export type Entry = { dir: boolean; size: number; mtimeMs: number; mode: number };
export const sha256 = (p: string) => createHash('sha256').update(readFileSync(p)).digest('hex');

// every file and directory under root, keyed by its Windows-style relative path; `skip` names
// top-level entries to leave out (the harness's own C:\h)
export const scan = (root: string, skip: string[] = []) => {
  const m = new Map<string, Entry>();
  const walk = (d: string, rel: string) => {
    for (const e of readdirSync(d)) {
      if (!rel && skip.includes(e)) continue;
      const p = join(d, e), r = rel ? rel + '\\' + e : e;
      const st = lstatSync(p);
      if (st.isSymbolicLink()) { m.set(r, { dir: false, size: -1, mtimeMs: 0, mode: 0 }); continue; }
      m.set(r, { dir: st.isDirectory(), size: st.isDirectory() ? 0 : st.size, mtimeMs: st.mtimeMs, mode: st.mode & 0o777 });
      if (st.isDirectory()) walk(p, r);
    }
  };
  walk(root, '');
  return m;
};

const unix = (root: string, rel: string) => join(root, ...rel.split('\\'));

// files.tsv: A(dded), M(odified), D(eleted) against the base; times written during the run are
// shown as <run>, older ones (the CD's, kept by a copy) exactly
export const fileDiff = (baseRoot: string, base: Map<string, Entry>, runRoot: string, now: Map<string, Entry>, t0: number, t1: number) => {
  const rows: string[] = [];
  const changed: string[] = [];
  const t = (e: Entry) => (e.mtimeMs >= t0 - 2000 && e.mtimeMs <= t1 + 2000) ? '<run>' : new Date(e.mtimeMs).toISOString();
  const ro = (e: Entry) => (e.mode & 0o200) ? 'rw' : 'ro';
  for (const [p, e] of [...now].sort((a, b) => a[0].localeCompare(b[0]))) {
    const b = base.get(p);
    if (e.dir) {
      if (!b || !b.dir) rows.push(['A', 'C:\\' + p + '\\', '', '', '', ''].join('\t'));
      continue;
    }
    if (b && !b.dir && b.size === e.size && b.mtimeMs === e.mtimeMs) continue;
    const h = e.size < 0 ? 'symlink' : sha256(unix(runRoot, p));
    if (b && !b.dir && b.size === e.size && b.size >= 0 && sha256(unix(baseRoot, p)) === h) continue; // touched, same bytes
    rows.push([b ? 'M' : 'A', 'C:\\' + p, String(e.size), t(e), ro(e), h].join('\t'));
    changed.push(p);
  }
  for (const [p, b] of [...base].sort((a, b) => a[0].localeCompare(b[0]))) {
    if (!now.has(p)) rows.push(['D', 'C:\\' + p + (b.dir ? '\\' : ''), '', '', '', ''].join('\t'));
  }
  return { rows, changed };
};

// keep a copy of the small changed files, so a byte difference can be looked at
export const keepSmall = (runRoot: string, changed: string[], dest: string, limit = 128 << 10) => {
  for (const p of changed) {
    const src = unix(runRoot, p);
    const st = lstatSync(src);
    if (!st.isFile() || st.size > limit) continue;
    const d = join(dest, ...p.split('\\'));
    mkdirSync(dirname(d), { recursive: true });
    copyFileSync(src, d);
  }
};

// ---------------------------------------------------------------- registry
// wine's system.reg / user.reg: [key] stamp, then "name"=value lines (continued with a trailing \)
export type Reg = Map<string, Map<string, string>>;
export const readReg = (file: string, hive: string): Reg => {
  const r: Reg = new Map();
  if (!existsSync(file)) return r;
  const lines = readFileSync(file, 'utf8').split('\n');
  let cur: Map<string, string> | null = null;
  for (let i = 0; i < lines.length; i++) {
    let l = lines[i];
    while (l.endsWith('\\') && !l.startsWith('[') && i + 1 < lines.length) l = l.slice(0, -1) + lines[++i].trim();
    if (l.startsWith('[')) {
      const k = l.slice(1, l.lastIndexOf(']')).replace(/\\\\/g, '\\');
      cur = new Map();
      r.set(hive + '\\' + k, cur);
    } else if (cur && (l.startsWith('"') || l.startsWith('@'))) {
      const m = l.match(/^(@|"(?:[^"\\]|\\.)*")=(.*)$/);
      if (m) cur.set(m[1], m[2]);
    }
  }
  return r;
};

// Left out: what wine itself writes about the host machine when any program starts (device
// enumeration, audio endpoints, driver dates). It is not the program's doing, it names the owner's
// hardware, and it varies with what is plugged in.
export const REG_IGNORED = [/^HKLM\\System\\/i, /^HKLM\\Hardware\\/i, /^HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\/i, /^HKCU\\Software\\Wine\\Drivers\\/i];

// wine writes a key with no values only when it has no subkeys either, so a key is "there" when it
// or any key below it is listed
const implied = (r: Reg) => { const s = new Set<string>(); for (const k of r.keys()) { const p = k.split('\\'); for (let i = 1; i <= p.length; i++) s.add(p.slice(0, i).join('\\')); } return s; };

export const regDiff = (base: Reg, now: Reg) => {
  const rows: string[] = [];
  const ia = implied(base), ib = implied(now);
  const keys = [...new Set([...ia, ...ib])].filter(k => !REG_IGNORED.some(re => re.test(k))).sort();
  for (const k of keys) {
    const a = base.get(k), b = now.get(k);
    if (!ib.has(k)) { rows.push(['D', k, '', ''].join('\t')); continue; }
    if (!ia.has(k)) rows.push(['A', k, '', ''].join('\t'));
    for (const n of [...new Set([...(a?.keys() ?? []), ...(b?.keys() ?? [])])].sort()) {
      const va = a?.get(n), vb = b?.get(n);
      if (va === vb) continue;
      rows.push([vb === undefined ? 'D' : va === undefined ? 'A' : 'M', k, n, vb ?? va ?? ''].join('\t'));
    }
  }
  return rows;
};

// ---------------------------------------------------------------- shell links
// [MS-SHLLINK]: header, optional ID list, LinkInfo (local base path), string data
export const parseLnk = (buf: Buffer) => {
  const out: Record<string, string> = {};
  if (buf.length < 0x4c || buf.readUInt32LE(0) !== 0x4c) return { error: 'not a shell link' };
  const flags = buf.readUInt32LE(0x14);
  out.flags = flags.toString(16);
  out.attributes = buf.readUInt32LE(0x18).toString(16);
  out.fileSize = String(buf.readUInt32LE(0x34));
  out.iconIndex = String(buf.readInt32LE(0x38));
  out.showCommand = String(buf.readUInt32LE(0x3c));
  out.hotKey = buf.readUInt16LE(0x40).toString(16);
  let o = 0x4c;
  if (flags & 1) { out.idListSize = String(buf.readUInt16LE(o)); o += 2 + buf.readUInt16LE(o); }
  if (flags & 2) {
    const size = buf.readUInt32LE(o);
    const lbp = buf.readUInt32LE(o + 0x10);
    if (lbp) out.localBasePath = buf.toString('latin1', o + lbp, buf.indexOf(0, o + lbp));
    o += size;
  }
  const uni = (flags & 0x80) !== 0;
  for (const [bit, name] of [[4, 'name'], [8, 'relativePath'], [0x10, 'workingDir'], [0x20, 'arguments'], [0x40, 'iconLocation']] as const) {
    if (!(flags & bit)) continue;
    const n = buf.readUInt16LE(o);
    o += 2;
    out[name] = uni ? buf.toString('utf16le', o, o + 2 * n) : buf.toString('latin1', o, o + n);
    o += uni ? 2 * n : n;
  }
  return out;
};

export const writeTsv = (file: string, header: string, rows: string[]) => writeFileSync(file, [header, ...rows].join('\n') + '\n');
