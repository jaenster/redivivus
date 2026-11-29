local shared = require("redivivus:shared")
local kept
return { patch = function(engine)
    local C = engine.TestShared.Counter
    C.Bump.override(function(next, self, n)
        shared.log("bump", type(self), n)
        kept = self
        return next(self, n * 2) + 1000
    end)
    C.BumpFast.override(function(next, self, n) return next(self, n + 1) end)
    C.BumpStd.override(function(next, self, a, b) return next(self, b, a) * 10 end)
    C.Peek.override(function(next, self, k) return next(self, k) + 7 end)
    C.Twice.override(function(next, a) return next(a + 1) end)
    -- a typed override cannot hand next() another object than the one it was called on
    C.BumpFast.override(function(next, self, n)
        if n == 99 then return next(kept, n) end
        return next(self, n)
    end)
end }
