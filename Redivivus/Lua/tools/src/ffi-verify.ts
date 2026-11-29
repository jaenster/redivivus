// Verify the raw tier's record layouts on one target and write generated/ffi/verified-<arch>.tsv:
// the compiler's layout dump (target d2_lua_ffi_dump, built with the game's flags of that target)
// against LuaJIT's view of the declarations made from it (the host test of that target,
// d2_lua_host_test --ffi-layout). A record is ok when its size and alignment, every member's
// offset and size and every bitfield's bits agree; one that embeds a record that is not ok is not
// ok either. Then run node src/gen.ts, which declares only what the lists hold.
//
//   node src/ffi-verify.ts --arch i686  --dump <build>/d2_lua_ffi_dump.exe  --host-test <luatest>/d2_lua_host_test.exe
//   node src/ffi-verify.ts --arch arm64 --dump <build>/d2_lua_ffi_dump      --host-test <luatest>/d2_lua_host_test
//
// A .exe runs under wine (WINEPREFIX and WINEDEBUG as set). --keep DIR keeps the dump, the
// declarations and the probe's answers there.

import { execFileSync } from "node:child_process";
import * as fs from "node:fs";
import * as os from "node:os";
import * as path from "node:path";
import { type Arch, ARCHES, archDecls, archInfoFromDump, FfiError, hashText, parseDump, probeCdef, type Verified, verifiedPath, verifiedTsv } from "./ffi.ts";
import { readRecords } from "./records.ts";

const TOOLS = path.resolve(import.meta.dirname, "..");
const LUA = path.resolve(TOOLS, "..");
const ROOT = path.resolve(LUA, "../..");

function run(exe: string, args: string[]): string {
    const wine = exe.endsWith(".exe") && process.platform !== "win32";
    const cmd = wine ? "wine" : exe;
    const argv = wine ? [exe, ...args] : args;
    return execFileSync(cmd, argv, { encoding: "utf8", maxBuffer: 1 << 28, env: { WINEDEBUG: "-all", ...process.env } });
}

function arg(name: string): string | undefined {
    const i = process.argv.indexOf(name);
    return i >= 0 ? process.argv[i + 1] : undefined;
}

function main(): number {
    const arch = arg("--arch") as Arch | undefined;
    const dumpExe = arg("--dump");
    const hostTest = arg("--host-test");
    if (!arch || !ARCHES.includes(arch) || !dumpExe || !hostTest) {
        console.error(`usage: node src/ffi-verify.ts --arch ${ARCHES.join("|")} --dump <d2_lua_ffi_dump> --host-test <d2_lua_host_test>`);
        return 2;
    }
    const keep = arg("--keep");
    const dir = keep ?? fs.mkdtempSync(path.join(os.tmpdir(), "ffi-verify-"));
    fs.mkdirSync(dir, { recursive: true });
    const db = readRecords(ROOT);
    console.log(`ffi-verify: ${arch}: running ${dumpExe}`);
    const dumpText = run(dumpExe, []);
    fs.writeFileSync(path.join(dir, "dump.tsv"), dumpText);
    const dump = parseDump(dumpText);
    const { info, notes } = archInfoFromDump(arch, dump);
    const decls = archDecls(db, info);
    const cdefFile = path.join(dir, "cdef.txt");
    fs.writeFileSync(cdefFile, probeCdef(decls));
    console.log(`ffi-verify: ${arch}: ${dump.records.size} records compiled, ${decls.records.size} declared to LuaJIT; probing with ${hostTest}`);
    const answers = run(hostTest, ["--ffi-layout", cdefFile, path.join(dir, "dump.tsv")]);
    fs.writeFileSync(path.join(dir, "probe.tsv"), answers);
    const cdefErrors = new Map<string, string>();
    const probed = new Map<string, string>();
    for (const line of answers.split(/\r?\n/)) {
        const f = line.split("\t");
        if (f[0] === "E") cdefErrors.set(f[1], f.slice(2).join(" "));
        else if (f[0] === "V") probed.set(f[1], f.slice(2).join(" "));
    }
    if (cdefErrors.has("prelude")) throw new FfiError(`the prelude does not declare: ${cdefErrors.get("prelude")}`);
    const verdicts = new Map<string, { hash: string; why: string }>();
    for (const cname of [...dump.records.keys()].sort()) {
        const e = decls.records.get(cname);
        let why: string;
        if (notes.has(cname)) why = notes.get(cname)!;
        else if (decls.failed.has(cname)) why = decls.failed.get(cname)!;
        else if (cdefErrors.has(cname)) why = `luajit: ${cdefErrors.get(cname)}`;
        else why = probed.get(cname) ?? "the probe did not report it";
        verdicts.set(cname, { hash: e ? hashText(e.text) : "-", why });
    }
    // A record that embeds one that is not ok is not ok.
    for (let changed = true; changed;) {
        changed = false;
        for (const cname of decls.order) {
            const v = verdicts.get(cname)!;
            if (v.why !== "ok") continue;
            const bad = [...decls.records.get(cname)!.deps].find((d) => verdicts.get(d)?.why !== "ok");
            if (bad) {
                v.why = `it embeds ${bad}, which is not ok`;
                changed = true;
            }
        }
    }
    const compiler = dumpText.split(/\r?\n/).find((l) => l.startsWith("I\t"))?.split("\t")[1];
    const v: Verified = {
        arch,
        header: [
            `The raw tier's record layouts verified on ${arch}: written by Redivivus/Lua/tools/src/ffi-verify.ts, read by tools/src/gen.ts.`,
            "Rows: S a typedef name's fact, A a typedef name that is a record, C a record this target compiles (variant, kind),",
            "M a conditional member it has, V a record's verdict for the declaration of that hash (ok, or why not).",
            ...(compiler ? [`compiler: ${compiler}`] : []),
        ],
        info,
        verdicts,
    };
    const out = verifiedPath(LUA, arch);
    fs.mkdirSync(path.dirname(out), { recursive: true });
    fs.writeFileSync(out, verifiedTsv(v));
    const ok = [...verdicts.values()].filter((x) => x.why === "ok").length;
    console.log(`ffi-verify: ${arch}: ${ok} of ${verdicts.size} records ok; wrote ${path.relative(ROOT, out)}`);
    const reasons = new Map<string, number>();
    for (const x of verdicts.values()) {
        if (x.why === "ok") continue;
        const k = x.why.replace(/member [\w.]+/, "member X").replace(/embeds \w+/, "embeds X").replace(/compiler \d+, luajit \d+/, "compiler N, luajit M")
            .replace(/bit \d+ width \d+ in the compiler, bit -?\d+ width \d+ in luajit/, "bits differ").replace(/\(.*\)$/, "").replace(/: .*$/, (m) => m.length > 60 ? ": ..." : m);
        reasons.set(k, (reasons.get(k) ?? 0) + 1);
    }
    for (const [k, n] of [...reasons].sort((a, b) => b[1] - a[1]).slice(0, 15)) console.log(`  ${n}  ${k}`);
    if (!keep) fs.rmSync(dir, { recursive: true, force: true });
    return 0;
}

try {
    process.exit(main());
} catch (e) {
    if (e instanceof FfiError) {
        console.error(`ffi-verify: ${e.message}`);
        process.exit(1);
    }
    throw e;
}
