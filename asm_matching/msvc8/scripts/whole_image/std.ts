// The standard-library behaviour the whole-image tools rely on: struct layouts,
// tab-separated tables, JSON reports, ordering, text files and child processes,
// each with the exact output format the reports and response files need.
// Synchronous throughout, like the tools themselves.

import { spawnSync, type SpawnSyncOptions } from "node:child_process";
import { createHash, randomBytes, type Hash } from "node:crypto";
import * as fs from "node:fs";
import * as os from "node:os";
import * as nodePath from "node:path";
import { fileURLToPath } from "node:url";

export const IS_WINDOWS = process.platform === "win32";
export const OS_NAME = IS_WINDOWS ? "nt" : "posix";

// ---------------------------------------------------------------------------
// Errors

export class PyError extends Error {
  get pyType(): string {
    return this.constructor.name;
  }
  constructor(message = "") {
    super(message);
    this.name = this.constructor.name;
  }
}
export class ValueError extends PyError {}
export class UnicodeDecodeError extends ValueError {}
export class KeyError extends PyError {}
export class IndexError extends PyError {}
export class TypeError_ extends PyError {
  get pyType(): string {
    return "TypeError";
  }
}
export class RuntimeError extends PyError {}
export class NotImplementedError extends RuntimeError {}
export class AssertionError_ extends PyError {
  get pyType(): string {
    return "AssertionError";
  }
}
export class OSError_ extends PyError {
  errno?: string;
  get pyType(): string {
    return "OSError";
  }
}
export class FileNotFoundError extends OSError_ {
  get pyType(): string {
    return "FileNotFoundError";
  }
}
export class FileExistsError extends OSError_ {
  get pyType(): string {
    return "FileExistsError";
  }
}
export class StructError extends PyError {
  get pyType(): string {
    return "struct.error";
  }
}
export class CalledProcessError extends PyError {
  returncode: number;
  cmd: unknown;
  stdout: unknown;
  stderr: unknown;
  constructor(returncode: number, cmd: unknown, stdout?: unknown, stderr?: unknown) {
    super(`Command '${repr(cmd)}' returned non-zero exit status ${returncode}.`);
    this.returncode = returncode;
    this.cmd = cmd;
    this.stdout = stdout ?? null;
    this.stderr = stderr ?? null;
  }
  get pyType(): string {
    return "subprocess.CalledProcessError";
  }
}
/** `raise SystemExit(code)`: a number is the exit status, a string goes to stderr with status 1. */
export class SystemExit extends Error {
  code: number | string | null;
  constructor(code: number | string | null = null) {
    super(typeof code === "string" ? code : `exit ${code}`);
    this.code = code;
  }
}

/** `assert cond, msg` */
export function assert_(cond: unknown, msg?: unknown): asserts cond {
  if (!cond) throw new AssertionError_(msg === undefined ? "" : str(msg));
}

const ERRNO: Record<string, [number, string]> = {
  ENOENT: [2, "No such file or directory"],
  EEXIST: [17, "File exists"],
  EACCES: [13, "Permission denied"],
  EPERM: [1, "Operation not permitted"],
  EISDIR: [21, "Is a directory"],
  ENOTDIR: [20, "Not a directory"],
  ENOTEMPTY: [IS_WINDOWS ? 41 : 66, "Directory not empty"],
  EBUSY: [16, "Device or resource busy"],
};

function wrapFsError(e: any, path?: string, dest?: string): never {
  if (e && typeof e === "object" && typeof e.code === "string") {
    const known = ERRNO[e.code];
    const where = path === undefined ? "" : `: ${strRepr(path)}` + (dest === undefined ? "" : ` -> ${strRepr(dest)}`);
    const text = known ? `[Errno ${known[0]}] ${known[1]}${where}` : `[Errno ${e.errno ?? ""}] ${e.message}`;
    let err: OSError_;
    if (e.code === "ENOENT") err = new FileNotFoundError(text);
    else if (e.code === "EEXIST") err = new FileExistsError(text);
    else err = new OSError_(text);
    err.errno = e.code;
    (err as any).filename = path;
    throw err;
  }
  throw e;
}

/** Run `fn` as the script's entry point when `url` is the module Node was started with. */
export function isMain(url: string): boolean {
  const entry = process.argv[1];
  if (!entry) return false;
  try {
    return fs.realpathSync(entry) === fs.realpathSync(fileURLToPath(url));
  } catch {
    return nodePath.resolve(entry) === fileURLToPath(url);
  }
}

/** The behaviour of `if __name__ == "__main__": raise SystemExit(main())`. */
export function runMain(url: string, fn: () => unknown): void {
  if (!isMain(url)) return;
  exitWith(fn);
}

export function exitWith(fn: () => unknown): void {
  let code = 0;
  try {
    const value = fn();
    code = exitCode(value === undefined ? null : (value as any));
  } catch (e) {
    code = reportException(e);
  }
  flushOut();
  process.exitCode = code;
}

function exitCode(value: number | string | null | boolean): number {
  if (value === null || value === undefined) return 0;
  if (typeof value === "boolean") return value ? 1 : 0;
  if (typeof value === "number") return value;
  writeErr(String(value) + "\n");
  return 1;
}

export function reportException(e: unknown): number {
  if (e instanceof SystemExit) return exitCode(e.code);
  if (e instanceof PyError) {
    writeErr(`Traceback (most recent call last):\n${e.stack?.split("\n").slice(1).join("\n") ?? ""}\n`);
    writeErr(e.message ? `${e.pyType}: ${e.message}\n` : `${e.pyType}\n`);
    return 1;
  }
  writeErr(`${(e as any)?.stack ?? String(e)}\n`);
  return 1;
}

// ---------------------------------------------------------------------------
// Output. Python buffers stdout; keep the order of stdout and stderr per stream.

function writeFd(fd: number, text: string): void {
  const buf = Buffer.from(text, "utf8");
  let off = 0;
  while (off < buf.length) {
    try {
      off += fs.writeSync(fd, buf, off, buf.length - off);
    } catch (e: any) {
      if (e.code === "EAGAIN") continue;
      throw e;
    }
  }
}
export function writeOut(text: string): void {
  writeFd(1, text);
}
export function writeErr(text: string): void {
  writeFd(2, text);
}
function flushOut(): void {}

/** `print(*args)` */
export function print(...args: unknown[]): void {
  writeOut(args.map(str).join(" ") + "\n");
}
/** `print(*args, file=sys.stderr)` */
export function eprint(...args: unknown[]): void {
  writeErr(args.map(str).join(" ") + "\n");
}

// ---------------------------------------------------------------------------
// Values

/** A Python float that must print as one (`2.0`, not `2`). */
export class Float {
  v: number;
  constructor(v: number) {
    this.v = v;
  }
  valueOf(): number {
    return this.v;
  }
  toString(): string {
    return floatRepr(this.v);
  }
}
export const float = (v: number) => new Float(v);

/** repr() of a Python float. */
export function floatRepr(v: number): string {
  if (Number.isNaN(v)) return "nan";
  if (v === Infinity) return "inf";
  if (v === -Infinity) return "-inf";
  if (v === 0) return Object.is(v, -0) ? "-0.0" : "0.0";
  // Shortest round-trip digits, laid out the way float_repr_style 'short' does.
  let [mant, expPart] = v.toExponential().split("e");
  const exp = Number(expPart);
  const neg = mant.startsWith("-");
  if (neg) mant = mant.slice(1);
  const digits = mant.replace(".", "");
  let out: string;
  if (exp < -4 || exp >= 16) {
    const m = digits.length > 1 ? digits[0] + "." + digits.slice(1) : digits;
    out = m + "e" + (exp < 0 ? "-" : "+") + String(Math.abs(exp)).padStart(2, "0");
  } else if (exp < 0) {
    out = "0." + "0".repeat(-exp - 1) + digits;
  } else if (digits.length <= exp + 1) {
    out = digits + "0".repeat(exp + 1 - digits.length) + ".0";
  } else {
    out = digits.slice(0, exp + 1) + "." + digits.slice(exp + 1);
  }
  return (neg ? "-" : "") + out;
}

export function isBytes(x: unknown): x is Uint8Array {
  return x instanceof Uint8Array;
}

/** str(x) */
export function str(x: unknown): string {
  if (typeof x === "string") return x;
  if (x instanceof Path) return x.toString();
  if (x instanceof PyError) return x.message;
  if (x instanceof Error) return x.message;
  return repr(x);
}

function strRepr(s: string): string {
  const quote = s.includes("'") && !s.includes('"') ? '"' : "'";
  let out = quote;
  for (const ch of s) {
    const c = ch.codePointAt(0)!;
    if (ch === quote || ch === "\\") out += "\\" + ch;
    else if (ch === "\n") out += "\\n";
    else if (ch === "\r") out += "\\r";
    else if (ch === "\t") out += "\\t";
    else if (c < 0x20 || c === 0x7f) out += "\\x" + c.toString(16).padStart(2, "0");
    else if (c >= 0x80 && c < 0xa0) out += "\\x" + c.toString(16).padStart(2, "0");
    else if (c === 0xad) out += "\\xad";
    else if (c >= 0xd800 && c <= 0xdfff) out += "\\u" + c.toString(16).padStart(4, "0");
    else out += ch;
  }
  return out + quote;
}

function bytesRepr(b: Uint8Array): string {
  let has1 = false;
  let has2 = false;
  for (const c of b) {
    if (c === 0x27) has1 = true;
    if (c === 0x22) has2 = true;
  }
  const quote = has1 && !has2 ? '"' : "'";
  let out = "b" + quote;
  for (const c of b) {
    if (c === quote.charCodeAt(0) || c === 0x5c) out += "\\" + String.fromCharCode(c);
    else if (c === 0x09) out += "\\t";
    else if (c === 0x0a) out += "\\n";
    else if (c === 0x0d) out += "\\r";
    else if (c < 0x20 || c >= 0x7f) out += "\\x" + c.toString(16).padStart(2, "0");
    else out += String.fromCharCode(c);
  }
  return out + quote;
}

/** Marks an array that Python holds as a tuple, for repr() only. */
export class Tuple<T = unknown> extends Array<T> {
  static of<T>(...items: T[]): Tuple<T> {
    const t = new Tuple<T>();
    t.push(...items);
    return t;
  }
}

/** repr(x) */
export function repr(x: unknown): string {
  if (x === null || x === undefined) return "None";
  if (typeof x === "boolean") return x ? "True" : "False";
  if (typeof x === "number") return Number.isInteger(x) ? String(x) : floatRepr(x);
  if (typeof x === "bigint") return x.toString();
  if (typeof x === "string") return strRepr(x);
  if (x instanceof Float) return floatRepr(x.v);
  if (isBytes(x)) return bytesRepr(x);
  if (x instanceof Path) return `${IS_WINDOWS ? "WindowsPath" : "PosixPath"}(${strRepr(x.toString())})`;
  if (x instanceof Tuple) {
    if (x.length === 1) return `(${repr(x[0])},)`;
    return "(" + x.map(repr).join(", ") + ")";
  }
  if (Array.isArray(x)) return "[" + x.map(repr).join(", ") + "]";
  if (x instanceof PyDict || x instanceof Map) {
    if (x.size === 0) return "{}";
    return "{" + [...x.entries()].map(([k, v]) => `${repr(k)}: ${repr(v)}`).join(", ") + "}";
  }
  if (x instanceof PySet || x instanceof Set) {
    if (x.size === 0) return "set()";
    return "{" + [...x].map(repr).join(", ") + "}";
  }
  if (typeof (x as any).__repr__ === "function") return (x as any).__repr__();
  if (typeof x === "object") {
    return (
      "{" +
      Object.entries(x as object)
        .map(([k, v]) => `${strRepr(k)}: ${repr(v)}`)
        .join(", ") +
      "}"
    );
  }
  return String(x);
}

/** int(s, base) with Python's accepted spellings and its error. */
export function int(s: string | number | boolean | Float, base = 10): number {
  if (typeof s === "number") return Math.trunc(s);
  if (typeof s === "boolean") return s ? 1 : 0;
  if (s instanceof Float) return Math.trunc(s.v);
  const bad = () => new ValueError(`invalid literal for int() with base ${base}: ${strRepr(s)}`);
  let t = s.trim();
  let sign = 1;
  if (t.startsWith("+") || t.startsWith("-")) {
    if (t[0] === "-") sign = -1;
    t = t.slice(1);
  }
  const prefixes: Record<number, string> = { 16: "0x", 8: "0o", 2: "0b" };
  if (base === 0) {
    const p = t.slice(0, 2).toLowerCase();
    base = p === "0x" ? 16 : p === "0o" ? 8 : p === "0b" ? 2 : 10;
    if (base !== 10) t = t.slice(2);
    else if (/^0+[1-9_]/.test(t) || /^0[0_]*[^0_]/.test(t)) throw bad();
  } else if (prefixes[base] && t.toLowerCase().startsWith(prefixes[base])) {
    t = t.slice(2);
    if (t.startsWith("_")) t = t.slice(1);
  }
  if (!t || t.startsWith("_") || t.endsWith("_") || t.includes("__")) throw bad();
  t = t.replace(/_/g, "");
  const alphabet = "0123456789abcdefghijklmnopqrstuvwxyz".slice(0, base);
  let big = 0n;
  for (const ch of t.toLowerCase()) {
    const d = alphabet.indexOf(ch);
    if (d < 0) throw bad();
    big = big * BigInt(base) + BigInt(d);
  }
  const n = Number(big) * sign;
  if (!Number.isSafeInteger(n)) throw new ValueError(`integer out of the exact range: ${s}`);
  return n;
}

/** hex(n) */
export function hex(n: number): string {
  return n < 0 ? "-0x" + (-n).toString(16) : "0x" + n.toString(16);
}

/** format(value, spec): the format-spec mini-language, for f-strings. */
export function format(value: unknown, spec = ""): string {
  const m = /^(?:(.)?([<>=^]))?([+\- ])?(z)?(#)?(0)?(\d+)?([,_])?(?:\.(\d+))?([bcdeEfFgGnosxX%])?$/s.exec(spec);
  if (!m) throw new ValueError(`Invalid format specifier '${spec}'`);
  let [, fill, align, sign, , alt, zero, widthS, group, precS, type] = m;
  const width = widthS ? Number(widthS) : 0;
  const prec = precS !== undefined ? Number(precS) : undefined;
  if (zero && !align) {
    fill = "0";
    align = "=";
  }
  fill = fill ?? " ";
  let body: string;
  let prefix = "";
  const isNum =
    typeof value === "number" || typeof value === "bigint" || value instanceof Float || typeof value === "boolean";
  if (!isNum) {
    if (type && type !== "s") throw new ValueError(`Unknown format code '${type}' for object of type 'str'`);
    body = str(value);
    if (prec !== undefined) body = body.slice(0, prec);
    align = align ?? "<";
  } else {
    let v: number | bigint =
      value instanceof Float ? value.v : typeof value === "boolean" ? (value ? 1 : 0) : (value as number | bigint);
    const isFloatVal = value instanceof Float || (typeof value === "number" && !Number.isInteger(value));
    let t = type ?? (isFloatVal ? "" : "d");
    const neg = typeof v === "bigint" ? v < 0n : v < 0 || Object.is(v, -0);
    const abs = typeof v === "bigint" ? (v < 0n ? -v : v) : Math.abs(v);
    if ((t !== "" && "xXobd".includes(t)) || (t === "n" && !isFloatVal) || t === "c") {
      if (typeof abs === "number" && !Number.isInteger(abs))
        throw new ValueError(`Unknown format code '${t}' for object of type 'float'`);
      const radix = t === "x" || t === "X" ? 16 : t === "o" ? 8 : t === "b" ? 2 : 10;
      if (t === "c") body = String.fromCodePoint(Number(abs));
      else body = abs.toString(radix);
      if (t === "X") body = body.toUpperCase();
      if (alt && radix !== 10) prefix = t === "X" ? "0X" : t === "x" ? "0x" : t === "o" ? "0o" : "0b";
      if (group) body = groupDigits(body, group, radix === 10 ? 3 : 4);
    } else {
      const f = Number(abs);
      const p = prec ?? 6;
      if (t === "f" || t === "F") body = toFixedExact(f, p);
      else if (t === "%") body = toFixedExact(f * 100, p) + "%";
      else if (t === "e" || t === "E") {
        body = f.toExponential(p).replace(/e([+-])(\d)$/, "e$10$2");
        if (t === "E") body = body.toUpperCase();
      } else if (t === "") body = prec === undefined ? floatRepr(f) : gFormat(f, prec, true);
      else body = gFormat(f, prec ?? 6, !!alt);
      if (group) {
        const [i, rest] = body.split(/(?=[.e%])/, 2) as [string, string?];
        body = groupDigits(i, group, 3) + body.slice(i.length);
        void rest;
      }
    }
    if (neg) prefix = "-" + prefix;
    else if (sign === "+") prefix = "+" + prefix;
    else if (sign === " ") prefix = " " + prefix;
    align = align ?? ">";
  }
  const total = prefix.length + [...body].length;
  if (total >= width) return prefix + body;
  const pad = width - total;
  if (align === "=") return prefix + fill.repeat(pad) + body;
  const full = prefix + body;
  if (align === "<") return full + fill.repeat(pad);
  if (align === ">") return fill.repeat(pad) + full;
  const left = Math.floor(pad / 2);
  return fill.repeat(left) + full + fill.repeat(pad - left);
}

function groupDigits(s: string, sep: string, every: number): string {
  let out = "";
  for (let i = 0; i < s.length; i++) {
    if (i > 0 && (s.length - i) % every === 0) out += sep;
    out += s[i];
  }
  return out;
}

/** Python rounds the exact binary value half to even; toFixed rounds the exact value half up. */
function toFixedExact(f: number, p: number): string {
  if (!Number.isFinite(f)) return f > 0 ? "inf" : "nan";
  const s = f.toFixed(p);
  // toFixed rounds exact ties up; an exact tie is rare in binary, so only check those.
  const scaled = f * 10 ** p;
  if (Number.isInteger(scaled * 2) && !Number.isInteger(scaled) && Math.abs(scaled) < 2 ** 52) {
    const down = Math.floor(scaled);
    const even = down % 2 === 0 ? down : down + 1;
    return (even / 10 ** p).toFixed(p);
  }
  return s;
}

function gFormat(f: number, prec: number, alt: boolean): string {
  const p = prec === 0 ? 1 : prec;
  if (f === 0) return alt ? "0." + "0".repeat(p - 1) : "0";
  const exp = Math.floor(Math.log10(Math.abs(f)));
  let e = Number(f.toExponential(p - 1).split("e")[1]);
  if (Number.isNaN(e)) e = exp;
  let s: string;
  if (e < -4 || e >= p) {
    s = f.toExponential(p - 1);
    if (!alt) s = s.replace(/\.?0+e/, "e");
    s = s.replace(/e([+-])(\d)$/, "e$10$2");
  } else {
    s = toFixedExact(f, Math.max(p - 1 - e, 0));
    if (!alt && s.includes(".")) s = s.replace(/\.?0+$/, "");
  }
  return s;
}

/** Unsigned 32-bit view of an integer, as Python's `x & 0xFFFFFFFF` gives. */
export const u32 = (x: number) => x >>> 0;
/** Floor division `a // b` */
export function floordiv(a: number, b: number): number {
  if (b === 0) throw new PyError("integer division or modulo by zero");
  return Math.floor(a / b);
}
/** `a % b` with Python's sign rule */
export function mod(a: number, b: number): number {
  if (b === 0) throw new PyError("integer division or modulo by zero");
  const r = a % b;
  return r !== 0 && r < 0 !== b < 0 ? r + b : r;
}
/** Bitwise and of non-negative integers wider than 32 bits. */
export function band(a: number, b: number): number {
  return Number(BigInt(a) & BigInt(b));
}
export function bor(a: number, b: number): number {
  return Number(BigInt(a) | BigInt(b));
}

// ---------------------------------------------------------------------------
// Ordering

function typeRank(x: unknown): number {
  if (typeof x === "number" || typeof x === "boolean" || typeof x === "bigint" || x instanceof Float) return 0;
  if (typeof x === "string") return 1;
  if (isBytes(x)) return 2;
  if (Array.isArray(x)) return 3;
  if (x === null || x === undefined) return 4;
  return 5;
}

function cmpStr(a: string, b: string): number {
  // Code point order, which is also what UTF-16 order gives outside surrogates.
  if (a === b) return 0;
  const n = Math.min(a.length, b.length);
  for (let i = 0; i < n; i++) {
    const x = a.codePointAt(i)!;
    const y = b.codePointAt(i)!;
    if (x !== y) return x < y ? -1 : 1;
    if (x > 0xffff) i++;
  }
  return a.length < b.length ? -1 : a.length > b.length ? 1 : 0;
}

/** Python's comparison of two values of the same kind: numbers, strings, bytes, tuples. */
export function cmp(a: unknown, b: unknown): number {
  const ra = typeRank(a);
  const rb = typeRank(b);
  if (ra !== rb) throw new TypeError_(`'<' not supported between instances of ${typeof a} and ${typeof b}`);
  switch (ra) {
    case 0: {
      const x = a instanceof Float ? a.v : typeof a === "boolean" ? +a : (a as number);
      const y = b instanceof Float ? b.v : typeof b === "boolean" ? +b : (b as number);
      return x < y ? -1 : x > y ? 1 : 0;
    }
    case 1:
      return cmpStr(a as string, b as string);
    case 2: {
      const x = a as Uint8Array;
      const y = b as Uint8Array;
      return Buffer.compare(
        Buffer.from(x.buffer, x.byteOffset, x.length),
        Buffer.from(y.buffer, y.byteOffset, y.length),
      );
    }
    case 3: {
      const x = a as unknown[];
      const y = b as unknown[];
      const n = Math.min(x.length, y.length);
      for (let i = 0; i < n; i++) {
        if (eq(x[i], y[i])) continue;
        return cmp(x[i], y[i]);
      }
      return x.length < y.length ? -1 : x.length > y.length ? 1 : 0;
    }
    case 4:
      throw new TypeError_("'<' not supported between instances of 'NoneType' and 'NoneType'");
    default:
      if (typeof (a as any).__lt__ === "function") return (a as any).__lt__(b) ? -1 : (b as any).__lt__(a) ? 1 : 0;
      throw new TypeError_("'<' not supported");
  }
}

function isPlainObject(x: unknown): x is Record<string, unknown> {
  if (x === null || typeof x !== "object" || Array.isArray(x)) return false;
  const proto = Object.getPrototypeOf(x);
  return proto === Object.prototype || proto === null;
}

/** Python `==` for the value kinds the tools use. */
export function eq(a: unknown, b: unknown): boolean {
  if (a === b) return true;
  if (a instanceof Float) a = a.v;
  if (b instanceof Float) b = b.v;
  if (typeof a === "boolean") a = +a;
  if (typeof b === "boolean") b = +b;
  if (typeof a === "number" || typeof b === "number") return a === b;
  if (a === null || b === null || a === undefined || b === undefined) return (a ?? null) === (b ?? null);
  if (isBytes(a) && isBytes(b)) return a.length === b.length && Buffer.compare(a, b) === 0;
  if (Array.isArray(a) && Array.isArray(b)) {
    if (a.length !== b.length) return false;
    for (let i = 0; i < a.length; i++) if (!eq(a[i], b[i])) return false;
    return true;
  }
  if (a instanceof Path && b instanceof Path) return a.equals(b);
  // A plain object holds a dict the same way a Map does (JSON reports, keyword records).
  if (isPlainObject(a) && (isPlainObject(b) || b instanceof Map || b instanceof PyDict))
    a = new Map(Object.entries(a as object));
  if (isPlainObject(b) && (a instanceof Map || a instanceof PyDict)) b = new Map(Object.entries(b as object));
  if ((a instanceof Map || a instanceof PyDict) && (b instanceof Map || b instanceof PyDict)) {
    if (a.size !== b.size) return false;
    for (const [k, v] of a.entries()) {
      if (!b.has(k as never) || !eq(v, b.get(k as never))) return false;
    }
    return true;
  }
  if ((a instanceof Set || a instanceof PySet) && (b instanceof Set || b instanceof PySet)) {
    if (a.size !== b.size) return false;
    for (const k of a) if (!b.has(k as never)) return false;
    return true;
  }
  if (typeof a === "object" && typeof (a as any).__eq__ === "function") return (a as any).__eq__(b);
  return false;
}

type KeyFn<T> = (x: T) => unknown;

/** sorted(items, key=..., reverse=...): stable, with Python ordering. */
export function sorted<T>(items: Iterable<T>, key?: KeyFn<T> | null, reverse = false): T[] {
  const arr = [...items];
  return sortInPlace(arr, key, reverse);
}

/** list.sort(key=..., reverse=...) */
export function sortInPlace<T>(arr: T[], key?: KeyFn<T> | null, reverse = false): T[] {
  const keys = arr.map((x, i) => ({ k: key ? key(x) : x, x, i }));
  keys.sort((p, q) => {
    const c = cmp(p.k, q.k);
    return reverse ? -c : c;
  });
  for (let i = 0; i < arr.length; i++) arr[i] = keys[i].x;
  return arr;
}

/** min(items, key=...): the first of the smallest. */
export function min<T>(items: Iterable<T>, key?: KeyFn<T> | null, dflt?: T): T {
  let best: T | undefined;
  let bestK: unknown;
  let any = false;
  for (const x of items) {
    const k = key ? key(x) : x;
    if (!any || cmp(k, bestK) < 0) {
      best = x;
      bestK = k;
      any = true;
    }
  }
  if (!any) {
    if (arguments.length >= 3) return dflt as T;
    throw new ValueError("min() iterable argument is empty");
  }
  return best as T;
}

/** max(items, key=...): the first of the largest. */
export function max<T>(items: Iterable<T>, key?: KeyFn<T> | null, dflt?: T): T {
  let best: T | undefined;
  let bestK: unknown;
  let any = false;
  for (const x of items) {
    const k = key ? key(x) : x;
    if (!any || cmp(k, bestK) > 0) {
      best = x;
      bestK = k;
      any = true;
    }
  }
  if (!any) {
    if (arguments.length >= 3) return dflt as T;
    throw new ValueError("max() iterable argument is empty");
  }
  return best as T;
}

export function sum(items: Iterable<number | boolean>): number {
  let s = 0;
  for (const x of items) s += +x;
  return s;
}

/** zip(): stops at the shortest. */
export function zip<A, B>(a: Iterable<A>, b: Iterable<B>): [A, B][];
export function zip<A, B, C>(a: Iterable<A>, b: Iterable<B>, c: Iterable<C>): [A, B, C][];
export function zip(...its: Iterable<unknown>[]): unknown[][];
export function zip(...its: Iterable<unknown>[]): unknown[][] {
  const arrs = its.map((x) => [...x]);
  const n = arrs.length ? Math.min(...arrs.map((a) => a.length)) : 0;
  const out: unknown[][] = [];
  for (let i = 0; i < n; i++) out.push(arrs.map((a) => a[i]));
  return out;
}

export function range(a: number, b?: number, step = 1): number[] {
  let start = 0;
  let stop = a;
  if (b !== undefined) {
    start = a;
    stop = b;
  }
  const out: number[] = [];
  if (step > 0) for (let i = start; i < stop; i += step) out.push(i);
  else for (let i = start; i > stop; i += step) out.push(i);
  return out;
}

export function enumerate<T>(items: Iterable<T>, start = 0): [number, T][] {
  let i = start;
  const out: [number, T][] = [];
  for (const x of items) out.push([i++, x]);
  return out;
}

/** bisect.bisect_right / bisect_left on a sorted array of comparable values. */
export function bisect_right(a: readonly unknown[], x: unknown, lo = 0, hi = a.length): number {
  while (lo < hi) {
    const mid = (lo + hi) >> 1;
    if (cmp(x, a[mid]) < 0) hi = mid;
    else lo = mid + 1;
  }
  return lo;
}
export function bisect_left(a: readonly unknown[], x: unknown, lo = 0, hi = a.length): number {
  while (lo < hi) {
    const mid = (lo + hi) >> 1;
    if (cmp(a[mid], x) < 0) lo = mid + 1;
    else hi = mid;
  }
  return lo;
}

/** itertools.groupby: consecutive runs with equal keys. */
export function groupby<T>(items: Iterable<T>, key?: KeyFn<T>): [unknown, T[]][] {
  const out: [unknown, T[]][] = [];
  for (const x of items) {
    const k = key ? key(x) : x;
    if (out.length && eq(out[out.length - 1][0], k)) out[out.length - 1][1].push(x);
    else out.push([k, [x]]);
  }
  return out;
}

/** itertools.product */
export function product<T>(...lists: T[][]): T[][] {
  let out: T[][] = [[]];
  for (const l of lists) {
    const next: T[][] = [];
    for (const p of out) for (const x of l) next.push([...p, x]);
    out = next;
  }
  return out;
}

// ---------------------------------------------------------------------------
// Hashable keys: dicts and sets keyed by tuples or bytes.

/** A canonical string for a hashable Python value; equal values give equal keys. */
export function hkey(x: unknown): string {
  if (x === null || x === undefined) return "N";
  if (typeof x === "boolean") return "n" + (x ? 1 : 0);
  if (typeof x === "number") return "n" + (Object.is(x, -0) ? 0 : x);
  if (typeof x === "bigint") return "n" + x.toString();
  if (x instanceof Float) return "n" + x.v;
  if (typeof x === "string") return "s" + x;
  if (isBytes(x)) return "b" + Buffer.from(x.buffer, x.byteOffset, x.length).toString("hex");
  if (Array.isArray(x)) return "(" + x.map((v) => hkey(v).replace(/[\\,)]/g, "\\$&")).join(",") + ")";
  if (x instanceof Path) return "p" + x.toString();
  if (typeof (x as any).hkey === "function") return "o" + (x as any).hkey();
  throw new TypeError_(`unhashable type: ${repr(x)}`);
}

/** dict keyed by tuples or bytes, in insertion order like a Python dict. */
export class PyDict<K, V> {
  private m = new Map<string, [K, V]>();
  constructor(entries?: Iterable<readonly [K, V]>) {
    if (entries) for (const [k, v] of entries) this.set(k, v);
  }
  get size(): number {
    return this.m.size;
  }
  has(k: K): boolean {
    return this.m.has(hkey(k));
  }
  get(k: K): V | undefined {
    return this.m.get(hkey(k))?.[1];
  }
  /** d[k], raising KeyError. */
  at(k: K): V {
    const e = this.m.get(hkey(k));
    if (!e) throw new KeyError(repr(k));
    return e[1];
  }
  set(k: K, v: V): this {
    const h = hkey(k);
    const e = this.m.get(h);
    if (e) e[1] = v;
    else this.m.set(h, [k, v]);
    return this;
  }
  setdefault(k: K, v: V): V {
    const h = hkey(k);
    const e = this.m.get(h);
    if (e) return e[1];
    this.m.set(h, [k, v]);
    return v;
  }
  delete(k: K): boolean {
    return this.m.delete(hkey(k));
  }
  pop(k: K, ...dflt: V[]): V {
    const h = hkey(k);
    const e = this.m.get(h);
    if (!e) {
      if (dflt.length) return dflt[0];
      throw new KeyError(repr(k));
    }
    this.m.delete(h);
    return e[1];
  }
  clear(): void {
    this.m.clear();
  }
  *keys(): IterableIterator<K> {
    for (const [k] of this.m.values()) yield k;
  }
  *values(): IterableIterator<V> {
    for (const [, v] of this.m.values()) yield v;
  }
  *entries(): IterableIterator<[K, V]> {
    for (const [k, v] of this.m.values()) yield [k, v];
  }
  [Symbol.iterator](): IterableIterator<[K, V]> {
    return this.entries();
  }
  forEach(fn: (v: V, k: K) => void): void {
    for (const [k, v] of this.m.values()) fn(v, k);
  }
}

/** set of tuples or bytes, in insertion order. */
export class PySet<T> {
  private m = new Map<string, T>();
  constructor(items?: Iterable<T>) {
    if (items) for (const x of items) this.add(x);
  }
  get size(): number {
    return this.m.size;
  }
  has(x: T): boolean {
    return this.m.has(hkey(x));
  }
  add(x: T): this {
    const h = hkey(x);
    if (!this.m.has(h)) this.m.set(h, x);
    return this;
  }
  delete(x: T): boolean {
    return this.m.delete(hkey(x));
  }
  discard(x: T): void {
    this.m.delete(hkey(x));
  }
  clear(): void {
    this.m.clear();
  }
  values(): IterableIterator<T> {
    return this.m.values();
  }
  [Symbol.iterator](): IterableIterator<T> {
    return this.m.values();
  }
}

/** collections.Counter over primitive keys. */
export class Counter<K> extends Map<K, number> {
  constructor(items?: Iterable<K>) {
    super();
    if (items) for (const x of items) this.inc(x);
  }
  /** c[k], 0 when absent */
  of(k: K): number {
    return this.get(k) ?? 0;
  }
  inc(k: K, n = 1): void {
    this.set(k, (this.get(k) ?? 0) + n);
  }
  total(): number {
    let s = 0;
    for (const v of this.values()) s += v;
    return s;
  }
  /** most_common(n): by count, ties in first-seen order. */
  most_common(n?: number): [K, number][] {
    const all = sorted([...this.entries()], (e) => e[1], true);
    return n === undefined ? all : all.slice(0, n);
  }
}

/** d.setdefault(k, factory()) for a defaultdict. */
export function getdefault<K, V>(m: Map<K, V>, k: K, factory: () => V): V {
  let v = m.get(k);
  if (v === undefined && !m.has(k)) {
    v = factory();
    m.set(k, v);
  }
  return v as V;
}

/** d[k] on a Map, raising KeyError. */
export function at<K, V>(m: Map<K, V> | PyDict<K, V>, k: K): V {
  if (m instanceof PyDict) return m.at(k);
  if (!m.has(k)) throw new KeyError(repr(k));
  return m.get(k) as V;
}

/** d.pop(k[, default]) on a Map. */
export function pop<K, V>(m: Map<K, V>, k: K, ...dflt: V[]): V {
  if (!m.has(k)) {
    if (dflt.length) return dflt[0];
    throw new KeyError(repr(k));
  }
  const v = m.get(k) as V;
  m.delete(k);
  return v;
}

/** list[i] with Python's negative indices, raising IndexError. */
export function idx<T>(a: ArrayLike<T>, i: number): T {
  const j = i < 0 ? a.length + i : i;
  if (j < 0 || j >= a.length) throw new IndexError("list index out of range");
  return a[j];
}

/** Unpack exactly n items, as `(x,) = items` does. */
export function unpack1<T>(items: Iterable<T>): T {
  const a = [...items];
  if (a.length !== 1)
    throw new ValueError(
      a.length ? `too many values to unpack (expected 1)` : "not enough values to unpack (expected 1, got 0)",
    );
  return a[0];
}

// ---------------------------------------------------------------------------
// Bytes

export type Bytes = Buffer;

/** bytes(n) or bytes(list) */
export function bytes(x: number | Iterable<number> | string = 0): Buffer {
  if (typeof x === "number") return Buffer.alloc(x);
  if (typeof x === "string") return Buffer.from(x, "latin1");
  return Buffer.from([...x]);
}
/** A b"..." literal written with \xNN escapes in a JS string. */
export const b = (s: string): Buffer => Buffer.from(s, "latin1");
export function buf(x: Uint8Array): Buffer {
  return Buffer.isBuffer(x) ? x : Buffer.from(x.buffer, x.byteOffset, x.length);
}
/** data[start:end] as a copy, with Python's clamping and negative indices. */
export function bslice(data: Uint8Array, start?: number, end?: number): Buffer {
  const n = data.length;
  let s = start === undefined ? 0 : start < 0 ? Math.max(n + start, 0) : Math.min(start, n);
  let e = end === undefined ? n : end < 0 ? Math.max(n + end, 0) : Math.min(end, n);
  if (e < s) e = s;
  return Buffer.from(data.subarray(s, e));
}
export function concat(...parts: Uint8Array[]): Buffer {
  return Buffer.concat(parts);
}
export function bytesEq(a: Uint8Array, b: Uint8Array): boolean {
  return a.length === b.length && Buffer.compare(buf(a), buf(b)) === 0;
}
/** data[start:end] = repl, for equal or different lengths (returns the new buffer when it changes size). */
export function bsetslice(data: Buffer, start: number, end: number, repl: Uint8Array): Buffer {
  if (end - start === repl.length) {
    data.set(repl, start);
    return data;
  }
  return Buffer.concat([data.subarray(0, start), repl, data.subarray(end)]);
}
/** bytes.rstrip(chars) */
export function brstrip(data: Uint8Array, chars: Uint8Array = Buffer.from(" \t\n\r\x0b\x0c", "latin1")): Buffer {
  let e = data.length;
  while (e > 0 && chars.includes(data[e - 1])) e--;
  return Buffer.from(data.subarray(0, e));
}
export function blstrip(data: Uint8Array, chars: Uint8Array = Buffer.from(" \t\n\r\x0b\x0c", "latin1")): Buffer {
  let s = 0;
  while (s < data.length && chars.includes(data[s])) s++;
  return Buffer.from(data.subarray(s));
}
/** bytes.decode(encoding) */
export function decode(data: Uint8Array, encoding = "utf-8", errors = "strict"): string {
  return decodeText(buf(data), encoding, errors);
}
/** str.encode(encoding) */
export function encode(text: string, encoding = "utf-8", errors = "strict"): Buffer {
  return encodeText(text, encoding, errors);
}

// ---------------------------------------------------------------------------
// struct

type StructItem = { code: string; count: number };
const SIZES: Record<string, number> = {
  x: 1,
  c: 1,
  b: 1,
  B: 1,
  "?": 1,
  h: 2,
  H: 2,
  i: 4,
  I: 4,
  l: 4,
  L: 4,
  q: 8,
  Q: 8,
  e: 2,
  f: 4,
  d: 8,
  s: 1,
  p: 1,
  n: 8,
  N: 8,
  P: 8,
};
const NATIVE_SIZES: Record<string, number> = { ...SIZES, l: 8, L: 8 };

function parseFormat(fmt: string): { little: boolean; native: boolean; items: StructItem[]; size: number } {
  let order = "@";
  let i = 0;
  if (fmt.length && "@=<>!".includes(fmt[0])) {
    order = fmt[0];
    i = 1;
  }
  const native = order === "@";
  const little = order === "@" || order === "=" || order === "<" ? os.endianness() === "LE" || order === "<" : false;
  const items: StructItem[] = [];
  let size = 0;
  const sizes = native && process.platform !== "win32" ? NATIVE_SIZES : SIZES;
  while (i < fmt.length) {
    const ch = fmt[i];
    if (/\s/.test(ch)) {
      i++;
      continue;
    }
    let num = "";
    while (i < fmt.length && /\d/.test(fmt[i])) num += fmt[i++];
    const code = fmt[i++];
    if (code === undefined || !(code in SIZES)) throw new StructError("bad char in struct format");
    if (!native && (code === "n" || code === "N" || code === "P")) throw new StructError("bad char in struct format");
    const count = num ? Number(num) : 1;
    const sz = sizes[code];
    if (
      native &&
      code !== "s" &&
      code !== "p" &&
      code !== "x" &&
      code !== "c" &&
      code !== "b" &&
      code !== "B" &&
      code !== "?"
    ) {
      size = Math.ceil(size / sz) * sz;
    }
    items.push({ code, count });
    size += code === "s" || code === "p" ? count : sz * count;
  }
  return { little, native, items, size };
}

const formatCache = new Map<string, ReturnType<typeof parseFormat>>();
function fmtInfo(fmt: string) {
  let f = formatCache.get(fmt);
  if (!f) {
    f = parseFormat(fmt);
    formatCache.set(fmt, f);
  }
  return f;
}

type StructValue = number | bigint | boolean | Buffer;

function intRange(code: string): [bigint, bigint] {
  switch (code) {
    case "b":
      return [-128n, 127n];
    case "B":
      return [0n, 255n];
    case "h":
      return [-32768n, 32767n];
    case "H":
      return [0n, 65535n];
    case "i":
    case "l":
      return [-(2n ** 31n), 2n ** 31n - 1n];
    case "I":
    case "L":
      return [0n, 2n ** 32n - 1n];
    case "q":
    case "n":
      return [-(2n ** 63n), 2n ** 63n - 1n];
    default:
      return [0n, 2n ** 64n - 1n];
  }
}

function writeItems(f: ReturnType<typeof parseFormat>, target: Buffer, offset: number, values: unknown[]): void {
  let pos = offset;
  let vi = 0;
  const sizes = f.native && process.platform !== "win32" ? NATIVE_SIZES : SIZES;
  const LE = f.little;
  for (const { code, count } of f.items) {
    const sz = sizes[code];
    if (f.native && !"spxcbB?".includes(code)) pos = offset + Math.ceil((pos - offset) / sz) * sz;
    if (code === "x") {
      target.fill(0, pos, pos + count);
      pos += count;
      continue;
    }
    if (code === "s" || code === "p") {
      const v = values[vi++];
      if (!isBytes(v)) throw new StructError(`argument for '${code}' must be a bytes object`);
      const area = Buffer.alloc(count);
      if (code === "s") area.set(v.subarray(0, count));
      else if (count > 0) {
        const n = Math.min(v.length, count - 1, 255);
        area[0] = n;
        area.set(v.subarray(0, n), 1);
      }
      target.set(area, pos);
      pos += count;
      continue;
    }
    for (let k = 0; k < count; k++) {
      const v = values[vi++];
      if (v === undefined) throw new StructError(`pack expected more items for packing`);
      if (code === "c") {
        if (!isBytes(v) || v.length !== 1) throw new StructError("char format requires a bytes object of length 1");
        target[pos] = v[0];
      } else if (code === "?") {
        target[pos] = v ? 1 : 0;
      } else if (code === "e" || code === "f" || code === "d") {
        const x = Number(v instanceof Float ? v.v : v);
        if (code === "f") LE ? target.writeFloatLE(x, pos) : target.writeFloatBE(x, pos);
        else if (code === "d") LE ? target.writeDoubleLE(x, pos) : target.writeDoubleBE(x, pos);
        else throw new StructError("half floats are not supported");
      } else {
        if (typeof v !== "number" && typeof v !== "bigint" && typeof v !== "boolean")
          throw new StructError("required argument is not an integer");
        if (typeof v === "number" && !Number.isInteger(v)) throw new StructError("required argument is not an integer");
        const big = typeof v === "bigint" ? v : BigInt(+v);
        const [lo, hi] = intRange(code);
        if (big < lo || big > hi) {
          const unsigned = lo === 0n;
          throw new StructError(
            unsigned
              ? `'${code}' format requires 0 <= number <= ${hi}`
              : `'${code}' format requires ${lo} <= number <= ${hi}`,
          );
        }
        const u = big < 0n ? big + (1n << BigInt(sz * 8)) : big;
        for (let j = 0; j < sz; j++) {
          const byte = Number((u >> BigInt(8 * j)) & 0xffn);
          target[LE ? pos + j : pos + sz - 1 - j] = byte;
        }
      }
      pos += sz;
    }
  }
  if (vi !== values.length) throw new StructError(`pack expected ${vi} items for packing (got ${values.length})`);
}

function readItems(f: ReturnType<typeof parseFormat>, data: Uint8Array, offset: number): StructValue[] {
  const out: StructValue[] = [];
  let pos = offset;
  const sizes = f.native && process.platform !== "win32" ? NATIVE_SIZES : SIZES;
  const LE = f.little;
  const d = buf(data);
  for (const { code, count } of f.items) {
    const sz = sizes[code];
    if (f.native && !"spxcbB?".includes(code)) pos = offset + Math.ceil((pos - offset) / sz) * sz;
    if (code === "x") {
      pos += count;
      continue;
    }
    if (code === "s") {
      out.push(Buffer.from(d.subarray(pos, pos + count)));
      pos += count;
      continue;
    }
    if (code === "p") {
      const n = Math.min(d[pos], count - 1);
      out.push(Buffer.from(d.subarray(pos + 1, pos + 1 + n)));
      pos += count;
      continue;
    }
    for (let k = 0; k < count; k++) {
      if (code === "c") out.push(Buffer.from([d[pos]]));
      else if (code === "?") out.push(d[pos] !== 0);
      else if (code === "f") out.push(LE ? d.readFloatLE(pos) : d.readFloatBE(pos));
      else if (code === "d") out.push(LE ? d.readDoubleLE(pos) : d.readDoubleBE(pos));
      else if (code === "e") throw new StructError("half floats are not supported");
      else if (sz <= 4) {
        let v: number;
        const signed = code === code.toLowerCase() && code !== "n" ? true : code === "n";
        if (sz === 1) v = signed ? d.readInt8(pos) : d.readUInt8(pos);
        else if (sz === 2)
          v = signed ? (LE ? d.readInt16LE(pos) : d.readInt16BE(pos)) : LE ? d.readUInt16LE(pos) : d.readUInt16BE(pos);
        else
          v = signed ? (LE ? d.readInt32LE(pos) : d.readInt32BE(pos)) : LE ? d.readUInt32LE(pos) : d.readUInt32BE(pos);
        out.push(v);
      } else {
        const signed = code === "q" || code === "n";
        const v = signed
          ? LE
            ? d.readBigInt64LE(pos)
            : d.readBigInt64BE(pos)
          : LE
            ? d.readBigUInt64LE(pos)
            : d.readBigUInt64BE(pos);
        const n = Number(v);
        out.push(Number.isSafeInteger(n) ? n : v);
      }
      pos += sz;
    }
  }
  return out;
}

// The unpackers return `any[]` so call sites can destructure into typed names.
export const struct = {
  calcsize(fmt: string): number {
    return fmtInfo(fmt).size;
  },
  pack(fmt: string, ...values: unknown[]): Buffer {
    const f = fmtInfo(fmt);
    const out = Buffer.alloc(f.size);
    writeItems(f, out, 0, values);
    return out;
  },
  pack_into(fmt: string, target: Uint8Array, offset: number, ...values: unknown[]): void {
    const f = fmtInfo(fmt);
    if (offset < 0) offset += target.length;
    if (offset < 0 || target.length - offset < f.size) {
      throw new StructError(
        `pack_into requires a buffer of at least ${f.size + offset} bytes for packing ${f.size} bytes at offset ${offset} (actual buffer size is ${target.length})`,
      );
    }
    const tmp = Buffer.alloc(f.size);
    buf(target).copy(tmp, 0, offset, offset + f.size);
    writeItems(f, tmp, 0, values);
    target.set(tmp, offset);
  },
  unpack(fmt: string, data: Uint8Array): any[] {
    const f = fmtInfo(fmt);
    if (data.length !== f.size) throw new StructError(`unpack requires a buffer of ${f.size} bytes`);
    return readItems(f, data, 0);
  },
  unpack_from(fmt: string, data: Uint8Array, offset = 0): any[] {
    const f = fmtInfo(fmt);
    if (offset < 0) offset += data.length;
    if (offset < 0 || data.length - offset < f.size) {
      throw new StructError(
        `unpack_from requires a buffer of at least ${f.size + offset} bytes for unpacking ${f.size} bytes at offset ${offset} (actual buffer size is ${data.length})`,
      );
    }
    return readItems(f, data, offset);
  },
  iter_unpack(fmt: string, data: Uint8Array): any[][] {
    const f = fmtInfo(fmt);
    if (f.size === 0) throw new StructError("cannot iteratively unpack with a struct of length 0");
    if (data.length % f.size)
      throw new StructError(`iterative unpacking requires a buffer of a multiple of ${f.size} bytes`);
    const out: StructValue[][] = [];
    for (let p = 0; p < data.length; p += f.size) out.push(readItems(f, data, p));
    return out;
  },
};

/** struct.Struct(fmt) */
export class Struct {
  size: number;
  format: string;
  constructor(format: string) {
    this.format = format;
    this.size = struct.calcsize(format);
  }
  pack(...v: unknown[]): Buffer {
    return struct.pack(this.format, ...v);
  }
  pack_into(target: Uint8Array, offset: number, ...v: unknown[]): void {
    struct.pack_into(this.format, target, offset, ...v);
  }
  unpack(data: Uint8Array): any[] {
    return struct.unpack(this.format, data);
  }
  unpack_from(data: Uint8Array, offset = 0): any[] {
    return struct.unpack_from(this.format, data, offset);
  }
  iter_unpack(data: Uint8Array): any[][] {
    return struct.iter_unpack(this.format, data);
  }
}

// ---------------------------------------------------------------------------
// Text encodings and newlines

const CP1252_HIGH = [
  0x20ac, -1, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, -1, 0x017d, -1,
  -1, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, -1, 0x017e,
  0x0178,
];

/** The encoding open() uses without an explicit one: the ANSI code page on Windows. */
export function localeEncoding(): string {
  return IS_WINDOWS ? "cp1252" : "utf-8";
}

function normEncoding(e: string): string {
  const n = e.toLowerCase().replace(/_/g, "-");
  if (n === "utf8" || n === "utf-8" || n === "u8") return "utf-8";
  if (n === "utf-8-sig" || n === "utf8-sig") return "utf-8-sig";
  if (n === "latin-1" || n === "latin1" || n === "iso-8859-1" || n === "iso8859-1" || n === "l1") return "latin-1";
  if (n === "ascii" || n === "us-ascii") return "ascii";
  if (n === "cp1252" || n === "windows-1252") return "cp1252";
  if (n === "utf-16-le" || n === "utf-16le") return "utf-16-le";
  if (n === "utf-16") return "utf-16";
  if (n === "mbcs" || n === "oem") return "cp1252";
  throw new PyError(`unknown encoding: ${e}`);
}

export function decodeText(data: Buffer, encoding = "utf-8", errors = "strict"): string {
  const enc = normEncoding(encoding);
  const fail = (pos: number, why: string) =>
    new UnicodeDecodeError(
      `'${enc === "utf-8-sig" ? "utf-8" : enc}' codec can't decode byte 0x${data[pos]?.toString(16).padStart(2, "0")} in position ${pos}: ${why}`,
    );
  switch (enc) {
    case "utf-8":
    case "utf-8-sig": {
      let d = data;
      if (enc === "utf-8-sig" && d.length >= 3 && d[0] === 0xef && d[1] === 0xbb && d[2] === 0xbf) d = d.subarray(3);
      try {
        return new TextDecoder("utf-8", { fatal: errors === "strict", ignoreBOM: true }).decode(d);
      } catch {
        let pos = 0;
        for (; pos < d.length; pos++) {
          try {
            new TextDecoder("utf-8", { fatal: true, ignoreBOM: true }).decode(d.subarray(0, pos + 1), { stream: true });
          } catch {
            break;
          }
        }
        throw fail(pos + (d === data ? 0 : 3), "invalid start byte");
      }
    }
    case "latin-1":
      return data.toString("latin1");
    case "ascii": {
      for (let i = 0; i < data.length; i++) {
        if (data[i] >= 0x80) {
          if (errors === "strict") throw fail(i, "ordinal not in range(128)");
        }
      }
      return [...data]
        .map((c) =>
          c < 0x80
            ? String.fromCharCode(c)
            : errors === "replace"
              ? "\ufffd"
              : errors === "ignore"
                ? ""
                : String.fromCharCode(c),
        )
        .join("");
    }
    case "cp1252": {
      let out = "";
      for (let i = 0; i < data.length; i++) {
        const c = data[i];
        if (c >= 0x80 && c < 0xa0) {
          const u = CP1252_HIGH[c - 0x80];
          if (u < 0) {
            if (errors === "strict") throw fail(i, "character maps to <undefined>");
            out += errors === "replace" ? "\ufffd" : "";
          } else out += String.fromCharCode(u);
        } else out += String.fromCharCode(c);
      }
      return out;
    }
    case "utf-16-le":
      return data.toString("utf16le");
    case "utf-16":
      if (data[0] === 0xff && data[1] === 0xfe) return data.subarray(2).toString("utf16le");
      if (data[0] === 0xfe && data[1] === 0xff) return Buffer.from(data.subarray(2)).swap16().toString("utf16le");
      return data.toString("utf16le");
  }
  throw new PyError(`unknown encoding: ${encoding}`);
}

export function encodeText(text: string, encoding = "utf-8", errors = "strict"): Buffer {
  const enc = normEncoding(encoding);
  switch (enc) {
    case "utf-8":
      return Buffer.from(text, "utf8");
    case "utf-8-sig":
      return Buffer.concat([Buffer.from([0xef, 0xbb, 0xbf]), Buffer.from(text, "utf8")]);
    case "utf-16-le":
      return Buffer.from(text, "utf16le");
    case "utf-16":
      return Buffer.concat([Buffer.from([0xff, 0xfe]), Buffer.from(text, "utf16le")]);
    case "latin-1":
    case "ascii":
    case "cp1252": {
      const limit = enc === "ascii" ? 0x80 : 0x100;
      const out: number[] = [];
      let i = 0;
      for (const ch of text) {
        const c = ch.codePointAt(0)!;
        let byte = -1;
        if (c < limit && !(enc === "cp1252" && c >= 0x80 && c < 0xa0 && CP1252_HIGH[c - 0x80] >= 0)) byte = c;
        if (enc === "cp1252" && byte < 0) {
          const j = CP1252_HIGH.indexOf(c);
          if (j >= 0) byte = 0x80 + j;
          else if (c >= 0x80 && c < 0xa0 && CP1252_HIGH[c - 0x80] < 0) byte = -1;
        }
        if (byte < 0) {
          if (errors === "strict")
            throw new PyError(`'${enc}' codec can't encode character ${strRepr(ch)} in position ${i}`);
          if (errors === "replace") out.push(0x3f);
        } else out.push(byte);
        i++;
      }
      return Buffer.from(out);
    }
  }
  throw new PyError(`unknown encoding: ${encoding}`);
}

/** Universal newlines on read. */
export function universalNewlines(text: string): string {
  return text.replace(/\r\n?/g, "\n");
}

/** Text-mode write translation: newline=None writes os.linesep. */
function translateOut(text: string, newline: string | null | undefined): string {
  if (newline === "" || newline === "\n") return text;
  if (newline === undefined || newline === null) return IS_WINDOWS ? text.replace(/\n/g, "\r\n") : text;
  return text.replace(/\n/g, newline);
}

// ---------------------------------------------------------------------------
// pathlib

const P = IS_WINDOWS ? nodePath.win32 : nodePath.posix;
const SEP = IS_WINDOWS ? "\\" : "/";

function splitRoot(p: string): [string, string] {
  if (IS_WINDOWS) {
    const s = p.replace(/\//g, "\\");
    const root = nodePath.win32.parse(s).root;
    // pathlib keeps a drive without a separator ("C:") distinct from "C:\".
    return [root, s.slice(root.length)];
  }
  if (p.startsWith("//") && !p.startsWith("///")) return ["//", p.slice(2)];
  if (p.startsWith("/")) return ["/", p.replace(/^\/+/, "")];
  return ["", p];
}

/** pathlib.Path: lexical normalisation like pathlib, file operations through node:fs. */
export class Path {
  readonly root: string;
  readonly segs: readonly string[];

  constructor(...parts: (string | Path)[]) {
    let root = "";
    let segs: string[] = [];
    for (const part of parts) {
      const s = part instanceof Path ? part.toString() : part;
      const [r, rest] = splitRoot(s);
      if (r) {
        if (IS_WINDOWS && !/[\\]$/.test(r) && /^[A-Za-z]:$/.test(r) && root.toLowerCase().startsWith(r.toLowerCase())) {
          // a drive-relative part on the same drive continues the path
        } else {
          root = r;
          segs = [];
        }
      }
      for (const seg of rest.split(IS_WINDOWS ? /[\\/]/ : /\//)) {
        if (seg === "" || seg === ".") continue;
        segs.push(seg);
      }
    }
    this.root = root;
    this.segs = segs;
  }

  static cwd(): Path {
    return new Path(process.cwd());
  }
  static home(): Path {
    return new Path(os.homedir());
  }

  toString(): string {
    if (!this.root && !this.segs.length) return ".";
    return this.root + this.segs.join(SEP);
  }
  [Symbol.toPrimitive](): string {
    return this.toString();
  }
  as_posix(): string {
    return this.toString().replace(/\\/g, "/");
  }
  /** `self / part` */
  join(...parts: (string | Path)[]): Path {
    return new Path(this, ...parts);
  }
  get name(): string {
    return this.segs.length ? this.segs[this.segs.length - 1] : "";
  }
  get suffix(): string {
    const n = this.name;
    const i = n.lastIndexOf(".");
    return i > 0 && i < n.length - 1 ? n.slice(i) : "";
  }
  get suffixes(): string[] {
    const n = this.name;
    if (n.endsWith(".")) return [];
    const parts = n.replace(/^\.+/, "").split(".").slice(1);
    return parts.map((p) => "." + p);
  }
  get stem(): string {
    const n = this.name;
    const s = this.suffix;
    return s ? n.slice(0, -s.length) : n;
  }
  get parent(): Path {
    if (!this.segs.length) return this;
    const p = Object.create(Path.prototype) as Path;
    (p as any).root = this.root;
    (p as any).segs = this.segs.slice(0, -1);
    return p;
  }
  get parents(): Path[] {
    const out: Path[] = [];
    let p: Path = this;
    while (p.segs.length) {
      p = p.parent;
      out.push(p);
    }
    return out;
  }
  get parts(): string[] {
    return this.root ? [this.root, ...this.segs] : [...this.segs];
  }
  get drive(): string {
    return IS_WINDOWS ? this.root.replace(/\\$/, "") : "";
  }
  with_name(name: string): Path {
    if (!this.name) throw new ValueError(`${repr(this)} has an empty name`);
    if (!name || name.includes("/") || (IS_WINDOWS && name.includes("\\")) || name === ".")
      throw new ValueError(`Invalid name ${strRepr(name)}`);
    return new Path(this.parent, name);
  }
  with_suffix(suffix: string): Path {
    if (suffix && (!suffix.startsWith(".") || suffix === "."))
      throw new ValueError(`Invalid suffix ${strRepr(suffix)}`);
    if (!this.name) throw new ValueError(`${repr(this)} has an empty name`);
    return new Path(this.parent, this.stem + suffix);
  }
  with_stem(stem: string): Path {
    return this.with_name(stem + this.suffix);
  }
  is_absolute(): boolean {
    return IS_WINDOWS ? /^([A-Za-z]:\\|\\\\)/.test(this.root) : this.root.startsWith("/");
  }
  absolute(): Path {
    return this.is_absolute() ? this : new Path(process.cwd(), this);
  }
  /** resolve(): make absolute, follow links in the existing prefix, collapse "..". */
  resolve(): Path {
    const abs = P.resolve(this.toString());
    let existing = abs;
    const tail: string[] = [];
    for (;;) {
      try {
        const real = fs.realpathSync.native(existing);
        return new Path(real, ...tail.reverse());
      } catch {
        const parent = P.dirname(existing);
        if (parent === existing) return new Path(abs);
        tail.push(P.basename(existing));
        existing = parent;
      }
    }
  }
  private key(): string {
    const s = this.toString();
    return IS_WINDOWS ? s.toLowerCase() : s;
  }
  equals(other: Path | string): boolean {
    const o = other instanceof Path ? other : new Path(other);
    return this.key() === o.key();
  }
  hkey(): string {
    return this.key();
  }
  __eq__(other: unknown): boolean {
    return other instanceof Path && this.equals(other);
  }
  __lt__(other: Path): boolean {
    const a = IS_WINDOWS ? this.parts.map((x) => x.toLowerCase()) : this.parts;
    const b = IS_WINDOWS ? other.parts.map((x) => x.toLowerCase()) : other.parts;
    return cmp(a, b) < 0;
  }
  relative_to(other: Path | string): Path {
    const o = other instanceof Path ? other : new Path(other);
    const same = (x: string, y: string) => (IS_WINDOWS ? x.toLowerCase() === y.toLowerCase() : x === y);
    if (
      !same(this.root, o.root) ||
      o.segs.length > this.segs.length ||
      !o.segs.every((s, i) => same(s, this.segs[i]))
    ) {
      throw new ValueError(`${strRepr(this.toString())} is not in the subpath of ${strRepr(o.toString())}`);
    }
    return new Path(...this.segs.slice(o.segs.length));
  }
  is_relative_to(other: Path | string): boolean {
    try {
      this.relative_to(other);
      return true;
    } catch {
      return false;
    }
  }
  private st(follow = true): fs.Stats | undefined {
    try {
      return follow ? fs.statSync(this.toString()) : fs.lstatSync(this.toString());
    } catch {
      return undefined;
    }
  }
  exists(): boolean {
    return this.st() !== undefined;
  }
  is_file(): boolean {
    return this.st()?.isFile() ?? false;
  }
  is_dir(): boolean {
    return this.st()?.isDirectory() ?? false;
  }
  is_symlink(): boolean {
    return this.st(false)?.isSymbolicLink() ?? false;
  }
  stat(): { st_size: number; st_mtime: number; st_mtime_ns: bigint; st_mode: number } {
    try {
      const s = fs.statSync(this.toString(), { bigint: true });
      return {
        st_size: Number(s.size),
        st_mtime: Number(s.mtimeNs) / 1e9,
        st_mtime_ns: s.mtimeNs,
        st_mode: Number(s.mode),
      };
    } catch (e) {
      wrapFsError(e, this.toString());
    }
  }
  samefile(other: Path | string): boolean {
    const a = this.stat_ino();
    const b = (other instanceof Path ? other : new Path(other)).stat_ino();
    return a === b;
  }
  private stat_ino(): string {
    try {
      const s = fs.statSync(this.toString(), { bigint: true });
      return `${s.dev}:${s.ino}`;
    } catch (e) {
      wrapFsError(e, this.toString());
    }
  }
  read_bytes(): Buffer {
    try {
      return fs.readFileSync(this.toString());
    } catch (e) {
      wrapFsError(e, this.toString());
    }
  }
  /** read_text(encoding, errors, newline): universal newlines unless newline is "". */
  read_text(encoding?: string | null, errors = "strict", newline?: string | null): string {
    const text = decodeText(this.read_bytes(), encoding ?? localeEncoding(), errors);
    return newline === "" ? text : universalNewlines(text);
  }
  write_bytes(data: Uint8Array): number {
    try {
      fs.writeFileSync(this.toString(), data);
    } catch (e) {
      wrapFsError(e, this.toString());
    }
    return data.length;
  }
  /** write_text(data, encoding, errors, newline): newline=None writes os.linesep. */
  write_text(data: string, encoding?: string | null, errors = "strict", newline?: string | null): number {
    this.write_bytes(encodeText(translateOut(data, newline), encoding ?? localeEncoding(), errors));
    return data.length;
  }
  mkdir(parents = false, exist_ok = false): void {
    const s = this.toString();
    try {
      if (parents) {
        if (this.is_dir()) {
          if (!exist_ok) throw Object.assign(new Error(`File exists: '${s}'`), { code: "EEXIST", errno: 17 });
          return;
        }
        fs.mkdirSync(s, { recursive: true });
        if (!this.is_dir()) throw Object.assign(new Error(`File exists: '${s}'`), { code: "EEXIST", errno: 17 });
      } else {
        try {
          fs.mkdirSync(s);
        } catch (e: any) {
          if (e.code === "EEXIST" && exist_ok && this.is_dir()) return;
          throw e;
        }
      }
    } catch (e) {
      wrapFsError(e, s);
    }
  }
  unlink(missing_ok = false): void {
    try {
      fs.unlinkSync(this.toString());
    } catch (e: any) {
      if (missing_ok && e.code === "ENOENT") return;
      wrapFsError(e, this.toString());
    }
  }
  rmdir(): void {
    try {
      fs.rmdirSync(this.toString());
    } catch (e) {
      wrapFsError(e, this.toString());
    }
  }
  touch(exist_ok = true): void {
    const s = this.toString();
    if (this.exists()) {
      if (!exist_ok) wrapFsError(Object.assign(new Error(`File exists: '${s}'`), { code: "EEXIST", errno: 17 }), s);
      const now = new Date();
      fs.utimesSync(s, now, now);
      return;
    }
    try {
      fs.closeSync(fs.openSync(s, "a"));
    } catch (e) {
      wrapFsError(e, s);
    }
  }
  /** rename(target): fails on Windows when the target exists, like os.rename. */
  rename(target: Path | string): Path {
    const t = target instanceof Path ? target : new Path(target);
    if (IS_WINDOWS && t.exists())
      wrapFsError(
        Object.assign(new Error(`Cannot create a file when that file already exists: '${this}' -> '${t}'`), {
          code: "EEXIST",
          errno: 17,
        }),
        t.toString(),
      );
    try {
      fs.renameSync(this.toString(), t.toString());
    } catch (e) {
      wrapFsError(e, this.toString());
    }
    return t;
  }
  /** replace(target): overwrite, like os.replace. */
  replace(target: Path | string): Path {
    const t = target instanceof Path ? target : new Path(target);
    try {
      fs.renameSync(this.toString(), t.toString());
    } catch (e) {
      wrapFsError(e, this.toString());
    }
    return t;
  }
  /** iterdir(), in the directory's own order like os.listdir. */
  iterdir(): Path[] {
    try {
      return fs.readdirSync(this.toString()).map((n) => this.join(n));
    } catch (e) {
      wrapFsError(e, this.toString());
    }
  }
  /** glob(pattern) for simple patterns ("*.obj", "sub/*.lib", "**" + "/x"). */
  glob(pattern: string): Path[] {
    return globWalk(this, pattern.split(/[\\/]/));
  }
  rglob(pattern: string): Path[] {
    return globWalk(this, ["**", ...pattern.split(/[\\/]/)]);
  }
}

function globToRegex(seg: string): RegExp {
  let re = "";
  for (let i = 0; i < seg.length; i++) {
    const c = seg[i];
    if (c === "*") re += "[^/\\\\]*";
    else if (c === "?") re += "[^/\\\\]";
    else if (c === "[") {
      const j = seg.indexOf("]", i + 1);
      if (j < 0) re += "\\[";
      else {
        let cls = seg.slice(i + 1, j);
        if (cls.startsWith("!")) cls = "^" + cls.slice(1);
        re += "[" + cls.replace(/\\/g, "\\\\") + "]";
        i = j;
      }
    } else re += c.replace(/[.+^${}()|\\]/g, "\\$&");
  }
  return new RegExp("^" + re + "$", IS_WINDOWS ? "is" : "s");
}

function globWalk(base: Path, segs: string[]): Path[] {
  if (!segs.length) return [base];
  const [head, ...rest] = segs;
  if (head === "**") {
    const out: Path[] = [];
    const visit = (dir: Path) => {
      out.push(...globWalk(dir, rest));
      let names: fs.Dirent[] = [];
      try {
        names = fs.readdirSync(dir.toString(), { withFileTypes: true });
      } catch {
        return;
      }
      for (const d of names) if (d.isDirectory() && !d.isSymbolicLink()) visit(dir.join(d.name));
    };
    visit(base);
    const seen = new Set<string>();
    return out.filter((p) => (seen.has(p.toString()) ? false : (seen.add(p.toString()), true)));
  }
  if (!/[*?[]/.test(head)) {
    const p = base.join(head);
    if (!rest.length) return p.exists() ? [p] : [];
    return p.is_dir() ? globWalk(p, rest) : [];
  }
  const re = globToRegex(head);
  let names: fs.Dirent[] = [];
  try {
    names = fs.readdirSync(base.toString(), { withFileTypes: true });
  } catch {
    return [];
  }
  const out: Path[] = [];
  for (const d of names) {
    if (d.name.startsWith(".") && !head.startsWith(".")) {
      // pathlib's glob matches hidden files with "*" too
    }
    if (!re.test(d.name)) continue;
    const p = base.join(d.name);
    if (rest.length) {
      if (p.is_dir()) out.push(...globWalk(p, rest));
    } else out.push(p);
  }
  return out;
}

/** Path or str argument */
export const path = (p: string | Path) => (p instanceof Path ? p : new Path(p));

/** The module directory of an ESM file, as `Path(__file__).resolve().parent`. */
export function here(url: string): Path {
  return new Path(fileURLToPath(url)).resolve().parent;
}
/** `Path(__file__).resolve()` */
export function thisFile(url: string): Path {
  return new Path(fileURLToPath(url)).resolve();
}

// ---------------------------------------------------------------------------
// os, shutil, tempfile

export const environ: Record<string, string | undefined> = process.env;
export function getenv(name: string, dflt?: string): string | undefined {
  const v = process.env[name];
  return v === undefined ? dflt : v;
}

export const shutil = {
  copyfile(src: Path | string, dst: Path | string): Path | string {
    if (path(src).equals(path(dst)) || (path(dst).exists() && path(src).samefile(dst))) {
      throw new PyError(`${repr(String(src))} and ${repr(String(dst))} are the same file`);
    }
    try {
      fs.copyFileSync(String(src), String(dst));
    } catch (e) {
      wrapFsError(e, String(src));
    }
    return dst;
  },
  /** copy(): file contents and permission bits; a directory target keeps the name. */
  copy(src: Path | string, dst: Path | string): Path | string {
    let target = path(dst);
    if (target.is_dir()) target = target.join(path(src).name);
    try {
      fs.copyFileSync(String(src), target.toString());
      fs.chmodSync(target.toString(), fs.statSync(String(src)).mode);
    } catch (e) {
      wrapFsError(e, String(src));
    }
    return typeof dst === "string" ? target.toString() : target;
  },
  copy2(src: Path | string, dst: Path | string): Path | string {
    const out = shutil.copy(src, dst);
    const s = fs.statSync(String(src));
    fs.utimesSync(String(out), s.atime, s.mtime);
    return out;
  },
  rmtree(p: Path | string, ignore_errors = false): void {
    try {
      fs.rmSync(String(p), { recursive: true, force: false });
    } catch (e) {
      if (!ignore_errors) wrapFsError(e, String(p));
    }
  },
  copytree(src: Path | string, dst: Path | string, dirs_exist_ok = false): Path | string {
    if (!dirs_exist_ok && path(dst).exists())
      wrapFsError(Object.assign(new Error(`File exists: '${dst}'`), { code: "EEXIST", errno: 17 }), String(dst));
    fs.cpSync(String(src), String(dst), { recursive: true, preserveTimestamps: true });
    return dst;
  },
  which(cmd: string): string | null {
    const exts = IS_WINDOWS ? (process.env.PATHEXT ?? ".EXE").split(";") : [""];
    for (const dir of (process.env.PATH ?? "").split(nodePath.delimiter)) {
      for (const ext of exts) {
        const p = nodePath.join(dir, cmd + (cmd.toLowerCase().endsWith(ext.toLowerCase()) ? "" : ext));
        try {
          if (fs.statSync(p).isFile()) return p;
        } catch {}
      }
    }
    return null;
  },
};

/** `with tempfile.TemporaryDirectory() as tmp:` */
export function withTempDir<T>(fn: (dir: string) => T, prefix = "tmp", dir?: string): T {
  const base = dir ?? os.tmpdir();
  const d = fs.mkdtempSync(nodePath.join(base, prefix));
  try {
    return fn(d);
  } finally {
    fs.rmSync(d, { recursive: true, force: true });
  }
}

/** tempfile.mkdtemp() */
export function mkdtemp(prefix = "tmp", dir?: string): string {
  return fs.mkdtempSync(nodePath.join(dir ?? os.tmpdir(), prefix));
}

// ---------------------------------------------------------------------------
// subprocess

/** subprocess.list2cmdline: the exact command line Python builds on Windows. */
export function list2cmdline(seq: readonly string[]): string {
  const result: string[] = [];
  for (const arg of seq) {
    let bs: string[] = [];
    if (result.length) result.push(" ");
    const needquote = arg.includes(" ") || arg.includes("\t") || !arg;
    if (needquote) result.push('"');
    for (const c of arg) {
      if (c === "\\") bs.push(c);
      else if (c === '"') {
        result.push("\\".repeat(bs.length * 2));
        bs = [];
        result.push('\\"');
      } else {
        if (bs.length) {
          result.push(...bs);
          bs = [];
        }
        result.push(c);
      }
    }
    if (bs.length) result.push(...bs);
    if (needquote) {
      result.push(...bs);
      result.push('"');
    }
  }
  return result.join("");
}

export const PIPE = -1;
export const STDOUT = -2;
export const DEVNULL = -3;

export interface RunOptions {
  check?: boolean;
  capture_output?: boolean;
  stdout?: number | null;
  stderr?: number | null;
  stdin?: number | null;
  text?: boolean;
  universal_newlines?: boolean;
  encoding?: string;
  errors?: string;
  cwd?: string | Path;
  env?: Record<string, string | undefined>;
  input?: string | Uint8Array;
  timeout?: number;
}

export interface CompletedProcess {
  args: unknown;
  returncode: number;
  stdout: any;
  stderr: any;
}

function runImpl(args: readonly (string | Path)[] | string, opts: RunOptions = {}): CompletedProcess {
  const argv = typeof args === "string" ? args : args.map(String);
  const capture = !!opts.capture_output;
  const outMode = capture ? PIPE : (opts.stdout ?? null);
  const errMode = capture ? PIPE : (opts.stderr ?? null);
  const textMode = !!(opts.text || opts.universal_newlines || opts.encoding || opts.errors);
  const pipe = (m: number | null) => (m === PIPE ? "pipe" : m === DEVNULL ? "ignore" : "inherit");
  const stdio: SpawnSyncOptions["stdio"] = [
    opts.input !== undefined ? "pipe" : opts.stdin === DEVNULL ? "ignore" : "inherit",
    pipe(outMode),
    errMode === STDOUT ? (outMode === PIPE ? "pipe" : "inherit") : pipe(errMode),
  ];
  let file: string;
  let list: string[];
  const spawnOpts: SpawnSyncOptions = {
    cwd: opts.cwd === undefined ? undefined : String(opts.cwd),
    env: opts.env as NodeJS.ProcessEnv | undefined,
    stdio,
    maxBuffer: 1 << 30,
    timeout: opts.timeout === undefined ? undefined : opts.timeout * 1000,
    windowsHide: true,
  };
  if (opts.input !== undefined)
    spawnOpts.input =
      typeof opts.input === "string" ? encodeText(opts.input, opts.encoding ?? localeEncoding()) : opts.input;
  if (typeof argv === "string") {
    file = argv;
    list = [];
    spawnOpts.shell = false;
    if (IS_WINDOWS) {
      spawnOpts.windowsVerbatimArguments = true;
      const exe = argv.match(/^"([^"]*)"|^(\S+)/);
      file = exe ? (exe[1] ?? exe[2]) : argv;
      list = [argv.slice(exe ? exe[0].length : argv.length).replace(/^ /, "")].filter((x) => x);
    } else {
      throw new PyError("a string command needs shell=True outside Windows");
    }
  } else {
    file = argv[0];
    list = argv.slice(1);
    if (IS_WINDOWS) {
      spawnOpts.windowsVerbatimArguments = true;
      // Python passes list2cmdline(args) as the whole command line.
      const line = list2cmdline(argv);
      list = [line.slice(list2cmdline([argv[0]]).length + 1)].filter((x) => x.length);
    }
  }
  const merged = errMode === STDOUT && outMode === PIPE;
  let res;
  let mergedOut: Buffer | null = null;
  if (merged) {
    // stderr=STDOUT: both handles share one file, so the writes keep their order.
    const tmp = fs.mkdtempSync(nodePath.join(os.tmpdir(), "run"));
    const name = nodePath.join(tmp, "output");
    const fd = fs.openSync(name, "w+");
    try {
      res = spawnSync(file, list, { ...spawnOpts, stdio: [stdio[0], fd, fd] });
      mergedOut = fs.readFileSync(name);
    } finally {
      fs.closeSync(fd);
      fs.rmSync(tmp, { recursive: true, force: true });
    }
  } else res = spawnSync(file, list, spawnOpts);
  if (res.error) {
    const e: any = res.error;
    if (e.code === "ENOENT") {
      // Python names the executable object as given (a Path shows as PosixPath(...)); Windows reports WinError 2.
      const shown = typeof args === "string" ? args : args[0];
      const err = new FileNotFoundError(
        IS_WINDOWS
          ? "[WinError 2] The system cannot find the file specified"
          : `[Errno 2] No such file or directory: ${repr(shown)}`,
      );
      err.errno = "ENOENT";
      throw err;
    }
    if (e.code === "ETIMEDOUT") throw new PyError(`Command '${repr(argv)}' timed out after ${opts.timeout} seconds`);
    throw new OSError_(e.message);
  }
  const conv = (data: Buffer | null | undefined): any => {
    if (data === null || data === undefined) return null;
    if (!textMode) return Buffer.from(data);
    return universalNewlines(decodeText(Buffer.from(data), opts.encoding ?? localeEncoding(), opts.errors ?? "strict"));
  };
  let out = res.stdout as Buffer | null;
  let err = res.stderr as Buffer | null;
  if (merged) {
    out = mergedOut;
    err = null;
  }
  const cp: CompletedProcess = {
    args,
    returncode: res.status ?? (res.signal ? -1 : 0),
    stdout: outMode === PIPE ? conv(out) : null,
    stderr: errMode === PIPE ? conv(err) : null,
  };
  if (opts.check && cp.returncode !== 0) throw new CalledProcessError(cp.returncode, args, cp.stdout, cp.stderr);
  return cp;
}

/** The subprocess module; `run` is a property so tests can replace it. */
export const subprocess = {
  PIPE,
  STDOUT,
  DEVNULL,
  CalledProcessError,
  run: runImpl as (args: readonly (string | Path)[] | string, opts?: RunOptions) => CompletedProcess,
  check_output(args: readonly (string | Path)[], opts: RunOptions = {}): any {
    return subprocess.run(args, { ...opts, stdout: PIPE, check: true }).stdout;
  },
};

/** `with patch.object(obj, name, value):` */
export function patchObject<T extends object, K extends keyof T, R>(obj: T, name: K, value: T[K], fn: () => R): R {
  const old = obj[name];
  obj[name] = value;
  try {
    return fn();
  } finally {
    obj[name] = old;
  }
}

// ---------------------------------------------------------------------------
// hashlib

export interface Hasher {
  update(data: Uint8Array): Hasher;
  digest(): Buffer;
  hexdigest(): string;
  copy(): Hasher;
}

function hasher(h: Hash): Hasher {
  return {
    update(data: Uint8Array) {
      h.update(data);
      return this;
    },
    digest() {
      return h.copy().digest();
    },
    hexdigest() {
      return h.copy().digest("hex");
    },
    copy() {
      return hasher(h.copy());
    },
  };
}

export const hashlib = {
  sha256(data?: Uint8Array): Hasher {
    const h = hasher(createHash("sha256"));
    if (data) h.update(data);
    return h;
  },
  sha1(data?: Uint8Array): Hasher {
    const h = hasher(createHash("sha1"));
    if (data) h.update(data);
    return h;
  },
  md5(data?: Uint8Array): Hasher {
    const h = hasher(createHash("md5"));
    if (data) h.update(data);
    return h;
  },
  new(name: string, data?: Uint8Array): Hasher {
    const h = hasher(createHash(name.replace("-", "")));
    if (data) h.update(data);
    return h;
  },
};
export const sha256hex = (data: Uint8Array) => createHash("sha256").update(data).digest("hex");

// ---------------------------------------------------------------------------
// json

function jsonStr(s: string, ensureAscii: boolean): string {
  let out = '"';
  for (let i = 0; i < s.length; i++) {
    const c = s.charCodeAt(i);
    const ch = s[i];
    if (ch === '"') out += '\\"';
    else if (ch === "\\") out += "\\\\";
    else if (ch === "\n") out += "\\n";
    else if (ch === "\r") out += "\\r";
    else if (ch === "\t") out += "\\t";
    else if (ch === "\b") out += "\\b";
    else if (ch === "\f") out += "\\f";
    else if (c < 0x20 || (ensureAscii && c > 0x7e)) out += "\\u" + c.toString(16).padStart(4, "0");
    else out += ch;
  }
  return out + '"';
}

function jsonKey(k: unknown): string {
  if (typeof k === "string") return k;
  if (typeof k === "number") return Number.isInteger(k) ? String(k) : floatRepr(k);
  if (k instanceof Float) return floatRepr(k.v);
  if (typeof k === "boolean") return k ? "true" : "false";
  if (k === null || k === undefined) return "null";
  throw new TypeError_(`keys must be str, int, float, bool or None, not ${typeof k}`);
}

export interface DumpsOptions {
  indent?: number | string | null;
  sort_keys?: boolean;
  ensure_ascii?: boolean;
  separators?: [string, string];
}

/** json.dumps with Python's layout: ", " / ": " separators, "," at line ends when indented. */
export function dumps(obj: unknown, opts: DumpsOptions = {}): string {
  const indent =
    opts.indent === undefined || opts.indent === null
      ? null
      : typeof opts.indent === "number"
        ? " ".repeat(opts.indent)
        : opts.indent;
  const ensureAscii = opts.ensure_ascii ?? true;
  const [itemSep, keySep] = opts.separators ?? (indent !== null ? [",", ": "] : [", ", ": "]);
  const enc = (x: unknown, level: number): string => {
    if (x === null || x === undefined) return "null";
    if (x === true) return "true";
    if (x === false) return "false";
    if (typeof x === "number") {
      if (Number.isInteger(x)) return String(x);
      if (Number.isNaN(x)) return "NaN";
      if (!Number.isFinite(x)) return x > 0 ? "Infinity" : "-Infinity";
      return floatRepr(x);
    }
    if (typeof x === "bigint") return x.toString();
    if (x instanceof Float) {
      if (Number.isNaN(x.v)) return "NaN";
      if (!Number.isFinite(x.v)) return x.v > 0 ? "Infinity" : "-Infinity";
      return floatRepr(x.v);
    }
    if (typeof x === "string") return jsonStr(x, ensureAscii);
    let entries: [unknown, unknown][] | null = null;
    let items: unknown[] | null = null;
    if (Array.isArray(x)) items = x;
    else if (x instanceof Map || x instanceof PyDict) entries = [...x.entries()];
    else if (
      typeof x === "object" &&
      !isBytes(x) &&
      !(x instanceof Path) &&
      !(x instanceof Set) &&
      !(x instanceof PySet)
    )
      entries = Object.entries(x as object);
    else throw new TypeError_(`Object of type ${x?.constructor?.name ?? typeof x} is not JSON serializable`);
    const nl = indent !== null ? "\n" + indent.repeat(level + 1) : "";
    const end = indent !== null ? "\n" + indent.repeat(level) : "";
    if (items) {
      if (!items.length) return "[]";
      return "[" + nl + items.map((v) => enc(v, level + 1)).join(itemSep + nl) + end + "]";
    }
    let es = entries!.map(([k, v]) => [jsonKey(k), v] as [string, unknown]);
    if (!es.length) return "{}";
    if (opts.sort_keys) es = sorted(es, (e) => e[0]);
    return (
      "{" + nl + es.map(([k, v]) => jsonStr(k, ensureAscii) + keySep + enc(v, level + 1)).join(itemSep + nl) + end + "}"
    );
  };
  return enc(obj, 0);
}

/** json.loads into plain objects. Objects with integer-like keys lose their order; use loadsMap then. */
export function loads(text: string | Uint8Array): any {
  const s = typeof text === "string" ? text : decodeText(buf(text), "utf-8-sig");
  try {
    return JSON.parse(s, (_k, v) => v);
  } catch (e: any) {
    throw new ValueError(e.message);
  }
}

/** json.loads with every object as a Map, which keeps Python's key order. */
export function loadsMap(text: string | Uint8Array): any {
  const s = typeof text === "string" ? text : decodeText(buf(text), "utf-8-sig");
  let i = 0;
  const ws = () => {
    while (i < s.length && " \t\n\r".includes(s[i])) i++;
  };
  const err = (m: string) => new ValueError(`${m}: line 1 column ${i + 1} (char ${i})`);
  const val = (): any => {
    ws();
    const c = s[i];
    if (c === "{") {
      i++;
      const m = new Map<string, unknown>();
      ws();
      if (s[i] === "}") {
        i++;
        return m;
      }
      for (;;) {
        ws();
        if (s[i] !== '"') throw err("Expecting property name enclosed in double quotes");
        const k = strTok();
        ws();
        if (s[i++] !== ":") throw err("Expecting ':' delimiter");
        m.set(k, val());
        ws();
        if (s[i] === ",") {
          i++;
          continue;
        }
        if (s[i] === "}") {
          i++;
          return m;
        }
        throw err("Expecting ',' delimiter");
      }
    }
    if (c === "[") {
      i++;
      const a: unknown[] = [];
      ws();
      if (s[i] === "]") {
        i++;
        return a;
      }
      for (;;) {
        a.push(val());
        ws();
        if (s[i] === ",") {
          i++;
          continue;
        }
        if (s[i] === "]") {
          i++;
          return a;
        }
        throw err("Expecting ',' delimiter");
      }
    }
    if (c === '"') return strTok();
    const m = /^(-?(?:0|[1-9]\d*))(\.\d+)?([eE][-+]?\d+)?|^(true|false|null|NaN|Infinity|-Infinity)/.exec(s.slice(i));
    if (!m) throw err("Expecting value");
    i += m[0].length;
    if (m[4])
      return m[4] === "true"
        ? true
        : m[4] === "false"
          ? false
          : m[4] === "null"
            ? null
            : m[4] === "NaN"
              ? NaN
              : m[4] === "Infinity"
                ? Infinity
                : -Infinity;
    if (m[2] || m[3]) return new Float(Number(m[0]));
    return Number(m[0]);
  };
  const strTok = (): string => {
    const start = i;
    i++;
    while (i < s.length && s[i] !== '"') i += s[i] === "\\" ? 2 : 1;
    i++;
    return JSON.parse(s.slice(start, i));
  };
  const v = val();
  ws();
  if (i !== s.length) throw err("Extra data");
  return v;
}

// ---------------------------------------------------------------------------
// csv (the excel dialect with a chosen delimiter, QUOTE_MINIMAL)

/** csv.reader over text; rows as string arrays. Blank lines give empty rows, like the C reader. */
export function csv_reader(text: string, delimiter = ","): string[][] {
  const rows: string[][] = [];
  let row: string[] = [];
  let field = "";
  let state: "start" | "field" | "quoted" | "quote_in_quoted" | "eol" = "start";
  let i = 0;
  const endField = () => {
    row.push(field);
    field = "";
  };
  const endRow = () => {
    rows.push(row);
    row = [];
  };
  while (i < text.length) {
    const c = text[i];
    switch (state) {
      case "start":
        if (c === "\n" || c === "\r") {
          // empty line: an empty row
          if (row.length === 0) {
            rows.push([]);
          } else {
            endField();
            endRow();
          }
          if (c === "\r" && text[i + 1] === "\n") i++;
          i++;
          continue;
        }
        if (c === '"') {
          state = "quoted";
          i++;
          continue;
        }
        if (c === delimiter) {
          endField();
          i++;
          continue;
        }
        state = "field";
        continue;
      case "field":
        if (c === "\n" || c === "\r") {
          endField();
          endRow();
          state = "start";
          if (c === "\r" && text[i + 1] === "\n") i++;
          i++;
          continue;
        }
        if (c === delimiter) {
          endField();
          state = "start";
          i++;
          continue;
        }
        field += c;
        i++;
        continue;
      case "quoted":
        if (c === '"') {
          state = "quote_in_quoted";
          i++;
          continue;
        }
        field += c;
        i++;
        continue;
      case "quote_in_quoted":
        if (c === '"') {
          field += '"';
          state = "quoted";
          i++;
          continue;
        }
        if (c === delimiter) {
          endField();
          state = "start";
          i++;
          continue;
        }
        if (c === "\n" || c === "\r") {
          endField();
          endRow();
          state = "start";
          if (c === "\r" && text[i + 1] === "\n") i++;
          i++;
          continue;
        }
        field += c;
        state = "field";
        i++;
        continue;
    }
  }
  if (state === "quoted") {
    // csv.Error in strict mode; the default dialect accepts the unterminated field at EOF only in non-strict newline=''... keep the data.
    endField();
    endRow();
  } else if (state !== "start" || row.length) {
    endField();
    endRow();
  }
  // A start-state row with fields means the line ended after a delimiter.
  return rows;
}

export type Row = Record<string, string | null> & { __rest__?: string[] };

/** csv.DictReader over text: the first row names the fields; empty rows are skipped. */
export function DictReader(text: string, delimiter = ","): Row[] {
  const rows = csv_reader(text, delimiter);
  let k = 0;
  while (k < rows.length && rows[k].length === 0) k++;
  if (k >= rows.length) return [];
  const names = rows[k];
  const out: Row[] = [];
  for (const r of rows.slice(k + 1)) {
    if (r.length === 0) continue;
    const row = Object.create(null) as Row;
    names.forEach((n, j) => {
      row[n] = j < r.length ? r[j] : null;
    });
    if (r.length > names.length) row.__rest__ = r.slice(names.length);
    out.push(row);
  }
  return out;
}

/** The field names a DictReader takes from the first non-empty row. */
export function csv_fieldnames(text: string, delimiter = ","): string[] | null {
  const rows = csv_reader(text, delimiter);
  for (const r of rows) if (r.length) return r;
  return null;
}

function csvField(x: unknown, delimiter: string, lineterminator: string): string {
  const s =
    x === null || x === undefined
      ? ""
      : typeof x === "string"
        ? x
        : x instanceof Float || typeof x === "number"
          ? repr(x)
          : str(x);
  const special =
    s.includes(delimiter) ||
    s.includes('"') ||
    s.includes("\n") ||
    s.includes("\r") ||
    [...lineterminator].some((c) => s.includes(c));
  return special ? '"' + s.replace(/"/g, '""') + '"' : s;
}

/** csv.writer collecting text; `value` holds what was written. */
export class CsvWriter {
  value = "";
  delimiter: string;
  lineterminator: string;
  constructor(delimiter = ",", lineterminator = "\r\n") {
    this.delimiter = delimiter;
    this.lineterminator = lineterminator;
  }
  writerow(row: Iterable<unknown>): void {
    const fields = [...row];
    if (fields.length === 1 && (fields[0] === "" || fields[0] === null || fields[0] === undefined)) {
      this.value += '""' + this.lineterminator;
      return;
    }
    this.value +=
      fields.map((f) => csvField(f, this.delimiter, this.lineterminator)).join(this.delimiter) + this.lineterminator;
  }
  writerows(rows: Iterable<Iterable<unknown>>): void {
    for (const r of rows) this.writerow(r);
  }
}

// ---------------------------------------------------------------------------
// re

/** re.findall: whole matches without groups, the group with one, tuples with several. */
export function findall(re: RegExp, text: string): any[] {
  const g = re.global ? re : new RegExp(re.source, re.flags + "g");
  g.lastIndex = 0;
  const out: any[] = [];
  let m: RegExpExecArray | null;
  while ((m = g.exec(text))) {
    if (m.length === 1) out.push(m[0]);
    else if (m.length === 2) out.push(m[1] ?? "");
    else out.push(m.slice(1).map((x) => x ?? ""));
    if (m[0] === "") g.lastIndex++;
  }
  return out;
}

/** re.fullmatch */
export function fullmatch(re: RegExp, text: string): RegExpExecArray | null {
  const a = new RegExp("^(?:" + re.source + ")$", re.flags.replace("g", "").replace("m", ""));
  return a.exec(text);
}

/** re.search */
export function search(re: RegExp, text: string): RegExpExecArray | null {
  const a = new RegExp(re.source, re.flags.replace("g", ""));
  return a.exec(text);
}

/** re.match: anchored at the start only. */
export function match(re: RegExp, text: string): RegExpExecArray | null {
  const a = new RegExp(re.source, re.flags.replace("g", "") + "y");
  a.lastIndex = 0;
  return a.exec(text);
}

/** re.finditer */
export function finditer(re: RegExp, text: string): RegExpExecArray[] {
  const g = new RegExp(re.source, re.flags.includes("g") ? re.flags : re.flags + "g");
  const out: RegExpExecArray[] = [];
  let m: RegExpExecArray | null;
  while ((m = g.exec(text))) {
    out.push(m);
    if (m[0] === "") g.lastIndex++;
  }
  return out;
}

// ---------------------------------------------------------------------------
// str methods with Python semantics

const WS =
  " \t\n\r\x0b\x0c\x1c\x1d\x1e\x1f\x85\xa0\u1680\u2000\u2001\u2002\u2003\u2004\u2005\u2006\u2007\u2008\u2009\u200a\u2028\u2029\u202f\u205f\u3000";

export function strip(s: string, chars?: string | null): string {
  return rstrip(lstrip(s, chars), chars);
}
export function lstrip(s: string, chars?: string | null): string {
  const set = chars ?? WS;
  let i = 0;
  while (i < s.length && set.includes(s[i])) i++;
  return s.slice(i);
}
export function rstrip(s: string, chars?: string | null): string {
  const set = chars ?? WS;
  let e = s.length;
  while (e > 0 && set.includes(s[e - 1])) e--;
  return s.slice(0, e);
}
/** str.split(sep=None, maxsplit=-1) */
export function split(s: string, sep?: string | null, maxsplit = -1): string[] {
  if (sep === undefined || sep === null) {
    const out: string[] = [];
    let i = 0;
    while (i < s.length) {
      while (i < s.length && WS.includes(s[i])) i++;
      if (i >= s.length) break;
      if (maxsplit >= 0 && out.length === maxsplit) {
        out.push(rstrip(s.slice(i)));
        return out;
      }
      let j = i;
      while (j < s.length && !WS.includes(s[j])) j++;
      out.push(s.slice(i, j));
      i = j;
    }
    return out;
  }
  if (sep === "") throw new ValueError("empty separator");
  const parts = s.split(sep);
  if (maxsplit < 0 || parts.length <= maxsplit + 1) return parts;
  return [...parts.slice(0, maxsplit), parts.slice(maxsplit).join(sep)];
}
/** str.rsplit(sep, maxsplit) */
export function rsplit(s: string, sep?: string | null, maxsplit = -1): string[] {
  if (sep === undefined || sep === null) {
    if (maxsplit < 0) return split(s);
    const out: string[] = [];
    let e = s.length;
    while (e > 0) {
      while (e > 0 && WS.includes(s[e - 1])) e--;
      if (e <= 0) break;
      if (out.length === maxsplit) {
        out.unshift(lstrip(s.slice(0, e)));
        return out;
      }
      let j = e;
      while (j > 0 && !WS.includes(s[j - 1])) j--;
      out.unshift(s.slice(j, e));
      e = j;
    }
    return out;
  }
  const parts = s.split(sep);
  if (maxsplit < 0 || parts.length <= maxsplit + 1) return parts;
  const keep = parts.length - maxsplit;
  return [parts.slice(0, keep).join(sep), ...parts.slice(keep)];
}
export function partition(s: string, sep: string): [string, string, string] {
  const i = s.indexOf(sep);
  return i < 0 ? [s, "", ""] : [s.slice(0, i), sep, s.slice(i + sep.length)];
}
export function rpartition(s: string, sep: string): [string, string, string] {
  const i = s.lastIndexOf(sep);
  return i < 0 ? ["", "", s] : [s.slice(0, i), sep, s.slice(i + sep.length)];
}
/** str.splitlines() */
export function splitlines(s: string, keepends = false): string[] {
  const out: string[] = [];
  const re = /\r\n|[\n\r\x0b\x0c\x1c\x1d\x1e\x85\u2028\u2029]/g;
  let last = 0;
  let m: RegExpExecArray | null;
  while ((m = re.exec(s))) {
    out.push(s.slice(last, keepends ? m.index + m[0].length : m.index));
    last = m.index + m[0].length;
  }
  if (last < s.length) out.push(s.slice(last));
  return out;
}
/** str.startswith(tuple) */
export function startswith(s: string, prefixes: string | readonly string[]): boolean {
  return typeof prefixes === "string" ? s.startsWith(prefixes) : prefixes.some((p) => s.startsWith(p));
}
export function endswith(s: string, suffixes: string | readonly string[]): boolean {
  return typeof suffixes === "string" ? s.endsWith(suffixes) : suffixes.some((p) => s.endsWith(p));
}
export function isdigit(s: string): boolean {
  return s.length > 0 && /^\d+$/u.test(s);
}
export function casefold(s: string): string {
  return s.toLowerCase();
}

// ---------------------------------------------------------------------------
// uuid

/** str(uuid.UUID(bytes=...)) */
export function uuidFromBytes(data: Uint8Array): string {
  const h = buf(data).toString("hex");
  return `${h.slice(0, 8)}-${h.slice(8, 12)}-${h.slice(12, 16)}-${h.slice(16, 20)}-${h.slice(20, 32)}`;
}
/** str(uuid.UUID(bytes_le=...)) */
export function uuidFromBytesLe(data: Uint8Array): string {
  const d = buf(data);
  const be = Buffer.concat([
    Buffer.from(d.subarray(0, 4)).reverse(),
    Buffer.from(d.subarray(4, 6)).reverse(),
    Buffer.from(d.subarray(6, 8)).reverse(),
    d.subarray(8, 16),
  ]);
  return uuidFromBytes(be);
}
/** uuid.UUID(text).bytes_le */
export function uuidBytesLe(text: string): Buffer {
  const h = text.replace(/[{}-]/g, "").replace(/^urn:uuid:/i, "");
  if (!/^[0-9a-fA-F]{32}$/.test(h)) throw new ValueError("badly formed hexadecimal UUID string");
  const be = Buffer.from(h, "hex");
  return Buffer.concat([
    Buffer.from(be.subarray(0, 4)).reverse(),
    Buffer.from(be.subarray(4, 6)).reverse(),
    Buffer.from(be.subarray(6, 8)).reverse(),
    be.subarray(8, 16),
  ]);
}
/** uuid.UUID(text).bytes */
export function uuidBytes(text: string): Buffer {
  const h = text.replace(/[{}-]/g, "").replace(/^urn:uuid:/i, "");
  if (!/^[0-9a-fA-F]{32}$/.test(h)) throw new ValueError("badly formed hexadecimal UUID string");
  return Buffer.from(h, "hex");
}

export function randomHex(n: number): string {
  return randomBytes(n).toString("hex");
}

// ---------------------------------------------------------------------------
// argparse (the subset the tools use: options, flags, positionals, one exclusive group)

export const SUPPRESS = "==SUPPRESS==";

interface ArgSpec {
  names: string[];
  dest: string;
  positional: boolean;
  action: "store" | "store_true" | "store_false" | "append" | "store_const" | "count";
  type?: (s: string) => unknown;
  default?: unknown;
  required?: boolean;
  nargs?: "?" | "*" | "+" | number;
  choices?: readonly unknown[];
  help?: string;
  metavar?: string;
  const?: unknown;
  group?: number;
}

export interface ArgOptions {
  dest?: string;
  action?: ArgSpec["action"];
  type?: ((s: string) => unknown) | typeof Path | typeof Number;
  default?: unknown;
  required?: boolean;
  nargs?: ArgSpec["nargs"];
  choices?: readonly unknown[];
  help?: string;
  metavar?: string;
  const?: unknown;
}

export class ArgumentParser {
  private specs: ArgSpec[] = [];
  private groups: { required: boolean; members: ArgSpec[] }[] = [];
  prog: string;
  description?: string;
  constructor(description?: string, prog?: string) {
    this.description = description;
    this.prog = prog ?? nodePath.basename(process.argv[1] ?? "script");
  }
  add_argument(...args: (string | ArgOptions)[]): void {
    this.add(args, undefined);
  }
  add_mutually_exclusive_group(required = false) {
    const g = this.groups.length;
    this.groups.push({ required, members: [] });
    return {
      add_argument: (...args: (string | ArgOptions)[]) => {
        this.groups[g].members.push(this.add(args, g));
      },
    };
  }
  private add(args: (string | ArgOptions)[], group: number | undefined): ArgSpec {
    const names = args.filter((a): a is string => typeof a === "string");
    const o = (args.find((a) => typeof a === "object") ?? {}) as ArgOptions;
    const positional = !names[0].startsWith("-");
    const long = names.find((n) => n.startsWith("--")) ?? names[0];
    const dest = o.dest ?? (positional ? names[0] : long.replace(/^-+/, "").replace(/-/g, "_"));
    let type: ((s: string) => unknown) | undefined;
    if (o.type === Path) type = (s: string) => new Path(s);
    else if (o.type === Number || (o.type as unknown) === int) type = (s: string) => int(s);
    else type = o.type as ((s: string) => unknown) | undefined;
    const action = o.action ?? "store";
    const spec: ArgSpec = {
      names,
      dest,
      positional,
      action,
      type,
      default:
        o.default !== undefined ? o.default : action === "store_true" ? false : action === "store_false" ? true : null,
      required: o.required ?? (positional && o.nargs !== "?" && o.nargs !== "*"),
      nargs: o.nargs,
      choices: o.choices,
      help: o.help,
      metavar: o.metavar,
      const: o.const,
      group,
    };
    this.specs.push(spec);
    return spec;
  }
  format_usage(): string {
    const parts = ["usage:", this.prog, "[-h]"];
    for (const s of this.specs) {
      if (s.help === SUPPRESS) continue;
      const meta = s.metavar ?? (s.positional ? s.dest : s.dest.toUpperCase());
      if (s.positional)
        parts.push(
          s.nargs === "?"
            ? `[${meta}]`
            : s.nargs === "*"
              ? `[${meta} ...]`
              : s.nargs === "+"
                ? `${meta} [${meta} ...]`
                : meta,
        );
      else {
        const flag = s.names[0];
        const body =
          s.action === "store_true" || s.action === "store_false" || s.action === "count" || s.action === "store_const"
            ? flag
            : `${flag} ${meta}`;
        parts.push(s.required ? body : `[${body}]`);
      }
    }
    return parts.join(" ") + "\n";
  }
  print_help(): void {
    let out = this.format_usage();
    if (this.description) out += "\n" + this.description + "\n";
    const pos = this.specs.filter((s) => s.positional && s.help !== SUPPRESS);
    if (pos.length) {
      out += "\npositional arguments:\n";
      for (const s of pos) out += `  ${s.metavar ?? s.dest}${s.help ? "  " + s.help : ""}\n`;
    }
    out += "\noptions:\n  -h, --help  show this help message and exit\n";
    for (const s of this.specs.filter((s) => !s.positional && s.help !== SUPPRESS)) {
      const meta = s.action === "store" || s.action === "append" ? " " + (s.metavar ?? s.dest.toUpperCase()) : "";
      out += `  ${s.names.map((n) => n + meta).join(", ")}${s.help ? "  " + s.help : ""}\n`;
    }
    writeOut(out);
  }
  error(message: string): never {
    writeErr(this.format_usage() + `${this.prog}: error: ${message}\n`);
    throw new SystemExit(2);
  }
  parse_args(argv: string[] = process.argv.slice(2)): any {
    const ns: Record<string, unknown> = {};
    for (const s of this.specs) ns[s.dest] = s.default;
    const seen = new Set<ArgSpec>();
    const positionals: string[] = [];
    const conv = (s: ArgSpec, v: string): unknown => {
      let x: unknown = v;
      if (s.type) {
        try {
          x = s.type(v);
        } catch {
          this.error(`argument ${s.names.join("/")}: invalid ${s.type === undefined ? "" : "value"}: ${strRepr(v)}`);
        }
      }
      if (s.choices && !s.choices.some((c) => eq(c, x))) {
        this.error(
          `argument ${s.names.join("/")}: invalid choice: ${repr(x)} (choose from ${s.choices.map(repr).join(", ")})`,
        );
      }
      return x;
    };
    const longs = this.specs.filter((s) => !s.positional);
    const find = (opt: string): ArgSpec => {
      const exact = longs.find((s) => s.names.includes(opt));
      if (exact) return exact;
      if (opt.startsWith("--")) {
        const hits = longs.filter((s) => s.names.some((n) => n.startsWith("--") && n.startsWith(opt)));
        if (hits.length === 1) return hits[0];
        if (hits.length > 1) {
          const names = hits.flatMap((s) => s.names.filter((n) => n.startsWith(opt)));
          this.error(`ambiguous option: ${opt} could match ${names.join(", ")}`);
        }
      }
      this.error(`unrecognized arguments: ${opt}`);
    };
    let i = 0;
    let rest = false;
    while (i < argv.length) {
      const a = argv[i];
      if (rest || !a.startsWith("-") || a === "-" || /^-\d/.test(a)) {
        positionals.push(a);
        i++;
        continue;
      }
      if (a === "--") {
        rest = true;
        i++;
        continue;
      }
      if (a === "-h" || a === "--help") {
        this.print_help();
        throw new SystemExit(0);
      }
      let opt = a;
      let inline: string | undefined;
      const eqAt = a.indexOf("=");
      if (a.startsWith("--") && eqAt > 0) {
        opt = a.slice(0, eqAt);
        inline = a.slice(eqAt + 1);
      }
      const s = find(opt);
      if (s.group !== undefined) {
        for (const other of this.groups[s.group].members) {
          if (other !== s && seen.has(other))
            this.error(`argument ${s.names.join("/")}: not allowed with argument ${other.names.join("/")}`);
        }
      }
      seen.add(s);
      i++;
      if (
        s.action === "store_true" ||
        s.action === "store_false" ||
        s.action === "store_const" ||
        s.action === "count"
      ) {
        if (inline !== undefined)
          this.error(`argument ${s.names.join("/")}: ignored explicit argument ${strRepr(inline)}`);
        ns[s.dest] =
          s.action === "store_true"
            ? true
            : s.action === "store_false"
              ? false
              : s.action === "count"
                ? ((ns[s.dest] as number) ?? 0) + 1
                : s.const;
        continue;
      }
      const takeOne = (): string => {
        if (inline !== undefined) return inline;
        if (i >= argv.length || (argv[i].startsWith("-") && argv[i] !== "-" && !/^-\d/.test(argv[i]))) {
          this.error(`argument ${s.names.join("/")}: expected one argument`);
        }
        return argv[i++];
      };
      if (s.nargs === "*" || s.nargs === "+" || typeof s.nargs === "number") {
        const vals: unknown[] = [];
        if (inline !== undefined) vals.push(conv(s, inline));
        while (i < argv.length && !(argv[i].startsWith("-") && argv[i] !== "-" && !/^-\d/.test(argv[i]))) {
          if (typeof s.nargs === "number" && vals.length >= s.nargs) break;
          vals.push(conv(s, argv[i++]));
        }
        if ((s.nargs === "+" && !vals.length) || (typeof s.nargs === "number" && vals.length !== s.nargs)) {
          this.error(
            `argument ${s.names.join("/")}: expected ${s.nargs === "+" ? "at least one argument" : `${s.nargs} arguments`}`,
          );
        }
        ns[s.dest] = s.action === "append" ? [...((ns[s.dest] as unknown[]) ?? []), vals] : vals;
        continue;
      }
      if (s.nargs === "?") {
        if (inline !== undefined) ns[s.dest] = conv(s, inline);
        else if (i < argv.length && !(argv[i].startsWith("-") && argv[i] !== "-")) ns[s.dest] = conv(s, argv[i++]);
        else ns[s.dest] = s.const ?? null;
        continue;
      }
      const v = conv(s, takeOne());
      ns[s.dest] = s.action === "append" ? [...((ns[s.dest] as unknown[]) ?? []), v] : v;
    }
    const pos = this.specs.filter((s) => s.positional);
    let p = 0;
    for (const s of pos) {
      if (s.nargs === "*" || s.nargs === "+") {
        const need = pos.slice(pos.indexOf(s) + 1).filter((x) => x.nargs !== "?" && x.nargs !== "*").length;
        const take = positionals.slice(p, positionals.length - need);
        if (s.nargs === "+" && !take.length) continue;
        ns[s.dest] = take.map((v) => conv(s, v));
        p += take.length;
        seen.add(s);
      } else if (s.nargs === "?") {
        if (p < positionals.length) {
          ns[s.dest] = conv(s, positionals[p++]);
          seen.add(s);
        }
      } else if (p < positionals.length) {
        ns[s.dest] = conv(s, positionals[p++]);
        seen.add(s);
      }
    }
    if (p < positionals.length) this.error(`unrecognized arguments: ${positionals.slice(p).join(" ")}`);
    const missing = this.specs.filter((s) => s.required && !seen.has(s));
    if (missing.length) {
      this.error(
        `the following arguments are required: ${missing.map((s) => (s.positional ? s.dest : s.names.join("/"))).join(", ")}`,
      );
    }
    for (const g of this.groups) {
      if (g.required && !g.members.some((m) => seen.has(m))) {
        this.error(`one of the arguments ${g.members.map((m) => m.names.join("/")).join(" ")} is required`);
      }
    }
    // A string default goes through the type, as argparse does.
    for (const s of this.specs) {
      if (!seen.has(s) && typeof s.default === "string" && s.type && s.action === "store")
        ns[s.dest] = s.type(s.default);
    }
    return ns;
  }
}

// ---------------------------------------------------------------------------
// datetime

/** datetime.fromtimestamp(t, timezone.utc).isoformat() */
export function utcIso(t: number): string {
  const d = new Date(t * 1000);
  const iso = d
    .toISOString()
    .replace(/\.000Z$/, "+00:00")
    .replace(/Z$/, "+00:00");
  return iso.replace(/\.(\d{3})\+/, (_m, ms) => (ms === "000" ? "+" : `.${ms}000+`));
}

// ---------------------------------------------------------------------------
// CPython's iteration order for a set of non-negative ints (hash(n) == n below 2**61 - 1),
// for the rare message that prints a set as Python built it.

const DUMMY = -1;
const LINEAR_PROBES = 9;
const PERTURB_SHIFT = 5;

export class CIntSet {
  private table: (number | null)[] = new Array(8).fill(null);
  private mask = 7;
  private fill = 0;
  private used = 0;

  get size(): number {
    return this.used;
  }
  has(x: number): boolean {
    return this.table.includes(x);
  }
  add(x: number): void {
    if (this.has(x)) return;
    let i = x & this.mask;
    let perturb = x;
    let freeslot = -1;
    for (;;) {
      let probes = i + LINEAR_PROBES <= this.mask ? LINEAR_PROBES : 0;
      let j = i;
      do {
        const e = this.table[j];
        if (e === null) {
          if (freeslot >= 0) {
            this.used++;
            this.table[freeslot] = x;
            return;
          }
          this.fill++;
          this.used++;
          this.table[j] = x;
          if (this.fill * 5 < this.mask * 3) return;
          this.resize(this.used > 50000 ? this.used * 2 : this.used * 4);
          return;
        }
        if (e === DUMMY && freeslot < 0) freeslot = j;
        j++;
      } while (probes--);
      perturb = Math.floor(perturb / 2 ** PERTURB_SHIFT);
      i = (i * 5 + 1 + perturb) % (this.mask + 1);
    }
  }
  discard(x: number): void {
    const j = this.table.indexOf(x);
    if (j >= 0) {
      this.table[j] = DUMMY;
      this.used--;
    }
  }
  private insertClean(x: number): void {
    let i = x & this.mask;
    let perturb = x;
    for (;;) {
      if (this.table[i] === null) {
        this.table[i] = x;
        return;
      }
      if (i + LINEAR_PROBES <= this.mask) {
        for (let j = 1; j <= LINEAR_PROBES; j++) {
          if (this.table[i + j] === null) {
            this.table[i + j] = x;
            return;
          }
        }
      }
      perturb = Math.floor(perturb / 2 ** PERTURB_SHIFT);
      i = (i * 5 + 1 + perturb) % (this.mask + 1);
    }
  }
  private resize(minused: number): void {
    let size = 8;
    while (size <= minused) size *= 2;
    const old = [...this];
    this.table = new Array(size).fill(null);
    this.mask = size - 1;
    this.fill = this.used = old.length;
    for (const x of old) this.insertClean(x);
  }
  /** set(self): set_merge into an empty set. */
  copy(): CIntSet {
    const out = new CIntSet();
    if (this.used * 5 >= out.mask * 3) out.resize(this.used * 2);
    if (out.mask === this.mask && this.fill === this.used) out.table = [...this.table];
    else for (const x of this) out.insertClean(x);
    out.fill = out.used = this.used;
    return out;
  }
  /** self - other, by CPython's set_difference. */
  difference(other: { size: number; has(x: number): boolean }): CIntSet {
    if (this.used >> 2 > other.size) {
      const out = this.copy();
      for (const x of this) if (other.has(x)) out.discard(x);
      return out;
    }
    const out = new CIntSet();
    for (const x of this) if (!other.has(x)) out.add(x);
    return out;
  }
  *[Symbol.iterator](): IterableIterator<number> {
    for (const e of this.table) if (e !== null && e !== DUMMY) yield e;
  }
  __repr__(): string {
    return this.used ? "{" + [...this].join(", ") + "}" : "set()";
  }
}
