"""Additional initialized arrays from adjacent source records and the VC8 layout.

No executable is read here. metadata.table_records checks the resulting
definitions and their sizes against the target before they enter a link.
"""

import re
import struct

from uuid import UUID

from build import REPO
from curves import lookup_tables


def zlib_notices():
    """Build the zlib notices from the version and credits in this checkout."""
    headers = REPO / "3rdparty/zlib"
    version = re.search(rb'#define ZLIB_VERSION\s+"([^"]+)"', (headers / "zlib.h").read_bytes())[1]
    line = next(
        s
        for s in (REPO / "Source/Storm/3rdparty/zlib/deflate.cpp").read_bytes().splitlines()
        if s.startswith(b"// zlib ")
    )
    (release, credit) = line.removeprefix(b"// zlib ").removesuffix(b".").split(b" - Copyright (C) ")
    if version != release:
        raise ValueError("zlib version mismatch")
    deflate = b" deflate " + version + b" Copyright " + credit + b" \0"
    inflate = (
        re.search(
            rb'const char inflate_copyright\[\]\s*=\s*"([^"]+)";', (headers / "inftrees.c").read_bytes()
        )[1]
        + b"\0"
    )
    if b" " + version + b" " not in inflate:
        raise ValueError("inflate copyright and version disagree")
    yield "_deflate_copyright", 0x6D0238, deflate
    yield "_deflate_release", 0x6D02F8, version + b"\0"
    yield "_inflate_copyright", 0x6D3878, inflate


def adjacent(parts):
    yield from zlib_notices()
    yield from lookup_tables()

    def owner(va, prefix):
        (row,) = [p for p in parts if p.target == va and p.sym.startswith(prefix)]
        return row.blob

    # Select.cpp tests the first five angles. The final two steps are in
    # dataextent.tsv as nSelectTargetDirectionDelta_3, at 006d6b48.
    angles = struct.unpack("<5i", owner(0x6D6B34, "?gaTargetSelectionAngleTable@"))
    if angles != (0, -1, 1, -2, 2):
        raise ValueError("Changed target direction table")
    yield "_thirdAngle", 0x6D6B48, struct.pack("<ii", -3, 3)

    # The absent Crypt group is two groups after B in destination ID
    # order. For the Lair the last row of the next group is already a
    # separate D2DrlgReplaceRoomStrc. Verify it and keep the existing row.
    def rooms(table, delta):
        rows = list(struct.iter_unpack("<4i", table))
        if [d for _, _, _, d in rows] != [3, 0, 1, 2] or any(f != -1 for _, _, f, _ in rows):
            raise ValueError("Changed maze template order")
        return b"".join(struct.pack("<4i", src, dst + delta, f, d) for src, dst, f, d in rows)

    crypt = owner(0x6EFA28, "?gaDrlgCryptReplacements_B@")
    if rooms(crypt, 4) != owner(0x6EFAA8, "?gaDrlgCryptReplacements_C@"):
        raise ValueError("Changed Crypt template sequence")
    yield "_cryptTemplates", 0x6EFA68, rooms(crypt, 8)
    lair = owner(0x6F0068, "?gaDrlgLairReplacements_A@")
    following = rooms(lair, 4)
    if following[48:] != owner(0x6F00D8, "?D2DrlgReplaceRoomStrc_006f00d8@"):
        raise ValueError("Changed Lair template sequence")
    yield "_lairTemplates", 0x6F00A8, following[:48]

    # One 32-word quest string-ID record between The Seven Tombs and
    # Lam Esen's Tome. The two intervening quest descriptors are inactive
    # and have no pointer to this record. The last three words are zero.
    blank = struct.unpack_from("<H", owner(0x723A64, "?gaQuestDescData_SevenTombs@"), 18 * 2)[0]
    ids = [929, blank, 0xFFFF, 967, 465] + [blank] * 24 + [0] * 3
    yield "_unusedQuestStrings", 0x723AA4, struct.pack("<32H", *ids)

    # The number of composite tokens and the three armor codes sit at
    # the end of the component table, before gaCompWeaponClassTokens.
    count = len(owner(0x72E108, "?gaCompCompositTokens@")) // 4
    items = owner(0x72E1E0, "_gaCompDefaultCompositeItems")
    weights = [items[12 * i : 12 * i + 4] for i in range(1, 4)]
    yield "_armorClasses", 0x72E148, struct.pack("<I4s4s4sI", count, *weights, len(weights))

    yield "_defaultCompositeCount", 0x72EF24, struct.pack("<II", len(items) // 12, 1)
    # D2CMP stores the item-type ID separately from the four-byte code.
    # Its final token and the count correspond to the same last record.
    yield "_compositeTail", 0x74557C, items[-4:] + struct.pack("<I", len(items) // 12)

    modes = [owner(va, "?gnD3DEnumDisplayModeCache")[:4] for va in (0x74C000, 0x74C004, 0x74C010, 0x74C014)]
    if [struct.unpack("<I", z)[0] for z in modes] != [640, 800, 480, 600]:
        raise ValueError("Unexpected Direct3D display modes")
    yield "_d3dThirdWidth", 0x74C008, modes[1]
    yield "_d3dThirdHeight", 0x74C018, modes[3]
    yield "_windowedSizes", 0x74C580, modes[0] + modes[1] + bytes(8) + modes[2] + modes[3] + bytes(8)

    yield from audio_ids(parts)
    yield from layout_fields(owner)
    yield from game_arrays(owner)


def audio_ids(parts):
    """Public class/interface IDs absent from the Windows 10 dxguid import."""
    yield "_CLSID_EAXDirectSound", 0x6DE450, UUID("4ff53b81-1ce0-11d3-aab8-00a0c95949d5").bytes_le
    family = {
        "IID_IXACTEngine": 0xA0,
        "CLSID_XACTDebugEngine": 0xAC,
        "CLSID_XACTAuditionEngine": 0xAB,
        "CLSID_XACTEngine": 0xAA,
    }
    for i, (name, number) in enumerate(family.items()):
        key = UUID(f"0aa000{number:02x}-f404-11d9-bd7a-0010dc4f8f81")
        yield "_" + name, 0x6FF628 + 16 * i, key.bytes_le

    # One EAX 1.0 property set in D2SoundSmp.cpp is only nine bytes long.
    # Its partner is complete. Their GUIDs differ only in Data1.
    (short,) = [p for p in parts if p.sym == "_gaEAXPropertyGuid_ObstructionParams"]
    (full,) = [p for p in parts if p.sym.startswith("?gEAXPropertyGuid_Reserved1@")]
    if short.target != 0x6DE490 or full.target != short.target - 16 or len(full.blob) != 16:
        raise ValueError("Changed EAX property sets")
    if short.blob[0] + 1 != full.blob[0] or short.blob[1:9] != full.blob[1:9] or any(short.blob[9:]):
        raise ValueError("Unexpected EAX GUID prefix")
    short.size = 9
    yield "_eaxPropertyTail", short.target + 9, full.blob[9:]


def game_arrays(owner):
    """Use named class, sound, missile and control IDs in the recovered layout."""
    header = (REPO / "Source/D2Headers/d2_enums.h").read_text("latin1")
    ids = {
        name: int(v)
        for name, v in re.findall(
            r"constexpr (?:eD2Sounds|eD2MonsterClassId|eMissilesId) (\w+) = (\d+);", header
        )
    }
    # The intervening 12-entry sets in UnitSnd.cpp have no named references.
    # These are the only nonzero sound IDs in those five skipped rows.
    for va, slot, suffix in (
        (0x727FD8, 1, "SORCERESS_ACT2_FIND_TOMB_TRUE"),
        (0x728158, 1, "PALADIN_ACT4_FREE_IZUAL"),
        (0x728248, 2, "PALADIN_ACT2_FIND_CLAWVIPER"),
        (0x728818, 1, "SORCERESS_ACT1_FIND_BURIAL"),
        (0x728DE8, 1, "SORCERESS_ACT1_FIND_TRISTRAM"),
    ):
        row = [0] * 12
        row[slot] = ids["SOUND_" + suffix]
        yield "_sound_" + suffix, va, struct.pack("<12I", *row)

    # CltHitFuncHellMeteorDown passes the address as three missile IDs.
    first = owner(0x72A33C, "?gaMissile036_AoeSpawnData@")
    if first[0] != ids["MISSILE_Firewall"] or any(first[1:]):
        raise ValueError("Unexpected meteor flame table")
    yield "_meteorFlames", 0x72A340, struct.pack("<2I", ids["MISSILE_Firesmall"], ids["MISSILE_Firemedium"])

    # The two four-word tuples before/at gNPCMenuMouseWheelOffsetY use
    # the same NPC with two different string IDs. Keep the last six words.
    npc = owner(0x72739C, "?gNPCMenuMouseWheelOffsetY@")
    if struct.unpack("<6H", npc) != (123, 126, ids["MonsterUnitDeckardCain5"], 0, 125, 126):
        raise ValueError("Unexpected NPC message record")
    yield "_npcMenuFirst", 0x727398, npc[4:8]

    # Five string references adjacent to the tooltip position are also
    # present in UI::InitStatDescriptionPointers' control descriptors.
    bindings = owner(0x724468, "?gaConfigControlBindingsExpansion@")[: 62 * 10]
    controls = dict(struct.iter_unpack("<IH4x", bindings))
    yield "_uiLabels", 0x722368, struct.pack("<5H", *(controls[i] for i in (1, 0, 7, 12, 4)))

    # A count follows the 15 consecutive indices. The next array has
    # nine six-int records preceded by its total length in DWORDs.
    # The five fields following each monster class have no proven names.
    indices = [*range(36, 48), 45, 46, 47]
    bosses = [
        ("Andariel", 58, 4, 6, 6, 4),
        ("Bloodraven", 59, 3, 2, 2, 4),
        ("Duriel", 61, 4, 13, 14, 4),
        ("Summoner", 60, 4, 12, 13, 4),
        ("Mephisto", 62, 4, 20, 22, 4),
        ("Izual", 63, 4, 22, 25, 4),
        ("Diablo", 64, 4, 23, 26, 4),
        ("NihlathakNPC", 94, 4, 34, 38, 4),
        ("Crab", 95, 4, 36, 40, 4),
    ]
    yield "_modeIndices", 0x73C5B4, struct.pack("<16i", *indices, len(indices))
    rows = b"".join(struct.pack("<6i", ids["MonsterUnit" + name], *rest) for name, *rest in bosses)
    yield "_bossRows", 0x73C5F4, struct.pack("<I", len(rows) // 4) + rows

    # Complete the three-class-per-tab table and two sentinel pairs.
    tabs = struct.unpack("<21i", owner(0x724CE4, "?gaSpellSelTabHighlightX@")[:84])
    if sorted(set(tabs)) != [-305, -220, -149, 0]:
        raise ValueError("Unknown skill-tree offsets")
    yield "_tabLastX", 0x724D38, struct.pack("<i", min(tabs))
    for va, label in (
        (0x70CB80, "_gnClassDescriptionTooltipState"),
        (0x70CD74, "?gnChatTabCompletionIndex@"),
    ):
        entry = owner(va, label)
        if entry[:4] != struct.pack("<i", -1):
            raise ValueError("Missing selection sentinel")
        yield f"_noSelection_{va:x}", va + 4, entry[:4]


def layout_fields(owner):
    # These nine direction indices form a 3x3 lookup, center zero.
    yield "_gridDirections", 0x749B10, struct.pack("<9i", 5, 1, 6, 2, 0, 3, 8, 4, 7)

    # A spare four-byte word separates this buffer from the month names.
    # No code references this instance. The purpose of the default server
    # marker and the value immediately before the skill table is unknown.
    yield "_logPrefix", 0x7066B8, b"D2\0".ljust(4096, b"\0")
    yield "_defaultServerMarker", 0x70F12C, struct.pack("<i", 1)
    yield "_skillTablePrefix", 0x72D764, struct.pack("<i", 16)
    # CmdTbl.cpp copies the default table into D2KeyBindStrc[114].
    # Each packed binding occupies ten bytes.
    bindings = owner(0x712220, "_gaKeyBindingsDefault")
    count, extra = divmod(len(bindings), 10)
    if count != 114 or any(bindings[len(bindings) - extra :]):
        raise ValueError("Unexpected key binding table")
    yield "_defaultBindingCount", 0x71221C, struct.pack("<I", count)

    # Merc.cpp has successive groups of six secondary, tertiary and
    # quaternary entries with the same offsets (0, 2, 4, 0).
    damage = owner(0x7484DC, "?gnMercDamageVariance@")
    tertiary = owner(0x748500, "?gdwMercTertiaryDamageTab")
    if damage[:20] != tertiary[:20] or struct.unpack("<5i", damage[:20]) != (2, 2, 2, 0, 6):
        raise ValueError("Changed mercenary grouping")
    yield "_mercGroupSize", 0x7484C8, damage[16:20]

    # A diagonal recursion in FloodFillGridCoords passes direction -1.
    # The word immediately before gdwDrlgGridCellCount supplies the
    # flags for that direction at depth zero.
    mark, east, south, north = 1, 2, 4, 16
    yield "_diagonalFill", 0x6EEE38, struct.pack("<I", mark | east | south | north)

    # The read at 006d6e41 uses a stride of two for four periods of day.
    # The preceding byte completes the first pair in the tint table.
    tint = owner(0x6D6E41, "?gaWeatherLightTintData@")
    if tint[1:3] != tint[5:7]:
        raise ValueError("Changed lighting tint pairs")
    yield "_weatherFirst", 0x6D6E40, tint[4:5]
    roots = owner(0x6FAFC4, "?gaAtlRegistryRootKeys@")
    yield "_registryKeyCount", 0x6FAFF4, struct.pack("<I", len(roots) // 4)
