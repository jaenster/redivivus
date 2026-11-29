local shared = require("redivivus:shared")
return { patch = function(engine)
    engine.TestShared.Area.override(function(next, p)
        shared.log("area", type(p), p.x, p.y)
        if p.x == 1 then return next({ x = 1 }) end
        p.x = p.x + 7
        return next(p)
    end)
    engine.TestShared.Swap.override(function(next, p, k)
        local q = next(p, k)
        q.x = q.x + 100
        return q
    end)
end }
