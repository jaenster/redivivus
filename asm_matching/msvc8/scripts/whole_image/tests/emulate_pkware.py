"""Compare only the original and rebuilt PKWARE routines in isolated x86 emulators.
Neither Game.exe is launched. Both sides use synthetic streams and Python callbacks.
"""

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

import unicorn as uc
from unicorn import x86_const as x86

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify import GOLD, ROOT, image_sections, text_section

# The x86 image uses identical RVAs and raw file offsets in .text and .data.
# No PE loader, game entry point, import table, or system calls are needed.
CODE = 0x6B01B0
CODE_END = 0x6B1344
TABLES = 0x74B618
TABLE_END = 0x74BE60
IMAGE = 0x400000
CMP_BYTES = 0x8DD8
WORK = 0x1000000
STK = 0x1100000
PARAMS = 0x1200000
READ = 0x1300000
WRITE = READ + 0x10
DONE = READ + 0x20
IMPLODE = 0x6B0870
EXPLODE = 0x6B01B0
SP = STK + 0xF000
CALLEE_SAVE = [x86.UC_X86_REG_EBX, x86.UC_X86_REG_ESI, x86.UC_X86_REG_EDI, x86.UC_X86_REG_EBP]
SENTINELS = [0x120DFF66, 0x859CAB20, 0x11223344, 0xFF01021A]


class Codec:
    def __init__(self, data):
        m = self.m = uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_32)
        m.mem_map(CODE & ~0xFFF, 0x2000, uc.UC_PROT_READ | uc.UC_PROT_EXEC)
        m.mem_write(CODE, data[CODE - IMAGE : CODE_END - IMAGE])
        m.mem_map(TABLES & ~0xFFF, 0x1000, uc.UC_PROT_READ)
        m.mem_write(TABLES, data[TABLES - IMAGE : TABLE_END - IMAGE])
        for base, n in [(WORK, 0x9000), (STK, 0x10000), (PARAMS, 0x1000)]:
            m.mem_map(base, n, uc.UC_PROT_READ | uc.UC_PROT_WRITE)
        # These addresses trap to Python. No guest code implements I/O.
        m.mem_map(READ, 0x1000, uc.UC_PROT_READ | uc.UC_PROT_EXEC)
        m.hook_add(uc.UC_HOOK_CODE, self.callback, begin=READ, end=WRITE)

    def callback(self, m, pc, size, unused):
        sp = m.reg_read(x86.UC_X86_REG_ESP)
        addr, p, n, state = struct.unpack("<4I", m.mem_read(sp, 16))
        size = struct.unpack("<I", m.mem_read(n, 4))[0]
        if state != PARAMS or pc not in (READ, WRITE) or not CODE <= addr < CODE_END:
            raise ValueError("Unexpected callback site or parameter")
        if not (WORK <= p <= p + size <= WORK + self.extent) or len(self.calls) > 5000:
            raise ValueError(f"Unexpected buffer {p - WORK:#x} ({size})")
        if pc == READ:
            src = self.input[self.index : self.index + min(size, self.chunk)]
            if src:
                m.mem_write(p, src)
            self.index += len(src)
            ret = len(src)
            self.calls.append(("R", size, ret))
        else:
            self.output.extend(m.mem_read(p, size))
            self.calls.append(("W", size))
            ret = 0
        m.reg_write(x86.UC_X86_REG_EAX, ret)
        m.reg_write(x86.UC_X86_REG_ESP, sp + 4)
        m.reg_write(x86.UC_X86_REG_EIP, addr)

    def invoke(self, entry, *arguments):
        m = self.m
        args = (DONE, *arguments)
        m.mem_write(SP, struct.pack("<%dI" % len(args), *args))
        m.reg_write(x86.UC_X86_REG_ESP, SP)
        for reg, value in zip(CALLEE_SAVE, SENTINELS):
            m.reg_write(reg, value)
        for reg in (x86.UC_X86_REG_EAX, x86.UC_X86_REG_ECX, x86.UC_X86_REG_EDX):
            m.reg_write(reg, 0xA5A5A5A5)
        m.reg_write(x86.UC_X86_REG_EFLAGS, 2)
        m.emu_start(entry, DONE, timeout=5000000)
        if m.reg_read(x86.UC_X86_REG_EIP) != DONE or m.reg_read(x86.UC_X86_REG_ESP) != SP + 4:
            raise ValueError("Unexpected return or timeout")
        if [m.reg_read(r) for r in CALLEE_SAVE] != SENTINELS:
            raise ValueError("Callee-saved registers changed")
        return m.reg_read(x86.UC_X86_REG_EAX)

    def call(self, encode, buf, mode=0, window=4096, chunk=4096):
        m = self.m
        self.chunk = chunk
        self.input = buf
        self.index = 0
        self.output = bytearray()
        self.calls = []
        self.extent = CMP_BYTES if encode else 0x3134  # TCmpStruct or TDcmpStruct
        m.mem_write(WORK, bytes(self.extent) + bytes([0xAB]) * 16)
        m.mem_write(PARAMS + 8, struct.pack("<II", mode, window))
        args = [READ, WRITE, WORK, PARAMS]
        if encode:
            args.extend((PARAMS + 8, PARAMS + 12))
        status = self.invoke(IMPLODE if encode else EXPLODE, *args)
        if m.mem_read(WORK + self.extent, 16) != bytes([0xAB]) * 16:
            raise ValueError("Write outside work buffer")
        return status, bytes(self.output), self.index, self.calls


# TCmpStruct fields. A search gets a sorted dictionary and a 516-byte lookahead.
WBUF = WORK + 0x27CC
FIND_REP = 0x6B0D90
SORT_BUFFER = 0x6B1290
MAX_LEN = 516


def dictionary_cases():
    # Records are given as (distance to the text being encoded, length).
    # Two hash-colliding characters test the first-byte rejection.
    word = (b"ABCABCABD" * 58)[:MAX_LEN]
    for size in (1024, 2048, 4096):
        pos = size + 516

        def sample(rows, collision=False):
            src = bytearray([23]) * (pos + MAX_LEN)
            src[pos:] = word
            for distance, length in rows:
                src[pos - distance : pos - distance + length] = word[:length]
            if collision:
                src[pos - 30 : pos - 28] = bytes((word[0] + 5, word[1] - 4))
            return size, bytes(src)

        yield sample([])
        yield sample([], True)
        yield sample([(size, 64)])  # one position too old
        yield sample([(size - 1, 64)], True)
        for n in (2, 3, 7, 8, 9, 10, 11, 12, 15, 63, 64, 127, 128, 255, 256, 257, 511, 515, 516):
            yield sample([(600, n)], True)
            if size > 1024:
                yield sample([(1250, n), (600, n)])
                if n < MAX_LEN:
                    yield sample([(1250, n), (600, n + 1)])
                else:
                    yield sample([(1250, n - 1), (600, n)], True)
                yield sample([(1250, n), (600, n - 1)])
        # Candidates can overlap the incoming text.
        for period in (1, 2, 3, 9, 254, 255, 256, 257, 514):
            yield size, bytes((i % period) & 255 for i in range(pos + MAX_LEN))


def longest_match(size, src):
    """Slow search in dictionary order, independently of hashing or failure links."""
    pos = len(src) - MAX_LEN
    length, distance = 0, 0
    for p in range(pos - size + 1, pos - 1):
        if src[p : p + 2] != src[pos : pos + 2]:
            continue
        n = 2
        while n < MAX_LEN and src[p + n] == src[pos + n]:
            n += 1
        if n >= length:
            length, distance = n, pos - p - 1
            if n == MAX_LEN:
                break
    return length, distance


def find(codec, size, src):
    m = codec.m
    pos = len(src) - MAX_LEN
    m.mem_write(WORK, bytes(CMP_BYTES))
    m.mem_write(WORK + 0x18, struct.pack("<I", size))
    m.mem_write(WBUF, src)
    codec.invoke(SORT_BUFFER, WORK, WBUF, WBUF + pos + 1)
    length = codec.invoke(FIND_REP, WORK, WBUF + pos)
    distance = struct.unpack("<I", m.mem_read(WORK, 4))[0]
    return (length, distance), m.mem_read(WORK, CMP_BYTES)


def dictionary_test(left, right):
    count = 0
    for size, src in dictionary_cases():
        expected = longest_match(size, src)
        first, state = find(left, size, src)
        second, other = find(right, size, src)
        if first != expected or second != expected:
            raise ValueError(
                f"Dictionary case {count}, {size}: reference {first}, rebuilt {second}, search {expected}"
            )
        if state != other:
            raise ValueError(f"Dictionary state differs in case {count}")
        count += 1
    return count


def patterns():
    # Same stream generator as the native roundtrip.cpp fixture.
    text = b"Over the winter hills and all along the coast,\r\n"
    noise = bytearray()
    seed = 127
    for i in range(65536):
        seed = (seed * 1664525 + 1013904223) & 0xFFFFFFFF
        noise.append(seed >> 24)
    history = noise[:1024]
    for i in range(1024, 65536):
        history.append(noise[i] if i % 113 == 0 else history[i - 1024])
    return (
        bytes(range(256)) * 256,
        bytes(noise),
        (text * (1 + 65536 // len(text)))[:65536],
        bytes(65536),
        bytes(history),
        bytes(((i // 37) ^ (i >> 8)) & 255 for i in range(65536)),
    )


SIZES = (
    1,
    2,
    3,
    4,
    7,
    8,
    9,
    15,
    16,
    63,
    64,
    127,
    255,
    256,
    257,
    512,
    515,
    516,
    517,
    1023,
    1024,
    1025,
    1535,
    1536,
    2047,
    2048,
    2049,
    3071,
    3072,
    4095,
    4096,
    4097,
    4608,
    8191,
    8192,
    8193,
    16384,
    32769,
    65535,
)
META = struct.Struct("<9I")


def compare_streams(original, linked):
    left = Codec(original)
    right = Codec(linked)
    count = 0
    streams = bytearray()
    totals = {"encode": 0, "decode": 0, "callback_events": 0, "work_bytes": 0}

    def exercise(label, encode, data, status=0, **kwargs):
        first = left.call(encode, data, **kwargs)
        second = right.call(encode, data, **kwargs)
        for field, x, y in zip(("status", "output", "input consumed", "callback sequence"), first, second):
            if x != y:
                raise ValueError(f"{label}: {field} differs")
        if first[0] != status:
            raise ValueError(f"{label}: unexpected status {first[0]}")
        x = left.m.mem_read(WORK, left.extent)
        y = right.m.mem_read(WORK, right.extent)
        if x != y:
            off = next(i for i, (u, v) in enumerate(zip(x, y)) if u != v)
            raise ValueError(f"{label}: work buffer differs at +{off:#x}")
        totals["encode" if encode else "decode"] += 1
        totals["work_bytes"] += len(x)
        totals["callback_events"] += len(first[3])
        return first[1:]

    configs = [(mode, window) for mode in (0, 1) for window in (1024, 2048, 4096)]
    for mode, window in configs:
        buf, used, calls = exercise(f"empty {mode} {window}", True, b"", mode=mode, window=window)
        if len(buf) != 4 or used or len(calls) != 2:
            raise ValueError("Empty stream handling")
        streams.extend(buf)
    exercise("dictionary", True, b"", status=1, window=512)
    exercise("mode", True, b"", status=2, mode=2)
    for n in range(5):
        exercise(f"header {n}", False, b"\x00\x04\x00\x00"[:n], status=3)
    for header, error in [(b"\x00\x03", 1), (b"\x01\x07", 1), (b"\x02\x04", 2), (b"\xff\x06", 2)]:
        exercise(f"header {header.hex()}", False, header + bytes(3), status=error)
    for idx, pattern in enumerate(patterns()):
        print(f"Comparing pattern {idx + 1}/6", flush=True)
        for mode, window in configs:
            for i, n in enumerate(SIZES):
                desc = f"pattern {idx}, mode {mode}, window {window}, length {n}"
                blob = pattern[:n]
                chunk = 71 if i % 2 else 4096
                enc, used, wr = exercise("encode " + desc, True, blob, mode=mode, window=window, chunk=chunk)
                dec, _, rd = exercise("decode " + desc, False, enc, chunk=chunk)
                if dec != blob or used != n:
                    raise ValueError("Round trip failed: " + desc)
                counts = [sum(call[0] == k for call in calls) for calls in (wr, rd) for k in ("R", "W")]
                streams.extend(META.pack(idx, mode, window, n, len(enc), *counts))
                streams.extend(enc)
                count += 1
    print("Checking dictionary search against an exhaustive scan", flush=True)
    totals["dictionary_searches"] = dictionary_test(left, right)
    totals["round_trips"] = count
    totals["header_checks"] = 17
    totals["native_log_bytes"] = len(streams)
    totals["native_log_sha256"] = hashlib.sha256(streams).hexdigest()
    return totals, streams


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=ROOT / "build-exe/whole-image")
    parser.add_argument("--original", type=Path, default=ROOT / "reference/Game.exe")
    parser.add_argument("--archive", action="store_true", help="Check the with-archive build")
    parser.add_argument("--with-data", action="store_true", help="Check the build using 1.14c data")
    parser.add_argument("--historical", action="store_true", help="Check the complete historical link")
    opts = parser.parse_args()
    if opts.historical and (opts.archive or opts.with_data):
        parser.error("--historical already includes both release inputs")
    original = opts.original.read_bytes()
    build = opts.out / "with-data" if opts.with_data else opts.out
    path = build / ("with-archive/packaged" if opts.archive else "packaged")
    if opts.historical:
        path = opts.out / "historical/packaged"
    linked = (path / "Game.exe").read_bytes()
    if hashlib.sha256(original).hexdigest() != GOLD:
        raise ValueError("Incorrect reference")
    if image_sections(original) != image_sections(linked) or text_section(linked) != text_section(original):
        raise ValueError("The experiment requires the original section ranges")
    stats = json.loads((path / "comparison.json").read_text(encoding="utf-8"))
    if hashlib.sha256(linked).hexdigest() != stats["linked_sha256"]:
        raise ValueError("Linked file does not match its comparison report")
    expected = (opts.out / "tests/layout/streams.bin").read_bytes()
    if expected != (opts.out / "tests/oracle/streams.bin").read_bytes():
        raise ValueError("Native console logs disagree")
    totals, streams = compare_streams(original, linked)
    if streams != expected:
        first = next(
            (i for i, (a, b) in enumerate(zip(streams, expected)) if a != b), min(len(streams), len(expected))
        )
        raise ValueError(f"Emulated and native logs differ at byte {first}")
    report = {
        "original_sha256": GOLD,
        "linked_sha256": stats["linked_sha256"],
        "emulator": "Unicorn " + uc.__version__,
        "checked": [
            "status",
            "output",
            "bytes consumed",
            "callback order and byte counts",
            "complete final work buffer",
        ],
        **totals,
    }
    (path / "compression.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"{totals['round_trips']:,} round trips and {totals['header_checks']} header cases agreed")
    print(f"{totals['callback_events']:,} callback events and {totals['work_bytes']:,} work bytes agreed")
    print(f"{totals['dictionary_searches']} dictionary searches agreed with the exhaustive scan")
    print(f"{len(streams):,} bytes also agree with both VC8 console logs")
    print(totals["native_log_sha256"])


if __name__ == "__main__":
    main()
