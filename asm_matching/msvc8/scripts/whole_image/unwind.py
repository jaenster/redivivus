"""Give the CRT and unwind tables their original, shared entry points."""

import struct
from pathlib import Path

import coff
from compare import evidence


def bind_entry(obj):
    # In Source/Game/Main.cpp the sole action of the extern "C" wrapper
    # is to forward all four arguments to the stdcall function. It was
    # discarded by the probe before the CRT's reference had been seen.
    names = {
        obj.name(at): (at, s) for at, v, s, t, c, _ in obj.symbols() if not v and s > 0 and t == 32 and c == 2
    }
    at, old = names["_WinMain@16"]
    _, new = names["?WinMain@Main@Game@@YGHPAUHINSTANCE__@@0PADH@Z"]
    if not obj.uint(obj.headers[old - 1] + 36) & 0x800 or obj.uint(obj.headers[new - 1] + 36) & 0x800:
        raise ValueError("Unexpected CRT entry wrapper")
    # Even a removed COMDAT still needs its own section key.
    if (at - obj.table) // 18 in obj.references():
        raise ValueError("Unexpected internal reference to C wrapper")
    struct.pack_into("<8s", obj.data, at, b"_winwrap")
    obj.external("_WinMain@16", new, kind=32)


def fingerprint(obj, sec):
    """Require equal code and matching references, including every addend."""
    h = obj.headers[sec - 1]
    start = obj.uint(h + 20)
    refs = []
    for i in range(obj.uint(h + 32) & 65535):
        pos, idx, kind = struct.unpack_from("<IIH", obj.data, obj.uint(h + 24) + i * 10)
        refs.append((pos, kind, obj.name(obj.table + 18 * idx)))
    return bytes(obj.data[start : start + obj.uint(h + 16)]), tuple(sorted(refs))


def aliases():
    name = {int(r["start"], 16): r["symbol"] for r in evidence("funcmap")}
    m = {
        "??3@YAXPAX0@Z": name[0x40EB30],
        "??1SBigScoped@SSignature@Source@Storm@@QAE@XZ": name[0x41D330],
        "??1CQServerLock@Src@Fog@@QAE@XZ": name[0x6BE530],
    }
    for item, cleanup, array in [
        ("SGAMEDATA", 0x44FBE0, 0x450090),
        ("CELLIST", 0x602AA0, 0x603240),
        ("StringEntryNode", 0x60EDB0, 0x60F930),
        ("MappingEntryNode", 0x60F190, 0x610080),
    ]:
        inner = f"?$TSExplicitList@U{item}@@$0?CCCCCCCD@@"
        m["??1" + inner + "@QAE@XZ"] = name[cleanup]
        m["??1?$TSGrowableArray@V" + inner + "@@@QAE@XZ"] = name[array]
    return m


def share(link):
    targets = aliases()
    keys = set(targets) | set(targets.values())
    private = ("?STORMLIST_LinkNode@@", "?BigBuffer_GrowToFit@SBig@")
    selected = set()
    objects = {}
    signatures = {}
    pruned = 0
    patterns = tuple(n.encode("ascii") for n in keys | set(private) | {"_WinMain@16"})
    for idx, _, tu in link.units:
        raw = Path(link.args[idx]).read_bytes()
        if not any(k in raw for k in patterns):
            continue
        obj = coff.Object(raw)
        names = {}
        unused = []
        for j, v, s, t, cl, aux in obj.symbols():
            if v or aux:
                continue
            key = obj.name(j)
            if key in keys:
                names[key] = (j - obj.table) // 18
                if s > 0 and not obj.uint(obj.headers[s - 1] + 36) & 0x800:
                    sig = fingerprint(obj, s)
                    if signatures.setdefault(key, sig) != sig:
                        raise ValueError(f"Different definitions of {key}")
            elif s > 0 and cl == 3 and t == 32 and key.startswith(private):
                if obj.data[obj.headers[s - 1] : obj.headers[s - 1] + 8] == b".text$zz":
                    unused.append(s)
        if b"_WinMain@16" in raw:
            bind_entry(obj)
            selected.add(idx)
        if unused:
            for s in unused:
                for h in obj.headers:
                    if obj.data[h : h + 6] == b".debug" or obj.uint(h + 36) & 0x800:
                        continue
                    for j in range(obj.uint(h + 32) & 65535):
                        symbol = obj.table + 18 * obj.uint(obj.uint(h + 24) + 10 * j + 4)
                        if struct.unpack_from("<h", obj.data, symbol + 12)[0] == s:
                            raise ValueError(f"Live private helper in {tu}")
                obj.discard(s)
                selected.add(idx)
                pruned += 1
        if idx in selected or any(key in names for key in targets):
            objects[idx] = tu, obj, names
    if not selected or pruned != 2:
        raise ValueError(f"Expected two unused late helpers, got {pruned}")
    for key, target in targets.items():
        if signatures[key] != signatures[target]:
            raise ValueError(f"Different helpers: {key} vs {target}")
    used = 0
    for idx, (tu, obj, names) in objects.items():
        redirect = {}
        for src, dst in targets.items():
            if src not in names:
                continue
            k = names[src]
            pos = obj.table + 18 * k
            sec = struct.unpack_from("<h", obj.data, pos + 12)[0]
            if sec > 0 and bytes(obj.data[obj.headers[sec - 1] : obj.headers[sec - 1] + 8]) == b".text$zz":
                obj.discard(sec)
                selected.add(idx)
            redirect[k] = dst
        for h in obj.headers:
            if obj.data[h : h + 6] == b".debug" or obj.uint(h + 36) & 0x800:
                continue
            for j in range(obj.uint(h + 32) & 65535):
                pos = obj.uint(h + 24) + j * 10 + 4
                src = obj.uint(pos)
                if src not in redirect:
                    continue
                if obj.data[h : h + 7] not in (b".text$v", b".text$w"):
                    raise ValueError(f"Non-unwind call in {tu}")
                dst = redirect[src]
                if dst not in names:
                    names[dst] = obj.external(dst, kind=32)
                obj.put(pos, names[dst])
                selected.add(idx)
                used += 1
        if idx in selected:
            link.save(idx, tu, obj)
    # Both ClientModeInGame and stpl_SGAMEDATA own the same two unwind calls.
    # LINK coalesces their COMDAT, leaving 17 call sites in the image.
    if used != 19:
        raise ValueError(f"Expected 19 unwind references, got {used}")
