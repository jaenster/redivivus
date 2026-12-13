"""Build the D2Hell routines in the gaps between audited functions.

All inputs are translated sources or the C++ files in this directory.
Edit copies only. The original developer-facing function census stays
unchanged by these additional contributions.
"""

import os
from pathlib import Path

import coff
from build import CACHE, run

HERE = Path(__file__).resolve().parent
UNIT = "Source/D2Hell/D2HellRoot"


def source():
    # Restore the three dialog return values, the caption pointer used by
    # the adjacent helper and the nested GetCurrentProcess call. All three
    # return types currently read void in the translated declarations.
    root = CACHE / "src/Source/D2Hell"
    hdr = (CACHE / "src") / "Source/D2Hell/D2HellRoot.h"
    txt = (root / "D2HellRoot.cpp").read_text("latin1")
    decl = hdr.read_text("latin1")
    for sig in (
        "__fastcall FaultFormatAndShowError(",
        "__fastcall FaultShowErrorAndTerminate(",
        "FaultShowFormattedError(",
    ):
        decl = decl.replace("void " + sig, "int " + sig)
        txt = txt.replace("void " + sig, "int " + sig)
    txt = txt.replace('"Source/D2Hell/D2HellRoot.h"', '"D2HellRoot.h"')
    txt = txt.replace(
        "    UINT uExitCode = -1;\n    HANDLE hProcess = GetCurrentProcess();\n    /* HANDLE hProcess for TerminateProcess */ TerminateProcess(hProcess, uExitCode);",
        "    TerminateProcess(GetCurrentProcess(), -1);",
    )
    txt = txt.replace(', "Diablo 2.EXE", 0x', ", lpCaption_006cc848, 0x")
    txt = txt.replace(
        "    FaultTerminateCurrentProcess();\n}", "    FaultTerminateCurrentProcess();\n    return 0;\n}", 1
    )
    txt = txt.replace(
        "    if (nMsgBoxResult == 3) {\n      FaultTerminateCurrentProcess();\n    }",
        "    if (nMsgBoxResult == IDABORT) {\n      FaultTerminateCurrentProcess();\n      return 1;\n    }\n    return nMsgBoxResult == IDRETRY;",
    )
    txt = txt.replace(
        "    if (nMsgBoxResult != 4) {\n      FaultTerminateCurrentProcess();\n    }",
        "    if (nMsgBoxResult == IDRETRY) {\n      return 1;\n    }\n    FaultTerminateCurrentProcess();\n    return 0;",
    )
    # The same initialization occurs out of line at 00517788 and within
    # FaultRegisterErrorHandler. Reuse its source including the atexit call.
    idx = txt.index("void __fastcall FaultRegisterErrorHandler(")
    loc = txt.index("    if (!gbFaultHandlerListInitialized)", idx)
    end = txt.index("    }", loc) + 5
    txt = txt[:idx] + "void InitializeFaultHandlerList() {\n" + txt[loc:end] + "\n}\n\n" + txt[idx:]

    # Compare, CopyRows and FindLowestSetBit share the original x86
    # implementation style. Keep them together under the D2Hell flags.
    start = txt.index("BOOL __fastcall D2MemCompareBytes(")
    end = txt.index("\n}", start) + 2
    txt = txt[:start] + (HERE / "compare_bytes.inl").read_text("ascii") + txt[end:]
    txt += "\n" + (HERE / "message_list.cpp").read_text("ascii")
    return txt, decl


def compile_unit(work):
    txt, decl = source()
    base = work / (UNIT + ".cpp")
    base.parent.mkdir(parents=True, exist_ok=True)
    base.write_bytes(txt.encode("latin1"))
    base.with_suffix(".h").write_bytes(decl.encode("latin1"))
    file = base.with_suffix(".obj")
    flags = (CACHE / "obj" / (UNIT + ".flags")).read_text().split()
    run(
        [os.environ["VC8_NATIVE_CL"], "@" + str(CACHE / "cl.rsp"), *flags, "/Fo" + str(file), base],
        base.with_suffix(".log"),
        cwd=work,
    )
    obj = coff.Object(file.read_bytes())
    # VC8 emits the inline Reset methods as weak COMDATs too. Their
    # non-specialized copies are already retained by the explicit instance.
    used = obj.references()
    for at, value, section, typ, _, _ in obj.symbols():
        if section not in obj.text or value or typ != 32:
            continue
        key = obj.name(at)
        if key.startswith(("?ResetHead@", "?Reset@")) and "@UMessage@MessageList@D2Hell@" in key:
            if (at - obj.table) // 18 in used:
                raise ValueError(key)
            obj.discard(section)
    obj.write(file)
    return {UNIT: file}


def order(c):
    p = next(Path(c.args[i]) for i, _, tu in c.units if tu == "Source/D2Hell/D2HellRoot")
    b = coff.Object(p.read_bytes())
    names = [
        b.name(at)
        for at, v, s, t, _, u in b.symbols()
        if s > 0 and t == 32 and not v and not b.uint(b.headers[s - 1] + 36) & 0x800
    ]

    def symbol(prefix):
        (v,) = [n for n in names if n.startswith(prefix)]
        return v

    for key in (
        "?FaultShowErrorAndTerminate@D2Hell@",
        "?FaultFormatAndShowError@D2Hell@",
        "?FaultShowFormattedError@D2Hell@",
    ):
        ix = next(i for i, name in enumerate(c.order) if name.startswith(key))
        c.order[ix] = symbol(key)
    before = {
        "?LinkedListGetNodePointer@D2Hell@": ["?Front@?$Link@X@", "?Next@?$Link@X@", "?Reset@?$Link@X@"],
        "?LinkedListGetOffset@D2Hell@": [
            "?ResetHead@?$List@X@",
            "?Advance@MessageList@",
            "?Front@?$List@X@",
            "??0?$Link@X@",
            "??1?$Link@X@",
        ],
        "?LinkedListRemoveNode@D2Hell@": ["?Reset@?$List@X@"],
        "?TSListTMessageSourceUnlinkAll@D2Hell@": [
            "??0?$Link@UMessage@",
            "??1?$Link@UMessage@",
            "??0?$List@X@",
        ],
        "?TSListTMessageSourceClear@D2Hell@": ["??0?$List@UMessage@"],
        "?FaultRegisterErrorHandler@D2Hell@": ["?InitializeFaultHandlerList@D2Hell@"],
    }
    for key, items in before.items():
        j = c.order.index(symbol(key))
        c.order[j:j] = [symbol(x) for x in items]


# The probe uses a coarse alignment to keep all later regions stable.
# Once the directory helper is restored, the ordinary alignment fits.


def align_root(link):
    i, _, tu = next(u for u in link.units if u[2] == "Source/D2Hell/D2HellRoot")
    obj = coff.Object(Path(link.args[i]).read_bytes())
    (sec,) = [
        s
        for at, _, s, t, cl, u in obj.symbols()
        if s in obj.text and t == 32 and obj.name(at).startswith("?D2FileGetSignerOrganization@D2Hell@")
    ]
    h = obj.text[sec]
    if obj.uint(h + 36) & 0xF00000 != 0xA00000:
        raise ValueError("Unexpected probe alignment")
    obj.put(h + 36, (obj.uint(h + 36) & ~0xF00000) | 0x500000)
    link.save(i, tu, obj)
