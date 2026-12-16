// Build and verify the complete local x86 experiment in one native VC8 environment.
//
// No downloads. The run ends with the unsigned file from LINK, and beside it
// under archival/ the exact published Game.exe with a matching PDB. Use
// --no-archive to compare the release in memory only. --incremental reuses the
// compiler cache for sources that did not change. No game executable is run.

import * as build from "./build.ts";
import * as compare from "./compare.ts";
import * as historical_sdk from "./historical_sdk.ts";
import {
  ArgumentParser,
  KeyError,
  OS_NAME,
  Path,
  SUPPRESS,
  ValueError,
  environ,
  format,
  getenv,
  here,
  loads,
  print,
  repr,
  runMain,
  sha256hex,
  str,
  subprocess,
} from "./std.ts";

const DOC = `Build and verify the complete local x86 experiment in one native VC8 environment.

No downloads. The run ends with the unsigned file from LINK, and beside it
under archival/ the exact published Game.exe with a matching PDB. Use
--no-archive to compare the release in memory only. --incremental reuses the
compiler cache for sources that did not change. No game executable is run.
`;

export const HERE = here(import.meta.url);

export function run(...cmd: (string | Path)[]): void {
  subprocess.run(cmd, { cwd: build.REPO, check: true });
}

/** Run one of the tools here as its own process, the way Python ran each script. */
export function script(name: string, ...args: (string | Path)[]): void {
  print(`\nRunning ${name}`);
  run(process.execPath, HERE.join(name), ...args);
}

export function audit(out: Path): Path {
  // build.ts mapped and audited the functions after the oracle build.
  // The layout used that map and the datamap the audit wrote.
  const result = checked_path(compare.run_table("current", out));
  const path = result.parent;
  const summary = result.with_suffix(".tsv.summary").read_text("utf-8");
  if (!summary.includes("Without the C runtime: 14887 of 14887 functions MATCH")) {
    throw new ValueError(`Unexpected result of the ordinary object audit in ${str(path)}`);
  }
  return result;
}

export function checked_path(path: Path): Path {
  const resolved = path.resolve();
  if (!resolved.is_file()) throw new ValueError(`Missing local file ${str(resolved)}`);
  return resolved;
}

export function reproduce(options: any): void {
  const out = compare.output_directory(options.run);
  if (out.exists() && !options.from_layout) {
    throw new ValueError(`Use a new run name. Output already exists at ${str(out)}`);
  }
  if (options.from_layout && !out.join("with-archive/packaged/comparison.json").is_file()) {
    throw new ValueError("Expected a complete layout with the archive link for --from-layout");
  }
  if (options.repeat === options.run) throw new ValueError("Use different names for the two runs");
  let repeat: (string | Path)[] = [];
  if (options.repeat) {
    const previous = compare.output_directory(options.repeat).join("historical/packaged");
    checked_path(previous.join("Game.exe"));
    repeat = ["--repeat", previous];
  }
  if (OS_NAME !== "nt" || !["VC8_NATIVE_CL", "VC8_NATIVE_ROOT", "INCLUDE", "LIB"].every((k) => getenv(k))) {
    throw new ValueError("Use the native VC8 environment with the x86 SDK libraries");
  }
  const base: Path = options.inputs.resolve();
  const crt = base.join("kb971090");
  const sdk = base.join("compiler-inputs");
  historical_sdk.verify_inputs(sdk);
  const original = checked_path(options.original);
  if (sha256hex(original.read_bytes()) !== compare.SHA256) throw new ValueError("Expected the installed 1.14d release");
  const oracle = checked_path(options.oracle);
  const library = checked_path(base.join("pkware-dcl-1.11/IMPLODE.LIB"));
  const earlier = checked_path(base.join("patch-inputs/LODPatch_114c.exe"));
  const release = checked_path(base.join("patch-inputs/LODPatch_114d.exe"));
  const mpq = options.tables ? ["--patch", checked_path(options.tables)] : [];
  environ["REDIVIVUS_IMAGE_RUN"] = options.run;
  environ["VC8_ORACLE"] = str(oracle);
  environ["ORACLE_TRANSLATED"] = str(compare.m.ROOT.join("translated"));
  // All compiler calls are serial. Do not regenerate the shared PCH
  // until the run's final native test has completed.
  if (!options.from_layout) {
    script(
      "build.ts",
      "--oracle",
      oracle,
      "--crt-dir",
      crt,
      ...(options.incremental ? [] : ["--force"]),
      "--pkware",
      library,
      "--interface-patch",
      earlier,
    );
  }
  const lib = environ["LIB"];
  if (lib === undefined) throw new KeyError(repr("LIB"));
  environ["LIB"] = str(crt) + ";" + lib;
  script("historical.ts", "--root", out, "--inputs", sdk, "--crt-dir", crt);
  const current = audit(out);
  const checked = out.join("historical/packaged");
  script("compare.ts", checked, "--require-game-identical", "--require-code-identical");
  for (const test of ["test_compare", "test_historical"]) script("tests/" + test + ".ts");
  for (const test of ["test_archive", "test_pkware", "test_compare_bytes"])
    script("tests/" + test + ".ts", "--out", out);
  for (const [test, extra] of [
    ["emulate_pkware", []],
    ["emulate_operands", mpq],
  ] as [string, (string | Path)[]][]) {
    script("tests/" + test + ".ts", "--out", out, "--original", original, "--historical", ...extra);
  }
  script(
    "tests/verify.ts",
    checked,
    "--original",
    original,
    "--audit",
    current,
    "--summary",
    "--authenticode",
    "--library",
    library,
    "--control",
    out.join("packaged"),
    "--interface-patch",
    earlier,
    "--oracle",
    oracle,
    ...repeat,
  );
  const records = ["--original", original, "--patch", release, "--oracle", oracle];
  if (!options.no_archive) {
    script("recover_archive.ts", "--root", out, ...records);
    script(
      "compare.ts",
      out.join("archival"),
      "--require-identical",
      "--require-game-identical",
      "--require-code-identical",
    );
  } else {
    script("tests/verify_release.ts", checked, ...records);
  }
  const result = loads(checked.join("release-check.json").read_text("utf-8"));
  print(`\nUnsigned local image: ${format(result["unsigned_build"]["equal_file_offsets"], ",")} equal file positions`);
  print(`Archival comparison: ${str(result["archival_comparison"]["different"])} differences`);
  print(`Results: ${str(checked.join("release-check.md"))}`);
}

runMain(import.meta.url, () => {
  const parser = new ArgumentParser(DOC);
  parser.add_argument("--run", { required: true, help: "Fresh run name under build-exe" });
  parser.add_argument("--inputs", {
    type: Path,
    default: compare.m.ROOT.join("build-exe/whole-image"),
    help: "Local parent of kb971090, compiler-inputs, pkware-dcl-1.11 and patch-inputs",
  });
  parser.add_argument("--original", { required: true, type: Path, help: "Installed 1.14d Game.exe" });
  parser.add_argument("--tables", {
    type: Path,
    help: "Optional installed patch_d2.mpq for the isolated branch tests",
  });
  parser.add_argument("--oracle", {
    type: Path,
    default: getenv("VC8_ORACLE") ?? compare.m.ROOT.join("zig/zig-out/bin/oracle-zig.exe"),
  });
  parser.add_argument("--repeat", { help: "Earlier independent run name for the repeatability test" });
  parser.add_argument("--from-layout", {
    action: "store_true",
    help: "Use a just-finished build.ts run with its current PCH",
  });
  parser.add_argument("--incremental", { action: "store_true", help: "Recompile only the sources that changed" });
  parser.add_argument("--no-archive", { action: "store_true", help: "Check the release in memory without saving it" });
  parser.add_argument("--save-archive", { action: "store_true", help: SUPPRESS });
  reproduce(parser.parse_args());
});
