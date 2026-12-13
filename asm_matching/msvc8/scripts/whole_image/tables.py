"""The zlib notices and five audio identifiers that the tree does not define.

No executable is read here. metadata.table_records checks the resulting
definitions and their sizes against the target before they enter a link.
"""

import re
from uuid import UUID

from build import REPO


def zlib_notices():
    """Build the zlib notices from the version and credits in this checkout."""
    headers = REPO / "3rdparty/zlib"
    version = re.search(rb'#define ZLIB_VERSION\s+"([^"]+)"', (headers / "zlib.h").read_bytes())[1]
    line = next(
        s
        for s in (REPO / "Source/Storm/3rdparty/zlib/deflate.cpp").read_bytes().splitlines()
        if s.startswith(b"// zlib ")
    )
    (release, credit) = line.removeprefix(b"// zlib ").removesuffix(b".").split(b" - Copyright (C) ")
    if version != release:
        raise ValueError("zlib version mismatch")
    deflate = b" deflate " + version + b" Copyright " + credit + b" \0"
    inflate = (
        re.search(
            rb'const char inflate_copyright\[\]\s*=\s*"([^"]+)";', (headers / "inftrees.c").read_bytes()
        )[1]
        + b"\0"
    )
    if b" " + version + b" " not in inflate:
        raise ValueError("inflate copyright and version disagree")
    yield "_deflate_copyright", 0x6D0238, deflate
    yield "_deflate_release", 0x6D02F8, version + b"\0"
    yield "_inflate_copyright", 0x6D3878, inflate


def adjacent():
    yield from zlib_notices()
    yield from audio_ids()


def audio_ids():
    """Public class/interface IDs absent from the Windows 10 dxguid import."""
    yield "_CLSID_EAXDirectSound", 0x6DE450, UUID("4ff53b81-1ce0-11d3-aab8-00a0c95949d5").bytes_le
    family = {
        "IID_IXACTEngine": 0xA0,
        "CLSID_XACTDebugEngine": 0xAC,
        "CLSID_XACTAuditionEngine": 0xAB,
        "CLSID_XACTEngine": 0xAA,
    }
    for i, (name, number) in enumerate(family.items()):
        key = UUID(f"0aa000{number:02x}-f404-11d9-bd7a-0010dc4f8f81")
        yield "_" + name, 0x6FF628 + 16 * i, key.bytes_le
