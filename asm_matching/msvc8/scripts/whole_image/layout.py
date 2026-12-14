"""Resolve COFF order and section layout in disposable VC8 links.

Run after build.py --ordered-only. The actual LINK results of the probes
supply symbol sizes, import permutations and the untagged BSS prefix.
"""

import json
import os
import re
import struct
from pathlib import Path

import coff
import compare
import crashy
import d2hell
import debug_directory
import exception_order
import import_order
import initialized as data
import metadata
import palette
import pkware
import records
import regions
import supplement
import unwind
import widgets
import zerofill
from build import CACHE, KB971090, ORDERED, response, run
from compare import OUTPUT, evidence

PROBES = OUTPUT / "probes"
HEAD_END = 0x4053F0
FUNCTION = re.compile(r"^ 0001:\w+ +(\S+) +(\w+) f +(?:i )?([^\r\n]+)", re.M)


class Link:
    """Start each experiment from another link's response file, never its binary."""

    def __init__(self, base, out, replacements=None):
        self.base = base
        self.out = out
        out.mkdir(parents=True, exist_ok=True)
        self.map = (base / "Game.map").read_text("latin1")
        self.args = [x.strip('"') for x in (base / "link.rsp").read_text("ascii").splitlines()]
        self.objects = [
            (i, Path(x))
            for i, x in enumerate(self.args)
            if x.endswith(".obj")
            and not x.endswith(("languages.obj", "\\obj\\types.obj"))
            and Path(x).parent != base / "obj/guids"
        ]
        units = [row.split("\t")[1] for row in (OUTPUT / "modules.tsv").read_text("utf-8-sig").splitlines()]
        self.modules = units
        if len(self.objects) != len(units) + 4:
            raise ValueError("Unexpected object count in response file")
        if replacements:
            if replacements.keys() - set(units):
                raise ValueError("Unknown replacement units")
            for j, tu in enumerate(units):
                if tu in replacements:
                    i = self.objects[j][0]
                    self.objects[j] = i, replacements[tu]
                    self.args[i] = str(replacements[tu])
        self.units = [(i, f, tu) for (i, f), tu in zip(self.objects, units) if not f.name.endswith(".il.obj")]
        option = next(x for x in self.args if x.startswith("/ORDER:@"))
        self.order = Path(option[8:]).read_text("latin1").splitlines()

    def save(self, i, tu, obj):
        f = self.out / "obj" / (tu + ".obj")
        obj.write(f)
        self.args[i] = str(f)

    def link(self):
        print(f"Linking {self.out.name}", flush=True)
        order = self.out / "Game.order"
        order.write_text("\n".join(self.order) + "\n", encoding="latin1")
        index = next(i for i, x in enumerate(self.args) if x.startswith("/ORDER:@"))
        self.args[index] = "/ORDER:@" + str(order)
        exe = Path(os.environ["VC8_NATIVE_CL"]).with_name("link.exe")
        log = self.out / "link.log"
        messages = run([exe, response(self.out / "link.rsp", self.args)], log, cwd=self.out)
        if re.search(r"LNK\d+", messages):
            raise ValueError(f"Unexpected LINK warning in {log}")


def tail_symbols(text, ordered=()):
    """Unordered contributions between StringLength and .text$x."""
    end = 0x401000 + int(re.search(r"^ 0001:(\w+) \w+H \.text\$x ", text, re.M)[1], 16)
    # A preliminary link can move an entire alignment group. Use its
    # actual last ordered entry, not that entry's address in the final PE.
    symbols = FUNCTION.findall(text)
    (last,) = [int(va, 16) for name, va, _ in symbols if name.startswith("?StringLength@D2Hell@")]
    keys = set(ordered)
    return sorted(
        (int(va, 16), name, src.strip())
        for name, va, src in symbols
        if last < int(va, 16) < end and name not in keys
    )


def discard_unused(link):
    """Prune out-of-line copies left over by /OPT:NOREF.

    Keep the game order keys and all non-debug COFF references. LINK checks
    undefined externals, including those from the IL and the libraries.
    """
    live = set()
    for _, path in link.objects:
        if path.name.endswith(".il.obj"):
            continue
        obj = coff.Object(path.read_bytes())
        used = obj.references()
        live.update(
            obj.name(at)
            for at, _, _, _, cls, _ in obj.symbols()
            if cls == 2 and (at - obj.table) // 18 in used
        )
    candidates = {
        name
        for _, name, src in tail_symbols(link.map, link.order)
        if name not in live
        and "CIL" not in src
        and ".il." not in src
        and ".dll" not in src.lower()
        and not name.startswith("?Static")
    }
    removed = 0
    for i, path, tu in link.units:
        obj = coff.Object(path.read_bytes())
        used = obj.references()
        entries = {}
        defs = {}
        for at, value, s, ty, cls, aux in obj.symbols():
            if s not in obj.text:
                continue
            index = (at - obj.table) // 18
            if aux:
                defs[s] = index
            elif value == 0 and ty == 32 and (cls == 3 or cls == 2 and obj.name(at) in candidates):
                entries[s] = index
        changed = False
        for s, index in entries.items():
            if index in used or defs[s] in used:
                continue
            h = obj.text[s]
            obj.put(h + 36, obj.uint(h + 36) | 0x800)  # IMAGE_SCN_LNK_REMOVE
            obj.data[h : h + 8] = b".discard"
            removed += 1
            changed = True
        if changed:
            link.save(i, tu, obj)
    print(f"{removed} unreferenced text contributions removed from layout copies")


def ctor_table(f, out):
    """Represent the compiler's straight call list as a .CRT$XCU pointer array.

    Accept only a chain of relocated calls ending with a tail call. The
    order and targets come entirely from the compiled d2_static_init.obj.
    """
    b = coff.Object(f.read_bytes())
    sym = {(at - b.table) // 18: b.name(at) for at, v, s, k, c, aux in b.symbols()}
    h = next(h for h in b.headers if b.data[h : h + 8] == b".text\0\0\0")
    r = b.uint(h + 24)
    n = b.uint(h + 32) & 65535
    src = b.uint(h + 20)
    if not n or b.data[src : src + b.uint(h + 16)] != b"\xe8\0\0\0\0" * (n - 1) + b"\xe9\0\0\0\0":
        raise ValueError("Unrecognized initializer calls")
    strings = bytearray()
    symbols = bytearray()
    rels = bytearray()
    for i in range(n):
        pos, idx, ty = struct.unpack_from("<IIH", b.data, r + 10 * i)
        if pos != 5 * i + 1 or ty != 20:
            raise ValueError("Unrecognized initializer relocation")
        symbols += struct.pack("<IIIhHBB", 0, 4 + len(strings), 0, 0, 32, 2, 0)
        strings += sym[idx].encode() + b"\0"
        rels += struct.pack("<IIH", i * 4, i, 6)
    head = struct.pack("<HHIIIHH", 332, 1, 0, 60 + 14 * n, n, 0, 0) + struct.pack(
        "<8sIIIIIIHHI", b".CRT$XCU", 0, 0, n * 4, 60, 60 + 4 * n, 0, n, 0, 0x40300040
    )
    data = head + bytes(4 * n) + rels + symbols + struct.pack("<I", len(strings) + 4) + strings
    p = out / "startup.obj"
    p.write_bytes(data)
    return p


def expose_il(link):
    """Make private crashy routines eligible for /ORDER in a separate IL build.

    As with private COFF symbols only the linkage changes. No such function
    is exported or forced into the image via /INCLUDE. VC8 remains free to
    choose each internal calling convention during whole-program optimization.
    """
    private = {n for n, _, _ in FUNCTION.findall(link.map.split(" Static symbols")[1])}
    names = {
        row["symbol"]
        for row in evidence("funcmap")
        if int(row["start"], 16) < HEAD_END and row["symbol"] in private
    }
    tags = {n[1:].split("@")[0] for n in names}
    if len(names) != 30 or len(tags) != 27:
        raise ValueError("Review the set of private LTCG functions")
    rx = re.compile(r"^static +(?=[^=;\r\n{}]*\b(" + "|".join(sorted(map(re.escape, tags))) + r")\()", re.M)
    vc = Path(os.environ["VC8_NATIVE_CL"])
    seen = []
    anchors = 0
    for i, f in link.objects:
        if not f.name.endswith(".il.obj") or CACHE not in f.parents:
            continue
        tu = f.relative_to(CACHE / "obj").as_posix().removesuffix(".il.obj")
        if not tu.startswith("3rdparty/crashy/src/"):
            continue
        src = CACHE / "src" / (tu + ".cpp")
        text = src.read_bytes().decode("latin1")
        hits = rx.findall(text)
        # The ordinary isolated audit has unused, null keep_ pointers.
        # Their 17 words follow the CRT's last COMMON in a combined
        # link. With /OPT:NOREF the complete link keeps the code itself.
        text, removed = re.subn(r"^static void \* keep_[0-9a-f]{8} = \(0 \? .+?;\r?\n", "", text, flags=re.M)
        anchors += removed
        if not hits and not removed:
            continue
        if tu.endswith("/Logging_StackTrace"):
            # In the combined link both copies of the stack walk belong
            # to the same module. Call the already declared public pair.
            a = text.index("static uint8_t __stdcall StackTraceStackRegion(")
            z = text.index("\n}", text.index("static char __stdcall StackTraceThreadStack(")) + 2
            text = (text[:a] + text[z:]).replace("NDebugHelp::StackTraceThreadStack(", "GetThreadStackInfo(")
        target = link.out / "il" / (tu + ".cpp")
        target.parent.mkdir(parents=True, exist_ok=True)
        obj = target.with_suffix(".il.obj")
        target.write_bytes(rx.sub("", text).encode("latin1"))
        opts = f.with_suffix("").with_suffix(".flags").read_text().split()
        if "/GL" not in opts or "/Y-" not in opts:
            raise ValueError(f"Unexpected compiler options for {tu}")
        run(
            [vc, "@" + str(CACHE / "cl.rsp"), *opts, "/Fo" + str(obj), target],
            target.with_suffix(".log"),
            cwd=link.out,
        )
        link.args[i] = str(obj)
        seen.extend(hits)
    if anchors != 17:
        raise ValueError(f"Expected 17 crashy audit pointers, found {anchors}")
    if set(seen) != tags or len(seen) != 34:
        raise ValueError("Unexpected number of declarations")
    # The anonymous namespace of this constructor depends on source path.
    # Resolve it from the probe instead of carrying over the old name.
    link.order = [k for k in link.order if not k.startswith("??0EnumModuleData@")]


def place_head(link):
    names = compare.function_map(link.map)
    ctor = next(k for k in names if k.startswith("??0EnumModuleData@"))
    early = {int(r["start"], 16): r["symbol"] for r in evidence("funcmap") if int(r["start"], 16) < HEAD_END}
    early[0x402FE0] = ctor
    if len(early) != 109 or any(len(names[k]) != 1 for k in early.values()):
        raise ValueError("Missing or ambiguous crashy symbols")
    pos = next(i for i, n in enumerate(link.order) if n.startswith("?OperatorDeleteShim@SMem"))
    link.order[:pos] = [k.removeprefix("_") for _, k in sorted(early.items())]
    for i, f in link.objects:
        if f.name == "d2_static_init.obj":
            link.args[i] = str(ctor_table(f, link.out))
    for i, f, tu in link.units:
        b = coff.Object(f.read_bytes())
        for at, _, s, ty, _, _ in b.symbols():
            if s in b.text and ty == 32 and b.name(at).startswith("?OperatorDeleteShim@SMem"):
                # With the complete crashy order, restore 16-byte alignment.
                h = b.text[s]
                b.put(h + 36, (b.uint(h + 36) & ~0xF00000) | 0x500000)
                link.save(i, tu, b)
                return
    raise ValueError("Storm alignment anchor missing")


def fold_equal(link, *, final=False):
    """Fold verified COMDAT pairs without a global /OPT:ICF pass.

    Each pair is in one object and has byte-identical code and COFF
    relocations. The linker must still keep physically distinct instances
    of many other COMDATs with identical contents.
    """
    cases = {
        "Source/Storm/Source/SSTR": ("?pow@@YANNH@Z", "?PowDoubleInt@SSTR@"),
        "Source/D2Client/UI/SkillDesc": ("?SKILLDESC_AddWeaponDamageRatio@", "_r4e9660"),
    }
    if final:
        cases = {
            "Source/Storm/Source/SBig": ("?CalcChunkSize@SBigLenBytes", "?TSGrowableArrayUcCalcChunkSize@")
        }
    for i, path, tu in link.units:
        if tu not in cases:
            continue
        obj = coff.Object(Path(link.args[i]).read_bytes())

        def contribution(prefix):
            ((index, sec),) = [
                ((at - obj.table) // 18, s)
                for at, v, s, t, _, _ in obj.symbols()
                if not v and t == 32 and s > 0 and obj.name(at).startswith(prefix)
            ]
            h = obj.headers[sec - 1]
            if not obj.data[h : h + 5] == b".text" or not obj.uint(h + 36) & coff.COMDAT:
                raise ValueError(prefix)
            a, r = obj.uint(h + 20), obj.uint(h + 24)
            return (
                index,
                h,
                (obj.data[a : a + obj.uint(h + 16)], obj.data[r : r + 10 * (obj.uint(h + 32) & 65535)]),
            )

        source, old, first = contribution(cases[tu][0])
        target, _, second = contribution(cases[tu][1])
        if first != second:
            raise ValueError("COMDATs no longer identical in " + tu)
        for h in obj.headers:
            for j in range(obj.uint(h + 32) & 65535):
                at = obj.uint(h + 24) + j * 10 + 4
                if obj.uint(at) == source:
                    obj.put(at, target)
        obj.put(old + 36, obj.uint(old + 36) | 0x800)
        obj.data[old : old + 8] = b".discard"
        link.save(i, tu, obj)


def order_types(link):
    """Keep UI class metadata between the two adjacent sets of tables."""
    entry = next(k for k in link.args if k.endswith("\\obj\\types.obj"))
    link.args.remove(entry)
    index = next(j for j, v in enumerate(link.args) if v.endswith("\\WardenClient.obj"))
    link.args.insert(index + 1, entry)
    # A local debug database with a short basename keeps the beginning
    # of .rdata$r aligned to the observed complete-object locator.
    for option in ("/PDB:", "/PDBALTPATH:"):
        link.args[link.args.index(option + "Game.pdb")] = option + "D2.pdb"


def place_initializers(link):
    """Order the initialization and cleanup routines after the EH handlers.

    Use a subsection for each order key so we can interleave ordinary .text
    and compiler-generated .text$yc and .text$yd functions. Out-of-line
    helpers remain in the image after this run.
    """
    tags = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
    symbols = compare.function_map(link.map)
    init = {
        row["symbol"]: int(row["start"], 16)
        for row in evidence("funcmap")
        if int(row["start"], 16) >= 0x6CA6F0
    }
    order = {n: (".text$" + ("y" if j < 62 else "z") + tags[j % 62]).encode() for j, n in enumerate(init)}
    excess = {n for _, n, _ in tail_symbols(link.map, link.order) if n not in init and len(symbols[n]) == 1}
    # Each handler shares a section with its unwind funclets. Order each
    # group by the handler's VA. The CRT's CallUnexpected handler belongs
    # at 006ca4fc (runtime.py), between Ignorelist and the final three.
    handlers = {
        int(row["start"], 16): row["symbol"]
        for row in evidence("funcmap")
        if row["symbol"].startswith("__ehhandler$") and int(row["start"], 16) < 0x6CA570
    }
    if len(handlers) != 53:
        raise ValueError("Unexpected exception handler set")
    prefix = [name for addr, name in sorted(handlers.items()) if addr < 0x6C9D30]
    middle = [name for addr, name in sorted(handlers.items()) if 0x6C9D30 <= addr < 0x6CA500]
    tail = [name for addr, name in sorted(handlers.items()) if 0x6CA500 < addr]
    order.update({n: (".text$v" + tags[j]).encode() for j, n in enumerate(prefix)})
    order.update({n: (".text$w" + tags[j]).encode() for j, n in enumerate(middle)})
    order.update(dict(zip(tail, (b".text$ww", b".text$wx", b".text$wy"), strict=True)))
    done = set()
    for i, _, tu in link.units:
        obj = coff.Object(Path(link.args[i]).read_bytes())
        defs = {}
        sections = {}
        for at, _, s, ty, _, aux in obj.symbols():
            if s <= 0:
                continue
            if aux:
                defs[s] = at
            if ty != 32:
                continue
            name = obj.name(at)
            if name in order:
                sections[s] = order[name]
                done.add(name)
            elif name in excess and s in obj.text:
                sections[s] = b".text$zz"
        for s, h in enumerate(obj.headers, 1):
            key = bytes(obj.data[h : h + 8]).rstrip(b"\0")
            if key in (b".text$yc", b".text$yd"):
                sections.setdefault(s, b".text$zx")
        for s, key in sections.items():
            struct.pack_into("<8s", obj.data, 20 + (s - 1) * 40, key)
            struct.pack_into("<8s", obj.data, defs[s], key)
        if sections:
            link.save(i, tu, obj)
    if set(order) - done != {"?StaticInitS_mainThread@crashy@_3rdparty@Fog@@YGXXZ"}:
        raise ValueError("Changed exception or startup subsections")
    # Leave the support library's vector destructor after the handlers.
    # Its 0x45 bytes otherwise displace the first ordered group by 0x50.
    i, path = next((i, p) for i, p in link.objects if p.name == "d2_crt_impl.obj")
    obj = coff.Object(path.read_bytes())
    (section,) = [
        s for at, _, s, _, _, _ in obj.symbols() if obj.name(at) == "__eh_vector_destructor_iterator_@16"
    ]
    h = obj.text[section]
    if obj.uint(h + 16) != 0x45:
        raise ValueError("Unexpected vector destructor size")
    (definition,) = [at for at, _, s, _, _, aux in obj.symbols() if s == section and aux]
    for pos in (h, definition):
        struct.pack_into("<8s", obj.data, pos, b".text$zz")
    link.save(i, "d2_crt_impl", obj)


def include_imports(link, original):
    """Make every import reachable during the initialized-data probe."""
    native = compare.read_pe((link.base / "Game.exe").read_bytes())
    labels = {int(va, 16): n for n, va in re.findall(r"^ 0002:\w+ +(__imp__\S+) +(\w+) +", link.map, re.M)}
    aliases = dict(x.split(":", 1)[1].split("=", 1) for x in link.args if x.startswith("/alternatename:"))
    keys = {name: aliases.get(labels[va], labels[va]) for va, name in compare.imports(native).items()}
    wanted = [name for _, name in sorted(compare.imports(original).items())]
    if len(wanted) != len(set(keys.values())):
        raise ValueError("Incomplete import order")
    link.args = [x for x in link.args if not x.startswith("/INCLUDE:")]
    at = next(i for i, x in enumerate(link.args) if x.startswith("/DEF:"))
    link.args[at:at] = ["/INCLUDE:" + keys[n] for n in wanted]


def tag_bss(link):
    for i, _, tu in link.units:
        b = coff.Object(Path(link.args[i]).read_bytes())
        sections = set()
        for s, h in enumerate(b.headers, 1):
            if b.data[h : h + 8].rstrip(b"\0") == b".bss" and b.uint(h + 16):
                sections.add(s)
                struct.pack_into("<8s", b.data, h, b".bss$G")
        if sections:
            for at, _, s, _, _, aux in b.symbols():
                if s in sections and aux:
                    struct.pack_into("<8s", b.data, at, b".bss$G")
            link.save(i, tu, b)


def split_initializer(link):
    """Compile one existing initializer separately so its order is expressible.

    LINK generates all /GL routines in .text. The first startup routine
    has to be after .text$x, next to the other .text$y subsections.
    Use the same source prologue, namespace and body in the companion TU.
    """
    src = next(v for v in link.args if v.endswith(r"win\BlizzardError.il.obj"))
    base = Path(src).with_suffix("").with_suffix(".cpp")
    raw = base.read_bytes()
    a = raw.index(b"void __stdcall StaticInitS_mainThread() {")
    z = raw.index(b"\n}", a) + 2
    intro = raw.index(b"uint32_t __stdcall IsDebuggerPresent()")
    outro = raw.index(b"}}} // namespace", z)
    work = link.out / "init"
    work.mkdir(exist_ok=True)
    vc = Path(os.environ["VC8_NATIVE_CL"])
    flags = (CACHE / "obj/3rdparty/crashy/src/win/BlizzardError.flags").read_text().split()
    for name, text, opts in [
        ("BlizzardError", raw[:a] + raw[z:], flags),
        (
            "ThreadInit",
            raw[:intro] + raw[a:z] + b"\n" + raw[outro:],
            [k for k in flags if k != "/GL"] + ["/GL-", "/Gy"],
        ),
    ]:
        path = work / (name + ".cpp")
        path.write_bytes(text)
        obj = path.with_suffix(".il.obj" if name == "BlizzardError" else ".obj")
        run(
            [vc, "@" + str(CACHE / "cl.rsp"), *opts, "/Fo" + str(obj), path],
            path.with_suffix(".log"),
            cwd=work,
        )
        if name == "BlizzardError":
            link.args[link.args.index(src)] = str(obj)
            continue
        b = coff.Object(obj.read_bytes())
        s = next(
            s
            for at, _, s, ty, _, _ in b.symbols()
            if b.name(at).startswith("?StaticInitS_mainThread@") and ty == 32
        )
        h = b.text[s]
        if len(b.text) != 1 or b.uint(h + 16) != 12:
            raise ValueError("Thread initializer code changed")
        struct.pack_into("<8s", b.data, h, b".text$y0")
        for at, _, sec, _, _, aux in b.symbols():
            if aux and s == sec:
                struct.pack_into("<8s", b.data, at, b".text$y0")
        b.write(obj)
        link.args.append(str(obj))


def align_imports(original, pilot, out):
    """Keep .idata at its reference RVA without manufacturing missing RTTI.

    Keep the zero-filled interval between the exception tables and
    import directory. Its bytes are included in the file measurement.
    """
    target = original.OPTIONAL_HEADER.DATA_DIRECTORY[1].VirtualAddress
    actual = pilot.OPTIONAL_HEADER.DATA_DIRECTORY[1].VirtualAddress
    gap = target - actual
    if not 0 < gap < 0x1000 or gap % 8:
        raise ValueError(f"Unexpected gap before the import tables: {gap:#x}")
    obj = struct.pack("<HHIIIHH", 0x14C, 1, 0, 0, 0, 0, 0)
    obj += struct.pack("<8sIIIIIIHHI", b".xdata$z", 0, 0, gap, 60, 0, 0, 0, 0, 0x40300040)
    path = out / "interval.obj"
    path.write_bytes(obj + bytes(gap))
    return str(path)


def finish(root=OUTPUT):
    original = compare.reference()[1]
    final = Link(root / "probes/initialized", root / "layout")
    probe = compare.read_pe((final.base / "Game.exe").read_bytes())
    if [s.VirtualAddress for s in probe.sections[:3]] != [s.VirtualAddress for s in original.sections[:3]]:
        raise ValueError("Probe section bases differ")
    import_order.place(final, original, probe)
    final.order.extend(metadata.type_order(original, probe, final.map))
    planned = zerofill.place(final)
    fold_equal(final, final=True)
    split_initializer(final)
    exception_order.game(final)
    supplement.runtime(final)
    unwind.share(final)
    supplement.completion_thunk(final)
    supplement.constructors(final)
    pkware.place(final)
    records.atl(final)
    records.unplaced(final)
    records.extra(final)
    crashy.rebuild(final)
    debug_directory.place(final)
    final.args.insert(final.objects[0][0], str(final.out / "storage.obj"))
    # LINK consumes Game.res directly. The Win32 resource update in the
    # packaging step supplies the final packing and directory sizes.
    final.args.append(align_imports(original, probe, final.out))
    debug_directory.fresh_pdb(final.out)
    final.link()
    pkware.verify(final.out)
    zerofill.verify(final.out, planned)
    result = compare.compare(final.out)
    image = compare.read_pe((final.out / "Game.exe").read_bytes())
    exception_order.verify(final.out, original, image)
    debug_directory.verify(final, original, image)
    return verify_result(result, original, image)


def verify_result(result, original, image):
    if not result["same_section_headers"] and not result["vc8_resource_layout"]:
        raise ValueError("Section sizes, addresses or characteristics changed")
    compare.require_exact_sections(result, ".data")
    regions.check_layout(result)
    if compare.imports(original) != compare.imports(image):
        raise ValueError("Import slots moved")
    if compare.exports(original) != compare.exports(image):
        raise ValueError("Export addresses moved")
    if (
        not result["same_resource_payloads"]
        or result["linked_certificate_bytes"]
        or result["game"]["unlocated"]
    ):
        raise ValueError("Unexpected resource, certificate or symbol changes")
    # The old CRT wrapper used to resolve to the image base. Check the
    # actual call as well as every CRT instruction and exception table.
    for lo, hi in [(0x1000, 0x2B01B0), (0x2B1344, 0x2CC000)]:
        if image.get_data(lo, hi - lo) != original.get_data(lo, hi - lo):
            raise ValueError(f"Unexpected mismatch at RVA {lo:#x}..{hi:#x}")
    # Every absolute relocation, including the contents of the data
    # tables, must agree. Only the replacement for the old IMPLODE.LIB
    # has a different instruction layout and thus different operand RVAs.
    if result["changed_values_at_shared_fixup_sites"]:
        raise ValueError("Mismatched relocation values. See fixups.tsv")
    different = compare.relocations(original) ^ compare.relocations(image)
    if any(not 0x2B01B0 <= rva <= 0x2B1344 - 4 for rva in different):
        raise ValueError("Relocations moved outside of PKWARE. See fixups.tsv")
    if not result["game"]["identical"]:
        raise ValueError("Game function bytes or file positions changed. See residuals.tsv")
    return result


def main():
    scratch = palette.shared_palette(PROBES / "palette")
    replacements = widgets.compile_units(PROBES)
    replacements.update(pkware.probe(PROBES / "pkware"))
    replacements[d2hell.UNIT] = CACHE / "obj" / (d2hell.UNIT + ".obj")
    targets = {
        int(row["start"], 16): (row["tu"], row["symbol"])
        for row in evidence("funcmap")
        if row["tu"] in replacements
    }
    targets.update(d2hell.PRIVATE)
    paths, _ = coff.game_objects(list(replacements.items()), targets, PROBES / "support-order")
    scratch.update(dict(zip(replacements, paths, strict=True)))
    trim = Link(ORDERED, PROBES / "trim", scratch)
    trim.order = [pkware.wide(name) for name in trim.order]
    d2hell.order(trim)
    discard_unused(trim)
    d2hell.align_root(trim)
    expose_il(trim)
    trim.link()
    grouped = Link(trim.out, PROBES / "startup")
    place_head(grouped)
    grouped.link()
    compare.compare(grouped.out)
    return from_startup(OUTPUT)


def from_startup(root):
    """Place the initialized data on the startup objects, then finish the layout."""
    initialized = Link(PROBES / "startup", root / "probes/initialized")
    hashes = json.loads((OUTPUT / "tools.json").read_text(encoding="utf-8"))
    if any(hashes[k] != v for k, v in KB971090.items()):
        raise ValueError("The final layout needs the KB971090 libraries")
    data.place(initialized)
    fold_equal(initialized)
    place_initializers(initialized)
    # Keep the ordinary game BSS identifiable in this probe.
    tag_bss(initialized)
    include_imports(initialized, compare.reference()[1])
    order_types(initialized)
    initialized.link()
    result = finish(root)
    if result["differing_bytes_by_reference_detail"]["Embedded data"]:
        raise ValueError("The embedded module data did not match after linking")
    return result


if __name__ == "__main__":
    main()
