"""Native Windows VC8 x86 link experiment. All products stay under build-exe."""

import argparse
import csv
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
from pathlib import Path

import coff
from compare import (
    OUTPUT,
    ROOT,
    compare,
    evidence,
    exports,
    imports,
    read_pe,
    reference,
    resources,
)

REPO = ROOT.parents[1]
CACHE = ROOT / "build"
EXTRA = OUTPUT / "globals"
NATIVE = OUTPUT / "native"
ORDERED = OUTPUT / "ordered"
KB971090 = {
    "libcmt.lib": "cbc9a9f5f706aa63deda800a01386dd0b46c121f60bb7ea28bd74e5d9399c581",
    "libcpmt.lib": "fe8597decade589a232c45aed8c52d939d9a26f64069cfccb3a77caf9abe4138",
}
SYSTEM_LIBS = """kernel32 advapi32 imm32 wintrust crypt32 winmm ws2_32 version
                 dsound ddraw dxguid comctl32 comdlg32 dbghelp"""
SECONDARY_LIBS = "psapi user32 gdi32 shell32 ole32 oleaut32 uuid"


def run(args, log, cwd=OUTPUT, stdin=None):
    proc = subprocess.run(args, cwd=cwd, input=stdin, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log.write_bytes(proc.stdout)
    if proc.returncode:
        raise SystemExit(
            f"{args[0]} failed ({proc.returncode}), see {log}\n" + proc.stdout.decode("latin1")[-1200:]
        )
    return proc.stdout.decode("latin1")


def response(path, args):
    lines = [f'"{arg}"' if " " in str(arg) else str(arg) for arg in args]
    path.write_text("\n".join(lines) + "\n", encoding="ascii")
    return "@" + str(path)


def find_lib(name):
    for directory in os.environ["LIB"].split(";"):
        path = Path(directory) / name
        if path.is_file():
            return path.resolve()
    raise SystemExit(f"Missing {name} in LIB. Append the x86 DirectX or Windows SDK directory.")


def compile_objects(oracle, vc, force=False):
    os.environ["ORACLE_TRANSLATED"] = str(ROOT / "translated")
    rebuild = ["--force"] if force else []
    run([oracle, "ref", "--root", ROOT, *rebuild], OUTPUT / "reference.log", cwd=REPO)
    # A second --force would regenerate the PCH underneath the first pass.
    # Share one compiler invocation and keep the two object lists separate.
    cmd = [oracle, "build", "--root", ROOT, "-j", "1", "--with-data", "--extra", EXTRA, *rebuild]
    print("Building game objects and global definitions with one worker", flush=True)
    run(cmd, OUTPUT / "build.log", cwd=REPO)
    objects = {}
    for folder in (CACHE, EXTRA):
        with (folder / "compile_status.tsv").open(encoding="utf-8-sig", newline="") as f:
            for row in csv.DictReader(f, delimiter="\t"):
                unit = row["tu"].removesuffix(".cpp")
                obj = folder / "obj" / (unit + ".obj")
                flags = obj.with_suffix(".flags")
                if flags.exists() and "/GL" in flags.read_text().split():
                    # Use the actual compiler IL, never a function cut out of an oracle image.
                    obj = obj.with_suffix(".il.obj")
                if row["status"] != "ok" or not obj.is_file() or unit in objects:
                    raise ValueError(f"Missing, failed or duplicate build unit {unit}")
                objects[unit] = obj
    order = run(
        [oracle, "modules", "order", "--repo", REPO],
        OUTPUT / "modules.tsv",
        stdin=("\n".join(objects) + "\n").encode("utf-8"),
    )
    units = [line.split("\t")[1] for line in order.splitlines()]
    if len(units) != len(objects) or set(units) != objects.keys():
        raise ValueError("Incomplete module ordering")
    support = []
    for stem in ("d2_crt_impl", "d2_static_init", "d2_crt_support"):
        obj = OUTPUT / (stem + ".obj")
        run(
            [
                vc / "cl.exe",
                "@" + str(CACHE / "cl.rsp"),
                "/Yuoracle_pch.h",
                "/Fo" + str(obj),
                REPO / "Redivivus" / (stem + ".cpp"),
            ],
            obj.with_suffix(".log"),
        )
        support.append(obj)
    print(
        f"{len(objects)} units, {sum(p.name.endswith('.il.obj') for p in objects.values())} IL, "
        f"{len(support)} support"
    )
    return [(name, objects[name]) for name in units], support + [CACHE / "pch/oracle_pch.obj"]


def imports_for_vc8(vc):
    # VC8 lib.exe predates EXPORTAS. Map the decorated references in the
    # checked-in definitions to the spelling actually used by each DLL.
    libs, aliases = [], []
    ijl = {"ijlInit": 2, "ijlFree": 3, "ijlWrite": 5}
    for stem in ("binkw32", "smackw32", "ijl11"):
        lines = (REPO / f"3rdparty/implibs/{stem}.def").read_text().splitlines()
        definitions = lines[:2]
        for line in lines[2:]:
            if "==" not in line:
                continue
            left, right = map(str.strip, line.split("=="))
            if left.startswith("_") or not re.fullmatch(r"\w+@\d+", left):
                continue
            if stem == "ijl11" and right not in ijl:
                continue
            ordinal = f" @{ijl[right]} NONAME" if stem == "ijl11" else ""
            definitions.append(f"    {right}{ordinal}")
            aliases.append(f"/alternatename:__imp__{left}=__imp__{right}")
        path = OUTPUT / (stem + ".def")
        path.write_text("\n".join(definitions) + "\n", encoding="ascii")
        lib = path.with_suffix(".lib")
        run(
            [vc / "lib.exe", "/nologo", "/machine:x86", "/def:" + str(path), "/out:" + str(lib)],
            path.with_suffix(".log"),
        )
        libs.append(lib)
    return libs + aliases


def interface(pe):
    symbols = {int(row["start"], 16): row["symbol"] for row in evidence("funcmap")}
    lines = ["NAME Game.exe", "EXPORTS"]
    for (name, ordinal), rva in exports(pe).items():
        key = name.decode("ascii")
        if key == "?rInitialWindowRect@@3UtagRECT@@A":
            lines.append(f"    {key} @{ordinal} DATA")
        else:
            lines.append(f"    {key}={symbols[0x400000 + rva]} @{ordinal}")
    (OUTPUT / "Game.def").write_text("\n".join(lines) + "\n", encoding="ascii")

    def record(kind, name, lang, body):
        flags = 0 if not kind else 0x1010 if kind in (3, 14) else 0x30
        header = struct.pack("<IIHHHHIHHII", len(body), 32, 65535, kind, 65535, name, 0, flags, lang, 0, 0)
        return header + body + bytes(-len(body) % 4)

    with (OUTPUT / "Game.res").open("wb") as stream:
        stream.write(record(0, 0, 0, b""))
        for (kind, name, lang), data in resources(pe):
            if kind not in (3, 14, 16, 24):
                raise ValueError(f"Unexpected resource type {kind}")
            stream.write(record(kind, name, lang, data))


def link(vc, directory, objects, support, third_party, options=()):
    directory.mkdir(exist_ok=True)
    args = [
        "/NOLOGO",
        "/SUBSYSTEM:WINDOWS",
        "/MACHINE:X86",
        "/INCREMENTAL:NO",
        "/DEBUG",
        "/RELEASE",
        "/OPT:NOREF",
        "/OPT:NOICF",
        "/SAFESEH:NO",
        "/LTCG",
        "/FIXED:NO",
        "/OUT:Game.exe",
        "/MAP:Game.map",
        "/PDB:Game.pdb",
        "/PDBALTPATH:Game.pdb",
        "/DEF:" + str(OUTPUT / "Game.def"),
        *options,
        *objects,
        *support,
        OUTPUT / "Game.res",
        *(x + ".lib" for x in SYSTEM_LIBS.split()),
        *third_party,
        *(x + ".lib" for x in SECONDARY_LIBS.split()),
    ]
    log = run([vc / "link.exe", response(directory / "link.rsp", args)], directory / "link.log", directory)
    if "warning LNK4206" in log:
        raise ValueError(
            f"Missing PCH type information. Review {directory / 'link.log'} and rebuild with --force"
        )
    if "warning LNK" in log:
        print(f"Link warnings in {directory / 'link.log'}")
    stats = compare(directory)
    if (
        stats["exports_in_common"] != stats["original_exports"]
        or stats["linked_exports"] != stats["original_exports"]
        or not stats["same_resource_payloads"]
        or stats["linked_certificate_bytes"]
    ):
        raise ValueError(f"Check export, resource or certificate metadata in {directory}")
    return stats


def targets_for_order(link_map):
    # Anonymous namespace hashes depend on the compiler's source path.
    ctor = re.search(r"\?\?0EnumModuleData@\?A0x\w+@crashy@\S+", link_map)[0]
    targets = {}
    for entry in evidence("funcmap"):
        va = int(entry["start"], 16)
        if va >= 0x6C9BF0:  # .text$x and later subsections have their own ordering
            continue
        name = entry["symbol"]
        targets[va] = entry["tu"], ctor if name.startswith("??0EnumModuleData@") else name
    # Additional small functions in the byte-aligned D2Hell run have source
    # sidecar entries but no separate audited function boundary.
    tu = "Source/D2Hell/D2HellRoot"
    names = {
        key.split("@")[0].lstrip("?"): key
        for key in re.findall(r"^ 0001:\w+\s+(\?\w+@D2Hell@@\S+)\s", link_map, re.M)
    }
    for item in json.loads((REPO / f"{tu}.cpp.map").read_text())["functions"]:
        va = int(item["address"], 16)
        if va not in targets and 0x517015 <= va < 0x517E40:
            targets[va] = tu, names[item["name"]]
    return targets


def thunk_groups(original, link_map):
    # Identify the DLL and name/ordinal of each import jump. Ask LINK to
    # emit its own jumps in that order. No code bytes go into the order file.
    image = read_pe((NATIVE / "Game.exe").read_bytes())
    labels = {
        int(va, 16): name
        for name, va in re.findall(r"^ 0001:\w+\s+(\S+)\s+(\w+) f\s+.+\.dll\s*$", link_map, re.I | re.M)
    }
    native_imports = imports(image)

    def target(pe, va):
        jump = pe.get_data(va - 0x400000, 6)
        return int.from_bytes(jump[2:], "little") if jump.startswith(b"\xff\x25") else None

    linker_names = {native_imports[target(image, va)]: key for va, key in labels.items()}
    original_imports = imports(original)
    groups = {}
    for start in (0x406728, 0x6B00B4, 0x6B1344):
        group = []
        current = start
        while (slot := target(original, current)) in original_imports:
            group.append(linker_names[original_imports[slot]])
            current += 6
        groups[start] = group
    return groups


def ordered_inputs(vc, pe, objects, crt, extended):
    link_map = (NATIVE / "Game.map").read_text("latin1")
    targets = targets_for_order(link_map)
    paths, aliases = coff.game_objects(objects, targets, OUTPUT / "objects", compact=extended)
    crt_dir = OUTPUT / "crt"
    members, runtime = coff.runtime_objects(crt, link_map, evidence("libmap"), crt_dir, extended)
    library = crt_dir / "libcmt.lib"
    if crt.with_suffix(".pdb").exists():
        shutil.copyfile(crt.with_suffix(".pdb"), crt_dir / "libcmt.pdb")
    run(
        [vc / "lib.exe", response(crt_dir / "archive.rsp", ["/nologo", "/out:" + str(library), *members])],
        crt_dir / "archive.log",
    )
    private = set(
        re.findall(r"^ 0001:\w+\s+(\S+)\s+\w+ f\s+CIL library:", link_map.split(" Static symbols")[-1], re.M)
    )
    order = {va: [aliases.get(va, name)] for va, (_, name) in targets.items() if name not in private}
    unplaced = len(targets) - len(order)
    order[0x681A48] = runtime
    order.update(thunk_groups(pe, link_map))
    keys = (name.removeprefix("_") for va in sorted(order) for name in order[va])
    path = OUTPUT / "Game.order"
    path.write_text("\n".join(dict.fromkeys(keys)) + "\n", encoding="latin1")
    print(
        f"{len(aliases)} private order keys, {len(members)} CRT members, "
        f"{unplaced} private IL functions left to LINK"
    )
    # The original retains CharNextA. No source reference is synthesized for it.
    return paths + [library], ["/ORDER:@" + str(path), "/INCLUDE:__imp__CharNextA@4"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--oracle", type=Path, default=os.getenv("VC8_ORACLE", ROOT / "zig/zig-out/bin/oracle-zig.exe")
    )
    parser.add_argument(
        "--force",
        action="store_true",
        help="Rebuild reference ranges and recompile all objects with a single worker",
    )
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--native-only", action="store_true", help="Skip the experimental ordered link")
    mode.add_argument("--ordered-only", action="store_true", help="Stop before the layout probes")
    parser.add_argument(
        "--crt-dir", type=Path, help="Use a verified local KB971090 x86 library pair for LINK"
    )
    parser.add_argument(
        "--pkware",
        type=Path,
        metavar="IMPLODE.LIB",
        help="Also link the matching local Win32 archive under with-archive/",
    )
    parser.add_argument(
        "--data-patch",
        type=Path,
        metavar="LODPatch_114c.exe",
        help="Also link with a verified older resource under with-data/",
    )
    args = parser.parse_args()
    if (args.pkware or args.data_patch) and (args.native_only or args.ordered_only):
        parser.error("The optional inputs require the complete layout build")
    if args.pkware and not args.pkware.is_file():
        parser.error(f"Missing PKWARE library {args.pkware}")
    if (
        os.name != "nt"
        or not args.oracle.is_file()
        or not all(os.getenv(key) for key in ("VC8_NATIVE_CL", "VC8_NATIVE_ROOT", "INCLUDE", "LIB"))
    ):
        parser.error("Use the native VC8 environment and supply the oracle-zig.exe path")
    _, pe = reference()
    OUTPUT.mkdir(parents=True, exist_ok=True)
    vc = Path(os.environ["VC8_NATIVE_CL"]).parent
    local_crt = OUTPUT / "kb971090"
    if not args.crt_dir and all((local_crt / name).is_file() for name in KB971090):
        args.crt_dir = local_crt
    if (args.pkware or args.data_patch) and not args.crt_dir:
        parser.error("The optional inputs require the KB971090 x86 libraries. Use --crt-dir")
    if args.data_patch:
        import release_data

        prior_release = release_data.read_release(args.data_patch, args.oracle, OUTPUT)
        prior_data = release_data.read_only_data(prior_release)
    if args.crt_dir:
        for name, digest in KB971090.items():
            lib = args.crt_dir / name
            if not lib.is_file() or hashlib.sha256(lib.read_bytes()).hexdigest() != digest:
                parser.error(f"Expected the KB971090 x86 version of {lib}")
    crt = (args.crt_dir.resolve() / "libcmt.lib") if args.crt_dir else find_lib("libcmt.lib")
    for name in ("dsound.lib", "ddraw.lib", "dxguid.lib"):
        find_lib(name)
    hashes = {
        path.name: hashlib.sha256(path.read_bytes()).hexdigest()
        for path in (crt, crt.with_name("libcpmt.lib"), vc / "cl.exe", vc / "link.exe", args.oracle)
    }
    (OUTPUT / "tools.json").write_text(json.dumps(hashes, indent=2) + "\n", encoding="utf-8")
    objects, support = compile_objects(args.oracle.resolve(), vc, args.force)
    # Leave the compiler cache and the installed libraries alone.
    if args.crt_dir:
        os.environ["LIB"] = str(crt.parent) + ";" + os.environ["LIB"]
    extended = all(hashes[name] == digest for name, digest in KB971090.items())
    if args.data_patch:
        import release_interface

        release_interface.compile_interface(prior_release, REPO, vc, OUTPUT)
    else:
        interface(pe)
        (OUTPUT / "interface.json").unlink(missing_ok=True)
    third_party = imports_for_vc8(vc)
    link(vc, NATIVE, [path for _, path in objects], support, third_party)
    if not args.native_only:
        paths, options = ordered_inputs(vc, pe, objects, crt, extended)
        result = link(vc, ORDERED, paths, support, third_party, options)
        if (
            result["imports_in_common"] != result["original_imports"]
            or result["linked_imports"] != result["original_imports"]
        ):
            raise ValueError("Unexpected ordered import set")
        if not args.ordered_only and extended:
            import layout
            import package_resources

            layout.main()
            package_resources.main()
            if args.pkware:
                import dcl_archive

                dcl_archive.link_archive(args.pkware.resolve(), OUTPUT)
            if args.data_patch:
                with_data = OUTPUT / "with-data"
                layout.from_startup(with_data, prior_data)
                package_resources.main(with_data)
                if args.pkware:
                    dcl_archive.link_archive(args.pkware.resolve(), with_data)
        elif not args.ordered_only:
            print(
                "Stopped at ordered/. Supply the KB971090 x86 libraries with --crt-dir for layout/ and packaged/."
            )


if __name__ == "__main__":
    main()
