#!/usr/bin/env python3
"""Collapse runs of unreferenced unknown struct fields into one padding array.

The generator expands every undefined byte of a struct into its own member
(`uint8_t field_0x24; uint8_t field_0x25; ...`). A member that no code names
carries no information beyond its size, so a run of them becomes one array
with the same size and alignment:

    /* 0x99 */ uint8_t _pad0x99[0x41];

A field counts as referenced when its name occurs anywhere in the scanned
trees other than in an unknown-field declaration line of a header, so a use
through a macro, offsetof or a comment keeps it. Runs never cross a field of
another size class, a field with an informative comment, a union, or a
non-contiguous offset. 1-byte unknowns collapse to uint8_t; 2- and 4-byte ones
only with their own exact type.

VC8 numbers every declaration, struct members included, and breaks some
code-generation ties by that number modulo 64 (asm_matching/msvc8/evidence/
flags.md on the byte-match branch, "Symbol phase"). So an array replaces exactly 64k+1 members of a run
and every later declaration keeps its phase; the rest of the run stays as it
is. A run shorter than 65 members is left alone.

The *Txt bytes in TXT_NUL_BYTES are named instead.

  collapse_pads.py scan              plan and counts, nothing written
  collapse_pads.py probe             write layout probes for the touched structs
  collapse_pads.py measure LOG...    read the probe results from compiler logs
                                     (PADS_LAYOUT=layout64.tsv for the x86_64 build)
  collapse_pads.py unprobe           remove the probes
  collapse_pads.py apply             collapse, name, and add static_asserts

Probes are typedefs of sizeof(D2LayoutProbe<N>) on an incomplete template, so
the compiler's error names N; `measure` maps each error back by file and line.
Run probe on a scratch copy of the tree, build it with -k 0 for mingw i686 and
x86_64, measure both logs, and copy layout.tsv and layout64.tsv to PADS_WORK
(default build/collapse-pads) of the tree that `apply` edits. The size asserts
are unconditional for a struct of fixed-width scalars whose two sizes agree,
else guarded by sizeof(void*) != 4.
"""
import json
import os
import re
import sys

PHASE = 64
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
SCAN_DIRS = ['Source', 'Redivivus', '3rdparty/modernstubs']
SKIP_DIRS = {'translated', 'reference', '.zig-cache', 'zig-cache', 'zig-out', 'build', '.git'}
WORK = os.environ.get('PADS_WORK', os.path.join(ROOT, 'build', 'collapse-pads'))
PROBE_TAG = '// d2-layout-probe'
PLATFORM_H = os.path.join(ROOT, 'Source', 'D2Headers', 'd2_platform.h')
PROBE_DECL = 'template <unsigned long N> struct D2LayoutProbe; ' + PROBE_TAG

UNK = r'(?:field_?0x[0-9A-Fa-f]+|pad_?0x[0-9A-Fa-f]+|_?padding_?0x[0-9A-Fa-f]+|unk\w*?0x[0-9A-Fa-f]+)'
UNK_RE = re.compile(r'\b' + UNK + r'\b')
DECL_RE = re.compile(
    r'^(?P<ind>\s*)/\*\s*0x(?P<off>[0-9A-Fa-f]+)\s*\*/\s*'
    r'(?P<type>(?:unsigned\s+|signed\s+)?[A-Za-z_]\w*)\s+'
    r'(?P<name>' + UNK + r')\s*'
    r'(?:\[\s*(?P<cnt>0x[0-9A-Fa-f]+|\d+)\s*\])?\s*;\s*'
    r'(?://\s*(?P<cmt>.*?))?\s*$')
UNINFORMATIVE = re.compile(r'^(?:alignment\s+)?padd?(?:ing)?$|^alignment\s+pad(?:ding)?$', re.I)

# size class -> types that may share a run. 1-byte types collapse to uint8_t;
# wider ones only with their own exact type (int and int32_t stay apart).
BYTE_TYPES = {'uint8_t', 'int8_t', 'char', 'unsigned char', 'signed char', 'BYTE'}
WIDE_TYPES = {'uint16_t': 2, 'int16_t': 2, 'short': 2, 'unsigned short': 2,
              'uint32_t': 4, 'int32_t': 4, 'int': 4, 'unsigned int': 4}
# Member types whose size is the same on every target the tree builds for; a
# struct made of only these gets an unconditional size assert.
FIXED_TYPES = BYTE_TYPES | set(WIDE_TYPES) | {'uint16_t', 'int16_t', 'float', 'bool'}

OPEN_RE = re.compile(
    r'(?:^|[\s;])(?P<kw>struct|class|union)\b(?:\s+__attribute__\(\(\w+\)\))?'
    r'(?:\s+(?P<name>[A-Za-z_]\w*))?\s*(?::[^{]*)?\{')
NS_RE = re.compile(r'^\s*(?:namespace\b[^{]*|extern\s+"C(?:\+\+)?"\s*)\{')


def strip_code(line, state):
    """Line with comments and string/char literals blanked; state carries /* */."""
    out = []
    i, n = 0, len(line)
    while i < n:
        if state['c']:
            j = line.find('*/', i)
            if j < 0:
                return ''.join(out)
            state['c'] = False
            i = j + 2
            continue
        ch = line[i]
        if line.startswith('//', i):
            break
        if line.startswith('/*', i):
            state['c'] = True
            i += 2
            continue
        if ch in '"\'':
            j = i + 1
            while j < n and line[j] != ch:
                j += 2 if line[j] == '\\' else 1
            out.append(' ')
            i = j + 1
            continue
        out.append(ch)
        i += 1
    return ''.join(out)


def headers():
    for d, dirs, files in os.walk(os.path.join(ROOT, 'Source')):
        dirs[:] = sorted(x for x in dirs if x not in SKIP_DIRS)
        for f in sorted(files):
            if f.endswith('.h'):
                yield os.path.join(d, f)


def referenced_names():
    refs = set()
    for top in SCAN_DIRS:
        for d, dirs, files in os.walk(os.path.join(ROOT, top)):
            dirs[:] = [x for x in dirs if x not in SKIP_DIRS]
            for f in files:
                p = os.path.join(d, f)
                if p.startswith(os.path.join(ROOT, 'Redivivus', 'tools', 'collapse_pads')):
                    continue
                try:
                    if os.path.getsize(p) > 64 << 20:
                        continue
                    data = open(p, 'rb').read()
                except OSError:
                    continue
                if b'\0' in data[:8192]:
                    continue
                text = data.decode('utf-8', 'replace')
                if not UNK_RE.search(text):
                    continue
                is_h = f.endswith('.h')
                for line in text.split('\n'):
                    if not UNK_RE.search(line):
                        continue
                    if is_h and DECL_RE.match(line):
                        continue
                    refs.update(UNK_RE.findall(line))
    return refs


class Struct:
    def __init__(self, name, qual, open_line, packed):
        self.name, self.qual, self.open_line, self.packed = name, qual, open_line, packed
        self.close_line = None
        self.member_types = []   # base type per member line, None for unparsed
        self.body = []
        self.runs = []
        self.nested = False


MEMBER_RE = re.compile(r'^\s*(?:/\*[^*]*\*/\s*)?(?P<type>(?:const\s+)?(?:unsigned\s+|signed\s+)?[A-Za-z_][\w:]*)'
                       r'\s*(?P<ptr>\*?)\s*[A-Za-z_]\w*\s*(?:\[[^\]]*\]\s*)*;')


def parse(path):
    """Top-level structs of one header, with their candidate runs."""
    lines = open(path, encoding='utf-8').read().split('\n')
    state = {'c': False}
    stack = []            # entries: ('ns'|'struct'|'union'|'code', Struct|None)
    structs = []
    for i, line in enumerate(lines):
        code = strip_code(line, state)
        top = stack[-1] if stack else None
        in_struct = top is not None and top[0] == 'struct' and not any(k == 'union' or k == 'code' for k, _ in stack)
        owner = next((s for k, s in stack if k == 'struct'), None)
        if in_struct and owner is not None and code.count('{') == 0 and code.count('}') == 0:
            m = DECL_RE.match(line)
            owner.body.append((i, m))
            mm = MEMBER_RE.match(line)
            if mm and owner is top[1]:
                owner.member_types.append(None if mm.group('ptr') else mm.group('type'))
            elif code.strip() and owner is top[1]:
                owner.member_types.append(None)
        elif owner is not None:
            owner.body.append((i, None))
            if code.strip() and not re.match(r'^\s*\}[^{]*$', code):
                owner.member_types.append(None)
        # walk braces left to right
        pos = 0
        while True:
            o = code.find('{', pos)
            c = code.find('}', pos)
            if o < 0 and c < 0:
                break
            if o >= 0 and (c < 0 or o < c):
                head = code[:o + 1]
                m = OPEN_RE.search(head)
                if m:
                    if m.group('kw') == 'union':
                        stack.append(('union', None))
                    else:
                        qual = [s.name for k, s in stack if k == 'struct']
                        st = Struct(m.group('name'), qual, i, 'D2_PACKED_BEGIN' in line or 'packed' in head)
                        st.nested = any(k == 'struct' for k, _ in stack)
                        st.ns = [n for k, n in stack if k == 'ns' and n]
                        stack.append(('struct', st))
                        structs.append(st)
                elif NS_RE.match(head):
                    nm = re.match(r'^\s*namespace\s+([\w:]+)', head)
                    stack.append(('ns', nm.group(1) if nm else None))
                else:
                    stack.append(('code', None))
                pos = o + 1
            else:
                if stack:
                    k, s = stack.pop()
                    if k == 'struct':
                        s.close_line = i
                pos = c + 1
    return lines, [s for s in structs]


# Bytes of a *Txt record that the 1.14d record compiler writes: Fog's FIELDTYPE_ASCII store
# (Fog/Src/Excel/Excel.cpp) writes up to size characters and then a NUL at offset+size, one byte
# past the declared array. No other unknown byte of a *Txt record is written by any descriptor.
# (struct, offset) -> (field name, column, descriptor)
TXT_NUL_BYTES = {
    ('D2HirelingTxt', 0x113): ('namelastNul', 'namelast', 'MonsterTbls.cpp {"namelast", FIELDTYPE_ASCII, 0x20, 0xf3}'),
    ('D2PetTypeTxt', 0xAF): ('micon4Nul', 'micon4', 'DataTbls.cpp {"micon4", FIELDTYPE_ASCII, 0x20, 0x8f}'),
    ('D2CharTemplateTxt', 0x1D): ('NameNul', 'Name', 'Arena.cpp {"Name", FIELDTYPE_ASCII, 0x1d, 0}'),
    ('D2ObjectsTxt', 0xC2): ('TokenNul', 'Token', 'ObjectTbls.cpp {"Token", FIELDTYPE_ASCII, 2, 0xc0}'),
}


def txt_names():
    """(struct, offset) -> (field name, column)."""
    return {k: (v[0], v[1]) for k, v in TXT_NUL_BYTES.items()}


NAMES = txt_names()


def find_runs(st, refs):
    runs = []
    cur = []

    def flush():
        # VC8 numbers every declaration, struct members included, and breaks some
        # code-generation ties by that number modulo 64 (asm_matching/msvc8/
        # evidence/flags.md on the byte-match branch, "Symbol phase"). An array that replaces 64k+1 members
        # removes a multiple of 64 declarations, so every later symbol keeps its
        # phase; the run's remaining members stay as they are.
        keep = (len(cur) - 1) // PHASE * PHASE + 1
        if keep > 1:
            runs.append(cur[:keep])
        cur.clear()

    for i, m in st.body:
        if m is None:
            flush()
            continue
        t = re.sub(r'\s+', ' ', m.group('type'))
        name = m.group('name')
        cmt = m.group('cmt')
        cnt = int(m.group('cnt'), 0) if m.group('cnt') else 1
        if t in BYTE_TYPES:
            kind, size = 1, 1
        elif t in WIDE_TYPES:
            kind, size = t, WIDE_TYPES[t]
        else:
            flush()
            continue
        ok = (name not in refs and (cmt is None or UNINFORMATIVE.match(cmt))
              and (st.name, int(m.group('off'), 16)) not in NAMES)
        if not ok:
            flush()
            continue
        off = int(m.group('off'), 16)
        f = dict(line=i, kind=kind, type=t, off=off, size=size * cnt, cnt=cnt,
                 ind=m.group('ind'), name=name, width=len(m.group('off')))
        if cur and (cur[0]['kind'] != kind or cur[-1]['off'] + cur[-1]['size'] != off):
            flush()
        cur.append(f)
    flush()
    return runs


def next_named_field(st, lines, run):
    """Name of the member right after a run, when it is a plain named field."""
    last = run[-1]['line']
    for i, m in st.body:
        if i <= last:
            continue
        line = lines[i]
        if m is not None:
            continue
        if UNK_RE.search(line):
            return None
        mm = re.match(r'^\s*/\*\s*0x([0-9A-Fa-f]+)\s*\*/\s*[^;()]*?\b([A-Za-z_]\w*)\s*(?:\[[^\]]*\]\s*)*;', line)
        return mm.group(2) if mm else None
    return None


def plan(refs):
    out = []
    for path in headers():
        lines, structs = parse(path)
        for st in structs:
            if st.close_line is None:
                continue
            runs = find_runs(st, refs)
            if runs or any(k[0] == st.name for k in NAMES):
                out.append((path, lines, st, runs))
    return out


def key_of(st):
    return '::'.join(st.ns + st.qual + [st.name or '?'])


def body_text(lines, st):
    return '\n'.join(lines[st.open_line:st.close_line + 1])


def cmd_scan():
    refs = referenced_names()
    p = plan(refs)
    total_fields = sum(len(r) for _, _, _, runs in p for r in runs)
    total_runs = sum(len(runs) for _, _, _, runs in p)
    per = {}
    for path, _, st, runs in p:
        mod = os.path.relpath(path, ROOT).split('/')[1]
        a = per.setdefault(mod, [0, 0, 0])
        a[0] += 1
        a[1] += sum(len(r) for r in runs)
        a[2] += len(runs)
    print('referenced unknown names:', len(refs))
    print('structs touched:', len(p), 'fields collapsed:', total_fields, 'into arrays:', total_runs)
    for mod, (s, f, r) in sorted(per.items()):
        print(f'  {mod}\tstructs {s}\tfields {f}\tarrays {r}')
    nested = [key_of(st) for _, _, st, _ in p if st.nested or not st.name]
    print('nested/anonymous touched:', len(nested), nested[:10])


def probes_for(path, lines, st, runs):
    """(insert_after_line, [(label, expr)]) for one struct."""
    if st.nested or not st.name:
        return None
    exprs = [('size', f'sizeof({st.name})')]
    for r in runs:
        nxt = next_named_field(st, lines, r)
        if nxt:
            exprs.append((f'off:{nxt}', f'offsetof({st.name}, {nxt})'))
    return st.close_line, exprs


def cmd_probe():
    refs = referenced_names()
    p = plan(refs)
    os.makedirs(WORK, exist_ok=True)
    byfile = {}
    for path, lines, st, runs in p:
        pr = probes_for(path, lines, st, runs)
        if pr:
            byfile.setdefault(path, (lines, []))[1].append((st, pr))
    index = []
    for path, (lines, items) in byfile.items():
        inserts = {}
        for st, (after, exprs) in items:
            inserts[after] = (st, exprs)
        out = []
        n = 0
        for i, line in enumerate(lines):
            out.append(line)
            if i in inserts:
                st, exprs = inserts[i]
                for label, e in exprs:
                    n += 1
                    out.append(f'typedef char d2probe_{n}_{st.name}[sizeof(::D2LayoutProbe<{e}>)]; {PROBE_TAG}')
                    index.append(dict(file=os.path.relpath(path, ROOT), line=len(out), key=key_of(st), label=label))
        open(path, 'w', encoding='utf-8').write('\n'.join(out))
    pl = open(PLATFORM_H, encoding='utf-8').read().split('\n')
    k = next(i for i, l in enumerate(pl) if l.startswith('#include <cstddef>'))
    pl.insert(k + 1, PROBE_DECL)
    open(PLATFORM_H, 'w', encoding='utf-8').write('\n'.join(pl))
    json.dump(index, open(os.path.join(WORK, 'probes.json'), 'w'), indent=0)
    print('probes written:', len(index), 'in', len(byfile), 'headers')


def cmd_unprobe():
    for path in list(headers()):
        t = open(path, encoding='utf-8').read()
        if PROBE_TAG in t:
            t = '\n'.join(l for l in t.split('\n') if PROBE_TAG not in l)
            open(path, 'w', encoding='utf-8').write(t)


def cmd_measure(logs):
    index = json.load(open(os.path.join(WORK, 'probes.json')))
    bypos = {(e['file'], e['line']): e for e in index}
    rx = re.compile(r'(?P<file>[^\s:]+\.h):(?P<line>\d+):\d+: error: invalid application of .sizeof. to incomplete type .D2LayoutProbe<(?P<n>\d+)')
    found = {}
    for log in logs:
        for line in open(log, encoding='utf-8', errors='replace'):
            m = rx.search(line)
            if not m:
                continue
            f = m.group('file')
            rel = None
            for root in ('/src/', ROOT + '/'):
                if root in f:
                    rel = f.split(root, 1)[1]
                    break
            if rel is None:
                rel = f
            e = bypos.get((rel, int(m.group('line'))))
            if not e:
                continue
            k = (e['key'], e['label'])
            v = int(m.group('n'))
            if k in found and found[k] != v:
                print('CONFLICT', k, found[k], v)
            found[k] = v
    out = os.path.join(WORK, os.environ.get('PADS_LAYOUT', 'layout.tsv'))
    with open(out, 'w') as fh:
        for (k, label), v in sorted(found.items()):
            fh.write(f'{k}\t{label}\t{v}\n')
    keys = {e['key'] for e in index}
    print('measured', len(found), 'of', len(index), 'probes;', len({k for k, _ in found}), 'of', len(keys), 'structs ->', out)


def load_layout(name):
    lay = {}
    p = os.path.join(WORK, name)
    if not os.path.exists(p):
        return lay
    for line in open(p):
        k, label, v = line.rstrip('\n').split('\t')
        lay[(k, label)] = int(v)
    return lay


def pointer_free(st):
    return all(t is not None and t in FIXED_TYPES for t in st.member_types) and st.member_types


def cmd_apply():
    refs = referenced_names()
    p = plan(refs)
    l32 = load_layout('layout.tsv')
    l64 = load_layout('layout64.tsv')
    byfile = {}
    for path, lines, st, runs in p:
        byfile.setdefault(path, (lines, []))[1].append((st, runs))
    stats = dict(fields=0, arrays=0, size_asserts=0, off_asserts=0, uncond=0, unmeasured=[])
    for path, (lines, items) in byfile.items():
        repl = {}
        drop = set()
        after = {}
        for st, runs in items:
            names_in_struct = set()
            for i, _ in st.body:
                names_in_struct.update(re.findall(r'\b[A-Za-z_]\w*\b', lines[i]))
            for r in runs:
                f0 = r[0]
                stats['fields'] += len(r)
                stats['arrays'] += 1
                if f0['kind'] == 1:
                    t, cnt = 'uint8_t', sum(f['size'] for f in r)
                else:
                    t, cnt = f0['type'], sum(f['cnt'] for f in r)
                nm = f'_pad0x{f0["off"]:X}'
                assert nm not in names_in_struct, (path, nm)
                repl[f0['line']] = f'{f0["ind"]}/* 0x{f0["off"]:0{f0["width"]}X} */ {t} {nm}[0x{cnt:X}];'
                for f in r[1:]:
                    drop.add(f['line'])
            if st.nested or not st.name:
                continue
            k = key_of(st)
            size = l32.get((k, 'size'))
            if size is None:
                stats['unmeasured'].append(k)
                continue
            uncond = pointer_free(st) and l64.get((k, 'size')) == size
            guard = '' if uncond else 'sizeof(void*) != 4 || '
            asserts = [f'static_assert({guard}sizeof({st.name}) == 0x{size:X}, "{st.name} is 0x{size:X} bytes");']
            stats['size_asserts'] += 1
            stats['uncond'] += bool(uncond)
            for r in runs:
                nxt = next_named_field(st, lines, r)
                if not nxt:
                    continue
                off = l32.get((k, 'off:' + nxt))
                if off is None:
                    continue
                if uncond and l64.get((k, 'off:' + nxt)) != off:
                    continue
                line = f'static_assert({guard}offsetof({st.name}, {nxt}) == 0x{off:X}, "{st.name}::{nxt} is at 0x{off:X}");'
                if line in asserts:
                    continue
                asserts.append(line)
                stats['off_asserts'] += 1
            after[st.close_line] = asserts
        for st, _ in items:
            for i, m in st.body:
                if m is not None and (st.name, int(m.group('off'), 16)) in NAMES and m.group('name') not in refs:
                    field, col = NAMES[(st.name, int(m.group('off'), 16))]
                    repl[i] = f'{m.group("ind")}/* 0x{m.group("off")} */ char {field}; // the NUL CompileTxt writes after column {col}'
                    stats['txt_named'] = stats.get('txt_named', 0) + 1
        out = []
        for i, line in enumerate(lines):
            if i in drop:
                continue
            out.append(repl.get(i, line))
            if i in after:
                out.extend(after[i])
        open(path, 'w', encoding='utf-8').write('\n'.join(out))
    print(json.dumps({k: (v if not isinstance(v, list) else len(v)) for k, v in stats.items()}))
    if stats['unmeasured']:
        print('unmeasured:', ' '.join(stats['unmeasured'][:40]))


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else 'scan'
    {'scan': cmd_scan, 'probe': cmd_probe, 'unprobe': cmd_unprobe, 'apply': cmd_apply}.get(
        cmd, lambda: cmd_measure(sys.argv[2:]))()
