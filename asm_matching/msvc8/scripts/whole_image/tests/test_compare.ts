// Synthetic negative controls. No compiler, oracle, or game files required.

import { afterEach, beforeEach, describe, test } from "node:test";
import assert from "node:assert/strict";
import * as fs from "node:fs";

import * as coff from "../coff.ts";
import * as compare from "../compare.ts";
import * as debug_directory from "../debug_directory.ts";
import * as initialized from "../initialized.ts";
import * as layout from "../layout.ts";
import * as package_resources from "../package_resources.ts";
import * as regions from "../regions.ts";
import * as release_data from "../release_data.ts";
import * as release_interface from "../release_interface.ts";
import * as zerofill from "../zerofill.ts";
import {
  IS_WINDOWS,
  Path,
  PyDict,
  ValueError,
  b,
  bslice,
  eq,
  format,
  mkdtemp,
  patchObject,
  sha256hex,
  sorted,
  struct,
  subprocess,
  sum,
  thisFile,
  withTempDir,
  zip,
} from "../std.ts";
import * as installed_tables from "./installed_tables.ts";
import * as verify from "./verify.ts";

class Sample {
  DIRECTORY_ENTRY_IMPORT: unknown[] = [];
  DIRECTORY_ENTRY_BASERELOC: unknown[] = [];
  sections: unknown[] = [];
  data: Uint8Array;
  offset: number;

  constructor(data: Uint8Array, offset = 32) {
    this.data = data;
    this.offset = offset;
  }

  get_dword_at_rva(rva: number): number | null {
    const block = this.get_data(rva, 4);
    return block.length === 4 ? block.readUInt32LE(0) : null;
  }

  get_data(rva: number, size: number): Buffer {
    return bslice(this.data, rva - 4096, rva - 4096 + size);
  }

  get_offset_from_rva(rva: number): number {
    return this.offset + rva - 4096;
  }
}

/** `with self.assertRaises(ValueError)` / `assertRaisesRegex(ValueError, pattern)` */
function raises(fn: () => unknown, pattern?: RegExp | string, message?: string): void {
  assert.throws(
    () => {
      const result = fn();
      // Generators raise when consumed, as list(...) does in Python.
      if (
        result &&
        typeof (result as any)[Symbol.iterator] === "function" &&
        typeof (result as any).next === "function"
      ) {
        [...(result as Iterable<unknown>)];
      }
    },
    (e: unknown) => {
      if (!(e instanceof ValueError)) return false;
      if (pattern === undefined) return true;
      const re = typeof pattern === "string" ? new RegExp(pattern) : pattern;
      return re.test(e.message);
    },
    message,
  );
}

/** `with patch.dict(d, {key: value}):` */
function patchDict<R>(d: Record<string, unknown>, values: Record<string, unknown>, fn: () => R): R {
  const saved = new Map<string, [boolean, unknown]>();
  for (const k of Object.keys(values)) saved.set(k, [k in d, d[k]]);
  Object.assign(d, values);
  try {
    return fn();
  } finally {
    for (const [k, [had, v]] of saved) {
      if (had) d[k] = v;
      else delete d[k];
    }
  }
}

/** `open(path, "a").write(text)` with text-mode newlines. */
function appendText(path: Path, text: string): void {
  fs.appendFileSync(path.toString(), IS_WINDOWS ? text.replace(/\n/g, "\r\n") : text);
}

function assertMap(actual: Map<unknown, unknown>, expected: [unknown, unknown][]): void {
  assert.ok(eq(actual, new Map(expected)), `${JSON.stringify([...actual])} != ${JSON.stringify(expected)}`);
}

function ns(fields: Record<string, unknown>): any {
  return { ...fields };
}

/** A small PE32 image with a single read-only section and a synthetic tail. */
function sample_release(): [Buffer, Buffer] {
  const image = Buffer.alloc(0x3000);
  const opt = 0x120 + 24;
  struct.pack_into("<I", image, 60, 0x120);
  image.set(b("Rich"), 0x100);
  struct.pack_into("<4sHH", image, 0x120, b("PE\0\0"), 0x14c, 1);
  struct.pack_into("<H", image, opt - 4, 224);
  struct.pack_into("<H", image, opt, 0x10b);
  struct.pack_into("<8s4I", image, opt + 224, b(".rdata"), 0x2000, 0x2d7000, 0x2000, 0x1000);
  struct.pack_into("<II", image, opt + 96, 0x2d7000, 40);
  struct.pack_into("<II", image, opt + 144, 0x2d7100, 28);
  struct.pack_into("<I", image, 0x1100 + 24, 0x1200);
  image.set(b("RSDS"), 0x1200);
  const retail = Buffer.concat([image, Buffer.alloc(6120)]);
  struct.pack_into("<II", retail, opt + 128, image.length, 6120);
  return [retail, image];
}

function copy(data: Uint8Array): Buffer {
  return Buffer.from(data);
}

function inline_chain(root: number | null, storage: number, imported: Buffer | null = null): coff.Object {
  const sections = [b(".text"), b(".text"), b(".text"), b(".data"), b(".debug$S")];
  const relocations = [1, 2, null, root, 0];
  assert.equal(sections.length, relocations.length);
  let raw = Buffer.alloc(20 + 40 * sections.length);
  for (const [j, [name, index]] of zip(sections, relocations).entries()) {
    const h = 20 + 40 * j;
    struct.pack_into("<8s", raw, h, name);
    struct.pack_into("<III", raw, h + 16, 4, raw.length, raw.length + 4);
    struct.pack_into("<H", raw, h + 32, index !== null ? 1 : 0);
    struct.pack_into("<I", raw, h + 36, name.equals(b(".text")) ? 0x20 : 0x40);
    raw = Buffer.concat([raw, Buffer.alloc(4)]);
    if (index !== null) raw = Buffer.concat([raw, struct.pack("<IIH", 0, index, 6)]);
  }
  struct.pack_into("<HHIIIHH", raw, 0, 0x14c, sections.length, 0, raw.length, 4, 0, 0);
  const parts: Buffer[] = [raw];
  for (const [i, name] of [b("outer"), b("inner"), b("leaf")].entries()) {
    parts.push(struct.pack("<8sIhHBB", name, 0, i + 1, 32, storage, 0));
  }
  if (imported === null) parts.push(struct.pack("<8sIhHBB", b("label"), 2, 2, 0, 3, 0));
  else parts.push(struct.pack("<8sIhHBB", imported, 0, 0, 32, 2, 0));
  parts.push(struct.pack("<I", 4));
  return new coff.Object(Buffer.concat(parts));
}

describe("CompareTests", () => {
  let root: Path;
  let sample: Buffer;
  let start: number;
  let left: Sample;
  let map: string;
  let ranges: [number, number, Record<string, string>][];

  beforeEach(() => {
    root = new Path(mkdtemp());
    const data = root.join("evidence");
    data.mkdir();
    data.join("audit.tsv.summary").write_text("Without the C runtime: 1 of 1 functions MATCH (100%), 8 of 8 bytes");
    data.join("dataextent.tsv").touch();
    sample = b("\x90\x78\x56\x34\x12\x00\x00\xc3");
    start = 0x401000;
    left = new Sample(sample);
    map = " 0001:00000000       _sample 00401000 f obj\n";
    ranges = [[start, 8, { start: "00401000", symbol: "_sample", name: "sample" }]];
  });

  afterEach(() => {
    fs.rmSync(root.toString(), { recursive: true, force: true });
  });

  function check(right: Sample, text: string | null = null): any {
    return patchObject(compare.m, "ROOT", root, () =>
      patchObject(compare.m, "game_rows", (() => ranges) as any, () =>
        patchObject(
          compare.m,
          "relocations",
          () => new Set([4097]),
          () => compare.compare_functions(left, right, text === null ? map : text, root.join("functions.tsv")),
        ),
      ),
    );
  }

  test("test_independent_build_directories", () => {
    patchObject(compare.m, "ROOT", root, () => {
      assert.ok(compare.output_directory("second-run").equals(root.join("build-exe/second-run")));
      for (const name of ["", ".", "..", "../output", "x:\\folder", "path/child"]) {
        raises(() => compare.output_directory(name), undefined, name);
      }
    });
  });

  test("test_function_map_comes_from_the_run", () => {
    const header = "start\tend\tname\ttu\tsymbol\tmethod\tdetail\n";
    root
      .join("evidence/funcmap.tsv")
      .write_text(header + "00401000\t00401008\told\tunit\t_old\tname\t\n00401010\t00401018\tb\tunit\t_b\tname\t\n");
    const out = root.join("build-exe/run");
    patchObject(compare.m, "ROOT", root, () =>
      patchObject(compare.m, "OUTPUT", out, () => {
        raises(() => compare.evidence("funcmap"), "Missing");
        const path = compare.run_table("funcmap");
        path.parent.mkdir(true);
        path.write_text(header + "00401000\t00401008\tnew\tunit\t_new\tname\t\n");
        raises(() => compare.evidence("funcmap"), "00401010");
        appendText(path, "00401010\t00401018\tb\tunit\t_b\tname\t\n");
        assert.deepEqual(
          compare.evidence("funcmap").map((r) => r["symbol"]),
          ["_new", "_b"],
        );
      }),
    );
  });

  test("test_non_overlapping_ranges", () => {
    ranges.push([start + 7, 1, ranges[0][2]]);
    raises(() => check(left), "overlapping");
  });

  test("test_equal_bytes_alone_are_insufficient", () => {
    assert.ok(check(left)["identical"]);
    const position = check(new Sample(sample, 33));
    assert.equal(position["identical"], false);
    assert.equal(position["same_file_positions"], 0);
    for (const mapping of ["", map + map, map.replace("00401000", "00401001")]) {
      assert.equal(check(left, mapping)["identical"], false);
    }
    raises(() => check(new Sample(bslice(sample, 0, -1))), "unavailable");
  });

  test("test_pointer_and_opcode_are_both_counted", () => {
    const data = copy(sample);
    data[1] ^= 1;
    data[4] ^= 1;
    let fields = check(new Sample(data));
    assert.equal(fields["identical"], false);
    assert.equal(fields["different_bytes_in_shared_fixups"], 2);
    assert.equal(fields["same_address_differ_only_in_shared_fixups"], 1);
    data[0] ^= 1;
    fields = check(new Sample(data));
    assert.equal(fields["other_different_bytes_in_same_address_functions"], 1);
    assert.equal(fields["equal_bytes_at_original_addresses"], 5);
    assert.equal(fields["same_address_differ_only_in_shared_fixups"], 0);
  });

  test("test_relocations_distinguish_absence_and_zero", () => {
    const first = new Sample(Buffer.alloc(12));
    const second = new Sample(Buffer.concat([b("\0\0\0\0\x01"), Buffer.alloc(7)]));
    assert.ok(
      eq(
        [...compare.fixup_changes(first, second, new Set([4096, 4100]), new Set([4100, 4104]))],
        [
          [4096, 0, null],
          [4100, 0, 1],
          [4104, null, 0],
        ],
      ),
    );
    raises(() => [...compare.fixup_changes(first, second, new Set([4106]), new Set())], "Unreadable");
  });

  test("test_original_offsets_and_both_tails", () => {
    const cert = ns({ VirtualAddress: 12, Size: 2 });
    const header = ns({ SizeOfHeaders: 4, DATA_DIRECTORY: { 4: cert } });
    const section = ns({ Name: b(".text\0\0\0"), PointerToRawData: 4, SizeOfRawData: 8 });
    const pe = ns({ OPTIONAL_HEADER: header, sections: [section] });
    const ref = b("headabcdefghxx");
    const cases: [Buffer, number[]][] = [
      [ref, [0, 0, 0]],
      [bslice(ref, 0, -3), [0, 1, 2]],
      [Buffer.concat([ref, b("xx")]), [0, 0, 0, 2]],
      [b("HeadAbcdefgHx"), [1, 2, 1]],
    ];
    for (const [raw, want] of cases) {
      const totals = compare.file_differences(root, ref, raw, pe);
      assert.deepEqual([...totals.values()], want);
    }
  });

  test("test_detail_partitions_and_catches_new_differences", () => {
    const path = root.join("regions.tsv");
    const rs: [number, number, string, string][] = [
      [5, 7, "B", ""],
      [1, 3, "A", ""],
      [7, 9, "A", "second piece"],
    ];
    const ref = b("0123456789");
    const labels = [...regions.partition(rs, ref.length, 11)];
    const offsets: number[] = [];
    for (const [s, e] of labels) for (let i = s; i < e; i++) offsets.push(i);
    assert.deepEqual(offsets, [...Array(11).keys()]);
    let counts = regions.write(path, ref, b("01x34x67x9"), rs);
    assertMap(counts, [
      [regions.OUTSIDE, 0],
      ["A", 2],
      ["B", 1],
    ]);
    regions.check_layout({ differing_bytes_by_reference_detail: counts }, true);
    for (const data of [b("x123456789"), bslice(ref, 0, -1), Buffer.concat([ref, b("a")])]) {
      counts = regions.write(path, ref, data, rs);
      assert.equal(sum(counts.values()), 1);
      raises(
        () => regions.check_layout({ differing_bytes_by_reference_detail: counts }),
        "Unexpected file differences",
      );
    }
    counts = regions.write(path, ref, bslice(ref, 0, 4), rs);
    assertMap(counts, [
      [regions.OUTSIDE, 2],
      ["B", 2],
      ["A", 2],
    ]);
    for (const invalid of [
      [2, 3],
      [-1, 0],
      [9, 11],
      [1, 1],
    ]) {
      raises(() => regions.write(path, ref, ref, [...rs, [invalid[0], invalid[1], "bad", ""]]), "extent");
    }
  });

  test("test_resource_differences_rejected_in_packaged_build_only", () => {
    for (const label of [regions.INIT_SIZE, regions.RESOURCES]) {
      const report = { differing_bytes_by_reference_detail: { [label]: 1 } };
      regions.check_layout(report);
      raises(() => regions.check_layout(report, true), "Unexpected file differences");
    }
  });

  test("test_sections_are_checked_in_place", () => {
    const l = ns({ sections: [ns({ get_file_offset: () => 0 })] });
    const r = ns({ sections: [ns({ get_file_offset: () => 1 })] });
    assert.equal(compare.same_section_headers(Buffer.alloc(41), Buffer.alloc(41), l, l), true);
    assert.equal(compare.same_section_headers(Buffer.alloc(41), Buffer.alloc(41), l, r), false);
    assert.equal(compare.same_section_headers(Buffer.alloc(41), Buffer.alloc(39), l, l), false);
    assert.equal(
      compare.same_section_headers(Buffer.alloc(41), Buffer.concat([Buffer.alloc(39), b("x\0")]), l, l),
      false,
    );
    const section: Record<string, unknown> = {
      original_offset: 64,
      linked_offset: 64,
      original_rva: 16,
      linked_rva: 16,
      original_size: 8,
      linked_size: 8,
      same_file_offset: 8,
    };
    const report = { sections: { ".data": section } };
    compare.require_exact_sections(report, ".data");
    for (const key of ["linked_offset", "linked_rva", "linked_size", "same_file_offset"]) {
      patchDict(section, { [key]: 0 }, () =>
        raises(() => compare.require_exact_sections(report, ".data"), undefined, key),
      );
    }
  });

  test("test_complete_carve_counts_only_the_declared_ranges", () => {
    const rs: [number, number][] = [
      [4096, 4098],
      [4100, 4104],
    ];
    const count = (raw: Buffer): any =>
      compare.count_ranges(b("__ABCDEFGH"), raw, 4096, 2, 8, rs, root.join("carve.tsv"));
    const changed = count(b("__ABxyEFGH"));
    assert.deepEqual([changed["length"], changed["equal_file_offsets"], changed["exact_at_file_offset"]], [6, 6, 2]);
    const truncated = count(b("__ABCDQF"));
    assert.deepEqual([truncated["equal_file_offsets"], truncated["exact_at_file_offset"]], [3, 1]);
    assert.notEqual(truncated["original_sha256"], truncated["linked_sha256"]);
    rs.push([4103, 4105]);
    raises(() => count(b("__ABCDEFGH")), "Overlapping");
  });

  test("test_repeat_build_accounts_for_all_metadata", () => {
    const image = Buffer.alloc(1024);
    const opt = 64 + 24;
    struct.pack_into("<I4sHH", image, 60, 64, b("PE\0\0"), 0x14c, 1);
    struct.pack_into("<H", image, 64 + 20, 224);
    struct.pack_into("<H", image, opt, 0x10b);
    struct.pack_into("<8s4I", image, opt + 224, b(".rdata"), 512, 0x3000, 512, 512);
    struct.pack_into("<II", image, opt + 96, 0x3000, 40);
    struct.pack_into("<II", image, opt + 144, 0x3100, 28);
    struct.pack_into("<I", image, 768 + 24, 816);
    image.set(b("RSDS"), 816);
    const trial = copy(image);
    assert.equal(verify.repeat_changes(image, image, trial).size, 0);
    for (const p of [opt - 16, opt + 64, 516, 772, 820, 835]) trial[p] += 1;
    const counts = verify.repeat_changes(image, image, trial);
    assert.equal(sum(counts.values()), 6);
    assert.equal(counts.get("PDB GUID"), 2);
    for (const p of [opt - 12, opt + 68, 512, 776, 819, 836, 840, 1023]) {
      const bad = copy(trial);
      bad[p] += 1;
      raises(() => verify.repeat_changes(image, image, bad), "file position", String(p));
    }
    raises(() => verify.repeat_changes(image, image, bslice(image, 0, -1)), "different lengths");
  });

  test("test_raw_resource_layout_and_windows_repacking", () => {
    const sampled = (resource_size: number): [Buffer, any] => {
      const [, data] = sample_release();
      data.set(b("MZ"), 0);
      const opt = 0x138;
      struct.pack_into("<I", data, opt + 92, 16);
      struct.pack_into("<II", data, opt + 112, 0x2d7000, resource_size);
      struct.pack_into("<8sI", data, opt + 224, b(".rsrc"), resource_size);
      return [data, new compare.pefile.PE(copy(data), true)];
    };

    const [staged, before] = sampled(6552);
    const [final, after] = sampled(6536);
    const section = before.sections[0];

    const accepts = (data: Buffer, pe: any) => compare.same_section_headers(final, data, after, pe, true);

    assert.equal(accepts(staged, before), true);
    assert.equal(compare.same_section_headers(final, staged, after, before), false);
    assert.equal(accepts(...sampled(6544)), false);
    package_resources.verify_packaging(staged, final, before, after, section);
    for (const pos of [0x138 + 112, 0x138 + 116, 0x138 + 224 + 8, 0x138 + 224 + 39, 0xfff]) {
      const altered = copy(staged);
      altered[pos] ^= 1;
      const image = new compare.pefile.PE(copy(altered), true);
      raises(() => package_resources.verify_packaging(altered, final, image, after, section), undefined, `pos=${pos}`);
      if ([0x138 + 116, 0x138 + 224 + 8, 0x138 + 224 + 39].includes(pos)) {
        assert.equal(accepts(altered, image), false, `pos=${pos}`);
      }
    }
  });

  test("test_longer_control_record_does_not_exempt_its_padding", () => {
    const [reference, control] = sample_release();
    control.fill(0, 0x100, 0x108);
    struct.pack_into("<4sI", control, 0x108, b("Rich"), 32);
    const delta = verify.packaging_delta(reference, control);
    assert.equal(delta.get("Toolchain record"), 9);
    raises(() => verify.packaging_delta(reference, control, true), "file position 0x100");

    const record = (data: Buffer, end: number) =>
      ns({
        DOS_HEADER: ns({ e_lfanew: 0x120 }),
        parse_rich_header: () => ({ raw_data: bslice(data, 0x80, end), key: bslice(data, end + 4, end + 8) }),
      });

    reference[0x80] = control[0x80] = 1;
    const rs = regions.toolchain_regions(record(reference, 0x100), reference, record(control, 0x108), control);
    assert.ok(eq(rs.next().value!.slice(0, 3), [0x80, 0x108, "Rich header"]));
    assert.ok(eq(rs.next().value!.slice(0, 3), [0x108, 0x110, "Rich header"]));
    control[0x110] = 1;
    raises(() => verify.packaging_delta(reference, control), "file position 0x110");
  });

  test("test_unsigned_file_has_only_declared_differences", () => {
    const [reference, linked] = sample_release();
    for (const i of [0x80, 0x104, 0x128, 0x178, 0x1004, 0x1104, 0x1204, 0x1213]) linked[i] += 1;
    const counts = verify.packaging_delta(reference, linked);
    assert.equal(counts.get("PDB GUID"), 2);
    assert.equal(counts.get("Certificate table"), 6120);
    assert.equal(counts.get("Toolchain record"), 2);
    raises(() => verify.packaging_delta(reference, linked, true), "file position 0x80");
    const clean = copy(linked);
    clean.set(reference.subarray(0x80, 0x108), 0x80);
    const exact = verify.packaging_delta(reference, clean, true);
    assert.equal(exact.has("Toolchain record"), false);
    assert.equal(exact.get("PDB GUID"), 2);
    for (const pos of [0x7f, 0x108, 0x12c, 0x17c, 0x1b8, 0x1200, 0x1214, 0x1218, 0x2fff]) {
      const tampered = copy(linked);
      tampered[pos] += 1;
      raises(() => verify.packaging_delta(reference, tampered), undefined, `pos=${pos}`);
    }
    raises(() => verify.packaging_delta(reference, Buffer.concat([linked, b("\0")])), "certificate tail");
    for (const fields of [
      [
        ["a", 1, 1],
        ["b", 1, 1],
      ],
      [["a", -1, 3]],
      [["b", 1, 2]],
    ] as [string, number, number][][]) {
      raises(() => verify.changed_fields(b("ab"), b("ab"), fields));
    }
  });

  test("test_historical_results_and_controls_share_the_native_and_resource_build", () => {
    for (const variant of ["historical", "with-archive", ""]) {
      const directory = root.join(variant, "packaged");
      assert.ok(verify.build_root(directory).equals(root), variant);
    }
  });

  test("test_earlier_release_is_checked_before_it_is_unpacked", () => {
    const mock = root.join("patch.exe");
    for (const length of [1, 4543816]) {
      mock.write_bytes(Buffer.alloc(length));
      let calls = 0;
      const proc = ((..._args: unknown[]) => {
        calls++;
        return { args: [], returncode: 0, stdout: null, stderr: null };
      }) as typeof subprocess.run;
      patchObject(subprocess, "run", proc, () =>
        raises(() => release_data.read_release(mock, root.join("oracle.exe"), root)),
      );
      assert.equal(calls, 0);
    }
  });

  test("test_compiled_resources_require_a_complete_unique_list", () => {
    const item = (kind: number, name: number, lang: number, payload: Buffer) =>
      Buffer.concat([
        struct.pack("<IIHHHHIHHII", payload.length, 32, 65535, kind, 65535, name, 0, 48, lang, 0, 0),
        payload,
        Buffer.alloc((4 - (payload.length % 4)) % 4),
      ]);

    const head = item(0, 0, 0, b(""));
    const body = item(16, 1, 1033, b("abc"));
    assert.ok(eq(verify.compiled_resources(Buffer.concat([head, body])), new PyDict([[[16, 1, 1033], b("abc")]])));
    for (const raw of [
      b(""),
      body,
      Buffer.concat([head, head]),
      Buffer.concat([head, body, body]),
      Buffer.concat([head, bslice(body, 0, -1)]),
      Buffer.concat([head, bslice(body, 0, 31)]),
    ]) {
      raises(() => verify.compiled_resources(raw));
    }
  });

  test("test_group_preserves_icon_payloads_and_order", () => {
    const head = struct.pack("<HHH", 0, 1, 2);
    const first = struct.pack("<8sIH", b("first"), 3, 11);
    const second = struct.pack("<8sIH", b("second"), 4, 7);
    const parts = new PyDict<[number | null, number | null, number | null], Buffer>([
      [[3, 7, 1033], b("wxyz")],
      [[3, 11, 1033], b("abc")],
    ]);
    const data = Buffer.concat([head, first, second]);
    const result = release_interface.icon_group(parts, data, 1033);
    assert.ok(eq(bslice(result, 0, 6), head));
    assert.ok(eq(bslice(result, 38), b("abcwxyz")));
    assert.deepEqual(struct.unpack_from("<II", result, 14), [3, 38]);
    assert.deepEqual(struct.unpack_from("<II", result, 30), [4, 41]);
    raises(() => release_interface.icon_group(parts, bslice(data, 0, -1), 1033), "icon group");
    parts.set([3, 11, 1033], b("bad length"));
    raises(() => release_interface.icon_group(parts, data, 1033), "size");
  });

  test("test_resource_script_names_three_icon_files", () => {
    const script = '#include <windows.h>\n101 ICON "Game.ico"\n102 ICON "Diablo2.ico"\n103 ICON "Expansion.ico"\n';
    assertMap(release_interface.icon_files(script), [
      [101, "Game.ico"],
      [102, "Diablo2.ico"],
      [103, "Expansion.ico"],
    ]);
    for (const bad of [script.replace("103", "102"), script.replace('"Game.ico"', '"..\\Game.ico"'), ""]) {
      raises(() => release_interface.icon_files(bad), "three icon groups");
    }
  });

  test("test_version_record_must_match_the_source_build", () => {
    const cmake = root.join("cmake/mac-modern.cmake");
    const source = root.join("Source/Fog/Src/ErrorManager.cpp");
    for (const p of [cmake, source]) p.parent.mkdir(true, true);
    cmake.write_text('"-DD2_BUNDLE_BUILD=1.14.3.71"');
    source.write_text('printf("<Game.Build> %s\\n", "' + "ab".repeat(20) + '");');
    const [version, tag] = release_interface.build_id(root);
    assert.deepEqual([version, tag], [[1, 14, 3, 71], "abababa"]);
    const script =
      " FILEVERSION 1,14,3,71\n PRODUCTVERSION 1,14,3,256\n" +
      '    VALUE "FileVersion", "1.14.3.71"\n' +
      '    VALUE "ProductVersion", "1, 14, 3, 257 (abababa)"\n';
    release_interface.check_version(script, version, tag);
    for (const [old, neu] of [
      ["3,71", "3,70"],
      ["3,256", "2,256"],
      ["(abababa)", "(abababb)"],
      ["1.14.3", "1.14.2"],
    ]) {
      raises(() => release_interface.check_version(script.replace(old, neu), version, tag), "disagrees", old);
    }
  });

  test("test_tree_interface_files_agree_with_the_checkout", () => {
    const repo = thisFile(import.meta.url).parents[5];
    const source = repo.join(release_interface.SOURCE);
    const script = source.join("Game.rc").read_text("ascii");
    release_interface.check_version(script, ...release_interface.build_id(repo));
    assert.deepEqual(sorted(release_interface.icon_files(script).keys()), [101, 102, 103]);
    assert.ok(script.includes('1 RT_MANIFEST "Game.manifest"'));
    const manifest = source.join("Game.manifest").read_bytes();
    assert.equal(manifest.length, 86);
    assert.equal(manifest.toString("latin1").split("\r\n").length - 1, 1);
    const lines = source
      .join("Game.def")
      .read_text("ascii")
      .split(/\r\n|[\n\r\x0b\x0c\x1c\x1d\x1e\x85\u2028\u2029]/);
    if (lines.length && lines[lines.length - 1] === "") lines.pop();
    // The objects export all 24 names; LINK numbers them in name order.
    assert.deepEqual(
      lines.filter((line) => !line.startsWith(";")),
      ["NAME Game.exe"],
    );
  });

  test("test_product_records_include_empty_rows_and_padding", () => {
    const [reference, linked] = sample_release();
    const at = 0x2788;
    const row = Buffer.concat([
      Buffer.from("010000000100" + "0b00", "hex"),
      Buffer.alloc(60),
      Buffer.from("01000000" + "36387800" + "6e695700", "hex"),
    ]);
    const data = Buffer.concat([
      b("\x02\0\0\0"),
      b("VD2D"),
      row,
      Buffer.alloc(92),
      b("PX2D"),
      row,
      Buffer.alloc(92 + 6 * 176),
    ]);
    assert.equal(data.length, 1412);
    for (const x of [reference, linked]) x.set(data, at);
    assert.equal(verify.product_records(reference, linked), sha256hex(data));
    for (const i of [at, at + 8, at + 176, at + 1411]) {
      linked[i] ^= 1;
      raises(() => verify.product_records(reference, linked), "product record");
      linked[i] ^= 1;
    }
  });

  test("test_installed_table_join", () => {
    // Use a reference to the second row and alignment 2. Only alignment 1
    // blocks selection. An inert target updates X and leaves Y untouched.
    const data = Buffer.alloc(0x1a8);
    const other = Buffer.alloc(2 * 0x134);
    data[0x18] = 1;
    data[0x4c] = 2;
    other.set(b("\x02\x02"), 0x134 + 5);
    const members = new Map<string, Buffer>([
      ["monstats.bin", Buffer.concat([struct.pack("<I", 1), data])],
      ["monstats.txt", b("Id\tMonStatsEx\tenabled\tnpc\tAlign\nExpansion\nx\tTWO\t1\t\t2\n")],
      ["monstats2.bin", Buffer.concat([struct.pack("<I", 2), other])],
      ["monstats2.txt", b("Id\tisAtt\tinert\none\t\t\ntwo\t1\t1\n")],
    ]);
    const rows = [...installed_tables.records(members)];
    assert.equal(rows.length, 1);
    assert.deepEqual(rows[0].slice(2), [true, false, true]);
    members.set("monstats2.txt", b(members.get("monstats2.txt")!.toString("latin1").replace("two\t1\t1", "two\t1\t0")));
    raises(() => [...installed_tables.records(members)], "fields disagree");
    data.set(b("\xff\xff"), 0x18);
    members.set("monstats.bin", Buffer.concat([struct.pack("<I", 1), data]));
    raises(() => [...installed_tables.records(members)], "MonStatsEx index");
    members.set("monstats.bin", bslice(members.get("monstats.bin")!, 0, -1));
    raises(() => [...installed_tables.records(members)], "row counts");
    const invalid = root.join("fake.mpq");
    invalid.write_bytes(Buffer.alloc(64));
    raises(() => installed_tables.tables(invalid, b(""), b("")), "SHA-256");
  });

  test("test_independent_relocations", () => {
    const image = Buffer.alloc(1024);
    const header = 64;
    const opt = header + 24;
    struct.pack_into("<I4sHH", image, 60, header, b("PE\0\0"), 0x14c, 2);
    struct.pack_into("<H", image, header + 20, 224);
    struct.pack_into("<H", image, opt, 0x10b);
    struct.pack_into("<II", image, opt + 136, 0x7000, 12);
    struct.pack_into("<8s4I", image, opt + 224, b(".text"), 256, 0x1000, 256, 512);
    struct.pack_into("<8s4I", image, opt + 264, b(".reloc"), 256, 0x7000, 256, 768);
    struct.pack_into("<I", image, 518, 0x403902);
    struct.pack_into("<2I2H", image, 768, 0x1000, 12, 0x3006, 0);
    assertMap(verify.read_fixups(image), [[0x1006, 0x403902]]);
    // The page, block size, slot bounds, kind and duplicate check
    // must all hold even if the bytes still fit in the file.
    for (const [off, value] of [
      [768, 4097],
      [772, 0],
      [772, 10],
      [772, 16],
      [776, 0x30fe],
      [776, 0x4006],
      [778, 0x3006],
    ]) {
      const bad = copy(image);
      struct.pack_into("<H", bad, off, value);
      raises(() => verify.read_fixups(bad), undefined, `${off}:${value}`);
    }
  });

  test("test_complete_text_includes_both_sides_of_prebuilt_run", () => {
    const size = 0x1400;
    const pos = 512;
    const rva = 0x2b0000;
    const image = Buffer.alloc(pos + size);
    const opt = 64 + 24;
    struct.pack_into("<I4sHH", image, 60, 64, b("PE\0\0"), 0x14c, 1);
    struct.pack_into("<H", image, 64 + 20, 224);
    struct.pack_into("<H", image, opt, 0x10b);
    struct.pack_into("<I", image, opt + 28, 0x400000);
    struct.pack_into("<8s4I", image, opt + 224, b(".text"), size, rva, size, pos);
    const report = {
      same_section_headers: true,
      sections: {
        ".text": {
          original_rva: rva,
          linked_rva: rva,
          original_size: size,
          linked_size: size,
          original_offset: pos,
          linked_offset: pos,
          same_file_offset: size - 1,
          same_section_offset: size - 1,
        },
      },
      differing_bytes_by_reference_region: { ".text": 1 },
    };
    for (const offset of [0x1b0, 0x1343, 0x1af, 0x1344]) {
      const changed = copy(image);
      changed[pos + offset] = 1;
      if (0x1b0 <= offset && offset < 0x1344) verify.verify_sections(image, changed, report);
      else raises(() => verify.verify_sections(image, changed, report), "outside the prebuilt run");
    }
    raises(() => verify.verify_sections(image, image, report), "section difference count");
    const changed = copy(image);
    changed[opt + 224 + 36] = 1;
    raises(() => verify.verify_sections(image, changed, report), "section headers");
  });

  test("test_archive_rejects_malformed_members", () => {
    const path = root.join("sample.lib");
    const header = Buffer.concat([b("!<arch>\n"), b("explode.obj/".padEnd(48))]);
    const valid = Buffer.concat([header, b("4".padEnd(10)), b("\x60\nabc\0")]);
    path.write_bytes(valid);
    assert.ok(eq([...coff.archive(path)], [["explode.obj", b("abc\0")]]));
    const replace = (data: Buffer, old: string, neu: string) => b(data.toString("latin1").replace(old, neu));
    for (const bad of [
      bslice(valid, 0, -1),
      bslice(valid, 0, 15),
      replace(valid, "\x60", "?"),
      replace(valid, "4 ", "-4"),
      replace(valid, "explode.obj/", "/10         "),
    ]) {
      path.write_bytes(bad);
      raises(() => [...coff.archive(path)]);
    }
  });

  test("test_archive_check_needs_digest_sections_sites_and_all_ranges", () => {
    const archive = { sha256: "a".repeat(64) };
    const sections: Record<string, Record<string, unknown>> = {};
    for (const key of [".text", ".data", ".rsrc", ".reloc"]) sections[key] = { original_size: 8, same_file_offset: 8 };
    const stats: Record<string, any> = {
      sections,
      original_fixup_sites: 2,
      linked_fixup_sites: 2,
      same_fixup_sites_and_values: 2,
      reference_code_ranges: { count: 7, exact_at_file_offset: 7 },
    };
    withTempDir((tmp) => {
      const dest = new Path(tmp).join("packaged");
      dest.parent.join("archive.sha256").write_text(archive.sha256 + "\n", "ascii");
      verify.verify_archive(dest, stats, archive);
      raises(() => verify.verify_archive(dest, stats, { sha256: "b".repeat(64) }), "archive digest");
      for (const section of Object.values(stats.sections) as Record<string, unknown>[]) {
        patchDict(section, { same_file_offset: 7 }, () =>
          raises(() => verify.verify_archive(dest, stats, archive), "differs in"),
        );
      }
      for (const key of ["linked_fixup_sites", "same_fixup_sites_and_values"]) {
        patchDict(stats, { [key]: 1 }, () => raises(() => verify.verify_archive(dest, stats, archive), "relocation"));
      }
      patchDict(stats.reference_code_ranges, { exact_at_file_offset: 6 }, () =>
        raises(() => verify.verify_archive(dest, stats, archive), "census"),
      );
    });
  });

  test("test_archive_control_must_preserve_unrelated_bytes", () => {
    withTempDir((tmp) => {
      const control = new Path(tmp);
      const dest = control.join("archive");
      dest.mkdir();
      const [, image] = sample_release();
      const before = copy(image);
      before.fill(0, 0x100, 0x108);
      struct.pack_into("<4sI", before, 0x108, b("Rich"), 32);
      control.join("Game.exe").write_bytes(before);
      image[0x1001] = image[0x1004] = 1;
      dest.join("Game.exe").write_bytes(image);
      dest
        .join("regions.tsv")
        .write_text(
          "file_start\tfile_end_exclusive\tregion\n" +
            "80\t108\tRich header\n108\t128\tOutside named ranges\n" +
            "1000\t1002\tPKWARE\n1002\t1004\tEmbedded data\n1004\t1005\tRelocations\n",
          "utf-8",
        );
      const changes = verify.compare_control(dest, control);
      assert.equal(changes.get("PKWARE"), 1);
      assert.equal(changes.get("Relocations"), 1);
      assert.equal(changes.get("Rich header"), 9);
      assert.equal(sum(changes.values()), 11);
      for (const pos of [0x110, 0x1003, 0x1005]) {
        const bad = copy(image);
        bad[pos] = 1;
        dest.join("Game.exe").write_bytes(bad);
        raises(() => verify.compare_control(dest, control), `file position ${format(pos, "#x")}`, `pos=${pos}`);
      }
      dest.join("Game.exe").write_bytes(bslice(image, 0, -1));
      raises(() => verify.compare_control(dest, control), "different lengths");
    });
  });

  test("test_path_steps_common_word_and_symmetry", () => {
    const at = 0x6eb3f0;
    const values: number[] = [];
    for (let i = -40; i < 41; i++) values.push(i);
    const steps_blob = struct.pack("<81i", ...values);
    const sizes_blob = Buffer.concat([Buffer.alloc(20), bslice(steps_blob, 0, 4), Buffer.alloc(4)]);

    const inputs = (target: number, steps: Buffer, sizes: Buffer): any[] => [
      ns({ sym: "_gaPathDirectionStepDeltas", target, blob: steps }),
      ns({ sym: "_gaUnitTypeInteractSizes", target: at - 20, blob: sizes }),
    ];

    for (const target of [at, at + 40 * 4]) {
      const pair = inputs(target, steps_blob, sizes_blob);
      initialized.path_steps(pair);
      assert.deepEqual([pair[0].target, pair[0].size], [at, 81 * 4]);
      assert.equal(pair[1].size, 20);
      assert.ok(
        eq(Buffer.concat([pair[1].blob, pair[0].blob]), Buffer.concat([bslice(sizes_blob, 0, 20), steps_blob])),
      );
    }
    const cases: [number, Buffer, Buffer][] = [
      [at + 4, steps_blob, sizes_blob],
      [at, steps_blob, Buffer.alloc(28)],
      [at, bslice(steps_blob, 0, -4), sizes_blob],
      [at, Buffer.concat([bslice(steps_blob, 0, -4), Buffer.alloc(4)]), sizes_blob],
      [at, Buffer.concat([steps_blob, b("x")]), sizes_blob],
      [at, steps_blob, Buffer.concat([sizes_blob, b("x")])],
    ];
    for (const [target, steps, sizes] of cases) raises(() => initialized.path_steps(inputs(target, steps, sizes)));
  });

  test("test_run_datamap_places_a_renamed_table", () => {
    const owner = "Source/D2Game/Monster/Ai/AiThink4";
    const neu =
      "?gaMapAiDirectionHandlers@?1??ExecuteMapAiBehavior@AI@Monster@D2Game@@" +
      "YI_NPAUSGAMEDATA@@PAUD2UnitStrc@@PAUD2AiParamStrc@@@Z@4PAP6I_N012PAUD2PathPosStrc@@@ZA";
    const old = neu.replace("@4PAP6I_N012PAU", "@4PAP6I_N01PAXPAU");
    const table = new PyDict<[string, string], any>([[[owner, old], { address: "00741d74", ours_size: "28" }]]);
    const unique = new Map<string, any[]>([[neu, []]]);
    assert.deepEqual(initialized.addr(owner, neu, table, unique, new Map()), [0, 0]);
    assert.deepEqual(initialized.addr(owner, neu, table, unique, new Map([[neu, 0x741d74]])), [0x741d74, 0]);
    table.set([owner, neu], { address: "00741d78", ours_size: "28" });
    assert.deepEqual(initialized.addr(owner, neu, table, unique, new Map([[neu, 0x741d74]])), [0x741d78, 28]);
  });

  test("test_generated_names_give_their_address", () => {
    const owner = "Source/D2Launch/Src/MainMenus";
    assert.equal(initialized.embedded_address("?INT_0070cb84@@3HA"), 0x70cb84);
    assert.equal(initialized.embedded_address("?gszRegistration_00712b90@LightMap@Draw@D2Client@@3PADA"), 0x712b90);
    assert.equal(initialized.embedded_address("_gaCharTypeFlags"), 0);
    const unique = new Map<string, any[]>([
      ["?INT_0070cb84@@3HA", []],
      ["_FLOAT_006d9108", []],
    ]);
    assert.deepEqual(initialized.addr(owner, "?INT_0070cb84@@3HA", new PyDict(), unique, new Map()), [0x70cb84, 0]);
    assert.deepEqual(initialized.addr(owner, "_FLOAT_006d9108", new PyDict(), unique, new Map(), false), [0, 0]);
  });

  test("test_run_data_audit_pairs_newer_names", () => {
    const tracked = [
      { symbol: "_gOld", address: "006d0000" },
      { symbol: "", address: "006d0004" },
      { symbol: "_gKept", address: "006d0008" },
    ];
    const fresh = [
      { symbol: "_gNew", address: "006d0010" },
      { symbol: "_gKept", address: "006d0020" },
      { symbol: "_gAdded", address: "006d0030" },
      { symbol: "", address: "006d0040" },
    ];
    const rows = patchObject(
      compare.m,
      "renames",
      () => new Map([["gOld", "gNew"]]),
      () =>
        patchObject(compare.m, "evidence", (() => tracked) as any, () =>
          patchObject(compare.m, "run_rows", (() => fresh) as any, () => compare.data_symbols()),
        ),
    );
    assert.deepEqual(
      rows.map((row) => [row["symbol"], row["address"]]),
      [
        ["_gNew", "006d0000"],
        ["", "006d0004"],
        ["_gKept", "006d0008"],
        ["_gAdded", "006d0030"],
      ],
    );
  });

  test("test_storage_requires_distinct_addresses", () => {
    const base = zerofill.BSS_START;

    const piece = (at: number | null, size = 4) => new zerofill.Part("unit", 1, 1, [], 0, size, "_name", at, "data");

    const items = [piece(base + 8), piece(base)];
    const placed = zerofill.plan(items, base, root);
    assert.deepEqual(
      placed.map((p) => p.dest),
      [base, base + 8],
    );
    for (const bad of [
      piece(null),
      piece(base - 4),
      piece(base + 4, 0),
      piece(0x994fff, 2),
      piece(base + 1),
      piece(base),
    ]) {
      raises(() => zerofill.plan([piece(base), bad], base, root));
    }
    raises(() => zerofill.plan([piece(base + 4)], base, root), "Unoccupied");
  });

  test("test_discarded_storage_is_unused", () => {
    const link = ns({ out: root, base: root });
    root.join("parts.tsv").write_text("target\tspan\torder_key\n00701000\t8\t_first\n");
    const item = new zerofill.Part("unit", 1, 1, [[]], 0, 4, "_keep_00401000", null, "data", false, 1);
    raises(() => zerofill.unused_storage(link, [item], []), "unused label");
    item.hits = 0;
    const alias = new zerofill.Part("unit", 1, 1, [[]], 0, 4, "_second", null, "data");
    const audit = [{ tu: "unit", symbol: "_second", section: ".rdata", address: "00701004", kind: "interior" }];
    assert.deepEqual(zerofill.unused_storage(link, [item, alias], audit), []);
    const good = " 0002:00001000       _first 00701000 table.obj\n";
    zerofill.verify_storage_owners(root, good);
    for (const bad of [
      "",
      good.replace("00701000", "00701004"),
      good + good.replace("_first", "_second"),
      good + good.replace("00701000", "00701004"),
    ]) {
      raises(() => zerofill.verify_storage_owners(root, bad));
    }
  });

  test("test_file_change_retires_old_independent_checks", () => {
    const l = root.join("verification.md");
    const r = root.join("compression.json");
    const current = "a".repeat(64);
    l.write_text(`* Local file \`${current}\`\n`);
    r.write_text(`  "linked_sha256": "${current}",\n`);
    const release = root.join("release-check.md");
    const machine = root.join("release-check.json");
    release.write_text(`**Unsigned build SHA-256** \`${current}\`\n`);
    machine.write_text(r.read_text());
    const reports = [l, r, release, machine];
    compare.archive_stale_reports(root, current);
    assert.ok(reports.every((item) => item.exists()));
    compare.archive_stale_reports(root, "b".repeat(64));
    assert.ok(!reports.some((item) => item.exists()));
    for (const old of reports) {
      assert.ok(
        old
          .with_suffix(".previous" + old.suffix)
          .read_text()
          .includes(current),
      );
    }
  });

  test("test_debug_database_identity", () => {
    const page = 1024;
    const data = Buffer.alloc(page * 6);
    data.set(debug_directory.MSF.subarray(0, 32), 0);
    struct.pack_into("<6I", data, 32, page, 1, 6, 20, 0, 1);
    struct.pack_into("<I", data, page, 2);
    struct.pack_into("<5I", data, 2 * page, 2, 100, 28, 3, 4);
    const guid = Buffer.from([...Array(16).keys()]);
    struct.pack_into("<III16s", data, 4 * page, 20000404, 0, 1, guid);
    assert.ok(eq(debug_directory.pdb_identity(data), [guid, 1]));
    for (const [pos, value] of [
      [0, 0],
      [32, 0],
      [40, 3],
      [52, 6],
      [page, 6],
      [2 * page, 9],
      [2 * page + 8, 0],
      [2 * page + 16, 8],
      [4 * page + 8, 0],
    ]) {
      const bad = copy(data);
      struct.pack_into("<I", bad, pos, value);
      raises(() => debug_directory.pdb_identity(bad), undefined, `${pos}:${value}`);
    }

    const other = Buffer.from([...Array(16).keys()].map((x) => x + 16));
    const renamed = debug_directory.with_identity(copy(data), other);
    assert.ok(eq(debug_directory.pdb_identity(renamed), [other, 1]));
    const at = 4 * page + 12;
    assert.ok(eq(Buffer.concat([bslice(renamed, 0, at), guid, bslice(renamed, at + 16)]), data));
    for (const wrong of [Buffer.alloc(16), bslice(other, 0, 15)]) {
      raises(() => debug_directory.with_identity(copy(data), wrong));
    }

    const dest = root.join("layout");
    dest.mkdir();
    debug_directory.fresh_pdb(dest);
    const path = dest.join(debug_directory.PDB);
    path.write_bytes(data);
    const info = ns({ AddressOfRawData: 1 });
    let record = struct.pack("<4s16sI", b("RSDS"), guid, 1);
    const image = ns({ get_data: (_rva: number, _n: number) => record });
    debug_directory.check_pdb(dest, image, info);
    record = Buffer.concat([bslice(record, 0, 4), Buffer.alloc(16), bslice(record, 20)]);
    raises(() => debug_directory.check_pdb(dest, image, info), "CodeView");
    struct.pack_into("<I", data, 4 * page + 8, 2);
    path.write_bytes(data);
    record = struct.pack("<4s16sI", b("RSDS"), guid, 2);
    raises(() => debug_directory.check_pdb(dest, image, info), "fresh");
    debug_directory.fresh_pdb(dest);
    assert.equal(path.exists(), false);
    assert.ok(eq(path.with_suffix(".previous.pdb").read_bytes(), data));
  });

  test("test_headers_follow_the_product_checksum", () => {
    const image = (key: number): Buffer => {
      const raw = Buffer.alloc(0x1400);
      const header = 0x108 + 8 * (((key >> 5) % 3) + 1);
      struct.pack_into("<I", raw, 0x3c, header);
      struct.pack_into("<4sI", raw, 0x100, b("Rich"), key);
      struct.pack_into("<4sH", raw, header, b("PE\0\0"), 0x14c);
      struct.pack_into("<I", raw, header + 84, 0x1000);
      raw.set(b(".text\0\0\0"), header + 248);
      raw.set(b("code"), 0x1000);
      return raw;
    };

    const ref = image(2 << 5);
    assert.deepEqual(compare.product_block(ref), [2 << 5, 0x120]);
    assert.equal(compare.at_reference_headers(ref, ref), ref);
    for (const key of [0, 1 << 5]) {
      const moved = compare.at_reference_headers(ref, image(key));
      assert.ok(
        eq(
          Buffer.concat([bslice(moved, 0, 0x100), bslice(moved, 0x108)]),
          Buffer.concat([bslice(ref, 0, 0x100), bslice(ref, 0x108)]),
        ),
      );
      assert.ok(eq(verify.at_reference_headers(ref, image(key)), moved));
      assert.ok(eq(bslice(compare.at_reference_headers(image(key), ref), 0x108), bslice(image(key), 0x108)));
    }
    const other = image(0);
    struct.pack_into("<I", other, 0x104, 2 << 5);
    raises(() => compare.at_reference_headers(ref, other), "padding");
    const full = image(0);
    full[0xfff] = 1;
    raises(() => compare.at_reference_headers(ref, full), "No room");
  });

  test("test_pe_header_cannot_truncate_a_longer_product_block", () => {
    const [reference, control] = sample_release();
    struct.pack_into("<I", reference, 60, 0x110);
    control.fill(0, 0x100, 0x108);
    struct.pack_into("<4sI", control, 0x110, b("Rich"), 1);
    for (const [name, module] of [
      ["compare", compare],
      ["verify", verify],
    ] as const) {
      raises(() => module.at_reference_headers(reference, control), "No room", name);
    }
  });

  test("test_unused_inline_chain", () => {
    // outer calls inner, which calls leaf. A live reference to a label
    // inside inner must retain both callees even after outer disappears.
    for (const [rootIndex, count] of [
      [null, 3],
      [0, 0],
      [3, 1],
    ] as [number | null, number][]) {
      for (const storage of [2, 3]) {
        const what = `root=${rootIndex}, storage=${storage}`;
        const obj = inline_chain(rootIndex, storage);
        const candidates = storage === 2 ? new Set(["outer", "inner", "leaf"]) : new Set<string>();
        for (const name of layout.shared_references([obj])) candidates.delete(name);
        assert.equal(layout.discard_unused_text(obj, candidates), count, what);
        const discarded = [...obj.text.entries()].filter(([, h]) => obj.uint(h + 36) & 0x800).map(([s]) => s);
        assert.deepEqual(
          discarded,
          [...Array(count).keys()].map((i) => i + 1),
          what,
        );
        assert.ok(eq(obj.code(), obj.original), what);
      }
    }
  });

  test("test_shared_inline_references", () => {
    const obj = inline_chain(null, 2);
    const caller = inline_chain(3, 3, b("inner"));
    const roots = layout.shared_references([obj, caller]);
    assert.ok(eq(roots, new Set(["inner"])));
    assert.ok(eq(layout.shared_references([caller, obj]), roots));
    const candidates = new Set(["outer", "inner", "leaf"]);
    for (const name of roots) candidates.delete(name);
    assert.equal(layout.discard_unused_text(obj, candidates), 1);
    assert.ok(eq(obj.code(), obj.original));

    // A duplicate definition can win COMDAT selection in either object.
    const pair = [inline_chain(null, 2), inline_chain(null, 2)];
    assert.ok(eq(layout.shared_references(pair), new Set(["inner", "leaf"])));
  });

  test("test_tail_uses_the_probe_address", () => {
    for (const shift of [0, 512]) {
      const va = 0x6c9a38 + shift;
      const text =
        ` 0001:002c89f6       ?CRC32Calc@D2Hell@@ ${format(va - 66, "08x")} f a.obj\n` +
        ` 0001:002c8a38       ?StringLength@D2Hell@@ ${format(va, "08x")} f a.obj\n` +
        ` 0001:002c8b00       _extra ${format(va + 32, "08x")} f b.obj\n` +
        " 0001:002ca000 0001H .text$x CODE\n";
      assert.ok(eq(layout.tail_symbols(text), [[va + 32, "_extra", "b.obj"]]));
    }
  });
});
