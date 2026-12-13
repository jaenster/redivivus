// Redivivus' own code, not recovered from any Blizzard binary.
//
// The class skill handlers' entry checks (SkillAma, SkillSor, SkillPal, SkillDruid): each start and do
// function reads its skills.txt row first and gives up with FALSE on a row out of range, on a row
// without the missile, state or summon it needs (Attack, row 0, has every column empty), on a
// caster without a target, or on skill level 0. A refused call makes nothing and leaves the caster's
// states as they were.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Game/Skills/SkillAma.h"
#include "Source/D2Game/Skills/SkillDruid.h"
#include "Source/D2Game/Skills/SkillPal.h"
#include "Source/D2Game/Skills/SkillSor.h"

using namespace d2game_skills;

namespace classsk4 {

typedef BOOL(__fastcall * SkillFn)(::SGAMEDATA * pGame, D2UnitStrc * pUnit, eD2Skills eSkill, int32_t nSkillLvl);

struct Handler {
    const char * szName;
    SkillFn pfn;
};

namespace Ama = D2Game::SKILLS::SkillAma;
namespace Sor = D2Game::SKILLS::SkillSor;
namespace Pal = D2Game::SKILLS::SkillPal;
namespace Dru = D2Game::SKILLS::SkillDruid;

#define CLASSSK4_H(ns, fn) {#fn, (SkillFn)ns::fn}

// Every handler whose first test is the skills.txt row (the `eSkill < nTxtSkillsCount ? row : null`
// lookup followed by `if (!row) return 0`, or SrvDoFuncInferno's `if (row) {..} return 0`).
const Handler kRowFirst[] = {
    CLASSSK4_H(Pal, SrvStFuncSacrifice), CLASSSK4_H(Pal, SrvDoFuncSacrifice), CLASSSK4_H(Pal, SrvDoFuncSmite),
    CLASSSK4_H(Pal, SrvDoFuncPrayer), CLASSSK4_H(Pal, SrvStFuncCharge), CLASSSK4_H(Pal, SrvDoFuncCharge),
    CLASSSK4_H(Pal, SrvStFuncVengeance), CLASSSK4_H(Pal, SrvDoFuncBlessedHammer), CLASSSK4_H(Pal, SrvDoFuncConversion),
    CLASSSK4_H(Pal, SrvDoFuncFistOfTheHeavens), CLASSSK4_H(Pal, SrvDoFuncRedemption),
    CLASSSK4_H(Sor, SrvStFuncInfernoChannel), CLASSSK4_H(Sor, SrvDoFuncChargedBolt), CLASSSK4_H(Sor, SrvDoFuncArmor),
    CLASSSK4_H(Sor, SrvDoFuncInferno), CLASSSK4_H(Sor, SrvDoFuncStatic), CLASSSK4_H(Sor, SrvDoFuncTelekenis),
    CLASSSK4_H(Sor, SrvDoFuncNovaFrostNova), CLASSSK4_H(Sor, SrvDoFuncBlazeEnergyShield), CLASSSK4_H(Sor, SrvDoFuncFireWall),
    CLASSSK4_H(Sor, SrvDoFuncEnchant), CLASSSK4_H(Sor, SrvDoFuncChainLighting), CLASSSK4_H(Sor, SrvDoFuncFireDirectionalMissile),
    CLASSSK4_H(Sor, SrvDoFuncMeteorBlizzard), CLASSSK4_H(Sor, SrvDoFuncThunderStorm), CLASSSK4_H(Sor, SrvDoFuncHydra),
    CLASSSK4_H(Sor, SrvStFuncThunderStorm),
    CLASSSK4_H(Dru, SrvDoFuncSummonRaven), CLASSSK4_H(Dru, SrvDoFuncSummonPoisonCreeper), CLASSSK4_H(Dru, SrvDoFuncWerewolf),
    CLASSSK4_H(Dru, SrvDoFuncFirestorm), CLASSSK4_H(Dru, SrvDoFuncTwister), CLASSSK4_H(Dru, SrvDoFuncSummonDireWolf),
    CLASSSK4_H(Dru, SrvStFuncFeralRageMaul), CLASSSK4_H(Dru, SrvDoFuncFeralRage), CLASSSK4_H(Dru, SrvStFuncRabies),
    CLASSSK4_H(Dru, SrvStFuncFireClaws), CLASSSK4_H(Dru, SrvDoFuncHunger), CLASSSK4_H(Dru, SrvDoFuncVolcano),
    CLASSSK4_H(Dru, SrvDoFuncArmageddon), CLASSSK4_H(Dru, SrvDoFuncHurricane), CLASSSK4_H(Dru, SrvDoFuncArmageddonTick),
    CLASSSK4_H(Dru, SrvDoFuncRabies),
    CLASSSK4_H(Ama, SrvStFuncJab), CLASSSK4_H(Ama, SrvStFuncImpale), CLASSSK4_H(Ama, SrvStFuncStrafe),
    CLASSSK4_H(Ama, SrvStFuncFend), CLASSSK4_H(Ama, SrvStFuncMultiStrike), CLASSSK4_H(Ama, SrvStFuncLightningStrike),
    CLASSSK4_H(Ama, SrvDoFuncJab), CLASSSK4_H(Ama, SrvDoFuncGuidedArrowLaunch), CLASSSK4_H(Ama, SrvDoFuncChargedStrike),
    CLASSSK4_H(Ama, SrvDoFuncStrafeContinue), CLASSSK4_H(Ama, SrvDoFuncMultiHitAttack), CLASSSK4_H(Ama, SrvDoFuncLightningStrike),
    CLASSSK4_H(Ama, SrvDoFuncSummonDecoy), CLASSSK4_H(Ama, SrvDoFuncSummonValkyrie),
};

// Handlers that, past the row, need a column Attack leaves empty: a srvmissile or srvmissilea
// (FireDirectionalMissile, Inferno, InfernoChannel, ChargedBolt, NovaFrostNova, FireWall,
// MeteorBlizzard, ChainLighting, Firestorm, Twister, Volcano, GuidedArrow, ChargedStrike,
// LightningStrike) or an aurastate (Armor, Werewolf). The summon handlers are left out: with no summon
// column GetSummonMonsterClassId asks the caster's monster region (GetMinionSpawnClassId), which a
// player does not have.
const Handler kNeedsColumn[] = {
    CLASSSK4_H(Sor, SrvDoFuncFireDirectionalMissile), CLASSSK4_H(Sor, SrvDoFuncInferno), CLASSSK4_H(Sor, SrvStFuncInfernoChannel),
    CLASSSK4_H(Sor, SrvDoFuncChargedBolt), CLASSSK4_H(Sor, SrvDoFuncNovaFrostNova), CLASSSK4_H(Sor, SrvDoFuncFireWall),
    CLASSSK4_H(Sor, SrvDoFuncMeteorBlizzard), CLASSSK4_H(Sor, SrvDoFuncChainLighting), CLASSSK4_H(Sor, SrvDoFuncArmor),
    
    CLASSSK4_H(Dru, SrvDoFuncWerewolf), CLASSSK4_H(Dru, SrvDoFuncFirestorm), CLASSSK4_H(Dru, SrvDoFuncTwister),
    CLASSSK4_H(Dru, SrvDoFuncVolcano), 
    
    CLASSSK4_H(Ama, SrvDoFuncGuidedArrowLaunch), CLASSSK4_H(Ama, SrvDoFuncChargedStrike), CLASSSK4_H(Ama, SrvDoFuncLightningStrike),
    
};

// Handlers that strike their target and give up without one (GetTargetEx null), with the skill's
// own row.
struct TargetCase {
    Handler h;
    int nSkill;
};
const TargetCase kNeedsTarget[] = {
    {CLASSSK4_H(Sor, SrvStFuncTargetInAuraRange), 1 /* any row: the target is read first */},
    {CLASSSK4_H(Pal, SrvStFuncVengeance), 111},
    {CLASSSK4_H(Pal, SrvStFuncSacrifice), 96},
    {CLASSSK4_H(Ama, SrvStFuncPowerStrike), 14},
    {CLASSSK4_H(Dru, SrvStFuncFeralRageMaul), 232},
    {CLASSSK4_H(Dru, SrvStFuncFireClaws), 239},
    {CLASSSK4_H(Dru, SrvDoFuncHunger), 242},
    {CLASSSK4_H(Dru, SrvStFuncRabies), 238},
};

#undef CLASSSK4_H

struct Probe {
    FieldPlayer tPlayer;
    std::vector<bool> aStates;
    UnitSet tUnits;
    Probe() : tPlayer(1, "Sk4Guard") {}
    bool Ok() const { return tPlayer.Ok(); }
    D2UnitStrc * Unit() const { return tPlayer.Unit(); }
    void Mark() {
        aStates = States(Unit());
        tUnits = d2game_units::AllUnits();
    }
    bool Unchanged() const { return States(Unit()) == aStates && d2game_units::AllUnits() == tUnits; }
};

void ClearDoFlag(D2UnitStrc * pUnit, bool bHad) {
    if (!bHad) {
        pUnit->eUnitFlags &= ~UNITFLAG_SKSRVDOFUNC;
    }
}

}  // namespace classsk4

using namespace classsk4;

TEST_CASE("classsk4: every class skill handler refuses a skills.txt row out of range") {
    SKILLS_TEST_REQUIRE_WORLD();
    Probe t;
    REQUIRE(t.Ok());
    Aim(t.Unit(), nullptr, X(t.Unit()) + 3, Y(t.Unit()));
    for (const Handler & h : kRowFirst) {
        CAPTURE(h.szName);
        for (int nRow : {-1, SkillCount(), SkillCount() + 100}) {
            const bool bHad = (t.Unit()->eUnitFlags & UNITFLAG_SKSRVDOFUNC) != 0;
            t.Mark();
            CHECK_FALSE(h.pfn(Game(), t.Unit(), (eD2Skills)nRow, 1));
            CHECK(t.Unchanged());
            ClearDoFlag(t.Unit(), bHad);
        }
    }
    t.tPlayer.Reset();
}

TEST_CASE("classsk4: handlers that need a missile, state or summon refuse the empty Attack row") {
    SKILLS_TEST_REQUIRE_WORLD();
    Probe t;
    REQUIRE(t.Ok());
    // skills.txt row 0 (Attack): srvmissile, srvmissilea, aurastate, summon and pettype all empty.
    REQUIRE(SkillTxt(0)->srvmissile[0] < 0);
    REQUIRE(SkillTxt(0)->summon < 0);
    Aim(t.Unit(), nullptr, X(t.Unit()) + 3, Y(t.Unit()));
    for (const Handler & h : kNeedsColumn) {
        CAPTURE(h.szName);
        const bool bHad = (t.Unit()->eUnitFlags & UNITFLAG_SKSRVDOFUNC) != 0;
        t.Mark();
        CHECK_FALSE(h.pfn(Game(), t.Unit(), SKILL_Attack, 1));
        CHECK(t.Unchanged());
        ClearDoFlag(t.Unit(), bHad);
    }
    t.tPlayer.Reset();
}

TEST_CASE("classsk4: the striking handlers refuse a caster without a target") {
    SKILLS_TEST_REQUIRE_WORLD();
    Probe t;
    REQUIRE(t.Ok());
    Aim(t.Unit(), nullptr, X(t.Unit()) + 3, Y(t.Unit()));
    for (const TargetCase & c : kNeedsTarget) {
        CAPTURE(c.h.szName);
        SkSrv::SetSkill(t.Unit(), (eD2Skills)c.nSkill, 5, 1);
        t.Mark();
        CHECK_FALSE(c.h.pfn(Game(), t.Unit(), (eD2Skills)c.nSkill, 5));
        CHECK(t.Unchanged());
    }
    t.tPlayer.Reset();
}

TEST_CASE("classsk4: Hurricane and the Armageddon tick refuse skill level 0") {
    SKILLS_TEST_REQUIRE_WORLD();
    Probe t;
    REQUIRE(t.Ok());
    // Both open with `!row || nSkillLvl <= 0 || aurastate out of range` (SkillDruid).
    for (int nSkill : {250 /* Hurricane */, 249 /* Armageddon */}) {
        CAPTURE(nSkill);
        t.Mark();
        CHECK_FALSE(Dru::SrvDoFuncHurricane(Game(), t.Unit(), (eD2Skills)nSkill, 0));
        CHECK_FALSE(Dru::SrvDoFuncArmageddonTick(Game(), t.Unit(), (eD2Skills)nSkill, 0));
        CHECK(t.Unchanged());
    }
    t.tPlayer.Reset();
}
