"""Small synthetic COFF fixtures. No VC8 installation or game required."""

import struct
import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import coff
import contributions
import historical_crt
import historical_sdk
import historical_zlib
import recover_archive
import verify_release


def object_file(
    name="value",
    data=b"\x01\x02\x03\x04",
    *,
    code=False,
    select=2,
    reference=None,
    kind=6,
    weak=False,
    section=None,
):
    """One ordinary section, one definition and optional external reference."""
    section = section or (".text" if code else ".rdata")
    strings = bytearray(4)

    def spelling(s, is_section=False):
        if len(s) <= 8:
            return s.encode("ascii")
        offset = len(strings)
        strings.extend(s.encode("ascii") + b"\0")
        return f"/{offset}".encode() if is_section else struct.pack("<II", 0, offset)

    def symbol(s, sec, c, aux=0, typ=0):
        return struct.pack("<8sIhHBB", spelling(s), 0, sec, typ, c, aux)

    symbols = symbol(section, 1, 3, 1) + struct.pack(
        "<IHHIhB3x", len(data), int(bool(reference)), 0, 0, 0, select
    )
    symbols += symbol(name, 1, 2, typ=32 if code else 0)
    rel = b""
    if reference:
        if weak:
            symbols += symbol(reference, 0, 105, 1) + struct.pack("<II10x", 5, 3) + symbol("fallback", 0, 2)
        else:
            symbols += symbol(reference, 0, 2)
        rel = struct.pack("<IIH", 0, 3, kind)
    chars = 0x60501020 if code else 0x40301040
    desc = struct.pack(
        "<8s6IHHI",
        spelling(section, True),
        0,
        0,
        len(data),
        60,
        60 + len(data) if rel else 0,
        0,
        int(bool(rel)),
        0,
        chars,
    )
    head = struct.pack("<HHIIIHH", 0x14C, 1, 0, 60 + len(data) + len(rel), len(symbols) // 18, 0, 0)
    struct.pack_into("<I", strings, 0, len(strings))
    return head + desc + data + rel + symbols + strings


def alias_member(index=2):
    """A VC8 machine-independent weak external and its undefined fallback."""
    header = struct.pack("<HHIIIHH", 0, 1, 0, 60, 3, 0, 0)
    section = struct.pack("<8s28xI", b".drectve", 0xA00)
    weak = struct.pack("<8sIhHBB", b"_f", 0, 0, 0, 105, 1)
    aux = struct.pack("<II10x", index, 3)
    target = struct.pack("<8sIhHBB", b"__f", 0, 0, 0, 2, 0)
    return header + section + weak + aux + target + struct.pack("<I", 4)


class Tests(unittest.TestCase):
    def test_only_linked_weak_aliases_enter_the_crt(self):
        raw = alias_member()
        self.assertTrue(coff.directive_member(raw))
        self.assertTrue(coff.linked_alias(raw, {"_f": 17, "__f": 17}))
        for symbols in ({}, {"_f": 17}, {"__f": 17}, {"_f": 17, "__f": 18}):
            self.assertFalse(coff.linked_alias(raw, symbols))

    def test_weak_alias_rejects_bad_indices_and_machine_independent_code(self):
        with self.assertRaisesRegex(ValueError, "weak fallback index"):
            coff.linked_alias(alias_member(3), {"_f": 17})
        with self.assertRaises(ValueError):
            coff.Object(b"\0\0" + object_file(code=True)[2:])

    def test_crt_format_calls_keep_their_positions_and_kind(self):
        with TemporaryDirectory() as tmp, patch.object(historical_crt, "FORMAT_USERS", {"Fog/log": 1}):
            cache = Path(tmp)
            before = cache / "obj/Fog/log.obj"
            before.parent.mkdir(parents=True)
            ordered = cache / "log.obj"
            other = cache / "other/log.obj"
            other.parent.mkdir()
            other.write_bytes(object_file(code=True))
            raw = object_file(code=True, data=bytes(8), reference="_vsnprintf", kind=0x14)
            before.write_bytes(raw)
            ordered.write_bytes(raw)
            historical_crt.verify_format_users([other, ordered], cache)
            with self.assertRaisesRegex(ValueError, "call sites"):
                historical_crt.verify_format_users([other], cache)
            obj = coff.Object(raw)
            obj.put(obj.uint(obj.text[1] + 24), 4)
            ordered.write_bytes(obj.data)
            with self.assertRaisesRegex(ValueError, "call sites"):
                historical_crt.verify_format_users([ordered], cache)
            wrong_kind = object_file(code=True, reference="_vsnprintf", kind=6)
            before.write_bytes(wrong_kind)
            ordered.write_bytes(wrong_kind)
            with self.assertRaisesRegex(ValueError, "call sites"):
                historical_crt.verify_format_users([ordered], cache)

    def test_archive_output_refuses_invalid_data_and_preserves_existing_files(self):
        with TemporaryDirectory() as folder:
            directory = Path(folder)
            target = directory / "Game.exe"
            with self.assertRaisesRegex(ValueError, "published 1.14d"):
                recover_archive.export_exact(directory, bytes(verify_release.SIGNED_LENGTH))
            self.assertFalse(target.exists())
            target.write_bytes(b"other data")
            with self.assertRaisesRegex(ValueError, "published 1.14d"):
                recover_archive.export_exact(directory, b"truncated")
            self.assertEqual(target.read_bytes(), b"other data")

    def test_archive_checksum_handles_carry_and_spans(self):
        chunks = [b"\xff\xff", b"\xff\xff", bytes(4), b"\x01\0"]
        self.assertEqual(verify_release.pe_checksum(chunks), 11)
        self.assertEqual(verify_release.pe_checksum([b"".join(chunks)]), 11)
        with self.assertRaisesRegex(ValueError, "odd span"):
            verify_release.pe_checksum([b"x"])

    def test_archive_checks_reject_wrong_inputs_before_extraction(self):
        with TemporaryDirectory() as folder:
            archive = Path(folder) / "test.bin"
            archive.write_bytes(bytes(6343200))
            with self.assertRaisesRegex(ValueError, "published LODPatch"):
                verify_release.release_records(archive, Path(folder) / "absent.exe", Path(folder))
        for data in (b"", bytes(verify_release.SIGNED_LENGTH)):
            with self.assertRaisesRegex(ValueError, "published 1.14d"):
                verify_release.check_known_release(data)

    def test_only_measured_types_may_have_zero_padding(self):
        left = False, b"data\0", []
        right = False, b"data\0\0", []
        self.assertTrue(contributions.same_definition("??_R0name", left, right))
        self.assertFalse(contributions.same_definition("unknown", left, right))
        self.assertFalse(contributions.same_definition("??_C@_value", left, (False, bytes(8), [])))
        self.assertFalse(contributions.same_definition("??_R0name", left, (False, b"data" + bytes(5), [])))

    def test_owner_and_donor_relocations(self):
        a = object_file("owner", b"\x00" * 4, reference="external_owner", code=True)
        b = object_file("additional_value", reference="external_data", section=".rdata$table")
        merged = coff.Object(contributions.attach(a, b))
        self.assertEqual(merged.code(), coff.Object(a).code())
        names = []
        for h in merged.headers:
            ((offset, index, kind),) = contributions.relocation_list(merged, h)
            self.assertEqual((offset, kind), (0, 6))
            names.append(merged.name(merged.table + 18 * index))
        self.assertEqual(names, ["external_owner", "external_data"])
        self.assertEqual(merged.name(merged.table + 6 * 18), "additional_value")
        self.assertIn(b".rdata$table\0", merged.data[merged.table + 18 * merged.count :])
        self.assertEqual(struct.unpack_from("<h", merged.data, merged.table + 6 * 18 + 12)[0], 2)

    def test_weak_fallback_index(self):
        merged = coff.Object(
            contributions.attach(object_file("owner"), object_file(reference="weak", weak=True))
        )
        (pos,) = [i for i, _, _, _, c, _ in merged.symbols() if c == 105]
        self.assertEqual(merged.name(pos), "weak")
        self.assertEqual(merged.name(merged.table + 18 * merged.uint(pos + 18)), "fallback")

    def test_duplicate_code_or_reference_must_agree(self):
        a = object_file(code=True, reference="first")
        self.assertEqual(contributions.attach(a, a), a)
        for b in (
            object_file(code=True, reference="second"),
            object_file(code=True, reference="first", data=b"\x01\x02\x03\x04\x00"),
            object_file(code=True, reference="first", select=1),
            object_file(code=True, reference="first", kind=20),
        ):
            with self.assertRaises(ValueError):
                contributions.attach(a, b, allow_comdat=True)

    def test_only_templates_may_supply_code(self):
        a = object_file("owner")
        b = object_file("compiled", b"\xc3", code=True)
        with self.assertRaisesRegex(ValueError, "Unexpected code"):
            contributions.attach(a, b)
        self.assertEqual(coff.Object(contributions.attach(a, b, allow_comdat=True)).code(), [b"\xc3"])

    def test_bad_relocation_bounds_or_kind(self):
        for b in (object_file(reference="bad", kind=1), object_file(reference="bad", data=b"\x01")):
            with self.assertRaisesRegex(ValueError, "relocation"):
                contributions.attach(object_file("owner"), b)
        bad = bytearray(object_file(reference="bad"))
        struct.pack_into("<I", bad, 68, 65535)
        with self.assertRaisesRegex(ValueError, "relocation"):
            contributions.attach(object_file("owner"), bad)

    def test_only_expected_table_offsets(self):
        original = coff.Object(object_file("f", code=True, reference="table", data=b"\x74\0\0\0"))
        other = coff.Object(object_file("_f", code=True, reference="_bl_order", data=bytes(4)))
        pair = {1: ("f", 1, "_f")}
        targets = dict(historical_zlib.targets(original, other, pair))
        self.assertEqual(targets[("_bl_order", False)], ("table", 116, 2))
        for modified in (
            object_file("_f", code=True, reference="_bl_order", data=b"\x01\0\0\0"),
            object_file("_f", code=True, reference="_bl_order", data=bytes(4), kind=20),
            object_file("_f", code=True, reference="_bl_order", data=bytes(5)),
            object_file("_f", code=True, reference="_crc_table", data=bytes(4)),
        ):
            with self.assertRaises(ValueError):
                list(historical_zlib.targets(original, coff.Object(modified), pair))

    def test_unverified_inputs_are_rejected_before_use(self):
        with TemporaryDirectory() as d:
            with self.assertRaises(ValueError):
                historical_sdk.verify_inputs(Path(d))
            for name in historical_sdk.DIGESTS:
                (Path(d) / name).write_bytes(b"untrusted input")
            with self.assertRaises(ValueError):
                historical_sdk.verify_inputs(Path(d))


if __name__ == "__main__":
    unittest.main()
