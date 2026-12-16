// Test the recovered x86 comparison and its portable C++ counterpart.
//
// Run with the same native x86 VC8 environment as build.py. The test
// compares the linked routine to the layout image before calling it.

import { CACHE, response, run } from "../build.ts";
import { OUTPUT, function_map, read_pe, reference } from "../compare.ts";
import {
  ArgumentParser,
  PIPE,
  Path,
  STDOUT,
  ValueError,
  bytesEq,
  decode,
  print,
  runMain,
  split,
  strip,
  subprocess,
  unpack1,
} from "../std.ts";
import { HERE, env } from "./test_pkware.ts";

const DOC = `Test the recovered x86 comparison and its portable C++ counterpart.

Run with the same native x86 VC8 environment as build.py. The test
compares the linked routine to the layout image before calling it.
`;

export function machine_code(path: Path): Buffer {
  const image = read_pe(path.read_bytes());
  const functions = function_map(path.with_suffix(".map").read_text("latin1"));
  const va = unpack1(
    [...functions.keys()]
      .filter((name) => name.startsWith("?D2MemCompareBytes@D2Hell@"))
      .flatMap((name) => functions.get(name)!),
  );
  return image.get_data(va - image.OPTIONAL_HEADER.ImageBase, 133);
}

function index(text: string, sub: string, start = 0): number {
  const i = text.indexOf(sub, start);
  if (i < 0) throw new ValueError("substring not found");
  return i;
}

export function check(out: Path, portable = false): void {
  const layout = out.join("layout");
  const variant = portable ? "portable" : "x86";
  const directory = out.join("tests/compare_bytes", variant);
  directory.mkdir(true, true);
  const cc = new Path(env("VC8_NATIVE_CL"));
  const test = directory.join("compare_bytes.obj");
  const exe = directory.join("compare_bytes.exe");
  run(
    [cc, "@" + String(CACHE.join("cl.rsp")), "/Y-", "/Fo" + String(test), HERE.join("compare_bytes.cpp")],
    directory.join("compile.log"),
    directory,
  );
  // Keep the test driver and the routine in separate translation units
  // so the calls cannot be inlined. LINK resolves the entire list of
  // externals in D2HellRoot even when the other functions are discarded.
  const text = CACHE.join("src/Source/D2Hell/D2HellRoot.cpp").read_text("latin1");
  const start = index(text, "BOOL __fastcall D2MemCompareBytes(");
  let routine = text.slice(start, index(text, "\n}", start) + 2);
  const x86 = "#if defined(_MSC_VER) && defined(_M_IX86)";
  if (routine.split(x86).length - 1 !== 1) throw new ValueError("Expected one x86 block in D2MemCompareBytes");
  if (portable) routine = routine.split(x86).join("#if 0");
  const source = directory.join("comparison.cpp");
  source.write_text("namespace D2Hell {\n" + routine + "\n}\n", "latin1");
  const obj = source.with_suffix(".obj");
  const flags = split(CACHE.join("obj/Source/D2Hell/D2HellRoot.flags").read_text("ascii"));
  run(
    [cc, "@" + String(CACHE.join("cl.rsp")), ...flags, "/Fo" + String(obj), source],
    directory.join("comparison.log"),
    directory,
  );
  const args: (string | Path)[] = [
    "/NOLOGO",
    "/MACHINE:X86",
    "/SUBSYSTEM:CONSOLE",
    "/INCREMENTAL:NO",
    "/OPT:REF",
    "/MAP:" + String(exe.with_suffix(".map")),
    "/OUT:" + String(exe),
    test,
    obj,
    "libcmt.lib",
    "kernel32.lib",
  ];
  run([cc.with_name("link.exe"), response(directory.join("link.rsp"), args)], directory.join("link.log"), directory);
  const control: Buffer = reference()[1].get_data(0x117a36, 133);
  if (control.length !== 133 || !bytesEq(machine_code(layout.join("Game.exe")), control)) {
    throw new ValueError("The layout routine differs from the original");
  }
  const actual = machine_code(exe);
  if (portable && bytesEq(actual, control)) throw new ValueError("Portable control unexpectedly used the x86 routine");
  if (!portable && !bytesEq(actual, control)) throw new ValueError("The test routine differs from the layout");
  const result = subprocess.run([exe], { cwd: directory, stdout: PIPE, stderr: STDOUT, timeout: 30 });
  const msg = strip(decode(result.stdout, "latin1"));
  if (result.returncode || msg !== "2134464 comparisons passed") {
    throw new ValueError(`${directory.name}: ${result.returncode}: ${msg}`);
  }
  print(variant, msg);
}

runMain(import.meta.url, () => {
  const parser = new ArgumentParser(DOC);
  parser.add_argument("--out", { type: Path, default: OUTPUT });
  const out = parser.parse_args().out.resolve();
  check(out);
  check(out, true);
});
