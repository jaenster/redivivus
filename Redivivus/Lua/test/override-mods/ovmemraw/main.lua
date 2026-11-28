local shared = require("redivivus:shared")
return { patch = function(engine)
    local ffi = engine.unsafe.ffi
    ffi.cdef("struct Counter { int nTotal; };")
    engine.unsafe.TestShared.Counter.Bump.override(function(next, self, n)
        shared.log("raw self", type(self), self.nTotal)
        self.nTotal = self.nTotal + 100
        return next(self, n)
    end)
end }
