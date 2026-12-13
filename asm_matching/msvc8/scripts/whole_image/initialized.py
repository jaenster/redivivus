"""Plan initialized data using symbol evidence and unique literal matches.

Only compiler outputs supply content. An address deduced from the target
can change placement and alignment, never a symbol's value or initializer.
"""

import csv
import os
import re
import struct
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path

import coff
import compare
from build import CACHE, run
from compare import ROOT, evidence


def placements():
    """Addresses of definitions that are newer than the data audit, or that it lists elsewhere."""
    with Path(__file__).with_name("placements.tsv").open(encoding="utf-8") as f:
        return {
            (row["unit"], row["symbol"]): (int(row["address"], 16), int(row["size"]))
            for row in csv.DictReader(f, delimiter="\t")
        }


PLACED = placements()


def addr(tu, n, table, unique, byname):
    if (tu, n) in PLACED:
        return PLACED[tu, n]
    # These file-local variables changed their decorated names after
    # the data audit. The referenced storage and owners have not moved.
    if tu == "Source/Storm/3rdparty/PKWARE/explode" and "??explode@1PKWARE@" in n:
        # The private declaration used by pkware.py returns a 32-bit status.
        n = n.replace("@@YAIP6A", "@@YAEP6A")
    if (
        tu == "Source/D2Game/Monster/Ai/AiThink4"
        and n.startswith("?gaMapAiDirectionHandlers@?1??ExecuteMapAiBehavior@")
        and (tu, n) not in table
    ):
        # The seven-entry table now uses D2AiParamStrc* (backreference 2)
        # for argument three. Older data audits still name it void*.
        n = n.replace("@4PAP6I_N012PAU", "@4PAP6I_N01PAXPAU")
    if n.startswith("?paSCompCompressCodecTable@?1??"):
        return 0x6CFE9C, 40
    if tu == "Source/D2Client/UI/Waypoint":
        # data-audit has a single 55-int range. The first word is the
        # act count and the remaining 54 are nine six-int layout rows.
        if n == "_gnWaypointActCount":
            return 0x7224E4, 4
        if n == "_gaWaypointRowLayout":
            return 0x7224E8, 216
    if tu == "Source/D2Client/UI/npcmenu" and n == "_gNPCMenuSelectionPtrTable":
        return 0x7253DC, 4
    if n.startswith("?gaFontCharValidBits@?1??IsFontCharacterValid@"):
        return 0x6DC9B8, 32
    if n.startswith("?gaFloodFillData@?1??FloodFillGridCoords@"):
        # One array since c45aed10d: eight deltas, a zero word and the
        # 5x5 flag table that the data audit lists from its second word.
        return 0x6EEE14, 136
    # The two references to the direction table have a 16-byte addend.
    if n == "?gaPathDirectionLookupTable@@3PAHA":
        return 0x6F1E18, 36
    if n.startswith("?gaPathDualScanDirTableY_B@?1??FindPathDualScan@"):
        return 0x6F1E40, 64
    if n.startswith("?gaMonsterEquipTable@D2Game@@"):
        # EquipFromClassTable indexes 8-byte entries by class ID - 540.
        return 0x6E1BB0 + 540 * 8, 96
    if n == "_gszSpriteCacheItemsFormat":
        return 0x6E35D4, 16
    if tu == "Source/D2Launch/Src/MainMenus":
        if n == "_dwIntroFrameRate_24_36":
            return 0x6D4214, 8
        if n == "_dwIntroFrameRate_29_32":
            return 0x6D421C, 8
    if tu == "Source/Fog/Src/ErrorManager":
        if n.startswith("?gaLanguageNames@?1??WriteCrashReportProcessInfo@"):
            return 0x706618, 60
        if n.startswith("?nCrashTxtReentryCount@?1??CrashFillupCrashTxt@"):
            return 0x7076BC, 4
    if n == "?D2NPCSpeechCount@@3HA":
        # Eight accesses to the four-byte count immediately before the
        # speech bank. The previous audit missed this renamed symbol.
        return 0x72554C, 4
    row = table.get((tu, n))
    if not row and len(unique[n]) == 1 and (n.startswith("?") or len(n) > 13):
        row = unique[n][0]
    if row:
        return int(row["address"], 16), int(row["ours_size"])
    a = byname.get(n, 0)
    if 0x6CC77C <= a < 0x74D000:
        return a, 0
    return 0, 0


@dataclass
class Part:
    obj: int
    tu: str
    s: int
    sym: str
    at: int
    pos: int
    length: int
    section: str
    comdat: bool
    oldcls: int
    blob: bytes
    target: int
    extent: int
    name: str
    size: int = 0

    def __post_init__(self):
        self.size = self.length
        if (
            self.target
            and not self.comdat
            and self.extent
            and self.extent < self.size
            and not any(self.blob[self.extent :])
        ):
            self.size = self.extent


def pieces(i, tu, b, table, unique, byname):
    sect = {}
    data = defaultdict(list)
    for s, h in enumerate(b.headers, 1):
        name = b.data[h : h + 8].rstrip(b"\0").decode("latin1")
        if name in (".data", ".rdata") and b.uint(h + 16):
            sect[s] = (h, name)
    for at, v, s, ty, cl, aux in b.symbols():
        if s in sect and not aux and cl in (2, 3):
            data[s].append((v, at, cl, b.name(at)))
    for s, vals in data.items():
        h, name = sect[s]
        vals.sort()
        cm = bool(b.uint(h + 36) & 4096)
        # VC8's RTTI locator occupies the first word of a virtual table
        # contribution. Its public symbol points four bytes into the section.
        if cm and len(vals) == 1 and vals[0][0] == 4 and vals[0][3].startswith("??_7"):
            _, at, cl, n = vals[0]
            pos = b.uint(h + 20)
            size = b.uint(h + 16)
            if b.uint(h + 32) * 4 != size:
                raise ValueError(f"Review the virtual table {n}")
            yield Part(i, tu, s, n, at, 0, size, name, cm, cl, bytes(b.data[pos : pos + size]), 0, 0, n)
            continue
        if vals[0][0] or (cm and len(vals) > 1):
            continue
        for ix, (pos, at, cl, n) in enumerate(vals):
            end = vals[ix + 1][0] if ix + 1 < len(vals) else b.uint(h + 16)
            p = b.uint(h + 20) + pos
            ad, sz = addr(tu, n, table, unique, byname)
            yield Part(
                i, tu, s, n, at, pos, end - pos, name, cm, cl, bytes(b.data[p : p + end - pos]), ad, sz, n
            )


def assign_strings(parts, link, audit, raw):
    """Resolve duplicate literals using measured HIGHLOW operand pairs."""
    base = link.base
    origin = link.map
    rep = defaultdict(list)
    for row in audit:
        if row["kind"] == "strlit":
            loc = int(row["address"], 16)
            rep[raw[loc - 0x400000 : loc - 0x400000 + int(row["ours_size"])]].append(loc)
    native = (base / "Game.exe").read_bytes()
    symbols = {k: int(v, 16) for k, v in re.findall(r"^ 0002:\w+ +(\?\?_(?:C@|7)\S+) +(\w+) ", origin, re.M)}
    votes = defaultdict(Counter)
    with (base / "targets.tsv").open(encoding="utf-8") as f:
        for r in csv.DictReader(f, delimiter="\t"):
            if r["original_region"] == ".rdata":
                votes[int(r["linked_target"], 16)][int(r["original_target"], 16)] += int(r["references"])
    for p in parts:
        if p.sym.startswith("??_7"):
            choices = votes[symbols.get(p.sym)]
            if len(choices) == 1 and next(iter(choices)) < 0x6F4000:
                p.target = next(iter(choices)) - 4
            continue
        if not p.sym.startswith("??_C@"):
            continue
        linked = symbols.get(p.sym)
        choices = [
            a
            for a, num in votes[linked].most_common()
            if raw[a - 0x400000 : a - 0x400000 + p.length] == p.blob
        ]
        if choices:
            p.target = choices[0]
        elif len(rep[p.blob]) == 1:
            p.target = rep[p.blob][0]
        else:
            start = raw.find(p.blob, 0x2CC77C, 0x305000)
            if start >= 0 and raw.find(p.blob, start + 1, 0x305000) < 0:
                p.target = start + 0x400000
        if linked and native[linked - 0x400000 : linked - 0x400000 + p.length] != p.blob:
            p.target = 0


def gather(link):
    raw, _ = compare.reference()
    audit = compare.data_symbols()
    table = {
        (r["tu"], r["symbol"]): r
        for r in audit
        if r["symbol"] and r["section"] in (".rdata", ".data") and r["kind"] != "interior"
    }
    unique = defaultdict(list)
    for (tu, n), r in table.items():
        unique[n].append(r)
    byname = {r["symbol"]: int(r["address"], 16) for r in evidence("datamap") if not r["other_addresses"]}
    files = {}
    parts = []
    for i, f, tu in link.units:
        b = coff.Object(f.read_bytes())
        files[i] = (tu, b)
        parts += list(pieces(i, tu, b, table, unique, byname))
    stale = sorted(set(PLACED) - {(p.tu, p.sym) for p in parts})
    if stale:
        raise ValueError(f"placements.tsv names symbols that no unit defines: {stale}")
    assign_strings(parts, link, audit, raw)
    # The 1.0f next to ErrorManager's 10.0, two doubles used by
    # UpdateParticles and the 100.0f shared by the two sound routines.
    # Match each complete literal before placing it.
    numbers = {
        "__real@3f800000": 0x6CD048,
        "__real@3feb333340000000": 0x6D6E60,
        "__real@3fc3333340000000": 0x6D6E68,
        "__real@42c80000": 0x6DEB10,
    }
    for p in parts:
        if p.sym.startswith("??_C@_08PIGKAOD@"):
            p.target = 0x6FCC4C
        if p.sym.startswith("?gaMonsterEquipTable@D2Game@@"):
            if len(p.blob) != 96 or not raw.startswith(p.blob, p.target - 0x400000):
                raise ValueError("Unexpected monster equipment table")
        if p.sym in numbers:
            p.target = numbers[p.sym]
            if not raw.startswith(p.blob, p.target - 0x400000):
                raise ValueError(f"Unexpected floating-point value for {p.sym}")
        # The OS name and the debugger use distinct "unknown" literals.
        # Keep SFile's own COMDAT instead of folding it with Debug.cpp.
        if p.tu == "Source/Fog/Source/SFile" and p.sym.startswith("??_C@") and p.blob == b"unknown\0":
            p.name = p.sym = "_unk_os"
            struct.pack_into("<8s", files[p.obj][1].data, p.at, p.name.encode("ascii"))
            p.target = 0x6CCCE0
    # A type descriptor has a relocated vftable followed by a spare
    # pointer and a mangled type name. Match only the immutable name.
    for p in parts:
        if p.target or p.section != ".data" or p.length < 8:
            continue
        skip = 8 if p.sym.startswith("??_R0") else 0
        pattern = p.blob[skip:].rstrip(b"\0")
        if len(pattern) < 8:
            continue
        start = raw.find(pattern, 0x305000, 0x34D000)
        if start >= 0 and raw.find(pattern, start + 1, 0x34D000) < 0:
            p.target = start + 0x400000 - skip
    return files, parts


def order_key(p, idx):
    return f"_u{idx:05d}" if p.oldcls == 3 or not p.comdat else p.name


def nameparts(parts):
    seen = set()
    target = []
    for idx, p in enumerate(parts):
        if p.comdat and p.oldcls == 2:
            if p.name in seen:
                continue
            seen.add(p.name)
        p.name = order_key(p, idx)
        target.append(p)
    return target


def extents():
    result = {}
    with (ROOT / "evidence/dataextent.tsv").open(encoding="utf-8-sig") as f:
        for row in csv.reader(f, delimiter="\t"):
            if row and re.fullmatch(r"[0-9a-fA-F]{8}", row[0]) and row[1].isdigit() and row[2].isdigit():
                result[int(row[0], 16)] = (int(row[1]), int(row[2]))
    return result


def derive(parts):
    ps = nameparts(parts)
    sizes = extents()
    # The strings, constants and initialized globals are /ORDER keys.
    # Don't cross into the CRT table and import descriptors at the tail.
    active = []
    # The VC8 runtime's writable sections go between the last two ranges.
    for lo, hi in [(0x6CC77C, 0x6F4000), (0x705000, 0x749DE0), (0x74B618, 0x74C6C8)]:
        span = sorted(
            [p for p in ps if lo <= p.target < hi],
            key=lambda p: (p.target, not p.name.startswith(("??_C@", "__real@42c80000")), -p.size),
        )
        pick = []
        for p in span:
            if pick and pick[-1].target + pick[-1].size > p.target:
                prev = pick[-1]
                room = p.target - prev.target
                if (
                    room < 1
                    or prev.size - room > 15
                    or (
                        sizes.get(prev.target) != (room, room)
                        and (prev.target, room) not in ((0x74C044, 20), (0x731BBD, 3))
                    )
                    or any(prev.blob[room:])
                ):
                    continue
                prev.size = room
            pick.append(p)
        if pick[0].target != lo:
            raise ValueError("Unexpected first data anchor")
        for x, y in zip(pick, pick[1:]):
            x.size = y.target - x.target
        if lo >= 0x705000:
            if pick[-1].target not in (0x749DA4, 0x74C5C8):
                raise ValueError("Unexpected last game data anchor")
            pick[-1].size = hi - pick[-1].target
        active += pick
    act = set(id(x) for x in active)
    for x in ps:
        named = x.section == ".data" or x.sym == "_gszSpriteCacheItemsFormat"
        if id(x) not in act and 0x6CC77C <= x.target < 0x705000 and named:
            x.size = x.length
            active.append(x)
    print(f"{len(active)} initialized symbols selected")
    split = {(x.obj, x.s) for x in active if not x.comdat}
    ordered = {id(x) for x in active}
    left = [x for x in ps if (x.obj, x.s) in split and id(x) not in ordered]
    for x in left:
        x.target = 0
        x.size = x.length
    return active + left


def write_data(b, items):
    """Create orderable subsections for contributions LINK would keep together.

    Reuse a COMDAT header if possible. For plain data put the new section
    definitions and keys before the old symbols so the first external in
    each new section is its order key. Rebase every symbol index below.
    """
    extra = []
    symbols = []
    blobs = bytearray()
    adj = defaultdict(list)
    for part in items:
        adj[part.s].append(part)
    existing = []
    for s, parts in adj.items():
        h = 20 + (s - 1) * 40
        rel = b.uint(h + 24)
        nr = b.uint(h + 32) & 65535
        flags = b.uint(h + 36)
        cm = bool(flags & 4096)
        src = [struct.unpack_from("<IIH", b.data, rel + 10 * i) for i in range(nr)]
        rem = src[:]
        for item in parts:
            name = item.name
            pos = item.pos
            size = item.size
            newsec = len(b.headers) + len(extra) + 1
            if not size or any(item.blob[size:]):
                raise ValueError(f"Truncating live bytes in {name}")
            seq = [(v - pos, k, t) for v, k, t in src if pos <= v < pos + item.length]
            for row in seq:
                rem.remove((row[0] + pos, *row[1:]))
            while len(blobs) % 4:
                blobs.append(0)
            rp = len(blobs)
            blobs += item.blob[:size].ljust(size, bytes(1))
            rc = len(blobs) if seq else 0
            for v, k, tp in seq:
                if v + 4 > size:
                    raise ValueError(f"Relocation straddles {name}")
                blobs += struct.pack("<IIH", v, k, tp)
            secname = (
                item.section.encode()
                if not item.target
                else b".rdata"
                if item.target < 0x705000
                else b".data"
            )
            perm = 0x40001040 if secname == b".rdata" else 0xC0001040
            align = (
                min(16, item.target & -item.target)
                if item.target
                else min(8, (item.pos or 8) & -(item.pos or 8))
            )
            newflags = perm | (align.bit_length() << 20)
            if cm:
                if pos:
                    raise ValueError(f"Interior COMDAT symbol {name}")
                if item.oldcls == 3:
                    b.publish(item.at, name)
                existing.append((h, rp, size, rc, len(seq), newflags, secname))
            else:
                struct.pack_into("<Ih", b.data, item.at + 8, 0, newsec)
                extra.append((rp, size, rc, len(seq), newflags, secname))
                symbols.append(
                    struct.pack(
                        "<8sIhHBBIHHIhB3x8sIhHBB",
                        secname,
                        0,
                        newsec,
                        0,
                        3,
                        1,
                        size,
                        len(seq),
                        0,
                        0,
                        0,
                        1,
                        name.encode(),
                        0,
                        newsec,
                        0,
                        2,
                        0,
                    )
                )
        if not cm:
            # All old ranges and their relocations now have exactly one home.
            if rem or sum(item.length for item in parts) != b.uint(h + 16):
                raise ValueError("Partial section split")
            b.put(h + 16, 0)
            b.put(h + 32, 0)
    # Keep the section definition's auxiliary record consistent.
    origdef = {s: at for at, v, s, k, c, aux in b.symbols() if aux and s in adj and c == 3}
    for s in adj:
        h = 20 + (s - 1) * 40
        if not b.uint(h + 36) & 4096:
            b.put(origdef[s] + 18, b.uint(h + 16))
            struct.pack_into("<H", b.data, origdef[s] + 22, b.uint(h + 32))
    delta = 40 * len(extra)
    symraw = b.table
    for h in b.headers:
        for j in (20, 24, 28):
            if b.uint(h + j):
                b.put(h + j, b.uint(h + j) + delta)

    def head(rp, size, rc, n, fl, nam):
        return struct.pack(
            "<8sIIIIIIHHI", nam, 0, 0, size, symraw + delta + rp, symraw + delta + rc if n else 0, 0, n, 0, fl
        )

    for h, rp, size, rc, n, fl, nam in existing:
        b.data[h : h + 40] = head(rp, size, rc, n, fl, nam)
        at = origdef[(h - 20) // 40 + 1]
        struct.pack_into("<8s", b.data, at, nam)
        b.put(at + 18, size)
    new_heads = b"".join(head(*x) for x in extra)
    if symbols:
        shift = 3 * len(symbols)
        for at, v, s, ty, cl, aux in b.symbols():
            if not aux:
                continue
            if cl == 105:
                b.put(at + 18, b.uint(at + 18) + shift)
            elif cl != 3:
                raise ValueError((s, ty, cl, aux))
    b.data[symraw:symraw] = blobs + b"".join(symbols)
    b.put(8, symraw + delta + len(blobs))
    b.put(12, b.count + 3 * len(symbols))
    struct.pack_into("<H", b.data, 2, len(b.headers) + len(extra))
    end = 20 + len(b.headers) * 40
    b.data[end:end] = new_heads
    if symbols:
        for h in range(20, end + delta, 40):
            rel = b.uint(h + 24)
            n = b.uint(h + 32) & 65535
            for j in range(n):
                idx = rel + 10 * j + 4
                b.put(idx, b.uint(idx) + shift)
            if b.data[h : h + 8].rstrip(bytes(1)) == b".sxdata":
                a = b.uint(h + 20)
                for idx in range(a, a + b.uint(h + 16), 4):
                    b.put(idx, b.uint(idx) + shift)
    return b


def language_tables(link, files, parts):
    """Recover the multiplicity of the header-style language name table.

    Count only complete runs of 15 HIGHLOW sites whose targets name the
    15 literal strings from globals.cpp in order. Existing source tables
    include one 32-element array holding two instances. Compile the
    remaining instances with CL and let LINK resolve the strings.
    """
    source = (CACHE / "src/Source/globals/globals.cpp").read_text(encoding="latin1")
    match = re.search(r"char \* (gaLanguageNames_00705000)\[15\] = \{[^}]+\};", source)
    if match is None:
        raise ValueError("Language table declaration missing")
    template = match[0]
    words = [x.encode("ascii") for x in re.findall(r'\(char\*\)"([^"]+)"', template)]
    if len(words) != 15:
        raise ValueError("Language initializer changed")
    _, pe = compare.reference()
    relocs = compare.relocations(pe)

    def matches(rva):
        for i, name in enumerate(words):
            slot = rva + 4 * i
            if slot not in relocs:
                return False
            addr = pe.get_dword_at_rva(slot)
            if not 0x6CC77C <= addr <= 0x6CC81C or pe.get_string_at_rva(addr - 0x400000) != name:
                return False
        return True

    found = {0x400000 + rva for rva in relocs if 0x305000 <= rva < 0x349DE0 and matches(rva)}
    have = {
        part.target
        for part in parts
        if part.sym[1:].startswith(("gaLanguageNames_", "gaLanguageNames@?1??WriteCrashReportProcessInfo@"))
    }
    pair = next(p for p in parts if p.sym.startswith("?gaszLanguageNames@"))
    have.update((pair.target, pair.target + 64))
    if len(found) != 308 or len(have) != 33 or have - found:
        raise ValueError("Review the language table evidence")
    # ErrorManager has its own copy of "Unknown". The other instance lies
    # between "14" and "English with Korean Chat" in the language pool.
    for p in parts:
        if p.blob == b"Unknown\0" and p.sym.startswith("??_C@"):
            if p.tu == "Source/Fog/Src/ErrorManager":
                # The process-report uses take the private string,
                # while the static language table takes the common literal.
                # VC8 pooled both in this TU. Split only the one DIR32 cell.
                b = files[p.obj][1]
                lang = next(q for q in parts if q.target == 0x706618 and q.obj == p.obj)
                h = b.headers[lang.s - 1]
                off = lang.pos + 13 * 4
                (cell,) = [
                    at
                    for at in range(b.uint(h + 24), b.uint(h + 24) + 10 * (b.uint(h + 32) & 65535), 10)
                    if b.uint(at) == off
                ]
                if (
                    b.uint(cell + 4) * 18 + b.table != p.at
                    or struct.unpack_from("<H", b.data, cell + 8)[0] != 6
                    or lang.blob[13 * 4 : 14 * 4] != bytes(4)
                ):
                    raise ValueError("Unexpected language table pointer")
                b.put(cell + 4, b.external(p.sym))
                p.name = p.sym = "_unk_err"
                struct.pack_into("<8s", b.data, p.at, p.name.encode("ascii"))
                p.target = 0x6CCBE8
            else:
                p.target = 0x6CC780
    names = {f"gaLanguageNames_{va:08x}": va for va in sorted(found - have)}
    cpp = link.out / "languages.cpp"
    cpp.write_text("\n".join(template.replace(match[1], name) for name in names) + "\n", encoding="ascii")
    obj = cpp.with_suffix(".obj")
    run(
        [
            Path(os.environ["VC8_NATIVE_CL"]),
            "@" + str(CACHE / "cl.rsp"),
            "/Y-",
            "/GL-",
            "/GF",
            "/Fo" + str(obj),
            cpp,
        ],
        cpp.with_suffix(".log"),
        cwd=link.out,
    )
    b = coff.Object(obj.read_bytes())
    i = len(link.args)
    link.args.append(str(obj))
    files[i] = ("languages", b)
    added = []
    for p in pieces(i, "languages", b, {}, defaultdict(list), {}):
        if p.section != ".data":
            continue
        name = p.sym[1:].split("@")[0]
        p.target = names[name]
        p.extent = 4 * len(words)
        if p.length < p.extent or any(p.blob) or p.length - p.extent >= 16:
            raise ValueError(name)
        p.size = p.extent
        added.append(p)
    if any(b.code()) or {p.target for p in added} != found - have:
        raise ValueError("Unexpected translation of language tables")
    print(f"{len(found)} verified language tables including {len(added)} additional definitions")
    parts.extend(added)
    with (link.out / "languages.tsv").open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, delimiter="\t", lineterminator="\n")
        writer.writerow(["address", "source"])
        writer.writerows(
            (f"{va:08x}", "tree" if va in have else "repeated initializer") for va in sorted(found)
        )


# Audited read-only strings also emitted as named arrays. Limit folding
# to these specific addresses. A short scalar can look like a string.
POOL = {
    0x6CF098,
    0x6CF09C,
    0x6DAA8C,
    0x6D6454,
    0x6E025C,
    0x6E026C,
    0x6E0394,
    0x6E3580,
    0x6E63F8,
    0x6E9AC4,
    0x6E0260,
    0x6E0270,
    0x6E364C,
    0x6E3664,
    0x6E644C,
    0x6CEF6C,
    0x6E028C,
    0x6E02B4,
    0x6D39E8,
    0x6D39D0,
    0x6D39BC,
    0x6D39A8,
    0x6CD5FC,
    0x6D4214,
    0x6E35D4,
    0x6FCC4C,
}


def pooled_literals(active):
    literals = {p.target: p for p in active if p.sym.startswith("??_C@") and p.target in POOL | {0x6D421C}}
    duplicates = {}
    for p in active:
        if p.target not in literals or (p.section != ".data" and p.sym != "_gszSpriteCacheItemsFormat"):
            continue
        literal = literals[p.target]
        if (
            p.blob.rstrip(b"\0") != literal.blob.rstrip(b"\0")
            or not literal.blob.endswith(b"\0")
            or literal.size < p.size
        ):
            raise ValueError(f"Check the size and content of {p.sym}")
        duplicates[p.name] = literal.name
    sound = next(p for p in active if p.sym == "?gnSoundQuality_Low@@3MA")
    hundred = next(p for p in active if p.sym == "__real@42c80000")
    if sound.target != hundred.target or sound.blob[:4] != hundred.blob or any(sound.blob[4:]):
        raise ValueError("Sound quality and compiler literal differ")
    duplicates[sound.name] = hundred.name
    intensity = next(p for p in active if p.sym.startswith("?gaIntensityTableConstant@D2GFX@"))
    factor = next(p for p in active if p.sym == "__real@408f400000000000")
    if intensity.target != factor.target or intensity.blob != factor.blob:
        raise ValueError("D2GFX intensity and double literal differ")
    duplicates[intensity.name] = factor.name
    if len(duplicates) != len(POOL) + 5:
        raise ValueError("Changed literal pool aliases")
    return duplicates


def alias_literals(link, obj, aliases):
    """Give named data and its identical pooled literal a single definition."""
    sections = {
        s: obj.name(at)
        for at, v, s, t, cl, aux in obj.symbols()
        if s > 0 and not aux and obj.name(at) in aliases
    }
    for sec, name in sections.items():
        h = 20 + 40 * (sec - 1)
        if not obj.uint(h + 36) & coff.COMDAT or obj.uint(h + 32):
            raise ValueError("Expected a single plain literal")
        obj.put(h + 36, obj.uint(h + 36) | 0x800)
        obj.data[h : h + 8] = b".removed"
        for at, v, s, t, cl, aux in obj.symbols():
            if s != sec or aux or obj.name(at) == name:
                continue
            if cl == 3:
                obj.publish(at, "_v" + name[2:])
            if v:
                raise ValueError("Interior literal reference")
            link.args.append("/alternatename:" + obj.name(at) + "=" + aliases[name])
            struct.pack_into("<Ih", obj.data, at + 8, 0, 0)


def path_steps(parts):
    """Place the full 9 by 9 table introduced in 191d21424.

    The older audit starts at the centre. CL now adds 40 integers to the
    base at each use. The last word in the preceding size table is also
    the first word of the steps. Keep the original COFF spans to check
    for relocations, and let the longer array supply the shared word.
    """
    (steps,) = [p for p in parts if p.sym == "_gaPathDirectionStepDeltas"]
    (sizes,) = [p for p in parts if p.sym == "_gaUnitTypeInteractSizes"]
    start = 0x6EB490 - 40 * 4
    count = 81 * 4
    if (
        steps.target not in (start, 0x6EB490)
        or sizes.target != start - 20
        or len(steps.blob) < count
        or any(steps.blob[count:])
        or sizes.blob[20:24] != steps.blob[:4]
        or any(sizes.blob[24:])
    ):
        raise ValueError("Unexpected overlap before the path steps")
    values = struct.unpack_from("<81i", steps.blob)
    if values[40] or any(x != -y for x, y in zip(values, reversed(values))):
        raise ValueError("Unexpected symmetry in the path steps")
    steps.target = start
    steps.size = steps.extent = count
    sizes.blob = sizes.blob[:20]
    sizes.size = 20


def place(link):
    import constants
    import metadata

    files, parts = gather(link)
    path_steps(parts)
    language_tables(link, files, parts)
    metadata.add(link, files, parts)
    # This reconstruction-only version stamp has no counterpart in 1.14d.
    version = next(p for p in parts if p.sym == "?g_szGhidraVersion@@3QBDB")
    tu, stamp = files[version.obj]
    if tu != "Redivivus/ghidra_version" or version.target or stamp.references():
        raise ValueError("Live version stamp")
    stamp.discard(version.s)
    link.save(version.obj, tu, stamp)
    active = derive(parts)
    after, extra = constants.extend(link, parts, active)
    selected = {id(p) for p in active}
    missing = [
        p.sym
        for p in parts
        if (p.tu == "types" or p.tu.startswith("guids/")) and p.target and id(p) not in selected
    ]
    if missing:
        raise ValueError(f"Unplaced layout records: {missing}")
    aliases = pooled_literals(active)
    chat = next(p for p in active if p.sym.startswith("?cChatCmdExclaim@"))
    if chat.target != 0x6D7280 or chat.blob != b"!\0\0\0":
        raise ValueError("Chat command prefix changed")
    aliases[chat.name] = "??_C@_01DCLJPIOD@?$CB?$AA@"
    # Named copies at overlapping locations retain writable storage when
    # they cannot be pooled. Only the chosen literal occupies the original VA.
    unplaced = (
        "?szOOGPasswordDialogTimeFmt@",
        "_gnMonsterGroupSizeThreshold",
        "?szKOR@_FONT@",
        "?gnStringTruncateConstant@",
        "_gaCubeRecipeItemTypeFlags_",
        "_gDelim_A_Act",
        "_gDelim_n_NpcClass",
        "?gbExpansionInitialized@",
        "?gbChatDlgUpdateMarker@",
        "?gnSymbolSearchPathSeparator@",
        "?gaItemTypeTxtIndexData@",
        "_s_ENVIRONMENT_Env_cpp",
        "?gDebugSpaceString@",
    )
    for p in active:
        if p.section == ".data" and p.sym.startswith(unplaced) and 0 < p.target < 0x705000:
            p.target = 0
    for va, symbol in [(0x6CEF18, "__real@41f0000000000000"), (0x6DD538, "__real@4060000000000000")]:
        recovered = next(p for p in active if p.target == va)
        literal = next(p for p in parts if p.name == symbol)
        if recovered.blob[:8] != literal.blob or len(literal.blob) != 8:
            raise ValueError("Unexpected floating-point literal")
        recovered.target = 0
        literal.target = va
        active.insert(active.index(recovered), literal)
    planned = defaultdict(list)
    for p in active:
        planned[p.obj].append(p)
    for i, slices in planned.items():
        tu, b = files[i]
        write_data(b, slices)
        if any(p.name in aliases for p in slices):
            b = coff.Object(b.data)
            alias_literals(link, b, aliases)
        # The standalone link already has the actual manifest in .rsrc.
        # Exclude the redundant, unreferenced data label from globals.cpp.
        if tu == "Source/globals/globals":
            check = coff.Object(b.data)
            for at, _, s, _, _, _ in check.symbols():
                if s <= 0 or not check.name(at).startswith("?Rsrc_Manifest_"):
                    continue
                h = 20 + 40 * (s - 1)
                if not check.uint(h + 36) & coff.COMDAT or (at - check.table) // 18 in check.references():
                    raise ValueError("Expected a separate unused manifest contribution")
                b.put(h + 36, b.uint(h + 36) | 0x800)
                b.data[h : h + 8] = b".dropdat"
        link.save(i, tu, b)
    keys = [
        aliases.get(p.name, p.name).removeprefix("_")
        for p in active
        if (p is chat or p.name not in aliases) and (0 < p.target < constants.FIRST or p.target >= 0x705000)
    ]
    # gs_cookie.obj supplies both initializers. This is only a placement
    # constraint, just like the ones on game data.
    first_after_crt = next(p for p in active if p.target == 0x74B618)
    insert = keys.index(first_after_crt.name.removeprefix("_"))
    keys[insert:insert] = ["__security_cookie", "__security_cookie_complement"]
    pos = keys.index(after) + 1
    keys[pos:pos] = extra
    link.order.extend(dict.fromkeys(keys))
    constants.order_il(link, active)
    with (link.out / "parts.tsv").open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, delimiter="\t", lineterminator="\n")
        writer.writerow(["target", "span", "order_key", "source_symbol"])
        writer.writerows((f"{p.target:08x}", p.size, p.name, p.sym) for p in active)
