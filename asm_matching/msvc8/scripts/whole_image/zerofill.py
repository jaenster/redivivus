"""Plan zero-fill storage and emit a COFF object holding the resulting symbols."""

import bisect
import csv
import os
import re
import shutil
import struct
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path

import coff
import compare
import records
from compare import evidence

# These compiler zero-initializers have read-only addresses in 1.14d.
# The four-byte send header shares the existing two-NUL string and its
# alignment padding. The other six get their own named contributions.
READ_ONLY = {
    0x6DEF80: ("?gaBnSendRawBytesHeader@", 4, "??_C@_01LOCGONAA@?$AA?$AA@"),
    0x6E0498: ("_gaTableNullSub15_Data", 4, "_z6e0498"),
    0x6E0550: ("?gaTableNullSub22_Data@", 1, "_z6e0550"),
    0x6E0568: ("?gaTableNullSub23_Data@", 1, "_z6e0568"),
    0x6EB7C8: ("?gCoord_Dummy@", 8, "_z6eb7c8"),
    0x6EB7D4: ("_gnPathCalcDirectionVectorX_Pad0", 4, "_z6eb7d4"),
    0x6EB7D8: ("_gnPathCalcDirectionVectorY_Pad0", 4, "_z6eb7d8"),
}


def predictions(link, parts):
    """Find missing placements supported by multiple absolute operands.

    With initialized data in place each named BSS symbol in the probe
    has an address. Project each access to the base of its owning object.
    Only use agreeing observations from functions at the original VA.
    """
    ref, original = compare.reference()
    data = (link.base / "Game.exe").read_bytes()
    current = compare.read_pe(data)
    common = compare.relocations(original) & compare.relocations(current)
    maps = compare.function_map(link.map)
    addresses = defaultdict(set)
    for name, va in re.findall(r"^ 0003:\w+ +(\S+) +(\w+) ", link.map, re.M):
        addresses[name].add(int(va, 16))
    owners = {}
    for part in parts:
        values = addresses[part.symbol]
        if len(values) == 1:
            owners[next(iter(values))] = part
    starts = sorted(owners)
    votes = defaultdict(Counter)
    for va, size, row in compare.game_rows(original):
        positions = maps.get(f"_r{va:06x}") or maps.get(row["symbol"])
        if positions != [va]:
            continue
        rva = va - 0x400000
        for pos in range(rva, rva + size - 3):
            if pos not in common:
                continue
            x = struct.unpack_from("<I", ref, pos)[0]
            y = struct.unpack_from("<I", data, pos)[0]
            if not 0x74D000 <= x < 0x995000:
                continue
            idx = bisect.bisect_right(starts, y) - 1
            if idx < 0:
                continue
            base = starts[idx]
            if y - base < owners[base].size:
                votes[base][x - (y - base)] += 1
    for base, counts in votes.items():
        p = owners[base]
        addr, hits = counts.most_common(1)[0]
        if not p.addr and hits >= 2 and hits * 4 >= sum(counts.values()) * 3:
            p.addr = addr
        p.hits = counts[p.addr]


def places(tu, b, bytu, pairs, data_map):
    sections = {
        i: h
        for i, h in enumerate(b.headers, 1)
        if b.data[h : h + 8].rstrip(b"\0") == b".bss$G" and b.uint(h + 16)
    }
    sy = {s: [] for s in sections}
    defs = {}
    for at, v, s, ty, cl, aux in b.symbols():
        if s not in sections:
            continue
        if aux:
            defs[s] = at
            continue
        sym = b.name(at)
        key = sym
        if sym.startswith("?sgtDataTable@Parts@"):
            key = "?sgtDataTable@MonsterTbls@DATATBLS@D2Common@@3UD2DataTableTxtStrc@@A"
        audit = bytu.get((tu, key), [])
        addr = pairs.get((tu, key))
        if key in data_map:
            addr = data_map[key]
        sy[s].append((v, sym, at, addr, audit[0]["kind"] if audit else ""))
    for s, h in sections.items():
        size = b.uint(h + 16)
        rows = sorted(sy[s])
        if not rows or rows[0][0]:
            raise ValueError(f"Unnamed BSS in {tu}")
        j = 0
        while j < len(rows):
            v, n, at, a, k = rows[j]
            take = 1
            if n.startswith("?sgtDataTable@Parts@"):
                # The six source fragments belong to a single table.
                if rows[j + 5][0] != v + 0xBA8:
                    raise ValueError("Unexpected sgtDataTable layout")
                take = 6
            while j + take < len(rows) and rows[j + take][0] == v:
                take += 1
            end = rows[j + take][0] if j + take < len(rows) else size
            yield Part(tu, s, defs[s], rows[j : j + take], v, end - v, n, a, k)
            j += take


@dataclass
class Part:
    tu: str
    sec: int
    definition: int
    symbols: list
    start: int
    size: int
    symbol: str
    addr: int | None
    kind: str
    fixed: bool = False
    hits: int = 0
    dest: int = 0
    omit: bool = False


def plan(pieces, start, out):
    """Every retained group needs a real, non-overlapping address."""
    for item in pieces:
        if not item.addr or item.size <= 0 or not start <= item.addr < item.addr + item.size <= 0x995000:
            raise ValueError(f"No valid BSS address for {item.symbol}")
        item.dest = item.addr
    active = sorted(pieces, key=lambda p: p.dest)
    if not active or active[0].dest != start:
        raise ValueError("Unoccupied start of BSS")
    for lower, upper in zip(active, active[1:]):
        if lower.dest + lower.size > upper.dest:
            raise ValueError(f"BSS overlap between {lower.symbol} and {upper.symbol}")
    print(f"All {len(active)} retained BSS groups have distinct addresses")
    with (out / "placements.tsv").open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, delimiter="\t", lineterminator="\n")
        writer.writerow(["address", "size", "target", "tu", "symbol", "references"])
        writer.writerows((f"{p.dest:08x}", p.size, f"{p.addr:08x}", p.tu, p.symbol, p.hits) for p in active)
    return active


def unused_storage(link, pieces, audit):
    """Identify compiler anchors and duplicate zero definitions.

    An interior label does not need another array. An unreferenced
    placeholder for RTTI, a resource or a literal needs no writable
    storage. Keep the labels in their discarded sections, never bind
    them to unrelated free addresses. aggregate checks references.
    """
    records = {(r["tu"], r["symbol"]): r for r in audit if r["section"] in (".data", ".rdata")}
    with (link.base / "parts.tsv").open(encoding="latin1", newline="") as f:
        initialized = [
            (int(r["target"], 16), int(r["span"]), r["order_key"]) for r in csv.DictReader(f, delimiter="\t")
        ]
    # Each of these addresses is already occupied by a real definition.
    occupied = {
        "?MPQ_d2kfixup_mpq@D2WinArchive@Src@D2Win@@3PAUD2FogArchiveStrc@@A": (
            0x7D5620,
            "?MPQ_d2kfixup@D2WinArchive@Src@D2Win@@3PAUD2FogArchiveStrc@@A",
        ),
        "?UINT_0096d6a8@@3IA": (0x96D6A8, "__wpgmptr"),
        "?ExceptionList@@3PAXA": (0x749DE0, "___security_cookie"),
    }
    rows = []
    for p in pieces:
        key = p.symbol
        owner = ""
        base = 0
        if re.fullmatch(r"_keep_[0-9a-f]{8}", key) and p.size == 4 and not p.addr:
            reason = "translation anchor"
        elif not p.addr and key == "?IMAGE_RESOURCE_DIRECTORY_00995000@@3PAEA":
            reason = "resource directory"
        elif not p.addr and key.startswith("?RTTI_Type_Descriptor@"):
            reason = "RTTI placeholder"
            name = key.split("@")[1]
            if name == "SFile":
                name = "ARCHIVEREC@SFile@Storm"
            owner = "??_R0?AU" + name + "@@@8"
        elif key in occupied:
            base, owner = occupied[key]
            row = records.get((p.tu, key))
            claim = p.addr or (int(row["address"], 16) if row else None)
            if p.size != 4 or claim != base:
                raise ValueError(f"Conflicting claim changed for {key}")
            reason = "duplicate address"
        elif not p.addr and (p.tu, key) in records:
            row = records[p.tu, key]
            addr = int(row["address"], 16)
            (match,) = [(a, label) for a, length, label in initialized if a <= addr < a + length]
            base, owner = match
            if row["kind"] == "interior" and addr > base:
                reason = f"interior label +{addr - base}"
            elif base == addr and owner.startswith("__real@"):
                reason = "compiler literal"
            else:
                raise ValueError(f"Unknown initialized storage for {key}")
        else:
            continue
        if p.hits or p.fixed or len(p.symbols) != 1:
            raise ValueError(f"Expected an unused label for {key}")
        p.omit = True
        rows.append((p.tu, key, reason, owner, f"{base:08x}" if base else ""))
    with (link.out / "unused-storage.tsv").open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(("tu", "symbol", "reason", "owner", "base"))
        w.writerows(rows)
    return [p for p in pieces if not p.omit]


def verify_storage_owners(directory, text):
    actual = defaultdict(set)
    for name, va in re.findall(r"^ 000[23]:\w+ +(\S+) +(\w+) ", text, re.M):
        actual[name].add(int(va, 16))
    with (directory / "unused-storage.tsv").open(encoding="utf-8", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            owner = row["owner"]
            if owner and (
                len(actual[owner]) != 1 or row["base"] and int(row["base"], 16) not in actual[owner]
            ):
                raise ValueError(f"Unverified owner of {row['symbol']}")
            if row["symbol"] in actual:
                raise ValueError(f"LINK retained discarded storage for {row['symbol']}")


def redundant_resource(part):
    return part.tu == "Source/globals/globals" and part.symbol.startswith(
        ("?Rsrc_Icon_", "?Rsrc_GroupIcon_", "?Rsrc_Version_")
    )


# The D2Hell classification table ends at EARLY. The final descriptor,
# three pointers and a process handle occupy the next 56 bytes. Since
# .data has file alignment, the beginning of the zero-fill symbols still
# maps to file-backed zeroes in the last page.
EARLY = 0x74C6C8
BSS_START = 0x74C700
MESSAGE = 0x74C848
PROCESS_HANDLE = 0x74C6F0
# The one-byte labels in the project designate whole D2MonSeqTxt arrays
# in 1.14d. The types probe supplies named, fully initialized definitions.
ANIMATIONS = {
    "_gaMonSeqMonsterTblData_Unknown": (0x746708, "_seq13"),
    "_gaMonSeqAnimData": (0x746758, "_seq14"),
}
SLOTS = {
    0x7220B8: "?gnHirelingHeadSlotImageSizeWidth@?1??DrawInventory@",
    0x7220C8: "_gnHirelingHeadSlotImageOffsetY",
    0x7220D8: "?gHirelingRArmSlotImageOffsetT@?1??DrawInventory@",
    0x7220E0: "?gHirelingRArmSlotImageOffsetV@?1??DrawInventory@",
    0x7220E8: "?gHirelingRArmSlotImageOffsetZ@?1??DrawInventory@",
    0x7220F0: "_gnHirelingRArmSlotImageOffsetX",
    0x7220F8: "_gnInvLArmSlotImageOffsetX",
}


def slot_offsets(link, b, part, at):
    """Keep zero-valued inventory coordinates with the initialized ones.

    All seven belong to Inv.cpp. The probe verifies a spare zero word
    after each preceding four-byte contribution before we use it.
    """
    if part.tu != "Source/D2Client/UI/Inv" or not part.symbol.startswith(SLOTS[part.addr]) or part.size != 4:
        raise ValueError("Unexpected inventory coordinates")
    keys = set(re.findall(r"^ 0003:\w+ +(_u\d+) +%08x +" % (part.addr - 4), link.map, re.M))
    (sec,) = [s for pos, v, s, _, _, aux in b.symbols() if not aux and b.name(pos) in keys]
    h = b.headers[sec - 1]
    start = b.uint(h + 20)
    if b.uint(h + 16) != 8 or b.uint(h + 32) or b.uint(start + 4):
        raise ValueError("No spare word for X")
    struct.pack_into("<Ih", b.data, at + 8, 4, sec)


def order_interior_symbols(obj):
    """Move the coordinate labels after the definitions of their new COMDATs.

    LINK requires the auxiliary section symbol before any interior name.
    Preserve the identities of the relocation targets, including debug info.
    """
    tail = []
    ordinary = []
    for at, v, s, k, cl, aux in obj.symbols():
        if obj.name(at).startswith(tuple(SLOTS.values())):
            if aux or cl != 3 or v != 4:
                raise ValueError("Unexpected coordinate symbol")
            tail.append(at)
        else:
            ordinary.extend(at + 18 * i for i in range(aux + 1))
    if len(tail) != len(SLOTS):
        raise ValueError("Missing coordinate symbol")
    order = ordinary + tail
    new = {(at - obj.table) // 18: i for i, at in enumerate(order)}

    def update(at):
        obj.put(at, new[obj.uint(at)])

    for at, _, _, _, cl, aux in obj.symbols():
        if aux and cl == 105:
            update(at + 18)
        elif aux and cl != 3:
            raise ValueError("Unexpected auxiliary symbol")
    for h in obj.headers:
        rel = obj.uint(h + 24)
        count = obj.uint(h + 32)
        if count >= 65535:
            raise ValueError("Unexpected line numbers or relocation overflow")
        for j in range(count):
            update(rel + 10 * j + 4)
        if obj.data[h : h + 8].rstrip(b"\0") == b".sxdata":
            p = obj.uint(h + 20)
            for j in range(p, p + obj.uint(h + 16), 4):
                update(j)
    obj.data[obj.table : obj.table + 18 * obj.count] = b"".join(obj.data[at : at + 18] for at in order)


def aggregate(files, link, planned):
    """Export compiler storage as file-backed and zero-fill COFF contributions.

    Every relocation keeps its input symbol index. A previously local
    symbol gets a private-to-this-link external name. Its definition now
    lives in the aggregate, leaving an undefined external in the source.
    Only the process handle has a nonzero initializer in the first range.
    """
    start = BSS_START
    size = planned[-1].dest + planned[-1].size - start
    symbols = bytearray()
    strings = bytearray()
    names = set()
    log = []
    early = bytearray(BSS_START - EARLY)
    handle = None
    for _, tu, b, _ in files:
        if tu != "crashy/CrashStorage":
            continue
        (at,) = [
            at
            for at, v, s, _, _, _ in b.symbols()
            if s > 0 and not v and b.name(at) == "?ghCurrentProcessHandle@@3PAXA"
        ]
        h = b.headers[struct.unpack_from("<h", b.data, at + 12)[0] - 1]
        if b.uint(h + 16) != 4 or b.uint(h + 32) or b.data[h : h + 5] != b".data":
            raise ValueError("Unexpected process handle storage")
        handle = b.name(at)
        pos = b.uint(h + 20)
        early[PROCESS_HANDLE - EARLY : PROCESS_HANDLE - EARLY + 4] = b.data[pos : pos + 4]
        b.put(h + 36, b.uint(h + 36) | 0x800)
        b.data[h : h + 8] = b".dropdat"
        struct.pack_into("<Ih", b.data, at + 8, 0, 0)
    if not handle:
        raise ValueError("Missing process handle")
    descriptor = records.tail(link, early, handle)
    log.extend([(handle, PROCESS_HANDLE), (descriptor, EARLY)])
    with (link.base / "parts.tsv").open(encoding="utf-8") as f:
        key = next(
            p["order_key"].removeprefix("_")
            for p in csv.DictReader(f, delimiter="\t")
            if p["target"] == "0074c5c8"
        )
    link.order.insert(link.order.index(key) + 1, descriptor)
    for i, tu, b, pieces in files:
        seen = set()
        refs = b.references()
        for part in pieces:
            h = 20 + 40 * (part.sec - 1)
            if h not in seen:
                seen.add(h)
                if (part.definition - b.table) // 18 in refs or any(b.uint(h + k) for k in (20, 24, 28, 32)):
                    raise ValueError("Unexpected section reference or data in BSS")
                b.data[h : h + 8] = b".dropbss"
                b.put(h + 16, 0)
                b.put(h + 36, 0xC0000880)
                struct.pack_into("<8s", b.data, part.definition, b".dropbss")
                b.data[part.definition + 18 : part.definition + 36] = bytes(18)
            for v, name, at, _, _ in part.symbols:
                if part.omit or redundant_resource(part):
                    if (at - b.table) // 18 in refs:
                        raise ValueError(f"Reference to discarded variable {name}")
                    if part.omit:
                        # A reference from another object must fail to link.
                        b.data[at + 16] = 3
                    # Leave the label in its discarded section. An unused
                    # undefined external would still need a definition.
                    b.put(at + 8, 0)
                    continue
                if name in ANIMATIONS:
                    target, key = ANIMATIONS[name]
                    if (
                        tu != "Source/globals/D2Common"
                        or len(part.symbols) != 1
                        or part.size > 8
                        or part.start != v
                    ):
                        raise ValueError(f"Unexpected animation storage for {name}")
                    b.publish(at, key)
                    struct.pack_into("<Ih", b.data, at + 8, 0, 0)
                    log.append((key, target))
                    continue
                if part.addr in SLOTS:
                    slot_offsets(link, b, part, at)
                    continue
                if part.addr in READ_ONLY:
                    prefix, span, key = READ_ONLY[part.addr]
                    if not name.startswith(prefix) or part.size != span or v != part.start:
                        raise ValueError(f"Unexpected zero-initializer for {name}")
                    if b.data[at + 16] == 3:
                        b.publish(at, key)
                    else:
                        link.args.append(f"/alternatename:{name}={key}")
                    struct.pack_into("<Ih", b.data, at + 8, 0, 0)
                    continue
                addr = part.dest + v - part.start
                if b.data[at + 16] == 3:
                    name = f"_b{len(names):05d}"
                    b.publish(at, name)
                if name in names:
                    raise ValueError(f"Duplicate external {name}")
                names.add(name)
                if not start <= addr < start + size:
                    raise ValueError("Unmapped storage")
                struct.pack_into("<Ih", b.data, at + 8, 0, 0)
                symbols += struct.pack("<IIIhHBB", 0, 4 + len(strings), addr - start, 1, 0, 2, 0)
                strings += name.encode("latin1") + b"\0"
                log.append((name, addr))
        if tu == "Source/D2Client/UI/Inv":
            order_interior_symbols(b)
        if i is None:
            b.write(link.out / "obj" / (tu + ".obj"))
        else:
            link.save(i, tu, b)
    obj = struct.pack("<HHIIIHH", 0x14C, 1, 0, 60, len(names), 0, 0)
    obj += struct.pack("<8sIIIIIIHHI", b".bss", 0, 0, size, 0, 0, 0, 0, 0, 0xC0600080)
    obj += symbols + struct.pack("<I", len(strings) + 4) + strings
    dest = link.out / "storage.obj"
    storage = coff.Object(obj)
    commons = place_commons(storage)
    storage.write(dest)
    # Making the feature bits explicit would drop both library members.
    # Keep their initializers and feature detection code.
    link.args.extend(("/INCLUDE:__sse2_mathfcns_init", "/INCLUDE:___sse2_available_init"))
    return {**dict(log), **commons}


def place_commons(b):
    """Give the archive's tentative definitions explicit zero-fill addresses.

    The original order follows the CRT data references, with the floating-
    point feature flags following the stdio buffer. The only unreferenced
    word in the small-block heap group is its initialization flag.
    """
    fields = """__debugger_hook_dummy ___setlc_active ___unguarded_readlc_active ___sbh_initialized
 ___sbh_cntHeaderList ___sbh_pHeaderList ___sbh_threshold ___sbh_pHeaderScan ___sbh_sizeHeaderList
 ___sbh_indGroupDefer __pmatherr ___active_heap __nhandle ___pioinfo ___piob __bufin __nstream
 ___use_sse2_mathfcns ___sse2_available __acmdln ___env_initialized ___onexitend ___onexitbegin
 ___mbctype_initialized ___dyn_tls_init_callback""".split()
    h = b.headers[0]
    base = 0x74C700
    pos = b.uint(h + 16) + base
    if pos != 0x993B20:
        raise ValueError(hex(pos))
    out = {}
    for name in fields:
        if name in ("___pioinfo", "__bufin"):
            pos = (pos + 31) & -32
        b.external(name, 1, pos - base)
        out[name] = pos
        pos += {"___pioinfo": 256, "__bufin": 4096}.get(name, 4)
    if pos != 0x994CA4:
        raise ValueError(hex(pos))
    b.put(h + 16, pos - base)
    return out


def coalesce(files, link):
    """Retain unreferenced interior labels as offsets into the audited array.

    Do this only within a single input section, and only when there is
    exactly one containing object. Keep separately referenced arrays.
    """
    live = set()
    for _, path in link.objects:
        if path.name.endswith(".il.obj"):
            continue
        obj = coff.Object(path.read_bytes())
        used = obj.references()
        live.update(obj.name(at) for at, _, _, _, _, _ in obj.symbols() if (at - obj.table) // 18 in used)
    merged = []
    for _, tu, _, pieces in files:
        for child in pieces[:]:
            if (
                child.kind != "interior"
                or not child.addr
                or any(n in live for _, n, _, _, _ in child.symbols)
            ):
                continue
            owners = [
                p
                for p in pieces
                if p.sec == child.sec
                and p.kind == "data"
                and p.addr
                and p.addr <= child.addr < p.addr + p.size
            ]
            if len(owners) != 1:
                continue
            owner = owners[0]
            offset = child.addr - owner.addr
            for v, n, at, va, kind in child.symbols:
                owner.symbols.append((owner.start + offset + v - child.start, n, at, va, kind))
            pieces.remove(child)
            merged.append((tu, child.symbol, owner.symbol, offset))
    with (link.out / "aliases.tsv").open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, delimiter="\t", lineterminator="\n")
        writer.writerow(["tu", "label", "owner", "offset"])
        writer.writerows(merged)


def place(link):
    rows = compare.data_symbols()
    bytu = defaultdict(list)
    for r in rows:
        if r["section"] == ".bss" and r["symbol"]:
            bytu[r["tu"], r["symbol"]].append(r)
    pairs = {(k["tu"], k["symbol"]): int(k["address"], 16) for k in rows if k["section"] == ".bss"}
    data_map = {
        k["symbol"]: int(k["address"], 16)
        for k in evidence("datamap")
        if not k["other_addresses"] or int(k["uses"]) >= 2
    }
    allsy = defaultdict(list)
    for r in rows:
        if r["section"] == ".bss" and r["symbol"]:
            allsy[r["symbol"]].append(int(r["address"], 16))
    counts = Counter()
    allparts = []
    files = []
    for i, f, tu in link.units:
        b = coff.Object(f.read_bytes())
        pieces = list(places(tu, b, bytu, pairs, data_map))
        if pieces:
            files.append((i, tu, b, pieces))
            allparts.extend(pieces)
            counts.update(p.symbol for p in pieces)
    for item in allparts:
        if not item.addr and counts[item.symbol] == 1 and len(allsy[item.symbol]) == 1:
            item.addr = allsy[item.symbol][0]
    # The seed is reached only via gpArcaneStarsSeed. Its DIR32 pointer
    # at 00712c4c puts it after the 256 colors and before the cloud positions.
    (seed,) = [p for p in allparts if p.symbol == "?gArcaneStarSeed@@3UD2SeedStrc@@A"]
    if seed.size != 8 or seed.tu != "Source/D2Client/Game/View":
        raise ValueError("Unexpected Arcane Stars seed")
    seed.addr = 0x7B5788
    seed.fixed = True
    # A symbol's COFF span can include alignment before its neighbor.
    # Require agreement on both independent source and target extents.
    from initialized import extents

    sizes = extents()
    for item in allparts:
        extent = sizes.get(item.addr)
        if not extent or item.kind != "data" or len(item.symbols) != 1:
            continue
        if extent[0] == extent[1] and 0 < item.size - extent[0] < 16 and extent[0] > 0:
            item.size = extent[0]
    coalesce(files, link)
    predictions(link, [p for _, _, _, pieces in files for p in pieces])
    paths = crt_storage(link, files)
    files.extend(crash_storage(link))
    allparts = [p for _, _, _, parts in files for p in parts if not redundant_resource(p)]
    # D2Common.h declares the four room counters as the last 16 bytes
    # of D2DataTableTxtStrc. Activate.cpp gives them separate names.
    (table,) = [p for p in allparts if p.symbol.startswith("?sgtDataTable@Parts@")]
    counters = [
        p
        for p in allparts
        if p.tu == "Source/D2Common/Drlg/Activate" and p.symbol.startswith("_gnStats") and p.size == 4
    ]
    if (
        table.addr != 0x96BC30
        or table.size != 0xC98
        or {p.addr for p in counters} != set(range(0x96C8B8, 0x96C8C8, 4))
    ):
        raise ValueError("Review the room counters")
    table.size -= 16
    for item in [table, *counters]:
        item.fixed = True
    (message,) = [p for p in allparts if p.symbol.startswith("?gszFogCrashReportCustomMessage@")]
    if message.addr != MESSAGE or message.size != 4096:
        raise ValueError("Unexpected crash report message buffer")
    # Preserve the first run of globals. The message buffer immediately
    # follows the startup variables, with no linker-private gap between.
    for item in allparts:
        if item.addr and BSS_START <= item.addr <= MESSAGE:
            item.fixed = True
    readonly = [p.addr for p in allparts if p.addr in READ_ONLY]
    if sorted(readonly) != sorted(READ_ONLY):
        raise ValueError("Changed read-only zero-initializers")
    remaining = [
        p
        for p in allparts
        if not p.dest and p.addr not in SLOTS and p.addr not in READ_ONLY and p.symbol not in ANIMATIONS
    ]
    planned = plan(unused_storage(link, remaining, rows), BSS_START, link.out)
    ret = aggregate(files, link, planned)
    save_archive(link, paths)
    return ret


def verify(directory, planned):
    text = (directory / "Game.map").read_text("latin1")
    actual = {
        name: int(va, 16)
        for name, va in re.findall(r"^ 0003:\w+ +(\S+) +(\w+) +(?:storage|report|types)\.obj\s*$", text, re.M)
    }
    verify_storage_owners(directory, text)
    # The linker also lists weak aliases (e.g. the combined data table).
    moved = [k for k, v in planned.items() if actual.get(k) != v]
    if moved:
        raise ValueError(f"LINK moved {len(moved)} data symbols, starting with {moved[:4]}")
    raw = (directory / "Game.exe").read_bytes()
    ro = {name: int(va, 16) for name, va in re.findall(r"^ 0002:\w+ +(\S+) +(\w+) ", text, re.M)}
    for target, (_, size, key) in READ_ONLY.items():
        if ro.get(key) != target or not raw.startswith(bytes(size), target - 0x400000):
            raise ValueError(f"Incorrect location or content for {key}")


def crt_storage(link, files):
    """Keep whole CRT member BSS blocks in member order, including data-only members."""
    folder = next(Path(v).parent for v in link.args if v.endswith("libcmt.lib"))
    members = [
        Path(v.strip('"'))
        for v in (folder / "archive.rsp").read_text().splitlines()
        if v.strip('"').endswith(".obj")
    ]
    order = """crt0dat wincrt0 fpinit printf gs_report tidtable crt0msg mlock invarg
    hooks winsig rand_s inithelp initcrit handler _file stdargv a_env heapinit
    libm_error crtheap _newmode sbheap mbctype setlocal nlsdata2 _sftbuf typname
    a_map tzset eh3valid crtmbox w_loc a_loc ncommode outputformat a_str lconv
    undname w_str txtmode a_cmp w_map""".split()
    parts = {}
    out = []
    for member in members:
        b = coff.Object(member.read_bytes())
        blocks = []
        tu = "libcmt/" + member.stem
        for sec, h in enumerate(b.headers, 1):
            size = b.uint(h + 16)
            if not size or b.data[h : h + 8].rstrip(b"\0") != b".bss":
                continue
            rows = []
            for at, v, s, _, _, aux in b.symbols():
                if s != sec:
                    continue
                if aux:
                    definition = at
                else:
                    rows.append((v, b.name(at), at, None, ""))
            rows.sort()
            if not rows or rows[0][0] or blocks:
                raise ValueError(tu)
            align = 1 << max(0, ((b.uint(h + 36) >> 20) & 15) - 1)
            piece = Part(tu, sec, definition, rows, 0, size, rows[0][1], None, "data", fixed=True)
            parts[member.stem] = piece, align
            blocks.append(piece)
        if blocks:
            files.append((None, tu, b, blocks))
            out.append(link.out / "obj" / (tu + ".obj"))
        else:
            out.append(member)
    if set(order) != parts.keys():
        raise ValueError("Unexpected CRT storage")
    pos = 0x96D670
    for member in order:
        p, al = parts[member]
        p.addr = (pos + al - 1) & -al
        pos = p.addr + p.size
    if pos != 0x96E274:
        raise ValueError(hex(pos))
    return out


def save_archive(link, paths):
    from build import response, run
    import exception_order
    from runtime import c_initializers, initialized_crt

    folder = link.out / "obj/libcmt"
    initialized_crt(paths, folder, link.order)
    exception_order.runtime(link, paths, folder)
    c_initializers(paths, folder)
    lib = folder / "libcmt.lib"
    exe = Path(os.environ["VC8_NATIVE_CL"]).with_name("lib.exe")
    run(
        [exe, response(folder / "archive.rsp", ["/nologo", "/out:" + str(lib), *paths])],
        folder / "archive.log",
    )
    i = next(i for i, v in enumerate(link.args) if v.endswith("libcmt.lib"))
    pdb = Path(link.args[i]).with_suffix(".pdb")
    if pdb.is_file():
        shutil.copyfile(pdb, folder / "libcmt.pdb")
    link.args[i] = str(lib)
    # With the definition of __outputformat in storage.obj the archive
    # member would no longer be selected. It also owns two CRT functions.
    link.args.append("/INCLUDE:__get_output_format")


def crash_storage(link):
    """Split zero-initialized definitions out of the crashy IL inputs.

    Recompile the original declarations as ordinary x86 data and keep
    declarations of the same types in the temporary /GL sources. Two
    function-local statics with constant initialization become file-scope
    data. Never copy a value or code from either image.
    """
    from build import CACHE, run

    out = link.out / "data"
    out.mkdir(exist_ok=True)
    vc = Path(os.environ["VC8_NATIVE_CL"])
    declarations = []
    paths = ["inspectorreport", "BlizzardError", "win/DebugHelp", "win/Module", "win/Exception"]
    for stem in paths:
        tu = "3rdparty/crashy/src/" + stem
        i, f = next((i, f) for i, f in link.objects if f.as_posix().endswith(tu + ".il.obj"))
        path = CACHE / "src" / (tu + ".cpp") if CACHE in f.parents else f.with_suffix("").with_suffix(".cpp")
        text = path.read_bytes().decode("latin1")
        extern = []

        def declare(match):
            declaration = match[1].strip().removeprefix("static ")
            var = declaration.split("=")[0].strip()
            declarations.append(declaration + ";")
            extern.append("extern " + var + ";")
            return ""

        text = re.sub(
            r"^([^;\r\n{}]+?(?:= \{0\})?); D2_(?:STATIC|GLOBAL)_GUARD(?:_BSS)?\([^\r\n]+",
            declare,
            text,
            flags=re.M,
        )
        if not extern:
            raise ValueError(tu)
        at = text.index("\n", text.index('#include "3rdparty/crashy/src/win/WinUtils.h"')) + 1
        text = text[:at] + "\n".join(extern) + "\n" + text[at:]
        cpp = out / (Path(stem).name + ".cpp")
        cpp.write_bytes(text.encode("latin1"))
        obj = cpp.with_suffix(".il.obj")
        opts = (CACHE / "obj" / (tu + ".flags")).read_text().split()
        run([vc, "@" + str(CACHE / "cl.rsp"), *opts, "/Fo" + str(obj), cpp], cpp.with_suffix(".log"), cwd=out)
        link.args[i] = str(obj)
    if len(declarations) != 34:
        raise ValueError("Review crashy zero-initialized declarations")
    cpp = out / "CrashStorage.cpp"
    cpp.write_text(
        '#include "3rdparty/crashy/src/win/WinUtils.h"\n' + "\n".join(declarations) + "\n", encoding="latin1"
    )
    if "/GL" not in opts:
        raise ValueError("Expected crashy IL flags")
    opts = [k for k in opts if k != "/GL"] + ["/GL-"]
    byname = {}
    with (compare.ROOT / "evidence/dataextent.tsv").open(encoding="utf-8-sig") as stream:
        for r in csv.reader(stream, delimiter="\t"):
            if not r or not re.fullmatch("[0-9a-fA-F]{8}", r[0]):
                continue
            va = int(r[0], 16)
            if 0x98A280 <= va < 0x993B20 and r[9] == "data":
                byname[r[3]] = va
    byname.update(gMiniDumpCritSect=0x98A6C4, gDbgHelpCritSect=0x98A6F0, dwDebugThreadId=0x992B0C)
    for i, path in [
        (len(link.args), cpp),
        (
            next(i for i, f in link.objects if f.as_posix().endswith("Source/globals/crashy.il.obj")),
            CACHE / "src/Source/globals/crashy.cpp",
        ),
    ]:
        obj = out / (path.stem + ".obj")
        run(
            [vc, "@" + str(CACHE / "cl.rsp"), *opts, "/Fo" + str(obj), path], obj.with_suffix(".log"), cwd=out
        )
        if i == len(link.args):
            link.args.append(str(obj))
        else:
            link.args[i] = str(obj)
        b = coff.Object(obj.read_bytes())
        tu = "crashy/" + path.stem
        names = {}
        for s, h in enumerate(b.headers, 1):
            if b.data[h : h + 8].rstrip(bytes(1)) == b".bss" and b.uint(h + 16):
                struct.pack_into("<8s", b.data, h, b".bss$G")
                for at, v, j, _, cl, aux in b.symbols():
                    if j != s or aux:
                        continue
                    symbol = b.name(at)
                    bare = symbol[1:].split("@")[0]
                    names[tu, symbol] = byname[bare]
        pieces = list(places(tu, b, {}, names, {}))
        for piece in pieces:
            piece.fixed = True
        yield i, tu, b, pieces
