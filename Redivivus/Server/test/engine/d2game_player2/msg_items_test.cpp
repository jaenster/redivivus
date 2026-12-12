// Redivivus' own code, not recovered from any Blizzard binary.
//
// The item packets of PlayerMsg (0x13, 0x16 to 0x2A, 0x63) sent by a joined fixture player
// (player_fixture.h) through HandleIncomingPacketAfterClientCheck. Every starter character has four
// hp1 in belt slots 0 to 3, a tsc at grid (9,3) and an isc at (9,2) (CharStats.txt item1..item10).
// Status codes: 0 ok, 1 bad target, 2 bad data, 3 bad params (eD2ServerIncomingStatus).
#include "Redivivus/Server/test/engine/d2game_player2/msg_common.h"

using namespace D2GamePlayer2Msg;

TEST_CASE("d2game player: 0x19 lifts a grid item to the cursor and 0x18 sets it down") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgGrid");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pIsc = FindCarried(pUnit, "isc");
    D2UnitStrc * pTsc = FindCarried(pUnit, "tsc");
    REQUIRE(pIsc != nullptr);
    REQUIRE(pTsc != nullptr);
    const uint32_t nIsc = UnitGetId(pIsc);
    CHECK(GridX(pIsc) == 9);
    CHECK(GridY(pIsc) == 2);
    // 0x18 for an item that is not on the cursor: IsItemOnCursor answers bad target.
    CHECK(Send(tPlayer, Pkt(0x18).U32(nIsc).U32(0).U32(0).U32(0)) == kBadTarget);
    CHECK(Send(tPlayer, Pkt(0x19).U32(nIsc)) == kOk);
    CHECK(HandItem(pUnit) == pIsc);
    CHECK(UnitGetMode(pIsc) == eD2ItemAnimMode_ns::Cursor);
    // A second lift while the cursor holds an item: bad data (ReceivePickUpToCursor).
    CHECK(Send(tPlayer, Pkt(0x19).U32(UnitGetId(pTsc))) == kBadData);
    // Buffer ids: 1 and 5 are bad data, 2 (trade) without a trade partner is bad params.
    CHECK(Send(tPlayer, Pkt(0x18).U32(nIsc).U32(0).U32(0).U32(1)) == kBadData);
    CHECK(Send(tPlayer, Pkt(0x18).U32(nIsc).U32(0).U32(0).U32(5)) == kBadData);
    CHECK(Send(tPlayer, Pkt(0x18).U32(nIsc).U32(0).U32(0).U32(2)) == kBadParams);
    CHECK(HandItem(pUnit) == pIsc);
    // Buffer 0 at cell (0,0): the inventory page.
    CHECK(Send(tPlayer, Pkt(0x18).U32(nIsc).U32(0).U32(0).U32(0)) == kOk);
    CHECK(HandItem(pUnit) == nullptr);
    CHECK(UnitGetMode(pIsc) == eD2ItemAnimMode_ns::Container);
    CHECK(CItems::GetContainingInventoryPage(pIsc) == INVPAGE_INVENTORY);
    CHECK(GridX(pIsc) == 0);
    CHECK(GridY(pIsc) == 0);
    // Buffer 4 is the stash, allowed in town (the Rogue Encampment).
    CHECK(Send(tPlayer, Pkt(0x19).U32(nIsc)) == kOk);
    CHECK(Send(tPlayer, Pkt(0x18).U32(nIsc).U32(2).U32(3).U32(4)) == kOk);
    CHECK(CItems::GetContainingInventoryPage(pIsc) == INVPAGE_STASH);
    CHECK(GridX(pIsc) == 2);
    CHECK(GridY(pIsc) == 3);
    // TakeItemToCursor lifts only from the inventory page unless a trade or the stash is open: bad params.
    CHECK(Send(tPlayer, Pkt(0x19).U32(nIsc)) == kBadParams);
    CHECK(HandItem(pUnit) == nullptr);
    CHECK(CItems::GetContainingInventoryPage(pIsc) == INVPAGE_STASH);
    // 0x19 for a guid with no item: IsPlayerTheOwner answers bad target.
    CHECK(Send(tPlayer, Pkt(0x19).U32(0x7fffff00)) == kBadTarget);
}

TEST_CASE("d2game player: 0x17 drops the cursor item and 0x16 or 0x13 picks it up again") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgDrop");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    const std::vector<uint32_t> aItems = UnitGuids(tPlayer.pGame, UNIT_ITEM);
    D2UnitStrc * pIsc = FindCarried(pUnit, "isc");
    REQUIRE(pIsc != nullptr);
    const uint32_t nIsc = UnitGetId(pIsc);
    // Only the cursor item can be dropped.
    CHECK(Send(tPlayer, Pkt(0x17).U32(nIsc)) == kBadTarget);
    CHECK(Send(tPlayer, Pkt(0x19).U32(nIsc)) == kOk);
    CHECK(Send(tPlayer, Pkt(0x17).U32(nIsc)) == kOk);
    // DropItemFromPlayer: the item lies in a room beside the player, mode ground, out of the inventory.
    CHECK(HandItem(pUnit) == nullptr);
    CHECK(UnitGetMode(pIsc) == eD2ItemAnimMode_ns::Ground);
    CHECK(D2Common::Units::UnitGetRoom(pIsc) != nullptr);
    CHECK(Inv::CheckDoItemBelongToInventory(pUnit->pInventory, pIsc) == 0);
    // 0x16 [op][unit type][guid][to cursor]: type 6 and up is bad data, the player itself bad params,
    // an unknown item bad target.
    CHECK(Send(tPlayer, Pkt(0x16).U32(6).U32(nIsc).U32(1)) == kBadData);
    CHECK(Send(tPlayer, Pkt(0x16).U32(UNIT_PLAYER).U32(UnitGetId(pUnit)).U32(1)) == kBadParams);
    CHECK(Send(tPlayer, Pkt(0x16).U32(UNIT_ITEM).U32(0x7fffff00).U32(1)) == kBadTarget);
    // Within four tiles InteractOrPick picks it up: with the flag set to the cursor.
    CHECK(Send(tPlayer, Pkt(0x16).U32(UNIT_ITEM).U32(nIsc).U32(1)) == kOk);
    CHECK(HandItem(pUnit) == pIsc);
    // An item that is not on the ground cannot be picked: bad target.
    CHECK(Send(tPlayer, Pkt(0x13).U32(UNIT_ITEM).U32(nIsc)) == kBadTarget);
    CHECK(Send(tPlayer, Pkt(0x17).U32(nIsc)) == kOk);
    CHECK(UnitGetMode(pIsc) == eD2ItemAnimMode_ns::Ground);
    // 0x13 [op][unit type][guid] picks without the flag: straight into the inventory grid.
    CHECK(Send(tPlayer, Pkt(0x13).U32(7).U32(nIsc)) == kBadData);
    CHECK(Send(tPlayer, Pkt(0x13).U32(UNIT_ITEM).U32(nIsc)) == kOk);
    CHECK(HandItem(pUnit) == nullptr);
    CHECK(UnitGetMode(pIsc) == eD2ItemAnimMode_ns::Container);
    CHECK(CItems::GetContainingInventoryPage(pIsc) == INVPAGE_INVENTORY);
    CHECK(RemoveGroundItemsExcept(tPlayer.pGame, aItems) == 0);
}

TEST_CASE("d2game player: 0x24, 0x23 and 0x25 move potions between belt and cursor") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgBelt");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * apBelt[4] = {};
    for (D2UnitStrc * pItem = Inv::GetFirstItem(pUnit->pInventory); pItem; pItem = Inv::GetNextItem(pItem)) {
        if (UnitGetMode(pItem) == eD2ItemAnimMode_ns::Belt && GridX(pItem) >= 0 && GridX(pItem) < 4) {
            apBelt[GridX(pItem)] = pItem;
        }
    }
    for (int i = 0; i < 4; i++) {
        REQUIRE(apBelt[i] != nullptr);
        CHECK(ItemCode(apBelt[i]) == ItemCode("hp1"));
    }
    // 0x24 takes a belt item (mode 2) to the cursor; a grid item is a bad target for it.
    CHECK(Send(tPlayer, Pkt(0x24).U32(UnitGetId(FindCarried(pUnit, "isc")))) == kBadTarget);
    CHECK(Send(tPlayer, Pkt(0x24).U32(UnitGetId(apBelt[1]))) == kOk);
    CHECK(HandItem(pUnit) == apBelt[1]);
    CHECK(UnitGetMode(apBelt[1]) == eD2ItemAnimMode_ns::Cursor);
    // With the cursor full, a second take is bad data.
    CHECK(Send(tPlayer, Pkt(0x24).U32(UnitGetId(apBelt[2]))) == kBadData);
    // 0x25 swaps the cursor potion with the one in slot 3: slot 3 now holds the first.
    CHECK(Send(tPlayer, Pkt(0x25).U32(UnitGetId(apBelt[1])).U32(UnitGetId(apBelt[3]))) == kOk);
    CHECK(HandItem(pUnit) == apBelt[3]);
    CHECK(UnitGetMode(apBelt[1]) == eD2ItemAnimMode_ns::Belt);
    CHECK(GridX(apBelt[1]) == 3);
    // 0x23 puts the cursor potion into the free slot 1.
    CHECK(Send(tPlayer, Pkt(0x23).U32(UnitGetId(apBelt[3])).U32(1)) == kOk);
    CHECK(HandItem(pUnit) == nullptr);
    CHECK(UnitGetMode(apBelt[3]) == eD2ItemAnimMode_ns::Belt);
    CHECK(GridX(apBelt[3]) == 1);
    // 0x23 for an item that is not on the cursor.
    CHECK(Send(tPlayer, Pkt(0x23).U32(UnitGetId(apBelt[0])).U32(1)) == kBadTarget);
}

TEST_CASE("d2game player: 0x63 moves a grid potion to the first free belt slot") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgBeltAuto");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pPotion = nullptr;
    for (D2UnitStrc * pItem = Inv::GetFirstItem(pUnit->pInventory); pItem; pItem = Inv::GetNextItem(pItem)) {
        if (UnitGetMode(pItem) == eD2ItemAnimMode_ns::Belt && GridX(pItem) == 2) {
            pPotion = pItem;
        }
    }
    REQUIRE(pPotion != nullptr);
    const uint32_t nPotion = UnitGetId(pPotion);
    // A belt item is not in the grid: IsPlayerTheOwner wants mode 0.
    CHECK(Send(tPlayer, Pkt(0x63).U32(nPotion)) == kBadTarget);
    CHECK(Send(tPlayer, Pkt(0x24).U32(nPotion)) == kOk);
    CHECK(Send(tPlayer, Pkt(0x18).U32(nPotion).U32(0).U32(0).U32(0)) == kOk);
    CHECK(UnitGetMode(pPotion) == eD2ItemAnimMode_ns::Container);
    // A short sword is not beltable (ItemTypes.txt Beltable): bad data.
    D2UnitStrc * pSword = d2game_items::GiveItem(pUnit, "ssd", 4, 0);
    REQUIRE(pSword != nullptr);
    CHECK(Send(tPlayer, Pkt(0x63).U32(UnitGetId(pSword))) == kBadData);
    CHECK(Send(tPlayer, Pkt(0x63).U32(nPotion)) == kOk);
    CHECK(UnitGetMode(pPotion) == eD2ItemAnimMode_ns::Belt);
    CHECK(GridX(pPotion) == 2);
    CHECK(CItems::GetContainingInventoryPage(pPotion) == INVPAGE_None);
}

TEST_CASE("d2game player: 0x26 drinks a belt potion and the potion is used up") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgDrink");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pPotion = nullptr;
    for (D2UnitStrc * pItem = Inv::GetFirstItem(pUnit->pInventory); pItem; pItem = Inv::GetNextItem(pItem)) {
        if (UnitGetMode(pItem) == eD2ItemAnimMode_ns::Belt && GridX(pItem) == 0) {
            pPotion = pItem;
        }
    }
    REQUIRE(pPotion != nullptr);
    const uint32_t nPotion = UnitGetId(pPotion);
    const int nBefore = CountCode(pUnit, "hp1");
    CHECK(nBefore == 4);
    // A grid item is not a belt item: ItemBelongsToInventoryOf wants mode 2.
    CHECK(Send(tPlayer, Pkt(0x26).U32(UnitGetId(FindCarried(pUnit, "isc"))).U32(0).U32(0)) == kBadTarget);
    CHECK(Send(tPlayer, Pkt(0x26).U32(nPotion).U32(0).U32(0)) == kOk);
    // Misc.txt hp1: a one-use healing potion; the unit is gone and the belt holds three.
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, nPotion) == nullptr);
    CHECK(CountCode(pUnit, "hp1") == 3);
}

TEST_CASE("d2game player: 0x29 puts a scroll into its tome and 0x21 merges two stacks") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgTome");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pTsc = FindCarried(pUnit, "tsc");
    REQUIRE(pTsc != nullptr);
    const uint32_t nTsc = UnitGetId(pTsc);
    D2UnitStrc * pTome = d2game_items::GiveItem(pUnit, "tbk", 0, 0);
    REQUIRE(pTome != nullptr);
    const int32_t nQuantity = Stat(pTome, UNITSTAT_quantity);
    // The town portal scroll goes into the town portal tome (Misc.txt tbk: book of tsc). The scroll
    // must be on the cursor or the ground (InsertScrollIntoBook): from the grid it is bad params.
    CHECK(Send(tPlayer, Pkt(0x29).U32(0x7fffff00).U32(UnitGetId(pTome))) == kBadTarget);
    CHECK(Send(tPlayer, Pkt(0x29).U32(nTsc).U32(UnitGetId(pTome))) == kBadParams);
    CHECK(Send(tPlayer, Pkt(0x19).U32(nTsc)) == kOk);
    CHECK(Send(tPlayer, Pkt(0x29).U32(nTsc).U32(UnitGetId(pTome))) == kOk);
    CHECK(Stat(pTome, UNITSTAT_quantity) == nQuantity + 1);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, nTsc) == nullptr);
    // A full tome (quantity at its max stack, Misc.txt tbk maxstack 20) takes no more: InsertScrollIntoBook
    // returns 0 without the bad-params flag, so the handler answers ok and the scroll stays on the cursor.
    // (A scroll of the other kind halts the 1.14d server, ItemMode 0x149c, so no case sends one.)
    D2UnitStrc * pTsc2 = d2game_items::GiveItem(pUnit, "tsc", 2, 0);
    REQUIRE(pTsc2 != nullptr);
    CHECK(CItems::GetMaxStack(pTome) == 20);
    StatsEx::SetUnitStat(pTome, UNITSTAT_quantity, 20, 0);
    CHECK(Send(tPlayer, Pkt(0x19).U32(UnitGetId(pTsc2))) == kOk);
    CHECK(Send(tPlayer, Pkt(0x29).U32(UnitGetId(pTsc2)).U32(UnitGetId(pTome))) == kOk);
    CHECK(HandItem(pUnit) == pTsc2);
    CHECK(Stat(pTome, UNITSTAT_quantity) == 20);
    CHECK(Send(tPlayer, Pkt(0x18).U32(UnitGetId(pTsc2)).U32(2).U32(0).U32(0)) == kOk);
    // Two arrow quivers (aqv, Misc.txt stackable) of 20 and 30 merge into one of 50.
    D2UnitStrc * pA = d2game_items::GiveItem(pUnit, "aqv", 4, 0);
    D2UnitStrc * pB = d2game_items::GiveItem(pUnit, "aqv", 6, 0);
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    StatsEx::SetUnitStat(pA, UNITSTAT_quantity, 20, 0);
    StatsEx::SetUnitStat(pB, UNITSTAT_quantity, 30, 0);
    const int32_t nA = 20;
    const int32_t nB = 30;
    CHECK(Send(tPlayer, Pkt(0x21).U32(UnitGetId(pA)).U32(UnitGetId(pA))) == kBadParams);
    const uint32_t nGuidA = UnitGetId(pA);
    CHECK(Send(tPlayer, Pkt(0x21).U32(nGuidA).U32(UnitGetId(pB))) == kOk);
    CHECK(Stat(pB, UNITSTAT_quantity) == nA + nB);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, nGuidA) == nullptr);
    // 0x22 (unstack) is dead in 1.14d: RemoveStackItem refuses, which the handler lets through.
    CHECK(Send(tPlayer, Pkt(0x22).U32(UnitGetId(pB))) != kBadTarget);
    CHECK(Stat(pB, UNITSTAT_quantity) == nA + nB);
}

TEST_CASE("d2game player: 0x2A puts the cursor item into the Horadric Cube") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgCube");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pCube = d2game_items::GiveItem(pUnit, "box", 0, 0);
    REQUIRE(pCube != nullptr);
    D2UnitStrc * pIsc = FindCarried(pUnit, "isc");
    REQUIRE(pIsc != nullptr);
    const uint32_t nIsc = UnitGetId(pIsc);
    CHECK(Send(tPlayer, Pkt(0x19).U32(nIsc)) == kOk);
    // The cube must be a grid item of the player (IsPlayerTheOwner): an unknown guid is a bad target.
    CHECK(Send(tPlayer, Pkt(0x2a).U32(nIsc).U32(0x7fffff00)) == kBadTarget);
    CHECK(Send(tPlayer, Pkt(0x2a).U32(nIsc).U32(UnitGetId(pCube))) == kOk);
    CHECK(HandItem(pUnit) == nullptr);
    CHECK(CItems::GetContainingInventoryPage(pIsc) == INVPAGE_CUBE);
    CHECK(UnitGetMode(pIsc) == eD2ItemAnimMode_ns::Container);
}

TEST_CASE("d2game player: 0x1D swaps the cursor item with a worn one and 0x1E needs a filled hand") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgSwapBody");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pAxe = Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_R_ARM);
    REQUIRE(pAxe != nullptr);
    D2UnitStrc * pSword = d2game_items::GiveItem(pUnit, "ssd", 0, 0);
    REQUIRE(pSword != nullptr);
    const uint32_t nSword = UnitGetId(pSword);
    CHECK(Send(tPlayer, Pkt(0x19).U32(nSword)) == kOk);
    // Body location 0 and 11 fail PlrMsgCheckBodyLoc; an empty location (head, 1) is a bad target.
    CHECK(Send(tPlayer, Pkt(0x1d).U32(nSword).U32(0)) == kBadData);
    CHECK(Send(tPlayer, Pkt(0x1d).U32(nSword).U32(11)) == kBadData);
    CHECK(Send(tPlayer, Pkt(0x1d).U32(nSword).U32(BODYLOC_HEAD)) == kBadTarget);
    CHECK(Send(tPlayer, Pkt(0x1d).U32(nSword).U32(BODYLOC_R_ARM)) == kOk);
    // The short sword is in the right hand and the hand axe on the cursor.
    CHECK(Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_R_ARM) == pSword);
    CHECK(HandItem(pUnit) == pAxe);
    // 0x1E takes only the hands (4, 5). A one-handed axe is no two-hand equip (GetEquipActionForBodySlot
    // is not 7), so EquipItemToBodyLoc2 does nothing and the handler answers ok.
    CHECK(Send(tPlayer, Pkt(0x1e).U32(UnitGetId(pAxe)).U32(BODYLOC_HEAD)) == kBadParams);
    CHECK(Send(tPlayer, Pkt(0x1e).U32(UnitGetId(pAxe)).U32(BODYLOC_L_ARM)) == kOk);
    CHECK(Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_R_ARM) == pSword);
    CHECK(HandItem(pUnit) == pAxe);
    // 0x1B (EquipItemToSwapBodyLoc) only takes an arm, and only an equip that swaps out the other arm's
    // item (equip action 2): head is bad params, and the axe beside the buckler is no such equip.
    CHECK(Send(tPlayer, Pkt(0x1b).U32(UnitGetId(pAxe)).U32(12)) == kBadData);
    CHECK(Send(tPlayer, Pkt(0x1b).U32(UnitGetId(pAxe)).U32(BODYLOC_HEAD)) == kBadParams);
    CHECK(Send(tPlayer, Pkt(0x1b).U32(UnitGetId(pAxe)).U32(BODYLOC_R_ARM)) == kBadParams);
    CHECK(HandItem(pUnit) == pAxe);
    CHECK(Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_R_ARM) == pSword);
}

TEST_CASE("d2game player: 0x1E puts a two-handed weapon in and the shield goes to the grid") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgTwoHand");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pAxe = Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_R_ARM);
    D2UnitStrc * pShield = Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_L_ARM);
    REQUIRE(pAxe != nullptr);
    REQUIRE(pShield != nullptr);
    // Weapons.txt spr: a two-handed spear, required dexterity 20, the barbarian's starting dexterity.
    D2UnitStrc * pSpear = d2game_items::GiveItem(pUnit, "spr", 0, 0);
    REQUIRE(pSpear != nullptr);
    CHECK(Send(tPlayer, Pkt(0x19).U32(UnitGetId(pSpear))) == kOk);
    // EquipItemToBodyLoc2: the other arm's shield is placed in the grid, the right arm's axe goes to
    // the cursor and the spear takes the right arm.
    CHECK(Send(tPlayer, Pkt(0x1e).U32(UnitGetId(pSpear)).U32(BODYLOC_R_ARM)) == kOk);
    CHECK(Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_R_ARM) == pSpear);
    CHECK(UnitGetMode(pSpear) == eD2ItemAnimMode_ns::Equipment);
    CHECK(Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_L_ARM) == nullptr);
    CHECK(UnitGetMode(pShield) == eD2ItemAnimMode_ns::Container);
    CHECK(CItems::GetContainingInventoryPage(pShield) == INVPAGE_INVENTORY);
    CHECK(HandItem(pUnit) == pAxe);
    CHECK(UnitGetMode(pAxe) == eD2ItemAnimMode_ns::Cursor);
    // With the left arm empty, 0x1E on it is a bad target.
    CHECK(Send(tPlayer, Pkt(0x1e).U32(UnitGetId(pAxe)).U32(BODYLOC_L_ARM)) == kBadTarget);
}

TEST_CASE("d2game player: 0x1F exchanges the cursor item with a grid item") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgSwapGrid");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pIsc = FindCarried(pUnit, "isc");
    D2UnitStrc * pTsc = FindCarried(pUnit, "tsc");
    REQUIRE(pIsc != nullptr);
    REQUIRE(pTsc != nullptr);
    CHECK(Send(tPlayer, Pkt(0x19).U32(UnitGetId(pIsc))) == kOk);
    // [op][cursor guid][grid item guid][x][y]: the identify scroll takes the portal scroll's cell (9,3).
    CHECK(Send(tPlayer, Pkt(0x1f).U32(UnitGetId(pIsc)).U32(0x7fffff00).U32(9).U32(3)) == kBadTarget);
    CHECK(Send(tPlayer, Pkt(0x1f).U32(UnitGetId(pIsc)).U32(UnitGetId(pTsc)).U32(9).U32(3)) == kOk);
    CHECK(HandItem(pUnit) == pTsc);
    CHECK(UnitGetMode(pIsc) == eD2ItemAnimMode_ns::Container);
    CHECK(GridX(pIsc) == 9);
    CHECK(GridY(pIsc) == 3);
    CHECK(Send(tPlayer, Pkt(0x18).U32(UnitGetId(pTsc)).U32(9).U32(2).U32(0)) == kOk);
    CHECK(GridY(pTsc) == 2);
}
