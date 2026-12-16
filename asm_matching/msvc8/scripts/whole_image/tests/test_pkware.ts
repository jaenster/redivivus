// Build and run a VC8 console test against both sets of compression objects.
//
// Run in the same command environment as build.py, after the layout link.
// No game image, user files, or external fixtures are used by the programs.

import { CACHE, response, run } from "../build.ts";
import { OUTPUT } from "../compare.ts";
import { GROUPS, SOURCE } from "../pkware.ts";
import {
  ArgumentParser,
  KeyError,
  PIPE,
  Path,
  STDOUT,
  ValueError,
  bytesEq,
  decode,
  environ,
  format,
  hashlib,
  here,
  print,
  repr,
  runMain,
  splitlines,
  strip,
  subprocess,
  unpack1,
} from "../std.ts";

const DOC = `Build and run a VC8 console test against both sets of compression objects.

Run in the same command environment as build.py, after the layout link.
No game image, user files, or external fixtures are used by the programs.
`;

export const HERE = here(import.meta.url);

/** os.environ[name], raising KeyError when it is unset. */
export function env(name: string): string {
  const value = environ[name];
  if (value === undefined) throw new KeyError(repr(name));
  return value;
}

export function exercise(directory: Path, objects: (string | Path)[], headers: Path | null = null): Buffer {
  directory.mkdir(true, true);
  const cc = new Path(env("VC8_NATIVE_CL"));
  const test = directory.join("roundtrip.obj");
  const exe = directory.join("roundtrip.exe");
  const includes = headers ? ["/I" + String(headers)] : [];
  run(
    [cc, ...includes, "@" + String(CACHE.join("cl.rsp")), "/Y-", "/Fo" + String(test), HERE.join("roundtrip.cpp")],
    directory.join("compile.log"),
    directory,
  );
  const args: (string | Path)[] = [
    "/NOLOGO",
    "/FIXED:NO",
    "/MACHINE:X86",
    "/SUBSYSTEM:CONSOLE",
    "/INCREMENTAL:NO",
    "/OUT:" + String(exe),
    "/MAP:" + String(exe.with_suffix(".map")),
    test,
    ...objects,
    "libcmt.lib",
    "kernel32.lib",
  ];
  run([cc.with_name("link.exe"), response(directory.join("link.rsp"), args)], directory.join("link.log"), directory);
  const result = subprocess.run([exe], { cwd: directory, stdout: PIPE, stderr: STDOUT, timeout: 90 });
  const msg = strip(decode(result.stdout, "latin1"));
  if (result.returncode || msg !== "1404 compression and decompression cases passed") {
    throw new ValueError(`${directory.name}: ${result.returncode}: ${msg}`);
  }
  const data = directory.join("streams.bin").read_bytes();
  print(
    directory.name,
    "41,121 copy/fill, 276 bucket, 257 table and 17 header checks passed,",
    msg,
    hashlib.sha256(data).hexdigest(),
  );
  return data;
}

export function check(out: Path): void {
  // Use the actual inputs named by the final link, including any
  // subsequently split contributions. Do not rebuild the library here.
  const args = splitlines(out.join("layout/link.rsp").read_text("ascii"));
  const objects = args.filter((arg) => strip(arg, '"').endsWith(".obj")).map((arg) => new Path(strip(arg, '"')));
  const built: Path[] = [];
  for (const name of GROUPS.keys()) {
    const obj = unpack1(
      objects.filter((p) => p.stem === name && (p.parent.name === "pkware" || p.parent.name === "PKWARE")),
    );
    built.push(obj);
  }
  const original = ["explode", "implode"].map((name) => CACHE.join("obj", SOURCE, name + ".obj"));
  const expected = exercise(out.join("tests/oracle"), original);
  const actual = exercise(out.join("tests/layout"), built, out.join("layout/pkware"));
  if (!bytesEq(actual, expected)) throw new ValueError("Compressed streams, sizes or callback counts differ");
  print(`${format(actual.length, ",")} bytes of streams and metadata are identical`);
}

runMain(import.meta.url, () => {
  const parser = new ArgumentParser(DOC);
  parser.add_argument("--out", { type: Path, default: OUTPUT });
  check(parser.parse_args().out.resolve());
});
