// Redivivus' own code, not recovered from any Blizzard binary.
//
// SkillItem's item event handlers (the itemstatcost.txt event functions run on a hit, a kill or a
// struck blow) on the inputs they refuse: no unit, no target, the wrong kind of target, a stat of 0
// on the item's owner (the stat is read as eSkill >> 16 with layer eSkill). Each refusal is FALSE and
// leaves the target's life and states as they were.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Game/Skills/SkillItem.h"

using namespace d2game_skills;

namespace classsk4 {

namespace SkItem = D2Game::SKILLS::SkillItem;

typedef BOOL(__fastcall * ItemEventFn)(::SGAMEDATA * pGame, uint32_t nUnitEvent, D2UnitStrc * pUnit, D2UnitStrc * pTarget, D2DamageStrc * pDamage, uint32_t eSkill, int32_t nSkillLvl);

struct EventFn {
    const char * szName;
    ItemEventFn pfn;
};

#define CLASSSK4_E(fn) {#fn, (ItemEventFn)SkItem::fn}

// Every event handler opens by refusing a null unit (`!pUnit` alone or with the target).
const EventFn kAll[] = {
    CLASSSK4_E(ItemEventPhysDamageOnAttacked), CLASSSK4_E(ItemEventLightningDamageOnAttacked),
    CLASSSK4_E(ItemEventFireDamageOnAttacked), CLASSSK4_E(ItemEventColdDamageWithFreezeLength),
    CLASSSK4_E(ItemEventKnockback), CLASSSK4_E(ItemEventChanceToFear), CLASSSK4_E(ItemEventChanceToDimVision),
    CLASSSK4_E(ItemEventDamageToMana), CLASSSK4_E(ItemEventFreezeTarget), CLASSSK4_E(ItemEventOpenWounds),
    CLASSSK4_E(ItemEventCrushingBlow), CLASSSK4_E(ItemEventReplenishManaFlat), CLASSSK4_E(ItemEventReplenishLifeFlat),
    CLASSSK4_E(ItemEventLifeDrainDemon), CLASSSK4_E(ItemEventSlowTarget), CLASSSK4_E(ItemEventCastOnAttack),
    CLASSSK4_E(ItemEventSkillOnGetHit), CLASSSK4_E(ItemEventCastOnDeath), CLASSSK4_E(ItemEventSetRestInPeace),
    CLASSSK4_E(ItemEventReviveMonster), CLASSSK4_E(ItemEventLaunchMissileOnOwner), CLASSSK4_E(ItemEventApplyFreezeDamage),
    CLASSSK4_E(ItemEventApplyHitDamage),
};

// Those that also refuse a null target (`!pUnit || !pTarget`, or the target-type test that reads
// NUM_UNITTYPE for none).
const EventFn kNeedTarget[] = {
    CLASSSK4_E(ItemEventPhysDamageOnAttacked), CLASSSK4_E(ItemEventLightningDamageOnAttacked),
    CLASSSK4_E(ItemEventFireDamageOnAttacked), CLASSSK4_E(ItemEventColdDamageWithFreezeLength),
    CLASSSK4_E(ItemEventKnockback), CLASSSK4_E(ItemEventChanceToFear), CLASSSK4_E(ItemEventChanceToDimVision),
    CLASSSK4_E(ItemEventFreezeTarget), CLASSSK4_E(ItemEventOpenWounds), CLASSSK4_E(ItemEventCrushingBlow),
    CLASSSK4_E(ItemEventReplenishManaFlat), CLASSSK4_E(ItemEventReplenishLifeFlat), CLASSSK4_E(ItemEventLifeDrainDemon),
    CLASSSK4_E(ItemEventSlowTarget), CLASSSK4_E(ItemEventSetRestInPeace), CLASSSK4_E(ItemEventReviveMonster),
    CLASSSK4_E(ItemEventLaunchMissileOnOwner), CLASSSK4_E(ItemEventApplyFreezeDamage), CLASSSK4_E(ItemEventApplyHitDamage),
};

// Those that, past the unit checks, give up when the owner's stat (eSkill >> 16, layer eSkill) is 0
// or below. The target is a skeleton (a monster, not undead-checked before the stat by these).
const EventFn kNeedStat[] = {
    CLASSSK4_E(ItemEventPhysDamageOnAttacked), CLASSSK4_E(ItemEventLightningDamageOnAttacked),
    CLASSSK4_E(ItemEventFireDamageOnAttacked), CLASSSK4_E(ItemEventColdDamageWithFreezeLength),
    CLASSSK4_E(ItemEventKnockback), CLASSSK4_E(ItemEventChanceToDimVision), CLASSSK4_E(ItemEventFreezeTarget),
    CLASSSK4_E(ItemEventOpenWounds), CLASSSK4_E(ItemEventCrushingBlow), CLASSSK4_E(ItemEventReplenishManaFlat),
    CLASSSK4_E(ItemEventReplenishLifeFlat), CLASSSK4_E(ItemEventSlowTarget), CLASSSK4_E(ItemEventCastOnAttack),
    CLASSSK4_E(ItemEventSkillOnGetHit), CLASSSK4_E(ItemEventCastOnDeath),
};

#undef CLASSSK4_E

struct Snapshot {
    int32_t nHp = 0;
    std::vector<bool> aStates;
    explicit Snapshot(D2UnitStrc * p) : nHp(Stat(p, UNITSTAT_hitpoints)), aStates(States(p)) {}
    bool Same(D2UnitStrc * p) const { return nHp == Stat(p, UNITSTAT_hitpoints) && aStates == States(p); }
};

// A stat the fixture player does not have: the event reads it as 0.
constexpr uint32_t kZeroStat = (uint32_t)UNITSTAT_item_openwounds << 16;

}  // namespace classsk4

using namespace classsk4;

TEST_CASE("classsk4: the item event handlers refuse a missing unit or target") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "Sk4EvGuard");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pMonster = SpawnNear(pUnit, 0, 2, 0);
    REQUIRE(pMonster != nullptr);
    D2DamageStrc tDamage;
    memset(&tDamage, 0, sizeof(tDamage));
    const Snapshot tBefore(pMonster);
    for (const EventFn & e : kAll) {
        CAPTURE(e.szName);
        CHECK_FALSE(e.pfn(Game(), 0, nullptr, pMonster, &tDamage, kZeroStat, 1));
    }
    for (const EventFn & e : kNeedTarget) {
        CAPTURE(e.szName);
        CHECK_FALSE(e.pfn(Game(), 0, pUnit, nullptr, &tDamage, kZeroStat, 1));
    }
    CHECK(tBefore.Same(pMonster));
    tPlayer.Reset();
}

TEST_CASE("classsk4: the item event handlers do nothing while the owner's stat is 0") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "Sk4EvZero");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pMonster = SpawnNear(pUnit, 0, 2, 0);
    REQUIRE(pMonster != nullptr);
    REQUIRE(Stat(pUnit, UNITSTAT_item_openwounds) == 0);
    D2DamageStrc tDamage;
    memset(&tDamage, 0, sizeof(tDamage));
    tDamage.dwPhysDamage = 50 << 8;
    const Snapshot tBefore(pMonster);
    const int32_t nMana = Stat(pUnit, UNITSTAT_mana);
    const int32_t nHp = Stat(pUnit, UNITSTAT_hitpoints);
    const UnitSet tUnits = d2game_units::AllUnits();
    for (const EventFn & e : kNeedStat) {
        CAPTURE(e.szName);
        CHECK_FALSE(e.pfn(Game(), 0, pUnit, pMonster, &tDamage, kZeroStat, 1));
    }
    CHECK(tBefore.Same(pMonster));
    CHECK(Stat(pUnit, UNITSTAT_mana) == nMana);
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == nHp);
    CHECK(d2game_units::AllUnits() == tUnits);
    CHECK(tDamage.dwPhysDamage == (50 << 8));
    tPlayer.Reset();
}

TEST_CASE("classsk4: the item event handlers refuse the wrong kind of unit or target") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "Sk4EvKind");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pMonster = SpawnNear(pUnit, 0, 2, 0);
    REQUIRE(pMonster != nullptr);
    D2UnitStrc * pItem = DropNear(pUnit, "hax", -2, 0);
    REQUIRE(pItem != nullptr);
    D2DamageStrc tDamage;
    memset(&tDamage, 0, sizeof(tDamage));
    // A stat the player does have, so only the kind of unit decides.
    const uint32_t kStr = (uint32_t)UNITSTAT_strength << 16;
    REQUIRE(Stat(pUnit, UNITSTAT_strength) > 0);
    const Snapshot tMonster(pMonster);
    const Snapshot tPlayerBefore(pUnit);

    // Fear and dim vision only touch a monster target (a player is refused).
    CHECK_FALSE(SkItem::ItemEventChanceToFear(Game(), 0, pMonster, pUnit, &tDamage, kStr, 1));
    CHECK_FALSE(SkItem::ItemEventChanceToDimVision(Game(), 0, pMonster, pUnit, &tDamage, kStr, 1));
    // Damage to mana and the flat mana after a kill are for a player owner only.
    CHECK_FALSE(SkItem::ItemEventDamageToMana(Game(), 0, pMonster, pUnit, &tDamage, kStr, 1));
    CHECK_FALSE(SkItem::ItemEventReplenishManaFlat(Game(), 0, pMonster, pUnit, &tDamage, kStr, 1));
    // Damage to mana needs the damage record.
    CHECK_FALSE(SkItem::ItemEventDamageToMana(Game(), 0, pUnit, pMonster, nullptr, kStr, 1));
    // Knockback needs the damage record too.
    CHECK_FALSE(SkItem::ItemEventKnockback(Game(), 0, pUnit, pMonster, nullptr, kStr, 1));
    // The demon drain refuses a skeleton (monstats: not a demon).
    CHECK_FALSE(SkItem::ItemEventLifeDrainDemon(Game(), 0, pUnit, pMonster, &tDamage, kStr, 1));
    // Reanimate takes a monster corpse only.
    CHECK_FALSE(SkItem::ItemEventReviveMonster(Game(), 0, pUnit, pItem, &tDamage, kStr, 1));
    // The missile back at the owner needs a target with an owner (a free skeleton has none).
    CHECK_FALSE(SkItem::ItemEventLaunchMissileOnOwner(Game(), 0, pUnit, pMonster, &tDamage, kStr, 1));
    // The skill-damage events strike a player or a monster, not an item.
    CHECK_FALSE(SkItem::ItemEventApplyFreezeDamage(Game(), 0, pUnit, pItem, &tDamage, kStr, 1));
    CHECK_FALSE(SkItem::ItemEventApplyHitDamage(Game(), 0, pUnit, pItem, &tDamage, kStr, 1));
    // The attacker-takes-damage events need a target that can be hit (unit flag bit 2).
    const uint32_t nFlags = pMonster->eUnitFlags;
    pMonster->eUnitFlags &= ~(uint32_t)4;
    CHECK_FALSE(SkItem::ItemEventPhysDamageOnAttacked(Game(), 0, pUnit, pMonster, &tDamage, kStr, 1));
    CHECK_FALSE(SkItem::ItemEventLightningDamageOnAttacked(Game(), 0, pUnit, pMonster, &tDamage, kStr, 1));
    CHECK_FALSE(SkItem::ItemEventFireDamageOnAttacked(Game(), 0, pUnit, pMonster, &tDamage, kStr, 1));
    CHECK_FALSE(SkItem::ItemEventColdDamageWithFreezeLength(Game(), 0, pUnit, pMonster, &tDamage, kStr, 1));
    pMonster->eUnitFlags = nFlags;

    CHECK(tMonster.Same(pMonster));
    CHECK(tPlayerBefore.Same(pUnit));
    tPlayer.Reset();
}
