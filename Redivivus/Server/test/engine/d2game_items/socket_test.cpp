// Redivivus' own code, not recovered from any Blizzard binary.
//
// Socketing on the server (D2Game ItemMode PutItemInItem): gems and runes go into an identified,
// socketed item up to its socket count, take the in-item mode, and the right runes in order make a
// runeword. Expected values are the socket rules from the decompile and Arreat Summit facts.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

using namespace d2game_items;

namespace {

// A worn-or-carried item in the pack with the asked number of sockets (SetSocketCount clamps to
// the item's size and items.txt gemsockets).
UNIT * SocketedItem(UNIT * pPlayer, const char * szCode, int nSockets) {
    UNIT * pItem = GiveItem(pPlayer, szCode, 0, 0, true);
    if (pItem && nSockets > 0) {
        CItems::SetSocketCount(pItem, nSockets);
    }
    return pItem;
}

// A new socketable on the player's cursor.
UNIT * OnCursor(UNIT * pPlayer, const char * szCode) {
    UNIT * pItem = GroundItem(szCode);
    if (pItem && !PickUp(pPlayer, pItem)) {
        FreeGround(pItem);
        return nullptr;
    }
    return pItem;
}

bool Socket(UNIT * pPlayer, UNIT * pGem, UNIT * pInto) {
    int32_t nResult = 0;
    return IMode::PutItemInItem(Town().pGame, pPlayer, UnitGetId(pGem), UnitGetId(pInto), &nResult, 0, 1, 1, 1) != 0;
}

int Filled(UNIT * pItem) {
    return pItem->pInventory ? Inv::ItemItemsInItem(pItem->pInventory) : 0;
}

// Drops a socketable still on the cursor.
void DropCursor(UNIT * pPlayer) {
    UNIT * pHand = Inv::INVENTORYGetHandItem(InvOf(pPlayer));
    if (pHand) {
        Inv::SetCursorItem(InvOf(pPlayer), nullptr);
        FreeItem(pHand);
    }
}

}  // namespace

TEST_CASE("d2game items: gems fill an item's sockets and no more") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    // A long sword is 2x3 and items.txt gives it up to 4 sockets; ask for 2.
    UNIT * pSword = SocketedItem(tHero.pPlayer, "lsd", 2);
    REQUIRE(pSword != nullptr);
    REQUIRE(CItems::GetSocketsCount(pSword) == 2);
    for (int i = 0; i < 2; i++) {
        UNIT * pGem = OnCursor(tHero.pPlayer, "gcv");
        REQUIRE(pGem != nullptr);
        REQUIRE(Socket(tHero.pPlayer, pGem, pSword));
        CHECK(ModeOf(pGem) == eD2ItemAnimMode_ns::InItem);
        CHECK(Inv::INVENTORYGetHandItem(InvOf(tHero.pPlayer)) == nullptr);
        CHECK(Filled(pSword) == i + 1);
    }
    // Both sockets full: the third gem stays on the cursor.
    UNIT * pThird = OnCursor(tHero.pPlayer, "gcv");
    REQUIRE(pThird != nullptr);
    CHECK_FALSE(Socket(tHero.pPlayer, pThird, pSword));
    CHECK(ModeOf(pThird) == eD2ItemAnimMode_ns::Cursor);
    CHECK(Filled(pSword) == 2);
    DropCursor(tHero.pPlayer);
}

TEST_CASE("d2game items: an item without sockets or a non-socketable is refused") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    UNIT * pPlain = SocketedItem(tHero.pPlayer, "lsd", 0);
    REQUIRE(pPlain != nullptr);
    UNIT * pGem = OnCursor(tHero.pPlayer, "gcv");
    REQUIRE(pGem != nullptr);
    CHECK_FALSE(Socket(tHero.pPlayer, pGem, pPlain));
    CHECK(ModeOf(pGem) == eD2ItemAnimMode_ns::Cursor);
    DropCursor(tHero.pPlayer);
    // A potion is not socketable (items.txt gemapplytype / socketable type check).
    UNIT * pSocketed = SocketedItem(tHero.pPlayer, "lsd", 2);
    REQUIRE(pSocketed != nullptr);
    UNIT * pPotion = OnCursor(tHero.pPlayer, "hp1");
    REQUIRE(pPotion != nullptr);
    CHECK_FALSE(Socket(tHero.pPlayer, pPotion, pSocketed));
    CHECK(Filled(pSocketed) == 0);
    DropCursor(tHero.pPlayer);
}

TEST_CASE("d2game items: a chipped amethyst adds 40 attack rating to a weapon") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    // Arreat Summit gem table: chipped amethyst, weapon +40 to attack rating.
    UNIT * pSword = SocketedItem(tHero.pPlayer, "lsd", 1);
    REQUIRE(pSword != nullptr);
    const int32_t nBefore = Stat(pSword, UNITSTAT_tohit);
    UNIT * pGem = OnCursor(tHero.pPlayer, "gcv");
    REQUIRE(pGem != nullptr);
    REQUIRE(Socket(tHero.pPlayer, pGem, pSword));
    CHECK(Stat(pSword, UNITSTAT_tohit) - nBefore == 40);
}

TEST_CASE("d2game items: Tal then Eth in two-socket body armor makes the Stealth runeword") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    // runes.txt Stealth: Tal (r07) + Eth (r05) in body armor, two sockets.
    UNIT * pArmor = SocketedItem(tHero.pPlayer, "qui", 2);
    REQUIRE(pArmor != nullptr);
    REQUIRE(CItems::GetSocketsCount(pArmor) == 2);
    UNIT * pTal = OnCursor(tHero.pPlayer, "r07");
    REQUIRE(pTal != nullptr);
    REQUIRE(Socket(tHero.pPlayer, pTal, pArmor));
    CHECK_FALSE(CItems::CheckItemFlag(pArmor, ITEM_FLAG_RUNEWORD, __LINE__, (char *)__FILE__));
    UNIT * pEth = OnCursor(tHero.pPlayer, "r05");
    REQUIRE(pEth != nullptr);
    REQUIRE(Socket(tHero.pPlayer, pEth, pArmor));
    CHECK(CItems::CheckItemFlag(pArmor, ITEM_FLAG_RUNEWORD, __LINE__, (char *)__FILE__));
}

TEST_CASE("d2game items: runes in the wrong order make no runeword") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    UNIT * pArmor = SocketedItem(tHero.pPlayer, "qui", 2);
    REQUIRE(pArmor != nullptr);
    UNIT * pEth = OnCursor(tHero.pPlayer, "r05");
    REQUIRE(pEth != nullptr);
    REQUIRE(Socket(tHero.pPlayer, pEth, pArmor));
    UNIT * pTal = OnCursor(tHero.pPlayer, "r07");
    REQUIRE(pTal != nullptr);
    REQUIRE(Socket(tHero.pPlayer, pTal, pArmor));
    CHECK(Filled(pArmor) == 2);
    CHECK_FALSE(CItems::CheckItemFlag(pArmor, ITEM_FLAG_RUNEWORD, __LINE__, (char *)__FILE__));
}
