"""Rebuild the crashy translation units in the combined VC8 link.

All changes are made in disposable copies. In particular, CL supplies
every byte of every function. The live code is checked as one contiguous
range, including the inter-function alignment and the error paths.
"""

import os
import struct
from pathlib import Path

import coff
from build import CACHE, run


def replace_one(text, old, new):
    if text.count(old) != 1:
        raise ValueError("Review crashy source near " + old[:72])
    return text.replace(old, new)


def lock_members(debug, stack):
    # Both classes leave the very same critical section. Use the actual
    # constructor and destructor for 00401a40/00401a60. The two wrappers
    # represent these members in the separate object audit.
    a = debug.index("LPCRITICAL_SECTION __stdcall SYSTEM_EnterCriticalSection")
    end = debug.index("\n}", debug.index("void __stdcall LeaveCriticalSection_System()", a)) + 2
    debug = debug[:a] + debug[end:]
    a = stack.index("namespace {\nclass CStackTraceLock")
    end = stack.index("} // namespace", a)
    cls = stack[a + len("namespace {\n") : end].replace("CStackTraceLock", "CDbgHelpLock")
    stack = (stack[:a] + cls + stack[end + len("} // namespace") :]).replace(
        "CStackTraceLock", "CDbgHelpLock"
    )
    a = debug.index("class CDbgHelpLock")
    debug = debug[:a] + cls + debug[debug.index("};", a) + 2 :]
    return debug, stack


def exception_order(debug, stack):
    # The linker's unwind order depends on the pre-inlining call graph.
    # Use the availability check for all three DbgHelp lookups.
    a = stack.index("__declspec(noinline) bool __stdcall GetAddressModule(")
    b = stack.index("D2_FORCEINLINE bool StackTraceSymbolsReady()")
    end = stack.index("\n}", b) + 2
    stack = stack[:a] + stack[b:end] + "\n\n" + stack[a:b] + stack[end:]
    checks = "(Debug::hDbgHelpDll || LoadLibrary()) && (bDebugSymbolsInitialized || LoadSymbols())"
    if stack.count(checks) != 2:
        raise ValueError("Review DbgHelp lookups")
    stack = stack.replace(checks, "StackTraceSymbolsReady()")
    # The debugger query precedes the first SEH scope. A separate query
    # puts that scope after the three independent lock users in .xdata.
    call = "BOOL bDebuggerPresent = ::IsDebuggerPresent();"
    helper = "inline BOOL DebuggerAttached() { return ::IsDebuggerPresent(); }\n\n"
    if debug.count(call) != 2:
        raise RuntimeError("debugger checks changed")
    debug = debug.replace(call, "BOOL bDebuggerPresent = DebuggerAttached();")
    head = "void __stdcall DebuggerSetThreadName() {"
    return replace_one(debug, head, helper + head), stack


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
    for name in ("inspectorreport", "Module"):
        sources[name] = sources[name].replace("static __forceinline ", "__forceinline ")
    stack = sources["Logging_StackTrace"].replace("static D2_FORCEINLINE ", "D2_FORCEINLINE ")
    debug, stack = lock_members(sources["DebugHelp"], stack)
    sources["DebugHelp"], sources["Logging_StackTrace"] = exception_order(debug, stack)
    # Pass the Windows wide-character arrays directly to _wfopen.
    wide = "uint16_t wszPath[260];\n    uint16_t wszMode[32];"
    sources["Utils"] = replace_one(sources["Utils"], wide, wide.replace("uint16_t", "WCHAR"))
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
    for prefix, member in [
        ("?SYSTEM_EnterCriticalSection@", "??0"),
        ("?LeaveCriticalSection_System@", "??1"),
    ]:
        pos = next(i for i, k in enumerate(link.order) if k.startswith(prefix))
        link.order[pos] = member + "CDbgHelpLock@NDebugHelp@crashy@_3rdparty@Fog@@QAE@XZ"
