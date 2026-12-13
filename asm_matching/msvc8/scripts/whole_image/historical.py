"""Relink two complete local VC8 builds with the historical tool inputs.

Requires build.py --force --pkware ... --data-patch ... and the same
compiler cache. The output remains unsigned, with a new local PDB. Only
comparison functions read the reference file here.
"""

import argparse
import hashlib
import json
import os
import shutil
from pathlib import Path
from types import SimpleNamespace

import build
import compare
import dcl_archive
import debug_directory
import historical_crt
import historical_groups as groups
import historical_sdk as sdk
import historical_zlib as zlib
import layout
import package_resources


def inputs(root, compiler_inputs, crt):
    if os.name != "nt" or not os.getenv("VC8_NATIVE_CL"):
        raise ValueError("Use the native VC8 build environment")
    if root.parent != (compare.ROOT / "build-exe").resolve():
        raise ValueError("Expected an existing local run under build-exe")
    sdk.verify_inputs(compiler_inputs)
    for name, digest in build.KB971090.items():
        if hashlib.sha256((crt / name).read_bytes()).hexdigest() != digest:
            raise ValueError(f"Unexpected CRT library {name}")
    tools = json.loads((root / "tools.json").read_text("utf-8"))
    vc = Path(os.environ["VC8_NATIVE_CL"]).parent
    for name in ("cl.exe", "link.exe"):
        if hashlib.sha256((vc / name).read_bytes()).hexdigest() != tools[name]:
            raise ValueError(f"Use the same {name} as the layout build")
    for directory in (root, root / "with-data"):
        base = directory / "with-archive"
        for path in (base / "archive.sha256", base / "layout/link.rsp", directory / "layout/placements.tsv"):
            if not path.is_file():
                raise ValueError(f"Missing {path}. Run build.py with both optional inputs first")
    os.environ["LIB"] = str(crt) + ";" + os.environ["LIB"]


def check_link(dest, addresses, with_data):
    historical_crt.verify_storage(dest, addresses)
    raw = (dest / "Game.exe").read_bytes()
    built = compare.read_pe(raw)
    ref, original = compare.reference()
    if (
        original.DOS_HEADER.e_lfanew != built.DOS_HEADER.e_lfanew
        or raw[: built.DOS_HEADER.e_lfanew] != ref[: original.DOS_HEADER.e_lfanew]
    ):
        raise ValueError("Different DOS stub or linker record")
    values = built.parse_rich_header()["values"]
    if len(values) != 28 or values != original.parse_rich_header()["values"]:
        raise ValueError("Unexpected product order, build or count")
    debug_directory.verify(SimpleNamespace(out=dest), original, built)
    result = compare.compare(dest)
    layout.verify_result(result, original, built)
    compare.require_exact_sections(result, ".text", ".data", ".reloc")
    if compare.relocations(original) != compare.relocations(built):
        raise ValueError("Different relocation sites or values")
    packaged = package_resources.main(dest.parent)
    changes = {name: n for name, n in packaged["differing_bytes_by_reference_detail"].items() if n}
    allowed = {
        "TimeDateStamp",
        "PDB identity",
        "CheckSum",
        "Certificate directory",
        "Certificate table",
        "Embedded data",
    }
    if set(changes) - allowed or changes.get("Embedded data", 0) != (0 if with_data else 4587):
        raise ValueError(f"Unexpected residual differences {changes}")
    if changes.get("Certificate table") != 6120 or packaged["linked_certificate_bytes"]:
        raise ValueError("Expected unsigned output and the exact reference certificate length")
    print("Verified full code, 14 tool entries, 2,424 variable addresses and all relocations")
    print("Whole-file differences", changes)
    return packaged, [
        {"product": f"0x{tool >> 16:04x}", "build": tool & 65535, "count": count}
        for tool, count in zip(values[::2], values[1::2], strict=True)
    ]


def relink(root, compiler_inputs, crt, *, with_data):
    before = root / "with-data" if with_data else root
    base = before / "with-archive"
    out = root / ("historical" if with_data else "historical-control")
    dest = out / "layout"
    dest.mkdir(exist_ok=True, parents=True)
    manifest = out / "inputs.json"
    manifest.unlink(missing_ok=True)
    print(f"Grouping checked VC8 inputs for {out.name}")
    args = [k.strip('"') for k in (base / "layout/link.rsp").read_text("ascii").splitlines()]
    groups.select(args, "Game.res")
    units = groups.modules(args, root)
    skipped = groups.skip_empty(args, units)
    addresses = historical_crt.restore_storage(root, before / "layout", args, dest)
    totals = zlib.replace(args, dest, compiler_inputs)
    sdk.vendor_libraries(args, compiler_inputs, dest)
    sdk.sdk_libraries(args, compiler_inputs, dest)
    historical_crt.restore_alias(args, dest, crt)
    groups.combine_il(args, dest)
    archives = groups.packages(args, dest)
    groups.recover_units(args, dest, units)
    print(f"Linking {sum(k.endswith('.obj') for k in args)} objects and grouped libraries")
    dcl_archive.relink(args, dest)
    packaged, records = check_link(dest, addresses, with_data)
    shutil.copyfile(base / "archive.sha256", out / "archive.sha256")
    metadata = {
        "linked_sha256": packaged["linked_sha256"],
        "baseline_sha256": hashlib.sha256((base / "packaged/Game.exe").read_bytes()).hexdigest(),
        "compiler_inputs": sdk.DIGESTS,
        "crt": build.KB971090,
        "pkware": (out / "archive.sha256").read_text("ascii").strip(),
        "earlier_data": with_data,
        "zlib_c_functions": totals,
        "excluded_inactive": skipped,
        "libraries": archives,
        "tool_records": records,
    }
    manifest.write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=compare.OUTPUT, help="Existing whole-image run")
    parser.add_argument("--inputs", type=Path, required=True, help="Historical libraries and zlib release")
    parser.add_argument("--crt-dir", type=Path, required=True, help="KB971090 CRT directory")
    opts = parser.parse_args()
    paths = opts.root.resolve(), opts.inputs.resolve(), opts.crt_dir.resolve()
    inputs(*paths)
    for use_data in (False, True):
        relink(*paths, with_data=use_data)


if __name__ == "__main__":
    main()
