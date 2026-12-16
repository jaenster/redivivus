"""Independently check the physical game ranges with Python's standard library.

Use the ordinary object audit, not funcmap, the link map's symbol selection,
or pefile. Also cross-check the whole-file totals, including unmatched tails.
"""

import argparse
import csv
import hashlib
import json
import os
import re
import struct
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
GOLD = "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"
GAME = "ace7f8f53ecf1a36a5f08faa968f0c45f8b4fcec5128356c4096ee729ab9d172"


def image_sections(image):
    """Read the raw ranges from PE32 section headers without using pefile."""
    header = struct.unpack_from("<I", image, 60)[0]
    signature, machine, count = struct.unpack_from("<4sHH", image, header)
    if signature != b"PE\0\0" or machine != 0x14C:
        raise ValueError("Expected an x86 PE file")
    size = struct.unpack_from("<H", image, header + 20)[0]
    opt = header + 24
    if size < 144 or struct.unpack_from("<H", image, opt)[0] != 0x10B:
        raise ValueError("Expected PE32 with a base relocation directory")
    sections = {}
    for i in range(count):
        name, _, rva, length, start = struct.unpack_from("<8s4I", image, opt + size + 40 * i)
        name = name.rstrip(b"\0")
        if name in sections or start + length > len(image):
            raise ValueError(f"Truncated or duplicate section {name!r}")
        sections[name] = (rva, start, length)
    return opt, sections


def at_reference_headers(reference, image):
    """Give an intermediate link the PE header offset of the reference.

    LINK ends its toolchain record with one to three zero quadwords, chosen
    by the record's checksum. Only a link with another checksum may start
    its PE header elsewhere. The section contents do not move.
    """
    if image[60:64] == reference[60:64]:
        return image
    found = []
    for raw in (reference, image):
        header = struct.unpack_from("<I", raw, 60)[0]
        marker = raw.rfind(b"Rich", 0x80, header)
        if marker < 0:
            raise ValueError("Missing toolchain record")
        key = struct.unpack_from("<I", raw, marker + 4)[0]
        if header != marker + 8 + 8 * ((key >> 5) % 3 + 1) or any(raw[marker + 8 : header]):
            raise ValueError("Unexpected padding after the toolchain record")
        found.append((key, header))
    (expected, target), (key, header) = found
    if key == expected:
        raise ValueError("Equal toolchain records with different padding")
    end = struct.unpack_from("<I", image, header + 84)[0]
    body = image[header:end]
    shift = target - header
    if shift > 0:
        if any(body[-shift:]):
            raise ValueError("No room to move the PE header")
        moved = image[:header] + bytes(shift) + body[:-shift]
    else:
        if image.rfind(b"Rich", 0x80, header) + 8 > target:
            raise ValueError("No room for the toolchain record before the reference PE header")
        moved = image[: header + shift] + body + bytes(-shift)
    return moved[:60] + struct.pack("<I", target) + moved[64:] + image[end:]


def text_section(image):
    opt, sections = image_sections(image)
    base = struct.unpack_from("<I", image, opt + 28)[0]
    rva, pos, size = sections[b".text"]
    return base + rva, pos, size


def verify_sections(left, right, stats):
    """Count all section bytes including inter-function padding and import jumps."""
    opt, sections = image_sections(left)
    if image_sections(right) != (opt, sections):
        raise ValueError("Changed section offsets or extents")
    start = opt + struct.unpack_from("<H", left, opt - 4)[0]
    end = start + 40 * len(sections)
    if left[start:end] != right[start:end] or not stats["same_section_headers"]:
        raise ValueError("Different section headers")
    actual = {}
    for name, (rva, off, length) in sections.items():
        x, y = left[off : off + length], right[off : off + length]
        count = sum(a == b for a, b in zip(x, y))
        label = name.decode("ascii")
        if length - count != stats["differing_bytes_by_reference_region"][label]:
            raise ValueError(f"Incorrect section difference count for {label}")
        actual[label] = dict(
            original_rva=rva,
            linked_rva=rva,
            original_offset=off,
            linked_offset=off,
            original_size=length,
            linked_size=length,
            same_file_offset=count,
            same_section_offset=count,
        )
    if actual != stats["sections"]:
        raise ValueError("Section results disagree")

    # The prebuilt run includes the gaps between 16 functions and the
    # last alignment byte before the next import thunk. Verify both
    # flanking ranges literally, including the uncensused D2Hell code.
    base, pos, size = text_section(left)
    lo, hi = pos + 0x6B01B0 - base, pos + 0x6B1344 - base
    if not pos <= lo < hi <= pos + size:
        raise ValueError("Prebuilt run outside .text")
    if left[pos:lo] != right[pos:lo] or left[hi : pos + size] != right[hi : pos + size]:
        raise ValueError("Unexpected .text difference outside the prebuilt run")
    if left[lo:hi] == right[lo:hi]:
        print(f"All {size:,} .text bytes identical, including the prebuilt library and padding")
    else:
        print(f"{size - (hi - lo):,} .text bytes outside the prebuilt library identical")


def file_position(sections, rva, size):
    for addr, off, length in sections.values():
        if addr <= rva and rva + size <= addr + length:
            return off + rva - addr
    raise ValueError(f"Unbacked RVA {rva:08x}")


def link_fields(reference):
    """Locate per-link fields without trusting either file under test."""
    opt, sections = image_sections(reference)
    export_rva = struct.unpack_from("<I", reference, opt + 96)[0]
    debug_rva, size = struct.unpack_from("<II", reference, opt + 96 + 6 * 8)
    debug = file_position(sections, debug_rva, 28)
    export = file_position(sections, export_rva, 40)
    codeview = struct.unpack_from("<I", reference, debug + 24)[0]
    if size != 28 or reference[codeview : codeview + 4] != b"RSDS":
        raise ValueError("Expected one CodeView header")
    return [
        ("PE timestamp", opt - 16, 4),
        ("PE checksum", opt + 64, 4),
        ("debug timestamp", debug + 4, 4),
        ("export timestamp", export + 4, 4),
        ("PDB GUID", codeview + 4, 16),
    ]


def changed_fields(first, second, fields):
    """Reject changes outside the named ranges. Never modify either input or its score."""
    if len(first) != len(second):
        raise ValueError("Compared files have different lengths")
    names = {}
    for name, offset, n in fields:
        if offset < 0 or n < 1 or offset + n > len(first):
            raise ValueError(f"Out of bounds field {name}")
        for i in range(offset, offset + n):
            if i in names:
                raise ValueError(f"Overlapping fields at {i:#x}")
            names[i] = name
    changed = {}
    for i, (x, y) in enumerate(zip(first, second, strict=True)):
        if x != y:
            if i not in names:
                raise ValueError(f"Unexpected change at file position {i:#x}")
            field = names[i]
            changed[field] = changed.get(field, 0) + 1
    return changed


def repeat_changes(reference, first, second):
    """Allow only fresh link times, checksum and PDB GUID between two builds."""
    return changed_fields(first, second, link_fields(reference))


def product_records(reference, image):
    """Rebuild the fixed product table independently from the tags and row offsets."""
    table = bytearray(4 + 8 * 176)
    struct.pack_into("<I", table, 0, 2)
    for row, tag in enumerate((b"D2DV", b"D2XP")):
        start = 4 + 176 * row
        struct.pack_into("<4sIHH", table, start, tag[::-1], 1, 1, 11)
        struct.pack_into("<I4s4s", table, start + 72, 1, b"68x", b"niW")
    pos = file_position(image_sections(reference)[1], 0x2D8788, len(table))
    if not reference[pos : pos + len(table)] == table == image[pos : pos + len(table)]:
        raise ValueError("Different product record contents or padding")
    return hashlib.sha256(table).hexdigest()


def toolchain_field(reference, control):
    """Count the entire record of either link, up to and including its checksum."""
    header = struct.unpack_from("<I", reference, 60)[0]
    markers = [data.rfind(b"Rich", 0x80, header) for data in (reference, control)]
    if any(pos < 0x90 or pos % 8 or pos + 8 > header for pos in markers):
        raise ValueError("Invalid toolchain record")
    return "Toolchain record", 0x80, max(markers) + 8 - 0x80


def packaging_delta(reference, built, *, require_toolchain=False):
    """For the complete input set, require every non-metadata byte to match in place."""
    opt, _ = image_sections(reference)
    security = opt + 96 + 4 * 8
    start, length = struct.unpack_from("<II", reference, security)
    if start != len(built) or length != 6120 or len(reference) != start + length:
        raise ValueError("Expected the original's single certificate tail and an unsigned build")
    if any(built[security : security + 8]):
        raise ValueError("Unexpected certificate directory in the local file")
    if reference[0x100:0x104] != b"Rich" or opt < 0x108 + 24:
        raise ValueError("Unexpected toolchain record in the reference")
    fields = link_fields(reference) + [("Certificate directory", security, 8)]
    if not require_toolchain:
        fields.append(toolchain_field(reference, built))
    changes = changed_fields(reference[:start], built, fields)
    changes["Certificate table"] = length
    return changes


def tool_records(oracle, path):
    """Read tool names via the project's decoder. Check every record with pefile."""
    import pefile

    decoded = subprocess.check_output([oracle.resolve(), "rich", path.resolve()], timeout=30)
    rows = re.findall(rb"^\s*0x([0-9a-f]{4})\s+(\S+)\s+(\d+)\s+(\d+)", decoded, flags=re.M)
    values = pefile.PE(data=path.read_bytes(), fast_load=True).parse_rich_header()["values"]
    result = {}
    words = []
    for pos, (tool, name, build, count) in enumerate(rows, 1):
        key = int(tool, 16), name.decode("ascii"), int(build)
        if key in result:
            raise ValueError("Duplicate toolchain entry")
        result[key] = pos, int(count)
        words.extend([(int(tool, 16) << 16) | int(build), int(count)])
    if not words or words != values:
        raise ValueError("The two toolchain record decoders disagree")
    return result


def toolchain_report(oracle, original, local):
    left, right = (tool_records(oracle, path) for path in (original, local))
    rows = [
        "",
        "## Toolchain records",
        "",
        "The project decoder and pefile agree on the tool IDs, builds, order and counts. "
        "The counts describe linker inputs, not a count of game functions. "
        "The record layout and checksum affect the whole encoded block.",
        "",
        "| Product | Tool | Build | 1.14d order | 1.14d count | Local order | Local count |",
        "|---|---|---:|---:|---:|---:|---:|",
    ]
    for key in sorted(left.keys() | right.keys()):
        product, name, build = key
        i, ref_count = left.get(key, ("–", 0))
        j, local_count = right.get(key, ("–", 0))
        rows.append(f"| {product:#06x} | {name} | {build} | {i} | {ref_count} | {j} | {local_count} |")
    return rows


def read_fixups(image):
    opt, sections = image_sections(image)
    directory, size = struct.unpack_from("<2I", image, opt + 96 + 5 * 8)
    start = file_position(sections, directory, size)
    table = memoryview(image)[start : start + size]
    values = {}
    pos = 0
    while pos < size:
        if size - pos < 8:
            raise ValueError("Truncated relocation block")
        page, length = struct.unpack_from("<2I", table, pos)
        if page & 4095 or length < 8 or length % 4 or pos + length > size:
            raise ValueError("Malformed relocation block")
        for (entry,) in struct.iter_unpack("<H", table[pos + 8 : pos + length]):
            kind = entry >> 12
            if not kind:
                continue  # IMAGE_REL_BASED_ABSOLUTE pads the block.
            rva = page + (entry & 4095)
            if kind != 3 or rva in values:
                raise ValueError(f"Unexpected or duplicate fixup at RVA {rva:08x}")
            values[rva] = struct.unpack_from("<I", image, file_position(sections, rva, 4))[0]
        pos += length
    return values


def verify_fixups(directory, left, right, stats):
    original, linked = read_fixups(left), read_fixups(right)
    common = original.keys() & linked.keys()
    changed = sum(original[site] != linked[site] for site in common)
    counts = dict(
        original_fixup_sites=len(original),
        linked_fixup_sites=len(linked),
        same_fixup_sites_and_values=len(common) - changed,
        changed_values_at_shared_fixup_sites=changed,
        missing_fixup_sites=len(original) - len(common),
        extra_fixup_sites=len(linked) - len(common),
    )
    if any(stats[key] != n for key, n in counts.items()):
        raise ValueError("Relocation summary disagrees")
    differences = [
        (site, original.get(site), linked.get(site))
        for site in sorted(original.keys() | linked.keys())
        if original.get(site) != linked.get(site)
    ]
    with (directory / "fixups.tsv").open(encoding="utf-8", newline="") as f:
        rows = csv.reader(f, delimiter="\t")
        if next(rows) != ["rva", "original_value", "linked_value"] or differences != [
            tuple(int(x, 16) if x else None for x in row) for row in rows
        ]:
            raise ValueError("Reported fixup sites or contents disagree")
    if changed or any(not 0x2B01B0 <= rva <= 0x2B1344 - 4 for rva, _, _ in differences):
        raise ValueError("Unexpected change in a relocated operand")
    if sorted(original.values()) != sorted(linked.values()):
        raise ValueError("Relocated targets or their multiplicities differ")
    print(
        f"{len(common):,}/{len(original):,} fixups at identical sites with identical contents, same target counts"
    )


def game_ranges(audit):
    with audit.open(encoding="utf-8-sig", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            start, end = int(row["start"], 16), int(row["end"], 16)
            # The audit includes the CRT and IMPLODE.LIB. Two other
            # functions are direct import jumps (GetCurrentThreadId and
            # GetTickCount). The rest of the import jump run is absent.
            if 0x681A48 <= start < 0x6B1344 or start in (0x401690, 0x4112B0):
                continue
            if row["name"].startswith(("_ehhandler$", "_unwindfunclet$")):
                continue
            if row["status"] != "MATCH":
                raise ValueError(f"Ordinary audit failed at {start:08x}")
            yield start, end


def digest(image, ranges):
    base, pos, size = text_section(image)
    previous = base
    length = 0
    sha = hashlib.sha256()
    for start, end in ranges:
        if not previous <= start < end <= base + size:
            raise ValueError(f"Invalid or overlapping range at {start:08x}")
        offset = pos + start - base
        length += end - start
        sha.update(image[offset : offset + end - start])
        previous = end
    return length, sha.hexdigest()


def verify_regions(directory, left, right, stats):
    """Recount the complete partition directly from the two local files."""
    cursor = 0
    totals = {}
    with (directory / "regions.tsv").open(encoding="utf-8", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            start, end = int(row["file_start"], 16), int(row["file_end_exclusive"], 16)
            if start != cursor or not start < end <= max(len(left), len(right)):
                raise ValueError(f"Invalid region partition at {cursor:#x}")
            x, y = left[start:end], right[start:end]
            common = min(len(x), len(y))
            changed = sum(v != w for v, w in zip(x, y))
            actual = (common - changed, changed, len(x) - common, len(y) - common)
            if actual != tuple(int(row[key]) for key in ("same", "different", "missing", "extra")):
                raise ValueError(f"Stale byte counts at file position {start:#x}")
            name = row["region"]
            totals[name] = totals.get(name, 0) + sum(actual[1:])
            cursor = end
    if cursor != max(len(left), len(right)) or totals != stats["differing_bytes_by_reference_detail"]:
        raise ValueError("Incomplete or inconsistent byte partition")


def verify_carve(directory, left, right, stats):
    """Check all reference ranges, including functions without a symbol."""
    base, pos, _ = text_section(left)
    ranges = []
    matches = equal = 0
    with (directory / "carve.tsv").open(encoding="utf-8", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            va, off, length = int(row["original_va"], 16), int(row["file_offset"], 16), int(row["length"])
            if off != va - base + pos:
                raise ValueError(f"Inconsistent file position for {va:08x}")
            ranges.append((va, va + length))
            delta = sum(x != y for x, y in zip(left[off : off + length], right[off : off + length]))
            if delta != int(row["different_at_file_offset"]):
                raise ValueError(f"Code range at {va:08x} has a different count")
            matches += not delta
            equal += length - delta
    expected = (2765476, "a95b4efedcab99ef09188c7c6bef4169912b69d5e99ea3484a9a7b478cfb24da")
    if len(ranges) != 15919 or digest(left, ranges) != expected:
        raise ValueError("Reference code range set changed")
    if stats["reference_code_ranges"] != dict(
        count=len(ranges),
        exact_at_file_offset=matches,
        length=expected[0],
        equal_file_offsets=equal,
        original_sha256=expected[1],
        linked_sha256=digest(right, ranges)[1],
    ):
        raise ValueError("Reference code range totals disagree")
    print(f"{matches:,}/{len(ranges):,} original code ranges identical at physical offsets")


def verify_archive(directory, stats, library):
    """Require a successful link of the specified archive and its entire code range."""
    recorded = (directory.parent / "archive.sha256").read_text(encoding="ascii").strip()
    if recorded != library["sha256"]:
        raise ValueError("The archive digest differs from the local link input")
    for name in (".text", ".data", ".rsrc", ".reloc"):
        entry = stats["sections"][name]
        if entry["same_file_offset"] != entry["original_size"]:
            raise ValueError(f"Archive build differs in {name}")
    if (
        not stats["original_fixup_sites"]
        == stats["same_fixup_sites_and_values"]
        == stats["linked_fixup_sites"]
    ):
        raise ValueError("Archive build moved a relocation or changed its value")
    ranges = stats["reference_code_ranges"]
    if ranges["count"] != ranges["exact_at_file_offset"]:
        raise ValueError("Archive build failed the complete code census")


def signature_check(directory, stats, original):
    """Read the two local files with LIEF and check the signed reference digest.

    Restricted to the verified 1.14d layout with all raw sections contiguous
    and only a certificate following the last one. Neither image is modified.
    """
    import lief

    left, right = original.read_bytes(), (directory / "Game.exe").read_bytes()
    if (
        hashlib.sha256(left).hexdigest() != GOLD
        or hashlib.sha256(right).hexdigest() != stats["linked_sha256"]
    ):
        raise ValueError("Files changed since the byte check")
    retail, local = lief.PE.parse(left), lief.PE.parse(right)
    if not retail or not local or not retail.has_signatures or local.has_signatures:
        raise ValueError("Expected the signed reference and an unsigned local build")
    for pe in (retail, local):
        if pe.compute_checksum() != pe.optional_header.checksum:
            raise ValueError("Incorrect PE checksum")
        end = pe.optional_header.sizeof_headers
        for section in pe.sections:
            if section.pointerto_raw_data != end:
                raise ValueError("Unexpected gap in the physical section layout")
            end += section.sizeof_raw_data
        if end != len(right):
            raise ValueError("Unexpected data after the final section")
    flags = lief.PE.Signature
    if retail.verify_signature(flags.VERIFICATION_CHECKS.HASH_ONLY) != flags.VERIFICATION_FLAGS.OK:
        raise ValueError("The original signature's recorded image digest failed")
    details = stats["differing_bytes_by_reference_detail"]
    if details["Certificate table"] != len(left) - len(right) or stats["extra_tail"]:
        raise ValueError("Unexpected certificate extent")
    remaining = stats["different_in_common_prefix"] - details["Certificate directory"] - details["CheckSum"]
    hashes = [bytes(pe.authentihash_sha256).hex() for pe in (retail, local)]
    if (hashes[0] == hashes[1]) != (remaining == 0):
        raise ValueError("Authenticode hashes disagree with the content comparison")
    print(f"Verified the recorded reference digest. {remaining:,} differing bytes in covered content")
    return remaining, hashes


def compare_control(directory, control):
    """Isolate the library change, allowing LINK to generate fresh build metadata."""
    after = (directory / "Game.exe").read_bytes()
    before = at_reference_headers(after, (control / "Game.exe").read_bytes())
    if len(before) != len(after):
        raise ValueError("Compression control and archive link have different lengths")
    # The archive's report describes its own record, which can be shorter
    # than the control's. Measure both, as in the whole-file comparison.
    _, start, size = toolchain_field(after, before)
    fields = [("Rich header", start, size)]
    allowed = {"PKWARE", "Relocations", "TimeDateStamp", "PDB identity", "CheckSum"}
    with (directory / "regions.tsv").open(encoding="utf-8", newline="") as stream:
        for row in csv.DictReader(stream, delimiter="\t"):
            name = row["region"]
            if name in allowed:
                lo, hi = int(row["file_start"], 16), int(row["file_end_exclusive"], 16)
                fields.append((name, lo, hi - lo))
    return dict.fromkeys(allowed | {"Rich header"}, 0) | changed_fields(before, after, fields)


def build_root(directory):
    root = directory.parent
    for name in ("historical", "with-archive"):
        if root.name == name:
            root = root.parent
    return root


def check_historical_input(directory, reference, built):
    """Isolate the new SDK and grouping inputs from the archive link."""
    base = build_root(directory) / "with-archive/packaged"
    control = (base / "Game.exe").read_bytes()
    before = at_reference_headers(reference, control)
    manifest = json.loads((directory.parent / "inputs.json").read_text(encoding="utf-8"))
    if (
        manifest["baseline_sha256"] != hashlib.sha256(control).hexdigest()
        or manifest["linked_sha256"] != hashlib.sha256(built).hexdigest()
    ):
        raise ValueError("The historical build inventory belongs to different files")
    if built[:0x120] != reference[:0x120] or built[0x100:0x104] != b"Rich":
        raise ValueError("Historical link changed the DOS stub or toolchain record")
    fields = link_fields(reference) + [toolchain_field(reference, before)]
    changes = changed_fields(before, built, fields)
    packaging_delta(reference, built, require_toolchain=True)
    return changes


def compiled_resources(raw):
    """Parse numeric Win32 .res records before CVTRES, including the required null header."""
    records = {}
    pos = 0
    while pos < len(raw):
        if len(raw) - pos < 32:
            raise ValueError("Truncated resource header")
        n, header, a, kind, b, name, _, _, lang, _, _ = struct.unpack_from("<IIHHHHIHHII", raw, pos)
        stop = pos + header + n
        if a != 65535 or b != 65535 or header != 32 or stop + (-n % 4) > len(raw):
            raise ValueError("Invalid Win32 resource record")
        key = kind, name, lang
        if key in records or (not pos and (key != (0, 0, 0) or n)):
            raise ValueError("Duplicate resource or missing null header")
        records[key] = raw[pos + 32 : stop]
        pos = stop + (-n % 4)
    if records.pop((0, 0, 0), None) != b"":
        raise ValueError("Missing null resource")
    return records


def check_interface(root, earlier, reference, local):
    """Corroborate the optional RC and export inputs with both PE images."""
    import compare
    import release_data
    import release_interface

    hashes = json.loads((root / "interface.json").read_text(encoding="ascii"))
    if hashes["patch"] != release_data.PATCH_SHA256 or hashes["member"] != release_data.IMAGE_SHA256:
        raise ValueError("The recorded input must be the known earlier release")
    for name in ("Game.res", "Game.def"):
        if hashes[name] != hashlib.sha256((root / name).read_bytes()).hexdigest():
            raise ValueError(f"Changed interface input {name}")
    version, commit = release_interface.build_id(ROOT.parents[1])
    if hashes["version"] != ".".join(map(str, version)) or hashes["build"] != commit:
        raise ValueError("The recorded version disagrees with this checkout")
    a, b = compare.read_pe(reference), compare.read_pe(local)
    rc = compiled_resources((root / "Game.res").read_bytes())
    if len(rc) != 11 or not dict(compare.resources(a)) == rc == dict(compare.resources(b)):
        raise ValueError("RC output differs from the PE resources")
    old = dict(compare.resources(earlier))
    if rc.keys() != old.keys() or {key for key, value in rc.items() if old[key] != value} != {(16, 1, 1033)}:
        raise ValueError("Expected exactly one new version resource")
    exports = compare.exports(b)
    if len(exports) != 24 or compare.exports(a) != exports:
        raise ValueError("Different exports or export addresses")
    # The 1.14c names and the single callback documented in SErr.h.
    names = {name for name, _ in compare.exports(earlier)}
    if {name for name, _ in exports} != names | {b"?SErrSetBlizzardErrorFunction@@YIXP6IXPBD0QAPBDII_N@Z@Z"}:
        raise ValueError("Expected the earlier exports and the Storm error callback")
    module = ROOT.parents[1] / release_interface.SOURCE / "Game.def"
    if (root / "Game.def").read_bytes() != module.read_bytes():
        raise ValueError("Different module definition")
    print("Verified 11 compiled resources and 24 exports from the earlier release and project")
    return hashes


@dataclass(frozen=True)
class ReleaseChecks:
    products: str
    patch: str
    member: str
    remaining: dict | None
    tools: list[str]
    interface: dict | None


def write_summary(
    directory, stats, original, repeat=None, library=None, signature=None, control=None, release=None
):
    """Keep measured numbers beside the files and out of the source tree."""
    game = stats["game"]
    carve = stats["reference_code_ranges"]
    text = stats["sections"][".text"]
    size = stats["original_bytes"]
    exact = stats["equal_file_offsets"]
    total = stats["different_in_common_prefix"] + stats["missing_tail"] + stats["extra_tail"]
    off, end = text["original_offset"], text["original_offset"] + text["original_size"]
    text_sha = hashlib.sha256(original.read_bytes()[off:end]).hexdigest()
    linked_text_sha = hashlib.sha256((directory / "Game.exe").read_bytes()[off:end]).hexdigest()
    result = "identical" if stats["identical"] else "different"
    interface = release.interface if release else None
    source = (
        "The project's resource script and export list compile with the earlier update's icons. "
        if interface
        else "The resource and export inputs are documented separately in the build instructions. "
    )
    scope = "This is an unsigned, reference-guided layout experiment. " + source
    if stats["linked_certificate_bytes"]:
        scope = "This image contains release signing data. "
        if directory.name == "archival" and stats["identical"]:
            info = json.loads((directory / "provenance.json").read_text("utf-8"))
            if info["archival_comparison"]["sha256"] != GOLD or info["unsigned_build"]["identical"]:
                raise ValueError("Inconsistent release provenance")
            scope = (
                "This is an [archival reconstruction](README.md) with the original link time, "
                "debug identity and publisher record. The [fresh local build]"
                "(../historical/packaged/verification.md) is unsigned and differs from this file. "
            )
    rows = [
        "# VC8 x86 file comparison with 1.14d",
        "",
        f"**The files are {result}.** {exact:,} of {size:,} original file offsets agree "
        f"({100 * exact / size:.4f}%). The linked file is {stats['linked_bytes']:,} bytes long.",
        "",
        f"There are {stats['different_in_common_prefix']:,} changed bytes in the overlapping files, "
        f"{stats['missing_tail']:,} missing bytes and {stats['extra_tail']:,} extra bytes.",
        "",
        "| Independently checked | Exact | Total |",
        "|---|---:|---:|",
        f"| Game functions at the same address and file offset | {game['same_address_and_bytes']:,} | {game['count']:,} |",
        f"| Literal bytes in those functions | {game['equal_bytes_at_original_addresses']:,} | {game['length']:,} |",
        f"| Entire `.text` section including alignment and library code | {text['same_file_offset']:,} | {text['original_size']:,} |",
        f"| All original code ranges at the same file offset | {carve['exact_at_file_offset']:,} | {carve['count']:,} |",
        f"| HIGHLOW operands at the same site with the same value | {stats['same_fixup_sites_and_values']:,} | {stats['original_fixup_sites']:,} |",
        "",
        "The wider code census includes compiler support, the runtime and the prebuilt library. "
        "Every file byte outside those ranges still counts. The relocation check includes the "
        "actual stored addresses, with no normalization.",
        "",
        (
            "Every byte of `.text` matches at its original file position, including all library code and padding."
            if text["same_file_offset"] == text["original_size"]
            else "All bytes in `.text` outside the PKWARE library match at their original file positions."
        ),
        "This includes the hand-written x86 comparison routine at `00517a36` between two audited functions.",
        "",
        "## Differences by location",
        "",
        "| Reference region | Changed, missing or extra bytes |",
        "|---|---:|",
    ]
    details = stats["differing_bytes_by_reference_detail"]
    for label, n in sorted(details.items(), key=lambda x: -x[1]):
        if n:
            rows.append(f"| {label} | {n:,} |")
    rows.extend(
        [
            f"| **Total** | **{total:,}** |",
            "",
            scope + "No game process was started. "
            "These checks establish byte equality only in the reported ranges.",
            "",
            "## SHA-256",
            "",
            f"* Reference file `{stats['original_sha256']}`",
            f"* Local file `{stats['linked_sha256']}`",
            f"* Concatenated game function bytes in both files `{GAME}`",
            f"* Reference `.text` `{text_sha}`",
            f"* Local `.text` `{linked_text_sha}`",
            "",
            "[Detailed report](comparison.json) · [All file regions](regions.tsv) · "
            "[Game functions](functions.tsv) · [All code ranges](carve.tsv) · [Relocation changes](fixups.tsv)",
        ]
    )
    if directory.parent.name == "historical":
        changes = check_historical_input(
            directory, original.read_bytes(), (directory / "Game.exe").read_bytes()
        )
        rows.extend(
            [
                "",
                "## Historical linker inputs",
                "",
                "VC8 LINK produced the same 14 records in the same order, including their counts "
                "and the encoded checksum. The full DOS stub agrees byte for byte. "
                f"The [input inventory](../inputs.json) accounts for a change of "
                f"{changes.get('Toolchain record', 0)} bytes in the record relative to the ordinary archive "
                "control. No other bytes changed outside the timestamps, checksum and PDB GUID.",
                "",
                "This build uses a reference-guided layout, regrouped COFF sections, historical import "
                "libraries and 87 upstream C functions in nine zlib units. One grouping reproduces the "
                "observed counts. The counts alone cannot identify the original source layout.",
            ]
        )
    if interface is not None:
        rows.extend(
            [
                "",
                "## Compiled resources and public interface",
                "",
                "The resource compiler produced the same 11 payloads as the installed 1.14d file. "
                "Six icons in three icon groups came from the 1.14c update. The version record, "
                "manifest and export list are Source/Game files. The version record names file "
                f"version {interface['version']} and build ID {interface['build']} from this "
                "checkout. All 24 exports agree in name, ordinal and address: the 23 previous "
                "public names and one additional Storm export.",
                "",
                f"* Resource compiler SHA-256 {interface['rc.exe']}",
                f"* Compiled resource file SHA-256 {interface['Game.res']}",
                f"* Module definition SHA-256 {interface['Game.def']}",
            ]
        )
    if signature is not None:
        differing, hashes = signature
        rows.extend(
            [
                "",
                "## Signed content",
                "",
                "LIEF verified the digest stored in the reference signature and both PE checksums. "
                "This digest check makes no trust decision about the signer. The local build is unsigned.",
                "",
                f"The [Authenticode-covered content](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format#process-for-generating-the-authenticode-pe-image-hash) "
                f"differs in **{differing:,} bytes**. This separate diagnostic leaves the strict comparison unchanged.",
                "",
                f"* Reference Authenticode SHA-256 `{hashes[0]}`",
                f"* Local Authenticode SHA-256 `{hashes[1]}`",
            ]
        )
    if library is not None:
        rows.extend(
            [
                "",
                "## Win32 compression library",
                "",
                f"The link used `IMPLODE.LIB` with SHA-256 `{library['sha256']}`.",
                "The separate COFF check resolved the archive's original calls and address references. "
                "It also compared each member's initialized data with the installed reference. "
                "The executable uses the project’s 15 compiled lookup tables.",
                "",
                "| Member | COFF time (UTC) | Functions | Code bytes | Data bytes | Calls | Addresses |",
                "|---|---|---:|---:|---:|---:|---:|",
            ]
        )
        for name, entry in sorted(library["members"].items()):
            rows.append(
                f"| `{name}` | {entry['timestamp'][:19].replace('T', ' ')} | {entry['functions']} | "
                f"{entry['code']:,} | {entry['data']:,} | {entry['calls']} | {entry['pointers']} |"
            )
        rows.extend(
            [
                "",
                "All 4,397 instruction bytes and all 103 alignment bytes in the linked library span agree. "
                "The full `.data`, `.rsrc` and `.reloc` sections also agree.",
            ]
        )
    if control is not None:
        other, changes = control
        before = other["equal_file_offsets"]
        rows.extend(
            [
                "",
                "## C++ compression control",
                "",
                f"The control with the same layout and C++ compression code matches {before:,} of "
                f"{size:,} file positions ({100 * before / size:.4f}%). Replacing the 16 routines "
                f"resolved {changes['PKWARE']:,} differing code and padding bytes and "
                f"{changes['Relocations']:,} relocation bytes. All other changes between those "
                "two local files are confined to the linker record, timestamps, PDB identity and checksum.",
                "",
                f"* C++ control file `{other['linked_sha256']}`",
            ]
        )
    if release is not None:
        delta = release.remaining
        rows.extend(
            [
                "",
                "## Embedded module and product records",
                "",
                "The complete 4,786-byte module block at 006d74b0 is compiled from the array in "
                "`Source/D2Client/Warden/WardenClient.cpp`. No data byte comes from another release. "
                "The [Blizzard 1.14c update](http://ftp.blizzard.com/pub/diablo2exp/patches/PC/LODPatch_114c.exe) "
                "supplies only the icons, the manifest and the export names.",
                "",
                f"* 1.14c patch SHA-256 `{release.patch}`",
                f"* Earlier executable SHA-256 `{release.member}`",
                "",
                "The two product records and unused slots are compiled from the table in the same file. The verifier "
                "reconstructed all 1,412 bytes from the D2DV and D2XP tags and field offsets. "
                f"Their combined SHA-256 is `{release.products}`.",
            ]
        )
        if delta is not None:
            rows.extend(
                [
                    "",
                    "## Independent check of the remaining differences",
                    "",
                    "A direct file comparison rejected any change outside the following fields. "
                    "The PDB age and path agree. Every byte in the rest of the file agrees, including "
                    "the gaps between sections and all data outside the debug records.",
                    "",
                    "| Field | Differing or missing bytes |",
                    "|---|---:|",
                    *(f"| {label} | {value:,} |" for label, value in delta.items()),
                    f"| **Total** | **{sum(delta.values()):,}** |",
                ]
            )
        rows.extend(release.tools)
    if repeat is not None:
        other, changed = repeat
        count = sum(changed.values())
        breakdown = ", ".join(f"{name} ({n})" for name, n in changed.items()) or "none"
        rows.extend(
            [
                "",
                "## Second build",
                "",
                f"Both builds passed the same game checks. Comparing the two local files directly "
                f"found {count} changed bytes across {stats['linked_bytes']:,} positions. "
                f"The changed fields were {breakdown}. "
                "Every byte in `.text`, including the compression library, was stable. "
                "Each comparison against 1.14d still counts all file differences.",
                "",
                f"* Second local file `{other['linked_sha256']}`",
                f"* Original file offsets equal in that build {other['equal_file_offsets']:,} of {size:,}",
            ]
        )
    compression = directory / "compression.json"
    if compression.exists():
        report = json.loads(compression.read_text(encoding="utf-8"))
        if any(report[k] != stats[k] for k in ("original_sha256", "linked_sha256")):
            raise ValueError("Compression tests belong to different files")
        rows.extend(
            [
                "",
                "## Separate behavior check",
                "",
                "The [isolated x86 comparison](compression.json) of these two files passed "
                f"{report['round_trips']:,} compression and decompression round trips and "
                f"{report['header_checks']:,} header cases. Outputs, statuses, input consumption, "
                f"{report['callback_events']:,} callback events and {report['work_bytes']:,} bytes "
                "of final work buffers agreed. The stream log also matched both VC8 console controls. "
                f"A separate exhaustive scan agreed with {report['dictionary_searches']} dictionary searches.",
                "",
                "These synthetic cases cover the PKWARE routines. They do not establish byte "
                "identity or test gameplay.",
            ]
        )
    operands = directory / "operands.json"
    if operands.exists():
        report = json.loads(operands.read_text(encoding="utf-8"))
        if any(report[k] != stats[k] for k in ("original_sha256", "linked_sha256")):
            raise ValueError("Operand tests belong to different files")
        root = build_root(directory)
        native_dir = "../" * len(directory.relative_to(root).parts) + "native"
        native = (directory / native_dir / "Game.exe").read_bytes()
        if hashlib.sha256(native).hexdigest() != report["native_sha256"]:
            raise ValueError("Operand tests belong to a different native link")
        equal = sum(a == b for a, b in zip(original.read_bytes(), native))
        rows.extend(
            [
                "",
                "## Ordinary link",
                "",
                f"The [module-order control]({native_dir}/comparison.json) matches {equal:,} of "
                f"{size:,} original file positions ({100 * equal / size:.4f}%). A function moved "
                "by the linker can have the same instructions and lose every matching offset. "
                "The whole-file result at the top uses the experimental layout and packaging steps.",
                "",
                "## Selection and cursor checks",
                "",
                "The [isolated branch tests](operands.json) used synthetic inputs and the actual "
                "global addresses from each image. These tests do not show how often the inputs "
                "occur during play.",
                "",
                "| Branch | Cases | Native differences | Packaged differences |",
                "|---|---:|---:|---:|",
            ]
        )
        for name in ("selection", "cursor"):
            block = report[name]
            rows.append(
                f"| {name.capitalize()} | {block['cases']} | {block['native_differences']} | {block['packaged_differences']} |"
            )
        if "installed" in report:
            real = report["installed"]
            rows.extend(
                [
                    "",
                    "## Installed monster tables",
                    "",
                    f"The original and packaged routines each reproduced all {real['sectors']:,} compressed "
                    f"sectors ({real['compressed']:,} bytes) of the four MonStats and MonStats2 files "
                    f"in the local patch. The decoded tables contain {real['expanded']:,} bytes. "
                    "The selection fields in the text and binary records agreed.",
                    "",
                    f"Starting from the two initial values of 19, the selection branch was tested with "
                    f"{real['cases']:,} installed monster records. The packaged branch differed on "
                    f"{real['packaged_differences']:,} records. The ordinary link differed on "
                    f"{len(real['native_difference_ids']):,}, including {real['enabled_differences']:,} marked enabled. "
                    "This test enters the branch directly. It does not determine whether a player can "
                    "select a given monster.",
                    "",
                    f"* Local patch SHA-256 `{real['patch_sha256']}`",
                ]
            )
    (directory / "verification.md").write_text("\n".join(rows) + "\n", encoding="utf-8")


def verify(directory, original, audit):
    left = original.read_bytes()
    linked = (directory / "Game.exe").read_bytes()
    right = at_reference_headers(left, linked)
    if hashlib.sha256(left).hexdigest() != GOLD:
        raise ValueError("Incorrect 1.14d reference")
    if text_section(left) != text_section(right):
        raise ValueError("Different .text positions or sizes")
    ranges = sorted(game_ranges(audit))
    if len(ranges) != 14887 or digest(left, ranges) != (2612819, GAME):
        raise ValueError("Reference game function set changed")
    if digest(right, ranges) != (2612819, GAME):
        raise ValueError("Different game function bytes")
    with (directory / "functions.tsv").open(encoding="utf-8") as f:
        mapped = [
            (int(row["original_va"], 16), int(row["original_va"], 16) + int(row["length"]))
            for row in csv.DictReader(f, delimiter="\t")
            if row["original_va"] == row["linked_va"] and int(row["different_at_original_va"]) == 0
        ]
    if mapped != ranges:
        raise ValueError("Map-based ranges or reported addresses differ from the audit")

    diff = sum(x != y for x, y in zip(left, right))
    stats = json.loads((directory / "comparison.json").read_text(encoding="utf-8"))
    checks = {
        "original_sha256": GOLD,
        "linked_sha256": hashlib.sha256(linked).hexdigest(),
        "original_bytes": len(left),
        "linked_bytes": len(right),
        "equal_file_offsets": min(len(left), len(right)) - diff,
        "different_in_common_prefix": diff,
        "missing_tail": max(0, len(left) - len(right)),
        "extra_tail": max(0, len(right) - len(left)),
        "identical": left == linked,
    }
    for key, value in checks.items():
        if stats[key] != value:
            raise ValueError(f"Reported {key} is stale or incorrect")
    if sum(stats["differing_bytes_by_reference_region"].values()) != diff + abs(len(left) - len(right)):
        raise ValueError("File difference categories do not balance")
    verify_sections(left, right, stats)
    verify_regions(directory, left, right, stats)
    verify_carve(directory, left, right, stats)
    verify_fixups(directory, left, right, stats)
    expected_game = dict(
        count=len(ranges),
        same_address_and_bytes=len(ranges),
        same_address=len(ranges),
        same_file_positions=len(ranges),
        unlocated=0,
        length=2612819,
        equal_bytes_at_original_addresses=2612819,
        original_sha256=GAME,
        linked_sha256=GAME,
        identical=True,
    )
    if any(stats["game"][key] != n for key, n in expected_game.items()):
        raise ValueError("Game range summary disagrees")
    if directory.parent.name == "historical":
        changes = check_historical_input(directory, left, right)
        print("Verified the exact linker record and its separate control", changes)
    print(f"{directory.name}  {len(ranges):,} functions  {2612819:,} game bytes  SHA-256 {GAME}")
    print(
        f"{diff:,} differing common bytes, {checks['missing_tail']:,} missing, {checks['extra_tail']:,} extra"
    )
    print(f"Entire file identical: {left == right}")
    return stats


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--original", type=Path, default=ROOT / "reference/Game.exe")
    parser.add_argument("--audit", type=Path, default=ROOT / "evidence/audit.tsv")
    parser.add_argument(
        "--authenticode", action="store_true", help="Check the signed content with LIEF, read-only"
    )
    parser.add_argument(
        "--library", type=Path, help="Verify the local IMPLODE.LIB and require all code bytes"
    )
    parser.add_argument(
        "--summary", action="store_true", help="Write verification.md next to the checked files"
    )
    parser.add_argument(
        "--repeat", type=Path, help="Independently verify and compare a second build directory"
    )
    parser.add_argument(
        "--control", type=Path, help="Compare the archive link with the C++ packaged directory"
    )
    parser.add_argument(
        "--interface-patch",
        type=Path,
        help="Verified original Blizzard 1.14c update: check the resources, exports and every remaining byte",
    )
    parser.add_argument(
        "--oracle", type=Path, default=os.getenv("VC8_ORACLE", ROOT / "zig/zig-out/bin/oracle-zig.exe")
    )
    options = parser.parse_args()
    if options.control and not options.library:
        parser.error("--control requires --library")
    result = verify(options.directory, options.original, options.audit)
    signature = signature_check(options.directory, result, options.original) if options.authenticode else None
    library = None
    if options.library:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        from verify_library import inspect as inspect_library

        library = inspect_library(options.library, options.original)
        verify_archive(options.directory, result, library)
        print("Archive members, full code, writable data, resources and relocations verified")
    repeat = None
    if options.repeat:
        first, second = (root / "Game.exe" for root in (options.directory, options.repeat))
        if first.samefile(second):
            parser.error("Use a separate executable for --repeat")
        other = verify(options.repeat, options.original, options.audit)
        if options.authenticode:
            signature_check(options.repeat, other, options.original)
        if library is not None:
            verify_archive(options.repeat, other, library)
        changes = repeat_changes(options.original.read_bytes(), first.read_bytes(), second.read_bytes())
        print(f"Repeat builds differ in {sum(changes.values())} bytes", changes)
        repeat = other, changes
    control = None
    if options.control:
        if (options.control / "Game.exe").samefile(options.directory / "Game.exe"):
            parser.error("Use the separate C++ package for --control")
        baseline = verify(options.control, options.original, options.audit)
        delta = compare_control(options.directory, options.control)
        print("Verified C++ control differences", delta)
        control = baseline, delta
    release = None
    if options.interface_patch:
        sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
        import release_data

        earlier = release_data.read_release(options.interface_patch, options.oracle, options.directory)
        reference = options.original.read_bytes()
        local = (options.directory / "Game.exe").read_bytes()
        products = product_records(reference, local)
        print("Verified separate product table")
        delta = None
        if library is not None:
            delta = packaging_delta(
                reference, local, require_toolchain=options.directory.parent.name == "historical"
            )
            if sum(delta.values()) != result["original_bytes"] - result["equal_file_offsets"]:
                raise ValueError("Unexpected whole-file difference total")
            print("All remaining differences accounted for", delta)
        records = toolchain_report(options.oracle, options.original, options.directory / "Game.exe")
        root = build_root(options.directory)
        interface = None
        if (root / "interface.json").is_file():
            interface = check_interface(root, earlier, reference, local)
        release = ReleaseChecks(
            products,
            release_data.PATCH_SHA256,
            release_data.IMAGE_SHA256,
            delta,
            records,
            interface,
        )
    if options.summary:
        write_summary(
            options.directory, result, options.original, repeat, library, signature, control, release
        )
