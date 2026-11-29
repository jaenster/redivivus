-- A typed mod overriding a function of the tree's records while another mod's raw tier has the
-- layouts declared in the same state: what it is handed is opaque, and nothing it can reach is
-- cdata or ffi (d2_lua_ffi_test.cpp).
local shared = require("redivivus:shared")
return { patch = function(engine)
    engine.TestShared.Records.override(function(next, s, p, r, l)
        local readable = pcall(function() return s.nMode end)
        local indexable = pcall(function() return s[0] end)
        local loaded = package and package.loaded and package.loaded.ffi
        local req = pcall(require, "ffi") and "required" or nil
        shared.log("typed records", type(s), readable, indexable, ffi, loaded, req, engine.unsafe)
        local n = next(s, p, r, l)
        shared.log("typed next", type(n))
        return n
    end)
end }
