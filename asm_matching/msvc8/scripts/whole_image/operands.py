"""Source-only operand order tests for the disposable image build."""

import re
from collections import Counter

# The original converts socket ports to network order before binding,
# and converts retrieved port fields back to host order.
PORTS = {
    "Source/Bnclient/BnSend": ("htons", "ntohs", 1),
    "Source/Fog/Src/QServer/QServer": ("htons", "ntohs", 2),
    "Source/Fog/Src/QServer/QServer98": ("ntohs", "htons", 1),
    "Source/Fog/Src/QServer/QServerNT": ("ntohs", "htons", 1),
    "Source/Fog/Src/Safesock": ("ntohs", "htons", 2),
    "Source/D2Net/Src/Client": ("ntohs", "htons", 1),
}

# All expressions in each group store zero, with no intervening calls.
# Give the order of stores to CL. Its scheduler can reverse that order.
CLEARS = {
    "Source/D2Client/Game/Game": ("ghAccelTable = (HACCEL)0x0;", "Lng::ghLngLibrary = (HMODULE)0x0;", 1),
    "Source/D2Client/UI/Automap": ("sgpAutomapLayerEx = 0;", "sgpAutomapLayer = 0;", 1),
    "Source/D2Client/Warden/WardenClient": ("gnWardenResponseSize = 0;", "gpWardenResponseData = 0;", 1),
    "Source/D2Client/Sound/SoundHdr": ("gnSoundIdRangeMax = 0;", "gpSoundHdrGlobal = 0;", 1),
    "Source/D2Client/UI/Inv": ("gpInvHoveredItem = 0;", "pItemToDescribe = 0;", 2),
    "Source/D2Client/UI/Panel": ("gpPanelBeltLastHoverItem = 0;", "gpPanelBeltHoverItem = 0;", 2),
    "Source/D2Client/UI/npcmenu": ("gNpcMenuState.nNpcClassId = 0;", "gNpcMenuState.nNpcSoundIndex = 0;", 1),
}

SUMS = {
    "Source/D2Common/DataTbls/ItemTbls": (
        "gsItemsTable.nMiscSize + gsItemsTable.nArmorSize + gsItemsTable.nWeaponsSize",
        "gsItemsTable.nWeaponsSize + gsItemsTable.nArmorSize + gsItemsTable.nMiscSize",
    ),
    "Source/D2Direct3D/Renderer/Direct3D": (
        "Fog::BitBuffer::gadwBitMasks[4] & gnD3DTextureCapFlags",
        "gnD3DTextureCapFlags & Fog::BitBuffer::gadwBitMasks[4]",
    ),
}

UNITS = {
    **{k: n for k, (_, _, n) in PORTS.items()},
    **{k: 2 * n for k, (_, _, n) in CLEARS.items()},
    **dict.fromkeys(SUMS, 2),
}
UNITS["Source/D2Client/UI/Inv"] += 5
UNITS["Source/D2Client/Game/Select"] = 2
UNITS["Source/D2Client/Engine/Cursor"] = 6
FRAMEBUFFERS = {"Source/D2Gdi/Src/gdiDebugFont", "Source/D2DDraw/Src/ddDebugFont"}
UNITS.update(dict.fromkeys(FRAMEBUFFERS, 2))
UNITS["Source/D2Common/DataTbls/FieldTbls"] = 4


def reset_block(text, names, order, count=1):
    pattern = r"(?m)^( +)" + r"\s+".join(map(re.escape, names))

    def reorder(match):
        pad = match[1]
        return pad + ("\n" + pad).join(names[i] for i in order)

    text, n = re.subn(pattern, reorder, text)
    if n != count:
        raise ValueError(f"Review the reset block starting with {names[0]}")
    return text


def rewrite(tu, text):
    if tu == "Source/D2Client/UI/Waypoint":
        # With the panel-bottom sums in source order we can drop eleven
        # unused declarations from the translated unit's existing prefix.
        first = text.index("// codegen-chosen: 42 unused declarations")
        declarations = text.index("extern int gWaypointPhasePad0", first)
        last = text.index(", gWaypointPhasePad31", declarations)
        end = text.index(";", last)
        if text[last:end].count("gWaypointPhasePad") != 11:
            raise ValueError("Review the Waypoint declarations")
        text = text[:first] + text[declarations:last] + text[end:]
    if tu in FRAMEBUFFERS:
        # Width participates in both the full and partial clears. Binding
        # it by reference avoids snapshotting a mutable global. It also
        # reproduces the original height load followed by IMUL [width].
        height, width = "RENDERER_nWindowHeight", "RENDERER_nWindowWidth"
        area = f"{height} * {width}"
        if text.count(area) != 1:
            raise ValueError(f"Review the full screen clear in {tu}")
        start = text.rindex("if (bPartial)", 0, text.index(area))
        indent = text[text.rindex("\n", 0, start) + 1 : start]
        end = text.index(";", text.index(area))
        block = text[start:end]
        if block.count(width) != 2 or indent.strip():
            raise ValueError(f"Review the partial screen clear in {tu}")
        block = block.replace(area, f"{width} * {height}").replace(width, "nWidth")
        text = text[:start] + f"const int& nWidth = {width};\n{indent}" + block + text[end:]
    if tu == "Source/D2Common/DataTbls/FieldTbls":
        # Read the same half-width before and after the coordinate updates.
        start = text.index("\n", text.index("uint32_t __stdcall StepFieldTowardsPoint(")) + 1
        end = text.index("\n}", start)
        block = text[start:end]
        if block.count("gnFieldTableHalfWidth") != 2:
            raise ValueError("Review the field lookups")
        text = (
            text[:start]
            + "    const unsigned int& nHalfWidth = gnFieldTableHalfWidth;\n"
            + block.replace("gnFieldTableHalfWidth", "nHalfWidth")
            + text[end:]
        )
    if tu == "Source/D2Client/Game/Select":
        # GetConstant13X/Y identify the fields independently of this branch.
        # At 00466fc8 the jump skips the Y store. X is always assigned.
        text, count = re.subn(
            r"gnSelectConstant13_X = nClassId;(\s*}\s*)gnSelectConstant13_Y = nClassId;",
            r"gnSelectConstant13_Y = nClassId;\1gnSelectConstant13_X = nClassId;",
            text,
        )
        if count != 1:
            raise ValueError("Review the selection branch")
    if tu == "Source/D2Client/Engine/Cursor":
        # At 004686cd the original clamps against ECX (gnCursorType).
        # The separate DrawCursor routine already uses this bound.
        start = text.index("    if (nPositionX < MouseX)")
        end = text.index("    memset(", start)
        block = text[start:end]
        if block.count("MouseX") != 4:
            raise ValueError("Review the horizontal cursor bounds")
        text = text[:start] + block.replace("MouseX", "gnCursorType") + text[end:]
        width = "((uint32_t)D2CMP::SRC::CelCmp::GetDC6Width(sGfxData.pDC6Block) >> 1)"
        text = text.replace(f"gnCursorType - {width} + MouseX", f"MouseX - {width} + gnCursorType")
    if tu in PORTS:
        old, new, count = PORTS[tu]
        if text.count(old + "(") != count:
            raise ValueError(f"Unexpected byte order calls in {tu}")
        text = text.replace(old + "(", new + "(")
    if tu in CLEARS:
        x, y, count = CLEARS[tu]
        text = reset_block(text, (x, y), (1, 0), count)
    if tu == "Source/D2Client/UI/Inv":
        # The belt-slot branch and the common epilogue reset the same
        # three flags. Keep the common suffix in the same order in both.
        names = [
            "gbTradeConfirmationPending",
            "gbInventoryDragInProgress",
            "gbInvCubePageOpen",
            "gbInvCubeTransmuteClicked",
            "gbInvCubePageOpen2",
            "gbInvCubeWithdrawClicked",
            "gShopTradeUIState",
        ]
        clear = [x + " = 0;" for x in names]
        text = reset_block(text, [clear[i] for i in (5, 3, 1)], (2, 1, 0))
        text = reset_block(text, clear, (0, 6, 2, 4, 1, 3, 5))
    if tu in SUMS:
        old, new = SUMS[tu]
        if text.count(old) != 1:
            raise ValueError(tu)
        text = text.replace(old, new)
    return text


PANEL = {"?gnPanelOffsetY@Inv@UI@D2Client@@3HA": 0x7A285C, "?ScreenSizeY@Inv@UI@D2Client@@3HA": 0x711470}
FIELDS = {
    **PANEL,
    "?RENDERER_nWindowHeight@@3HA": 0x7C913C,
    "?RENDERER_nWindowWidth@@3HA": 0x7C9138,
    "_gnFieldTableHalfWidth": 0x96D664,
    "_gpFieldDataTable": 0x96D654,
    "_gnSelectConstant13_X": 0x711F90,
    "_gnSelectConstant13_Y": 0x711F94,
    "?MouseX@Cursor@D2Client@@3HA": 0x7A6AB0,
    "_gnCursorType": 0x7A6AB4,
}


def verify(tu, old, new, old_refs, new_refs, expected, image, starts):
    """Check every instruction, permitting only the intended changes of reference.

    Check the symbol and addend together. Two fields in the same structure
    have identical symbol names but different addends. Group by section so
    a change in one function cannot compensate for a change in another.
    """

    def local_label(obj):
        labels = {
            obj.name(at): (v, s, t, c)
            for at, v, s, t, c, _ in obj.symbols()
            if c == 6 and s in obj.text and re.fullmatch(r"\$check_act2_access\$\d+", obj.name(at))
        }
        if len(labels) != 1:
            raise ValueError("Expected one Waypoint switch label")
        return labels

    locations = {
        old.text[s]: starts.get((tu, old.name(at)))
        for at, v, s, ty, _, _ in old.symbols()
        if ty == 32 and not v and s in old.text
    }
    before, after = Counter(), Counter()
    changed = 0
    for (a, x), (b, y) in zip(old_refs, new_refs, strict=True):
        if a != b:
            raise ValueError(f"Changed relocation site in {tu}")
        h, pos, kind = a
        left = old.uint(h + 20) + pos
        right = new.uint(h + 20) + pos
        if (x, old.uint(left)) == (y, new.uint(right)):
            continue
        if tu == "Source/D2Client/UI/Waypoint" and x.startswith("$check_act2_access$"):
            # CL renumbers this internal label with the declaration count.
            # Check its section, offset and storage class, plus the addend.
            if local_label(old)[x] != local_label(new)[y] or old.uint(left) != new.uint(right):
                raise ValueError("Waypoint switch destination changed")
            continue
        changed += 1
        if tu in PORTS:
            src, dest, _ = PORTS[tu]
            if (kind, x, y) != (20, f"_{src}@4", f"_{dest}@4"):
                raise ValueError(f"Unexpected external call in {tu}")
        elif x in FIELDS and y in FIELDS:
            # VC8 sometimes shares a load across sums. Verify the actual
            # destination of every changed field against the reference.
            if kind != 6 or not locations.get(h) or old.uint(left) or new.uint(right):
                raise ValueError(f"Unexpected field in {tu}")
            offset = locations[h] - 0x400000 + pos
            if int.from_bytes(image[offset : offset + 4], "little") != FIELDS[y]:
                raise ValueError(f"Field target differs at file offset {offset:#x}")
        else:
            if kind != 6:
                raise ValueError(f"Expected DIR32 relocation in {tu}")
            before[h, x, old.uint(left)] += 1
            after[h, y, new.uint(right)] += 1
            # Mask only the addends in these in-memory comparison objects.
            # The order step below always reads the original CL files.
            old.put(left, 0)
            new.put(right, 0)
    if changed != expected or before != after or old.code() != new.code():
        raise ValueError(f"Check operand changes in {tu} ({changed} observed, {expected} expected)")
