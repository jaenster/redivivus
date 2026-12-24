// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Game Player/PlayerModes, the end-of-attack weapon check (PlrModesCheckWeaponQuantityAndDurability):
// an emptied stack of throwing weapons is taken off and replaced from the inventory, a magic one
// breaks instead, and the selected skills are put back afterwards.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Game/Player/PlayerModes.h"
#include "Source/D2Game/Skills/SkillsServer.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace d2game_items;

namespace loop4_modes {

namespace Modes = D2Game::PLAYER::PlayerModes;

constexpr EINVBODYLOC kRightArm = (EINVBODYLOC)4;  // BODYLOC_RARM, the slot the check reads first

UNIT * InHand(UNIT * pPlayer) {
    return Inv::INVENTORYGetBodyItemByLocation(InvOf(pPlayer), kRightArm);
}

}  // namespace loop4_modes

using namespace loop4_modes;

TEST_CASE("loop4 modes: an emptied javelin stack is replaced by the next stack of its class") {
    ENGINE_TEST_REQUIRE_DATA();
    Hero tHero(0, "l4jav");
    REQUIRE(tHero.pPlayer != nullptr);
    UNIT * pHand = WearItem(tHero.pPlayer, "jav", kRightArm);
    REQUIRE(pHand != nullptr);
    UNIT * pSpare = GiveItem(tHero.pPlayer, "jav", 0, 0, true);
    // EquipStoredItem checks the requirements (CheckEquipRequirements); a bare player has 0 in every
    // attribute.
    SetStat(tHero.pPlayer, STATS_STRENGTH, 100);
    SetStat(tHero.pPlayer, STATS_DEXTERITY, 100);
    SetStat(tHero.pPlayer, STATS_LEVEL, 30);
    REQUIRE(pSpare != nullptr);
    // itemtypes.txt Javelin: Throwable 1 and Reload 1, so the empty stack looks for another of its class.
    REQUIRE(CItems::GetTxtItemTypesThrowable(pHand) != 0);
    REQUIRE(CItems::GetTxtItemTypesReload(pHand) != 0);
    const uint32_t nSpare = UnitGetId(pSpare);
    // Not empty: nothing happens.
    Modes::PlrModesCheckWeaponQuantityAndDurability(Town().pGame, tHero.pPlayer);
    CHECK(InHand(tHero.pPlayer) == pHand);
    // Quantity 0: TakeItemFromBodyLoc, ITEMCMD_DELETE on it, and the spare stack equipped in its place.
    SetStat(pHand, STATS_QUANTITY, 0);
    Modes::PlrModesCheckWeaponQuantityAndDurability(Town().pGame, tHero.pPlayer);
    UNIT * pNow = InHand(tHero.pPlayer);
    REQUIRE(pNow != nullptr);
    CHECK(UnitGetId(pNow) == nSpare);
    CHECK(ModeOf(pNow) == ITEM_MODE_INVBODY);
    // The player is put in mode 1 (neutral) for the swap.
    CHECK(UnitGetMode(tHero.pPlayer) == PMODE_NEUTRAL);
}

TEST_CASE("loop4 modes: an emptied magic javelin stack breaks instead of leaving the hand") {
    ENGINE_TEST_REQUIRE_DATA();
    Hero tHero(0, "l4mjav");
    REQUIRE(tHero.pPlayer != nullptr);
    UNIT * pHand = WearItem(tHero.pPlayer, "jav", kRightArm, QUALITY_MAGIC);
    REQUIRE(pHand != nullptr);
    REQUIRE(CItems::CheckItemDataItemQualityIsMagicOrBetter(pHand));
    char szFile[] = "loop4_modes";
    SetStat(pHand, STATS_QUANTITY, 0);
    REQUIRE_FALSE(CItems::ITEMSDataTestFlagsDebug(pHand, ITEM_FLAG_BROKEN, __LINE__, szFile));
    // A weapon of magic quality or better: BreakItem (ITEM_FLAG_BROKEN), and it stays in the slot.
    Modes::PlrModesCheckWeaponQuantityAndDurability(Town().pGame, tHero.pPlayer);
    CHECK(InHand(tHero.pPlayer) == pHand);
    CHECK(CItems::ITEMSDataTestFlagsDebug(pHand, ITEM_FLAG_BROKEN, __LINE__, szFile));
}

TEST_CASE("loop4 modes: the weapon check leaves the selected skills selected") {
    ENGINE_TEST_REQUIRE_DATA();
    Hero tHero(0, "l4skill");
    REQUIRE(tHero.pPlayer != nullptr);
    // skills.txt 10 Jab (Amazon), 6 Magic Arrow: give both and select them right and left.
    constexpr int kJab = 10;
    constexpr int kMagicArrow = 6;
    char szFile[] = "loop4_modes";
    D2Common::Skills::AddSkill(tHero.pPlayer, (eD2Skills)kJab, 1, 0, szFile, 0);
    D2Common::Skills::AddSkill(tHero.pPlayer, (eD2Skills)kMagicArrow, 1, 0, szFile, 0);
    D2Game::SKILLS::SkillsServer::SelectSkill(tHero.pPlayer, 0, (eD2Skills)kJab, (uint32_t)-1);
    D2Game::SKILLS::SkillsServer::SelectSkill(tHero.pPlayer, 1, (eD2Skills)kMagicArrow, (uint32_t)-1);
    REQUIRE(D2Common::Units::GetRightSkill(tHero.pPlayer) != nullptr);
    REQUIRE(D2Common::Units::GetLeftSkill(tHero.pPlayer) != nullptr);
    CHECK((int)D2Common::Skills::SkillsGetType(D2Common::Units::GetRightSkill(tHero.pPlayer), szFile, __LINE__) == kJab);
    Modes::PlrModesCheckWeaponQuantityAndDurability(Town().pGame, tHero.pPlayer);
    CHECK((int)D2Common::Skills::SkillsGetType(D2Common::Units::GetRightSkill(tHero.pPlayer), szFile, __LINE__) == kJab);
    CHECK((int)D2Common::Skills::SkillsGetType(D2Common::Units::GetLeftSkill(tHero.pPlayer), szFile, __LINE__) == kMagicArrow);
}
