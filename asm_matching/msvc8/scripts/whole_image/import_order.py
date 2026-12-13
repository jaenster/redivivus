"""Feed VC8 the SDK's import library members in the observed resolution order."""

import itertools
import re
import struct
from pathlib import Path

import build
import compare


def directdraw_member(member):
    """Restore the two XP name hints in a private SDK import library.

    The NT 5.x export list includes CheckFullscreen ahead of both names.
    On Vista and later both zero-based indexes decreased by one. Keep
    IMPORT_OBJECT_NAME_UNDECORATE and the original stdcall names.
    https://winexports.info/dlls/ddraw_dll/
    """
    # An archive header is 60 bytes. Descriptor and null-thunk objects
    # have full COFF headers. Only the short import records have hints.
    if member[60:64] != b"\0\0\xff\xff":
        return member
    key = member[80:].split(b"\0", 1)[0]
    target = {b"_DirectDrawCreate@12": 8, b"_DirectDrawEnumerateA@8": 11}[key]
    hint, kind = struct.unpack_from("<HH", member, 76)
    if kind != 12 or hint not in (target - 1, target):
        raise ValueError(f"Review DirectDraw import {key}")
    return member[:76] + struct.pack("<H", target) + member[78:]


def subset(path, targets, dest):
    """Re-index a subset of a Microsoft import library.

    Two indexes map the same public symbols to members. The first is big
    endian and in archive order. The second is little endian, alphabetic
    and uses one-based indices into its member table. The DLLs used for
    split runs have only short archive member names.
    """
    data = path.read_bytes()
    if not data.startswith(b"!<arch>\n"):
        raise ValueError(f"Invalid COFF library {path}")
    off = 8
    members = {}
    while off < len(data):
        size = int(data[off + 48 : off + 58])
        end = off + 60 + size + (size & 1)
        if end > len(data) or data[off + 58 : off + 60] != b"\x60\n":
            raise ValueError(f"Bad archive member in {path}")
        members[off] = data[off:end]
        off = end
    first = members[8][60:]
    n = struct.unpack_from(">I", first)[0]
    positions = struct.unpack_from(f">{n}I", first, 4)
    symbols = first[4 + n * 4 :].split(b"\0")[:n]
    want = {x.encode("ascii") for x in targets}
    if want - set(symbols):
        raise ValueError(f"Unavailable import keys in {path}: {want - set(symbols)}")
    take = {
        pos
        for key, pos in zip(symbols, positions, strict=True)
        if key in want
        or key.endswith((b"_NULL_THUNK_DATA", b"_DESCRIPTOR"))
        or key.startswith(b"__IMPORT_DESCRIPTOR_")
    }
    selected = sorted(take)
    if path.stem.lower() == "ddraw":
        for pos in selected:
            members[pos] = directdraw_member(members[pos])
    indices = {pos: i + 1 for i, pos in enumerate(selected)}
    pairs = [(k, i) for k, i in zip(symbols, positions, strict=True) if i in take]
    if any(members[i][:1] == b"/" for i in selected):
        raise ValueError(f"Unexpected long member name in {path}")

    def index(blob):
        header = (
            b"/               0           0     0     0       "
            + str(len(blob)).encode().ljust(10)
            + b"\x60\n"
        )
        return header + blob + b"\n" * (len(blob) & 1)

    def header(start):
        offsets = {}
        for pos in selected:
            offsets[pos] = start
            start += len(members[pos])
        by_name = sorted(pairs)
        old = (
            struct.pack(">I", len(pairs))
            + b"".join(struct.pack(">I", offsets[i]) for _, i in pairs)
            + b"".join(k + b"\0" for k, _ in pairs)
        )
        new = (
            struct.pack("<I", len(selected))
            + b"".join(struct.pack("<I", v) for v in offsets.values())
            + struct.pack("<I", len(pairs))
            + b"".join(struct.pack("<H", indices[i]) for _, i in by_name)
            + b"".join(k + b"\0" for k, _ in by_name)
        )
        return b"!<arch>\n" + index(old) + index(new)

    dest.write_bytes(header(len(header(0))) + b"".join(members[i] for i in selected))


def place(link, original, probe):
    """Read all four import jump runs, including the 21 at the end of .text.

    If a DLL is visited multiple times, expose only the members required
    for each earlier visit. LINK emits the name records in extraction order
    and performs its own sort for the address and lookup tables.
    """
    labels = {int(va, 16): n for n, va in re.findall(r"^ 0002:\w+ +(__imp__\S+) +(\w+) +", link.map, re.M)}
    aliases = dict(x.split(":", 1)[1].split("=", 1) for x in link.args if x.startswith("/alternatename:"))
    keys = {name: aliases.get(labels[va], labels[va]) for va, name in compare.imports(probe).items()}
    imports = compare.imports(original)
    sequence = []
    for start in (0x406728, 0x6B00B4, 0x6B1344, 0x6C9B6A):
        rva = start - 0x400000
        while original.get_data(rva, 2) == b"\xff\x25":
            sequence.append(imports[original.get_dword_at_rva(rva + 2)])
            rva += 6
    if len(sequence) != len(imports) or set(sequence) != set(keys):
        raise ValueError("Expected a jump for every imported function")
    libs = {
        Path(x).stem.lower(): Path(x) if Path(x).is_absolute() else build.find_lib(x)
        for x in link.args
        if x.endswith(".lib")
    }
    folder = link.out / "imports"
    folder.mkdir(exist_ok=True)
    groups = [
        (name.decode().split(".")[0], list(group))
        for name, group in itertools.groupby(sequence, lambda w: w[0])
    ]
    paths = []
    for j, (lib, rows) in enumerate(groups):
        path = libs[lib]
        if lib == "ddraw" or any(k == lib for k, _ in groups[j + 1 :]):
            path = folder / f"{j:02d}{lib}.lib"
            subset(libs[lib], [keys[x] for x in rows], path)
        paths.append(str(path))
    at = link.args.index("kernel32.lib")
    link.args[at:at] = paths
    link.args = [x for x in link.args if not x.startswith("/INCLUDE:__imp__")]
    at = next(i for i, x in enumerate(link.args) if x.startswith("/DEF:"))
    link.args[at:at] = ["/INCLUDE:" + keys[k] for k in sequence]
