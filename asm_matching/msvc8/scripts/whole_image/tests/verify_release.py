"""Read-only accounting for the one published Game.exe 1.14d release.

Require the installed file, a separately verified Blizzard patch, and a
finished unsigned local build. Compare the build directly first. Then
account for archival fields as a separate byte stream. No output executable,
symbol database or certificate is produced or changed by this check.
"""

import argparse
import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
import uuid
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import verify

import debug_directory

# scripts/fetch_reference.sh and evidence/toolchain.md. Use the published
# timestamp, never the user's clock, to check the historical record.
PATCH_SHA256 = "5ee5b6f09c338324db14ea3ec03a4b8a9b36e4eea249bb12f1fb592558d6434d"
LINK_TIME = datetime(2016, 5, 31, 19, 2, 20, tzinfo=timezone.utc)
SIGNED_LENGTH = 3618792
UNSIGNED_LENGTH = 3612672
SIGNED_CONTENT_SHA256 = "39020cd100c5b560fca76471a43d7e0d5106885f223a127319984460576928ff"
SIGNATURE_SHA256 = "5cc647ac700a20a26407eec05484ef4b3eee29d23c14ec71a253c3d0237315fb"
CERTIFICATE_SIZE = 6120
TOOL_FIELDS = (
    ("PE timestamp", 0x128, 4),
    ("PE checksum", 0x178, 4),
    ("debug timestamp", 0x2CC764, 4),
    ("export timestamp", 0x304534, 4),
    ("PDB GUID", 0x2FFF84, 16),
)


@dataclass(frozen=True)
class Records:
    guid: uuid.UUID
    signature: bytes
    recorded_digest: str


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def check_known_release(raw):
    if len(raw) != SIGNED_LENGTH or sha256(raw) != verify.GOLD:
        raise ValueError("Expected the exact published 1.14d release")


def release_records(patch, oracle, work):
    """Authenticate the distribution before reading its member. Keep only typed records."""
    if patch.stat().st_size != 6343200 or sha256(patch.read_bytes()) != PATCH_SHA256:
        raise ValueError("Expected the published LODPatch_114d.exe")
    import lief

    with tempfile.TemporaryDirectory(dir=work) as temp:
        output = Path(temp) / "member.bin"
        subprocess.run(
            [oracle.resolve(), "mpq-extract", patch.resolve(), "Game.exe", output.resolve()],
            check=True,
            cwd=temp,
            timeout=120,
        )
        raw = output.read_bytes()
    check_known_release(raw)
    signed = lief.PE.parse(raw)
    if not signed or signed.verify_signature() != lief.PE.Signature.VERIFICATION_FLAGS.OK:
        raise ValueError("The archived PE signature failed its integrity check")
    (signature,) = signed.signatures
    recorded = bytes(signature.content_info.digest)
    if len(recorded) != 20 or recorded != bytes(signed.authentihash_sha1):
        raise ValueError("Unexpected signed content digest")
    if tuple(verify.link_fields(raw)) != TOOL_FIELDS:
        raise ValueError("Unrecognized release headers")
    for name, pos, _ in TOOL_FIELDS:
        if name.endswith("timestamp") and struct.unpack_from("<I", raw, pos)[0] != int(LINK_TIME.timestamp()):
            raise ValueError(f"The documented time disagrees with the {name}")
    guid = uuid.UUID(bytes_le=raw[0x2FFF84:0x2FFF94])
    if guid.version != 4 or struct.unpack_from("<I", raw, 0x2FFF94)[0] != 1:
        raise ValueError("Unexpected original PDB identity")
    # Only the DER value is archival input. Check the containing table and
    # its two zero alignment bytes separately against the measured layout.
    certificate = raw[UNSIGNED_LENGTH:]
    if (
        struct.unpack_from("<IHH", certificate) != (CERTIFICATE_SIZE, 0x200, 2)
        or certificate[8:10] != b"\x30\x82"
    ):
        raise ValueError("Unexpected 1.14d WIN_CERTIFICATE")
    size = 4 + int.from_bytes(certificate[10:12], "big")
    payload = certificate[8 : 8 + size]
    if size != 6110 or certificate[8 + size :] != bytes(2) or sha256(payload) != SIGNATURE_SHA256:
        raise ValueError("Invalid archival signature record")
    return Records(guid, payload, recorded.hex())


def pe_checksum(parts):
    """The PE checksum over even-length spans. The checksum word pair must be zero."""
    total = length = 0
    for data in parts:
        if len(data) % 2:
            raise ValueError("Unexpected odd span in the 1.14d checksum calculation")
        total += sum(word for (word,) in struct.iter_unpack("<H", data))
        length += len(data)
    while total > 0xFFFF:
        total = (total & 0xFFFF) + (total >> 16)
    return total + length


def check_local_file(directory, reference, local):
    """Preserve the unadjusted count, including all of the reference tail."""
    check_known_release(reference)
    if len(local) != UNSIGNED_LENGTH:
        raise ValueError("Expected a complete local unsigned file")
    differences = verify.packaging_delta(reference, local, require_toolchain=True)
    if tuple(verify.link_fields(local)) != TOOL_FIELDS:
        raise ValueError("Moved metadata field in local build")
    times = [
        struct.unpack_from("<I", local, pos)[0] for name, pos, _ in TOOL_FIELDS if name.endswith("timestamp")
    ]
    # LINK stamps the export table before the two headers. A link that
    # crosses a second boundary leaves that stamp one second earlier.
    if max(times) - min(times) > 1:
        raise ValueError("Local link timestamps disagree")
    if pe_checksum([local[:0x178], bytes(4), local[0x17C:]]) != struct.unpack_from("<I", local, 0x178)[0]:
        raise ValueError("Local PE checksum is wrong")
    local_guid, age = debug_directory.pdb_identity((directory / debug_directory.PDB).read_bytes())
    if local[0x2FFF84:0x2FFF98] != struct.pack("<16sI", local_guid, age) or age != 1:
        raise ValueError("The local debug identifier does not match its PDB")
    stats = json.loads((directory / "comparison.json").read_text("utf-8"))
    if (
        stats["linked_sha256"] != sha256(local)
        or stats["original_sha256"] != verify.GOLD
        or stats["equal_file_offsets"] != len(reference) - sum(differences.values())
        or stats["identical"]
    ):
        raise ValueError("Stale comparison for the local file")
    verify.check_historical_input(directory, reference, local)
    return differences, stats


def release_comparison(reference, local, records):
    """Require every computed span to equal the corresponding installed bytes.

    The release checksum, directory, table header and alignment are evaluated
    independently. The original publisher's signature is deliberately the
    last input considered, after checking the covered content in full.
    """
    check_known_release(reference)
    verify.packaging_delta(reference, local, require_toolchain=True)
    time_word = struct.pack("<I", int(LINK_TIME.timestamp()))
    guid = records.guid.bytes_le
    # The 1.14d PE has contiguous file sections and no extra overlay.
    # Exclude only checksum, security directory and trailing table. Match the
    # two standard-library digests against the archived signature and LIEF.
    contents = (
        local[:0x128],
        time_word,
        local[0x12C:0x178],
        local[0x17C:0x1B8],
        local[0x1C0:0x2CC764],
        time_word,
        local[0x2CC768:0x2FFF84],
        guid,
        local[0x2FFF94:0x304534],
        time_word,
        local[0x304538:],
    )
    hash1 = hashlib.sha1()
    hash256 = hashlib.sha256()
    for part in contents:
        hash1.update(part)
        hash256.update(part)
    if hash256.hexdigest() != SIGNED_CONTENT_SHA256 or hash1.hexdigest() != records.recorded_digest:
        raise ValueError("Release identity does not recover the recorded signed digest")
    if sum(map(len, contents)) != UNSIGNED_LENGTH - 12:
        raise ValueError("Incorrect coverage of the original image")
    if len(records.signature) != 6110 or sha256(records.signature) != SIGNATURE_SHA256:
        raise ValueError("Unrecognized publisher record")

    # The following fields describe only the immutable, hash-pinned retail
    # release. Never apply them to the file or to its real local symbols.
    header = struct.pack("<IHH", CERTIFICATE_SIZE, 0x200, 2)
    padding = bytes(CERTIFICATE_SIZE - len(header) - len(records.signature))
    security = struct.pack("<II", UNSIGNED_LENGTH, CERTIFICATE_SIZE)
    spans = (
        *contents[:3],
        bytes(4),
        contents[3],
        security,
        *contents[4:],
        header,
        records.signature,
        padding,
    )
    checksum = pe_checksum(spans)
    if checksum != struct.unpack_from("<I", reference, 0x178)[0]:
        raise ValueError("Release checksum is different")
    digest = hashlib.sha256()
    checked = []
    pos = 0
    for index, span in enumerate(spans):
        part = struct.pack("<I", checksum) if index == 3 else span
        if reference[pos : pos + len(part)] != part:
            raise ValueError(f"Different release bytes in span starting at {pos:#x}")
        pos += len(part)
        digest.update(part)
        checked.append(part)
    if pos != len(reference) or digest.hexdigest() != verify.GOLD:
        raise ValueError("Incorrect full release comparison")
    report = {
        "identical": True,
        "bytes_checked": pos,
        "different": 0,
        "sha256": digest.hexdigest(),
        "signed_content_bytes": sum(map(len, contents)),
        "signed_content_sha1": hash1.hexdigest(),
        "signed_content_sha256": hash256.hexdigest(),
        "link_time": LINK_TIME.isoformat(),
        "pdb_guid": str(records.guid),
        "pkcs7_sha256": sha256(records.signature),
        "calculated_pe_checksum": checksum,
        "bytes_by_source": {
            "fresh_build": sum(map(len, contents)) - 3 * len(time_word) - len(guid),
            "documented_link_time_three_times": 3 * len(time_word),
            "archived_debug_identifier": len(guid),
            "computed_checksum_and_certificate_framing": 4 + len(security) + len(header) + len(padding),
            "archived_publisher_record": len(records.signature),
        },
    }
    # The optional archival exporter can only receive the complete pinned
    # release after every position and the whole SHA-256 have been checked.
    return report, b"".join(checked)


def write_report(directory, result):
    fresh = result["unsigned_build"]
    release = result["archival_comparison"]
    total = release["bytes_checked"]
    if sum(release["bytes_by_source"].values()) != total:
        raise ValueError("Incomplete release provenance")
    rows = [
        "# Game.exe 1.14d release comparison",
        "",
        "| Check | Identical bytes | Differing or missing bytes |",
        "|---|---:|---:|",
        f"| Fresh unsigned x86 build | {fresh['equal_file_offsets']:,} of {total:,} | {total - fresh['equal_file_offsets']:,} |",
        f"| Read-only comparison with the historical release records | {total:,} of {total:,} | 0 |",
        "",
        "The first row compares the files on disk without exclusions. The second uses the local build's "
        "bytes plus the historical link time, debug identifier and publisher record. It compares every "
        "byte in sequence, including the entire certificate table. It does not change the executable "
        "or the PDB, sign any file, or issue a new executable.",
        "",
        f"**Full archival SHA-256** `{release['sha256']}`",
        "",
        f"**Unsigned build SHA-256** `{fresh['sha256']}`",
        "",
        "[Byte comparison](verification.md) · [Machine-readable results](release-check.json)",
        "",
        "## Sources of the archived bytes",
        "",
        "| Source | Bytes |",
        "|---|---:|",
        f"| Rebuilt file outside release-specific records | {release['bytes_by_source']['fresh_build']:,} |",
        "| Documented link time, stored three times | 12 |",
        "| Original debug database identifier from the archived update | 16 |",
        "| Recomputed PE checksum, certificate entry, header and padding | 22 |",
        "| Original PKCS #7 record from the archived update | 6,110 |",
        f"| **Total** | **{total:,}** |",
        "",
        "The byte counts above assign complete fields to their sources. Some individual bytes in those "
        "fields also happen to agree in the unmodified files. The strict file comparison counts all of them.",
        "",
        f"The archived update contained the expected 1.14d member. Its link time agrees with the documented "
        f"`{release['link_time']}`. The archived PDB identifier is `{release['pdb_guid']}`. "
        "The fresh identifier was separately checked against this run's own debug database.",
        "",
        "## Independent checks",
        "",
        f"The signed content of the fresh file differs at {fresh['covered_differences']} positions. "
        f"Using the historical time and GUID, all {release['signed_content_bytes']:,} bytes covered by "
        "[Authenticode](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format#authenticode-pe-image-hash) "
        "agree before the certificate is considered. The release SHA-1 matches the value in the signed "
        "record. An independent SHA-256 and the final full-file SHA-256 match as well.",
        "",
        f"* Verified distribution SHA-256 `{PATCH_SHA256}`",
        f"* Original signed-content SHA-1 `{release['signed_content_sha1']}`",
        f"* Original signed-content SHA-256 `{release['signed_content_sha256']}`",
        f"* PKCS #7 record SHA-256 `{release['pkcs7_sha256']}`",
        f"* Calculated release PE checksum `{release['calculated_pe_checksum']:#010x}`",
        "",
        "These are checks of one existing release. A new build cannot independently generate Blizzard's "
        "historical signature or determine that run's debug identifier from the game code.",
    ]
    (directory / "release-check.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    (directory / "release-check.md").write_text("\n".join(rows) + "\n", encoding="utf-8")


def check(directory, original, patch, oracle):
    directory = directory.resolve()
    if directory.parent.name != "historical" or directory.name != "packaged":
        raise ValueError("Use the verified historical/packaged directory")
    source = directory / "Game.exe"
    if source.samefile(original):
        raise ValueError("Provide a separate installed 1.14d reference")
    reference = original.read_bytes()
    local = source.read_bytes()
    differences, stats = check_local_file(directory, reference, local)
    covered, hashes = verify.signature_check(directory, stats, original)
    if hashes[0] != SIGNED_CONTENT_SHA256 or covered != sum(
        differences.get(k, 0) for k, _, _ in TOOL_FIELDS if k != "PE checksum"
    ):
        raise ValueError("Unexpected signed content ranges")
    records = release_records(patch, oracle, directory)
    release, checked = release_comparison(reference, local, records)
    # Prove that this check left both executables untouched.
    if original.read_bytes() != reference or source.read_bytes() != local:
        raise ValueError("Input changed during verification")
    result = {
        "patch_sha256": PATCH_SHA256,
        "installed_sha256": verify.GOLD,
        "linked_sha256": sha256(local),
        "unsigned_build": {
            "identical": False,
            "sha256": sha256(local),
            "equal_file_offsets": stats["equal_file_offsets"],
            "differing_or_missing": differences,
            "covered_differences": covered,
            "signed_content_sha256": hashes[1],
        },
        "archival_comparison": release,
    }
    write_report(directory, result)
    print(f"Fresh unsigned build: {stats['equal_file_offsets']:,}/{len(reference):,} bytes equal")
    print(f"Read-only release comparison: {release['bytes_checked']:,}/{len(reference):,} bytes equal")
    print(f"Full archival SHA-256 {release['sha256']}")
    return result, checked


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--original", type=Path, required=True, help="Separately installed Game.exe 1.14d")
    parser.add_argument("--patch", type=Path, required=True, help="Local, hash-verified LODPatch_114d.exe")
    parser.add_argument(
        "--oracle",
        type=Path,
        default=Path(os.getenv("VC8_ORACLE", verify.ROOT / "zig/zig-out/bin/oracle-zig.exe")),
    )
    options = parser.parse_args()
    check(options.directory, options.original, options.patch, options.oracle)
