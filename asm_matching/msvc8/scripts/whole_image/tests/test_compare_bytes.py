"""Test the recovered x86 comparison and its portable C++ counterpart.

Run with the same native x86 VC8 environment as build.py. The test
compares the linked routine to the layout image before calling it.
"""

import argparse
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from build import CACHE, OUTPUT, response, run
from compare import function_map, read_pe, reference


HERE = Path(__file__).resolve().parent


def machine_code(path):
    image = read_pe(path.read_bytes())
    functions = function_map(path.with_suffix(".map").read_text("latin1"))
    (va,) = [
        address
        for name in functions
        if name.startswith("?D2MemCompareBytes@D2Hell@")
        for address in functions[name]
    ]
    return image.get_data(va - image.OPTIONAL_HEADER.ImageBase, 133)


def check(out, portable=False):
    layout = out / "layout"
    variant = "portable" if portable else "x86"
    directory = out / "tests/compare_bytes" / variant
    directory.mkdir(parents=True, exist_ok=True)
    cc = Path(os.environ["VC8_NATIVE_CL"])
    test = directory / "compare_bytes.obj"
    exe = directory / "compare_bytes.exe"
    run(
        [cc, "@" + str(CACHE / "cl.rsp"), "/Y-", "/Fo" + str(test), HERE / "compare_bytes.cpp"],
        directory / "compile.log",
        cwd=directory,
    )
    # Keep the test driver and the routine in separate translation units
    # so the calls cannot be inlined. LINK resolves the entire list of
    # externals in D2HellRoot even when the other functions are discarded.
    text = (CACHE / "src/Source/D2Hell/D2HellRoot.cpp").read_text("latin1")
    start = text.index("BOOL __fastcall D2MemCompareBytes(")
    routine = text[start : text.index("\n}", start) + 2]
    x86 = "#if defined(_MSC_VER) && defined(_M_IX86)"
    if routine.count(x86) != 1:
        raise ValueError("Expected one x86 block in D2MemCompareBytes")
    if portable:
        routine = routine.replace(x86, "#if 0")
    source = directory / "comparison.cpp"
    source.write_text("namespace D2Hell {\n" + routine + "\n}\n", encoding="latin1")
    obj = source.with_suffix(".obj")
    flags = (CACHE / "obj/Source/D2Hell/D2HellRoot.flags").read_text("ascii").split()
    run(
        [cc, "@" + str(CACHE / "cl.rsp"), *flags, "/Fo" + str(obj), source],
        directory / "comparison.log",
        cwd=directory,
    )
    args = [
        "/NOLOGO",
        "/MACHINE:X86",
        "/SUBSYSTEM:CONSOLE",
        "/INCREMENTAL:NO",
        "/OPT:REF",
        "/MAP:" + str(exe.with_suffix(".map")),
        "/OUT:" + str(exe),
        test,
        obj,
        "libcmt.lib",
        "kernel32.lib",
    ]
    run(
        [cc.with_name("link.exe"), response(directory / "link.rsp", args)],
        directory / "link.log",
        cwd=directory,
    )
    control = reference()[1].get_data(0x117A36, 133)
    if len(control) != 133 or machine_code(layout / "Game.exe") != control:
        raise ValueError("The layout routine differs from the original")
    actual = machine_code(exe)
    if portable and actual == control:
        raise ValueError("Portable control unexpectedly used the x86 routine")
    if not portable and actual != control:
        raise ValueError("The test routine differs from the layout")
    result = subprocess.run(
        [exe], cwd=directory, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30
    )
    msg = result.stdout.decode("latin1").strip()
    if result.returncode or msg != "2134464 comparisons passed":
        raise ValueError(f"{directory.name}: {result.returncode}: {msg}")
    print(variant, msg)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=OUTPUT)
    out = parser.parse_args().out.resolve()
    check(out)
    check(out, portable=True)
