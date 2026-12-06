//! The original image (refimage.py): the carve into functions, functions.tsv, and the decoded
//! model the comparisons read (Reference.model: each function decoded, with what it refers to).
const std = @import("std");
const pe_mod = @import("pe.zig");
const dec = @import("decode.zig");
const proc = @import("proc.zig");
const confirmed_starts = @import("confirmed_starts.zig");
const util = @import("util.zig");

const gpa = util.gpa;

// Reasons, in the alphabetical order Python's sorted() joins them.
const WHY = [_][]const u8{ "call", "data", "entry", "export", "fptr", "jmp", "next", "pad", "seed", "seh", "unwind", "vtbl" };
const W = struct {
    const call = 1 << 0;
    const data = 1 << 1;
    const entry = 1 << 2;
    const exp = 1 << 3;
    const fptr = 1 << 4;
    const jmp = 1 << 5;
    const next = 1 << 6;
    const pad = 1 << 7;
    const seed = 1 << 8;
    const seh = 1 << 9;
    const unwind = 1 << 10;
    const vtbl = 1 << 11;
};

/// One row of functions.tsv.
pub const Carved = struct { end: u32, ninsns: usize, why: []const u8, roots: []u32 };

pub const RefKind = enum { import, string, self, fptr, data, call };

/// (insn addr, field offset, size, kind, target) - refimage.refs_of. `int` holds the address
/// (self: the offset from the start); `bytes` the import's 'dll!name' or the string's bytes.
pub const Ref = struct { a: u32, off: u8, size: u8, kind: RefKind, int: u32 = 0, bytes: []const u8 = "" };

pub const ModelEntry = struct { f: dec.Function, refs: []Ref };

pub const Reference = struct {
    img: pe_mod.Image,
    code: []u8,
    ts: u32,
    te: u32,
    d: dec.Decoder,
    cache: std.AutoHashMapUnmanaged(u64, dec.Function) = .empty,
    /// start -> (end, ninsns, why, roots), from carve() or load().
    functions: std.AutoArrayHashMapUnmanaged(u32, Carved) = .empty,
    starts: []u32 = &.{},
    imports: ?std.AutoHashMapUnmanaged(u32, []const u8) = null,

    pub fn open(exe: []const u8) !*Reference {
        const data = try util.readFile(exe);
        const img = try pe_mod.Image.parse(gpa, data);
        const text = img.section(".text") orelse return error.NoText;
        const r = try gpa.create(Reference);
        r.* = .{ .img = img, .code = undefined, .ts = img.base + text.va, .te = img.base + text.va + text.vsize, .d = try dec.Decoder.init(null) };
        r.code = try gpa.alloc(u8, text.vsize);
        _ = r.img.read(r.ts, r.code);
        return r;
    }

    pub fn inText(r: *const Reference, v: u32) bool {
        return r.ts <= v and v < r.te;
    }

    pub fn relocAt(r: *const Reference, a: u32) ?u32 {
        if (!r.img.relocs.contains(a)) return null;
        if (r.inText(a)) return std.mem.readInt(u32, r.code[a - r.ts ..][0..4], .little);
        return r.img.u32At(a);
    }

    pub fn externalAt(_: *const Reference, _: u32) bool {
        return false;
    }

    fn fn_(r: *Reference, s: u32, limit: u32) !*dec.Function {
        const key = (@as(u64, s) << 32) | limit;
        const g = try r.cache.getOrPut(gpa, key);
        if (!g.found_existing) g.value_ptr.* = try r.d.decode(gpa, r.code, r.ts, s, limit, r, null);
        return g.value_ptr;
    }

    /// Reference.decode: the function and its extra roots (handlers, funclets), decoded with
    /// the same limit and merged.
    pub fn decodeWithRoots(r: *Reference, start: u32, limit: u32, roots: []const u32) !dec.Function {
        var f = try r.d.decode(gpa, r.code, r.ts, start, limit, r, null);
        if (roots.len > 0) {
            for (roots) |rt| {
                const g = try r.d.decode(gpa, r.code, r.ts, rt, limit, r, null);
                try f.mergeRoot(gpa, &g, true);
            }
            f.sortInsns();
        }
        return f;
    }

    fn padOnlyBetween(r: *const Reference, a: u32, b: u32) bool {
        for (r.code[a - r.ts .. b - r.ts]) |x| if (x != 0xCC) return false;
        return true;
    }

    fn u32c(r: *const Reference, k: usize) u32 {
        return std.mem.readInt(u32, r.code[k..][0..4], .little);
    }

    // -- the carve ------------------------------------------------------------

    fn sehPrologs(r: *Reference, ptr_at: *const std.AutoHashMapUnmanaged(u32, u32), out: *std.AutoHashMapUnmanaged(u32, void)) !void {
        const code = r.code;
        var sites: std.AutoArrayHashMapUnmanaged(u32, std.ArrayList(u32)) = .empty;
        var k: usize = 0;
        while (k + 12 < code.len) : (k += 1) {
            var q: usize = undefined;
            if (code[k] == 0x6A) q = k + 2 else if (code[k] == 0x68 and !r.img.relocs.contains(r.ts + @as(u32, @intCast(k)) + 1)) q = k + 5 else continue;
            if (q + 10 > code.len or code[q] != 0x68 or !r.img.relocs.contains(r.ts + @as(u32, @intCast(q)) + 1) or code[q + 5] != 0xE8) continue;
            const tbl = r.u32c(q + 1);
            if (r.inText(tbl)) continue;
            var any = false;
            var a = tbl;
            while (a < tbl +% 0x40) : (a += 4) if (ptr_at.contains(a)) {
                any = true;
                break;
            };
            if (!any) continue;
            const rel: i32 = @bitCast(r.u32c(q + 6));
            const callee: u32 = @bitCast(@as(i32, @bitCast(r.ts + @as(u32, @intCast(q)) + 10)) +% rel);
            const g = try sites.getOrPut(gpa, callee);
            if (!g.found_existing) g.value_ptr.* = .empty;
            try g.value_ptr.append(gpa, r.ts + @as(u32, @intCast(k)));
        }
        var it = sites.iterator();
        while (it.next()) |e| if (e.value_ptr.items.len >= 8 and r.inText(e.key_ptr.*)) {
            for (e.value_ptr.items) |a| try out.put(gpa, a, {});
        };
    }

    /// The filters and handlers an SEH scope table names. VC8 lays them out inside their
    /// function: an __except filter returns to the runtime, an __except block resumes in the
    /// function's body, a __finally block is called from the body on the normal path. None of
    /// them is a function of its own. With /GS the frame is SEH4 (`push -2`, _except_handler4:
    /// 16 bytes of cookie offsets, then the records); with /GS- it is SEH3 (`push -1`,
    /// _except_handler3: the records from the table's start). A record is {enclosing level,
    /// filter, handler}.
    fn sehScopeTargets(r: *Reference, ptrs: *const std.AutoHashMapUnmanaged(u32, u32), out: *std.AutoHashMapUnmanaged(u32, void)) !void {
        const code = r.code;
        // A frame is `push -2; push table; push handler; mov eax, fs:[0]` (inline) or
        // `push size; push table; call P` with P the shared prolog (called from 8+ such sites).
        const Site = struct { tbl: u32, callee: ?u32, seh3: bool };
        var found: std.ArrayList(Site) = .empty;
        var per_callee: std.AutoHashMapUnmanaged(u32, u32) = .empty;
        var k: usize = 0;
        while (k + 17 < code.len) : (k += 1) {
            var q: usize = undefined;
            if (code[k] == 0x6A) q = k + 2 else if (code[k] == 0x68 and !r.img.relocs.contains(r.ts + @as(u32, @intCast(k)) + 1)) q = k + 5 else continue;
            if (code[q] != 0x68 or !r.img.relocs.contains(r.ts + @as(u32, @intCast(q)) + 1)) continue;
            const tbl = r.u32c(q + 1);
            if (r.img.sectionAt(tbl) == null or r.inText(tbl)) continue;
            if (code[k] == 0x6A and (code[k + 1] == 0xFE or code[k + 1] == 0xFF) and code[q + 5] == 0x68 and
                std.mem.eql(u8, code[q + 10 .. q + 16], &.{ 0x64, 0xA1, 0, 0, 0, 0 }))
            {
                try found.append(gpa, .{ .tbl = tbl, .callee = null, .seh3 = code[k + 1] == 0xFF });
            } else if (code[q + 5] == 0xE8) {
                const rel: i32 = @bitCast(r.u32c(q + 6));
                const callee: u32 = @bitCast(@as(i32, @bitCast(r.ts + @as(u32, @intCast(q)) + 10)) +% rel);
                try found.append(gpa, .{ .tbl = tbl, .callee = callee, .seh3 = (r.img.u32At(tbl) orelse 0) == 0xFFFFFFFF });
                const g = try per_callee.getOrPut(gpa, callee);
                if (!g.found_existing) g.value_ptr.* = 0;
                g.value_ptr.* += 1;
            }
        }
        for (found.items) |site| {
            if (site.callee) |c| if ((per_callee.get(c) orelse 0) < 8) continue;
            const top: u32 = if (site.seh3) 0xFFFFFFFF else 0xFFFFFFFE;
            var rec = if (site.seh3) site.tbl else site.tbl +% 16;
            while (true) : (rec +%= 12) {
                const lvl = r.img.u32At(rec) orelse break;
                const h = ptrs.get(rec +% 8) orelse break;
                if (!(lvl == top or lvl < 0x100)) break;
                try out.put(gpa, h, {});
                if (ptrs.get(rec +% 4)) |f| try out.put(gpa, f, {});
            }
        }
    }

    /// The code the exception tables name: SEH filters and handlers, and from each C++ FuncInfo
    /// the catch blocks and the unwind funclets. The unwind funclets go to `unwind` too.
    fn ehTargets(r: *Reference, ptrs: *const std.AutoHashMapUnmanaged(u32, u32), out: *std.AutoHashMapUnmanaged(u32, void), unwind: *std.AutoHashMapUnmanaged(u32, void)) !void {
        try r.sehScopeTargets(ptrs, out);
        const code = r.code;
        var k: usize = 0;
        while (k + 12 < code.len) : (k += 1) {
            if (code[k] != 0x6A and code[k] != 0x68) continue;
            const q = k + @as(usize, if (code[k] == 0x6A) 2 else 5);
            if (code[q] != 0x68) continue;
            if (!r.img.relocs.contains(r.ts + @as(u32, @intCast(q)) + 1)) continue;
            const tbl = r.u32c(q + 1);
            if (r.img.sectionAt(tbl) == null or r.inText(tbl)) continue;
            var rec = tbl +% 16;
            while (true) : (rec +%= 12) {
                const lvl = r.img.u32At(rec) orelse break;
                const h = ptrs.get(rec +% 8) orelse break;
                if (!(lvl == 0xFFFFFFFE or lvl < 0x100)) break;
                try out.put(gpa, h, {});
                if (ptrs.get(rec +% 4)) |f| try out.put(gpa, f, {});
            }
        }
        for (r.img.sections) |sec| {
            if (!std.mem.eql(u8, sec.name, ".rdata") and !std.mem.eql(u8, sec.name, ".data")) continue;
            const base = r.img.base + sec.va;
            const buf = try gpa.alloc(u8, sec.vsize);
            _ = r.img.read(base, buf);
            var o: usize = 0;
            while (o + 20 < buf.len) : (o += 4) {
                const magic = std.mem.readInt(u32, buf[o..][0..4], .little);
                if (magic != 0x19930520 and magic != 0x19930521 and magic != 0x19930522) continue;
                const fi = base + @as(u32, @intCast(o));
                const nstate = std.mem.readInt(u32, buf[o + 4 ..][0..4], .little);
                const punw = std.mem.readInt(u32, buf[o + 8 ..][0..4], .little);
                const ntry = std.mem.readInt(u32, buf[o + 12 ..][0..4], .little);
                const ptry = std.mem.readInt(u32, buf[o + 16 ..][0..4], .little);
                if (nstate > 0x1000 or ntry > 0x100) continue;
                if (punw != 0 and r.img.relocs.contains(fi + 8)) {
                    for (0..nstate) |j| if (ptrs.get(punw +% 8 * @as(u32, @intCast(j)) +% 4)) |a| {
                        try out.put(gpa, a, {});
                        try unwind.put(gpa, a, {});
                    };
                }
                if (ptry != 0 and r.img.relocs.contains(fi + 16)) {
                    for (0..ntry) |j| {
                        const e = ptry +% 20 * @as(u32, @intCast(j));
                        const ncatch = r.img.u32At(e +% 12) orelse break;
                        const phand = r.img.u32At(e +% 16) orelse break;
                        for (0..@min(ncatch, 0x100)) |cc| if (ptrs.get(phand +% 16 * @as(u32, @intCast(cc)) +% 12)) |a| try out.put(gpa, a, {});
                    }
                }
            }
        }
    }

    /// refimage.carve: fills `functions`. `confirmed` are starts the evidence
    /// confirms for this image (evidence/confirmed-starts.tsv).
    pub fn carve(r: *Reference, confirmed: []const u32) !void {
        const img = &r.img;
        var why: std.AutoArrayHashMapUnmanaged(u32, u16) = .empty;
        const add = struct {
            fn f(w: *std.AutoArrayHashMapUnmanaged(u32, u16), a: u32, bit: u16) !void {
                const g = try w.getOrPut(gpa, a);
                if (!g.found_existing) g.value_ptr.* = 0;
                g.value_ptr.* |= bit;
            }
        }.f;
        const ts = r.ts;
        const te = r.te;
        try add(&why, ts, W.pad);
        var a: u32 = ts + 16;
        while (a < te) : (a += 16) if (r.code[a - ts - 1] == 0xCC and r.code[a - ts] != 0xCC) try add(&why, a, W.pad);
        for (confirmed) |start| {
            if (!r.inText(start)) return error.ConfirmedStartOutsideText;
            try add(&why, start, W.seed);
        }
        const entry = img.base + img.entry_rva;
        if (r.inText(entry)) try add(&why, entry, W.entry);
        for (try img.exports(gpa)) |v| if (r.inText(v)) try add(&why, v, W.exp);

        var data_ptrs: std.AutoHashMapUnmanaged(u32, u32) = .empty;
        var others: std.AutoArrayHashMapUnmanaged(u32, void) = .empty;
        {
            var rit = img.relocs.keyIterator();
            while (rit.next()) |rp| {
                const rv = rp.*;
                if (r.inText(rv)) continue;
                const v = img.u32At(rv) orelse continue;
                if (r.inText(v)) try data_ptrs.put(gpa, rv, v);
            }
        }
        // An SEH4 scope record holds its filter and handler side by side, which reads like a
        // vtable; they are entries into their function, not starts.
        var scope: std.AutoHashMapUnmanaged(u32, void) = .empty;
        try r.sehScopeTargets(&data_ptrs, &scope);
        {
            var dit = data_ptrs.iterator();
            while (dit.next()) |e| {
                const adjacent = data_ptrs.contains(e.key_ptr.* -% 4) or data_ptrs.contains(e.key_ptr.* +% 4);
                if (adjacent and !scope.contains(e.value_ptr.*)) try add(&why, e.value_ptr.*, W.vtbl);
                try others.put(gpa, e.value_ptr.*, {});
            }
        }
        // A __finally block is also called from its function's body on the normal path, just
        // ahead of it, at its entry or a few straight-line instructions past it (the entry
        // re-materialises a register first): those call targets are in the function, not starts.
        // A handler that is a function of its own (the CRT's __finally { _unlockexit(); } names
        // _unlockexit itself) is called from afar and stays a start.
        var scope_run: std.AutoHashMapUnmanaged(u32, void) = .empty;
        {
            var sit = scope.keyIterator();
            while (sit.next()) |h| {
                if (!r.inText(h.*)) continue;
                var g = try r.d.decode(gpa, r.code, ts, h.*, te, r, null);
                defer g.deinit(gpa);
                var at = h.*;
                for (g.insns.items) |ins| {
                    if (ins.addr < at) continue;
                    if (ins.addr != at) break;
                    try scope_run.put(gpa, ins.addr, {});
                    if (ins.kind != .other) break;
                    at = ins.addr + ins.size;
                }
            }
        }
        var seh_all: std.AutoHashMapUnmanaged(u32, void) = .empty;
        try r.sehPrologs(&data_ptrs, &seh_all);
        var eh: std.AutoHashMapUnmanaged(u32, void) = .empty;
        var unwind: std.AutoHashMapUnmanaged(u32, void) = .empty;
        try r.ehTargets(&data_ptrs, &eh, &unwind);
        // A C++ unwind funclet (`__unwindfunclet$f$n`) is no entry into its function: VC8 emits
        // each one, and the __ehhandler stub after them, as code of its own in .text$x, apart from
        // the function's COMDAT. Read as a root, it joined whatever piece preceded it, so each
        // __ehhandler stub carried the next function's first funclet and compared longer than
        // ours. Each funclet is a piece of its own. Catch blocks and SEH funclets stay roots: VC8
        // lays those out inside their function.
        {
            var uit = unwind.keyIterator();
            while (uit.next()) |u| if (r.inText(u.*)) try add(&why, u.*, W.unwind);
        }

        while (true) {
            while (true) {
                const starts = try sortedKeys(&why);
                var calls: std.AutoHashMapUnmanaged(u32, void) = .empty;
                var fall: std.AutoHashMapUnmanaged(u32, void) = .empty;
                for (starts, 0..) |s, i| {
                    const limit = if (i + 1 < starts.len) starts[i + 1] else te;
                    const f = try r.fn_(s, limit);
                    for (f.calls.items) |cl| {
                        if (!r.inText(cl.t)) continue;
                        if (scope_run.contains(cl.t) and cl.t > cl.at and cl.t - cl.at <= 64) continue;
                        // `call $+5; pop` reads EIP: the target is the next instruction, a pop.
                        if (cl.t == cl.at + 5) {
                            const b = r.code[cl.t - ts];
                            if ((b >= 0x58 and b <= 0x5F) or b == 0x8F) continue;
                        }
                        try calls.put(gpa, cl.t, {});
                    }
                    if (f.insns.items.len > 0 and i + 1 < starts.len) {
                        const last = f.insns.items[f.insns.items.len - 1];
                        const end = last.addr + last.size;
                        if (end > limit or (end == limit and !last.terminates())) try fall.put(gpa, limit, {});
                        const beyond = if (i + 2 < starts.len) starts[i + 2] else te;
                        for (f.exits.items) |e| if (e.t) |t| if (limit < t and t < beyond) try fall.put(gpa, limit, {});
                    }
                }
                // The funclets are no starts, but what they call is.
                var hit = scope.keyIterator();
                while (hit.next()) |h| {
                    if (!r.inText(h.*) or why.contains(h.*)) continue;
                    const i = floorIdx(starts, h.*) orelse continue;
                    const limit = if (i + 1 < starts.len) starts[i + 1] else te;
                    if (h.* >= limit) continue;
                    const g = try r.fn_(h.*, limit);
                    for (g.calls.items) |cl| {
                        if (!r.inText(cl.t)) continue;
                        if (scope_run.contains(cl.t) and cl.t > cl.at and cl.t - cl.at <= 64) continue;
                        try calls.put(gpa, cl.t, {});
                    }
                }
                var changed = false;
                var cit = calls.keyIterator();
                while (cit.next()) |t| {
                    const cur = why.get(t.*) orelse 0;
                    if (cur & W.call == 0) {
                        try add(&why, t.*, W.call);
                        changed = true;
                    }
                }
                var fit = fall.keyIterator();
                while (fit.next()) |fa| if (why.get(fa.*)) |w| if (w == W.pad) {
                    _ = why.swapRemove(fa.*);
                    changed = true;
                };
                if (!changed) break;
            }
            const starts = try sortedKeys(&why);
            var reached: std.AutoHashMapUnmanaged(u32, void) = .empty;
            var targets: std.AutoArrayHashMapUnmanaged(u32, void) = .empty;
            var tails: std.AutoArrayHashMapUnmanaged(u32, void) = .empty;
            var ends: std.AutoHashMapUnmanaged(u32, u32) = .empty;
            for (starts, 0..) |s, i| {
                const limit = if (i + 1 < starts.len) starts[i + 1] else te;
                const f = try r.fn_(s, limit);
                try ends.put(gpa, s, f.end);
                for (f.exits.items) |e| if (e.t) |t| if (r.inText(t)) {
                    for (f.insns.items) |ins| if (ins.addr == e.at and ins.kind == .jmp) {
                        try tails.put(gpa, t, {});
                        break;
                    };
                };
                for (f.insns.items) |ins| {
                    try reached.put(gpa, ins.addr, {});
                    if (ins.size < 5 or !img.relocs.contains(ins.addr + ins.size - 4)) continue;
                    const b0 = ins.bytes[0];
                    if (b0 == 0x68 or (b0 >= 0xB8 and b0 <= 0xBF) or b0 == 0xC7) {
                        const v = std.mem.readInt(u32, ins.bytes[ins.size - 4 ..][0..4], .little);
                        if (r.inText(v)) try targets.put(gpa, v, {});
                    }
                }
            }
            var added: usize = 0;
            var pending: std.ArrayList(struct { a: u32, w: u16 }) = .empty;
            for (targets.keys()) |v| if (!reached.contains(v) and !why.contains(v)) try pending.append(gpa, .{ .a = v, .w = W.fptr });
            var sit = seh_all.keyIterator();
            while (sit.next()) |v| if (!reached.contains(v.*) and !why.contains(v.*)) try pending.append(gpa, .{ .a = v.*, .w = W.seh });
            for (others.keys()) |v| {
                if (reached.contains(v) or why.contains(v) or eh.contains(v)) continue;
                const i = floorIdx(starts, v) orelse continue;
                const e = ends.get(starts[i]).?;
                if (e <= v and r.padOnlyBetween(e, v)) try pending.append(gpa, .{ .a = v, .w = W.data });
            }
            for (tails.keys()) |v| {
                if (reached.contains(v) or why.contains(v)) continue;
                const i = floorIdx(starts, v) orelse continue;
                const e = ends.get(starts[i]).?;
                if (e <= v and r.padOnlyBetween(e, v)) try pending.append(gpa, .{ .a = v, .w = W.jmp });
            }
            // A function whose code ends on a 16-byte boundary needs no padding before the next
            // one, so the pad rule cannot see that one's start; nothing may call it either (an
            // unreferenced function the link keeps, one reached through a table the carve does
            // not read). Its start is where the decoded function before it ends. Code that data
            // points at is left to the rule for it above: an SEH __finally or C++ catch block laid
            // out after its function's body is an entry into that function, not one of its own.
            for (starts) |s| {
                const e = ends.get(s).?;
                if (e % 16 != 0 or e >= te) continue;
                if (reached.contains(e) or why.contains(e) or others.contains(e) or eh.contains(e)) continue;
                if (r.code[e - ts] == 0xCC) continue;
                try pending.append(gpa, .{ .a = e, .w = W.next });
            }
            // The same where a function ends with an SEH funclet laid out after its body.
            var fit2 = scope.keyIterator();
            while (fit2.next()) |h| {
                if (!r.inText(h.*) or why.contains(h.*)) continue;
                const i = floorIdx(starts, h.*) orelse continue;
                const limit = if (i + 1 < starts.len) starts[i + 1] else te;
                if (h.* >= limit) continue;
                const e = (try r.fn_(h.*, limit)).end;
                if (e % 16 != 0 or e >= te) continue;
                if (reached.contains(e) or why.contains(e) or others.contains(e) or eh.contains(e)) continue;
                if (r.code[e - ts] == 0xCC) continue;
                try pending.append(gpa, .{ .a = e, .w = W.next });
            }
            for (pending.items) |p| {
                try add(&why, p.a, p.w);
                added += 1;
            }
            if (added == 0) break;
        }

        const starts = try sortedKeys(&why);
        var roots: std.AutoHashMapUnmanaged(u32, std.ArrayList(u32)) = .empty;
        for (others.keys()) |v| {
            if (why.contains(v)) continue;
            const i = floorIdx(starts, v) orelse continue;
            const g = try roots.getOrPut(gpa, starts[i]);
            if (!g.found_existing) g.value_ptr.* = .empty;
            try g.value_ptr.append(gpa, v);
        }
        for (starts, 0..) |s, i| {
            const limit = if (i + 1 < starts.len) starts[i + 1] else te;
            const f = try r.fn_(s, limit);
            var end = f.end;
            var n: usize = f.insns.items.len;
            var rl: []u32 = &.{};
            if (roots.getPtr(s)) |lst| {
                rl = lst.items;
                std.mem.sort(u32, rl, {}, std.sort.asc(u32));
                var have: std.AutoHashMapUnmanaged(u32, void) = .empty;
                for (f.insns.items) |ins| try have.put(gpa, ins.addr, {});
                for (rl) |rt| {
                    const g = try r.fn_(rt, limit);
                    for (g.insns.items) |ins| if (!have.contains(ins.addr)) {
                        try have.put(gpa, ins.addr, {});
                        n += 1;
                    };
                    end = @max(end, g.end);
                }
            }
            var wl: std.ArrayList(u8) = .empty;
            const bits = why.get(s).?;
            for (WHY, 0..) |name, bi| if (bits & (@as(u16, 1) << @intCast(bi)) != 0) {
                if (wl.items.len > 0) try wl.append(gpa, '+');
                try wl.appendSlice(gpa, name);
            };
            try r.functions.put(gpa, s, .{ .end = end, .ninsns = n, .why = wl.items, .roots = rl });
        }
        r.starts = starts;
    }

    pub fn writeFunctions(r: *const Reference, path: []const u8) !void {
        var out: std.ArrayList(u8) = .empty;
        try out.appendSlice(gpa, "start\tend\tinsns\twhy\troots\n");
        for (r.starts) |s| {
            const f = r.functions.get(s).?;
            try out.print(gpa, "{x:0>8}\t{x:0>8}\t{d}\t{s}\t", .{ s, f.end, f.ninsns, f.why });
            for (f.roots, 0..) |rt, k| try out.print(gpa, "{s}{x:0>8}", .{ if (k == 0) "" else ",", rt });
            try out.append(gpa, '\n');
        }
        try util.writeFile(path, out.items);
    }

    /// Reference.load: functions.tsv as the carve wrote it.
    pub fn load(r: *Reference, path: []const u8) !void {
        var it = util.Lines{ .data = try util.readFile(path) };
        while (it.next()) |line| {
            if (std.mem.startsWith(u8, line, "#") or std.mem.startsWith(u8, line, "start")) continue;
            const p = try util.split(line, '\t');
            var roots: std.ArrayList(u32) = .empty;
            if (p.len > 4) {
                var ri = std.mem.splitScalar(u8, p[4], ',');
                while (ri.next()) |x| if (x.len > 0) try roots.append(gpa, try util.hex(x));
            }
            try r.functions.put(gpa, try util.hex(p[0]), .{ .end = try util.hex(p[1]), .ninsns = try std.fmt.parseInt(usize, p[2], 10), .why = p[3], .roots = roots.items });
        }
        r.starts = try gpa.dupe(u32, r.functions.keys());
        std.mem.sort(u32, r.starts, {}, std.sort.asc(u32));
    }

    // -- what each function refers to ------------------------------------------

    /// A NUL-terminated string (ASCII or UTF-16) starting at va in a data section, as the
    /// bytes a literal would hold, else null.
    pub fn stringAt(r: *const Reference, va: u32) !?[]const u8 {
        const s = r.img.sectionAt(va) orelse return null;
        if (!std.mem.eql(u8, s.name, ".rdata") and !std.mem.eql(u8, s.name, ".data")) return null;
        const buf = try gpa.alloc(u8, @min(512, r.img.base + s.end() - va));
        if (!r.img.read(va, buf)) return error.OutsideImage;
        return literalAt(buf);
    }

    /// refs_of: every base-relocated field and every branch/call that leaves the function.
    pub fn refsOf(r: *Reference, start: u32, f: *const dec.Function) ![]Ref {
        if (r.imports == null) r.imports = try r.img.imports(gpa);
        const imports = &r.imports.?;
        const end = f.end;
        var out: std.ArrayList(Ref) = .empty;
        for (f.insns.items) |*i| {
            var field: u8 = 0;
            while (field + 3 < i.size) : (field += 1) {
                const a = i.addr + field;
                if (!r.img.relocs.contains(a)) continue;
                const v = std.mem.readInt(u32, i.bytes[field..][0..4], .little);
                var ref = Ref{ .a = i.addr, .off = field, .size = 4, .kind = .data, .int = v };
                if (imports.get(v)) |nm| {
                    ref.kind = .import;
                    ref.bytes = nm;
                } else if (start <= v and v < end) {
                    ref.kind = .self;
                    ref.int = v - start;
                } else if (r.inText(v)) {
                    ref.kind = .fptr;
                } else if (try r.stringAt(v)) |st| {
                    ref.kind = .string;
                    ref.bytes = st;
                }
                try out.append(gpa, ref);
            }
            // A call of the function's own entry is a call like any other (our object
            // relocates it against our symbol).
            if (i.target) |t| if (!(start <= t and t < end) or (i.bytes[0] == 0xE8 and t == start)) {
                const off: u8 = if (i.bytes[0] == 0xE8 or i.bytes[0] == 0xE9 or (i.bytes[0] == 0x0F and i.size >= 6)) i.size - 4 else i.size - 1;
                try out.append(gpa, .{ .a = i.addr, .off = off, .size = i.size - off, .kind = .call, .int = t });
            };
        }
        return out.items;
    }

    /// Reference.model: start -> (decoded function with text, refs), for every carved function.
    pub fn model(r: *Reference) !std.AutoHashMapUnmanaged(u32, ModelEntry) {
        var out: std.AutoHashMapUnmanaged(u32, ModelEntry) = .empty;
        try out.ensureTotalCapacity(gpa, @intCast(r.starts.len));
        r.d.text = gpa;
        defer r.d.text = null;
        for (r.starts, 0..) |s, k| {
            const limit = if (k + 1 < r.starts.len) r.starts[k + 1] else r.te;
            const f = try r.decodeWithRoots(s, limit, r.functions.get(s).?.roots);
            const refs = try r.refsOf(s, &f);
            out.putAssumeCapacity(s, .{ .f = f, .refs = refs });
        }
        return out;
    }
};

fn sortedKeys(why: *const std.AutoArrayHashMapUnmanaged(u32, u16)) ![]u32 {
    const ks = try gpa.dupe(u32, why.keys());
    std.mem.sort(u32, ks, {}, std.sort.asc(u32));
    return ks;
}

/// Index of the last start <= v (bisect_right - 1), or null.
fn floorIdx(starts: []const u32, v: u32) ?usize {
    const i = std.sort.upperBound(u32, starts, v, struct {
        fn cmp(key: u32, x: u32) std.math.Order {
            return std.math.order(key, x);
        }
    }.cmp);
    return if (i == 0) null else i - 1;
}

/// `oracle-zig carve [Game.exe] [functions.tsv] [confirmed-starts.tsv]`
pub fn carveMain(args: []const []const u8) !void {
    const exe = if (args.len > 0) args[0] else "../reference/Game.exe";
    const out = if (args.len > 1) args[1] else "../build/ref/functions.tsv";
    const evidence = if (args.len > 2) args[2] else "../evidence/confirmed-starts.tsv";
    const r = try Reference.open(exe);
    const confirmed = try confirmed_starts.read(gpa, try util.readFile(evidence), r.img.data);
    try r.carve(confirmed);
    try r.writeFunctions(out);
    util.say(try std.fmt.allocPrint(gpa, "{d} functions -> {s}\n", .{ r.starts.len, out }));
}

/// The carver's own source, so a change to the carve invalidates the cache too.
const carver_sources = [_][]const u8{
    @embedFile("refimage.zig"),
    @embedFile("decode.zig"),
    @embedFile("pe.zig"),
    @embedFile("confirmed_starts.zig"),
};

fn hexSha256(data: []const u8) [64]u8 {
    var digest: [32]u8 = undefined;
    std.crypto.hash.sha2.Sha256.hash(data, &digest, .{});
    return std.fmt.bytesToHex(digest, .lower);
}

/// The key `build/ref/functions.tsv.inputs` records: image, evidence and carver SHA-256.
fn inputsKey(image_hash: []const u8, evidence: []const u8) ![]u8 {
    var h = std.crypto.hash.sha2.Sha256.init(.{});
    for (carver_sources) |src| {
        var len: [8]u8 = undefined;
        std.mem.writeInt(u64, &len, src.len, .little);
        h.update(&len);
        h.update(src);
    }
    var carver: [32]u8 = undefined;
    h.final(&carver);
    return std.fmt.allocPrint(gpa, "image\t{s}\nevidence\t{s}\ncarver\t{s}\n", .{
        image_hash, hexSha256(evidence), std.fmt.bytesToHex(carver, .lower),
    });
}

/// `build/ref/functions.tsv`, carved from reference/Game.exe and
/// evidence/confirmed-starts.tsv. The cache is reused only while its
/// `functions.tsv.inputs` names the same image, evidence and carver by content;
/// a cache without that record, or with a different one, is carved again
/// (`force` carves regardless). A wrong image or invalid evidence fails before
/// anything is written, so the existing cache stays as it was.
pub fn ensureFunctions(oracle_root: []const u8, force: bool) !void {
    const exe = try util.join(oracle_root, "reference/Game.exe");
    if (!util.exists(exe)) {
        std.debug.print("reference image missing: {s} (provide Game.exe before running the oracle)\n", .{exe});
        return error.ReferenceImageMissing;
    }
    const expected = "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf";
    const image = try util.readFile(exe);
    const actual = hexSha256(image);
    if (!std.mem.eql(u8, actual[0..], expected)) {
        std.debug.print("reference image SHA-256 mismatch: {s} has {s}, expected {s}\n", .{ exe, actual, expected });
        return error.ReferenceImageMismatch;
    }
    const evidence = try util.readFile(try util.join(oracle_root, "evidence/confirmed-starts.tsv"));
    const key = try inputsKey(&actual, evidence);
    const out = try util.join(oracle_root, "build/ref/functions.tsv");
    const stamp = try std.mem.concat(gpa, u8, &.{ out, ".inputs" });
    if (!force and util.exists(out)) {
        if (try util.readFileOpt(stamp)) |have| if (std.mem.eql(u8, have, key)) return;
    }
    const confirmed = try confirmed_starts.read(gpa, evidence, image);
    const r = try Reference.open(exe);
    try r.carve(confirmed);
    util.makeDirs(util.dirname(out));
    const tmp = try std.mem.concat(gpa, u8, &.{ out, ".new" });
    try r.writeFunctions(tmp);
    // The stamp goes first: a cache whose stamp is newer than its table is
    // only ever carved again, never trusted.
    proc.remove(stamp);
    try proc.rename(tmp, out);
    const stamp_tmp = try std.mem.concat(gpa, u8, &.{ stamp, ".new" });
    try util.writeFile(stamp_tmp, key);
    try proc.rename(stamp_tmp, stamp);
    util.say(try std.fmt.allocPrint(gpa, "{d} functions -> {s}\n", .{ r.starts.len, out }));
}

fn isText(ch: u8) bool {
    return (32 <= ch and ch < 127) or ch == 9 or ch == 10 or ch == 13;
}

/// The literal at the start of buf, as the bytes it holds with its terminator: UTF-16 when
/// its first two units are printable characters (then every unit up to 0x0000), else ASCII
/// up to the first NUL; null when neither reads as text.
fn literalAt(buf: []const u8) ?[]const u8 {
    // UTF-16 first: its first unit's high byte is 0, so the ASCII reading would end after one
    // character and return L"DbgHelp.dll" as "D". A one-character ASCII string is followed by
    // its NUL and padding, so its third byte is no printable character.
    if (buf.len >= 6 and buf[1] == 0 and buf[3] == 0 and 32 <= buf[0] and buf[0] < 127 and 32 <= buf[2] and buf[2] < 127) {
        var j: usize = 0;
        while (j + 1 < buf.len) : (j += 2) {
            if (buf[j] == 0 and buf[j + 1] == 0) return buf[0 .. j + 2];
            if (buf[j + 1] != 0 or !isText(buf[j])) break;
        }
    }
    const k = std.mem.indexOfScalar(u8, buf, 0) orelse return null;
    if (k == 0) return null;
    for (buf[0..k]) |ch| if (!isText(ch)) return null;
    return buf[0 .. k + 1];
}

test "a UTF-16 literal is read whole, not as its first character" {
    const wide = "D\x00b\x00g\x00.\x00d\x00l\x00l\x00\x00\x00";
    try std.testing.expectEqualSlices(u8, wide, literalAt(wide ++ "\x00\x00").?);
    // a one-character ASCII string and its padding stay ASCII
    try std.testing.expectEqualSlices(u8, "D\x00", literalAt("D\x00\x00\x00Ab\x00\x00").?);
    try std.testing.expectEqualSlices(u8, "Storm\n\x00", literalAt("Storm\n\x00\x00\x00").?);
    try std.testing.expect(literalAt("\x00\x00\x00\x00") == null);
    try std.testing.expect(literalAt("\x8b\xff\x55\x00") == null);
}
