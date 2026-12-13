// Redivivus' own code, not recovered from any Blizzard binary.
//
// Item state changes of D2Game ItemMode outside the plain moves: gold picked up through 0x16
// (PickToInventory -> sPickingGold), a broken item and its repair (BreakItem, SUNITNPC RepairItem ->
// ProcessItemFlags), the self-repair and self-replenish timer (ReplenishItem) and the Horadric Cube
// emptied into the pack when it is dropped (DropItemFromPlayer -> sRemoveItemsFromCube).
#include "Redivivus/Server/test/engine/d2game_items3/items3_fixture.h"

#include "Source/D2Game/Unit/SUNITNPC.h"

using namespace d2game_items3;
namespace IMode = D2Game::ITEMS::ItemMode;
namespace CItems = D2Common::ITEMS::Items;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace StatsEx = D2Common::Stats::StatsEx;

namespace {

int32_t Stat(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return StatsEx::GetUnitStat(pUnit, eStat, 0);
}

void SetStat(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue) {
    StatsEx::SetUnitStat(pUnit, eStat, nValue, 0);
}

bool Flag(D2UnitStrc * pItem, eD2ItemFlag eFlag) {
    return CItems::CheckItemFlag(pItem, eFlag, __LINE__, (char *)__FILE__) != 0;
}

// The gold lying in the game's rooms, in piles not in aBefore.
int32_t NewGroundGold(::SGAMEDATA * pGame, const std::vector<uint32_t> & aBefore) {
    int32_t nGold = 0;
    for (uint32_t nGuid : D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM)) {
        bool bOld = false;
        for (uint32_t n : aBefore) {
            bOld = bOld || n == nGuid;
        }
        D2UnitStrc * pItem = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid);
        if (!bOld && pItem && D2Common::Units::UnitGetRoom(pItem)) {
            nGold += Stat(pItem, UNITSTAT_gold);
        }
    }
    return nGold;
}

D2UnitStrc * GoldPile(D2UnitStrc * pUnit, uint32_t nAmount) {
    D2UnitStrc * apPiles[4] = {};
    int nCount = 0;
    D2Game::ITEMS::Items::Drop::SpawnGoldPiles(d2game_items::Town().pGame, pUnit, nAmount, apPiles, &nCount, 4);
    return nCount == 1 ? apPiles[0] : nullptr;
}

}  // namespace

TEST_CASE("d2game items3: 0x16 to the pack picks gold up to the level's gold limit and drops the rest") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "I3Gold");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    const std::vector<uint32_t> aBefore = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
    SetStat(pUnit, UNITSTAT_gold, 0);
    // GetInventoryGoldLimit: 10000 per character level; a new character is level 1.
    REQUIRE(Stat(pUnit, UNITSTAT_level) == 1);

    D2UnitStrc * pPile = GoldPile(pUnit, 2500);
    REQUIRE(pPile != nullptr);
    const uint32_t nPile = UnitGetId(pPile);
    // [op][unit type][guid][0]: to the pack. The pile goes away and its gold is the player's.
    CHECK(Send(tPlayer, Pkt(0x16).U32(UNIT_ITEM).U32(nPile).U32(0)) == kOk);
    CHECK(Stat(pUnit, UNITSTAT_gold) == 2500);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nPile) == nullptr);
    CHECK(NewGroundGold(pGame, aBefore) == 0);

    // 9000 more against a 10000 limit: 7500 is taken, the 1500 left over lies beside the player.
    pPile = GoldPile(pUnit, 9000);
    REQUIRE(pPile != nullptr);
    const uint32_t nPile2 = UnitGetId(pPile);
    CHECK(Send(tPlayer, Pkt(0x16).U32(UNIT_ITEM).U32(nPile2).U32(0)) == kOk);
    CHECK(Stat(pUnit, UNITSTAT_gold) == 10000);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nPile2) == nullptr);
    CHECK(NewGroundGold(pGame, aBefore) == 1500);
    D2GamePlayersTest::RemoveGroundItemsExcept(pGame, aBefore);
}

TEST_CASE("d2game items3: a broken weapon is restored to full durability by the repair") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "I3Repair");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pWeapon = Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_R_ARM);
    REQUIRE(pWeapon != nullptr);
    const int32_t nMax = StatsEx::GetMaxDurabilityFromUnit(pWeapon);
    REQUIRE(nMax > 0);
    REQUIRE_FALSE(Flag(pWeapon, ITEMFLAG_BROKEN));

    // BreakItem: the broken flag and no durability.
    IMode::BreakItem(pGame, pUnit, pWeapon);
    CHECK(Flag(pWeapon, ITEMFLAG_BROKEN));
    CHECK(Stat(pWeapon, UNITSTAT_durability) == 0);

    // RepairItem finds it broken and hands it to ProcessItemFlags: restored, not broken, the item's
    // maximum durability back.
    D2Game::UNIT::SUNITNPC::RepairItem(pGame, pWeapon, pUnit);
    CHECK_FALSE(Flag(pWeapon, ITEMFLAG_BROKEN));
    CHECK(Flag(pWeapon, ITEMFLAG_RESTORED));
    CHECK(Stat(pWeapon, UNITSTAT_durability) == nMax);

    // A worn but unbroken item: RepairItem sets the durability to the maximum directly.
    SetStat(pWeapon, UNITSTAT_durability, 1);
    D2Game::UNIT::SUNITNPC::RepairItem(pGame, pWeapon, pUnit);
    CHECK(Stat(pWeapon, UNITSTAT_durability) == nMax);
}

TEST_CASE("d2game items3: the replenish stats add one durability or one quantity per timer") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I3Replenish");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pWeapon = Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_R_ARM);
    REQUIRE(pWeapon != nullptr);
    const int32_t nMax = StatsEx::GetMaxDurabilityFromUnit(pWeapon);
    REQUIRE(nMax > 2);

    // No item_replenish_durability: sReplenishItemStat returns at once, nothing changes.
    SetStat(pWeapon, UNITSTAT_durability, nMax - 2);
    IMode::ReplenishItem(pGame, pWeapon);
    CHECK(Stat(pWeapon, UNITSTAT_durability) == nMax - 2);
    // With the stat: one point per call, never past the maximum.
    SetStat(pWeapon, UNITSTAT_item_replenish_durability, 10);
    IMode::ReplenishItem(pGame, pWeapon);
    CHECK(Stat(pWeapon, UNITSTAT_durability) == nMax - 1);
    IMode::ReplenishItem(pGame, pWeapon);
    CHECK(Stat(pWeapon, UNITSTAT_durability) == nMax);
    IMode::ReplenishItem(pGame, pWeapon);
    CHECK(Stat(pWeapon, UNITSTAT_durability) == nMax);
    // A broken item is skipped for durability (CheckItemFlag ITEMFLAG_BROKEN first).
    IMode::BreakItem(pGame, pUnit, pWeapon);
    IMode::ReplenishItem(pGame, pWeapon);
    CHECK(Stat(pWeapon, UNITSTAT_durability) == 0);
    SetStat(pWeapon, UNITSTAT_item_replenish_durability, 0);
    D2Game::UNIT::SUNITNPC::RepairItem(pGame, pWeapon, pUnit);

    // A quiver (stackable, items.txt aqv maxstack 350) refills its quantity the same way.
    D2UnitStrc * pQuiver = d2game_items::NewItem("aqv");
    REQUIRE(pQuiver != nullptr);
    REQUIRE(CItems::IsStackable(pQuiver));
    CHECK(CItems::GetMaxStack(pQuiver) == 350);
    SetStat(pQuiver, UNITSTAT_quantity, 349);
    SetStat(pQuiver, UNITSTAT_item_replenish_quantity, 5);
    IMode::ReplenishItem(pGame, pQuiver);
    CHECK(Stat(pQuiver, UNITSTAT_quantity) == 350);
    IMode::ReplenishItem(pGame, pQuiver);
    CHECK(Stat(pQuiver, UNITSTAT_quantity) == 350);
    d2game_items::FreeItem(pQuiver);
}

TEST_CASE("d2game items3: dropping the Horadric Cube empties its page into the pack") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "I3CubeDrop");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    const std::vector<uint32_t> aBefore = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
    D2UnitStrc * pCube = d2game_items::GiveItem(pUnit, "box", 0, 0);
    REQUIRE(pCube != nullptr);
    D2UnitStrc * pGem = d2game_items::GiveItem(pUnit, "gcv", 0, 0, false, QUALITY_NORMAL, INVPAGE_CUBE);
    REQUIRE(pGem != nullptr);
    REQUIRE(CItems::GetContainingInventoryPage(pGem) == INVPAGE_CUBE);
    const uint32_t nCube = UnitGetId(pCube);

    REQUIRE(Send(tPlayer, Pkt(0x19).U32(nCube)) == kOk);
    REQUIRE(HandItem(pUnit) == pCube);
    CHECK(Send(tPlayer, Pkt(0x17).U32(nCube)) == kOk);
    // The cube lies on the ground; the gem left the cube page for the pack (ItemToInventory with
    // auto placement), still carried by the player.
    CHECK(UnitGetMode(pCube) == eD2ItemAnimMode_ns::Ground);
    CHECK(Inv::CheckDoItemBelongToInventory(pUnit->pInventory, pGem) != 0);
    CHECK(CItems::GetContainingInventoryPage(pGem) == INVPAGE_INVENTORY);
    CHECK(UnitGetMode(pGem) == eD2ItemAnimMode_ns::Container);
    D2GamePlayersTest::RemoveGroundItemsExcept(pGame, aBefore);
}
