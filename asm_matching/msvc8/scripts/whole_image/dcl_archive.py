"""Optional matching x86 PKWARE archive supplied locally by the builder.

Use the member functions in place of the VC8 equivalents, with the same
compiled tables and C++ call sites. No part of the reference is a linker
input here. Check the existing instructions, types of references, targets
and addends before allowing an archive into the local diagnostic build.
"""

import csv
import hashlib
import os
import struct
from pathlib import Path

import coff
import pkware
from build import run, response
from compare import evidence, reference, relocations
from unwind import fingerprint


def members(path):
    wanted = {row["object"] for row in evidence("prebuilt")}
    files = {}
    for name, payload in coff.archive(path):
        if name not in wanted:
            continue
        if name in files:
            raise ValueError(f"Ambiguous {name} in {path}")
        files[name] = coff.Object(payload)
    if files.keys() != wanted:
        raise ValueError(f"{path} must contain both {sorted(wanted)}")
    return files


def rename(obj, at, name):
    """Extend just the COFF string table. Symbol numbers stay stable."""
    table = obj.table + obj.count * 18
    size = obj.uint(table)
    if table + size != len(obj.data):
        raise ValueError("Unrecognized COFF string table")
    obj.data.extend(name.encode("ascii") + b"\0")
    obj.put(table, len(obj.data) - table)
    struct.pack_into("<II", obj.data, at, 0, size)


def definitions(obj, names):
    sections = {}
    for at, value, sec, _, storage, _ in obj.symbols():
        name = obj.name(at)
        if value or sec not in obj.text or name not in names:
            continue
        if sec in sections or storage not in (2, 3):
            raise ValueError(f"Unexpected COFF definition for {name}")
        sections[sec] = (at, names[name])
    if (
        len(sections) != len(names)
        or sections.keys() != obj.text.keys()
        or {key for _, key in sections.values()} != set(names.values())
    ):
        raise ValueError("Expected the eight separate .text sections of each original DCL member")
    return sections


def table_at(obj, at, tables):
    """Identify the member's data label by its own compiled initializer."""
    off, sec = struct.unpack_from("<Ih", obj.data, at + 8)
    if not 1 <= sec <= len(obj.headers) or sec in obj.text:
        raise ValueError(f"Invalid definition of {obj.name(at)}")
    header = obj.headers[sec - 1]
    start = obj.uint(header + 20)
    size = obj.uint(header + 16)
    if not start or off >= size or start + size > len(obj.data):
        raise ValueError(f"Unbacked DCL data at {obj.name(at)}")
    data = bytes(obj.data[start + off : start + size])
    matches = [name for name, raw in tables.items() if raw and data.startswith(raw)]
    if len(matches) != 1:
        raise ValueError(f"Ambiguous or unknown DCL table at {obj.name(at)}")
    return matches[0]


def bind(obj, names, tables):
    """Give the eight existing COMDATs their C++ order keys.

    No instructions or relocation fields in .text are changed. A local
    reference to a table becomes an undefined reference to the corresponding
    VC8 table. The original COFF addends remain part of the byte check.
    """
    sections = definitions(obj, names)
    externals = {}
    for sec, (at, key) in sections.items():
        h = obj.text[sec]
        flags = obj.uint(h + 36)
        if not flags & coff.COMDAT or not flags & 0x20:
            raise ValueError(f"Expected a code COMDAT for {key}")
        obj.put(h + 36, (flags & ~0xF00000) | 0x500000)
        rename(obj, at, key)
        struct.pack_into("<HB", obj.data, at + 14, 32, 2)
    for sec in sections:
        h = obj.text[sec]
        for i in range(obj.uint(h + 32) & 65535):
            rel = obj.uint(h + 24) + i * 10
            pos, idx, kind = struct.unpack_from("<IIH", obj.data, rel)
            if idx >= obj.count or pos + 4 > obj.uint(h + 16):
                raise ValueError("Out-of-bounds DCL relocation")
            target = obj.table + 18 * idx
            if kind == 6:  # DIR32
                key = table_at(obj, target, tables)
                if key not in externals:
                    externals[key] = obj.external(key)
                obj.put(rel + 4, externals[key])
            elif kind == 20:  # REL32, to an entry in this member
                value, other = struct.unpack_from("<Ih", obj.data, target + 8)
                if value or (other and other not in sections):
                    raise ValueError(f"Unknown DCL call to {obj.name(target)}")
                if other:
                    obj.put(rel + 4, (sections[other][0] - obj.table) // 18)
            else:
                raise ValueError(f"Unsupported DCL relocation {kind}")
    # Use only the code. In particular, omit old default-library directives,
    # debug sections, and the data we just identified in the project.
    for sec, h in enumerate(obj.headers, 1):
        if sec not in sections:
            obj.discard(sec)
            # Keep incompatible section characteristics in distinct
            # namespaces, even on sections marked for removal.
            obj.data[h : h + 8] = f"{obj.uint(h + 36):08x}".encode("ascii")
    # LINK still checks an external definition on a discarded section.
    # Keep such labels local so two members cannot define a table twice.
    for at, _, sec, _, cls, _ in obj.symbols():
        if sec > 0 and sec not in sections and cls == 2:
            obj.data[at + 16] = 3
    if obj.original != obj.code():
        raise ValueError("DCL member text changed")
    return {key: fingerprint(obj, s) for s, (_, key) in sections.items()}


def validate(contents, addresses, limits, original, fixups):
    """Resolve each member in memory for comparison only. LINK resolves
    the original relocation records again when it produces the image.
    """
    for key, (body, refs) in contents.items():
        start = addresses[key]
        if len(body) != limits[start] - start:
            raise ValueError(f"Wrong DCL size at {start:08x}: {len(body)} bytes")
        staged = bytearray(body)
        cells = set()
        last = 0
        for pos, kind, target in refs:
            if pos < last or pos + 4 > len(body) or kind not in (6, 20):
                raise ValueError(f"Unexpected reference at {start + pos:08x}")
            last = pos + 4
            if target not in addresses:
                raise ValueError(f"Unknown DCL target {target}")
            value = addresses[target] + struct.unpack_from("<I", body, pos)[0]
            if kind == 20:
                value -= start + pos + 4
            else:
                cells.add(start + pos)
            struct.pack_into("<I", staged, pos, value & 0xFFFFFFFF)
        if cells != {addr for addr in fixups if start <= addr < limits[start]}:
            raise ValueError(f"Wrong DCL fixups at {start:08x}")
        if staged != original.get_data(start - 0x400000, len(body)):
            raise ValueError(f"Library differs from the original DCL at {start:08x}")


def names_by_member():
    keys = {va: name for name, va in pkware.functions().items()}
    names = {}
    for row in evidence("prebuilt"):
        member = row["object"]
        names.setdefault(member, {})[row["symbol"]] = keys[int(row["start"], 16)]
    return names


def inputs(directory):
    """Read exactly the compiled tables used by this particular native link."""
    args = [line.strip('"') for line in (directory / "link.rsp").read_text("ascii").splitlines()]
    groups = {}
    for i, arg in enumerate(args):
        if arg.lower().endswith(".obj"):
            path = Path(arg)
            if path.parent.name.lower() == "pkware" and path.stem in pkware.GROUPS:
                if path.stem in groups:
                    raise ValueError(f"Duplicate input for {path.stem}")
                groups[path.stem] = (i, path)
    if groups.keys() != pkware.GROUPS.keys():
        raise ValueError("Run the VC8 whole-image build before the optional archive link")
    return args, groups


def tables(directory, groups):
    with (directory.parent / "probes/initialized/parts.tsv").open(encoding="latin1") as f:
        expected = {
            r["order_key"]: int(r["target"], 16)
            for r in csv.DictReader(f, delimiter="\t")
            if 0x74B618 <= int(r["target"], 16) < 0x74BE60
        }
    if len(expected) != 16:
        raise ValueError("Unexpected set of compression tables")
    by_group = {}
    by_member = {"explode.obj": {}, "implode.obj": {}}
    for group, (_, path) in groups.items():
        obj = coff.Object(path.read_bytes())
        for at, v, s, _, storage, _ in obj.symbols():
            if v or s <= 0 or storage != 2:
                continue
            name = obj.name(at)
            if name not in expected:
                continue
            h = obj.headers[s - 1]
            if obj.data[h : h + 5] != b".data" or obj.uint(h + 32) & 65535:
                raise ValueError(f"Expected a literal DCL table at {name}")
            raw, _ = fingerprint(obj, s)
            who = "explode.obj" if expected[name] < 0x74BAB0 else "implode.obj"
            if name in by_member[who]:
                raise ValueError(f"Duplicate DCL table {name}")
            by_group.setdefault(group, []).append((name, raw, obj.uint(h + 36)))
            by_member[who][name] = raw
    if set().union(*by_member.values()) != set(expected):
        raise ValueError("Incomplete compiler table set")
    return expected, by_member, by_group


def prepare(path, directory):
    args, groups = inputs(directory)
    addresses, initializers, _ = tables(directory, groups)
    addresses.update(pkware.functions())
    names = names_by_member()
    lib = members(path)
    contents = {}
    for name, obj in lib.items():
        contents.update(bind(obj, names[name], initializers[name]))
    limits = {
        int(row["start"], 16): int(row["end"], 16)
        for row in evidence("audit")
        if 0x6B01B0 <= int(row["start"], 16) < 0x6B1344
    }
    _, original = reference()
    sites = {r + 0x400000 for r in relocations(original) if 0x2B01B0 <= r < 0x2B1344}
    validate(contents, addresses, limits, original, sites)
    return args, groups, initializers, lib


def table_object(records):
    """Preserve even the first table's alignment at the block boundary."""
    import metadata

    obj = metadata.pack([(name, b".data", raw, []) for name, raw, _ in records])
    for h, (_, _, flags) in zip(obj.headers, records, strict=True):
        if flags & ~0xF00000 != obj.uint(h + 36) & ~0xF00000:
            raise ValueError("Unexpected table section characteristics")
        obj.put(h + 36, flags)
    return obj


def source_tables(path, expected):
    """Take only the table definitions from a single ordinary VC8 object."""
    import records

    obj = coff.Object(path.read_bytes())
    for key, raw in expected.items():
        sec = records.section_for(obj, key)
        hdr = obj.headers[sec - 1]
        if obj.data[hdr : hdr + 5] != b".data" or obj.uint(hdr + 32) & 65535:
            raise ValueError(f"Not a literal table: {key}")
        # The initialized probe leaves room for the two library notices.
        # The final layout already has the notices as separate contributions.
        obj.trim_zeros(sec, len(raw))
        if fingerprint(obj, sec)[0] != raw:
            raise ValueError(f"Changed compression table {key}")
    for sec in obj.text:
        obj.discard(sec)
    for at, _, sec, _, storage, _ in obj.symbols():
        if sec in obj.text and storage == 2:
            obj.data[at + 16] = 3
    return obj


def replace(args, groups, tables_by_member, lib, out, base):
    """Link code from the two archive members and tables from their two project units."""
    objdir = out / "pkware"
    source = base.parent / "probes/initialized/obj" / pkware.SOURCE
    paths = []
    for member, obj in sorted(lib.items()):
        dest = objdir / member
        obj.write(dest)
        paths.append(dest)
        data = source_tables(source / member, tables_by_member[member])
        dest = objdir / (Path(member).stem + "-tables.obj")
        data.write(dest)
        paths.append(dest)
    indices = sorted(idx for idx, _ in groups.values())
    if len(indices) != 5 or len(paths) != 4:
        raise ValueError("Unexpected compression input count")
    for i, path in zip(indices[:-1], paths, strict=True):
        args[i] = str(path)
    del args[indices[-1]]
    return paths


def relink(args, dest):
    """Use the same VC8 command line apart from the replacement members."""
    import debug_directory

    dest.mkdir(parents=True, exist_ok=True)
    debug_directory.fresh_pdb(dest)
    linker = Path(os.environ["VC8_NATIVE_CL"]).with_name("link.exe")
    log = run([linker, response(dest / "link.rsp", args)], dest / "link.log", cwd=dest)
    if "warning LNK" in log:
        raise ValueError(f"Unexpected archive link warning in {dest / 'link.log'}")
    pkware.verify(dest)


def link_archive(path, out):
    """Relink in a separate output tree. The verified VC8 build stays intact."""
    import compare
    import debug_directory
    import layout
    import package_resources
    from types import SimpleNamespace

    base = out / "layout"
    args, groups, table_data, lib = prepare(path, base)
    root = out / "with-archive"
    dest = root / "layout"
    replace(args, groups, table_data, lib, dest, base)
    print("Linking two cdecl archive members with 15 tables from the two VC8 project objects")
    relink(args, dest)
    raw = (dest / "Game.exe").read_bytes()
    built = compare.read_pe(raw)
    _, original = reference()
    report = compare.compare(dest)
    debug_directory.verify(SimpleNamespace(out=dest), original, built)
    layout.verify_result(report, original, built)
    if built.get_data(0x2B01B0, 4500) != original.get_data(0x2B01B0, 4500):
        raise ValueError("Linked DCL contributions or padding differ")
    compare.require_exact_sections(report, ".text", ".reloc")
    if relocations(original) != relocations(built):
        raise ValueError("DCL placement changed the relocation set")
    package_resources.main(root)
    (root / "archive.sha256").write_text(
        hashlib.sha256(path.read_bytes()).hexdigest() + "\n", encoding="ascii"
    )


if __name__ == "__main__":
    import argparse
    from compare import OUTPUT

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path, help="Local licensed x86 IMPLODE.LIB")
    parser.add_argument("--out", type=Path, default=OUTPUT, help="Existing whole-image build directory")
    options = parser.parse_args()
    link_archive(options.library.resolve(), options.out.resolve())
