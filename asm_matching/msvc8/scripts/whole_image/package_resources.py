"""Measure the Windows resource writer separately from the unmodified VC8 link."""

import ctypes as ct
import os
import shutil
import tempfile
from ctypes import wintypes as w
from pathlib import Path

import compare
import regions
from build import run
from compare import OUTPUT


def embed_manifest(path, name, language, payload):
    kernel = ct.WinDLL("kernel32", use_last_error=True)
    begin, update, end = kernel.BeginUpdateResourceW, kernel.UpdateResourceW, kernel.EndUpdateResourceW
    begin.argtypes, begin.restype = [w.LPCWSTR, w.BOOL], w.HANDLE
    update.argtypes = [w.HANDLE, w.LPVOID, w.LPVOID, w.WORD, w.LPVOID, w.DWORD]
    update.restype = w.BOOL
    end.argtypes, end.restype = [w.HANDLE, w.BOOL], w.BOOL
    handle = begin(str(path), False)
    if not handle:
        raise ct.WinError(ct.get_last_error())
    if not update(handle, 24, name, language, payload, len(payload)):
        error = ct.get_last_error()
        end(handle, True)
        raise ct.WinError(error)
    if not end(handle, False):
        raise ct.WinError(ct.get_last_error())


def verify_packaging(before, after, pe, updated, section):
    """Only two changes to the resource extents and the normal PE bookkeeping."""
    offsets = [
        pe.OPTIONAL_HEADER.get_field_absolute_offset(name) for name in ("SizeOfInitializedData", "CheckSum")
    ]
    for old, new in zip(regions.resource_sizes(pe), regions.resource_sizes(updated), strict=True):
        if (
            old[0] != new[0]
            or old[1] not in (regions.LINKED_RESOURCE_SIZE, regions.PACKAGED_RESOURCE_SIZE)
            or new[1] != regions.PACKAGED_RESOURCE_SIZE
        ):
            raise ValueError(f"Unexpected {old[2]} before or after resource update")
        offsets.append(old[0])
    cursor = 0
    for start in sorted(offsets):
        if start < cursor or before[cursor:start] != after[cursor:start]:
            raise ValueError("Unexpected header changes during resource update")
        cursor = start + 4
    start = section.PointerToRawData
    end = start + section.SizeOfRawData
    if start < cursor or before[cursor:start] != after[cursor:start] or before[end:] != after[end:]:
        raise ValueError("Resource writer changed bytes outside the resource section")


def main(root=None):
    root = root or OUTPUT
    layout = root / "layout"
    out = root / "packaged"
    out.mkdir(exist_ok=True)
    before = (layout / "Game.exe").read_bytes()
    pe = compare.read_pe(before)
    resources = dict(compare.resources(pe))
    (manifest,) = [key for key in resources if key[0] == 24]
    section = next(s for s in pe.sections if s.Name.rstrip(b"\0") == b".rsrc")
    editbin = Path(os.environ["VC8_NATIVE_CL"]).with_name("editbin.exe")
    with tempfile.TemporaryDirectory(dir=out) as working:
        target = Path(working) / "Game.exe"
        target.write_bytes(before)
        embed_manifest(target, manifest[1], manifest[2], resources[manifest])
        run([editbin, "/nologo", "/release", target], out / "editbin.log")
        after = target.read_bytes()
        updated = compare.read_pe(after)
        if len(before) != len(after) or dict(compare.resources(updated)) != resources:
            raise ValueError("Resource payloads or file size changed")
        if updated.generate_checksum() != updated.OPTIONAL_HEADER.CheckSum:
            raise ValueError("Invalid checksum after packaging")
        verify_packaging(before, after, pe, updated, section)
        target.replace(out / "Game.exe")
    shutil.copyfile(layout / "Game.map", out / "Game.map")
    result = compare.compare(out)
    compare.require_exact_sections(result, ".data", ".rsrc")
    regions.check_layout(result, packaged=True)
    if not result["same_section_headers"] or not result["game"]["identical"]:
        raise ValueError("Packaging did not preserve the expected layout and game functions")
    return result


if __name__ == "__main__":
    main()
