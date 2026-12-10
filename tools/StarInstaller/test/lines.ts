// lines.ts: the line arguments of the __FILE__/__LINE__ calls (README.md, "Line arguments").
//
// Storm's SMemAlloc/SMemFree/SMemReAlloc take the caller's __FILE__ and __LINE__ in r4 and r5. The
// lines are attested by the binary, so a source line that moves (a comment added above a call) is
// a defect the call and string comparison cannot see. For each call to one of these, in call order
// per function, the value in r5 at the call is taken on both sides: the last instruction before the
// call (after the previous call) that writes r5 must be `li r5,<line>` (or `mr r5,rS` of a register
// set that way: clang -O0 shares one zero); anything else is recorded as `?` and compares unequal.
// Our functions without an address comment (Storm's TSList::NewNode, inlined by Metrowerks) are
// expanded in place: their line arguments count where they are called.
//
// Original: the bl to the import's glue stub. Ours: the R_PPC_REL24/PLTREL24 relocation naming the
// function (clang -O0 materialises the constant with li right before the call).
import { decode, type Insn } from './ppc.ts';
import { R_PPC, type Elf, type ElfSymbol, type Original } from './features.ts';

export const LINE_CALLEES = new Set(['SMemAlloc', 'SMemFree', 'SMemReAlloc']);

const lineBefore = (insns: Insn[], k: number): string => {
  let reg = 5;
  for (let j = k - 1; j >= 0; j--) {
    const i = insns[j];
    if (i.op === 'bl' || i.link) break;
    if (!i.writes.includes(reg)) continue;
    if (i.op === 'li' && i.rD === reg) return String(i.imm);
    if (i.op === 'mr' && i.rD === reg && i.rA !== undefined) { reg = i.rA; continue; } // mr r5,rS: follow rS
    return '?';
  }
  return '?';
};

// [callee, line] in call order, for the original function [start, end).
export function originalLineArgs(o: Original, start: number, end: number): [string, string][] {
  const insns: Insn[] = [];
  for (let a = start; a < end; a += 4) { const i = o.insns.get(a); if (i) insns.push(i); }
  const out: [string, string][] = [];
  insns.forEach((i, k) => {
    if (i.op !== 'bl' || i.target === undefined) return;
    const name = o.glue.get(i.target);
    if (name && LINE_CALLEES.has(name)) out.push([name, lineBefore(insns, k)]);
  });
  return out;
}

// The same for one of our function symbols. `plain` turns a symbol name into the callee's name.
export function objectLineArgs(elf: Elf, fn: ElfSymbol, plain: (sym: string) => string,
  expand: (sym: string) => [string, string][] | null = () => null): [string, string][] {
  const sec = elf.sections[fn.shndx];
  const insns: Insn[] = [];
  for (let off = fn.value; off + 4 <= fn.value + fn.size; off += 4) {
    const w = ((sec.data[off] << 24) | (sec.data[off + 1] << 16) | (sec.data[off + 2] << 8) | sec.data[off + 3]) >>> 0;
    insns.push(decode(w, off));
  }
  const relAt = new Map((elf.relocs.get(fn.shndx) ?? []).filter(r => r.offset >= fn.value && r.offset < fn.value + fn.size).map(r => [r.offset, r]));
  const out: [string, string][] = [];
  insns.forEach((i, k) => {
    if (!(i.op === 'bl' || i.op === 'b')) return;
    const r = relAt.get(i.addr);
    if (!r || !(r.type === R_PPC.REL24 || r.type === R_PPC.PLTREL24 || r.type === R_PPC.LOCAL24PC)) return;
    const name = plain(elf.symbols[r.sym].name);
    if (LINE_CALLEES.has(name)) out.push([name, lineBefore(insns, k)]);
    else out.push(...(expand(elf.symbols[r.sym].name) ?? []));
  });
  return out;
}
