"""Build and run a VC8 console test against both sets of compression objects.

Run in the same command environment as build.py, after the layout link.
No game image, user files, or external fixtures are used by the programs.
"""

import argparse
import hashlib
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from build import CACHE, OUTPUT, response, run
from pkware import GROUPS, SOURCE


HERE = Path(__file__).resolve().parent


def exercise(directory, objects, headers=None):
    directory.mkdir(parents=True, exist_ok=True)
    cc = Path(os.environ["VC8_NATIVE_CL"])
    test = directory / "roundtrip.obj"
    exe = directory / "roundtrip.exe"
    includes = ["/I" + str(headers)] if headers else []
    run(
        [cc, *includes, "@" + str(CACHE / "cl.rsp"), "/Y-", "/Fo" + str(test), HERE / "roundtrip.cpp"],
        directory / "compile.log",
        cwd=directory,
    )
    args = [
        "/NOLOGO",
        "/FIXED:NO",
        "/MACHINE:X86",
        "/SUBSYSTEM:CONSOLE",
        "/INCREMENTAL:NO",
        "/OUT:" + str(exe),
        "/MAP:" + str(exe.with_suffix(".map")),
        test,
        *objects,
        "libcmt.lib",
        "kernel32.lib",
    ]
    run(
        [cc.with_name("link.exe"), response(directory / "link.rsp", args)],
        directory / "link.log",
        cwd=directory,
    )
    result = subprocess.run(
        [exe], cwd=directory, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=90
    )
    msg = result.stdout.decode("latin1").strip()
    if result.returncode or msg != "1404 compression and decompression cases passed":
        raise ValueError(f"{directory.name}: {result.returncode}: {msg}")
    data = (directory / "streams.bin").read_bytes()
    print(
        directory.name,
        "41,121 copy/fill, 276 bucket, 257 table and 17 header checks passed,",
        msg,
        hashlib.sha256(data).hexdigest(),
    )
    return data


def check(out):
    # Use the actual inputs named by the final link, including any
    # subsequently split contributions. Do not rebuild the library here.
    args = (out / "layout/link.rsp").read_text("ascii").splitlines()
    objects = [Path(arg.strip('"')) for arg in args if arg.strip('"').endswith(".obj")]
    built = []
    for name in GROUPS:
        (obj,) = [
            p for p in objects if p.stem == name and (p.parent.name == "pkware" or p.parent.name == "PKWARE")
        ]
        built.append(obj)
    original = [CACHE / "obj" / SOURCE / (name + ".obj") for name in ("explode", "implode")]
    expected = exercise(out / "tests/oracle", original)
    actual = exercise(out / "tests/layout", built, out / "layout/pkware")
    if actual != expected:
        raise ValueError("Compressed streams, sizes or callback counts differ")
    print(f"{len(actual):,} bytes of streams and metadata are identical")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=OUTPUT)
    check(parser.parse_args().out.resolve())
