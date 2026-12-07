-- The raw tier over the tree's records: the layouts declared for this target, read and written
-- through an override's cdata (d2_lua_ffi_test.cpp). An access to a record this target does not
-- declare logs "x".
local shared = require("redivivus:shared")
local function try(f)
    local ok, v = pcall(f)
    if ok then return v end
    return "x"
end
return { patch = function(engine)
    local raw = engine.unsafe
    local ffi = raw.ffi
    local function size(t) return try(function() return ffi.sizeof("struct " .. t) or "x" end) end
    local function offset(t, f) return try(function() return ffi.offsetof("struct " .. t, f) or "x" end) end
    shared.log("ffi layout", size("D2UnitStrc"), offset("D2UnitStrc", "nUnitGUID"), size("D2SkillStrc"), offset("D2SkillStrc", "nPar1"),
        size("D2DynamicPathStrc"), offset("D2DynamicPathStrc", "tSavedTargetCoord"), size("D2RoomStrc"), offset("D2RoomStrc", "nIdleTicks"),
        size("D2StatListStrc"), offset("D2StatListStrc", "nFlags"))
    raw.TestShared.Records.override(function(next, s, p, r, l)
        shared.log("ffi records", tostring(ffi.typeof(s)), try(function() return s.nMode end), try(function() return p.tSavedTargetCoord.nX end),
            try(function() return r.nClientsMax end), try(function() return l.nOwnerGUID end))
        try(function() s.nPar1 = 77 end)
        try(function() p.tSavedTargetCoord.nY = 1234 end)
        try(function() r.nIdleTicks = 9 end)
        try(function() l.nFlags = 0x55 end)
        return next(s, p, r, l) + 100
    end)
    raw.TestServer.Pick.override(function(next, a, b, which)
        shared.log("ffi unit", tostring(ffi.typeof(a)), try(function() return a.nUnitGUID end), try(function() return a.nClassId end),
            try(function() return a.pSkillsList.pFirstSkill.nMode end))
        try(function() a.nClassId = a.nClassId + 1 end)
        try(function() a.pSkillsList.pFirstSkill.nPar2 = 4242 end)
        return next(a, b, which)
    end)
end }
