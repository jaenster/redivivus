// Redivivus' own code, not recovered from any Blizzard binary.
//
// Item moves on the server (D2Game ItemMode): auto-stacking on pick-up (CheckAutoStack,
// sAutoStackItem, the scroll-into-tome path), swapping an equipped item for the cursor item
// (EquipItemToSwapBodyLoc), swapping a cursor potion into the belt (BeltSwapItem) and putting an
// item into a cube (PlaceItemInCube). Expected values come from the decompiled branches and the
// items.txt stack columns.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

using namespace d2game_items;

namespace d2game_objects_moves {

D2UnitStrc * CursorOf(D2UnitStrc * pPlayer) {
    return Inv::INVENTORYGetHandItem(InvOf(pPlayer));
}

// Picks the ground item straight into the pack (the 0x16 pick-up handler with the to-pack flag).
void PickToPack(D2UnitStrc * pPlayer, D2UnitStrc * pItem) {
    uint32_t nResult = 0;
    IMode::PickToInventory(Town().pGame, pPlayer, UnitGetId(pItem), &nResult);
}

bool StillExists(D2UnitStrc * pItem, uint32_t nGuid) {
    return D2Game::UNIT::SUnit::FindUnitFromTable(Town().pGame, UNIT_ITEM, nGuid) == pItem;
}

}  // namespace d2game_objects_moves

using namespace d2game_objects_moves;

TEST_CASE("d2game objects: a tome picked up onto a tome merges its charges up to the items.txt maxstack") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "tomes");
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pTome = GiveItem(tHero.pPlayer, "tbk", 0, 0);
    REQUIRE(pTome != nullptr);
    const int32_t nMax = ItemsTxt("tbk")->dwMaxStack;
    // items.txt Tome of Town Portal: maxstack 20.
    CHECK(nMax == 20);
    SetStat(pTome, UNITSTAT_quantity, 5);
    D2UnitStrc * pOther = GroundItem("tbk");
    REQUIRE(pOther != nullptr);
    SetStat(pOther, UNITSTAT_quantity, 7);
    const uint32_t nOtherGuid = UnitGetId(pOther);
    PickToPack(tHero.pPlayer, pOther);
    // CheckAutoStack: the book in the pack takes the charges; the picked tome is used up.
    CHECK(Stat(pTome, UNITSTAT_quantity) == 12);
    CHECK_FALSE(StillExists(pOther, nOtherGuid));
    CHECK(CountItems(tHero.pPlayer, ClassIdOf("tbk")) == 1);

    // Past the maximum the pack tome is capped and the rest stays on the ground tome.
    D2UnitStrc * pThird = GroundItem("tbk");
    REQUIRE(pThird != nullptr);
    SetStat(pThird, UNITSTAT_quantity, 15);
    PickToPack(tHero.pPlayer, pThird);
    CHECK(Stat(pTome, UNITSTAT_quantity) == nMax);
    if (StillExists(pThird, UnitGetId(pThird)) && ModeOf(pThird) == eD2ItemAnimMode_ns::Ground) {
        CHECK(Stat(pThird, UNITSTAT_quantity) == 12 + 15 - nMax);
        FreeGround(pThird);
    }
}

TEST_CASE("d2game objects: a scroll picked up with its tome in the pack goes into the tome") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(1, "scrolls");
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pTome = GiveItem(tHero.pPlayer, "ibk", 0, 0);
    REQUIRE(pTome != nullptr);
    SetStat(pTome, UNITSTAT_quantity, 3);
    D2UnitStrc * pScroll = GroundItem("isc");
    REQUIRE(pScroll != nullptr);
    const uint32_t nGuid = UnitGetId(pScroll);
    PickToPack(tHero.pPlayer, pScroll);
    // sCheckInventorySlot -> InsertScrollIntoBook: one charge more, the scroll gone.
    CHECK(Stat(pTome, UNITSTAT_quantity) == 4);
    CHECK_FALSE(StillExists(pScroll, nGuid));
    CHECK(CountItems(tHero.pPlayer, ClassIdOf("isc")) == 0);
}

TEST_CASE("d2game objects: arrows picked up stack onto the quiver in the pack") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "arrows");
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pQuiver = GiveItem(tHero.pPlayer, "aqv", 0, 0);
    REQUIRE(pQuiver != nullptr);
    const int32_t nMax = ItemsTxt("aqv")->dwMaxStack;
    REQUIRE(nMax > 40);
    SetStat(pQuiver, UNITSTAT_quantity, 10);
    D2UnitStrc * pMore = GroundItem("aqv");
    REQUIRE(pMore != nullptr);
    SetStat(pMore, UNITSTAT_quantity, 20);
    const uint32_t nGuid = UnitGetId(pMore);
    PickToPack(tHero.pPlayer, pMore);
    // itemtypes.txt arrows autostack: sAutoStackItem adds the picked quantity to the pack stack.
    CHECK(Stat(pQuiver, UNITSTAT_quantity) == 30);
    CHECK_FALSE(StillExists(pMore, nGuid));
}

TEST_CASE("d2game objects: a two-handed weapon from the cursor takes the arm and sends the shield to the cursor") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "swaparm");
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pShield = WearItem(tHero.pPlayer, "buc", BODYLOC_L_ARM);
    REQUIRE(pShield != nullptr);
    D2UnitStrc * pBow = GroundItem("sbw");
    REQUIRE(pBow != nullptr);
    REQUIRE(PickUp(tHero.pPlayer, pBow));
    BOOL bBad = 0;
    // EquipItemToSwapBodyLoc: only the arms; the item in the other arm comes off to the cursor.
    // bSkipRequirementsCheck 1 keeps the bow's requirements out of this case.
    CHECK(IMode::EquipItemToSwapBodyLoc(Town().pGame, tHero.pPlayer, UnitGetId(pBow), BODYLOC_R_ARM, 1, &bBad));
    CHECK(Inv::GetItemByGridOffset(InvOf(tHero.pPlayer), BODYLOC_R_ARM) == pBow);
    CHECK(ModeOf(pBow) == eD2ItemAnimMode_ns::Equipment);
    CHECK(Inv::GetItemByGridOffset(InvOf(tHero.pPlayer), BODYLOC_L_ARM) == nullptr);
    CHECK(CursorOf(tHero.pPlayer) == pShield);
    CHECK(ModeOf(pShield) == eD2ItemAnimMode_ns::Cursor);
    // Any other body location is bad parameters.
    bBad = 0;
    CHECK_FALSE(IMode::EquipItemToSwapBodyLoc(Town().pGame, tHero.pPlayer, UnitGetId(pShield), BODYLOC_FEET, 1, &bBad));
    CHECK(bBad);
    CHECK(CursorOf(tHero.pPlayer) == pShield);
    Inv::SetCursorItem(InvOf(tHero.pPlayer), nullptr);
    FreeItem(pShield);
}

TEST_CASE("d2game objects: a cursor potion swaps places with a potion in the belt") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(2, "beltswap");
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pRed = GroundItem("hp1");
    REQUIRE(pRed != nullptr);
    REQUIRE(PickUp(tHero.pPlayer, pRed));
    BOOL bBad = 0;
    REQUIRE(IMode::TryPlaceInBelt(Town().pGame, tHero.pPlayer, UnitGetId(pRed), 0, 1, &bBad));
    REQUIRE(ModeOf(pRed) == eD2ItemAnimMode_ns::Belt);
    const int nSlot = GridX(pRed);
    D2UnitStrc * pBlue = GroundItem("mp1");
    REQUIRE(pBlue != nullptr);
    REQUIRE(PickUp(tHero.pPlayer, pBlue));
    BOOL bBadSwap = 0;
    CHECK(IMode::BeltSwapItem(Town().pGame, tHero.pPlayer, UnitGetId(pBlue), UnitGetId(pRed), &bBadSwap));
    // BeltSwapItem: the cursor potion takes the belt box, the belt potion goes to the cursor.
    CHECK(ModeOf(pBlue) == eD2ItemAnimMode_ns::Belt);
    CHECK(GridX(pBlue) == nSlot);
    CHECK(CursorOf(tHero.pPlayer) == pRed);
    CHECK(ModeOf(pRed) == eD2ItemAnimMode_ns::Cursor);
    Inv::SetCursorItem(InvOf(tHero.pPlayer), nullptr);
    FreeItem(pRed);
}

TEST_CASE("d2game objects: a cursor item dropped onto the cube goes into the cube page") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(5, "cubeput");
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pCube = GiveItem(tHero.pPlayer, "box", 0, 0);
    REQUIRE(pCube != nullptr);
    D2UnitStrc * pGem = GroundItem("gcv");
    REQUIRE(pGem != nullptr);
    REQUIRE(PickUp(tHero.pPlayer, pGem));
    int nResult = 0;
    CHECK(IMode::PlaceItemInCube(Town().pGame, tHero.pPlayer, (int32_t)UnitGetId(pGem), (int32_t)UnitGetId(pCube), &nResult));
    CHECK(CursorOf(tHero.pPlayer) == nullptr);
    CHECK(ModeOf(pGem) == eD2ItemAnimMode_ns::Container);
    CHECK(CItems::GetContainingInventoryPage(pGem) == INVPAGE_CUBE);
}

TEST_CASE("d2game objects: a bow put on the shield arm sends the weapon to the pack and the shield to the cursor") {
    ITEMS_TEST_REQUIRE_TOWN();
    // A joined amazon, so the short bow's dexterity requirement is met (charstats.txt: dex 25).
    D2GamePlayersTest::TestPlayer tPlayer(0, "BowOnShield");
    REQUIRE(tPlayer.Ok());
    struct {
        D2UnitStrc * pPlayer;
    } tHero = {tPlayer.pUnit};
    D2InventoryStrc * pInv = InvOf(tHero.pPlayer);
    // The amazon's starting kit (charstats.txt) holds javelins in the right arm and a buckler in the
    // left; a sword and buckler are worn when a slot is empty.
    D2UnitStrc * pSword = Inv::GetItemByGridOffset(pInv, BODYLOC_R_ARM);
    if (!pSword) {
        pSword = WearItem(tHero.pPlayer, "ssd", BODYLOC_R_ARM);
    }
    D2UnitStrc * pShield = Inv::GetItemByGridOffset(pInv, BODYLOC_L_ARM);
    if (!pShield) {
        pShield = WearItem(tHero.pPlayer, "buc", BODYLOC_L_ARM);
    }
    REQUIRE(pSword != nullptr);
    REQUIRE(pShield != nullptr);
    D2UnitStrc * pBow = GroundItem("sbw");
    REQUIRE(pBow != nullptr);
    REQUIRE(PickUp(tHero.pPlayer, pBow));
    // sGetEquipSwapAction: the target arm is taken, the bow and the shield do not stack, an amazon
    // does not dual-wield, and the right-arm weapon fits the pack: action 7.
    REQUIRE(Inv::GetEquipActionForBodySlot(tHero.pPlayer, BODYLOC_L_ARM, pBow, 1) == 7);
    int nToken = 0;
    const BOOL bDone = IMode::EquipItemToBodyLoc2(Town().pGame, tHero.pPlayer, UnitGetId(pBow), BODYLOC_L_ARM, &nToken);
    REQUIRE(bDone);
    CHECK(nToken == 0);
    // The other arm's weapon goes to the inventory grid (AutoPlaceItemInGrid), the new item takes the
    // target arm, the item that was there ends on the cursor.
    CHECK(Inv::GetItemByGridOffset(pInv, BODYLOC_L_ARM) == pBow);
    CHECK(Inv::GetItemByGridOffset(pInv, BODYLOC_R_ARM) == nullptr);
    CHECK(ModeOf(pSword) == eD2ItemAnimMode_ns::Container);
    CHECK(CItems::GetContainingInventoryPage(pSword) == INVPAGE_INVENTORY);
    CHECK(CursorOf(tHero.pPlayer) == pShield);
    Inv::SetCursorItem(pInv, nullptr);
    FreeItem(pShield);
}
