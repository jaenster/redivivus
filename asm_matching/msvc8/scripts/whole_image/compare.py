"""Compare literal x86 PE bytes, without applying relocations or normalizing operands."""

import argparse
import csv
import hashlib
import json
import os
import re
import struct
from collections import Counter, defaultdict
from pathlib import Path

import pefile

import regions

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = ROOT / "reference/Game.exe"
SHA256 = "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"


def output_directory(run):
    """Use a sibling directory for an independent build while retaining the default."""
    base = ROOT / "build-exe"
    if not re.fullmatch(r"[A-Za-z0-9_-]+", run) or (base / run).resolve().parent != base.resolve():
        raise ValueError("Expected a single run name under build-exe")
    return base / run


OUTPUT = output_directory(os.getenv("REDIVIVUS_IMAGE_RUN", "whole-image"))


def renames():
    """Data names that changed in the tree after the data audit."""
    with Path(__file__).with_name("renames.tsv").open(encoding="utf-8") as f:
        return {row["old"]: row["current"] for row in csv.DictReader(f, delimiter="\t")}


def run_table(name, output=None):
    """A table the oracle writes for one run from the tree as it is."""
    return (output or OUTPUT) / "audit" / f"{name}.tsv"


def read_table(path):
    with path.open(encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def run_rows(name):
    path = run_table(name)
    if not path.is_file():
        raise ValueError(f"Missing {path}. build.py maps and audits the functions after the oracle build")
    return read_table(path)


def function_rows():
    """The function map that build.py made for this run."""
    path = run_table("funcmap")
    rows = run_rows("funcmap")
    # A function of the original keeps its address under any name. The
    # layout needs every one that the tracked map pairs.
    mapped = {row["start"] for row in rows}
    lost = [row["start"] for row in read_table(ROOT / "evidence/funcmap.tsv") if row["start"] not in mapped]
    if lost:
        raise ValueError(f"No function of the tree at {', '.join(lost[:8])}. See {path}.unmapped")
    return rows


def evidence(name):
    """A tracked evidence table, except the function map and datamap made for this run."""
    if name == "funcmap":
        return function_rows()
    if name == "datamap":
        return run_rows("datamap")
    return read_table(ROOT / f"evidence/{name}.tsv")


def data_symbols():
    """The tracked data audit under today's names, and what only this run's audit pairs.

    The tracked audit follows the global renames in 0ea5f0eac. A name newer than
    the tracked audit is paired by the run's own data audit, which build.py makes.
    """
    names = renames()
    rows = evidence("data-audit")
    for row in rows:
        symbol = row["symbol"]
        if symbol.startswith(("_", "?")):
            old = symbol[1:].split("@", 1)[0]
            if old in names:
                row["symbol"] = symbol[0] + names[old] + symbol[1 + len(old) :]
    known = {row["symbol"] for row in rows if row["symbol"]}
    rows += [row for row in run_rows("data-audit") if row["symbol"] and row["symbol"] not in known]
    return rows


def read_pe(raw):
    image = pefile.PE(data=raw, fast_load=True)
    image.parse_data_directories(directories=[0, 1, 2, 5])
    if image.FILE_HEADER.Machine != 0x14C or image.OPTIONAL_HEADER.ImageBase != 0x400000:
        raise ValueError("Expected an x86 image based at 0x400000")
    return image


def reference():
    raw = REFERENCE.read_bytes()
    if hashlib.sha256(raw).hexdigest() != SHA256:
        raise ValueError(f"Expected the 1.14d reference in {REFERENCE}")
    return raw, read_pe(raw)


def imports(pe):
    return {
        entry.address: (group.dll.lower(), entry.name or entry.ordinal)
        for group in pe.DIRECTORY_ENTRY_IMPORT
        for entry in group.imports
    }


def exports(pe):
    return {(entry.name, entry.ordinal): entry.address for entry in pe.DIRECTORY_ENTRY_EXPORT.symbols}


def resources(pe):
    for kind in pe.DIRECTORY_ENTRY_RESOURCE.entries:
        for name in kind.directory.entries:
            for language in name.directory.entries:
                data = language.data.struct
                yield (kind.id, name.id, language.id), pe.get_data(data.OffsetToData, data.Size)


def function_map(text):
    result = defaultdict(list)
    for name, va in re.findall(r"^ 0001:\w+\s+(\S+)\s+(\w+) f\b", text, re.M):
        result[name].append(int(va, 16))
    return result


def matches(left, right):
    return sum(x == y for x, y in zip(left, right))


def product_block(raw):
    """The checksum of LINK's product block and the offset of the PE header behind it."""
    header = struct.unpack_from("<I", raw, 0x3C)[0]
    marker = raw.rfind(b"Rich", 0x80, header)
    if marker < 0:
        raise ValueError("Missing product block")
    key = struct.unpack_from("<I", raw, marker + 4)[0]
    # LINK ends the block with one to three zero quadwords, chosen by the checksum.
    padding = 8 * ((key >> 5) % 3 + 1)
    if header != marker + 8 + padding or any(raw[marker + 8 : header]):
        raise ValueError("Unexpected padding after the product block")
    return key, header


def at_reference_headers(ref, raw):
    """Return the image with its PE header at the reference offset.

    A link with other objects than the original's has another product
    checksum, so its headers can start 8 or 16 bytes away. Only such a link
    is adjusted. The original's own product block fixes the offset.
    """
    key, header = product_block(raw)
    expected, target = product_block(ref)
    if header == target:
        return raw
    if key == expected:
        raise ValueError("Equal product blocks with different padding")
    end = struct.unpack_from("<I", raw, header + 84)[0]
    body = raw[header:end]
    shift = target - header
    if shift > 0:
        if any(body[-shift:]):
            raise ValueError("No room to move the PE header")
        moved = raw[:header] + bytes(shift) + body[:-shift]
    else:
        moved = raw[: header + shift] + body + bytes(-shift)
    return moved[:0x3C] + struct.pack("<I", target) + moved[0x40:] + raw[end:]


def relocations(image):
    return {item.rva for block in image.DIRECTORY_ENTRY_BASERELOC for item in block.entries if item.type == 3}


def fixup_changes(original, built, old_sites, new_sites):
    """Compare both the location and the *unrelocated* contents of HIGHLOW cells.

    A missing site and an extra one count separately, even if they refer
    to the same symbol. This report never normalizes the image.
    """
    for rva in sorted(old_sites | new_sites):
        left = original.get_dword_at_rva(rva) if rva in old_sites else None
        right = built.get_dword_at_rva(rva) if rva in new_sites else None
        if (left is None and rva in old_sites) or (right is None and rva in new_sites):
            raise ValueError(f"Unreadable relocation at RVA {rva:08x}")
        if left != right:
            yield rva, left, right


def fixup_report(path, changes):
    with path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, delimiter="\t", lineterminator="\n")
        writer.writerow(("rva", "original_value", "linked_value"))
        for row in changes:
            writer.writerow("" if v is None else f"{v:08x}" for v in row)


def same_section_headers(ref, raw, original, built, *, before_packaging=False):
    """Compare the actual forty-byte records at the same physical locations."""
    if len(original.sections) != len(built.sections):
        return False
    if before_packaging:
        if not any(s.Name.rstrip(b"\0") == b".rsrc" for s in built.sections):
            return False
        for old, new in zip(regions.resource_sizes(original), regions.resource_sizes(built), strict=True):
            if (
                old[0] != new[0]
                or old[1] != regions.PACKAGED_RESOURCE_SIZE
                or new[1] != regions.LINKED_RESOURCE_SIZE
            ):
                return False
    for old, new in zip(original.sections, built.sections):
        start = old.get_file_offset()
        if start != new.get_file_offset() or start + 40 > min(len(ref), len(raw)):
            return False
        if before_packaging and old.Name.rstrip(b"\0") == b".rsrc":
            # Already checked the virtual size. Compare the other 36 bytes literally.
            if ref[start : start + 8] != raw[start : start + 8]:
                return False
            if ref[start + 12 : start + 40] != raw[start + 12 : start + 40]:
                return False
        elif ref[start : start + 40] != raw[start : start + 40]:
            return False
    return True


def require_exact_sections(report, *names):
    for name in names:
        entry = report["sections"][name]
        if (
            entry["linked_offset"] != entry["original_offset"]
            or entry["linked_rva"] != entry["original_rva"]
            or entry["linked_size"] != entry["original_size"]
            or entry["same_file_offset"] != entry["original_size"]
        ):
            raise ValueError(f"Section {name} moved or differs in the file")


def file_differences(directory, ref, raw, original):
    """Account for every differing byte, by region and 4 KiB page in the reference file."""
    regions = [(0, original.OPTIONAL_HEADER.SizeOfHeaders, "PE headers")]
    for section in original.sections:
        regions.append((section.PointerToRawData, section.SizeOfRawData, section.Name.rstrip(b"\0").decode()))
    # The security directory gives a file offset, unlike the other PE directories.
    cert = original.OPTIONAL_HEADER.DATA_DIRECTORY[4]
    regions.append((cert.VirtualAddress, cert.Size, "certificate"))
    if len(raw) > len(ref):
        regions.append((len(ref), len(raw) - len(ref), "extra tail"))

    counts = {}
    cursor = 0
    with (directory / "file-differences.tsv").open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, delimiter="\t", lineterminator="\n")
        writer.writerow(
            ["region", "file_start", "file_end_exclusive", "different_bytes", "missing_bytes", "extra_bytes"]
        )
        for offset, size, name in regions:
            if cursor != offset or name in counts:
                raise ValueError(f"Unexpected reference layout at {name}")
            cursor += size
            counts[name] = 0
            for start in range(offset, cursor, 4096):
                end = min(cursor, start + 4096)
                left, right = ref[start:end], raw[start:end]
                changed = min(len(left), len(right)) - matches(left, right)
                missing = max(0, len(left) - len(right))
                extra = max(0, len(right) - len(left))
                if changed or missing or extra:
                    writer.writerow([name, f"{start:08x}", f"{end:08x}", changed, missing, extra])
                    counts[name] += changed + missing + extra
    if cursor != max(len(ref), len(raw)):
        raise ValueError("Incomplete file coverage")
    return counts


def report_targets(path, original, targets):
    """Rank observed address pairs. A shared relocation is evidence of a pointer, not identity."""
    labels = {}
    with (ROOT / "evidence/dataextent.tsv").open(encoding="utf-8-sig") as f:
        for line in f:
            fields = line.split("\t", 4)
            if len(fields) >= 4 and re.fullmatch("[0-9a-fA-F]{8}", fields[0]):
                labels[int(fields[0], 16)] = fields[3]
    iat = imports(original)

    def classify(address):
        if address in iat:
            return "imports"
        rva = address - 0x400000
        for section in original.sections:
            offset = rva - section.VirtualAddress
            if 0 <= offset < section.Misc_VirtualSize:
                if offset >= section.SizeOfRawData:
                    return "zero-filled"
                return section.Name.rstrip(b"\0").decode()
        return "other"

    totals = Counter()
    with path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, delimiter="\t", lineterminator="\n")
        writer.writerow(
            [
                "original_target",
                "linked_target",
                "references",
                "different_bytes",
                "original_region",
                "original_label",
            ]
        )
        for (x, y), count in targets.most_common():
            region = classify(x)
            changed = count * (4 - matches(x.to_bytes(4, "little"), y.to_bytes(4, "little")))
            totals[region] += changed
            writer.writerow([f"{x:08x}", f"{y:08x}", count, changed, region, labels.get(x, "")])
    return dict(totals)


def game_rows(pe):
    # These are the exclusions present in 1.14d's funcmap. Cross-check their
    # denominator with the oracle so a future mapping change cannot go unnoticed.
    excluded = {row["start"] for table in ("prebuilt", "runtime") for row in evidence(table)}
    for row in evidence("funcmap"):
        start = int(row["start"], 16)
        size = int(row["end"], 16) - start
        if row["start"] in excluded or row["symbol"].startswith(("__unwindfunclet$", "__ehhandler$")):
            continue
        if size == 6 and pe.get_data(start - 0x400000, 2) == b"\xff\x25":
            continue
        yield start, size, row


def compare_functions(original, built, link_map, report):
    symbols = function_map(link_map)
    count = size_sum = same_va = exact = equal_bytes = unknown = 0
    original_game, linked_game = hashlib.sha256(), hashlib.sha256()
    previous_end = same_file_positions = 0
    common_fixups = relocations(original) & relocations(built)
    targets = Counter()
    moved_bytes = fixup_only = fixup_diff = other_diff = 0
    residual_bytes = 0
    with (
        report.open("w", encoding="utf-8", newline="") as f,
        report.with_name("residuals.tsv").open("w", encoding="utf-8", newline="") as residual,
    ):
        sites = csv.writer(residual, delimiter="\t", lineterminator="\n")
        sites.writerow(
            ["function_va", "site_va", "different_bytes", "kind", "original_target", "linked_target", "name"]
        )
        writer = csv.writer(f, delimiter="\t", lineterminator="\n")
        writer.writerow(
            [
                "original_va",
                "linked_va",
                "length",
                "different_at_original_va",
                "differences_in_shared_fixups",
                "name",
            ]
        )
        for start, size, row in sorted(game_rows(original), key=lambda item: item[0]):
            if start < previous_end or size <= 0:
                raise ValueError(f"Invalid or overlapping game function at {start:08x}")
            previous_end = start + size
            name = row["symbol"]
            candidates = symbols.get(f"_r{start:06x}") or symbols.get(name, [])
            if not candidates and name.startswith("??0EnumModuleData@"):
                candidates = [
                    va for key in symbols if key.startswith("??0EnumModuleData@") for va in symbols[key]
                ]
            target = candidates[0] if len(candidates) == 1 else None
            rva = start - 0x400000
            left, right = original.get_data(rva, size), built.get_data(rva, size)
            if len(left) != size or len(right) != size:
                raise ValueError(f"Function range unavailable at {start:08x}")
            original_game.update(left)
            linked_game.update(right)
            same_file_positions += original.get_offset_from_rva(rva) == built.get_offset_from_rva(
                rva
            ) and original.get_offset_from_rva(rva + size - 1) == built.get_offset_from_rva(rva + size - 1)
            diff = [i for i, (a, b) in enumerate(zip(left, right)) if a != b]
            in_fixups = None
            if target == start:
                # Count only common HIGHLOW cells wholly inside this function.
                in_fixups = 0
                pending = set(diff)
                for i in range(size - 3) if diff else ():
                    if rva + i in common_fixups and left[i : i + 4] != right[i : i + 4]:
                        x = int.from_bytes(left[i : i + 4], "little")
                        y = int.from_bytes(right[i : i + 4], "little")
                        targets[x, y] += 1
                        changed = 4 - matches(left[i : i + 4], right[i : i + 4])
                        pending.difference_update(range(i, i + 4))
                        sites.writerow(
                            [
                                row["start"],
                                f"{start + i:08x}",
                                changed,
                                "HIGHLOW",
                                f"{x:08x}",
                                f"{y:08x}",
                                row["name"],
                            ]
                        )
                        residual_bytes += changed
                        in_fixups += changed
                for i in sorted(pending):
                    if i - 1 in pending:
                        continue
                    end = i + 1
                    while end in pending:
                        end += 1
                    sites.writerow([row["start"], f"{start + i:08x}", end - i, "other", "", "", row["name"]])
                    residual_bytes += end - i
                fixup_diff += in_fixups
                other_diff += len(diff) - in_fixups
                fixup_only += 0 < in_fixups == len(diff)
            else:
                moved_bytes += len(diff)
            writer.writerow(
                [row["start"], f"{target:08x}" if target else "", size, len(diff), in_fixups, row["name"]]
            )
            count += 1
            size_sum += size
            same_va += target == start
            unknown += target is None
            exact += target == start and not diff
            equal_bytes += size - len(diff)
    summary = (ROOT / "evidence/audit.tsv.summary").read_text(encoding="utf-8")
    totals = re.search(
        r"Without the C runtime: \d+ of (\d+) functions MATCH .*?, \d+ of (\d+) bytes", summary
    )
    if not totals or (count, size_sum) != tuple(map(int, totals.groups())):
        raise ValueError(f"Check exclusions against audit.tsv.summary ({count} functions, {size_sum} bytes)")
    regions = report_targets(report.with_name("targets.tsv"), original, targets)
    if (
        residual_bytes != fixup_diff + other_diff
        or sum(regions.values()) != fixup_diff
        or size_sum - equal_bytes != moved_bytes + residual_bytes
    ):
        raise ValueError("Inconsistent byte accounting")
    return dict(
        count=count,
        unlocated=unknown,
        same_address=same_va,
        same_file_positions=same_file_positions,
        same_address_and_bytes=exact,
        identical=(exact == same_file_positions == count and original_game.digest() == linked_game.digest()),
        original_sha256=original_game.hexdigest(),
        linked_sha256=linked_game.hexdigest(),
        length=size_sum,
        equal_bytes_at_original_addresses=equal_bytes,
        percent_equal_at_original_addresses=100 * equal_bytes / size_sum,
        same_address_differ_only_in_shared_fixups=fixup_only,
        different_bytes_in_moved_or_unlocated_ranges=moved_bytes,
        different_bytes_in_shared_fixups=fixup_diff,
        different_fixup_bytes_by_target_region=regions,
        other_different_bytes_in_same_address_functions=other_diff,
    )


def count_ranges(ref, raw, start_va, origin, size, ranges, path):
    """Compare the entire carve at literal *file* positions, without symbols.

    Some runtime records in audit.tsv span several fragments, so use the
    oracle's original function list. This includes unpaired functions too.
    A range match alone makes no claim about symbol identity.
    """
    count = length = same = exact = 0
    previous = start_va
    original = hashlib.sha256()
    linked = hashlib.sha256()
    with path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, delimiter="\t", lineterminator="\n")
        writer.writerow(["original_va", "file_offset", "length", "different_at_file_offset"])
        for lo, hi in ranges:
            if not previous <= lo < hi <= start_va + size:
                raise ValueError(f"Overlapping or invalid reference code at {lo:08x}")
            previous = hi
            pos = origin + lo - start_va
            end = pos + hi - lo
            left, right = ref[pos:end], raw[pos:end]
            if len(left) != hi - lo:
                raise ValueError("Truncated reference code")
            different = len(left) - (len(left) if left == right else matches(left, right))
            writer.writerow([f"{lo:08x}", f"{pos:08x}", hi - lo, different])
            original.update(left)
            linked.update(right)
            length += len(left)
            count += 1
            same += len(left) - different
            exact += different == 0
    return dict(
        count=count,
        exact_at_file_offset=exact,
        length=length,
        equal_file_offsets=same,
        original_sha256=original.hexdigest(),
        linked_sha256=linked.hexdigest(),
    )


def compare_carve(original, ref, raw, directory):
    (text,) = [s for s in original.sections if s.Name.rstrip(b"\0") == b".text"]
    base = original.OPTIONAL_HEADER.ImageBase + text.VirtualAddress
    with (ROOT / "build/ref/functions.tsv").open(encoding="utf-8-sig", newline="") as f:
        ranges = ((int(row["start"], 16), int(row["end"], 16)) for row in csv.DictReader(f, delimiter="\t"))
        result = count_ranges(
            ref, raw, base, text.PointerToRawData, text.SizeOfRawData, ranges, directory / "carve.tsv"
        )
    summary = (ROOT / "evidence/audit.tsv.summary").read_text(encoding="utf-8")
    totals = re.search(r"^original functions: (\d+) \((\d+) bytes of code\)", summary, re.M)
    if not totals or (result["count"], result["length"]) != tuple(map(int, totals.groups())):
        raise ValueError("Check the complete reference carve against audit.tsv.summary")
    return result


def archive_stale_reports(directory, digest):
    """Keep independent checks attached to the exact file they verified.

    A new link can change only the PDB and still have a different hash.
    Re-running the comparison on the same bytes keeps the checks in place.
    """
    linked = r'^\s*"linked_sha256": "([0-9a-f]{64})",?$'
    for name, pattern in (
        ("verification.md", r"^\* Local file `([0-9a-f]{64})`$"),
        ("release-check.md", r"^\*\*Unsigned build SHA-256\*\* `([0-9a-f]{64})`$"),
        ("release-check.json", linked),
        ("compression.json", linked),
        ("operands.json", linked),
    ):
        path = directory / name
        if path.is_file():
            match = re.search(pattern, path.read_text(encoding="utf-8"), re.MULTILINE)
            if match and match[1] != digest:
                path.replace(path.with_suffix(".previous" + path.suffix))


def compare(directory):
    ref, original = reference()
    linked = (directory / "Game.exe").read_bytes()
    raw = at_reference_headers(ref, linked)
    built = read_pe(raw)
    same = matches(ref, raw)
    common = min(len(ref), len(raw))
    counts = file_differences(directory, ref, raw, original)
    if sum(counts.values()) != max(len(ref), len(raw)) - same:
        raise ValueError("Inconsistent file difference totals")
    spans = regions.regions(original, ref, evidence("audit"), evidence("prebuilt"))
    details = regions.write(directory / "regions.tsv", ref, raw, spans)
    if sum(details.values()) != sum(counts.values()):
        raise ValueError("Inconsistent range totals")
    old_fixups, new_fixups = relocations(original), relocations(built)
    changes = list(fixup_changes(original, built, old_fixups, new_fixups))
    fixup_report(directory / "fixups.tsv", changes)
    changed_values = len(changes) - len(old_fixups ^ new_fixups)
    old_slots, new_slots = imports(original), imports(built)
    old_imp, new_imp = set(old_slots.values()), set(new_slots.values())
    old_exp, new_exp = exports(original), exports(built)
    sections = {}
    for old in original.sections:
        new = next((x for x in built.sections if x.Name == old.Name), None)
        offset, size = old.PointerToRawData, old.SizeOfRawData
        name = old.Name.rstrip(b"\0").decode()
        sections[name] = dict(
            original_offset=offset,
            linked_offset=new.PointerToRawData if new else None,
            original_rva=old.VirtualAddress,
            linked_rva=new.VirtualAddress if new else None,
            original_size=size,
            linked_size=new.SizeOfRawData if new else None,
            same_file_offset=matches(ref[offset : offset + size], raw[offset : offset + size]),
            same_section_offset=matches(old.get_data(), new.get_data()) if new else 0,
        )
    stats = dict(
        original_sha256=SHA256,
        linked_sha256=hashlib.sha256(linked).hexdigest(),
        identical=ref == linked,
        linked_header_offset=struct.unpack_from("<I", linked, 0x3C)[0],
        original_bytes=len(ref),
        linked_bytes=len(raw),
        equal_file_offsets=same,
        different_in_common_prefix=common - same,
        missing_tail=len(ref) - common,
        extra_tail=len(raw) - common,
        percent_of_original=100 * same / len(ref),
        differing_bytes_by_reference_region=counts,
        differing_bytes_by_reference_detail=details,
        sections=sections,
        same_section_headers=same_section_headers(ref, raw, original, built),
        vc8_resource_layout=same_section_headers(ref, raw, original, built, before_packaging=True),
        original_fixup_sites=len(old_fixups),
        linked_fixup_sites=len(new_fixups),
        same_fixup_sites_and_values=len(old_fixups & new_fixups) - changed_values,
        changed_values_at_shared_fixup_sites=changed_values,
        missing_fixup_sites=len(old_fixups - new_fixups),
        extra_fixup_sites=len(new_fixups - old_fixups),
        reference_certificate_bytes=original.OPTIONAL_HEADER.DATA_DIRECTORY[4].Size,
        linked_certificate_bytes=built.OPTIONAL_HEADER.DATA_DIRECTORY[4].Size,
        original_entry_rva=original.OPTIONAL_HEADER.AddressOfEntryPoint,
        linked_entry_rva=built.OPTIONAL_HEADER.AddressOfEntryPoint,
        imports_in_common=len(old_imp & new_imp),
        imports_at_original_slots=len(old_slots.items() & new_slots.items()),
        original_imports=len(old_imp),
        linked_imports=len(new_imp),
        exports_in_common=len(old_exp.keys() & new_exp.keys()),
        original_exports=len(old_exp),
        linked_exports=len(new_exp),
        moved_exports=[
            name.decode() for (name, ordinal), rva in old_exp.items() if new_exp.get((name, ordinal)) != rva
        ],
        same_resource_payloads=dict(resources(original)) == dict(resources(built)),
        reference_code_ranges=compare_carve(original, ref, raw, directory),
        game=compare_functions(
            original,
            built,
            (directory / "Game.map").read_text(encoding="latin1"),
            directory / "functions.tsv",
        ),
    )
    archive_stale_reports(directory, stats["linked_sha256"])
    (directory / "comparison.json").write_text(json.dumps(stats, indent=2) + "\n", encoding="utf-8")
    game = stats["game"]
    print(
        f"{directory.name}  {same:,}/{len(ref):,} original file offsets ({100 * same / len(ref):.4f}%)"
        f"  {len(raw):,} bytes  {game['same_address_and_bytes']:,} exact game functions"
        f"  {game['length'] - game['equal_bytes_at_original_addresses']:,} different game bytes"
        f"  identical={stats['identical']}"
    )
    return stats


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="Build directory with Game.exe and Game.map")
    parser.add_argument(
        "--require-identical", action="store_true", help="Exit 1 if any byte or the length differs"
    )
    parser.add_argument(
        "--require-game-identical",
        action="store_true",
        help="Exit 1 if any audited game function is missing, has moved or differs in any byte",
    )
    parser.add_argument(
        "--require-code-identical",
        action="store_true",
        help="Exit 1 if the complete .text section moves, changes size or differs at any offset",
    )
    options = parser.parse_args()
    report = compare(options.directory)
    if options.require_code_identical:
        try:
            require_exact_sections(report, ".text")
        except ValueError as error:
            raise SystemExit(str(error)) from error
    if (options.require_identical and not report["identical"]) or (
        options.require_game_identical and not report["game"]["identical"]
    ):
        raise SystemExit(1)
