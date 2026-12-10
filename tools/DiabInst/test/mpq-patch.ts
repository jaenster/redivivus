// mpq-patch.ts <in.mpq> <out.mpq> <archived name> <local file>
// Replaces one member of a version-0 MPQ and leaves every other byte as it was. The new data is
// appended at the end and stored plain (no compression, no encryption), and the member's block-table
// entry is pointed at it. The hash table is not touched. The harness uses this to make the test
// SETUP.MPQ (README.md). mopaq cannot do it: it stores the names it adds with '/', which hashes to
// a different slot, so the installer would still find the original member.
import { readFileSync, writeFileSync } from 'node:fs';
import { readMpq, findBlock, encrypt, hash } from './mpq.ts';

const [inFile, outFile, name, local] = process.argv.slice(2);
if (!local) {
  console.error('usage: mpq-patch.ts <in.mpq> <out.mpq> <archived name> <local file>');
  process.exit(2);
}
const mpq = readFileSync(inFile);
const m = readMpq(mpq);
const block = findBlock(m, name);
if (block < 0) throw new Error(`${name} is not in ${inFile}`);
const data = readFileSync(local);
const at = mpq.length;
const bt = m.bt;
bt.writeUInt32LE(at, block * 16);
bt.writeUInt32LE(data.length, block * 16 + 4);
bt.writeUInt32LE(data.length, block * 16 + 8);
bt.writeUInt32LE(0x80000000, block * 16 + 12); // exists, stored plain
encrypt(bt, hash('(block table)', 3));
const out = Buffer.concat([mpq, data]);
bt.copy(out, m.hdr.blockPos);
out.writeUInt32LE(out.length, 8); // archive size
writeFileSync(outFile, out);
console.log(`${name}: block ${block} now ${data.length} bytes at 0x${at.toString(16)}`);
