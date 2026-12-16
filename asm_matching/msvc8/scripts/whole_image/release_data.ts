// Read the verified resource and export inputs from a separate, older release.
//
// The only accepted input is the original Blizzard 1.14c patch. The repository's
// MPQ reader unpacks its Game.exe as data. Nothing from that file is executed.
// The original 1.14d executable is never read by this module.

import * as pefile from "./pe.ts";
import { Path, ValueError, sha256hex, subprocess, withTempDir } from "./std.ts";

export { subprocess };

export const PATCH_SHA256 = "c3c0c9ad732403a466189b7b40aece0b9e2df119d08d2a5f526f81da7542ea2f";
export const IMAGE_SHA256 = "ad13296ae56b921987f1088e22d01d4edd4a56c0bd15af186549de87a03af29c";

/** Check the whole patch before invoking the project's archive reader. */
export function read_release(patch: Path, oracle: Path, work: Path): any {
  if (patch.stat().st_size !== 4543816 || sha256hex(patch.read_bytes()) !== PATCH_SHA256) {
    throw new ValueError("Expected Blizzard's original LODPatch_114c.exe");
  }
  const raw = withTempDir(
    (temp) => {
      const member = new Path(temp).join("old-image.bin");
      subprocess.run([oracle.resolve(), "mpq-extract", patch.resolve(), "Game.exe", member.resolve()], {
        check: true,
        timeout: 120,
        cwd: temp,
      });
      return member.read_bytes();
    },
    "tmp",
    String(work),
  );
  if (sha256hex(raw) !== IMAGE_SHA256) throw new ValueError("Unexpected 1.14c patch member");
  const image = new pefile.PE(raw, true);
  image.parse_data_directories([0, 2]); // exports and resources
  return image;
}
