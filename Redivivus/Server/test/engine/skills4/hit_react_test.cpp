// Redivivus' own code, not recovered from any Blizzard binary.
//
// GetHitCalculation (0x0057cee0) branches the casts leave out: a player's avoid and evade reactions,
// a monster's knockback turned into a plain hit, a failed block and the life bar resend; and
// KillMonster on a player victim. Expected values come from the decompiled branches and skills.txt.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Game/D2DamageStrc.h"

#include <string.h>

using namespace d2game_skills;

namespace skills4_react {

namespace StatsEx = D2Common::Stats::StatsEx;
namespace Dmg = D2Game::UNIT::SUnitDmg;

// skills.txt 1.14d: 18 Avoid (passivestate avoid), 29 Evade (passivestate evade, stsound amazon_dodge_1).
constexpr int kAvoid = 18;
constexpr int kEvade = 29;

int Mode(D2UnitStrc * pUnit) {
    return (int)pUnit->eAnimMode.ePlayerMode;
}

D2DamageStrc Damage(uint16_t wFlags, int32_t nTotal = 0) {
    D2DamageStrc t;
    memset(&t, 0, sizeof(t));
    t.wResultFlags = wFlags;
    t.dwDmgTotal = nTotal;
    return t;
}

}  // namespace skills4_react

using namespace skills4_react;

TEST_CASE("skills4: GetHitCalculation starts the avoid skill in mode 0xd and flags it") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(0, "Sk4Avoid");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    const std::vector<bool> aBefore = States(pUnit);
    // Result flag 0x100 with no avoid list: nothing.
    D2DamageStrc tDmg = Damage(0x100);
    const int nModeBefore = Mode(pUnit);
    Dmg::GetHitCalculation(Game(), pSkeleton, pUnit, &tDmg);
    CHECK(Mode(pUnit) == nModeBefore);
    SkSrv::SetSkill(pUnit, (eD2Skills)kAvoid, 1, 1);
    REQUIRE(SkillTxt(kAvoid)->passivestate == STATE_avoid);
    REQUIRE(HasState(pUnit, STATE_avoid));
    Dmg::GetHitCalculation(Game(), pSkeleton, pUnit, &tDmg);
    CHECK(Mode(pUnit) == 0xd);
    D2SkillStrc * pSkill = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)kAvoid);
    REQUIRE(pSkill != nullptr);
    CHECK((D2Common::Skills::GetFlags(pSkill) & 4) != 0);
    Uncast(pUnit, aBefore);
    tPlayer.Reset();
    D2Common::Units::ChangeAnimMode(pUnit, eD2PlayerAnimMode_ns::Neutral);
}

TEST_CASE("skills4: GetHitCalculation gives an evading player the remove-state event sound") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(0, "Sk4Evade");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    const std::vector<bool> aBefore = States(pUnit);
    pUnit->eUnitFlags &= ~UNITFLAG_HASEVENTSOUND;
    D2DamageStrc tDmg = Damage(0x200);
    Dmg::GetHitCalculation(Game(), pSkeleton, pUnit, &tDmg);
    CHECK((pUnit->eUnitFlags & UNITFLAG_HASEVENTSOUND) == 0);
    SkSrv::SetSkill(pUnit, (eD2Skills)kEvade, 1, 1);
    REQUIRE(SkillTxt(kEvade)->passivestate == STATE_evade);
    REQUIRE(SkillTxt(kEvade)->stsound > 0);
    REQUIRE(HasState(pUnit, STATE_evade));
    const int nModeBefore = Mode(pUnit);
    Dmg::GetHitCalculation(Game(), pSkeleton, pUnit, &tDmg);
    // InitUpdateEventAttachEventSound(victim, UNITEVENTCALLBACK_REMOVESTATE, victim); no mode change.
    CHECK((pUnit->eUnitFlags & UNITFLAG_HASEVENTSOUND) != 0);
    CHECK(pUnit->uSideData.pServerSide.nEventSound == (int16_t)UNITEVENTCALLBACK_REMOVESTATE);
    CHECK(pUnit->uSideData.pServerSide.pUpdateUnit == pUnit);
    CHECK(Mode(pUnit) == nModeBefore);
    pUnit->eUnitFlags &= ~UNITFLAG_HASEVENTSOUND;
    Uncast(pUnit, aBefore);
    tPlayer.Reset();
}

TEST_CASE("skills4: GetHitCalculation turns knockback on a monster without a knockback mode into a hit") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "Sk4Kb");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    // A monster class with no knockback mode (monstats2 mKB, stat flag 0xd) that spawns here.
    D2UnitStrc * pVictim = nullptr;
    for (int nClass = 0; nClass < 200 && !pVictim; nClass++) {
        if (D2Common::DATATBLS::MonsterTbls::GetSomeMonsterStatFlag(nClass, 0xd) || !d2game_units::MonStats(nClass) ||
            !D2Common::DATATBLS::MonsterTbls::MonStatsGetFlagsByBitOffset(nClass, killable)) {
            continue;
        }
        pVictim = SpawnNear(pUnit, nClass, 4, 0);
    }
    REQUIRE(pVictim != nullptr);
    // Flag 8 becomes (flags & ~8) | 4: the result flags say GetHit, not Knockback.
    D2DamageStrc tDmg = Damage(8, 1);
    Dmg::GetHitCalculation(Game(), pUnit, pVictim, &tDmg);
    CHECK((tDmg.wResultFlags & 8) == 0);
    CHECK((tDmg.wResultFlags & 4) != 0);
    CHECK(pVictim->eAnimMode.eMonsterMode != eD2MonsterAnimMode_ns::Knockback);
}

TEST_CASE("skills4: GetHitCalculation leaves an unblocking monster standing and resends a moved life bar") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "Sk4Blk");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    // monstats 0 skeleton: no block mode (monstats2 mBL, flag 6), so 0x10 sets AI state 0x13 instead.
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 4, 0);
    REQUIRE(pSkeleton != nullptr);
    if (!D2Common::DATATBLS::MonsterTbls::GetSomeMonsterStatFlag(0, 6)) {
        D2DamageStrc tBlock = Damage(0x10);
        Dmg::GetHitCalculation(Game(), pUnit, pSkeleton, &tBlock);
        CHECK(pSkeleton->eAnimMode.eMonsterMode != eD2MonsterAnimMode_ns::Block);
    }
    // Flag 1 with damage: a full-life monster whose last sent percent is 0 is 128 128ths off, more than
    // four, so the life bar goes out again (UNITFLAG_UPGRLIFENHITCLASS).
    StatsEx::SetUnitStat(pSkeleton, UNITSTAT_last_sent_hp_pct, 0, 0);
    pSkeleton->eUnitFlags &= ~UNITFLAG_UPGRLIFENHITCLASS;
    D2DamageStrc tHit = Damage(1, 0x100);
    Dmg::GetHitCalculation(Game(), pUnit, pSkeleton, &tHit);
    CHECK((pSkeleton->eUnitFlags & UNITFLAG_UPGRLIFENHITCLASS) != 0);
    // The same with a last sent percent equal to the current one: no resend.
    StatsEx::SetUnitStat(pSkeleton, UNITSTAT_last_sent_hp_pct, 128, 0);
    pSkeleton->eUnitFlags &= ~UNITFLAG_UPGRLIFENHITCLASS;
    Dmg::GetHitCalculation(Game(), pUnit, pSkeleton, &tHit);
    CHECK((pSkeleton->eUnitFlags & UNITFLAG_UPGRLIFENHITCLASS) == 0);
}

TEST_CASE("skills4: KillMonster on a player victim only awards and leaves the player alive") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "Sk4KillP");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 4, 0);
    REQUIRE(pSkeleton != nullptr);
    // 0x0057ccb0: a player victim passes the mode checks, gets the attacker's kill handling and then
    // returns before the monster death (UnitGetType != UNIT_MONSTER).
    const int nMode = Mode(pUnit);
    Dmg::KillMonster(Game(), pUnit, pSkeleton, 1);
    CHECK(Mode(pUnit) == nMode);
    CHECK_FALSE(UnitIsDead(pUnit));
    Dmg::KillMonster(Game(), pUnit, nullptr, 1);
    CHECK_FALSE(UnitIsDead(pUnit));
    // A dead player is left alone.
    D2Common::Units::ChangeAnimMode(pUnit, eD2PlayerAnimMode_ns::Dead);
    Dmg::KillMonster(Game(), pUnit, pSkeleton, 1);
    CHECK(Mode(pUnit) == eD2PlayerAnimMode_ns::Dead);
    D2Common::Units::ChangeAnimMode(pUnit, eD2PlayerAnimMode_ns::Neutral);
    tPlayer.Reset();
}
