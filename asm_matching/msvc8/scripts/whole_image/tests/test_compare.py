"""Synthetic negative controls. No compiler, oracle, or game files required."""

import hashlib
import struct
import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import coff
import compare
import debug_directory
import initialized
import installed_tables
import layout
import package_resources
import regions
import release_data
import release_interface
import verify
import zerofill


class Sample:
    DIRECTORY_ENTRY_IMPORT = ()
    DIRECTORY_ENTRY_BASERELOC = ()
    sections = ()

    def __init__(self, data, offset=32):
        self.data = data
        self.offset = offset

    def get_dword_at_rva(self, rva):
        block = self.get_data(rva, 4)
        return int.from_bytes(block, "little") if len(block) == 4 else None

    def get_data(self, rva, size):
        return self.data[rva - 4096 : rva - 4096 + size]

    def get_offset_from_rva(self, rva):
        return self.offset + rva - 4096


class CompareTests(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        data = self.root / "evidence"
        data.mkdir()
        (data / "audit.tsv.summary").write_text(
            "Without the C runtime: 1 of 1 functions MATCH (100%), 8 of 8 bytes"
        )
        (data / "dataextent.tsv").touch()
        self.sample = b"\x90\x78\x56\x34\x12\x00\x00\xc3"
        self.start = 0x401000
        self.left = Sample(self.sample)
        self.map = " 0001:00000000       _sample 00401000 f obj\n"
        self.ranges = [(self.start, 8, dict(start="00401000", symbol="_sample", name="sample"))]

    def check(self, right, text=None):
        with (
            patch.object(compare, "ROOT", self.root),
            patch.object(compare, "game_rows", return_value=self.ranges),
            patch.object(compare, "relocations", return_value={4097}),
        ):
            return compare.compare_functions(
                self.left, right, self.map if text is None else text, self.root / "functions.tsv"
            )

    def test_independent_build_directories(self):
        with patch.object(compare, "ROOT", self.root):
            self.assertEqual(compare.output_directory("second-run"), self.root / "build-exe/second-run")
            for name in ("", ".", "..", "../output", r"x:\folder", "path/child"):
                with self.assertRaises(ValueError):
                    compare.output_directory(name)

    def test_function_map_comes_from_the_run(self):
        header = "start\tend\tname\ttu\tsymbol\tmethod\tdetail\n"
        (self.root / "evidence/funcmap.tsv").write_text(
            header + "00401000\t00401008\told\tunit\t_old\tname\t\n00401010\t00401018\tb\tunit\t_b\tname\t\n"
        )
        out = self.root / "build-exe/run"
        with patch.object(compare, "ROOT", self.root), patch.object(compare, "OUTPUT", out):
            with self.assertRaisesRegex(ValueError, "Missing"):
                compare.evidence("funcmap")
            path = compare.run_table("funcmap")
            path.parent.mkdir(parents=True)
            path.write_text(header + "00401000\t00401008\tnew\tunit\t_new\tname\t\n")
            with self.assertRaisesRegex(ValueError, "00401010"):
                compare.evidence("funcmap")
            with path.open("a") as f:
                f.write("00401010\t00401018\tb\tunit\t_b\tname\t\n")
            self.assertEqual([r["symbol"] for r in compare.evidence("funcmap")], ["_new", "_b"])

    def test_non_overlapping_ranges(self):
        self.ranges.append((self.start + 7, 1, self.ranges[0][2]))
        with self.assertRaisesRegex(ValueError, "overlapping"):
            self.check(self.left)

    def test_equal_bytes_alone_are_insufficient(self):
        self.assertTrue(self.check(self.left)["identical"])
        position = self.check(Sample(self.sample, offset=33))
        self.assertFalse(position["identical"])
        self.assertEqual(position["same_file_positions"], 0)
        for mapping in ("", self.map + self.map, self.map.replace("00401000", "00401001")):
            self.assertFalse(self.check(self.left, mapping)["identical"])
        with self.assertRaisesRegex(ValueError, "unavailable"):
            self.check(Sample(self.sample[:-1]))

    def test_pointer_and_opcode_are_both_counted(self):
        data = bytearray(self.sample)
        data[1] ^= 1
        data[4] ^= 1
        fields = self.check(Sample(data))
        self.assertFalse(fields["identical"])
        self.assertEqual(fields["different_bytes_in_shared_fixups"], 2)
        self.assertEqual(fields["same_address_differ_only_in_shared_fixups"], 1)
        data[0] ^= 1
        fields = self.check(Sample(data))
        self.assertEqual(fields["other_different_bytes_in_same_address_functions"], 1)
        self.assertEqual(fields["equal_bytes_at_original_addresses"], 5)
        self.assertEqual(fields["same_address_differ_only_in_shared_fixups"], 0)

    def test_relocations_distinguish_absence_and_zero(self):
        first = Sample(bytes(12))
        second = Sample(b"\0\0\0\0\1" + bytes(7))
        self.assertEqual(
            list(compare.fixup_changes(first, second, {4096, 4100}, {4100, 4104})),
            [(4096, 0, None), (4100, 0, 1), (4104, None, 0)],
        )
        with self.assertRaisesRegex(ValueError, "Unreadable"):
            list(compare.fixup_changes(first, second, {4106}, set()))

    def test_original_offsets_and_both_tails(self):
        cert = SimpleNamespace(VirtualAddress=12, Size=2)
        header = SimpleNamespace(SizeOfHeaders=4, DATA_DIRECTORY={4: cert})
        section = SimpleNamespace(Name=b".text\0\0\0", PointerToRawData=4, SizeOfRawData=8)
        pe = SimpleNamespace(OPTIONAL_HEADER=header, sections=[section])
        ref = b"headabcdefghxx"
        for raw, want in [
            (ref, [0, 0, 0]),
            (ref[:-3], [0, 1, 2]),
            (ref + b"xx", [0, 0, 0, 2]),
            (b"HeadAbcdefgHx", [1, 2, 1]),
        ]:
            totals = compare.file_differences(self.root, ref, raw, pe)
            self.assertEqual(list(totals.values()), want)

    def test_detail_partitions_and_catches_new_differences(self):
        path = self.root / "regions.tsv"
        ranges = [(5, 7, "B", ""), (1, 3, "A", ""), (7, 9, "A", "second piece")]
        ref = b"0123456789"
        labels = list(regions.partition(ranges, len(ref), 11))
        offsets = [i for start, end, _, _ in labels for i in range(start, end)]
        self.assertEqual(offsets, list(range(11)))
        counts = regions.write(path, ref, b"01x34x67x9", ranges)
        self.assertEqual(counts, {regions.OUTSIDE: 0, "A": 2, "B": 1})
        regions.check_layout({"differing_bytes_by_reference_detail": counts}, packaged=True)
        for data in (b"x123456789", ref[:-1], ref + b"a"):
            counts = regions.write(path, ref, data, ranges)
            self.assertEqual(sum(counts.values()), 1)
            with self.assertRaisesRegex(ValueError, "Unexpected file differences"):
                regions.check_layout({"differing_bytes_by_reference_detail": counts})
        counts = regions.write(path, ref, ref[:4], ranges)
        self.assertEqual(counts, {regions.OUTSIDE: 2, "B": 2, "A": 2})
        for invalid in [(2, 3), (-1, 0), (9, 11), (1, 1)]:
            with self.assertRaisesRegex(ValueError, "extent"):
                regions.write(path, ref, ref, ranges + [(*invalid, "bad", "")])

    def test_resource_differences_rejected_in_packaged_build_only(self):
        for label in (regions.INIT_SIZE, regions.RESOURCES):
            report = {"differing_bytes_by_reference_detail": {label: 1}}
            regions.check_layout(report)
            with self.assertRaisesRegex(ValueError, "Unexpected file differences"):
                regions.check_layout(report, packaged=True)

    def test_sections_are_checked_in_place(self):
        left = SimpleNamespace(sections=[SimpleNamespace(get_file_offset=lambda: 0)])
        right = SimpleNamespace(sections=[SimpleNamespace(get_file_offset=lambda: 1)])
        self.assertTrue(compare.same_section_headers(bytes(41), bytes(41), left, left))
        self.assertFalse(compare.same_section_headers(bytes(41), bytes(41), left, right))
        self.assertFalse(compare.same_section_headers(bytes(41), bytes(39), left, left))
        self.assertFalse(compare.same_section_headers(bytes(41), bytes(39) + b"x\0", left, left))
        section = dict(
            original_offset=64,
            linked_offset=64,
            original_rva=16,
            linked_rva=16,
            original_size=8,
            linked_size=8,
            same_file_offset=8,
        )
        report = {"sections": {".data": section}}
        compare.require_exact_sections(report, ".data")
        for key in ("linked_offset", "linked_rva", "linked_size", "same_file_offset"):
            with patch.dict(section, {key: 0}):
                with self.assertRaises(ValueError):
                    compare.require_exact_sections(report, ".data")

    def test_complete_carve_counts_only_the_declared_ranges(self):
        ranges = [(4096, 4098), (4100, 4104)]

        def count(raw):
            return compare.count_ranges(b"__ABCDEFGH", raw, 4096, 2, 8, ranges, self.root / "carve.tsv")

        changed = count(b"__ABxyEFGH")
        self.assertEqual(
            (changed["length"], changed["equal_file_offsets"], changed["exact_at_file_offset"]), (6, 6, 2)
        )
        truncated = count(b"__ABCDQF")
        self.assertEqual((truncated["equal_file_offsets"], truncated["exact_at_file_offset"]), (3, 1))
        self.assertNotEqual(truncated["original_sha256"], truncated["linked_sha256"])
        ranges.append((4103, 4105))
        with self.assertRaisesRegex(ValueError, "Overlapping"):
            count(b"__ABCDEFGH")

    def test_repeat_build_accounts_for_all_metadata(self):
        image = bytearray(1024)
        opt = 64 + 24
        struct.pack_into("<I4sHH", image, 60, 64, b"PE\0\0", 0x14C, 1)
        struct.pack_into("<H", image, 64 + 20, 224)
        struct.pack_into("<H", image, opt, 0x10B)
        struct.pack_into("<8s4I", image, opt + 224, b".rdata", 512, 0x3000, 512, 512)
        struct.pack_into("<II", image, opt + 96, 0x3000, 40)
        struct.pack_into("<II", image, opt + 144, 0x3100, 28)
        struct.pack_into("<I", image, 768 + 24, 816)
        image[816:820] = b"RSDS"
        trial = image.copy()
        self.assertEqual(verify.repeat_changes(image, image, trial), {})
        for p in (opt - 16, opt + 64, 516, 772, 820, 835):
            trial[p] += 1
        counts = verify.repeat_changes(image, image, trial)
        self.assertEqual(sum(counts.values()), 6)
        self.assertEqual(counts["PDB GUID"], 2)
        for p in (opt - 12, opt + 68, 512, 776, 819, 836, 840, 1023):
            bad = trial.copy()
            bad[p] += 1
            with self.assertRaisesRegex(ValueError, "file position"):
                verify.repeat_changes(image, image, bad)
        with self.assertRaisesRegex(ValueError, "different lengths"):
            verify.repeat_changes(image, image, image[:-1])

    @staticmethod
    def sample_release():
        """A small PE32 image with a single read-only section and a synthetic tail."""
        image = bytearray(0x3000)
        opt = 0x120 + 24
        struct.pack_into("<I", image, 60, 0x120)
        image[0x100:0x104] = b"Rich"
        struct.pack_into("<4sHH", image, 0x120, b"PE\0\0", 0x14C, 1)
        struct.pack_into("<H", image, opt - 4, 224)
        struct.pack_into("<H", image, opt, 0x10B)
        struct.pack_into("<8s4I", image, opt + 224, b".rdata", 0x2000, 0x2D7000, 0x2000, 0x1000)
        struct.pack_into("<II", image, opt + 96, 0x2D7000, 40)
        struct.pack_into("<II", image, opt + 144, 0x2D7100, 28)
        struct.pack_into("<I", image, 0x1100 + 24, 0x1200)
        image[0x1200:0x1204] = b"RSDS"
        retail = image + bytes(6120)
        struct.pack_into("<II", retail, opt + 128, len(image), 6120)
        return retail, image

    def test_raw_resource_layout_and_windows_repacking(self):
        def sample(resource_size):
            _, data = self.sample_release()
            data[:2] = b"MZ"
            opt = 0x138
            struct.pack_into("<I", data, opt + 92, 16)
            struct.pack_into("<II", data, opt + 112, 0x2D7000, resource_size)
            struct.pack_into("<8sI", data, opt + 224, b".rsrc", resource_size)
            return data, compare.pefile.PE(data=bytes(data), fast_load=True)

        staged, before = sample(6552)
        final, after = sample(6536)
        section = before.sections[0]

        def accepts(data, pe):
            return compare.same_section_headers(final, data, after, pe, before_packaging=True)

        self.assertTrue(accepts(staged, before))
        self.assertFalse(compare.same_section_headers(final, staged, after, before))
        self.assertFalse(accepts(*sample(6544)))
        package_resources.verify_packaging(staged, final, before, after, section)
        for pos in (0x138 + 112, 0x138 + 116, 0x138 + 224 + 8, 0x138 + 224 + 39, 0xFFF):
            altered = staged.copy()
            altered[pos] ^= 1
            image = compare.pefile.PE(data=bytes(altered), fast_load=True)
            with self.subTest(pos=pos), self.assertRaises(ValueError):
                package_resources.verify_packaging(altered, final, image, after, section)
            if pos in (0x138 + 116, 0x138 + 224 + 8, 0x138 + 224 + 39):
                self.assertFalse(accepts(altered, image))

    def test_longer_control_record_does_not_exempt_its_padding(self):
        reference, control = self.sample_release()
        control[0x100:0x108] = bytes(8)
        struct.pack_into("<4sI", control, 0x108, b"Rich", 32)
        delta = verify.packaging_delta(reference, control)
        self.assertEqual(delta["Toolchain record"], 9)
        with self.assertRaisesRegex(ValueError, "file position 0x100"):
            verify.packaging_delta(reference, control, require_toolchain=True)

        def record(data, end):
            return SimpleNamespace(
                DOS_HEADER=SimpleNamespace(e_lfanew=0x120),
                parse_rich_header=lambda: {"raw_data": data[0x80:end], "key": data[end + 4 : end + 8]},
            )

        reference[0x80] = control[0x80] = 1
        ranges = regions.toolchain_regions(
            record(reference, 0x100), reference, record(control, 0x108), control
        )
        self.assertEqual(next(ranges)[:3], (0x80, 0x108, "Rich header"))
        self.assertEqual(next(ranges)[:3], (0x108, 0x110, "Rich header"))
        control[0x110] = 1
        with self.assertRaisesRegex(ValueError, "file position 0x110"):
            verify.packaging_delta(reference, control)

    def test_unsigned_file_has_only_declared_differences(self):
        reference, linked = self.sample_release()
        for i in (0x80, 0x104, 0x128, 0x178, 0x1004, 0x1104, 0x1204, 0x1213):
            linked[i] += 1
        counts = verify.packaging_delta(reference, linked)
        self.assertEqual(counts["PDB GUID"], 2)
        self.assertEqual(counts["Certificate table"], 6120)
        self.assertEqual(counts["Toolchain record"], 2)
        with self.assertRaisesRegex(ValueError, "file position 0x80"):
            verify.packaging_delta(reference, linked, require_toolchain=True)
        clean = linked.copy()
        clean[0x80:0x108] = reference[0x80:0x108]
        exact = verify.packaging_delta(reference, clean, require_toolchain=True)
        self.assertNotIn("Toolchain record", exact)
        self.assertEqual(exact["PDB GUID"], 2)
        for pos in (0x7F, 0x108, 0x12C, 0x17C, 0x1B8, 0x1200, 0x1214, 0x1218, 0x2FFF):
            tampered = linked.copy()
            tampered[pos] += 1
            with self.subTest(pos=pos), self.assertRaises(ValueError):
                verify.packaging_delta(reference, tampered)
        with self.assertRaisesRegex(ValueError, "certificate tail"):
            verify.packaging_delta(reference, linked + b"\0")
        for fields in ([("a", 1, 1), ("b", 1, 1)], [("a", -1, 3)], [("b", 1, 2)]):
            with self.assertRaises(ValueError):
                verify.changed_fields(b"ab", b"ab", fields)

    def test_historical_results_and_controls_share_the_native_and_resource_build(self):
        for variant in ("historical", "with-archive", ""):
            directory = self.root / variant / "packaged"
            self.assertEqual(verify.build_root(directory), self.root)

    def test_earlier_release_is_checked_before_it_is_unpacked(self):
        mock = self.root / "patch.exe"
        for length in (1, 4543816):
            mock.write_bytes(bytes(length))
            with patch.object(release_data.subprocess, "run") as proc, self.assertRaises(ValueError):
                release_data.read_release(mock, self.root / "oracle.exe", self.root)
            proc.assert_not_called()

    def test_compiled_resources_require_a_complete_unique_list(self):
        def item(kind, name, lang, payload):
            return (
                struct.pack("<IIHHHHIHHII", len(payload), 32, 65535, kind, 65535, name, 0, 48, lang, 0, 0)
                + payload
                + bytes(-len(payload) % 4)
            )

        head = item(0, 0, 0, b"")
        body = item(16, 1, 1033, b"abc")
        self.assertEqual(verify.compiled_resources(head + body), {(16, 1, 1033): b"abc"})
        for raw in (b"", body, head + head, head + body * 2, head + body[:-1], head + body[:31]):
            with self.assertRaises(ValueError):
                verify.compiled_resources(raw)

    def test_group_preserves_icon_payloads_and_order(self):
        head = struct.pack("<HHH", 0, 1, 2)
        first = struct.pack("<8sIH", b"first", 3, 11)
        second = struct.pack("<8sIH", b"second", 4, 7)
        parts = {(3, 7, 1033): b"wxyz", (3, 11, 1033): b"abc"}
        data = head + first + second
        result = release_interface.icon_group(parts, data, 1033)
        self.assertEqual(result[:6], head)
        self.assertEqual(result[38:], b"abcwxyz")
        self.assertEqual(struct.unpack_from("<II", result, 14), (3, 38))
        self.assertEqual(struct.unpack_from("<II", result, 30), (4, 41))
        with self.assertRaisesRegex(ValueError, "icon group"):
            release_interface.icon_group(parts, data[:-1], 1033)
        parts[3, 11, 1033] = b"bad length"
        with self.assertRaisesRegex(ValueError, "size"):
            release_interface.icon_group(parts, data, 1033)

    def test_resource_script_names_three_icon_files(self):
        script = (
            '#include <windows.h>\n101 ICON "Game.ico"\n102 ICON "Diablo2.ico"\n103 ICON "Expansion.ico"\n'
        )
        self.assertEqual(
            release_interface.icon_files(script), {101: "Game.ico", 102: "Diablo2.ico", 103: "Expansion.ico"}
        )
        for bad in (script.replace("103", "102"), script.replace('"Game.ico"', '"..\\Game.ico"'), ""):
            with self.assertRaisesRegex(ValueError, "three icon groups"):
                release_interface.icon_files(bad)

    def test_version_record_must_match_the_source_build(self):
        cmake = self.root / "cmake/mac-modern.cmake"
        source = self.root / "Source/Fog/Src/ErrorManager.cpp"
        for p in (cmake, source):
            p.parent.mkdir(parents=True, exist_ok=True)
        cmake.write_text('"-DD2_BUNDLE_BUILD=1.14.3.71"')
        source.write_text('printf("<Game.Build> %s\\n", "' + "ab" * 20 + '");')
        version, tag = release_interface.build_id(self.root)
        self.assertEqual((version, tag), ((1, 14, 3, 71), "abababa"))
        script = (
            " FILEVERSION 1,14,3,71\n PRODUCTVERSION 1,14,3,256\n"
            '    VALUE "FileVersion", "1.14.3.71"\n'
            '    VALUE "ProductVersion", "1, 14, 3, 257 (abababa)"\n'
        )
        release_interface.check_version(script, version, tag)
        for old, new in (
            ("3,71", "3,70"),
            ("3,256", "2,256"),
            ("(abababa)", "(abababb)"),
            ("1.14.3", "1.14.2"),
        ):
            with self.subTest(old=old), self.assertRaisesRegex(ValueError, "disagrees"):
                release_interface.check_version(script.replace(old, new), version, tag)

    def test_tree_interface_files_agree_with_the_checkout(self):
        repo = Path(__file__).resolve().parents[5]
        source = repo / release_interface.SOURCE
        script = (source / "Game.rc").read_text(encoding="ascii")
        release_interface.check_version(script, *release_interface.build_id(repo))
        self.assertEqual(sorted(release_interface.icon_files(script)), [101, 102, 103])
        self.assertIn('1 RT_MANIFEST "Game.manifest"', script)
        manifest = (source / "Game.manifest").read_bytes()
        self.assertEqual(len(manifest), 86)
        self.assertEqual(manifest.count(b"\r\n"), 1)
        lines = (source / "Game.def").read_text(encoding="ascii").splitlines()
        # The objects export all 24 names; LINK numbers them in name order.
        self.assertEqual([line for line in lines if not line.startswith(";")], ["NAME Game.exe"])

    def test_product_records_include_empty_rows_and_padding(self):
        reference, linked = self.sample_release()
        start = 0x2788
        row = bytes.fromhex("01000000 01000b00") + bytes(60) + bytes.fromhex("01000000 36387800 6e695700")
        data = b"\2\0\0\0" + b"VD2D" + row + bytes(92) + b"PX2D" + row + bytes(92 + 6 * 176)
        self.assertEqual(len(data), 1412)
        for buf in (reference, linked):
            buf[start : start + len(data)] = data
        self.assertEqual(verify.product_records(reference, linked), hashlib.sha256(data).hexdigest())
        for i in (start, start + 8, start + 176, start + 1411):
            linked[i] ^= 1
            with self.assertRaisesRegex(ValueError, "product record"):
                verify.product_records(reference, linked)
            linked[i] ^= 1

    def test_installed_table_join(self):
        # Use a reference to the second row and alignment 2. Only alignment 1
        # blocks selection. An inert target updates X and leaves Y untouched.
        data, other = bytearray(0x1A8), bytearray(2 * 0x134)
        data[0x18], data[0x4C] = 1, 2
        other[0x134 + 5 : 0x134 + 7] = b"\x02\x02"
        members = {
            "monstats.bin": struct.pack("<I", 1) + data,
            "monstats.txt": b"Id\tMonStatsEx\tenabled\tnpc\tAlign\nExpansion\nx\tTWO\t1\t\t2\n",
            "monstats2.bin": struct.pack("<I", 2) + other,
            "monstats2.txt": b"Id\tisAtt\tinert\none\t\t\ntwo\t1\t1\n",
        }
        (row,) = installed_tables.records(members)
        self.assertEqual(row[2:], (True, False, True))
        members["monstats2.txt"] = members["monstats2.txt"].replace(b"two\t1\t1", b"two\t1\t0")
        with self.assertRaisesRegex(ValueError, "fields disagree"):
            list(installed_tables.records(members))
        data[0x18:0x1A] = b"\xff\xff"
        members["monstats.bin"] = struct.pack("<I", 1) + data
        with self.assertRaisesRegex(ValueError, "MonStatsEx index"):
            list(installed_tables.records(members))
        members["monstats.bin"] = members["monstats.bin"][:-1]
        with self.assertRaisesRegex(ValueError, "row counts"):
            list(installed_tables.records(members))
        invalid = self.root / "fake.mpq"
        invalid.write_bytes(b"\0" * 64)
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            installed_tables.tables(invalid, b"", b"")

    def test_independent_relocations(self):
        image = bytearray(1024)
        header = 64
        opt = header + 24
        struct.pack_into("<I4sHH", image, 60, header, b"PE\0\0", 0x14C, 2)
        struct.pack_into("<H", image, header + 20, 224)
        struct.pack_into("<H", image, opt, 0x10B)
        struct.pack_into("<II", image, opt + 136, 0x7000, 12)
        struct.pack_into("<8s4I", image, opt + 224, b".text", 256, 0x1000, 256, 512)
        struct.pack_into("<8s4I", image, opt + 264, b".reloc", 256, 0x7000, 256, 768)
        struct.pack_into("<I", image, 518, 0x403902)
        struct.pack_into("<2I2H", image, 768, 0x1000, 12, 0x3006, 0)
        self.assertEqual(verify.read_fixups(image), {0x1006: 0x403902})
        # The page, block size, slot bounds, kind and duplicate check
        # must all hold even if the bytes still fit in the file.
        for off, value in [
            (768, 4097),
            (772, 0),
            (772, 10),
            (772, 16),
            (776, 0x30FE),
            (776, 0x4006),
            (778, 0x3006),
        ]:
            bad = image.copy()
            struct.pack_into("<H", bad, off, value)
            with self.assertRaises(ValueError):
                verify.read_fixups(bad)

    def test_complete_text_includes_both_sides_of_prebuilt_run(self):
        size, pos, rva = 0x1400, 512, 0x2B0000
        image = bytearray(pos + size)
        opt = 64 + 24
        struct.pack_into("<I4sHH", image, 60, 64, b"PE\0\0", 0x14C, 1)
        struct.pack_into("<H", image, 64 + 20, 224)
        struct.pack_into("<H", image, opt, 0x10B)
        struct.pack_into("<I", image, opt + 28, 0x400000)
        struct.pack_into("<8s4I", image, opt + 224, b".text", size, rva, size, pos)
        report = dict(
            same_section_headers=True,
            sections={
                ".text": dict(
                    original_rva=rva,
                    linked_rva=rva,
                    original_size=size,
                    linked_size=size,
                    original_offset=pos,
                    linked_offset=pos,
                    same_file_offset=size - 1,
                    same_section_offset=size - 1,
                )
            },
            differing_bytes_by_reference_region={".text": 1},
        )
        for offset in (0x1B0, 0x1343, 0x1AF, 0x1344):
            changed = image.copy()
            changed[pos + offset] = 1
            if 0x1B0 <= offset < 0x1344:
                verify.verify_sections(image, changed, report)
            else:
                with self.assertRaisesRegex(ValueError, "outside the prebuilt run"):
                    verify.verify_sections(image, changed, report)
        with self.assertRaisesRegex(ValueError, "section difference count"):
            verify.verify_sections(image, image, report)
        changed = image.copy()
        changed[opt + 224 + 36] = 1
        with self.assertRaisesRegex(ValueError, "section headers"):
            verify.verify_sections(image, changed, report)

    def test_archive_rejects_malformed_members(self):
        path = self.root / "sample.lib"
        header = b"!<arch>\n" + b"explode.obj/".ljust(48)
        valid = header + b"4".ljust(10) + b"\x60\nabc\0"
        path.write_bytes(valid)
        self.assertEqual(list(coff.archive(path)), [("explode.obj", b"abc\0")])
        for bad in (
            valid[:-1],
            valid[:15],
            valid.replace(b"\x60", b"?"),
            valid.replace(b"4 ", b"-4"),
            valid.replace(b"explode.obj/", b"/10         "),
        ):
            path.write_bytes(bad)
            with self.assertRaises(ValueError):
                list(coff.archive(path))

    def test_archive_check_needs_digest_sections_sites_and_all_ranges(self):
        archive = {"sha256": "a" * 64}
        stats = {
            "sections": {
                key: dict(original_size=8, same_file_offset=8)
                for key in (".text", ".data", ".rsrc", ".reloc")
            },
            "original_fixup_sites": 2,
            "linked_fixup_sites": 2,
            "same_fixup_sites_and_values": 2,
            "reference_code_ranges": dict(count=7, exact_at_file_offset=7),
        }
        with TemporaryDirectory() as tmp:
            dest = Path(tmp) / "packaged"
            (dest.parent / "archive.sha256").write_text(archive["sha256"] + "\n", encoding="ascii")
            verify.verify_archive(dest, stats, archive)
            with self.assertRaisesRegex(ValueError, "archive digest"):
                verify.verify_archive(dest, stats, {"sha256": "b" * 64})
            for section in stats["sections"].values():
                with patch.dict(section, same_file_offset=7):
                    with self.assertRaisesRegex(ValueError, "differs in"):
                        verify.verify_archive(dest, stats, archive)
            for key in ("linked_fixup_sites", "same_fixup_sites_and_values"):
                with patch.dict(stats, {key: 1}):
                    with self.assertRaisesRegex(ValueError, "relocation"):
                        verify.verify_archive(dest, stats, archive)
            with patch.dict(stats["reference_code_ranges"], exact_at_file_offset=6):
                with self.assertRaisesRegex(ValueError, "census"):
                    verify.verify_archive(dest, stats, archive)

    def test_archive_control_must_preserve_unrelated_bytes(self):
        with TemporaryDirectory() as tmp:
            control = Path(tmp)
            dest = control / "archive"
            dest.mkdir()
            _, image = self.sample_release()
            before = image.copy()
            before[0x100:0x108] = bytes(8)
            struct.pack_into("<4sI", before, 0x108, b"Rich", 32)
            (control / "Game.exe").write_bytes(before)
            image[0x1001] = image[0x1004] = 1
            (dest / "Game.exe").write_bytes(image)
            (dest / "regions.tsv").write_text(
                "file_start\tfile_end_exclusive\tregion\n"
                "80\t108\tRich header\n108\t128\tOutside named ranges\n"
                "1000\t1002\tPKWARE\n1002\t1004\tEmbedded data\n1004\t1005\tRelocations\n",
                encoding="utf-8",
            )
            changes = verify.compare_control(dest, control)
            self.assertEqual(changes["PKWARE"], 1)
            self.assertEqual(changes["Relocations"], 1)
            self.assertEqual(changes["Rich header"], 9)
            self.assertEqual(sum(changes.values()), 11)
            for pos in (0x110, 0x1003, 0x1005):
                bad = image.copy()
                bad[pos] = 1
                (dest / "Game.exe").write_bytes(bad)
                with self.subTest(pos=pos), self.assertRaisesRegex(ValueError, f"file position {pos:#x}"):
                    verify.compare_control(dest, control)
            (dest / "Game.exe").write_bytes(image[:-1])
            with self.assertRaisesRegex(ValueError, "different lengths"):
                verify.compare_control(dest, control)

    def test_path_steps_common_word_and_symmetry(self):
        start = 0x6EB3F0
        steps_blob = struct.pack("<81i", *range(-40, 41))
        sizes_blob = bytes(20) + steps_blob[:4] + bytes(4)

        def inputs(target, steps, sizes):
            return [
                SimpleNamespace(sym="_gaPathDirectionStepDeltas", target=target, blob=steps),
                SimpleNamespace(sym="_gaUnitTypeInteractSizes", target=start - 20, blob=sizes),
            ]

        for target in (start, start + 40 * 4):
            pair = inputs(target, steps_blob, sizes_blob)
            initialized.path_steps(pair)
            self.assertEqual((pair[0].target, pair[0].size), (start, 81 * 4))
            self.assertEqual(pair[1].size, 20)
            self.assertEqual(pair[1].blob + pair[0].blob, sizes_blob[:20] + steps_blob)
        for target, steps, sizes in [
            (start + 4, steps_blob, sizes_blob),
            (start, steps_blob, bytes(28)),
            (start, steps_blob[:-4], sizes_blob),
            (start, steps_blob[:-4] + bytes(4), sizes_blob),
            (start, steps_blob + b"x", sizes_blob),
            (start, steps_blob, sizes_blob + b"x"),
        ]:
            with self.assertRaises(ValueError):
                initialized.path_steps(inputs(target, steps, sizes))

    def test_run_datamap_places_a_renamed_table(self):
        owner = "Source/D2Game/Monster/Ai/AiThink4"
        new = (
            "?gaMapAiDirectionHandlers@?1??ExecuteMapAiBehavior@AI@Monster@D2Game@@"
            "YI_NPAUSGAMEDATA@@PAUD2UnitStrc@@PAUD2AiParamStrc@@@Z@4PAP6I_N012PAUD2PathPosStrc@@@ZA"
        )
        old = new.replace("@4PAP6I_N012PAU", "@4PAP6I_N01PAXPAU")
        table = {(owner, old): {"address": "00741d74", "ours_size": "28"}}
        unique = {new: []}
        self.assertEqual(initialized.addr(owner, new, table, unique, {}), (0, 0))
        self.assertEqual(initialized.addr(owner, new, table, unique, {new: 0x741D74}), (0x741D74, 0))
        table[owner, new] = {"address": "00741d78", "ours_size": "28"}
        self.assertEqual(initialized.addr(owner, new, table, unique, {new: 0x741D74}), (0x741D78, 28))

    def test_generated_names_give_their_address(self):
        owner = "Source/D2Launch/Src/MainMenus"
        self.assertEqual(initialized.embedded_address("?INT_0070cb84@@3HA"), 0x70CB84)
        self.assertEqual(
            initialized.embedded_address("?gszRegistration_00712b90@LightMap@Draw@D2Client@@3PADA"), 0x712B90
        )
        self.assertEqual(initialized.embedded_address("_gaCharTypeFlags"), 0)
        unique = {"?INT_0070cb84@@3HA": [], "_FLOAT_006d9108": []}
        self.assertEqual(initialized.addr(owner, "?INT_0070cb84@@3HA", {}, unique, {}), (0x70CB84, 0))
        self.assertEqual(initialized.addr(owner, "_FLOAT_006d9108", {}, unique, {}, False), (0, 0))

    def test_run_data_audit_pairs_newer_names(self):
        tracked = [
            {"symbol": "_gOld", "address": "006d0000"},
            {"symbol": "", "address": "006d0004"},
            {"symbol": "_gKept", "address": "006d0008"},
        ]
        fresh = [
            {"symbol": "_gNew", "address": "006d0010"},
            {"symbol": "_gKept", "address": "006d0020"},
            {"symbol": "_gAdded", "address": "006d0030"},
            {"symbol": "", "address": "006d0040"},
        ]
        with (
            patch.object(compare, "renames", return_value={"gOld": "gNew"}),
            patch.object(compare, "evidence", return_value=tracked),
            patch.object(compare, "run_rows", return_value=fresh),
        ):
            rows = compare.data_symbols()
        self.assertEqual(
            [(row["symbol"], row["address"]) for row in rows],
            [("_gNew", "006d0000"), ("", "006d0004"), ("_gKept", "006d0008"), ("_gAdded", "006d0030")],
        )

    def test_storage_requires_distinct_addresses(self):
        base = zerofill.BSS_START

        def piece(at, size=4):
            return zerofill.Part("unit", 1, 1, [], 0, size, "_name", at, "data")

        items = [piece(base + 8), piece(base)]
        placed = zerofill.plan(items, base, self.root)
        self.assertEqual([p.dest for p in placed], [base, base + 8])
        for bad in (
            piece(None),
            piece(base - 4),
            piece(base + 4, 0),
            piece(0x994FFF, 2),
            piece(base + 1),
            piece(base),
        ):
            with self.assertRaises(ValueError):
                zerofill.plan([piece(base), bad], base, self.root)
        with self.assertRaisesRegex(ValueError, "Unoccupied"):
            zerofill.plan([piece(base + 4)], base, self.root)

    def test_discarded_storage_is_unused(self):
        link = SimpleNamespace(out=self.root, base=self.root)
        (self.root / "parts.tsv").write_text("target\tspan\torder_key\n00701000\t8\t_first\n")
        item = zerofill.Part("unit", 1, 1, [()], 0, 4, "_keep_00401000", None, "data", hits=1)
        with self.assertRaisesRegex(ValueError, "unused label"):
            zerofill.unused_storage(link, [item], [])
        item.hits = 0
        alias = zerofill.Part("unit", 1, 1, [()], 0, 4, "_second", None, "data")
        audit = [dict(tu="unit", symbol="_second", section=".rdata", address="00701004", kind="interior")]
        self.assertEqual(zerofill.unused_storage(link, [item, alias], audit), [])
        good = " 0002:00001000       _first 00701000 table.obj\n"
        zerofill.verify_storage_owners(self.root, good)
        for bad in (
            "",
            good.replace("00701000", "00701004"),
            good + good.replace("_first", "_second"),
            good + good.replace("00701000", "00701004"),
        ):
            with self.assertRaises(ValueError):
                zerofill.verify_storage_owners(self.root, bad)

    def test_file_change_retires_old_independent_checks(self):
        left = self.root / "verification.md"
        right = self.root / "compression.json"
        current = "a" * 64
        left.write_text(f"* Local file `{current}`\n")
        right.write_text(f'  "linked_sha256": "{current}",\n')
        release = self.root / "release-check.md"
        machine = self.root / "release-check.json"
        release.write_text(f"**Unsigned build SHA-256** `{current}`\n")
        machine.write_text(right.read_text())
        reports = (left, right, release, machine)
        compare.archive_stale_reports(self.root, current)
        self.assertTrue(all(item.exists() for item in reports))
        compare.archive_stale_reports(self.root, "b" * 64)
        self.assertFalse(any(item.exists() for item in reports))
        for old in reports:
            self.assertIn(current, old.with_suffix(".previous" + old.suffix).read_text())

    def test_debug_database_identity(self):
        page = 1024
        data = bytearray(page * 6)
        data[:32] = debug_directory.MSF
        struct.pack_into("<6I", data, 32, page, 1, 6, 20, 0, 1)
        struct.pack_into("<I", data, page, 2)
        struct.pack_into("<5I", data, 2 * page, 2, 100, 28, 3, 4)
        guid = bytes(range(16))
        struct.pack_into("<III16s", data, 4 * page, 20000404, 0, 1, guid)
        self.assertEqual(debug_directory.pdb_identity(data), (guid, 1))
        for pos, value in [
            (0, 0),
            (32, 0),
            (40, 3),
            (52, 6),
            (page, 6),
            (2 * page, 9),
            (2 * page + 8, 0),
            (2 * page + 16, 8),
            (4 * page + 8, 0),
        ]:
            bad = bytearray(data)
            struct.pack_into("<I", bad, pos, value)
            with self.assertRaises(ValueError):
                debug_directory.pdb_identity(bad)

        other = bytes(range(16, 32))
        renamed = debug_directory.with_identity(bytes(data), other)
        self.assertEqual(debug_directory.pdb_identity(renamed), (other, 1))
        at = 4 * page + 12
        self.assertEqual(renamed[:at] + guid + renamed[at + 16 :], bytes(data))
        for wrong in (bytes(16), other[:15]):
            with self.assertRaises(ValueError):
                debug_directory.with_identity(bytes(data), wrong)

        dest = self.root / "layout"
        dest.mkdir()
        debug_directory.fresh_pdb(dest)
        path = dest / debug_directory.PDB
        path.write_bytes(data)
        info = SimpleNamespace(AddressOfRawData=1)
        record = struct.pack("<4s16sI", b"RSDS", guid, 1)
        image = SimpleNamespace(get_data=lambda rva, n: record)
        debug_directory.check_pdb(dest, image, info)
        record = record[:4] + bytes(16) + record[20:]
        with self.assertRaisesRegex(ValueError, "CodeView"):
            debug_directory.check_pdb(dest, image, info)
        struct.pack_into("<I", data, 4 * page + 8, 2)
        path.write_bytes(data)
        record = struct.pack("<4s16sI", b"RSDS", guid, 2)
        with self.assertRaisesRegex(ValueError, "fresh"):
            debug_directory.check_pdb(dest, image, info)
        debug_directory.fresh_pdb(dest)
        self.assertFalse(path.exists())
        self.assertEqual(path.with_suffix(".previous.pdb").read_bytes(), data)

    def test_headers_follow_the_product_checksum(self):
        def image(key):
            raw = bytearray(0x1400)
            header = 0x108 + 8 * ((key >> 5) % 3 + 1)
            struct.pack_into("<I", raw, 0x3C, header)
            struct.pack_into("<4sI", raw, 0x100, b"Rich", key)
            struct.pack_into("<4sH", raw, header, b"PE\0\0", 0x14C)
            struct.pack_into("<I", raw, header + 84, 0x1000)
            raw[header + 248 : header + 256] = b".text\0\0\0"
            raw[0x1000:0x1004] = b"code"
            return bytes(raw)

        ref = image(2 << 5)
        self.assertEqual(compare.product_block(ref), (2 << 5, 0x120))
        self.assertIs(compare.at_reference_headers(ref, ref), ref)
        for key in (0, 1 << 5):
            moved = compare.at_reference_headers(ref, image(key))
            self.assertEqual(moved[:0x100] + moved[0x108:], ref[:0x100] + ref[0x108:])
            self.assertEqual(verify.at_reference_headers(ref, image(key)), moved)
            self.assertEqual(compare.at_reference_headers(image(key), ref)[0x108:], image(key)[0x108:])
        other = bytearray(image(0))
        struct.pack_into("<I", other, 0x104, 2 << 5)
        with self.assertRaisesRegex(ValueError, "padding"):
            compare.at_reference_headers(ref, bytes(other))
        full = bytearray(image(0))
        full[0xFFF] = 1
        with self.assertRaisesRegex(ValueError, "No room"):
            compare.at_reference_headers(ref, bytes(full))

    def test_pe_header_cannot_truncate_a_longer_product_block(self):
        reference, control = self.sample_release()
        struct.pack_into("<I", reference, 60, 0x110)
        control[0x100:0x108] = bytes(8)
        struct.pack_into("<4sI", control, 0x110, b"Rich", 1)
        for module in (compare, verify):
            with self.subTest(module=module), self.assertRaisesRegex(ValueError, "No room"):
                module.at_reference_headers(reference, control)

    @staticmethod
    def inline_chain(root, storage, imported=None):
        sections = [b".text", b".text", b".text", b".data", b".debug$S"]
        relocations = [1, 2, None, root, 0]
        raw = bytearray(20 + 40 * len(sections))
        for j, (name, index) in enumerate(zip(sections, relocations, strict=True)):
            h = 20 + 40 * j
            struct.pack_into("<8s", raw, h, name)
            struct.pack_into("<III", raw, h + 16, 4, len(raw), len(raw) + 4)
            struct.pack_into("<H", raw, h + 32, int(index is not None))
            struct.pack_into("<I", raw, h + 36, 0x20 if name == b".text" else 0x40)
            raw.extend(bytes(4))
            if index is not None:
                raw.extend(struct.pack("<IIH", 0, index, 6))
        struct.pack_into("<HHIIIHH", raw, 0, 0x14C, len(sections), 0, len(raw), 4, 0, 0)
        for sec, name in enumerate((b"outer", b"inner", b"leaf"), 1):
            raw.extend(struct.pack("<8sIhHBB", name, 0, sec, 32, storage, 0))
        if imported is None:
            raw.extend(struct.pack("<8sIhHBB", b"label", 2, 2, 0, 3, 0))
        else:
            raw.extend(struct.pack("<8sIhHBB", imported, 0, 0, 32, 2, 0))
        raw.extend(struct.pack("<I", 4))
        return coff.Object(raw)

    def test_unused_inline_chain(self):
        # outer calls inner, which calls leaf. A live reference to a label
        # inside inner must retain both callees even after outer disappears.
        for root, count in ((None, 3), (0, 0), (3, 1)):
            for storage in (2, 3):
                with self.subTest(root=root, storage=storage):
                    obj = self.inline_chain(root, storage)
                    candidates = {"outer", "inner", "leaf"} if storage == 2 else set()
                    candidates -= layout.shared_references([obj])
                    self.assertEqual(layout.discard_unused_text(obj, candidates), count)
                    discarded = [s for s, h in obj.text.items() if obj.uint(h + 36) & 0x800]
                    self.assertEqual(discarded, list(range(1, count + 1)))
                    self.assertEqual(obj.code(), obj.original)

    def test_shared_inline_references(self):
        obj = self.inline_chain(None, 2)
        caller = self.inline_chain(3, 3, b"inner")
        roots = layout.shared_references([obj, caller])
        self.assertEqual(roots, {"inner"})
        self.assertEqual(layout.shared_references([caller, obj]), roots)
        self.assertEqual(layout.discard_unused_text(obj, {"outer", "inner", "leaf"} - roots), 1)
        self.assertEqual(obj.code(), obj.original)

        # A duplicate definition can win COMDAT selection in either object.
        pair = [self.inline_chain(None, 2), self.inline_chain(None, 2)]
        self.assertEqual(layout.shared_references(pair), {"inner", "leaf"})

    def test_tail_uses_the_probe_address(self):
        for shift in (0, 512):
            va = 0x6C9A38 + shift
            text = (
                f" 0001:002c89f6       ?CRC32Calc@D2Hell@@ {va - 66:08x} f a.obj\n"
                f" 0001:002c8a38       ?StringLength@D2Hell@@ {va:08x} f a.obj\n"
                f" 0001:002c8b00       _extra {va + 32:08x} f b.obj\n"
                " 0001:002ca000 0001H .text$x CODE\n"
            )
            self.assertEqual(layout.tail_symbols(text), [(va + 32, "_extra", "b.obj")])


if __name__ == "__main__":
    unittest.main()
