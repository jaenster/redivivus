// Compile the Win32 interface from the tree and a verified 1.14c release.
//
// Source/Game holds the export list, the resource script and the manifest.
// Only the earlier release supplies the icon images, which are Blizzard's
// artwork. compile_interface never reads the target executable. Without
// the update, build.py passes the reference's icon groups instead. LINK
// still uses the normal layout audit.

import * as compare from "./compare.ts";
import * as release_data from "./release_data.ts";
import {
  PIPE,
  Path,
  PyDict,
  STDOUT,
  ValueError,
  buf,
  dumps,
  findall,
  int,
  sha256hex,
  shutil,
  struct,
  subprocess,
  withTempDir,
} from "./std.ts";

export const SOURCE = new Path("Source/Game");

type Resources = PyDict<[number | null, number | null, number | null], Buffer>;

function only<T>(items: T[]): T {
  const unique = [...new Set(items)];
  if (unique.length !== 1) {
    throw new ValueError(
      unique.length ? `too many values to unpack (expected 1)` : "not enough values to unpack (expected 1, got 0)",
    );
  }
  return unique[0];
}

export function build_id(repo: Path): [number[], string] {
  const cmake = repo.join("cmake/mac-modern.cmake").read_text("utf-8");
  const source = repo.join("Source/Fog/Src/ErrorManager.cpp").read_text("utf-8");
  const version = only(findall(/-DD2_BUNDLE_BUILD=(\d+\.\d+\.\d+\.\d+)"/, cmake) as string[]);
  const commit = only(findall(/<Game\.Build>[^\n]*?"([a-f0-9]{40})"/, source) as string[]);
  return [version.split(".").map((x) => int(x)), commit.slice(0, 7)];
}

/** List the icon groups of the resource script and the image file each one names. */
export function icon_files(script: string): Map<number, string> {
  const icons = new Map<number, string>();
  for (const [ident, name] of findall(/^(\d+) ICON "([\w.]+\.ico)"$/m, script)) icons.set(int(ident), name);
  if (icons.size !== 3) throw new ValueError("Expected three icon groups in the resource script");
  return icons;
}

function count(text: string, sub: string): number {
  return text.split(sub).length - 1;
}

/** The script's version record must name this checkout's bundle build and commit. */
export function check_version(script: string, version: number[], commit: string): void {
  const [major, minor, patch, build] = version;
  const expected = [
    ` FILEVERSION ${major},${minor},${patch},${build}\n`,
    ` PRODUCTVERSION ${major},${minor},${patch},`,
    `"FileVersion", "${major}.${minor}.${patch}.${build}"\n`,
    `"ProductVersion", "${major}, ${minor}, ${patch}, 257 (${commit})"\n`,
  ];
  if (!expected.every((line) => count(script, line) === 1)) {
    throw new ValueError("The resource script's version disagrees with this checkout");
  }
}

/** Repackage an unchanged icon group for RC. Replace IDs by ICO file offsets. */
export function icon_group(resources: Resources, group: Uint8Array, language: number): Buffer {
  const [reserved, kind, n] = struct.unpack_from("<HHH", group);
  if (reserved !== 0 || kind !== 1 || !n || group.length !== 6 + n * 14) throw new ValueError("Invalid icon group");
  const directory: Buffer[] = [Buffer.from(buf(group).subarray(0, 6))];
  const payloads: Buffer[] = [];
  let length = 0;
  for (const [fields, size, ident] of struct.iter_unpack("<8sIH", buf(group).subarray(6))) {
    const data = resources.at([3, ident, language]);
    if (data.length !== size) throw new ValueError("Incorrect icon size");
    directory.push(struct.pack("<8sII", fields, size, 6 + n * 16 + length));
    payloads.push(data);
    length += data.length;
  }
  return Buffer.concat([...directory, ...payloads]);
}

/** Pass on the tree's export list and compile its resource script with the given icon groups. */
export function compile_resources(
  resources: Resources,
  repo: Path,
  vc: Path,
  output: Path,
): [[Path, Path, Path], number[], string] {
  const source = repo.join(SOURCE);
  const module = output.join("Game.def");
  shutil.copyfile(source.join("Game.def"), module);
  const script = source.join("Game.rc").read_text("ascii");
  const [version, commit] = build_id(repo);
  check_version(script, version, commit);
  const rc = vc.join("rc.exe");
  const destination = output.join("Game.res");
  withTempDir(
    (tmp) => {
      const path = new Path(tmp);
      // RC finds the images in its working directory and the manifest beside the script.
      for (const [ident, name] of icon_files(script)) {
        path.join(name).write_bytes(icon_group(resources, resources.at([14, ident, 1033]), 1033));
      }
      const result = subprocess.run([rc, "/fo", path.join("Game.res"), source.join("Game.rc").resolve()], {
        cwd: path,
        stdout: PIPE,
        stderr: STDOUT,
        timeout: 60,
      });
      output.join("rc.log").write_bytes(result.stdout);
      if (result.returncode) throw new ValueError(`Resource compilation failed. See ${output.join("rc.log")}`);
      path.join("Game.res").replace(destination);
    },
    "tmp",
    String(output),
  );
  return [[rc, module, destination], version, commit];
}

/** Compile the tree's interface with the earlier release's three icon groups. */
export function compile_interface(earlier: any, repo: Path, vc: Path, output: Path): void {
  const resources: Resources = new PyDict(compare.resources(earlier));
  for (const [kind, , language] of resources.keys()) {
    if (language !== 1033 || !new Set<number | null>([3, 14, 16, 24]).has(kind)) {
      throw new ValueError("Unexpected resource in 1.14c");
    }
  }
  const [files, version, commit] = compile_resources(resources, repo, vc, output);
  const hashes = new Map<string, string>();
  for (const file of files) hashes.set(file.name, sha256hex(file.read_bytes()));
  hashes.set("patch", release_data.PATCH_SHA256);
  hashes.set("member", release_data.IMAGE_SHA256);
  hashes.set("version", version.map(String).join("."));
  hashes.set("build", commit);
  output.join("interface.json").write_text(dumps(hashes, { indent: 2 }) + "\n", "ascii");
}
