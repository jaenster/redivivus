"""Extract compiler data for types whose names or vtables live separately in the sources."""

import csv
import os
import re
import struct
from pathlib import Path

import coff
import compare
import initialized
from tables import adjacent
import zerofill
from build import find_lib, run

# Source vtables have no RTTI locator. Match their owner names to the
# single-inheritance graph and to the nine addresses from dataextent.
WIDGETS = {
    "UIWidget": 0x6DA6C0,
    "ButtonImplementation": 0x6DA6F4,
    "ButtonWrapper": 0x6DA72C,
    "EditBoxImplementation": 0x6DA77C,
    "EditBoxWrapper": 0x6DA7CC,
    "SpinnerImplementation": 0x6DA83C,
    "SpinnerWrapper": 0x6DA874,
    "ListBoxWrapper": 0x6DAAA4,
    "ListBoxImplementation": 0x6DAAEC,
}


def type_order(original, probe, text):
    """Map RTTI records by following VC8's class hierarchy in each image.

    A locator points to a type and its class hierarchy. The hierarchy points
    to an array of base descriptors. A descriptor shared by two classes must
    always resolve to the same symbol. Only the names enter the order file.
    """
    labels = {int(v, 16): n for n, v in re.findall(r"^ 0002:\w+ +(\?\?_R[1-4]\S+) +(\w+) ", text, re.M)}

    def ptr(image, va):
        return image.get_dword_at_rva(va - 0x400000)

    def typename(image, va):
        return image.get_string_at_rva(ptr(image, va + 12) + 8 - 0x400000)

    namespaces = {
        b".?AULibrary@@": b".?AULibrary@NWardenClient@@",
        b".?AVReport@crashy@_3rdparty@Fog@@": b".?AVReport@crashy@@",
    }
    classes = {}
    for va, name in labels.items():
        if name.startswith("??_R4"):
            key = typename(probe, va)
            classes[namespaces.get(key, key)] = va
    order = {}
    for pos in sorted(compare.relocations(original)):
        va = pos + 0x400000 - 12
        if not 0x6FFFC0 <= va < 0x700A5C or not 0x705000 <= ptr(original, va + 12) < 0x74D000:
            continue
        if not 0x6FFFC0 <= ptr(original, va + 16) < 0x700A5C:
            continue
        src = classes[typename(original, va)]
        r3, r3src = ptr(original, va + 16), ptr(probe, src + 16)
        r2, r2src = ptr(original, r3 + 12), ptr(probe, r3src + 12)
        count = ptr(original, r3 + 8)
        if not 0 < count == ptr(probe, r3src + 8) <= 4:
            raise ValueError(f"Unexpected class hierarchy at {va:08x}")
        order[va] = labels[src]
        order[r3] = labels[r3src]
        order[r2] = labels[r2src]
        for j in range(count):
            base = ptr(original, r2 + 4 * j)
            key = labels[ptr(probe, r2src + 4 * j)]
            if order.setdefault(base, key) != key:
                raise ValueError(f"Inconsistent base for {key}")
    if len(order) != 144 or set(order.values()) != set(labels.values()):
        raise ValueError("Incomplete RTTI order")
    return [name for _, name in sorted(order.items())]


def pack(records):
    """Make a data-only COFF object. Keep external names and DIR32 references."""
    definitions = {name: 3 * i + 2 for i, (name, _, _, _) in enumerate(records)}
    if len(definitions) != len(records):
        raise ValueError("Duplicate COFF names")
    externals = sorted({key for _, _, _, refs in records for _, key in refs} - definitions.keys())
    slots = {**definitions, **{key: 3 * len(records) + i for i, key in enumerate(externals)}}
    strings = bytearray()

    def symbol(key, section):
        offset = 4 + len(strings)
        strings.extend(key.encode("ascii") + b"\0")
        return struct.pack("<IIIhHBB", 0, offset, 0, section, 0, 2, 0)

    headers = bytearray()
    symbols = bytearray()
    data = bytearray()
    prefix = 20 + 40 * len(records)
    for i, (name, section, blob, refs) in enumerate(records, 1):
        if section not in (b".data", b".rdata", b".rdata$r"):
            raise ValueError(section)
        flags = 0xC0301040 if section == b".data" else 0x40301040
        at = prefix + len(data)
        data += blob
        headers += struct.pack(
            "<8sIIIIIIHHI",
            section,
            0,
            0,
            len(blob),
            at,
            at + len(blob) if refs else 0,
            0,
            len(refs),
            0,
            flags,
        )
        for pos, target in refs:
            if not 0 <= pos <= len(blob) - 4:
                raise ValueError(name)
            data += struct.pack("<IIH", pos, slots[target], 6)
        symbols += struct.pack("<8sIhHBBIHHIhB3x", section, 0, i, 0, 3, 1, len(blob), len(refs), 0, 0, 0, 2)
        symbols += symbol(name, i)
    for key in externals:
        symbols += symbol(key, 0)
    header = struct.pack("<HHIIIHH", 0x14C, len(records), 0, prefix + len(data), len(symbols) // 18, 0, 0)
    return coff.Object(header + headers + data + symbols + struct.pack("<I", 4 + len(strings)) + strings)


def source_tables(files, parts):
    """Use the order of the source declarations and the existing table initializers."""

    from build import CACHE

    by_name = {row["name"]: row["symbol"] for row in compare.evidence("funcmap")}
    header = (CACHE / "src/Source/D2Game/Game/Server.h").read_text("latin1")
    names = re.findall(r"__(?:stdcall|fastcall)\s+(\w+)\(", header)
    start = names.index("CloseGameCallback")
    group = names[start : names.index("Unknown15") + 1]
    server = [by_name["D2Game::GAME::Server::" + n] for n in group]
    if len(server) != 25:
        raise ValueError(group)

    def array(prefix):
        (part,) = [p for p in parts if p.sym.startswith(prefix)]
        b = files[part.obj][1]
        h = b.headers[part.s - 1]
        result = {}
        for j in range(b.uint(h + 32) & 65535):
            pos, idx, kind = struct.unpack_from("<IIH", b.data, b.uint(h + 24) + 10 * j)
            if part.pos <= pos < part.pos + part.length:
                if kind != 6:
                    raise ValueError(prefix)
                result[pos - part.pos] = b.name(b.table + 18 * idx)
        return result

    ui = array("_g_UIFlagInitGameDataPanel1")
    player = array("?gaPlayerModeMoveFuncs@")
    monster = array("?aUmodInitTable@")
    messages = [
        next(p.sym for p in parts if p.target == va and p.sym.startswith("??_C@"))
        for va in (0x6DEBE8, 0x6DEBCC)
    ]
    # Mode 0 has no entry here. The second field in each subsequent
    # player mode pair is the entity variant.
    return [
        ("_faultMessages", 0x6DEC58, messages),
        ("_wheelHandler", 0x70F380, [ui[8]]),
        ("_serverCallbacks", 0x731018, server),
        ("_entityModes", 0x732C60, [None] + [player.get(i * 8 + 4) for i in range(1, 20)]),
        ("_initialModifiers", 0x73BF5C, [monster.get(i * 4) for i in range(3)]),
    ]


def inventory_codes(parts):
    """Test the expanded inventory token list against the older 283-row table.

    Use the first field of each compiled D2CompCharacterCompositeItemStrc.
    The three extra ranges are inferred from the ordering in the reference.
    The leading count includes the null entry at index zero.
    """
    (source,) = [p for p in parts if p.sym == "_gaCompDefaultCompositeItems"]
    if source.length < 283 * 12 or any(source.blob[283 * 12 :]):
        raise ValueError("Unexpected composite item table")
    codes = [source.blob[i : i + 4] for i in range(0, 283 * 12, 12)]
    if codes[0] != bytes(4) or codes[1:4] != [b"lit ", b"med ", b"hvy "]:
        raise ValueError("Unknown composite item prefix")
    classes = [f"{prefix}{n} " for prefix in ("ob", "ne", "dr") for n in range(1, 6)]
    extra = "ktr axf clw skr 9ar 9xf 9lw 9qr".split()
    codes[43:43] = [x.encode("ascii") for x in classes]
    codes[250:250] = [(x + " ").encode("ascii") for x in extra]
    codes.extend(f"ci{n} ".encode("ascii") for n in range(4))
    return struct.pack("<I", len(codes)) + b"".join(codes)


def table_records(b, files, parts, pe, fixups, prior_data=None):
    """Check all table targets before giving their symbolic relocations to LINK."""
    import collections

    mapping = {r["symbol"]: int(r["start"], 16) for r in compare.evidence("funcmap")}
    mapping.update({p.sym: p.target for p in parts if p.target})
    addresses = {
        "_nSequences": 0x727744,
        "_sequenceA": 0x727748,
        "_sequenceB": 0x7277A0,
        "_sequences": 0x7277E4,
        "_codes": 0x7415F4,
        "_seq13": 0x746708,
        "_seq14": 0x746758,
        "_seq18": 0x7467B0,
        "_cursorOffsets": 0x7120D8,
        "_cursorOffsetCount": 0x7121D8,
        "_serviceDisplayName": 0x7065E8,
        "_lightmapRegistration": 0x712B90,
        "_renderRegistrationTable": 0x712CD0,
        "_renderRegistrationBlock": 0x712D50,
        "_moduleProducts": 0x6D8788,
    }
    mapping.update(addresses)
    tables = []
    for p in initialized.pieces(0, "types", b, {}, collections.defaultdict(list), {}):
        if p.sym not in addresses:
            continue
        h = b.headers[p.s - 1]
        refs = []
        for j in range(b.uint(h + 32) & 65535):
            pos, idx, kind = struct.unpack_from("<IIH", b.data, b.uint(h + 24) + 10 * j)
            if p.pos <= pos < p.pos + p.length:
                if kind != 6:
                    raise ValueError(p.sym)
                refs.append((pos - p.pos, b.name(b.table + 18 * idx)))
        length = {
            "_codes": 87 * 4,
            "_sequenceA": 21 * 4,
            "_sequences": 2 * 4,
            "_seq13": 13 * 6,
            "_seq14": 14 * 6,
            "_seq18": 18 * 6,
            "_cursorOffsets": 32 * 8,
            "_cursorOffsetCount": 4,
            "_serviceDisplayName": 17,
            "_moduleProducts": 4 + 8 * 0xB0,
        }.get(p.sym, p.length)
        if length > p.length or any(p.blob[length:]):
            raise ValueError(p.sym)
        if p.sym == "_moduleProducts" and (p.section != ".rdata" or refs):
            raise ValueError("Unexpected product table contribution")
        tables.append((p.sym, p.section.encode("ascii"), p.blob[:length], refs))
    if len(tables) != len(addresses):
        raise ValueError("Missing layout probe data")
    addresses["_inventoryCodes"] = 0x7447CC
    tables.append(("_inventoryCodes", b".data", inventory_codes(parts), []))
    # The size passed by the caller and the corresponding data pointer
    # also appear as an aligned pair in the read-only area. CL supplies
    # the 185-byte prefix. The optional resource ends before the padding.
    (item,) = [(i, p) for i, p in enumerate(parts) if p.sym.startswith("?gaWardenModuleLoadData@")]
    idx, part = item
    if part.target != 0x6D74B0 or part.extent != 185:
        raise ValueError("Check the extent of the embedded data")
    name = initialized.order_key(part, idx)
    mapping[name] = part.target
    if prior_data is not None:
        import release_data

        tail = release_data.remainder(prior_data, part.blob)
        addresses["_priorReleaseData"] = part.target + len(part.blob)
        tables.append(("_priorReleaseData", b".rdata", tail, []))
    addresses["_embeddedSizeAndAddress"] = 0x6D8D0C
    tables.append(("_embeddedSizeAndAddress", b".rdata", struct.pack("<II", 0x12B2, 0), [(4, name)]))
    for key, target, values in source_tables(files, parts):
        addresses[key] = target
        refs = [(i * 4, name) for i, name in enumerate(values) if name]
        tables.append((key, b".data" if target >= 0x705000 else b".rdata", bytes(4 * len(values)), refs))
    for key, target, blob in adjacent(parts):
        if key in addresses or target in addresses.values():
            raise ValueError(f"Duplicate array: {key}")
        addresses[key] = target
        tables.append((key, b".data" if target >= 0x705000 else b".rdata", blob, []))
    for key, _, blob, refs in tables:
        check = bytearray(blob)
        rva = addresses[key] - 0x400000
        for pos, name in refs:
            if rva + pos not in fixups:
                raise ValueError((key, name))
            addend = struct.unpack_from("<I", blob, pos)[0]
            struct.pack_into("<I", check, pos, mapping[name] + addend)
        if pe.get_data(rva, len(blob)) != check:
            raise ValueError(f"Check {key}, {len(blob)} bytes")
    # Keep the existing DWORD at the head of Jab's 18-frame sequence.
    # Its users in globals/D2Common.cpp still refer to that same symbol.
    prefix = next(p for p in parts if p.sym == "_DWORD_007467b0")
    for i, (key, section, blob, refs) in enumerate(tables):
        if key != "_seq18":
            continue
        if prefix.target != addresses[key] or prefix.blob[:4] != blob[:4] or any(prefix.blob[4:]) or refs:
            raise ValueError("Changed sequence prefix")
        prefix.size = 4
        addresses[key] += 4
        tables[i] = key, section, blob[4:], []
    return tables, addresses


def sdk_guids(link, files, parts, pe):
    """Keep the GUID COMDATs in their actual SDK objects.

    The installed x86 SDK has the required 84 public definitions in
    three members. Link those sections under their original names.
    Omit the other definitions and the SDK-specific debug records,
    leaving the compiler's object metadata and GUIDs intact.
    """
    with Path(__file__).with_name("sdk-guids.tsv").open(encoding="ascii") as f:
        targets = {
            (row["library"], row["symbol"]): int(row["target"], 16)
            for row in csv.DictReader(f, delimiter="\t")
        }
    used = {p.target for p in parts if p.target}
    if len(set(targets.values())) != 84 or len(targets) != 84 or used.intersection(targets.values()):
        raise ValueError("Incomplete or overlapping SDK GUID layout")
    for library in ("dxguid.lib", "uuid.lib"):
        for member, raw in coff.archive(find_lib(library)):
            if raw[:2] != b"L\x01":
                continue
            obj = coff.Object(raw)
            kept = set()
            tu = "guids/" + Path(member).stem
            i = len(link.args)
            for at, value, section, _, storage, aux in obj.symbols():
                if section <= 0 or storage != 2 or aux:
                    continue
                name = obj.name(at)
                target = targets.pop((library, name), None)
                if target is None:
                    continue
                h = obj.headers[section - 1]
                start = obj.uint(h + 20)
                if (
                    value
                    or not start
                    or obj.uint(h + 16) != 16
                    or obj.uint(h + 32)
                    or not obj.uint(h + 36) & coff.COMDAT
                ):
                    raise ValueError(f"Expected a standalone GUID for {name}")
                blob = bytes(obj.data[start : start + 16])
                if pe.get_data(target - 0x400000, 16) != blob:
                    raise ValueError(f"SDK value differs at {target:08x} for {name}")
                kept.add(section)
                parts.append(
                    initialized.Part(
                        i, tu, section, name, at, 0, 16, ".rdata", True, 2, blob, target, 16, name
                    )
                )
            if not kept:
                continue
            for s, h in enumerate(obj.headers, 1):
                if s in kept:
                    continue
                if obj.data[h : h + 6] == b".rdata":
                    obj.discard(s)
                elif obj.data[h : h + 8].rstrip(b"\0") in (b".debug$S", b".debug$T", b".chks64", b".drectve"):
                    obj.data[h : h + 8] = b".skipdbg"
                    obj.put(h + 36, 0x40000840)
                else:
                    raise ValueError(f"Unexpected section in {member}")
            link.args.append(str(link.out / "obj" / (tu + ".obj")))
            files[i] = (tu, obj)
    if targets:
        raise ValueError(f"Missing x86 SDK symbols: {sorted(targets)}")


def add(link, files, parts, prior_data=None):
    """Compile type metadata in isolation, keeping no code or export directives."""
    work = link.out / "rtti"
    work.mkdir(exist_ok=True)
    obj = work / "records.obj"
    src = Path(__file__).with_name("types.cpp")
    run(
        [os.environ["VC8_NATIVE_CL"], "/nologo", "/c", "/O2", "/GR", "/Gy", "/MT", "/Fo" + str(obj), src],
        work / "compile.log",
        cwd=work,
    )
    b = coff.Object(obj.read_bytes())
    raw, pe = compare.reference()
    fixups = compare.relocations(pe)
    existing = {p.target: p for p in parts if p.target}
    records = []
    addresses = {}
    for at, value, s, ty, cls, aux in b.symbols():
        if s <= 0 or aux:
            continue
        key = b.name(at)
        if not key.startswith(("??_R", "??_7")):
            continue
        h = b.headers[s - 1]
        sec = bytes(b.data[h : h + 8]).rstrip(bytes(1))
        pos = b.uint(h + 20)
        blob = bytes(b.data[pos : pos + b.uint(h + 16)])
        refs = []
        for j in range(b.uint(h + 32) & 65535):
            v, k, t = struct.unpack_from("<IIH", b.data, b.uint(h + 24) + 10 * j)
            if t != 6:
                raise ValueError(key)
            refs.append((v, b.name(b.table + k * 18)))
        if key.startswith("??_7"):
            name = key[4:-5]
            target = WIDGETS[name] - 4
            if value != 4 or refs[0] != (0, "??_R4" + name + "@@6B@") or target + 4 not in existing:
                raise ValueError(key)
            key = "_rtti_" + name
            addresses[key] = target
            blob = blob[:4]
            refs = refs[:1]
        elif key.startswith("??_R0"):
            # Treat pre-existing decorated name arrays as the trailing
            # field. Their symbols and all existing references stay valid.
            if refs != [(0, "??_7type_info@@6B@")]:
                raise ValueError(key)
            name = blob[8:]
            sites = [
                v
                for v in fixups
                if 0x305000 <= v < 0x34C6C8
                and raw.startswith(name, v + 8)
                and pe.get_dword_at_rva(v) == 0x6F28F8
            ]
            if len(sites) != 1:
                raise ValueError(key)
            target = 0x400000 + sites[0]
            addresses[key] = target
            if target + 8 in existing:
                if not existing[target + 8].blob.startswith(name):
                    raise ValueError(key)
                blob = blob[:8]
        records.append((key, sec, blob, refs))
    if len(records) != 82 or len(addresses) != 46:
        raise ValueError("Unexpected RTTI output")
    tables, locations = table_records(b, files, parts, pe, fixups, prior_data)
    records.extend(tables)
    addresses.update(locations)
    sdk_guids(link, files, parts, pe)
    # Include only zero-initializers from the checked BSS groups. The
    # final link validates their COFF spans and all seven map positions.
    for target, (_, size, name) in zerofill.READ_ONLY.items():
        if pe.get_data(target - 0x400000, size) != bytes(size):
            raise ValueError(f"Expected read-only zeros for {name}")
        if target in existing:
            if existing[target].name != name:
                raise ValueError(f"Unexpected alias for {name}")
            continue
        records.append((name, b".rdata", bytes(size), []))
        addresses[name] = target
    # These scalar records follow the DirectDraw GUIDs or sit between the
    # LTCG strings. They correspond to two size constants, IPv4 loopback,
    # the crash report thread name, and IMAGE_FILE_MACHINE_I386.
    import socket

    records.extend(
        [
            ("_crashLengths", b".rdata", struct.pack("<II", 16, 1024), []),
            ("_crashLoopback", b".rdata", socket.inet_aton("127.0.0.1"), []),
            ("_crashMiniDump", b".rdata", b"MiniDump\0".ljust(12, b"\0"), []),
            ("_crashMachine", b".rdata", struct.pack("<I", 0x14C), []),
        ]
    )
    b = pack(records)
    i = len(link.args)
    link.args.append(str(work / "types.obj"))
    files[i] = ("types", b)
    for at, _, s, _, _, aux in b.symbols():
        if s <= 0 or aux or b.name(at) not in addresses:
            continue
        name = b.name(at)
        h = b.headers[s - 1]
        start = b.uint(h + 20)
        blob = bytes(b.data[start : start + b.uint(h + 16)])
        sec = bytes(b.data[h : h + 8]).rstrip(bytes(1)).decode()
        parts.append(
            initialized.Part(
                i, "types", s, name, at, 0, len(blob), sec, True, 2, blob, addresses[name], len(blob), name
            )
        )
