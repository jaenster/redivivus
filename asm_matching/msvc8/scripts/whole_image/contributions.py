"""Group already compiled VC8 COFF contributions before passing them to LIB/LINK.

Only for ordinary i386 objects here. Object headers, primary symbols, section
numbers, relocation indices and strings need different offsets after the join.
Keep compiler bookkeeping with its own object. Never alter code or add a
compiler/product symbol. Use the ordinary compiler for /GL objects.
"""

import struct

import coff


def relocation_list(obj, h):
    start = obj.uint(h + 24)
    count = obj.uint(h + 32) & 0xFFFF
    if count == 65535 or count and (not start or start + 10 * count > obj.table):
        raise ValueError("Unsupported COFF relocation table")
    for j in range(count):
        offset, index, kind = struct.unpack_from("<IIH", obj.data, start + 10 * j)
        if index >= obj.count or offset + 4 > obj.uint(h + 16) or kind not in (6, 7, 20):
            raise ValueError("Unexpected relocation in an attached contribution")
        yield offset, index, kind


def contents(obj, section):
    """Compare named SELECT_ANY duplicates, including the symbolic references."""
    h = obj.headers[section - 1]
    definition = obj.definition(section)
    if not obj.uint(h + 36) & coff.COMDAT or obj.data[definition + 32] != 2:
        raise ValueError("A duplicate definition is not a SELECT_ANY COMDAT")
    start, size = obj.uint(h + 20), obj.uint(h + 16)
    if not start or start + size > obj.table:
        raise ValueError("Expected initialized COMDAT")
    payload = bytes(obj.data[start : start + size])
    code = bool(obj.uint(h + 36) & 0x20)
    targets = [(off, t, obj.name(obj.table + index * 18)) for off, index, t in relocation_list(obj, h)]
    return code, payload, sorted(targets)


def same_definition(key, left, right):
    if left == right:
        return True
    # The layout pass places two type descriptors and a string with
    # different trailing zero alignment in their respective owners.
    # No other definition may differ, including all code padding.
    if left[0] or right[0] or left[2] != right[2] or not key.startswith(("??_R0", "??_C@")):
        return False
    short, long = sorted((left[1], right[1]), key=len)
    pad = len(long) - len(short)
    return 0 < pad <= 3 and short.endswith(b"\0") and long == short + bytes(pad)


def duplicates(base, other):
    defs = {
        base.name(i): (i, s)
        for i, v, s, _, c, aux in base.symbols()
        if not v and s > 0 and c == 2 and not aux
    }
    paired = set()
    aliases = {}
    for i, value, section, _, storage, aux in other.symbols():
        if storage != 2 or value or section <= 0 or aux:
            continue
        key = other.name(i)
        if key not in defs:
            continue
        original, previous = defs[key]
        if not same_definition(key, contents(base, previous), contents(other, section)):
            raise ValueError(f"Conflicting definitions for {key}")
        if sum(s == section and not a for _, _, s, _, _, a in other.symbols()) != 1:
            raise ValueError(f"Unexpected multiple labels on {key}")
        paired.add(section)
        aliases[(i - other.table) // 18] = (original - base.table) // 18
    return paired, aliases


def select_sections(base, other, paired, allow_comdat):
    code = list(base.original)
    live = {}
    active = set()
    for section, h in enumerate(other.headers, 1):
        name = bytes(other.data[h : h + 8]).rstrip(b"\0")
        flags = other.uint(h + 36)
        if section in paired or not other.uint(h + 16) or name.startswith(b".debug"):
            continue
        if name in (b".drectve", b".chks64") or (flags & 0x800 and name != b".discard"):
            continue
        if flags & 0x20:
            if not flags & coff.COMDAT or (name != b".discard" and not allow_comdat):
                raise ValueError(f"Unexpected code section {name!r}")
            start = other.uint(h + 20)
            code.append(bytes(other.data[start : start + other.uint(h + 16)]))
        if other.uint(h + 32) >> 16 or other.uint(h + 28):
            raise ValueError("Unexpected COFF line number table")
        live[section] = len(base.headers) + len(live) + 1
        active.update(index for _, index, _ in relocation_list(other, h))
    return live, active, code


def combine_directives(base, other, headers, block, end_of_headers):
    directives = [h for h in base.headers if base.data[h : h + 8] == b".drectve"]
    for h in other.headers:
        if other.data[h : h + 8] != b".drectve":
            continue
        start = other.uint(h + 20)
        original = bytes(other.data[start : start + other.uint(h + 16)])
        if not directives:
            if not all(word.startswith(b"/DEFAULTLIB:") for word in original.split()):
                raise ValueError("Cannot preserve non-default directives on this object")
            continue
        (primary,) = directives
        pos = base.uint(primary + 20)
        prior = bytes(base.data[pos : pos + base.uint(primary + 16)])
        extras = [opt for opt in original.split() if opt not in prior.split()]
        if extras:
            payload = prior + b" " + b" ".join(extras) + b" "
            struct.pack_into("<II", headers, primary + 16, len(payload), end_of_headers + len(block))
            block.extend(payload)


def append_symbols(other, live, active, indexes, symbols, strings):
    # A weak external has a second reference in its auxiliary record.
    weak = []
    for i, _, s, _, c, aux in other.symbols():
        if c == 105 and (i - other.table) // 18 in active:
            if aux != 1 or s:
                raise ValueError("Unexpected weak external")
            active.add(other.uint(i + 18))
    for i, v, s, _, c, aux in other.symbols():
        index = (i - other.table) // 18
        if index in indexes or (s not in live and index not in active):
            continue
        if s not in live and (s or c not in (2, 105) or v):
            raise ValueError(f"Reference to dropped section from {other.name(i)}")
        symbol = bytearray(other.data[i : i + 18 * (1 + aux)])
        if not other.uint(i):
            struct.pack_into("<I", symbol, 4, len(strings))
            strings.extend(other.name(i).encode("latin1") + b"\0")
        if s > 0:
            struct.pack_into("<h", symbol, 12, live[s])
        if aux and c == 105:
            weak.append((len(symbols) + 18, other.uint(i + 18)))
        elif aux:
            if aux != 1 or s not in live or c != 3 or v:
                raise ValueError("Expected a single section definition")
            assoc = struct.unpack_from("<h", symbol, 30)[0]
            if assoc > 0:
                struct.pack_into("<h", symbol, 30, live[assoc])
        indexes[index] = len(symbols) // 18
        symbols.extend(symbol)
    for at, index in weak:
        struct.pack_into("<I", symbols, at, indexes[index])


def append_section(other, h, indexes, strings, end_of_headers, block):
    rec = bytearray(other.data[h : h + 40])
    if rec.startswith(b"/"):
        i = other.table + 18 * other.count + int(rec[1:8].rstrip(b"\0"))
        label = other.data[i : other.data.index(0, i)]
        newname = b"/" + str(len(strings)).encode("ascii")
        if len(newname) > 8 or not label.startswith(b"."):
            raise ValueError("Unexpected long COFF section name")
        rec[:8] = newname.ljust(8, b"\0")
        strings.extend(label + b"\0")
    off, length = other.uint(h + 20), other.uint(h + 16)
    if off:
        if off + length > other.table:
            raise ValueError("Section overlaps symbols")
        struct.pack_into("<I", rec, 20, end_of_headers + len(block))
        block.extend(other.data[off : off + length])
    elif not other.uint(h + 36) & 0x80:
        raise ValueError("Missing contribution data")
    has_refs = other.uint(h + 32) & 0xFFFF
    struct.pack_into("<I", rec, 24, end_of_headers + len(block) if has_refs else 0)
    for offset, idx, kind in relocation_list(other, h):
        block.extend(struct.pack("<IIH", offset, indexes[idx], kind))
    return rec


def attach(keeper, src, *, allow_comdat=False):
    """Transfer auxiliary sections to the owning translation unit."""
    base = coff.Object(keeper)
    if src[8:16] == bytes(8):
        # The standalone .xdata interval terminator has no symbols or strings.
        if src[20:28] != b".xdata$z" or struct.unpack_from("<H", src, 2)[0] != 1:
            raise ValueError("Unexpected object with no symbols")
        src = src[:8] + struct.pack("<I", len(src)) + src[12:] + struct.pack("<I", 4)
    other = coff.Object(src)
    paired, indexes = duplicates(base, other)
    live, active, expected = select_sections(base, other, paired, allow_comdat)
    if not live:
        return keeper
    delta = len(live) * 40
    start = 20 + 40 * len(base.headers)
    headers = bytearray(base.data[:start])
    struct.pack_into("<H", headers, 2, len(base.headers) + len(live))
    for h in base.headers:
        for field in (20, 24, 28):
            val = base.uint(h + field)
            if val:
                if not start <= val <= base.table:
                    raise ValueError("Unexpected section table offset")
                struct.pack_into("<I", headers, h + field, val + delta)
    block = bytearray(base.data[start : base.table])
    combine_directives(base, other, headers, block, start + delta)
    end = base.table + 18 * base.count
    symbols = bytearray(base.data[base.table : end])
    strings = bytearray(base.data[end:])
    if len(strings) != base.uint(end):
        raise ValueError("Unexpected data after COFF string table")
    append_symbols(other, live, active, indexes, symbols, strings)
    for section in live:
        headers.extend(
            append_section(other, other.headers[section - 1], indexes, strings, start + delta, block)
        )
    struct.pack_into("<II", headers, 8, len(headers) + len(block), len(symbols) // 18)
    struct.pack_into("<I", strings, 0, len(strings))
    result = bytes(headers + block + symbols + strings)
    attached = coff.Object(result)
    if (
        attached.original != expected
        or attached.data[attached.table : attached.table + 18 * base.count] != base.data[base.table : end]
    ):
        raise ValueError("Grouping changed code or the owner's COFF symbols")
    return result
