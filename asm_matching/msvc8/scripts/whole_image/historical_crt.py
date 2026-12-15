"""Restore KB971090 common data owners and its original vsnprintf weak alias."""

import csv
import os
import re
import shutil
import struct
from pathlib import Path

import build
import coff
import dcl_archive
from contributions import relocation_list

BSS_START = 0x74C700
FORMAT_USERS = (
    "Source/Fog/Src/ErrorManager",
    "Source/Fog/Src/LogManager",
    "Source/Storm/Source/SSTR",
    "Source/Bnclient/Bnet",
)


def find_section(obj, original, member, placement, addresses):
    # The first layout flattened libcmt storage into storage.obj. Recover
    # the section number and offsets from the individual compiler object.
    ((section, header),) = [
        (s, h) for s, h in enumerate(obj.headers, 1) if obj.data[h : h + 8] == b".dropbss"
    ]
    old = original.headers[section - 1]
    size = original.uint(old + 16)
    if old != header or original.data[old : old + 4] != b".bss" or size != int(placement["size"]):
        raise ValueError(f"Unexpected CRT common block {member}")
    alignment = 1 << (((original.uint(old + 36) >> 20) & 15) - 1)
    address = int(placement["address"], 16)
    unresolved = {}
    for at, value, s, _, storage, aux in obj.symbols():
        if s == 0 and storage == 2 and not value and not aux:
            name = obj.name(at)
            if name in addresses and address <= addresses[name] < address + size:
                unresolved[name] = (at, addresses[name] - address)
    rows = []
    for at, value, s, _, storage, aux in original.symbols():
        if s != section or aux:
            continue
        if storage == 2:
            name = original.name(at)
        elif storage == 3:
            (name,) = [k for k, (_, v) in unresolved.items() if v == value and re.fullmatch(r"_b[0-9]+", k)]
        else:
            raise ValueError(f"Unknown CRT storage class for {member}")
        end, newval = unresolved.pop(name)
        if newval != value:
            raise ValueError(f"Wrong offset for {member}:{name}")
        rows.append((end, name, value))
    if unresolved:
        raise ValueError(f"Unknown storage symbols in {member}: {list(unresolved)}")
    return address, size, alignment, member, obj, original, section, rows


def storage_fragments(stored, addresses, crt_start, crt_end, owned):
    """Group the ordinary program's uninitialized storage before and after the CRT."""
    data = bytearray(struct.pack("<HHIIIHH", 0x14C, 2, 0, 100, len(addresses) - len(owned), 0, 0))
    pieces = [
        (b".bss$A", crt_start - BSS_START, 0xC0600080),
        (b".bss$Z", BSS_START + stored.uint(36) - crt_end, 0xC0300080),
    ]
    for name, span, flags in pieces:
        data.extend(struct.pack("<8sIIIIIIHHI", name, 0, 0, span, 0, 0, 0, 0, 0, flags))
    strings = bytearray()
    for name, address in addresses.items():
        if name in owned:
            continue
        section = 1 if address < crt_start else 2
        relative = address - (BSS_START if section == 1 else crt_end)
        data.extend(struct.pack("<IIIhHBB", 0, len(strings) + 4, relative, section, 0, 2, 0))
        strings.extend(name.encode("latin1") + b"\0")
    return coff.Object(data + struct.pack("<I", len(strings) + 4) + strings)


def restore_storage(root, work, args, dest):
    (archive,) = [Path(a) for a in args if Path(a).name == "libcmt.lib"]
    members = [
        Path(k.strip('"'))
        for k in (archive.parent / "archive.rsp").read_text("ascii").splitlines()
        if k.strip('"').endswith(".obj")
    ]
    stored = coff.Object((work / "storage.obj").read_bytes())
    addresses = {
        stored.name(i): v + BSS_START
        for i, v, s, _, c, aux in stored.symbols()
        if s == 1 and c == 2 and not aux
    }
    with (work / "placements.tsv").open(encoding="utf-8") as f:
        where = {
            r["tu"].split("/")[-1]: r
            for r in csv.DictReader(f, delimiter="\t")
            if r["tu"].startswith("libcmt/")
        }
    blocks = []
    for path in members:
        candidate = root / "crt" / path.name
        if path == candidate:
            continue
        obj = coff.Object(path.read_bytes())
        if not any(obj.data[h : h + 8] == b".dropbss" for h in obj.headers):
            continue
        blocks.append(
            find_section(obj, coff.Object(candidate.read_bytes()), path, where[path.stem], addresses)
        )
    blocks.sort(key=lambda block: block[0])
    if len(members) != 266 or len(blocks) != 43:
        raise ValueError("Unexpected CRT inventory")
    if len(addresses) != 2361 or len(set(addresses.values())) != len(addresses):
        raise ValueError("Unexpected storage inventory or duplicate address")
    begin = end = blocks[0][0]
    for address, size, alignment, path, *_ in blocks:
        if address != (end + alignment - 1) & -alignment:
            raise ValueError(f"Non-contiguous CRT blocks at {path}")
        end = address + size
    owned = {name for block in blocks for _, name, _ in block[-1]}
    if (begin, end, len(owned)) != (0x96D670, 0x96E274, 101) or owned != {
        n for n, v in addresses.items() if begin <= v < end
    }:
        raise ValueError("Unexpected symbols in the CRT block")

    common = dest / "crt"
    common.mkdir(exist_ok=True)
    replacements = {}
    for index, (_, _, _, path, obj, original, section, rows) in enumerate(blocks):
        h = obj.headers[section - 1]
        prefix = f".bss$C{index:02d}".encode("ascii")
        old = original.definition(section)
        current = obj.definition(section)
        if obj.name(current) != ".dropbss":
            raise ValueError(f"Unexpected definition in {path}")
        obj.data[h : h + 40] = original.data[h : h + 40]
        obj.data[h : h + 8] = prefix
        obj.data[current : current + 36] = original.data[old : old + 36]
        obj.data[current : current + 8] = prefix
        for at, _, value in rows:
            struct.pack_into("<Ih", obj.data, at + 8, value, section)
        obj.write(common / path.name)
        replacements[path] = common / path.name
    storage_fragments(stored, addresses, begin, end, owned).write(dest / "storage.obj")
    (original,) = [k for k in args if Path(k).name == "storage.obj"]
    args[args.index(original)] = str(dest / "storage.obj")
    lib = common / "libcmt.lib"
    args[args.index(str(archive))] = str(lib)
    if archive.with_suffix(".pdb").exists():
        shutil.copyfile(archive.with_suffix(".pdb"), lib.with_suffix(".pdb"))
    files = [replacements.get(x, x) for x in members]
    exe = Path(os.environ["VC8_NATIVE_CL"]).with_name("lib.exe")
    build.run(
        [exe, build.response(common / "archive.rsp", ["/nologo", "/out:" + str(lib), *files])],
        common / "archive.log",
        cwd=common,
    )
    return addresses


def verify_storage(directory, addresses):
    text = (directory / "Game.map").read_text("latin1")
    rows = re.findall(r"^ 0003:\w+ +(\S+) +(\w+) +(?:globals\.obj|libcmt:\S+\.obj)\s*$", text, re.M)
    actual = {k: int(v, 16) for k, v in rows}
    moved = [name for name, value in addresses.items() if actual.get(name) != value]
    if moved:
        raise ValueError(f"Moved or missing uninitialized data: {moved[:10]}")


def format_refs(obj, name):
    return [
        (section, off, t)
        for section, h in obj.text.items()
        for off, index, t in relocation_list(obj, h)
        if obj.name(obj.table + index * 18) == name
    ]


def undefined(obj):
    return {obj.name(i) for i, _, section, _, storage, _ in obj.symbols() if not section and storage == 2}


def restore_alias(args, dest, crt):
    """Try the public VC8 declaration first. Require exact instructions in all four users."""
    folder = dest / "format"
    folder.mkdir(exist_ok=True)
    compiler = Path(os.environ["VC8_NATIVE_CL"])
    base = build.CACHE
    calls = blocks = 0
    for unit in FORMAT_USERS:
        filename = Path(unit).name
        flags = (base / "obj" / (unit + ".flags")).read_text().split()
        source = folder / (filename + ".cpp")
        source.write_bytes(b"#undef vsnprintf\n" + (base / "src" / (unit + ".cpp")).read_bytes())
        output = folder / (filename + ".obj")
        build.run(
            [compiler, "@" + str(base / "cl.rsp"), "/Yuoracle_pch.h", *flags, "/Fo" + str(output), source],
            output.with_suffix(".log"),
            cwd=folder,
        )
        trial = coff.Object(output.read_bytes())
        before = coff.Object((base / "obj" / (unit + ".obj")).read_bytes())
        if (
            trial.code() != before.code()
            or undefined(trial) - undefined(before) != {"_vsnprintf"}
            or undefined(before) - undefined(trial) != {"__vsnprintf"}
        ):
            raise ValueError(f"{unit}: removing the compatibility macro changed code or dependencies")
        blocks += len(trial.text)
        refs = format_refs(trial, "_vsnprintf")
        if not refs or refs != format_refs(before, "__vsnprintf"):
            raise ValueError(f"{unit}: vsnprintf call sites moved")
        calls += len(refs)
        matches = []
        for i, k in enumerate(args):
            if Path(k).name != output.name:
                continue
            obj = coff.Object(Path(k).read_bytes())
            for pos, v, s, _, c, aux in obj.symbols():
                if s == 0 and not v and not aux and c == 2 and obj.name(pos) == "__vsnprintf":
                    matches.append((i, obj, pos))
        ((idx, obj, pos),) = matches
        if format_refs(obj, "__vsnprintf") != refs:
            raise ValueError(f"{unit}: unexpected ordered vsnprintf call sites")
        # Use the measured name on the already ordered copy. Preserve
        # alignment, the section keys and every instruction.
        dcl_archive.rename(obj, pos, "_vsnprintf")
        updated = folder / "ordered" / output.name
        obj.write(updated)
        args[idx] = str(updated)
    if calls != 8 or blocks != 217:
        raise ValueError(f"Unexpected CRT alias usage: {calls} calls in {blocks} code blocks")
    (payload,) = [v for k, v in coff.archive(crt / "libcmt.lib") if k == "vsnprintf.obj"]
    if b"_vsnprintf" not in payload or b"__vsnprintf" not in payload:
        raise ValueError("Missing vsnprintf alias")
    alias = folder / "vsnprintf.obj"
    alias.write_bytes(payload)
    impl = folder / "format.lib"
    build.run(
        [compiler.with_name("lib.exe"), "/nologo", "/machine:x86", "/out:" + str(impl), alias],
        folder / "alias.log",
        cwd=folder,
    )
    args.append(str(impl))
