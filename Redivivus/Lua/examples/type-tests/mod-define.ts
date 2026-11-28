// The mod entry and the engine: defineMod takes only entry points, each parameter is typed, the
// engine of a side holds that side's functions, and overrides are typed by the function.
import { defineMod } from "redivivus:mod";
import { Side } from "redivivus:enums";

export const ok = defineMod({
    patch(engine) {
        if (engine.side === Side.Server) {
            engine.D2Common.Skills.SKILLS_CalculateManaCost.override((next, skill, level) => next(skill, level) + 1);
            engine.D2Game.GAME.Server.ServerGameLoop.override((next, game) => next(game));
            // @ts-expect-error a server state's engine has no client functions
            engine.D2Client;
            // @ts-expect-error an override returns what the function returns
            engine.D2Common.Skills.SKILLS_CalculateManaCost.override((next, skill, level) => "cheap");
            // @ts-expect-error next takes the function's own parameters
            engine.D2Common.Skills.SKILLS_CalculateManaCost.override((next, skill, level) => next("x", level));
            // @ts-expect-error a refused function has no override
            engine.Storm.Source.SSTR.SStrPrintf.override(() => 0);
        } else {
            // @ts-expect-error the client's engine has no server functions
            engine.D2Game;
        }
        // @ts-expect-error the raw tier may be absent
        engine.unsafe.ffi;
        const raw = engine.unsafe;
        if (raw) {
            // the raw tier's pointers are the declared records: their fields are typed
            raw.D2Common.Skills.AllocSkill.override((next, pUnit, eSkill) => {
                const p = next(pUnit, eSkill);
                if (p !== undefined) {
                    const n: number = p.nMode + p.nPar1;
                    p.nPar2 = n;
                    const level: number = p.pNext.nLevel;
                    void level;
                    // @ts-expect-error a member the record does not have
                    void p.nNoSuchMember;
                    // @ts-expect-error a number member holds a number
                    p.nMode = "x";
                }
                if (pUnit !== undefined) void pUnit.nUnitGUID;
                return p;
            });
        }
    },
    server(game) {
        void game.id;
    },
});

// @ts-expect-error a key that is no entry point
export const typo = defineMod({ pach(engine: unknown) {} });
