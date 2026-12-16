// Place the D2Hell routines in the gaps between audited functions.
//
// D2HellRoot.cpp defines them. The function census lists only some.

import * as coff from "./coff.ts";
import { Path, PyError, ValueError, u32 } from "./std.ts";

class StopIteration extends PyError {}

export const UNIT = "Source/D2Hell/D2HellRoot";
export const HELPERS = [
  "StringEqual",
  "IsDigit",
  "FogParseFieldValue",
  "IsSpace",
  "SkipSpace",
  "CopyToken",
  "FogFindCharInString",
  "PathDirname",
  "PathFilename",
  "TrimTrailingSlash",
];
// sFindMPQOnCd's directory helper is a private function, like its two neighbours.
export const PRIVATE = new Map<number, [string, string]>([[0x5170e7, [UNIT, "?sGetModuleDirectory@D2Hell@@YAXPAD@Z"]]]);

function one<T>(items: T[]): T {
  if (items.length !== 1) {
    throw new ValueError(
      items.length ? "too many values to unpack (expected 1)" : "not enough values to unpack (expected 1, got 0)",
    );
  }
  return items[0];
}

/** list.index(x), raising ValueError like Python. */
function index(list: string[], x: string): number {
  const i = list.indexOf(x);
  if (i < 0) throw new ValueError(`'${x}' is not in list`);
  return i;
}

export function order(c: any): void {
  const unit = (c.units as [number, unknown, string][]).find(([, , tu]) => tu === "Source/D2Hell/D2HellRoot");
  if (!unit) throw new StopIteration();
  const p = new Path(c.args[unit[0]]);
  const b = new coff.Object(p.read_bytes());
  const names = [...b.symbols()]
    .filter(([, v, s, t]) => s > 0 && t === 32 && !v && !(b.uint(b.headers.at(s - 1)! + 36) & 0x800))
    .map(([at]) => b.name(at));

  const symbol = (prefix: string) => one(names.filter((n) => n.startsWith(prefix)));

  const before: [string, string[]][] = [
    ["?LinkedListGetNodePointer@D2Hell@", ["?Front@?$Link@X@", "?Next@?$Link@X@", "?Reset@?$Link@X@"]],
    [
      "?LinkedListGetOffset@D2Hell@",
      ["?ResetHead@?$List@X@", "?Advance@MessageList@", "?Front@?$List@X@", "??0?$Link@X@", "??1?$Link@X@"],
    ],
    ["?LinkedListRemoveNode@D2Hell@", ["?Reset@?$List@X@"]],
    ["?TSListTMessageSourceUnlinkAll@D2Hell@", ["??0?$Link@UMessage@", "??1?$Link@UMessage@", "??0?$List@X@"]],
    ["?TSListTMessageSourceClear@D2Hell@", ["??0?$List@UMessage@"]],
    ["?FaultRegisterErrorHandler@D2Hell@", ["?InitializeFaultHandlerList@D2Hell@"]],
  ];
  const ord: string[] = c.order;
  for (const [key, items] of before) {
    const j = index(ord, symbol(key));
    ord.splice(j, 0, ...items.map(symbol));
  }
  ord.splice(index(ord, "r517128"), 0, "r5170e7");
  // Ten text and path helpers follow StringLength, from 006c9a46 to 006c9b6a.
  const j = index(ord, symbol("?StringLength@D2Hell@")) + 1;
  ord.splice(j, 0, ...HELPERS.map((name) => symbol(`?${name}@D2Hell@`)));
}

// The ordered link lacks the routines outside the census and uses a coarse
// alignment to keep the later regions stable. With all of them placed, the
// ordinary alignment fits.

export function align_root(link: any): void {
  const unit = (link.units as [number, unknown, string][]).find((u) => u[2] === "Source/D2Hell/D2HellRoot");
  if (!unit) throw new StopIteration();
  const [i, , tu] = unit;
  const obj = new coff.Object(new Path(link.args[i]).read_bytes());
  const sec = one(
    [...obj.symbols()]
      .filter(
        ([at, , s, t]) =>
          obj.text.has(s) && t === 32 && obj.name(at).startsWith("?D2FileGetSignerOrganization@D2Hell@"),
      )
      .map(([, , s]) => s),
  );
  const h = obj.text.get(sec)!;
  if ((obj.uint(h + 36) & 0xf00000) !== 0xa00000) throw new ValueError("Unexpected probe alignment");
  obj.put(h + 36, u32((obj.uint(h + 36) & ~0xf00000) | 0x500000));
  link.save(i, tu, obj);
}
