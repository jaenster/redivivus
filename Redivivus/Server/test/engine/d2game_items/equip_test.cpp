// Redivivus' own code, not recovered from any Blizzard binary.
//
// Equipping and the belt on the server (D2Game ItemMode): body locations from itemtypes.txt, the
// strength and dexterity requirements from items.txt, swapping, the weapon switch, the belt boxes,
// stacking, tomes and scrolls, and dropping to the ground.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include <stdlib.h>

using namespace d2game_items;

namespace {

UNIT * Worn(UNIT * pPlayer, int nBodyLoc) {
    for (UNIT * pItem = Inv::GetFirstItem(InvOf(pPlayer)); pItem; pItem = Inv::GetNextItem(pItem)) {
        if (ModeOf(pItem) == eD2ItemAnimMode_ns::Equipment && (int)CItems::GetBodyLocation(pItem) == nBodyLoc) {
            return pItem;
        }
    }
    return nullptr;
}

// Picks the new item up and puts it on the body location; the item stays on the cursor on failure.
bool Wear(UNIT * pPlayer, UNIT * pItem, EINVBODYLOC eLoc, BOOL * pbBad = nullptr) {
    BOOL bBad = 0;
    const BOOL bOk = IMode::EquipItemToBodyLoc(Town().pGame, pPlayer, UnitGetId(pItem), eLoc, 0, &bBad);
    if (pbBad) {
        *pbBad = bBad;
    }
    return bOk && ModeOf(pItem) == eD2ItemAnimMode_ns::Equipment;
}

UNIT * CursorItem(UNIT * pPlayer) {
    return Inv::INVENTORYGetHandItem(InvOf(pPlayer));
}

// Strong enough for any base item.
void MakeStrong(UNIT * pPlayer) {
    SetStat(pPlayer, UNITSTAT_strength, 250);
    SetStat(pPlayer, UNITSTAT_dexterity, 250);
    SetStat(pPlayer, UNITSTAT_level, 99);
}

}  // namespace

TEST_CASE("d2game items: an item is worn only where its item type may go") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    REQUIRE(tHero.pPlayer != nullptr);
    MakeStrong(tHero.pPlayer);
    UNIT * pCap = GroundItem("cap");
    REQUIRE(pCap != nullptr);
    REQUIRE(PickUp(tHero.pPlayer, pCap));
    // A helm: itemtypes.txt gives "helm" BodyLoc1 = BodyLoc2 = head.
    CHECK_FALSE(Wear(tHero.pPlayer, pCap, INVBODYLOC_FEET));
    CHECK_FALSE(Wear(tHero.pPlayer, pCap, INVBODYLOC_RARM));
    CHECK(CursorItem(tHero.pPlayer) == pCap);
    REQUIRE(Wear(tHero.pPlayer, pCap, INVBODYLOC_HEAD));
    CHECK(Worn(tHero.pPlayer, INVBODYLOC_HEAD) == pCap);
    CHECK(CItems::GetBodyLocation(pCap) == INVBODYLOC_HEAD);
    CHECK(CursorItem(tHero.pPlayer) == nullptr);
    // The cap's armor class now counts on the player (items.txt minac >= 3 for cap).
    CHECK(Stat(tHero.pPlayer, UNITSTAT_armorclass) >= Stat(pCap, UNITSTAT_armorclass));
    CHECK(Stat(pCap, UNITSTAT_armorclass) >= 3);

    // Taking it off puts it back on the cursor.
    uint32_t nBad = 0;
    REQUIRE(IMode::TakeItemFromBodyLoc(Town().pGame, tHero.pPlayer, INVBODYLOC_HEAD, 0, &nBad));
    CHECK(CursorItem(tHero.pPlayer) == pCap);
    CHECK(ModeOf(pCap) == eD2ItemAnimMode_ns::Cursor);
    CHECK(Worn(tHero.pPlayer, INVBODYLOC_HEAD) == nullptr);
    // Nothing worn there now: a second take fails.
    UNIT * pHeld = pCap;
    REQUIRE(ToGrid(tHero.pPlayer, pHeld, 0, 0));
    CHECK_FALSE(IMode::TakeItemFromBodyLoc(Town().pGame, tHero.pPlayer, INVBODYLOC_HEAD, 0, &nBad));
}

TEST_CASE("d2game items: wearing checks the items.txt strength and dexterity requirements") {
    ITEMS_TEST_REQUIRE_TOWN();
    const char * const kCodes[] = {"lsd", "bsw", "lbw", "spl", "gth", "kit"};
    for (const char * szCode : kCodes) {
        const D2ItemsTxt * pTxt = ItemsTxt(szCode);
        REQUIRE(pTxt != nullptr);
        INFO(std::string(szCode) << " str " << pTxt->nReqStr << " dex " << pTxt->wReqDex);
        Hero tHero(4);
        REQUIRE(tHero.pPlayer != nullptr);
        SetStat(tHero.pPlayer, UNITSTAT_level, 99);
        // CheckEquipRequirements fails any stat <= 0 even against a requirement of 0, so 1 is the floor.
        SetStat(tHero.pPlayer, UNITSTAT_strength, pTxt->nReqStr > 1 ? pTxt->nReqStr - 1 : 1);
        SetStat(tHero.pPlayer, UNITSTAT_dexterity, pTxt->wReqDex > 1 ? pTxt->wReqDex : 1);
        UNIT * pItem = GroundItem(szCode);
        REQUIRE(pItem != nullptr);
        REQUIRE(PickUp(tHero.pPlayer, pItem));
        EINVBODYLOC eLoc1 = 0;
        EINVBODYLOC eLoc2 = 0;
        CItems::GetTxtItemTypesBodyLoc1andBodyLoc2(pItem, &eLoc1, &eLoc2);
        if (pTxt->nReqStr > 0) {
            BOOL bBad = 0;
            CHECK_FALSE(Wear(tHero.pPlayer, pItem, eLoc1, &bBad));
            CHECK(CItems::CheckEquipRequirements(pItem, tHero.pPlayer, 0, nullptr, nullptr, nullptr) == 0);
        }
        SetStat(tHero.pPlayer, UNITSTAT_strength, pTxt->nReqStr);
        SetStat(tHero.pPlayer, UNITSTAT_dexterity, pTxt->wReqDex > 1 ? pTxt->wReqDex - 1 : 0);
        CHECK_FALSE(Wear(tHero.pPlayer, pItem, eLoc1));
        SetStat(tHero.pPlayer, UNITSTAT_dexterity, pTxt->wReqDex > 1 ? pTxt->wReqDex : 1);
        CHECK(Wear(tHero.pPlayer, pItem, eLoc1));
        CHECK(IMode::CheckItemRequirements(tHero.pPlayer, pItem) != 0);
    }
}

TEST_CASE("d2game items: a shield goes to the other hand and a two-hander takes both") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    REQUIRE(tHero.pPlayer != nullptr);
    MakeStrong(tHero.pPlayer);
    UNIT * pSword = GroundItem("ssd");
    UNIT * pShield = GroundItem("buc");
    REQUIRE(pSword != nullptr);
    REQUIRE(pShield != nullptr);
    REQUIRE(PickUp(tHero.pPlayer, pSword));
    REQUIRE(Wear(tHero.pPlayer, pSword, INVBODYLOC_RARM));
    REQUIRE(PickUp(tHero.pPlayer, pShield));
    REQUIRE(Wear(tHero.pPlayer, pShield, INVBODYLOC_LARM));
    CHECK(Inv::GetEquipedWeapon(InvOf(tHero.pPlayer)) == pSword);
    CHECK(Worn(tHero.pPlayer, INVBODYLOC_LARM) == pShield);
    // A two-handed sword (items.txt 2handed=1, 2handedwclass) cannot go into the free-handed slot
    // swap while the shield is worn: the swap puts the sword on the cursor in exchange.
    UNIT * pTwoHander = GroundItem("2hs");
    REQUIRE(pTwoHander != nullptr);
    REQUIRE(PickUp(tHero.pPlayer, pTwoHander));
    CHECK(CItems::IsTwoHanded(pTwoHander));
    uint32_t nBad = 0;
    const BOOL bSwapped = IMode::Swap2HandItem(Town().pGame, tHero.pPlayer, UnitGetId(pTwoHander), INVBODYLOC_RARM, 0, &nBad);
    if (bSwapped) {
        CHECK(Worn(tHero.pPlayer, INVBODYLOC_RARM) == pTwoHander);
        CHECK(CursorItem(tHero.pPlayer) != pTwoHander);
    } else {
        CHECK(CursorItem(tHero.pPlayer) == pTwoHander);
        CHECK(Worn(tHero.pPlayer, INVBODYLOC_RARM) == pSword);
    }
}

TEST_CASE("d2game items: swapping an equipped item puts the old one on the cursor") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(1);
    REQUIRE(tHero.pPlayer != nullptr);
    MakeStrong(tHero.pPlayer);
    UNIT * pFirst = GroundItem("cap");
    REQUIRE(PickUp(tHero.pPlayer, pFirst));
    REQUIRE(Wear(tHero.pPlayer, pFirst, INVBODYLOC_HEAD));
    UNIT * pSecond = GroundItem("skp");
    REQUIRE(pSecond != nullptr);
    REQUIRE(PickUp(tHero.pPlayer, pSecond));
    uint32_t nBad = 0;
    REQUIRE(IMode::Swap2HandItem(Town().pGame, tHero.pPlayer, UnitGetId(pSecond), INVBODYLOC_HEAD, 0, &nBad));
    CHECK(Worn(tHero.pPlayer, INVBODYLOC_HEAD) == pSecond);
    CHECK(CursorItem(tHero.pPlayer) == pFirst);
    CHECK(ModeOf(pFirst) == eD2ItemAnimMode_ns::Cursor);
    REQUIRE(ToGrid(tHero.pPlayer, pFirst, 0, 0));
}

TEST_CASE("d2game items: the weapon switch trades the two weapon sets") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    REQUIRE(tHero.pPlayer != nullptr);
    MakeStrong(tHero.pPlayer);
    UNIT * pMain = GroundItem("ssd");
    UNIT * pAlt = GroundItem("hax");
    REQUIRE(PickUp(tHero.pPlayer, pMain));
    REQUIRE(Wear(tHero.pPlayer, pMain, INVBODYLOC_RARM));
    REQUIRE(PickUp(tHero.pPlayer, pAlt));
    BOOL bBad = 0;
    REQUIRE(IMode::EquipItemToBodyLoc(Town().pGame, tHero.pPlayer, UnitGetId(pAlt), INVBODYLOC_RARM2, 0, &bBad));
    CHECK(Worn(tHero.pPlayer, INVBODYLOC_RARM2) == pAlt);
    BOOL bDone = 0;
    IMode::WeaponSwap(Town().pGame, tHero.pPlayer, &bDone);
    CHECK(Worn(tHero.pPlayer, INVBODYLOC_RARM) == pAlt);
    CHECK(Worn(tHero.pPlayer, INVBODYLOC_RARM2) == pMain);
    CHECK(Inv::GetEquipedWeapon(InvOf(tHero.pPlayer)) == pAlt);
    // Twice is back where it started.
    IMode::WeaponSwap(Town().pGame, tHero.pPlayer, &bDone);
    CHECK(Worn(tHero.pPlayer, INVBODYLOC_RARM) == pMain);
    CHECK(Worn(tHero.pPlayer, INVBODYLOC_RARM2) == pAlt);
}

TEST_CASE("d2game items: potions fill the belt boxes belts.txt gives the worn belt") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(3);
    REQUIRE(tHero.pPlayer != nullptr);
    MakeStrong(tHero.pPlayer);
    // No belt: 4 boxes (belts.txt "nobelt" row). A sash (lbl) has 8 boxes, a belt (mbl) 12.
    auto FillBelt = [&]() {
        int n = 0;
        for (int i = 0; i < 20; i++) {
            UNIT * pPotion = GroundItem("hp1");
            REQUIRE(pPotion != nullptr);
            REQUIRE(PickUp(tHero.pPlayer, pPotion));
            BOOL bBad = 0;
            if (!IMode::TryPlaceInBelt(Town().pGame, tHero.pPlayer, UnitGetId(pPotion), 0, 1, &bBad)) {
                Inv::SetCursorItem(InvOf(tHero.pPlayer), nullptr);
                FreeItem(pPotion);
                break;
            }
            CHECK(ModeOf(pPotion) == eD2ItemAnimMode_ns::Belt);
            n++;
        }
        return n;
    };
    CHECK(FillBelt() == 4);
    UNIT * pBelt = GroundItem("mbl");
    REQUIRE(pBelt != nullptr);
    REQUIRE(PickUp(tHero.pPlayer, pBelt));
    REQUIRE(Wear(tHero.pPlayer, pBelt, INVBODYLOC_BELT));
    CHECK(FillBelt() == 12 - 4);

    // Taking one potion out of the belt puts it on the cursor.
    UNIT * pFirst = nullptr;
    for (UNIT * pItem = Inv::GetFirstItem(InvOf(tHero.pPlayer)); pItem; pItem = Inv::GetNextItem(pItem)) {
        if (ModeOf(pItem) == eD2ItemAnimMode_ns::Belt) {
            pFirst = pItem;
            break;
        }
    }
    REQUIRE(pFirst != nullptr);
    uint32_t nResult = 0;
    REQUIRE(IMode::BeltTakeItem(Town().pGame, tHero.pPlayer, UnitGetId(pFirst), &nResult));
    CHECK(CursorItem(tHero.pPlayer) == pFirst);
    CHECK(ModeOf(pFirst) == eD2ItemAnimMode_ns::Cursor);
    REQUIRE(ToGrid(tHero.pPlayer, pFirst, 0, 0));
    // A non-beltable item never goes to the belt.
    UNIT * pCap = GroundItem("cap");
    REQUIRE(PickUp(tHero.pPlayer, pCap));
    BOOL bBad = 0;
    CHECK_FALSE(IMode::TryPlaceInBelt(Town().pGame, tHero.pPlayer, UnitGetId(pCap), 0, 1, &bBad));
    REQUIRE(ToGrid(tHero.pPlayer, pCap, 0, 2));
}

TEST_CASE("d2game items: stacking merges quantities up to the items.txt maxstack") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    REQUIRE(tHero.pPlayer != nullptr);
    const D2ItemsTxt * pTxt = ItemsTxt("key");
    REQUIRE(pTxt != nullptr);
    REQUIRE(pTxt->bStackable);
    UNIT * pStack = GiveItem(tHero.pPlayer, "key", 0, 0);
    REQUIRE(pStack != nullptr);
    SetStat(pStack, UNITSTAT_quantity, 5);
    UNIT * pMore = GroundItem("key");
    REQUIRE(pMore != nullptr);
    SetStat(pMore, UNITSTAT_quantity, 7);
    REQUIRE(PickUp(tHero.pPlayer, pMore));
    BOOL bBad = 0;
    REQUIRE(IMode::StackItem(Town().pGame, tHero.pPlayer, UnitGetId(pMore), UnitGetId(pStack), &bBad));
    CHECK(Stat(pStack, UNITSTAT_quantity) == 12);
    CHECK(CountItems(tHero.pPlayer, pStack->nClassId) == 1);
    // Over maxstack: the target fills to maxstack and the rest stays on the cursor.
    UNIT * pBig = GroundItem("key");
    REQUIRE(pBig != nullptr);
    SetStat(pBig, UNITSTAT_quantity, pTxt->dwMaxStack - 2);
    REQUIRE(PickUp(tHero.pPlayer, pBig));
    IMode::StackItem(Town().pGame, tHero.pPlayer, UnitGetId(pBig), UnitGetId(pStack), &bBad);
    CHECK(Stat(pStack, UNITSTAT_quantity) == pTxt->dwMaxStack);
    CHECK(Stat(pBig, UNITSTAT_quantity) == 12 - 2);
    CHECK(CursorItem(tHero.pPlayer) == pBig);
    // Different classes never stack.
    REQUIRE(ToGrid(tHero.pPlayer, pBig, 2, 0));
    UNIT * pArrows = GroundItem("aqv");
    REQUIRE(PickUp(tHero.pPlayer, pArrows));
    IMode::StackItem(Town().pGame, tHero.pPlayer, UnitGetId(pArrows), UnitGetId(pStack), &bBad);
    CHECK(Stat(pStack, UNITSTAT_quantity) == pTxt->dwMaxStack);
    CHECK(CursorItem(tHero.pPlayer) == pArrows);
    REQUIRE(ToGrid(tHero.pPlayer, pArrows, 4, 0));
}

TEST_CASE("d2game items: a scroll goes into the matching tome and adds one charge") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    REQUIRE(tHero.pPlayer != nullptr);
    UNIT * pTome = GiveItem(tHero.pPlayer, "ibk", 0, 0);
    REQUIRE(pTome != nullptr);
    SetStat(pTome, UNITSTAT_quantity, 3);
    UNIT * pScroll = GroundItem("isc");
    REQUIRE(pScroll != nullptr);
    REQUIRE(PickUp(tHero.pPlayer, pScroll));
    BOOL bBad = 0;
    const int32_t nScrollGUID = (int32_t)UnitGetId(pScroll);
    REQUIRE(IMode::InsertScrollIntoBook(Town().pGame, tHero.pPlayer, nScrollGUID, UnitGetId(pTome), &bBad));
    CHECK(Stat(pTome, UNITSTAT_quantity) == 4);
    // The scroll is consumed.
    CHECK(SUnit::FindUnitFromTable(Town().pGame, UNIT_ITEM, nScrollGUID) == nullptr);
    CHECK(CursorItem(tHero.pPlayer) == nullptr);
    // (A scroll of the other kind halts the server, InsertScrollIntoBook line 0x149c: never sent here.)
    // A full tome (items.txt maxstack 20) takes no more.
    SetStat(pTome, UNITSTAT_quantity, ItemsTxt("ibk")->dwMaxStack);
    UNIT * pMore = GroundItem("isc");
    REQUIRE(PickUp(tHero.pPlayer, pMore));
    CHECK_FALSE(IMode::InsertScrollIntoBook(Town().pGame, tHero.pPlayer, UnitGetId(pMore), UnitGetId(pTome), &bBad));
    REQUIRE(ToGrid(tHero.pPlayer, pMore, 4, 0));
}

TEST_CASE("d2game items: dropping the cursor item puts it on the ground by the player") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    REQUIRE(tHero.pPlayer != nullptr);
    UNIT * pItem = GroundItem("hax");
    REQUIRE(PickUp(tHero.pPlayer, pItem));
    IMode::DropItemFromPlayer(Town().pGame, tHero.pPlayer, UnitGetId(pItem));
    CHECK(CursorItem(tHero.pPlayer) == nullptr);
    // DropItemFromPlayer lands it through Drop::DropItem, which sets mode 3 (on the ground).
    CHECK(ModeOf(pItem) == eD2ItemAnimMode_ns::Ground);
    CHECK(D2Common::Units::UnitGetRoom(pItem) != nullptr);
    CHECK(abs(GridX(pItem) - GridX(tHero.pPlayer)) <= 4);
    CHECK(abs(GridY(pItem) - GridY(tHero.pPlayer)) <= 4);
    CHECK(CItems::GetContainingInventoryPage(pItem) == INVPAGE_None);
    FreeGround(pItem);
}

TEST_CASE("d2game items: a cursor item exchanges places with the grid item under it") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    REQUIRE(tHero.pPlayer != nullptr);
    UNIT * pInGrid = GiveItem(tHero.pPlayer, "cap", 2, 1);
    REQUIRE(pInGrid != nullptr);
    UNIT * pNew = GroundItem("skp");
    REQUIRE(PickUp(tHero.pPlayer, pNew));
    uint32_t nBad = 0;
    CItems::SetItemDataPage(pNew, INVPAGE_INVENTORY);
    REQUIRE(IMode::ExchangeInventoryItem(Town().pGame, tHero.pPlayer, UnitGetId(pNew), UnitGetId(pInGrid), 2, 1, &nBad));
    CHECK(CursorItem(tHero.pPlayer) == pInGrid);
    CHECK(ModeOf(pNew) == eD2ItemAnimMode_ns::Container);
    CHECK(GridX(pNew) == 2);
    CHECK(GridY(pNew) == 1);
    REQUIRE(ToGrid(tHero.pPlayer, pInGrid, 6, 0));
}
