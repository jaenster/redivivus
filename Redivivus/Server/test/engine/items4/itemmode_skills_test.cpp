// Redivivus' own code, not recovered from any Blizzard binary.
//
// The weapon-skill check that runs after a weapon change (sCheckWeaponSkills, 1.14d mac 001ba44b):
// a thrown-only weapon (itemtypes.txt tpot: Thrown Weapon, not Melee) in a hand forces Throw on the
// left skill and Left Hand Throw on the right one when the selected skill cannot use it.
#include "Redivivus/Server/test/engine/items4/items4_fixture.h"

using namespace items4;

namespace {

namespace Inv = D2Common::INVENTORY::Inventory;
namespace IMode = D2Game::ITEMS::ItemMode;

// Takes the item off its body location and frees it.
void Strip(UNIT * pUnit, EINVBODYLOC eLoc) {
    UNIT * pItem = Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, eLoc);
    if (!pItem) {
        return;
    }
    const uint32_t nGuid = UnitGetId(pItem);
    IMode::RemoveItemFromCurrentLocation(d2game_items::Town().pGame, pUnit, pItem);
    UNIT * pStill = D2Game::UNIT::SUnit::FindUnitFromTable(d2game_items::Town().pGame, UNIT_ITEM, nGuid);
    if (pStill && HandItem(pUnit) == pStill) {
        Inv::SetCursorItem(pUnit->pInventory, nullptr);
        d2game_items::FreeItem(pStill);
    }
}

int SkillIdOf(D2SkillStrc * pSkill) {
    return pSkill ? (int)D2Common::Skills::SkillsGetType(pSkill, __FILE__, __LINE__) : -1;
}

}  // namespace

TEST_CASE("items4: throwing potions in both hands select Throw and Left Hand Throw") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4ThrowPot");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    const std::vector<uint32_t> aKeep = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM);
    // The barbarian starts with a hand axe and a buckler (charstats.txt item1/item2).
    Strip(pUnit, INVBODYLOC_RARM);
    Strip(pUnit, INVBODYLOC_LARM);
    REQUIRE(Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, INVBODYLOC_RARM) == nullptr);
    REQUIRE(Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, INVBODYLOC_LARM) == nullptr);
    REQUIRE(SkillIdOf(D2Common::Units::GetLeftSkill(pUnit)) == SKILL_ATTACK);
    // weapons.txt ops (Oil Potion): type tpot. With Attack selected, sCanUseSkillWithWeapon answers 0
    // (skills.txt Attack has no thrown itypea1), so the left skill is re-initialised to Throw.
    UNIT * pRight = d2game_items::WearItem(pUnit, "ops", INVBODYLOC_RARM);
    REQUIRE(pRight != nullptr);
    CHECK(SkillIdOf(D2Common::Units::GetLeftSkill(pUnit)) == SKILL_THROW);
    // A second one in the other hand (the barbarian can hold two one-hand weapons): the right skill
    // becomes Left Hand Throw.
    UNIT * pLeft = d2game_items::WearItem(pUnit, "gps", INVBODYLOC_LARM);
    if (pLeft) {
        CHECK(SkillIdOf(D2Common::Units::GetRightSkill(pUnit)) == SKILL_LEFTHANDTHROW);
    }
    // Any later validation snapshots the selected skills (sCheckItemForPlayer) and keeps them, as the
    // skill is still the active one (sRestoreSelectedSkills).
    REQUIRE(d2game_items::WearItem(pUnit, "cap", INVBODYLOC_HEAD) != nullptr);
    CHECK(SkillIdOf(D2Common::Units::GetLeftSkill(pUnit)) == SKILL_THROW);
    if (pLeft) {
        CHECK(SkillIdOf(D2Common::Units::GetRightSkill(pUnit)) == SKILL_LEFTHANDTHROW);
    }
    D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aKeep);
}
