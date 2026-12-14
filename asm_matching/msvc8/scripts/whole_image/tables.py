"""Four audio identifiers that the tree does not define.

No executable is read here. metadata.table_records checks the resulting
definitions and their sizes against the target before they enter a link.
"""

from uuid import UUID


def adjacent():
    yield from audio_ids()


def audio_ids():
    """The XACT class and interface IDs, which lie among dxguid's but are absent from the Windows 10 import."""
    family = {
        "IID_IXACTEngine": 0xA0,
        "CLSID_XACTDebugEngine": 0xAC,
        "CLSID_XACTAuditionEngine": 0xAB,
        "CLSID_XACTEngine": 0xAA,
    }
    for i, (name, number) in enumerate(family.items()):
        key = UUID(f"0aa000{number:02x}-f404-11d9-bd7a-0010dc4f8f81")
        yield "_" + name, 0x6FF628 + 16 * i, key.bytes_le
