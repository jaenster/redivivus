// Read-only accounting for the one published Game.exe 1.14d release.
//
// Require the installed file, a separately verified Blizzard patch, and a
// finished unsigned local build. Compare the build directly first. Then
// account for archival fields as a separate byte stream. No output executable,
// symbol database or certificate is produced or changed by this check.

import * as debug_directory from "../debug_directory.ts";
import {
  ArgumentParser,
  Path,
  ValueError,
  b,
  bslice,
  bytesEq,
  dumps,
  eq,
  format,
  getenv,
  hashlib,
  loads,
  print,
  runMain,
  sha256hex,
  struct,
  subprocess,
  utcIso,
  uuidBytesLe,
  uuidFromBytesLe,
  withTempDir,
} from "../std.ts";
import * as authenticode from "./authenticode.ts";
import * as verify from "./verify.ts";

// scripts/fetch_reference.sh and evidence/toolchain.md. Use the published
// timestamp, never the user's clock, to check the historical record.
export const PATCH_SHA256 = "5ee5b6f09c338324db14ea3ec03a4b8a9b36e4eea249bb12f1fb592558d6434d";
/** 2016-05-31 19:02:20 UTC, as seconds since the epoch. */
export const LINK_TIME = 1464721340;
export const SIGNED_LENGTH = 3618792;
export const UNSIGNED_LENGTH = 3612672;
export const SIGNED_CONTENT_SHA256 = "39020cd100c5b560fca76471a43d7e0d5106885f223a127319984460576928ff";
export const SIGNATURE_SHA256 = "5cc647ac700a20a26407eec05484ef4b3eee29d23c14ec71a253c3d0237315fb";
export const CERTIFICATE_SIZE = 6120;
export const TOOL_FIELDS: [string, number, number][] = [
  ["PE timestamp", 0x128, 4],
  ["PE checksum", 0x178, 4],
  ["debug timestamp", 0x2cc764, 4],
  ["export timestamp", 0x304534, 4],
  ["PDB GUID", 0x2fff84, 16],
];

const MIDDLE_DOT = String.fromCharCode(0xb7);

export class Records {
  /** The canonical text of the GUID. */
  guid: string;
  signature: Buffer;
  recorded_digest: string;

  constructor(guid: string, signature: Buffer, recorded_digest: string) {
    this.guid = guid;
    this.signature = signature;
    this.recorded_digest = recorded_digest;
    Object.freeze(this);
  }
}

/** uuid.UUID(bytes_le=...).version: None unless the variant is RFC 4122. */
function uuid_version(bytes_le: Uint8Array): number | null {
  return (bytes_le[8] & 0xc0) === 0x80 ? bytes_le[7] >> 4 : null;
}

export function sha256(data: Uint8Array): string {
  return sha256hex(data);
}

export function check_known_release(raw: Uint8Array): void {
  if (raw.length !== SIGNED_LENGTH || sha256(raw) !== verify.GOLD) {
    throw new ValueError("Expected the exact published 1.14d release");
  }
}

/** Authenticate the distribution before reading its member. Keep only typed records. */
export function release_records(patch: Path, oracle: Path, work: Path): Records {
  if (patch.stat().st_size !== 6343200 || sha256(patch.read_bytes()) !== PATCH_SHA256) {
    throw new ValueError("Expected the published LODPatch_114d.exe");
  }
  const raw = withTempDir(
    (temp) => {
      const output = new Path(temp).join("member.bin");
      subprocess.run([oracle.resolve(), "mpq-extract", patch.resolve(), "Game.exe", output.resolve()], {
        check: true,
        cwd: temp,
        timeout: 120,
      });
      return output.read_bytes();
    },
    "tmp",
    work.toString(),
  );
  check_known_release(raw);
  const signed = authenticode.PE.parse(raw);
  if (!signed || signed.verify_signature() !== authenticode.PE.Signature.VERIFICATION_FLAGS.OK) {
    throw new ValueError("The archived PE signature failed its integrity check");
  }
  if (signed.signatures.length !== 1) {
    throw new ValueError(
      signed.signatures.length
        ? "too many values to unpack (expected 1)"
        : "not enough values to unpack (expected 1, got 0)",
    );
  }
  const [signature] = signed.signatures;
  const recorded = Buffer.from(signature.content_info.digest);
  if (recorded.length !== 20 || !bytesEq(recorded, signed.authentihash_sha1)) {
    throw new ValueError("Unexpected signed content digest");
  }
  if (!eq(verify.link_fields(raw), TOOL_FIELDS)) {
    throw new ValueError("Unrecognized release headers");
  }
  for (const [name, pos] of TOOL_FIELDS) {
    if (name.endsWith("timestamp") && struct.unpack_from("<I", raw, pos)[0] !== LINK_TIME) {
      throw new ValueError(`The documented time disagrees with the ${name}`);
    }
  }
  const guid_bytes = bslice(raw, 0x2fff84, 0x2fff94);
  if (uuid_version(guid_bytes) !== 4 || struct.unpack_from("<I", raw, 0x2fff94)[0] !== 1) {
    throw new ValueError("Unexpected original PDB identity");
  }
  // Only the DER value is archival input. Check the containing table and
  // its two zero alignment bytes separately against the measured layout.
  const certificate = bslice(raw, UNSIGNED_LENGTH);
  if (
    !eq(struct.unpack_from("<IHH", certificate), [CERTIFICATE_SIZE, 0x200, 2]) ||
    !bytesEq(bslice(certificate, 8, 10), b("\x30\x82"))
  ) {
    throw new ValueError("Unexpected 1.14d WIN_CERTIFICATE");
  }
  const size = 4 + certificate.readUInt16BE(10);
  const payload = bslice(certificate, 8, 8 + size);
  if (
    size !== 6110 ||
    !bytesEq(bslice(certificate, 8 + size), Buffer.alloc(2)) ||
    sha256(payload) !== SIGNATURE_SHA256
  ) {
    throw new ValueError("Invalid archival signature record");
  }
  return new Records(uuidFromBytesLe(guid_bytes), payload, recorded.toString("hex"));
}

/** The PE checksum over even-length spans. The checksum word pair must be zero. */
export function pe_checksum(parts: Iterable<Uint8Array>): number {
  let total = 0;
  let length = 0;
  for (const data of parts) {
    if (data.length % 2) {
      throw new ValueError("Unexpected odd span in the 1.14d checksum calculation");
    }
    for (let i = 0; i < data.length; i += 2) total += data[i] | (data[i + 1] << 8);
    length += data.length;
  }
  while (total > 0xffff) {
    total = (total & 0xffff) + Math.floor(total / 0x10000);
  }
  return total + length;
}

/** Preserve the unadjusted count, including all of the reference tail. */
export function check_local_file(directory: Path, reference: Buffer, local: Buffer): [Map<string, number>, any] {
  check_known_release(reference);
  if (local.length !== UNSIGNED_LENGTH) {
    throw new ValueError("Expected a complete local unsigned file");
  }
  const differences = verify.packaging_delta(reference, local, true);
  if (!eq(verify.link_fields(local), TOOL_FIELDS)) {
    throw new ValueError("Moved metadata field in local build");
  }
  const times = TOOL_FIELDS.filter(([name]) => name.endsWith("timestamp")).map(
    ([, pos]) => struct.unpack_from("<I", local, pos)[0] as number,
  );
  // LINK stamps the export table before the two headers. A link that
  // crosses a second boundary leaves that stamp one second earlier.
  if (Math.max(...times) - Math.min(...times) > 1) {
    throw new ValueError("Local link timestamps disagree");
  }
  if (
    pe_checksum([bslice(local, 0, 0x178), Buffer.alloc(4), bslice(local, 0x17c)]) !==
    struct.unpack_from("<I", local, 0x178)[0]
  ) {
    throw new ValueError("Local PE checksum is wrong");
  }
  const [local_guid, age] = debug_directory.pdb_identity(directory.join(debug_directory.PDB).read_bytes());
  if (!bytesEq(bslice(local, 0x2fff84, 0x2fff98), struct.pack("<16sI", local_guid, age)) || age !== 1) {
    throw new ValueError("The local debug identifier does not match its PDB");
  }
  const stats = loads(directory.join("comparison.json").read_text("utf-8"));
  let different = 0;
  for (const count of differences.values()) different += count;
  if (
    stats["linked_sha256"] !== sha256(local) ||
    stats["original_sha256"] !== verify.GOLD ||
    stats["equal_file_offsets"] !== reference.length - different ||
    stats["identical"]
  ) {
    throw new ValueError("Stale comparison for the local file");
  }
  verify.check_historical_input(directory, reference, local);
  return [differences, stats];
}

function total_length(parts: Uint8Array[]): number {
  return parts.reduce((n, part) => n + part.length, 0);
}

/**
 * Require every computed span to equal the corresponding installed bytes.
 *
 * The release checksum, directory, table header and alignment are evaluated
 * independently. The original publisher's signature is deliberately the
 * last input considered, after checking the covered content in full.
 */
export function release_comparison(reference: Buffer, local: Buffer, records: Records): [any, Buffer] {
  check_known_release(reference);
  verify.packaging_delta(reference, local, true);
  const time_word = struct.pack("<I", LINK_TIME);
  const guid = uuidBytesLe(records.guid);
  // The 1.14d PE has contiguous file sections and no extra overlay.
  // Exclude only checksum, security directory and trailing table. Match the
  // two standard-library digests against the archived signature and LIEF.
  const contents = [
    bslice(local, 0, 0x128),
    time_word,
    bslice(local, 0x12c, 0x178),
    bslice(local, 0x17c, 0x1b8),
    bslice(local, 0x1c0, 0x2cc764),
    time_word,
    bslice(local, 0x2cc768, 0x2fff84),
    guid,
    bslice(local, 0x2fff94, 0x304534),
    time_word,
    bslice(local, 0x304538),
  ];
  const hash1 = hashlib.sha1();
  const hash256 = hashlib.sha256();
  for (const part of contents) {
    hash1.update(part);
    hash256.update(part);
  }
  if (hash256.hexdigest() !== SIGNED_CONTENT_SHA256 || hash1.hexdigest() !== records.recorded_digest) {
    throw new ValueError("Release identity does not recover the recorded signed digest");
  }
  if (total_length(contents) !== UNSIGNED_LENGTH - 12) {
    throw new ValueError("Incorrect coverage of the original image");
  }
  if (records.signature.length !== 6110 || sha256(records.signature) !== SIGNATURE_SHA256) {
    throw new ValueError("Unrecognized publisher record");
  }

  // The following fields describe only the immutable, hash-pinned retail
  // release. Never apply them to the file or to its real local symbols.
  const header = struct.pack("<IHH", CERTIFICATE_SIZE, 0x200, 2);
  const padding = Buffer.alloc(CERTIFICATE_SIZE - header.length - records.signature.length);
  const security = struct.pack("<II", UNSIGNED_LENGTH, CERTIFICATE_SIZE);
  const spans = [
    ...contents.slice(0, 3),
    Buffer.alloc(4),
    contents[3],
    security,
    ...contents.slice(4),
    header,
    records.signature,
    padding,
  ];
  const checksum = pe_checksum(spans);
  if (checksum !== struct.unpack_from("<I", reference, 0x178)[0]) {
    throw new ValueError("Release checksum is different");
  }
  const digest = hashlib.sha256();
  const checked: Buffer[] = [];
  let pos = 0;
  spans.forEach((span, index) => {
    const part = index === 3 ? struct.pack("<I", checksum) : span;
    if (!bytesEq(bslice(reference, pos, pos + part.length), part)) {
      throw new ValueError(`Different release bytes in span starting at ${format(pos, "#x")}`);
    }
    pos += part.length;
    digest.update(part);
    checked.push(part);
  });
  if (pos !== reference.length || digest.hexdigest() !== verify.GOLD) {
    throw new ValueError("Incorrect full release comparison");
  }
  const report = {
    identical: true,
    bytes_checked: pos,
    different: 0,
    sha256: digest.hexdigest(),
    signed_content_bytes: total_length(contents),
    signed_content_sha1: hash1.hexdigest(),
    signed_content_sha256: hash256.hexdigest(),
    link_time: utcIso(LINK_TIME),
    pdb_guid: records.guid,
    pkcs7_sha256: sha256(records.signature),
    calculated_pe_checksum: checksum,
    bytes_by_source: {
      fresh_build: total_length(contents) - 3 * time_word.length - guid.length,
      documented_link_time_three_times: 3 * time_word.length,
      archived_debug_identifier: guid.length,
      computed_checksum_and_certificate_framing: 4 + security.length + header.length + padding.length,
      archived_publisher_record: records.signature.length,
    },
  };
  // The optional archival exporter can only receive the complete pinned
  // release after every position and the whole SHA-256 have been checked.
  return [report, Buffer.concat(checked)];
}

export function write_report(directory: Path, result: any): void {
  const fresh = result["unsigned_build"];
  const release = result["archival_comparison"];
  const total: number = release["bytes_checked"];
  const sources: number[] = Object.values(release["bytes_by_source"]);
  if (sources.reduce((n, x) => n + x, 0) !== total) {
    throw new ValueError("Incomplete release provenance");
  }
  const n = (x: number) => format(x, ",");
  const rows = [
    "# Game.exe 1.14d release comparison",
    "",
    "| Check | Identical bytes | Differing or missing bytes |",
    "|---|---:|---:|",
    `| Fresh unsigned x86 build | ${n(fresh["equal_file_offsets"])} of ${n(total)} | ` +
      `${n(total - fresh["equal_file_offsets"])} |`,
    `| Read-only comparison with the historical release records | ${n(total)} of ${n(total)} | 0 |`,
    "",
    "The first row compares the files on disk without exclusions. The second uses the local build's " +
      "bytes plus the historical link time, debug identifier and publisher record. It compares every " +
      "byte in sequence, including the entire certificate table. It does not change the executable " +
      "or the PDB, sign any file, or issue a new executable.",
    "",
    `**Full archival SHA-256** \`${release["sha256"]}\``,
    "",
    `**Unsigned build SHA-256** \`${fresh["sha256"]}\``,
    "",
    `[Byte comparison](verification.md) ${MIDDLE_DOT} [Machine-readable results](release-check.json)`,
    "",
    "## Sources of the archived bytes",
    "",
    "| Source | Bytes |",
    "|---|---:|",
    `| Rebuilt file outside release-specific records | ${n(release["bytes_by_source"]["fresh_build"])} |`,
    "| Documented link time, stored three times | 12 |",
    "| Original debug database identifier from the archived update | 16 |",
    "| Recomputed PE checksum, certificate entry, header and padding | 22 |",
    "| Original PKCS #7 record from the archived update | 6,110 |",
    `| **Total** | **${n(total)}** |`,
    "",
    "The byte counts above assign complete fields to their sources. Some individual bytes in those " +
      "fields also happen to agree in the unmodified files. The strict file comparison counts all of them.",
    "",
    `The archived update contained the expected 1.14d member. Its link time agrees with the documented ` +
      `\`${release["link_time"]}\`. The archived PDB identifier is \`${release["pdb_guid"]}\`. ` +
      "The fresh identifier was separately checked against this run's own debug database.",
    "",
    "## Independent checks",
    "",
    `The signed content of the fresh file differs at ${fresh["covered_differences"]} positions. ` +
      `Using the historical time and GUID, all ${n(release["signed_content_bytes"])} bytes covered by ` +
      "[Authenticode](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format#authenticode-pe-image-hash) " +
      "agree before the certificate is considered. The release SHA-1 matches the value in the signed " +
      "record. An independent SHA-256 and the final full-file SHA-256 match as well.",
    "",
    `* Verified distribution SHA-256 \`${PATCH_SHA256}\``,
    `* Original signed-content SHA-1 \`${release["signed_content_sha1"]}\``,
    `* Original signed-content SHA-256 \`${release["signed_content_sha256"]}\``,
    `* PKCS #7 record SHA-256 \`${release["pkcs7_sha256"]}\``,
    `* Calculated release PE checksum \`${format(release["calculated_pe_checksum"], "#010x")}\``,
    "",
    "These are checks of one existing release. A new build cannot independently generate Blizzard's " +
      "historical signature or determine that run's debug identifier from the game code.",
  ];
  directory.join("release-check.json").write_text(dumps(result, { indent: 2 }) + "\n", "utf-8");
  directory.join("release-check.md").write_text(rows.join("\n") + "\n", "utf-8");
}

export function check(directory: Path, original: Path, patch: Path, oracle: Path): [any, Buffer] {
  directory = directory.resolve();
  if (directory.parent.name !== "historical" || directory.name !== "packaged") {
    throw new ValueError("Use the verified historical/packaged directory");
  }
  const source = directory.join("Game.exe");
  if (source.samefile(original)) {
    throw new ValueError("Provide a separate installed 1.14d reference");
  }
  const reference = original.read_bytes();
  const local = source.read_bytes();
  const [differences, stats] = check_local_file(directory, reference, local);
  const [covered, hashes] = verify.signature_check(directory, stats, original);
  let expected = 0;
  for (const [k] of TOOL_FIELDS) if (k !== "PE checksum") expected += differences.get(k) ?? 0;
  if (hashes[0] !== SIGNED_CONTENT_SHA256 || covered !== expected) {
    throw new ValueError("Unexpected signed content ranges");
  }
  const records = release_records(patch, oracle, directory);
  const [release, checked] = release_comparison(reference, local, records);
  // Prove that this check left both executables untouched.
  if (!bytesEq(original.read_bytes(), reference) || !bytesEq(source.read_bytes(), local)) {
    throw new ValueError("Input changed during verification");
  }
  const result = {
    patch_sha256: PATCH_SHA256,
    installed_sha256: verify.GOLD,
    linked_sha256: sha256(local),
    unsigned_build: {
      identical: false,
      sha256: sha256(local),
      equal_file_offsets: stats["equal_file_offsets"],
      differing_or_missing: differences,
      covered_differences: covered,
      signed_content_sha256: hashes[1],
    },
    archival_comparison: release,
  };
  write_report(directory, result);
  const n = (x: number) => format(x, ",");
  print(`Fresh unsigned build: ${n(stats["equal_file_offsets"])}/${n(reference.length)} bytes equal`);
  print(`Read-only release comparison: ${n(release["bytes_checked"])}/${n(reference.length)} bytes equal`);
  print(`Full archival SHA-256 ${release["sha256"]}`);
  return [result, checked];
}

function main(): void {
  const parser = new ArgumentParser(
    "Read-only accounting for the one published Game.exe 1.14d release.\n\n" +
      "Require the installed file, a separately verified Blizzard patch, and a\n" +
      "finished unsigned local build. Compare the build directly first. Then\n" +
      "account for archival fields as a separate byte stream. No output executable,\n" +
      "symbol database or certificate is produced or changed by this check.\n",
  );
  parser.add_argument("directory", { type: Path });
  parser.add_argument("--original", { type: Path, required: true, help: "Separately installed Game.exe 1.14d" });
  parser.add_argument("--patch", { type: Path, required: true, help: "Local, hash-verified LODPatch_114d.exe" });
  parser.add_argument("--oracle", {
    type: Path,
    default: new Path(getenv("VC8_ORACLE") ?? verify.ROOT.join("zig/zig-out/bin/oracle-zig.exe").toString()),
  });
  const options = parser.parse_args();
  check(options.directory, options.original, options.patch, options.oracle);
}

runMain(import.meta.url, main);
