// Four audio identifiers that the tree does not define.
//
// No executable is read here. metadata.table_records checks the resulting
// definitions and their sizes against the target before they enter a link.

import { format, uuidBytesLe } from "./std.ts";

export function* adjacent(): Generator<[string, number, Buffer]> {
  yield* audio_ids();
}

/** The XACT class and interface IDs, which lie among dxguid's but are absent from the Windows 10 import. */
export function* audio_ids(): Generator<[string, number, Buffer]> {
  const family = new Map<string, number>([
    ["IID_IXACTEngine", 0xa0],
    ["CLSID_XACTDebugEngine", 0xac],
    ["CLSID_XACTAuditionEngine", 0xab],
    ["CLSID_XACTEngine", 0xaa],
  ]);
  let i = 0;
  for (const [name, number] of family) {
    const key = uuidBytesLe(`0aa000${format(number, "02x")}-f404-11d9-bd7a-0010dc4f8f81`);
    yield ["_" + name, 0x6ff628 + 16 * i, key];
    i++;
  }
}
