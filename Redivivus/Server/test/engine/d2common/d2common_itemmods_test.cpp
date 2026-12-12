// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's item modifiers (Items/ItemMods.cpp), first part: the packed-value helpers (skill and
// level, charges, chance, skill tab, by-time), the seed rolls, and the expansion property pipeline
// (ApplyPropertyToUnitStatsExpansion and its func handlers) on items built here. Rows and columns
// are 1.13c/1.14d properties.txt, items.txt, itemstatcost.txt and skills.txt; rolls are worked
// with the game's LCG (seed * 0x6AC690C5 + carry).
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Items/ItemMods.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

// 0065c5d0, defined in ItemMods.cpp but not in its header.
namespace D2Common::ITEMS::ItemMods {
int GetPropertiesTxtCount();
}

namespace IM = D2Common::ITEMS::ItemMods;
namespace CItems = D2Common::ITEMS::Items;
namespace SE = D2Common::Stats::StatsEx;

namespace {

uint32_t Code(char a, char b, char c, char d) {
    return (uint32_t)(uint8_t)a | (uint32_t)(uint8_t)b << 8 | (uint32_t)(uint8_t)c << 16 | (uint32_t)(uint8_t)d << 24;
}

// items.txt rows: hand axe 3-6; two-handed sword 2-9 / 8-17 (1x4, gemsockets 3); javelin 1-5,
// thrown 6-14; buckler ac 4-6; cap; ring (1x1, no sockets); battle staff 2h 6-13.
const uint32_t kHandAxe = Code('h', 'a', 'x', ' ');
const uint32_t kTwoHander = Code('2', 'h', 's', ' ');
const uint32_t kJavelin = Code('j', 'a', 'v', ' ');
const uint32_t kBuckler = Code('b', 'u', 'c', ' ');
const uint32_t kCap = Code('c', 'a', 'p', ' ');
const uint32_t kRing = Code('r', 'i', 'n', ' ');
const uint32_t kThrowingKnife = Code('t', 'k', 'f', ' ');
const uint32_t kBattleStaff = Code('b', 's', 't', ' ');

const int kExpansion = 101;  // item version of an expansion item; 0 is classic
const uint32_t kModFlags = 0x40;  // the item-mod stat list the affixes write to

// skills.txt: Teleport (54) reqlevel 18, Frost Nova (44) reqlevel 6; class skills maxlvl 20.
const int kTeleport = 54;
const int kFrostNova = 44;

// The game's seed step (D2_SeedRoll): the next low word of low * 0x6AC690C5 + high.
struct RefSeed {
    uint32_t lo;
    uint32_t hi;
    uint32_t Roll() {
        uint64_t n = (uint64_t)lo * 0x6ac690c5u + hi;
        hi = (uint32_t)(n >> 32);
        lo = (uint32_t)n;
        return lo;
    }
};

struct TestItem {
    D2UnitStrc u;
    D2StaticPathStrc path;
};

D2UnitStrc * NewItem(uint32_t nCode, uint32_t nGuid, int nVersion = kExpansion, int nLevel = 1,
                     uint32_t nSeedLo = 1, eD2ItemQuality eQuality = QUALITY_NORMAL) {
    TestItem * t = (TestItem *)calloc(1, sizeof(TestItem));
    t->u.eUnitType = UNIT_ITEM;
    t->u.nClassId = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nCode);
    t->u.nUnitGUID = nGuid;
    t->u.pPath.pStaticPath = &t->path;
    CItems::CreateDataItem(nullptr, &t->u);
    CItems::SetItemQuality(&t->u, eQuality);
    CItems::SetItemDataItemVersion(&t->u, (int16_t)nVersion);
    CItems::SetItemDataItemLevel(&t->u, nLevel);
    t->u.pUnitData.pUnitDataItem->sSeed.nSeedLow = nSeedLo;
    t->u.pUnitData.pUnitDataItem->sSeed.nSeedHigh = 0;
    SE::AllocStatListEx(&t->u, 0, nullptr, nullptr);
    return &t->u;
}

void FreeItem(D2UnitStrc * pItem) {
    SE::FreeStatListMemory(pItem);
    CItems::Free(nullptr, pItem);
    free(pItem);
}

// The value a stat has in the item's mod list (flag 0x40), as the affix wrote it.
int32_t Mod(D2UnitStrc * pUnit, eD2UnitStat eStat, uint32_t nLayer = 0) {
    D2StatListExStrc * pList = SE::GetStatListByStateOrFlagsIfNotExists(pUnit, STATE_none, kModFlags);
    return pList ? SE::GetBaseStatValue(pList, eStat, nLayer) : 0;
}

// The item's own (root) value.
int32_t Root(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return SE::GetBaseStatValue(pUnit->pStatsEx, eStat, 0);
}

D2SetsTxtFStrc Prop(int nCode, int nParam, int nMin, int nMax) {
    D2SetsTxtFStrc p;
    p.fcode = nCode;
    p.fparam = nParam;
    p.fmin = nMin;
    p.fmax = nMax;
    return p;
}

void Apply(D2UnitStrc * pItem, D2SetsTxtFStrc p) {
    IM::ApplyPropertyToUnitStatsExpansion(0, nullptr, pItem, nullptr, 0, 0, &p, 0, kModFlags, nullptr);
}

}  // namespace

// --- packed values (no tables) ---

// 0016ab58 / PackSkillAndLevel: skill in bits 0-8, level in the next five.
TEST_CASE("d2common: skill and level pack and unpack round trip") {
    uint32_t nSkill = 0;
    uint32_t nLevel = 0;
    const int32_t nPacked = IM::PackSkillAndLevel(kTeleport, 3);
    CHECK(nPacked == 3 * 512 + 54);
    IM::UnpackSkillAndLevel((uint32_t)nPacked, &nSkill, &nLevel);
    CHECK(nSkill == 54u);
    CHECK(nLevel == 3u);
    // The level field is five bits: 40 reads back as 40 & 31.
    IM::UnpackSkillAndLevel(511u | (40u << 9), &nSkill, &nLevel);
    CHECK(nSkill == 511u);
    CHECK(nLevel == 8u);
}

// 0016ab78: skill 0-8, level 9-13, charges 14-21, max charges 22-29.
TEST_CASE("d2common: a charged skill value unpacks into skill, level, charges and max") {
    uint32_t a = 0;
    uint32_t b = 0;
    uint32_t c = 0;
    uint32_t d = 0;
    IM::UnpackChargedSkill(54u | (3u << 9) | (20u << 14) | (25u << 22), &a, &b, &c, &d);
    CHECK(a == 54u);
    CHECK(b == 3u);
    CHECK(c == 20u);
    CHECK(d == 25u);
    IM::UnpackChargedSkill(0xffffffffu, &a, &b, &c, &d);
    CHECK(a == 0x1ffu);
    CHECK(b == 0x1fu);
    CHECK(c == 0xffu);
    CHECK(d == 0xffu);
}

// 0016aef3 / PackSkillLevelChance: chance in bits 14-20 above skill and level.
TEST_CASE("d2common: skill, level and chance pack and unpack round trip") {
    uint32_t nSkill = 0;
    uint32_t nLevel = 0;
    uint32_t nChance = 0;
    const int32_t nPacked = IM::PackSkillLevelChance(kFrostNova, 5, 10);
    CHECK(nPacked == (10 * 32 + 5) * 512 + 44);
    IM::UnpackSkillLevelChance((uint32_t)nPacked, &nSkill, &nLevel, &nChance);
    CHECK(nSkill == 44u);
    CHECK(nLevel == 5u);
    CHECK(nChance == 10u);
    // The chance field is seven bits.
    IM::UnpackSkillLevelChance(200u << 14, &nSkill, &nLevel, &nChance);
    CHECK(nChance == (200u & 0x7f));
}

// 0016af22 / GetQualityField3: class * 3 + tab in five bits, levels in the next five.
TEST_CASE("d2common: skill tab values pack class, tab and levels") {
    uint32_t nClass = 9;
    uint32_t nTab = 9;
    uint32_t nLevels = 9;
    const int32_t nPacked = IM::GetQualityField3(1, 2, 3);  // sorceress, third tab, +3
    CHECK(nPacked == 3 * 32 + 1 * 3 + 2);
    IM::UnpackSkillTab(nPacked, &nClass, &nTab, &nLevels);
    CHECK(nClass == 1u);
    CHECK(nTab == 2u);
    CHECK(nLevels == 3u);
    IM::UnpackSkillTab(IM::GetQualityField3(6, 0, 1), &nClass, &nTab, &nLevels);  // assassin
    CHECK(nClass == 6u);
    CHECK(nTab == 0u);
    CHECK(nLevels == 1u);
}

// 0016ae37: period (2 bits), min + 256 and max + 256 (10 bits each). The value is max at the
// period's own angle (period * 90) and falls linearly to min 180 degrees away, the angle rounded
// to 15 degrees and folded past 180.
TEST_CASE("d2common: by-time stats peak in their own period and bottom out opposite") {
    const int nPacked = 0 | ((-10 + 256) << 2) | ((50 + 256) << 12);
    uint32_t nPeriod = 9;
    int nMin = 0;
    int nMax = 0;
    CHECK(IM::GetByTimeAdjustment(nPacked, 0, 0, &nPeriod, &nMin, &nMax) == 50);
    CHECK(nPeriod == 0u);
    CHECK(nMin == -10);
    CHECK(nMax == 50);
    CHECK(IM::GetByTimeAdjustment(nPacked, 0, 180, nullptr, nullptr, nullptr) == -10);
    CHECK(IM::GetByTimeAdjustment(nPacked, 0, 90, nullptr, nullptr, nullptr) == 20);
    CHECK(IM::GetByTimeAdjustment(nPacked, 0, 270, nullptr, nullptr, nullptr) == 20);  // folds to 90
    CHECK(IM::GetByTimeAdjustment(nPacked, 0, -7, nullptr, nullptr, nullptr) == 50);   // |-7| rounds to 0
    CHECK(IM::GetByTimeAdjustment(nPacked, 0, 52, nullptr, nullptr, nullptr) == 35);   // 59/15*15 = 45
    // Past 359 the angle clamps to 359, one degree short of a full turn: 60 * 1 / 180 = 0.
    CHECK(IM::GetByTimeAdjustment(nPacked, 0, 400, nullptr, nullptr, nullptr) == 50);
    // Period 2 peaks at 180.
    const int nNight = 2 | (256 << 2) | ((100 + 256) << 12);
    CHECK(IM::GetByTimeAdjustment(nNight, 0, 180, &nPeriod, nullptr, nullptr) == 100);
    CHECK(nPeriod == 2u);
    CHECK(IM::GetByTimeAdjustment(nNight, 0, 0, nullptr, nullptr, nullptr) == 0);
}

// 0016be85 on a unit that is not an item: it rolls from the unit's own seed, inclusive.
TEST_CASE("d2common: RollRandomValue rolls a non-item unit's own seed over an inclusive range") {
    D2cTestUnit * t = D2cMakeUnit(UNIT_MONSTER);
    t->u.sSeed.nSeedLow = 12345;
    t->u.sSeed.nSeedHigh = 0;
    // Equal bounds: no roll, the seed is untouched.
    CHECK(IM::RollRandomValue(&t->u, 7, 7) == 7);
    uint32_t nLo = t->u.sSeed.nSeedLow;
    CHECK(nLo == 12345u);

    RefSeed ref = {12345, 0};
    const int32_t nExpected = 5 + (int32_t)(ref.Roll() % 3);
    CHECK(IM::RollRandomValue(&t->u, 7, 5) == nExpected);  // reversed bounds swap
    nLo = t->u.sSeed.nSeedLow;
    CHECK(nLo == ref.lo);
    for (int i = 0; i < 50; i++) {
        const int32_t v = IM::RollRandomValue(&t->u, 1, 4);
        CHECK(v == 1 + (int32_t)(ref.Roll() & 3));
    }
    free(t);
}

// --- the expansion property pipeline ---

// properties.txt row 7 (str): func1 1 (AddStatEnhancedIfItem), stat1 strength.
TEST_CASE("d2common: an expansion property adds its fixed value to the item's mod list") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7001);
    Apply(axe, Prop(7, 0, 5, 5));
    CHECK(Mod(axe, UNITSTAT_strength) == 5);
    Apply(axe, Prop(7, 0, 3, 3));
    CHECK(Mod(axe, UNITSTAT_strength) == 8);
    // The mod list is active on the item, so the item's own total carries it.
    CHECK(SE::StatsGetCurrentStat(axe, UNITSTAT_strength, 0) == 8);
    // A code past properties.txt or negative does nothing.
    Apply(axe, Prop(100000, 0, 5, 5));
    Apply(axe, Prop(-1, 0, 5, 5));
    CHECK(Mod(axe, UNITSTAT_strength) == 8);
    // Row 13 (hp) writes maxhp, which itemstatcost.txt shifts by 8 (ValShift).
    Apply(axe, Prop(13, 0, 10, 10));
    CHECK(Mod(axe, UNITSTAT_maxhp) == 10 << 8);
    FreeItem(axe);
}

// properties.txt row 41 (res-all): func 1 on fireresist, then func 3 (keep the first roll) on
// light, cold and poison: one roll, min + roll % (max - min + 1), shared by all four.
TEST_CASE("d2common: all resistances roll once and share the roll") {
    ENGINE_TEST_REQUIRE_DATA();
    for (uint32_t nSeed = 1; nSeed <= 6; nSeed++) {
        CAPTURE(nSeed);
        D2UnitStrc * axe = NewItem(kHandAxe, 7002, kExpansion, 1, nSeed * 7919);
        RefSeed ref = {nSeed * 7919, 0};
        const int32_t nExpected = 10 + (int32_t)(ref.Roll() % 11);
        Apply(axe, Prop(41, 0, 10, 20));
        CHECK(Mod(axe, UNITSTAT_fireresist) == nExpected);
        CHECK(Mod(axe, UNITSTAT_lightresist) == nExpected);
        CHECK(Mod(axe, UNITSTAT_coldresist) == nExpected);
        CHECK(Mod(axe, UNITSTAT_poisonresist) == nExpected);
        FreeItem(axe);
    }
}

// properties.txt row 27 (dmg-min): func 5, AddMinDamage (0016c492). One-hand min damage goes to
// mindamage, two-hand to secondary_mindamage, throwables also to item_throw_mindamage; a
// non-weapon takes all three. A negative roll is clamped so base + roll stays at least 1.
TEST_CASE("d2common: min damage goes to the hands and throw the base item has") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7003);
    Apply(axe, Prop(27, 0, 4, 4));
    CHECK(Mod(axe, UNITSTAT_mindamage) == 4);
    CHECK(Mod(axe, UNITSTAT_secondary_mindamage) == 0);
    CHECK(Mod(axe, UNITSTAT_item_throw_mindamage) == 0);
    FreeItem(axe);

    D2UnitStrc * sword = NewItem(kTwoHander, 7004);
    Apply(sword, Prop(27, 0, 4, 4));
    CHECK(Mod(sword, UNITSTAT_mindamage) == 4);
    CHECK(Mod(sword, UNITSTAT_secondary_mindamage) == 4);
    CHECK(Mod(sword, UNITSTAT_item_throw_mindamage) == 0);
    FreeItem(sword);

    D2UnitStrc * jav = NewItem(kJavelin, 7005);
    Apply(jav, Prop(27, 0, 4, 4));
    CHECK(Mod(jav, UNITSTAT_mindamage) == 4);
    CHECK(Mod(jav, UNITSTAT_secondary_mindamage) == 0);
    CHECK(Mod(jav, UNITSTAT_item_throw_mindamage) == 4);
    FreeItem(jav);

    D2UnitStrc * cap = NewItem(kCap, 7006);
    Apply(cap, Prop(27, 0, 4, 4));
    CHECK(Mod(cap, UNITSTAT_mindamage) == 4);
    CHECK(Mod(cap, UNITSTAT_secondary_mindamage) == 4);
    CHECK(Mod(cap, UNITSTAT_item_throw_mindamage) == 4);
    FreeItem(cap);

    // Hand axe min 3: -5 would leave -2, so the mod is 1 - 3 = -2 and the axe keeps 1.
    D2UnitStrc * axe2 = NewItem(kHandAxe, 7007);
    Apply(axe2, Prop(27, 0, -5, -5));
    CHECK(Mod(axe2, UNITSTAT_mindamage) == -2);
    FreeItem(axe2);
}

// properties.txt row 28 (dmg-max): func 6, AddMaxDamage (0016c672); the clamp keeps base + roll
// at 0 or more.
TEST_CASE("d2common: max damage goes to both hands of a two-hander and clamps at zero") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * sword = NewItem(kTwoHander, 7008);
    Apply(sword, Prop(28, 0, 6, 6));
    CHECK(Mod(sword, UNITSTAT_maxdamage) == 6);
    CHECK(Mod(sword, UNITSTAT_secondary_maxdamage) == 6);
    CHECK(Mod(sword, UNITSTAT_item_throw_maxdamage) == 0);
    FreeItem(sword);

    D2UnitStrc * sword2 = NewItem(kTwoHander, 7009);
    Apply(sword2, Prop(28, 0, -20, -20));
    CHECK(Mod(sword2, UNITSTAT_maxdamage) == -9);
    CHECK(Mod(sword2, UNITSTAT_secondary_maxdamage) == -17);
    FreeItem(sword2);

    D2UnitStrc * jav = NewItem(kJavelin, 7010);
    Apply(jav, Prop(28, 0, -20, -20));
    CHECK(Mod(jav, UNITSTAT_maxdamage) == -5);
    CHECK(Mod(jav, UNITSTAT_item_throw_maxdamage) == -14);
    FreeItem(jav);
}

// properties.txt row 29 (dmg%): func 7, AddEnhancedDamage (0016c84c). It first writes the base
// damage from items.txt to the item, then adds the percent to both percent stats, unless the
// percent of the larger max damage rounds to nothing: then it adds 1 max damage instead.
TEST_CASE("d2common: enhanced damage seeds the base damage and adds both percents") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7011);
    Apply(axe, Prop(29, 0, 50, 50));
    CHECK(Root(axe, UNITSTAT_mindamage) == 3);
    CHECK(Root(axe, UNITSTAT_maxdamage) == 6);
    CHECK(Mod(axe, UNITSTAT_item_maxdamage_percent) == 50);
    CHECK(Mod(axe, UNITSTAT_item_mindamage_percent) == 50);
    CHECK(Mod(axe, UNITSTAT_maxdamage) == 0);
    FreeItem(axe);

    // 10% of 6 is 0: +1 max damage, no percent.
    D2UnitStrc * axe2 = NewItem(kHandAxe, 7012);
    Apply(axe2, Prop(29, 0, 10, 10));
    CHECK(Mod(axe2, UNITSTAT_item_maxdamage_percent) == 0);
    CHECK(Mod(axe2, UNITSTAT_maxdamage) == 1);
    FreeItem(axe2);

    // Two-hander: both hands' base damage.
    D2UnitStrc * sword = NewItem(kTwoHander, 7013);
    Apply(sword, Prop(29, 0, 30, 30));
    CHECK(Root(sword, UNITSTAT_mindamage) == 2);
    CHECK(Root(sword, UNITSTAT_maxdamage) == 9);
    CHECK(Root(sword, UNITSTAT_secondary_mindamage) == 8);
    CHECK(Root(sword, UNITSTAT_secondary_maxdamage) == 17);
    CHECK(Mod(sword, UNITSTAT_item_maxdamage_percent) == 30);
    FreeItem(sword);

    // Javelin: its throw damage as well.
    D2UnitStrc * jav = NewItem(kJavelin, 7014);
    Apply(jav, Prop(29, 0, 40, 40));
    CHECK(Root(jav, UNITSTAT_item_throw_mindamage) == 6);
    CHECK(Root(jav, UNITSTAT_item_throw_maxdamage) == 14);
    FreeItem(jav);
}

// On a unit that is not an item AddEnhancedDamage just writes the two percents.
TEST_CASE("d2common: enhanced damage on a monster writes only the percents") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * mon = D2cNewUnit(UNIT_MONSTER, 0, 7015);
    D2SetsTxtFStrc p = Prop(29, 0, 25, 25);
    CHECK(IM::AddEnhancedDamage(0, nullptr, mon, &p, 0, -1, 0, 0, 0, kModFlags, nullptr) == 1u);
    CHECK(Mod(mon, UNITSTAT_item_maxdamage_percent) == 25);
    CHECK(Mod(mon, UNITSTAT_item_mindamage_percent) == 25);
    CHECK(IM::AddEnhancedDamage(0, nullptr, mon, nullptr, 0, -1, 0, 0, 0, kModFlags, nullptr) == 0u);
    D2cFreeUnit(mon);
}

// properties.txt row 133 (sock): func 14, SetSockets (0016ce8c): at most min(6, width * height,
// the item's max sockets), at least 1. A two-handed sword holds 3 (items.txt gemsockets 3).
TEST_CASE("d2common: sockets clamp to the base item's limit") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * sword = NewItem(kTwoHander, 7016);
    Apply(sword, Prop(133, 0, 5, 5));
    CHECK(Root(sword, UNITSTAT_item_numsockets) == 3);
    CHECK(CItems::CheckItemFlag(sword, ITEMFLAG_SOCKETED, 0, (char *)"") != 0);
    FreeItem(sword);

    D2UnitStrc * sword2 = NewItem(kTwoHander, 7017);
    Apply(sword2, Prop(133, 0, 2, 2));
    CHECK(Root(sword2, UNITSTAT_item_numsockets) == 2);
    // A count of 0 falls back to the param.
    D2SetsTxtFStrc p = Prop(133, 1, 0, 0);
    CHECK(IM::SetSockets(0, nullptr, sword2, &p, 0, 194, 0, 0, 0, kModFlags, nullptr) == 1u);
    CHECK(Root(sword2, UNITSTAT_item_numsockets) == 1);
    FreeItem(sword2);

    // A ring has no sockets: nothing is written.
    D2UnitStrc * ring = NewItem(kRing, 7018);
    p = Prop(133, 0, 2, 2);
    CHECK(IM::SetSockets(0, nullptr, ring, &p, 0, 194, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(CItems::CheckItemFlag(ring, ITEMFLAG_SOCKETED, 0, (char *)"") == 0);
    CHECK(IM::SetSockets(0, nullptr, ring, nullptr, 0, 194, 0, 0, 0, kModFlags, nullptr) == 0u);
    FreeItem(ring);
}

// properties.txt row 242 (indestruct): func 20, stat item_indesctructible (152) = 1.
TEST_CASE("d2common: indestructible sets stat 152 on the item") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7019);
    Apply(axe, Prop(242, 0, 1, 1));
    CHECK(Mod(axe, UNITSTAT_item_indesctructible) == 1);
    D2cTestUnit * mon = D2cMakeUnit(UNIT_MONSTER);
    D2SetsTxtFStrc p = Prop(242, 0, 1, 1);
    CHECK(IM::SetIndestructible(0, nullptr, &mon->u, &p, 0, -1, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::SetIndestructible(0, nullptr, axe, nullptr, 0, -1, 0, 0, 0, kModFlags, nullptr) == 0u);
    free(mon);
    FreeItem(axe);
}

// properties.txt row 264 (ethereal): func 23, ApplyEthereal (0016d943) then ApplyEtherealBonus
// (0016b46a): weapon damage times 3/2, or armour class times 3/2; only for items with durability.
TEST_CASE("d2common: ethereal raises damage or defense by half on items with durability") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7020);
    SE::SetUnitStat(axe, UNITSTAT_mindamage, 3, 0);
    SE::SetUnitStat(axe, UNITSTAT_maxdamage, 6, 0);
    SE::SetUnitStat(axe, UNITSTAT_maxdurability, 28, 0);
    Apply(axe, Prop(264, 0, 0, 0));
    CHECK(CItems::CheckItemFlag(axe, ITEMFLAG_ETHEREAL, 0, (char *)"") != 0);
    CHECK(Root(axe, UNITSTAT_mindamage) == 4);
    CHECK(Root(axe, UNITSTAT_maxdamage) == 9);
    // Already ethereal: no second bonus.
    D2SetsTxtFStrc p = Prop(264, 0, 0, 0);
    CHECK(IM::ApplyEthereal(0, nullptr, axe, &p, 0, -1, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(Root(axe, UNITSTAT_maxdamage) == 9);
    FreeItem(axe);

    D2UnitStrc * buc = NewItem(kBuckler, 7021);
    SE::SetUnitStat(buc, UNITSTAT_armorclass, 5, 0);
    SE::SetUnitStat(buc, UNITSTAT_maxdurability, 12, 0);
    CHECK(IM::ApplyEthereal(0, nullptr, buc, &p, 0, -1, 0, 0, 0, kModFlags, nullptr) == 1u);
    CHECK(Root(buc, UNITSTAT_armorclass) == 7);
    FreeItem(buc);

    // items.txt nodurability: a ring never turns ethereal.
    D2UnitStrc * ring = NewItem(kRing, 7022);
    CHECK(IM::ApplyEthereal(0, nullptr, ring, &p, 0, -1, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(CItems::CheckItemFlag(ring, ITEMFLAG_ETHEREAL, 0, (char *)"") == 0);
    FreeItem(ring);
}

// properties.txt row 243 (charged): func 19, AddSkillCharges (0016cfae), stat 204 keyed by
// skill << 6 | level (nChargedSkillLevelBits 6). Charges start at max / 8 + 1 + roll % (max -
// max / 8); FindChargedSkill and SetChargedSkillCharges read and write that key.
TEST_CASE("d2common: charged skills roll their charges and can be found and recharged") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * staff = NewItem(kHandAxe, 7023, kExpansion, 30, 4242);
    RefSeed ref = {4242, 0};
    const int nCharges = (int)(ref.Roll() % (20 - 2)) + 2 + 1;
    Apply(staff, Prop(243, kTeleport, 20, 3));
    const int nLayer = (kTeleport << 6) + 3;
    CHECK(Mod(staff, UNITSTAT_item_charged_skill, nLayer) == (20 << 8) + nCharges);

    int32_t nFound = -1;
    D2StatListExStrc * pList = nullptr;
    CHECK(IM::FindChargedSkill(staff, kTeleport, 3, &nFound, &pList) == 1);
    CHECK(nFound == nCharges);
    CHECK(pList == SE::GetStatListByStateOrFlagsIfNotExists(staff, STATE_none, kModFlags));
    // Another level, an unknown skill, a level outside 1..63: not found, outputs cleared.
    CHECK(IM::FindChargedSkill(staff, kTeleport, 4, &nFound, &pList) == 0);
    CHECK(nFound == 0);
    CHECK(pList == nullptr);
    CHECK(IM::FindChargedSkill(staff, 100000, 3, &nFound, nullptr) == 0);
    CHECK(IM::FindChargedSkill(staff, kTeleport, 0, nullptr, nullptr) == 0);
    CHECK(IM::FindChargedSkill(staff, kTeleport, 64, nullptr, nullptr) == 0);
    CHECK(IM::FindChargedSkill(nullptr, kTeleport, 3, &nFound, nullptr) == 0);

    // Recharging clamps to 0..max.
    CHECK(IM::SetChargedSkillCharges(staff, kTeleport, 3, 100) == 1);
    CHECK(Mod(staff, UNITSTAT_item_charged_skill, nLayer) == (20 << 8) + 20);
    CHECK(IM::SetChargedSkillCharges(staff, kTeleport, 3, (uint32_t)-5) == 1);
    IM::FindChargedSkill(staff, kTeleport, 3, &nFound, nullptr);
    CHECK(nFound == 0);
    CHECK(IM::SetChargedSkillCharges(staff, kTeleport, 3, 7) == 1);
    IM::FindChargedSkill(staff, kTeleport, 3, &nFound, nullptr);
    CHECK(nFound == 7);
    CHECK(IM::SetChargedSkillCharges(staff, kFrostNova, 3, 7) == 0);
    D2cTestUnit * mon = D2cMakeUnit(UNIT_MONSTER);
    CHECK(IM::SetChargedSkillCharges(&mon->u, kTeleport, 3, 7) == 0);
    free(mon);
    FreeItem(staff);
}

// AddSkillCharges' level and charge formulas: level 0 is (ilvl - reqlevel) / 4 + 1, a negative
// level -n is (ilvl - req) / ((99 - req) / n), charges 0 mean 5 and -n mean n + n * level / 8.
TEST_CASE("d2common: charged skill levels and charges follow the item level") {
    ENGINE_TEST_REQUIRE_DATA();
    // Teleport (req 18) at ilvl 30, level 0: (30 - 18) / 4 + 1 = 4; charges 0: 5.
    D2UnitStrc * a = NewItem(kHandAxe, 7024, kExpansion, 30, 77);
    D2SetsTxtFStrc p = Prop(243, kTeleport, 0, 0);
    CHECK(IM::AddSkillCharges(0, nullptr, a, &p, 0, 204, 0, 0, 0, kModFlags, nullptr) == 5u);
    RefSeed ref = {77, 0};
    CHECK(Mod(a, UNITSTAT_item_charged_skill, (kTeleport << 6) + 4) == (5 << 8) + (int)(ref.Roll() % 5) + 1);
    FreeItem(a);

    // ilvl 98, level -2: (99 - 18) / 2 = 40, (98 - 18) / 40 = 2; charges -10: 10 + 10 * 2 / 8 = 12.
    D2UnitStrc * b = NewItem(kHandAxe, 7025, kExpansion, 98, 78);
    p = Prop(243, kTeleport, -10, -2);
    CHECK(IM::AddSkillCharges(0, nullptr, b, &p, 0, 204, 0, 0, 0, kModFlags, nullptr) == 12u);
    RefSeed ref2 = {78, 0};
    CHECK(Mod(b, UNITSTAT_item_charged_skill, (kTeleport << 6) + 2) == (12 << 8) + (int)(ref2.Roll() % 11) + 1 + 1);
    // Charges above 255 clamp to 255.
    p = Prop(243, kFrostNova, 300, 1);
    CHECK(IM::AddSkillCharges(0, nullptr, b, &p, 0, 204, 0, 0, 0, kModFlags, nullptr) == 255u);
    // Bad skill, null property, non-item: nothing.
    p = Prop(243, 100000, 5, 1);
    CHECK(IM::AddSkillCharges(0, nullptr, b, &p, 0, 204, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddSkillCharges(0, nullptr, b, nullptr, 0, 204, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddSkillCharges(0, nullptr, nullptr, &p, 0, 204, 0, 0, 0, kModFlags, nullptr) == 0u);
    FreeItem(b);
}

// properties.txt rows 126-128 and 258-260 (hit-skill etc.): func 11, AddSkillOnEvent (0016ccfb):
// layer skill << 6 | level, value the chance (5 when not positive), no roll.
TEST_CASE("d2common: skill-on-event properties store the chance under skill and level") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7026, kExpansion, 30);
    Apply(axe, Prop(126, kFrostNova, 10, 3));
    CHECK(Mod(axe, UNITSTAT_item_skillonattack, (kFrostNova << 6) + 3) == 10);
    // Level 0 from ilvl: (30 - 6) / 4 + 1 = 7; chance 0 means 5.
    Apply(axe, Prop(128, kFrostNova, 0, 0));
    CHECK(Mod(axe, UNITSTAT_item_skillongethit, (kFrostNova << 6) + 7) == 5);
    // Level -3: (99 - 6) / 3 = 31, (30 - 6) / 31 = 0, raised to 1.
    Apply(axe, Prop(127, kFrostNova, 25, -3));
    CHECK(Mod(axe, UNITSTAT_item_skillonhit, (kFrostNova << 6) + 1) == 25);
    D2SetsTxtFStrc p = Prop(126, -1, 10, 3);
    CHECK(IM::AddSkillOnEvent(0, nullptr, axe, &p, 0, 195, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddSkillOnEvent(0, nullptr, axe, nullptr, 0, 195, 0, 0, 0, kModFlags, nullptr) == 0u);
    FreeItem(axe);
}

// properties.txt row 124 (skilltab): func 10, layer param % 3 + param / 3 * 8.
TEST_CASE("d2common: skill tab bonuses are keyed by class and tab") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7027);
    Apply(axe, Prop(124, 4, 2, 2));  // sorceress (1) tab 1
    CHECK(Mod(axe, UNITSTAT_item_addskill_tab, 1 + 1 * 8) == 2);
    Apply(axe, Prop(124, 20, 1, 1));  // assassin (6) tab 2
    CHECK(Mod(axe, UNITSTAT_item_addskill_tab, 2 + 6 * 8) == 1);
    D2SetsTxtFStrc p = Prop(124, 4, 0, 0);
    CHECK(IM::AddSkillTabBonus(0, nullptr, axe, &p, 0, 188, 0, 0, 0, kModFlags, nullptr) == 0u);
    FreeItem(axe);
}

// properties.txt row 68 (pal): func 21, AddStatWithLayerFromParam7: stat 83 with the val column
// (3, paladin) as layer. Row 267 (randclassskill): func 36, the roll is the layer and val (3) the
// value. Row 123 (skill): func 22, the param is the layer. Row 261 (skill-rand): func 12, the
// roll is the layer and the param the value. Row 117 (reanimate): func 24, the param is the layer.
TEST_CASE("d2common: layered properties take their layer from the right column") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7028);
    Apply(axe, Prop(68, 0, 2, 2));
    CHECK(Mod(axe, UNITSTAT_item_addclassskills, 3) == 2);
    Apply(axe, Prop(267, 0, 5, 5));
    CHECK(Mod(axe, UNITSTAT_item_addclassskills, 5) == 3);
    Apply(axe, Prop(123, kTeleport, 2, 2));
    CHECK(Mod(axe, UNITSTAT_item_singleskill, kTeleport) == 2);
    Apply(axe, Prop(261, 3, kFrostNova, kFrostNova));
    CHECK(Mod(axe, UNITSTAT_item_singleskill, kFrostNova) == 3);
    Apply(axe, Prop(117, 5, 10, 10));
    CHECK(Mod(axe, UNITSTAT_item_reanimate, 5) == 10);
    D2SetsTxtFStrc p = Prop(117, 5, 10, 10);
    CHECK(IM::AddStatWithLayerFromParam4(0, nullptr, axe, nullptr, 0, 155, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddStatRandLevelAsLayer(0, nullptr, axe, nullptr, 0, 107, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddStatLayerFromRollValueFromParam7(0, nullptr, axe, nullptr, 0, 83, 3, 0, 0, kModFlags, nullptr) == 0u);
    // A pre-rolled value is kept by AddStatWithLayerFromParam4.
    CHECK(IM::AddStatWithLayerFromParam4(0, nullptr, axe, &p, 0, 155, 0, 4, 0, kModFlags, nullptr) == 4u);
    CHECK(Mod(axe, UNITSTAT_item_reanimate, 5) == 14);
    FreeItem(axe);
}

// AddSkillBonus (func 9, 0016cb5e): the param is the skill and the layer.
TEST_CASE("d2common: a single skill bonus is keyed by the skill") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7029);
    D2SetsTxtFStrc p = Prop(0, kTeleport, 3, 3);
    CHECK(IM::AddSkillBonus(0, nullptr, axe, &p, 0, 107, 0, 0, 0, kModFlags, nullptr) == 3u);
    CHECK(Mod(axe, UNITSTAT_item_singleskill, kTeleport) == 3);
    CHECK(IM::AddSkillBonus(0, nullptr, axe, &p, 0, 107, 0, 2, 0, kModFlags, nullptr) == 2u);
    CHECK(Mod(axe, UNITSTAT_item_singleskill, kTeleport) == 5);
    p = Prop(0, 100000, 3, 3);
    CHECK(IM::AddSkillBonus(0, nullptr, axe, &p, 0, 107, 0, 0, 0, kModFlags, nullptr) == 0u);
    p = Prop(0, kTeleport, 0, 0);
    CHECK(IM::AddSkillBonus(0, nullptr, axe, &p, 0, 107, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddSkillBonus(0, nullptr, axe, nullptr, 0, 107, 0, 0, 0, kModFlags, nullptr) == 0u);
    FreeItem(axe);
}

// properties.txt rows 134 (dmg-fire), 137 (dmg-cold) and 140 (dmg-norm): func 15 writes min, 16
// max, 17 the param (cold length) or a roll. dmg-norm's min and max go through AddMin/MaxDamage.
TEST_CASE("d2common: fixed damage ranges write min, max and length") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7030);
    Apply(axe, Prop(134, 0, 5, 10));
    CHECK(Mod(axe, UNITSTAT_firemindam) == 5);
    CHECK(Mod(axe, UNITSTAT_firemaxdam) == 10);
    Apply(axe, Prop(137, 75, 3, 6));
    CHECK(Mod(axe, UNITSTAT_coldmindam) == 3);
    CHECK(Mod(axe, UNITSTAT_coldmaxdam) == 6);
    CHECK(Mod(axe, UNITSTAT_coldlength) == 75);
    Apply(axe, Prop(140, 0, 2, 5));
    CHECK(Mod(axe, UNITSTAT_mindamage) == 2);
    CHECK(Mod(axe, UNITSTAT_maxdamage) == 5);
    CHECK(Mod(axe, UNITSTAT_secondary_mindamage) == 0);

    // Func 17 on maxdamage goes through AddMaxDamage; without a param it rolls, and a zero roll
    // writes nothing.
    D2SetsTxtFStrc p = Prop(0, 0, 4, 4);
    CHECK(IM::AddStatFixedOrRolledMaxDamageAware(0, nullptr, axe, &p, 0, 22, 0, 0, 0, kModFlags, nullptr) == 4u);
    CHECK(Mod(axe, UNITSTAT_maxdamage) == 9);
    p = Prop(0, 0, 0, 0);
    CHECK(IM::AddStatFixedOrRolledMaxDamageAware(0, nullptr, axe, &p, 0, 22, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::SetFixedMinDamage(0, nullptr, axe, nullptr, 0, 21, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::SetFixedMaxDamage(0, nullptr, axe, nullptr, 0, 22, 0, 0, 0, kModFlags, nullptr) == 0u);
    FreeItem(axe);
}

// properties.txt row 143 (hp/lvl): func 17, stat item_hp_perlevel (216). The param is the value,
// shifted by its itemstatcost.txt ValShift.
TEST_CASE("d2common: per-level properties store the param shifted by the stat's ValShift") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nShift = CItems::sgptDataTable->pTxtItemStatCost[UNITSTAT_item_hp_perlevel].valshift;
    D2UnitStrc * axe = NewItem(kHandAxe, 7031);
    Apply(axe, Prop(143, 12, 0, 0));
    CHECK(Mod(axe, UNITSTAT_item_hp_perlevel) == 12 << nShift);
    Apply(axe, Prop(141, 8, 0, 0));  // ac/lvl, stat 214
    const int nAcShift = CItems::sgptDataTable->pTxtItemStatCost[UNITSTAT_item_armor_perlevel].valshift;
    CHECK(Mod(axe, UNITSTAT_item_armor_perlevel) == 8 << nAcShift);
    FreeItem(axe);
}

// properties.txt rows 195-230 (*/time): func 18, AddTimedStat (0016d33b) packs the param (clamped
// to 0..3) and min/max + 256 (clamped to 0..1023), which GetByTimeAdjustment unpacks.
TEST_CASE("d2common: by-time properties pack what GetByTimeAdjustment unpacks") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7032);
    Apply(axe, Prop(195, 1, -20, 40));  // ac/time, stat 268
    const int nPacked = Mod(axe, UNITSTAT_item_armor_bytime);
    uint32_t nPeriod = 9;
    int nMin = 0;
    int nMax = 0;
    CHECK(IM::GetByTimeAdjustment(nPacked, 0, 90, &nPeriod, &nMin, &nMax) == 40);
    CHECK(nPeriod == 1u);
    CHECK(nMin == -20);
    CHECK(nMax == 40);
    // Out-of-range parts clamp: period 7 to 3, min -300 to -256, max 900 to 767.
    D2SetsTxtFStrc p = Prop(196, 7, -300, 900);
    CHECK(IM::AddTimedStat(0, nullptr, axe, &p, 0, 269, 0, 0, 0, kModFlags, nullptr) == 0x3ffu);
    IM::GetByTimeAdjustment(Mod(axe, UNITSTAT_item_armorpercent_bytime), 0, 0, &nPeriod, &nMin, &nMax);
    CHECK(nPeriod == 3u);
    CHECK(nMin == -256);
    CHECK(nMax == 767);
    CHECK(IM::AddTimedStat(0, nullptr, axe, &p, 0, 100000, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddTimedStat(0, nullptr, axe, nullptr, 0, 269, 0, 0, 0, kModFlags, nullptr) == 0u);
    FreeItem(axe);
}

// sMaximizeStatForEnhanced (0016bfa1) through func 2 (AddStatEnhancedAlways): an armour's AC
// becomes at least its items.txt maxac + 1; a weapon's damage its items.txt maximum.
TEST_CASE("d2common: enhanced defense and damage first raise the base to its maximum") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * buc = NewItem(kBuckler, 7033);
    Apply(buc, Prop(5, 0, 20, 20));  // ac%, func 2, stat 16
    CHECK(Root(buc, UNITSTAT_armorclass) == 7);
    CHECK(Mod(buc, UNITSTAT_item_armor_percent) == 20);
    // An AC already past maxac goes up by one.
    SE::SetUnitStat(buc, UNITSTAT_armorclass, 10, 0);
    Apply(buc, Prop(5, 0, 20, 20));
    CHECK(Root(buc, UNITSTAT_armorclass) == 11);
    FreeItem(buc);

    D2SetsTxtFStrc p = Prop(0, 0, 30, 30);
    D2UnitStrc * jav = NewItem(kJavelin, 7034);
    CHECK(IM::AddStatEnhancedAlways(0, nullptr, jav, &p, 0, UNITSTAT_item_maxdamage_percent, 0, 0, 0, kModFlags, nullptr) == 30u);
    CHECK(Root(jav, UNITSTAT_maxdamage) == 5);
    CHECK(Root(jav, UNITSTAT_item_throw_maxdamage) == 14);
    CHECK(IM::AddStatEnhancedAlways(0, nullptr, jav, &p, 0, UNITSTAT_item_mindamage_percent, 0, 0, 0, kModFlags, nullptr) == 30u);
    CHECK(Root(jav, UNITSTAT_mindamage) == 1);
    CHECK(Root(jav, UNITSTAT_item_throw_mindamage) == 6);
    FreeItem(jav);

    D2UnitStrc * sword = NewItem(kTwoHander, 7035);
    // AddStatEnhancedIfItem maximizes only when the type is 1.
    CHECK(IM::AddStatEnhancedIfItem(0, nullptr, sword, &p, 0, UNITSTAT_item_maxdamage_percent, 0, 0, 0, kModFlags, nullptr) == 30u);
    CHECK(Root(sword, UNITSTAT_maxdamage) == 0);
    CHECK(IM::AddStatEnhancedIfItem(1, nullptr, sword, &p, 0, UNITSTAT_item_maxdamage_percent, 0, 0, 0, kModFlags, nullptr) == 30u);
    CHECK(Root(sword, UNITSTAT_maxdamage) == 9);
    CHECK(Root(sword, UNITSTAT_secondary_maxdamage) == 17);
    CHECK(Mod(sword, UNITSTAT_item_maxdamage_percent) == 60);
    CHECK(IM::AddStatEnhancedIfItem(0, nullptr, sword, nullptr, 0, 17, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddStatEnhancedAlways(0, nullptr, sword, nullptr, 0, 17, 0, 0, 0, kModFlags, nullptr) == 0u);
    FreeItem(sword);
}

// AddStatPreserveRolledValue (func 4) and its type-1 variant (func 3) keep a pre-rolled value
// and roll only when given 0.
TEST_CASE("d2common: preserve-roll handlers keep a given value") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * buc = NewItem(kBuckler, 7036);
    D2SetsTxtFStrc p = Prop(0, 0, 9, 9);
    CHECK(IM::AddStatPreserveRolledValue(0, nullptr, buc, &p, 0, UNITSTAT_tohit, 0, 25, 0, kModFlags, nullptr) == 25u);
    CHECK(IM::AddStatPreserveRolledValue(0, nullptr, buc, &p, 0, UNITSTAT_tohit, 0, 0, 0, kModFlags, nullptr) == 9u);
    CHECK(Mod(buc, UNITSTAT_tohit) == 34);
    // It maximizes on any item: enhanced defense raises the buckler's AC.
    CHECK(IM::AddStatPreserveRolledValue(0, nullptr, buc, &p, 0, UNITSTAT_item_armor_percent, 0, 0, 0, kModFlags, nullptr) == 9u);
    CHECK(Root(buc, UNITSTAT_armorclass) == 7);
    CHECK(IM::AddStatPreserveRolledValueEnhancedIfItem(0, nullptr, buc, &p, 0, UNITSTAT_tohit, 0, 6, 0, kModFlags, nullptr) == 6u);
    CHECK(Mod(buc, UNITSTAT_tohit) == 40);
    CHECK(IM::AddStatPreserveRolledValue(0, nullptr, buc, nullptr, 0, 19, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddStatPreserveRolledValueEnhancedIfItem(0, nullptr, buc, nullptr, 0, 19, 0, 0, 0, kModFlags, nullptr) == 0u);
    FreeItem(buc);
}

// AddStatToItem (0016c1ac): the value is shifted by ValShift; bSet replaces, else it adds; the
// poison max stat (58) also counts poison_count, once when setting and per call when adding.
TEST_CASE("d2common: AddStatToItem sets or adds and counts poison") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nShift = CItems::sgptDataTable->pTxtItemStatCost[UNITSTAT_poisonmaxdam].valshift;
    D2UnitStrc * axe = NewItem(kHandAxe, 7037);
    D2SetsTxtFStrc p = Prop(0, 0, 0, 0);
    CHECK(IM::AddStatToItem(axe, kModFlags, nullptr, &p, 1, UNITSTAT_poisonmaxdam, 0, 10, 0) == 10);
    CHECK(IM::AddStatToItem(axe, kModFlags, nullptr, &p, 1, UNITSTAT_poisonmaxdam, 0, 12, 0) == 12);
    CHECK(Mod(axe, UNITSTAT_poisonmaxdam) == 12 << nShift);
    CHECK(Mod(axe, UNITSTAT_poison_count) == 1);
    D2UnitStrc * axe2 = NewItem(kHandAxe, 7038);
    IM::AddStatToItem(axe2, kModFlags, nullptr, &p, 0, UNITSTAT_poisonmaxdam, 0, 10, 0);
    IM::AddStatToItem(axe2, kModFlags, nullptr, &p, 0, UNITSTAT_poisonmaxdam, 0, 10, 0);
    CHECK(Mod(axe2, UNITSTAT_poisonmaxdam) == 20 << nShift);
    CHECK(Mod(axe2, UNITSTAT_poison_count) == 2);
    // No property, a zero value, or a stat past itemstatcost.txt: nothing.
    CHECK(IM::AddStatToItem(axe2, kModFlags, nullptr, nullptr, 0, UNITSTAT_strength, 0, 10, 0) == 0);
    CHECK(IM::AddStatToItem(axe2, kModFlags, nullptr, &p, 0, UNITSTAT_strength, 0, 0, 0) == 0);
    CHECK(IM::AddStatToItem(axe2, kModFlags, nullptr, &p, 0, 30000, 0, 10, 0) == 0);
    CHECK(Mod(axe2, UNITSTAT_strength) == 0);
    FreeItem(axe2);
    FreeItem(axe);
}

// properties.txt row 52 (dur%): func 13, AddStatWithMaxDurabilityReset (0016d87d): after the
// stat, durability is set to the item's max durability, 28 + 50% = 42 for a hand axe.
TEST_CASE("d2common: max durability percent refills the durability") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7039);
    SE::SetUnitStat(axe, UNITSTAT_maxdurability, 28, 0);
    SE::SetUnitStat(axe, UNITSTAT_durability, 3, 0);
    Apply(axe, Prop(52, 0, 50, 50));
    CHECK(Mod(axe, UNITSTAT_item_maxdurability_percent) == 50);
    CHECK(Root(axe, UNITSTAT_durability) == 42);
    D2SetsTxtFStrc p = Prop(52, 0, 50, 50);
    CHECK(IM::AddStatWithMaxDurabilityReset(0, nullptr, nullptr, &p, 0, 75, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddStatWithMaxDurabilityReset(0, nullptr, axe, nullptr, 0, 75, 0, 0, 0, kModFlags, nullptr) == 0u);
    FreeItem(axe);
}

// 0016bd0d: the file index is {0, 1, 2, 3, 9, 7}[roll % 6]; for 9 and 7 (skull and rune
// rolls) the value stat is ((next roll & 3) + 1) << 8, otherwise 1.
TEST_CASE("d2common: RollGemRuneType picks the file index and value from the item seed") {
    ENGINE_TEST_REQUIRE_DATA();
    const int aIds[6] = {0, 1, 2, 3, 9, 7};
    bool bSeenWide = false;
    bool bSeenOne = false;
    for (uint32_t nSeed = 1; nSeed <= 24; nSeed++) {
        CAPTURE(nSeed);
        D2UnitStrc * gem = NewItem(kRing, 7040, kExpansion, 1, nSeed * 31);
        RefSeed ref = {nSeed * 31, 0};
        const int nId = aIds[ref.Roll() % 6];
        const int nValue = (nId == 9 || nId == 7) ? (int)(((ref.Roll() & 3) + 1) << 8) : 1;
        IM::RollGemRuneType(gem);
        CHECK(CItems::GetItemDataFileIndex(gem) == nId);
        CHECK(Root(gem, UNITSTAT_value) == nValue);
        bSeenWide = bSeenWide || nValue != 1;
        bSeenOne = bSeenOne || nValue == 1;
        FreeItem(gem);
    }
    CHECK(bSeenWide);
    CHECK(bSeenOne);
}

// CanApplyAffix (0016bb08) on a rare affix row built here: excluded types refuse, one included
// type is enough, expansion-only affixes (version 100) need an expansion item, and classic items
// refuse stackables.
TEST_CASE("d2common: CanApplyAffix checks versions, excluded and included types") {
    ENGINE_TEST_REQUIRE_DATA();
    D2RareAffixTxt affix;
    memset(&affix, 0, sizeof(affix));
    affix.version = 100;
    affix.itype1 = (short)ITEMTYPE_Shield;
    affix.itype2 = (short)ITEMTYPE_Weapon;
    D2UnitStrc * axe = NewItem(kHandAxe, 7041);
    CHECK(IM::CanApplyAffix(axe, &affix) == 1);
    affix.etype1 = (short)ITEMTYPE_Axe;
    CHECK(IM::CanApplyAffix(axe, &affix) == 0);
    affix.etype1 = (short)ITEMTYPE_Javelin;
    CHECK(IM::CanApplyAffix(axe, &affix) == 1);
    affix.itype2 = 0;
    CHECK(IM::CanApplyAffix(axe, &affix) == 0);
    FreeItem(axe);

    affix.itype2 = (short)ITEMTYPE_Weapon;
    D2UnitStrc * classic = NewItem(kHandAxe, 7042, 0);
    CHECK(IM::CanApplyAffix(classic, &affix) == 0);  // expansion affix
    affix.version = 0;
    CHECK(IM::CanApplyAffix(classic, &affix) == 1);
    FreeItem(classic);

    D2UnitStrc * knife = NewItem(kThrowingKnife, 7043, 0);
    CHECK(IM::CanApplyAffix(knife, &affix) == 0);  // classic stackable
    FreeItem(knife);
}

// CanApplyAutomod (0016ba1b) on an automagic row built here.
TEST_CASE("d2common: CanApplyAutomod refuses sockets on items that cannot hold them") {
    ENGINE_TEST_REQUIRE_DATA();
    D2MagicAffixTxt * pAffix = (D2MagicAffixTxt *)calloc(1, sizeof(D2MagicAffixTxt));
    pAffix->mod[0].code = 7;  // str
    pAffix->include_type[0] = (short)ITEMTYPE_Ring;
    D2UnitStrc * ring = NewItem(kRing, 7044);
    CHECK(IM::CanApplyAutomod(ring, pAffix) == 1);
    pAffix->mod[0].code = 133;  // sock (stat 194): a ring has no sockets
    CHECK(IM::CanApplyAutomod(ring, pAffix) == 0);
    pAffix->mod[0].code = 7;
    pAffix->exclude_type[0] = (short)ITEMTYPE_Ring;
    CHECK(IM::CanApplyAutomod(ring, pAffix) == 0);
    FreeItem(ring);
    free(pAffix);
}

// 0065c5d0: the properties.txt row count; its last row is randclassskill (func 36, stat 83, val 3).
TEST_CASE("d2common: GetPropertiesTxtCount counts properties.txt up to randclassskill") {
    ENGINE_TEST_REQUIRE_DATA();
    const int n = IM::GetPropertiesTxtCount();
    REQUIRE(n > 0);
    const D2PropertiesTxt * pLast = CItems::sgptDataTable->pTxtProperties + (n - 1);
    CHECK((int)(uint8_t)pLast->func[0] == 36);
    CHECK((int)pLast->stat[0] == 83);
    CHECK((int)pLast->val[0] == 3);
}

// AddMinDamage and AddMaxDamage clamp each hand on its own base: battle staff two-hand min 6, max
// 13; javelin throw min 6, max 14.
TEST_CASE("d2common: damage clamps use the two-hand and throw bases too") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * staff = NewItem(kBattleStaff, 7050);
    Apply(staff, Prop(27, 0, -10, -10));
    CHECK(Mod(staff, UNITSTAT_mindamage) == 0);
    CHECK(Mod(staff, UNITSTAT_secondary_mindamage) == 1 - 6);
    Apply(staff, Prop(28, 0, -20, -20));
    CHECK(Mod(staff, UNITSTAT_secondary_maxdamage) == -13);
    FreeItem(staff);

    D2UnitStrc * jav = NewItem(kJavelin, 7051);
    Apply(jav, Prop(27, 0, -10, -10));
    CHECK(Mod(jav, UNITSTAT_mindamage) == 1 - 1);
    CHECK(Mod(jav, UNITSTAT_item_throw_mindamage) == 1 - 6);
    FreeItem(jav);

    // Neither runs on a non-item or without a property.
    D2cTestUnit * mon = D2cMakeUnit(UNIT_MONSTER);
    D2SetsTxtFStrc p = Prop(27, 0, 3, 3);
    CHECK(IM::AddMinDamage(0, nullptr, &mon->u, &p, 0, 21, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddMaxDamage(0, nullptr, &mon->u, &p, 0, 22, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddMinDamage(0, nullptr, nullptr, &p, 0, 21, 0, 0, 0, kModFlags, nullptr) == 0u);
    free(mon);
}
