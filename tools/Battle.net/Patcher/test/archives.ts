// archives.ts <stage> <D2Patch_110.mpq> <D2Patch_114d.mpq> <LODPatch_110.mpq> [<LODPatch_114d.mpq>]
// Makes the cases' archives in <stage>/archives/ from the three shipped ones (carved from the patch
// executables at 0x29000, where the Prepatch stub ends):
//   110, 114d       as shipped
//   lod110          the Lord of Destruction 1.10 patch as shipped (its stub is the LoD one)
//   lod114d         the Lord of Destruction 1.14d patch as shipped, when given (the lod107 cases)
//   110-flip        one byte of patch.cmd's stored (compressed, encrypted) data inverted; nothing
//                   else changed, so only the signature check can notice
//   110-nosig       the (signature) member's hash entry marked deleted: an unsigned archive
//   110-pad200      512 zero bytes, then the archive: it starts on the next 512-byte boundary
//   110-unaligned   256 zero bytes, then the archive: not on a 512-byte boundary
// run.ts appends an archive to the side's stub (padded to 512) to make the patch executable.
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { deleteMember, memberSpan, readMpq } from './mpq.ts';

const [stage, a110, a114d, alod110, alod114d] = process.argv.slice(2);
if (!alod110) {
  console.error('usage: archives.ts <stage> <D2Patch_110.mpq> <D2Patch_114d.mpq> <LODPatch_110.mpq> [<LODPatch_114d.mpq>]');
  process.exit(2);
}
const dir = join(stage, 'archives');
mkdirSync(dir, { recursive: true });
const m110 = readFileSync(a110), m114d = readFileSync(a114d), mlod110 = readFileSync(alod110);
const mlod114d = alod114d ? readFileSync(alod114d) : null;
for (const [n, b] of [['110', m110], ['114d', m114d], ['lod110', mlod110], ...(mlod114d ? [['lod114d', mlod114d]] : [])] as [string, Buffer][]) {
  if (readMpq(b).hdr.base !== 0) throw new Error(`${n}: the archive must start at offset 0`);
}
const flip = Buffer.from(m110);
const span = memberSpan(flip, 'patch.cmd');
flip[span.at + 10] ^= 0xff;
const out: [string, Buffer][] = [
  ['110', m110],
  ['114d', m114d],
  ['lod110', mlod110],
  ...(mlod114d ? [['lod114d', mlod114d] as [string, Buffer]] : []),
  ['110-flip', flip],
  ['110-nosig', deleteMember(m110, '(signature)')],
  ['110-pad200', Buffer.concat([Buffer.alloc(0x200), m110])],
  ['110-unaligned', Buffer.concat([Buffer.alloc(0x100), m110])],
];
for (const [n, b] of out) writeFileSync(join(dir, `${n}.mpq`), b);
console.log(`archives: ${out.map(([n, b]) => `${n} ${b.length}`).join(', ')}; 110-flip: byte 0x${(span.at + 10).toString(16)} of patch.cmd's data inverted`);
