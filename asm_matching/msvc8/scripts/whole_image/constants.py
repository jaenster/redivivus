"""Order runtime constants and later game literals using the x86 KB971090 objects."""

import csv
import os
import re
import shutil
import struct
from collections import Counter, defaultdict
from pathlib import Path

import build
import coff
import compare
import initialized as ini
from compare import OUTPUT

FIRST = 0x6F2858
END = 0x6FF938
# Additional member starts observed between unambiguous contributions.
# Never take data for an initializer from the reference image.
ADDITIONAL = {
    "sin_pentium4.obj": 0x6F7EE0,
    "undname.obj": 0x6FA7F8,
    "fpinit.obj": 0x6F2874,
    "gs_report.obj": 0x6F28FC,
    "frame.obj": 0x6F3104,
}
# Each complete table starts one word before its public symbol. The
# deleting destructors and virtual functions identify these contributions.
VIRTUAL_TABLES = {
    "type_info@@": 0x6F28F4,
    "bad_exception@std@@": 0x6F3108,
    "exception@std@@": 0x6F9118,
    "bad_cast@std@@": 0x6F9138,
    "bad_typeid@std@@": 0x6F9144,
    "__non_rtti_object@std@@": 0x6F9150,
    "DNameNode@@": 0x6FA978,
    "charNode@@": 0x6FA988,
    "pDNameNode@@": 0x6FA998,
    "DNameStatusNode@@": 0x6FA9A8,
    "pcharNode@@": 0x6FA9B8,
}


def constant_address(ref, b, h):
    """Return an address only for a unique match of all non-relocated runs."""
    offset = b.uint(h + 20)
    size = b.uint(h + 16)
    data = b.data[offset : offset + size]
    rel = b.uint(h + 24)
    count = b.uint(h + 32) & 65535
    fields = sorted(b.uint(rel + j * 10) for j in range(count))
    segments = [(a, data[a:z]) for a, z in zip([0] + [x + 4 for x in fields], fields + [size]) if z > a]
    if not segments:
        return 0
    at, pattern = max(segments, key=lambda x: len(x[1]))
    if len(pattern) < 4:
        return 0
    hit = ref.find(pattern, FIRST - 0x400000, 0x2FB000)
    result = 0
    while hit >= 0:
        anchor = hit - at
        if all(ref[anchor + x : anchor + x + len(y)] == y for x, y in segments):
            if result:
                return 0
            result = anchor + 0x400000
        hit = ref.find(pattern, hit + 1, 0x2FB000)
    return result


def measure(members, done):
    ref, _ = compare.reference()
    rows = {}
    for idx, member in enumerate(members):
        b = coff.Object((OUTPUT / "crt" / member).read_bytes())
        keys = defaultdict(list)
        for at, _, s, _, cl, aux in b.symbols():
            if s > 0 and not aux:
                keys[s].append((b.name(at), cl))
        for section, h in enumerate(b.headers, 1):
            size = b.uint(h + 16)
            if not size or b.data[h : h + 8].rstrip(b"\0") != b".rdata":
                continue
            align = 1 << max(((b.uint(h + 36) >> 20) & 15) - 1, 0)
            cm = bool(b.uint(h + 36) & coff.COMDAT)
            key, storage = keys[section][0]
            if cm and storage == 2:
                if key in rows or key.removeprefix("_") in done:
                    continue
                label = key
            else:
                label = f"_d{idx:03x}{section:03x}"
            target = constant_address(ref, b, h)
            if not cm:
                target = ADDITIONAL.get(member, target)
            if key.startswith("??_7") and key.endswith("6B@"):
                target = VIRTUAL_TABLES.get(key[4:-3], target)
            raw = b.uint(h + 20)
            blob = bytes(b.data[raw : raw + size])
            # The five consecutive DLL notification codes have short,
            # non-unique byte strings. Check names, values and the full run.
            if "@NativeDll@<CrtImplementationDetails>@@0IB" in key:
                events = ("ProcessDetach", "ProcessAttach", "ThreadAttach", "ThreadDetach", "ProcessVerifier")
                code = events.index(key[1:].split("@")[0])
                target = 0x6F28D0 + code * 4
                if blob != code.to_bytes(4, "little") or ref[0x2F28D0:0x2F28E4] != struct.pack(
                    "<5I", *range(5)
                ):
                    raise ValueError(f"Unexpected CRT event {key}")
            if key == "??_C@_0L@EGPHHEKN@?$DMellipsis?$DO?$AA@":
                target = 0x6FAA34
                if not ref.startswith(blob, target - 0x400000):
                    raise ValueError("Unexpected CRT ellipsis string")
            rows[label] = (member, section, size, align, cm, target, blob)
    return rows


def resolve_literals(link, rows):
    """Resolve short, repeated CRT strings by their users.

    The startup link already places CRT code at its final addresses.
    Match only shared HIGHLOW sites in that interval. For read-only arrays
    with a known address, the object's DIR32 references identify the
    referenced strings even when there is no direct call-site reference.
    A site is useful only if every byte of the compiler literal agrees.
    """
    ref, original = compare.reference()
    probe = compare.read_pe((link.base / "Game.exe").read_bytes())
    literal = {k: v[-1] for k, v in rows.items() if k.startswith("??_C@")}
    names = {
        int(addr, 16): sym
        for sym, addr in re.findall(r"^ 0002:\w+ +(\S+) +(\w+) ", link.map, re.M)
        if sym in literal
    }
    votes = defaultdict(set)

    def suggest(key, va):
        if key in literal and FIRST <= va < 0x6FB000 and ref.startswith(literal[key], va - 0x400000):
            votes[key].add(va)

    def sites(pe):
        return {
            x.rva
            for block in pe.DIRECTORY_ENTRY_BASERELOC
            for x in block.entries
            if x.type == 3 and 0x281000 <= x.rva < 0x2B0000
        }

    for rva in sites(original) & sites(probe):
        key = names.get(probe.get_dword_at_rva(rva))
        if key:
            suggest(key, original.get_dword_at_rva(rva))
    cache = {}
    for member, section, _, _, _, va, blob in rows.values():
        if not va:
            continue
        if member not in cache:
            cache[member] = coff.Object((OUTPUT / "crt" / member).read_bytes())
        obj = cache[member]
        h = obj.headers[section - 1]
        for j in range(obj.uint(h + 32) & 65535):
            pos, index, kind = struct.unpack_from("<IIH", obj.data, obj.uint(h + 24) + 10 * j)
            if kind != 6:
                continue
            key = obj.name(obj.table + 18 * index)
            value = (
                struct.unpack_from("<I", ref, va - 0x400000 + pos)[0] - struct.unpack_from("<I", blob, pos)[0]
            )
            suggest(key, value)

    # The time-of-day and weekday strings also occur as suffixes.
    # Only one word-aligned copy of each belongs to the CRT.
    for key, blob in literal.items():
        if blob in (b"AM\0", b"PM\0", b"Sat\0"):
            for pos in range(FIRST, 0x6FB000, 4):
                suggest(key, pos)
    for key, choices in votes.items():
        (va,) = choices
        member, s, size, align, cm, old, data = rows[key]
        if old and old != va:
            raise ValueError(f"Conflicting literal location for {key}")
        rows[key] = member, s, size, align, cm, va, data
    return len(votes)


def allocate(runtime, game):
    """Seat non-overlapping anchors, then fit unpaired data into free intervals."""
    sizes = {
        k: (p.size, min(8, p.target & -p.target) if FIRST <= p.target < END else 8, p.target)
        for k, p in game.items()
    }
    sizes.update({k: (size, align, va) for k, (_, _, size, align, _, va, _) in runtime.items()})
    spans = []
    pending = []
    for k, (size, _, pos) in sorted(sizes.items(), key=lambda x: (x[1][2], -x[1][0])):
        if not FIRST <= pos < END or spans and spans[-1][0] + sizes[spans[-1][1]][0] > pos:
            pending.append(k)
            continue
        spans.append((pos, k))
    holes = [[x + sizes[k][0], y] for (x, k), (y, _) in zip(spans, spans[1:]) if x + sizes[k][0] < y]
    if spans[0][0] > FIRST:
        holes.insert(0, [FIRST, spans[0][0]])
    for k in sorted(pending, key=lambda n: -sizes[n][0]):
        size, align, _ = sizes[k]
        hole = min(
            (h for h in holes if ((h[0] + align - 1) & -align) + size <= h[1]),
            key=lambda h: h[1] - h[0],
            default=None,
        )
        if hole is None:
            raise ValueError(f"Cannot place constant {k}")
        dest = (hole[0] + align - 1) & -align
        hole[0] = dest + size
        spans.append((dest, k))
    spans.sort()
    if spans[0][0] != FIRST:
        raise ValueError("Missing initial runtime constant")
    end = spans[-1][0] + sizes[spans[-1][1]][0]
    return {k: (x, y - x) for (x, k), (y, _) in zip(spans, spans[1:] + [(end, "")])}


def archive(link, members, rows, plan):
    vc = Path(os.environ["VC8_NATIVE_CL"]).parent
    folder = link.out / "constants"
    folder.mkdir(exist_ok=True)
    library = folder / "libcmt.lib"
    paths = []
    by_member = defaultdict(dict)
    for name, (member, s, *_) in rows.items():
        by_member[member][s] = name
    for idx, member in enumerate(members):
        src = OUTPUT / "crt" / member
        if member not in by_member:
            paths.append(src)
            continue
        obj = coff.Object(src.read_bytes())
        keys = obj.split_asm(idx, group=b".rdata")
        selected = []
        for section, name in by_member[member].items():
            _, _, size, _, cm, _, blob = rows[name]
            va, span = plan[name]
            if name.startswith("_d") and section not in keys and cm:
                at = next(
                    at
                    for at, v, sec, _, c, aux in obj.symbols()
                    if sec == section and not aux and not v and c == 3
                )
                obj.publish(at, name)
            part = ini.Part(idx, member, section, name, 0, 0, size, ".rdata", True, 2, blob, va, 0, name)
            part.size = span
            selected.append(part)
        ini.write_data(obj, selected)
        obj.write(folder / member)
        paths.append(folder / member)
    pdb = OUTPUT / "crt/libcmt.pdb"
    if pdb.is_file():
        shutil.copyfile(pdb, folder / pdb.name)
    build.run(
        [vc / "lib.exe", build.response(folder / "archive.rsp", ["/nologo", "/out:" + str(library), *paths])],
        folder / "archive.log",
    )
    i = next(i for i, v in enumerate(link.args) if v.endswith("libcmt.lib"))
    link.args[i] = str(library)


def extend(link, parts, active):
    """The constants occupy the interval after the first compiler string pool."""
    lines = (OUTPUT / "crt/archive.rsp").read_text("ascii").splitlines()
    members = [Path(x.strip('"')).name for x in lines if x.strip('"').endswith(".obj")]
    done = {p.name.removeprefix("_") for p in active if 0 < p.target < FIRST or p.target >= 0x705000}
    runtime = measure(members, done)
    game = {
        p.name: p
        for p in ini.nameparts(parts)
        if FIRST <= p.target < 0x6FF960 and p.sym != "_gszSCMD_Delim_1"
    }
    atl = next(p for p in parts if p.name.startswith("??_7Thank_you@Define_the_symbol__ATL_MIXED@@"))
    atl.target = 0x6FAFF8
    game[atl.name] = atl
    for k in game:
        runtime.pop(k, None)
    # Both whitespace literals have an LTCG copy in the later string pool.
    # The character '!' also appears in the earlier chat command table.
    for k in ("??_C@_01CLKCMJKC@?5?$AA@", "??_C@_02PHMGELLB@?6?6?$AA@", "??_C@_01DCLJPIOD@?$CB?$AA@"):
        runtime.pop(k)
    resolve_literals(link, runtime)
    plan = allocate(runtime, game)
    archive(link, members, runtime, plan)
    last = next(p for p in active if p.target == 0x6F2840)
    last.size = FIRST - last.target
    included = {id(p) for p in active}
    for k, p in game.items():
        p.target, p.size = plan[k]
        if id(p) not in included:
            active.append(p)
    with (link.out / "constants.tsv").open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, delimiter="\t", lineterminator="\n")
        writer.writerow(["target", "span", "symbol"])
        writer.writerows((f"{va:08x}", span, name) for name, (va, span) in plan.items())
    return last.name.removeprefix("_"), [n.removeprefix("_") for n in plan]


def order_il(link, active):
    """Use the startup probe to order literals emitted only at link time.

    For an ambiguous literal, accept a position only when the reference
    actually has the complete matching string there. Two shared constants
    are selected from the crashy IL instead of their earlier COMDAT copies.
    """
    ref, _ = compare.reference()
    raw = (link.base / "Game.exe").read_bytes()
    votes = defaultdict(Counter)
    with (link.base / "targets.tsv").open(encoding="utf-8") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            if row["original_region"] == ".rdata":
                votes[int(row["linked_target"], 16)][int(row["original_target"], 16)] += int(
                    row["references"]
                )
    placements = {}
    for name, va, src in re.findall(r"^ 0002:\w+ +(\S+) +(\w+) +([^\r\n]+)", link.map, re.M):
        if ".il.obj" not in src or not name.startswith("??_C@"):
            continue
        origin = int(va, 16)
        start = origin - 0x400000
        wide = 2 if name.startswith("??_C@_1") else 1
        stop = start
        while stop < len(raw) and raw[stop : stop + wide] != bytes(wide):
            stop += wide
        if stop >= len(raw):
            raise ValueError("Unterminated compiler string")
        blob = raw[start : stop + wide]
        choices = [
            t
            for t, _ in votes[origin].most_common()
            if 0x6FF8E8 <= t < 0x700D00 and ref[t - 0x400000 : t - 0x400000 + len(blob)] == blob
        ]
        if not choices:
            hit = ref.find(blob, 0x2FF8E8, 0x300D00)
            if hit == -1 or ref.find(blob, hit + 1, 0x300D00) != -1:
                continue
            choices = [hit + 0x400000]
        placements[choices[0]] = name
    if len(placements) != 104:
        raise ValueError("Check the LTCG literal pool")

    # Compiler constants interleaved with the later crashy string pool.
    gaps = {
        0x6FF940: "crashLengths",
        0x6FF9B8: "crashLoopback",
        0x6FFA34: "crashMiniDump",
        0x6FFBAC: "crashMachine",
    }
    keys = []
    for addr, name in sorted(placements.items()):
        if addr == 0x6FF988:
            keys.append("??_7Report@crashy@_3rdparty@Fog@@6B@")
        if addr in gaps:
            keys.append(gaps[addr])
        keys.append(name)
    link.order.extend(keys)
    with (link.out / "literals.tsv").open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, delimiter="\t", lineterminator="\n")
        writer.writerow(["target", "symbol"])
        writer.writerows((f"{addr:08x}", name) for addr, name in sorted(placements.items()))
