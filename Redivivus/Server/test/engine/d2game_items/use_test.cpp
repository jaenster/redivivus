// Redivivus' own code, not recovered from any Blizzard binary.
//
// Using items on items and picking up straight to the pack (D2Game ItemMode UseItemOnItem,
// PickToInventory): identify scrolls and tomes, and the pick-up placement rule. Expected values come
// from the decompiled branches and items.txt sizes.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

using namespace d2game_items;

namespace {

bool Identified(D2UnitStrc * pItem) {
    return CItems::CheckItemFlag(pItem, ITEMFLAG_IDENTIFIED, __LINE__, (char *)__FILE__) != 0;
}

// A magic ring in the pack with its identified flag clear, as a monster drop has it.
D2UnitStrc * UnidentifiedRing(D2UnitStrc * pPlayer, int nX, int nY) {
    D2UnitStrc * pRing = GiveItem(pPlayer, "rin", nX, nY, false, QUALITY_MAGIC);
    if (pRing) {
        CItems::EditItemDataItemFlag(pRing, ITEMFLAG_IDENTIFIED, 0);
    }
    return pRing;
}

// The client's two steps: right-click the scroll (the 0x20 use handler's server half, whose item
// spell init arms the scroll with the cursor flag), then click the target (0x27, UseItemOnItem, whose
// item spell destroy step identifies).
bool UseOn(D2UnitStrc * pPlayer, D2UnitStrc * pScroll, D2UnitStrc * pTarget) {
    BOOL bResult = 0;
    IMode::SpecialItemsBonuses(Town().pGame, pPlayer, UnitGetId(pScroll), GridX(pPlayer), GridY(pPlayer), &bResult);
    return IMode::UseItemOnItem(Town().pGame, pPlayer, (int32_t)UnitGetId(pTarget), (int32_t)UnitGetId(pScroll), &bResult) != 0;
}

}  // namespace

TEST_CASE("d2game items: an identify scroll identifies the item and is used up") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    D2UnitStrc * pRing = UnidentifiedRing(tHero.pPlayer, 0, 0);
    D2UnitStrc * pScroll = GiveItem(tHero.pPlayer, "isc", 1, 0);
    REQUIRE(pRing != nullptr);
    REQUIRE(pScroll != nullptr);
    REQUIRE_FALSE(Identified(pRing));
    CHECK(UseOn(tHero.pPlayer, pScroll, pRing));
    CHECK(Identified(pRing));
    CHECK(CountItems(tHero.pPlayer, ClassIdOf("isc")) == 0);
    CHECK(CountItems(tHero.pPlayer, ClassIdOf("rin")) == 1);
}

TEST_CASE("d2game items: a tome of identify spends one charge per use and stays") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    D2UnitStrc * pTome = GiveItem(tHero.pPlayer, "ibk", 0, 0);
    REQUIRE(pTome != nullptr);
    SetStat(pTome, UNITSTAT_quantity, 2);
    D2UnitStrc * pA = UnidentifiedRing(tHero.pPlayer, 2, 0);
    D2UnitStrc * pB = UnidentifiedRing(tHero.pPlayer, 3, 0);
    D2UnitStrc * pC = UnidentifiedRing(tHero.pPlayer, 4, 0);
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    REQUIRE(pC != nullptr);
    CHECK(UseOn(tHero.pPlayer, pTome, pA));
    CHECK(Stat(pTome, UNITSTAT_quantity) == 1);
    CHECK(UseOn(tHero.pPlayer, pTome, pB));
    CHECK(Stat(pTome, UNITSTAT_quantity) == 0);
    CHECK(Identified(pA));
    CHECK(Identified(pB));
    // An empty tome casts nothing (UseItemOnItem's quantity <= 0 branch).
    CHECK_FALSE(UseOn(tHero.pPlayer, pTome, pC));
    CHECK_FALSE(Identified(pC));
    CHECK(CountItems(tHero.pPlayer, ClassIdOf("ibk")) == 1);
}

TEST_CASE("d2game items: a scroll is not used on itself or with an item on the cursor") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    D2UnitStrc * pScroll = GiveItem(tHero.pPlayer, "isc", 0, 0);
    D2UnitStrc * pRing = UnidentifiedRing(tHero.pPlayer, 1, 0);
    REQUIRE(pScroll != nullptr);
    REQUIRE(pRing != nullptr);
    CHECK_FALSE(UseOn(tHero.pPlayer, pScroll, pScroll));
    D2UnitStrc * pHeld = GroundItem("cap");
    REQUIRE(PickUp(tHero.pPlayer, pHeld));
    CHECK_FALSE(UseOn(tHero.pPlayer, pScroll, pRing));
    CHECK_FALSE(Identified(pRing));
    CHECK(CountItems(tHero.pPlayer, ClassIdOf("isc")) == 1);
}

TEST_CASE("d2game items: picking up to the pack fills free cells until none fits") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    // Plate mail is 2x3: a 10x4 pack holds (10/2) x (4/3) = 5 of them.
    const D2ItemsTxt * pTxt = ItemsTxt("plt");
    REQUIRE(pTxt != nullptr);
    const int nFit = (10 / pTxt->bInvWidth) * (4 / pTxt->bInvHeight);
    int nPicked = 0;
    for (int i = 0; i < nFit + 1; i++) {
        D2UnitStrc * pItem = GroundItem("plt");
        REQUIRE(pItem != nullptr);
        uint32_t nResult = 0;
        IMode::PickToInventory(Town().pGame, tHero.pPlayer, UnitGetId(pItem), &nResult);
        if (ModeOf(pItem) == eD2ItemAnimMode_ns::Container) {
            nPicked++;
            CHECK(CItems::GetContainingInventoryPage(pItem) == INVPAGE_INVENTORY);
        } else {
            CHECK(ModeOf(pItem) == eD2ItemAnimMode_ns::Ground);
            FreeGround(pItem);
        }
    }
    CHECK(nPicked == nFit);
    CHECK(Inv::INVENTORYGetHandItem(InvOf(tHero.pPlayer)) == nullptr);
}
