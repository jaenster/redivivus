// gen-inputs.ts <dir>
// Writes the comparison harness's input set into <dir>: in/ (what the mopaq cases archive), big/ (a
// file over 16 MB, kept apart so the wildcard cases stay small), cfg/ (order, hardlink, response and
// listfiles) and testsig/ (two test keys, below). Every other byte comes from a fixed-seed generator, so two
// runs give identical files.
import { mkdirSync, writeFileSync, utimesSync, readdirSync, statSync } from 'node:fs';
import { join } from 'node:path';
import { generateKeyPairSync } from 'node:crypto';

const root = process.argv[2];
if (!root) {
  console.error('usage: gen-inputs.ts <dir>');
  process.exit(2);
}

// xorshift32, fixed seed
let s = 0x2024d17e;
const rnd = () => {
  s ^= s << 13; s >>>= 0;
  s ^= s >>> 17;
  s ^= s << 5; s >>>= 0;
  return s;
};
const randomBytes = (n: number) => {
  const b = Buffer.alloc(n);
  for (let i = 0; i < n; i++) b[i] = rnd() & 0xff;
  return b;
};
const words = ['storm', 'mopaq', 'archive', 'sector', 'hash', 'block', 'table', 'listfile', 'diablo',
  'warcraft', 'tristram', 'cathedral', 'horadric', 'cube', 'rune', 'gem', 'socket', 'act'];
const text = (n: number) => {
  let t = '';
  let line = 0;
  while (t.length < n) {
    t += words[rnd() % words.length];
    t += ++line % 9 === 0 ? '\r\n' : ' ';
  }
  return Buffer.from(t.slice(0, n), 'latin1');
};

// PCM WAV: a sine sweep plus a little noise, so the ADPCM/Huffman wave compressors get real audio
function wav(rate: number, channels: number, bits: 8 | 16, seconds: number): Buffer {
  const frames = Math.round(rate * seconds);
  const bps = bits / 8;
  const data = Buffer.alloc(frames * channels * bps);
  let o = 0;
  for (let i = 0; i < frames; i++) {
    const t = i / rate;
    for (let c = 0; c < channels; c++) {
      const f = 220 + 660 * t / seconds + c * 110;
      const v = 0.6 * Math.sin(2 * Math.PI * f * t) + 0.05 * (((rnd() & 0xffff) / 0x8000) - 1);
      if (bits === 16) { data.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(v * 32767))), o); o += 2; }
      else { data[o++] = Math.max(0, Math.min(255, Math.round(128 + v * 127))); }
    }
  }
  const h = Buffer.alloc(44);
  h.write('RIFF', 0, 'ascii'); h.writeUInt32LE(36 + data.length, 4); h.write('WAVE', 8, 'ascii');
  h.write('fmt ', 12, 'ascii'); h.writeUInt32LE(16, 16); h.writeUInt16LE(1, 20); h.writeUInt16LE(channels, 22);
  h.writeUInt32LE(rate, 24); h.writeUInt32LE(rate * channels * bps, 28); h.writeUInt16LE(channels * bps, 32);
  h.writeUInt16LE(bits, 34); h.write('data', 36, 'ascii'); h.writeUInt32LE(data.length, 40);
  return Buffer.concat([h, data]);
}

// a non-ASCII name (NFC): "naive" with a diaeresis, then u-umlaut and n-tilde
const nonAscii = 'na' + String.fromCharCode(0xef) + 've ' + String.fromCharCode(0xfc, 0xf1) + 'i.txt';

const files: [string, Buffer][] = [
  ['in/a.txt', Buffer.from('hello mpq\r\nsecond line\r\n')],
  ['in/text60k.txt', text(60001)],
  ['in/rand70k.bin', randomBytes(70000)],
  ['in/empty.dat', Buffer.alloc(0)],
  ['in/sector4096.bin', text(4096)],               // exactly one sector
  ['in/name with spaces.txt', text(1500)],
  ['intl/' + nonAscii, text(900)],              // kept out of in/: see w43
  ['in/tone16m.wav', wav(22050, 1, 16, 2)],
  ['in/tone8s.wav', wav(11025, 2, 8, 1)],
  ['in/pic.jpg', Buffer.concat([Buffer.from([0xff, 0xd8, 0xff, 0xe0]), randomBytes(5000)])],
  ['in/sub/a1.txt', text(3000)],
  ['in/sub/deep/b2.txt', text(9000)],
  ['in/sub/deep/c.wav', wav(22050, 2, 16, 0.5)],
  // over 16 MB: alternating text and random runs, so compression finds some but not all of it
  ['big/big.bin', Buffer.concat(Array.from({ length: 17 }, (_, i) => i % 2 ? randomBytes(1 << 20) : text(1 << 20)))],
  ['cfg/order.txt', Buffer.from('text60k.txt\r\nrand70k.bin\r\na.txt\r\n')],
  ['cfg/links.txt', Buffer.from('a.txt, alias.txt\r\ntext60k.txt,\talias2.txt\r\n')],
  ['cfg/resp.rsp', Buffer.from('-Z -e- out\\w28.mpq in\\a.txt in\\text60k.txt in\\tone16m.wav\r\n')],
  ['cfg/list.txt', Buffer.from('a.txt\r\ntext60k.txt\r\nrand70k.bin\r\nempty.dat\r\nmissing.txt\r\n')],
  // names in the 1.14d Patch_D2.mpq and d2data.mpq, for the read-only real-archive cases
  ['cfg/d2list.txt', Buffer.from([
    'data\\global\\excel\\armor.txt', 'data\\global\\excel\\weapons.txt', 'data\\global\\excel\\misc.txt',
    'data\\global\\excel\\skills.txt', 'data\\global\\excel\\monstats.txt', 'data\\global\\excel\\levels.txt',
    'data\\global\\excel\\UniqueItems.txt', 'data\\global\\excel\\ItemStatCost.txt',
    'data\\global\\palette\\act1\\pal.dat', 'data\\global\\ui\\cursor\\ohand.DC6',
    'data\\local\\font\\latin\\font16.dc6', 'data\\global\\chars\\am\\cof\\amnuhth.cof',
    'data\\global\\sfx\\cursor\\button.wav', 'data\\local\\lng\\eng\\patchstring.tbl',
    'data\\global\\missiles\\missiles.txt', 'data\\global\\items\\invcap.dc6',
  ].join('\r\n') + '\r\n')],
  ['cfg/v2.txt', Buffer.from('freshened contents\r\n')],
];

// Two throwaway 512-bit RSA keys, fresh each run (both builds use the same ones within a run):
//   testsig/sig512.bin    Signature's own key file: per number a u32 size and the bytes, little-endian:
//                         modulus, private exponent, public exponent (what MakeKey writes)
//   testsig/mpqsign.blob  a CryptoAPI PRIVATEKEYBLOB for an AT_SIGNATURE key (CALG_RSA_SIGN), what
//                         mopaq -s hands to CryptImportKey
{
  const { privateKey } = generateKeyPairSync('rsa', { modulusLength: 512, publicExponent: 0x10001 });
  const jwk = privateKey.export({ format: 'jwk' });
  const le = (b64: string | undefined, len: number) => {
    const be = Buffer.from(b64 ?? '', 'base64url');
    const out = Buffer.alloc(len);
    for (let i = 0; i < be.length && i < len; i++) out[i] = be[be.length - 1 - i];
    return out;
  };
  const num = (b: Buffer) => { const h = Buffer.alloc(4); h.writeUInt32LE(b.length); return Buffer.concat([h, b]); };
  const pubexp = Buffer.alloc(4); pubexp.writeUInt32LE(0x10001);
  files.push(['testsig/sig512.bin', Buffer.concat([num(le(jwk.n, 64)), num(le(jwk.d, 64)), num(pubexp)])]);
  const hdr = Buffer.alloc(20);
  hdr[0] = 7; hdr[1] = 2;                         // PRIVATEKEYBLOB, CUR_BLOB_VERSION
  hdr.writeUInt32LE(0x2400, 4);                   // CALG_RSA_SIGN
  hdr.write('RSA2', 8, 'ascii'); hdr.writeUInt32LE(512, 12); hdr.writeUInt32LE(0x10001, 16);
  files.push(['testsig/mpqsign.blob', Buffer.concat([hdr, le(jwk.n, 64), le(jwk.p, 32), le(jwk.q, 32),
    le(jwk.dp, 32), le(jwk.dq, 32), le(jwk.qi, 32), le(jwk.d, 64)])]);
}

for (const [rel, data] of files) {
  const p = join(root, rel);
  mkdirSync(join(p, '..'), { recursive: true });
  writeFileSync(p, data);
}
// fixed modification times: the archives record them (attributes, freshen)
const stamp = new Date(Date.UTC(2024, 11, 18, 12, 0, 0));
const touch = (d: string) => {
  for (const e of readdirSync(d)) {
    const p = join(d, e);
    if (statSync(p).isDirectory()) touch(p);
    utimesSync(p, stamp, stamp);
  }
};
touch(root);
