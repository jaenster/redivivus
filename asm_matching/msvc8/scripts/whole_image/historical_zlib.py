"""Compile the upstream C release with VC8 and check it against the nine ordered Storm objects.

These are alternate inputs for the whole-image experiment only. Keep the
project's tables and decorated names. Five extra one-byte project functions
have no counterpart in the C sources.
"""

import os
import struct
import tarfile
from collections import defaultdict
from pathlib import Path

import build
import coff
import compare
import contributions
import dcl_archive


def sources(archive, folder):
    """Read only regular source files out of the previously hash-checked tarball."""
    folder.mkdir(exist_ok=True)
    files = {
        p.name: p.read_bytes() for p in (build.REPO / "3rdparty/zlib").iterdir() if p.suffix in (".c", ".h")
    }
    if len(files) != 16:
        raise ValueError("Unexpected project zlib inventory")
    with tarfile.open(archive, mode="r:gz") as tar:
        for name in sorted(set(files) | {"deflate.c", "trees.c", "deflate.h", "trees.h"}):
            item = tar.getmember("zlib-1.2.8/" + name)
            if not item.isreg():
                raise ValueError(f"Expected zlib source: {name}")
            with tar.extractfile(item) as f:
                data = f.read()
            if name in files and data != files[name]:
                raise ValueError(f"Project and archived zlib disagree on {name}")
            (folder / name).write_bytes(data)


def compile_unit(name, work):
    source = work / "src" / (name + ".c")
    output = work / (name + ".obj")
    build.run(
        [
            os.environ["VC8_NATIVE_CL"],
            "/nologo",
            "/c",
            "/MT",
            "/W1",
            "/Z7",
            "/O2",
            "/Oy-",
            "/Ob2",
            "/GS",
            "/Gy",
            "/DWIN32",
            "/DNDEBUG",
            "/D_WINDOWS",
            "/Gr",
            "/Fo" + str(output),
            source,
        ],
        output.with_suffix(".log"),
        cwd=work,
    )
    return coff.Object(output.read_bytes())


def functions(obj):
    result = {}
    for i, value, s, t, _, aux in obj.symbols():
        if t == 32 and s in obj.text and not aux and not value:
            if s in result:
                raise ValueError(f"Multiple labels for {obj.name(i)}")
            result[s] = obj.name(i)
    if len(set(result.values())) != len(result):
        raise ValueError("Duplicate zlib function name")
    return {k: s for s, k in result.items()}


def cname(name):
    if name.startswith("@"):
        return name[1:].rsplit("@", 1)[0]
    return name.removeprefix("_")


def refs(obj, section):
    h = obj.headers[section - 1]
    for j, (offset, index, kind) in enumerate(contributions.relocation_list(obj, h)):
        sym = obj.table + 18 * index
        addend = obj.uint(obj.uint(h + 20) + offset)
        value, owner, _, storage = struct.unpack_from("<IhHB", obj.data, sym + 8)
        yield offset, (kind, obj.name(sym), addend, value, owner, storage, obj.uint(h + 24) + 10 * j + 4)


def body(obj, section):
    h = obj.headers[section - 1]
    start, size = obj.uint(h + 20), obj.uint(h + 16)
    code = bytearray(obj.data[start : start + size])
    for off, _ in refs(obj, section):
        code[off : off + 4] = bytes(4)
    return code


def pair_functions(unit, rows, old, new):
    before = functions(old)
    after = functions(new)
    names = {cname(n): n for n in after}
    if len(names) != len(after):
        raise ValueError(f"Ambiguous C names in {unit}")
    pairs = {}
    keep = set()
    for row in rows:
        name = row["name"].split("::")[-1]
        key = row["symbol"] if row["symbol"] in before else "_r" + row["start"].lstrip("0")
        section = before.pop(key)
        if name not in names:
            if unit != "trees" or body(old, section) != b"\xc3":
                raise ValueError(f"Missing C function {unit}:{name}")
            keep.add(name)
            continue
        symbol = names.pop(name)
        pairs[after[symbol]] = (key, section, symbol)
    extra = {f"tr_static_init{i}" for i in range(2, 7)} if unit == "trees" else set()
    if before or names or keep != extra:
        raise ValueError(f"Unexpected functions in {unit}")
    return pairs


def targets(old, new, pairs):
    choices = defaultdict(set)
    for source, (label, ordered, _) in pairs.items():
        previous = dict(refs(old, ordered))
        if body(new, source) != body(old, ordered):
            raise ValueError(f"Different instruction bytes in {label}")
        for off, (t, name, add, value, owner, _, _) in refs(new, source):
            kind, target, prior, oldvalue, oldowner, storage, _ = previous.pop(off)
            if kind != t:
                raise ValueError(f"Different relocation type in {label} at {off:#x}")
            if owner in pairs:
                if oldowner != pairs[owner][1] or value + add != oldvalue + prior:
                    raise ValueError(f"Different internal target in {label} at {off:#x}")
            else:
                if oldowner in old.text:
                    raise ValueError(f"Unexpected reference into code at {label}+{off:#x}")
                choices[name, owner > 0].add((target, (prior - add) & 0xFFFFFFFF, storage))
        if previous:
            raise ValueError(f"Extra references in {label}")
    # Upstream sees one 8 KiB array. The project has eight consecutive
    # 1 KiB tables. Use the first one for all references with C addends.
    for key, options in choices.items():
        name, _ = key
        if name == "_crc_table":
            if len(options) != 8 or {delta for _, delta, _ in options} != {
                (-1024 * i) & 0xFFFFFFFF for i in range(8)
            }:
                raise ValueError("Different crc_table partition")
            options = {x for x in options if x[0] == "_gdwCrc32Table0"}
        ((target, delta, storage),) = options
        if delta != (116 if name == "_bl_order" else 0):
            raise ValueError(f"Unknown table subobject {name}+{delta}")
        yield key, (target, delta, storage)


def omit(obj, section):
    # VC8 diagnoses mismatched section flags even on unused contributions.
    # Keep buckets separate by their actual characteristics.
    obj.discard(section)
    h = obj.headers[section - 1]
    obj.data[h : h + 8] = f"{obj.uint(h + 36):08x}".encode("ascii")


def bind(unit, old, new, pairs):
    """Translate symbols and relocation indices. Never adjust a code addend."""
    redirect = dict(targets(old, new, pairs))
    replaced = {section for _, section, _ in pairs.values()}
    for at, value, section, typ, storage, aux in list(new.symbols()):
        if section in pairs and not value and typ == 32 and not aux:
            label, _, symbol = pairs[section]
            if symbol != new.name(at):
                raise ValueError("Unexpected C definition")
            dcl_archive.rename(new, at, label)
            new.data[at + 16] = 2
        elif section > 0 and section not in pairs and storage == 2:
            new.data[at + 16] = 3
    aliases = {}
    imports = {}
    for section in pairs:
        for _, (_, name, _, _, owner, _, index) in refs(new, section):
            if owner in pairs:
                continue
            target, delta, storage = redirect[name, owner > 0]
            if storage != 2 or delta:
                if (target, delta) not in aliases:
                    ((value, s),) = [
                        (v, s)
                        for i, v, s, _, _, aux in old.symbols()
                        if not aux and s > 0 and old.name(i) == target
                    ]
                    if s in replaced or value + delta >= old.uint(old.headers[s - 1] + 16):
                        raise ValueError(f"Invalid table alias {target}")
                    label = f"_zc_{unit}_{len(aliases)}"
                    old.external(label, s, value + delta)
                    aliases[target, delta] = label
                target = aliases[target, delta]
            if target not in imports:
                imports[target] = new.external(target)
            new.put(index, imports[target])
    for i, _, s, _, c, _ in list(new.symbols()):
        name = new.name(i)
        if s == 0 and c == 2 and (name, False) in redirect:
            target, _, _ = redirect[name, False]
            if name != target:
                dcl_archive.rename(new, i, target)
    for section in range(1, len(new.headers) + 1):
        if section not in pairs:
            omit(new, section)
    # References from existing data tables to the replaced functions.
    exported = {}
    for s, h in enumerate(old.headers, 1):
        if s in replaced or old.data[h : h + 6] == b".debug" or old.uint(h + 36) & 0x800:
            continue
        for _, (_, name, _, _, owner, _, index) in refs(old, s):
            if owner in replaced:
                if name not in exported:
                    exported[name] = old.external(name)
                old.put(index, exported[name])
    for at, value, s, typ, c, _ in list(old.symbols()):
        if s in replaced and c == 2:
            if typ != 32 or value:
                raise ValueError(f"Unknown zlib code label {old.name(at)}")
            old.data[at + 16] = 3
    for s, h in enumerate(old.headers, 1):
        if s in replaced or old.data[h : h + 6] == b".debug":
            omit(old, s)
    if new.code() != new.original or old.code() != old.original:
        raise ValueError(f"Modified instructions in {unit}")


NOTICES = {
    "deflate": {
        "_deflate_copyright": "?deflate_copyright@deflate@zlib@_3rdparty@Storm@@3QBDB",
        "?my_version@?1??deflateInit2_@@9@9": "?my_version@deflate@zlib@_3rdparty@Storm@@3QBDB",
    },
    "inftrees": {"_inflate_copyright": "?inflate_copyright@inftrees@zlib@_3rdparty@Storm@@3QBDB"},
}


def notice(obj, symbol):
    ((value, s),) = [
        (v, s) for i, v, s, _, _, aux in obj.symbols() if not aux and s > 0 and obj.name(i) == symbol
    ]
    start = obj.uint(obj.headers[s - 1] + 20) + value
    return bytes(obj.data[start : obj.data.index(0, start) + 1])


def notices(unit, new):
    """Require the tree's notices to be what the C compile emits."""
    if unit not in NOTICES:
        return 0
    tree = coff.Object((build.CACHE / "obj" / ("Source/Storm/3rdparty/zlib/" + unit + ".obj")).read_bytes())
    for symbol, key in NOTICES[unit].items():
        if notice(new, symbol) != notice(tree, key):
            raise ValueError(f"The C compile disagrees with the notice {key}")
    return len(NOTICES[unit])


def replace(args, dest, inputs):
    folder = dest / "zlib"
    folder.mkdir(exist_ok=True)
    sources(inputs / "zlib-1.2.8.tar.gz", folder / "src")
    byunit = defaultdict(list)
    for row in compare.evidence("funcmap"):
        if "/zlib/" in row["tu"]:
            byunit[row["tu"].split("/")[-1]].append(row)
    totals = {}
    checked = 0
    for unit, rows in byunit.items():
        (path,) = [Path(arg) for arg in args if Path(arg).name == unit + ".obj"]
        old = coff.Object(path.read_bytes())
        new = compile_unit(unit, folder)
        checked += notices(unit, new)
        pairs = pair_functions(unit, rows, old, new)
        totals[unit] = len(pairs)
        bind(unit, old, new, pairs)
        output = folder / ("zc_" + unit + ".obj")
        replaced = []
        if unit == "trees":
            tables = folder / "project" / path.name
            old.write(tables)
            replaced.append(str(tables))
        if unit in ("trees", "adler32"):
            new.write(output)
        else:
            output.write_bytes(contributions.attach(bytes(new.data), bytes(old.data)))
        replaced.append(str(output))
        index = args.index(str(path))
        args[index : index + 1] = replaced
    if len(totals) != 9 or sum(totals.values()) != 87 or checked != 3:
        raise ValueError(f"Unexpected C function inventory {totals}")
    return totals
