// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common skills, third round (Skills/Skills.cpp): CanUseSkill's weapon, ammunition and item
// charge checks on units carrying items, item-granted skills, the mastery and thrown-weapon bonus
// lookups by item type, kick damage from boots, arrow modifiers, prerequisites, and, in the shared
// game's world, line of sight and the teleport destination. Values come from skills.txt,
// items.txt (weapons/armor/misc), itemtypes.txt and itemstatcost.txt (1.13c/1.14d) worked through
// the decompiled code.
#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2SkillStrc.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Monsters/Spawn.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace SK = D2Common::Skills;
namespace SE = D2Common::Stats::StatsEx;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace CItems = D2Common::ITEMS::Items;

namespace {

// items.txt codes.
const uint32_t kShortBow = 0x20776273;  // "sbw ", type bow, shoots aqv
const uint32_t kArrows = 0x20767161;    // "aqv ", arrows, maxstack 350
const uint32_t kKnife = 0x20666b74;     // "tkf ", type tkni (thrown, knife)
const uint32_t kHandAxe = 0x20786168;   // "hax ", type axe
const uint32_t kBoots = 0x2074626c;     // "lbt ", Boots: mindam 3, maxdam 8, StrBonus 120
const uint32_t kCrossbow = 0x2062786c;  // "lxb ", Light Crossbow, wclass xbw

const int kRightArm = 4;
const int kLeftArm = 5;
const int kFeet = 9;

struct TestUnit {
    D2UnitStrc u;
    D2DynamicPathStrc dyn;
};

// A unit with a root stat list, an empty skill list, a dynamic path and an inventory.
D2UnitStrc * NewUnit(eD2UnitType eType, int nClass) {
    TestUnit * t = (TestUnit *)calloc(1, sizeof(TestUnit));
    t->u.eUnitType = eType;
    t->u.nClassId = nClass;
    t->u.nUnitGUID = 1;
    t->u.pPath.pDynamicPath = &t->dyn;
    t->dyn.pOwner = &t->u;
    SE::AllocStatListEx(&t->u, 0, nullptr, nullptr);
    t->u.pSkillsList = SK::CreateSkillsList(nullptr);
    Inv::CreatePlayerInventory(nullptr, &t->u);
    return &t->u;
}

void FreeUnit(D2UnitStrc * pUnit) {
    Inv::FreeInventory(pUnit->pInventory);
    SK::FreeSkillList(pUnit);
    SE::FreeStatListMemory(pUnit);
    free(pUnit);
}

struct Item {
    D2UnitStrc u;
    D2StaticPathStrc path;
};

D2UnitStrc * NewItem(uint32_t nCode, int32_t nGuid) {
    Item * t = (Item *)calloc(1, sizeof(Item));
    t->u.eUnitType = UNIT_ITEM;
    t->u.nClassId = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nCode);
    t->u.nUnitGUID = nGuid;
    t->u.pPath.pStaticPath = &t->path;
    CItems::CreateDataItem(nullptr, &t->u);
    CItems::SetItemQuality(&t->u, QUALITY_NORMAL);
    return &t->u;
}

void FreeItem(D2UnitStrc * pItem) {
    if (pItem->pStatsEx) {
        SE::FreeStatListMemory(pItem);
    }
    CItems::Free(nullptr, pItem);
    free(pItem);
}

void ItemStat(D2UnitStrc * pItem, eD2UnitStat eStat, int32_t nValue, uint16_t nLayer = 0) {
    if (!pItem->pStatsEx) {
        SE::AllocStatListEx(pItem, 0, nullptr, nullptr);
    }
    SE::SetUnitStat(pItem, eStat, nValue, nLayer);
}

void Wear(D2UnitStrc * pUnit, D2UnitStrc * pItem, int nLoc) {
    pItem->pUnitData.pUnitDataItem->eBodyLoc = (eD2BodyLoc)nLoc;
    pItem->eAnimMode.ePlayerMode = (eD2PlayerAnimMode)1;   // itemmodes: equip
    REQUIRE(Inv::GetItemAtBodyLoc(pUnit->pInventory, pItem, nLoc) == 1);
}

D2SkillStrc * Learn(D2UnitStrc * pUnit, eD2Skills eSkill, int nLevel) {
    SK::AddSkill(pUnit, eSkill, nLevel, 0, nullptr, 0);
    return SK::GetSkillByIdAndOwner(pUnit, eSkill, -1);
}

const D2ItemsTxt * Txt(uint32_t nCode) {
    return D2Common::DATATBLS::ItemTbls::ItemsGetLine(D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nCode));
}

const eD2Skills kThrow = 2;           // skills.txt Throw: itypea1 thro, range 2
const eD2Skills kMultipleShot = 12;   // itypea1 miss, mana 4 << 8 at level 1
const eD2Skills kFireBolt = 36;
const eD2Skills kBash = 126;          // itypea1 mele, range 1
const eD2Skills kLeapAttack = 143;
const eD2Skills kConcentrate = 144;
const eD2Skills kWhirlwind = 151;     // reqskill1 Leap Attack, reqskill2 Concentrate, reqlevel 30

// The shared game's Blood Moor (the Rogue Encampment if that fails), as d2game_units/units_world.h
// finds it, for the cases that need a room.
struct World {
    ::SGAMEDATA * pGame = nullptr;
    D2RoomStrc * pRoom = nullptr;
    int nX = 0;
    int nY = 0;
    eD2LevelId eLevel = 0;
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
            tWorld.eLevel = aLevels[i];
            return &tWorld;
        }
    }
    return nullptr;
}

// A monster spawned into the world, freed when the scope ends.
struct Spawned {
    D2UnitStrc * pUnit = nullptr;
    Spawned(int nClass, int nDx, int nDy) {
        World * w = GetWorld();
        pUnit = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, nClass, w->nX + nDx, w->nY + nDy, 1);
    }
    ~Spawned() {
        if (pUnit) {
            D2Game::UNIT::SUnit::FreeServerUnit(GetWorld()->pGame, pUnit);
        }
    }
    Spawned(const Spawned &) = delete;
    Spawned & operator=(const Spawned &) = delete;
};

}  // namespace

// Multiple Shot needs a missile weapon (itypea1 miss) and, as the bow shoots arrows (itemtypes.txt
// bow Shoots aqv), a quiver of them in the other hand with a quantity left (sCheckItemTypeRequirement,
// 00189eb7); then 4 mana (mana 4, manashift 8: 4 << 8).
TEST_CASE("d2common: Multiple Shot needs a bow, arrows left in the quiver and its mana") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * ama = NewUnit(UNIT_PLAYER, 0);
    D2SkillStrc * pSkill = Learn(ama, kMultipleShot, 1);
    REQUIRE(pSkill != nullptr);
    SE::SetUnitStat(ama, UNITSTAT_mana, 4 << 8, 0);

    CHECK(SK::CanUseSkill(ama, pSkill) == 2);    // empty hands
    D2UnitStrc * bow = NewItem(kShortBow, 10);
    Wear(ama, bow, kRightArm);
    CHECK(SK::CanUseSkill(ama, pSkill) == 2);    // no arrows
    D2UnitStrc * arrows = NewItem(kArrows, 11);
    Wear(ama, arrows, kLeftArm);
    ItemStat(arrows, UNITSTAT_quantity, 0);
    CHECK(SK::CanUseSkill(ama, pSkill) == 2);    // an empty quiver
    ItemStat(arrows, UNITSTAT_quantity, 40);
    CHECK(SK::CanUseSkill(ama, pSkill) == 0);
    SE::SetUnitStat(ama, UNITSTAT_mana, (4 << 8) - 1, 0);
    CHECK(SK::CanUseSkill(ama, pSkill) == 1);    // one 256th short
    SE::SetUnitStat(ama, UNITSTAT_mana, 4 << 8, 0);

    // A broken bow fails the type check (*psSkillFields is the skill id, not Attack).
    bow->pUnitData.pUnitDataItem->dwItemFlags = (eD2ItemFlag)0x100;
    CHECK(SK::CanUseSkill(ama, pSkill) == 2);
    bow->pUnitData.pUnitDataItem->dwItemFlags = (eD2ItemFlag)0;
    // Bash needs a melee weapon (itypea1 mele): a bow is not one.
    D2SkillStrc * pBash = Learn(ama, kBash, 1);
    SE::SetUnitStat(ama, UNITSTAT_mana, 100 << 8, 0);
    CHECK(SK::CanUseSkill(ama, pBash) == 2);

    FreeItem(arrows);
    FreeItem(bow);
    FreeUnit(ama);
}

// Throw (HasRequiredWeaponOrQuantity case 2): a class that cannot dual-wield throws only its
// primary weapon (GetEquippedWeaponInfo's primary flag), and it must be throwable (itemtypes.txt
// tkni Throwable); Throw's mana is 0.
TEST_CASE("d2common: Throw needs a throwable primary weapon") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * ama = NewUnit(UNIT_PLAYER, 0);
    D2SkillStrc * pSkill = Learn(ama, kThrow, 1);
    REQUIRE(pSkill != nullptr);
    D2UnitStrc * knives = NewItem(kKnife, 20);
    Wear(ama, knives, kRightArm);
    CHECK(SK::CanUseSkill(ama, pSkill) == 2);   // not the primary weapon
    ama->pInventory->dwPrimaryWeaponGUID = 20;
    CHECK(SK::CanUseSkill(ama, pSkill) == 0);
    FreeItem(knives);
    D2UnitStrc * axe = NewItem(kHandAxe, 21);
    Wear(ama, axe, kRightArm);
    ama->pInventory->dwPrimaryWeaponGUID = 21;
    CHECK(SK::CanUseSkill(ama, pSkill) == 2);   // an axe is not throwable
    FreeItem(axe);
    FreeUnit(ama);
}

// An item-granted skill (AddOrRemoveItemSkill, 0018702b) is its own list node keyed by the item's
// GUID; it is paid with its charges (sHasEnoughManaForSkill) and needs the item's charged-skill stat
// (layer level | skill << 6) to show charges left (sCheckItemChargesRemaining).
TEST_CASE("d2common: item-granted skills keep their charges and need them to be used") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * sorc = NewUnit(UNIT_PLAYER, 1);
    D2UnitStrc * staff = NewItem(kHandAxe, 30);
    Wear(sorc, staff, kRightArm);
    Learn(sorc, SKILL_Attack, 1);
    SK::SelectSkillLeft(sorc, SKILL_Attack, -1);
    SK::SelectSkillRight(sorc, SKILL_Attack, -1);

    SK::AddOrRemoveItemSkill(sorc, 30, kFireBolt, 3, 5, 0);
    D2SkillStrc * pItemSkill = SK::GetSkillByIdAndOwner(sorc, kFireBolt, 30);
    REQUIRE(pItemSkill != nullptr);
    CHECK(SK::GetSkillByIdAndOwner(sorc, kFireBolt, -1) == nullptr);
    int32_t nLevel = pItemSkill->nLevel;
    int32_t nCharges = pItemSkill->nCharges;
    int32_t nGuid = pItemSkill->nOwnerGUID;
    CHECK(nLevel == 3);
    CHECK(nCharges == 5);
    CHECK(nGuid == 30);
    CHECK(pItemSkill->bItemSkill == 1);
    // skills.txt Fire Bolt anim SC (10) is one of the kept modes (7, 8, 10, 11, 18).
    int32_t nMode = pItemSkill->nMode;
    CHECK(nMode == 10);
    int32_t nOwner = 0;
    eD2Skills eId = 0;
    int32_t nOutLevel = 0;
    int32_t nOutCharges = 0;
    CHECK(SK::GetSkillData(pItemSkill, &nOwner, &eId, &nOutLevel, &nOutCharges) == 1);
    CHECK(nOwner == 30);
    CHECK(eId == kFireBolt);
    CHECK(nOutLevel == 3);
    CHECK(nOutCharges == 5);

    // The item holds 5 of 5 charges at level 3: stat 204 layer 3 | (36 << 6), value charges | max << 8.
    const uint16_t nLayer = (uint16_t)(3 + (kFireBolt << 6));
    ItemStat(staff, UNITSTAT_item_charged_skill, 5 | (5 << 8), nLayer);
    CHECK(SK::CanUseSkill(sorc, pItemSkill) == 0);
    ItemStat(staff, UNITSTAT_item_charged_skill, 0 | (5 << 8), nLayer);
    CHECK(SK::CanUseSkill(sorc, pItemSkill) == 2);
    ItemStat(staff, UNITSTAT_item_charged_skill, 5 | (5 << 8), nLayer);

    // Updating keeps the node and sets level and charges; no charges left is no mana (1).
    SK::AddOrRemoveItemSkill(sorc, 30, kFireBolt, 4, 0, 0);
    CHECK(SK::GetSkillByIdAndOwner(sorc, kFireBolt, 30) == pItemSkill);
    nLevel = pItemSkill->nLevel;
    CHECK(nLevel == 4);
    CHECK(SK::CanUseSkill(sorc, pItemSkill) == 1);

    // Another item's grant of the same skill is a second node; skills whose anim is not kept get
    // mode 10 (Attack: anim A1 is 7 and kept, Kick: anim KK 12 is not).
    SK::AddOrRemoveItemSkill(sorc, 31, kFireBolt, 1, 1, 0);
    SK::AddOrRemoveItemSkill(sorc, 31, SKILL_Kick, 1, 1, 0);
    SK::AddOrRemoveItemSkill(sorc, 31, SKILL_Attack, 1, 1, 0);
    D2SkillStrc * pSecond = SK::GetSkillByIdAndOwner(sorc, kFireBolt, 31);
    CHECK(pSecond != nullptr);
    CHECK(pSecond != pItemSkill);
    nMode = SK::GetSkillByIdAndOwner(sorc, SKILL_Kick, 31)->nMode;
    CHECK(nMode == 10);
    nMode = SK::GetSkillByIdAndOwner(sorc, SKILL_Attack, 31)->nMode;
    CHECK(nMode == 7);

    // Ignored: a level below 1, an unknown skill, a monster.
    SK::AddOrRemoveItemSkill(sorc, 32, kFireBolt, 0, 1, 0);
    CHECK(SK::GetSkillByIdAndOwner(sorc, kFireBolt, 32) == nullptr);
    SK::AddOrRemoveItemSkill(sorc, 32, (eD2Skills)-1, 1, 1, 0);
    D2UnitStrc * mon = NewUnit(UNIT_MONSTER, 0);
    SK::AddOrRemoveItemSkill(mon, 32, kFireBolt, 1, 1, 0);
    CHECK(SK::GetFirstSkill(mon->pSkillsList) == nullptr);
    FreeUnit(mon);

    // Removal: a selected item skill falls back to Attack on that side; the node is freed.
    sorc->pSkillsList->pLeftSkill = pItemSkill;
    sorc->pSkillsList->pCurrentSkill = pItemSkill;
    SK::AddOrRemoveItemSkill(sorc, 30, kFireBolt, 1, 0, 1);
    CHECK(SK::GetSkillByIdAndOwner(sorc, kFireBolt, 30) == nullptr);
    CHECK(SK::GetSkillByIdAndOwner(sorc, kFireBolt, 31) == pSecond);
    CHECK(sorc->pSkillsList->pLeftSkill == SK::GetSkillByIdAndOwner(sorc, SKILL_Attack, -1));
    CHECK(sorc->pSkillsList->pCurrentSkill == nullptr);
    sorc->pSkillsList->pRightSkill = pSecond;
    SK::AddOrRemoveItemSkill(sorc, 31, kFireBolt, 1, 0, 1);
    CHECK(SK::GetSkillByIdAndOwner(sorc, kFireBolt, 31) == nullptr);
    CHECK(sorc->pSkillsList->pRightSkill == SK::GetSkillByIdAndOwner(sorc, SKILL_Attack, -1));
    SK::AddOrRemoveItemSkill(sorc, 31, SKILL_Kick, 1, 0, 1);
    SK::AddOrRemoveItemSkill(sorc, 31, SKILL_Attack, 1, 0, 1);
    CHECK(SK::GetSkillByIdAndOwner(sorc, SKILL_Attack, 31) == nullptr);
    CHECK(SK::GetSkillByIdAndOwner(sorc, SKILL_Attack, -1) != nullptr);

    FreeItem(staff);
    FreeUnit(sorc);
}

// The weapon masteries' stats carry the item type as their layer (skills.txt passiveitype):
// GetItemBonusDamage takes the best value of melee_th/dmg/crit (342-344) whose type the item is;
// a thrown-weapon skill on a throwable item takes throw_th/dmg/crit (345-347) instead.
TEST_CASE("d2common: mastery bonuses are the best value for the item's types") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * barb = NewUnit(UNIT_PLAYER, 4);
    D2SkillStrc * pBash = Learn(barb, kBash, 1);
    D2SkillStrc * pThrow = Learn(barb, kThrow, 1);
    D2UnitStrc * axe = NewItem(kHandAxe, 40);
    D2UnitStrc * knives = NewItem(kKnife, 41);

    CHECK(SK::GetItemBonusDamage(barb, axe, pBash, 0) == 0);
    // itemtypes.txt: axe (28) is a melee weapon (mele, 46); the sword type (30) is not the axe's.
    SE::SetUnitStat(barb, UNITSTAT_passive_mastery_melee_th, 40, ITEMTYPE_Axe);
    SE::SetUnitStat(barb, UNITSTAT_passive_mastery_melee_th, 70, ITEMTYPE_Sword);
    CHECK(SK::GetItemBonusDamage(barb, axe, pBash, 0) == 40);
    SE::SetUnitStat(barb, UNITSTAT_passive_mastery_melee_th, 55, ITEMTYPE_MeleeWeapon);
    CHECK(SK::GetItemBonusDamage(barb, axe, pBash, 0) == 55);
    SE::SetUnitStat(barb, UNITSTAT_passive_mastery_melee_dmg, 25, ITEMTYPE_Axe);
    SE::SetUnitStat(barb, UNITSTAT_passive_mastery_melee_crit, 9, ITEMTYPE_Axe);
    CHECK(SK::GetItemBonusDamage(barb, axe, pBash, 1) == 25);
    CHECK(SK::GetItemBonusDamage(barb, axe, pBash, 2) == 9);
    CHECK(SK::GetItemBonusDamage(barb, axe, pBash, 3) == 0);
    CHECK(SK::GetItemBonusDamage(barb, nullptr, pBash, 0) == 0);
    CHECK(SK::GetItemBonusDamage(nullptr, axe, pBash, 0) == 0);
    // No skill given: the current one (none) is used; the axe is not throwable, so melee.
    CHECK(SK::GetItemBonusDamage(barb, axe, nullptr, 1) == 25);

    // Throwing knives (tkni) with Throw: the throw stats only, even when there are none.
    CHECK(SK::GetItemBonusDamage(barb, knives, pThrow, 0) == 0);
    SE::SetUnitStat(barb, UNITSTAT_passive_mastery_throw_th, 30, ITEMTYPE_ThrowingKnife);
    SE::SetUnitStat(barb, UNITSTAT_passive_mastery_throw_dmg, 12, ITEMTYPE_ThrownWeapon);
    SE::SetUnitStat(barb, UNITSTAT_passive_mastery_throw_crit, 4, ITEMTYPE_Javelin);
    CHECK(SK::GetItemBonusDamage(barb, knives, pThrow, 0) == 30);
    CHECK(SK::GetItemBonusDamage(barb, knives, pThrow, 1) == 12);
    CHECK(SK::GetItemBonusDamage(barb, knives, pThrow, 2) == 0);   // a knife is no javelin
    CHECK(SK::GetThrownWeaponBonus(barb, knives, pThrow, 0, nullptr) == 30);
    CHECK(SK::GetThrownWeaponBonus(barb, knives, pThrow, 3, nullptr) == 0);
    CHECK(SK::GetThrownWeaponBonus(barb, axe, pThrow, 0, nullptr) == 0);     // not throwable
    CHECK(SK::GetThrownWeaponBonus(barb, knives, pBash, 0, nullptr) == 0);   // Bash is melee
    CHECK(SK::GetThrownWeaponBonus(barb, knives, nullptr, 0, nullptr) == 0); // no current skill
    // Bash with knives (a melee weapon too: tkni is a knife, knif is mele): the melee stats.
    CHECK(SK::GetItemBonusDamage(barb, knives, pBash, 0) == 55);

    FreeItem(axe);
    FreeItem(knives);
    FreeUnit(barb);
}

// CalcKickDamage (Skills.cpp): the kick damage stat is added to both ends; boots add their
// items.txt mindam/maxdam plus the kick stat, and their StrBonus/DexBonus percent of strength and
// dexterity, damagepercent and maxdamage percent go to the percent.
TEST_CASE("d2common: kick damage adds the boots' damage and their strength bonus") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * sin = NewUnit(UNIT_PLAYER, 6);
    const D2ItemsTxt * pBoots = Txt(kBoots);
    REQUIRE(pBoots != nullptr);
    const int nMin = pBoots->nMinDam;
    const int nMax = pBoots->nMaxDam;
    const int nStrBonus = pBoots->nStrBonus;
    const int nDexBonus = pBoots->nDexBonus;
    CHECK(nMin == 3);    // armor.txt Boots
    CHECK(nMax == 8);

    SE::SetUnitStat(sin, UNITSTAT_item_kickdamage, 4, 0);
    SE::SetUnitStat(sin, UNITSTAT_strength, 50, 0);
    SE::SetUnitStat(sin, UNITSTAT_dexterity, 30, 0);
    SE::SetUnitStat(sin, UNITSTAT_damagepercent, 10, 0);
    SE::SetUnitStat(sin, UNITSTAT_item_maxdamage_percent, 7, 0);
    int a = 1;
    int b = 2;
    int c = 3;
    SK::CalcKickDamage(sin, &a, &b, &c);
    CHECK(a == 1 + 4);
    CHECK(b == 2 + 4);
    CHECK(c == 3);

    D2UnitStrc * boots = NewItem(kBoots, 50);
    Wear(sin, boots, kFeet);
    a = 1;
    b = 2;
    c = 3;
    SK::CalcKickDamage(sin, &a, &b, &c);
    CHECK(a == 1 + 4 + (4 + nMin));
    CHECK(b == 2 + 4 + (4 + nMax));
    CHECK(c == 3 + 7 + 50 * nStrBonus / 100 + 30 * nDexBonus / 100 + 10);

    // A damage percent at or below -90 is held at -90.
    SE::SetUnitStat(sin, UNITSTAT_damagepercent, -500, 0);
    a = 0;
    b = 0;
    c = 0;
    SK::CalcKickDamage(sin, &a, &b, &c);
    CHECK(c == 7 - 90);
    SK::CalcKickDamage(nullptr, &a, &b, &c);   // nothing for no unit
    CHECK(c == 7 - 90);

    FreeItem(boots);
    FreeUnit(sin);
}

// GetArrowModifierSkill (0018984c): a monster's magic or explosive arrow stats name the missile; a
// player's only count with a bow (weapon class 1) or a crossbow (7), and a crossbow without either
// fires bolts; any other weapon is -1.
TEST_CASE("d2common: arrow modifiers come from the stats and the weapon class") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * mon = NewUnit(UNIT_MONSTER, 0);
    int nLevel = -1;
    CHECK(SK::GetArrowModifierSkill(mon, &nLevel) == 0);
    SE::SetUnitStat(mon, UNITSTAT_item_explosivearrow, 3, 0);
    CHECK(SK::GetArrowModifierSkill(mon, &nLevel) == MISSILE_Explodingarrow);
    CHECK(nLevel == 3);
    SE::SetUnitStat(mon, UNITSTAT_item_magicarrow, 2, 0);
    CHECK(SK::GetArrowModifierSkill(mon, &nLevel) == MISSILE_Magicarrow);
    CHECK(nLevel == 2);
    CHECK(SK::GetArrowModifierSkill(mon, nullptr) == MISSILE_Magicarrow);
    CHECK(SK::GetArrowModifierSkill(nullptr, &nLevel) == 0);
    FreeUnit(mon);

    D2UnitStrc * ama = NewUnit(UNIT_PLAYER, 0);
    CHECK(SK::GetArrowModifierSkill(ama, &nLevel) == -1);     // no weapon
    D2UnitStrc * bow = NewItem(kShortBow, 60);
    Wear(ama, bow, kRightArm);
    ama->pInventory->dwPrimaryWeaponGUID = 60;
    CHECK(SK::GetArrowModifierSkill(ama, &nLevel) == 0);
    SE::SetUnitStat(ama, UNITSTAT_item_explosivearrow, 5, 0);
    nLevel = -1;
    CHECK(SK::GetArrowModifierSkill(ama, &nLevel) == MISSILE_Explodingarrow);
    CHECK(nLevel == 5);
    SE::SetUnitStat(ama, UNITSTAT_item_magicarrow, 1, 0);
    CHECK(SK::GetArrowModifierSkill(ama, nullptr) == MISSILE_Magicarrow);
    FreeItem(bow);

    D2UnitStrc * xbow = NewItem(kCrossbow, 61);
    Wear(ama, xbow, kRightArm);
    ama->pInventory->dwPrimaryWeaponGUID = 61;
    CHECK(SK::GetArrowModifierSkill(ama, nullptr) == MISSILE_Magicarrow);
    SE::SetUnitStat(ama, UNITSTAT_item_magicarrow, 0, 0);
    CHECK(SK::GetArrowModifierSkill(ama, nullptr) == MISSILE_Explodingarrow);
    SE::SetUnitStat(ama, UNITSTAT_item_explosivearrow, 0, 0);
    CHECK(SK::GetArrowModifierSkill(ama, nullptr) == MISSILE_Bolt);
    FreeItem(xbow);

    D2UnitStrc * axe = NewItem(kHandAxe, 62);
    Wear(ama, axe, kRightArm);
    ama->pInventory->dwPrimaryWeaponGUID = 62;
    SE::SetUnitStat(ama, UNITSTAT_item_magicarrow, 1, 0);
    CHECK(SK::GetArrowModifierSkill(ama, nullptr) == -1);
    FreeItem(axe);
    FreeUnit(ama);
}

// Whirlwind (skills.txt 151) needs character level 30, Leap Attack (reqskill1) and Concentrate
// (reqskill2) at a level above 0 (SkillCalcIfWeCanSkillThisSkill).
TEST_CASE("d2common: Whirlwind needs level 30 and both prerequisites learned") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * barb = NewUnit(UNIT_PLAYER, 4);
    Learn(barb, kBash, 1);   // a skill list that is not empty
    SE::SetUnitStat(barb, UNITSTAT_level, 30, 0);
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(barb, kWhirlwind) == 0);
    Learn(barb, kLeapAttack, 1);
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(barb, kWhirlwind) == 0);
    Learn(barb, kConcentrate, 0);   // in the list at level 0
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(barb, kWhirlwind) == 0);
    Learn(barb, kConcentrate, 1);
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(barb, kWhirlwind) == 1);
    SE::SetUnitStat(barb, UNITSTAT_level, 29, 0);
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(barb, kWhirlwind) == 0);
    SE::SetUnitStat(barb, UNITSTAT_level, 30, 0);
    Learn(barb, kLeapAttack, 0);
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(barb, kWhirlwind) == 0);
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(barb, (eD2Skills)-1) == 0);
    FreeUnit(barb);
}

// In the shared game's world: a clear line from a point to itself and to a unit standing there;
// FindTeleportPosition (001894f8) refuses a target within melee range (the caster itself, at
// distance 0) and otherwise lands two subtiles past the target along the line, or on free ground
// near it, and outside town answers 1.
TEST_CASE("d2common: line of sight and the teleport destination in a room") {
    ENGINE_TEST_REQUIRE_DATA();
    World * w = GetWorld();
    REQUIRE(w != nullptr);
    CHECK(SK::HasLineOfSight(w->nX, w->nY, w->nX, w->nY, w->pRoom, 0x804) == 1);

    Spawned a(0, 0, 0);   // monstats.txt skeleton1
    REQUIRE(a.pUnit != nullptr);
    const int nAx = D2Common::Units::GetXPosFromDynamicPathUnit(a.pUnit);
    const int nAy = D2Common::Units::GetYPosFromDynamicPathUnit(a.pUnit);
    CHECK(SK::HasLineOfSightToUnit(nAx, nAy, a.pUnit, 0x804) == 1);

    uint32_t nX = 0xdead;
    uint32_t nY = 0xbeef;
    CHECK(SK::FindTeleportPosition(a.pUnit, a.pUnit, &nX, &nY) == 0);
    CHECK(nX == 0xdead);
    CHECK(nY == 0xbeef);

    Spawned b(0, 8, 0);
    REQUIRE(b.pUnit != nullptr);
    const int nBx = D2Common::Units::GetXPosFromDynamicPathUnit(b.pUnit);
    const int nBy = D2Common::Units::GetYPosFromDynamicPathUnit(b.pUnit);
    if (!D2Common::Units::IsInMeleeRange(a.pUnit, b.pUnit, 0)) {
        const uint32_t nResult = SK::FindTeleportPosition(a.pUnit, b.pUnit, &nX, &nY);
        if (nResult) {
            CHECK(w->eLevel == LEVEL_BloodMoor);
            CHECK(abs((int)nX - nBx) <= 6);
            CHECK(abs((int)nY - nBy) <= 6);
        } else {
            CHECK(((nX == 0xdead && nY == 0xbeef) || w->eLevel == LEVEL_RogueEncampment));
        }
    }
}
