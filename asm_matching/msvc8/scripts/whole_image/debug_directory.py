"""Let VC8 emit the debug directory between the CRT arrays and the first literal.

LINK appends its directory after all /ORDER contributions in plain .rdata.
Keep just the first, unordered four-byte literal there. Place the ordered
contributions in .rdata$a, before .rdata$debug (CodeView) and .rdata$r (RTTI).
No debug record, identifier, timestamp or executable bytes are supplied here.
"""

import os
from pathlib import Path, PureWindowsPath
import re
import shutil
import struct

import coff
import metadata
from build import CACHE, response, run

PDB = Path("../diablo2/Diablo2/Exe/Release/Game.pdb")
# Record the historical symbol location without writing outside the build.
# LINK generates the identifier and age from the actual local PDB.
SYMBOL_LOCATION = PureWindowsPath("d:/", *PDB.parts[1:])
FIRST = "??_C@_02JODNFKLN@14?$AA@"
EMPTY = "??_C@_00CNPNBAHC@?$AA@"
REPORT = "??_7Report@crashy@@6B@"


MSF = b"Microsoft C/C++ MSF 7.00\r\n\x1aDS\0\0\0"


def info_stream(data):
    """Return the file offset of the PDB info stream in a VC8 multi-stream file."""
    if len(data) < 56 or not data.startswith(MSF):
        raise ValueError("Expected a VC8 MSF 7.00 database")
    size, _, blocks, length, _, index = struct.unpack_from("<6I", data, 32)
    if size not in (512, 1024, 2048, 4096) or blocks * size != len(data):
        raise ValueError("Invalid PDB page size or count")

    def page(n):
        if n >= blocks:
            raise ValueError("Invalid PDB page reference")
        return data[n * size : (n + 1) * size]

    count = (length + size - 1) // size
    if length < 16 or count * 4 > size:
        raise ValueError("Unexpected PDB stream directory size")
    pages = struct.unpack_from(f"<{count}I", page(index))
    directory = b"".join(page(n) for n in pages)[:length]
    streams, first, second = struct.unpack_from("<3I", directory)
    # The directory holds every stream size followed by the page lists.
    # Stream zero can be absent. Stream one starts with Version, Signature,
    # Age and GUID. All four fit in its first page.
    skip = 0 if first == 0xFFFFFFFF else (first + size - 1) // size
    offset = 4 * (1 + streams + skip)
    if streams < 2 or not 28 <= second <= len(data) or offset + 4 > length:
        raise ValueError("Missing PDB info stream")
    first_page = struct.unpack_from("<I", directory, offset)[0]
    if first_page >= blocks:
        raise ValueError("Invalid PDB page reference")
    return first_page * size


def pdb_identity(data):
    """Read the GUID and age that a CodeView record must repeat."""
    version, _, age, guid = struct.unpack_from("<III16s", data, info_stream(data))
    if version != 20000404 or not age or not any(guid):
        raise ValueError("Invalid VC8 PDB identity")
    return guid, age


def with_identity(data, guid):
    """Return the same database under another GUID. Nothing else changes.

    A debugger pairs an image with a PDB by the GUID and age in the image's
    CodeView record. The age stays as LINK wrote it.
    """
    _, age = pdb_identity(data)
    if len(guid) != 16 or not any(guid):
        raise ValueError("Expected a 16-byte debug identifier")
    at = info_stream(data) + 12
    renamed = data[:at] + guid + data[at + 16 :]
    if pdb_identity(renamed) != (guid, age) or len(renamed) != len(data):
        raise ValueError("The PDB info stream did not take the identifier")
    return renamed


def fresh_pdb(out):
    """Keep the previous generated file aside so LINK creates a new database."""
    pdb = out / PDB
    pdb.parent.mkdir(parents=True, exist_ok=True)
    if not pdb.resolve().is_relative_to(out.resolve().parent):
        raise ValueError("Debug output outside the local build")
    if pdb.exists():
        pdb_identity(pdb.read_bytes())
        pdb.replace(pdb.with_suffix(".previous.pdb"))


def check_pdb(out, image, info):
    guid, age = pdb_identity((out / PDB).read_bytes())
    codeview = image.get_data(info.AddressOfRawData, 24)
    if age != 1 or codeview != struct.pack("<4s16sI", b"RSDS", guid, age):
        raise ValueError("CodeView does not identify a fresh local PDB")


def reporter_objects(link):
    for (i, _), tu in zip(link.objects, link.modules):
        if tu.startswith("3rdparty/crashy/src/"):
            yield tu, Path(link.args[i])


def reporter_constants(link):
    """Read the strings and vftable from the units of the crash reporter."""
    owners = {path.name for _, path in reporter_objects(link)}
    entries = re.findall(r"^ 0002:\w+ +(\?\?_[C7]\S+) +(\w+) +(\S+)\s*$", link.map, re.M)
    for name, va, source in entries:
        if source in owners:
            yield name, int(va, 16), source


def ordinary(link, sources):
    """Use an ordinary object directly or compile its /GL- counterpart."""
    for tu, path in reporter_objects(link):
        if path.name not in sources:
            continue
        if not path.name.endswith(".il.obj"):
            yield coff.Object(path.read_bytes())
            continue
        src = CACHE / "src" / (tu + ".cpp")
        obj = link.out / "literals" / (tu + ".obj")
        obj.parent.mkdir(parents=True, exist_ok=True)
        opts = (CACHE / "obj" / (tu + ".flags")).read_text().split()
        if "/GL" not in opts or "/Y-" not in opts:
            raise ValueError(f"Unexpected crashy options for {tu}")
        opts.remove("/GL")
        run(
            [
                os.environ["VC8_NATIVE_CL"],
                "@" + str(CACHE / "cl.rsp"),
                *opts,
                "/GL-",
                "/Gy",
                "/Fo" + str(obj),
                src,
            ],
            obj.with_suffix(".log"),
            cwd=obj.parent,
        )
        yield coff.Object(obj.read_bytes())
    # The IL empty string is also used in ErrorManager's language table.
    i = next(i for i, _, tu in link.units if tu == "Source/Fog/Src/ErrorManager")
    yield coff.Object(Path(link.args[i]).read_bytes())


def inputs(link):
    """Share ordinary VC8 objects between the inline and literal passes."""
    pairs = [(name, src) for name, _, src in reporter_constants(link)]
    names = {name for name, _ in pairs}
    if len(names) != 107 or not {REPORT, EMPTY} <= names:
        raise ValueError("Review crash reporter read-only data")
    return names, list(ordinary(link, {p for _, p in pairs}))


def literals(link, names, objects):
    """Give the compiler's 106 strings and one vftable orderable sections."""
    records = {}
    flags = {}
    for obj in objects:
        for at, offset, sec, _, storage, aux in obj.symbols():
            if sec <= 0 or storage != 2 or aux:
                continue
            name = obj.name(at)
            if name not in names:
                continue
            h = obj.headers[sec - 1]
            if obj.data[h : h + 8] != b".rdata\0\0" or not obj.uint(h + 36) & coff.COMDAT:
                raise ValueError(f"Unexpected literal {name}")
            start = obj.uint(h + 20)
            blob = bytes(obj.data[start : start + obj.uint(h + 16)])
            nr = obj.uint(h + 32) & 65535
            refs = []
            if name == REPORT:
                if (offset, len(blob), nr) != (4, 8, 2) or any(blob):
                    raise ValueError("Expected locator and destructor in Report vftable")
                for j in range(nr):
                    pos, slot, kind = struct.unpack_from("<IIH", obj.data, obj.uint(h + 24) + 10 * j)
                    target = obj.table + 18 * slot
                    key = obj.name(target)
                    if kind != 6 or pos != 4 * j:
                        raise ValueError(key)
                    refs.append((pos, key))
                # Keep the weak vector-to-scalar deleting destructor alias
                # carried by VC8's ordinary vftable object.
                if obj.data[target + 16 : target + 18] != b"\x69\x01" or obj.uint(target + 22) != 2:
                    raise ValueError("Expected VC8 weak external")
                fallback = obj.name(obj.table + 18 * obj.uint(target + 18))
                if not key.startswith("??_EReport@") or fallback != key.replace("??_E", "??_G"):
                    raise ValueError("Changed Report destructor alias")
                link.args.append("/alternatename:" + key + "=" + fallback)
            elif nr or offset or not blob.endswith(b"\0") or not name.startswith("??_C@"):
                raise ValueError(name)
            flags[name] = obj.uint(h + 36)
            entry = name, b".rdata", blob, refs
            if records.setdefault(name, entry) != entry:
                raise ValueError("Conflicting literal " + name)
    if records.keys() != names or records[EMPTY][2] != b"\0":
        raise ValueError(f"Missing LTCG literals: {names - records.keys()}")
    data = metadata.pack(list(records.values()))
    for sec, key in enumerate(records, 1):
        # In particular the empty string in the language list is byte-aligned.
        data.put(data.headers[sec - 1] + 36, flags[key])
        definition = data.definition(sec)
        data.data[definition + 32] = 6  # SELECT_LARGEST, as for the inline /GL definitions
        if key == REPORT:
            # The public vftable starts after the complete-object locator.
            data.put(definition + 36 + 8, 4)
    return data


def group(obj):
    """Select the subsection by name, retaining all original alignment bits."""
    sections = {
        sec: h
        for sec, h in enumerate(obj.headers, 1)
        if obj.data[h : h + 8] == b".rdata\0\0" and obj.uint(h + 16) and not obj.uint(h + 36) & 0x800
    }
    if not sections:
        return False
    names = {}
    definitions = {}
    for at, offset, sec, _, storage, aux in obj.symbols():
        if sec not in sections or offset:
            continue
        if storage == 2 and not aux:
            names[sec] = obj.name(at)
        if storage == 3 and aux == 1:
            definitions[sec] = at
    changed = False
    for sec, h in sections.items():
        name = names.get(sec)
        if name == FIRST:
            continue
        if name == "__real@00000000":
            # Unused literal in the ordinary objects. A live reference
            # must fail here, even if there is another zero elsewhere.
            used = obj.references()
            if any((at - obj.table) // 18 in used for at, _, s, *_ in obj.symbols() if s == sec):
                raise ValueError("Referenced zero constant")
            obj.discard(sec)
        else:
            for k in (h, definitions[sec]):
                obj.data[k : k + 8] = b".rdata$a"
        changed = True
    return changed


def runtime(link, work):
    # The ordered CRT library contains the same kind of contributions.
    # Re-index just our scratch copy, leaving the SDK and the probes alone.
    idx, old = next((j, Path(v)) for j, v in enumerate(link.args) if v.endswith("libcmt.lib"))
    paths = [Path(x.strip('"')) for x in (old.parent / "archive.rsp").read_text().splitlines()[2:]]
    for j, f in enumerate(paths):
        obj = coff.Object(f.read_bytes())
        if group(obj):
            paths[j] = work / "crt" / f.name
            obj.write(paths[j])
    lib = work / old.name
    args = ["/nologo", "/out:" + str(lib), *paths]
    run(
        [Path(os.environ["VC8_NATIVE_CL"]).with_name("lib.exe"), response(work / "archive.rsp", args)],
        work / "lib.log",
    )
    if old.with_suffix(".pdb").is_file():
        shutil.copy2(old.with_suffix(".pdb"), work)
    link.args[idx] = str(lib)


def place(link, names, objects):
    work = link.out / "rdata"
    work.mkdir(exist_ok=True)
    link.args[link.args.index("/PDB:D2.pdb")] = "/PDB:" + str(PDB)
    link.args[link.args.index("/PDBALTPATH:D2.pdb")] = "/PDBALTPATH:" + str(SYMBOL_LOCATION)
    link.order.remove(FIRST)
    data = literals(link, names, objects)
    if not group(data):
        raise ValueError("Empty compiler literal object")
    extra = work / "literals.obj"
    data.write(extra)
    for i, v in enumerate(link.args):
        if not v.endswith(".obj") or v.endswith(".il.obj"):
            continue
        path = Path(v)
        raw = path.read_bytes()
        if raw[:2] != b"L\x01":
            continue  # MSVC /bigobj or resource intermediary
        obj = coff.Object(raw)
        if group(obj):
            target = work / str(i) / path.name
            obj.write(target)
            link.args[i] = str(target)
    runtime(link, work)
    link.args.insert(link.objects[0][0], str(extra))


def verify(link, original, image):
    image.parse_data_directories([6])
    actual = image.OPTIONAL_HEADER.DATA_DIRECTORY[6]
    expected = original.OPTIONAL_HEADER.DATA_DIRECTORY[6]
    if (actual.VirtualAddress, actual.Size) != (expected.VirtualAddress, expected.Size):
        raise ValueError("Debug directory moved")
    (entry,) = image.DIRECTORY_ENTRY_DEBUG
    info = entry.struct
    if (info.Type, info.SizeOfData, info.AddressOfRawData) != (2, 64, 0x2FFF80):
        raise ValueError("Unexpected CodeView record")
    if info.TimeDateStamp != image.FILE_HEADER.TimeDateStamp or not (link.out / PDB).is_file():
        raise ValueError("Missing local debug information")
    if entry.entry.PdbFileName != str(SYMBOL_LOCATION).encode("ascii") + b"\0":
        raise ValueError("Unexpected CodeView symbol path")
    check_pdb(link.out, image, info)
