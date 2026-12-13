"""Build the sixteen library functions in their own address ranges.

This is the C++ control for the optional archive link in dcl_archive.py.
These VC8 translations retain both private lmemcpy contributions and use
the project's static tables. Matching boundaries does not imply matching
instructions. The ordinary oracle and source tree are left untouched.
"""

import csv
import os
import re
from collections import defaultdict
from pathlib import Path

import coff
import initialized
from build import CACHE, run
from compare import evidence, function_map

SOURCE = "Source/Storm/3rdparty/PKWARE"
BODIES = Path(__file__).with_suffix(".inl")
# Group functions with the same frame and optimization settings. The
# two stream directions use independent lmemcpy implementations.
GROUPS = {
    "explode": ("/O2 /Oy", {"explode": "Expand DecodeLit DecodeDist WasteBits GenAscTabs"}),
    "decode_tables": ("/O1 /Oy /Oi", {"explode": "GenDecodeTabs lmemcpy", "implode": "lmemcpy"}),
    "implode": ("/O1 /Oy-", {"implode": "implode OutputBits"}),
    "streams": ("/O2 /Oy-", {"explode": "explode", "implode": "FlushBuf SortBuffer"}),
    "buffer": ("/O2 /Oy", {"implode": "lmemset WriteCmpData FindRep"}),
}


def wide(symbol):
    """The old library returns a status in EAX and writes all 32 bits.
    Change the function declaration in the layout build along with both
    callers. Only the mangled return type of explode changes.
    """
    if symbol.startswith("?explode@0PKWARE@"):
        return symbol.replace("@@YAEP6A", "@@YAIP6A")
    return symbol


def headers(path):
    for stem in (SOURCE + "/explode", "Source/Storm/Storm"):
        header = stem + ".h"
        text = (CACHE / "src" / header).read_bytes()
        if text.count(b"uint8_t explode(") != 1:
            raise ValueError(f"Check the current explode declaration in {header}")
        dest = path / header
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(text.replace(b"uint8_t explode(", b"uint32_t explode("))


def check_caller(tu, file):
    from unwind import fingerprint

    def entries(path):
        obj = coff.Object(path.read_bytes())
        for at, v, sec, ty, _, _ in obj.symbols():
            if not v and sec in obj.text and ty == 32:
                yield obj.name(at), fingerprint(obj, sec)

    original = dict(entries(CACHE / "obj" / (tu + ".obj")))
    current = dict(entries(file))
    count = 0
    for label, (raw, refs) in original.items():
        count += sum(name != wide(name) for _, _, name in refs)
        if current.pop(label) != (raw, tuple((off, kind, wide(name)) for off, kind, name in refs)):
            raise ValueError(f"The new declaration changed {label}")
    if count != 1 or current:
        raise ValueError(f"Review callers of explode in {tu}")


def probe(path):
    headers(path)
    units = {}
    for tu in ("Source/Storm/Source/SComp", "Source/Storm/Source/SFile", SOURCE + "/explode"):
        cpp = path / (tu + ".cpp")
        cpp.parent.mkdir(parents=True, exist_ok=True)
        raw = (CACHE / "src" / (tu + ".cpp")).read_bytes()
        cpp.write_bytes(raw.replace(b"uint8_t explode(", b"uint32_t explode("))
        obj = cpp.with_suffix(".obj")
        flags = (CACHE / "obj" / (tu + ".flags")).read_text().split()
        run(
            [
                os.environ["VC8_NATIVE_CL"],
                "/I" + str(path),
                "@" + str(CACHE / "cl.rsp"),
                *flags,
                "/Fo" + str(obj),
                cpp,
            ],
            cpp.with_suffix(".log"),
            cwd=path,
        )
        if tu != SOURCE + "/explode":
            check_caller(tu, obj)
        units[tu] = obj
    return units


def functions():
    expected = {f"{SOURCE}/{stem}" for stem in ("explode", "implode")}
    addresses = {wide(r["symbol"]): int(r["start"], 16) for r in evidence("funcmap") if r["tu"] in expected}
    if len(addresses) != 16 or len(set(addresses.values())) != 16:
        raise ValueError("Expected sixteen separate compression functions")
    return addresses


def definitions(source):
    for match in re.finditer(r"^(?:static inline )?(?:void|int|uint32_t|uint8_t|BOOL) (\w+)\(", source, re.M):
        start = match.start()
        yield match[1], source[start : source.index("\n}\n", start) + 2]


def find_rep(source):
    """Keep the two loops in the translation but use the current chain
    index in both. There are 8,708 entries, so the index fits in its
    table's 16-bit type. A failure link of -1 means the empty prefix.
    """
    limit = "(uintptr_t)(pbSrcPos - pCmpState->work_buff - pCmpState->dsize_bytes + 1)"
    hash_expr = "(uint32_t)pbSrcPos[1] * 5 + (uint32_t)*pbSrcPos * 4"
    edits = (
        (
            "    uint32_t nNextHashIdx;",
            "    const uint32_t nMin = (uint32_t)(pbSrcPos - pCmpState->work_buff) - pCmpState->dsize_bytes + 1;",
            1,
        ),
        ("(uintptr_t)*pChainLinkEntry < " + limit, "*pChainLinkEntry < nMin", 2),
        (hash_expr, "nHash", 2),
        (
            "    uint32_t nHashIdx = (uint32_t)pCmpState->",
            "    const uint32_t nHash = pbSrcPos[1] * 5 + pbSrcPos[0] * 4;\n    uint16_t nHashIdx = pCmpState->",
            1,
        ),
        ("= (uint16_t)nHashIdx;", "= nHashIdx;", 1),
        (
            "((uint32_t)pCmpState->phash_offs[nHashIdx] + nCandidateLen)",
            "*pChainLinkEntry + nCandidateLen",
            1,
        ),
        ("(int)(short int)pCmpState->offs09BC", "(int16_t)pCmpState->offs09BC", 1),
        ("uint16_t nKmpFailure;", "int16_t nKmpFailure;", 1),
        ("short int nKmpPos;", "int nKmpPos;", 1),
        ("(short int)nKmpFailure", "nKmpFailure", 4),
        (
            "nKmpFailure = pCmpState->offs09BC[nKmpFailure] , nKmpFailure == 0xffff)",
            "nKmpFailure = (int16_t)pCmpState->offs09BC[nKmpFailure]) == -1",
            2,
        ),
        ("              nNextHashIdx = nHashIdx;\n", "", 1),
        ("                nHashIdx = nNextHashIdx;\n", "", 3),
        ("nNextHashIdx = nHashIdx + 1;", "++nHashIdx;", 1),
        ("pCmpState->phash_offs + (nHashIdx + 1);", "pCmpState->phash_offs + nHashIdx;", 1),
        ("        nBestLen = 0;\n        return nBestLen;", "        return 0;", 1),
    )
    for old, new, count in edits:
        if source.count(old) != count:
            raise ValueError(f"Review the FindRep translation near {old!r}")
        source = source.replace(old, new)
    return source


def sources():
    files = {}
    changes = dict(definitions(BODIES.read_text("ascii")))
    copy_word = changes.pop("lmemcpy")
    changes["GenAscTabs"] = changes.pop("FillCodes") + "\n\n" + changes["GenAscTabs"]
    changes["WriteCmpData"] = BODIES.with_name("pkware_writer.inl").read_text("ascii")
    for stem in ("explode", "implode"):
        src = (CACHE / "src" / SOURCE / (stem + ".cpp")).read_text("latin1")
        header = src[: src.index("namespace Storm {")]
        bodies = dict(definitions(src))
        # The old archive had a private copy in each object.
        if "lmemcpy" not in bodies:
            raise ValueError(f"Missing lmemcpy in {stem}")
        bodies["lmemcpy"] = copy_word
        if stem == "implode":
            bodies["FindRep"] = find_rep(bodies["FindRep"])
        for name in bodies.keys() & changes.keys():
            replacement = changes.pop(name)
            original = bodies[name]
            marker = "    // DCL_TABLES"
            if "D2_STATIC_GUARD(" in original:
                if replacement.count(marker) != 1:
                    raise ValueError(f"Missing tables in {name}")
                stop = original.index("\n", original.rindex("D2_STATIC_GUARD("))
                replacement = replacement.replace(marker, original[original.index("\n") + 1 : stop])
            bodies[name] = replacement

        files[stem] = (header, bodies)
    if changes:
        raise ValueError(f"Unused replacement functions: {list(changes)}")

    for group, (flags, units) in GROUPS.items():
        includes = []
        blocks = []
        for unit, names in units.items():
            preamble, bodies = files[unit]
            if unit == "explode" and "explode" not in names.split():
                # Do not duplicate the one file-scope literal-length table.
                preamble = preamble[: preamble.index("static uint8_t gaCRT_PKWareLitLenBitsTableC")]
            includes.append(preamble)
            code = "\n\n".join(bodies.pop(n) for n in names.split())
            blocks.append(
                "\nnamespace Storm { namespace _3rdparty { namespace PKWARE { namespace "
                + unit
                + " {\n\n"
                + code
                + "\n\n}}}}\n"
            )
        yield group, flags, "".join(includes + blocks)
    for stem, (_, bodies) in files.items():
        if bodies:
            raise ValueError(f"Unassigned functions in {stem}: {list(bodies)}")


def compile_group(out, group, flags, source):
    cpp = out / (group + ".cpp")
    cpp.write_bytes(source.encode("latin1"))
    obj = cpp.with_suffix(".obj")
    run(
        [
            os.environ["VC8_NATIVE_CL"],
            "@" + str(CACHE / "cl.rsp"),
            "/Y-",
            *flags.split(),
            "/Fo" + str(obj),
            cpp,
        ],
        cpp.with_suffix(".log"),
        cwd=out,
    )
    return coff.Object(obj.read_bytes())


def place(link):
    path = link.out / "pkware"
    path.mkdir(parents=True, exist_ok=True)
    with (link.base / "parts.tsv").open(encoding="latin1") as f:
        tables = {
            row["source_symbol"]: row
            for row in csv.DictReader(f, delimiter="\t")
            if 0x74B618 <= int(row["target"], 16) < 0x74BE60
        }
    if len(tables) != 15:
        raise ValueError("Review compression table boundaries")
    headers(path)
    units = {tu: i for i, _, tu in link.units}
    expected = functions()
    for group, flags, src in sources():
        obj = compile_group(path, group, flags, src)
        tu = SOURCE + "/" + group
        parts = list(initialized.pieces(0, tu, obj, {}, defaultdict(list), {}))
        for piece in parts:
            row = tables.pop(piece.sym)
            piece.target = int(row["target"], 16)
            piece.size = int(row["span"])
            piece.name = row["order_key"]
        if parts:
            initialized.write_data(obj, parts)
            obj = coff.Object(bytes(obj.data))
        used = obj.references()
        for at, v, sec, ty, storage, _ in obj.symbols():
            if not v and sec in obj.text and ty == 32:
                name = obj.name(at)
                if storage == 3 and name.startswith(("?WriteSymbol@", "?FinishOutput@", "?FillCodes@")):
                    # All calls expanded. VC8 still emits a separate static
                    # function for each inline definition under /Z7.
                    if (at - obj.table) // 18 in used or (obj.definition(sec) - obj.table) // 18 in used:
                        raise ValueError(f"Unexpected out-of-line call to {name}")
                    obj.discard(sec)
                    continue
                address = expected.pop(name)
                if address % 16 or name not in link.order:
                    raise ValueError(f"Unexpected function alignment or order: {name}")
                h = obj.text[sec]
                # The private memory helpers have no outside dependencies.
                # Catch a compiler-generated call to the CRT, even if the
                # call happens to fit in the available space.
                if name.startswith(("?lmemset@", "?lmemcpy@")) and obj.uint(h + 32) & 65535:
                    raise ValueError(f"Unexpected references in {name}")
                # Restore 16-byte alignment without touching instructions.
                obj.put(h + 36, (obj.uint(h + 36) & ~0xF00000) | 0x500000)
        dest = path / (group + ".obj")
        obj.write(dest)
        if tu in units:
            link.args[units[tu]] = str(dest)
        else:
            link.args.append(str(dest))
    if tables or expected:
        raise ValueError(f"Missing compression symbols: {list(tables)} {list(expected)}")


def verify(directory):
    actual = function_map((directory / "Game.map").read_text("latin1"))
    for name, address in functions().items():
        if actual[name] != [address]:
            raise ValueError(f"Expected {name} at {address:#x}, found {actual[name]}")
