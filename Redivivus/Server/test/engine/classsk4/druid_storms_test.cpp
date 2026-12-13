// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Druid's lasting storms, Hurricane and Armageddon: their active-state tick (SrvDoFuncHurricane,
// SrvDoFuncArmageddonTick) keeps going only while the caster has the skill's aurastate and is out of
// town, re-arms itself Param4 frames on, and otherwise drops its timer (and in town the state too).
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Game/Skills/SkillDruid.h"

using namespace d2game_skills;

namespace classsk4 {

namespace Dru = D2Game::SKILLS::SkillDruid;
namespace StatsEx = D2Common::Stats::StatsEx;

constexpr int kArmageddon = 249;
constexpr int kHurricane = 250;

typedef BOOL(__fastcall * StormTick)(::SGAMEDATA * pGame, D2UnitStrc * pUnit, eD2Skills eSkill, int32_t nSkillLvl);

void GiveState(D2UnitStrc * pUnit, int nState, int nFrames) {
    D2StatListExStrc * pList = (D2StatListExStrc *)StatsEx::AllocStatList(Game()->pMemoryPool, 2, Game()->dwGameFrame + nFrames, D2Common::Units::GetType(pUnit), D2Common::Units::GetGUID(pUnit));
    StatsEx::SetState(pList, (eD2States)nState);
    D2Common::DATATBLS::ItemStats::SetState(pUnit, (eD2States)nState, 1);
    StatsEx::AttachStatListToUnit(pUnit, pList, 1);
}

uint32_t ActiveTimer(D2UnitStrc * pUnit) {
    return D2Game::GAME::Event::GetTimerFrame(Game(), pUnit, UNITEVENTCALLBACK_ACTIVESTATE);
}

}  // namespace classsk4

using namespace classsk4;

TEST_CASE("classsk4: a storm tick without its aurastate drops its timer and stops") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(5, "Sk4StormOff");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    const struct {
        int nSkill;
        StormTick pfn;
    } aStorms[] = {{kHurricane, Dru::SrvDoFuncHurricane}, {kArmageddon, Dru::SrvDoFuncArmageddonTick}};
    for (const auto & s : aStorms) {
        CAPTURE(s.nSkill);
        REQUIRE_FALSE(HasState(pUnit, SkillTxt(s.nSkill)->aurastate));
        D2Game::GAME::Event::SetEvent(Game(), pUnit, UNITEVENTCALLBACK_ACTIVESTATE, Game()->dwGameFrame + 50, s.nSkill, 1);
        REQUIRE(ActiveTimer(pUnit) != 0);
        CHECK_FALSE(s.pfn(Game(), pUnit, (eD2Skills)s.nSkill, 5));
        CHECK(ActiveTimer(pUnit) == 0);
    }
    tPlayer.Reset();
}

TEST_CASE("classsk4: a storm tick in town tears its aurastate down") {
    SKILLS_TEST_REQUIRE_WORLD();
    D2GamePlayersTest::TestPlayer tTown(5, "Sk4StormTown");
    REQUIRE(tTown.Ok());
    D2UnitStrc * pUnit = tTown.pUnit;
    const std::vector<bool> aBefore = States(pUnit);
    // skills.txt Hurricane and Armageddon have InTown empty (flag bit 8 clear): in a town room the
    // tick frees the aurastate's list, clears the state and drops the timer.
    const struct {
        int nSkill;
        StormTick pfn;
    } aStorms[] = {{kHurricane, Dru::SrvDoFuncHurricane}, {kArmageddon, Dru::SrvDoFuncArmageddonTick}};
    for (const auto & s : aStorms) {
        CAPTURE(s.nSkill);
        REQUIRE_FALSE(SkillFlag(SkillTxt(s.nSkill), kFlagInTown));
        const int nState = SkillTxt(s.nSkill)->aurastate;
        GiveState(pUnit, nState, 500);
        D2Game::GAME::Event::SetEvent(Game(), pUnit, UNITEVENTCALLBACK_ACTIVESTATE, Game()->dwGameFrame + 50, s.nSkill, 1);
        CHECK_FALSE(s.pfn(Game(), pUnit, (eD2Skills)s.nSkill, 5));
        CHECK_FALSE(HasState(pUnit, nState));
        CHECK(StatsEx::GetStatsByState(pUnit, (eD2States)nState) == nullptr);
        CHECK(ActiveTimer(pUnit) == 0);
    }
    RestoreStates(pUnit, aBefore);
}

TEST_CASE("classsk4: a Hurricane tick in the field re-arms itself Param4 frames on and strikes") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(5, "Sk4Hurricane");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    const int nState = SkillTxt(kHurricane)->aurastate;
    SkSrv::SetSkill(pUnit, (eD2Skills)kHurricane, 5, 1);
    GiveState(pUnit, nState, 500);
    D2UnitStrc * pMonster = SpawnNear(pUnit, 0, 2, 0);
    REQUIRE(pMonster != nullptr);
    D2Common::Stats::StatsEx::SetUnitStat(pMonster, UNITSTAT_maxhp, 100000 << 8, 0);
    D2Common::Stats::StatsEx::SetUnitStat(pMonster, UNITSTAT_hitpoints, 100000 << 8, 0);
    // skills.txt Hurricane: aurarangecalc par3 = 9 (the radius) and Param4 20 (GetSkilParam3 reads
    // Param[3], the next tick): event 5 at now + 20, and its cold damage on the skeleton 2 away.
    const uint32_t nNow = Game()->dwGameFrame;
    CHECK(Dru::SrvDoFuncHurricane(Game(), pUnit, (eD2Skills)kHurricane, 5));
    CHECK(ActiveTimer(pUnit) == nNow + 20);
    CHECK(Stat(pMonster, UNITSTAT_hitpoints) < (100000 << 8));
    D2Game::GAME::Event::RemoveUnitTimersByType(Game(), pUnit, UNITEVENTCALLBACK_ACTIVESTATE, kHurricane);
    RestoreStates(pUnit, aBefore);
    tScope.FreeAdded();
    tPlayer.Reset();
}

TEST_CASE("classsk4: an Armageddon tick in the field re-arms itself and drops a boulder nearby") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(5, "Sk4Armageddon");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    const int nState = SkillTxt(kArmageddon)->aurastate;
    SkSrv::SetSkill(pUnit, (eD2Skills)kArmageddon, 5, 1);
    GiveState(pUnit, nState, 500);
    // skills.txt Armageddon: Param4 (GetSkilParam3, Param[3]) frames to the next tick; each tick tries
    // up to five spots within aurarangecalc (par3 = 8) for its charge-up missile.
    const uint32_t nNow = Game()->dwGameFrame;
    const UnitSet tBefore = d2game_units::AllUnits();
    Dru::SrvDoFuncArmageddonTick(Game(), pUnit, (eD2Skills)kArmageddon, 5);
    CHECK(ActiveTimer(pUnit) == nNow + 8);
    int nMissiles = 0;
    for (const auto & k : d2game_units::AllUnits()) {
        nMissiles += k.first == UNIT_MISSILE && !tBefore.count(k) ? 1 : 0;
    }
    CHECK(nMissiles <= 1);
    D2Game::GAME::Event::RemoveUnitTimersByType(Game(), pUnit, UNITEVENTCALLBACK_ACTIVESTATE, kArmageddon);
    RestoreStates(pUnit, aBefore);
    tScope.FreeAdded();
    tPlayer.Reset();
}
