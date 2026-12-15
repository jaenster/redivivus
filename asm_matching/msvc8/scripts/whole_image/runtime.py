import struct

import coff
import initialized as data


def initialized_crt(paths, folder, order):
    """Restore the writable CRT contributions that follow the security cookies.

    Member starts were inferred from the CRT operands and data symbols.
    Preserve whole compiler sections, including their internal relocations.
    """
    starts = """crt0dat 9de8
    wincrt0 9df0
    fpinit 9e00
    typinfo 9e10 9e14
    sqrt 9e30
    log 9e40
    pow 9e50
    log10 9e60
    sin 9e70
    cos 9e80
    tidtable 9e90
    crt0msg 9e98
    mlock 9f50
    dosmap a070
    cmiscdat a1e0
    winxfltr a208
    _file a290
    ioinit a510
    output a550
    heapinit a558
    floor a55c
    frame a560 a564 a584
    mbctype a5a0
    setlocal aac0
    glstatus aac4
    nlsdata2 aac8
    read abb8
    typname acc0
    tzset acd0
    timeset ace8
    abort ad80
    exsup ad84
    87disp ada0
    87tran add0
    matherr ae30
    fpexcept ae38
    util af20
    fpctrl af48
    stdexcpt af64 - af68 af84 afa4
    ctype afc8
    strftime afd0 b088
    lconv b08c
    nlsdata1 b0c4
    putwch b0d0
    undname b0d4 b0ec b104 b120 b140
    days b158
    adj_fdiv b1c0
    intrncvt b320
    initcon b350
    constpow b358"""
    members = {
        name: [0x740000 + int(x, 16) if x != "-" else 0 for x in positions]
        for name, *positions in (line.split() for line in starts.splitlines())
    }
    destinations = sorted(v for positions in members.values() for v in positions if v)
    spans = {x: y - x for x, y in zip(destinations, destinations[1:] + [0x74B614])}
    keys = {}
    for i, path in enumerate(paths):
        if path.stem not in members:
            continue
        obj = coff.Object(path.read_bytes())
        if path.stem == "frame":
            # The CRT handler sits at 006ca4fc, before Direct3D and QServer.
            (section,) = [
                s
                for at, _, s, _, _, _ in obj.symbols()
                if obj.name(at).startswith("__ehhandler$?CallUnexpected@")
            ]
            h = obj.headers[section - 1]
            if obj.data[h : h + 7] != b".text$x" or obj.uint(h + 16) != 0x1B:
                raise ValueError("Unexpected CallUnexpected handler")
            (definition,) = [at for at, _, s, _, _, aux in obj.symbols() if s == section and aux]
            for pos in (h, definition):
                struct.pack_into("<8s", obj.data, pos, b".text$wv")
            obj.put(h + 36, (obj.uint(h + 36) & ~0xF00000) | 0x300000)
        extra = obj.split_asm(i, group=b".data")
        symbols = {
            s: obj.name(at) for at, v, s, t, c, aux in obj.symbols() if s > 0 and not v and c == 2 and not aux
        }
        sections = [
            (s, h)
            for s, h in enumerate(obj.headers, 1)
            if obj.data[h : h + 8].rstrip(b"\0") == b".data" and obj.uint(h + 16)
        ]
        items = []
        for (s, h), va in zip(sections, members[path.stem], strict=True):
            if not va:
                continue
            name = extra[s] if s in extra else symbols[s]
            keys[va] = name.removeprefix("_")
            pos = obj.uint(h + 20)
            size = obj.uint(h + 16)
            p = data.Part(
                i,
                path.stem,
                s,
                name,
                0,
                0,
                size,
                ".data",
                True,
                2,
                bytes(obj.data[pos : pos + size]),
                va,
                0,
                name,
            )
            p.size = spans[va]
            if p.size < size:
                raise ValueError((name, size, p.size))
            items.append(p)
        data.write_data(obj, items)
        paths[i] = folder / path.name
        obj.write(paths[i])
    idx = order.index("__security_cookie_complement") + 1
    order[idx:idx] = [keys[v] for v in destinations]


def c_initializers(paths, folder):
    """Sort the CRT C initializers between __xi_a and the XIY exception hook.

    Pulling the two SSE2 members by name changes their extraction order.
    Use the five consecutive pointers at 006cc728 to order the input
    sections. Keep the DIR32 relocations and the CRT's original functions.
    """
    sequence = {
        "onexit": (b".CRT$XIC", "___onexitinit"),
        "mathfcns": (b".CRT$XID", "__sse2_mathfcns_init"),
        "_file": (b".CRT$XIE", "___initstdio"),
        "mbctype": (b".CRT$XIF", "___initmbctable"),
        "cpu_disp": (b".CRT$XIG", "___sse2_available_init"),
    }
    for i, path in enumerate(paths):
        if path.stem not in sequence:
            continue
        key, target = sequence.pop(path.stem)
        obj = coff.Object(path.read_bytes())
        (sec,) = [s for s, h in enumerate(obj.headers, 1) if obj.data[h : h + 8] == b".CRT$XIC"]
        h = obj.headers[sec - 1]
        pos, idx, kind = struct.unpack_from("<IIH", obj.data, obj.uint(h + 24))
        if (obj.uint(h + 16), obj.uint(h + 32), pos, kind, obj.name(obj.table + idx * 18)) != (
            4,
            1,
            0,
            6,
            target,
        ):
            raise ValueError(f"Unexpected C initializer in {path.name}")
        for at in (h, obj.definition(sec)):
            obj.data[at : at + 8] = key
        paths[i] = folder / path.name
        obj.write(paths[i])
    if sequence:
        raise ValueError(f"Missing C initializers: {sorted(sequence)}")
