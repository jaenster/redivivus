import * as coff from "./coff.ts";
import * as data from "./initialized.ts";
import {
  KeyError,
  at,
  type Path,
  Tuple,
  ValueError,
  repr,
  b,
  bslice,
  brstrip,
  int,
  sorted,
  split,
  splitlines,
  struct,
  u32,
} from "./std.ts";

function one<T>(items: T[]): T {
  if (items.length !== 1) {
    throw new ValueError(
      items.length ? "too many values to unpack (expected 1)" : "not enough values to unpack (expected 1, got 0)",
    );
  }
  return items[0];
}

/** zip(a, b, strict=True) */
function zipStrict<A, B>(a: A[], b_: B[]): [A, B][] {
  if (a.length !== b_.length) {
    throw new ValueError(
      a.length < b_.length
        ? "zip() argument 2 is longer than argument 1"
        : "zip() argument 2 is shorter than argument 1",
    );
  }
  return a.map((x, i) => [x, b_[i]]);
}

/**
 * Restore the writable CRT contributions that follow the security cookies.
 *
 * Member starts were inferred from the CRT operands and data symbols.
 * Preserve whole compiler sections, including their internal relocations.
 */
export function initialized_crt(paths: Path[], folder: Path, order: string[]): void {
  const starts = `crt0dat 9de8
    wincrt0 9df0
    fpinit 9e00
    typinfo 9e10 9e14
    sqrt 9e30
    log 9e40
    pow 9e50
    log10 9e60
    sin 9e70
    cos 9e80
    tidtable 9e90
    crt0msg 9e98
    mlock 9f50
    dosmap a070
    cmiscdat a1e0
    winxfltr a208
    _file a290
    ioinit a510
    output a550
    heapinit a558
    floor a55c
    frame a560 a564 a584
    mbctype a5a0
    setlocal aac0
    glstatus aac4
    nlsdata2 aac8
    read abb8
    typname acc0
    tzset acd0
    timeset ace8
    abort ad80
    exsup ad84
    87disp ada0
    87tran add0
    matherr ae30
    fpexcept ae38
    util af20
    fpctrl af48
    stdexcpt af64 - af68 af84 afa4
    ctype afc8
    strftime afd0 b088
    lconv b08c
    nlsdata1 b0c4
    putwch b0d0
    undname b0d4 b0ec b104 b120 b140
    days b158
    adj_fdiv b1c0
    intrncvt b320
    initcon b350
    constpow b358`;
  const members = new Map<string, number[]>();
  for (const line of splitlines(starts)) {
    const [name, ...positions] = split(line);
    members.set(
      name,
      positions.map((x) => (x !== "-" ? 0x740000 + int(x, 16) : 0)),
    );
  }
  const destinations = sorted([...members.values()].flatMap((positions) => positions.filter((v) => v)));
  const spans = new Map<number, number>();
  destinations.forEach((x, k) => spans.set(x, (k + 1 < destinations.length ? destinations[k + 1] : 0x74b614) - x));
  const keys = new Map<number, string>();
  paths.forEach((path, i) => {
    if (!members.has(path.stem)) return;
    const obj = new coff.Object(path.read_bytes());
    if (path.stem === "frame") {
      // The CRT handler sits at 006ca4fc, before Direct3D and QServer.
      const section = one(
        [...obj.symbols()]
          .filter(([at]) => obj.name(at).startsWith("__ehhandler$?CallUnexpected@"))
          .map(([, , s]) => s),
      );
      const h = obj.headers.at(section - 1)!;
      if (!bslice(obj.data, h, h + 7).equals(b(".text$x")) || obj.uint(h + 16) !== 0x1b) {
        throw new ValueError("Unexpected CallUnexpected handler");
      }
      const definition = one([...obj.symbols()].filter(([, , s, , , aux]) => s === section && aux).map(([at]) => at));
      for (const pos of [h, definition]) struct.pack_into("<8s", obj.data, pos, b(".text$wv"));
      obj.put(h + 36, u32((obj.uint(h + 36) & ~0xf00000) | 0x300000));
    }
    const extra = obj.split_asm(i, b(".data"));
    const symbols = new Map<number, string>();
    for (const [at, v, s, , c, aux] of obj.symbols()) {
      if (s > 0 && !v && c === 2 && !aux) symbols.set(s, obj.name(at));
    }
    const sections: [number, number][] = [];
    obj.headers.forEach((h, k) => {
      if (brstrip(bslice(obj.data, h, h + 8), b("\0")).equals(b(".data")) && obj.uint(h + 16))
        sections.push([k + 1, h]);
    });
    const items: data.Part[] = [];
    for (const [[s, h], va] of zipStrict(sections, members.get(path.stem)!)) {
      if (!va) continue;
      const name = extra.has(s) ? extra.get(s)! : symbols.get(s)!;
      if (name === undefined) throw new KeyError(String(s));
      keys.set(va, name.startsWith("_") ? name.slice(1) : name);
      const pos = obj.uint(h + 20);
      const size = obj.uint(h + 16);
      const p = new data.Part(
        i,
        path.stem,
        s,
        name,
        0,
        0,
        size,
        ".data",
        true,
        2,
        bslice(obj.data, pos, pos + size),
        va,
        0,
        name,
      );
      p.size = spans.get(va)!;
      if (p.size < size) throw new ValueError(repr(Tuple.of<unknown>(name, size, p.size)));
      items.push(p);
    }
    data.write_data(obj, items);
    paths[i] = folder.join(path.name);
    obj.write(paths[i]);
  });
  const idx = order.indexOf("__security_cookie_complement");
  if (idx < 0) throw new ValueError("'__security_cookie_complement' is not in list");
  order.splice(idx + 1, 0, ...destinations.map((v) => at(keys, v)));
}

/**
 * Sort the CRT C initializers between __xi_a and the XIY exception hook.
 *
 * Pulling the two SSE2 members by name changes their extraction order.
 * Use the five consecutive pointers at 006cc728 to order the input
 * sections. Keep the DIR32 relocations and the CRT's original functions.
 */
export function c_initializers(paths: Path[], folder: Path): void {
  const sequence = new Map<string, [Buffer, string]>([
    ["onexit", [b(".CRT$XIC"), "___onexitinit"]],
    ["mathfcns", [b(".CRT$XID"), "__sse2_mathfcns_init"]],
    ["_file", [b(".CRT$XIE"), "___initstdio"]],
    ["mbctype", [b(".CRT$XIF"), "___initmbctable"]],
    ["cpu_disp", [b(".CRT$XIG"), "___sse2_available_init"]],
  ]);
  paths.forEach((path, i) => {
    if (!sequence.has(path.stem)) return;
    const [key, target] = sequence.get(path.stem)!;
    sequence.delete(path.stem);
    const obj = new coff.Object(path.read_bytes());
    const sec = one(
      obj.headers.map((h, k) => [k + 1, h]).filter(([, h]) => bslice(obj.data, h, h + 8).equals(b(".CRT$XIC"))),
    )[0];
    const h = obj.headers.at(sec - 1)!;
    const [pos, idx, kind] = struct.unpack_from("<IIH", obj.data, obj.uint(h + 24));
    if (
      obj.uint(h + 16) !== 4 ||
      obj.uint(h + 32) !== 1 ||
      pos !== 0 ||
      kind !== 6 ||
      obj.name(obj.table + idx * 18) !== target
    ) {
      throw new ValueError(`Unexpected C initializer in ${path.name}`);
    }
    for (const at of [h, obj.definition(sec)]) obj.data.set(key, at);
    paths[i] = folder.join(path.name);
    obj.write(paths[i]);
  });
  if (sequence.size) throw new ValueError(`Missing C initializers: ${repr(sorted(sequence.keys()))}`);
}
