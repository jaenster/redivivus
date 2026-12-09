// Redivivus' own code, not recovered from any Blizzard binary.
//
// Writes drlg.golden, the map-generation test's golden file, from a dump of the 1.14d engine
// (docs/drlg.md, "The oracle"): one "drlg_seed" line per seed, then one "drlg_level" JSON line
// per level of all five acts. The golden file keeps the seed and, per level, the FNV-1a 64-bit
// hash of that level's JSON line as the engine wrote it. drlg_golden_test.cpp writes the same
// line for the tree and hashes it the same way.
//
// A level line written before the first seed line belongs to that seed (the dump wrote the
// spawn act's town first). When a seed has two lines for a level, the first one counts.
//
//   node Redivivus/Server/test/engine/drlg_golden.ts cross100_roads.jsonl > Redivivus/Server/test/engine/drlg.golden
import { readFileSync } from 'node:fs';

const FNV_OFFSET = 0xcbf29ce484222325n;
const FNV_PRIME = 0x100000001b3n;
const MASK = 0xffffffffffffffffn;

function fnv1a64(data: Buffer): bigint {
    let h = FNV_OFFSET;
    for (const b of data) h = ((h ^ BigInt(b)) * FNV_PRIME) & MASK;
    return h;
}

// An integer as int() reads it: surrounding whitespace, a sign, underscores between digits.
function pyInt(s: string): bigint {
    const m = /^[ \t\n\r\v\f]*([+-]?)([0-9]+(?:_[0-9]+)*)[ \t\n\r\v\f]*$/.exec(s);
    if (!m) throw new Error(`invalid literal for int() with base 10: '${s}'`);
    return BigInt(m[1] + m[2].replace(/_/g, ''));
}

function levelId(line: Buffer): bigint {
    const key = Buffer.from('"levelId":');
    const at = line.indexOf(key);
    if (at < 0) throw new Error('substring not found');
    const i = at + key.length;
    let j = i;
    while (j < line.length && line[j] >= 0x30 && line[j] <= 0x39) j++;
    return pyInt(line.subarray(i, j).toString('latin1'));
}

function main(): void {
    const args = process.argv.slice(2);
    if (args.length !== 1) {
        process.stderr.write('usage: drlg_golden.ts <dump.jsonl>\n');
        process.exit(1);
    }
    const data = readFileSync(args[0]);
    const seeds: [bigint, Map<bigint, bigint>][] = [];
    let pending: Buffer[] = [];
    const add = (levels: Map<bigint, bigint>, line: Buffer) => {
        const id = levelId(line);
        if (!levels.has(id)) levels.set(id, fnv1a64(line));
    };
    let start = 0;
    while (start < data.length) {
        const nl = data.indexOf(0x0a, start);
        const end = nl < 0 ? data.length : nl + 1;
        const raw = data.subarray(start, end);
        start = end;
        let n = raw.length;
        while (n > 0 && (raw[n - 1] === 0x0a || raw[n - 1] === 0x0d)) n--;
        const line = raw.subarray(0, n);
        const text = line.toString('latin1');
        if (text.startsWith('{"evt":"drlg_seed"')) {
            const parts = text.split('"seed":');
            if (parts.length < 2) throw new Error('list index out of range');
            const seed = pyInt(parts[1].replace(/\}+$/, '').split(',')[0]);
            seeds.push([seed, new Map()]);
            for (const p of pending) add(seeds[seeds.length - 1][1], p);
            pending = [];
        } else if (text.startsWith('{"evt":"drlg_level"')) {
            if (seeds.length) add(seeds[seeds.length - 1][1], line);
            else pending.push(line);
        }
    }
    const out: string[] = [];
    out.push('# drlg.golden: per seed, each level of the five acts and the FNV-1a 64 hash of its\n');
    out.push('# line in the 1.14d engine dump. Written by drlg_golden.ts; read by drlg_golden_test.cpp.\n');
    for (const [seed, levels] of seeds) {
        out.push(`seed ${seed}\n`);
        for (const id of [...levels.keys()].sort((a, b) => (a < b ? -1 : a > b ? 1 : 0))) {
            out.push(`${id} ${levels.get(id)!.toString(16).padStart(16, '0')}\n`);
        }
    }
    process.stdout.write(out.join(''));
}

main();
