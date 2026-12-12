// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common stat lists, second round (Stats/StatsEx.cpp): the op formulas of CalcCombinedStatValue
// that read charstats.txt and the wearer's level, item lists made active and inactive on their
// wearer, resource caps, the query-mode reader, the damage getters, and a monster spawned in the
// shared game with a timed list that expires over frames. Values come from itemstatcost.txt and
// charstats.txt (1.13c/1.14d) worked through the decompiled code.
#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2StatListExStrc.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Monsters/Spawn.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace SE = D2Common::Stats::StatsEx;

namespace {

D2UnitStrc * NewUnit(eD2UnitType eType, int32_t nClass, uint32_t nGUID) {
    D2UnitStrc * pUnit = (D2UnitStrc *)calloc(1, sizeof(D2UnitStrc));
    pUnit->eUnitType = eType;
    pUnit->nClassId = nClass;
    pUnit->nUnitGUID = nGUID;
    SE::AllocStatListEx(pUnit, 0, nullptr, nullptr);
    return pUnit;
}

void FreeUnit(D2UnitStrc * pUnit) {
    SE::FreeStatListMemory(pUnit);
    free(pUnit);
}

D2StatListExStrc * Child(eD2UnitType eOwnerType) {
    return (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 0, eOwnerType, 1);
}

const int kSorceress = 1;

// A room of the shared game (Blood Moor, or the Rogue Encampment), as d2game_units does it.
struct World {
    ::SGAMEDATA * pGame = nullptr;
    D2RoomStrc * pRoom = nullptr;
    int nX = 0;
    int nY = 0;
};

World * GetWorld() {
    static World tWorld;
    static bool bTried = false;
    if (bTried) {
        return tWorld.pRoom ? &tWorld : nullptr;
    }
    bTried = true;
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    if (!pGame) {
        return nullptr;
    }
    D2Game::GAME::Level::EnsureDrlgActLoaded(pGame, 0);
    if (!pGame->pAct[0]) {
        return nullptr;
    }
    const eD2LevelId aLevels[2] = {LEVEL_BloodMoor, LEVEL_RogueEncampment};
    for (int i = 0; i < 2; i++) {
        int nX = 0;
        int nY = 0;
        D2RoomStrc * pRoom = D2Common::DUNGEON::Dungeon::SpawnUnit(pGame->pAct[0], aLevels[i], 0, &nX, &nY, 1);
        if (pRoom) {
            tWorld.pGame = pGame;
            tWorld.pRoom = pRoom;
            tWorld.nX = nX;
            tWorld.nY = nY;
            return &tWorld;
        }
    }
    return nullptr;
}

}  // namespace

// Ops 8 and 9 (CalcCombinedStatValue, 00193e18): energy and vitality that come from child lists
// (the combined value less the base) give a player maxmana by charstats.txt ManaPerMagic and
// maxhp/maxstamina by LifePerVitality/StaminaPerVitality, in fourths, << 6 into 256ths. Sorceress:
// ManaPerMagic 8, LifePerVitality 8, StaminaPerVitality 4 (2 mana, 2 life, 1 stamina a point).
TEST_CASE("d2common: a sorceress gains 2 mana, 2 life and 1 stamina per bonus point") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * sorc = NewUnit(UNIT_PLAYER, kSorceress, 1);
    SE::SetUnitStat(sorc, UNITSTAT_energy, 35, 0);
    SE::SetUnitStat(sorc, UNITSTAT_vitality, 10, 0);
    SE::SetUnitStat(sorc, UNITSTAT_maxmana, 50 << 8, 0);
    SE::SetUnitStat(sorc, UNITSTAT_maxhp, 40 << 8, 0);
    SE::SetUnitStat(sorc, UNITSTAT_maxstamina, 74 << 8, 0);
    // Base points give nothing here (charstats folds them into the base maxima at level-up).
    CHECK(SE::UnitsCalcCombinedStatValue(sorc, UNITSTAT_maxmana) == 50 << 8);
    CHECK(SE::UnitsCalcCombinedStatValue(sorc, UNITSTAT_maxhp) == 40 << 8);

    D2StatListExStrc * pBonus = Child(UNIT_PLAYER);
    SE::SetStatValue(pBonus, UNITSTAT_energy, 10, 0);
    SE::SetStatValue(pBonus, UNITSTAT_vitality, 6, 0);
    SE::AttachStatListToUnit(sorc, pBonus, 1);
    CHECK(SE::UnitsCalcCombinedStatValue(sorc, UNITSTAT_energy) == 45);
    CHECK(SE::UnitsCalcCombinedStatValue(sorc, UNITSTAT_maxmana) == (50 << 8) + (10 * 8 << 6));
    CHECK(SE::UnitsCalcCombinedStatValue(sorc, UNITSTAT_maxhp) == (40 << 8) + (6 * 8 << 6));
    CHECK(SE::UnitsCalcCombinedStatValue(sorc, UNITSTAT_maxstamina) == (74 << 8) + (6 * 4 << 6));
    CHECK(SE::GetMaxManaFromUnit(sorc) == (50 << 8) + (10 * 8 << 6));
    CHECK(SE::GetMaxLifeFromUnit(sorc) == (40 << 8) + (6 * 8 << 6));
    CHECK(SE::GetMaxStaminaFromUnit(sorc) == (74 << 8) + (6 * 4 << 6));

    // A monster has no charstats row: ops 8 and 9 do nothing for it.
    D2UnitStrc * mon = NewUnit(UNIT_MONSTER, 0, 2);
    SE::SetUnitStat(mon, UNITSTAT_maxmana, 50 << 8, 0);
    D2StatListExStrc * pMonBonus = Child(UNIT_MONSTER);
    SE::SetStatValue(pMonBonus, UNITSTAT_energy, 10, 0);
    SE::AttachStatListToUnit(mon, pMonBonus, 1);
    CHECK(SE::UnitsCalcCombinedStatValue(mon, UNITSTAT_maxmana) == 50 << 8);

    SE::RemoveAndRecalc(sorc, pBonus);
    SE::FreeStatList(&pBonus->sStatList);
    CHECK(SE::UnitsCalcCombinedStatValue(sorc, UNITSTAT_maxmana) == 50 << 8);
    SE::RemoveAndRecalc(mon, pMonBonus);
    SE::FreeStatList(&pMonBonus->sStatList);
    FreeUnit(mon);
    FreeUnit(sorc);
}

// Ops 4 and 5 read the level of the unit the item's list is attached to (itemstatcost.txt
// item_armor_perlevel 214: op 4; item_armorpercent_perlevel 215: op 5; both op param 3, op base
// level, op stat1 armorclass): level * value >> 3 defense, and that many percent of the item's own.
TEST_CASE("d2common: an item's defense per level follows its wearer once attached") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = NewUnit(UNIT_PLAYER, kSorceress, 1);
    SE::SetUnitStat(pl, UNITSTAT_level, 16, 0);
    D2UnitStrc * item = NewUnit(UNIT_ITEM, 0, 2);
    SE::SetUnitStat(item, UNITSTAT_armorclass, 100, 0);
    SE::SetUnitStat(item, UNITSTAT_item_armor_perlevel, 8, 0);
    SE::SetUnitStat(item, UNITSTAT_item_armorpercent_perlevel, 8, 0);
    CHECK(SE::UnitsCalcCombinedStatValue(item, UNITSTAT_armorclass) == 100);   // not worn

    SE::SetItemStatActive(pl, item, 1);
    CHECK(item->pStatsEx->sStatList.pUnitAttached == pl);
    // 100 + 16 * 8 >> 3 + 100 * (16 * 8 >> 3) / 100.
    CHECK(SE::UnitsCalcCombinedStatValue(item, UNITSTAT_armorclass) == 100 + 16 + 16);
    uint32_t bNotDynamic = 7;
    CHECK(SE::SeverItemGetOwner(item, &bNotDynamic) == pl);
    CHECK(bNotDynamic == 1);
    SE::RemoveFromOwnerAndRecalc(pl, item);
    FreeUnit(item);
    FreeUnit(pl);
}

// SetItemStatActive (001967a9): attaching sets the wearer; deactivating takes out only the damage-
// related stats (mindamage is damagerelated, strength is not), activating puts them back, and an
// item in a swap arm (bodyloc 11, 12) is detached entirely.
TEST_CASE("d2common: worn item stats switch on and off with SetItemStatActive") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = NewUnit(UNIT_PLAYER, kSorceress, 1);
    D2UnitStrc * item = NewUnit(UNIT_ITEM, 0, 2);
    D2UnitDataItemStrc tData;
    memset(&tData, 0, sizeof(tData));
    item->pUnitData.pUnitDataItem = &tData;
    SE::SetUnitStat(item, UNITSTAT_strength, 5, 0);
    SE::SetUnitStat(item, UNITSTAT_mindamage, 7, 0);

    SE::SetItemStatActive(pl, item, 1);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_strength, 0) == 5);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_mindamage, 0) == 7);
    CHECK(SE::GetMinDamageFromUnit(pl, 0) == 7);
    SE::SetItemStatActive(pl, item, 1);   // already active: unchanged
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_mindamage, 0) == 7);
    SE::SetItemStatActive(pl, item, 0);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_mindamage, 0) == 0);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_strength, 0) == 5);
    uint32_t bNotDynamic = 7;
    CHECK(SE::SeverItemGetOwner(item, &bNotDynamic) == pl);
    CHECK(bNotDynamic == 0);
    SE::SetItemStatActive(pl, item, 0);   // already inactive
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_mindamage, 0) == 0);
    SE::SetItemStatActive(pl, item, 1);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_mindamage, 0) == 7);

    tData.eBodyLoc = (eD2BodyLoc)11;   // the swap right arm
    SE::SetItemStatActive(pl, item, 1);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_strength, 0) == 0);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_mindamage, 0) == 0);
    CHECK(SE::SeverItemGetOwner(item, &bNotDynamic) == nullptr);
    CHECK(bNotDynamic == 0);

    SE::SetItemStatActive(nullptr, item, 1);
    SE::SetItemStatActive(pl, nullptr, 1);
    item->pUnitData.pUnitDataItem = nullptr;
    FreeUnit(item);
    FreeUnit(pl);
}

// ItemUpdateStatsAfterSocketing (001973b3) recomputes the op stats of by-time stats on the wearer
// (item_armor_bytime 268: op 6, op stat1 armorclass). A unit outside a game has no act, so op 6
// adds nothing and the wearer's defense stays its combined value; other wearers are ignored.
TEST_CASE("d2common: by-time stats recompute their op stat on the wearer") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = NewUnit(UNIT_PLAYER, kSorceress, 1);
    SE::SetUnitStat(pl, UNITSTAT_armorclass, 50, 0);
    D2UnitStrc * item = NewUnit(UNIT_ITEM, 0, 2);
    SE::SetUnitStat(item, UNITSTAT_item_armor_bytime, 0x123, 0);
    SE::SetUnitStat(item, UNITSTAT_strength, 2, 0);
    SE::ItemUpdateStatsAfterSocketing(pl, item);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_armorclass, 0) == 50);
    CHECK(SE::GetDefenseFromUnit(pl) == 50);
    D2UnitStrc * obj = NewUnit(UNIT_OBJECT, 0, 3);
    SE::ItemUpdateStatsAfterSocketing(obj, item);
    SE::ItemUpdateStatsAfterSocketing(pl, nullptr);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_armorclass, 0) == 50);
    FreeUnit(obj);
    FreeUnit(item);
    FreeUnit(pl);
}

// UpdateResourceStats (0019717a) lowers stamina, mana and life to their maxima, and leaves values
// at or below them.
TEST_CASE("d2common: resources above their maxima are cut back to them") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = NewUnit(UNIT_PLAYER, kSorceress, 1);
    SE::SetUnitStat(pl, UNITSTAT_maxstamina, 80 << 8, 0);
    SE::SetUnitStat(pl, UNITSTAT_maxmana, 50 << 8, 0);
    SE::SetUnitStat(pl, UNITSTAT_maxhp, 40 << 8, 0);
    SE::SetUnitStat(pl, UNITSTAT_stamina, 90 << 8, 0);
    SE::SetUnitStat(pl, UNITSTAT_mana, 70 << 8, 0);
    SE::SetUnitStat(pl, UNITSTAT_hitpoints, 30 << 8, 0);
    SE::UpdateResourceStats(pl);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_stamina, 0) == 80 << 8);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_mana, 0) == 50 << 8);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_hitpoints, 0) == 30 << 8);
    SE::SetUnitStat(pl, UNITSTAT_hitpoints, (40 << 8) + 1, 0);
    SE::UpdateResourceStats(pl);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_hitpoints, 0) == 40 << 8);
    SE::UpdateResourceStats(nullptr);
    FreeUnit(pl);
}

// UnitsGetStatValueByType (0016f6d8): mode 1 the base value, 2 the unchecked full value, others the
// current value; a child list shows in 2 and 3 but not in 1.
TEST_CASE("d2common: the stat reader by query mode and the damage getters") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * mon = NewUnit(UNIT_MONSTER, 0, 1);
    SE::SetUnitStat(mon, UNITSTAT_strength, 10, 0);
    D2StatListExStrc * pBonus = Child(UNIT_MONSTER);
    SE::SetStatValue(pBonus, UNITSTAT_strength, 4, 0);
    SE::SetStatValue(pBonus, UNITSTAT_maxdamage, 9, 0);
    SE::SetStatValue(pBonus, UNITSTAT_secondary_mindamage, 2, 0);
    SE::SetStatValue(pBonus, UNITSTAT_secondary_maxdamage, 6, 0);
    SE::SetStatValue(pBonus, UNITSTAT_item_throw_mindamage, 3, 0);
    SE::SetStatValue(pBonus, UNITSTAT_item_throw_maxdamage, 8, 0);
    SE::AttachStatListToUnit(mon, pBonus, 1);
    D2UnitStrc * p = mon;
    CHECK(SE::UnitsGetStatValueByType(UNITSTAT_strength, 1, 0, &p) == 10);
    CHECK(SE::UnitsGetStatValueByType(UNITSTAT_strength, 2, 0, &p) == 14);
    CHECK(SE::UnitsGetStatValueByType(UNITSTAT_strength, 0, 0, &p) == 14);
    CHECK(SE::UnitsGetStatValueByType((eD2UnitStat)-1, 0, 0, &p) == 0);
    CHECK(SE::UnitsGetStatValueByType(UNITSTAT_strength, 0, 0, nullptr) == 0);
    D2UnitStrc * pNull = nullptr;
    CHECK(SE::UnitsGetStatValueByType(UNITSTAT_strength, 0, 0, &pNull) == 0);

    CHECK(SE::GetMaxDamageFromUnit(mon, 0) == 9);
    CHECK(SE::GetMinDamageFromUnit(mon, 1) == 2);
    CHECK(SE::GetMaxDamageFromUnit(mon, 1) == 6);
    CHECK(SE::GetMinThrowDamageFromUnit(mon) == 3);
    CHECK(SE::GetMaxThrowDamageFromUnit(mon) == 8);
    CHECK(SE::GetMaxDamageFromUnit(nullptr, 0) == 0);
    CHECK(SE::GetMinDamageFromUnit(nullptr, 1) == 0);
    CHECK(SE::GetMaxThrowDamageFromUnit(nullptr) == 0);
    CHECK(SE::GetMinThrowDamageFromUnit(nullptr) == 0);
    CHECK(SE::GetDefenseFromUnit(nullptr) == 0);

    // CopyStatsToBuffer2 copies the full (combined) stats, at most the count asked for.
    D2StatStrc aStats[16];
    const int n = SE::CopyStatsToBuffer2(mon, aStats, 16);
    CHECK(n == 6);   // strength and the five damage stats
    CHECK(SE::CopyStatsToBuffer2(mon, aStats, 2) == 2);
    CHECK(SE::CopyStatsToBuffer2(nullptr, aStats, 2) == 0);

    SE::RemoveAndRecalc(mon, pBonus);
    SE::FreeStatList(&pBonus->sStatList);
    FreeUnit(mon);
}

// StatsGetAlignment (00196cac): players and monsters read the alignment stat of their alignment
// state list (0 without one); other unit types are always 2.
TEST_CASE("d2common: alignment comes from the alignment state list") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * mon = NewUnit(UNIT_MONSTER, 0, 1);
    CHECK(SE::StatsGetAlignment(mon) == 0);
    D2StatListExStrc * pAlign = Child(UNIT_MONSTER);
    SE::SetState(pAlign, STATE_alignment);
    SE::SetStatValue(pAlign, UNITSTAT_alignment, 1, 0);
    SE::AttachStatListToUnit(mon, pAlign, 1);
    CHECK(SE::StatsGetAlignment(mon) == 1);
    D2UnitStrc * obj = NewUnit(UNIT_OBJECT, 0, 2);
    CHECK(SE::StatsGetAlignment(obj) == 2);
    CHECK(SE::StatsGetAlignment(nullptr) == 0);
    SE::RemoveAndRecalc(mon, pAlign);
    SE::FreeStatList(&pAlign->sStatList);
    FreeUnit(obj);
    FreeUnit(mon);
}

// A monster spawned in the shared game: its life cap is its maxhp, UpdateResourceStats cuts raised
// hit points back to it, and a timed child list counts down one call a frame (frame 0) and is freed
// with its strength when it reaches 0.
TEST_CASE("d2common: a spawned monster's caps and an expiring list over frames") {
    ENGINE_TEST_REQUIRE_DATA();
    World * w = GetWorld();
    REQUIRE(w != nullptr);
    D2UnitStrc * mon = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, 0, w->nX, w->nY, 1);
    REQUIRE(mon != nullptr);
    const int nMaxHp = SE::GetUnitStat(mon, UNITSTAT_maxhp, 0);
    CHECK(SE::GetMaxLifeFromUnit(mon) == nMaxHp);
    CHECK(SE::StatsGetCurrentStat(mon, UNITSTAT_hitpoints, 0) == nMaxHp);
    SE::SetUnitStat(mon, UNITSTAT_hitpoints, nMaxHp + (5 << 8), 0);
    SE::UpdateResourceStats(mon);
    CHECK(SE::StatsGetCurrentStat(mon, UNITSTAT_hitpoints, 0) == nMaxHp);

    const int nStr = SE::StatsGetCurrentStat(mon, UNITSTAT_strength, 0);
    D2StatListExStrc * pTimed = Child(UNIT_MONSTER);
    SE::SetStatValue(pTimed, UNITSTAT_strength, 6, 0);
    SE::SetStatListTimeout(pTimed, 3);
    SE::AttachStatListToUnit(mon, pTimed, 1);
    CHECK(SE::StatsGetCurrentStat(mon, UNITSTAT_strength, 0) == nStr + 6);
    SE::RemoveStatListAfterTimeout(mon, 0);
    SE::RemoveStatListAfterTimeout(mon, 0);
    CHECK(SE::GetFullListPtr(pTimed) == 1);
    CHECK(SE::StatsGetCurrentStat(mon, UNITSTAT_strength, 0) == nStr + 6);
    SE::RemoveStatListAfterTimeout(mon, 0);   // freed here
    CHECK(SE::StatsGetCurrentStat(mon, UNITSTAT_strength, 0) == nStr);

    // By frame: a list timing out at frame 100 stays at 99 and goes at 100.
    D2StatListExStrc * pByFrame = Child(UNIT_MONSTER);
    SE::SetStatValue(pByFrame, UNITSTAT_strength, 2, 0);
    SE::SetStatListTimeout(pByFrame, 100);
    SE::AttachStatListToUnit(mon, pByFrame, 1);
    SE::RemoveStatListAfterTimeout(mon, 99);
    CHECK(SE::StatsGetCurrentStat(mon, UNITSTAT_strength, 0) == nStr + 2);
    SE::RemoveStatListAfterTimeout(mon, 100);
    CHECK(SE::StatsGetCurrentStat(mon, UNITSTAT_strength, 0) == nStr);
    SE::RemoveStatListAfterTimeout(nullptr, 100);

    D2Game::UNIT::SUnit::FreeServerUnit(w->pGame, mon);
}
