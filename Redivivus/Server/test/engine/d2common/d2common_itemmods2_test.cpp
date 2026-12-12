// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's item modifiers, second part: the classic property handlers (the version-0 table in
// sApplyPropertyToUnitStats), ApplyRuneAndGemStats on affix, gem, unique and set rows,
// ApplyRunewordProperties, ApplySetBonuses, and Item.cpp's set-bonus states and stat lists on a
// player wearing Civerb's pieces. Rows are 1.13c/1.14d properties.txt, gems.txt, uniqueitems.txt,
// setitems.txt and sets.txt; rolls are worked with the game's LCG (seed * 0x6AC690C5 + carry).
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Item.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Items/ItemMods.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace IM = D2Common::ITEMS::ItemMods;
namespace CItems = D2Common::ITEMS::Items;
namespace SE = D2Common::Stats::StatsEx;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace Tbl = D2Common::DATATBLS::ItemTbls;

namespace {

uint32_t Code(char a, char b, char c, char d) {
    return (uint32_t)(uint8_t)a | (uint32_t)(uint8_t)b << 8 | (uint32_t)(uint8_t)c << 16 | (uint32_t)(uint8_t)d << 24;
}

// items.txt: hand axe 3-6; two-handed sword 2-9 / 8-17; javelin 1-5, thrown 6-14; buckler ac
// 4-6; cap; battle staff 2h 6-13; Civerb's bases: large shield, amulet, grand scepter; Hsarus'
// boots: chain boots.
const uint32_t kHandAxe = Code('h', 'a', 'x', ' ');
const uint32_t kTwoHander = Code('2', 'h', 's', ' ');
const uint32_t kJavelin = Code('j', 'a', 'v', ' ');
const uint32_t kBuckler = Code('b', 'u', 'c', ' ');
const uint32_t kCap = Code('c', 'a', 'p', ' ');
const uint32_t kBattleStaff = Code('b', 's', 't', ' ');
const uint32_t kLargeShield = Code('l', 'r', 'g', ' ');
const uint32_t kAmulet = Code('a', 'm', 'u', ' ');
const uint32_t kGrandScepter = Code('g', 's', 'c', ' ');
const uint32_t kChainBoots = Code('m', 'b', 't', ' ');

const int kExpansion = 101;
const int kClassic = 0;
const uint32_t kModFlags = 0x40;
const int kTeleport = 54;  // skills.txt: reqlevel 18, maxlvl 20

// states.txt itemset1..itemset6 (165-170), the set-bonus states Item.cpp and ItemMods use.
const eD2States kSet1 = 165;
const eD2States kSet2 = 166;

// setitems.txt rows: Civerb's Ward (0, set 0 index 0, addfunc 1), Civerb's Icon (1, index 1,
// addfunc 2), Civerb's Cudgel (2, index 2, addfunc 0), Hsarus' Iron Heel (3, set 1).
const int kCiverbsWard = 0;
const int kCiverbsIcon = 1;
const int kCiverbsCudgel = 2;
const int kHsarusHeel = 3;

// bodylocs.txt.
const int kNeck = 2;
const int kRightArm = 4;
const int kLeftArm = 5;
const int kFeet = 9;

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

D2UnitStrc * NewItem(uint32_t nCode, uint32_t nGuid, int nVersion = kExpansion, uint32_t nSeedLo = 1,
                     eD2ItemQuality eQuality = QUALITY_NORMAL, int nFileIndex = 0) {
    TestItem * t = (TestItem *)calloc(1, sizeof(TestItem));
    t->u.eUnitType = UNIT_ITEM;
    t->u.nClassId = Tbl::ItemsConvertItemCodeToItemClassId(nCode);
    t->u.nUnitGUID = nGuid;
    t->u.pPath.pStaticPath = &t->path;
    CItems::CreateDataItem(nullptr, &t->u);
    CItems::SetItemQuality(&t->u, eQuality);
    CItems::SetItemDataItemVersion(&t->u, (int16_t)nVersion);
    CItems::SetItemDataItemLevel(&t->u, 30);
    CItems::SetItemDataFileIndex(&t->u, nFileIndex);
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

int32_t Mod(D2UnitStrc * pUnit, eD2UnitStat eStat, uint32_t nLayer = 0) {
    D2StatListExStrc * pList = SE::GetStatListByStateOrFlagsIfNotExists(pUnit, STATE_none, kModFlags);
    return pList ? SE::GetBaseStatValue(pList, eStat, nLayer) : 0;
}

int32_t Root(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return SE::GetBaseStatValue(pUnit->pStatsEx, eStat, 0);
}

// The unit's total: its own value and its active stat lists'.
int32_t Total(D2UnitStrc * pUnit, eD2UnitStat eStat, uint16_t nLayer = 0) {
    return SE::StatsGetCurrentStat(pUnit, eStat, nLayer);
}

// The value a stat has in the unit's list of this state.
int32_t InState(D2UnitStrc * pUnit, eD2States eState, eD2UnitStat eStat) {
    D2StatListExStrc * pList = SE::GetStatsByState(pUnit, eState);
    return pList ? SE::GetBaseStatValue(pList, eStat, 0) : 0;
}

bool StateDisabled(D2UnitStrc * pUnit, eD2States eState) {
    D2StatListExStrc * pList = SE::GetStatsByState(pUnit, eState);
    const uint32_t nFlags = pList ? pList->sStatList.nFlags : 0;
    return (nFlags & 0x2000) != 0;
}

D2SetsTxtFStrc Prop(int nCode, int nParam, int nMin, int nMax) {
    D2SetsTxtFStrc p;
    p.fcode = nCode;
    p.fparam = nParam;
    p.fmin = nMin;
    p.fmax = nMax;
    return p;
}

// A classic handler called as the version-0 table calls it, on the item's mod list.
typedef int32_t(__fastcall * ClassicFn)(int32_t, D2UnitStrc *, D2UnitStrc *, D2SetsTxtFStrc *, eD2UnitStat, int32_t, int32_t, uint32_t, D2UnitStrc *);
int32_t Classic(ClassicFn pfn, D2UnitStrc * pItem, D2SetsTxtFStrc p, eD2UnitStat eStat, int32_t bClear = 0, int32_t nType = 0) {
    return pfn(nType, nullptr, pItem, &p, eStat, bClear, 0, kModFlags, nullptr);
}

void Wear(D2UnitStrc * pPlayer, D2UnitStrc * pItem, int nLoc) {
    pItem->pUnitData.pUnitDataItem->eBodyLoc = (eD2BodyLoc)nLoc;
    pItem->eAnimMode.ePlayerMode = (eD2PlayerAnimMode)1;
    REQUIRE(Inv::GetItemAtBodyLoc(pPlayer->pInventory, pItem, nLoc) == 1);
}

D2UnitStrc * SetItem(uint32_t nCode, uint32_t nGuid, int nRow, int nVersion = kExpansion) {
    return NewItem(nCode, nGuid, nVersion, 1, QUALITY_SET, nRow);
}

}  // namespace

// --- classic (item version 0) handlers ---

// PropertyFuncSimpleStatWithRoll (0016e529): life, mana, stamina and their per-level stats are
// shifted left 8 (ScaleValueForStatType); a classic roll excludes the max, an expansion one not.
TEST_CASE("d2common: classic simple stats scale life and per-level life by 256") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7101, kClassic);
    CHECK(Classic(IM::PropertyFuncSimpleStatWithRoll, axe, Prop(0, 0, 10, 10), UNITSTAT_maxhp) == 1);
    CHECK(Mod(axe, UNITSTAT_maxhp) == 10 << 8);
    Classic(IM::PropertyFuncSimpleStatWithRoll, axe, Prop(0, 0, 3, 3), UNITSTAT_item_hp_perlevel);
    CHECK(Mod(axe, UNITSTAT_item_hp_perlevel) == 3 << 8);
    Classic(IM::PropertyFuncSimpleStatWithRoll, axe, Prop(0, 0, 5, 5), UNITSTAT_strength);
    CHECK(Mod(axe, UNITSTAT_strength) == 5);
    // Clearing writes minus the current value.
    Classic(IM::PropertyFuncSimpleStatWithRoll, axe, Prop(0, 0, 5, 5), UNITSTAT_strength, 1);
    CHECK(Mod(axe, UNITSTAT_strength) == 0);
    // A zero value writes nothing.
    CHECK(Classic(IM::PropertyFuncSimpleStatWithRoll, axe, Prop(0, 0, 0, 0), UNITSTAT_strength) == 0);
    FreeItem(axe);

    for (uint32_t nSeed = 1; nSeed <= 8; nSeed++) {
        CAPTURE(nSeed);
        D2UnitStrc * c = NewItem(kHandAxe, 7102, kClassic, nSeed * 13);
        D2UnitStrc * x = NewItem(kHandAxe, 7103, kExpansion, nSeed * 13);
        RefSeed rc = {nSeed * 13, 0};
        RefSeed rx = {nSeed * 13, 0};
        Classic(IM::PropertyFuncSimpleStatWithRoll, c, Prop(0, 0, 12, 10), UNITSTAT_dexterity);
        Classic(IM::PropertyFuncSimpleStatWithRoll, x, Prop(0, 0, 12, 10), UNITSTAT_dexterity);
        CHECK(Mod(c, UNITSTAT_dexterity) == 10 + (int)(rc.Roll() % 2));
        CHECK(Mod(x, UNITSTAT_dexterity) == 10 + (int)(rx.Roll() % 3));
        FreeItem(x);
        FreeItem(c);
    }
}

// PropertyFuncMinDamage / MaxDamage (0016dab5, 0016dc4b): the same hand rules as the expansion
// handlers, without the clamps.
TEST_CASE("d2common: classic min and max damage pick the hands of the base item") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * sword = NewItem(kTwoHander, 7104, kClassic);
    CHECK(Classic(IM::PropertyFuncMinDamage, sword, Prop(27, 0, 3, 3), UNITSTAT_mindamage) == 1);
    CHECK(Mod(sword, UNITSTAT_mindamage) == 3);
    CHECK(Mod(sword, UNITSTAT_secondary_mindamage) == 3);
    CHECK(Mod(sword, UNITSTAT_item_throw_mindamage) == 0);
    Classic(IM::PropertyFuncMaxDamage, sword, Prop(28, 0, -20, -20), UNITSTAT_maxdamage);
    CHECK(Mod(sword, UNITSTAT_maxdamage) == -20);
    CHECK(Mod(sword, UNITSTAT_secondary_maxdamage) == -20);
    FreeItem(sword);

    D2UnitStrc * jav = NewItem(kJavelin, 7105, kClassic);
    Classic(IM::PropertyFuncMinDamage, jav, Prop(27, 0, 2, 2), UNITSTAT_mindamage);
    Classic(IM::PropertyFuncMaxDamage, jav, Prop(28, 0, 4, 4), UNITSTAT_maxdamage);
    CHECK(Mod(jav, UNITSTAT_mindamage) == 2);
    CHECK(Mod(jav, UNITSTAT_secondary_mindamage) == 0);
    CHECK(Mod(jav, UNITSTAT_item_throw_mindamage) == 2);
    CHECK(Mod(jav, UNITSTAT_maxdamage) == 4);
    CHECK(Mod(jav, UNITSTAT_item_throw_maxdamage) == 4);
    FreeItem(jav);

    // Battle staff: two-hand only, so only the secondary max.
    D2UnitStrc * staff = NewItem(kBattleStaff, 7106, kClassic);
    Classic(IM::PropertyFuncMaxDamage, staff, Prop(28, 0, 4, 4), UNITSTAT_maxdamage);
    CHECK(Mod(staff, UNITSTAT_maxdamage) == 0);
    CHECK(Mod(staff, UNITSTAT_secondary_maxdamage) == 4);
    FreeItem(staff);

    // A cap takes all three.
    D2UnitStrc * cap = NewItem(kCap, 7107, kClassic);
    Classic(IM::PropertyFuncMaxDamage, cap, Prop(28, 0, 4, 4), UNITSTAT_maxdamage);
    CHECK(Mod(cap, UNITSTAT_maxdamage) == 4);
    CHECK(Mod(cap, UNITSTAT_secondary_maxdamage) == 4);
    CHECK(Mod(cap, UNITSTAT_item_throw_maxdamage) == 4);
    FreeItem(cap);
}

// PropertyFuncEnhancedDamage (0016dde1): classic items roll each percent and maximize; expansion
// items share one roll, or add 1 max damage when the percent of the max damage rounds to nothing.
TEST_CASE("d2common: classic enhanced damage maximizes the base and writes both percents") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7108, kClassic);
    Classic(IM::PropertyFuncEnhancedDamage, axe, Prop(29, 0, 40, 40), (eD2UnitStat)-1);
    CHECK(Mod(axe, UNITSTAT_item_maxdamage_percent) == 40);
    CHECK(Mod(axe, UNITSTAT_item_mindamage_percent) == 40);
    CHECK(Root(axe, UNITSTAT_maxdamage) == 6);
    CHECK(Root(axe, UNITSTAT_mindamage) == 3);
    FreeItem(axe);

    D2UnitStrc * xaxe = NewItem(kHandAxe, 7109, kExpansion);
    Classic(IM::PropertyFuncEnhancedDamage, xaxe, Prop(29, 0, 50, 50), (eD2UnitStat)-1);
    CHECK(Mod(xaxe, UNITSTAT_item_maxdamage_percent) == 50);
    CHECK(Mod(xaxe, UNITSTAT_item_mindamage_percent) == 50);
    CHECK(Root(xaxe, UNITSTAT_maxdamage) == 6);
    FreeItem(xaxe);

    // 10% of 6 is 0: +1 max damage on the one-hand side only.
    D2UnitStrc * small = NewItem(kHandAxe, 7110, kExpansion);
    Classic(IM::PropertyFuncEnhancedDamage, small, Prop(29, 0, 10, 10), (eD2UnitStat)-1);
    CHECK(Mod(small, UNITSTAT_item_maxdamage_percent) == 0);
    CHECK(Mod(small, UNITSTAT_maxdamage) == 1);
    CHECK(Mod(small, UNITSTAT_secondary_maxdamage) == 0);
    FreeItem(small);

    D2UnitStrc * jav = NewItem(kJavelin, 7111, kExpansion);
    Classic(IM::PropertyFuncEnhancedDamage, jav, Prop(29, 0, 10, 10), (eD2UnitStat)-1);
    CHECK(Mod(jav, UNITSTAT_maxdamage) == 1);
    CHECK(Mod(jav, UNITSTAT_item_throw_maxdamage) == 1);
    FreeItem(jav);
}

// PropertyFuncAllResistances / AllMaxResistances (0016e0ad, 0016e2eb).
TEST_CASE("d2common: classic all-resist handlers write the four elements") {
    ENGINE_TEST_REQUIRE_DATA();
    const int aVersions[2] = {kClassic, kExpansion};
    for (int v = 0; v < (int)_countof(aVersions); v++) {
        CAPTURE(aVersions[v]);
        D2UnitStrc * cap = NewItem(kCap, 7112, aVersions[v]);
        Classic(IM::PropertyFuncAllResistances, cap, Prop(41, 0, 15, 15), (eD2UnitStat)-1);
        CHECK(Mod(cap, UNITSTAT_fireresist) == 15);
        CHECK(Mod(cap, UNITSTAT_lightresist) == 15);
        CHECK(Mod(cap, UNITSTAT_coldresist) == 15);
        CHECK(Mod(cap, UNITSTAT_poisonresist) == 15);
        Classic(IM::PropertyFuncAllMaxResistances, cap, Prop(42, 0, 5, 5), (eD2UnitStat)-1);
        CHECK(Mod(cap, UNITSTAT_maxfireresist) == 5);
        CHECK(Mod(cap, UNITSTAT_maxlightresist) == 5);
        CHECK(Mod(cap, UNITSTAT_maxcoldresist) == 5);
        CHECK(Mod(cap, UNITSTAT_maxpoisonresist) == 5);
        // Clearing removes them again.
        Classic(IM::PropertyFuncAllResistances, cap, Prop(41, 0, 15, 15), (eD2UnitStat)-1, 1);
        CHECK(Mod(cap, UNITSTAT_fireresist) == 0);
        CHECK(Mod(cap, UNITSTAT_poisonresist) == 0);
        FreeItem(cap);
    }
}

// PropertyFuncMinMaxDamagePair (0016e88f): min to the stat, max to the next one; poison also
// counts poison_count; physical damage follows the hands.
TEST_CASE("d2common: classic damage pairs write min and max to consecutive stats") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7113, kClassic);
    CHECK(Classic(IM::PropertyFuncMinMaxDamagePair, axe, Prop(134, 0, 5, 10), UNITSTAT_firemindam) == 1);
    CHECK(Mod(axe, UNITSTAT_firemindam) == 5);
    CHECK(Mod(axe, UNITSTAT_firemaxdam) == 10);
    Classic(IM::PropertyFuncMinMaxDamagePair, axe, Prop(0, 0, 20, 40), UNITSTAT_poisonmindam);
    CHECK(Mod(axe, UNITSTAT_poisonmindam) == 20);
    CHECK(Mod(axe, UNITSTAT_poisonmaxdam) == 40);
    CHECK(Mod(axe, UNITSTAT_poison_count) == 1);
    Classic(IM::PropertyFuncMinMaxDamagePair, axe, Prop(134, 0, 5, 10), UNITSTAT_firemindam, 1);
    CHECK(Mod(axe, UNITSTAT_firemindam) == 0);
    CHECK(Mod(axe, UNITSTAT_firemaxdam) == 0);
    FreeItem(axe);

    D2UnitStrc * sword = NewItem(kTwoHander, 7114, kClassic);
    Classic(IM::PropertyFuncMinMaxDamagePair, sword, Prop(140, 0, 2, 5), UNITSTAT_mindamage);
    CHECK(Mod(sword, UNITSTAT_mindamage) == 2);
    CHECK(Mod(sword, UNITSTAT_maxdamage) == 5);
    CHECK(Mod(sword, UNITSTAT_secondary_mindamage) == 2);
    CHECK(Mod(sword, UNITSTAT_secondary_maxdamage) == 5);
    CHECK(Mod(sword, UNITSTAT_item_throw_mindamage) == 0);
    FreeItem(sword);

    D2UnitStrc * jav = NewItem(kJavelin, 7115, kClassic);
    Classic(IM::PropertyFuncMinMaxDamagePair, jav, Prop(140, 0, 2, 5), UNITSTAT_mindamage);
    CHECK(Mod(jav, UNITSTAT_item_throw_mindamage) == 2);
    CHECK(Mod(jav, UNITSTAT_item_throw_maxdamage) == 5);
    CHECK(Mod(jav, UNITSTAT_secondary_mindamage) == 0);
    FreeItem(jav);
}

// ApplyTripleStat (0016ec21): min, max and length (the param) to three consecutive stats.
TEST_CASE("d2common: classic triple stats write min, max and length") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7116, kClassic);
    CHECK(Classic(IM::ApplyTripleStat, axe, Prop(137, 50, 3, 6), UNITSTAT_coldmindam) == 1);
    CHECK(Mod(axe, UNITSTAT_coldmindam) == 3);
    CHECK(Mod(axe, UNITSTAT_coldmaxdam) == 6);
    CHECK(Mod(axe, UNITSTAT_coldlength) == 50);
    CHECK(Mod(axe, UNITSTAT_poison_count) == 0);
    Classic(IM::ApplyTripleStat, axe, Prop(138, 75, 8, 9), UNITSTAT_poisonmindam);
    CHECK(Mod(axe, UNITSTAT_poisonlength) == 75);
    CHECK(Mod(axe, UNITSTAT_poison_count) == 1);
    Classic(IM::ApplyTripleStat, axe, Prop(137, 50, 3, 6), UNITSTAT_coldmindam, 1);
    CHECK(Mod(axe, UNITSTAT_coldmindam) == 0);
    CHECK(Mod(axe, UNITSTAT_coldlength) == 0);
    FreeItem(axe);
}

// The classic skill handlers: single skill (layer the skill), elemental skills (layer 1), class
// skills (the stat code names the class: 83-87 for classes 0-4, 179 and 180 for 5 and 6), all
// skills.
TEST_CASE("d2common: classic skill bonuses are keyed by skill, element and class") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7117, kClassic);
    CHECK(Classic(IM::PropertyFuncSingleSkillBonus, axe, Prop(123, kTeleport, 2, 2), (eD2UnitStat)0x6b) == 1);
    CHECK(Mod(axe, UNITSTAT_item_singleskill, kTeleport) == 2);
    CHECK(Classic(IM::PropertyFuncSingleSkillBonus, axe, Prop(123, kTeleport, 2, 2), (eD2UnitStat)0x6b, 1) == 1);
    CHECK(Mod(axe, UNITSTAT_item_singleskill, kTeleport) == 0);
    CHECK(Classic(IM::PropertyFuncSingleSkillBonus, axe, Prop(123, 100000, 2, 2), (eD2UnitStat)0x6b) == 0);
    CHECK(IM::PropertyFuncSingleSkillBonus(0, nullptr, axe, nullptr, (eD2UnitStat)0x6b, 0, 0, kModFlags, nullptr) == 0);

    CHECK(Classic(IM::PropertyFuncElemSkillBonus, axe, Prop(103, 0, 2, 2), UNITSTAT_item_elemskill) == 1);
    CHECK(Mod(axe, UNITSTAT_item_elemskill, 1) == 2);
    CHECK(Classic(IM::PropertyFuncElemSkillBonus, axe, Prop(103, 0, 0, 0), UNITSTAT_item_elemskill) == 0);
    Classic(IM::PropertyFuncElemSkillBonus, axe, Prop(103, 0, 2, 2), UNITSTAT_item_elemskill, 1);
    CHECK(Mod(axe, UNITSTAT_item_elemskill, 1) == 0);

    const eD2UnitStat aCodes[7] = {83, 84, 85, 86, 87, 179, 180};
    for (int i = 0; i < (int)_countof(aCodes); i++) {
        CAPTURE(i);
        CHECK(Classic(IM::PropertyFuncClassSkillsBonus, axe, Prop(67, 0, 1, 1), aCodes[i]) == 1);
        CHECK(Mod(axe, UNITSTAT_item_addclassskills, i) == 1);
    }
    CHECK(Classic(IM::PropertyFuncClassSkillsBonus, axe, Prop(67, 0, 0, 0), aCodes[0]) == 0);
    Classic(IM::PropertyFuncClassSkillsBonus, axe, Prop(67, 0, 1, 1), aCodes[6], 1);
    CHECK(Mod(axe, UNITSTAT_item_addclassskills, 6) == 0);

    CHECK(Classic(IM::PropertyFuncAllSkills, axe, Prop(104, 0, 1, 1), UNITSTAT_item_allskills) == (int32_t)UNITSTAT_item_allskills);
    CHECK(Mod(axe, UNITSTAT_item_allskills) == 1);
    CHECK(Classic(IM::PropertyFuncNoStat, axe, Prop(124, 0, 1, 1), (eD2UnitStat)-1) == 1);
    FreeItem(axe);
}

// PropertyFuncCharges (0016f106): as AddSkillCharges, returning 1.
TEST_CASE("d2common: classic charges pack charges, max and the skill key") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7118, kClassic, 555);
    RefSeed ref = {555, 0};
    CHECK(Classic(IM::PropertyFuncCharges, axe, Prop(243, kTeleport, 16, 2), UNITSTAT_item_charged_skill) == 1);
    const int nCharges = (int)(ref.Roll() % (16 - 2)) + 2 + 1;
    CHECK(Mod(axe, UNITSTAT_item_charged_skill, (kTeleport << 6) + 2) == (16 << 8) + nCharges);
    // Level 0 at ilvl 30: (30 - 18) / 4 + 1 = 4; level -2: (99 - 18) / 2 = 40, 12 / 40 = 0 -> 1.
    Classic(IM::PropertyFuncCharges, axe, Prop(243, kTeleport, 0, 0), UNITSTAT_item_charged_skill);
    CHECK((Mod(axe, UNITSTAT_item_charged_skill, (kTeleport << 6) + 4) >> 8) == 5);
    Classic(IM::PropertyFuncCharges, axe, Prop(243, kTeleport, -8, -2), UNITSTAT_item_charged_skill);
    CHECK((Mod(axe, UNITSTAT_item_charged_skill, (kTeleport << 6) + 1) >> 8) == 9);  // 8 + 8 * 1 / 8
    CHECK(Classic(IM::PropertyFuncCharges, axe, Prop(243, -1, 5, 1), UNITSTAT_item_charged_skill) == 0);
    CHECK(IM::PropertyFuncCharges(0, nullptr, axe, nullptr, UNITSTAT_item_charged_skill, 0, 0, kModFlags, nullptr) == 0);
    FreeItem(axe);
}

// PropertyFuncPackedStat (0016ef62): the by-time packing, read back by GetByTimeAdjustment.
TEST_CASE("d2common: classic packed stats round trip through GetByTimeAdjustment") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7119, kClassic);
    CHECK(Classic(IM::PropertyFuncPackedStat, axe, Prop(195, 2, -10, 50), UNITSTAT_item_armor_bytime) == 1);
    const int nPacked = Mod(axe, UNITSTAT_item_armor_bytime);
    CHECK(nPacked == 2 + ((306 << 10) + 246) * 4);
    uint32_t nPeriod = 0;
    int nMin = 0;
    int nMax = 0;
    CHECK(IM::GetByTimeAdjustment(nPacked, 0, 180, &nPeriod, &nMin, &nMax) == 50);
    CHECK(nPeriod == 2u);
    CHECK(nMin == -10);
    CHECK(nMax == 50);
    FreeItem(axe);
}

// PropertyFuncSimpleStatWithContext (0016ee3c): the param is the value (per-level rows 141-180),
// scaled like the others; enhanced-percent stats maximize first.
TEST_CASE("d2common: classic per-level stats take the param as value") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * buc = NewItem(kBuckler, 7120, kClassic);
    CHECK(Classic(IM::PropertyFuncSimpleStatWithContext, buc, Prop(141, 8, 0, 0), UNITSTAT_item_armor_perlevel) == 1);
    CHECK(Mod(buc, UNITSTAT_item_armor_perlevel) == 8);
    Classic(IM::PropertyFuncSimpleStatWithContext, buc, Prop(143, 4, 0, 0), UNITSTAT_item_hp_perlevel);
    CHECK(Mod(buc, UNITSTAT_item_hp_perlevel) == 4 << 8);
    CHECK(Classic(IM::PropertyFuncSimpleStatWithContext, buc, Prop(141, 0, 0, 0), UNITSTAT_item_armor_perlevel) == 0);
    Classic(IM::PropertyFuncSimpleStatWithContext, buc, Prop(5, 10, 0, 0), UNITSTAT_item_armor_percent);
    CHECK(Root(buc, UNITSTAT_armorclass) == 7);  // buckler maxac 6 + 1
    Classic(IM::PropertyFuncSimpleStatWithContext, buc, Prop(141, 8, 0, 0), UNITSTAT_item_armor_perlevel, 1);
    CHECK(Mod(buc, UNITSTAT_item_armor_perlevel) == 0);
    FreeItem(buc);
}

// PropFuncApplyRolledStatAndMaximize (0016da6e) and PropFuncApplyRolledStat (0016da27).
TEST_CASE("d2common: classic rolled stats maximize only in the enhanced variant") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * buc = NewItem(kBuckler, 7121, kClassic);
    CHECK(Classic(IM::PropFuncApplyRolledStat, buc, Prop(16, 0, 20, 20), UNITSTAT_item_armor_percent) == 1);
    CHECK(Root(buc, UNITSTAT_armorclass) == 0);
    CHECK(Classic(IM::PropFuncApplyRolledStatAndMaximize, buc, Prop(5, 0, 20, 20), UNITSTAT_item_armor_percent) == 1);
    CHECK(Root(buc, UNITSTAT_armorclass) == 7);
    CHECK(Mod(buc, UNITSTAT_item_armor_percent) == 40);
    // Type 1 maximizes too; a zero roll writes nothing.
    SE::SetUnitStat(buc, UNITSTAT_armorclass, 0, 0);
    CHECK(Classic(IM::PropFuncApplyRolledStat, buc, Prop(16, 0, 0, 0), UNITSTAT_item_armor_percent, 0, 1) == 0);
    CHECK(Root(buc, UNITSTAT_armorclass) == 7);
    // Poison max counts poison_count.
    Classic(IM::PropFuncApplyRolledStat, buc, Prop(25, 0, 9, 9), UNITSTAT_poisonmaxdam);
    CHECK(Mod(buc, UNITSTAT_poison_count) == 1);
    FreeItem(buc);
}

// ApplySocketCount (0016e823) and ApplyIndestructible (0016f0a5).
TEST_CASE("d2common: classic sockets and indestructible write the item itself") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * sword = NewItem(kTwoHander, 7122, kClassic);
    CHECK(Classic(IM::ApplySocketCount, sword, Prop(133, 2, 0, 0), UNITSTAT_item_numsockets) == 1);
    CHECK(CItems::CheckItemFlag(sword, ITEMFLAG_SOCKETED, 0, (char *)"") != 0);
    CHECK(Root(sword, UNITSTAT_item_numsockets) == 2);
    Classic(IM::ApplySocketCount, sword, Prop(133, 6, 0, 0), UNITSTAT_item_numsockets);
    CHECK(Root(sword, UNITSTAT_item_numsockets) == 3);  // gemsockets 3

    SE::SetUnitStat(sword, UNITSTAT_maxdurability, 44, 0);
    SE::SetUnitStat(sword, UNITSTAT_durability, 30, 0);
    D2UnitStrc * other = NewItem(kHandAxe, 7123, kClassic);
    SE::SetUnitStat(other, UNITSTAT_maxdurability, 28, 0);
    // With an item as context, the context is the one made indestructible.
    D2SetsTxtFStrc p = Prop(242, 0, 0, 0);
    CHECK(IM::ApplyIndestructible(0, nullptr, sword, &p, (eD2UnitStat)-1, 0, 0, kModFlags, other) == 1);
    CHECK(Root(other, UNITSTAT_maxdurability) == 0);
    CHECK(Root(sword, UNITSTAT_maxdurability) == 44);
    D2cTestUnit * mon = D2cMakeUnit(UNIT_MONSTER);
    CHECK(IM::ApplyIndestructible(0, nullptr, sword, &p, (eD2UnitStat)-1, 0, 0, kModFlags, &mon->u) == 1);
    CHECK(Root(sword, UNITSTAT_maxdurability) == 0);
    CHECK(Root(sword, UNITSTAT_durability) == 0);
    free(mon);
    FreeItem(other);
    FreeItem(sword);
}

// --- ApplyRuneAndGemStats (0016af95) ---

// Types 0 (prefix) and 2 (gem) read up to three mods and stop at a negative code. A classic
// item goes through the version-0 table, an expansion one through properties.txt.
TEST_CASE("d2common: affix mods apply until the first empty one") {
    ENGINE_TEST_REQUIRE_DATA();
    D2MagicAffixTxt * pAffix = (D2MagicAffixTxt *)calloc(1, sizeof(D2MagicAffixTxt));
    pAffix->mod[0].code = 7;   // str
    pAffix->mod[0].min = 5;
    pAffix->mod[0].max = 5;
    pAffix->mod[1].code = 13;  // hp
    pAffix->mod[1].min = 10;
    pAffix->mod[1].max = 10;
    pAffix->mod[2].code = -1;
    const int aVersions[2] = {kClassic, kExpansion};
    for (int v = 0; v < (int)_countof(aVersions); v++) {
        CAPTURE(aVersions[v]);
        D2UnitStrc * axe = NewItem(kHandAxe, 7124, aVersions[v]);
        IM::ApplyRuneAndGemStats(0, nullptr, axe, pAffix, 0, 0);
        CHECK(Mod(axe, UNITSTAT_strength) == 5);
        CHECK(Mod(axe, UNITSTAT_maxhp) == 10 << 8);
        FreeItem(axe);
    }
    // The first mod empty: nothing at all.
    pAffix->mod[0].code = -1;
    D2UnitStrc * axe = NewItem(kHandAxe, 7125);
    IM::ApplyRuneAndGemStats(0, nullptr, axe, pAffix, 0, 0);
    CHECK(Mod(axe, UNITSTAT_maxhp) == 0);
    FreeItem(axe);
    free(pAffix);
}

// gems.txt row 0, chipped amethyst: weapon +40 attack rating (att), helm +3 strength (str),
// shield +8 defense (ac). The gem mod type picks the column.
TEST_CASE("d2common: a gem's mods depend on what it is socketed into") {
    ENGINE_TEST_REQUIRE_DATA();
    D2GemsTxt * pGem = Tbl::GemsGetLine(0);
    REQUIRE(pGem != nullptr);
    const int aVersions[2] = {kClassic, kExpansion};
    for (int v = 0; v < (int)_countof(aVersions); v++) {
        CAPTURE(aVersions[v]);
        D2UnitStrc * a = NewItem(kHandAxe, 7126, aVersions[v]);
        IM::ApplyRuneAndGemStats(2, nullptr, a, (D2MagicAffixTxt *)pGem, 0, 0);
        CHECK(Mod(a, UNITSTAT_tohit) == 40);
        CHECK(Mod(a, UNITSTAT_strength) == 0);
        IM::ApplyRuneAndGemStats(2, nullptr, a, (D2MagicAffixTxt *)pGem, 1, 0);
        CHECK(Mod(a, UNITSTAT_strength) == 3);
        IM::ApplyRuneAndGemStats(5, nullptr, a, (D2MagicAffixTxt *)pGem, 2, 0);
        CHECK(Mod(a, UNITSTAT_armorclass) == 8);
        FreeItem(a);
    }
    // Clearing on a classic item takes the gem out again.
    D2UnitStrc * c = NewItem(kCap, 7127, kClassic);
    IM::ApplyRuneAndGemStats(2, nullptr, c, (D2MagicAffixTxt *)pGem, 1, 0);
    IM::ApplyRuneAndGemStats(2, nullptr, c, (D2MagicAffixTxt *)pGem, 1, 1);
    CHECK(Mod(c, UNITSTAT_strength) == 0);
    FreeItem(c);
}

// uniqueitems.txt row 0, The Gnasher (hand axe): +8 str, 50% open wounds, 20% crushing blow,
// +60-70% enhanced damage. Classic: each percent rolled on its own over 60..69 (max excluded);
// expansion: one roll over 60..70 shared by both.
TEST_CASE("d2common: a unique row applies its properties, classic and expansion") {
    ENGINE_TEST_REQUIRE_DATA();
    for (uint32_t nSeed = 1; nSeed <= 4; nSeed++) {
        CAPTURE(nSeed);
        D2UnitStrc * c = NewItem(kHandAxe, 7128, kClassic, nSeed * 101, QUALITY_UNIQUE, 0);
        RefSeed rc = {nSeed * 101, 0};
        IM::ApplyRuneAndGemStats(3, nullptr, c, nullptr, 0, 0);
        CHECK(Mod(c, UNITSTAT_strength) == 8);
        CHECK(Mod(c, UNITSTAT_item_openwounds) == 50);
        CHECK(Mod(c, UNITSTAT_item_crushingblow) == 20);
        const int nMaxPct = 60 + (int)(rc.Roll() % 10);
        const int nMinPct = 60 + (int)(rc.Roll() % 10);
        CHECK(Mod(c, UNITSTAT_item_maxdamage_percent) == nMaxPct);
        CHECK(Mod(c, UNITSTAT_item_mindamage_percent) == nMinPct);
        CHECK(Root(c, UNITSTAT_maxdamage) == 6);
        CHECK(Root(c, UNITSTAT_mindamage) == 3);
        // Applied again with the clear flag, everything goes back to 0.
        IM::ApplyRuneAndGemStats(3, nullptr, c, nullptr, 0, 1);
        CHECK(Mod(c, UNITSTAT_strength) == 0);
        CHECK(Mod(c, UNITSTAT_item_maxdamage_percent) == 0);
        FreeItem(c);

        D2UnitStrc * x = NewItem(kHandAxe, 7129, kExpansion, nSeed * 101, QUALITY_UNIQUE, 0);
        RefSeed rx = {nSeed * 101, 0};
        IM::ApplyRuneAndGemStats(3, nullptr, x, nullptr, 0, 0);
        const int nPct = 60 + (int)(rx.Roll() % 11);
        CHECK(Mod(x, UNITSTAT_strength) == 8);
        CHECK(Mod(x, UNITSTAT_item_maxdamage_percent) == nPct);
        CHECK(Mod(x, UNITSTAT_item_mindamage_percent) == nPct);
        FreeItem(x);
    }
    // A negative file index finds no row.
    D2UnitStrc * none = NewItem(kHandAxe, 7130, kExpansion, 1, QUALITY_UNIQUE, -1);
    IM::ApplyRuneAndGemStats(3, nullptr, none, nullptr, 0, 0);
    CHECK(Mod(none, UNITSTAT_strength) == 0);
    FreeItem(none);
}

// setitems.txt row 0, Civerb's Ward: +15 defense (ac) and +15% block (block); with addfunc 1 the
// expansion rows aprop1a (mana 21-22) and aprop2a (res-pois 25-26) go to inactive lists in the
// states itemset1 and itemset2. A classic item takes only the first two properties.
TEST_CASE("d2common: a set item's own properties and its inactive bonus lists") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * c = SetItem(kLargeShield, 7131, kCiverbsWard, kClassic);
    IM::ApplyRuneAndGemStats(4, nullptr, c, nullptr, 0, 0);
    CHECK(Mod(c, UNITSTAT_armorclass) == 15);
    CHECK(Mod(c, UNITSTAT_toblock) == 15);
    CHECK(SE::GetStatsByState(c, kSet1) == nullptr);
    FreeItem(c);

    D2UnitStrc * x = SetItem(kLargeShield, 7132, kCiverbsWard, kExpansion);
    RefSeed ref = {1, 0};
    IM::ApplyRuneAndGemStats(4, nullptr, x, nullptr, 0, 0);
    const int nMana = 21 + (int)(ref.Roll() % 2);
    const int nPois = 25 + (int)(ref.Roll() % 2);
    CHECK(Mod(x, UNITSTAT_armorclass) == 15);
    CHECK(InState(x, kSet1, UNITSTAT_maxmana) == nMana << 8);
    CHECK(InState(x, kSet2, UNITSTAT_poisonresist) == nPois);
    CHECK(StateDisabled(x, kSet1));
    CHECK(StateDisabled(x, kSet2));
    CHECK(Total(x, UNITSTAT_maxmana) == 0);

    // Item.cpp UpdateSetItemStates (0017b3db), addfunc 1: bit i of the worn mask enables the
    // bonus of piece i (the item's own index skipped). Civerb's Icon (bit 1) enables itemset1.
    CHECK(D2Common::UpdateSetItemStates(x, 0x3) == 1);
    CHECK(!StateDisabled(x, kSet1));
    CHECK(StateDisabled(x, kSet2));
    CHECK(Total(x, UNITSTAT_maxmana) == nMana << 8);
    CHECK(D2Common::UpdateSetItemStates(x, 0x5) == 1);
    CHECK(StateDisabled(x, kSet1));
    CHECK(!StateDisabled(x, kSet2));
    CHECK(Total(x, UNITSTAT_maxmana) == 0);
    CHECK(Total(x, UNITSTAT_poisonresist) == nPois);
    CHECK(D2Common::UpdateSetItemStates(x, 0x0) == 1);
    CHECK(StateDisabled(x, kSet2));
    FreeItem(x);
}

// UpdateSetItemStates, addfunc 2 (Civerb's Icon): the first (pieces worn - 1) bonuses are on.
// setitems.txt row 1: aprop1a res-cold 25 (itemset1), aprop2a ac 25 (itemset2).
TEST_CASE("d2common: addfunc 2 set bonuses turn on by the number of pieces worn") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * icon = SetItem(kAmulet, 7133, kCiverbsIcon);
    IM::ApplyRuneAndGemStats(4, nullptr, icon, nullptr, 0, 0);
    CHECK(InState(icon, kSet1, UNITSTAT_coldresist) == 25);
    CHECK(InState(icon, kSet2, UNITSTAT_armorclass) == 25);
    CHECK(D2Common::UpdateSetItemStates(icon, 0x3) == 1);  // two pieces
    CHECK(Total(icon, UNITSTAT_coldresist) == 25);
    CHECK(Total(icon, UNITSTAT_armorclass) == 0);
    CHECK(D2Common::UpdateSetItemStates(icon, 0x7) == 1);  // three
    CHECK(Total(icon, UNITSTAT_coldresist) == 25);
    CHECK(Total(icon, UNITSTAT_armorclass) == 25);
    CHECK(D2Common::UpdateSetItemStates(icon, 0x2) == 1);  // one: none
    CHECK(Total(icon, UNITSTAT_coldresist) == 0);
    FreeItem(icon);

    // Not a set item, a set row without addfunc, or not an item: nothing.
    D2UnitStrc * plain = NewItem(kAmulet, 7134);
    CHECK(D2Common::UpdateSetItemStates(plain, 0x3) == 0);
    FreeItem(plain);
    D2UnitStrc * cudgel = SetItem(kGrandScepter, 7135, kCiverbsCudgel);
    CHECK(D2Common::UpdateSetItemStates(cudgel, 0x3) == 0);
    FreeItem(cudgel);
    D2cTestUnit * mon = D2cMakeUnit(UNIT_MONSTER);
    CHECK(D2Common::UpdateSetItemStates(&mon->u, 0x3) == 0);
    free(mon);
}

// ApplySetBonuses (0016b81f) via Item.cpp's ManageSetBonusStatList (0017b529) and
// ProcessSetItemEquip. sets.txt row 0, Civerb's Vestments (3 pieces): two worn give the
// partial bonus res-fire 15; all three add the full set str 15, undead damage 200% (stat 122)
// and res-ltng 25. The owner's list sits in the first free itemset state and holds the set id.
TEST_CASE("d2common: worn set pieces give the owner the set's partial and full bonuses") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = D2cNewUnit(UNIT_PLAYER, 0, 7140, kD2cInventory);
    D2UnitStrc * ward = SetItem(kLargeShield, 7141, kCiverbsWard);
    D2UnitStrc * icon = SetItem(kAmulet, 7142, kCiverbsIcon);
    D2UnitStrc * cudgel = SetItem(kGrandScepter, 7143, kCiverbsCudgel);
    Wear(pl, ward, kLeftArm);
    Wear(pl, icon, kNeck);
    REQUIRE(CItems::GetEquippedSetItemsMask(pl, ward, 1) == 0x3u);

    CHECK(D2Common::ProcessSetItemEquip(pl, ward, 0, 1) == 1);
    CHECK(Total(pl, UNITSTAT_fireresist) == 15);
    CHECK(Total(pl, UNITSTAT_strength) == 0);
    CHECK(SE::GetStatsByState(pl, kSet1) != nullptr);
    CHECK(InState(pl, kSet1, UNITSTAT_value) == 0);  // set 0
    // Unequip mode frees the list again.
    CHECK(D2Common::ProcessSetItemEquip(pl, ward, 1, 0) == 1);
    CHECK(Total(pl, UNITSTAT_fireresist) == 0);
    CHECK(SE::GetStatsByState(pl, kSet1) == nullptr);

    Wear(pl, cudgel, kRightArm);
    REQUIRE(CItems::GetEquippedSetItemsMask(pl, ward, 1) == 0x7u);
    CHECK(D2Common::ManageSetBonusStatList(pl, ward, 0) == 1);
    CHECK(Total(pl, UNITSTAT_fireresist) == 15);
    CHECK(Total(pl, UNITSTAT_strength) == 15);
    CHECK(Total(pl, UNITSTAT_lightresist) == 25);
    CHECK(Total(pl, UNITSTAT_item_undeaddamage_percent) == 200);
    // Applying again rebuilds the same list rather than adding a second one.
    CHECK(D2Common::ManageSetBonusStatList(pl, ward, 0) == 1);
    CHECK(Total(pl, UNITSTAT_strength) == 15);
    CHECK(SE::GetStatsByState(pl, kSet2) == nullptr);
    CHECK(D2Common::ManageSetBonusStatList(pl, ward, 1) == 1);
    CHECK(Total(pl, UNITSTAT_strength) == 0);
    CHECK(Total(pl, UNITSTAT_lightresist) == 0);
    CHECK(D2Common::ManageSetBonusStatList(pl, ward, 1) == 0);  // nothing left to remove

    FreeItem(cudgel);
    FreeItem(icon);
    FreeItem(ward);
    D2cFreeUnit(pl);
}

// ManageSetBonusStatList: a second set takes the next free state, keyed by its set id (sets.txt
// row 1, Hsarus' Defense); the guards refuse modes above 1, non-set items and magic owners.
TEST_CASE("d2common: each set gets its own bonus state on the owner") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = D2cNewUnit(UNIT_PLAYER, 0, 7150, kD2cInventory);
    D2UnitStrc * ward = SetItem(kLargeShield, 7151, kCiverbsWard);
    D2UnitStrc * heel = SetItem(kChainBoots, 7152, kHsarusHeel);
    Wear(pl, ward, kLeftArm);
    Wear(pl, heel, kFeet);
    CHECK(D2Common::ManageSetBonusStatList(pl, ward, 0) == 1);
    CHECK(D2Common::ManageSetBonusStatList(pl, heel, 0) == 1);
    CHECK(InState(pl, kSet2, UNITSTAT_value) == 1);
    // One piece of each: no partial bonus yet.
    CHECK(Total(pl, UNITSTAT_fireresist) == 0);
    CHECK(D2Common::ManageSetBonusStatList(pl, heel, 1) == 1);
    CHECK(SE::GetStatsByState(pl, kSet2) == nullptr);
    CHECK(SE::GetStatsByState(pl, kSet1) != nullptr);
    CHECK(D2Common::ManageSetBonusStatList(pl, ward, 1) == 1);

    CHECK(D2Common::ManageSetBonusStatList(pl, ward, 2) == 0);
    D2UnitStrc * plain = NewItem(kLargeShield, 7153);
    CHECK(D2Common::ManageSetBonusStatList(pl, plain, 0) == 0);
    CHECK(D2Common::ManageSetBonusStatList(nullptr, ward, 0) == 0);
    D2UnitStrc * magicOwner = NewItem(kAmulet, 7154, kExpansion, 1, QUALITY_MAGIC);
    CHECK(D2Common::ManageSetBonusStatList(magicOwner, ward, 0) == 0);
    FreeItem(magicOwner);
    FreeItem(plain);

    // ProcessSetItemEquip guards: no owner, an owner without inventory, a non-item.
    CHECK(D2Common::ProcessSetItemEquip(nullptr, ward, 0, 1) == 0);
    D2UnitStrc * bare = D2cNewUnit(UNIT_PLAYER, 0, 7155);
    CHECK(D2Common::ProcessSetItemEquip(bare, ward, 0, 1) == 0);
    D2cFreeUnit(bare);
    CHECK(D2Common::ProcessSetItemEquip(pl, pl, 0, 1) == 0);

    FreeItem(heel);
    FreeItem(ward);
    D2cFreeUnit(pl);
}

// ApplySetBonuses' own guards: no apply flags, not a set item.
TEST_CASE("d2common: ApplySetBonuses does nothing without flags or a set item") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = D2cNewUnit(UNIT_PLAYER, 0, 7160, kD2cInventory);
    D2UnitStrc * ward = SetItem(kLargeShield, 7161, kCiverbsWard);
    D2UnitStrc * icon = SetItem(kAmulet, 7162, kCiverbsIcon);
    Wear(pl, ward, kLeftArm);
    Wear(pl, icon, kNeck);
    IM::ApplySetBonuses(pl, ward, 0);
    CHECK(Total(pl, UNITSTAT_fireresist) == 0);
    D2UnitStrc * plain = NewItem(kLargeShield, 7163);
    IM::ApplySetBonuses(pl, plain, kSet1);
    CHECK(Total(pl, UNITSTAT_fireresist) == 0);
    IM::ApplySetBonuses(pl, nullptr, kSet1);
    // With a flag the partial bonus goes to the owner's list of that state.
    IM::ApplySetBonuses(pl, ward, kSet1);
    CHECK(InState(pl, kSet1, UNITSTAT_fireresist) == 15);
    FreeItem(plain);
    FreeItem(icon);
    FreeItem(ward);
    D2cFreeUnit(pl);
}

// ApplyRunewordProperties (0016bdbb): one property on the item, then the ethereal bonus if the
// item is ethereal.
TEST_CASE("d2common: runeword properties apply and ethereal items get the bonus again") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * axe = NewItem(kHandAxe, 7170);
    D2SetsTxtFStrc p = Prop(7, 0, 6, 6);
    IM::ApplyRunewordProperties(axe, &p, 1);
    CHECK(Mod(axe, UNITSTAT_strength) == 6);
    CHECK(Root(axe, UNITSTAT_mindamage) == 0);
    IM::ApplyRunewordProperties(nullptr, &p, 1);

    CItems::EditItemDataItemFlag(axe, ITEMFLAG_ETHEREAL, 1);
    SE::SetUnitStat(axe, UNITSTAT_mindamage, 4, 0);
    SE::SetUnitStat(axe, UNITSTAT_maxdamage, 10, 0);
    IM::ApplyRunewordProperties(axe, &p, 1);
    CHECK(Mod(axe, UNITSTAT_strength) == 12);
    CHECK(Root(axe, UNITSTAT_mindamage) == 6);
    CHECK(Root(axe, UNITSTAT_maxdamage) == 15);
    FreeItem(axe);
}

// The classic handlers' own rolls: bounds swapped when reversed, the max excluded on a classic
// item and included on an expansion one, one roll per handler call.
TEST_CASE("d2common: classic handlers roll their ranges from the item seed") {
    ENGINE_TEST_REQUIRE_DATA();
    for (uint32_t nSeed = 1; nSeed <= 6; nSeed++) {
        CAPTURE(nSeed);
        D2UnitStrc * c = NewItem(kCap, 7180, kClassic, nSeed * 977);
        RefSeed rc = {nSeed * 977, 0};
        Classic(IM::PropertyFuncMinDamage, c, Prop(27, 0, 8, 4), UNITSTAT_mindamage);
        const int nMin = 4 + (int)(rc.Roll() % 4);
        CHECK(Mod(c, UNITSTAT_mindamage) == nMin);
        CHECK(Mod(c, UNITSTAT_item_throw_mindamage) == nMin);
        Classic(IM::PropertyFuncMaxDamage, c, Prop(28, 0, 8, 4), UNITSTAT_maxdamage);
        CHECK(Mod(c, UNITSTAT_maxdamage) == 4 + (int)(rc.Roll() % 4));
        Classic(IM::PropertyFuncElemSkillBonus, c, Prop(103, 0, 3, 1), UNITSTAT_item_elemskill);
        CHECK(Mod(c, UNITSTAT_item_elemskill, 1) == 1 + (int)(rc.Roll() % 2));
        Classic(IM::PropertyFuncClassSkillsBonus, c, Prop(67, 0, 3, 1), UNITSTAT_item_addclassskills);
        CHECK(Mod(c, UNITSTAT_item_addclassskills, 0) == 1 + (int)(rc.Roll() % 2));
        FreeItem(c);

        D2UnitStrc * x = NewItem(kCap, 7181, kExpansion, nSeed * 977);
        RefSeed rx = {nSeed * 977, 0};
        Classic(IM::PropertyFuncMinDamage, x, Prop(27, 0, 8, 4), UNITSTAT_mindamage);
        CHECK(Mod(x, UNITSTAT_secondary_mindamage) == 4 + (int)(rx.Roll() % 5));
        Classic(IM::PropertyFuncMaxDamage, x, Prop(28, 0, 4, 8), UNITSTAT_maxdamage);
        CHECK(Mod(x, UNITSTAT_item_throw_maxdamage) == 4 + (int)(rx.Roll() % 5));
        Classic(IM::PropertyFuncElemSkillBonus, x, Prop(103, 0, 1, 3), UNITSTAT_item_elemskill);
        CHECK(Mod(x, UNITSTAT_item_elemskill, 1) == 1 + (int)(rx.Roll() % 3));
        Classic(IM::PropertyFuncClassSkillsBonus, x, Prop(67, 0, 1, 3), UNITSTAT_item_addclassskills);
        CHECK(Mod(x, UNITSTAT_item_addclassskills, 0) == 1 + (int)(rx.Roll() % 3));
        Classic(IM::PropertyFuncSingleSkillBonus, x, Prop(123, kTeleport, 3, 1), UNITSTAT_item_singleskill);
        CHECK(Mod(x, UNITSTAT_item_singleskill, kTeleport) == 1 + (int)(rx.Roll() % 3));
        FreeItem(x);
    }
}
