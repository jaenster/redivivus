// Export the hash-pinned 1.14d image and matching symbols beside the unsigned build.
//
// Local only. The sole permissible executable is the already published,
// independently verified retail image, using the archived release records.
// The build's debug database is saved next to it under the release's debug
// identifier. The unsigned executable, its own PDB and the installed game
// remain intact.

import * as compare from "./compare.ts";
import * as debug_directory from "./debug_directory.ts";
import {
  ArgumentParser,
  Path,
  ValueError,
  bslice,
  bytesEq,
  dumps,
  eq,
  getenv,
  print,
  runMain,
  sha256hex,
  str,
  struct,
  unpack1,
  withTempDir,
} from "./std.ts";
import * as verify from "./tests/verify.ts";
import * as verify_release from "./tests/verify_release.ts";

const DOC = `Export the hash-pinned 1.14d image and matching symbols beside the unsigned build.

Local only. The sole permissible executable is the already published,
independently verified retail image, using the archived release records.
The build's debug database is saved next to it under the release's debug
identifier. The unsigned executable, its own PDB and the installed game
remain intact.
`;

/** The middle dot between the README links. */
const DOT = String.fromCharCode(0xb7);

/** Publish only a complete, verified release. Refuse to replace other files. */
export function export_exact(directory: Path, contents: Buffer): void {
  verify_release.check_known_release(contents);
  const path = directory.join("Game.exe");
  if (path.is_symlink()) throw new ValueError("Unexpected link in the local archive directory");
  if (path.exists()) {
    verify_release.check_known_release(path.read_bytes());
    return;
  }
  withTempDir(
    (temp) => {
      const pending = new Path(temp).join("verified.bin");
      pending.write_bytes(contents);
      verify_release.check_known_release(pending.read_bytes());
      // Windows rename fails if a different file appeared in the meantime.
      pending.rename(path);
    },
    "tmp",
    str(directory),
  );
  verify_release.check_known_release(path.read_bytes());
}

/**
 * Save the build's debug database under the identifier the release records.
 *
 * Every section of the unsigned build equals the release, so its symbols
 * describe the retail addresses. A debugger pairs the two by the GUID and
 * age in the image's CodeView record. Only that GUID changes here, sixteen
 * bytes in the info stream. The PDB of the unsigned build is left as it is.
 */
export function export_symbols(directory: Path, local: Path, image: Buffer): Buffer {
  const start = unpack1(
    [...verify_release.TOOL_FIELDS].filter(([name]: any) => name === "PDB GUID").map(([, pos]: any) => pos - 4),
  ) as number;
  const [marker, guid, age] = struct.unpack_from("<4s16sI", image, start);
  const fresh = local.join(debug_directory.PDB).read_bytes();
  if (!bytesEq(marker, Buffer.from("RSDS", "latin1")) || debug_directory.pdb_identity(fresh)[1] !== age) {
    throw new ValueError("Unexpected CodeView record or PDB age");
  }
  const symbols = debug_directory.with_identity(fresh, guid);
  const at = debug_directory.info_stream(fresh) + 12;
  if (
    !bytesEq(bslice(symbols, 0, at), bslice(fresh, 0, at)) ||
    !bytesEq(bslice(symbols, at + 16), bslice(fresh, at + 16))
  ) {
    throw new ValueError("More than the debug identifier changed");
  }
  const path = directory.join("Game.pdb");
  if (path.is_symlink()) throw new ValueError("Unexpected link in the local archive directory");
  if (path.exists() && !eq(debug_directory.pdb_identity(path.read_bytes()), [guid, age])) {
    throw new ValueError("A different symbol file already exists");
  }
  path.write_bytes(symbols);
  return guid;
}

export function recover(root: Path, original: Path, patch: Path, oracle: Path): void {
  if (!root.parent.equals(compare.m.ROOT.join("build-exe").resolve())) {
    throw new ValueError("Expected an existing run in build-exe");
  }
  const directory = root.join("archival");
  const local = root.join("historical/packaged");
  if (!directory.resolve().equals(directory) || !local.resolve().equals(local)) {
    throw new ValueError("Expected local directories without links");
  }
  directory.mkdir(false, true);
  const [report, checked] = verify_release.check(local, original, patch, oracle);
  export_exact(directory, checked);
  for (const source of [original, local.join("Game.exe")]) {
    if (source.samefile(directory.join("Game.exe")))
      throw new ValueError("Expected separate archival and source files");
  }
  // Use the build's own symbol map to cross-check the final addresses.
  // This is diagnostic metadata, not a symbol file from Blizzard.
  directory.join("Game.map").write_bytes(local.join("Game.map").read_bytes());
  export_symbols(directory, local, checked);
  const actual = compare.compare(directory);
  if (!actual["identical"] || !actual["game"]["identical"] || actual["linked_sha256"] !== verify.GOLD) {
    throw new ValueError("The strict file comparison failed");
  }
  const result = verify.verify(directory, original, root.join("audit/current.tsv"));
  if (!result["identical"]) throw new ValueError("The independent comparison failed");
  if (sha256hex(local.join("Game.exe").read_bytes()) !== report["linked_sha256"]) {
    throw new ValueError("The source build changed during archival verification");
  }
  directory.join("provenance.json").write_text(dumps(report, { indent: 2 }) + "\n", "utf-8");
  directory
    .join("README.md")
    .write_text(
      "# Archival reproduction of Game.exe 1.14d\n\n" +
        "This file reproduces the published release using a verified local VC8 build " +
        "and the original release records. It passed the literal whole-file comparison " +
        "and the independent game function check. It is a local research artifact. " +
        "Keep it out of version control.\n\n" +
        `* Archived image SHA-256 \`${verify.GOLD}\`\n` +
        `* Unsigned build SHA-256 \`${report["linked_sha256"]}\`\n\n` +
        "The compiled image in [historical/packaged](../historical/packaged/verification.md) " +
        "remains unsigned. The earlier link time, PDB identity and Blizzard publisher record " +
        "belong to the archived release. No new signature was created. Game.map is the local " +
        "linker's map. Game.pdb is this build's debug database saved under the release's " +
        "debug identifier, so a debugger loads it for the retail image. The PDB beside the " +
        "unsigned build keeps its own identifier.\n\n" +
        `[Byte sources](../historical/packaged/release-check.md) ${DOT} [Strict comparison](comparison.json) ` +
        `${DOT} [Provenance at export](provenance.json)\n`,
      "utf-8",
    );
  verify.write_summary(directory, result, original);
  print(`Verified archival image ${str(directory.join("Game.exe"))}`);
}

runMain(import.meta.url, () => {
  const parser = new ArgumentParser(DOC);
  parser.add_argument("--root", { type: Path, default: compare.m.OUTPUT, help: "Run with the historical checks" });
  parser.add_argument("--original", { type: Path, required: true, help: "Installed Game.exe 1.14d" });
  parser.add_argument("--patch", { type: Path, required: true, help: "Archive of the published LODPatch_114d.exe" });
  parser.add_argument("--oracle", {
    type: Path,
    default: new Path(getenv("VC8_ORACLE") ?? verify.ROOT.join("zig/zig-out/bin/oracle-zig.exe")),
  });
  const args = parser.parse_args();
  recover(args.root.resolve(), args.original.resolve(), args.patch.resolve(), args.oracle.resolve());
});
