"""Place the last small VC8 data and RTTI records before the game's BSS."""

import csv
import os
import struct
from pathlib import Path

import coff
import metadata
from build import run


def section_for(obj, name):
    (sec,) = [
        k for j, v, k, _, _, aux in obj.symbols() if k > 0 and not v and not aux and obj.name(j) == name
    ]
    return sec


def private_key(link, symbol):
    """Find the order key of one file-local symbol by its compiled name.

    The keys number the initialized contributions in link order. They
    move whenever an earlier source file gains or loses a definition.
    """
    with (link.base / "parts.tsv").open(encoding="utf-8", newline="") as f:
        rows = csv.DictReader(f, delimiter="\t")
        (key,) = [r["order_key"] for r in rows if r["source_symbol"].startswith(symbol)]
    return key


def compile_data(out, source, flags):
    dest = out / (source.stem + "-metadata.obj")
    run(
        [
            os.environ["VC8_NATIVE_CL"],
            "/nologo",
            "/c",
            "/O2",
            "/Gy",
            "/MT",
            *flags,
            "/Fo" + str(dest),
            source,
        ],
        dest.with_suffix(".log"),
        cwd=out,
    )
    return coff.Object(dest.read_bytes())


def atl(link):
    """Lay out compiler constants from this VC8 SDK's ATL Registry parser."""
    key = "??_C@_05PDIKPLII@AppID?$AA@"
    i, _, tu = next(u for u in link.units if u[2] == "Source/globals/globals")
    obj = coff.Object(Path(link.args[i]).read_bytes())
    obj.trim_zeros(section_for(obj, key), 8)
    link.save(i, tu, obj)
    src = link.out / "atl.cpp"
    src.write_text("#include <atlbase.h>\n", encoding="ascii")
    inc = Path(os.environ["VC8_NATIVE_CL"]).parents[1] / "atlmfc/include"
    b = compile_data(link.out, src, ["/I" + str(inc), "/EHsc", "/GF", "/DWIN32", "/D_WINDOWS", "/DNDEBUG"])
    # The constants and the eight pointers occur in object order from Delete
    # through MAX_TYPE. The one-character "B" is already in the literal pool.
    first = section_for(b, "??_C@_06JBKGCNBB@Delete?$AA@")
    last = section_for(b, "?MAX_TYPE@CRegParser@ATL@@1HB")
    shared = section_for(b, "??_C@_01HMGJMAIH@B?$AA@")
    labels = {
        s: b.name(j)
        for j, v, s, ty, _, u in b.symbols()
        if first <= s <= last and not u and not v and ty != 32
    }
    origin = 0x6FAD94
    cursor = origin
    entries = []
    for k in sorted(labels):
        h = b.headers[k - 1]
        if k == shared or b.data[h : h + 8].rstrip(b"\0") not in (b".rdata", b".data"):
            continue
        align = 1 << max(2, ((b.uint(h + 36) >> 20) & 15) - 1)
        cursor = (cursor + align - 1) & -align
        if entries:
            name, at, blob, refs = entries[-1]
            entries[-1] = name, at, blob.ljust(cursor - at, b"\0"), refs
        start = b.uint(h + 20)
        blob = bytes(b.data[start : start + b.uint(h + 16)])
        refs = []
        for j in range(b.uint(h + 32) & 65535):
            pos, idx, kind = struct.unpack_from("<IIH", b.data, b.uint(h + 24) + j * 10)
            if kind != 6:
                raise ValueError("Expected an x86 DIR32 pointer")
            refs.append((pos, b.name(b.table + 18 * idx)))
        entries.append((labels[k], cursor, blob, refs))
        cursor += len(blob)
    if cursor != 0x6FAFC4 or sum(len(r) for _, _, _, r in entries) != 8:
        raise ValueError("Changed ATL data")
    dest = link.out / "atlvalues.obj"
    metadata.pack([(name, b".rdata", z, refs) for name, _, z, refs in entries]).write(dest)
    pos = link.order.index(key) + 1
    link.order[pos:pos] = [name.removeprefix("_") for name, _, _, _ in entries]
    link.args.append(str(dest))


def tail(link, early, handle):
    """Compile the old type spelling and retain three crash report labels."""
    src = Path(__file__).with_name("report.cpp")
    b = compile_data(link.out, src, ["/GR"])
    h = b.headers[section_for(b, "??_R0?AVReport@crashy@@@8") - 1]
    start = b.uint(h + 20)
    buf = bytes(b.data[start : start + b.uint(h + 16)]).ljust(28, b"\0")
    if len(buf) != 28 or not buf[8:].startswith(b".?AVReport@crashy@@\0") or len(early) != 56:
        raise ValueError("Unexpected VC8 type record")
    early[:28] = buf
    name = "??_R0?AVReport@crashy@_3rdparty@Fog@@@8"
    refs = [
        (0, "??_7type_info@@6B@"),
        (28, "??_C@_0CA@DMKKPAFO@internalcheck?4corp?4blizzard?4net?$AA@"),
        (32, "??_C@_0BA@KLJDPPFO@MiniDump?5Thread?$AA@"),
        (36, "_crashMiniDump"),
    ]
    obj = metadata.pack([(name, b".data", early, refs)])
    obj.external(handle, 1, 40)
    obj.data[obj.table + 32] = 6  # SELECT_LARGEST over the qualified LTCG record
    path = link.out / "report.obj"
    obj.write(path)
    link.args.append(str(path))
    return name


def read_only_tree(link, obj, sec):
    # The deflate extra-bit counts belong next to the preceding table.
    lengths = private_key(link, "?extra_dbits@@3PAHA")
    obj.trim_zeros(section_for(obj, lengths), 120)
    h = obj.headers[sec - 1]
    if obj.uint(h + 16) != 80 or obj.uint(h + 32) & 65535:
        raise ValueError("Unexpected extra_blbits table")
    for at in (h, obj.definition(sec)):
        struct.pack_into("<8s", obj.data, at, b".rdata")
    obj.put(h + 36, 0x40301040)
    counts = private_key(link, "?extra_blbits@@3PAHA")
    link.order.insert(link.order.index(lengths.removeprefix("_")) + 1, counts.removeprefix("_"))


def library_type(obj, sec):
    # The old unqualified name occurs only in read-only RTTI records.
    old = "??_R0?AULibrary@@@8"
    (source,) = [
        (at - obj.table) // 18 for at, _, s, _, _, _ in obj.symbols() if s == sec and obj.name(at) == old
    ]
    target = obj.external("??_R0?AULibrary@NWardenClient@@@8")
    count = 0
    for h in obj.headers:
        if obj.data[h : h + 6] == b".debug":
            continue
        for j in range(obj.uint(h + 32) & 65535):
            pos = obj.uint(h + 24) + 10 * j + 4
            if obj.uint(pos) == source:
                if obj.data[h : h + 6] != b".rdata":
                    raise ValueError("Unexpected Library type reference")
                obj.put(pos, target)
                count += 1
    if count != 2:
        raise ValueError("Unexpected Library RTTI")
    obj.discard(sec)


def unplaced(link):
    """Audit every initialized section left out of the address order.

    Reject live unaccounted-for symbols instead of silently removing data.
    The input contains small private variables and unused local statics
    emitted by VC8 that would otherwise move the start of zero-fill.
    """
    keyed = set(link.order)
    tree = private_key(link, "?extra_blbits@@3PAHA")
    removed = []
    special = []
    for i, _, tu in link.units:
        obj = coff.Object(Path(link.args[i]).read_bytes())
        secs = {
            s: h
            for s, h in enumerate(obj.headers, 1)
            if obj.data[h : h + 6] == b".data\0" and obj.uint(h + 16) and not obj.uint(h + 36) & 0x800
        }
        if not secs:
            continue
        labels = {s: [] for s in secs}
        for at, _, s, _, _, aux in obj.symbols():
            if s in secs and not aux:
                labels[s].append(obj.name(at))
        used = None
        changed = False
        for s, h in secs.items():
            names = labels[s]
            if any(name.removeprefix("_") in keyed for name in names):
                continue
            p = obj.uint(h + 20)
            if not names and not obj.uint(h + 32) & 65535 and not any(obj.data[p : p + obj.uint(h + 16)]):
                continue
            if tu.endswith("/trees") and tree in names:
                read_only_tree(link, obj, s)
                special.append("tree")
            elif tu.endswith("/WardenClient") and "??_R0?AULibrary@@@8" in names:
                library_type(obj, s)
                special.append("rtti")
            else:
                if used is None:
                    used = obj.references()
                if any((at - obj.table) // 18 in used for at, _, k, _, _, _ in obj.symbols() if k == s):
                    raise ValueError(f"Live unordered data in {tu} section {s}: {names}")
                obj.discard(s)
                removed.append(f"{tu}\t{s}\t{obj.uint(h + 16)}\t{','.join(names)}")
            changed = True
        if changed:
            link.save(i, tu, obj)
    if len(removed) != 47 or sorted(special) != ["rtti", "tree"]:
        raise ValueError(f"Unordered data changed: {len(removed)} removed, {special}")
    (link.out / "unused-data.tsv").write_text(
        "tu\tsection\tsize\tnames\n" + "\n".join(removed) + "\n", encoding="utf-8"
    )


def record(obj, name, size):
    """Extract one data contribution including the compiler's symbol references."""
    sec = section_for(obj, name)
    h = obj.headers[sec - 1]
    if obj.data[h : h + 6] != b".data\0" or obj.uint(h + 16) != size:
        raise ValueError(name)
    pos = obj.uint(h + 20)
    data = bytes(obj.data[pos : pos + size])
    refs = []
    for i in range(obj.uint(h + 32) & 65535):
        offset, target, kind = struct.unpack_from("<IIH", obj.data, obj.uint(h + 24) + 10 * i)
        if kind != 6:
            raise ValueError(name)
        refs.append((offset, obj.name(obj.table + 18 * target)))
    return name, b".data", data, refs


def extra(link):
    from build import CACHE

    # One unused form and a VC8 linker compatibility object are both live
    # in the original data. Keep their relocations to the font and vtable.
    src = Path(__file__).with_name("queue_form.cpp")
    dest = link.out / "queue_form.obj"
    run(
        [os.environ["VC8_NATIVE_CL"], "@" + str(CACHE / "cl.rsp"), "/Y-", "/Fo" + str(dest), src],
        link.out / "queue_form.log",
        cwd=link.out,
    )
    queue = coff.Object(dest.read_bytes())
    form = record(queue, "_WaitInLineTextBox", 48)
    atlobj = coff.Object((link.out / "atl-metadata.obj").read_bytes())
    clash = record(atlobj, "?clash@Define_the_symbol__ATL_MIXED@@3UThank_you@1@A", 4)
    if form[3] != [(40, "?gaMultiFormFontParamsFont1@OOGUtilities@D2Multi@@3PAHA")] or clash[3] != [
        (0, "??_7Thank_you@Define_the_symbol__ATL_MIXED@@6B@")
    ]:
        raise ValueError("Unexpected form or ATL data relocation")

    # The two 1.11 notices differ only by the period before the line
    # ending. Keep both copies, using the string compiled from globals.cpp.
    def unit(path):
        return next(
            (i, tu, coff.Object(Path(link.args[i]).read_bytes())) for i, p, tu in link.units if tu == path
        )

    _, _, globals_obj = unit("Source/globals/globals")
    name = private_key(link, "?s_PKWARE_Data_Compression_Library_f_0074be60@@3PADA")
    _, _, notice, refs = record(globals_obj, name, 200)
    if refs or notice.count(b"Rights Reserved\r\n") != 1:
        raise ValueError("Missing PKWARE 1.11 notice")
    text = notice.rstrip(b"\0").replace(b"Rights Reserved\r\n", b"Rights Reserved.\r\n")
    if len(text) != 193:
        raise ValueError("Changed PKWARE notice")
    version = ("_ExplodeNotice", b".data", text.ljust(200, b"\0"), [])
    wait = private_key(link, "?FORMS_PredefinedFormStrc_0070ead0@?1??UIMenuWaitInLine@OOGUtilities@D2Multi@@")
    widths = private_key(link, "?gaCRT_PKWareHuffCodeWidths@?1??GenAscTabs@explode@PKWARE@")
    groups = [
        ("Source/D2Multi/OOGUtilities", wait, 48, form),
        ("Source/D2Direct3D/Renderer/Direct3D", "??_R0?AVCAtlException@ATL@@@8", 32, clash),
        ("Source/Storm/3rdparty/PKWARE/explode", widths, 512, version),
    ]
    for stem, n, size, entry in groups:
        idx, tu, ob = unit(stem)
        sec = section_for(ob, n)
        if ob.uint(ob.headers[sec - 1] + 16) != size + len(entry[2]):
            raise ValueError(f"Expected adjacent space after {n}")
        ob.trim_zeros(sec, size)
        link.save(idx, tu, ob)
        pos = link.order.index(n.removeprefix("_")) + 1
        link.order.insert(pos, entry[0].removeprefix("_"))
    path = link.out / "supplemental-data.obj"
    metadata.pack([clash, version]).write(path)
    # queue_form.cpp defines just this one global. Link its own object,
    # including the compiler and debug records. /ORDER requires a COMDAT.
    sec = section_for(queue, form[0])
    header = queue.headers[sec - 1]
    if queue.uint(header + 36) != 0xC0300040:
        raise ValueError("Expected a writable queue form")
    queue.put(header + 36, queue.uint(header + 36) | coff.COMDAT)
    queue.data[queue.definition(sec) + 32] = 2
    queue.write(dest)
    link.args.extend([str(path), str(dest)])
