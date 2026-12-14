"""Place the D2Hell routines in the gaps between audited functions.

D2HellRoot.cpp defines them. The function census lists only some.
"""

from pathlib import Path

import coff
from build import CACHE

UNIT = "Source/D2Hell/D2HellRoot"
HELPERS = (
    "StringEqual",
    "IsDigit",
    "FogParseFieldValue",
    "IsSpace",
    "SkipSpace",
    "CopyToken",
    "FogFindCharInString",
    "PathDirname",
    "PathFilename",
    "TrimTrailingSlash",
)
# sFindMPQOnCd's directory helper is a private function, like its two neighbours.
PRIVATE = {0x5170E7: (UNIT, "?sGetModuleDirectory@D2Hell@@YAXPAD@Z")}


def unit_object(work):
    """Copy the unit's object without the weak inline copies of two list members."""
    file = work / (UNIT + ".obj")
    file.parent.mkdir(parents=True, exist_ok=True)
    obj = coff.Object((CACHE / "obj" / (UNIT + ".obj")).read_bytes())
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
    c.order.insert(c.order.index("r517128"), "r5170e7")
    # Ten text and path helpers follow StringLength, from 006c9a46 to 006c9b6a.
    j = c.order.index(symbol("?StringLength@D2Hell@")) + 1
    c.order[j:j] = [symbol(f"?{name}@D2Hell@") for name in HELPERS]


# The ordered link lacks the routines outside the census and uses a coarse
# alignment to keep the later regions stable. With all of them placed, the
# ordinary alignment fits.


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
