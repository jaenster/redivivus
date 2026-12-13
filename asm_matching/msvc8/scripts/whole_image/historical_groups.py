"""Group module fragments and libraries before the final VC8 link.

The ordered groups are one solution for these compiler inputs. The record
alone cannot identify the original source file or archive boundaries.
"""

import csv
import os
import re
import shutil
import struct
from pathlib import Path

import build
import coff
import contributions
import import_order

HERE = Path(__file__).resolve().parent


def select(args, name):
    (item,) = [(i, k) for i, k in enumerate(args) if Path(k).name == name]
    return item


def modules(args, root):
    """Match the ordinary module list in order, including repeated basenames."""
    entries = [line.split("\t")[1] for line in (root / "modules.tsv").read_text("utf-8").splitlines()]
    objects = [Path(k) for k in args if k.endswith(".obj")]
    first = next(i for i, x in enumerate(objects) if x.name == "inspectorreport.il.obj")
    paths = [p for p in objects[first:] if p.name != "types.obj"][: len(entries)]
    if len(entries) != 526 or len(paths) != len(set(entries)) or len(set(paths)) != len(paths):
        raise ValueError("Unexpected module list")
    for unit, path in zip(entries, paths):
        name = "explode-tables" if unit == "Source/Storm/3rdparty/PKWARE/implode" else Path(unit).name
        if path.name.split(".")[0] != name:
            raise ValueError(f"Expected {unit} at {path}")
    return dict(zip(entries, paths))


def skip_empty(args, units):
    """Omit inactive units whose only live section repeats default libraries."""
    empty = {units[n] for n in ("Source/globals/D2Multi", "Source/globals/D2Win", "Redivivus/ghidra_version")}
    defaults = {
        b'/DEFAULTLIB:"libcpmt"',
        b'/DEFAULTLIB:"uuid.lib"',
        b'/DEFAULTLIB:"LIBCMT"',
        b'/DEFAULTLIB:"OLDNAMES"',
    }
    skipped = set()
    for arg in args:
        path = Path(arg)
        if path.suffix != ".obj" or path.name == "oracle_pch.obj" or path.name.endswith(".il.obj"):
            continue
        data = path.read_bytes()
        if data[:2] != b"L\x01" or not struct.unpack_from("<I", data, 8)[0]:
            continue
        obj = coff.Object(data)
        if any(
            obj.uint(h + 16)
            and not obj.uint(h + 36) & 0x800
            and data[h : h + 6] not in (b".debug", b".drect")
            for h in obj.headers
        ):
            continue
        if path not in empty and any(c in (2, 105) for _, _, _, _, c, _ in obj.symbols()):
            continue
        directives = [
            data[obj.uint(h + 20) : obj.uint(h + 20) + obj.uint(h + 16)]
            for h in obj.headers
            if data[h : h + 8] == b".drectve"
        ]
        if len(directives) != 1 or not set(directives[0].split()) <= defaults:
            raise ValueError(f"Unexpected directives in inactive unit {path.name}")
        skipped.add(path)
    if len(skipped) != 22 or not empty <= skipped:
        raise ValueError(f"Unexpected inactive units: {sorted(p.name for p in skipped)}")
    args[:] = [k for k in args if Path(k) not in skipped]
    return sorted(p.name for p in skipped)


def combine_il(args, dest):
    compiler = os.environ["VC8_NATIVE_CL"]
    response = "@" + str(build.CACHE / "cl.rsp")
    # The original Logging.cpp is split across three oracle objects.
    names = ("Logging_StackTrace", "Logging", "Logging_ModuleDump")
    sources = []
    options = set()
    for name in names:
        units = build.CACHE / "obj/3rdparty/crashy/src/win"
        options.add(tuple((units / (name + ".flags")).read_text().split()))
        path = Path(select(args, name + ".il.obj")[1]).with_suffix("").with_suffix(".cpp")
        sources.append(path.read_bytes())
    (flags,) = options
    src = dest / "Logging.cpp"
    src.write_bytes(b"\n".join(sources))
    output = src.with_suffix(".il.obj")
    build.run([compiler, response, *flags, "/Fo" + str(output), src], dest / "Logging.log", cwd=dest)
    for name in names:
        index, _ = select(args, name + ".il.obj")
        if name == "Logging":
            args[index] = str(output)
        else:
            args.pop(index)
    src = dest / "paths.cpp"
    src.write_bytes(b"\n".join((HERE / name).read_bytes() for name in ("directory.cpp", "tokens.cpp")))
    output = src.with_suffix(".il.obj")
    build.run(
        [compiler, response, "/Y-", "/GL", "/O1", "/Ob1", "/Oy-", "/Oi", "/Fo" + str(output), src],
        dest / "paths.log",
        cwd=dest,
    )
    index, _ = select(args, "directory.il.obj")
    args[index] = str(output)
    idx, path = select(args, "tokens.obj")
    obj = coff.Object(Path(path).read_bytes())
    args.pop(idx)
    names = [obj.name(j) for j, _, s, t, c, _ in obj.symbols() if c == 2 and t == 32 and s in obj.text]
    if len(names) != 10:
        raise ValueError("Unexpected token exports")
    include = next(i for i, k in enumerate(args) if k.startswith("/INCLUDE:"))
    args[include:include] = ["/INCLUDE:" + x for x in names]


def archive(dest, name, items):
    """Ask VC8 LIB to build an indexed archive. Check the index and each member."""
    folder = dest / "groups" / name
    folder.mkdir(exist_ok=True, parents=True)
    lib = folder / (name + ".lib")
    exe = Path(os.environ["VC8_NATIVE_CL"]).with_name("lib.exe")
    files = []
    seen = set()
    for src in items:
        if src.name in seen:
            copy = folder / (str(len(seen)) + "-" + src.name)
            shutil.copyfile(src, copy)
            src = copy
        seen.add(src.name)
        files.append(src)
    cmd = build.response(folder / "archive.rsp", ["/nologo", "/machine:x86", "/out:" + str(lib), *files])
    log = build.run([exe, cmd], folder / "archive.log", cwd=folder)
    if "warning LNK" in log:
        raise ValueError(f"Unexpected archive warning in {name}: {log[:150]}")
    raw = lib.read_bytes()
    if not raw.startswith(b"!<arch>\n/ "):
        raise ValueError(f"Missing COFF archive index for {name}")
    count = struct.unpack_from(">I", raw, 68)[0]
    positions = struct.unpack_from(f">{count}I", raw, 72)
    end = 68 + int(raw[56:66])
    symbols = raw[72 + count * 4 : end].split(b"\0")[:count]
    by = {}
    for offset, word in zip(positions, symbols, strict=True):
        if not word.startswith(b"??_C@"):
            by.setdefault(offset, []).append(word.decode("latin1"))
    members = []
    for path, start in zip(files, sorted(by, reverse=True), strict=True):
        data = path.read_bytes()
        if int(raw[start + 48 : start + 58]) != len(data) or raw[start + 60 : start + 60 + len(data)] != data:
            raise ValueError(f"Unexpected archive member for {path}")
        members.append((path, by[start]))
    return lib, members


def correct_logging_order(args, labels):
    """Anonymous namespace decoration depends on the file compiled for LTCG."""
    (arg,) = [k for k in args if k.startswith("/ORDER:@")]
    path = Path(arg[8:])
    (label,) = [s for s in labels if s.startswith("??0EnumModuleData@?A0")]
    text, count = re.subn(
        rb"\?\?0EnumModuleData@\?A0[^\r\n]+", lambda _: label.encode("latin1"), path.read_bytes()
    )
    if count != 1:
        raise ValueError("Missing Logging constructor order key")
    path.write_bytes(text)


def packages(args, dest):
    crt = select(args, "libcmt.lib")[1]
    first = select(args, "00kernel32.lib")[1]
    descriptor = dest / "kernel-header.lib"
    import_order.subset(Path(first), [], descriptor)
    objects = [Path(v) for v in args if v.endswith(".obj")]
    groups = {
        "Crash": [p for p in objects if p.name.endswith(".il.obj")],
        "Z": [p for p in objects if p.name.startswith("zc_")],
        "Direct": [p for p in objects if p.name == "dxguid.obj"],
        "Dcl": [p for p in objects if p.name in ("explode.obj", "implode.obj")],
    }
    if [len(g) for g in groups.values()] != [12, 9, 1, 2]:
        raise ValueError("Unexpected library groups")
    grouped = {path for members in groups.values() for path in members}
    args[:] = [v for v in args if v != crt and Path(v) not in grouped]
    args.insert(args.index(first), str(descriptor))
    include = next(i for i, k in enumerate(args) if k.startswith("/INCLUDE:"))
    inserts = {}
    pending = []
    for key, files in groups.items():
        lib, labels = archive(dest, key, files)
        inserts[key] = str(lib)
        for path, names in labels:
            if path.name == "Logging.il.obj":
                correct_logging_order(args, names)
            if key != "Crash":
                anchor = next((k for k in names if not k.startswith(("??", "__", "@"))), names[0])
                pending.append("/INCLUDE:" + anchor)
    at = next(i for i, x in enumerate(args) if x.endswith("binkw32.lib"))
    args[at:at] = [inserts["Dcl"], inserts["Direct"]]
    at = select(args, "format.lib")[0]
    args[at:at] = [inserts["Crash"], inserts["Z"], crt]
    args[include:include] = [*pending, "/INCLUDE:__NULL_IMPORT_DESCRIPTOR"]
    return {k: [p.name for p in items] for k, items in groups.items()}


def recover_units(args, dest, units):
    # The first layout represents linker data and template instantiations
    # as independent objects. Attach each to an existing owner.
    owners = dest / "units"
    owners.mkdir(exist_ok=True)
    placed = {}

    def group(donor, unit, allow_comdat=False):
        original = Path(unit)
        target = placed.get(original)
        if target is None:
            target = owners / str(len(placed)) / original.name
            target.parent.mkdir(exist_ok=True)
        current = placed.get(original, original)
        assembled = contributions.attach(
            current.read_bytes(), Path(donor).read_bytes(), allow_comdat=allow_comdat
        )
        target.write_bytes(assembled)
        args[args.index(str(current))] = str(target)
        args.remove(str(donor))
        placed[original] = target

    for owner, parts in (
        ("globals", ("storage", "types", "startup", "atlvalues", "supplemental-data", "interval")),
        ("crashy", ("literals", "crashy-inline")),
        ("CrashStorage", ("report",)),
    ):
        original = select(args, owner + ".obj")[1]
        for name in parts:
            group(select(args, name + ".obj")[1], original)
    with (HERE / "owners.tsv").open(encoding="utf-8") as f:
        pairs = list(csv.DictReader(f, delimiter="\t"))
    if len(pairs) != 32 or len({item["fragment"] for item in pairs}) != 32:
        raise ValueError("Unexpected fragment inventory")
    for row in pairs:
        donor = units[row["fragment"]]
        group(donor, units[row["unit"]], donor.stem.startswith("stpl_"))
