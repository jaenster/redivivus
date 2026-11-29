local shared = require("redivivus:shared")
return { patch = function(engine)
    engine.TestServer.Pick.override(function(next, a, b, which)
        -- a mod with no server entry: its handles still have the world's members
        shared.log("pick", type(a), a and a.valid, b and b.valid, which, a and type(a.getStat))
        return next(b, a, which)
    end)
end }
