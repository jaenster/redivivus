// Native Windows VC8 x86 link experiment. All products stay under build-exe.

import * as coff from "./coff.ts";
import { OUTPUT, ROOT, compare, evidence, imports, read_pe, reference, resources, run_table } from "./compare.ts";
import * as dcl_archive from "./dcl_archive.ts";
import * as layout from "./layout.ts";
import * as package_resources from "./package_resources.ts";
import * as release_data from "./release_data.ts";
import * as release_interface from "./release_interface.ts";
import {
  ArgumentParser,
  DictReader,
  KeyError,
  OS_NAME,
  PIPE,
  Path,
  PyDict,
  STDOUT,
  SystemExit,
  ValueError,
  at,
  decode,
  dumps,
  environ,
  eq,
  fullmatch,
  findall,
  getenv,
  idx,
  int,
  loads,
  lstrip,
  print,
  repr,
  runMain,
  sha256hex,
  shutil,
  sorted,
  split,
  splitlines,
  str,
  strip,
  subprocess,
} from "./std.ts";

const DOC = "Native Windows VC8 x86 link experiment. All products stay under build-exe.";

export const REPO = ROOT.parents[1];
export const CACHE = ROOT.join("build");
export const EXTRA = OUTPUT.join("globals");
export const NATIVE = OUTPUT.join("native");
export const ORDERED = OUTPUT.join("ordered");
export const KB971090 = new Map<string, string>([
  ["libcmt.lib", "cbc9a9f5f706aa63deda800a01386dd0b46c121f60bb7ea28bd74e5d9399c581"],
  ["libcpmt.lib", "fe8597decade589a232c45aed8c52d939d9a26f64069cfccb3a77caf9abe4138"],
]);
export const SYSTEM_LIBS = `kernel32 advapi32 imm32 wintrust crypt32 winmm ws2_32 version
                 dsound ddraw dxguid comctl32 comdlg32 dbghelp`;
export const SECONDARY_LIBS = "psapi user32 gdi32 shell32 ole32 oleaut32 uuid";

/** os.environ[name], raising KeyError when it is unset. */
function env(name: string): string {
  const value = environ[name];
  if (value === undefined) throw new KeyError(repr(name));
  return value;
}

export function run(args: (string | Path)[], log: Path, cwd: Path = OUTPUT, stdin: Uint8Array | null = null): string {
  const proc = subprocess.run(args, {
    cwd,
    input: stdin === null ? undefined : stdin,
    stdout: PIPE,
    stderr: STDOUT,
  });
  log.write_bytes(proc.stdout);
  if (proc.returncode) {
    throw new SystemExit(
      `${str(args[0])} failed (${proc.returncode}), see ${str(log)}\n` + decode(proc.stdout, "latin1").slice(-1200),
    );
  }
  return decode(proc.stdout, "latin1");
}

export function response(path: Path, args: (string | Path)[]): string {
  const lines = args.map((arg) => (str(arg).includes(" ") ? `"${str(arg)}"` : str(arg)));
  path.write_text(lines.join("\n") + "\n", "ascii");
  return "@" + str(path);
}

export function find_lib(name: string): Path {
  for (const directory of env("LIB").split(";")) {
    const path = new Path(directory).join(name);
    if (path.is_file()) return path.resolve();
  }
  throw new SystemExit(`Missing ${name} in LIB. Append the x86 DirectX or Windows SDK directory.`);
}

export function compile_objects(oracle: Path, vc: Path, force = false): [[string, Path][], Path[]] {
  environ["ORACLE_TRANSLATED"] = str(ROOT.join("translated"));
  const rebuild = force ? ["--force"] : [];
  run([oracle, "ref", "--root", ROOT, ...rebuild], OUTPUT.join("reference.log"), REPO);
  // A second --force would regenerate the PCH underneath the first pass.
  // Share one compiler invocation and keep the two object lists separate.
  const cmd = [oracle, "build", "--root", ROOT, "-j", "1", "--with-data", "--extra", EXTRA, ...rebuild];
  print("Building game objects and global definitions with one worker");
  run(cmd, OUTPUT.join("build.log"), REPO);
  // Name every function, and every global that aligned code uses, as the
  // tree now does, before any link uses them. The audit writes the
  // globals' addresses into datamap.tsv beside its result.
  const funcmap = run_table("funcmap");
  funcmap.parent.mkdir(false, true);
  run([oracle, "map", "--root", ROOT, "--out", funcmap], OUTPUT.join("map.log"), REPO);
  const audit = [oracle, "audit", "--root", ROOT, "--funcmap", funcmap, "--out", run_table("current")];
  run(audit, OUTPUT.join("audit.log"), REPO);
  // Pair the data definitions with the original's data items as well. The
  // tracked data audit predates later names; this run's names the rest.
  const globals_obj = `${str(EXTRA.join("obj", "Source", "globals"))}=Source/globals`;
  const data: (string | Path)[] = [
    oracle,
    "data",
    "audit",
    "--root",
    ROOT,
    "--obj",
    CACHE.join("obj"),
    "--obj",
    globals_obj,
  ];
  data.push("--datamap", run_table("datamap"), "--out", run_table("data-audit"));
  run(data, OUTPUT.join("data-audit.log"), REPO);
  const objects = new Map<string, Path>();
  for (const folder of [CACHE, EXTRA]) {
    const text = folder.join("compile_status.tsv").read_text("utf-8-sig", "strict", "");
    for (const row of DictReader(text, "\t")) {
      const tu = row["tu"] as string;
      const unit = tu.endsWith(".cpp") ? tu.slice(0, -".cpp".length) : tu;
      let obj = folder.join("obj", unit + ".obj");
      const flags = obj.with_suffix(".flags");
      if (flags.exists() && split(flags.read_text()).includes("/GL")) {
        // Use the actual compiler IL, never a function cut out of an oracle image.
        obj = obj.with_suffix(".il.obj");
      }
      if (row["status"] !== "ok" || !obj.is_file() || objects.has(unit)) {
        throw new ValueError(`Missing, failed or duplicate build unit ${unit}`);
      }
      objects.set(unit, obj);
    }
  }
  const order = run(
    [oracle, "modules", "order", "--repo", REPO],
    OUTPUT.join("modules.tsv"),
    OUTPUT,
    Buffer.from([...objects.keys()].join("\n") + "\n", "utf8"),
  );
  const units = splitlines(order).map((line) => idx(line.split("\t"), 1));
  if (units.length !== objects.size || !eq(new Set(units), new Set(objects.keys()))) {
    throw new ValueError("Incomplete module ordering");
  }
  const support: Path[] = [];
  for (const stem of ["d2_crt_impl", "d2_static_init", "d2_crt_support"]) {
    const obj = OUTPUT.join(stem + ".obj");
    run(
      [
        vc.join("cl.exe"),
        "@" + str(CACHE.join("cl.rsp")),
        "/Yuoracle_pch.h",
        "/Fo" + str(obj),
        REPO.join("Redivivus", stem + ".cpp"),
      ],
      obj.with_suffix(".log"),
    );
    support.push(obj);
  }
  const il = [...objects.values()].filter((p) => p.name.endsWith(".il.obj")).length;
  print(`${objects.size} units, ${il} IL, ${support.length} support`);
  return [
    units.map((name) => [name, at(objects, name)] as [string, Path]),
    [...support, CACHE.join("pch/oracle_pch.obj")],
  ];
}

export function imports_for_vc8(vc: Path): (Path | string)[] {
  // VC8 lib.exe predates EXPORTAS. Map the decorated references in the
  // checked-in definitions to the spelling actually used by each DLL.
  const libs: Path[] = [];
  const aliases: string[] = [];
  const ijl = new Map<string, number>([
    ["ijlInit", 2],
    ["ijlFree", 3],
    ["ijlWrite", 5],
  ]);
  for (const stem of ["binkw32", "smackw32", "ijl11"]) {
    const lines = splitlines(REPO.join(`3rdparty/implibs/${stem}.def`).read_text());
    const definitions = lines.slice(0, 2);
    for (const line of lines.slice(2)) {
      if (!line.includes("==")) continue;
      const parts = line.split("==");
      if (parts.length !== 2) throw new ValueError(`too many values to unpack (expected 2, got ${parts.length})`);
      const [left, right] = parts.map((p) => strip(p));
      if (left.startsWith("_") || !fullmatch(/\w+@\d+/, left)) continue;
      if (stem === "ijl11" && !ijl.has(right)) continue;
      const ordinal = stem === "ijl11" ? ` @${at(ijl, right)} NONAME` : "";
      definitions.push(`    ${right}${ordinal}`);
      aliases.push(`/alternatename:__imp__${left}=__imp__${right}`);
    }
    const path = OUTPUT.join(stem + ".def");
    path.write_text(definitions.join("\n") + "\n", "ascii");
    const lib = path.with_suffix(".lib");
    run(
      [vc.join("lib.exe"), "/nologo", "/machine:x86", "/def:" + str(path), "/out:" + str(lib)],
      path.with_suffix(".log"),
    );
    libs.push(lib);
  }
  return [...libs, ...aliases];
}

/** Compile the tree's export list and resource script with the reference's icon images. */
export function interface_(pe: any, vc: Path): void {
  release_interface.compile_resources(new PyDict(resources(pe)), REPO, vc, OUTPUT);
}
export { interface_ as interface };

export function link(
  vc: Path,
  directory: Path,
  objects: (Path | string)[],
  support: (Path | string)[],
  third_party: (Path | string)[],
  options: readonly (Path | string)[] = [],
): any {
  directory.mkdir(false, true);
  const args: (Path | string)[] = [
    "/NOLOGO",
    "/SUBSYSTEM:WINDOWS",
    "/MACHINE:X86",
    "/INCREMENTAL:NO",
    "/DEBUG",
    "/RELEASE",
    "/OPT:NOREF",
    "/OPT:NOICF",
    "/SAFESEH:NO",
    "/LTCG",
    "/FIXED:NO",
    "/OUT:Game.exe",
    "/MAP:Game.map",
    "/PDB:Game.pdb",
    "/PDBALTPATH:Game.pdb",
    "/DEF:" + str(OUTPUT.join("Game.def")),
    ...options,
    ...objects,
    ...support,
    OUTPUT.join("Game.res"),
    ...split(SYSTEM_LIBS).map((x) => x + ".lib"),
    ...third_party,
    ...split(SECONDARY_LIBS).map((x) => x + ".lib"),
  ];
  const log = run(
    [vc.join("link.exe"), response(directory.join("link.rsp"), args)],
    directory.join("link.log"),
    directory,
  );
  if (log.includes("warning LNK4206")) {
    throw new ValueError(
      `Missing PCH type information. Review ${str(directory.join("link.log"))} and rebuild with --force`,
    );
  }
  if (log.includes("warning LNK")) print(`Link warnings in ${str(directory.join("link.log"))}`);
  const stats = compare(directory);
  if (
    stats["exports_in_common"] !== stats["original_exports"] ||
    stats["linked_exports"] !== stats["original_exports"] ||
    !stats["same_resource_payloads"] ||
    stats["linked_certificate_bytes"]
  ) {
    throw new ValueError(`Check export, resource or certificate metadata in ${str(directory)}`);
  }
  return stats;
}

export function targets_for_order(link_map: string): Map<number, [string, string]> {
  const targets = new Map<number, [string, string]>();
  for (const entry of evidence("funcmap")) {
    const va = int(entry["start"] as string, 16);
    if (va >= 0x6c9bf0) continue; // .text$x and later subsections have their own ordering
    targets.set(va, [entry["tu"] as string, entry["symbol"] as string]);
  }
  // Additional small functions in the byte-aligned D2Hell run have source
  // sidecar entries but no separate audited function boundary.
  const tu = "Source/D2Hell/D2HellRoot";
  const names = new Map<string, string>();
  for (const key of findall(/^ 0001:\w+\s+(\?\w+@D2Hell@@\S+)\s/m, link_map) as string[]) {
    names.set(lstrip(key.split("@")[0], "?"), key);
  }
  for (const item of loads(REPO.join(`${tu}.cpp.map`).read_text())["functions"]) {
    const va = int(item["address"], 16);
    if (!targets.has(va) && 0x517015 <= va && va < 0x517e40) targets.set(va, [tu, at(names, item["name"])]);
  }
  return targets;
}

/** int.from_bytes(data, "little") */
function fromLittle(data: Uint8Array): number {
  let value = 0;
  for (let i = data.length - 1; i >= 0; i--) value = value * 256 + data[i];
  return value;
}

export function thunk_groups(original: any, link_map: string): Map<number, string[]> {
  // Identify the DLL and name/ordinal of each import jump. Ask LINK to
  // emit its own jumps in that order. No code bytes go into the order file.
  const image = read_pe(NATIVE.join("Game.exe").read_bytes());
  const labels = new Map<number, string>();
  for (const [name, va] of findall(/^ 0001:\w+\s+(\S+)\s+(\w+) f\s+.+\.dll\s*$/im, link_map) as string[][]) {
    labels.set(int(va, 16), name);
  }
  const native_imports = imports(image);

  const target = (pe: any, va: number): number | null => {
    const jump: Buffer = pe.get_data(va - 0x400000, 6);
    return jump.length >= 2 && jump[0] === 0xff && jump[1] === 0x25 ? fromLittle(jump.subarray(2)) : null;
  };

  const linker_names = new PyDict<unknown, string>();
  for (const [va, key] of labels) linker_names.set(at(native_imports, target(image, va) as number), key);
  const original_imports = imports(original);
  const groups = new Map<number, string[]>();
  for (const start of [0x406728, 0x6b00b4, 0x6b1344]) {
    const group: string[] = [];
    let current = start;
    let slot: number | null;
    while (original_imports.has((slot = target(original, current)) as number)) {
      group.push(linker_names.at(at(original_imports, slot as number)));
      current += 6;
    }
    groups.set(start, group);
  }
  return groups;
}

export function ordered_inputs(
  vc: Path,
  pe: any,
  objects: [string, Path][],
  crt: Path,
  extended: boolean,
): [(Path | string)[], string[]] {
  const link_map = NATIVE.join("Game.map").read_text("latin1");
  const targets = targets_for_order(link_map);
  const [paths, aliases] = coff.game_objects(objects, targets, OUTPUT.join("objects"), extended);
  const crt_dir = OUTPUT.join("crt");
  const [members, runtime] = coff.runtime_objects(crt, link_map, evidence("libmap"), crt_dir, extended);
  const library = crt_dir.join("libcmt.lib");
  if (crt.with_suffix(".pdb").exists()) shutil.copyfile(crt.with_suffix(".pdb"), crt_dir.join("libcmt.pdb"));
  run(
    [vc.join("lib.exe"), response(crt_dir.join("archive.rsp"), ["/nologo", "/out:" + str(library), ...members])],
    crt_dir.join("archive.log"),
  );
  const statics = link_map.split(" Static symbols");
  const priv = new Set(findall(/^ 0001:\w+\s+(\S+)\s+\w+ f\s+CIL library:/m, statics[statics.length - 1]) as string[]);
  const order = new Map<number, string[]>();
  for (const [va, [, name]] of targets) {
    if (!priv.has(name)) order.set(va, [aliases.has(va) ? (aliases.get(va) as string) : name]);
  }
  const unplaced = targets.size - order.size;
  order.set(0x681a48, runtime);
  for (const [k, v] of thunk_groups(pe, link_map)) order.set(k, v);
  const keys = new Set<string>();
  for (const va of sorted(order.keys())) {
    for (const name of order.get(va) as string[]) keys.add(name.startsWith("_") ? name.slice(1) : name);
  }
  const path = OUTPUT.join("Game.order");
  path.write_text([...keys].join("\n") + "\n", "latin1");
  print(
    `${aliases.size} private order keys, ${members.length} CRT members, ` +
      `${unplaced} private IL functions left to LINK`,
  );
  // The original retains CharNextA. No source reference is synthesized for it.
  return [
    [...paths, library],
    ["/ORDER:@" + str(path), "/INCLUDE:__imp__CharNextA@4"],
  ];
}

export function main(): void {
  const parser = new ArgumentParser(DOC);
  parser.add_argument("--oracle", {
    type: Path,
    default: getenv("VC8_ORACLE") ?? ROOT.join("zig/zig-out/bin/oracle-zig.exe"),
  });
  parser.add_argument("--force", {
    action: "store_true",
    help: "Rebuild reference ranges and recompile all objects with a single worker",
  });
  const mode = parser.add_mutually_exclusive_group();
  mode.add_argument("--native-only", { action: "store_true", help: "Skip the experimental ordered link" });
  mode.add_argument("--ordered-only", { action: "store_true", help: "Stop before the layout probes" });
  parser.add_argument("--crt-dir", { type: Path, help: "Use a verified local KB971090 x86 library pair for LINK" });
  parser.add_argument("--pkware", {
    type: Path,
    metavar: "IMPLODE.LIB",
    help: "Also link the matching local Win32 archive under with-archive/",
  });
  parser.add_argument("--interface-patch", {
    type: Path,
    metavar: "LODPatch_114c.exe",
    help: "Compile the icons, manifest and export names of the verified 1.14c update",
  });
  const args = parser.parse_args();
  if ((args.pkware || args.interface_patch) && (args.native_only || args.ordered_only)) {
    parser.error("The optional inputs require the complete layout build");
  }
  if (args.pkware && !args.pkware.is_file()) parser.error(`Missing PKWARE library ${str(args.pkware)}`);
  if (
    OS_NAME !== "nt" ||
    !args.oracle.is_file() ||
    !["VC8_NATIVE_CL", "VC8_NATIVE_ROOT", "INCLUDE", "LIB"].every((key) => getenv(key))
  ) {
    parser.error("Use the native VC8 environment and supply the oracle-zig.exe path");
  }
  const [, pe] = reference();
  OUTPUT.mkdir(true, true);
  const vc = new Path(env("VC8_NATIVE_CL")).parent;
  const local_crt = OUTPUT.join("kb971090");
  if (!args.crt_dir && [...KB971090.keys()].every((name) => local_crt.join(name).is_file())) {
    args.crt_dir = local_crt;
  }
  if ((args.pkware || args.interface_patch) && !args.crt_dir) {
    parser.error("The optional inputs require the KB971090 x86 libraries. Use --crt-dir");
  }
  let prior_release: any = null;
  if (args.interface_patch) prior_release = release_data.read_release(args.interface_patch, args.oracle, OUTPUT);
  if (args.crt_dir) {
    for (const [name, digest] of KB971090) {
      const lib = args.crt_dir.join(name);
      if (!lib.is_file() || sha256hex(lib.read_bytes()) !== digest) {
        parser.error(`Expected the KB971090 x86 version of ${str(lib)}`);
      }
    }
  }
  const crt: Path = args.crt_dir ? args.crt_dir.resolve().join("libcmt.lib") : find_lib("libcmt.lib");
  for (const name of ["dsound.lib", "ddraw.lib", "dxguid.lib"]) find_lib(name);
  const hashes = new Map<string, string>();
  for (const path of [crt, crt.with_name("libcpmt.lib"), vc.join("cl.exe"), vc.join("link.exe"), args.oracle as Path]) {
    hashes.set(path.name, sha256hex(path.read_bytes()));
  }
  OUTPUT.join("tools.json").write_text(dumps(hashes, { indent: 2 }) + "\n", "utf-8");
  const [objects, support] = compile_objects(args.oracle.resolve(), vc, args.force);
  // Leave the compiler cache and the installed libraries alone.
  if (args.crt_dir) environ["LIB"] = str(crt.parent) + ";" + env("LIB");
  const extended = [...KB971090].every(([name, digest]) => at(hashes, name) === digest);
  if (args.interface_patch) {
    release_interface.compile_interface(prior_release, REPO, vc, OUTPUT);
  } else {
    interface_(pe, vc);
    OUTPUT.join("interface.json").unlink(true);
  }
  const third_party = imports_for_vc8(vc);
  link(
    vc,
    NATIVE,
    objects.map(([, path]) => path),
    support,
    third_party,
  );
  if (!args.native_only) {
    const [paths, options] = ordered_inputs(vc, pe, objects, crt, extended);
    const result = link(vc, ORDERED, paths, support, third_party, options);
    if (
      result["imports_in_common"] !== result["original_imports"] ||
      result["linked_imports"] !== result["original_imports"]
    ) {
      throw new ValueError("Unexpected ordered import set");
    }
    if (!args.ordered_only && extended) {
      layout.main();
      package_resources.main();
      if (args.pkware) dcl_archive.link_archive(args.pkware.resolve(), OUTPUT);
    } else if (!args.ordered_only) {
      print("Stopped at ordered/. Supply the KB971090 x86 libraries with --crt-dir for layout/ and packaged/.");
    }
  }
}

runMain(import.meta.url, main);
