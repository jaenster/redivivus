// Relink the complete local VC8 build with the historical tool inputs.
//
// Requires build.ts --pkware ... --interface-patch ... and the same
// compiler cache. The output remains unsigned, with a new local PDB. Only
// comparison functions read the reference file here.

import * as build from "./build.ts";
import * as compare from "./compare.ts";
import * as dcl_archive from "./dcl_archive.ts";
import * as debug_directory from "./debug_directory.ts";
import * as historical_crt from "./historical_crt.ts";
import * as groups from "./historical_groups.ts";
import * as sdk from "./historical_sdk.ts";
import * as zlib from "./historical_zlib.ts";
import * as layout from "./layout.ts";
import * as package_resources from "./package_resources.ts";
import {
  ArgumentParser,
  KeyError,
  OS_NAME,
  Path,
  ValueError,
  bslice,
  bytesEq,
  dumps,
  environ,
  eq,
  format,
  getenv,
  loads,
  print,
  repr,
  runMain,
  sha256hex,
  shutil,
  splitlines,
  str,
  strip,
} from "./std.ts";

const DOC = `Relink the complete local VC8 build with the historical tool inputs.

Requires build.ts --pkware ... --interface-patch ... and the same
compiler cache. The output remains unsigned, with a new local PDB. Only
comparison functions read the reference file here.
`;

/** Items of a report dict, whether it is a Map or a plain object. */
function items(d: any): [string, any][] {
  return d instanceof Map ? [...d.entries()] : Object.entries(d);
}

function len(x: any): number {
  return x instanceof Map || x instanceof Set ? x.size : x.length;
}

export function inputs(root: Path, compiler_inputs: Path, crt: Path): void {
  if (OS_NAME !== "nt" || !getenv("VC8_NATIVE_CL")) throw new ValueError("Use the native VC8 build environment");
  if (!root.parent.equals(compare.m.ROOT.join("build-exe").resolve())) {
    throw new ValueError("Expected an existing local run under build-exe");
  }
  sdk.verify_inputs(compiler_inputs);
  for (const [name, digest] of build.KB971090) {
    if (sha256hex(crt.join(name).read_bytes()) !== digest) throw new ValueError(`Unexpected CRT library ${name}`);
  }
  const tools = loads(root.join("tools.json").read_text("utf-8"));
  const vc = new Path(environ["VC8_NATIVE_CL"] as string).parent;
  for (const name of ["cl.exe", "link.exe"]) {
    if (!Object.hasOwn(tools, name)) throw new KeyError(repr(name));
    if (sha256hex(vc.join(name).read_bytes()) !== tools[name]) {
      throw new ValueError(`Use the same ${name} as the layout build`);
    }
  }
  const base = root.join("with-archive");
  for (const path of [base.join("archive.sha256"), base.join("layout/link.rsp"), root.join("layout/placements.tsv")]) {
    if (!path.is_file()) throw new ValueError(`Missing ${str(path)}. Run build.ts with both optional inputs first`);
  }
  const lib = environ["LIB"];
  if (lib === undefined) throw new KeyError(repr("LIB"));
  environ["LIB"] = str(crt) + ";" + lib;
}

export function check_link(dest: Path, addresses: any): [any, { product: string; build: number; count: number }[]] {
  historical_crt.verify_storage(dest, addresses);
  const raw = dest.join("Game.exe").read_bytes();
  const built = compare.read_pe(raw);
  const [ref, original] = compare.reference();
  if (
    original.DOS_HEADER.e_lfanew !== built.DOS_HEADER.e_lfanew ||
    !bytesEq(bslice(raw, 0, built.DOS_HEADER.e_lfanew), bslice(ref, 0, original.DOS_HEADER.e_lfanew))
  ) {
    throw new ValueError("Different DOS stub or linker record");
  }
  const values: number[] = built.parse_rich_header()["values"];
  if (values.length !== 28 || !eq(values, original.parse_rich_header()["values"])) {
    throw new ValueError("Unexpected product order, build or count");
  }
  debug_directory.verify({ out: dest }, original, built);
  const result = compare.compare(dest);
  layout.verify_result(result, original, built);
  compare.require_exact_sections(result, ".text", ".data", ".reloc");
  if (!eq(compare.relocations(original), compare.relocations(built))) {
    throw new ValueError("Different relocation sites or values");
  }
  const packaged = package_resources.main(dest.parent);
  const changes = new Map<string, number>();
  for (const [name, n] of items(packaged["differing_bytes_by_reference_detail"])) if (n) changes.set(name, n);
  const allowed = new Set(["TimeDateStamp", "PDB identity", "CheckSum", "Certificate directory", "Certificate table"]);
  if ([...changes.keys()].some((name) => !allowed.has(name))) {
    throw new ValueError(`Unexpected residual differences ${repr(changes)}`);
  }
  if (changes.get("Certificate table") !== 6120 || packaged["linked_certificate_bytes"]) {
    throw new ValueError("Expected unsigned output and the exact reference certificate length");
  }
  print(`Verified full code, 14 tool entries, ${format(len(addresses), ",")} variable addresses and all relocations`);
  print("Whole-file differences", changes);
  const records: { product: string; build: number; count: number }[] = [];
  for (let i = 0; i < values.length; i += 2) {
    const tool = values[i];
    records.push({ product: `0x${format(tool >>> 16, "04x")}`, build: tool & 65535, count: values[i + 1] });
  }
  return [packaged, records];
}

export function relink(root: Path, compiler_inputs: Path): void {
  const base = root.join("with-archive");
  const out = root.join("historical");
  const dest = out.join("layout");
  dest.mkdir(true, true);
  const manifest = out.join("inputs.json");
  manifest.unlink(true);
  print(`Grouping checked VC8 inputs for ${out.name}`);
  const args = splitlines(base.join("layout/link.rsp").read_text("ascii")).map((k) => strip(k, '"'));
  groups.select(args, "Game.res");
  const units = groups.modules(args, root);
  const skipped = groups.skip_empty(args, units);
  const addresses = historical_crt.restore_storage(root, root.join("layout"), args, dest);
  const totals = zlib.replace(args, dest, compiler_inputs);
  sdk.vendor_libraries(args, compiler_inputs, dest);
  sdk.sdk_libraries(args, compiler_inputs, dest);
  historical_crt.verify_format_users(args, build.CACHE);
  const archives = groups.packages(args, dest);
  groups.recover_units(args, dest, units);
  print(`Linking ${args.filter((k: any) => str(k).endsWith(".obj")).length} objects and grouped libraries`);
  dcl_archive.relink(args, dest);
  const [packaged, records] = check_link(dest, addresses);
  shutil.copyfile(base.join("archive.sha256"), out.join("archive.sha256"));
  const metadata = {
    linked_sha256: packaged["linked_sha256"],
    baseline_sha256: sha256hex(base.join("packaged/Game.exe").read_bytes()),
    compiler_inputs: sdk.DIGESTS,
    crt: build.KB971090,
    pkware: strip(out.join("archive.sha256").read_text("ascii")),
    zlib_c_functions: totals,
    excluded_inactive: skipped,
    libraries: archives,
    tool_records: records,
  };
  manifest.write_text(dumps(metadata, { indent: 2 }) + "\n", "utf-8");
}

export function main(): void {
  const parser = new ArgumentParser(DOC);
  parser.add_argument("--root", { type: Path, default: compare.m.OUTPUT, help: "Existing whole-image run" });
  parser.add_argument("--inputs", { type: Path, required: true, help: "Historical libraries and zlib release" });
  parser.add_argument("--crt-dir", { type: Path, required: true, help: "KB971090 CRT directory" });
  const opts = parser.parse_args();
  const root = opts.root.resolve();
  const compiler_inputs = opts.inputs.resolve();
  inputs(root, compiler_inputs, opts.crt_dir.resolve());
  relink(root, compiler_inputs);
}

runMain(import.meta.url, main);
