#!/usr/bin/env python3
"""The byte-match coverage of the 1.14d functions a test can reach, or did run.

    Redivivus/tools/closure-coverage.py [--exe Game.exe] [--audit audit.tsv] [--no-tables] [--list] ENTRY...
    Redivivus/tools/closure-coverage.py --calls CALLS --binary TEST.exe [--audit audit.tsv] [--list]

The second form reads what a run executed: CALLS is the file an instrumented engine test wrote
(RD_TEST_CALLS_OUT, a build with -finstrument-functions -DD2_ENGINE_TEST_CALLS=1, see
Redivivus/Server/test/engine), TEST.exe the program that wrote it. Each recorded function is
named from the program's symbols and found in audit.tsv by its qualified name; the tree's own
functions that Game.exe has no row for (inline helpers, Redivivus code) are counted apart.
The first form needs no run and over-approximates: it is the static closure below.

ENTRY is a function's address (hex, 0x optional) or its name as audit.tsv spells it (the full
qualified name, or the last component when that is unique). The closure is read from the
original binary, not from the tree: every function the entry points call, jump to or take the
address of, transitively, found by disassembling Game.exe over the function ranges of
asm_matching/msvc8/evidence/audit.tsv. A function's address in a data table (a dispatch table, a
struct of callbacks) is followed too when the code references the table: up to 64 consecutive
dwords from the referenced address that are function starts. --no-tables leaves those out.

Each function in the closure carries its audit status: MATCH is the original's code byte for
byte, anything else (INSN_MATCH, INSN_COUNT_MATCH, OUR+n, OUR-n) is where the tree may still
behave differently from 1.14d. Prints the totals, the statuses, and every function that is not
MATCH (--list: every function).

Game.exe: --exe, else $D2_GAME_EXE. audit.tsv: --audit, else the tree's.
"""
import argparse
import bisect
import os
import re
import shutil
import struct
import subprocess
import sys

from capstone import CS_ARCH_X86, CS_MODE_32, Cs
from capstone.x86 import X86_OP_IMM, X86_OP_MEM

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TABLE_DWORDS = 64


class Image:
    def __init__(self, path):
        data = open(path, 'rb').read()
        pe = struct.unpack_from('<I', data, 0x3c)[0]
        nsec = struct.unpack_from('<H', data, pe + 6)[0]
        opt = pe + 24
        self.base = struct.unpack_from('<I', data, opt + 28)[0]
        sec = opt + struct.unpack_from('<H', data, pe + 20)[0]
        self.sections = []
        for i in range(nsec):
            o = sec + i * 40
            vsize, va, rawsize, rawptr = struct.unpack_from('<IIII', data, o + 8)
            chars = struct.unpack_from('<I', data, o + 36)[0]
            self.sections.append((self.base + va, max(vsize, rawsize), data[rawptr:rawptr + rawsize], chars))

    def read(self, va, n):
        for start, size, raw, _ in self.sections:
            if start <= va < start + size:
                off = va - start
                chunk = raw[off:off + n]
                return chunk + b'\0' * (n - len(chunk))
        return None

    def is_data(self, va):
        for start, size, _, chars in self.sections:
            if start <= va < start + size:
                return not (chars & 0x20000000)  # not executable
        return False


def load_audit(path):
    funcs = []
    with open(path) as f:
        header = f.readline().rstrip('\n').split('\t')
        col = {name: i for i, name in enumerate(header)}
        for line in f:
            r = line.rstrip('\n').split('\t')
            funcs.append((int(r[col['start']], 16), int(r[col['end']], 16), r[col['name']], r[col['status']]))
    funcs.sort()
    return funcs


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--exe', default=os.environ.get('D2_GAME_EXE'))
    ap.add_argument('--audit', default=os.path.join(ROOT, 'asm_matching/msvc8/evidence/audit.tsv'))
    ap.add_argument('--no-tables', action='store_true', help='follow calls, jumps and address operands only')
    ap.add_argument('--list', action='store_true', help='list every function of the closure')
    ap.add_argument('--calls', help='the call record of an instrumented engine test run')
    ap.add_argument('--binary', help='the instrumented test program that wrote --calls')
    ap.add_argument('entries', nargs='*')
    a = ap.parse_args()
    if a.calls:
        return from_calls(a)
    if not a.entries:
        ap.error('no entry points')
    if not a.exe:
        sys.exit('closure-coverage: no Game.exe (--exe or $D2_GAME_EXE)')

    img = Image(a.exe)
    funcs = load_audit(a.audit)
    starts = [f[0] for f in funcs]
    by_start = {f[0]: f for f in funcs}

    def containing(va):
        i = bisect.bisect_right(starts, va) - 1
        if i >= 0 and funcs[i][0] <= va < funcs[i][1]:
            return funcs[i]
        return None

    entries = []
    for e in a.entries:
        try:
            va = int(e, 16)
            f = by_start.get(va) or containing(va)
        except ValueError:
            hits = [f for f in funcs if f[2] == e] or [f for f in funcs if f[2].split('::')[-1] == e]
            if len(hits) != 1:
                sys.exit('closure-coverage: %s names %d functions' % (e, len(hits)))
            f = hits[0]
        if not f:
            sys.exit('closure-coverage: no function at %s' % e)
        entries.append(f[0])

    md = Cs(CS_ARCH_X86, CS_MODE_32)
    md.detail = True
    via = {s: 'entry' for s in entries}
    work = list(entries)
    while work:
        start = work.pop()
        f = by_start[start]
        code = img.read(f[0], f[1] - f[0])
        if code is None:
            continue
        refs = set()
        for ins in md.disasm(code, f[0]):
            for op in ins.operands:
                if op.type == X86_OP_IMM:
                    refs.add(op.imm & 0xffffffff)
                elif op.type == X86_OP_MEM and op.mem.disp:
                    refs.add(op.mem.disp & 0xffffffff)
        for ref in refs:
            g = by_start.get(ref)
            if g is None:
                g = containing(ref) if not img.is_data(ref) else None
                if g is not None and g[0] == start:
                    continue  # a branch inside this function
            if g is not None:
                if g[0] not in via:
                    via[g[0]] = 'code'
                    work.append(g[0])
                continue
            if a.no_tables or not img.is_data(ref):
                continue
            table = img.read(ref, TABLE_DWORDS * 4)
            if not table:
                continue
            for (p,) in struct.iter_unpack('<I', table):
                g = by_start.get(p)
                if g is not None and g[0] not in via:
                    via[g[0]] = 'table'
                    work.append(g[0])

    report(sorted(by_start[s] for s in via), via, a.list,
           'entries: %s' % ', '.join('%08x %s' % (s, by_start[s][2]) for s in entries),
           '(%d reached through a data table only)' % sum(1 for s in via if via[s] == 'table'))


def report(closure, via, list_all, head, note):
    if not closure:
        sys.exit('closure-coverage: no function of the record is in audit.tsv')
    total_bytes = sum(f[1] - f[0] for f in closure)
    match = [f for f in closure if f[3] == 'MATCH']
    match_bytes = sum(f[1] - f[0] for f in match)
    print(head)
    print('closure: %d functions, %d bytes %s' % (len(closure), total_bytes, note))
    print('MATCH:   %d of %d functions (%.1f%%), %d of %d bytes (%.1f%%)'
          % (len(match), len(closure), 100.0 * len(match) / len(closure), match_bytes, total_bytes,
             100.0 * match_bytes / total_bytes))
    statuses = {}
    for f in closure:
        key = f[3].split('+')[0].split('-')[0] if f[3].startswith('OUR') else f[3]
        statuses[key] = statuses.get(key, 0) + 1
    print('status:  %s' % ', '.join('%s %d' % kv for kv in sorted(statuses.items(), key=lambda kv: -kv[1])))
    print()
    print('address\tbytes\tstatus\treached\tname')
    for f in closure:
        if list_all or f[3] != 'MATCH':
            print('%08x\t%d\t%s\t%s\t%s' % (f[0], f[1] - f[0], f[3], via[f[0]], f[2]))



def tool(name):
    for prefix in ('i686-w64-mingw32-', 'x86_64-w64-mingw32-', ''):
        path = shutil.which(prefix + name)
        if path:
            return path
    sys.exit('closure-coverage: no %s' % name)


def qualified(demangled):
    """A demangled symbol as audit.tsv names it: no parameters, template arguments as <>."""
    s = demangled.replace('(anonymous namespace)::', '')
    out, depth = [], 0
    for ch in s:
        if ch == '<':
            if depth == 0:
                out.append('<>')
            depth += 1
        elif ch == '>':
            depth -= 1
        elif ch == '(' and depth == 0:
            break
        elif depth == 0:
            out.append(ch)
    return ''.join(out).strip()


def mangled(symbol):
    """A PE symbol as the target's c++filt reads it: one leading underscore, no fastcall @, no @N."""
    n = re.sub(r'@\d+$', '', symbol.lstrip('@'))
    return '_' + n if n.startswith('_Z') else n


def from_calls(a):
    if not a.binary:
        sys.exit('closure-coverage: --calls needs --binary')
    lines = open(a.calls).read().split()
    if lines[:2] != ['anchor', 'WriteCalls']:
        sys.exit('closure-coverage: %s is not a call record' % a.calls)
    anchor = int(lines[2], 16)
    called = [int(x, 16) for x in lines[3:]]
    nm = subprocess.run([tool('nm'), '--defined-only', a.binary], capture_output=True, text=True, check=True).stdout
    syms = {}
    for line in nm.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[1] in 'tTwW':
            syms.setdefault(int(parts[0], 16), parts[2])
    raw = sorted(set(syms.values()))
    stripped = [mangled(n) for n in raw]
    dem = subprocess.run([tool('c++filt')], input='\n'.join(stripped), capture_output=True, text=True, check=True).stdout.split('\n')
    names = dict(zip(raw, dem))
    anchors = [addr for addr, n in syms.items() if 'WriteCalls' in names.get(n, n)]
    if len(anchors) != 1:
        sys.exit('closure-coverage: no single WriteCalls symbol in %s' % a.binary)
    slide = anchor - anchors[0]

    funcs = load_audit(a.audit)
    by_name = {}
    for f in funcs:
        by_name.setdefault(f[2], []).append(f)
    closure, via, tree_only = [], {}, []
    for addr in called:
        n = syms.get(addr - slide)
        if n is None:
            tree_only.append('%x (no symbol)' % addr)
            continue
        q = qualified(names.get(n, n))
        hits = by_name.get(q)
        if not hits:
            tree_only.append(q)
            continue
        for f in hits:
            if f[0] not in via:
                via[f[0]] = 'ran'
                closure.append(f)
    closure.sort()
    report(closure, via, a.list, 'calls: %s (%d functions entered)' % (a.calls, len(called)),
           '(and %d functions of the tree that Game.exe has no row for)' % len(tree_only))
    if a.list:
        print()
        print('tree only:')
        for q in sorted(set(tree_only)):
            print('  ' + q)


if __name__ == '__main__':
    main()
