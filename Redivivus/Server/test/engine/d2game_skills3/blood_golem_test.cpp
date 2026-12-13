// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Necromancer's Blood Golem item events with a living owner: the life it steals from a draining
// monster and splits with the owner (ItemEventBloodGolemLifeSteal) and the share of a hit the owner
// takes for it (ItemEventBloodGolemShareDamage). Expected values come from the decompiled branches
// (addresses on each case), skills.txt and monstats.txt.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Skills/SkillNec.h"

#include <string.h>

using namespace d2game_skills;

namespace d2game_skills3_golem {

namespace StatsEx = D2Common::Stats::StatsEx;
namespace Nec = D2Game::SKILLS::SkillNec;

// skills.txt 1.14d row 85: BloodGolem.
constexpr int kBloodGolem = 85;

// A monstats row with Drain (normal) at 100 (bFull) or strictly between 0 and 100, -1 for none.
// 1.14d has no row of the second kind.
int DrainRow(bool bFull) {
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize;
    for (int i = 0; i < nRows; i++) {
        const D2MonStatsTxt * p = D2Common::DATATBLS::MonsterTbls::MonStatsGetLine(i);
        if (!p || !p->enabled || p->BaseId != i) {
            continue;
        }
        const int nDrain = p->aDrain[0];
        if (bFull ? nDrain == 100 : (nDrain > 0 && nDrain < 100)) {
            return i;
        }
    }
    return -1;
}

D2UnitStrc * SummonGolem(D2UnitStrc * pNec, int nLevel) {
    Aim(pNec, nullptr, X(pNec) + 2, Y(pNec) + 2);
    const CastReport r = Cast(pNec, kBloodGolem, nLevel);
    const int nGolem = SkillTxt(kBloodGolem)->summon;
    for (const auto & k : r.aMonsters) {
        if (k.first == nGolem) {
            return D2Game::UNIT::SUnit::FindUnitFromTable(Game(), UNIT_MONSTER, k.second);
        }
    }
    return nullptr;
}

}  // namespace d2game_skills3_golem

using namespace d2game_skills3_golem;

TEST_CASE("skills3: the Blood Golem's stolen life goes Param3 percent to its owner and the rest to itself") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tNec(2, "SkBGolemL");
    REQUIRE(tNec.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pNec = tNec.Unit();
    ::SGAMEDATA * pGame = Game();
    const std::vector<bool> aBefore = States(pNec);
    const int nLevel = 4;
    D2UnitStrc * pGolem = SummonGolem(pNec, nLevel);
    REQUIRE(pGolem != nullptr);
    REQUIRE(D2Game::Ai::AiGeneral::GetOwnerUnit(pGolem) == pNec);
    const int nPartial = DrainRow(true);
    REQUIRE(nPartial >= 0);
    D2UnitStrc * pTarget = SpawnNear(pNec, nPartial, 4, 0);
    REQUIRE(pTarget != nullptr);
    REQUIRE(StatsEx::StatsGetAlignment(pTarget) == 0);
    StatsEx::SetUnitStat(pTarget, UNITSTAT_maxhp, 1000 << 8, 0);
    StatsEx::SetUnitStat(pTarget, UNITSTAT_hitpoints, 1000 << 8, 0);
    const int nDrain = D2Common::DATATBLS::MonsterTbls::MonStatsGetLine(nPartial)->aDrain[0];

    // 0x005c6530: phys * Drain / 100 (capped at the target's life), times the skill's diminishing
    // Param1 percent; the owner gets Param3 percent of that (capped at its maximum), the golem the rest,
    // the owner whatever the golem cannot hold.
    const int32_t nOwnerMax = StatsEx::GetMaxLifeFromUnit(pNec);
    const int32_t nGolemMax = StatsEx::GetMaxLifeFromUnit(pGolem);
    StatsEx::SetUnitStat(pNec, UNITSTAT_hitpoints, 0x100, 0);
    StatsEx::SetUnitStat(pGolem, UNITSTAT_hitpoints, 0x100, 0);
    D2DamageStrc tDmg;
    memset(&tDmg, 0, sizeof(tDmg));
    tDmg.dwPhysDamage = 40 << 8;
    REQUIRE((int32_t)tDmg.dwPhysDamage < StatsEx::StatsGetCurrentStat(pTarget, UNITSTAT_hitpoints, 0));
    int32_t nLeech = (int32_t)tDmg.dwPhysDamage * nDrain / 100;
    const int32_t nPct = D2Common::Skills::GetParam01WithDiminishing(nLevel, kBloodGolem);
    REQUIRE(nPct > 0);
    nLeech = nLeech * nPct / 100;
    // GetSkilParam2 (0x004efc50, beside GetSkilParam1 at 0x004efc20 reading +0x14c) reads +0x150:
    // Param[2], the Param3 column.
    const int32_t nParam2 = SkillTxt(kBloodGolem)->Param[2];
    REQUIRE(nParam2 > 0);
    const int32_t nToOwner = nLeech * nParam2 / 100;
    REQUIRE(0x100 + nToOwner < nOwnerMax);
    REQUIRE(0x100 + (nLeech - nToOwner) < nGolemMax);
    CHECK(Nec::ItemEventBloodGolemLifeSteal(pGame, 0, pGolem, pTarget, &tDmg, (eD2Skills)kBloodGolem, nLevel) == 1);
    CHECK(StatsEx::StatsGetCurrentStat(pNec, UNITSTAT_hitpoints, 0) == 0x100 + nToOwner);
    CHECK(StatsEx::StatsGetCurrentStat(pGolem, UNITSTAT_hitpoints, 0) == 0x100 + nLeech - nToOwner);

    // A golem with almost full life passes what it cannot hold on to the owner.
    StatsEx::SetUnitStat(pNec, UNITSTAT_hitpoints, 0x100, 0);
    StatsEx::SetUnitStat(pGolem, UNITSTAT_hitpoints, nGolemMax - 1, 0);
    const int32_t nGolemTakes = 1;
    REQUIRE(nLeech - nToOwner > nGolemTakes);
    CHECK(Nec::ItemEventBloodGolemLifeSteal(pGame, 0, pGolem, pTarget, &tDmg, (eD2Skills)kBloodGolem, nLevel) == 1);
    CHECK(StatsEx::StatsGetCurrentStat(pGolem, UNITSTAT_hitpoints, 0) == nGolemMax);
    CHECK(StatsEx::StatsGetCurrentStat(pNec, UNITSTAT_hitpoints, 0) == 0x100 + nLeech - nGolemTakes);

    // A converted (non-hostile) target gives nothing, nor does a dead owner.
    StatsEx::SetUnitStat(pGolem, UNITSTAT_hitpoints, 0x100, 0);
    D2Game::UNIT::SUnit::SetAlignment(pTarget, 2, 1);
    CHECK(Nec::ItemEventBloodGolemLifeSteal(pGame, 0, pGolem, pTarget, &tDmg, (eD2Skills)kBloodGolem, nLevel) == 0);
    D2Game::UNIT::SUnit::SetAlignment(pTarget, 0, 1);
    CHECK(StatsEx::StatsGetCurrentStat(pGolem, UNITSTAT_hitpoints, 0) == 0x100);
    StatsEx::SetUnitStat(pNec, UNITSTAT_hitpoints, nOwnerMax, 0);
    Uncast(pNec, aBefore);
    tNec.Reset();
}

TEST_CASE("skills3: a hit on the Blood Golem costs its owner nothing in 1.14d, the skill's Param5 percent of it") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tNec(2, "SkBGolemS");
    REQUIRE(tNec.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pNec = tNec.Unit();
    ::SGAMEDATA * pGame = Game();
    const std::vector<bool> aBefore = States(pNec);
    D2UnitStrc * pGolem = SummonGolem(pNec, 3);
    REQUIRE(pGolem != nullptr);
    const D2MonStatsTxt * pMon = D2Common::DATATBLS::MonsterTbls::MonStatsGetLine(pGolem->nClassId);
    REQUIRE(pMon->aSkill[0] >= 0);
    // GetSkillParam4 (0x004e6c70) reads +0x158 of the row: Param[4], the Param5 column, which is 0 in
    // the 1.14d BloodGolem row: the owner pays nothing and the hit is unchanged, yet it reports 1.
    D2SkillsTxt * pRow = D2Common::ITEMS::Items::sgptDataTable->pTxtSkills + pMon->aSkill[0];
    REQUIRE(pRow->Param[4] == 0);
    {
        const int32_t nOwnerMax = StatsEx::GetMaxLifeFromUnit(pNec);
        StatsEx::SetUnitStat(pNec, UNITSTAT_hitpoints, nOwnerMax, 0);
        D2DamageStrc tDmg;
        memset(&tDmg, 0, sizeof(tDmg));
        tDmg.dwDmgTotal = 20 << 8;
        CHECK(Nec::ItemEventBloodGolemShareDamage(pGame, 0, pGolem, nullptr, &tDmg, (eD2Skills)kBloodGolem, 3) == 1);
        CHECK(StatsEx::StatsGetCurrentStat(pNec, UNITSTAT_hitpoints, 0) == nOwnerMax);
        CHECK((int32_t)tDmg.dwDmgTotal == 20 << 8);
    }
    // With a Param5 of 40 put in for the arithmetic, restored after.
    const int32_t nParam4 = 40;
    pRow->Param[4] = nParam4;
    // 0x005c6690: the owner loses total * Param4 / 100 (never under 1 life), the hit drops by as much.
    const int32_t nOwnerMax = StatsEx::GetMaxLifeFromUnit(pNec);
    StatsEx::SetUnitStat(pNec, UNITSTAT_hitpoints, nOwnerMax, 0);
    D2DamageStrc tDmg;
    memset(&tDmg, 0, sizeof(tDmg));
    tDmg.dwDmgTotal = 20 << 8;
    const int32_t nShare = (20 << 8) * nParam4 / 100;
    CHECK(Nec::ItemEventBloodGolemShareDamage(pGame, 0, pGolem, nullptr, &tDmg, (eD2Skills)kBloodGolem, 3) == 1);
    CHECK(StatsEx::StatsGetCurrentStat(pNec, UNITSTAT_hitpoints, 0) == nOwnerMax - nShare);
    CHECK((int32_t)tDmg.dwDmgTotal == (20 << 8) - nShare);
    // An owner at 1.5 life stops at 1.
    StatsEx::SetUnitStat(pNec, UNITSTAT_hitpoints, 0x180, 0);
    tDmg.dwDmgTotal = 20 << 8;
    REQUIRE(nShare > 0x80);
    CHECK(Nec::ItemEventBloodGolemShareDamage(pGame, 0, pGolem, nullptr, &tDmg, (eD2Skills)kBloodGolem, 3) == 1);
    CHECK(StatsEx::StatsGetCurrentStat(pNec, UNITSTAT_hitpoints, 0) == 0x100);
    // Under 1 life, or with no hit, nothing.
    StatsEx::SetUnitStat(pNec, UNITSTAT_hitpoints, 0x80, 0);
    tDmg.dwDmgTotal = 20 << 8;
    CHECK(Nec::ItemEventBloodGolemShareDamage(pGame, 0, pGolem, nullptr, &tDmg, (eD2Skills)kBloodGolem, 3) == 0);
    CHECK((int32_t)tDmg.dwDmgTotal == 20 << 8);
    StatsEx::SetUnitStat(pNec, UNITSTAT_hitpoints, nOwnerMax, 0);
    tDmg.dwDmgTotal = 0;
    CHECK(Nec::ItemEventBloodGolemShareDamage(pGame, 0, pGolem, nullptr, &tDmg, (eD2Skills)kBloodGolem, 3) == 0);
    // A player is not a golem.
    tDmg.dwDmgTotal = 20 << 8;
    CHECK(Nec::ItemEventBloodGolemShareDamage(pGame, 0, pNec, nullptr, &tDmg, (eD2Skills)kBloodGolem, 3) == 0);
    pRow->Param[4] = 0;
    Uncast(pNec, aBefore);
    tNec.Reset();
}
