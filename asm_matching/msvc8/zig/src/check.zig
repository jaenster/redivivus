//! check (check.py): re-judge some TUs' functions against the committed audit.
//!
//!   oracle-zig check [--root R] [--update] PATTERN ...   (PATTERN: a path substring)
//!   oracle-zig check [--root R]                          (the carve check alone)
//!
//! The inner loop and the regression gate. Every run first checks the carve against CARVE,
//! extents the carving has got wrong before; exit status 1 if one differs.
//!
//! With a PATTERN it measures the whole build as CI does: map and libmap derived afresh from
//! the objects on disk (evidence/funcmap.tsv and libmap.tsv, both reused while their inputs
//! are unchanged; an experiment keeps the baseline's), then the audit into build/check/. It
//! prints CI's headline from that audit, and for every function whose TU path contains a
//! PATTERN the new MATCHes, the regressions and the similarity moves against
//! evidence/audit.tsv. Exit status 1 if anything regressed. --update writes those TUs' new
//! rows into evidence/audit.tsv.
const std = @import("std");
const audit = @import("audit.zig");
const cli = @import("cli.zig");
const proc = @import("proc.zig");
const refimage = @import("refimage.zig");
const util = @import("util.zig");

const gpa = util.gpa;

const USAGE =
    \\usage: oracle check [-h] [--update] [patterns ...]
    \\
;

const HEADLINE = "Without the C runtime: ";

const Extent = struct { s: u32, e: u32, roots: []const u32, name: []const u8 };

/// start, end (exclusive), roots, name: what the carve must produce.
const CARVE = [_]Extent{
    // A 16-aligned 0xCC that is an operand byte of the last instruction (call rel32 at
    // 0066a15d) is not a padded start.
    .{ .s = 0x00669130, .e = 0x0066a19f, .roots = &.{}, .name = "CUBE_LoadCubeMainTable" },
    .{ .s = 0x00401f10, .e = 0x004020c2, .roots = &.{}, .name = "GetSymbolNameForAddress" },
    .{ .s = 0x00409dd0, .e = 0x00409fea, .roots = &.{}, .name = "InitializePoolSystem" },
    // A branch past a padded start into its body: the switch table lies beyond.
    .{ .s = 0x00626200, .e = 0x006266bc, .roots = &.{}, .name = "STATLIST_CalcCombinedStatValue" },
    // An SEH prolog starts a function nothing calls (_tsopen_helper); its __finally funclet
    // is its root, not _tsopen_nolock's, and the funclet body the normal path calls is in it.
    .{ .s = 0x0069b08a, .e = 0x0069b7e3, .roots = &.{}, .name = "_tsopen_nolock" },
    .{ .s = 0x0069b7e3, .e = 0x0069b890, .roots = &.{0x0069b85d}, .name = "_tsopen_helper" },
    .{ .s = 0x006a8b91, .e = 0x006a92eb, .roots = &.{}, .name = "_tsopen_nolock (wopen)" },
    .{ .s = 0x006a92eb, .e = 0x006a93a1, .roots = &.{0x006a9365}, .name = "_tsopen_helper (wopen)" },
    // Reached only by a tail jump (the unwind thunk at 00604460), right after its
    // predecessor's ret with no padding.
    .{ .s = 0x006043a0, .e = 0x006043b0, .roots = &.{}, .name = "TSGrowableArray<CELLIST> constructor" },
    .{ .s = 0x006043b0, .e = 0x0060443a, .roots = &.{}, .name = "TSGrowableArray<CELLIST>::New" },
    // A callback held in data, right after its predecessor's ret with no padding.
    .{ .s = 0x005ee040, .e = 0x005ee260, .roots = &.{}, .name = "AITHINK_Fn1_CatapultSpotter" },
    .{ .s = 0x005ee260, .e = 0x005ee3b6, .roots = &.{}, .name = "AITHINK_Fn1_DeathMauler" },
    .{ .s = 0x0046a840, .e = 0x0046a940, .roots = &.{}, .name = "WindowsKeyPressedEvent" },
    .{ .s = 0x0046a940, .e = 0x0046aa1b, .roots = &.{}, .name = "INPUT_DispatchKeyCommand" },
    // SEH funclets the scope tables name stay roots, even on the 16-byte grid.
    .{ .s = 0x0069ac98, .e = 0x0069adad, .roots = &.{0x0069ad80}, .name = "SEH function, __finally on the grid" },
    // SEH scope tables: an __except filter and block (SEH4, /GS) are roots, not a vtable pair.
    .{ .s = 0x00401a70, .e = 0x00401aff, .roots = &.{ 0x00401adf, 0x00401ae3 }, .name = "DebugThread __except" },
    // The same for SEH3 (/GS-, _except_handler3: the records from the table's start).
    .{ .s = 0x004e0730, .e = 0x004e09b0, .roots = &.{ 0x004e0977, 0x004e097d }, .name = "WARDEN_DecryptModule __except" },
    // A __finally block the normal path calls two bytes past its entry (`xor ebx, ebx` first).
    .{ .s = 0x00517c30, .e = 0x00517e39, .roots = &.{0x00517df3}, .name = "D2FILE_GetSignerOrganization __finally" },
    // `call $+5; pop` reads EIP: the next instruction is no function start.
    .{ .s = 0x0040d7d0, .e = 0x0040d872, .roots = &.{}, .name = "TriggerManualStackDump call $+5" },
    // A handler that is a function of its own, called from afar, stays a start.
    .{ .s = 0x00681abf, .e = 0x00681ac8, .roots = &.{}, .name = "_unlockexit, a __finally handler" },
    .{ .s = 0x006b42f0, .e = 0x006b4c86, .roots = &.{ 0x006b4c42, 0x006b4c73 }, .name = "Direct3DCallBack catch funclets" },
    // C++ unwind funclets live in .text$x apart from their function: each is a piece of its
    // own, and an __ehhandler stub ends before the next function's first funclet.
    .{ .s = 0x006ca575, .e = 0x006ca590, .roots = &.{}, .name = "__ehhandler$CleanupDebugSymbols" },
    .{ .s = 0x006ca590, .e = 0x006ca595, .roots = &.{}, .name = "unwind funclet after a stub" },
    .{ .s = 0x006ca026, .e = 0x006ca030, .roots = &.{}, .name = "__ehhandler stub before four funclets" },
    .{ .s = 0x006c9df0, .e = 0x006c9e01, .roots = &.{}, .name = "LogList::NewNode unwind funclet $0" },
    .{ .s = 0x006c9e01, .e = 0x006c9e09, .roots = &.{}, .name = "LogList::NewNode unwind funclet $2" },
};

fn rootList(out: *std.ArrayList(u8), roots: []const u32) !void {
    if (roots.len == 0) return out.append(gpa, '-');
    for (roots, 0..) |r, i| try out.print(gpa, "{s}{x:0>8}", .{ if (i == 0) "" else ",", r });
}

/// Lines describing every CARVE entry the carve gets wrong.
fn checkCarve(ref: anytype) ![][]const u8 {
    var bad: std.ArrayList([]const u8) = .empty;
    for (CARVE) |x| {
        const got = ref.functions.get(x.s) orelse {
            try bad.append(gpa, try std.fmt.allocPrint(gpa, "carve: {x:0>8} {s} is not a function start", .{ x.s, x.name }));
            continue;
        };
        if (got.end != x.e or !std.mem.eql(u32, got.roots, x.roots)) {
            var l: std.ArrayList(u8) = .empty;
            try l.print(gpa, "carve: {x:0>8} {s} is {x:0>8}..{x:0>8} roots ", .{ x.s, x.name, x.s, got.end });
            try rootList(&l, got.roots);
            try l.print(gpa, ", expected ..{x:0>8} roots ", .{x.e});
            try rootList(&l, x.roots);
            try bad.append(gpa, l.items);
        }
    }
    return bad.items;
}


/// One row of an audit.tsv: what check reads of it, and the line itself.
const Row = struct { s: u32, e: u32, name: []const u8, tu: []const u8, status: []const u8, sim: f64, line: []const u8 };

fn loadAudit(path: []const u8) ![]Row {
    var out: std.ArrayList(Row) = .empty;
    const text = (try util.readFileOpt(path)) orelse return out.items;
    var lines = std.mem.splitScalar(u8, text, '\n');
    _ = lines.next();
    while (lines.next()) |line| {
        const f = try util.split(line, '\t');
        if (f.len > 9) try out.append(gpa, .{ .s = try util.hex(f[0]), .e = try util.hex(f[1]), .name = f[2], .tu = f[3], .status = f[9], .sim = try std.fmt.parseFloat(f64, f[8]), .line = line });
    }
    return out.items;
}

fn selected(tu: []const u8, pats: []const []const u8) bool {
    for (pats) |p| if (std.mem.indexOf(u8, tu, p) != null) return true;
    return false;
}

/// The headline line of an audit summary, as CI prints it.
fn headline(summary: []const u8) ?[]const u8 {
    var it = std.mem.splitScalar(u8, summary, '\n');
    while (it.next()) |l| if (std.mem.startsWith(u8, l, HEADLINE)) return std.mem.trimEnd(u8, l, "\r");
    return null;
}

/// Run one oracle-zig stage; on failure its output goes to stderr and check stops.
fn stage(argv: []const []const u8) ![]const u8 {
    const r = try proc.run(argv, .{ .merge_stderr = true });
    const text = try proc.universalNewlines(r.out);
    if (r.timed_out or r.status != 0) {
        util.say(text);
        cli.exitMsg("check: {s} failed (rc={d})", .{ argv[1], r.status });
    }
    return text;
}

fn lastLine(text: []const u8) []const u8 {
    const t = std.mem.trimEnd(u8, text, "\n");
    return t[if (std.mem.lastIndexOfScalar(u8, t, '\n')) |n| n + 1 else 0..];
}

pub fn main(args: []const []const u8) !void {
    const p = cli.parse(args, &.{ .{ .long = "--root" }, .{ .long = "--update", .value = false } }, USAGE);
    const root = try cli.root(p.get("--root"));
    const cfg = try audit.Config.init(root);
    var out = cli.Out{};
    const bad = blk: {
        const ref = try refimage.Reference.open(try util.join(root, "reference/Game.exe"));
        try ref.load(try util.join(cfg.refcache, "functions.tsv"));
        break :blk try checkCarve(ref);
    };
    for (bad) |l| try out.line(l);
    try out.print("carve: {d} of {d} checked extents as expected\n", .{ CARVE.len - bad.len, CARVE.len });
    if (p.pos.len == 0) {
        try out.flush();
        std.process.exit(if (bad.len > 0) 1 else 0);
    }
    try out.flush();

    // The pairing as CI derives it: a committed funcmap.tsv goes stale as the tree moves.
    const self = try cli.selfExe();
    const fm = try cfg.evidence("funcmap.tsv");
    const lm = try cfg.evidence("libmap.tsv");
    if (!cfg.experiment) {
        try out.print("map:    {s}\n", .{lastLine(try stage(&.{ self, "map", "--root", root }))});
        _ = try stage(&.{ self, "libmap", "--root", root });
    }
    const dir = try util.join(cfg.build, "check");
    util.makeDirs(dir);
    const fresh_path = try util.join(dir, "audit.tsv");
    _ = try stage(&.{ self, "audit", "--root", root, "--funcmap", fm, "--libmap", lm, "--out", fresh_path });
    const summary = try util.readFile(try std.fmt.allocPrint(gpa, "{s}.summary", .{fresh_path}));
    try out.line(headline(summary) orelse cli.exitMsg("check: no headline in {s}.summary", .{fresh_path}));

    const audit_path = try cfg.evidence("audit.tsv");
    const old_rows = try loadAudit(audit_path);
    const fresh = try loadAudit(fresh_path);
    var old: std.AutoHashMapUnmanaged(u32, Row) = .empty;
    for (old_rows) |r| try old.put(gpa, r.s, r);
    var now: std.AutoHashMapUnmanaged(u32, void) = .empty;
    var gained: usize = 0;
    var lost: usize = 0;
    var up: f64 = 0.0;
    var down: f64 = 0.0;
    var n: usize = 0;
    var match: usize = 0;
    for (fresh) |j| {
        if (!selected(j.tu, p.pos)) continue;
        try now.put(gpa, j.s, {});
        n += 1;
        const o = old.get(j.s) orelse Row{ .s = j.s, .e = j.e, .name = j.name, .tu = j.tu, .status = "?", .sim = 0.0, .line = "" };
        const is_match = std.mem.eql(u8, j.status, "MATCH");
        const was_match = std.mem.eql(u8, o.status, "MATCH");
        if (is_match) match += 1;
        if (is_match and !was_match) {
            gained += 1;
            try out.print("  + MATCH  {x:0>8} {s}\n", .{ j.s, j.name });
        } else if (was_match and !is_match) {
            lost += 1;
            try out.print("  - LOST   {x:0>8} {s} ({s})\n", .{ j.s, j.name, j.status });
        } else if (@abs(j.sim - o.sim) >= 0.001) {
            up += @max(0.0, j.sim - o.sim);
            down += @max(0.0, o.sim - j.sim);
        }
    }
    // A function of these TUs the fresh map no longer pairs is lost too.
    for (old_rows) |o| if (selected(o.tu, p.pos) and !now.contains(o.s) and std.mem.eql(u8, o.status, "MATCH")) {
        lost += 1;
        try out.print("  - LOST   {x:0>8} {s} (no longer mapped)\n", .{ o.s, o.name });
    };
    try out.print("the TUs matching the patterns: {d} functions, {d} MATCH (+{d}, -{d} against evidence/audit.tsv), similarity +", .{ n, match, gained, lost });
    try util.fixed(&out.buf, "%.2f", up);
    try out.buf.appendSlice(gpa, " / -");
    try util.fixed(&out.buf, "%.2f", down);
    try out.buf.append(gpa, '\n');
    try out.flush();
    if (p.flag("--update")) try updateRows(audit_path, old_rows, fresh, p.pos);
    std.process.exit(if (lost > 0 or bad.len > 0) 1 else 0);
}

/// evidence/audit.tsv with the selected TUs' rows replaced by the fresh audit's.
fn updateRows(path: []const u8, old_rows: []const Row, fresh: []const Row, pats: []const []const u8) !void {
    var rows: std.ArrayList(Row) = .empty;
    for (old_rows) |r| if (!selected(r.tu, pats)) try rows.append(gpa, r);
    for (fresh) |r| if (selected(r.tu, pats)) try rows.append(gpa, r);
    std.mem.sort(Row, rows.items, {}, struct {
        fn lt(_: void, a: Row, b: Row) bool {
            if (a.s != b.s) return a.s < b.s;
            if (a.e != b.e) return a.e < b.e;
            return std.mem.order(u8, a.line, b.line) == .lt;
        }
    }.lt);
    const text = try util.readFile(path);
    var o: std.ArrayList(u8) = .empty;
    try o.appendSlice(gpa, text[0 .. (std.mem.indexOfScalar(u8, text, '\n') orelse text.len)]);
    try o.append(gpa, '\n');
    for (rows.items) |r| {
        try o.appendSlice(gpa, r.line);
        try o.append(gpa, '\n');
    }
    try util.writeFile(path, o.items);
}

test "headline picks CI's line out of an audit summary" {
    const s = "tree x; compiler sp1\nWithout the C runtime: 13830 of 14901 functions MATCH (92.81%), 2150780 of 2612809 bytes (82.32%)\r\n  runtime left out: 1\n";
    try std.testing.expectEqualStrings("Without the C runtime: 13830 of 14901 functions MATCH (92.81%), 2150780 of 2612809 bytes (82.32%)", headline(s).?);
    try std.testing.expect(headline("whole binary:\n") == null);
}

test "lastLine" {
    try std.testing.expectEqualStrings("mapped 3 of 4", lastLine("  sourcemap +3\nmapped 3 of 4\n"));
    try std.testing.expectEqualStrings("one", lastLine("one"));
}
