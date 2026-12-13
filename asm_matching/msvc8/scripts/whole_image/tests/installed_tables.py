"""Exercise the codec and selection branch on a local 1.14d patch archive.

Only the four specified unencrypted table members are read. No table data
is persisted. These positions are specific to the archive identified below.
"""

import csv
import hashlib
import struct
from collections import Counter


PATCH = "531bad76d520eea8cb0601bea5a40e1ec52f51fe7b94a6892dc483d18170c607"

# data/global/excel members, using the archive index format in zig/src/mpq.zig.
# (file offset, stored size including sector table, expanded size)
MEMBERS = {
    "monstats.bin": (3975532, 64349, 311220),
    "monstats2.bin": (4132421, 12744, 187576),
    "monstats.txt": (4039881, 92540, 432634),
    "monstats2.txt": (4145165, 15139, 138542),
}


def tables(path, original, linked):
    archive = path.read_bytes()
    if hashlib.sha256(archive).hexdigest() != PATCH:
        raise ValueError(f"The optional patch table check requires patch_d2.mpq with SHA-256 {PATCH}")
    from emulate_pkware import Codec, WORK

    ref = Codec(original)
    test = Codec(linked)
    counts = Counter()

    def compare(encode, buf):
        left = ref.call(encode, buf)
        right = test.call(encode, buf)
        status, data, consumed, calls = left
        if left != right or status or consumed != len(buf):
            raise ValueError("Library result, consumption or callback mismatch in patch sector")
        if ref.extent != test.extent or ref.m.mem_read(WORK, ref.extent) != test.m.mem_read(
            WORK, test.extent
        ):
            raise ValueError("Different final work buffer for a patch sector")
        counts.update(callbacks=len(calls), work_bytes=ref.extent)
        return data

    def expand(start, stored, size):
        block = archive[start : start + stored]
        sectors = (size + 4095) // 4096
        pos = struct.unpack_from(f"<{sectors + 1}I", block)
        if pos[0] != 4 * len(pos) or pos[-1] != len(block):
            raise ValueError("Unexpected patch table extent")
        data = bytearray()
        for lo, hi in zip(pos, pos[1:]):
            chunk = block[lo:hi]
            if chunk[:2] != b"\x00\x06":
                raise ValueError("Expected a binary-mode sector with a 4 KiB dictionary")
            raw = compare(False, chunk)
            if len(raw) != min(size - len(data), 4096) or compare(True, raw) != chunk:
                raise ValueError("The recompressed sector differs from patch_d2.mpq")
            counts.update(sectors=1, compressed=len(chunk), expanded=len(raw))
            data.extend(raw)
        return bytes(data)

    members = {name: expand(*spec) for name, spec in MEMBERS.items()}
    return members, dict(patch_sha256=PATCH, **counts)


def records(members):
    """Join MonStats with MonStats2, and compare the four flags to the text files."""

    def rows(name, size):
        sheet = members[name + ".txt"].decode("latin1").splitlines()
        text = [
            row for row in csv.DictReader(sheet, delimiter="\t") if row["Id"].lower() not in ("", "expansion")
        ]
        data = members[name + ".bin"]
        count = struct.unpack_from("<I", data)[0]
        if len(data) != 4 + count * size or count != len(text):
            raise ValueError(f"Inconsistent row counts in {name}")
        return [(data[p : p + size], row) for p, row in zip(range(4, len(data), size), text, strict=True)]

    # MonStatsGetMonStats2 uses the signed MonStatsEx index at offset 0x18.
    extended = rows("monstats2", 0x134)
    for stats, row in rows("monstats", 0x1A8):
        index = struct.unpack_from("<h", stats, 0x18)[0]
        if not 0 <= index < len(extended):
            raise ValueError("Invalid MonStatsEx index")
        flags, other = extended[index]
        actual = (stats[0xD] & 1, stats[0x4C], (flags[5] >> 1) & 1, (flags[6] >> 1) & 1)
        expected = tuple(int(s or 0) for s in (row["npc"], row["Align"], other["isAtt"], other["inert"]))
        if actual != expected or row["MonStatsEx"].lower() != other["Id"].lower():
            raise ValueError("Text and binary monster fields disagree")
        npc, align, attackable, inert = expected
        selected = not npc and align != 1 and attackable
        yield stats, flags, bool(selected), bool(selected and not inert), row["enabled"] == "1"
