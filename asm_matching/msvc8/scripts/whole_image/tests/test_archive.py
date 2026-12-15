"""Exercise the optional archive link with a VC8-built stand-in.

The fixture has the member names and C symbols of IMPLODE.LIB, but its
code is from this build. It must pass the functional tests and fail the
retail comparison. No part of a retail executable is put in the fixture.
"""

import argparse
import os
import re
import struct
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import coff
import dcl_archive
import pkware
from build import CACHE, OUTPUT, run
from compare import read_pe, reference, relocations
from test_pkware import exercise


def fixture(root, out):
    files = []
    for member, keys in dcl_archive.names_by_member().items():
        # The probe, like the original, declares the explode result as a full register.
        folder = out / "probes/pkware" if member == "explode.obj" else CACHE / "obj"
        obj = coff.Object((folder / pkware.SOURCE / member).read_bytes())
        names = {v: k for k, v in keys.items()}
        for at, v, s, t, k, _ in obj.symbols():
            if v == 0 and s in obj.text and k == 2 and t == 32:
                symbol = names.pop(obj.name(at))
                dcl_archive.rename(obj, at, symbol)
                if symbol == "_lmemcpy":
                    obj.data[at + 16] = 3  # File-local in both members.
        if names:
            raise ValueError(f"Missing compiler definitions for {member}")
        dest = root / "source" / member
        obj.write(dest)
        files.append(dest)
    archive = root / "vc8-fixture.lib"
    exe = Path(os.environ["VC8_NATIVE_CL"]).with_name("lib.exe")
    run([exe, "/nologo", "/out:" + str(archive), *files], root / "lib.log", cwd=root)
    return archive


def verify_console(directory, contents):
    # Use the fixture's actual LINK result as an independent positive
    # control for REL32 and DIR32 handling, including nonzero addends.
    pe = read_pe((directory / "roundtrip.exe").read_bytes())
    text = (directory / "roundtrip.map").read_text("latin1")
    addresses = {
        key: int(address, 16) for key, address in re.findall(r"^ 000[1-9]:\w+\s+(\S+)\s+(\w+)\s", text, re.M)
    }
    limits = {addresses[k]: addresses[k] + len(body) for k, (body, _) in contents.items()}
    sites = {r + 0x400000 for r in relocations(pe)}
    dcl_archive.validate(contents, addresses, limits, pe, sites)
    name = next(k for k, (_, refs) in contents.items() if any(kind == 6 for _, kind, _ in refs))
    body, refs = contents[name]
    pos, _, symbol = next(r for r in refs if r[1] == 6)
    bad_body = bytes([body[0] ^ 1]) + body[1:]
    for wrong, values, fixups in (
        ((bad_body, refs), addresses, sites),
        ((body, refs), {**addresses, symbol: addresses[symbol] + 1}, sites),
        ((body, refs), addresses, sites - {addresses[name] + pos}),
    ):
        try:
            dcl_archive.validate({name: wrong}, values, limits, pe, fixups)
        except ValueError:
            continue
        raise ValueError("DCL verifier accepted different code, table or fixup")
    print("All 16 fixture functions and their relocations verified after LINK")


def verify_calls(base, contents, addresses):
    """Check both the final operands and the per-function direct call counts."""
    linked = read_pe((base / "Game.exe").read_bytes())
    limits = {addresses[key]: addresses[key] + len(body) for key, (body, _) in contents.items()}
    sites = {rva + 0x400000 for rva in relocations(linked)}
    dcl_archive.validate(contents, addresses, limits, linked, sites)

    # The offsets of the direct CALL instructions in each original function.
    # Read the original destinations independently. Indirect callback calls
    # have no link-time target and are exercised by the stream tests.
    calls = {
        0x6B01B0: (0xBB, 0xC4, 0xDA, 0xF1, 0x107, 0x123, 0x133, 0x14A, 0x153),
        0x6B0330: (0x1D, 0x4F, 0xB0),
        0x6B0430: (0x14, 0x47, 0x77, 0xAF, 0xD6, 0x10F, 0x139, 0x161, 0x191),
        0x6B05E0: (0x21, 0x47, 0x67),
        0x6B0870: (0x171, 0x184, 0x18D),
        0x6B0A10: (
            0x45,
            0xD8,
            0xEA,
            0x10E,
            0x126,
            0x17B,
            0x1BF,
            0x1EA,
            0x220,
            0x247,
            0x2B5,
            0x2D6,
            0x2E9,
            0x30A,
            0x31F,
            0x340,
        ),
        0x6B10D0: (0x1F, 0x7E),
        0x6B1210: (0x52,),
    }

    def edge(image, src, offset):
        opcode, disp = struct.unpack("<Bi", image.get_data(src + offset - 0x400000, 5))
        target = src + offset + 5 + disp
        if opcode != 0xE8 or target not in limits:
            raise ValueError(f"Unexpected direct call at {src + offset:08x}")
        return src, target

    _, original = reference()
    expected = Counter(edge(original, src, off) for src, offsets in calls.items() for off in offsets)
    actual = Counter(
        edge(linked, addresses[key], pos - 1)
        for key, (_, refs) in contents.items()
        for pos, kind, _ in refs
        if kind == 20
    )
    if actual != expected:
        raise ValueError(f"Missing calls {expected - actual}, extra calls {actual - expected}")
    print(f"Verified {actual.total()} direct calls across {len(actual)} caller/callee pairs")


def verify_layout(base, dest):
    """Separate code and tables in the actual five VC8 contributions.

    Even a four-byte table alignment change should break this test.
    The old two-member archive is not required for this control.
    """
    args, groups = dcl_archive.inputs(base)
    addresses, tables, data = dcl_archive.tables(base, groups)
    functions = pkware.functions()
    contents = {}
    for group, (i, path) in groups.items():
        obj = coff.Object(path.read_bytes())
        names = {
            obj.name(at): obj.name(at)
            for at, value, section, kind, _, _ in obj.symbols()
            if section in obj.text and kind == 32 and not value and obj.name(at) in functions
        }
        owner = "implode.obj" if group == "implode" else "explode.obj"
        contents.update(dcl_archive.bind(obj, names, tables[owner]))
        target = dest / "pkware" / path.name
        obj.write(target)
        args[i] = str(target)
    if contents.keys() != functions.keys():
        raise ValueError("Incomplete set of VC8 compression functions")
    verify_calls(base, contents, {**functions, **addresses})
    for group, rows in data.items():
        target = dest / "pkware" / (group + "-tables.obj")
        dcl_archive.table_object(rows).write(target)
        args.append(str(target))

    dcl_archive.relink(args, dest)
    text = (dest / "Game.map").read_text("latin1")
    linked = {k: int(v, 16) for k, v in re.findall(r"^ 0003:\w+\s+(\S+)\s+(\w+)\s", text, re.M)}
    if any(linked.get(k) != v for k, v in addresses.items()):
        raise ValueError("A compiler table moved in the control link")

    def sections(path):
        buf = (path / "Game.exe").read_bytes()
        image = read_pe(buf)
        parts = {}
        for section in image.sections:
            name = section.Name.rstrip(b"\0").decode("ascii")
            if name in (".text", ".data", ".reloc"):
                off = section.PointerToRawData
                parts[name] = (off, section.VirtualAddress, buf[off : off + section.SizeOfRawData])
        if len(parts) != 3:
            raise ValueError("Missing section in the control link")
        return parts

    if sections(base) != sections(dest):
        raise ValueError("Separating code and tables changed the VC8 image")
    print("Rebound VC8 objects reproduce .text, .data and .reloc at the same offsets")


def check(out):
    root = out / "tests/archive"
    root.mkdir(parents=True, exist_ok=True)
    path = fixture(root, out)
    args, groups = dcl_archive.inputs(out / "layout")
    _, tables, _ = dcl_archive.tables(out / "layout", groups)
    names = dcl_archive.names_by_member()
    lib = dcl_archive.members(path)
    contents = {}
    for name, obj in lib.items():
        contents.update(dcl_archive.bind(obj, names[name], tables[name]))
    objs = dcl_archive.replace(args, groups, tables, lib, root, out / "layout")
    streams = exercise(root / "rebound", objs, out / "layout/pkware")
    verify_console(root / "rebound", contents)
    expected = exercise(root / "ordinary", [CACHE / "obj" / pkware.SOURCE / m for m in sorted(names)])
    if streams != expected:
        raise ValueError("Rebound library differs from the original project objects")
    print("Both VC8 members rebound and passed the stream checks")
    try:
        dcl_archive.prepare(path, out / "layout")
    except ValueError as error:
        if "Wrong DCL size" not in str(error):
            raise
        print("VC8 fixture correctly rejected as the retail archive")
    else:
        raise ValueError("The VC8 fixture should not pass for the original archive")
    verify_layout(out / "layout", root / "link")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=OUTPUT)
    check(parser.parse_args().out.resolve())
