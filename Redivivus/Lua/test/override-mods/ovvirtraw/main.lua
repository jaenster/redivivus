local shared = require("redivivus:shared")
return { patch = function(engine)
    local ffi = engine.unsafe.ffi
    -- as the raw tier's records declare a polymorphic class (test/generated/d2_lua_ffi_fixture.gen.h)
    ffi.cdef("struct Shape { void *__vptr; int nSides; };")
    engine.unsafe.TestShared.Shape.Grow.override(function(next, self, n)
        shared.log("raw self", type(self), self.nSides)
        self.nSides = self.nSides + 10
        return next(self, n)
    end)
end }
