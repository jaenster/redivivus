//! The byte-match coverage of the 1.14d functions a test can reach, or did run.
//!
//!   oracle-zig closure [--root R] [--exe Game.exe] [--audit audit.tsv] [--no-tables] [--list] ENTRY...
//!   oracle-zig closure [--root R] --calls CALLS --binary TEST.exe [--audit audit.tsv] [--list]
//!
//! The second form reads what a run executed: CALLS is the file an instrumented engine test wrote
//! (RD_TEST_CALLS_OUT, a build with -finstrument-functions -DD2_ENGINE_TEST_CALLS=1, see
//! Redivivus/Server/test/engine), TEST.exe the program that wrote it. Each recorded function is
//! named from the program's symbols and found in audit.tsv by its qualified name; the tree's own
//! functions that Game.exe has no row for (inline helpers, Redivivus code) are counted apart.
//! The first form needs no run and over-approximates: it is the static closure below.
//!
//! ENTRY is a function's address (hex, 0x optional) or its name as audit.tsv spells it (the full
//! qualified name, or the last component when that is unique). The closure is read from the
//! original binary, not from the tree: every function the entry points call, jump to or take the
//! address of, transitively, found by disassembling Game.exe over the function ranges of
//! evidence/audit.tsv. A function's address in a data table (a dispatch table, a struct of
//! callbacks) is followed too when the code references the table: up to 64 consecutive dwords
//! from the referenced address that are function starts. --no-tables leaves those out.
//!
//! Each function in the closure carries its audit status: MATCH is the original's code byte for
//! byte, anything else (INSN_MATCH, INSN_COUNT_MATCH, OUR+n, OUR-n) is where the tree may still
//! behave differently from 1.14d. Prints the totals, the statuses, and every function that is not
//! MATCH (--list: every function).
//!
//! Game.exe: --exe, else $D2_GAME_EXE. audit.tsv: --audit, else the oracle's evidence/audit.tsv.
//!
//! The order the references of one function are followed in decides whether a function reached
//! both ways is reported as reached by code or by a table; it is the iteration order of a CPython
//! set of the referenced addresses (PySet below), the order closure-coverage.py had.
const std = @import("std");
const builtin = @import("builtin");
const c = @import("c");
const cli = @import("cli.zig");
const proc = @import("proc.zig");
const util = @import("util.zig");

const gpa = util.gpa;
const TABLE_DWORDS = 64;

const USAGE =
    \\usage: oracle-zig closure [-h] [--root ROOT] [--exe EXE] [--audit AUDIT] [--no-tables] [--list]
    \\                          [--calls CALLS] [--binary BINARY]
    \\                          [entries ...]
    \\
;

const Func = struct { start: i64, end: i64, name: []const u8, status: []const u8 };

fn lessFunc(_: void, a: Func, b: Func) bool {
    if (a.start != b.start) return a.start < b.start;
    if (a.end != b.end) return a.end < b.end;
    const o = std.mem.order(u8, a.name, b.name);
    if (o != .eq) return o == .lt;
    return std.mem.order(u8, a.status, b.status) == .lt;
}

fn lessStr(_: void, a: []const u8, b: []const u8) bool {
    return std.mem.order(u8, a, b) == .lt;
}

const Section = struct { start: i64, size: i64, raw: []const u8, chars: u32 };

const Image = struct {
    sections: []Section,

    fn load(path: []const u8) !Image {
        const data = try util.readFile(path);
        const pe = rd32(data, 0x3c);
        const nsec = rd16(data, pe + 6);
        const opt = pe + 24;
        const base = rd32(data, opt + 28);
        const sec = opt + rd16(data, pe + 20);
        var list: std.ArrayList(Section) = .empty;
        var i: usize = 0;
        while (i < nsec) : (i += 1) {
            const o = sec + i * 40;
            const vsize = rd32(data, o + 8);
            const va = rd32(data, o + 12);
            const rawsize = rd32(data, o + 16);
            const rawptr = rd32(data, o + 20);
            const chars: u32 = @intCast(rd32(data, o + 36));
            const lo = @min(rawptr, data.len);
            const hi = @min(rawptr + rawsize, data.len);
            try list.append(gpa, .{ .start = @intCast(base + va), .size = @intCast(@max(vsize, rawsize)), .raw = data[lo..hi], .chars = chars });
        }
        return .{ .sections = list.items };
    }

    /// n bytes at va, zero-padded past the section's raw data; null outside every section.
    fn read(img: *const Image, va: i64, n: i64) ?[]u8 {
        for (img.sections) |s| {
            if (s.start <= va and va < s.start + s.size) {
                const len: usize = @intCast(@max(n, 0));
                const out = gpa.alloc(u8, len) catch @panic("out of memory");
                @memset(out, 0);
                const off: usize = @intCast(va - s.start);
                if (off < s.raw.len) {
                    const k = @min(len, s.raw.len - off);
                    @memcpy(out[0..k], s.raw[off .. off + k]);
                }
                return out;
            }
        }
        return null;
    }

    fn isData(img: *const Image, va: i64) bool {
        for (img.sections) |s| {
            if (s.start <= va and va < s.start + s.size) return (s.chars & 0x20000000) == 0;
        }
        return false;
    }
};

fn rd32(d: []const u8, o: usize) usize {
    return std.mem.readInt(u32, d[o..][0..4], .little);
}

fn rd16(d: []const u8, o: usize) usize {
    return std.mem.readInt(u16, d[o..][0..2], .little);
}

/// A CPython set of non-negative ints below 2**61 - 1 (hash(x) == x), inserted into and then
/// iterated in table order, as setobject.c does it: linear probes of 9, perturbed rehash, the
/// table grown to 4x its used count when it is three fifths full.
const PySet = struct {
    table: []?u64,
    fill: usize = 0,
    used: usize = 0,

    const LINEAR_PROBES = 9;
    const PERTURB_SHIFT = 5;

    fn init() !PySet {
        const t = try gpa.alloc(?u64, 8);
        @memset(t, null);
        return .{ .table = t };
    }

    fn add(s: *PySet, key: u64) !void {
        const mask = s.table.len - 1;
        var i: usize = @intCast(key & mask);
        var perturb: usize = @intCast(key);
        while (true) {
            var e = i;
            var probes: usize = if (i + LINEAR_PROBES <= mask) LINEAR_PROBES else 0;
            while (true) {
                if (s.table[e]) |k| {
                    if (k == key) return;
                } else {
                    s.table[e] = key;
                    s.fill += 1;
                    s.used += 1;
                    if (s.fill * 5 < mask * 3) return;
                    return s.resize(if (s.used > 50000) s.used * 2 else s.used * 4);
                }
                e += 1;
                if (probes == 0) break;
                probes -= 1;
            }
            perturb >>= PERTURB_SHIFT;
            i = (i *% 5 +% 1 +% perturb) & mask;
        }
    }

    fn resize(s: *PySet, minused: usize) !void {
        var size: usize = 8;
        while (size <= minused) size <<= 1;
        const old = s.table;
        s.table = try gpa.alloc(?u64, size);
        @memset(s.table, null);
        const mask = size - 1;
        for (old) |slot| if (slot) |key| {
            var i: usize = @intCast(key & mask);
            var perturb: usize = @intCast(key);
            outer: while (true) {
                if (s.table[i] == null) {
                    s.table[i] = key;
                    break;
                }
                if (i + LINEAR_PROBES <= mask) {
                    var j: usize = 1;
                    while (j <= LINEAR_PROBES) : (j += 1) if (s.table[i + j] == null) {
                        s.table[i + j] = key;
                        break :outer;
                    };
                }
                perturb >>= PERTURB_SHIFT;
                i = (i *% 5 +% 1 +% perturb) & mask;
            }
        };
        s.fill = s.used;
    }
};

/// int(s, 16): surrounding whitespace, a sign, an optional 0x, and underscores between digits.
fn pyHex(s0: []const u8) ?i64 {
    var s = proc.strip(s0);
    var neg = false;
    if (s.len > 0 and (s[0] == '+' or s[0] == '-')) {
        neg = s[0] == '-';
        s = s[1..];
    }
    if (s.len >= 2 and s[0] == '0' and (s[1] == 'x' or s[1] == 'X')) {
        s = s[2..];
        if (s.len > 0 and s[0] == '_') s = s[1..];
    }
    if (s.len == 0) return null;
    var v: i64 = 0;
    var prev_us = true;
    for (s) |ch| {
        if (ch == '_') {
            if (prev_us) return null;
            prev_us = true;
            continue;
        }
        const d = std.fmt.charToDigit(ch, 16) catch return null;
        v = std.math.mul(i64, v, 16) catch return null;
        v += d;
        prev_us = false;
    }
    if (prev_us) return null;
    return if (neg) -v else v;
}

fn loadAudit(path: []const u8) ![]Func {
    var funcs: std.ArrayList(Func) = .empty;
    var it = util.Lines{ .data = try util.readFile(path) };
    const header = try util.split(it.next() orelse "", '\t');
    var cs: ?usize = null;
    var ce: ?usize = null;
    var cn: ?usize = null;
    var ct: ?usize = null;
    for (header, 0..) |h, i| {
        if (std.mem.eql(u8, h, "start")) cs = i;
        if (std.mem.eql(u8, h, "end")) ce = i;
        if (std.mem.eql(u8, h, "name")) cn = i;
        if (std.mem.eql(u8, h, "status")) ct = i;
    }
    if (cs == null or ce == null or cn == null or ct == null) cli.exitMsg("closure-coverage: {s} has no start, end, name and status columns", .{path});
    while (it.next()) |line| {
        const r = try util.split(line, '\t');
        try funcs.append(gpa, .{
            .start = pyHex(r[cs.?]) orelse return error.BadAudit,
            .end = pyHex(r[ce.?]) orelse return error.BadAudit,
            .name = r[cn.?],
            .status = r[ct.?],
        });
    }
    std.mem.sort(Func, funcs.items, {}, lessFunc);
    return funcs.items;
}

const Index = struct {
    funcs: []Func,
    starts: []i64,
    by_start: std.AutoHashMapUnmanaged(i64, Func) = .empty,

    fn init(funcs: []Func) !Index {
        var x = Index{ .funcs = funcs, .starts = try gpa.alloc(i64, funcs.len) };
        for (funcs, 0..) |f, i| {
            x.starts[i] = f.start;
            try x.by_start.put(gpa, f.start, f);
        }
        return x;
    }

    fn containing(x: *const Index, va: i64) ?Func {
        // bisect_right(starts, va) - 1
        var lo: usize = 0;
        var hi: usize = x.starts.len;
        while (lo < hi) {
            const mid = (lo + hi) / 2;
            if (va < x.starts[mid]) hi = mid else lo = mid + 1;
        }
        if (lo == 0) return null;
        const f = x.funcs[lo - 1];
        if (f.start <= va and va < f.end) return f;
        return null;
    }
};

const Via = std.AutoArrayHashMapUnmanaged(i64, []const u8);

pub fn main(args: []const []const u8) !void {
    const p = cli.parse(args, &.{
        .{ .long = "--root" },
        .{ .long = "--exe" },
        .{ .long = "--audit" },
        .{ .long = "--no-tables", .value = false },
        .{ .long = "--list", .value = false },
        .{ .long = "--calls" },
        .{ .long = "--binary" },
    }, USAGE);
    const audit_path = p.get("--audit") orelse try util.join(try cli.root(p.get("--root")), "evidence/audit.tsv");
    const list_all = p.flag("--list");
    if (p.get("--calls")) |calls| return fromCalls(calls, p.get("--binary"), audit_path, list_all);
    if (p.pos.len == 0) {
        cli.sayErr(USAGE);
        cli.sayErr("oracle-zig closure: error: no entry points\n");
        std.process.exit(2);
    }
    const exe = p.get("--exe") orelse util.getenv("D2_GAME_EXE") orelse cli.exitMsg("closure-coverage: no Game.exe (--exe or $D2_GAME_EXE)", .{});

    const img = try Image.load(exe);
    const funcs = try loadAudit(audit_path);
    var x = try Index.init(funcs);

    var entries: std.ArrayList(i64) = .empty;
    for (p.pos) |e| {
        var f: ?Func = null;
        if (pyHex(e)) |va| {
            f = x.by_start.get(va) orelse x.containing(va);
        } else {
            var hits: std.ArrayList(Func) = .empty;
            for (funcs) |g| if (std.mem.eql(u8, g.name, e)) try hits.append(gpa, g);
            if (hits.items.len == 0) for (funcs) |g| {
                const last = if (std.mem.lastIndexOf(u8, g.name, "::")) |k| g.name[k + 2 ..] else g.name;
                if (std.mem.eql(u8, last, e)) try hits.append(gpa, g);
            };
            if (hits.items.len != 1) cli.exitMsg("closure-coverage: {s} names {d} functions", .{ e, hits.items.len });
            f = hits.items[0];
        }
        const ff = f orelse cli.exitMsg("closure-coverage: no function at {s}", .{e});
        try entries.append(gpa, ff.start);
    }

    var h: c.csh = 0;
    if (c.cs_open(c.CS_ARCH_X86, c.CS_MODE_32, &h) != c.CS_ERR_OK) return error.Capstone;
    _ = c.cs_option(h, c.CS_OPT_DETAIL, c.CS_OPT_ON);
    const insn = c.cs_malloc(h);

    const no_tables = p.flag("--no-tables");
    var via: Via = .empty;
    for (entries.items) |s| try via.put(gpa, s, "entry");
    var work: std.ArrayList(i64) = .empty;
    try work.appendSlice(gpa, entries.items);
    while (work.pop()) |start| {
        const f = x.by_start.get(start).?;
        const code = img.read(f.start, f.end - f.start) orelse continue;
        var refs = try PySet.init();
        var ptr: [*c]const u8 = code.ptr;
        var n: usize = code.len;
        var addr: u64 = @intCast(f.start);
        while (n > 0 and c.cs_disasm_iter(h, &ptr, &n, &addr, insn)) {
            const d = insn.*.detail.*.unnamed_0.x86;
            for (d.operands[0..d.op_count]) |op| {
                if (op.type == c.X86_OP_IMM) {
                    try refs.add(@as(u32, @truncate(@as(u64, @bitCast(op.unnamed_0.imm)))));
                } else if (op.type == c.X86_OP_MEM and op.unnamed_0.mem.disp != 0) {
                    try refs.add(@as(u32, @truncate(@as(u64, @bitCast(op.unnamed_0.mem.disp)))));
                }
            }
        }
        for (refs.table) |slot| {
            const ref: i64 = @intCast(slot orelse continue);
            var g = x.by_start.get(ref);
            if (g == null) {
                g = if (!img.isData(ref)) x.containing(ref) else null;
                if (g != null and g.?.start == start) continue; // a branch inside this function
            }
            if (g) |gg| {
                if (!via.contains(gg.start)) {
                    try via.put(gpa, gg.start, "code");
                    try work.append(gpa, gg.start);
                }
                continue;
            }
            if (no_tables or !img.isData(ref)) continue;
            const table = img.read(ref, TABLE_DWORDS * 4) orelse continue;
            var k: usize = 0;
            while (k < table.len) : (k += 4) {
                const pv: i64 = std.mem.readInt(u32, table[k..][0..4], .little);
                if (x.by_start.get(pv)) |gg| if (!via.contains(gg.start)) {
                    try via.put(gpa, gg.start, "table");
                    try work.append(gpa, gg.start);
                };
            }
        }
    }

    var closure: std.ArrayList(Func) = .empty;
    var table_only: usize = 0;
    var vit = via.iterator();
    while (vit.next()) |e| {
        try closure.append(gpa, x.by_start.get(e.key_ptr.*).?);
        if (std.mem.eql(u8, e.value_ptr.*, "table")) table_only += 1;
    }
    std.mem.sort(Func, closure.items, {}, lessFunc);

    var head: std.ArrayList(u8) = .empty;
    try head.appendSlice(gpa, "entries: ");
    for (entries.items, 0..) |s, i| {
        if (i > 0) try head.appendSlice(gpa, ", ");
        try head.print(gpa, "{x:0>8} {s}", .{ @as(u64, @intCast(s)), x.by_start.get(s).?.name });
    }
    var out = cli.Out{};
    try report(&out, closure.items, &via, list_all, head.items, try std.fmt.allocPrint(gpa, "({d} reached through a data table only)", .{table_only}));
    try out.flush();
}

fn pct(out: *cli.Out, a: usize, b: usize) !void {
    try util.fixed(&out.buf, "%.1f", 100.0 * @as(f64, @floatFromInt(a)) / @as(f64, @floatFromInt(b)));
}

fn report(out: *cli.Out, closure: []const Func, via: *const Via, list_all: bool, head: []const u8, note: []const u8) !void {
    if (closure.len == 0) cli.exitMsg("closure-coverage: no function of the record is in audit.tsv", .{});
    var total_bytes: i64 = 0;
    var match: usize = 0;
    var match_bytes: i64 = 0;
    for (closure) |f| {
        total_bytes += f.end - f.start;
        if (std.mem.eql(u8, f.status, "MATCH")) {
            match += 1;
            match_bytes += f.end - f.start;
        }
    }
    try out.line(head);
    try out.print("closure: {d} functions, {d} bytes {s}\n", .{ closure.len, total_bytes, note });
    try out.print("MATCH:   {d} of {d} functions (", .{ match, closure.len });
    try pct(out, match, closure.len);
    try out.print("%), {d} of {d} bytes (", .{ match_bytes, total_bytes });
    try util.fixed(&out.buf, "%.1f", 100.0 * @as(f64, @floatFromInt(match_bytes)) / @as(f64, @floatFromInt(total_bytes)));
    try out.raw("%)\n");

    // Counted in first-seen order, then sorted by count, stable (sorted(..., key=-count)).
    var statuses: std.StringArrayHashMapUnmanaged(usize) = .empty;
    for (closure) |f| {
        var key = f.status;
        if (std.mem.startsWith(u8, f.status, "OUR")) {
            key = f.status[0 .. std.mem.indexOfScalar(u8, f.status, '+') orelse f.status.len];
            key = key[0 .. std.mem.indexOfScalar(u8, key, '-') orelse key.len];
        }
        const g = try statuses.getOrPut(gpa, key);
        if (!g.found_existing) g.value_ptr.* = 0;
        g.value_ptr.* += 1;
    }
    const Kv = struct { k: []const u8, n: usize };
    var kvs: std.ArrayList(Kv) = .empty;
    var sit = statuses.iterator();
    while (sit.next()) |e| try kvs.append(gpa, .{ .k = e.key_ptr.*, .n = e.value_ptr.* });
    std.sort.insertion(Kv, kvs.items, {}, struct {
        fn lt(_: void, a: Kv, b: Kv) bool {
            return a.n > b.n;
        }
    }.lt);
    try out.raw("status:  ");
    for (kvs.items, 0..) |kv, i| {
        if (i > 0) try out.raw(", ");
        try out.print("{s} {d}", .{ kv.k, kv.n });
    }
    try out.raw("\n\naddress\tbytes\tstatus\treached\tname\n");
    for (closure) |f| {
        if (list_all or !std.mem.eql(u8, f.status, "MATCH"))
            try out.print("{x:0>8}\t{d}\t{s}\t{s}\t{s}\n", .{ @as(u64, @intCast(f.start)), f.end - f.start, f.status, via.get(f.start).?, f.name });
    }
}

/// shutil.which over the mingw prefixes, then the bare name.
fn tool(name: []const u8) ![]const u8 {
    const path = util.getenv("PATH") orelse "";
    for ([_][]const u8{ "i686-w64-mingw32-", "x86_64-w64-mingw32-", "" }) |prefix| {
        var it = std.mem.splitScalar(u8, path, if (builtin.os.tag == .windows) ';' else ':');
        while (it.next()) |dir| {
            const cand = try std.fmt.allocPrint(gpa, "{s}/{s}{s}", .{ if (dir.len == 0) "." else dir, prefix, name });
            const z = try util.z(cand);
            if (builtin.os.tag != .windows) {
                if (c.access(z.ptr, c.X_OK) == 0 and !proc.isDir(cand)) return cand;
            } else if (proc.isFile(cand)) return cand;
        }
    }
    cli.exitMsg("closure-coverage: no {s}", .{name});
}

/// A demangled symbol as audit.tsv names it: no parameters, template arguments as <>.
fn qualified(demangled: []const u8) ![]const u8 {
    const s = try std.mem.replaceOwned(u8, gpa, demangled, "(anonymous namespace)::", "");
    var out: std.ArrayList(u8) = .empty;
    var depth: i64 = 0;
    for (s) |ch| {
        if (ch == '<') {
            if (depth == 0) try out.appendSlice(gpa, "<>");
            depth += 1;
        } else if (ch == '>') {
            depth -= 1;
        } else if (ch == '(' and depth == 0) {
            break;
        } else if (depth == 0) {
            try out.append(gpa, ch);
        }
    }
    return proc.strip(out.items);
}

/// A PE symbol as the target's c++filt reads it: one leading underscore, no fastcall @, no @N.
fn mangled(symbol: []const u8) ![]const u8 {
    var n = std.mem.trimStart(u8, symbol, "@");
    if (std.mem.lastIndexOfScalar(u8, n, '@')) |at| {
        if (at + 1 < n.len) {
            var digits = true;
            for (n[at + 1 ..]) |ch| if (!std.ascii.isDigit(ch)) {
                digits = false;
            };
            if (digits) n = n[0..at];
        }
    }
    if (std.mem.startsWith(u8, n, "_Z")) return std.fmt.allocPrint(gpa, "_{s}", .{n});
    return n;
}

fn words(s: []const u8) ![][]const u8 {
    var out: std.ArrayList([]const u8) = .empty;
    var it = std.mem.tokenizeAny(u8, s, " \t\n\r\x0b\x0c\x1c\x1d\x1e\x1f");
    while (it.next()) |w| try out.append(gpa, w);
    return out.items;
}

fn fromCalls(calls: []const u8, binary_opt: ?[]const u8, audit_path: []const u8, list_all: bool) !void {
    const binary = binary_opt orelse cli.exitMsg("closure-coverage: --calls needs --binary", .{});
    const lines = try words(try util.readFile(calls));
    if (lines.len < 2 or !std.mem.eql(u8, lines[0], "anchor") or !std.mem.eql(u8, lines[1], "WriteCalls"))
        cli.exitMsg("closure-coverage: {s} is not a call record", .{calls});
    if (lines.len < 3) return error.BadRecord;
    const anchor = pyHex(lines[2]) orelse return error.BadRecord;
    var called: std.ArrayList(i64) = .empty;
    for (lines[3..]) |w| try called.append(gpa, pyHex(w) orelse return error.BadRecord);

    const nm = try proc.run(&.{ try tool("nm"), "--defined-only", binary }, .{});
    if (nm.status != 0) {
        cli.sayErr(nm.err);
        cli.exitMsg("closure-coverage: nm exited {d}", .{nm.status});
    }
    var syms: std.AutoArrayHashMapUnmanaged(i64, []const u8) = .empty;
    var lit = util.Lines{ .data = nm.out };
    while (lit.next()) |line| {
        const parts = try words(line);
        if (parts.len == 3 and parts[1].len > 0 and std.mem.indexOf(u8, "tTwW", parts[1]) != null) {
            const a = pyHex(parts[0]) orelse return error.BadNm;
            const g = try syms.getOrPut(gpa, a);
            if (!g.found_existing) g.value_ptr.* = parts[2];
        }
    }
    var uniq: std.StringArrayHashMapUnmanaged(void) = .empty;
    for (syms.values()) |n| try uniq.put(gpa, n, {});
    const raw = try gpa.dupe([]const u8, uniq.keys());
    std.mem.sort([]const u8, raw, {}, lessStr);
    var input: std.ArrayList(u8) = .empty;
    for (raw, 0..) |n, i| {
        if (i > 0) try input.append(gpa, '\n');
        try input.appendSlice(gpa, try mangled(n));
    }
    const tmp = try std.fmt.allocPrint(gpa, "{s}/closure-coverage-{d}.in", .{ util.getenv("TMPDIR") orelse "/tmp", c.getpid() });
    try util.writeFile(tmp, input.items);
    const filt = try proc.run(&.{try tool("c++filt")}, .{ .stdin_path = tmp });
    proc.remove(tmp);
    if (filt.status != 0) cli.exitMsg("closure-coverage: c++filt exited {d}", .{filt.status});
    const dem = try util.split(filt.out, '\n');
    var names: std.StringHashMapUnmanaged([]const u8) = .empty;
    for (raw[0..@min(raw.len, dem.len)], 0..) |n, i| try names.put(gpa, n, dem[i]);

    var anchors: std.ArrayList(i64) = .empty;
    var sit = syms.iterator();
    while (sit.next()) |e| {
        const n = e.value_ptr.*;
        if (std.mem.indexOf(u8, names.get(n) orelse n, "WriteCalls") != null) try anchors.append(gpa, e.key_ptr.*);
    }
    if (anchors.items.len != 1) cli.exitMsg("closure-coverage: no single WriteCalls symbol in {s}", .{binary});
    const slide = anchor - anchors.items[0];

    const funcs = try loadAudit(audit_path);
    var by_name: std.StringHashMapUnmanaged(std.ArrayList(Func)) = .empty;
    for (funcs) |f| {
        const g = try by_name.getOrPut(gpa, f.name);
        if (!g.found_existing) g.value_ptr.* = .empty;
        try g.value_ptr.append(gpa, f);
    }
    var closure: std.ArrayList(Func) = .empty;
    var via: Via = .empty;
    var tree_only: std.ArrayList([]const u8) = .empty;
    for (called.items) |addr| {
        const n = syms.get(addr - slide) orelse {
            try tree_only.append(gpa, try std.fmt.allocPrint(gpa, "{x} (no symbol)", .{@as(u64, @intCast(addr))}));
            continue;
        };
        const q = try qualified(names.get(n) orelse n);
        const hits = by_name.get(q) orelse {
            try tree_only.append(gpa, q);
            continue;
        };
        for (hits.items) |f| if (!via.contains(f.start)) {
            try via.put(gpa, f.start, "ran");
            try closure.append(gpa, f);
        };
    }
    std.mem.sort(Func, closure.items, {}, lessFunc);
    var out = cli.Out{};
    try report(&out, closure.items, &via, list_all, try std.fmt.allocPrint(gpa, "calls: {s} ({d} functions entered)", .{ calls, called.items.len }), try std.fmt.allocPrint(gpa, "(and {d} functions of the tree that Game.exe has no row for)", .{tree_only.items.len}));
    if (list_all) {
        try out.raw("\ntree only:\n");
        var set: std.StringArrayHashMapUnmanaged(void) = .empty;
        for (tree_only.items) |q| try set.put(gpa, q, {});
        const qs = try gpa.dupe([]const u8, set.keys());
        std.mem.sort([]const u8, qs, {}, lessStr);
        for (qs) |q| try out.print("  {s}\n", .{q});
    }
    try out.flush();
}

test "PySet iterates as CPython does" {
    var s = try PySet.init();
    for ([_]u64{ 0x401000, 7, 0x6fb0c4, 15, 8, 0 }) |k| try s.add(k);
    var got: std.ArrayList(u64) = .empty;
    for (s.table) |slot| if (slot) |k| try got.append(gpa, k);
    // list({0x401000, 7, 0x6fb0c4, 15, 8, 0}) in CPython 3.13
    try std.testing.expectEqualSlices(u64, &.{ 0x401000, 0, 0x6fb0c4, 7, 8, 15 }, got.items);
}
