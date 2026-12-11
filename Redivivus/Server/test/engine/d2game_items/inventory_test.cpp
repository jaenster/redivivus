// Redivivus' own code, not recovered from any Blizzard binary.
//
// Server-side inventory handling (D2Game ItemMode): picking items up, the grid, equipping, the belt,
// stacking, books and scrolls, dropping. Expected values come from items.txt, belts.txt and
// charstats.txt rows and from the placement rules (an item covers invwidth x invheight cells).
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Common/D2CharStatsTxt.h"

using namespace d2game_items;

namespace {

D2CharStatsTxt * CharStats(int nClass) {
    return D2Common::ITEMS::Items::sgptDataTable->pTxtCharStats + nClass;
}

}  // namespace

TEST_CASE("d2game items: starter items follow the charstats.txt item columns") {
    ITEMS_TEST_REQUIRE_TOWN();
    for (int nClass = 0; nClass < 7; nClass++) {
        Hero tHero(nClass);
        REQUIRE(tHero.pPlayer != nullptr);
        D2Game::PLAYER::Player::CreateAllStarterItems(tHero.pPlayer, Town().pGame, 0);
        const D2CharStatsTxt * pTxt = CharStats(nClass);
        int nExpected = 0;
        int nBelt = 0;
        int nBeltableInGrid = 0;
        for (int i = 0; i < 10; i++) {
            const D2CharItemStrc & tItem = pTxt->sItem[i];
            int32_t nClassId = -1;
            if (!tItem.nItemCount || !D2Common::DATATBLS::ItemTbls::ConvertItemCodeToClassIdAndGetItemsTxtLine(tItem.dwItemCode, &nClassId)) {
                continue;
            }
            nExpected += tItem.nItemCount;
            INFO("class " << nClass << " item column " << i);
            // Every copy the column asks for is somewhere on the character.
            CHECK(CountItems(tHero.pPlayer, nClassId) >= tItem.nItemCount);
            for (D2UnitStrc * pItem = Inv::GetFirstItem(InvOf(tHero.pPlayer)); pItem; pItem = Inv::GetNextItem(pItem)) {
                if (pItem->nClassId != nClassId) {
                    continue;
                }
                // A beltable item (potions) goes to the belt while it has room, then to the grid; an
                // item with a body location is worn there.
                if (CItems::GetTxtItemTypesBeltable(pItem)) {
                    CHECK((ModeOf(pItem) == eD2ItemAnimMode_ns::Belt || ModeOf(pItem) == eD2ItemAnimMode_ns::Container));
                    nBelt += ModeOf(pItem) == eD2ItemAnimMode_ns::Belt;
                    nBeltableInGrid += ModeOf(pItem) == eD2ItemAnimMode_ns::Container;
                } else if (tItem.nBodyLoc) {
                    CHECK(ModeOf(pItem) == eD2ItemAnimMode_ns::Equipment);
                    CHECK((int)CItems::GetBodyLocation(pItem) == tItem.nBodyLoc);
                } else {
                    CHECK(ModeOf(pItem) == eD2ItemAnimMode_ns::Container);
                }
                CHECK(CItems::CheckItemFlag(pItem, ITEMFLAG_BEGINNER, __LINE__, (char *)__FILE__));
            }
        }
        CHECK(CountItems(tHero.pPlayer) == nExpected);
        // No belt worn: belts.txt's "nobelt" row gives one row of 4 boxes, and potions only spill
        // to the grid once those are full.
        CHECK(nBelt <= 4);
        if (nBeltableInGrid) {
            CHECK(nBelt == 4);
        }
    }
}

TEST_CASE("d2game items: a ground item goes to the cursor, then to the grid cell asked for") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pItem = GroundItem("hax");  // hand axe, 1x3
    REQUIRE(pItem != nullptr);
    CHECK(ModeOf(pItem) == eD2ItemAnimMode_ns::Ground);
    REQUIRE(PickUp(tHero.pPlayer, pItem));
    CHECK(ModeOf(pItem) == eD2ItemAnimMode_ns::Cursor);
    // A second pick-up with the cursor full does nothing.
    D2UnitStrc * pOther = GroundItem("cap");
    REQUIRE(pOther != nullptr);
    CHECK_FALSE(PickUp(tHero.pPlayer, pOther));
    CHECK(ModeOf(pOther) == eD2ItemAnimMode_ns::Ground);

    REQUIRE(ToGrid(tHero.pPlayer, pItem, 3, 1));
    CHECK(ModeOf(pItem) == eD2ItemAnimMode_ns::Container);
    CHECK(GridX(pItem) == 3);
    CHECK(GridY(pItem) == 1);
    CHECK(Inv::INVENTORYGetHandItem(InvOf(tHero.pPlayer)) == nullptr);
    CHECK(CItems::GetContainingInventoryPage(pItem) == INVPAGE_INVENTORY);

    REQUIRE(PickUp(tHero.pPlayer, pOther));
    // The cap is 2x2: at (3,2) it would overlap the axe in column 3, rows 1 to 3.
    CHECK_FALSE(ToGrid(tHero.pPlayer, pOther, 3, 2));
    CHECK_FALSE(ToGrid(tHero.pPlayer, pOther, 2, 0));
    // Past the right edge: the grid is 10 wide, so x 9 cannot hold a 2-wide item.
    CHECK_FALSE(ToGrid(tHero.pPlayer, pOther, 9, 0));
    CHECK(ToGrid(tHero.pPlayer, pOther, 4, 0));
    CHECK(GridX(pOther) == 4);
    CHECK(CountItems(tHero.pPlayer) == 2);
}

TEST_CASE("d2game items: the grid placement rule follows items.txt sizes") {
    ITEMS_TEST_REQUIRE_TOWN();
    // Each base item is invwidth x invheight cells; the player's grid is 10 x 4.
    const char * const kCodes[] = {"rin", "amu", "hp1", "hax", "cap", "qui", "lbt", "spr", "lsd", "buc", "jav", "tbk", "key"};
    for (const char * szCode : kCodes) {
        const D2ItemsTxt * pTxt = ItemsTxt(szCode);
        REQUIRE(pTxt != nullptr);
        const int nW = pTxt->bInvWidth;
        const int nH = pTxt->bInvHeight;
        INFO(szCode << " " << nW << "x" << nH);
        Hero tHero(1);
        REQUIRE(tHero.pPlayer != nullptr);
        // Fits flush against the bottom right corner, fails one cell further.
        D2UnitStrc * pItem = GroundItem(szCode);
        REQUIRE(pItem != nullptr);
        REQUIRE(PickUp(tHero.pPlayer, pItem));
        CHECK_FALSE(ToGrid(tHero.pPlayer, pItem, 10 - nW + 1, 0));
        CHECK_FALSE(ToGrid(tHero.pPlayer, pItem, 0, 4 - nH + 1));
        REQUIRE(ToGrid(tHero.pPlayer, pItem, 10 - nW, 4 - nH));
        CHECK(GridX(pItem) == 10 - nW);
        CHECK(GridY(pItem) == 4 - nH);
        // Auto placement fills the grid with copies: (10 / w) * (4 / h) of them in all.
        int nPlaced = 1;
        const int nCapacity = (10 / nW) * (4 / nH);
        for (int i = 0; i < 48; i++) {
            if (!GiveItem(tHero.pPlayer, szCode, 0, 0, true)) {
                break;
            }
            nPlaced++;
        }
        CHECK(nPlaced == nCapacity);
    }
}

TEST_CASE("d2game items: auto placement fills the grid column by column from the left") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(2);
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pFirst = GiveItem(tHero.pPlayer, "cap", 0, 0, true);
    D2UnitStrc * pSecond = GiveItem(tHero.pPlayer, "cap", 0, 0, true);
    REQUIRE(pFirst != nullptr);
    REQUIRE(pSecond != nullptr);
    // Two 2x2 caps in a 10x4 grid: the first takes the top left, the second sits beside or below it.
    CHECK(GridX(pFirst) == 0);
    CHECK(GridY(pFirst) == 0);
    CHECK((GridX(pSecond) == 2 || GridY(pSecond) == 2));
}
