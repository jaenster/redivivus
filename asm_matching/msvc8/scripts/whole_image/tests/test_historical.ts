// Small synthetic COFF fixtures. No VC8 installation or game required.

import assert from "node:assert/strict";
import { test } from "node:test";

import * as coff from "../coff.ts";
import * as contributions from "../contributions.ts";
import * as historical_crt from "../historical_crt.ts";
import * as historical_sdk from "../historical_sdk.ts";
import * as historical_zlib from "../historical_zlib.ts";
import * as recover_archive from "../recover_archive.ts";
import { Path, ValueError, b, bytes, concat, patchObject, struct, withTempDir } from "../std.ts";
import * as verify_release from "./verify_release.ts";

interface ObjectOptions {
  name?: string;
  data?: Buffer;
  code?: boolean;
  select?: number;
  reference?: string | null;
  kind?: number;
  weak?: boolean;
  section?: string | null;
}

/** One ordinary section, one definition and optional external reference. */
export function object_file(opts: ObjectOptions = {}): Buffer {
  const name = opts.name ?? "value";
  const data = opts.data ?? b("\x01\x02\x03\x04");
  const code = opts.code ?? false;
  const select = opts.select ?? 2;
  const reference = opts.reference ?? null;
  const kind = opts.kind ?? 6;
  const weak = opts.weak ?? false;
  const section = opts.section || (code ? ".text" : ".rdata");
  let strings: Buffer = Buffer.alloc(4);

  const spelling = (s: string, is_section = false): Buffer => {
    if (s.length <= 8) return Buffer.from(s, "ascii");
    const offset = strings.length;
    strings = concat(strings, Buffer.from(s, "ascii"), bytes(1));
    return is_section ? Buffer.from(`/${offset}`) : struct.pack("<II", 0, offset);
  };

  const symbol = (s: string, sec: number, c: number, aux = 0, typ = 0): Buffer =>
    struct.pack("<8sIhHBB", spelling(s), 0, sec, typ, c, aux);

  let symbols = concat(
    symbol(section, 1, 3, 1),
    struct.pack("<IHHIhB3x", data.length, reference ? 1 : 0, 0, 0, 0, select),
  );
  symbols = concat(symbols, symbol(name, 1, 2, 0, code ? 32 : 0));
  let rel = bytes(0);
  if (reference) {
    if (weak) {
      symbols = concat(symbols, symbol(reference, 0, 105, 1), struct.pack("<II10x", 5, 3), symbol("fallback", 0, 2));
    } else {
      symbols = concat(symbols, symbol(reference, 0, 2));
    }
    rel = struct.pack("<IIH", 0, 3, kind);
  }
  const chars = code ? 0x60501020 : 0x40301040;
  const desc = struct.pack(
    "<8s6IHHI",
    spelling(section, true),
    0,
    0,
    data.length,
    60,
    rel.length ? 60 + data.length : 0,
    0,
    rel.length ? 1 : 0,
    0,
    chars,
  );
  const count = Math.floor(symbols.length / 18);
  const head = struct.pack("<HHIIIHH", 0x14c, 1, 0, 60 + data.length + rel.length, count, 0, 0);
  struct.pack_into("<I", strings, 0, strings.length);
  return concat(head, desc, data, rel, symbols, strings);
}

/** A VC8 machine-independent weak external and its undefined fallback. */
export function alias_member(index = 2): Buffer {
  const header = struct.pack("<HHIIIHH", 0, 1, 0, 60, 3, 0, 0);
  const section = struct.pack("<8s28xI", b(".drectve"), 0xa00);
  const weak = struct.pack("<8sIhHBB", b("_f"), 0, 0, 0, 105, 1);
  const aux = struct.pack("<II10x", index, 3);
  const target = struct.pack("<8sIhHBB", b("__f"), 0, 0, 0, 2, 0);
  return concat(header, section, weak, aux, target, struct.pack("<I", 4));
}

function raisesValue(fn: () => unknown, pattern?: RegExp): void {
  assert.throws(fn, (e: unknown) => e instanceof ValueError && (!pattern || pattern.test(e.message)));
}

const addresses = (o: Record<string, number>) => new Map(Object.entries(o)) as unknown as Map<string, string>;

test("Tests.test_only_linked_weak_aliases_enter_the_crt", () => {
  const raw = alias_member();
  assert.ok(coff.directive_member(raw));
  assert.ok(coff.linked_alias(raw, addresses({ _f: 17, __f: 17 })));
  for (const symbols of [{}, { _f: 17 }, { __f: 17 }, { _f: 17, __f: 18 }] as Record<string, number>[]) {
    assert.ok(!coff.linked_alias(raw, addresses(symbols)));
  }
});

test("Tests.test_weak_alias_rejects_bad_indices_and_machine_independent_code", () => {
  raisesValue(() => coff.linked_alias(alias_member(3), addresses({ _f: 17 })), /weak fallback index/);
  raisesValue(() => new coff.Object(concat(bytes(2), object_file({ code: true }).subarray(2))));
});

test("Tests.test_crt_format_calls_keep_their_positions_and_kind", () => {
  withTempDir((tmp) =>
    patchObject(historical_crt.m, "FORMAT_USERS", new Map([["Fog/log", 1]]), () => {
      const cache = new Path(tmp);
      const before = cache.join("obj/Fog/log.obj");
      before.parent.mkdir(true);
      const ordered = cache.join("log.obj");
      const other = cache.join("other/log.obj");
      other.parent.mkdir();
      other.write_bytes(object_file({ code: true }));
      const raw = object_file({ code: true, data: bytes(8), reference: "_vsnprintf", kind: 0x14 });
      before.write_bytes(raw);
      ordered.write_bytes(raw);
      historical_crt.verify_format_users([String(other), String(ordered)], cache);
      raisesValue(() => historical_crt.verify_format_users([String(other)], cache), /call sites/);
      const obj = new coff.Object(raw);
      obj.put(obj.uint(obj.text.get(1)! + 24), 4);
      ordered.write_bytes(obj.data);
      raisesValue(() => historical_crt.verify_format_users([String(ordered)], cache), /call sites/);
      const wrong_kind = object_file({ code: true, reference: "_vsnprintf", kind: 6 });
      before.write_bytes(wrong_kind);
      ordered.write_bytes(wrong_kind);
      raisesValue(() => historical_crt.verify_format_users([String(ordered)], cache), /call sites/);
    }),
  );
});

test("Tests.test_archive_output_refuses_invalid_data_and_preserves_existing_files", () => {
  withTempDir((folder) => {
    const directory = new Path(folder);
    const target = directory.join("Game.exe");
    raisesValue(() => recover_archive.export_exact(directory, bytes(verify_release.SIGNED_LENGTH)), /published 1\.14d/);
    assert.ok(!target.exists());
    target.write_bytes(b("other data"));
    raisesValue(() => recover_archive.export_exact(directory, b("truncated")), /published 1\.14d/);
    assert.deepEqual(target.read_bytes(), b("other data"));
  });
});

test("Tests.test_archive_checksum_handles_carry_and_spans", () => {
  const chunks = [b("\xff\xff"), b("\xff\xff"), bytes(4), b("\x01\0")];
  assert.equal(verify_release.pe_checksum(chunks), 11);
  assert.equal(verify_release.pe_checksum([concat(...chunks)]), 11);
  raisesValue(() => verify_release.pe_checksum([b("x")]), /odd span/);
});

test("Tests.test_archive_checks_reject_wrong_inputs_before_extraction", () => {
  withTempDir((folder) => {
    const archive = new Path(folder).join("test.bin");
    archive.write_bytes(bytes(6343200));
    raisesValue(
      () => verify_release.release_records(archive, new Path(folder).join("absent.exe"), new Path(folder)),
      /published LODPatch/,
    );
  });
  for (const data of [bytes(0), bytes(verify_release.SIGNED_LENGTH)]) {
    raisesValue(() => verify_release.check_known_release(data), /published 1\.14d/);
  }
});

test("Tests.test_only_measured_types_may_have_zero_padding", () => {
  const left: contributions.Contents = [false, b("data\0"), []];
  const right: contributions.Contents = [false, b("data\0\0"), []];
  assert.ok(contributions.same_definition("??_R0name", left, right));
  assert.ok(!contributions.same_definition("unknown", left, right));
  assert.ok(!contributions.same_definition("??_C@_value", left, [false, bytes(8), []]));
  assert.ok(!contributions.same_definition("??_R0name", left, [false, concat(b("data"), bytes(5)), []]));
});

test("Tests.test_owner_and_donor_relocations", () => {
  const a = object_file({ name: "owner", data: bytes(4), reference: "external_owner", code: true });
  const bb = object_file({ name: "additional_value", reference: "external_data", section: ".rdata$table" });
  const merged = new coff.Object(contributions.attach(a, bb));
  assert.deepEqual(merged.code(), new coff.Object(a).code());
  const names: string[] = [];
  for (const h of merged.headers) {
    const relocs = [...contributions.relocation_list(merged, h)];
    assert.equal(relocs.length, 1);
    const [offset, index, kind] = relocs[0];
    assert.deepEqual([offset, kind], [0, 6]);
    names.push(merged.name(merged.table + 18 * index));
  }
  assert.deepEqual(names, ["external_owner", "external_data"]);
  assert.equal(merged.name(merged.table + 6 * 18), "additional_value");
  assert.ok(merged.data.subarray(merged.table + 18 * merged.count).includes(b(".rdata$table\0")));
  assert.equal(struct.unpack_from("<h", merged.data, merged.table + 6 * 18 + 12)[0], 2);
});

test("Tests.test_weak_fallback_index", () => {
  const merged = new coff.Object(
    contributions.attach(object_file({ name: "owner" }), object_file({ reference: "weak", weak: true })),
  );
  const found = [...merged.symbols()].filter((s) => s[4] === 105).map((s) => s[0]);
  assert.equal(found.length, 1);
  const pos = found[0];
  assert.equal(merged.name(pos), "weak");
  assert.equal(merged.name(merged.table + 18 * merged.uint(pos + 18)), "fallback");
});

test("Tests.test_duplicate_code_or_reference_must_agree", () => {
  const a = object_file({ code: true, reference: "first" });
  assert.deepEqual(contributions.attach(a, a), a);
  for (const bb of [
    object_file({ code: true, reference: "second" }),
    object_file({ code: true, reference: "first", data: b("\x01\x02\x03\x04\x00") }),
    object_file({ code: true, reference: "first", select: 1 }),
    object_file({ code: true, reference: "first", kind: 20 }),
  ]) {
    raisesValue(() => contributions.attach(a, bb, true));
  }
});

test("Tests.test_only_templates_may_supply_code", () => {
  const a = object_file({ name: "owner" });
  const bb = object_file({ name: "compiled", data: b("\xc3"), code: true });
  raisesValue(() => contributions.attach(a, bb), /Unexpected code/);
  assert.deepEqual(new coff.Object(contributions.attach(a, bb, true)).code(), [b("\xc3")]);
});

test("Tests.test_bad_relocation_bounds_or_kind", () => {
  for (const bb of [object_file({ reference: "bad", kind: 1 }), object_file({ reference: "bad", data: b("\x01") })]) {
    raisesValue(() => contributions.attach(object_file({ name: "owner" }), bb), /relocation/);
  }
  const bad = Buffer.from(object_file({ reference: "bad" }));
  struct.pack_into("<I", bad, 68, 65535);
  raisesValue(() => contributions.attach(object_file({ name: "owner" }), bad), /relocation/);
});

test("Tests.test_only_expected_table_offsets", () => {
  const original = new coff.Object(object_file({ name: "f", code: true, reference: "table", data: b("\x74\0\0\0") }));
  const other = new coff.Object(object_file({ name: "_f", code: true, reference: "_bl_order", data: bytes(4) }));
  const pair = new Map([[1, ["f", 1, "_f"]]]) as unknown as Parameters<typeof historical_zlib.targets>[2];
  const targets = new Map([...historical_zlib.targets(original, other, pair)].map(([k, v]) => [k.join("|"), v]));
  assert.deepEqual(targets.get("_bl_order|false"), ["table", 116, 2]);
  for (const modified of [
    object_file({ name: "_f", code: true, reference: "_bl_order", data: b("\x01\0\0\0") }),
    object_file({ name: "_f", code: true, reference: "_bl_order", data: bytes(4), kind: 20 }),
    object_file({ name: "_f", code: true, reference: "_bl_order", data: bytes(5) }),
    object_file({ name: "_f", code: true, reference: "_crc_table", data: bytes(4) }),
  ]) {
    raisesValue(() => [...historical_zlib.targets(original, new coff.Object(modified), pair)]);
  }
});

test("Tests.test_unverified_inputs_are_rejected_before_use", () => {
  withTempDir((d) => {
    raisesValue(() => historical_sdk.verify_inputs(new Path(d)));
    for (const name of historical_sdk.DIGESTS.keys()) new Path(d).join(name).write_bytes(b("untrusted input"));
    raisesValue(() => historical_sdk.verify_inputs(new Path(d)));
  });
});
