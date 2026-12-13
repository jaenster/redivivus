"""Additional compiler and CRT contributions outside the game-function census."""

import os
import struct
from pathlib import Path

import coff
import metadata
import records
from build import CACHE, run
from compare import evidence

HERE = Path(__file__).resolve().parent


def d2hell(link):
    # The small helpers use the size-optimized D2HellRoot flags. VC8 passes
    # the directory argument in EAX only in the whole-program link.
    flags = (CACHE / "obj/Source/D2Hell/D2HellRoot.flags").read_text().split()
    for name, opts in [("tokens", flags + ["/Oi"]), ("directory", ["/Y-", "/GL", "/O1", "/Ob1", "/Oy-"])]:
        src = HERE / (name + ".cpp")
        obj = link.out / (name + (".il.obj" if "/GL" in opts else ".obj"))
        run(
            [os.environ["VC8_NATIVE_CL"], "@" + str(CACHE / "cl.rsp"), *opts, "/Fo" + str(obj), src],
            link.out / (name + ".log"),
            cwd=link.out,
        )
        link.args.append(str(obj))
    b = coff.Object((link.out / "tokens.obj").read_bytes())
    names = {}
    for at, offset, s, t, _, _ in b.symbols():
        if offset or s not in b.text or t != 32:
            continue
        key = b.name(at)
        if key.startswith("?") and "@D2Hell@" in key:
            names[key[1:].split("@")[0]] = key, b.uint(b.text[s] + 16)
    expected = [
        ("StringEqual", 34),
        ("IsDigit", 14),
        ("ParseFieldValue", 67),
        ("IsSpace", 14),
        ("SkipSpace", 24),
        ("CopyToken", 32),
        ("FindCharInString", 24),
        ("PathDirname", 25),
        ("PathFilename", 21),
        ("TrimTrailingSlash", 37),
    ]
    if {name: length for name, (_, length) in names.items()} != dict(expected):
        raise ValueError(f"Changed D2Hell helper lengths: {names}")
    after = next(j for j, k in enumerate(link.order) if k.startswith("?StringLength@D2Hell@")) + 1
    link.order[after:after] = [names[k][0] for k, _ in expected]
    flags = records.private_key(link, "?gaCharTypeFlags@?1??FogParseFieldValue@D2Hell@@")
    link.args.append("/alternatename:_gaCharTypeFlags=" + flags)
    link.order.insert(link.order.index("r517128"), "?GetModuleDirectory@D2Hell@@YAXPAD@Z")
    link.args[link.args.index("/INCLUDE:__imp__GetQueuedCompletionStatus@20")] = (
        "/INCLUDE:_GetQueuedCompletionStatus@20"
    )


def runtime(link):
    # Use the real v8 vector iterators from the CRT. The oracle-only
    # compatibility stubs have different names and extra call boundaries.
    (idx,) = [i for i, path in link.objects if path.name == "d2_crt_impl.obj"]
    link.args[idx] = "/alternatename:__eh_vector_constructor_iterator_@20=??_L@YGXPAXIHP6EX0@Z1@Z"
    link.args.append("/alternatename:__eh_vector_destructor_iterator_@16=??_M@YGXPAXIHP6EX0@Z@Z")
    # Storm already supplies the program's global deallocator at 004053f0.
    # Give it its C++ name as well to prevent a second definition in delete.obj.
    name = "??3@YAXPAX@Z"
    i, _, tu = next(unit for unit in link.units if unit[2] == "Source/Storm/Source/SEVT")
    obj = coff.Object(Path(link.args[i]).read_bytes())
    (sec,) = [
        s
        for j, v, s, t, _, _ in obj.symbols()
        if not v and s in obj.text and t == 32 and obj.name(j).startswith("?OperatorDeleteShim@")
    ]
    obj.external(name, sec, kind=32)
    link.order.remove(name)
    link.save(i, tu, obj)


def constructors(link):
    """Merge the TU-local .CRT$XCU entries with the public constructor table."""
    live = []
    empty = []
    for i, _, tu in link.units:
        if tu.split("/")[-1] not in ("Help", "LogManager", "ClientModeInGame", "Cache", "CelCmp"):
            continue
        obj = coff.Object(Path(link.args[i]).read_bytes())
        changed = False
        for sec, h in enumerate(obj.headers, 1):
            if obj.data[h : h + 8] != b".CRT$XCU":
                continue
            if obj.uint(h + 16) != 4 or obj.uint(h + 32) & 65535 != 1:
                raise ValueError(tu)
            j = obj.table + 18 * obj.uint(obj.uint(h + 24) + 4)
            key = obj.name(j)
            if key.startswith(("??__EnColor@@", "??__EgtCacheFileTime@@")):
                obj.discard(struct.unpack_from("<h", obj.data, j + 12)[0])
                empty.append(key)
            elif key.startswith("??__E") and obj.data[j + 16] == 3:
                obj.data[j + 16] = 2
                live.append(key)
            else:
                raise ValueError(key)
            obj.discard(sec)
            changed = True
        if changed:
            link.save(i, tu, obj)
    if len(live) != 3 or len(empty) != 2:
        raise ValueError("Unexpected initializer set")
    i = next(i for i, f in link.objects if f.name == "startup.obj")
    old = coff.Object(Path(link.args[i]).read_bytes())
    seq = [old.name(j) for j, *_ in old.symbols()]
    va = {r["symbol"]: int(r["start"], 16) for r in evidence("funcmap")}
    new = sorted(seq[:-1] + live, key=va.__getitem__) + seq[-1:]
    if (
        len(new) != 66
        or [k for k in new if k not in live] != seq
        or not new[-1].startswith("?StaticInitS_mainThread@")
    ):
        raise ValueError("Changed order of C++ constructors")
    obj = metadata.pack(
        [("_startup", b".rdata", bytes(4 * len(new)), [(4 * j, name) for j, name in enumerate(new)])]
    )
    obj.data[20:28] = obj.data[obj.table : obj.table + 8] = b".CRT$XCU"
    obj.put(56, 0x40300040)
    obj.data[obj.table + 32] = 0
    path = link.out / "startup.obj"
    obj.write(path)
    link.args[i] = str(path)
