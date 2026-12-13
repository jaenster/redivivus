"""Recompile temporary translated sources and check their COFF references."""

import os
import re
import struct
from pathlib import Path

import coff
import operands
from build import CACHE, run
from compare import evidence, reference

UNITS = {"Inv": 58, "SpellSel": 86, "char": 48, "Party": 8, "SkillDesc": 8, "Waypoint": 8}
EXPRESSION = re.compile(
    r"(?<!\w)((?:Inv::)?gnPanelOffsetY)( - (?:0x[0-9a-f]+|\d+))? \+ ((?:Inv::)?ScreenSizeY)\b"
)


def references(obj):
    symbols = {(at - obj.table) // 18: obj.name(at) for at, *_ in obj.symbols()}
    for h in obj.text.values():
        for i in range(obj.uint(h + 32) & 65535):
            offset, idx, kind = struct.unpack_from("<IIH", obj.data, obj.uint(h + 24) + 10 * i)
            yield (h, offset, kind), symbols[idx]


def rewrite(text):
    """Write screen height + panel offset - inset consistently.

    Only accept whole summands in the six measured files. In particular
    a leading unary minus or multiplication would change the expression.
    """

    def height_first(match):
        before = text[: match.start()].rstrip()
        if not before.endswith((",", "=", "<", ">", "return", "+")):
            raise ValueError("Review the context of a panel coordinate")
        return match[3] + " + " + match[1] + (match[2] or "")

    return EXPRESSION.sub(height_first, text)


def compile_panels(out):
    """Check the recompiled objects before assigning private /ORDER names."""
    out.mkdir(parents=True, exist_ok=True)
    objects = []
    panels = {"Source/D2Client/UI/" + stem: n for stem, n in UNITS.items()}
    image, _ = reference()
    starts = {(r["tu"], r["symbol"]): int(r["start"], 16) for r in evidence("funcmap")}
    for tu in sorted(panels.keys() | operands.UNITS.keys()):
        original = CACHE / "obj" / (tu + ".obj")
        text = (CACHE / "src" / (tu + ".cpp")).read_bytes().decode("latin1")
        path = out / (tu + ".cpp")
        path.parent.mkdir(parents=True, exist_ok=True)
        if tu in panels:
            text = rewrite(text)
        path.write_bytes(operands.rewrite(tu, text).encode("latin1"))
        flags = original.with_suffix(".flags").read_text().split()
        target = path.with_suffix(".obj")
        run(
            [
                Path(os.environ["VC8_NATIVE_CL"]),
                "@" + str(CACHE / "cl.rsp"),
                "/Yuoracle_pch.h",
                *flags,
                "/Fo" + str(target),
                path,
            ],
            path.with_suffix(".log"),
            cwd=out,
        )
        old = coff.Object(original.read_bytes())
        new = coff.Object(target.read_bytes())
        count = panels.get(tu, 0) + operands.UNITS.get(tu, 0)
        operands.verify(tu, old, new, references(old), references(new), count, image, starts)
        objects.append((tu, target))
    names = {tu for tu, _ in objects}
    functions = {int(r["start"], 16): (r["tu"], r["symbol"]) for r in evidence("funcmap") if r["tu"] in names}
    paths, _ = coff.game_objects(objects, functions, out / "ordered")
    return {tu: path for (tu, _), path in zip(objects, paths, strict=True)}


def shared_palette(out):
    """Fold the private converter after checking its C++ body and its actual ABI.

    The private version has reversed source arguments and counts down.
    CL uses ECX for HSL and EDX for RGB in both. Recompiling the caller
    with a direct fastcall schedules the two loads in the opposite order.
    Keep the CL-generated caller, with one REL32 resolution as in fold_equal.
    """
    import hashlib

    tu = "Source/D2CMP/Draw"
    text = (CACHE / "src" / (tu + ".cpp")).read_text("latin1")

    def body(signature):
        a = text.index(signature) + len(signature)
        return text[a : text.index("\n}", a)]

    common = body("void __fastcall ConvertPaletteRGBtoHSL(D2HSLColorStrc * pHSLOut, uint8_t * pRGBIn) {")
    private = body("void DRAW_ConvertPaletteRGBtoHSLLocal(uint8_t * pRGBIn, D2HSLColorStrc * pHSLOut) {")
    up = "for (uint32_t i = 0; i < 256; ++i)"
    down = "for (uint32_t i = 256; i; --i)"
    if (
        common.count(up) != 1
        or private.replace(down, up, 1) != common
        or re.search(r"\bi\b", common.replace(up, ""))
    ):
        raise ValueError("Palette conversion loops changed")

    obj = coff.Object((CACHE / "obj" / (tu + ".obj")).read_bytes())

    def function(prefix, digest):
        ((index, h),) = [
            ((at - obj.table) // 18, obj.text[s])
            for at, v, s, t, c, u in obj.symbols()
            if not v and t == 32 and s in obj.text and obj.name(at).startswith(prefix)
        ]
        start = obj.uint(h + 20)
        if hashlib.sha256(obj.data[start : start + obj.uint(h + 16)]).hexdigest() != digest:
            raise ValueError("Review the register contract of " + prefix)
        return index, h

    # Fingerprints of the ordinary VC8 objects, before layout or relocation.
    # Both load RGB at [EDX], advance EDX by 4 and ECX by 24 per iteration
    # and return with no stack arguments. The counter is private in ESI.
    dest, shared = function(
        "?ConvertPaletteRGBtoHSL@", "40b2221b65dbcafd2e1e7769badf583ba952b01812de8cbdb0ee9153a69f99b2"
    )
    source, local = function(
        "?DRAW_ConvertPaletteRGBtoHSLLocal@",
        "1661e9e141b9686bc242d7ba2511fbf2f95ffa3984bae120cf9320d403561dc5",
    )
    _, caller = function(
        "?BuildAllPaletteTables@", "39306e648a0b23ebf54f5c113f51ffa75939c5c6a2d2db283fbe794570e9a8c3"
    )
    refs = list(references(obj))

    def targets(header):
        return [
            (pos + (6 if header == local and pos >= 0x197 else 0), kind, key)
            for (h, pos, kind), key in refs
            if h == header
        ]

    if targets(shared) != targets(local):
        raise ValueError("Different palette dependencies")
    sites = []
    for h in obj.headers:
        if obj.data[h : h + 6] == b".debug":
            continue
        for j in range(obj.uint(h + 32) & 65535):
            at = obj.uint(h + 24) + 10 * j
            off, sym, typ = struct.unpack_from("<IIH", obj.data, at)
            if sym == source:
                sites.append((h, off, typ, at))
    if len(sites) != 1 or sites[0][:3] != (caller, 0x54, 20):
        raise ValueError("Expected one call from BuildAllPaletteTables")
    obj.put(sites[0][3] + 4, dest)
    obj.data[local : local + 8] = b".discard"
    obj.put(local + 36, obj.uint(local + 36) | 0x800)
    path = out / "Draw.obj"
    obj.write(path)
    functions = {int(r["start"], 16): (tu, r["symbol"]) for r in evidence("funcmap") if r["tu"] == tu}
    paths, _ = coff.game_objects([(tu, path)], functions, out / "ordered")
    return {tu: paths[0]}
