// Redivivus' own code, not recovered from any Blizzard binary.
//
// The inventory update pass of D2Game Unit/Item.cpp: SendUpdatedItemsToClient walks an inventory's
// to-be-updated list and, per item, picks the 0x9c / 0x9d / 0x7d packet from the item's pending
// command and flags (sPre0x9DAnd0x9CPacket); ProcessInventoryUpdates and HasPendingInventoryUpdates
// then clear the commands and the list. The cases set a command on an inventory item, list it, and
// read the bytes the client gets.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Game/Unit/Item.h"

#include <string>

using namespace d2game_items;

namespace units4_item {

namespace UItem = D2Game::UNIT;

struct Expect {
    eD2ItemCmd eCmd;
    uint8_t nOpcode;
    uint8_t nAction;
    bool bOwnPlayerOnly;  // sent only when the owner is the client's own player
};

// The command order and the packet each command sends, from sPre0x9DAnd0x9CPacket (Item.cpp 125)
// and the SCmd senders it calls: SendItemEx (0x9c) actions 1, 4, 0xa, 0xd, 0xe, 0xf, 0x10, 0x12;
// SendItemUnitEx (0x9d) actions 0x16, 5, 6, 7, 8, 9, 0x17, 0x11, 0x14.
const Expect kCmds[] = {
    {ITEMCMD_CURSOR_PICKUP_ITEM, 0x9c, 0x01, true},
    {ITEMCMD_80000, 0x9d, 0x16, true},
    {ITEMCMD_INVENTORY_PUT_ITEM, 0x9c, 0x04, true},
    {ITEMCMD_INVENTORY_ADD_ITEM, 0x9c, 0x04, true},
    {ITEMCMD_INVENTORY_TAKE_ITEM, 0x9d, 0x05, true},
    {ITEMCMD_BODYLOC_PUT_ITEM, 0x9d, 0x06, false},
    {ITEMCMD_BODYLOC_ADD_ITEM, 0x9d, 0x06, false},
    {ITEMCMD_BODYLOC_EXCHANGE_OPPOSITE_ITEM, 0x9d, 0x07, false},
    {ITEMCMD_BODYLOC_TAKE_ITEM, 0x9d, 0x08, false},
    {ITEMCMD_BODYLOC_EXCHANGE_ITEM, 0x9d, 0x09, false},
    {ITEMCMD_CURSOR_STACK_ITEM, 0x9c, 0x0a, true},
    {ITEMCMD_INVENTORY_EXCHANGE_ITEM, 0x9c, 0x0d, true},
    {ITEMCMD_BELT_PUT_ITEM, 0x9c, 0x0e, true},
    {ITEMCMD_BELT_ADD_ITEM, 0x9c, 0x0e, true},
    {ITEMCMD_BELT_TAKE_ITEM, 0x9c, 0x0f, true},
    {ITEMCMD_BELT_EXCHANGE_ITEM, 0x9c, 0x10, true},
    {ITEM_CMDFLAG_SETHANDITEM, 0x9c, 0x12, true},
    {ITEMCMD_BODYLOC_SWAP_ITEMS, 0x9d, 0x17, false},
    {ITEMCMD_INVENTORY_SET_ITEM, 0x9d, 0x11, false},
    {ITEMCMD_INVENTORY_MOVE_ITEM_TO_BODYLOC, 0x9d, 0x14, false},
};

uint32_t U32(const std::string & s, size_t n) {
    return (uint32_t)(uint8_t)s[n] | (uint32_t)(uint8_t)s[n + 1] << 8 | (uint32_t)(uint8_t)s[n + 2] << 16 |
           (uint32_t)(uint8_t)s[n + 3] << 24;
}

// A new grid item still carries the pickup and put commands of its way in until the frame's update
// pass clears them; the cases run that pass first.
UNIT * Settled(UNIT * pOwner, const char * szCode, int nX) {
    UNIT * pItem = GiveItem(pOwner, szCode, nX, 0);
    if (pItem) {
        UItem::ProcessInventoryUpdates(Town().pGame, pOwner);
    }
    return pItem;
}

// Lists pItem on pOwner's inventory update list alone, sends the pass to tTo's client, and returns
// the bytes queued; the list is emptied again.
std::string Pass(Hero & tTo, UNIT * pOwner, UNIT * pItem) {
    D2InventoryStrc * pInv = InvOf(pOwner);
    Inv::FreeUpdatesFromInventory(pInv);
    Inv::UpsertToUpdateList(pInv, pItem);
    tTo.TakePackets();
    UItem::SendUpdatedItemsToClient(Town().pGame, pOwner, tTo.pClient, nullptr);
    Inv::FreeUpdatesFromInventory(pInv);
    return tTo.TakePackets();
}

}  // namespace units4_item

using namespace units4_item;

TEST_CASE("units4: each pending item command sends its own item packet to the owner") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "u4itcmd");
    REQUIRE(tHero.pPlayer != nullptr);
    UNIT * pItem = Settled(tHero.pPlayer, "cap", 0);
    REQUIRE(pItem != nullptr);
    const uint32_t nGuid = UnitGetId(pItem);
    for (const Expect & e : kCmds) {
        CAPTURE(e.eCmd);
        // EditItemDataD2ItemCmd's third argument set means "add" (D2Common Items.cpp 418).
        CItems::EditItemDataD2ItemCmd(pItem, e.eCmd, 1);
        const std::string s = Pass(tHero, tHero.pPlayer, pItem);
        CItems::EditItemDataD2ItemCmd(pItem, e.eCmd, 0);
        REQUIRE(s.size() > 8);
        CHECK((uint8_t)s[0] == e.nOpcode);
        CHECK((uint8_t)s[1] == e.nAction);
        // Both carry the size at 2 and the item GUID at 4; 0x9d adds the owner type and GUID.
        CHECK((uint8_t)s[2] == s.size());
        CHECK(U32(s, 4) == nGuid);
        if (e.nOpcode == 0x9d) {
            REQUIRE(s.size() > 0xd);
            CHECK((uint8_t)s[8] == UNIT_PLAYER);
            CHECK(U32(s, 9) == UnitGetId(tHero.pPlayer));
        }
    }
    // No command and no flag: nothing is sent.
    CHECK(Pass(tHero, tHero.pPlayer, pItem).empty());
}

TEST_CASE("units4: another unit's item updates reach a client only for the body-location commands") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "u4itown");
    Hero tOther(1, "u4itoth");
    REQUIRE(tHero.pPlayer != nullptr);
    REQUIRE(tOther.pPlayer != nullptr);
    UNIT * pItem = Settled(tOther.pPlayer, "cap", 0);
    REQUIRE(pItem != nullptr);
    for (const Expect & e : kCmds) {
        CAPTURE(e.eCmd);
        CItems::EditItemDataD2ItemCmd(pItem, e.eCmd, 1);
        const std::string s = Pass(tHero, tOther.pPlayer, pItem);
        CItems::EditItemDataD2ItemCmd(pItem, e.eCmd, 0);
        if (e.bOwnPlayerOnly) {
            // The own-player test fails and every later test misses: no flag set, nothing sent.
            CHECK(s.empty());
        } else {
            REQUIRE(s.size() > 0xd);
            CHECK((uint8_t)s[0] == 0x9d);
            CHECK((uint8_t)s[1] == e.nAction);
            CHECK((uint8_t)s[8] == UNIT_PLAYER);
            CHECK(U32(s, 9) == UnitGetId(tOther.pPlayer));
        }
    }
    // A reload-flagged item in another player's inventory grid (Container mode) is not sent
    // (Item.cpp: the Container and Belt modes go to the owner only).
    CItems::EditItemDataItemFlag(pItem, ITEM_FLAG_RECREATE, 1);
    CHECK(Pass(tHero, tOther.pPlayer, pItem).empty());
    CItems::EditItemDataItemFlag(pItem, ITEM_FLAG_RECREATE, 0);
}

TEST_CASE("units4: broken, repaired and reload flags send the 0x7d state or the 0x9d refresh") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "u4itflag");
    REQUIRE(tHero.pPlayer != nullptr);
    UNIT * pItem = Settled(tHero.pPlayer, "cap", 0);
    REQUIRE(pItem != nullptr);
    const uint32_t nGuid = UnitGetId(pItem);
    const uint32_t nOwner = UnitGetId(tHero.pPlayer);

    // ITEM_FLAG_BROKEN: SendSetItemBroken(0x100, the flag bit) - 0x7d [owner type][owner][item]
    // [state u32][flag u32], 18 bytes.
    CItems::EditItemDataItemFlag(pItem, ITEM_FLAG_BROKEN, 1);
    std::string s = Pass(tHero, tHero.pPlayer, pItem);
    CItems::EditItemDataItemFlag(pItem, ITEM_FLAG_BROKEN, 0);
    REQUIRE(s.size() == 18);
    CHECK((uint8_t)s[0] == 0x7d);
    CHECK((uint8_t)s[1] == UNIT_PLAYER);
    CHECK(U32(s, 2) == nOwner);
    CHECK(U32(s, 6) == nGuid);
    CHECK(U32(s, 10) == 0x100u);
    CHECK(U32(s, 14) == (uint32_t)ITEM_FLAG_BROKEN);

    // ITEM_FLAG_RESTORED: state 0x200 and the restored bit.
    CItems::EditItemDataItemFlag(pItem, ITEM_FLAG_RESTORED, 1);
    s = Pass(tHero, tHero.pPlayer, pItem);
    CItems::EditItemDataItemFlag(pItem, ITEM_FLAG_RESTORED, 0);
    REQUIRE(s.size() == 18);
    CHECK(U32(s, 10) == 0x200u);
    CHECK(U32(s, 14) == (uint32_t)ITEM_FLAG_RESTORED);

    // ITEM_FLAG_RECREATE on the owner's grid item: the 0x9d update, action 0x15 (SendUpdateItemPacket).
    CItems::EditItemDataItemFlag(pItem, ITEM_FLAG_RECREATE, 1);
    s = Pass(tHero, tHero.pPlayer, pItem);
    REQUIRE(s.size() > 0xd);
    CHECK((uint8_t)s[0] == 0x9d);
    CHECK((uint8_t)s[1] == 0x15);
    // ...but not while the item is restricted.
    CItems::EditItemDataItemFlag(pItem, ITEM_FLAG_RESTRICT, 1);
    CHECK(Pass(tHero, tHero.pPlayer, pItem).empty());
    CItems::EditItemDataItemFlag(pItem, ITEM_FLAG_RESTRICT, 0);
    CItems::EditItemDataItemFlag(pItem, ITEM_FLAG_RECREATE, 0);
}

TEST_CASE("units4: processing the update list clears the commands and deletes items marked for it") {
    ITEMS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = Town().pGame;
    Hero tHero(0, "u4itproc");
    REQUIRE(tHero.pPlayer != nullptr);
    UNIT * pItem = Settled(tHero.pPlayer, "cap", 0);
    REQUIRE(pItem != nullptr);
    D2InventoryStrc * pInv = InvOf(tHero.pPlayer);
    Inv::FreeUpdatesFromInventory(pInv);
    // Nothing listed: no pending updates.
    CHECK_FALSE(UItem::HasPendingInventoryUpdates(pGame, tHero.pPlayer));
    CItems::EditItemDataD2ItemCmd(pItem, ITEMCMD_BELT_PUT_ITEM | ITEM_CMDFLAG_SETHANDITEM, 1);
    CItems::EditItemDataItemFlag(pItem, ITEM_FLAG_RECREATE | ITEM_FLAG_BROKEN, 1);
    Inv::UpsertToUpdateList(pInv, pItem);
    CHECK(UItem::HasPendingInventoryUpdates(pGame, tHero.pPlayer));
    // ClearFlagsAndCommands (Item.cpp 365) clears all 21 tabled commands and the flags
    // 0x20 2 8 0x80 0x40 1 0x200 0x40000 - not ITEM_FLAG_BROKEN (0x100), which stays.
    UItem::ProcessInventoryUpdates(pGame, tHero.pPlayer);
    CHECK(CItems::GetItemDataD2ItemCmd(pItem) == 0u);
    CHECK(CItems::ITEMSDataTestFlagsDebug(pItem, ITEM_FLAG_RECREATE, 0, (char *)"") == 0);
    CHECK(CItems::ITEMSDataTestFlagsDebug(pItem, ITEM_FLAG_BROKEN, 0, (char *)"") != 0);
    CItems::EditItemDataItemFlag(pItem, ITEM_FLAG_BROKEN, 0);
    CHECK(Inv::GetUpdates(pInv) == nullptr);
    CHECK_FALSE(UItem::HasPendingInventoryUpdates(pGame, tHero.pPlayer));

    // A body-location take clears the item's body location.
    CItems::EditItemDataD2ItemCmd(pItem, ITEMCMD_BODYLOC_TAKE_ITEM, 1);
    CItems::SetBodyLoc(pItem, INVBODYLOC_HEAD);
    Inv::UpsertToUpdateList(pInv, pItem);
    UItem::ProcessInventoryUpdates(pGame, tHero.pPlayer);
    CHECK(CItems::GetBodyLocation(pItem) == INVBODYLOC_NONE);

    // ITEMCMD_DELETE (not in the clear table) frees the item (DeleteItemAndFreeUnit takes it off its
    // owner first).
    UNIT * pGone = GiveItem(tHero.pPlayer, "cap", 4, 0);
    REQUIRE(pGone != nullptr);
    const uint32_t nGone = UnitGetId(pGone);
    CItems::EditItemDataD2ItemCmd(pGone, ITEMCMD_DELETE, 1);
    Inv::UpsertToUpdateList(pInv, pGone);
    UItem::ProcessInventoryUpdates(pGame, tHero.pPlayer);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGone) == nullptr);
}
