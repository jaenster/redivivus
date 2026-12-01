// Raw inspect: the raw tier reading engine memory. It overrides the server's mana deduction
// (D2Game's CalculateManaUse) through engine.unsafe, where the unit arrives as a typed pointer to
// the engine's D2UnitStrc (its layout declared for this target, verified against the compiler),
// and follows it: the unit's class and id, its position through its path, and the hard points of
// every skill it has, walking its skill list. It changes nothing; next() runs the stock deduction
// with the same pointers.
//
// The raw tier exists only for a mod the player lists in mods/unsafe-mods.json:
//   { "mods": ["raw-inspect"] }
// Without that, engine.unsafe is undefined and the mod does nothing.
import { defineMod } from "redivivus:mod";
import { Side } from "redivivus:enums";
import { log } from "redivivus:shared";

/** How many casts are logged. */
const LOG_CASTS = 8;

export default defineMod({
    patch(engine) {
        if (engine.side !== Side.Server) return;
        const raw = engine.unsafe;
        if (raw === undefined) {
            log("raw-inspect: no raw tier (list the mod in mods/unsafe-mods.json)");
            return;
        }
        let logged = 0;
        raw.D2Game.SKILLS.SkillsServer.CalculateManaUse.override((next, game, unit, skill, level) => {
            if (unit !== undefined && logged < LOG_CASTS) {
                logged++;
                const path = unit.eUnitType === 0 || unit.eUnitType === 1 ? unit.pPath.pDynamicPath : undefined;
                const where = path !== undefined ? `at ${path.Coords.tSubtile.nPosX},${path.Coords.tSubtile.nPosY}` : "";
                const levels: number[] = [];
                let s = unit.pSkillsList !== undefined ? unit.pSkillsList.pFirstSkill : undefined;
                while (s !== undefined && levels.length < 64) {
                    levels.push(s.nLevel);
                    s = s.pNext;
                }
                log(`raw-inspect: unit type ${unit.eUnitType} class ${unit.nClassId} id ${unit.nUnitGUID} act ${unit.nAct} ${where}, `
                    + `casting skill ${skill} level ${level}; its ${levels.length} skills' hard points: ${levels.join(" ")}`);
            }
            return next(game, unit, skill, level);
        });
        log("raw-inspect: CalculateManaUse overridden in the raw tier");
    },
});
