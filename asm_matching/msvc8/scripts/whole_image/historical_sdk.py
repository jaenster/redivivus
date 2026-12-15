"""Verified historical import libraries, Windows GUIDs and public import names."""

import hashlib
import os
import re
import struct
from pathlib import Path

import build
import coff
import import_order

DIGESTS = {
    "ijl11.lib": "ba187eb00a12d0d90593cbcd994686a618ab7839f1599f7ab7d16ddc9c3d16b6",
    "binkw32.lib": "f6d5cc98686c461ac37ee197b5ab337e7d39a0af46b4d8349411e35d5c2ceb81",
    "smackw32.lib": "719c0a1a0fe2e3987c0c2efce16252fb4bcb7fbc7ad1bfc75520d1afa7772311",
    "ddraw.lib": "171fc10b66fa936a5a4cbccd3310085b543d1581401d3b7a1785f3e0374f4f01",
    "dsound.lib": "336756940ac86cb2819f41196cd144b14ea68929617dcb4a558fa760790daba0",
    "dxguid.lib": "98e23d29daeba370db94213b5d609dfb1a8e1a13839a2a9ec23b9e7da0b4d0c6",
    "zlib-1.2.8.tar.gz": "36658cb768a54c1d4dec43c3116c27ed893e88b02ecfcb44f2166f9c0b7f2a0d",
}


def verify_inputs(folder):
    for name, expected in DIGESTS.items():
        path = folder / name
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            raise ValueError(f"Missing or unexpected historical input {path}")


def import_hints(path, prefix, args):
    """Old long-format libraries carry a 16-bit name hint per .idata$6.

    Use the project's actual sorted names. Preserve every byte of the
    input library on disk. Only a private linker copy sees these hints.
    """
    data = bytearray(path.read_bytes())
    definition = (build.REPO / "3rdparty/implibs" / (path.stem + ".def")).read_text("ascii")
    marks = sorted(set(n.encode("ascii") for n in re.findall(r"==\s*(\S+)", definition)))
    wanted = {
        k.split("__imp__", 1)[1].encode("ascii") for k in args if k.startswith("/INCLUDE:__imp___" + prefix)
    }
    if len(wanted) != {"Bink": 9, "Smack": 6}[prefix] or not data.startswith(b"!<arch>\n"):
        raise ValueError(f"Unexpected {prefix} library")
    pos = 8
    changes = 0
    found = set()
    while pos < len(data):
        size = int(data[pos + 48 : pos + 58])
        start = pos + 60
        if start + size > len(data) or data[pos + 58 : start] != b"\x60\n":
            raise ValueError("Invalid import member")
        if data[start : start + 2] == b"L\x01":
            count = struct.unpack_from("<H", data, start + 2)[0]
            off = start + 20 + struct.unpack_from("<H", data, start + 16)[0]
            for h in range(off, off + 40 * count, 40):
                if data[h : h + 8] != b".idata$6":
                    continue
                length, raw = struct.unpack_from("<II", data, h + 16)
                if length < 3 or raw + length > size:
                    raise ValueError("Bad import name table")
                at = start + raw
                name = bytes(data[at + 2 : at + length]).rstrip(b"\0")
                if name in wanted:
                    hint = marks.index(name)
                    if hint != struct.unpack_from("<H", data, at)[0]:
                        changes += 1
                    struct.pack_into("<H", data, at, hint)
                    found.add(name)
        pos = start + size + (size & 1)
    if found != wanted or pos != len(data) or changes != {"Bink": 7, "Smack": 0}[prefix]:
        raise ValueError(f"Unexpected import name differences in {path}")
    return data


def vendor_libraries(args, inputs, dest):
    """Use the symbols of three real SDK libraries in place of local DEF aliases."""
    folder = dest / "vendor"
    folder.mkdir(exist_ok=True)
    (index,) = [i for i, k in enumerate(args) if k.startswith("/ORDER:@")]
    order = Path(args[index][8:]).read_text(encoding="latin1").splitlines()
    ijl = {"ijlFree": "ijlFree@4", "ijlWrite": "ijlWrite@8", "ijlInit": "ijlInit@4"}
    if sum(n in ijl for n in order) != 3:
        raise ValueError("Unexpected IJL names")
    order = [ijl.get(k, k) for k in order]
    args[:] = [
        str(inputs / "ijl11.lib")
        if k.lower().endswith("ijl11.lib")
        else "/INCLUDE:__imp__" + ijl[k.split("__imp__", 1)[1]]
        if k.startswith("/INCLUDE:__imp__ijl")
        else k
        for k in args
        if not k.startswith("/alternatename:__imp__ijl")
    ]
    for name, prefix in (("binkw32.lib", "Bink"), ("smackw32.lib", "Smack")):
        target = folder / name
        target.write_bytes(import_hints(inputs / name, prefix, args))
        args[:] = [
            str(target)
            if k.lower().endswith(name)
            else k.replace("__imp___" + prefix, "__imp__" + prefix)
            if k.startswith("/INCLUDE:")
            else k
            for k in args
            if not k.startswith("/alternatename:__imp__" + prefix)
        ]
        order = [k[1:] if k.startswith("_" + prefix) else k for k in order]
    path = dest / "Game.order"
    path.write_text("".join(k + "\n" for k in order), encoding="latin1")
    (i,) = [i for i, k in enumerate(args) if k.startswith("/ORDER:@")]
    args[i] = "/ORDER:@" + str(path)


def guid_inventory(paths):
    result = {}
    for path in paths:
        obj = coff.Object(path.read_bytes())
        for i, value, s, _, storage, aux in obj.symbols():
            if s <= 0 or storage != 2 or aux:
                continue
            h = obj.headers[s - 1]
            flags = obj.uint(h + 36)
            if flags & 0x800:
                continue
            name = obj.name(i)
            if value or name in result or obj.uint(h + 16) < 16:
                raise ValueError(f"Unexpected GUID label {name}")
            start = obj.uint(h + 20)
            result[name] = (flags, bytes(obj.data[start : start + 16]))
    return result


def place_guids(obj, expected, *, direct):
    keep = set()
    for i, value, section, _, storage, aux in obj.symbols():
        if section <= 0 or storage != 2 or aux:
            continue
        name = obj.name(i)
        if direct and name not in expected:
            continue
        h = obj.headers[section - 1]
        start = obj.uint(h + 20)
        flags, guid = expected.pop(name)
        if (
            obj.uint(h + 16) != 16
            or value
            or obj.uint(h + 32)
            or obj.uint(h + 36) != 0x40301040
            or bytes(obj.data[start : start + 16]) != guid
        ):
            raise ValueError(f"Different GUID data for {name}")
        obj.data[h : h + 8] = b".rdata$a"
        obj.put(h + 36, 0x40401040 if direct else flags)
        keep.add(section)
    if expected:
        raise ValueError(f"Missing SDK GUIDs {list(expected)}")
    if direct:
        for s, h in enumerate(obj.headers, 1):
            if s in keep:
                continue
            if obj.data[h : h + 6] == b".rdata":
                obj.discard(s)
            elif obj.data[h : h + 8] in (b".drectve", b".debug$S", b".debug$T"):
                obj.data[h : h + 8] = b".skipdbg"
                obj.put(h + 36, 0x40000840)
            else:
                raise ValueError("Unexpected contribution in dxguid.obj")


def sdk_libraries(args, inputs, dest):
    folder = dest / "sdk"
    folder.mkdir(exist_ok=True)
    for name in ("ddraw.lib", "dsound.lib", "dxguid.lib"):
        for i, arg in enumerate(args):
            if not arg.lower().endswith(name):
                continue
            earlier = Path(arg)
            if earlier.name.lower() == name:
                args[i] = str(inputs / name)
            else:
                if earlier.name.lower() not in ("09ddraw.lib", "21ddraw.lib"):
                    raise ValueError(f"Unexpected import subgroup {earlier}")
                keys = [
                    x[20:].split(b"\0")[0].decode("ascii")
                    for _, x in coff.archive(earlier)
                    if x[:4] == b"\0\0\xff\xff"
                ]
                if len(keys) != 1:
                    raise ValueError(f"Unexpected DirectDraw import keys {keys}")
                import_order.subset(inputs / name, keys, folder / earlier.name)
                args[i] = str(folder / earlier.name)
    (idx,) = [i for i, arg in enumerate(args) if Path(arg).name == "dxguid.obj"]
    expected = guid_inventory([Path(args[idx])])
    if len(expected) != 70:
        raise ValueError("Unexpected DirectX GUID inventory")
    (raw,) = [data for key, data in coff.archive(inputs / "dxguid.lib") if Path(key).name == "dxguid.obj"]
    dx = coff.Object(raw)
    place_guids(dx, expected, direct=True)
    dx.write(folder / "dxguid.obj")
    args[idx] = str(folder / "dxguid.obj")

    # INITGUID asks the VC8 Platform SDK headers to emit their constants.
    src = folder / "windows.cpp"
    src.write_text("#include <initguid.h>\n#include <windows.h>\n", encoding="ascii")
    out = folder / "windows.obj"
    build.run(
        [
            os.environ["VC8_NATIVE_CL"],
            "/nologo",
            "/c",
            "/MT",
            "/O2",
            "/GS",
            "/Gy",
            "/DWIN32",
            "/DNDEBUG",
            "/D_WINDOWS",
            "/Fo" + str(out),
            src,
        ],
        src.with_suffix(".log"),
        cwd=folder,
    )
    obj = coff.Object(out.read_bytes())
    previous = []
    for name in ("cguid_i.obj", "shguids.obj"):
        (index,) = [i for i, k in enumerate(args) if Path(k).name == name]
        previous.append(Path(args.pop(index)))
    expected = guid_inventory(previous)
    if len(expected) != 14:
        raise ValueError("Unexpected Platform SDK GUID inventory")
    place_guids(obj, expected, direct=False)
    obj.write(folder / "platform.obj")
    args.insert(index, str(folder / "platform.obj"))
