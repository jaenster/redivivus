"""Build and verify the complete local x86 experiment in one native VC8 environment.

No downloads. The run ends with the unsigned file from LINK, and beside it
under archival/ the exact published Game.exe with a matching PDB. Use
--no-archive to compare the release in memory only. --incremental reuses the
compiler cache for sources that did not change. No game executable is run.
"""

import argparse
import hashlib
import json
import os
import subprocess
import sys
from pathlib import Path

import build
import compare
import historical_sdk

HERE = Path(__file__).resolve().parent


def run(*cmd):
    subprocess.run(cmd, cwd=build.REPO, check=True)


def script(name, *args):
    print(f"\nRunning {name}", flush=True)
    flags = ["-I"] if name.startswith("tests/") else []
    run(sys.executable, *flags, "-B", "-u", HERE / name, *args)


def audit(oracle, out):
    path = out / "audit"
    path.mkdir(exist_ok=True)
    mapping = path / "funcmap.tsv"
    result = path / "current.tsv"
    run(oracle, "map", "--root", compare.ROOT, "--out", mapping)
    run(oracle, "audit", "--root", compare.ROOT, "--funcmap", mapping, "--out", result)
    summary = result.with_suffix(".tsv.summary").read_text("utf-8")
    if "Without the C runtime: 14887 of 14887 functions MATCH" not in summary:
        raise ValueError(f"Unexpected result of the ordinary object audit in {path}")
    return result


def checked_path(path):
    resolved = path.resolve()
    if not resolved.is_file():
        raise ValueError(f"Missing local file {resolved}")
    return resolved


def reproduce(options):
    out = compare.output_directory(options.run)
    if out.exists() and not options.from_layout:
        raise ValueError(f"Use a new run name. Output already exists at {out}")
    if options.from_layout and not (out / "with-data/with-archive/packaged/comparison.json").is_file():
        raise ValueError("Expected a complete layout with both controls for --from-layout")
    if options.repeat == options.run:
        raise ValueError("Use different names for the two runs")
    repeat = []
    if options.repeat:
        previous = compare.output_directory(options.repeat) / "historical/packaged"
        checked_path(previous / "Game.exe")
        repeat = ["--repeat", previous]
    if os.name != "nt" or not all(
        os.getenv(k) for k in ("VC8_NATIVE_CL", "VC8_NATIVE_ROOT", "INCLUDE", "LIB")
    ):
        raise ValueError("Use the native VC8 environment with the x86 SDK libraries")
    base = options.inputs.resolve()
    crt = base / "kb971090"
    sdk = base / "compiler-inputs"
    historical_sdk.verify_inputs(sdk)
    original = checked_path(options.original)
    if hashlib.sha256(original.read_bytes()).hexdigest() != compare.SHA256:
        raise ValueError("Expected the installed 1.14d release")
    oracle = checked_path(options.oracle)
    library = checked_path(base / "pkware-dcl-1.11/IMPLODE.LIB")
    earlier = checked_path(base / "patch-inputs/LODPatch_114c.exe")
    release = checked_path(base / "patch-inputs/LODPatch_114d.exe")
    mpq = ["--patch", checked_path(options.tables)] if options.tables else []
    os.environ.update(
        REDIVIVUS_IMAGE_RUN=options.run,
        VC8_ORACLE=str(oracle),
        ORACLE_TRANSLATED=str(compare.ROOT / "translated"),
    )
    # All compiler calls are serial. Do not regenerate the shared PCH
    # until the run's final native test has completed.
    if not options.from_layout:
        script(
            "build.py",
            "--oracle",
            oracle,
            "--crt-dir",
            crt,
            *([] if options.incremental else ["--force"]),
            "--pkware",
            library,
            "--data-patch",
            earlier,
        )
    os.environ["LIB"] = str(crt) + ";" + os.environ["LIB"]
    script("historical.py", "--root", out, "--inputs", sdk, "--crt-dir", crt)
    current = audit(oracle, out)
    checked = out / "historical/packaged"
    script("compare.py", checked, "--require-game-identical", "--require-code-identical")
    for test in ("test_compare", "test_historical"):
        script("tests/" + test + ".py")
    for test in ("test_archive", "test_pkware", "test_compare_bytes"):
        script("tests/" + test + ".py", "--out", out)
    for test, extra in (("emulate_pkware", []), ("emulate_operands", mpq)):
        script("tests/" + test + ".py", "--out", out, "--original", original, "--historical", *extra)
    script(
        "tests/verify.py",
        checked,
        "--original",
        original,
        "--audit",
        current,
        "--summary",
        "--authenticode",
        "--library",
        library,
        "--control",
        out / "with-data/packaged",
        "--data-control",
        out / "historical-control/packaged",
        "--data-patch",
        earlier,
        "--oracle",
        oracle,
        *repeat,
    )
    records = ["--original", original, "--patch", release, "--oracle", oracle]
    if not options.no_archive:
        script("recover_archive.py", "--root", out, *records)
        script(
            "compare.py",
            out / "archival",
            "--require-identical",
            "--require-game-identical",
            "--require-code-identical",
        )
    else:
        script("tests/verify_release.py", checked, *records)
    result = json.loads((checked / "release-check.json").read_text("utf-8"))
    print(f"\nUnsigned local image: {result['unsigned_build']['equal_file_offsets']:,} equal file positions")
    print(f"Archival comparison: {result['archival_comparison']['different']} differences")
    print(f"Results: {checked / 'release-check.md'}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run", required=True, help="Fresh run name under build-exe")
    parser.add_argument(
        "--inputs",
        type=Path,
        default=compare.ROOT / "build-exe/whole-image",
        help="Local parent of kb971090, compiler-inputs, pkware-dcl-1.11 and patch-inputs",
    )
    parser.add_argument("--original", required=True, type=Path, help="Installed 1.14d Game.exe")
    parser.add_argument(
        "--tables", type=Path, help="Optional installed patch_d2.mpq for the isolated branch tests"
    )
    parser.add_argument(
        "--oracle",
        type=Path,
        default=os.getenv("VC8_ORACLE", compare.ROOT / "zig/zig-out/bin/oracle-zig.exe"),
    )
    parser.add_argument("--repeat", help="Earlier independent run name for the repeatability test")
    parser.add_argument(
        "--from-layout", action="store_true", help="Use a just-finished build.py run with its current PCH"
    )
    parser.add_argument("--incremental", action="store_true", help="Recompile only the sources that changed")
    parser.add_argument(
        "--no-archive", action="store_true", help="Check the release in memory without saving it"
    )
    parser.add_argument("--save-archive", action="store_true", help=argparse.SUPPRESS)
    reproduce(parser.parse_args())
