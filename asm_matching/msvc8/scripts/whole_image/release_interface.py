"""Compile the Win32 interface from the tree and a verified 1.14c release.

Source/Game holds the export list, the resource script and the manifest.
Only the earlier release supplies the icon images, which are Blizzard's
artwork. compile_interface never reads the target executable. Without
the update, build.py passes the reference's icon groups instead. LINK
still uses the normal layout audit.
"""

import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile

import compare
import release_data

SOURCE = Path("Source/Game")


def build_id(repo):
    cmake = (repo / "cmake/mac-modern.cmake").read_text(encoding="utf-8")
    source = (repo / "Source/Fog/Src/ErrorManager.cpp").read_text(encoding="utf-8")
    (version,) = set(re.findall(r'-DD2_BUNDLE_BUILD=(\d+\.\d+\.\d+\.\d+)"', cmake))
    (commit,) = set(re.findall(r'<Game\.Build>.*?"([a-f0-9]{40})"', source))
    return tuple(map(int, version.split("."))), commit[:7]


def icon_files(script):
    """List the icon groups of the resource script and the image file each one names."""
    icons = {int(ident): name for ident, name in re.findall(r'(?m)^(\d+) ICON "([\w.]+\.ico)"$', script)}
    if len(icons) != 3:
        raise ValueError("Expected three icon groups in the resource script")
    return icons


def check_version(script, version, commit):
    """The script's version record must name this checkout's bundle build and commit."""
    major, minor, patch, build = version
    expected = [
        f" FILEVERSION {major},{minor},{patch},{build}\n",
        f" PRODUCTVERSION {major},{minor},{patch},",
        f'"FileVersion", "{major}.{minor}.{patch}.{build}"\n',
        f'"ProductVersion", "{major}, {minor}, {patch}, 257 ({commit})"\n',
    ]
    if not all(script.count(line) == 1 for line in expected):
        raise ValueError("The resource script's version disagrees with this checkout")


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


def compile_resources(resources, repo, vc, output):
    """Pass on the tree's export list and compile its resource script with the given icon groups."""
    source = repo / SOURCE
    module = output / "Game.def"
    shutil.copyfile(source / "Game.def", module)
    script = (source / "Game.rc").read_text(encoding="ascii")
    version, commit = build_id(repo)
    check_version(script, version, commit)
    rc = vc / "rc.exe"
    destination = output / "Game.res"
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        path = Path(tmp)
        # RC finds the images in its working directory and the manifest beside the script.
        for ident, name in icon_files(script).items():
            (path / name).write_bytes(icon_group(resources, resources[14, ident, 1033], 1033))
        result = subprocess.run(
            [rc, "/fo", path / "Game.res", (source / "Game.rc").resolve()],
            cwd=path,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=60,
        )
        (output / "rc.log").write_bytes(result.stdout)
        if result.returncode:
            raise ValueError(f"Resource compilation failed. See {output / 'rc.log'}")
        (path / "Game.res").replace(destination)
    return (rc, module, destination), version, commit


def compile_interface(earlier, repo, vc, output):
    """Compile the tree's interface with the earlier release's three icon groups."""
    resources = dict(compare.resources(earlier))
    for kind, _, language in resources:
        if language != 1033 or kind not in {3, 14, 16, 24}:
            raise ValueError("Unexpected resource in 1.14c")
    files, version, commit = compile_resources(resources, repo, vc, output)
    hashes = {file.name: hashlib.sha256(file.read_bytes()).hexdigest() for file in files}
    hashes["patch"] = release_data.PATCH_SHA256
    hashes["member"] = release_data.IMAGE_SHA256
    hashes["version"] = ".".join(map(str, version))
    hashes["build"] = commit
    (output / "interface.json").write_text(json.dumps(hashes, indent=2) + "\n", encoding="ascii")
