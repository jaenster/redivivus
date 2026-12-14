"""Rebuild the crashy translation units in the combined VC8 link.

The five units are compiled from their sources as the oracle has them,
in both forms: the IL for the link and an ordinary object, from which
removed_copies takes the out-of-line inline copies. No source text is
changed. CL supplies every byte of every function. The live code is
checked as one contiguous range, including the inter-function alignment
and the error paths.
"""

import os
import struct
from pathlib import Path

import coff
from build import CACHE, run


def copies(link):
    sources = {}
    args = {}
    work = link.out / "crashy"
    work.mkdir(exist_ok=True)
    for i, unit in link.objects:
        if not unit.name.endswith(".il.obj"):
            continue
        stem = unit.name.removesuffix(".il.obj")
        if stem not in ("inspectorreport", "DebugHelp", "Module", "Logging_StackTrace", "Utils"):
            continue
        if stem == "Utils" and unit.parent.name != "win":
            continue
        tu = "3rdparty/crashy/src/" + ("" if stem == "inspectorreport" else "win/") + stem
        src = Path(link.args[i])
        cpp = (
            CACHE / "src" / (tu + ".cpp") if CACHE in src.parents else src.with_suffix("").with_suffix(".cpp")
        )
        opts = (CACHE / "obj" / (tu + ".flags")).read_text().split()
        if "/GL" not in opts or "/Y-" not in opts or stem in sources:
            raise ValueError(f"Ambiguous crashy unit {tu}")
        args[stem] = i, opts
        sources[stem] = cpp.read_bytes().decode("latin1")
    for stem, text in sources.items():
        idx, flags = args[stem]
        path = work / (stem + ".cpp")
        path.write_bytes(text.encode("latin1"))
        native = [k for k in flags if k != "/GL"] + ["/GL-", "/Gy"]
        for suffix, opts in ((".il.obj", flags), (".obj", native)):
            obj = path.with_suffix(suffix)
            run(
                [os.environ["VC8_NATIVE_CL"], "@" + str(CACHE / "cl.rsp"), *opts, "/Fo" + str(obj), path],
                obj.with_suffix(".log"),
                cwd=work,
            )
            if suffix == ".il.obj":
                link.args[idx] = str(obj)
            else:
                yield coff.Object(obj.read_bytes())


# Out-of-line copies left by /OPT:NOREF, even though all their uses were
# inlined. A global /OPT:REF would discard dozens of real game functions.
INLINE = (
    "?ReportCopyFixed@",
    "?ReportCopyBounded@",
    "_NtCurrentTeb",
    "?DEBUG_ReadDebugDirectoryEntry@",
    "?DEBUG_IsValidDosHeaderInline@",
    "?DEBUG_IsValidNtHeadersInline@",
    "?StackTraceSymbolsReady@",
    "?StackTraceFileName@",
    "??0CDbgHelpLock@NDebugHelp@crashy@_3rdparty@Fog@@QAE@P",
    "?wcsrchr@",
    "?DebuggerAttached@",
)


def removed_copies(objects):
    """Mark private inline definitions for removal before LTCG allocation.

    Supply ordinary COMDATs under their actual decorated names. VC8
    prefers these to an IL emission when using SELECT_LARGEST. These
    sections are all LNK_REMOVE. They have no live relocation graph.
    In particular, importing an external CheckPE32 would change its ABI.
    """
    found = {}
    for obj in objects:
        for at, v, s, t, c, _ in obj.symbols():
            if s not in obj.text or t != 32 or c != 2 or v:
                continue
            name = obj.name(at)
            if not name.startswith(INLINE):
                continue
            h = obj.text[s]
            if not obj.uint(h + 36) & coff.COMDAT:
                raise ValueError("Expected inline COMDAT: " + name)
            p = obj.uint(h + 20)
            found.setdefault(name, bytes(obj.data[p : p + obj.uint(h + 16)]))
    if len(found) != len(INLINE) or not all(any(k.startswith(p) for k in found) for p in INLINE):
        raise ValueError("Review the private crashy COMDAT set")
    heads = bytearray()
    sections = bytearray()
    symbols = bytearray()
    strings = bytearray()
    start = 20 + 40 * len(found)
    for j, (name, code) in enumerate(sorted(found.items()), 1):
        n = len(code)
        heads += struct.pack(
            "<8sIIIIIIHHI", b".discard", 0, 0, n, start + len(sections), 0, 0, 0, 0, 0x60501820
        )
        sections += code
        symbols += struct.pack("<8sIhHBBIHHIhB3x", b".discard", 0, j, 0, 3, 1, n, 0, 0, 0, 0, 6)
        symbols += struct.pack("<IIIhHBB", 0, 4 + len(strings), 0, j, 32, 2, 0)
        strings += name.encode("ascii") + b"\0"
    header = struct.pack("<HHIIIHH", 332, len(found), 0, start + len(sections), len(symbols) // 18, 0, 0)
    return header + heads + sections + symbols + struct.pack("<I", 4 + len(strings)) + strings


def rebuild(link):
    obj = link.out / "crashy-inline.obj"
    obj.write_bytes(removed_copies(copies(link)))
    link.args.append(str(obj))
