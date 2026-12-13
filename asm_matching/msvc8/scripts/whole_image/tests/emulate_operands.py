"""Isolate two address-dependent branches in the already linked images.

Use synthetic inputs and optionally the monster records in the installed patch.
Stop before the surrounding code can draw or call another routine.
"""

import argparse
import csv
import hashlib
import json
import struct
import sys
from itertools import product
from pathlib import Path

import unicorn as uc
from unicorn import x86_const as x86

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import compare

SELECT = 0x466DE0
DRAW = 0x4685C0
STACK = 0x1000000
STATS = STACK + 0x1000
FLAGS = STACK + 0x2000


class Branch:
    def __init__(self, image, sites, va, offset, stop, operands):
        pe, address = image, va + offset
        self.start = address
        self.end = va + stop
        rva = address - 0x400000
        code = pe.get_data(rva, stop - offset)
        # Operands must be actual HIGHLOW entries in this block. Resolve
        # the values from the file being tested, including its own addends.
        if {site - rva for site in sites if rva <= site < rva + len(code)} != set(operands):
            raise ValueError(f"Different instruction layout at {address:08x}")
        self.refs = [struct.unpack_from("<I", code, off)[0] for off in operands]
        m = self.vm = uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_32)
        m.mem_map(
            address & ~4095,
            ((self.end + 4095) & ~4095) - (address & ~4095),
            uc.UC_PROT_EXEC | uc.UC_PROT_READ,
        )
        m.mem_write(address, code)
        m.mem_map(STACK, 0x3000, uc.UC_PROT_READ | uc.UC_PROT_WRITE)
        for page in sorted({v & ~4095 for v in self.refs}):
            m.mem_map(page, 4096, uc.UC_PROT_READ | uc.UC_PROT_WRITE)

    def run(self):
        self.vm.reg_write(x86.UC_X86_REG_ESP, STACK + 0xFF0)
        self.vm.emu_start(self.start, self.end, count=32)
        if self.vm.reg_read(x86.UC_X86_REG_EIP) != self.end:
            raise ValueError("Branch did not reach its join")

    def put(self, p, v):
        self.vm.mem_write(p, struct.pack("<i", v))

    def get(self, p):
        return struct.unpack("<i", self.vm.mem_read(p, 4))[0]


def controls(data, addresses, monsters=()):
    pe = compare.read_pe(data)
    sites = compare.relocations(pe)

    def getter(va):
        r = addresses.get(va, va) - 0x400000
        code = pe.get_data(r, 6)
        if code[0] != 0xA1 or code[5] != 0xC3 or r + 1 not in sites:
            raise ValueError(f"Review the getter at {va:08x}")
        return struct.unpack_from("<I", code, 1)[0]

    selection = Branch(pe, sites, addresses.get(SELECT, SELECT), 0x1C9, 0x1F6, [2, 19, 35, 41])
    mouse = Branch(pe, sites, addresses.get(DRAW, DRAW), 0xE0, 0x125, [1, 7, 15, 32, 54])
    gx, gy = getter(0x466DC0), getter(0x466DD0)
    mask1, mask2, conditional, always = selection.refs
    if gx == gy or {gx, gy} != {conditional, always}:
        raise ValueError("Selection stores do not target the getters")
    for p in [mask1, mask2]:
        selection.vm.mem_write(p, pe.get_data(p - 0x400000, 4))
    mx, my = getter(0x468730), getter(0x468740)
    # UIInitCursor stores its incoming argument in gnCursorType before the first call.
    init = addresses.get(0x4680B0, 0x4680B0) - 0x400000
    if pe.get_data(init + 11, 2) != b"\x89\x0d" or init + 13 not in sites:
        raise ValueError("Review the cursor initializer")
    cursor = pe.get_dword_at_rva(init + 13)
    first, second, vertical, height, width = mouse.refs
    if {first, second} != {mx, cursor} or vertical != my or len(set(mouse.refs)) != 5:
        raise ValueError("Cursor globals do not match the getter and initializer")
    if [pe.get_dword_at_rva(p - 0x400000) for p in (gx, gy)] != [19, 19]:
        raise ValueError("Selection initializers have changed")

    def select(class_id, stats, flags):
        m = selection.vm
        selection.put(gx, 19)
        selection.put(gy, 19)
        m.reg_write(x86.UC_X86_REG_EDI, STATS)
        m.reg_write(x86.UC_X86_REG_EAX, FLAGS)
        m.reg_write(x86.UC_X86_REG_ESI, class_id)
        m.mem_write(STATS, stats)
        m.mem_write(FLAGS, flags)
        selection.run()
        return selection.get(gx), selection.get(gy)

    results = {"selection": [], "cursor": [], "installed": []}
    for reject, align, targetable, flag in product((0, 1), repeat=4):
        stats = bytearray(0x1A8)
        stats[0xD], stats[0x4C] = reject, align
        flags = bytearray(0x134)
        flags[5], flags[6] = targetable * 2, flag * 2
        values = select(42, bytes(stats), bytes(flags))
        results["selection"].append(((reject, align, targetable, flag), values))
    for class_id, (stats, flags, *_) in enumerate(monsters):
        results["installed"].append(select(class_id, stats, flags))
    for w, h in ((0, 0), (640, 480), (800, 600)):
        for x, y, k in product(
            sorted({-16, -1, 0, 1, 300, 600, w - 1, w, w + 1}), sorted({-1, 0, 1, h - 1, h, h + 1}), (0, 1, 8)
        ):
            for p, v in ((mx, x), (my, y), (cursor, k), (width, w), (height, h)):
                mouse.put(p, v)
            mouse.run()
            pos = tuple(
                struct.unpack("<i", struct.pack("<I", mouse.vm.reg_read(r)))[0]
                for r in (x86.UC_X86_REG_ESI, x86.UC_X86_REG_EDI)
            )
            results["cursor"].append(((x, y, k, w, h), pos))
    return results


def check(out, original, patch=None, archive=False, with_data=False, historical=False):
    build = out / "with-data" if with_data else out
    packaged = build / ("with-archive/packaged" if archive else "packaged")
    if historical:
        packaged = out / "historical/packaged"
    reference = original.read_bytes()
    if hashlib.sha256(reference).hexdigest() != compare.SHA256:
        raise ValueError("Wrong 1.14d reference")
    monsters = []
    report = {"original_sha256": compare.SHA256}
    if patch:
        from installed_tables import records, tables

        linked = (packaged / "Game.exe").read_bytes()
        stats = json.loads((packaged / "comparison.json").read_text(encoding="utf-8"))
        if hashlib.sha256(linked).hexdigest() != stats["linked_sha256"]:
            raise ValueError("The packaged comparison is stale")
        members, report["installed"] = tables(patch, reference, linked)
        monsters = list(records(members))
    results = {"original": controls(reference, {}, monsters)}
    for label in ("native", "packaged"):
        folder = packaged if label == "packaged" else out / label
        data = (folder / "Game.exe").read_bytes()
        report["linked_sha256" if label == "packaged" else "native_sha256"] = hashlib.sha256(data).hexdigest()
        with (folder / "functions.tsv").open(encoding="utf-8") as f:
            starts = {
                int(r["original_va"], 16): int(r["linked_va"], 16)
                for r in csv.DictReader(f, delimiter="\t")
                if r["linked_va"]
            }
        if any(va not in starts for va in (0x466DC0, 0x466DD0, SELECT, 0x4680B0, DRAW, 0x468730, 0x468740)):
            raise ValueError("The link map lacks one of the control symbols")
        results[label] = controls(data, starts, monsters)
    # Derive the expected results from the two source expressions without
    # relying on what the emulators happened to return. In particular, a
    # zero upper bound must retain the branch order of the original.
    for (reject, align, mask1, mask2), value in results["original"]["selection"]:
        eligible = not reject and not align and mask1
        expected = (42 if eligible else 19, 42 if eligible and not mask2 else 19)
        if value != expected:
            raise ValueError("The proposed selection assignments do not explain the original")
    for (x, y, k, w, h), value in results["original"]["cursor"]:
        horizontal = k if x + k < k else min(x + k, w - k - 1)
        vertical = 0 if y < 0 else min(y, h - 1)
        if value != (horizontal, vertical):
            raise ValueError("The proposed cursor expression does not explain the original")
    if results["packaged"] != results["original"]:
        raise ValueError("Experimental operands changed the branch output")
    inputs = {
        "selection": ["stats[0x0d] bit 0", "alignment", "stats2[5] bit 1", "stats2[6] bit 1"],
        "cursor": ["MouseX", "MouseY", "gnCursorType", "horizontal extent", "vertical extent"],
    }
    report["selection_initial"] = {"class_id": 42, "old_x": 19, "old_y": 19}
    for label, sample in [("selection", (0, 0, 1, 1)), ("cursor", (600, 1, 1, 800, 600))]:
        left = results["original"][label]
        right = results["native"][label]
        differences = sum(a != b for a, b in zip(left, right, strict=True))
        print(f"{label}: {len(left)} comparisons, differences in native {differences}, packaged 0")
        report[label] = dict(
            cases=len(left),
            native_differences=differences,
            packaged_differences=0,
            input=dict(zip(inputs[label], sample, strict=True)),
            output_fields=["X", "Y"],
            original=dict(left)[sample],
            native=dict(right)[sample],
            packaged=dict(results["packaged"][label])[sample],
        )
        print(f"  {sample}: original and packaged {dict(left)[sample]}, native {dict(right)[sample]}")
    if monsters:
        control = results["original"]["installed"]
        differences = []
        for i, (_, _, write_x, write_y, enabled) in enumerate(monsters):
            if control[i] != (i if write_x else 19, i if write_y else 19):
                raise ValueError(f"Original disagrees with the selection flags for class {i}")
            if results["native"]["installed"][i] != control[i]:
                differences.append(i)
        installed = report["installed"]
        installed.update(
            cases=len(monsters),
            native_difference_ids=differences,
            enabled_differences=sum(monsters[i][-1] for i in differences),
            packaged_differences=0,
        )
        if differences:
            sample = differences[0]
            installed["example"] = {
                "class_id": sample,
                **{k: v["installed"][sample] for k, v in results.items()},
            }
        print(
            f"Installed tables: {len(monsters)} records, {len(differences)} native differences, "
            f"0 packaged differences, {installed['sectors']} sectors reproduced"
        )
    report["scope"] = "Isolated branches only. No test of reachability or gameplay."
    (packaged / "operands.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=compare.OUTPUT)
    parser.add_argument("--original", type=Path, default=compare.REFERENCE)
    parser.add_argument(
        "--patch", type=Path, help="Optional local 1.14d patch_d2.mpq for real monster records"
    )
    parser.add_argument("--archive", action="store_true", help="Check the with-archive build")
    parser.add_argument("--with-data", action="store_true", help="Check the build using 1.14c data")
    parser.add_argument("--historical", action="store_true", help="Check the complete historical link")
    args = parser.parse_args()
    if args.historical and (args.archive or args.with_data):
        parser.error("--historical already includes both release inputs")
    check(args.out, args.original, args.patch, args.archive, args.with_data, args.historical)
