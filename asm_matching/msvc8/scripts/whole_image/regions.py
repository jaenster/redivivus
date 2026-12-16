"""Account for residuals at physical offsets in the verified 1.14d file.

The names say which reference ranges contain each difference. An intermediate
link's product record can extend into the reference's zero padding. The report
includes the gaps between named ranges and both file tails.
"""

import csv
import struct
from collections import Counter

OUTSIDE = "Outside named ranges"
EXTRA = "Extra linked tail"
DCL = "PKWARE"
INIT_SIZE = "SizeOfInitializedData"
RESOURCES = "Resources"
LINKED_RESOURCE_SIZE = 6552
PACKAGED_RESOURCE_SIZE = 6536


def resource_sizes(pe):
    """The two PE fields that reflect the resource writer's packing."""
    (section,) = [s for s in pe.sections if s.Name.rstrip(b"\0") == b".rsrc"]
    directory = pe.OPTIONAL_HEADER.DATA_DIRECTORY[2]
    return (
        (directory.get_field_absolute_offset("Size"), directory.Size, "Resource directory size"),
        (section.get_field_absolute_offset("Misc_VirtualSize"), section.Misc_VirtualSize, "Virtual size"),
    )


def toolchain_extent(pe, data):
    """Include the end marker and XOR checksum, leaving LINK's padding out."""
    rich = pe.parse_rich_header()
    header = pe.DOS_HEADER.e_lfanew
    start = data.index(rich["raw_data"], 0, header)
    end = start + len(rich["raw_data"]) + 8
    if end > header or data[end - 8 : end] != b"Rich" + rich["key"]:
        raise ValueError("Unexpected end of the toolchain record")
    return start, end


def toolchain_regions(original, ref, built, raw):
    start, end = toolchain_extent(original, ref)
    linked_start, linked_end = toolchain_extent(built, raw)
    if linked_start != start:
        raise ValueError("Different DOS stub lengths")
    yield start, end, "Rich header", ""
    if linked_end > end:
        yield end, linked_end, "Rich header", "Linked record in reference padding"


def regions(original, ref, built, raw, audit, prebuilt):
    """Yield (file start, exclusive end, group, detail) for disjoint ranges."""
    header = original.OPTIONAL_HEADER
    yield from toolchain_regions(original, ref, built, raw)
    for field, name, size in [
        (original.FILE_HEADER, "TimeDateStamp", 4),
        (header, INIT_SIZE, 4),
        (header, "CheckSum", 4),
    ]:
        off = field.get_field_absolute_offset(name)
        yield off, off + size, name, "PE header"
    security = header.DATA_DIRECTORY[4]
    off = security.get_file_offset()
    yield off, off + 8, "Certificate directory", ""
    yield security.VirtualAddress, security.VirtualAddress + security.Size, "Certificate table", ""

    def offset(va):
        return original.get_offset_from_rva(va - header.ImageBase)

    yield offset(0x517A36), offset(0x517ABB), "D2MemCompareBytes", ""
    # The census ends are exclusive. Count each original tail separately,
    # including the one byte before the first import thunk.
    lengths = {int(row["start"], 16): int(row["end"], 16) for row in audit}
    library = sorted((int(row["start"], 16), row["ghidra_name"]) for row in prebuilt)
    if len(library) != 16 or library[0][0] != 0x6B01B0 or sum(lengths[n] - n for n, _ in library) != 4397:
        raise ValueError("Review the prebuilt library extents")
    for i, (start, label) in enumerate(library):
        end = lengths[start]
        next_start = library[i + 1][0] if i + 1 < len(library) else 0x6B1344
        if not start < end <= next_start:
            raise ValueError(f"Overlapping library range at {start:#x}")
        yield offset(start), offset(end), DCL, label
        if end != next_start:
            yield offset(end), offset(next_start), DCL, "Alignment after " + label

    debug = original.get_offset_from_rva(header.DATA_DIRECTORY[6].VirtualAddress)
    kind, size, _, codeview = struct.unpack_from("<IIII", ref, debug + 12)
    if kind != 2 or size < 24 or ref[codeview : codeview + 4] != b"RSDS":
        raise ValueError("Expected a CodeView record in the reference")
    yield debug + 4, debug + 8, "TimeDateStamp", "Debug directory"
    yield codeview + 4, codeview + 24, "PDB identity", "GUID and age"
    yield codeview + 24, codeview + size, "PDB path", ""
    off = original.DIRECTORY_ENTRY_EXPORT.struct.get_field_absolute_offset("TimeDateStamp")
    yield off, off + 4, "TimeDateStamp", "Export directory"
    # The part of the 4,786-byte module block after the 185 bytes that the
    # source array had before it was completed. Kept as its own region.
    yield offset(0x6D74B0 + 185), offset(0x6D74B0 + 4786), "Embedded data", ""
    yield offset(0x6D8788), offset(0x6D8D0C), "Product table", "D2DV and D2XP"

    for off, size, label in resource_sizes(original):
        if size != PACKAGED_RESOURCE_SIZE:
            raise ValueError(f"Unexpected original {label}")
        yield off, off + 4, RESOURCES, label
    for section in original.sections:
        if section.Name.rstrip(b"\0") == b".rsrc":
            off = section.PointerToRawData
            yield off, off + section.SizeOfRawData, RESOURCES, ""
    for block in original.DIRECTORY_ENTRY_BASERELOC:
        page = block.struct.VirtualAddress
        if page in {0x2B0000, 0x2B1000}:
            off = block.struct.get_file_offset()
            yield off, off + block.struct.SizeOfBlock, "Relocations", f"RVA page {page:08x}"


def partition(ranges, size, built):
    cursor = 0
    for start, end, group, description in sorted(ranges):
        if not cursor <= start < end <= size:
            raise ValueError(f"Invalid or overlapping {group} extent {start:#x}..{end:#x}")
        if cursor < start:
            yield cursor, start, OUTSIDE, ""
        yield start, end, group, description
        cursor = end
    if cursor < size:
        yield cursor, size, OUTSIDE, ""
    if built > size:
        yield size, built, EXTRA, ""


def write(path, ref, raw, ranges):
    """Report every range, including exact matches. Never realign the files."""
    totals = Counter()
    with path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, delimiter="\t", lineterminator="\n")
        writer.writerow(
            ["file_start", "file_end_exclusive", "region", "detail", "same", "different", "missing", "extra"]
        )
        for start, end, group, description in partition(ranges, len(ref), len(raw)):
            left, right = ref[start:end], raw[start:end]
            common = min(len(left), len(right))
            same = common if left == right else sum(x == y for x, y in zip(left, right))
            changed = common - same
            missing = len(left) - common
            extra = len(right) - common
            writer.writerow([f"{start:08x}", f"{end:08x}", group, description, same, changed, missing, extra])
            totals[group] += changed + missing + extra
    return dict(totals)


def check_layout(report, packaged=False):
    """Reject new differences outside the measured ranges in a final build."""
    differences = report["differing_bytes_by_reference_detail"]
    required = [OUTSIDE, EXTRA, "D2MemCompareBytes", "Product table"]
    if packaged:
        required.extend((INIT_SIZE, RESOURCES))
    unexpected = {name: differences[name] for name in required if differences.get(name)}
    if unexpected:
        raise ValueError(f"Unexpected file differences: {unexpected}. See regions.tsv")
