local shared = require("redivivus:shared")
return { patch = function(engine)
    local S = engine.TestShared.Shape
    -- a virtual member: its own body is overridden, which the vtable's slot and a qualified call reach
    S.Measure.override(function(next, self, k)
        shared.log("measure", type(self), k)
        return next(self, k) + 1000
    end)
    S.Grow.override(function(next, self, n) return next(self, n * 10) end)
    -- a member of a polymorphic class that is not virtual
    S.Sides.override(function(next, self) return next(self) + 100 end)
    -- a derived class's override of the virtual member is a function of its own
    engine.TestShared.Square.Measure.override(function(next, self, k) return next(self, k) * 2 end)
    -- constructors and destructors are listed, not overridable
    for _, name in ipairs({ "Constructor", "Destructor" }) do
        local ok, err = pcall(S[name].override, function(next, self) return next(self) end)
        shared.log("special", name, ok, S[name].refused ~= nil, err ~= nil)
    end
end }
