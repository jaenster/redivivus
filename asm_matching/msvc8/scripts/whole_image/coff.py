"""Expose order keys on private *copies* of VC8 x86 objects.

No byte from the target executable is an input here. Keep the oracle's inputs
intact and check every changed object against its original code sections.
"""

import bisect
import re
import struct
from collections import defaultdict
from pathlib import Path

# Experimental alignments at the first page after crashy, the next page
# boundary in Fog, the D2Hell/BNClient transition and the first Direct3D
# COMDAT after the run of 285 import jumps.
ALIGN = {0x4053F0: 4096, 0x408000: 4096, 0x517C30: 512, 0x517E40: 64, 0x6B1A00: 512}
COMDAT = 0x1000

# Member boundaries omitted by libmap. Inferred from relocation-independent
# runs of the KB971090 objects and the spans between neighboring members.
# Equal-sized / indistinguishable routines use the order of the native link.
# delete.obj is an extra five-byte thunk in the available link.
EXTRA_MEMBERS = {
    "atox": 0x681E95,
    "delete": 0x681EEB,
    "fputc": 0x682058,
    "memcpy": 0x6829C0,
    "floor_pentium4": 0x683080,
    "memmove": 0x683840,
    "sqrt": 0x6879C0,
    "log": 0x687A80,
    "log10": 0x687E60,
    "sin": 0x688550,
    "cos": 0x688680,
    "initsect": 0x68977B,
    "rand_s": 0x68A05F,
    "strtoq": 0x68A423,
    "p4_memset": 0x68A740,
    "p4_memcpy": 0x68C939,
    "outputp": 0x68CAA3,
    "floor": 0x68EA71,
    "write": 0x6927AE,
    "inputs": 0x6945F9,
    "log_pentium4": 0x6988E0,
    "log10_pentium4": 0x699A70,
    "vprintf": 0x699D00,
    "sin_pentium4": 0x699E30,
    "cos_pentium4": 0x69A000,
    "dbghook": 0x69A28D,
    "crtmbox": 0x69A295,
    "atodbl": 0x69C1B3,
    "outputformat": 0x69C3DF,
    "matherr": 0x69C68C,
    "validate": 0x69D600,
    "ctype": 0x69D81F,
    "initcoll": 0x69E86B,
    "strftime": 0x69E86E,
    "lconv": 0x69F8F4,
    "intrncvt": 0x6AB027,
    "ldexp": 0x6AF167,
}


def directive_member(raw):
    """VC8 uses machine-independent, empty .drectve sections for weak aliases."""
    return (
        raw[:4] == b"\0\0\x01\0"
        and raw[20:28] == b".drectve"
        and raw[36:56] == bytes(20)
        and raw[56:60] == struct.pack("<I", 0xA00)
    )


class Object:
    def __init__(self, raw):
        self.data = bytearray(raw)
        machine, count, _, self.table, self.count, opt, _ = struct.unpack_from("<HHIIIHH", raw)
        if machine != 0x14C and not directive_member(raw):
            raise ValueError("Expected an x86 object or a VC8 weak alias")
        if opt or not self.table or self.table + 18 * self.count > len(raw):
            raise ValueError("Expected an ordinary x86 COFF object")
        self.headers = range(20, 20 + count * 40, 40)
        self.text = {
            i: h
            for i, h in enumerate(self.headers, 1)
            if raw[h : h + 8].rstrip(b"\0") == b".text" and self.uint(h + 16)
        }
        self.original = self.code()

    def uint(self, at):
        return struct.unpack_from("<I", self.data, at)[0]

    def put(self, at, value):
        struct.pack_into("<I", self.data, at, value)

    def code(self):
        return [
            bytes(self.data[self.uint(h + 20) : self.uint(h + 20) + self.uint(h + 16)])
            for h in self.headers
            if self.uint(h + 36) & 0x20
        ]

    def write(self, path):
        if self.code() != self.original:
            raise ValueError(f"Code changed in {path}")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(self.data)

    def symbols(self):
        i = 0
        while i < self.count:
            at = self.table + i * 18
            value, section, kind, storage, aux = struct.unpack_from("<IhHBB", self.data, at + 8)
            yield at, value, section, kind, storage, aux
            i += 1 + aux

    def name(self, at):
        if self.uint(at):
            return self.data[at : at + 8].rstrip(b"\0").decode("latin1")
        start = self.table + 18 * self.count + self.uint(at + 4)
        return self.data[start : self.data.index(0, start)].decode("latin1")

    def references(self, *, skip_removed=False):
        """COFF symbol indices used by non-debug relocations."""
        used = set()
        for h in self.headers:
            if self.data[h : h + 6] == b".debug" or (skip_removed and self.uint(h + 36) & 0x800):
                continue
            rel, _, count = struct.unpack_from("<IIH", self.data, h + 24)
            if count == 65535:
                raise ValueError("Relocation overflow")
            used.update(self.uint(rel + i * 10 + 4) for i in range(count))
        return used

    def publish(self, at, key):
        if len(key) > 8 or self.data[at + 16] != 3:
            raise ValueError(f"Invalid private order key {key}")
        struct.pack_into("<8s", self.data, at, key.encode("ascii"))
        self.data[at + 16] = 2  # IMAGE_SYM_CLASS_STATIC -> EXTERNAL, symbol index unchanged

    def external(self, name, section=0, offset=0, kind=0):
        """Append a symbol without changing any existing index or section."""
        pos = self.table + 18 * self.count
        size = self.uint(pos)
        if pos + size != len(self.data):
            raise ValueError("COFF string table is not the final record")
        label = name.encode("ascii") + b"\0"
        self.put(pos, size + len(label))
        self.data.extend(label)
        self.data[pos:pos] = struct.pack("<IIIhHBB", 0, size, offset, section, kind, 2, 0)
        self.count += 1
        self.put(12, self.count)
        return self.count - 1

    def definition(self, section):
        (at,) = [at for at, _, s, _, _, aux in self.symbols() if s == section and aux]
        return at

    def discard(self, section):
        """Remove a whole contribution, with no edits to its contents."""
        h = self.headers[section - 1]
        self.put(h + 36, self.uint(h + 36) | 0x800)
        flags = self.uint(h + 36)
        key = b".dropdat" if flags & 0x80000000 else b".droprdo"
        self.data[h : h + 8] = b".discard" if flags & 0x20 else key

    def trim_zeros(self, section, size):
        h = self.headers[section - 1]
        start, old = self.uint(h + 20), self.uint(h + 16)
        if not start or not 0 < size <= old or any(self.data[start + size : start + old]):
            raise ValueError("Expected trailing zeros")
        if self.uint(h + 36) & 0x20:
            raise ValueError("Cannot trim executable code")
        for j in range(self.uint(h + 32) & 65535):
            pos, _, kind = struct.unpack_from("<IIH", self.data, self.uint(h + 24) + 10 * j)
            if kind != 6 or pos + 4 > size:
                raise ValueError("Truncated or unexpected data relocation")
        self.put(h + 16, size)
        self.put(self.definition(section) + 18, size)

    def split_asm(self, member, *, group=b".text"):
        """Allow /ORDER on entire, otherwise indivisible runtime assembler sections.

        Give each plain .text section a unique, non-duplicate COMDAT key at
        offset zero. Inserting a COFF symbol shifts later symbol indices. Fix
        the indices in relocations and SafeSEH tables, never their targets.
        """
        prefix = {b".text": "_a", b".rdata": "_d", b".data": "_w"}[group]
        sections = {
            i: h
            for i, h in enumerate(self.headers, 1)
            if self.data[h : h + 8].rstrip(b"\0") == group and self.uint(h + 16)
        }
        insert = {}
        keys = {}
        for at, value, section, _, storage, aux in self.symbols():
            if section not in sections or value or storage != 3 or aux != 1:
                continue
            h = sections[section]
            if self.uint(h + 36) & COMDAT or self.name(at) != group.decode("ascii"):
                continue
            self.put(h + 36, self.uint(h + 36) | COMDAT)
            self.data[at + 18 + 14] = 1  # IMAGE_COMDAT_SELECT_NODUPLICATES
            key = prefix + f"{member:03x}{section:03x}"
            if len(key) != 8:
                raise ValueError("Too many assembler sections")
            insert[(at - self.table) // 18 + 2] = struct.pack(
                "<8sIhHBB", key.encode(), 0, section, 32 if group == b".text" else 0, 2, 0
            )
            keys[section] = key
        if not insert:
            return keys
        indices = sorted(insert)

        def update(at):
            index = self.uint(at)
            if index >= self.count:
                raise ValueError("Invalid symbol index")
            self.put(at, index + bisect.bisect_right(indices, index))

        for at, _, _, kind, storage, aux in self.symbols():
            if not aux:
                continue
            if storage == 105 and aux == 1:  # IMAGE_SYM_CLASS_WEAK_EXTERNAL
                update(at + 18)  # TagIndex of the fallback symbol
            elif storage != 3 or kind != 0 or aux != 1:
                raise ValueError("Unexpected auxiliary symbol in assembler object")

        for h in self.headers:
            name, size, offset, rel, _, nr, nl = struct.unpack_from("<8s8xIIIIHH", self.data, h)
            if nl or nr == 0xFFFF:
                raise ValueError("Unsupported line number or relocation table")
            for i in range(nr):
                update(rel + 10 * i + 4)
            if name.rstrip(b"\0") == b".sxdata":
                for at in range(offset, offset + size, 4):
                    update(at)
        for i in reversed(indices):
            at = self.table + i * 18
            self.data[at:at] = insert[i]
        self.count += len(insert)
        self.put(12, self.count)
        return keys


def game_objects(objects, targets, out, compact=False):
    lookup = {(tu, name): va for va, (tu, name) in targets.items()}
    result, aliases, aligned = [], {}, set()
    for tu, path in objects:
        if path.name.endswith(".il.obj"):
            result.append(path)
            continue
        obj = Object(path.read_bytes())
        changed = False
        for at, value, section, kind, storage, _ in obj.symbols():
            if section not in obj.text or value or kind != 32 or storage not in (2, 3):
                continue
            va = lookup.get((tu, obj.name(at)))
            if va is None:
                continue
            h = obj.text[section]
            flags = obj.uint(h + 36)
            if not flags & COMDAT:
                continue
            # The rebuilt PKWARE pair has 4498 code bytes. Keep the entry
            # aligned, word-align the first two odd-sized routine boundaries
            # and pack the rest to reach the import jump run at 006b1344.
            # The optional archive build uses its own member boundaries.
            if compact and 0x6B01B0 < va < 0x6B1344:
                alignment = 2 if va in (0x6B0330, 0x6B05E0) else 1
                obj.put(h + 36, (flags & ~0xF00000) | (alignment.bit_length() << 20))
                changed = True
            if va in ALIGN:
                obj.put(h + 36, (flags & ~0xF00000) | (ALIGN[va].bit_length() << 20))
                aligned.add(va)
                changed = True
            if storage == 3:
                if va in aliases:
                    raise ValueError(f"Ambiguous function at {va:08x}")
                aliases[va] = f"_r{va:06x}"
                obj.publish(at, aliases[va])
                changed = True
        if changed:
            path = out / (tu + ".obj")
            obj.write(path)
        result.append(path)
    missing = (ALIGN.keys() & targets.keys()) - aligned
    if missing:
        raise ValueError(f"Unresolved alignment anchors {missing}")
    return result, aliases


def archive(path):
    buf = path.read_bytes()
    if not buf.startswith(b"!<arch>\n"):
        raise ValueError(f"Invalid COFF library {path}")
    pos = 8
    strings = b""
    while pos < len(buf):
        if buf[pos + 58 : pos + 60] != b"\x60\n":
            raise ValueError(f"Invalid member header at {pos:#x} in {path}")
        name = buf[pos : pos + 16].decode("ascii").strip()
        field = buf[pos + 48 : pos + 58].strip()
        if not name or not field.isdigit() or int(field) > len(buf) - pos - 60:
            raise ValueError(f"Invalid member size or name at {pos:#x} in {path}")
        size = int(field)
        data = buf[pos + 60 : pos + 60 + size]
        pos += 60 + size + (size & 1)
        if name == "//":
            strings = data
        elif name != "/":
            if name.startswith("/"):
                if not name[1:].isdigit() or int(name[1:]) >= len(strings):
                    raise ValueError(f"Invalid long name index {name} in {path}")
                off = int(name[1:])
                name = strings[off : strings.index(0, off)].decode("ascii")
            yield Path(name.rstrip("/")).name.lower(), data


def linked_alias(raw, addresses):
    """LINK lists a resolved weak name under the fallback's member in the map."""
    obj = Object(raw)
    for at, _, section, _, storage, aux in obj.symbols():
        if storage != 105 or section or aux != 1 or obj.uint(at + 22) != 3:
            continue
        alias = obj.name(at)
        index = obj.uint(at + 18)
        if index >= obj.count:
            raise ValueError(f"Invalid weak fallback index for {alias}")
        target = obj.name(obj.table + 18 * index)
        if alias in addresses and addresses[alias] == addresses.get(target):
            return True
    return False


def runtime_objects(lib, native_map, libmap, directory, extended=False):
    """Use members actually selected by the native link. Prefer the order in libmap."""
    linked = list(dict.fromkeys(re.findall(r"\blibcmt:(\w+\.obj)", native_map.lower())))
    addresses = dict(
        re.findall(r"^ 0001:\w+\s+(\S+)\s+(\w+)\s+f\s+libcmt:\w+\.obj\s*$", native_map, re.I | re.M)
    )
    aliases = []
    members = defaultdict(list)
    for name, raw in archive(lib):
        if directive_member(raw) and linked_alias(raw, addresses):
            aliases.append(name)
            members[name].append(raw)
        if name in linked and raw[:2] == b"L\x01" and struct.unpack_from("<H", raw, 2)[0]:
            members[name].append(raw)
    known = (row["tu"].split("/")[-1].lower() + ".obj" for row in libmap)
    order = list(dict.fromkeys([name for name in known if name in linked] + linked))
    paths, names = [], []
    by_member = defaultdict(list)
    for number, name in enumerate(order + aliases):
        variants = members[name]
        # Some VC8 archives also hold tiny directive-only members of the same name.
        if len(variants) > 1:
            variants = [raw for raw in variants if b".text\0\0\0" in raw]
        if len(variants) != 1 or not re.fullmatch(r"\w+\.obj", name):
            raise ValueError(f"Cannot select one runtime member for {name}")
        obj = Object(variants[0])
        keys = obj.split_asm(number)
        local = {}
        for at, value, sec, kind, storage, _ in obj.symbols():
            if sec not in obj.text or sec in keys or value:
                continue
            if storage == 2:
                keys[sec] = obj.name(at)
            elif storage == 3 and kind == 32:
                local.setdefault(sec, at)
        for sec in sorted(obj.text):
            if sec not in keys and sec in local:
                keys[sec] = f"_c{len(names):05d}"
                obj.publish(local[sec], keys[sec])
            if sec in keys:
                names.append(keys[sec])
                by_member[name].append(keys[sec])
        obj.write(directory / name)
        paths.append(directory / name)
    if extended:
        # Changing the archive itself changes symbol selection. Only change
        # the order file, leaving archive and private name order stable.
        starts = {k + ".obj": v for k, v in EXTRA_MEMBERS.items()}
        for row in libmap:
            starts.setdefault(row["tu"].split("/")[-1].lower() + ".obj", int(row["start"], 16))
        names = [key for member in sorted(by_member, key=starts.__getitem__) for key in by_member[member]]
    return paths, names
