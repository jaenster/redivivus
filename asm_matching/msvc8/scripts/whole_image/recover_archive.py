"""Export the hash-pinned 1.14d archival reconstruction beside the unsigned build.

Optional, local only. The sole permissible file is the already published,
independently verified retail image, using the archived release records.
The compiler's executable, its symbols and the installed game remain intact.
"""

import argparse
import hashlib
import json
import os
import sys
import tempfile
from pathlib import Path

import compare

sys.path.insert(0, str(Path(__file__).resolve().parent / "tests"))
import verify
import verify_release


def export_exact(directory, contents):
    """Publish only a complete, verified release. Refuse to replace other files."""
    verify_release.check_known_release(contents)
    path = directory / "Game.exe"
    if path.is_symlink():
        raise ValueError("Unexpected link in the local archive directory")
    if path.exists():
        verify_release.check_known_release(path.read_bytes())
        return
    with tempfile.TemporaryDirectory(dir=directory) as temp:
        pending = Path(temp) / "verified.bin"
        pending.write_bytes(contents)
        verify_release.check_known_release(pending.read_bytes())
        # Windows rename fails if a different file appeared in the meantime.
        pending.rename(path)
    verify_release.check_known_release(path.read_bytes())


def recover(root, original, patch, oracle):
    if root.parent != (compare.ROOT / "build-exe").resolve():
        raise ValueError("Expected an existing run in build-exe")
    directory = root / "archival"
    local = root / "historical/packaged"
    if directory.resolve() != directory or local.resolve() != local:
        raise ValueError("Expected local directories without links")
    directory.mkdir(exist_ok=True)
    report, checked = verify_release.check(local, original, patch, oracle)
    export_exact(directory, checked)
    for source in (original, local / "Game.exe"):
        if source.samefile(directory / "Game.exe"):
            raise ValueError("Expected separate archival and source files")
    # Use the build's own symbol map to cross-check the final addresses.
    # This is diagnostic metadata, not a symbol file from Blizzard.
    (directory / "Game.map").write_bytes((local / "Game.map").read_bytes())
    actual = compare.compare(directory)
    if not actual["identical"] or not actual["game"]["identical"] or actual["linked_sha256"] != verify.GOLD:
        raise ValueError("The strict file comparison failed")
    result = verify.verify(directory, original, root / "audit/current.tsv")
    if not result["identical"]:
        raise ValueError("The independent comparison failed")
    if hashlib.sha256((local / "Game.exe").read_bytes()).hexdigest() != report["linked_sha256"]:
        raise ValueError("The source build changed during archival verification")
    (directory / "provenance.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    (directory / "README.md").write_text(
        "# Archival reproduction of Game.exe 1.14d\n\n"
        "This file reproduces the published release using a verified local VC8 build "
        "and the original release records. It passed the literal whole-file comparison "
        "and the independent game function check. It is a local research artifact. "
        "Keep it out of version control.\n\n"
        f"* Archived image SHA-256 `{verify.GOLD}`\n"
        f"* Unsigned build SHA-256 `{report['linked_sha256']}`\n\n"
        "The compiled image in [historical/packaged](../historical/packaged/verification.md) "
        "remains unsigned. The earlier link time, PDB identity and Blizzard publisher record "
        "belong to the archived release. No new signature was created. Game.map is the local "
        "linker's map. The fresh PDB corresponds to the unsigned build only.\n\n"
        "[Byte sources](../historical/packaged/release-check.md) · [Strict comparison](comparison.json) "
        "· [Provenance at export](provenance.json)\n",
        encoding="utf-8",
    )
    verify.write_summary(directory, result, original)
    print(f"Verified archival image {directory / 'Game.exe'}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=compare.OUTPUT, help="Run with the historical checks")
    parser.add_argument("--original", type=Path, required=True, help="Installed Game.exe 1.14d")
    parser.add_argument(
        "--patch", type=Path, required=True, help="Archive of the published LODPatch_114d.exe"
    )
    parser.add_argument(
        "--oracle",
        type=Path,
        default=Path(os.getenv("VC8_ORACLE", verify.ROOT / "zig/zig-out/bin/oracle-zig.exe")),
    )
    args = parser.parse_args()
    recover(args.root.resolve(), args.original.resolve(), args.patch.resolve(), args.oracle.resolve())
