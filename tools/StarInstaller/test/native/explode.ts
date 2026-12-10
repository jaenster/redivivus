// explode.ts: an independent PKWARE Data Compression Library decompressor (binary literals only),
// written from the format as Mark Adler's blast.c documents it, so the MPQ test can check the
// compressed sectors the writers produce without the tree's DCL code they were made with.
//
// Format: byte 0 the literal coding (0 binary, 1 ASCII Huffman - not supported: the writers
// implode binary), byte 1 the dictionary size (4, 5 or 6: 1, 2 or 4 KB). Then, LSB first: a 0
// bit and 8 bits is a literal; a 1 bit is a match: a length code (Huffman), extra length bits, a
// distance code (Huffman) and low distance bits (2 for length 2, else the dictionary bits).
// Length 519 ends the stream. Huffman codes are stored bit-inverted.

// Code lengths, run-length coded: each byte is 16 * (repeat - 1) + length.
const LENLEN = [2, 35, 36, 53, 38, 23];
const DISTLEN = [2, 20, 53, 230, 247, 151, 248];
const BASE = [3, 2, 4, 5, 6, 7, 8, 9, 10, 12, 16, 24, 40, 72, 136, 264];
const EXTRA = [0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8];

type Huffman = { count: number[]; symbol: number[] };

function construct(rep: number[]): Huffman {
  const length: number[] = [];
  for (const r of rep) {
    const len = r & 15;
    for (let n = (r >> 4) + 1; n > 0; n--) length.push(len);
  }
  const count = new Array(14).fill(0);
  for (const l of length) count[l]++;
  const offs = new Array(14).fill(0);
  for (let l = 1; l < 13; l++) offs[l + 1] = offs[l] + count[l];
  const symbol = new Array(length.length).fill(0);
  for (let s = 0; s < length.length; s++) if (length[s]) symbol[offs[length[s]]++] = s;
  return { count, symbol };
}

const lencode = construct(LENLEN);
const distcode = construct(DISTLEN);

export class ExplodeError extends Error {}

export function explode(src: Uint8Array): Uint8Array {
  let pos = 0;
  let bitbuf = 0;
  let bitcnt = 0;
  const out: number[] = [];

  const bits = (need: number): number => {
    let val = bitbuf;
    while (bitcnt < need) {
      if (pos >= src.length) throw new ExplodeError('input ends inside the stream');
      val |= src[pos++] << bitcnt;
      bitcnt += 8;
    }
    bitbuf = val >>> need;
    bitcnt -= need;
    return val & ((1 << need) - 1);
  };

  const decode = (h: Huffman): number => {
    let code = 0, first = 0, index = 0;
    for (let len = 1; len <= 13; len++) {
      code |= bits(1) ^ 1;
      const count = h.count[len];
      if (code < first + count) return h.symbol[index + (code - first)];
      index += count;
      first += count;
      first <<= 1;
      code <<= 1;
    }
    throw new ExplodeError('bad Huffman code');
  };

  const lit = bits(8);
  if (lit !== 0) throw new ExplodeError(`literal coding ${lit} is not supported (binary only)`);
  const dict = bits(8);
  if (dict < 4 || dict > 6) throw new ExplodeError(`bad dictionary size ${dict}`);
  for (;;) {
    if (bits(1)) {
      const sym = decode(lencode);
      const len = BASE[sym] + bits(EXTRA[sym]);
      if (len === 519) break;
      const dbits = len === 2 ? 2 : dict;
      const dist = (decode(distcode) << dbits) + bits(dbits) + 1;
      if (dist > out.length) throw new ExplodeError(`distance ${dist} before the start (at ${out.length})`);
      for (let i = 0; i < len; i++) out.push(out[out.length - dist]);
    } else {
      out.push(bits(8));
    }
  }
  return Uint8Array.from(out);
}
