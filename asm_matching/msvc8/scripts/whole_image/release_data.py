"""Read the verified resource and export inputs from a separate, older release.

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
