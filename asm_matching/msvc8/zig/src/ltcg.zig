//! The modules built /GL (flags.tsv): their objects hold IL, and link.exe generates their
//! code (/LTCG), with knowledge of every object of the link. The audit judges an object, so
//! this links the IL objects of every /GL module together, as the executable's one link did,
//! and cuts the generated code back into one ordinary COFF object per TU, written where the
//! TU's plain object would be (`<tu>.obj`; the IL stays in `<tu>.il.obj`).
//!
//! What /LTCG decides depends on what else the link holds:
//!
//! * a function an object outside the module calls or takes the address of keeps its
//!   declared convention; one only the module calls may get a register convention. Every
//!   symbol the other objects of the build reference is referenced from `referrer.obj`, so
//!   the code generator sees the same outside callers the 1.14d link had;
//! * an inline function (a COMDAT any object may supply) that an ordinary object of the build
//!   also defines is taken from that object, as link.exe takes a native COMDAT over the code
//!   generator's: it keeps its declared convention and its ordinary code. The first such object
//!   of the build joins the link (a donor), and the cut writes its copy into the unit that
//!   defines the function too;
//! * imports bind to the Platform SDK's import libraries, as the game's link bound them;
//! * whatever else is still undefined (the runtime, data of other modules) binds to a stub
//!   symbol of its own (`stubs.obj`), found by a first link that lists them.
//!
//! The image is then read back with its map: each function the map gives a TU becomes a
//! COMDAT section, its absolute fixups (base relocations) and rel32 calls and jumps out of it
//! become DIR32 and REL32 relocations against the symbol at the target, string literals are
//! sections of their own (so a reference compares by the string's bytes), an address inside a
//! function that only data holds (an SEH scope table's __except filter and handler) is kept as
//! a reference against that function plus its offset, as the compiler's own object holds it,
//! and the object is stamped Utc1400_LTCG_CPP, as the original's /GL objects are. Unchanged inputs skip all of
//! it (`key` beside the link).
const std = @import("std");
const builtin = @import("builtin");
const util = @import("util.zig");
const proc = @import("proc.zig");
const coff = @import("coff.zig");
const pe = @import("pe.zig");
const dec = @import("decode.zig");
const objcache = @import("objcache.zig");

const gpa = util.gpa;

const VERSION = "ltcg-2";
/// Utc1400_LTCG_CPP, build 50727: the stamp the 1.14d Rich header counts 12 objects of.
const LTCG_COMP_ID: u32 = (0x0072 << 16) | 50727;
/// The import libraries the game's link takes its imports from (Platform SDK).
const IMPORT_LIBS = [_][]const u8{ "Kernel32.Lib", "User32.Lib", "Gdi32.Lib", "AdvAPI32.Lib", "Shell32.Lib", "Ole32.Lib", "OleAut32.Lib", "WS2_32.Lib", "WinMM.Lib", "Version.Lib", "DbgHelp.Lib", "Psapi.Lib", "Imm32.Lib", "ComCtl32.Lib", "ShLwApi.Lib", "WinInet.Lib" };
/// Entry points the C runtime's startup calls: referenced from outside like any other.
const CRT_ENTRIES = [_][]const u8{ "_main", "_wmain", "_WinMain@16", "_wWinMain@16" };

pub const Unit = struct {
    /// Repository-relative source (".cpp").
    rel: []const u8,
    /// The IL object cl.exe wrote.
    il: []const u8,
    /// The object to write: the TU's ordinary object path.
    out: []const u8,
};

pub const Linker = struct {
    /// The command that runs link.exe, before its arguments.
    argv: []const []const u8,
    /// A path as link.exe sees it.
    win: *const fn ([]const u8) anyerror![]const u8,
};

fn say(comptime f: []const u8, args: anytype) void {
    std.debug.print(f, args);
}

/// Link the units of the /GL modules (`module`: their names) /LTCG in `work` and write each
/// unit's object. `others`: the build's completed ordinary objects, the outside world.
pub fn materialize(module: []const u8, units: []const Unit, others: []const []const u8, work: []const u8, linker: Linker) !void {
    return run(module, units, others, work, linker, false);
}

/// Link the units of one `ltcg` group (flags.tsv) /LTCG on their own, as an object linked
/// /LTCG apart from its module: the link holds only the group, and every function a unit
/// defines that is not a static is referenced from outside (a root), so it keeps its declared
/// convention whoever calls it; the code generator chooses for the statics alone.
pub fn materializeGroup(group: []const u8, units: []const Unit, others: []const []const u8, work: []const u8, linker: Linker) !void {
    return run(group, units, others, work, linker, true);
}

fn run(module: []const u8, units: []const Unit, others: []const []const u8, work: []const u8, linker: Linker, root_all: bool) !void {
    if (units.len == 0) return;
    const t0 = proc.now();
    util.makeDirs(work);
    const outside = try referencedFromOutside(others);
    const names = outside.names;
    var key_parts: std.ArrayList([]const u8) = .empty;
    try key_parts.append(gpa, VERSION);
    try key_parts.append(gpa, module);
    if (root_all) try key_parts.append(gpa, "roots: every public function of the units");
    for (units) |u| {
        try key_parts.append(gpa, u.rel);
        try key_parts.append(gpa, try objcache.shaFile(u.il));
    }
    for (names) |n| try key_parts.append(gpa, n);
    for (outside.inline_names) |n| try key_parts.append(gpa, n);
    const key = try objcache.shaBytes(key_parts.items);
    const key_path = try util.join(work, "key");
    // The key, then each donor with its hash: a donor's code is part of the result.
    var current = if (try util.readFileOpt(key_path)) |k| try keyCurrent(k, key) else false;
    for (units) |u| current = current and util.exists(u.out);
    if (current) {
        say("ltcg {s}: {d} units unchanged\n", .{ module, units.len });
        return;
    }
    if (util.exists(key_path)) proc.remove(key_path);

    // The inputs under names the map can tell apart.
    var inputs: std.ArrayList([]const u8) = .empty;
    for (units, 0..) |u, i| {
        const p = try std.fmt.allocPrint(gpa, "{s}/u{d:0>4}.obj", .{ work, i });
        try util.writeFile(p, try util.readFile(u.il));
        try inputs.append(gpa, p);
    }
    const referrer = try util.join(work, "referrer.obj");
    try util.writeFile(referrer, try referrerObject(names));
    try inputs.append(gpa, referrer);

    const dll = try util.join(work, "ltcg.dll");
    const map = try util.join(work, "ltcg.map");
    // First link: what the units define, and what is still undefined.
    const map1 = try util.join(work, "pass1.map");
    if (util.exists(map1)) proc.remove(map1);
    var first = try link(linker, work, "pass1", inputs.items, try util.join(work, "pass1.dll"), map1, true);
    var donors: std.ArrayList([]const u8) = .empty;
    var roots: std.StringArrayHashMapUnmanaged(void) = .empty;
    for (names) |nm| try roots.put(gpa, nm, {});
    if (try util.readFileOpt(map1)) |m| {
        var chosen: std.StringArrayHashMapUnmanaged(void) = .empty;
        for (try parseMap(m, units.len)) |ms| {
            if (ms.unit == null or !ms.func) continue;
            // An inline function is no root: link.exe keeps it only where something references it,
            // so its out-of-line copy (an unwind funclet's destructor) is the code generator's to shape.
            if (root_all and !ms.static and !ms.inl) try roots.put(gpa, ms.name, {});
            const donor = outside.inline_defs.get(ms.name) orelse continue;
            try chosen.put(gpa, donor, {});
        }
        try donors.appendSlice(gpa, chosen.keys());
    }
    if (root_all and roots.count() > names.len) try util.writeFile(referrer, try referrerObject(try sortedKeys(&roots)));
    if (donors.items.len > 0) {
        try inputs.appendSlice(gpa, donors.items);
        first = try link(linker, work, "pass1b", inputs.items, try util.join(work, "pass1.dll"), null, true);
    }
    const undefined_names = try unresolved(first);
    const stubs = try util.join(work, "stubs.obj");
    try util.writeFile(stubs, try stubObject(undefined_names));
    try inputs.append(gpa, stubs);
    if (util.exists(dll)) proc.remove(dll);
    const second = try link(linker, work, "pass2", inputs.items, dll, map, false);
    if (!util.exists(dll) or !util.exists(map)) {
        try util.writeFile(try util.join(work, "link.log"), second);
        say("ltcg {s}: the /LTCG link failed; see {s}/link.log\n", .{ module, work });
        return error.LtcgLinkFailed;
    }
    try util.writeFile(try util.join(work, "link.log"), second);

    const n = try convert(units, dll, map);
    var key_text: std.ArrayList(u8) = .empty;
    try key_text.appendSlice(gpa, key);
    try key_text.append(gpa, '\n');
    for (donors.items) |dn| try key_text.print(gpa, "{s}\t{s}\n", .{ dn, try objcache.shaFile(dn) });
    try util.writeFile(key_path, key_text.items);
    say("ltcg {s}: {d} units, {d} functions, {d} donors, {d} stubs ({d:.1}s)\n", .{ module, units.len, n, donors.items.len, undefined_names.len, proc.now() - t0 });
}

/// The stored key matches `key` and every donor it lists is unchanged.
fn keyCurrent(stored: []const u8, key: []const u8) !bool {
    var it = std.mem.splitScalar(u8, stored, '\n');
    if (!std.mem.eql(u8, util.strip(it.next() orelse return false), key)) return false;
    while (it.next()) |raw| {
        const line = util.strip(raw);
        if (line.len == 0) continue;
        const tab = std.mem.indexOfScalar(u8, line, '\t') orelse return false;
        if (!util.exists(line[0..tab])) return false;
        if (!std.mem.eql(u8, line[tab + 1 ..], try objcache.shaFile(line[0..tab]))) return false;
    }
    return true;
}

const Outside = struct {
    /// Every symbol an ordinary object of the build leaves undefined, and the runtime's entries.
    names: []const []const u8,
    /// Each inline function (a code COMDAT any object may supply, IMAGE_COMDAT_SELECT_ANY)
    /// the ordinary objects define, and the first object that defines it.
    inline_defs: std.StringHashMapUnmanaged([]const u8),
    /// Their names, sorted.
    inline_names: []const []const u8,
};

fn sortedKeys(set: *const std.StringArrayHashMapUnmanaged(void)) ![]const []const u8 {
    const keys = try gpa.dupe([]const u8, set.keys());
    std.mem.sort([]const u8, keys, {}, struct {
        fn lt(_: void, a: []const u8, b: []const u8) bool {
            return std.mem.order(u8, a, b) == .lt;
        }
    }.lt);
    return keys;
}

fn referencedFromOutside(others: []const []const u8) !Outside {
    var set: std.StringArrayHashMapUnmanaged(void) = .empty;
    var inl: std.StringArrayHashMapUnmanaged(void) = .empty;
    var defs: std.StringHashMapUnmanaged([]const u8) = .empty;
    for (CRT_ENTRIES) |e| try set.put(gpa, e, {});
    for (others) |path| {
        const data = (try util.readFileOpt(path)) orelse continue;
        const o = coff.Object.parse(data, path) catch continue;
        for (o.symbols) |sp| if (sp) |s| {
            if (s.section == 0 and s.storage == coff.C_EXTERNAL and s.value == 0) try set.put(gpa, s.name, {});
            if (s.section > 0 and s.storage == coff.C_EXTERNAL and s.isFunction()) {
                const sec = &o.sections[@intCast(s.section)];
                if (!sec.isCode() or sec.comdat == null or sec.comdat.? != 2) continue;
                try inl.put(gpa, s.name, {});
                const g = try defs.getOrPut(gpa, s.name);
                if (!g.found_existing) g.value_ptr.* = path;
            }
        };
    }
    return .{ .names = try sortedKeys(&set), .inline_defs = defs, .inline_names = try sortedKeys(&inl) };
}

fn link(linker: Linker, work: []const u8, tag: []const u8, inputs: []const []const u8, out: []const u8, map: ?[]const u8, force: bool) ![]const u8 {
    var rsp: std.ArrayList(u8) = .empty;
    try rsp.appendSlice(gpa, "/nologo\n/LTCG\n/DLL\n/NOENTRY\n/NODEFAULTLIB\n/OPT:NOREF\n/OPT:NOICF\n/INCREMENTAL:NO\n/SAFESEH:NO\n");
    if (force) try rsp.appendSlice(gpa, "/FORCE:UNRESOLVED\n");
    try rsp.print(gpa, "/OUT:{s}\n", .{try linker.win(out)});
    if (map) |m| try rsp.print(gpa, "/MAP:{s}\n", .{try linker.win(m)});
    for (inputs) |i| try rsp.print(gpa, "{s}\n", .{try linker.win(i)});
    for (IMPORT_LIBS) |l| try rsp.print(gpa, "{s}\n", .{l});
    const rsp_path = try std.fmt.allocPrint(gpa, "{s}/{s}.rsp", .{ work, tag });
    try util.writeFile(rsp_path, rsp.items);
    var argv: std.ArrayList([]const u8) = .empty;
    try argv.appendSlice(gpa, linker.argv);
    try argv.append(gpa, try std.mem.concat(gpa, u8, &.{ "@", try linker.win(rsp_path) }));
    const r = try proc.run(argv.items, .{ .timeout_s = 1200 });
    const text = try std.mem.concat(gpa, u8, &.{ r.out, r.err });
    try util.writeFile(try std.fmt.allocPrint(gpa, "{s}/{s}.log", .{ work, tag }), text);
    return text;
}

/// The decorated names a link's LNK2001/LNK2019 lines report undefined.
fn unresolved(text: []const u8) ![]const []const u8 {
    const pfx = "unresolved external symbol ";
    var set: std.StringArrayHashMapUnmanaged(void) = .empty;
    var it = std.mem.splitScalar(u8, text, '\n');
    while (it.next()) |raw| {
        const line = util.strip(raw);
        const at = std.mem.indexOf(u8, line, pfx) orelse continue;
        const rest = line[at + pfx.len ..];
        var name: []const u8 = undefined;
        if (rest.len > 0 and rest[0] == '"') {
            // "<undecorated>" (<decorated>)
            const q = std.mem.indexOf(u8, rest, "\" (") orelse continue;
            const close = std.mem.indexOfScalarPos(u8, rest, q + 3, ')') orelse continue;
            name = rest[q + 3 .. close];
        } else {
            const sp = std.mem.indexOfAny(u8, rest, " \t") orelse rest.len;
            name = rest[0..sp];
        }
        if (name.len > 0) try set.put(gpa, try gpa.dupe(u8, name), {});
    }
    return set.keys();
}

// ---- a COFF object, written

const Rel = struct { off: u32, sym: u32, type: u16 };
const Sec = struct { name: []const u8, data: []u8, relocs: std.ArrayList(Rel) = .empty, chars: u32 };
const Sym = struct { name: []const u8, value: u32, section: i16, type: u16, storage: u8, aux: ?[18]u8 = null };

const Writer = struct {
    secs: std.ArrayList(Sec) = .empty,
    syms: std.ArrayList(Sym) = .empty,
    next_index: u32 = 0,

    fn sym(w: *Writer, s: Sym) !u32 {
        const i = w.next_index;
        try w.syms.append(gpa, s);
        w.next_index += if (s.aux != null) 2 else 1;
        return i;
    }

    /// A COMDAT section and its section symbol; returns the 1-based section number.
    fn comdat(w: *Writer, name: []const u8, data: []u8, chars: u32) !i16 {
        try w.secs.append(gpa, .{ .name = name, .data = data, .chars = chars });
        const n: i16 = @intCast(w.secs.items.len);
        var aux = std.mem.zeroes([18]u8);
        std.mem.writeInt(u32, aux[0..4], @intCast(data.len), .little);
        aux[14] = 2; // IMAGE_COMDAT_SELECT_ANY
        _ = try w.sym(.{ .name = name, .value = 0, .section = n, .type = 0, .storage = coff.C_STATIC, .aux = aux });
        return n;
    }

    fn bytes(w: *const Writer) ![]u8 {
        var out: std.ArrayList(u8) = .empty;
        const nsec = w.secs.items.len;
        var off: u32 = @intCast(20 + 40 * nsec);
        const raw = try gpa.alloc(u32, nsec);
        const rel = try gpa.alloc(u32, nsec);
        for (w.secs.items, 0..) |s, i| {
            raw[i] = off;
            off += @intCast(s.data.len);
            rel[i] = off;
            off += @intCast(10 * s.relocs.items.len);
        }
        const symoff = off;
        var strtab: std.ArrayList(u8) = .empty;
        try strtab.appendSlice(gpa, &.{ 0, 0, 0, 0 });
        var hdr: [20]u8 = std.mem.zeroes([20]u8);
        std.mem.writeInt(u16, hdr[0..2], 0x14c, .little);
        std.mem.writeInt(u16, hdr[2..4], @intCast(nsec), .little);
        std.mem.writeInt(u32, hdr[8..12], symoff, .little);
        std.mem.writeInt(u32, hdr[12..16], w.next_index, .little);
        try out.appendSlice(gpa, &hdr);
        for (w.secs.items, 0..) |s, i| {
            var sh: [40]u8 = std.mem.zeroes([40]u8);
            const nm = s.name[0..@min(8, s.name.len)];
            @memcpy(sh[0..nm.len], nm);
            std.mem.writeInt(u32, sh[16..20], @intCast(s.data.len), .little);
            std.mem.writeInt(u32, sh[20..24], raw[i], .little);
            std.mem.writeInt(u32, sh[24..28], if (s.relocs.items.len > 0) rel[i] else 0, .little);
            std.mem.writeInt(u16, sh[32..34], @intCast(s.relocs.items.len), .little);
            std.mem.writeInt(u32, sh[36..40], s.chars, .little);
            try out.appendSlice(gpa, &sh);
        }
        for (w.secs.items) |s| {
            try out.appendSlice(gpa, s.data);
            for (s.relocs.items) |r| {
                var rb: [10]u8 = undefined;
                std.mem.writeInt(u32, rb[0..4], r.off, .little);
                std.mem.writeInt(u32, rb[4..8], r.sym, .little);
                std.mem.writeInt(u16, rb[8..10], r.type, .little);
                try out.appendSlice(gpa, &rb);
            }
        }
        for (w.syms.items) |s| {
            var e: [18]u8 = std.mem.zeroes([18]u8);
            if (s.name.len <= 8) {
                @memcpy(e[0..s.name.len], s.name);
            } else {
                std.mem.writeInt(u32, e[4..8], @intCast(strtab.items.len), .little);
                try strtab.appendSlice(gpa, s.name);
                try strtab.append(gpa, 0);
            }
            std.mem.writeInt(u32, e[8..12], s.value, .little);
            std.mem.writeInt(i16, e[12..14], s.section, .little);
            std.mem.writeInt(u16, e[14..16], s.type, .little);
            e[16] = s.storage;
            e[17] = if (s.aux != null) 1 else 0;
            try out.appendSlice(gpa, &e);
            if (s.aux) |a| try out.appendSlice(gpa, &a);
        }
        std.mem.writeInt(u32, strtab.items[0..4], @intCast(strtab.items.len), .little);
        try out.appendSlice(gpa, strtab.items);
        return out.items;
    }
};

const SCN_TEXT: u32 = 0x60501020; // code, COMDAT, align 16, execute, read
const SCN_RDATA: u32 = 0x40301040; // initialised data, COMDAT, align 4, read
const SCN_XDATA: u32 = 0x40300040; // initialised data, align 4, read

/// One .data section holding a DIR32 to each name: the outside world's references.
fn referrerObject(names: []const []const u8) ![]u8 {
    var w = Writer{};
    const data = try gpa.alloc(u8, 4 * names.len);
    @memset(data, 0);
    try w.secs.append(gpa, .{ .name = ".data", .data = data, .chars = 0xC0300040 });
    for (names, 0..) |n, i| {
        const s = try w.sym(.{ .name = n, .value = 0, .section = 0, .type = 0, .storage = coff.C_EXTERNAL });
        try w.secs.items[0].relocs.append(gpa, .{ .off = @intCast(4 * i), .sym = s, .type = coff.DIR32 });
    }
    return w.bytes();
}

/// A distinct 16-byte slot defining each name.
fn stubObject(names: []const []const u8) ![]u8 {
    var w = Writer{};
    const data = try gpa.alloc(u8, 16 * names.len);
    @memset(data, 0);
    try w.secs.append(gpa, .{ .name = ".data", .data = data, .chars = 0xC0300040 });
    for (names, 0..) |n, i| _ = try w.sym(.{ .name = n, .value = @intCast(16 * i), .section = 1, .type = 0, .storage = coff.C_EXTERNAL });
    return w.bytes();
}

// ---- the image, read back

const MapSym = struct {
    va: u32,
    name: []const u8,
    func: bool,
    static: bool,
    /// The map flags it `i`: an inline function, a COMDAT link.exe keeps only where it is referenced.
    inl: bool,
    /// Index into units, when the map names one of the inputs as its object.
    unit: ?usize,
    /// The map gives no object but the code generator's ("CIL library: CIL module"): a
    /// static, or an alias the code generator made.
    cil: bool,
    /// Public with an object of ours, public, static: lower is preferred at one address.
    rank: u8,
};

fn parseMap(text: []const u8, nunits: usize) ![]MapSym {
    var out: std.ArrayList(MapSym) = .empty;
    var statics = false;
    var it = std.mem.splitScalar(u8, text, '\n');
    while (it.next()) |raw| {
        const line = util.strip(raw);
        if (std.mem.indexOf(u8, line, "Static symbols") != null) {
            statics = true;
            continue;
        }
        var tok = std.mem.tokenizeAny(u8, line, " \t");
        const addr = tok.next() orelse continue;
        if (addr.len != 13 or addr[4] != ':') continue;
        const sec = std.fmt.parseInt(u32, addr[0..4], 16) catch continue;
        if (sec == 0) continue;
        const name = tok.next() orelse continue;
        const vas = tok.next() orelse continue;
        const va = std.fmt.parseInt(u32, vas, 16) catch continue;
        var func = false;
        var inl = false;
        var obj: []const u8 = "";
        while (tok.next()) |t| {
            if (t.len == 1 and (t[0] == 'f' or t[0] == 'i')) {
                if (t[0] == 'f') func = true;
                if (t[0] == 'i') inl = true;
                continue;
            }
            obj = line[@intFromPtr(t.ptr) - @intFromPtr(line.ptr) ..];
            break;
        }
        var unit: ?usize = null;
        if (obj.len == 9 and obj[0] == 'u' and std.mem.endsWith(u8, obj, ".obj")) {
            const k = std.fmt.parseInt(usize, obj[1..5], 10) catch null;
            if (k) |kk| if (kk < nunits) {
                unit = kk;
            };
        }
        const rank: u8 = if (statics) 2 else if (unit != null) 0 else 1;
        const cil = std.mem.startsWith(u8, obj, "CIL ");
        try out.append(gpa, .{ .va = va, .name = try gpa.dupe(u8, name), .func = func, .static = statics, .inl = inl, .unit = unit, .cil = cil, .rank = rank });
    }
    std.mem.sort(MapSym, out.items, {}, struct {
        fn lt(_: void, a: MapSym, b: MapSym) bool {
            if (a.va != b.va) return a.va < b.va;
            return a.rank < b.rank;
        }
    }.lt);
    return out.items;
}

const Ctx = struct {
    img: *const pe.Image,
    pub fn relocAt(x: *const Ctx, a: u32) ?u32 {
        if (!x.img.relocs.contains(a)) return null;
        return x.img.u32At(a);
    }
    pub fn externalAt(_: *const Ctx, _: u32) bool {
        return false;
    }
};

/// The symbol a target address lies in: the last at or below it (preferred at one address).
fn owner(syms: []const MapSym, va: u32) ?*const MapSym {
    var lo: usize = 0;
    var hi: usize = syms.len;
    while (lo < hi) {
        const mid = (lo + hi) / 2;
        if (syms[mid].va <= va) lo = mid + 1 else hi = mid;
    }
    if (lo == 0) return null;
    var i = lo - 1;
    while (i > 0 and syms[i - 1].va == syms[i].va) i -= 1;
    return &syms[i];
}

fn isCodeVa(img: *const pe.Image, va: u32) bool {
    const s = img.sectionAt(va) orelse return false;
    return s.flags & coff.SCN_MEM_EXECUTE != 0;
}

/// Write each unit's object from the linked image; returns the functions written.
fn convert(units: []const Unit, dll_path: []const u8, map_path: []const u8) !usize {
    const data = try util.readFile(dll_path);
    const img = try pe.Image.parse(gpa, data);
    const syms = try parseMap(try util.readFile(map_path), units.len);
    const text = img.section(".text") orelse return error.NoText;
    const text_va = img.base + text.va;
    const text_bytes = data[text.raw..][0..@min(text.rawsize, text.vsize)];
    const text_end = text_va + @as(u32, @intCast(text_bytes.len));

    // Code symbols: one per address, owned by a unit (a static the map gives no object of its
    // own belongs to the unit of the code before it).
    const Code = struct { s: *const MapSym, unit: ?usize };
    var code: std.ArrayList(Code) = .empty;
    var last_unit: ?usize = null;
    for (syms, 0..) |*s, i| {
        if (s.va < text_va or s.va >= text_end) continue;
        if (i > 0 and syms[i - 1].va == s.va) continue;
        const u = s.unit orelse if (s.cil) last_unit else null;
        if (s.unit != null) last_unit = s.unit;
        try code.append(gpa, .{ .s = s, .unit = u });
    }

    // Addresses inside the code that data holds (SEH scope tables, other tables), by target.
    var data_refs: std.ArrayList(u32) = .empty;
    {
        var seen: std.AutoHashMapUnmanaged(u32, void) = .empty;
        var it = img.relocs.keyIterator();
        while (it.next()) |a| {
            if (isCodeVa(&img, a.*)) continue;
            const tgt = img.u32At(a.*) orelse continue;
            if (tgt < text_va or tgt >= text_end) continue;
            if ((try seen.getOrPut(gpa, tgt)).found_existing) continue;
            try data_refs.append(gpa, tgt);
        }
        std.mem.sort(u32, data_refs.items, {}, std.sort.asc(u32));
    }

    var d = try dec.Decoder.init(null);
    const ctx = Ctx{ .img = &img };
    var written: usize = 0;
    for (units, 0..) |u, ui| {
        var w = Writer{};
        // Function sections first, so a same-unit target binds to its definition.
        const Fn = struct { s: *const MapSym, va: u32, end: u32, sec: i16, sym: u32, f: dec.Function };
        var fns: std.ArrayList(Fn) = .empty;
        var defined: std.StringHashMapUnmanaged(u32) = .empty;
        for (code.items, 0..) |cs, k| {
            if (cs.unit == null or cs.unit.? != ui or !cs.s.func) continue;
            const va = cs.s.va;
            const limit = if (k + 1 < code.items.len) code.items[k + 1].s.va else text_end;
            var f = try d.decode(gpa, text_bytes, text_va, va, limit, &ctx, null);
            _ = &f;
            const end = @max(f.end, va + 1);
            const body = try gpa.dupe(u8, text_bytes[va - text_va .. end - text_va]);
            const sec = try w.comdat(".text", body, SCN_TEXT);
            const sym = try w.sym(.{ .name = cs.s.name, .value = 0, .section = sec, .type = 0x20, .storage = if (cs.s.static) coff.C_STATIC else coff.C_EXTERNAL });
            try defined.put(gpa, cs.s.name, sym);
            try fns.append(gpa, .{ .s = cs.s, .va = va, .end = end, .sec = sec, .sym = sym, .f = f });
        }
        var externs: std.StringHashMapUnmanaged(u32) = .empty;
        var strings: std.StringHashMapUnmanaged(u32) = .empty;
        const Bind = struct {
            fn ext(wr: *Writer, ex: *std.StringHashMapUnmanaged(u32), def: *const std.StringHashMapUnmanaged(u32), name: []const u8) !u32 {
                if (def.get(name)) |i| return i;
                if (ex.get(name)) |i| return i;
                const i = try wr.sym(.{ .name = name, .value = 0, .section = 0, .type = 0, .storage = coff.C_EXTERNAL });
                try ex.put(gpa, name, i);
                return i;
            }
        };
        for (fns.items) |*f| {
            const si: usize = @intCast(f.sec - 1);
            const body = w.secs.items[si].data;
            var rels: std.ArrayList(Rel) = .empty;
            // Absolute fixups.
            var a = f.va;
            while (a + 4 <= f.end) : (a += 1) {
                if (!img.relocs.contains(a)) continue;
                const tgt = img.u32At(a) orelse continue;
                const off = a - f.va;
                if (tgt >= f.va and tgt < f.end) {
                    std.mem.writeInt(u32, body[off..][0..4], tgt - f.va, .little);
                    try rels.append(gpa, .{ .off = off, .sym = f.sym, .type = coff.DIR32 });
                    continue;
                }
                const o = owner(syms, tgt) orelse continue;
                const addend = tgt - o.va;
                var si2: u32 = undefined;
                if (addend == 0 and std.mem.startsWith(u8, o.name, "??_C@")) {
                    si2 = if (strings.get(o.name)) |x| x else blk: {
                        const bytes = try stringBytes(&img, tgt, std.mem.startsWith(u8, o.name, "??_C@_1"));
                        const sn = try w.comdat(".rdata", bytes, SCN_RDATA);
                        const x = try w.sym(.{ .name = o.name, .value = 0, .section = sn, .type = 0, .storage = coff.C_EXTERNAL });
                        try strings.put(gpa, o.name, x);
                        break :blk x;
                    };
                } else si2 = try Bind.ext(&w, &externs, &defined, o.name);
                std.mem.writeInt(u32, body[off..][0..4], addend, .little);
                try rels.append(gpa, .{ .off = off, .sym = si2, .type = coff.DIR32 });
            }
            // rel32 calls and jumps that leave the function (a call to its own start included).
            for (f.f.insns.items) |ins| {
                const tgt = ins.target orelse continue;
                if (ins.size < 5) continue;
                const b = ins.bytes;
                const rel32 = b[0] == 0xE8 or b[0] == 0xE9 or (b[0] == 0x0F and b[1] & 0xF0 == 0x80);
                if (!rel32) continue;
                const inside = tgt >= f.va and tgt < f.end;
                if (inside and !(ins.kind == .call and tgt == f.va)) continue;
                const off = ins.addr + ins.size - 4 - f.va;
                const o = owner(syms, tgt) orelse continue;
                const si2 = if (tgt == f.va) f.sym else try Bind.ext(&w, &externs, &defined, o.name);
                std.mem.writeInt(u32, body[off..][0..4], 0, .little);
                try rels.append(gpa, .{ .off = off, .sym = si2, .type = coff.REL32 });
            }
            std.mem.sort(Rel, rels.items, {}, struct {
                fn lt(_: void, x: Rel, y: Rel) bool {
                    return x.off < y.off;
                }
            }.lt);
            w.secs.items[si].relocs = rels;
            f.f.deinit(gpa);
            written += 1;
        }
        // What data points at inside a function (not at its start): a scope table's filter and
        // handler. The compiler's object holds them as references against the function plus an
        // offset; the decoder starts at each, as it does for the original's.
        var inner: std.ArrayList(Rel) = .empty;
        var inner_off: std.ArrayList(u32) = .empty;
        for (fns.items) |f| {
            for (data_refs.items) |tgt| {
                if (tgt <= f.va or tgt >= f.end) continue;
                try inner.append(gpa, .{ .off = @intCast(4 * inner.items.len), .sym = f.sym, .type = coff.DIR32 });
                try inner_off.append(gpa, tgt - f.va);
            }
        }
        if (inner.items.len > 0) {
            const xdata = try gpa.alloc(u8, 4 * inner.items.len);
            for (inner_off.items, 0..) |o, i| std.mem.writeInt(u32, xdata[4 * i ..][0..4], o, .little);
            try w.secs.append(gpa, .{ .name = ".xdata", .data = xdata, .relocs = inner, .chars = SCN_XDATA });
        }
        _ = try w.sym(.{ .name = "@comp.id", .value = LTCG_COMP_ID, .section = -1, .type = 0, .storage = coff.C_STATIC });
        util.makeDirs(util.dirname(u.out));
        try util.writeFile(u.out, try w.bytes());
    }
    return written;
}

/// The literal at va: up to its terminating NUL (a wide one: its 0x0000 unit).
fn stringBytes(img: *const pe.Image, va: u32, wide: bool) ![]u8 {
    var out: std.ArrayList(u8) = .empty;
    var a = va;
    var buf: [2]u8 = undefined;
    const step: u32 = if (wide) 2 else 1;
    while (out.items.len < 1 << 16) : (a += step) {
        if (!img.read(a, buf[0..step])) break;
        try out.appendSlice(gpa, buf[0..step]);
        if (buf[0] == 0 and (!wide or buf[1] == 0)) break;
    }
    return out.items;
}

test "unresolved names from link output" {
    const text =
        \\a.obj : error LNK2001: unresolved external symbol _strncpy_s
        \\b.obj : error LNK2019: unresolved external symbol "void __cdecl f(int)" (?f@@YAXH@Z) referenced in function "int __cdecl g(void)" (?g@@YAHXZ)
        \\c.obj : error LNK2001: unresolved external symbol __imp__SuspendThread@4
    ;
    const got = try unresolved(text);
    try std.testing.expectEqual(@as(usize, 3), got.len);
    try std.testing.expectEqualStrings("_strncpy_s", got[0]);
    try std.testing.expectEqualStrings("?f@@YAXH@Z", got[1]);
    try std.testing.expectEqualStrings("__imp__SuspendThread@4", got[2]);
}
