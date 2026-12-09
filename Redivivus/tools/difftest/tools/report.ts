// Summarise a difftest results.jsonl as markdown.
//
//   node report.ts <results.jsonl> <spec.txt>
//
// Buckets per function:
//   equivalent   every input set agreed (a fault counts as agreeing when both sides
//                raised the same exception; the addresses differ by construction)
//   different    at least one input set disagreed on a value, a write or a register
//   crash        one side faulted or hung where the other returned
// The verdict on each difference (bug or harness artifact) is a human call and
// belongs in the run's report, not here.
//
// The input sets are printed as Python's json.dumps printed them (", " and ": " between
// items, non-ASCII escaped), so a report reads the same whichever version wrote it.
import { readFileSync } from 'node:fs';

type Json = null | boolean | { num: string } | string | Json[] | Map<string, Json>;

// A JSON value with its numbers kept as written and its keys in order.
function parse(text: string): Json {
    let i = 0;
    const ws = () => { while (i < text.length && ' \t\n\r'.includes(text[i])) i++; };
    const fail = (): never => { throw new Error(`bad JSON at ${i}: ${text.slice(i, i + 20)}`); };
    const str = (): string => {
        const m = /^"(?:[^"\\\x00-\x1f]|\\(?:["\\/bfnrt]|u[0-9a-fA-F]{4}))*"/.exec(text.slice(i));
        if (!m) fail();
        i += m![0].length;
        return JSON.parse(m![0]);
    };
    const value = (): Json => {
        ws();
        const ch = text[i];
        if (ch === '{') {
            i++;
            const obj = new Map<string, Json>();
            ws();
            if (text[i] === '}') { i++; return obj; }
            for (;;) {
                ws();
                if (text[i] !== '"') fail();
                const k = str();
                ws();
                if (text[i++] !== ':') fail();
                obj.set(k, value());
                ws();
                if (text[i] === ',') { i++; continue; }
                if (text[i++] === '}') return obj;
                fail();
            }
        }
        if (ch === '[') {
            i++;
            const arr: Json[] = [];
            ws();
            if (text[i] === ']') { i++; return arr; }
            for (;;) {
                arr.push(value());
                ws();
                if (text[i] === ',') { i++; continue; }
                if (text[i++] === ']') return arr;
                fail();
            }
        }
        if (ch === '"') return str();
        for (const [w, v] of [['true', true], ['false', false], ['null', null]] as const) {
            if (text.startsWith(w, i)) { i += w.length; return v; }
        }
        const m = /^-?(?:0|[1-9]\d*)(?:\.\d+)?(?:[eE][+-]?\d+)?/.exec(text.slice(i));
        if (!m) fail();
        i += m![0].length;
        return { num: m![0] };
    };
    const v = value();
    ws();
    if (i !== text.length) fail();
    return v;
}

const isNum = (v: Json): v is { num: string } => v !== null && typeof v === 'object' && !Array.isArray(v) && !(v instanceof Map);

// repr(float) for a finite double: the shortest round-trip digits, positional between 1e-4 and 1e16.
function floatRepr(x: number): string {
    if (Number.isNaN(x)) return 'NaN';
    if (!Number.isFinite(x)) return x > 0 ? 'Infinity' : '-Infinity';
    if (x === 0) return Object.is(x, -0) ? '-0.0' : '0.0';
    const [mant, e] = x.toExponential().split('e');
    const exp = Number(e);
    const neg = mant.startsWith('-');
    const digits = mant.replace('-', '').replace('.', '');
    let s: string;
    if (exp < -4 || exp >= 16) {
        s = digits[0] + (digits.length > 1 ? '.' + digits.slice(1) : '') + 'e' + (exp < 0 ? '-' : '+') + String(Math.abs(exp)).padStart(2, '0');
    } else if (exp < 0) {
        s = '0.' + '0'.repeat(-exp - 1) + digits;
    } else if (digits.length <= exp + 1) {
        s = digits + '0'.repeat(exp + 1 - digits.length) + '.0';
    } else {
        s = digits.slice(0, exp + 1) + '.' + digits.slice(exp + 1);
    }
    return (neg ? '-' : '') + s;
}

function numRepr(raw: string): string {
    if (/^-?\d+$/.test(raw)) return BigInt(raw).toString();
    return floatRepr(Number(raw));
}

function strRepr(s: string): string {
    let out = '"';
    for (const ch of s) {
        const c = ch.codePointAt(0)!;
        if (ch === '"') out += '\\"';
        else if (ch === '\\') out += '\\\\';
        else if (ch === '\n') out += '\\n';
        else if (ch === '\r') out += '\\r';
        else if (ch === '\t') out += '\\t';
        else if (ch === '\b') out += '\\b';
        else if (ch === '\f') out += '\\f';
        else if (c < 0x20 || c > 0x7e) {
            if (c > 0xffff) {
                const v = c - 0x10000;
                out += '\\u' + (0xd800 + (v >> 10)).toString(16).padStart(4, '0') + '\\u' + (0xdc00 + (v & 0x3ff)).toString(16).padStart(4, '0');
            } else out += '\\u' + c.toString(16).padStart(4, '0');
        } else out += ch;
    }
    return out + '"';
}

// json.dumps(v)
function dumps(v: Json | undefined): string {
    if (v === undefined || v === null) return 'null';
    if (v === true) return 'true';
    if (v === false) return 'false';
    if (typeof v === 'string') return strRepr(v);
    if (Array.isArray(v)) return '[' + v.map(dumps).join(', ') + ']';
    if (v instanceof Map) return '{' + [...v].map(([k, x]) => strRepr(k) + ': ' + dumps(x)).join(', ') + '}';
    return numRepr(v.num);
}

// str(v), as an f-string prints a value.
function pystr(v: Json | undefined): string {
    if (v === undefined || v === null) return 'None';
    if (v === true) return 'True';
    if (v === false) return 'False';
    if (typeof v === 'string') return v;
    if (Array.isArray(v) || v instanceof Map) return reprOf(v);
    return numRepr(v.num);
}

function reprOf(v: Json): string {
    if (v === null) return 'None';
    if (v === true) return 'True';
    if (v === false) return 'False';
    if (typeof v === 'string') return "'" + v.replace(/\\/g, '\\\\').replace(/'/g, "\\'") + "'";
    if (Array.isArray(v)) return '[' + v.map(reprOf).join(', ') + ']';
    if (v instanceof Map) return '{' + [...v].map(([k, x]) => reprOf(k) + ': ' + reprOf(x)).join(', ') + '}';
    return numRepr(v.num);
}

const truthy = (v: Json | undefined): boolean => {
    if (v === undefined || v === null || v === false || v === '') return false;
    if (Array.isArray(v)) return v.length > 0;
    if (v instanceof Map) return v.size > 0;
    if (isNum(v)) return Number(v.num) !== 0;
    return true;
};

type Rec = Map<string, Json>;
const get = (d: Json | undefined, k: string): Json | undefined => (d instanceof Map ? d.get(k) : undefined);
const need = (d: Rec, k: string): Json => {
    if (!d.has(k)) throw new Error(`KeyError: '${k}'`);
    return d.get(k)!;
};
const int = (d: Rec, k: string): number => {
    const v = need(d, k);
    if (!isNum(v)) throw new Error(`${k} is not a number`);
    return Number(v.num);
};

function bucket(d: Rec): string {
    if (truthy(need(d, 'diff'))) return 'different';
    if (truthy(need(d, 'fault_orig_only')) || truthy(need(d, 'fault_ours_only')) || truthy(need(d, 'timeout_one_side'))) return 'crash';
    return 'equivalent';
}

function main(): void {
    const [resultsPath, specPath] = process.argv.slice(2);
    // Python's text-mode line split: universal newlines, a line ending at \n.
    const lines = readFileSync(resultsPath, 'utf8').replace(/\r\n?/g, '\n').split(/(?<=\n)/);
    let res = lines.filter((l) => l.trim()).map((l) => parse(l) as Rec);
    const wedged = res.filter((d) => truthy(d.get('wedged')));
    res = res.filter((d) => !truthy(d.get('wedged')));
    const vc8 = new Map<string, string>();
    try {
        for (const line of readFileSync(specPath + '.tsv', 'utf8').replace(/\r\n?/g, '\n').split(/(?<=\n)/)) {
            if (!line) continue;
            const c = line.replace(/\n$/, '').split('\t');
            vc8.set(c[0], c[2]);
        }
    } catch (e) {
        if (!(e instanceof Error && 'code' in e)) throw e;
    }
    const by: Record<string, Rec[]> = { equivalent: [], different: [], crash: [] };
    for (const d of res) by[bucket(d)].push(d);
    const out: string[] = [];
    const print = (s: string) => out.push(s + '\n');
    const orig = (d: Rec) => pystr(need(d, 'orig'));
    print(`# difftest summary\n\n${res.length} functions, ${res.length ? pystr(need(res[0], 'iters')) : '0'} input sets each.\n`);
    print('|bucket|functions|VC8 MATCH among them|\n|-|-|-|');
    for (const [k, v] of Object.entries(by)) {
        print(`|${k}|${v.length}|${v.filter((d) => vc8.get(orig(d)) === 'MATCH').length}|`);
    }
    print('\n|1.14d|function|VC8|equal|equal fault|diff|fault orig only|fault ours only|timeout|verdict|\n|-|-|-|-|-|-|-|-|-|-|');
    for (const d of res) {
        const to = int(d, 'equal_timeout') + int(d, 'timeout_one_side');
        print(`|${orig(d)}|${pystr(need(d, 'name'))}|${vc8.get(orig(d)) ?? '?'}|${pystr(need(d, 'equal'))}|${pystr(need(d, 'equal_fault'))}|${pystr(need(d, 'diff'))}|` +
            `${pystr(need(d, 'fault_orig_only'))}|${pystr(need(d, 'fault_ours_only'))}|${to}|${bucket(d)}|`);
    }
    for (const d of res) {
        if (bucket(d) === 'equivalent') continue;
        const mv = d.get('minimal');
        const m = truthy(mv) ? mv : new Map<string, Json>();
        print(`\n## ${orig(d)} ${pystr(need(d, 'name'))}\n`);
        print(`- first failure: \`${pystr(need(need(d, 'first_failure') as Rec, 'what'))}\``);
        print(`- minimal input: \`${dumps(get(m, 'input'))}\``);
        print(`- minimal diff: \`${pystr(get(m, 'what'))}\``);
        if (truthy(d.get('abi'))) print(`- ABI note: \`${pystr(d.get('abi'))}\``);
    }
    if (wedged.length) {
        print("\n## Wedged\n\nThe host stopped making progress (a wild write into wine's own memory); no verdict:\n");
        for (const d of wedged) print(`- id ${pystr(need(d, 'id'))} ${pystr(d.get('name'))}`);
    }
    const weak = res.filter((d) => int(d, 'equal') < Math.floor(int(d, 'iters') / 10));
    if (weak.length) {
        print('\n## Weak coverage\n\nFewer than 10% of input sets returned normally on both sides, so equivalence rests mostly on agreeing faults:\n');
        for (const d of weak) print(`- ${orig(d)} ${pystr(need(d, 'name'))}: ${pystr(need(d, 'equal'))} returned, ${pystr(need(d, 'equal_fault'))} faulted on both`);
    }
    process.stdout.write(out.join(''));
}

main();
