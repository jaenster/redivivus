"""Check a Win32 PKWARE library against 1.14d without the compiler or a linker.

Use the members' original symbol names, section order and data definitions.
Reconstruct addresses only in memory for this test. No bytes are written
to the library, game, project sources or linker inputs.
"""

import argparse
import csv
import hashlib
import struct
import sys
from datetime import datetime, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import coff
from verify import GOLD, ROOT, file_position, image_sections

DATA = {"explode.obj": 0x74B618, "implode.obj": 0x74BAB0}
# Complete initialized contributions, including the notice in each member,
# followed by the sizes and relocation counts of the eight functions.
EXTENTS = {"explode.obj": (1170, 1676, 24, 9), "implode.obj": (1137, 2721, 22, 11)}


def read_rows(name):
    with (ROOT / "evidence" / name).open(encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def inspect(path, original):
    raw = original.read_bytes()
    if hashlib.sha256(raw).hexdigest() != GOLD:
        raise ValueError("Wrong 1.14d reference")
    opt, sections = image_sections(raw)
    image_base = struct.unpack_from("<I", raw, opt + 28)[0]

    def require_data(va, content):
        off = file_position(sections, va - image_base, len(content))
        if raw[off : off + len(content)] != content:
            raise ValueError(f"Member mismatch at {va:08x}")

    rows = read_rows("prebuilt.tsv")
    ends = {int(r["start"], 16): int(r["end"], 16) for r in read_rows("audit.tsv")}
    result = {}
    for member, payload in coff.archive(path):
        if member not in DATA:
            continue
        if member in result:
            raise ValueError(f"Duplicate {member}")
        obj = coff.Object(payload)
        stamp = datetime.fromtimestamp(obj.uint(4), timezone.utc)
        addresses = {r["symbol"]: int(r["start"], 16) for r in rows if r["object"] == member}
        if len(addresses) != 8 or len(obj.text) != 8:
            raise ValueError(f"Unexpected number of sections in {member}")
        data_sections = [
            i for i, h in enumerate(obj.headers, 1) if payload[h : h + 8].rstrip(b"\0") == b".data"
        ]
        if len(data_sections) != 1:
            raise ValueError("Expected a single initialized data section")
        data_section = data_sections[0]
        dh = obj.headers[data_section - 1]
        start, span = obj.uint(dh + 20), obj.uint(dh + 16)
        if (
            not start
            or span != EXTENTS[member][0]
            or start + span > len(payload)
            or obj.uint(dh + 32) & 65535
        ):
            raise ValueError("Unexpected PKWARE data format")
        require_data(DATA[member], payload[start : start + span])
        nbytes = calls = pointers = 0
        checked = set()
        functions = set()
        for at, value, sec, kind, _, aux in obj.symbols():
            if aux or kind != 32 or sec not in obj.text:
                continue
            name = obj.name(at)
            if name not in addresses or value or sec in checked or name in functions:
                raise ValueError(f"Unexpected definition in {member}: {name}")
            va = addresses[name]
            checked.add(sec)
            functions.add(name)
            h = obj.text[sec]
            size, pos = obj.uint(h + 16), obj.uint(h + 20)
            if size != ends[va] - va or not pos or pos + size > len(payload):
                raise ValueError(f"Wrong extent at {va:08x}")
            nbytes += size
            code = bytearray(payload[pos : pos + size])
            last = 0
            for j in range(obj.uint(h + 32) & 65535):
                off, index, how = struct.unpack_from("<IIH", payload, obj.uint(h + 24) + j * 10)
                if off < last or off + 4 > size or index >= obj.count:
                    raise ValueError(f"Bad relocation in {name}")
                last = off + 4
                sym = obj.table + index * 18
                addend = struct.unpack_from("<I", code, off)[0]
                offset, target = struct.unpack_from("<Ih", payload, sym + 8)
                if how == 20 and target in obj.text and not offset:
                    # REL32 is relative to the end of the call.
                    other = obj.name(sym)
                    if other not in addresses:
                        raise ValueError(f"Unexpected call from {name} to {other}")
                    dest = addresses[other]
                    operand = dest - (va + last) + addend
                    calls += 1
                elif how == 6 and target == data_section and offset + addend < span:
                    operand = DATA[member] + offset + addend
                    pointers += 1
                else:
                    raise ValueError(f"Unexpected relocation at {va + off:08x}")
                struct.pack_into("<I", code, off, operand & 0xFFFFFFFF)
            require_data(va, code)
        if functions != addresses.keys() or checked != obj.text.keys():
            raise ValueError(f"Missing code in {member}")
        if (span, nbytes, calls, pointers) != EXTENTS[member]:
            raise ValueError(f"Changed contributions or fixup counts in {member}")
        result[member] = dict(
            sha256=hashlib.sha256(payload).hexdigest(),
            timestamp=stamp.isoformat(),
            functions=len(checked),
            code=nbytes,
            data=span,
            calls=calls,
            pointers=pointers,
        )
    if result.keys() != DATA.keys():
        raise ValueError("Expected cdecl explode.obj and implode.obj")
    return dict(sha256=hashlib.sha256(path.read_bytes()).hexdigest(), members=result)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path)
    parser.add_argument("--original", type=Path, default=ROOT / "reference/Game.exe")
    opts = parser.parse_args()
    report = inspect(opts.library, opts.original)
    print("Archive SHA-256", report["sha256"])
    for key, row in report["members"].items():
        print(
            f"{key} {row['timestamp']}  {row['functions']} functions  {row['code']:,} code and {row['data']:,} data bytes identical  {row['calls']} calls  {row['pointers']} addresses"
        )
