#!/usr/bin/env python3
# Redivivus' own code, not recovered from any Blizzard binary.
#
# Writes drlg.golden, the map-generation test's golden file, from a dump of the 1.14d engine
# (docs/drlg.md, "The oracle"): one "drlg_seed" line per seed, then one "drlg_level" JSON line
# per level of all five acts. The golden file keeps the seed and, per level, the FNV-1a 64-bit
# hash of that level's JSON line as the engine wrote it. drlg_golden_test.cpp writes the same
# line for the tree and hashes it the same way.
#
# A level line written before the first seed line belongs to that seed (the dump wrote the
# spawn act's town first). When a seed has two lines for a level, the first one counts.
#
#   drlg_golden.py cross100_roads.jsonl > Redivivus/Server/test/engine/drlg.golden
import sys

FNV_OFFSET = 0xcbf29ce484222325
FNV_PRIME = 0x100000001b3


def fnv1a64(data):
    h = FNV_OFFSET
    for b in data:
        h = ((h ^ b) * FNV_PRIME) & 0xffffffffffffffff
    return h


def level_id(line):
    key = b'"levelId":'
    i = line.index(key) + len(key)
    j = i
    while line[j:j + 1].isdigit():
        j += 1
    return int(line[i:j])


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: drlg_golden.py <dump.jsonl>")
    seeds = []
    pending = []
    with open(sys.argv[1], 'rb') as f:
        for raw in f:
            line = raw.rstrip(b'\r\n')
            if line.startswith(b'{"evt":"drlg_seed"'):
                seed = int(line.split(b'"seed":')[1].rstrip(b'}').split(b',')[0])
                seeds.append((seed, {}))
                for p in pending:
                    seeds[-1][1].setdefault(level_id(p), fnv1a64(p))
                pending = []
            elif line.startswith(b'{"evt":"drlg_level"'):
                if seeds:
                    seeds[-1][1].setdefault(level_id(line), fnv1a64(line))
                else:
                    pending.append(line)
    out = sys.stdout
    out.write('# drlg.golden: per seed, each level of the five acts and the FNV-1a 64 hash of its\n')
    out.write('# line in the 1.14d engine dump. Written by drlg_golden.py; read by drlg_golden_test.cpp.\n')
    for seed, levels in seeds:
        out.write('seed %d\n' % seed)
        for lid in sorted(levels):
            out.write('%d %016x\n' % (lid, levels[lid]))


if __name__ == '__main__':
    main()
