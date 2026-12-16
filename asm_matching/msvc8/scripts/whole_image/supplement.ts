// Additional compiler and CRT contributions outside the game-function census.

import * as coff from "./coff.ts";
import { evidence } from "./compare.ts";
import * as metadata from "./metadata.ts";
import { Path, PyError, ValueError, at, b, bslice, eq, int, sorted, struct } from "./std.ts";

class StopIteration extends PyError {}

/** list.index(x), raising ValueError like Python. */
function index(list: string[], x: string): number {
  const i = list.indexOf(x);
  if (i < 0) throw new ValueError(`'${x}' is not in list`);
  return i;
}

export function completion_thunk(link: any): void {
  // Name the jump thunk of this import, not its address slot. LINK then keeps the thunk.
  link.args[index(link.args, "/INCLUDE:__imp__GetQueuedCompletionStatus@20")] =
    "/INCLUDE:_GetQueuedCompletionStatus@20";
}

export function runtime(link: any): void {
  // Use the real v8 vector iterators from the CRT. The oracle-only
  // compatibility stubs have different names and extra call boundaries.
  const found = (link.objects as [number, Path][]).filter(([, path]) => path.name === "d2_crt_impl.obj");
  if (found.length !== 1) {
    throw new ValueError(
      found.length ? "too many values to unpack (expected 1)" : "not enough values to unpack (expected 1, got 0)",
    );
  }
  const idx = found[0][0];
  link.args[idx] = "/alternatename:__eh_vector_constructor_iterator_@20=??_L@YGXPAXIHP6EX0@Z1@Z";
  link.args.push("/alternatename:__eh_vector_destructor_iterator_@16=??_M@YGXPAXIHP6EX0@Z@Z");
}

/** Merge the TU-local .CRT$XCU entries with the public constructor table. */
export function constructors(link: any): void {
  const live: string[] = [];
  const empty: string[] = [];
  for (const [i, , tu] of link.units as [number, unknown, string][]) {
    if (!["Help", "LogManager", "ClientModeInGame", "Cache", "CelCmp"].includes(tu.split("/").at(-1)!)) continue;
    const obj = new coff.Object(new Path(link.args[i]).read_bytes());
    let changed = false;
    obj.headers.forEach((h, k) => {
      const sec = k + 1;
      if (!bslice(obj.data, h, h + 8).equals(b(".CRT$XCU"))) return;
      if (obj.uint(h + 16) !== 4 || (obj.uint(h + 32) & 65535) !== 1) throw new ValueError(tu);
      const j = obj.table + 18 * obj.uint(obj.uint(h + 24) + 4);
      const key = obj.name(j);
      if (key.startsWith("??__EnColor@@") || key.startsWith("??__EgtCacheFileTime@@")) {
        obj.discard(struct.unpack_from("<h", obj.data, j + 12)[0]);
        empty.push(key);
      } else if (key.startsWith("??__E") && obj.data[j + 16] === 3) {
        obj.data[j + 16] = 2;
        live.push(key);
      } else {
        throw new ValueError(key);
      }
      obj.discard(sec);
      changed = true;
    });
    if (changed) link.save(i, tu, obj);
  }
  if (live.length !== 3 || empty.length !== 2) throw new ValueError("Unexpected initializer set");
  const startup = (link.objects as [number, Path][]).find(([, f]) => f.name === "startup.obj");
  if (!startup) throw new StopIteration();
  const i = startup[0];
  const old = new coff.Object(new Path(link.args[i]).read_bytes());
  const seq = [...old.symbols()].map(([j]) => old.name(j));
  const va = new Map<string, number>(evidence("funcmap").map((r: any) => [r["symbol"], int(r["start"], 16)]));
  const neu = [...sorted([...seq.slice(0, -1), ...live], (k) => at(va, k)), ...seq.slice(-1)];
  if (
    neu.length !== 66 ||
    !eq(
      neu.filter((k) => !live.includes(k)),
      seq,
    ) ||
    !neu.at(-1)!.startsWith("?StaticInitS_mainThread@")
  ) {
    throw new ValueError("Changed order of C++ constructors");
  }
  const obj = metadata.pack([
    ["_startup", b(".rdata"), Buffer.alloc(4 * neu.length), neu.map((name, j) => [4 * j, name] as [number, string])],
  ]);
  obj.data.set(b(".CRT$XCU"), obj.table);
  obj.data.set(b(".CRT$XCU"), 20);
  obj.put(56, 0x40300040);
  obj.data[obj.table + 32] = 0;
  const path = link.out.join("startup.obj");
  obj.write(path);
  link.args[i] = String(path);
}
