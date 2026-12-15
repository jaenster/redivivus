"""Order VC8 exception data in the final link using COFF subsection names."""

import re
import struct
from collections import defaultdict
from pathlib import Path

import coff
import compare

MAGIC = struct.pack("<I", 0x19930522)


def blocks(obj):
    """Yield each original .xdata$x, with its section symbol and public labels."""
    sections = {s: h for s, h in enumerate(obj.headers, 1) if obj.data[h : h + 8] == b".xdata$x"}
    if not sections:
        return
    labels = defaultdict(list)
    records = {}
    for at, _, s, _, _, aux in obj.symbols():
        if s not in sections:
            continue
        if aux:
            if obj.name(at) != ".xdata$x":
                raise ValueError("Unexpected exception section definition")
            records[s] = at
        else:
            labels[s].append(obj.name(at))
    for s, h in sections.items():
        start = obj.uint(h + 20)
        yield h, records[s], labels[s][0], bytes(obj.data[start : start + obj.uint(h + 16)])


def order(obj, h, definition, target):
    """Only change the section name. Leave data, COMDAT associations and relocations intact."""
    table = obj.table + obj.count * 18
    off = obj.uint(table)
    if len(obj.data) != table + off or not 0x700A70 <= target < 0x702208:
        raise ValueError(f"Unexpected COFF string table or exception address {target:08x}")
    label = f".xdata${target:08x}".encode("ascii") + b"\0"
    obj.data.extend(label)
    obj.put(table, off + len(label))
    struct.pack_into("<8s", obj.data, h, f"/{off}".encode("ascii"))
    struct.pack_into("<II", obj.data, definition, 0, off)
    # Splitting .xdata$x removes LINK's 8-byte group alignment from the
    # first record. Keep the alignment of the unsplit contribution.
    if target == 0x700A70:
        obj.put(h + 36, (obj.uint(h + 36) & ~0xF00000) | 0x400000)


def game(link):
    raw, pe = compare.reference()
    # A handler ends with the address of its FuncInfo record in EAX
    # followed by a jump. Use that record as the anchor for its section.
    addresses = {}
    for r in compare.evidence("funcmap"):
        sym = r["symbol"]
        start, end = int(r["start"], 16), int(r["end"], 16)
        if not sym.startswith("__ehhandler$") or start >= 0x6CA570:
            continue
        data = pe.get_data(start - 0x400000, end - start)
        (info,) = [
            int.from_bytes(data[i + 1 : i + 5], "little")
            for i in range(len(data) - 5)
            if data[i] == 0xB8
            and data[i + 5] == 0xE9
            and 0x700A70 <= int.from_bytes(data[i + 1 : i + 5], "little") < 0x702208
        ]
        if not raw.startswith(MAGIC, info - 0x400000):
            raise ValueError(sym)
        addresses[sym.replace("__ehhandler$", "__ehfuncinfo$")] = info
    # SEH scope tables are referenced from their own prologues. The
    # three ATL records form a pointer chain starting at 006b1a37.
    spans = {
        "__sehtable$?EnqueueFormattedLogMessage@": (0x700C98, 28),
        "__sehtable$?WardenDecryptModule@": (0x7011A0, 12),
        "__sehtable$?ReadVersionResource@": (0x7011B0, 12),
        "__sehtable$?D2FileGetSignerOrganization@": (0x7011C0, 28),
        "__TI1?AVCAtlException@": (0x7020B4, 16),
        "__CTA1?AVCAtlException@": (0x7020C4, 8),
        "__CT??_R0?AVCAtlException@": (0x7020CC, 28),
    }
    seen = {}
    for i, _, tu in link.units:
        obj = coff.Object(Path(link.args[i]).read_bytes())
        found = False
        for h, definition, sym, blob in blocks(obj):
            if sym in addresses:
                pos = blob.index(MAGIC)
                target = addresses[sym] - pos
            else:
                ((target, size),) = [v for key, v in spans.items() if sym.startswith(key)]
                if len(blob) != size:
                    raise ValueError(sym)
            if seen.setdefault(target, (sym, blob)) != (sym, blob):
                raise ValueError(f"Conflicting exception records: {sym}")
            order(obj, h, definition, target)
            found = True
        if found:
            link.save(i, tu, obj)
    if len(seen) != 60 or len(addresses) != 53:
        raise ValueError("Incomplete game exception records")


def runtime(link, paths, folder):
    """Map scope tables by resolving local labels against the probe text."""
    raw, _ = compare.reference()
    labels = {n: int(v, 16) for n, v in re.findall(r"^ 0001:\w+ +(\S+) +(\w+) ", link.map, re.M)}
    # The two gaps between SEH groups in frame.obj contain the handler
    # for CallUnexpected and type metadata for std::bad_exception.
    frame = {
        "__ehfuncinfo$?CallUnexpected@": (0x7019A4, 88),
        "__TI2?AVbad_exception@": (0x701A64, 16),
        "__CTA2?AVbad_exception@": (0x701A74, 12),
        "__CT??_R0?AVbad_exception@": (0x701A80, 28),
        "__CT??_R0?AVexception@": (0x701A9C, 28),
    }
    seen = set()
    for i, path in enumerate(paths):
        obj = coff.Object(path.read_bytes())
        sections = list(blocks(obj))
        if not sections:
            continue
        functions = {
            s: labels[obj.name(at)]
            for at, v, s, ty, _, aux in obj.symbols()
            if not aux and not v and ty == 32 and s > 0 and obj.name(at) in labels
        }
        for h, definition, sym, blob in sections:
            if sym.startswith("__sehtable$"):
                # Compare resolved bytes in memory only. Send the original
                # relocation-bearing record to LIB and LINK.
                resolved = bytearray(blob)
                for j in range(obj.uint(h + 32) & 65535):
                    p, idx, kind = struct.unpack_from("<IIH", obj.data, obj.uint(h + 24) + 10 * j)
                    at = obj.table + idx * 18
                    val, sec = struct.unpack_from("<Ih", obj.data, at + 8)
                    if kind != 6 or sec not in functions:
                        raise ValueError(f"Unknown scope label in {sym}")
                    addend = struct.unpack_from("<I", blob, p)[0]
                    struct.pack_into("<I", resolved, p, functions[sec] + val + addend)
                match = raw.find(resolved, 0x301408, 0x3020B4)
                if match < 0 or raw.find(resolved, match + 1, 0x3020B4) >= 0:
                    raise ValueError(f"No unique placement for {sym}")
                target = match + 0x400000
            else:
                ((target, size),) = [v for key, v in frame.items() if sym.startswith(key)]
                if path.stem != "frame" or len(blob) != size:
                    raise ValueError(sym)
            order(obj, h, definition, target)
            seen.add(target)
        paths[i] = folder / path.name
        obj.write(paths[i])
    if len(seen) != 99:
        raise ValueError("Incomplete runtime scope tables")


def verify(directory, original, linked):
    """Check every ordered record and the following import directory independently."""
    rows = re.findall(
        r"^ 0002:(\w+) +\w+H \.xdata\$(00\w+)",
        (directory / "Game.map").read_text("latin1"),
        re.M,
    )
    base = linked.OPTIONAL_HEADER.ImageBase + linked.sections[1].VirtualAddress
    if len(rows) != 159 or any(base + int(pos, 16) != int(target, 16) for pos, target in rows):
        raise ValueError("LINK moved an ordered exception table")
    if (
        original.OPTIONAL_HEADER.DATA_DIRECTORY[1].VirtualAddress
        != linked.OPTIONAL_HEADER.DATA_DIRECTORY[1].VirtualAddress
    ):
        raise ValueError("Import directory moved after ordering exception records")
    # Include the first six handlers and the compiler-generated LTCG tail.
    start, end = 0x300A70, 0x30244C
    if original.get_data(start, end - start) != linked.get_data(start, end - start):
        raise ValueError("Exception records differ in the verified range")
