//! One function by recursive descent (funcdecode.py), the same way on both sides of a
//! comparison. The caller says what the bytes mean through a context:
//!
//!   ctx.relocAt(addr) ?u32    the address an absolute field at addr holds (a base relocation in
//!                             the image, a same-section DIR32 in an object), else null
//!   ctx.externalAt(addr) bool the rel32 field at addr is relocated against another symbol
//!                             (in an object a jmp to another function holds 0)
//!
//! Following every branch, rather than sweeping linearly, keeps MSVC's in-.text switch tables
//! and the int3 padding out of the instruction stream. A branch can still run into a table: a
//! call that does not return (exit) falls through into the switch table behind it. So the
//! descent repeats with the tables it found as barriers until they settle, and no instruction
//! overlaps a table: its bytes are compared as table entries, never decoded as code.
const std = @import("std");
pub const c = @import("c");

pub const Kind = enum { stop, call, jmp, jcc, other };

pub const Insn = struct {
    addr: u32,
    size: u8,
    kind: Kind,
    bytes: [16]u8,
    /// Direct branch/call destination.
    target: ?u32 = null,
    /// Jump table address, for jmp [table + reg*4].
    table: ?u32 = null,
    /// Capstone's text; empty unless the decoder keeps text.
    mn: []const u8 = "",
    op: []const u8 = "",

    pub fn code(i: *const Insn) []const u8 {
        return i.bytes[0..i.size];
    }

    /// The instruction ends the function on its own (ret, jmp, int3, ud2, hlt).
    pub fn terminates(i: Insn) bool {
        return i.kind == .stop or i.kind == .jmp;
    }
};

/// A dword jump table: n entries from addr, targets[k] the code address entry k names.
pub const Table = struct { addr: u32, n: u32, targets: []const u32 = &.{} };
/// A byte index table: bytes is the code slice [addr, addr + len).
pub const IndexTable = struct { addr: u32, len: u32, bytes: []const u8 = &.{} };
/// [lo, hi): bytes of a table, not code.
pub const Range = struct { lo: u32, hi: u32 };
pub const Call = struct { at: u32, t: u32 };
/// jmp/jcc leaving [start, limit): target null for a relocated (external) rel32.
pub const Exit = struct { at: u32, t: ?u32 };

pub const Function = struct {
    start: u32,
    insns: std.ArrayList(Insn) = .empty, // in address order
    tables: std.ArrayList(Table) = .empty, // dword jump tables
    index_tables: std.ArrayList(IndexTable) = .empty, // byte index tables
    calls: std.ArrayList(Call) = .empty,
    exits: std.ArrayList(Exit) = .empty,
    end: u32, // one past the last instruction or table byte
    overrun: bool = false, // descent wanted to run past `limit`

    pub fn deinit(f: *Function, gpa: std.mem.Allocator) void {
        for (f.tables.items) |t| gpa.free(t.targets);
        f.insns.deinit(gpa);
        f.tables.deinit(gpa);
        f.index_tables.deinit(gpa);
        f.calls.deinit(gpa);
        f.exits.deinit(gpa);
    }

    /// Merge another descent of the same bytes (an extra root: handler, funclet): its
    /// instructions not yet here, its tables, and its end. Call `sortInsns` after the last.
    pub fn mergeRoot(f: *Function, gpa: std.mem.Allocator, g: *const Function, with_index_and_calls: bool) !void {
        var have: std.AutoHashMapUnmanaged(u32, void) = .empty;
        defer have.deinit(gpa);
        for (f.insns.items) |i| try have.put(gpa, i.addr, {});
        for (g.insns.items) |i| if (!have.contains(i.addr)) try f.insns.append(gpa, i);
        for (g.tables.items) |t| {
            var dup = false;
            for (f.tables.items) |h| if (h.addr == t.addr) {
                dup = true;
            };
            if (!dup) try f.tables.append(gpa, .{ .addr = t.addr, .n = t.n, .targets = try gpa.dupe(u32, t.targets) });
        }
        if (with_index_and_calls) {
            try f.index_tables.appendSlice(gpa, g.index_tables.items);
            try f.calls.appendSlice(gpa, g.calls.items);
        }
        f.end = @max(f.end, g.end);
        // One root's descent can run into a table only another root's found.
        try f.dropTableOverlaps(gpa);
    }

    /// The bytes of every table, sorted and merged.
    pub fn dataRanges(f: *const Function, gpa: std.mem.Allocator) ![]Range {
        var out: std.ArrayList(Range) = .empty;
        for (f.tables.items) |t| if (t.n > 0) try out.append(gpa, .{ .lo = t.addr, .hi = t.addr + 4 * t.n });
        for (f.index_tables.items) |t| if (t.len > 0) try out.append(gpa, .{ .lo = t.addr, .hi = t.addr + t.len });
        std.mem.sort(Range, out.items, {}, struct {
            fn lt(_: void, x: Range, y: Range) bool {
                return x.lo < y.lo or (x.lo == y.lo and x.hi < y.hi);
            }
        }.lt);
        return out.toOwnedSlice(gpa);
    }

    /// Drops every instruction that overlaps a table (and the calls and exits it made): table
    /// bytes a fall-through decoded as code.
    pub fn dropTableOverlaps(f: *Function, gpa: std.mem.Allocator) !void {
        const ranges = try f.dataRanges(gpa);
        defer gpa.free(ranges);
        if (ranges.len == 0) return;
        var dropped: std.AutoHashMapUnmanaged(u32, void) = .empty;
        defer dropped.deinit(gpa);
        var k: usize = 0;
        for (f.insns.items) |i| {
            if (overlaps(ranges, i.addr, i.addr + i.size)) {
                try dropped.put(gpa, i.addr, {});
            } else {
                f.insns.items[k] = i;
                k += 1;
            }
        }
        if (dropped.count() == 0) return;
        f.insns.shrinkRetainingCapacity(k);
        k = 0;
        for (f.calls.items) |x| if (!dropped.contains(x.at)) {
            f.calls.items[k] = x;
            k += 1;
        };
        f.calls.shrinkRetainingCapacity(k);
        k = 0;
        for (f.exits.items) |x| if (!dropped.contains(x.at)) {
            f.exits.items[k] = x;
            k += 1;
        };
        f.exits.shrinkRetainingCapacity(k);
    }

    pub fn sortInsns(f: *Function) void {
        std.mem.sort(Insn, f.insns.items, {}, struct {
            fn lt(_: void, x: Insn, y: Insn) bool {
                return x.addr < y.addr;
            }
        }.lt);
    }
};

/// [lo, hi) overlaps one of the ranges.
fn overlaps(ranges: []const Range, lo: u32, hi: u32) bool {
    for (ranges) |r| if (lo < r.hi and r.lo < hi) return true;
    return false;
}

fn sameRanges(a: []const Range, b: []const Range) bool {
    if (a.len != b.len) return false;
    for (a, b) |x, y| if (x.lo != y.lo or x.hi != y.hi) return false;
    return true;
}

const COND = [_][]const u8{ "jo", "jno", "jb", "jae", "je", "jne", "jbe", "ja", "js", "jns", "jp", "jnp", "jl", "jge", "jle", "jg", "jecxz", "jcxz", "loop", "loope", "loopne" };

pub fn isCond(m: []const u8) bool {
    for (COND) |cc| if (std.mem.eql(u8, m, cc)) return true;
    return false;
}

fn eql(m: []const u8, s: []const u8) bool {
    return std.mem.eql(u8, m, s);
}

pub const Decoder = struct {
    h: c.csh,
    insn: [*c]c.cs_insn,
    /// Kept text (mnemonic, operands) goes here; null keeps none.
    text: ?std.mem.Allocator = null,

    pub fn init(text: ?std.mem.Allocator) !Decoder {
        var h: c.csh = 0;
        if (c.cs_open(c.CS_ARCH_X86, c.CS_MODE_32, &h) != c.CS_ERR_OK) return error.Capstone;
        _ = c.cs_option(h, c.CS_OPT_DETAIL, c.CS_OPT_ON);
        return .{ .h = h, .insn = c.cs_malloc(h), .text = text };
    }

    /// One instruction of `bytes` at `addr` as capstone prints it ("mnemonic op_str", stripped),
    /// or null when it does not decode. Into buf.
    pub fn render(d: *Decoder, bytes: []const u8, addr: u64, buf: []u8) ?[]const u8 {
        var p: [*c]const u8 = bytes.ptr;
        var n: usize = bytes.len;
        var a: u64 = addr;
        if (!c.cs_disasm_iter(d.h, &p, &n, &a, d.insn)) return null;
        const m = std.mem.sliceTo(&d.insn.*.mnemonic, 0);
        const o = std.mem.sliceTo(&d.insn.*.op_str, 0);
        const s = std.fmt.bufPrint(buf, "{s} {s}", .{ m, o }) catch return null;
        return std.mem.trim(u8, s, " \t\n\r\x0b\x0c");
    }

    /// decode_function(code, base, start, limit, reloc_at, noreturn, external_at).
    ///
    /// The descent runs again with the tables it found as barriers (a walk stops at table
    /// bytes) until the tables settle; what still overlaps a table is dropped.
    pub fn decode(d: *Decoder, gpa: std.mem.Allocator, code: []const u8, base: u32, start: u32, limit: u32, ctx: anytype, no_return: ?*const std.AutoHashMapUnmanaged(u32, void)) !Function {
        var barriers: []Range = &.{};
        defer gpa.free(barriers);
        var round: u32 = 0;
        while (true) : (round += 1) {
            var f = try d.descend(gpa, code, base, start, limit, ctx, no_return, barriers);
            const found = try f.dataRanges(gpa);
            if (sameRanges(found, barriers) or round == 7) {
                gpa.free(found);
                try f.dropTableOverlaps(gpa);
                f.end = start;
                for (f.insns.items) |i| f.end = @max(f.end, i.addr + i.size);
                for (f.tables.items) |t| f.end = @max(f.end, t.addr + 4 * t.n);
                for (f.index_tables.items) |t| f.end = @max(f.end, t.addr + t.len);
                return f;
            }
            f.deinit(gpa);
            gpa.free(barriers);
            barriers = found;
        }
    }

    /// One descent; a walk stops where `barriers` (table bytes) begin.
    fn descend(d: *Decoder, gpa: std.mem.Allocator, code: []const u8, base: u32, start: u32, limit: u32, ctx: anytype, no_return: ?*const std.AutoHashMapUnmanaged(u32, void), barriers: []const Range) !Function {
        var f = Function{ .start = start, .end = start };
        var seen: std.AutoArrayHashMapUnmanaged(u32, Insn) = .empty;
        defer seen.deinit(gpa);
        var work: std.ArrayList(u32) = .empty;
        defer work.deinit(gpa);
        var idx: std.ArrayList(u32) = .empty;
        defer idx.deinit(gpa);
        try work.append(gpa, start);
        while (work.pop()) |a0| {
            var a = a0;
            while (start <= a and a < limit and !seen.contains(a) and !overlaps(barriers, a, a + 1)) {
                const off = a - base;
                var p: [*c]const u8 = code.ptr + off;
                var n: usize = @min(16, code.len - off);
                var addr: u64 = a;
                if (n == 0 or !c.cs_disasm_iter(d.h, &p, &n, &addr, d.insn)) {
                    f.overrun = true;
                    break;
                }
                const ins = d.insn.*;
                // Running into a table's bytes: they are not code.
                if (overlaps(barriers, a, a + ins.size)) break;
                const m = std.mem.sliceTo(&ins.mnemonic, 0);
                var it = Insn{ .addr = a, .size = @intCast(ins.size), .kind = .other, .bytes = undefined };
                @memcpy(it.bytes[0..ins.size], ins.bytes[0..ins.size]);
                if (d.text) |ta| {
                    it.mn = try ta.dupe(u8, m);
                    it.op = try ta.dupe(u8, std.mem.sliceTo(&ins.op_str, 0));
                }
                const nxt = a + ins.size;
                if (nxt > limit) f.overrun = true;
                const x = ins.detail.*.unnamed_0.x86;
                if (std.mem.startsWith(u8, m, "ret") or eql(m, "int3") or eql(m, "ud2") or eql(m, "hlt")) {
                    it.kind = .stop;
                    try seen.put(gpa, a, it);
                    break;
                }
                if (eql(m, "call")) {
                    it.kind = .call;
                    var stop = false;
                    if (x.op_count > 0 and x.operands[0].type == c.X86_OP_IMM) {
                        const t: u32 = @truncate(@as(u64, @bitCast(x.operands[0].unnamed_0.imm)));
                        it.target = t;
                        try f.calls.append(gpa, .{ .at = a, .t = t });
                        if (no_return) |nr| stop = nr.contains(t);
                    }
                    try seen.put(gpa, a, it);
                    if (stop) break;
                    a = nxt;
                    continue;
                }
                const is_cond = isCond(m);
                if (eql(m, "jmp") or is_cond) {
                    it.kind = if (is_cond) .jcc else .jmp;
                    // Recorded first: its target or table is set on the entry below.
                    try seen.put(gpa, a, it);
                    if (x.op_count > 0 and x.operands[0].type == c.X86_OP_IMM) {
                        const t: u32 = @truncate(@as(u64, @bitCast(x.operands[0].unnamed_0.imm)));
                        seen.getPtr(a).?.target = t;
                        if (ins.size >= 5 and ctx.externalAt(nxt - 4)) {
                            try f.exits.append(gpa, .{ .at = a, .t = null });
                        } else if (start <= t and t < limit) {
                            try work.append(gpa, t);
                        } else try f.exits.append(gpa, .{ .at = a, .t = t });
                    } else if (!is_cond and x.op_count > 0 and x.operands[0].type == c.X86_OP_MEM) {
                        const mem = x.operands[0].unnamed_0.mem;
                        // The table's address through the relocation on the displacement: in an
                        // object the field holds only the addend against a $LN label.
                        const tbl = ctx.relocAt(a + x.encoding.disp_offset) orelse @as(u32, @truncate(@as(u64, @bitCast(mem.disp))));
                        if (mem.index != 0 and mem.scale == 4 and start <= tbl and tbl < limit) {
                            seen.getPtr(a).?.table = tbl;
                            // Entries run while each dword is relocated into the function. A
                            // relocation never sits at an instruction's first byte, so code ends the
                            // run on its own; a decoded address must not, since it may be this
                            // table's bytes decoded by a walk that fell into them. Another table's
                            // bytes end it.
                            var q = tbl;
                            var targets: std.ArrayList(u32) = .empty;
                            while (q + 4 <= limit) : (q += 4) {
                                if (q != tbl) {
                                    var other = false;
                                    for (barriers) |b| if (b.lo != tbl and b.lo <= q and q < b.hi) {
                                        other = true;
                                    };
                                    if (other) break;
                                }
                                const t = ctx.relocAt(q) orelse break;
                                if (!(start <= t and t < limit)) break;
                                try work.append(gpa, t);
                                try targets.append(gpa, t);
                            }
                            const cnt: u32 = @intCast(targets.items.len);
                            try f.tables.append(gpa, .{ .addr = tbl, .n = cnt, .targets = try targets.toOwnedSlice(gpa) });
                        }
                    }
                    if (!is_cond) break;
                    a = nxt;
                    continue;
                }
                // movzx reg, byte ptr [reg + idx_table]: the byte index of a sparse switch
                if (eql(m, "movzx") and x.op_count == 2 and x.operands[1].type == c.X86_OP_MEM and x.operands[1].size == 1) {
                    if (ctx.relocAt(a + x.encoding.disp_offset)) |disp| {
                        if (start <= disp and disp < limit and x.operands[1].unnamed_0.mem.base != 0) try idx.append(gpa, disp);
                    }
                }
                try seen.put(gpa, a, it);
                a = nxt;
            }
        }
        try f.insns.appendSlice(gpa, seen.values());
        f.sortInsns();
        for (f.insns.items) |i| f.end = @max(f.end, i.addr + i.size);
        for (f.tables.items) |t| f.end = @max(f.end, t.addr + 4 * t.n);
        // A byte index table runs to the next instruction, table, or the limit, up to padding.
        for (idx.items) |disp| {
            var stop = limit;
            for (f.insns.items) |i| if (i.addr > disp) {
                stop = @min(stop, i.addr);
                break;
            };
            for (f.tables.items) |t| if (t.addr > disp) {
                stop = @min(stop, t.addr);
            };
            var n: u32 = 0;
            while (disp + n < stop and code[disp + n - base] != 0xCC) n += 1;
            try f.index_tables.append(gpa, .{ .addr = disp, .len = n, .bytes = code[disp - base ..][0..n] });
            f.end = @max(f.end, disp + n);
        }
        return f;
    }
};

const TestCtx = struct {
    relocs: []const [2]u32,
    external: u32,

    pub fn relocAt(t: *const TestCtx, a: u32) ?u32 {
        for (t.relocs) |r| if (r[0] == a) return r[1];
        return null;
    }

    pub fn externalAt(t: *const TestCtx, a: u32) bool {
        return a == t.external;
    }
};

fn expectNoInsnIn(f: *const Function, lo: u32, hi: u32) !void {
    for (f.insns.items) |i| if (i.addr < hi and lo < i.addr + i.size) return error.TestInsnInTable;
}

// 00672be0 ReplaceAreas: a halt path ends in `call exit`, which returns as far as the decoder
// knows, so the walk ran on through the alignment into the switch table and decoded its
// entries as code (differently on each side: our object holds zeros there, the image the
// targets).
test "a walk that falls into a switch table stops there; the table stays data" {
    const code = [_]u8{
        0x83, 0xF8, 0x01, // 00 cmp eax, 1
        0x77, 0x0A, // 03 ja 0x0f
        0xFF, 0x24, 0x85, 0x18, 0x00, 0x00, 0x00, // 05 jmp [eax*4 + 0x18]
        0xC3, // 0c case 0: ret
        0xC3, // 0d case 1: ret
        0x90, // 0e
        0xE8, 0x00, 0x00, 0x00, 0x00, // 0f call exit
        0x8D, 0x49, 0x00, // 14 lea ecx, [ecx]
        0x90, // 17 nop
        0x0C, 0x00, 0x00, 0x00, // 18 table: 0x0c
        0x0D, 0x00, 0x00, 0x00, // 1c        0x0d
    };
    const ctx = TestCtx{ .relocs = &.{ .{ 0x08, 0x18 }, .{ 0x18, 0x0C }, .{ 0x1C, 0x0D } }, .external = 0x10 };
    var d = try Decoder.init(null);
    var f = try d.decode(std.testing.allocator, &code, 0, 0, code.len, &ctx, null);
    defer f.deinit(std.testing.allocator);
    try expectNoInsnIn(&f, 0x18, 0x20);
    try std.testing.expectEqual(@as(usize, 8), f.insns.items.len);
    try std.testing.expectEqual(@as(usize, 1), f.tables.items.len);
    try std.testing.expectEqualSlices(u32, &.{ 0x0C, 0x0D }, f.tables.items[0].targets);
    try std.testing.expectEqual(@as(u32, 0x20), f.end);
}

// The same, with the fall-through decoded before the jump that names the table: the table
// must not end at the bytes the walk decoded, and its cases must still be followed.
test "a table found after the walk ran into it keeps its entries" {
    var code: [0x2A]u8 = @splat(0xCC);
    const head = [_]u8{
        0x83, 0xF8, 0x01, // 00 cmp eax, 1
        0x76, 0x1B, // 03 jbe 0x20
        0xE8, 0x00, 0x00, 0x00, 0x00, // 05 call exit
        0x66, 0x90, // 0a xchg ax, ax
        0x28, 0x00, 0x00, 0x00, // 0c table: 0x28
        0x29, 0x00, 0x00, 0x00, // 10        0x29
    };
    @memcpy(code[0..head.len], &head);
    @memcpy(code[0x20..0x27], &[_]u8{ 0xFF, 0x24, 0x85, 0x0C, 0x00, 0x00, 0x00 }); // 20 jmp [eax*4 + 0x0c]
    code[0x28] = 0xC3; // case 0
    code[0x29] = 0xC3; // case 1
    const ctx = TestCtx{ .relocs = &.{ .{ 0x23, 0x0C }, .{ 0x0C, 0x28 }, .{ 0x10, 0x29 } }, .external = 0x06 };
    var d = try Decoder.init(null);
    var f = try d.decode(std.testing.allocator, &code, 0, 0, code.len, &ctx, null);
    defer f.deinit(std.testing.allocator);
    try expectNoInsnIn(&f, 0x0C, 0x14);
    try std.testing.expectEqual(@as(usize, 1), f.tables.items.len);
    try std.testing.expectEqualSlices(u32, &.{ 0x28, 0x29 }, f.tables.items[0].targets);
    var rets: usize = 0;
    for (f.insns.items) |i| if (i.addr == 0x28 or i.addr == 0x29) {
        rets += 1;
    };
    try std.testing.expectEqual(@as(usize, 2), rets);
}
