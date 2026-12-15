"""Discard out-of-line copies of crashy functions that VC8 expanded at every call.

The ordinary objects also supply the LTCG literals. Leave the IL inputs
of the link intact and check the linked code as one contiguous range,
including inter-function alignment and the error paths.
"""

import struct

import coff


# Out-of-line copies left by /OPT:NOREF, even though all their uses were
# inlined. A global /OPT:REF would discard dozens of real game functions.
INLINE = (
    "?ReportCopyFixed@",
    "?DEBUG_ReadDebugDirectoryEntry@",
    "?StackTraceSymbolsReady@",
    "??0CDbgHelpLock@NDebugHelp@crashy@@QAE@P",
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


def discard_inlines(link, objects):
    obj = link.out / "crashy-inline.obj"
    obj.write_bytes(removed_copies(objects))
    link.args.append(str(obj))
