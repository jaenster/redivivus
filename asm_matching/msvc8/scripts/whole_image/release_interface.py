"""Build the Win32 interface from the project and a verified 1.14c release.

Only the earlier release supplies icon data and public gateway names. Never
read the target executable here. LINK still uses the normal layout audit.
"""

import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile

import compare
import release_data


def definition(names, symbols):
    """Map public names to translated definitions without consulting target RVAs."""
    # The Storm header documents the extra public callback in 1.14d.
    error = "?SErrSetBlizzardErrorFunction@@YIXP6IXPBD0QAPBDII_N@Z@Z"
    data = "?rInitialWindowRect@@3UtagRECT@@A"
    if len(names) != 23 or data not in names or error in names:
        raise ValueError("Unexpected 1.14c export list")
    lines = ["NAME Game.exe", "EXPORTS"]
    for ordinal, name in enumerate(sorted(names | {error}), 1):
        if name == data:
            lines.append(f"    {name} @{ordinal} DATA")
            continue
        if name == error:
            prefix = "?SErrSetBlizzardErrorFunction@SErr@Source@Storm@@"
        elif "@BNGatewayAccess@@" in name or name.startswith("??4BNGatewayAccess@@"):
            method = "?operator_" if name.startswith("??4") else name.split("@")[0]
            prefix = method + "@BNGatewayAccess@"
        else:
            raise ValueError(f"Unrecognized interface name {name}")
        (target,) = [key for key in symbols if key.startswith(prefix)]
        lines.append(f"    {name}={target} @{ordinal}")
    return "\n".join(lines) + "\n"


def build_id(repo):
    cmake = (repo / "cmake/mac-modern.cmake").read_text(encoding="utf-8")
    source = (repo / "Source/Fog/Src/ErrorManager.cpp").read_text(encoding="utf-8")
    (version,) = set(re.findall(r'-DD2_BUNDLE_BUILD=(\d+\.\d+\.\d+\.\d+)"', cmake))
    (commit,) = set(re.findall(r'<Game\.Build>.*?"([a-f0-9]{40})"', source))
    return tuple(map(int, version.split("."))), commit[:7]


def version_info(earlier, version, commit):
    # In 1.14c the fixed product version ends in 256, but the string
    # says 257. Keep those two release-series values separate.
    (strings,) = [item for group in earlier.FileInfo for item in group if item.Key == b"StringFileInfo"]
    (table,) = strings.StringTable
    (fixed,) = earlier.VS_FIXEDFILEINFO
    fields = {key.decode("ascii"): value.decode("ascii") for key, value in table.entries.items()}
    if fields["FileVersion"] != "1.14.2.70" or fields["ProductVersion"] != "1, 14, 2, 257 (1811497)":
        raise ValueError("Unexpected previous version strings")
    major, minor, patch, build = version
    fields["FileVersion"] = f"{major}.{minor}.{patch}.{build}"
    fields["ProductVersion"] = f"{major}, {minor}, {patch}, 257 ({commit})"
    lines = [
        "1 VERSIONINFO",
        f" FILEVERSION {major},{minor},{patch},{build}",
        f" PRODUCTVERSION {major},{minor},{patch},{fixed.ProductVersionLS & 65535}",
        f" FILEFLAGSMASK {fixed.FileFlagsMask}",
        f" FILEFLAGS {fixed.FileFlags}",
        f" FILEOS {fixed.FileOS}",
        f" FILETYPE {fixed.FileType}",
        f" FILESUBTYPE {fixed.FileSubtype}",
        "BEGIN",
        ' BLOCK "StringFileInfo"',
        " BEGIN",
        '  BLOCK "040904b0"',
        "  BEGIN",
    ]
    for key, value in fields.items():
        if not re.fullmatch(r"[A-Za-z]+", key) or not re.fullmatch(r"[a-zA-Z0-9 .,():-]*", value):
            raise ValueError("Unexpected characters in resource text")
        lines.append(f'   VALUE "{key}", "{value}"')
    return lines + [
        "  END",
        " END",
        ' BLOCK "VarFileInfo"',
        " BEGIN",
        '  VALUE "Translation", 0x409, 1200',
        " END",
        "END",
    ]


def icon_group(resources, group, language):
    """Repackage an unchanged icon group for RC. Replace IDs by ICO file offsets."""
    reserved, kind, count = struct.unpack_from("<HHH", group)
    if reserved != 0 or kind != 1 or not count or len(group) != 6 + count * 14:
        raise ValueError("Invalid icon group")
    directory = bytearray(group[:6])
    payloads = bytearray()
    for fields, size, ident in struct.iter_unpack("<8sIH", group[6:]):
        data = resources[3, ident, language]
        if len(data) != size:
            raise ValueError("Incorrect icon size")
        directory.extend(struct.pack("<8sII", fields, size, 6 + count * 16 + len(payloads)))
        payloads.extend(data)
    return bytes(directory + payloads)


def compile_interface(earlier, repo, vc, output):
    """Use RC for all resources, including the earlier release's three icon groups."""
    exports = {name.decode("ascii") for name, _ in compare.exports(earlier)}
    symbols = [row["symbol"] for row in compare.evidence("funcmap")]
    module = output / "Game.def"
    module.write_text(definition(exports, symbols), encoding="ascii")
    version, commit = build_id(repo)
    resources = dict(compare.resources(earlier))
    rc = vc / "rc.exe"
    destination = output / "Game.res"
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        path = Path(tmp)
        lines = ["LANGUAGE 9, 1"]
        for (kind, ident, language), payload in sorted(resources.items()):
            if language != 1033 or kind not in {3, 14, 16, 24}:
                raise ValueError("Unexpected resource in 1.14c")
            if kind == 3:
                continue  # RC emits these from the groups.
            if kind == 14:
                binary = f"group-{ident}.ico"
                (path / binary).write_bytes(icon_group(resources, payload, language))
                lines.append(f'{ident} ICON "{binary}"')
                continue
            if kind == 16:
                lines.extend(version_info(earlier, version, commit))
                continue
            binary = f"item-{kind}-{ident}.bin"
            (path / binary).write_bytes(payload)
            lines.append(f'{ident} {kind} "{binary}"')
        (path / "release.rc").write_text("\n".join(lines) + "\n", encoding="ascii")
        result = subprocess.run(
            [rc, "/fo", "Game.res", "release.rc"],
            cwd=path,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=60,
        )
        (output / "rc.log").write_bytes(result.stdout)
        if result.returncode:
            raise ValueError(f"Resource compilation failed. See {output / 'rc.log'}")
        (path / "Game.res").replace(destination)
    hashes = {file.name: hashlib.sha256(file.read_bytes()).hexdigest() for file in (rc, module, destination)}
    hashes["patch"] = release_data.PATCH_SHA256
    hashes["member"] = release_data.IMAGE_SHA256
    hashes["version"] = ".".join(map(str, version))
    hashes["build"] = commit
    (output / "interface.json").write_text(json.dumps(hashes, indent=2) + "\n", encoding="ascii")
