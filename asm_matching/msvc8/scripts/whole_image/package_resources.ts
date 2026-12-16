// Measure the Windows resource writer separately from the unmodified VC8 link.

import { run } from "./build.ts";
import * as compare from "./compare.ts";
import { OUTPUT } from "./compare.ts";
import * as regions from "./regions.ts";
import {
  KeyError,
  OSError_,
  PIPE,
  Path,
  PyDict,
  RuntimeError,
  ValueError,
  bslice,
  bytesEq,
  eq,
  environ,
  runMain,
  shutil,
  sorted,
  subprocess,
  withTempDir,
} from "./std.ts";

// kernel32's resource writer, called through the same three entry points as before.
const UPDATE_RESOURCE = `
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class ResourceWriter {
  [DllImport("kernel32", SetLastError = true, ExactSpelling = true, CharSet = CharSet.Unicode)]
  public static extern IntPtr BeginUpdateResourceW(string path, bool deleteExisting);
  [DllImport("kernel32", SetLastError = true, ExactSpelling = true)]
  public static extern bool UpdateResourceW(IntPtr handle, IntPtr type, IntPtr name, ushort language, byte[] data, uint size);
  [DllImport("kernel32", SetLastError = true, ExactSpelling = true)]
  public static extern bool EndUpdateResourceW(IntPtr handle, bool discard);
}
'@
function Fail([int] $code) {
  [Console]::Out.Write("error " + $code + "\`t" + (New-Object ComponentModel.Win32Exception $code).Message)
  exit 0
}
$payload = [IO.File]::ReadAllBytes($payloadPath)
$handle = [ResourceWriter]::BeginUpdateResourceW($path, $false)
if ($handle -eq [IntPtr]::Zero) { Fail ([Runtime.InteropServices.Marshal]::GetLastWin32Error()) }
if (-not [ResourceWriter]::UpdateResourceW($handle, [IntPtr]24, [IntPtr]$name, [uint16]$language, $payload, [uint32]$payload.Length)) {
  $code = [Runtime.InteropServices.Marshal]::GetLastWin32Error()
  [void][ResourceWriter]::EndUpdateResourceW($handle, $true)
  Fail $code
}
if (-not [ResourceWriter]::EndUpdateResourceW($handle, $false)) { Fail ([Runtime.InteropServices.Marshal]::GetLastWin32Error()) }
[Console]::Out.Write("ok")
`;

function psString(s: string): string {
  return "'" + s.replace(/'/g, "''") + "'";
}

export function embed_manifest(path: Path, name: number | null, language: number, payload: Uint8Array): void {
  withTempDir((tmp) => {
    const payloadPath = new Path(tmp).join("payload.bin");
    payloadPath.write_bytes(payload);
    const script =
      `$path = ${psString(String(path))}\n$name = ${name ?? 0}\n$language = ${language}\n` +
      `$payloadPath = ${psString(String(payloadPath))}\n` +
      UPDATE_RESOURCE;
    const encoded = Buffer.from(script, "utf16le").toString("base64");
    const result = subprocess.run(
      ["powershell.exe", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-EncodedCommand", encoded],
      { stdout: PIPE, stderr: PIPE, text: true },
    );
    const out = String(result.stdout ?? "");
    if (result.returncode !== 0 || !(out === "ok" || out.startsWith("error "))) {
      throw new RuntimeError(`The resource writer did not run: ${String(result.stderr ?? "").trim()}`);
    }
    if (out !== "ok") {
      const [code, message] = out.slice(6).split("\t", 2);
      throw new OSError_(`[WinError ${code}] ${message ?? ""}`);
    }
  });
}

/** Only two changes to the resource extents and the normal PE bookkeeping. */
export function verify_packaging(before: Uint8Array, after: Uint8Array, pe: any, updated: any, section: any): void {
  const offsets: number[] = ["SizeOfInitializedData", "CheckSum"].map((name) =>
    pe.OPTIONAL_HEADER.get_field_absolute_offset(name),
  );
  const olds = [...regions.resource_sizes(pe)];
  const news = [...regions.resource_sizes(updated)];
  if (olds.length !== news.length) throw new ValueError("zip() arguments have different lengths");
  for (let i = 0; i < olds.length; i++) {
    const [o, n] = [olds[i], news[i]];
    if (
      o[0] !== n[0] ||
      (o[1] !== regions.LINKED_RESOURCE_SIZE && o[1] !== regions.PACKAGED_RESOURCE_SIZE) ||
      n[1] !== regions.PACKAGED_RESOURCE_SIZE
    ) {
      throw new ValueError(`Unexpected ${o[2]} before or after resource update`);
    }
    offsets.push(o[0]);
  }
  let cursor = 0;
  for (const start of sorted(offsets)) {
    if (start < cursor || !bytesEq(bslice(before, cursor, start), bslice(after, cursor, start))) {
      throw new ValueError("Unexpected header changes during resource update");
    }
    cursor = start + 4;
  }
  const start = section.PointerToRawData;
  const end = start + section.SizeOfRawData;
  if (
    start < cursor ||
    !bytesEq(bslice(before, cursor, start), bslice(after, cursor, start)) ||
    !bytesEq(bslice(before, end), bslice(after, end))
  ) {
    throw new ValueError("Resource writer changed bytes outside the resource section");
  }
}

export function main(root: Path | null = null): any {
  root = root || OUTPUT;
  const layout = root.join("layout");
  const out = root.join("packaged");
  out.mkdir(false, true);
  const before = layout.join("Game.exe").read_bytes();
  const pe = compare.read_pe(before);
  const resources = new PyDict(compare.resources(pe));
  const manifests = [...resources.keys()].filter((key) => key[0] === 24);
  if (manifests.length !== 1) {
    throw new ValueError(
      manifests.length ? "too many values to unpack (expected 1)" : "not enough values to unpack (expected 1, got 0)",
    );
  }
  const manifest = manifests[0];
  const section = pe.sections.find((s: any) => {
    let e = s.Name.length;
    while (e > 0 && s.Name[e - 1] === 0) e--;
    return Buffer.from(s.Name.subarray(0, e)).toString("latin1") === ".rsrc" && e === 5;
  });
  if (!section) throw new RuntimeError("StopIteration");
  if (environ["VC8_NATIVE_CL"] === undefined) throw new KeyError("'VC8_NATIVE_CL'");
  const editbin = new Path(environ["VC8_NATIVE_CL"]).with_name("editbin.exe");
  withTempDir(
    (working) => {
      const target = new Path(working).join("Game.exe");
      target.write_bytes(before);
      embed_manifest(target, manifest[1], manifest[2] as number, resources.at(manifest));
      run([editbin, "/nologo", "/release", target], out.join("editbin.log"));
      const after = target.read_bytes();
      const updated = compare.read_pe(after);
      if (before.length !== after.length || !eq(new PyDict(compare.resources(updated)), resources)) {
        throw new ValueError("Resource payloads or file size changed");
      }
      if (updated.generate_checksum() !== updated.OPTIONAL_HEADER.CheckSum) {
        throw new ValueError("Invalid checksum after packaging");
      }
      verify_packaging(before, after, pe, updated, section);
      target.replace(out.join("Game.exe"));
    },
    "tmp",
    String(out),
  );
  shutil.copyfile(layout.join("Game.map"), out.join("Game.map"));
  const result = compare.compare(out);
  compare.require_exact_sections(result, ".data", ".rsrc");
  regions.check_layout(result, true);
  if (!result["same_section_headers"] || !result["game"]["identical"]) {
    throw new ValueError("Packaging did not preserve the expected layout and game functions");
  }
  return result;
}

runMain(import.meta.url, () => {
  main();
});
