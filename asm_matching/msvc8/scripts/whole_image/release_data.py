"""Read the verified input data from a separate, older release.

The only accepted input is the original Blizzard 1.14c patch. The repository's
MPQ reader unpacks its Game.exe as data. Nothing from that file is executed.
The original 1.14d executable is never read by this module.
"""

import hashlib
from pathlib import Path
import subprocess
import tempfile

PATCH_SHA256 = "c3c0c9ad732403a466189b7b40aece0b9e2df119d08d2a5f526f81da7542ea2f"
IMAGE_SHA256 = "ad13296ae56b921987f1088e22d01d4edd4a56c0bd15af186549de87a03af29c"
RESOURCE_SHA256 = "0da44422e9c0e76c3979ec29794b7e7b6e167a3b2a62f74cb3e5954fa4c6cffa"
PREFIX_SIZE = 185
RESOURCE_SIZE = 4786


def read_release(patch, oracle, work):
    """Check the whole patch before invoking the project's archive reader."""
    if patch.stat().st_size != 4543816 or hashlib.sha256(patch.read_bytes()).hexdigest() != PATCH_SHA256:
        raise ValueError("Expected Blizzard's original LODPatch_114c.exe")
    with tempfile.TemporaryDirectory(dir=work) as temp:
        member = Path(temp) / "old-image.bin"
        subprocess.run(
            [oracle.resolve(), "mpq-extract", patch.resolve(), "Game.exe", member.resolve()],
            check=True,
            timeout=120,
            cwd=temp,
        )
        raw = member.read_bytes()
    if hashlib.sha256(raw).hexdigest() != IMAGE_SHA256:
        raise ValueError("Unexpected 1.14c patch member")
    import pefile

    image = pefile.PE(data=raw, fast_load=True)
    image.parse_data_directories(directories=[0, 2])  # exports and resources
    return image


def read_only_data(image):
    """Return only the read-only, non-executable data section."""
    (section,) = [s for s in image.sections if s.Name.rstrip(b"\0") == b".rdata"]
    if section.Characteristics != 0x40000040:
        raise ValueError("Expected a read-only initialized data section")
    return section.get_data()


def read_patch(patch, oracle, work):
    return read_only_data(read_release(patch, oracle, work))


def remainder(data, prefix):
    """Match the whole compiled prefix exactly once in 1.14c, independent of its address."""
    if len(prefix) != PREFIX_SIZE:
        raise ValueError("Unexpected compiled resource length")
    off = data.find(prefix)
    if off < 0 or data.find(prefix, off + 1) >= 0:
        raise ValueError("Missing or ambiguous compiled resource prefix")
    resource = data[off : off + RESOURCE_SIZE]
    if len(resource) != RESOURCE_SIZE or hashlib.sha256(resource).hexdigest() != RESOURCE_SHA256:
        raise ValueError("Unexpected resource in the earlier release")
    return resource[PREFIX_SIZE:]
