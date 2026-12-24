// Redivivus' own code, not recovered from any Blizzard binary.
//
// The weapon upkeep of player modes and the weapon helpers of Player.cpp: thrown stacks running out
// (PlrModesCheckWeaponQuantityAndDurability), weapons breaking at zero durability, the weapon a skill
// uses (GetActiveWeaponForSkill) and switching a weapon's stat list on and off, and casting a skill
// through the mode table until the animation ends.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/SCLIENT.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/D2StatListExStrc.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2CharStatsTxt.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Player/Player.h"
#include "Source/D2Game/Player/PlayerModes.h"
#include "Source/D2Game/Skills/SkillsServer.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"
#include "Source/D2Headers/D2OriginalModes.h"

#include <string.h>

using namespace D2GamePlayersTest;

namespace D2GamePlayer2Weapon {

namespace StatsEx = D2Common::Stats::StatsEx;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace Modes = D2Game::PLAYER::PlayerModes;
namespace Player = D2Game::PLAYER::Player;

constexpr int kRightArm = 4;
constexpr int kLeftArm = 5;

int32_t ClassOf(const char * szCode) {
    uint32_t nTag = 0x20202020;
    memcpy(&nTag, szCode, strlen(szCode));
    return D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nTag);
}

bool Broken(UNIT * pItem) {
    char szFile[] = "modes_weapon_test";
    return D2Common::ITEMS::Items::ITEMSDataTestFlagsDebug(pItem, ITEM_FLAG_BROKEN, 0, szFile) != 0;
}

// The stat list's "no bonus" bit (0x40000000): set while an item's stats do not count for its owner.
bool StatsInactive(UNIT * pItem) {
    return pItem->pStatsEx && (pItem->pStatsEx->sStatList.dwFlags & 0x40000000u) != 0;
}

// Moves the player out of town into the units world's Blood Moor room (RelocateUnit, as the
// sorceress's Teleport does). Casting is refused in town.
bool LeaveTown(::SGAMEDATA * pGame, UNIT * pUnit) {
    d2game_units::World * pWorld = d2game_units::GetWorld();
    if (!pWorld || pWorld->eLevel != LEVEL_BloodMoor) {
        return false;
    }
    D2Game::UNIT::SUnit::RelocateUnit(pGame, pUnit, pWorld->pRoom, pWorld->nX, pWorld->nY, 0, 0);
    ROOM * pRoom = D2Common::Units::UnitGetRoom(pUnit);
    return pRoom && !D2Common::DUNGEON::Dungeon::DungeonTestRoomTown(pRoom);
}

}  // namespace D2GamePlayer2Weapon

using namespace D2GamePlayer2Weapon;

TEST_CASE("d2game player: an empty javelin stack is taken from the hand") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "TestP2Javelin");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    // CharStats.txt: the amazon starts with javelins ("jav") in the right hand.
    UNIT * pJav = Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, kRightArm);
    REQUIRE(pJav != nullptr);
    REQUIRE((int32_t)UnitGetClass(pJav) == ClassOf("jav"));
    // With some left nothing happens.
    REQUIRE(StatsEx::GetUnitStat(pJav, STATS_QUANTITY, 0) > 0);
    Modes::PlrModesCheckWeaponQuantityAndDurability(pGame, pUnit);
    CHECK(Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, kRightArm) == pJav);
    // The right skill is Kick (skill 1, ownerless): whatever taking the stack off does to the
    // skill slots, sPlrModesRestoreSwappedSkill selects the saved one again.
    D2Game::SKILLS::SkillsServer::SelectSkill(pUnit, 0, (eD2Skills)1, 0xffffffffu);
    REQUIRE(D2Common::Units::GetRightSkill(pUnit) != nullptr);
    char szFile[] = "modes_weapon_test";
    REQUIRE(D2Common::Skills::SkillsGetType(D2Common::Units::GetRightSkill(pUnit), szFile, 0) == 1);
    // At 0 the normal-quality stack is taken off the body (no reload stack is carried) and the
    // owner put to mode 1.
    StatsEx::SetUnitStat(pJav, STATS_QUANTITY, 0, 0);
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_THROW);
    Modes::PlrModesOnModeComplete(pGame, pUnit, 0, 0);
    CHECK(Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, kRightArm) == nullptr);
    CHECK(UnitGetMode(pUnit) == PMODE_TOWNNEUTRAL);
    REQUIRE(D2Common::Units::GetRightSkill(pUnit) != nullptr);
    CHECK(D2Common::Skills::SkillsGetType(D2Common::Units::GetRightSkill(pUnit), szFile, 0) == 1);
    // Not a player: nothing.
    Modes::PlrModesCheckWeaponQuantityAndDurability(pGame, nullptr);
    Modes::PlrModesBreakZeroDurabilityWeapons(pGame, nullptr);
}

TEST_CASE("d2game player: a worn weapon at zero durability breaks once") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestP2Break");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    // The sorceress's short staff ("sst").
    UNIT * pStaff = Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, kRightArm);
    REQUIRE(pStaff != nullptr);
    REQUIRE((int32_t)UnitGetClass(pStaff) == ClassOf("sst"));
    Modes::PlrModesBreakZeroDurabilityWeapons(pGame, pUnit);
    CHECK_FALSE(Broken(pStaff));
    StatsEx::SetUnitStat(pStaff, STATS_DURABILITY, 0, 0);
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_TOWNNEUTRAL);
    Modes::PlrModesBreakZeroDurabilityWeapons(pGame, pUnit);
    CHECK(Broken(pStaff));
    // The first break puts the owner to mode 1.
    CHECK(UnitGetMode(pUnit) == PMODE_NEUTRAL);
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_TOWNNEUTRAL);
    Modes::PlrModesBreakZeroDurabilityWeapons(pGame, pUnit);
    CHECK(UnitGetMode(pUnit) == PMODE_TOWNNEUTRAL);
    CHECK(Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, kRightArm) == pStaff);
}

TEST_CASE("d2game player: the weapon a skill uses follows Skills.txt weapsel") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "TestP2Weapsel");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    REQUIRE(D2Common::Units::UnitCanCarryTwoWeapons(pUnit));
    // CharStats.txt: the barbarian's hand axe ("hax") in the right hand, a buckler in the left.
    UNIT * pAxe = Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, kRightArm);
    REQUIRE(pAxe != nullptr);
    REQUIRE((int32_t)UnitGetClass(pAxe) == ClassOf("hax"));
    D2Common::Units::SetCurrentSkill(pUnit, nullptr);
    CHECK(Player::GetActiveWeaponForSkill(pUnit) == pAxe);
    CHECK(Player::GetActiveWeaponForSkill(nullptr) == nullptr);
    // Every barbarian skill (126..155): weapsel 4 uses no weapon; any other choice falls back to
    // the one weapon worn, the buckler not being a weapon.
    char szFile[] = "modes_weapon_test";
    int aSeen[5] = {0, 0, 0, 0, 0};
    for (int nSkill = 126; nSkill <= 155; nSkill++) {
        D2Common::Skills::AddSkill(pUnit, (eD2Skills)nSkill, 1, 0, szFile, 0);
        D2SkillStrc * pSkill = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)nSkill);
        REQUIRE(pSkill != nullptr);
        const int nWeapsel = D2Common::Skills::GetSkillsTxt(pSkill)->weapsel;
        D2Common::Units::SetCurrentSkill(pUnit, pSkill);
        INFO("skill " << nSkill << " weapsel " << nWeapsel);
        CHECK(Player::GetActiveWeaponForSkill(pUnit) == (nWeapsel == 4 ? nullptr : pAxe));
        if (nWeapsel >= 0 && nWeapsel < 5) {
            aSeen[nWeapsel]++;
        }
        Player::EquipmentRecalcDualWieldWeaponStats(pUnit, 1);
        D2Common::Units::SetCurrentSkill(pUnit, nullptr);
    }
    CHECK(aSeen[0] > 0);
    D2Common::Units::SetCurrentSkill(pUnit, nullptr);
}

TEST_CASE("d2game player: the weapon stat helpers switch the hand axe's stat list back on") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "TestP2WeapStat");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    UNIT * pAxe = Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, kRightArm);
    REQUIRE(pAxe != nullptr);
    REQUIRE(pAxe->pStatsEx != nullptr);
    REQUIRE_FALSE(StatsInactive(pAxe));
    // WeaponApplyEquippedWeaponStats(.., 0) does nothing; with 1 it activates the equipped weapon.
    StatsEx::SetItemStatActive(pUnit, pAxe, 0);
    REQUIRE(StatsInactive(pAxe));
    Player::WeaponApplyEquippedWeaponStats(pUnit, 0);
    CHECK(StatsInactive(pAxe));
    Player::WeaponApplyEquippedWeaponStats(pUnit, 1);
    CHECK_FALSE(StatsInactive(pAxe));
    // The dual-wield recalculation: the skill's weapon (no skill: the equipped one) ends up active.
    StatsEx::SetItemStatActive(pUnit, pAxe, 0);
    D2Common::Units::SetCurrentSkill(pUnit, nullptr);
    Player::EquipmentRecalcDualWieldWeaponStats(pUnit, 0);
    CHECK_FALSE(StatsInactive(pAxe));
    Player::EquipmentRecalcDualWieldWeaponStats(pUnit, 1);
    CHECK_FALSE(StatsInactive(pAxe));
    // The buckler is not a weapon and is left alone.
    UNIT * pShield = Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, kLeftArm);
    REQUIRE(pShield != nullptr);
    CHECK_FALSE(StatsInactive(pShield));
    // A sorceress cannot dual wield: only the reset part runs, which deactivates the staff.
    TestPlayer tSorc(1, "TestP2WeapSorc");
    REQUIRE(tSorc.Ok());
    UNIT * pStaff = Inv::INVENTORYGetBodyItemByLocation(tSorc.pUnit->pInventory, kRightArm);
    REQUIRE(pStaff != nullptr);
    REQUIRE_FALSE(D2Common::Units::UnitCanCarryTwoWeapons(tSorc.pUnit));
    Player::EquipmentRecalcDualWieldWeaponStats(tSorc.pUnit, 1);
    CHECK(StatsInactive(pStaff));
    Player::WeaponApplyEquippedWeaponStats(tSorc.pUnit, 1);
    CHECK_FALSE(StatsInactive(pStaff));
    CHECK(Player::GetActiveWeaponForSkill(tSorc.pUnit) == pStaff);
}

TEST_CASE("d2game player: casting Fire Bolt at a monster runs the cast mode to its end") {
    UNITS_TEST_REQUIRE_WORLD();
    TestPlayer tPlayer(1, "TestP2Cast");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    REQUIRE(LeaveTown(pGame, pUnit));
    POINT tAt;
    D2Common::Units::GetCoords(pUnit, &tAt);
    UNIT * pTarget = D2Game::Monsters::Spawn::SpawnMonster(pGame, D2Common::Units::UnitGetRoom(pUnit), 0, tAt.x + 4, tAt.y, MMODE_NEUTRAL);
    REQUIRE(pTarget != nullptr);
    D2SkillStrc * pFireBolt = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)36);
    REQUIRE(pFireBolt != nullptr);
    const int32_t nMode = D2Common::Skills::GetSkillMode(pUnit, pFireBolt);
    // PlrMode.txt: Fire Bolt casts in mode 10 (SC).
    CHECK(nMode == PMODE_CAST);
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    Modes::StartModeID(pGame, pUnit, pFireBolt, nMode, UNIT_MONSTER, UnitGetId(pTarget), 0);
    CHECK(UnitGetMode(pUnit) == (uint32_t)nMode);
    CHECK(D2Common::Units::GetCurrentSkill(pUnit) == pFireBolt);
    // The per-frame callback of a cast keeps going until the animation's end event.
    CHECK(Modes::PlrModesModeCallbackAttackSkill(pGame, pUnit, 0, 0) == 1);
    int nFrames = 0;
    while (UnitGetMode(pUnit) == (uint32_t)nMode && nFrames < 200) {
        d2game_units::Tick(1);
        Modes::PlrModesProcessPlayerMode(pGame, pUnit, 0, 0);
        nFrames++;
    }
    CHECK(nFrames < 200);
    // Out of town the idle mode is Neutral (1).
    CHECK(UnitGetMode(pUnit) == PMODE_NEUTRAL);
    // The same at a point (PlrModesStartCastAtPosition).
    Modes::PlrModesMoveToLocation(pGame, pUnit, pFireBolt, nMode, tAt.x + 4, tAt.y + 1, 0);
    CHECK(UnitGetMode(pUnit) == (uint32_t)nMode);
    nFrames = 0;
    while (UnitGetMode(pUnit) == (uint32_t)nMode && nFrames < 200) {
        d2game_units::Tick(1);
        nFrames++;
    }
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    CHECK(UnitGetMode(pUnit) == PMODE_NEUTRAL);
    // No current skill: the callback reports the mode done (2).
    D2Common::Units::SetCurrentSkill(pUnit, nullptr);
    CHECK(Modes::PlrModesModeCallbackAttackSkill(pGame, pUnit, 0, 0) == 2);
}

TEST_CASE("d2game player: running outside town drains twice CharStats.txt RunDrain per frame") {
    UNITS_TEST_REQUIRE_WORLD();
    TestPlayer tPlayer(1, "TestP2RunOut");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    REQUIRE(LeaveTown(pGame, pUnit));
    // No body armour worn, so the armour speed factor stays 1 (sPlrModesDrainStamina).
    REQUIRE(Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, 3) == nullptr);
    const int32_t nDrain = 2 * (int32_t)(D2Common::ITEMS::Items::sgptDataTable->pTxtCharStats + 1)->RunDrain;
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    REQUIRE(UnitGetMode(pUnit) == PMODE_NEUTRAL);
    // Starts a run, again whenever the last one ended: a short path can end early or be cut by
    // what other cases left on the ground, and only a running player drains.
    auto Run = [&]() {
        if (UnitGetMode(pUnit) == PMODE_RUN) {
            return true;
        }
        POINT tAt;
        D2Common::Units::GetCoords(pUnit, &tAt);
        static const int aOffsets[][2] = {{8, 0}, {0, 8}, {-8, 0}, {0, -8}, {6, 6}, {-6, -6}, {5, 0}, {0, 5}, {-5, 0}, {0, -5}};
        for (const auto & o : aOffsets) {
            Modes::PlrModesMoveToLocation(pGame, pUnit, nullptr, PMODE_RUN, tAt.x + o[0], tAt.y + o[1], 0);
            if (UnitGetMode(pUnit) == PMODE_RUN) {
                return true;
            }
        }
        return false;
    };
    REQUIRE(Run());
    const int32_t nStamina = StatsEx::GetUnitStat(pUnit, STATS_STAMINA, 0);
    REQUIRE(nStamina > 2 * nDrain);
    Modes::PlrModesProcessPlayerMode(pGame, pUnit, 0, 0);
    CHECK(StatsEx::GetUnitStat(pUnit, STATS_STAMINA, 0) == nStamina - nDrain);
    // The item_staminadrainpct stat cuts the drain: -50% halves it.
    REQUIRE(Run());
    StatsEx::SetUnitStat(pUnit, STATS_ITEM_STAMINADRAINPCT, 50, 0);
    int32_t nBefore = StatsEx::GetUnitStat(pUnit, STATS_STAMINA, 0);
    Modes::PlrModesProcessPlayerMode(pGame, pUnit, 0, 0);
    CHECK(StatsEx::GetUnitStat(pUnit, STATS_STAMINA, 0) == nBefore - (nDrain - nDrain / 2));
    // -100% or more still drains 1.
    REQUIRE(Run());
    nBefore = StatsEx::GetUnitStat(pUnit, STATS_STAMINA, 0);
    StatsEx::SetUnitStat(pUnit, STATS_ITEM_STAMINADRAINPCT, 200, 0);
    Modes::PlrModesProcessPlayerMode(pGame, pUnit, 0, 0);
    CHECK(StatsEx::GetUnitStat(pUnit, STATS_STAMINA, 0) == nBefore - 1);
    StatsEx::SetUnitStat(pUnit, STATS_ITEM_STAMINADRAINPCT, 0, 0);
    // Body armour multiplies the drain by its Items.txt speed / 10 + 1 (plate mail).
    {
        const D2ItemsTxt * pPlate = d2game_items::ItemsTxt("plt");
        REQUIRE(pPlate != nullptr);
        REQUIRE(d2game_items::WearItem(pUnit, "plt", INVBODYLOC_TORSO) != nullptr);
        REQUIRE(Run());
        nBefore = StatsEx::GetUnitStat(pUnit, STATS_STAMINA, 0);
        Modes::PlrModesProcessPlayerMode(pGame, pUnit, 0, 0);
        CHECK(StatsEx::GetUnitStat(pUnit, STATS_STAMINA, 0) == nBefore - nDrain * (int32_t)(pPlate->dwSpeed / 10 + 1));
    }
    // Running dry ends at 0 stamina and in a walk (mode 2, out of town).
    REQUIRE(Run());
    StatsEx::SetUnitStat(pUnit, STATS_STAMINA, 1, 0);
    Modes::PlrModesProcessPlayerMode(pGame, pUnit, 0, 0);
    CHECK(StatsEx::GetUnitStat(pUnit, STATS_STAMINA, 0) == 0);
    CHECK((UnitGetMode(pUnit) == PMODE_WALK || UnitGetMode(pUnit) == PMODE_NEUTRAL));
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
}

TEST_CASE("d2game player: with two hand axes the skill's weapon is chosen and only its stats count") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "TestP2Dual");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    // The buckler goes to the grid, a second hand axe into the left hand.
    uint32_t nBad = 0;
    UNIT * pShield = Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, kLeftArm);
    REQUIRE(pShield != nullptr);
    REQUIRE(D2Game::ITEMS::ItemMode::TakeItemFromBodyLoc(pGame, pUnit, kLeftArm, 0, &nBad));
    REQUIRE(d2game_items::ToGrid(pUnit, pShield, 0, 0, true));
    REQUIRE(d2game_items::WearItem(pUnit, "hax", INVBODYLOC_LARM) != nullptr);
    UNIT * pPrimary = Inv::GetEquipedWeapon(pUnit->pInventory);
    REQUIRE(pPrimary != nullptr);
    UNIT * pRight = Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, kRightArm);
    UNIT * pLeft = Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, kLeftArm);
    REQUIRE(pRight != nullptr);
    REQUIRE(pLeft != nullptr);
    UNIT * pOther = pPrimary == pRight ? pLeft : pRight;
    // GetActiveWeaponForSkill by Skills.txt weapsel: 4 none, 1 the other hand (FindWornItemByType 6),
    // 2 the primary unless the skill has the left-hand flag 0x2000, 3 alternating on the sequence
    // frame, anything else the primary (type 5). EquipmentRecalcDualWieldWeaponStats then leaves
    // only that weapon's (no weapon: the primary's) stat list active.
    char szFile[] = "modes_weapon_test";
    for (int nSkill = 126; nSkill <= 155; nSkill++) {
        D2Common::Skills::AddSkill(pUnit, (eD2Skills)nSkill, 1, 0, szFile, 0);
        D2SkillStrc * pSkill = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)nSkill);
        REQUIRE(pSkill != nullptr);
        const int nWeapsel = D2Common::Skills::GetSkillsTxt(pSkill)->weapsel;
        D2Common::Units::SetCurrentSkill(pUnit, pSkill);
        UNIT * pExpect = pPrimary;
        if (nWeapsel == 4) {
            pExpect = nullptr;
        } else if (nWeapsel == 1) {
            pExpect = pOther;
        } else if (nWeapsel == 2) {
            pExpect = (D2Common::Skills::GetFlags(pSkill) & 0x2000) ? pOther : pPrimary;
        } else if (nWeapsel == 3) {
            pExpect = ((pUnit->nSeqFrame >> 8) % 2) ? pOther : pPrimary;
        }
        INFO("skill " << nSkill << " weapsel " << nWeapsel);
        CHECK(Player::GetActiveWeaponForSkill(pUnit) == pExpect);
        Player::EquipmentRecalcDualWieldWeaponStats(pUnit, 1);
        UNIT * pActive = pExpect ? pExpect : pPrimary;
        CHECK_FALSE(StatsInactive(pActive));
        CHECK(StatsInactive(pActive == pRight ? pLeft : pRight));
    }
    D2Common::Units::SetCurrentSkill(pUnit, nullptr);
    Player::EquipmentRecalcDualWieldWeaponStats(pUnit, 1);
    CHECK_FALSE(StatsInactive(pPrimary));
}
