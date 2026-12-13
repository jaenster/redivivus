// Redivivus' own code, not recovered from any Blizzard binary.
//
// Item stats that act through the owner's stat callback (ItemMode StatsListExFuncCallback): an
// item_aura stat starts and stops the aura's periodic timer (SkillItem ProcessPeriodicAuraTick and
// DeactivateAura), and a state stat sets and clears the owner's state, as the item is worn and taken off.
#include "Redivivus/Server/test/engine/d2game_items3/items3_fixture.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Game/Game/Event.h"

using namespace d2game_items3;
namespace IMode = D2Game::ITEMS::ItemMode;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace StatsEx = D2Common::Stats::StatsEx;

namespace {

// A plain cap (armor.txt: no strength or level requirement, so its stats count) with one extra
// stat, worn at the head through EquipItemToBodyLoc.
D2UnitStrc * WearCap(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue, int32_t nLayer) {
    D2UnitStrc * pItem = d2game_items::GroundItem("cap", QUALITY_NORMAL, 1);
    if (!pItem) {
        return nullptr;
    }
    StatsEx::SetUnitStat(pItem, eStat, nValue, nLayer);
    if (!d2game_items::PickUp(pUnit, pItem)) {
        d2game_items::FreeGround(pItem);
        return nullptr;
    }
    BOOL bBad = 0;
    if (!IMode::EquipItemToBodyLoc(d2game_items::Town().pGame, pUnit, UnitGetId(pItem), BODYLOC_HEAD, 1, &bBad)) {
        Inv::SetCursorItem(pUnit->pInventory, nullptr);
        d2game_items::FreeItem(pItem);
        return nullptr;
    }
    return pItem;
}

uint32_t GetTimerFrameOrZero(::SGAMEDATA * pGame, D2UnitStrc * pUnit) {
    return D2Game::GAME::Event::GetTimerFrame(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSTATS);
}

bool HasState(D2UnitStrc * pUnit, eD2States eState) {
    return D2Common::DATATBLS::ItemStats::StatsGetState(pUnit, eState) != 0;
}

}  // namespace

TEST_CASE("d2game items3: a worn item_aura stat runs the aura timer until the item comes off") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I3Aura");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    REQUIRE(GetTimerFrameOrZero(pGame, pUnit) == 0u);
    // skills.txt Might (98): an aura with aurastate might (33).
    D2UnitStrc * pCap = WearCap(pUnit, UNITSTAT_item_aura, 3, SKILL_Might);
    REQUIRE(pCap != nullptr);
    CHECK(UnitGetMode(pCap) == eD2ItemAnimMode_ns::Equipment);
    // ProcessPeriodicAuraTick: event 9 (periodic stats) armed for the owner.
    CHECK(GetTimerFrameOrZero(pGame, pUnit) > pGame->dwGameFrame);
    // Off to the cursor (0x1C, head = 1): DeactivateAura clears the state and the timer.
    CHECK(Send(tPlayer, Pkt(0x1c).U16(BODYLOC_HEAD)) == kOk);
    CHECK(HandItem(pUnit) == pCap);
    CHECK_FALSE(HasState(pUnit, STATE_might));
    CHECK(GetTimerFrameOrZero(pGame, pUnit) == 0u);
    Inv::SetCursorItem(pUnit->pInventory, nullptr);
    d2game_items::FreeItem(pCap);
}

TEST_CASE("d2game items3: a worn state stat gives the owner the state and taking it off clears it") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I3StateStat");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    REQUIRE_FALSE(HasState(pUnit, STATE_conviction));
    // UNITSTAT_state, layer = the state: on with a non-zero value.
    D2UnitStrc * pCap = WearCap(pUnit, UNITSTAT_state, 1, STATE_conviction);
    REQUIRE(pCap != nullptr);
    CHECK(HasState(pUnit, STATE_conviction));
    CHECK(Send(tPlayer, Pkt(0x1c).U16(BODYLOC_HEAD)) == kOk);
    CHECK_FALSE(HasState(pUnit, STATE_conviction));
    Inv::SetCursorItem(pUnit->pInventory, nullptr);
    d2game_items::FreeItem(pCap);
}
