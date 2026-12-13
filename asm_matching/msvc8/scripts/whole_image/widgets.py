"""Rebuild the six widget destructors as virtual member functions.

The audit translation uses a local object containing a pointer. VC8 then
emits LEA for the address of that object, followed by an out-of-line
destructor which reloads the pointer. A genuine virtual base makes VC8
issue MOV and call the base destructor directly during exception unwind.
The normal paths, including all relocations, must remain identical.
Only copies under the whole-image output directory are compiled.
"""

import os
import re
import struct
from pathlib import Path

import coff
from build import CACHE, run
from unwind import fingerprint

ROOT = "Source/D2Client/UI/"
FILES = {
    "Button/ButtonWrapper": 1,
    "Spinner/SpinnerWrapper": 1,
    "Spinner/SpinnerImplementation": 1,
    "ListBox/ListBoxWrapper": 1,
    "editbox": 2,
}


def source(file, header):
    code = (CACHE / "src" / (ROOT + file + ".cpp")).read_text("latin1")
    header = header.replace("UIWidgetVtable* pVtable;", "").replace(
        "    ~UIWidgetBase();", "    virtual ~UIWidgetBase();"
    )
    names = []

    def member(match):
        nonlocal header
        name = match[1]
        widget = name + "Class"
        ctor = "    " + widget + "("
        ns = re.findall(
            r"^namespace D2Client \{ namespace UI \{ namespace (\w+) \{ namespace (\w+) \{",
            code[: match.start()],
            re.M,
        )[-1]
        if name != ns[1] or header.count(ctor) != 1 or "struct EhState0" not in match[0]:
            raise ValueError(f"Review {name} destructor translation")
        names.append(name)
        header = header.replace(ctor, "    ~" + widget + "();\n" + ctor)
        _, body = match[0].split("EhState0 eh0(pThis);\n")
        body = body.replace("pThis->", "").replace("Core::Archive::", "D2Client::Core::Archive::")
        reopen = "namespace D2Client { namespace UI { namespace " + ns[0] + " { namespace " + name + " {"
        return "}}}}\n\n" + widget + "::~" + widget + "() {\n" + body + "\n\n" + reopen

    code = re.sub(r"void __fastcall Destructor\(::(\w+) \* pThis, int\) \{.*?\n\}", member, code, flags=re.S)
    if len(names) != FILES[file]:
        raise ValueError("Unexpected number of translated destructors")
    if file == "ListBox/ListBoxWrapper":
        # The list box expands the base destructor's vptr store in the
        # normal path. VC8 still generates the base call in its funclet.
        header += "\ninline UIWidgetBase::~UIWidgetBase() {}\n"
    code = re.sub(r"(?m)^\s*pVtable\s*=.*?;\n", "\n", code)
    code = code.replace('"Source/D2Client/UI/UIWidgetClasses.h"', '"' + Path(file).name + '.h"')
    return code, header, names


def alias_string(obj, at, key):
    """Rename one entry without changing COFF symbol indices."""
    pos = obj.table + 18 * obj.count
    n = obj.uint(pos)
    if pos + n != len(obj.data):
        raise ValueError("Invalid COFF strings")
    value = key.encode("ascii") + b"\0"
    obj.data.extend(value)
    obj.put(pos, n + len(value))
    struct.pack_into("<II", obj.data, at, 0, n)


def bind(obj, orig, names):
    # Restore the public names used by the rest of the translated tree.
    # Do not export the implicit vtable or the duplicate deleting destructor:
    # the game already provides the full tables in other units.
    old = {orig.name(j): k for j, v, k, t, cl, u in orig.symbols() if k > 0 and t == 32 and not v}
    symbols = {}
    redirect = {
        "??1UIWidgetBase@@UAE@XZ": "??1UIWidgetBase@@QAE@XZ",
        "??_7UIWidgetBase@@6B@": "?vftable@UI@D2Client@@3PAPAXA",
    }
    aliases = {}
    for name in names:
        (function,) = [k for k in old if k.startswith("?Destructor@" + name + "@")]
        aliases["??1" + name + "Class@@UAE@XZ"] = function
        raw, refs = fingerprint(orig, old[function])
        (table,) = [dest for _, _, dest in refs if dest.startswith("?vftable@" + name + "@")]
        redirect["??_7" + name + "Class@@6B@"] = table
    obsolete = set()
    for at, v, s, t, cl, aux in obj.symbols():
        if aux:
            continue
        key = obj.name(at)
        for k, sw in aliases.items():
            if k in key:
                key = key.replace(k, sw)
                alias_string(obj, at, key)
        if key not in symbols or s > 0:
            symbols[key] = (at - obj.table) // 18
        if s > 0 and (
            (key.startswith(("??_7", "??_R")) and ("Class@@" in key or "UIWidgetBase" in key))
            or (
                t == 32
                and (
                    key.startswith(("??0UIWidgetBase@", "??_GUIWidgetBase@", "??1UIWidgetBase@@UAE"))
                    or (key.startswith("??_G") and "Class@@" in key)
                )
            )
        ):
            obsolete.add(s)
    for s in obsolete:
        obj.discard(s)
    for h in obj.headers:
        if obj.data[h : h + 6] == b".debug" or obj.uint(h + 36) & 0x800:
            continue
        for j in range(obj.uint(h + 32) & 65535):
            pos = obj.uint(h + 24) + 10 * j + 4
            off = obj.table + obj.uint(pos) * 18
            oldkey = obj.name(off)
            if oldkey in redirect or oldkey in aliases.values():
                key = redirect.get(oldkey, oldkey)
                if key not in symbols:
                    symbols[key] = obj.external(key, kind=32 if key.startswith("??1") else 0)
                obj.put(pos, symbols[key])
            elif struct.unpack_from("<h", obj.data, off + 12)[0] in obsolete:
                raise ValueError(f"Live old metadata {oldkey}")
    for j, v, s, t, cl, u in obj.symbols():
        if s <= 0 or u or t != 32 or v or s in obsolete:
            continue
        key = obj.name(j)
        if key not in old:
            raise ValueError("unmapped " + key)
        a = fingerprint(orig, old[key])
        b = fingerprint(obj, s)
        if a == b:
            continue
        if not key.startswith("__unwindfunclet$?Destructor@"):
            raise ValueError(f"Changed {key}")
        if a[0][1:] != b[0][1:] or b[1][0] != (4, 20, "??1UIWidgetBase@@QAE@XZ") or a[1][1:] != b[1][1:]:
            raise ValueError(key)


def compile_units(out):
    header = (CACHE / "src" / ROOT / "UIWidgetClasses.h").read_text("latin1")
    build = out / "widgets"
    build.mkdir(parents=True, exist_ok=True)
    units = {}
    for file in FILES:
        tu = ROOT + file
        code, local, names = source(file, header)
        src = build / (Path(file).name + ".cpp")
        src.with_suffix(".h").write_bytes(local.encode("latin1"))
        src.write_bytes(code.encode("latin1"))
        dest = build / (Path(file).name + ".obj")
        flags = (CACHE / "obj" / (tu + ".flags")).read_text().split()
        run(
            [os.environ["VC8_NATIVE_CL"], "@" + str(CACHE / "cl.rsp"), *flags, "/Fo" + str(dest), src],
            src.with_suffix(".log"),
            cwd=build,
        )
        obj = coff.Object(dest.read_bytes())
        orig = coff.Object((CACHE / "obj" / (tu + ".obj")).read_bytes())
        bind(obj, orig, names)
        obj.write(dest)
        units[tu] = dest
    return units
