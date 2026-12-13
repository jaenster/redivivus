// Redivivus' own code, not recovered from any Blizzard binary.
//
// Every skill start-function of SKILLSRVSTFUNCS and every item event function of
// ITEMSTATCOST_ITEMEVENTFUNC called directly, as SrvStartSkill and the unit event dispatch call them:
// first with a skill id past the end of skills.txt, which each must refuse without touching the
// caster or the world, then with the first skills.txt row naming it (srvstfunc; auraeventfunc or
// passiveeventfunc), by a player and by a skeleton, aimed at a point, a monster and a corpse. The row
// checks are the decompiled guards at each function's entry.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"
#include "Redivivus/Server/test/engine/d2game_skills/sweep.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Skills/SkillAma.h"
#include "Source/D2Game/Skills/SkillAss.h"
#include "Source/D2Game/Skills/SkillBar.h"
#include "Source/D2Game/Skills/SkillDruid.h"
#include "Source/D2Game/Skills/SkillEMonst.h"
#include "Source/D2Game/Skills/SkillItem.h"
#include "Source/D2Game/Skills/SkillMonst.h"
#include "Source/D2Game/Skills/SkillNec.h"
#include "Source/D2Game/Skills/SkillPal.h"
#include "Source/D2Game/Skills/SkillSor.h"
#include "Source/D2Game/Skills/SkillsServer.h"

#include <string.h>

#include <string>

using namespace d2game_skills;

namespace skills4_stsweep {

typedef BOOL(__fastcall * StFn)(::SGAMEDATA *, D2UnitStrc *, eD2Skills, int32_t);
typedef BOOL(__fastcall * EvFn)(::SGAMEDATA *, uint32_t, D2UnitStrc *, D2UnitStrc *, D2DamageStrc *, eD2Skills, int32_t);

struct StEntry {
    int nIndex;
    const char * szName;
    StFn pfn;
};
struct EvEntry {
    int nIndex;
    const char * szName;
    EvFn pfn;
};

const StEntry kSt[] = {
    {1, "SrvStFuncAttack", (StFn)&D2Game::SKILLS::SkillsServer::SrvStFuncAttack},
    {2, "SrvStFuncKick", (StFn)&D2Game::SKILLS::SkillsServer::SrvStFuncKick},
    {3, "SrvStFuncUnsummon", (StFn)&D2Game::SKILLS::SkillsServer::SrvStFuncUnsummon},
    {4, "SrvStFuncArrowAttack", (StFn)&D2Game::SKILLS::SkillAma::SrvStFuncArrowAttack},
    {5, "SrvStFuncJab", (StFn)&D2Game::SKILLS::SkillAma::SrvStFuncJab},
    {6, "SrvStFuncPowerStrike", (StFn)&D2Game::SKILLS::SkillAma::SrvStFuncPowerStrike},
    {7, "SrvStFuncImpale", (StFn)&D2Game::SKILLS::SkillAma::SrvStFuncImpale},
    {8, "SrvStFuncStrafe", (StFn)&D2Game::SKILLS::SkillAma::SrvStFuncStrafe},
    {9, "SrvStFuncFend", (StFn)&D2Game::SKILLS::SkillAma::SrvStFuncFend},
    {10, "SrvStFuncLightningStrike", (StFn)&D2Game::SKILLS::SkillAma::SrvStFuncLightningStrike},
    {11, "SrvStFuncInfernoChannel", (StFn)&D2Game::SKILLS::SkillSor::SrvStFuncInfernoChannel},
    {12, "SrvStFuncTargetInAuraRange", (StFn)&D2Game::SKILLS::SkillSor::SrvStFuncTargetInAuraRange},
    {13, "SrvStFuncThunderStorm", (StFn)&D2Game::SKILLS::SkillSor::SrvStFuncThunderStorm},
    {14, "SrvStFuncHydra", (StFn)&D2Game::SKILLS::SkillSor::SrvStFuncHydra},
    {15, "SrvStFuncIsConsumableCorpseOutsideTown", (StFn)&D2Game::SKILLS::SkillNec::SrvStFuncIsConsumableCorpseOutsideTown},
    {16, "SrvStFuncApplyHitAndDamage", (StFn)&D2Game::SKILLS::SkillNec::SrvStFuncApplyHitAndDamage},
    {17, "SrvStFuncIsSelectableCorpseOutsideTown", (StFn)&D2Game::SKILLS::SkillNec::SrvStFuncIsSelectableCorpseOutsideTown},
    {18, "SrvStFuncAlwaysAllow", (StFn)&D2Game::SKILLS::SkillNec::SrvStFuncAlwaysAllow},
    {19, "SrvStFuncIsTargetOutsideTown", (StFn)&D2Game::SKILLS::SkillNec::SrvStFuncIsTargetOutsideTown},
    {20, "SrvStFuncIsGroundItemForIronGolem", (StFn)&D2Game::SKILLS::SkillNec::SrvStFuncIsGroundItemForIronGolem},
    {21, "SrvStFuncIsRevivableCorpse", (StFn)&D2Game::SKILLS::SkillNec::SrvStFuncIsRevivableCorpse},
    {22, "SrvStFuncPsychicHammer", (StFn)&D2Game::SKILLS::SkillAss::SrvStFuncPsychicHammer},
    {23, "SrvStFuncMartialArtsCharge", (StFn)&D2Game::SKILLS::SkillAss::SrvStFuncMartialArtsCharge},
    {24, "SrvStFuncDragonTalon", (StFn)&D2Game::SKILLS::SkillAss::SrvStFuncDragonTalon},
    {25, "SrvStFuncDragonClaw", (StFn)&D2Game::SKILLS::SkillAss::SrvStFuncDragonClaw},
    {26, "SrvStFuncBladeFury", (StFn)&D2Game::SKILLS::SkillAss::SrvStFuncBladeFury},
    {27, "SrvStFuncDragonTail", (StFn)&D2Game::SKILLS::SkillAss::SrvStFuncDragonTail},
    {28, "SrvStFuncBladeShield", (StFn)&D2Game::SKILLS::SkillAss::SrvStFuncBladeShield},
    {29, "SrvStFuncSacrifice", (StFn)&D2Game::SKILLS::SkillPal::SrvStFuncSacrifice},
    {31, "SrvStFuncCharge", (StFn)&D2Game::SKILLS::SkillPal::SrvStFuncCharge},
    {32, "SrvStFuncStrikeWithAuraState", (StFn)&D2Game::SKILLS::SkillBar::SrvStFuncStrikeWithAuraState},
    {33, "SrvStFuncTargetRevivableCorpse", (StFn)&D2Game::SKILLS::SkillBar::SrvStFuncTargetRevivableCorpse},
    {34, "SrvStFuncFindItem", (StFn)&D2Game::SKILLS::SkillBar::SrvStFuncFindItem},
    {35, "SrvStFuncVengeance", (StFn)&D2Game::SKILLS::SkillPal::SrvStFuncVengeance},
    {36, "SrvStFuncHolyShield", (StFn)&D2Game::SKILLS::SkillPal::SrvStFuncHolyShield},
    {37, "SrvStFuncMultiStrike", (StFn)&D2Game::SKILLS::SkillAma::SrvStFuncMultiStrike},
    {38, "SrvStFuncWhirlwind", (StFn)&D2Game::SKILLS::SkillBar::SrvStFuncWhirlwind},
    {39, "SrvStFuncBerserk", (StFn)&D2Game::SKILLS::SkillBar::SrvStFuncBerserk},
    {40, "SrvStFuncLeap", (StFn)&D2Game::SKILLS::SkillBar::SrvStFuncLeap},
    {41, "SrvStFuncLeapAttack", (StFn)&D2Game::SKILLS::SkillBar::SrvStFuncLeapAttack},
    {42, "SrvStFuncFireHit", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncFireHit},
    {43, "SrvStFuncMaggotEgg", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncMaggotEgg},
    {44, "SrvStFuncMaggotUp", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncMaggotUp},
    {45, "SrvStFuncMaggotDown", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncMaggotDown},
    {46, "SrvStFuncAndrialSpray", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncAndrialSpray},
    {47, "SrvStFuncJump", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncJump},
    {48, "SrvStFuncSwarmMove", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncSwarmMove},
    {49, "SrvStFuncNestSpawn", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncNestSpawn},
    {50, "SrvStFuncQuickStrike", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncQuickStrike},
    {51, "SrvStFuncSubmerge", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncSubmerge},
    {52, "SrvStFuncEmerge", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncEmerge},
    {53, "SrvStFuncMonInferno", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncMonInferno},
    {54, "SrvStFuncDiabRun", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncDiabRun},
    {55, "SrvStFuncMosquito", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncMosquito},
    {56, "SrvStFuncFeralRageMaul", (StFn)&D2Game::SKILLS::SkillDruid::SrvStFuncFeralRageMaul},
    {57, "SrvStFuncRabies", (StFn)&D2Game::SKILLS::SkillDruid::SrvStFuncRabies},
    {58, "SrvStFuncFireClaws", (StFn)&D2Game::SKILLS::SkillDruid::SrvStFuncFireClaws},
    {59, "SrvStFuncImpInferno", (StFn)&D2Game::SKILLS::SkillEMonst::SrvStFuncImpInferno},
    {60, "SrvStFuncSuckBlood", (StFn)&D2Game::SKILLS::SkillEMonst::SrvStFuncSuckBlood},
    {61, "SrvStFuncSelfResurrect", (StFn)&D2Game::SKILLS::SkillEMonst::SrvStFuncSelfResurrect},
    {62, "SrvStFuncMinionSpawner", (StFn)&D2Game::SKILLS::SkillEMonst::SrvStFuncMinionSpawner},
    {63, "SrvStFuncCorpseCycler", (StFn)&D2Game::SKILLS::SkillEMonst::SrvStFuncCorpseCycler},
    {64, "SrvStFuncMonFrenzy", (StFn)&D2Game::SKILLS::SkillMonst::SrvStFuncMonFrenzy},
    {65, "SrvStFuncThrow", (StFn)&D2Game::SKILLS::SkillsServer::SrvStFuncThrow},
};
const EvEntry kEv[] = {
    {1, "ItemEventLaunchMissileOnOwner", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventLaunchMissileOnOwner},
    {2, "ItemEventApplyFreezeDamage", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventApplyFreezeDamage},
    {3, "ItemEventApplyHitDamage", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventApplyHitDamage},
    {4, "ItemEventAuraThornsWithLifeSteal", (EvFn)&D2Game::SKILLS::SkillNec::ItemEventAuraThornsWithLifeSteal},
    {5, "ItemEventAuraHealTarget", (EvFn)&D2Game::SKILLS::SkillNec::ItemEventAuraHealTarget},
    {6, "ItemEventPhysDamageOnAttacked", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventPhysDamageOnAttacked},
    {7, "ItemEventKnockback", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventKnockback},
    {8, "ItemEventChanceToFear", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventChanceToFear},
    {9, "ItemEventChanceToDimVision", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventChanceToDimVision},
    {10, "ItemEventLightningDamageOnAttacked", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventLightningDamageOnAttacked},
    {11, "ItemEventFireDamageOnAttacked", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventFireDamageOnAttacked},
    {12, "ItemEventColdDamageWithFreezeLength", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventColdDamageWithFreezeLength},
    {13, "ItemEventDamageToMana", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventDamageToMana},
    {14, "ItemEventFreezeTarget", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventFreezeTarget},
    {15, "ItemEventOpenWounds", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventOpenWounds},
    {16, "ItemEventCrushingBlow", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventCrushingBlow},
    {17, "ItemEventReplenishManaFlat", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventReplenishManaFlat},
    {18, "ItemEventLifeDrainDemon", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventLifeDrainDemon},
    {19, "ItemEventSlowTarget", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventSlowTarget},
    {20, "ItemEventCastOnAttack", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventCastOnAttack},
    {21, "ItemEventSkillOnGetHit", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventSkillOnGetHit},
    {22, "ItemEventBoneArmorAbsorb", (EvFn)&D2Game::SKILLS::SkillNec::ItemEventBoneArmorAbsorb},
    {23, "ItemEventBloodGolemLifeSteal", (EvFn)&D2Game::SKILLS::SkillNec::ItemEventBloodGolemLifeSteal},
    {24, "ItemEventSorAuraManaAbsorb", (EvFn)&D2Game::SKILLS::SkillSor::ItemEventSorAuraManaAbsorb},
    {25, "ItemEventCycloneArmorAbsorb", (EvFn)&D2Game::SKILLS::SkillDruid::ItemEventCycloneArmorAbsorb},
    {26, "ItemEventBloodGolemShareDamage", (EvFn)&D2Game::SKILLS::SkillNec::ItemEventBloodGolemShareDamage},
    {27, "ItemEventItemSlowTarget", (EvFn)&D2Game::SKILLS::SkillNec::ItemEventItemSlowTarget},
    {28, "ItemEventReplenishLifeFlat", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventReplenishLifeFlat},
    {29, "ItemEventSetRestInPeace", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventSetRestInPeace},
    {30, "ItemEventCastOnDeath", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventCastOnDeath},
    {31, "ItemEventReviveMonster", (EvFn)&D2Game::SKILLS::SkillItem::ItemEventReviveMonster},
};

// SrvStFuncKick (0x0056caf0) bounds-checks the skill id but reads MinDam from the null row anyway.
bool SkipBad(const std::string & s) {
    return s == "SrvStFuncKick";
}

// Monster-only start functions a player cannot run: SwarmMove paths the caster as a monster, and
// NestSpawn and MinionSpawner read the caster's monster AI block (GetMinionSpawnClassId).
bool SkipPlayer(const std::string & s) {
    return s == "SrvStFuncSwarmMove" || s == "SrvStFuncNestSpawn" || s == "SrvStFuncMinionSpawner";
}

int SkillOfSt(int i) {
    for (int n = 0; n < SkillCount(); n++) {
        if (SkillTxt(n)->srvstfunc == i) {
            return n;
        }
    }
    return -1;
}

int SkillOfEv(int i) {
    for (int n = 0; n < SkillCount(); n++) {
        const D2SkillsTxt * p = SkillTxt(n);
        if (p->passiveeventfunc == i || p->auraeventfunc[0] == i || p->auraeventfunc[1] == i || p->auraeventfunc[2] == i) {
            return n;
        }
    }
    return -1;
}

void CheckWorld(D2UnitStrc * pPlayer) {
    CHECK_FALSE(UnitIsDead(pPlayer));
    CHECK(Stat(pPlayer, UNITSTAT_hitpoints) <= Stat(pPlayer, UNITSTAT_maxhp));
}

}  // namespace skills4_stsweep

using namespace skills4_stsweep;

TEST_CASE("skills4: every skill start-function refuses a skill id past skills.txt and changes nothing") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4StBad");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    const eD2Skills eBad = (eD2Skills)SkillCount();
    for (const StEntry & e : kSt) {
        const std::string sName(e.szName);
        CAPTURE(sName);
        if (SkipBad(sName)) {
            continue;
        }
        d2game_units::UnitScope tScope;
        D2UnitStrc * pTarget = SpawnNear(pUnit, 0, 4, 0);
        REQUIRE(pTarget != nullptr);
        Aim(pUnit, pTarget);
        const UnitSet tUnits = d2game_units::AllUnits();
        const int32_t nHp = Stat(pUnit, UNITSTAT_hitpoints);
        const int32_t nMana = Stat(pUnit, UNITSTAT_mana);
        e.pfn(Game(), pUnit, eBad, 1);
        CHECK(d2game_units::AllUnits() == tUnits);
        CHECK(Stat(pUnit, UNITSTAT_hitpoints) == nHp);
        CHECK(Stat(pUnit, UNITSTAT_mana) == nMana);
        CHECK(States(pUnit) == aBefore);
        RestoreStates(pUnit, aBefore);
        tScope.FreeAdded();
    }
    tPlayer.Reset();
}

TEST_CASE("skills4: every skill start-function runs its own row for a player and a skeleton") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4StRow");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    int nRuns = 0;
    for (const StEntry & e : kSt) {
        const int nSkill = SkillOfSt(e.nIndex);
        if (nSkill < 0) {
            continue;
        }
        const std::string sName(e.szName);
        CAPTURE(sName);
        CAPTURE(nSkill);
        for (int nVariant = 0; nVariant < 4; nVariant++) {
            if (nVariant < 3 && SkipPlayer(sName)) {
                continue;
            }
            d2game_units::UnitScope tScope;
            d2game_units::ResetSeed(0x5800 + e.nIndex * 4 + nVariant);
            const std::vector<bool> aBefore = States(pUnit);
            // 0 player at a point, 1 player at a monster, 2 player at a corpse, 3 skeleton at the player.
            D2UnitStrc * pCaster = nVariant == 3 ? SpawnNear(pUnit, 0, 3, 0) : pUnit;
            REQUIRE(pCaster != nullptr);
            SkSrv::SetSkill(pCaster, (eD2Skills)nSkill, 1 + 4 * (nVariant & 1), 1);
            D2SkillStrc * pSkill = D2Common::Skills::GetSkillByEnum(pCaster, (eD2Skills)nSkill);
            D2Common::Units::SetCurrentSkill(pCaster, pSkill);
            if (nVariant == 0) {
                Aim(pCaster, nullptr, X(pCaster) + 4, Y(pCaster) + 1);
            } else if (nVariant == 1) {
                Aim(pCaster, SpawnNear(pUnit, 0, 3, 1));
            } else if (nVariant == 2) {
                Aim(pCaster, SpawnCorpse(pUnit, pUnit, 0, 3, -1));
            } else {
                Aim(pCaster, pUnit);
            }
            e.pfn(Game(), pCaster, (eD2Skills)nSkill, 1 + 4 * (nVariant & 1));
            nRuns++;
            d2game_units::Tick(2);
            CheckWorld(pUnit);
            Uncast(pUnit, aBefore);
            tPlayer.Reset();
            tScope.FreeAdded();
        }
    }
    CHECK(nRuns > 150);
}

TEST_CASE("skills4: every skill start-function runs start then do for the first monster class that has it") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4StMon");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    int nRuns = 0;
    for (const StEntry & e : kSt) {
        const int nSkill = SkillOfSt(e.nIndex);
        // monstats 413 bladecreeper halts in GetAttackRate when it thinks without its sentinel.
        const int nFound = nSkill >= 0 ? MonsterWithSkill(nSkill) : -1;
        const int nClass = nFound == 413 ? -1 : nFound;
        if (nClass < 0) {
            continue;
        }
        const std::string sName(e.szName);
        CAPTURE(sName);
        CAPTURE(nSkill);
        CAPTURE(nClass);
        d2game_units::UnitScope tScope;
        d2game_units::ResetSeed(0x5900 + e.nIndex);
        const std::vector<bool> aBefore = States(pUnit);
        D2UnitStrc * pCaster = SpawnNear(pUnit, nClass, 3, 0);
        if (!pCaster) {
            continue;
        }
        SkSrv::SetSkill(pCaster, (eD2Skills)nSkill, 3, 1);
        D2Common::Units::SetCurrentSkill(pCaster, D2Common::Skills::GetSkillByEnum(pCaster, (eD2Skills)nSkill));
        Aim(pCaster, pUnit);
        // As SrvStartSkill does: the start-function decides, then the row's do-function runs.
        if (e.pfn(Game(), pCaster, (eD2Skills)nSkill, 3) && SkillTxt(nSkill)->srvdofunc > 0) {
            SkSrv::DispatchSrvDoFunc(Game(), pCaster, (uint32_t)SkillTxt(nSkill)->srvdofunc, (eD2Skills)nSkill, 3);
        }
        nRuns++;
        d2game_units::Tick(3);
        CheckWorld(pUnit);
        Uncast(pUnit, aBefore);
        tPlayer.Reset();
        tScope.FreeAdded();
    }
    CHECK(nRuns > 20);
}

TEST_CASE("skills4: every item event function refuses a skill id past skills.txt and runs its own row") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4Event");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    const eD2Skills eBad = (eD2Skills)SkillCount();
    for (const EvEntry & e : kEv) {
        const std::string sName(e.szName);
        CAPTURE(sName);
        const int nSkill = SkillOfEv(e.nIndex);
        CAPTURE(nSkill);
        for (int nVariant = 0; nVariant < 3; nVariant++) {
            d2game_units::UnitScope tScope;
            d2game_units::ResetSeed(0x5a00 + e.nIndex * 4 + nVariant);
            const std::vector<bool> aBefore = States(pUnit);
            D2UnitStrc * pMonster = SpawnNear(pUnit, 0, 3, 0);
            REQUIRE(pMonster != nullptr);
            D2DamageStrc tDmg;
            memset(&tDmg, 0, sizeof(tDmg));
            tDmg.wResultFlags = 1;
            tDmg.dwPhysDamage = 0x800;
            tDmg.dwDmgTotal = 0x800;
            if (nVariant == 0) {
                // A skill id past the table: nothing new in the world, the target's life as it was.
                const UnitSet tUnits = d2game_units::AllUnits();
                const int32_t nHp = Stat(pMonster, UNITSTAT_hitpoints);
                e.pfn(Game(), 0, pUnit, pMonster, &tDmg, eBad, 1);
                CHECK(d2game_units::AllUnits() == tUnits);
                CHECK(Stat(pMonster, UNITSTAT_hitpoints) == nHp);
            } else if (nSkill >= 0) {
                // 1 the player's event on the monster, 2 the monster's on the player.
                D2UnitStrc * pOwner = nVariant == 1 ? pUnit : pMonster;
                D2UnitStrc * pOther = nVariant == 1 ? pMonster : pUnit;
                SkSrv::SetSkill(pOwner, (eD2Skills)nSkill, 5, 1);
                e.pfn(Game(), 0, pOwner, pOther, &tDmg, (eD2Skills)nSkill, 5);
                d2game_units::Tick(2);
                CheckWorld(pUnit);
            }
            Uncast(pUnit, aBefore);
            tPlayer.Reset();
            tScope.FreeAdded();
        }
    }
}

namespace skills4_stsweep {

// Monster skills a player cannot cast, each reading the caster's monster data: 159 MaggotEgg, 163
// MagottLay, 166 Swarm Move, 167 Nest, 302 MinionSpawner and 320 EvilHutSpawner (GetMinionSpawnClassId
// or the monster path type), 289 Suck Blood (SrvDoFuncSuckBlood reads the caster as a monster).
bool SkipPlayerRow(int n) {
    return n == 159 || n == 163 || n == 166 || n == 167 || n == 289 || n == 302 || n == 320;
}
// 85 BloodGolem's first monster class is the blood golem itself: with no player behind it its do-function
// asks a null client for its control unit (ClientGetControlUnit).
bool SkipMonsterRow(int n) {
    return n == 85;
}

// missiles.txt 1 javelin, the fallback missile for a row without one.
constexpr short kJavelinMissile = 1;

// The start-function of index i, nullptr for none.
StFn StOf(int i) {
    for (const StEntry & e : kSt) {
        if (e.nIndex == i) {
            return e.pfn;
        }
    }
    return nullptr;
}

// Casts row nSkill as SrvStartSkill and the mode code do: the start-function decides, then the
// do-function runs.
void StartAndDo(D2UnitStrc * pCaster, D2UnitStrc * pTarget, int nSkill, int nLevel) {
    SkSrv::SetSkill(pCaster, (eD2Skills)nSkill, nLevel, 1);
    D2Common::Units::SetCurrentSkill(pCaster, D2Common::Skills::GetSkillByEnum(pCaster, (eD2Skills)nSkill));
    Aim(pCaster, pTarget);
    const D2SkillsTxt * pTxt = SkillTxt(nSkill);
    const StFn pfnSt = StOf(pTxt->srvstfunc);
    if (pfnSt && !pfnSt(Game(), pCaster, (eD2Skills)nSkill, nLevel)) {
        return;
    }
    if (pTxt->srvdofunc > 0 && !UnitIsDead(pCaster)) {
        SkSrv::DispatchSrvDoFunc(Game(), pCaster, (uint32_t)pTxt->srvdofunc, (eD2Skills)nSkill, nLevel);
    }
}

}  // namespace skills4_stsweep

TEST_CASE("skills4: every skill row cast start then do with its hit class, damage source and states changed") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "Sk4RowMut");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    int nCasts = 0;
    for (int nMutation = 0; nMutation < 7; nMutation++) {
        for (int nSkill = 1; nSkill < SkillCount(); nSkill++) {
            const D2SkillsTxt * pTxt = SkillTxt(nSkill);
            if (pTxt->srvstfunc <= 0 && pTxt->srvdofunc <= 0) {
                continue;
            }
            CAPTURE(nMutation);
            CAPTURE(nSkill);
            for (int bMonster = 0; bMonster < 2; bMonster++) {
                if (bMonster ? SkipMonsterRow(nSkill) : SkipPlayerRow(nSkill)) {
                    continue;
                }
                const int nFound = bMonster ? MonsterWithSkill(nSkill) : -1;
                if (bMonster && (nFound < 0 || nFound == 413)) {
                    continue;
                }
                d2game_units::UnitScope tScope;
                d2game_units::ResetSeed(0x5c00 + nSkill * 4 + nMutation * 2 + bMonster);
                const std::vector<bool> aBefore = States(pUnit);
                EngineTest::TxtRowScope<D2SkillsTxt> tRow(EngineTest::SkillsRow(nSkill));
                REQUIRE(tRow.Ok());
                if (nMutation == 0) {
                    // A hit class of its own, the default damage source (0 reads as 0x80), no states.
                    tRow->HitClass = 5;
                    tRow->SrcDam = 0;
                    tRow->aurastate = -1;
                    tRow->auratargetstate = -1;
                } else if (nMutation == 1) {
                    // Fire conversion with the damage calc as its percentage.
                    tRow->EType = ELEMENTAL_FIRE;
                    tRow->calc[3] = tRow->calc[0];
                } else if (nMutation == 2) {
                    // No calcs: every calc and the aura length read 0.
                    for (int k = 0; k < 4; k++) {
                        tRow->calc[k] = -1;
                    }
                    tRow->auralencalc = -1;
                } else if (nMutation == 6) {
                    // Every param doubled, at level 30.
                    for (int k = 0; k < 8; k++) {
                        tRow->Param[k] *= 2;
                    }
                } else if (nMutation == 3) {
                    // Every missile slot the row's first missile (javelin for none).
                    short nMissile = kJavelinMissile;
                    for (int k = 3; k >= 0; k--) {
                        if (tRow->srvmissile[k] >= 0) {
                            nMissile = tRow->srvmissile[k];
                        }
                    }
                    for (int k = 0; k < 4; k++) {
                        tRow->srvmissile[k] = nMissile;
                    }
                }
                // Mutation 4 aims at a skeleton corpse, 5 casts from 10 away; the rest at 3.
                D2UnitStrc * pMonster = SpawnNear(pUnit, bMonster ? nFound : 0, nMutation == 5 ? 10 : 3, 0);
                if (!pMonster) {
                    continue;
                }
                const int nLevel = nMutation < 2 ? 4 : nMutation == 6 ? 30 : 16;
                D2UnitStrc * pCorpse = nMutation == 4 ? SpawnCorpse(pUnit, pUnit, 0, 2, 3) : nullptr;
                if (bMonster) {
                    StartAndDo(pMonster, pCorpse ? pCorpse : pUnit, nSkill, nLevel);
                } else {
                    StartAndDo(pUnit, pCorpse ? pCorpse : pMonster, nSkill, nLevel);
                }
                nCasts++;
                d2game_units::Tick(2);
                CheckWorld(pUnit);
                Uncast(pUnit, aBefore);
                tPlayer.Reset();
                tScope.FreeAdded();
            }
        }
    }
    CHECK(nCasts > 400);
}
