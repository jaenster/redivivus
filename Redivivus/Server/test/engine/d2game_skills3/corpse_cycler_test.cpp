// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Druid's vines: the monster a summon skill makes eats a corpse (SkillEMonst SrvStFuncCorpseCycler)
// and its recycler missile (MissilesMode SrvDoFuncRecyclerDelay, SrvDoFuncVineRecyclerDelay) gives the
// owner calc1 percent of its maximum life or mana when the missile has Param1 frames left. Expected
// values come from the decompiled branches (addresses on each case) and skills.txt and missiles.txt.
#include "Redivivus/Server/test/engine/d2game_skills/sweep.h"

#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/Units/Missile.h"
#include "Source/D2Game/Skills/SkillEMonst.h"

using namespace d2game_skills;

namespace d2game_skills3_cycler {

namespace StatsEx = D2Common::Stats::StatsEx;

// The class skill whose summon column is nMonster, -1 for none.
int SummonSkillOf(int nMonster) {
    for (int s = 0; s < SkillCount(); s++) {
        if (SkillTxt(s)->summon == nMonster && SkillTxt(s)->charclass >= 0) {
            return s;
        }
    }
    return -1;
}

struct CyclerCase {
    int nCyclerSkill;
    eD2UnitStat eStat;
    eD2UnitStat eMaxStat;
};

void RunCycler(const CyclerCase & c, const char * szName) {
    FieldPlayer tDruid(5, szName);
    REQUIRE(tDruid.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pDruid = tDruid.Unit();
    ::SGAMEDATA * pGame = Game();
    const std::vector<bool> aBefore = States(pDruid);
    const int nVine = MonsterWithSkill(c.nCyclerSkill);
    REQUIRE(nVine >= 0);
    const int nSummon = SummonSkillOf(nVine);
    REQUIRE(nSummon >= 0);
    Aim(pDruid, nullptr, X(pDruid) + 2, Y(pDruid) + 2);
    const CastReport r = Cast(pDruid, nSummon, 3);
    REQUIRE(CountClass(r.aMonsters, nVine) == 1);
    D2UnitStrc * pVine = nullptr;
    for (const auto & k : r.aMonsters) {
        if (k.first == nVine) {
            pVine = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, k.second);
        }
    }
    REQUIRE(pVine != nullptr);
    D2UnitStrc * pCorpse = SpawnCorpse(pDruid, pDruid, 0, 3, 0);
    REQUIRE(pCorpse != nullptr);
    REQUIRE_FALSE(HasState(pCorpse, STATE_corpse_noselect));

    const D2SkillsTxt * pTxt = SkillTxt(c.nCyclerSkill);
    const int nMissile = pTxt->srvmissile[1];
    REQUIRE(nMissile > 0);
    REQUIRE(nMissile < MissileCount());
    const D2MissilesTxt * pMis = D2Common::ITEMS::Items::sgptDataTable->pTxtMissiles + nMissile;
    if (c.eStat == UNITSTAT_mana) {
        StatsEx::SetUnitStat(pDruid, UNITSTAT_maxmana, 1000 << 8, 0);
    }
    // The owner down to a tenth of its maximum, so the gift is not cut at the maximum.
    const int32_t nMax = StatsEx::StatsGetCurrentStat(pDruid, c.eMaxStat, 0) >> 8;
    REQUIRE(nMax > 20);
    StatsEx::SetUnitStat(pDruid, c.eStat, (nMax / 10) << 8, 0);
    const int nLevel = 2;
    const int nPct = D2Common::Skills::D2GetSkillCalc(pDruid, pTxt->calc[0], (eD2Skills)c.nCyclerSkill, nLevel);
    int32_t nExpect = nMax / 10 + nMax * nPct / 100;
    if (nExpect > nMax) {
        nExpect = nMax;
    }

    // SrvStFuncCorpseCycler (0x005d2a10): the corpse is marked corpse_noselect and the skill's second
    // srvmissile starts on it, owned by the vine's owner, with the skill and level.
    Aim(pVine, pCorpse);
    const d2game_skills::UnitSet tBefore = d2game_units::AllUnits();
    CHECK(D2Game::SKILLS::SkillEMonst::SrvStFuncCorpseCycler(pGame, pVine, (eD2Skills)c.nCyclerSkill, nLevel) == 1);
    CHECK(HasState(pCorpse, STATE_corpse_noselect));
    D2UnitStrc * pMissile = nullptr;
    for (D2UnitStrc * p : d2game_units::UnitsOfType(UNIT_MISSILE)) {
        if (!tBefore.count(std::make_pair((int)UNIT_MISSILE, (uint32_t)p->nUnitGUID)) && (int)p->nClassId == nMissile) {
            pMissile = p;
        }
    }
    REQUIRE(pMissile != nullptr);
    CHECK(pMissile->nOwnerGUID == pDruid->nUnitGUID);
    CHECK((int)D2Common::Units::Missile::GetSkillId(pMissile) == c.nCyclerSkill);
    CHECK(D2Common::Units::Missile::GetLevel(pMissile) == nLevel);
    // A marked corpse is not eaten twice.
    CHECK(D2Game::SKILLS::SkillEMonst::SrvStFuncCorpseCycler(pGame, pVine, (eD2Skills)c.nCyclerSkill, nLevel) == 0);
    // A monster without an owner eats nothing; a player never does.
    D2UnitStrc * pWild = SpawnNear(pDruid, 0, 0, 3);
    REQUIRE(pWild != nullptr);
    Aim(pWild, pCorpse);
    CHECK(D2Game::SKILLS::SkillEMonst::SrvStFuncCorpseCycler(pGame, pWild, (eD2Skills)c.nCyclerSkill, nLevel) == 0);
    CHECK(D2Game::SKILLS::SkillEMonst::SrvStFuncCorpseCycler(pGame, pDruid, (eD2Skills)c.nCyclerSkill, nLevel) == 0);
    // Gone again before the timers run, so it does not strike the owner meanwhile.
    D2GamePlayersTest::ClearUnitCollision(pWild);
    d2game_units::FreeUnit(pWild);

    // The recycler: once Param1 frames ran (GetRemainingFrames is total minus the countdown) the owner
    // gets calc1 percent of its maximum.
    REQUIRE(pMis->Param1 > 0);
    // No mana regeneration meanwhile (STATE_nomanaregen), so the gift is all that changes.
    D2Common::DATATBLS::ItemStats::SetState(pDruid, STATE_nomanaregen, 1);
    const uint32_t nGuid = pMissile->nUnitGUID;
    for (int i = 0; i < 80; i++) {
        D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MISSILE, nGuid);
        if (!p || D2Common::Units::Missile::GetRemainingFrames(p) > pMis->Param1) {
            break;
        }
        d2game_units::Tick(1);
    }
    CHECK((StatsEx::StatsGetCurrentStat(pDruid, c.eStat, 0) >> 8) == nExpect);
    D2Common::DATATBLS::ItemStats::SetState(pDruid, STATE_nomanaregen, 0);
    Uncast(pDruid, aBefore);
    tDruid.Reset();
}

}  // namespace d2game_skills3_cycler

using namespace d2game_skills3_cycler;

TEST_CASE("skills3: a carrion vine eats a corpse and its recycler heals the owner by calc1 percent") {
    SKILLS_TEST_REQUIRE_WORLD();
    // 0x005afd70 SrvDoFuncRecyclerDelay: hit points.
    RunCycler(CyclerCase{SKILL_CorpseCycler, UNITSTAT_hitpoints, UNITSTAT_maxhp}, "SkCarrion");
}

TEST_CASE("skills3: a solar creeper eats a corpse and its recycler restores calc1 percent of mana") {
    SKILLS_TEST_REQUIRE_WORLD();
    // 0x005afec0 SrvDoFuncVineRecyclerDelay: mana.
    RunCycler(CyclerCase{SKILL_VineCycler, UNITSTAT_mana, UNITSTAT_maxmana}, "SkSolar");
}
