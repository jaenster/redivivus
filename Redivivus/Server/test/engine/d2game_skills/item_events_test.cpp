// Redivivus' own code, not recovered from any Blizzard binary.
//
// The item stat events of D2Game SkillItem (crushing blow, open wounds, slow, freeze, the replenish
// and damage-to-mana stats, the procs): each called as the stat-event dispatch calls it, with the
// event's stat on the attacker (the low word of the event argument is the stat layer, the high word
// the stat), against a monster in the Blood Moor, and its effect checked against the handler's asm.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/D2SkillArgStrc.h"
#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Missiles/Missiles.h"
#include "Source/D2Game/Skills/SkillItem.h"
#include "Source/D2Game/Skills/SkillNec.h"

#include <string.h>

using namespace d2game_skills;
namespace SkItem = D2Game::SKILLS::SkillItem;

namespace {

// monstats 1.14d rows, all spawned as plain monsters (no champion, unique or minion flag, which the
// handlers' CheckMonsterType(.., 0xc) and (.., 2) test).
constexpr int kQuillRat = 63;  // quillrat1, an animal
constexpr int kFallen = 19;    // fallen1, a demon
constexpr int kSkeleton = 0;   // skeleton1
constexpr uint32_t kEventAttack = 0;
constexpr uint32_t kEventRanged = 6;  // the handlers' "ranged hit" event number

void SetStat(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue, uint16_t nLayer = 0) {
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, eStat, nValue, nLayer);
}

// The event argument the dispatch passes: stat in the high word, layer in the low word.
uint32_t StatArg(eD2UnitStat eStat, uint16_t nLayer = 0) {
    return ((uint32_t)eStat << 16) | nLayer;
}

D2DamageStrc NoDamage() {
    D2DamageStrc t;
    memset(&t, 0, sizeof(t));
    return t;
}

// An attacker player and a monster target three tiles east, freed with everything else at the end.
struct Duel {
    FieldPlayer tPlayer;
    d2game_units::UnitScope tScope;
    D2UnitStrc * pTarget = nullptr;
    explicit Duel(int nTargetClass) : tPlayer(0, "SkillEvents") {
        if (tPlayer.Ok()) {
            pTarget = SpawnNear(tPlayer.Unit(), nTargetClass, 3, 0);
        }
    }
    D2UnitStrc * Attacker() const { return tPlayer.Unit(); }
    bool Ok() const { return tPlayer.Ok() && pTarget != nullptr; }
};

D2StatListExStrc * StateList(D2UnitStrc * pUnit, eD2States eState) {
    return D2Common::Stats::StatsEx::GetStatsByState(pUnit, eState);
}

}  // namespace

TEST_CASE("skills: crushing blow takes a quarter of a normal monster's life, an eighth on a ranged hit") {
    SKILLS_TEST_REQUIRE_WORLD();
    Duel t(kQuillRat);
    REQUIRE(t.Ok());
    SetStat(t.Attacker(), UNITSTAT_item_crushingblow, 100);
    SetStat(t.pTarget, UNITSTAT_monster_playercount, 1);
    // ItemEventCrushingBlow (mac 00259d2d): a 100% chance always passes (roll % 100 < 100); the divisor
    // is 4 for a monster that is no boss, champion or mercenary, plus PlayerMultiplyer(1) = 0 (one
    // player adds no monster life), doubled on a ranged hit; damage resist takes its share off.
    for (uint32_t nEvent : {kEventAttack, kEventRanged}) {
        CAPTURE(nEvent);
        const int32_t nHp = Stat(t.pTarget, UNITSTAT_hitpoints);
        const int32_t nResist = Stat(t.pTarget, UNITSTAT_damageresist);
        int32_t nTake = nHp / (nEvent == kEventRanged ? 8 : 4);
        nTake -= nTake * (nResist > 100 ? 100 : (nResist < 0 ? 0 : nResist)) / 100;
        D2DamageStrc tDamage = NoDamage();
        CHECK(SkItem::ItemEventCrushingBlow(Game(), nEvent, t.Attacker(), t.pTarget, &tDamage, StatArg(UNITSTAT_item_crushingblow), 0));
        CHECK(Stat(t.pTarget, UNITSTAT_hitpoints) == nHp - nTake);
        CHECK((tDamage.wResultFlags & 2) == 0);  // the monster lives
    }
    // Without the stat the event does nothing.
    SetStat(t.Attacker(), UNITSTAT_item_crushingblow, 0);
    const int32_t nHp = Stat(t.pTarget, UNITSTAT_hitpoints);
    CHECK_FALSE(SkItem::ItemEventCrushingBlow(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, StatArg(UNITSTAT_item_crushingblow), 0));
    CHECK(Stat(t.pTarget, UNITSTAT_hitpoints) == nHp);
}

TEST_CASE("skills: crushing blow takes a tenth of a player's life") {
    SKILLS_TEST_REQUIRE_WORLD();
    Duel t(kQuillRat);
    REQUIRE(t.Ok());
    FieldPlayer tVictim(4, "SkillVictim");
    REQUIRE(tVictim.Ok());
    SetStat(t.pTarget, UNITSTAT_item_crushingblow, 100);
    D2UnitStrc * pVictim = tVictim.Unit();
    const int32_t nHp = Stat(pVictim, UNITSTAT_hitpoints);
    const int32_t nResist = Stat(pVictim, UNITSTAT_damageresist);
    // ItemEventCrushingBlow: divisor 10 for a player target.
    int32_t nTake = nHp / 10;
    nTake -= nTake * (nResist < 0 ? 0 : nResist) / 100;
    CHECK(SkItem::ItemEventCrushingBlow(Game(), kEventAttack, t.pTarget, pVictim, nullptr, StatArg(UNITSTAT_item_crushingblow), 0));
    CHECK(Stat(pVictim, UNITSTAT_hitpoints) == nHp - nTake);
}

TEST_CASE("skills: open wounds puts a level-scaled life drain on the target for 200 frames") {
    SKILLS_TEST_REQUIRE_WORLD();
    // CalcOpenWoundsHpRegen with ItemEventOpenWounds' table {9, 18, 27, 36, 45} (mac 00259b06): level
    // 1 drains nothing extra, levels 2..15 add 9 a level, 16..30 then 18 a level, and so on.
    int aTable[5] = {9, 18, 27, 36, 45};
    CHECK(SkItem::CalcOpenWoundsHpRegen(1, aTable) == 0);
    CHECK(SkItem::CalcOpenWoundsHpRegen(15, aTable) == 14 * 9);
    CHECK(SkItem::CalcOpenWoundsHpRegen(20, aTable) == 5 * 18 + 14 * 9);
    CHECK(SkItem::CalcOpenWoundsHpRegen(40, aTable) == 10 * 27 + 15 * 18 + 14 * 9);
    CHECK(SkItem::CalcOpenWoundsHpRegen(50, aTable) == 5 * 36 + (27 + 18) * 15 + 14 * 9);
    CHECK(SkItem::CalcOpenWoundsHpRegen(70, aTable) == 10 * 45 + (36 + 27 + 18) * 15 + 14 * 9);

    for (int nClass : {kQuillRat, kSkeleton}) {
        CAPTURE(nClass);
        Duel t(nClass);
        REQUIRE(t.Ok());
        SetStat(t.Attacker(), UNITSTAT_item_openwounds, 100);
        SetStat(t.Attacker(), UNITSTAT_level, 20);
        CHECK(SkItem::ItemEventOpenWounds(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, StatArg(UNITSTAT_item_openwounds), 0));
        CHECK(HasState(t.pTarget, STATE_openwounds));
        D2StatListExStrc * pList = StateList(t.pTarget, STATE_openwounds);
        REQUIRE(pList != nullptr);
        // 40 + CalcOpenWoundsHpRegen(20) = 256, in full on a plain monster (halved only for champions
        // and uniques).
        CHECK(D2Common::Stats::StatsEx::GetStatByState(pList, UNITSTAT_hpregen) == -(40 + 5 * 18 + 14 * 9));
        SetStat(t.Attacker(), UNITSTAT_level, 1);
    }
}

TEST_CASE("skills: open wounds on a player drains a quarter, an eighth on a ranged hit") {
    SKILLS_TEST_REQUIRE_WORLD();
    Duel t(kQuillRat);
    REQUIRE(t.Ok());
    for (uint32_t nEvent : {kEventAttack, kEventRanged}) {
        CAPTURE(nEvent);
        FieldPlayer tVictim(1, "SkillVictim");
        REQUIRE(tVictim.Ok());
        SetStat(t.pTarget, UNITSTAT_item_openwounds, 100);
        SetStat(t.pTarget, UNITSTAT_level, 1);
        CHECK(SkItem::ItemEventOpenWounds(Game(), nEvent, t.pTarget, tVictim.Unit(), nullptr, StatArg(UNITSTAT_item_openwounds), 0));
        D2StatListExStrc * pList = StateList(tVictim.Unit(), STATE_openwounds);
        REQUIRE(pList != nullptr);
        // Level 1: 40, a quarter for a player (10), halved again on a ranged hit (5).
        CHECK(D2Common::Stats::StatsEx::GetStatByState(pList, UNITSTAT_hpregen) == (nEvent == kEventRanged ? -5 : -10));
    }
}

TEST_CASE("skills: slow target caps the slow by target kind and slows walk, attack and animation alike") {
    SKILLS_TEST_REQUIRE_WORLD();
    // ItemEventSlowTarget (mac 0025a268): at most 50 for players, champions, uniques, bosses and
    // mercenaries, 75 for super uniques, 90 for plain monsters; the three stats of STATE_slowed get the
    // same value.
    for (int nClass : {kQuillRat, kSkeleton, -1}) {
        CAPTURE(nClass);
        Duel t(kQuillRat);
        REQUIRE(t.Ok());
        FieldPlayer tVictim(2, "SkillVictim");
        REQUIRE(tVictim.Ok());
        D2UnitStrc * pTarget = nClass < 0 ? tVictim.Unit() : SpawnNear(t.Attacker(), nClass, 2, 2);
        REQUIRE(pTarget != nullptr);
        const int nCap = nClass < 0 ? 50 : 90;
        SetStat(t.Attacker(), UNITSTAT_item_slow, 100);
        CHECK(SkItem::ItemEventSlowTarget(Game(), kEventAttack, t.Attacker(), pTarget, nullptr, StatArg(UNITSTAT_item_slow), 0));
        D2StatListExStrc * pList = StateList(pTarget, STATE_slowed);
        REQUIRE(pList != nullptr);
        CHECK(D2Common::Stats::StatsEx::GetStatByState(pList, UNITSTAT_velocitypercent) == -nCap);
        CHECK(D2Common::Stats::StatsEx::GetStatByState(pList, UNITSTAT_attackrate) == -nCap);
        CHECK(D2Common::Stats::StatsEx::GetStatByState(pList, UNITSTAT_other_animrate) == -nCap);
    }
    // A small slow stays as it is.
    Duel t(kQuillRat);
    REQUIRE(t.Ok());
    SetStat(t.Attacker(), UNITSTAT_item_slow, 20);
    CHECK(SkItem::ItemEventSlowTarget(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, StatArg(UNITSTAT_item_slow), 0));
    CHECK(D2Common::Stats::StatsEx::GetStatByState(StateList(t.pTarget, STATE_slowed), UNITSTAT_velocitypercent) == -20);
}

TEST_CASE("skills: freeze target freezes a monster when the level chance is sure") {
    SKILLS_TEST_REQUIRE_WORLD();
    Duel t(kQuillRat);
    REQUIRE(t.Ok());
    // ItemEventFreezeTarget (mac 00259990): chance (4 * (stat - 1) - target level + 10 + attacker
    // level) * 5, clamped to 100; at stat 10 it is 100 and every roll freezes.
    SetStat(t.Attacker(), UNITSTAT_item_freeze, 10);
    CHECK(SkItem::ItemEventFreezeTarget(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, StatArg(UNITSTAT_item_freeze), 0));
    CHECK(HasState(t.pTarget, STATE_freeze));
    SetStat(t.Attacker(), UNITSTAT_item_freeze, 0);
    CHECK_FALSE(SkItem::ItemEventFreezeTarget(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, StatArg(UNITSTAT_item_freeze), 0));
}

TEST_CASE("skills: the attacker-takes-damage events deal their stat in full to an unresisting attacker") {
    SKILLS_TEST_REQUIRE_WORLD();
    // ItemEventPhys/Lightning/FireDamageOnAttacked (mac 0025919b, 0025925e, 00259321): the stat value
    // << 8 as one hit of that kind. The quill rat resists none of them in normal difficulty; it is
    // given life enough to take the hit.
    struct Row {
        BOOL(__fastcall * pfn)(::SGAMEDATA *, uint32_t, D2UnitStrc *, D2UnitStrc *, D2DamageStrc *, uint32_t, int32_t);
        eD2UnitStat eStat;
    };
    const Row aRows[] = {
        {&SkItem::ItemEventPhysDamageOnAttacked, UNITSTAT_item_attackertakesdamage},
        {&SkItem::ItemEventLightningDamageOnAttacked, UNITSTAT_item_attackertakeslightdamage},
        {&SkItem::ItemEventFireDamageOnAttacked, UNITSTAT_item_attackertakesdamage},
    };
    for (const Row & r : aRows) {
        Duel t(kQuillRat);
        REQUIRE(t.Ok());
        SetStat(t.Attacker(), r.eStat, 3);
        SetStat(t.pTarget, UNITSTAT_maxhp, 100 << 8);
        SetStat(t.pTarget, UNITSTAT_hitpoints, 100 << 8);
        const int32_t nHp = Stat(t.pTarget, UNITSTAT_hitpoints);
        REQUIRE(nHp == (100 << 8));
        CHECK(r.pfn(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, StatArg(r.eStat), 0));
        CHECK(Stat(t.pTarget, UNITSTAT_hitpoints) == nHp - (3 << 8));
    }
    // The cold one chills as well.
    Duel t(kQuillRat);
    REQUIRE(t.Ok());
    SetStat(t.Attacker(), UNITSTAT_item_attackertakesdamage, 2);
    SetStat(t.pTarget, UNITSTAT_maxhp, 100 << 8);
    SetStat(t.pTarget, UNITSTAT_hitpoints, 100 << 8);
    CHECK(SkItem::ItemEventColdDamageWithFreezeLength(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, StatArg(UNITSTAT_item_attackertakesdamage), 0));
    CHECK(HasState(t.pTarget, STATE_cold));
}

TEST_CASE("skills: damage to mana returns its share of the hit as mana, up to the maximum") {
    SKILLS_TEST_REQUIRE_WORLD();
    Duel t(kQuillRat);
    REQUIRE(t.Ok());
    D2UnitStrc * pUnit = t.Attacker();
    SetStat(pUnit, UNITSTAT_item_damagetomana, 50);
    const int32_t nMax = Stat(pUnit, UNITSTAT_maxmana);
    REQUIRE(nMax > (4 << 8));
    SetStat(pUnit, UNITSTAT_mana, 0);
    D2DamageStrc tDamage = NoDamage();
    tDamage.dwDmgTotal = 4 << 8;
    // ItemEventDamageToMana (mac 002597f3): mana += total * pct / 100, capped at the maximum.
    CHECK(SkItem::ItemEventDamageToMana(Game(), kEventAttack, pUnit, t.pTarget, &tDamage, StatArg(UNITSTAT_item_damagetomana), 0));
    CHECK(Stat(pUnit, UNITSTAT_mana) == (2 << 8));
    tDamage.dwDmgTotal = nMax * 4;
    CHECK(SkItem::ItemEventDamageToMana(Game(), kEventAttack, pUnit, t.pTarget, &tDamage, StatArg(UNITSTAT_item_damagetomana), 0));
    CHECK(Stat(pUnit, UNITSTAT_mana) == nMax);
    // Full mana: nothing to give. A monster gets no mana from it.
    CHECK_FALSE(SkItem::ItemEventDamageToMana(Game(), kEventAttack, pUnit, t.pTarget, &tDamage, StatArg(UNITSTAT_item_damagetomana), 0));
    CHECK_FALSE(SkItem::ItemEventDamageToMana(Game(), kEventAttack, t.pTarget, pUnit, &tDamage, StatArg(UNITSTAT_item_damagetomana), 0));
}

TEST_CASE("skills: mana and life after a kill add the stat's points, demon kills only for the demon stat") {
    SKILLS_TEST_REQUIRE_WORLD();
    Duel t(kQuillRat);
    REQUIRE(t.Ok());
    D2UnitStrc * pUnit = t.Attacker();
    // ItemEventReplenishManaFlat / LifeFlat (mac 0025a009, 0025a0d4): current + (stat << 8), capped.
    SetStat(pUnit, UNITSTAT_item_manaafterkill, 3);
    SetStat(pUnit, UNITSTAT_mana, 1 << 8);
    CHECK(SkItem::ItemEventReplenishManaFlat(Game(), kEventAttack, pUnit, t.pTarget, nullptr, StatArg(UNITSTAT_item_manaafterkill), 0));
    CHECK(Stat(pUnit, UNITSTAT_mana) == (4 << 8));
    SetStat(pUnit, UNITSTAT_item_healafterkill, 5);
    SetStat(pUnit, UNITSTAT_hitpoints, 10 << 8);
    CHECK(SkItem::ItemEventReplenishLifeFlat(Game(), kEventAttack, pUnit, t.pTarget, nullptr, StatArg(UNITSTAT_item_healafterkill), 0));
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == (15 << 8));
    // ItemEventLifeDrainDemon (mac 0025a196): only a demon target counts; the quill rat is none.
    SetStat(pUnit, UNITSTAT_item_healafterdemonkill, 7);
    CHECK_FALSE(SkItem::ItemEventLifeDrainDemon(Game(), kEventAttack, pUnit, t.pTarget, nullptr, StatArg(UNITSTAT_item_healafterdemonkill), 0));
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == (15 << 8));
    D2UnitStrc * pFallen = SpawnNear(pUnit, kFallen, 2, 2);
    REQUIRE(pFallen != nullptr);
    CHECK(SkItem::ItemEventLifeDrainDemon(Game(), kEventAttack, pUnit, pFallen, nullptr, StatArg(UNITSTAT_item_healafterdemonkill), 0));
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == (22 << 8));
}

TEST_CASE("skills: knockback and fear roll on the unit seed and leave their mark only when they hit") {
    SKILLS_TEST_REQUIRE_WORLD();
    Duel t(kSkeleton);
    REQUIRE(t.Ok());
    SetStat(t.Attacker(), UNITSTAT_item_knockback, 1);
    // ItemEventKnockback (mac 002594f9): sets result flag 8 exactly when it returns true, on a 7-bit
    // seed roll under a size threshold (0x40 of 0x80 unless monstats2 marks the monster small or
    // large); over many rolls it hits.
    int nHits = 0;
    for (int i = 0; i < 64; i++) {
        D2DamageStrc tDamage = NoDamage();
        const BOOL bHit = SkItem::ItemEventKnockback(Game(), kEventAttack, t.Attacker(), t.pTarget, &tDamage, StatArg(UNITSTAT_item_knockback), 0);
        CHECK(((tDamage.wResultFlags & 8) != 0) == (bHit != 0));
        nHits += bHit ? 1 : 0;
    }
    CHECK(nHits > 0);
    // No damage record, no knockback.
    CHECK_FALSE(SkItem::ItemEventKnockback(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, StatArg(UNITSTAT_item_knockback), 0));
    // ItemEventChanceToFear (mac 002595fb): a sure chance (128 of 128) terrifies a plain monster;
    // a player target is never feared.
    SetStat(t.Attacker(), UNITSTAT_item_howl, 128);
    CHECK(SkItem::ItemEventChanceToFear(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, StatArg(UNITSTAT_item_howl), 0));
    FieldPlayer tVictim(3, "SkillVictim");
    REQUIRE(tVictim.Ok());
    CHECK_FALSE(SkItem::ItemEventChanceToFear(Game(), kEventAttack, t.Attacker(), tVictim.Unit(), nullptr, StatArg(UNITSTAT_item_howl), 0));
    SetStat(t.Attacker(), UNITSTAT_item_howl, 0);
    CHECK_FALSE(SkItem::ItemEventChanceToFear(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, StatArg(UNITSTAT_item_howl), 0));
}

TEST_CASE("skills: rest in peace marks the target, dim vision clouds a monster") {
    SKILLS_TEST_REQUIRE_WORLD();
    Duel t(kQuillRat);
    REQUIRE(t.Ok());
    CHECK(SkItem::ItemEventSetRestInPeace(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, 0, 0));
    CHECK(HasState(t.pTarget, STATE_restinpeace));
    CHECK_FALSE(SkItem::ItemEventSetRestInPeace(Game(), kEventAttack, nullptr, t.pTarget, nullptr, 0, 0));
    // ItemEventChanceToDimVision (mac 002596af): (level + 4 * stat - target level + 6) * 5 clamped to 99;
    // a stat of 30 makes it 99 and nearly every roll lands. (The handler reads whichever stat the event
    // names.)
    SetStat(t.Attacker(), UNITSTAT_item_restinpeace, 30);
    bool bClouded = false;
    for (int i = 0; i < 8 && !bClouded; i++) {
        SkItem::ItemEventChanceToDimVision(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, StatArg(UNITSTAT_item_restinpeace), 0);
        bClouded = HasState(t.pTarget, STATE_dimvision);
    }
    CHECK(bClouded);
}

TEST_CASE("skills: cast on attack, on striking and on death fire their skill at the target") {
    SKILLS_TEST_REQUIRE_WORLD();
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    // The layer of a skill-proc stat: skill << nChargedSkillLevelBits | level.
    const uint16_t nLayer = (uint16_t)((SKILL_FireBolt << pTables->nChargedSkillLevelBits) | 3);
    struct Row {
        BOOL(__fastcall * pfn)(::SGAMEDATA *, uint32_t, D2UnitStrc *, D2UnitStrc *, D2DamageStrc *, uint32_t, int32_t);
        eD2UnitStat eStat;
        uint16_t wResultFlags;  // ItemEventSkillOnGetHit fires only on a hit (result flag 4)
        int nHitFlags;          // ItemEventCastOnAttack only on an attack swing (hit flag 0x20) or none
    };
    const Row aRows[] = {
        {&SkItem::ItemEventCastOnAttack, UNITSTAT_item_skillonattack, 0, 0x20},
        {&SkItem::ItemEventSkillOnGetHit, UNITSTAT_item_skillongethit, 4, 0},
        {&SkItem::ItemEventCastOnDeath, UNITSTAT_item_skillondeath, 0, 0},
    };
    for (const Row & r : aRows) {
        CAPTURE((int)r.eStat);
        Duel t(kQuillRat);
        REQUIRE(t.Ok());
        SetStat(t.Attacker(), r.eStat, 100, nLayer);
        D2DamageStrc tDamage = NoDamage();
        tDamage.wResultFlags = r.wResultFlags;
        tDamage.dwHitFlags = r.nHitFlags;
        const int nBefore = (int)d2game_units::UnitsOfType(UNIT_MISSILE).size();
        CHECK(r.pfn(Game(), kEventAttack, t.Attacker(), t.pTarget, &tDamage, StatArg(r.eStat, nLayer), 0));
        // A 100% proc of Fire Bolt launches its missile at once.
        CHECK((int)d2game_units::UnitsOfType(UNIT_MISSILE).size() > nBefore);
        SetStat(t.Attacker(), r.eStat, 0, nLayer);
    }
    // Skill on get hit without a hit does nothing.
    Duel t(kQuillRat);
    REQUIRE(t.Ok());
    SetStat(t.Attacker(), UNITSTAT_item_skillongethit, 100, nLayer);
    D2DamageStrc tMiss = NoDamage();
    CHECK_FALSE(SkItem::ItemEventSkillOnGetHit(Game(), kEventAttack, t.Attacker(), t.pTarget, &tMiss, StatArg(UNITSTAT_item_skillongethit, nLayer), 0));
}

TEST_CASE("skills: the skill-damage item events hit with the skill's damage and its freeze length") {
    SKILLS_TEST_REQUIRE_WORLD();
    Duel t(kQuillRat);
    REQUIRE(t.Ok());
    // ItemEventApplyHitDamage (mac 00272145): the skill's damage as one hit; Fire Bolt at level 5 hurts.
    const int32_t nHp = Stat(t.pTarget, UNITSTAT_hitpoints);
    CHECK(SkItem::ItemEventApplyHitDamage(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, SKILL_FireBolt, 5));
    CHECK(Stat(t.pTarget, UNITSTAT_hitpoints) < nHp);
    // ItemEventApplyFreezeDamage (mac 00271ff7): a hit without physical damage freezes nothing; with
    // some (or no damage record) the skill's freeze is applied; only players and monsters take it.
    D2DamageStrc tHit = NoDamage();
    CHECK_FALSE(SkItem::ItemEventApplyFreezeDamage(Game(), kEventAttack, t.Attacker(), t.pTarget, &tHit, SKILL_GlacialSpike, 5));
    tHit.dwPhysDamage = 1 << 8;
    CHECK(SkItem::ItemEventApplyFreezeDamage(Game(), kEventAttack, t.Attacker(), t.pTarget, &tHit, SKILL_GlacialSpike, 5));
    CHECK(SkItem::ItemEventApplyFreezeDamage(Game(), kEventAttack, t.Attacker(), t.pTarget, nullptr, SKILL_GlacialSpike, 5));
    D2UnitStrc * pAxe = DropNear(t.Attacker(), "hax", 1, 1);
    REQUIRE(pAxe != nullptr);
    CHECK_FALSE(SkItem::ItemEventApplyFreezeDamage(Game(), kEventAttack, t.Attacker(), pAxe, nullptr, SKILL_GlacialSpike, 5));
    CHECK_FALSE(SkItem::ItemEventApplyHitDamage(Game(), kEventAttack, t.Attacker(), pAxe, nullptr, SKILL_FireBolt, 5));
}

TEST_CASE("skills: reanimate raises a monster of the stat's class from the corpse as the killer's pet") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(2, "SkillReanimate");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pCorpse = SpawnCorpse(pUnit, pUnit, kQuillRat, 3, 0);
    REQUIRE(pCorpse != nullptr);
    // item_reanimate (stat 155): value the chance, layer the monstats row it raises (fallen1).
    SetStat(pUnit, UNITSTAT_item_reanimate, 100, kFallen);
    // ItemEventReviveMonster (mac 0025ad22): a sure chance on a plain monster's corpse schedules
    // the reanimation for the killing player; no chance, no event.
    CHECK(SkItem::ItemEventReviveMonster(Game(), kEventAttack, pUnit, pCorpse, nullptr, StatArg(UNITSTAT_item_reanimate, kFallen), 0));
    CHECK_FALSE(SkItem::ItemEventReviveMonster(Game(), kEventAttack, pUnit, pCorpse, nullptr, StatArg(UNITSTAT_item_reanimate, kSkeleton), 0));
    CHECK_FALSE(SkItem::ItemEventReviveMonster(Game(), kEventAttack, pUnit, pUnit, nullptr, StatArg(UNITSTAT_item_reanimate, kFallen), 0));
    // ReanimateMonsterCallback: the raised monster stands on the corpse, good-aligned, revived, and
    // the corpse is spent.
    const std::set<std::pair<int, uint32_t>> tBefore = d2game_units::AllUnits();
    CHECK(SkItem::ReanimateMonsterCallback(Game(), 0, pCorpse, nullptr, nullptr, kFallen, (int32_t)pUnit->nUnitGUID));
    D2UnitStrc * pRaised = nullptr;
    for (D2UnitStrc * p : d2game_units::UnitsOfType(UNIT_MONSTER)) {
        if (!tBefore.count(std::make_pair((int)UNIT_MONSTER, p->nUnitGUID))) {
            pRaised = p;
        }
    }
    REQUIRE(pRaised != nullptr);
    CHECK((int)pRaised->nClassId == kFallen);
    CHECK(HasState(pRaised, STATE_revive));
    CHECK(HasState(pCorpse, STATE_corpseexp));
    CHECK(abs(X(pRaised) - X(pCorpse)) <= 2);
    CHECK(abs(Y(pRaised) - Y(pCorpse)) <= 2);
    // A spent corpse raises nothing more; nor does an unknown class.
    CHECK_FALSE(SkItem::ReanimateMonsterCallback(Game(), 0, pCorpse, nullptr, nullptr, kFallen, (int32_t)pUnit->nUnitGUID));
    SetStat(pUnit, UNITSTAT_item_reanimate, 0, kFallen);
}

TEST_CASE("skills: Chilling Armor answers a retaliable missile with a bolt at the shooter") {
    SKILLS_TEST_REQUIRE_WORLD();
    Duel t(kSkeleton);
    REQUIRE(t.Ok());
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    // missiles.txt rows with and without the flag ItemEventLaunchMissileOnOwner (mac 00271e68) tests
    // (the second flag byte, bit 1).
    int nRetaliable = -1;
    int nOther = -1;
    for (int m = 1; m < pTables->nTxtMissilesSize && (nRetaliable < 0 || nOther < 0); m++) {
        const bool bFlag = (pTables->pTxtMissiles[m].aFlagBytes[1] & 2) != 0;
        if (bFlag && nRetaliable < 0) {
            nRetaliable = m;
        } else if (!bFlag && nOther < 0) {
            nOther = m;
        }
    }
    REQUIRE(nRetaliable > 0);
    REQUIRE(nOther > 0);
    auto Shoot = [&](int nMissile) {
        D2SkillArgStrc tArg;
        memset(&tArg, 0, sizeof(tArg));
        tArg.pOwner = t.pTarget;
        tArg.pMissile = t.pTarget;
        tArg.nMissileTxtNo = (eMissilesId)nMissile;
        tArg.nUnitX = X(t.Attacker());
        tArg.nUnitY = Y(t.Attacker());
        tArg.nSkillLevel = 1;
        return D2Game::MISSILES::Missiles::CreatingMissile(Game(), &tArg);
    };
    constexpr int kChillingArmor = 60;
    const int nBolt = SkillTxt(kChillingArmor)->srvmissile[1];
    REQUIRE(nBolt >= 0);
    D2UnitStrc * pIncoming = Shoot(nRetaliable);
    REQUIRE(pIncoming != nullptr);
    // The bolt is skills.txt Chilling Armor srvmissilea, launched from the armoured player.
    const std::set<std::pair<int, uint32_t>> tBefore = d2game_units::AllUnits();
    CHECK(SkItem::ItemEventLaunchMissileOnOwner(Game(), 0, t.Attacker(), pIncoming, nullptr, (eD2Skills)kChillingArmor, 5));
    int nBolts = 0;
    for (D2UnitStrc * p : d2game_units::UnitsOfType(UNIT_MISSILE)) {
        if (!tBefore.count(std::make_pair((int)UNIT_MISSILE, p->nUnitGUID)) && (int)p->nClassId == nBolt) {
            nBolts++;
        }
    }
    CHECK(nBolts == 1);
    D2UnitStrc * pPlain = Shoot(nOther);
    REQUIRE(pPlain != nullptr);
    CHECK_FALSE(SkItem::ItemEventLaunchMissileOnOwner(Game(), 0, t.Attacker(), pPlain, nullptr, (eD2Skills)kChillingArmor, 5));
}
