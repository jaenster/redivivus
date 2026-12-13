// Redivivus' own code, not recovered from any Blizzard binary.
//
// ItemMode paths around picking up and moving items: PickToInventory (0x00563560) refusing, belting a
// potion and wearing gear on an empty slot; the scroll-into-tome finder (HandleItemDurability,
// 0x0055f740) and the uber/ultra code roll (HandleItemPickup, 0x0055fb80), which nothing calls;
// ProcessCorpsePickup copying socketed items (0x00563350); RemoveItemFromCurrentLocation and
// GetPlayerOrOwnerClient.
#include "Redivivus/Server/test/engine/items4/items4_fixture.h"

#include "Source/D2Common/DataTbls/DataTbls.h"

using namespace items4;

namespace {

namespace CItems = D2Common::ITEMS::Items;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace StatsEx = D2Common::Stats::StatsEx;
namespace IMode = D2Game::ITEMS::ItemMode;

int CountMode(D2UnitStrc * pUnit, const char * szCode, int nMode) {
    int n = 0;
    for (D2UnitStrc * p = Inv::GetFirstItem(pUnit->pInventory); p; p = Inv::GetNextItem(p)) {
        if (D2GamePlayer2Msg::ItemCode(p) == D2GamePlayer2Msg::ItemCode(szCode) && (int)UnitGetMode(p) == nMode) {
            n++;
        }
    }
    return n;
}

uint32_t Code(const char * sz) {
    return D2GamePlayer2Msg::ItemCode(sz);
}

}  // namespace

TEST_CASE("items4: PickToInventory refuses with a held item, an unknown GUID or an item not on the ground") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4PickNo");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    const std::vector<uint32_t> aKeep = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM);
    // No such item: *pbResult 1.
    uint32_t nResult = 7;
    CHECK_FALSE(IMode::PickToInventory(tPlayer.pGame, pUnit, 0x7ffffff3u, &nResult));
    CHECK(nResult == 1u);
    // An item in the pack is not in the ground mode: *pbResult 1.
    D2UnitStrc * pPacked = d2game_items::GiveItem(pUnit, "cap", 0, 0, true);
    REQUIRE(pPacked != nullptr);
    nResult = 7;
    CHECK_FALSE(IMode::PickToInventory(tPlayer.pGame, pUnit, UnitGetId(pPacked), &nResult));
    CHECK(nResult == 1u);
    // A cursor item blocks every pick: 0 with *pbResult 0.
    D2UnitStrc * pGround = d2game_items::GroundItem("cap");
    REQUIRE(pGround != nullptr);
    D2UnitStrc * pHeld = d2game_items::GroundItem("hp1");
    REQUIRE(pHeld != nullptr);
    REQUIRE(d2game_items::PickUp(pUnit, pHeld));
    nResult = 7;
    CHECK_FALSE(IMode::PickToInventory(tPlayer.pGame, pUnit, UnitGetId(pGround), &nResult));
    CHECK(nResult == 0u);
    CHECK(UnitGetMode(pGround) == eD2ItemAnimMode_ns::Ground);
    Inv::SetCursorItem(pUnit->pInventory, nullptr);
    d2game_items::FreeItem(pHeld);
    D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aKeep);
}

TEST_CASE("items4: PickToInventory belts a potion into a free belt box") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4PickBelt");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    const std::vector<uint32_t> aKeep = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM);
    // The starter's four hp1 fill the default belt (belts.txt default: 4 boxes); take one out.
    REQUIRE(CountMode(pUnit, "hp1", eD2ItemAnimMode_ns::Belt) == 4);
    D2UnitStrc * pOut = nullptr;
    for (D2UnitStrc * p = Inv::GetFirstItem(pUnit->pInventory); p; p = Inv::GetNextItem(p)) {
        if (UnitGetMode(p) == eD2ItemAnimMode_ns::Belt) {
            pOut = p;
        }
    }
    REQUIRE(pOut != nullptr);
    Inv::RemoveItem(pUnit->pInventory, pOut);
    d2game_items::FreeItem(pOut);
    REQUIRE(CountMode(pUnit, "hp1", eD2ItemAnimMode_ns::Belt) == 3);
    // A ground mp1: no body location, beltable, and the belt has a free box -> PlacePotionInBelt,
    // then mode 2 (belt), page none, out of the room.
    D2UnitStrc * pPotion = d2game_items::GroundItem("mp1");
    REQUIRE(pPotion != nullptr);
    uint32_t nResult = 7;
    CHECK(IMode::PickToInventory(tPlayer.pGame, pUnit, UnitGetId(pPotion), &nResult));
    CHECK(nResult == 0u);
    CHECK(UnitGetMode(pPotion) == eD2ItemAnimMode_ns::Belt);
    CHECK(CItems::GetContainingInventoryPage(pPotion) == INVPAGE_None);
    CHECK(D2Common::Units::UnitGetRoom(pPotion) == nullptr);
    CHECK(CountMode(pUnit, "mp1", eD2ItemAnimMode_ns::Belt) == 1);
    D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aKeep);
}

TEST_CASE("items4: PickToInventory wears gear on an empty body location and packs it when the slot is taken") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4PickWear");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    const std::vector<uint32_t> aKeep = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM);
    REQUIRE(Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_HEAD) == nullptr);
    // armor.txt cap: no requirements; a normal item is identified. FindBestBodyLocForItem(.., 0) gives
    // the head (BodyLoc1 == BodyLoc2 == head, empty), GetEquipActionForBodySlot answers 1, then
    // EquipItemAtBestBodyLoc wears it.
    D2UnitStrc * pCap = d2game_items::GroundItem("cap");
    REQUIRE(pCap != nullptr);
    uint32_t nResult = 7;
    CHECK(IMode::PickToInventory(tPlayer.pGame, pUnit, UnitGetId(pCap), &nResult));
    CHECK(Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_HEAD) == pCap);
    CHECK(UnitGetMode(pCap) == eD2ItemAnimMode_ns::Equipment);
    CHECK(D2Common::Units::UnitGetRoom(pCap) == nullptr);
    // A second cap: the head is taken, so it goes to the pack (sPlaceItemInInventoryPage).
    D2UnitStrc * pCap2 = d2game_items::GroundItem("cap");
    REQUIRE(pCap2 != nullptr);
    CHECK(IMode::PickToInventory(tPlayer.pGame, pUnit, UnitGetId(pCap2), &nResult));
    CHECK(UnitGetMode(pCap2) == eD2ItemAnimMode_ns::Container);
    CHECK(CItems::GetContainingInventoryPage(pCap2) == INVPAGE_INVENTORY);
    CHECK(Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_HEAD) == pCap);
    // A helm the player is too weak for (armor.txt hlm: strength 26) is not worn: FindBestBodyLocForItem
    // fails CheckEquipRequirements.
    REQUIRE(d2game_items::ItemsTxt("hlm")->nReqStr == 26);
    const int32_t nStr = StatsEx::GetUnitStat(pUnit, UNITSTAT_strength, 0);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_strength, 10, 0);
    D2UnitStrc * pHelm = d2game_items::GroundItem("hlm");
    REQUIRE(pHelm != nullptr);
    CHECK(IMode::PickToInventory(tPlayer.pGame, pUnit, UnitGetId(pHelm), &nResult));
    CHECK(UnitGetMode(pHelm) == eD2ItemAnimMode_ns::Container);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_strength, nStr, 0);
    D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aKeep);
}

TEST_CASE("items4: the scroll-to-tome finder returns the matching pack tome below its maximum stack") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4ScrTome");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pTome = d2game_items::GiveItem(pUnit, "ibk", 0, 0, true);
    REQUIRE(pTome != nullptr);
    D2UnitStrc * pScroll = d2game_items::NewItem("isc");
    D2UnitStrc * pOther = d2game_items::NewItem("tsc");
    D2UnitStrc * pCap = d2game_items::NewItem("cap");
    REQUIRE(pScroll != nullptr);
    REQUIRE(pOther != nullptr);
    REQUIRE(pCap != nullptr);
    // misc.txt ibk: maxstack 20.
    REQUIRE(CItems::GetMaxStack(pTome) == 20);
    StatsEx::SetUnitStat(pTome, UNITSTAT_quantity, 5, 0);
    // Not a scroll: null.
    CHECK(IMode::HandleItemDurability(0, pUnit, pCap, 1) == nullptr);
    // An identify scroll: the identify tome; a dry run leaves the count, a real one adds the scroll's 1.
    CHECK(IMode::HandleItemDurability(0, pUnit, pScroll, 1) == pTome);
    CHECK(StatsEx::GetUnitStat(pTome, UNITSTAT_quantity, 0) == 5);
    CHECK(IMode::HandleItemDurability(0, pUnit, pScroll, 0) == pTome);
    CHECK(StatsEx::GetUnitStat(pTome, UNITSTAT_quantity, 0) == 6);
    // A town portal scroll does not match an identify tome (the barbarian starts with none of tbk).
    if (FindCarried(pUnit, "tbk") == nullptr) {
        CHECK(IMode::HandleItemDurability(0, pUnit, pOther, 1) == nullptr);
    }
    // A full tome takes no more.
    StatsEx::SetUnitStat(pTome, UNITSTAT_quantity, 20, 0);
    CHECK(IMode::HandleItemDurability(0, pUnit, pScroll, 1) == nullptr);
    d2game_items::FreeItem(pScroll);
    d2game_items::FreeItem(pOther);
    d2game_items::FreeItem(pCap);
}

TEST_CASE("items4: HandleItemPickup rolls a code from both pools and promotes it by DifficultyLevels.txt odds") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4CodeRoll");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    ::SGAMEDATA * pGame = tPlayer.pGame;
    const D2ItemsTxt * pHax = d2game_items::ItemsTxt("hax");
    REQUIRE(pHax != nullptr);
    // weapons.txt hax: ubercode 9ha, ultracode 7ha; misc.txt hp1 has none.
    REQUIRE(pHax->dwUberCode == Code("9ha"));
    REQUIRE(pHax->dwUltraCode == Code("7ha"));
    IMode::D2ItemCodeTableStrc tTable;
    memset(&tTable, 0, sizeof(tTable));
    tTable.aPools[0].nCount = 1;
    tTable.aPools[0].adwCodes[0] = Code("hp1");
    tTable.aPools[1].nCount = 1;
    tTable.aPools[1].adwCodes[0] = Code("hax");
    const D2DifficultyLevelsTxt * pDiff = D2Common::DATATBLS::DataTbls::GetDifficultyLevels(pGame->nDifficulty);
    REQUIRE(pDiff != nullptr);
    int nHp1 = 0;
    int nHax = 0;
    for (int i = 0; i < 64; i++) {
        for (int bGood = 0; bGood < 2; bGood++) {
            // The decompile's rolls, replayed on a copy of the unit seed.
            D2SeedStrc tSeed = pUnit->sSeed;
            const int nIndex = (int)D2_SeedRollLimited(&tSeed, 2);
            uint32_t nExpected = nIndex == 0 ? Code("hp1") : Code("hax");
            if (nIndex == 1) {
                if ((int)D2Common::Seed::UnitGetModuloFromSeed(&tSeed, 100) <
                    (bGood ? pDiff->UberCodeOddsGood : pDiff->UberCodeOddsNormal)) {
                    nExpected = Code("9ha");
                    if ((int)D2Common::Seed::UnitGetModuloFromSeed(&tSeed, 100) <
                        (bGood ? pDiff->UltraCodeOddsGood : pDiff->UltraCodeOddsNormal)) {
                        nExpected = Code("7ha");
                    }
                }
            }
            const uint32_t nCode = IMode::HandleItemPickup(pGame, &tTable, pUnit, bGood);
            CHECK(nCode == nExpected);
            nHp1 += nCode == Code("hp1") ? 1 : 0;
            nHax += nCode != Code("hp1") ? 1 : 0;
        }
    }
    // Both pools are drawn from.
    CHECK(nHp1 > 0);
    CHECK(nHax > 0);
}

TEST_CASE("items4: ProcessCorpsePickup copies a socketed item's fillings into the other item") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4CorpseSock");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2UnitStrc * pFrom = d2game_items::GiveItem(pUnit, "lsd", 0, 0, true);
    D2UnitStrc * pTo = d2game_items::GiveItem(pUnit, "lsd", 0, 0, true);
    REQUIRE(pFrom != nullptr);
    REQUIRE(pTo != nullptr);
    CItems::SetSocketCount(pFrom, 2);
    CItems::SetSocketCount(pTo, 2);
    for (int i = 0; i < 2; i++) {
        D2UnitStrc * pGem = d2game_items::GroundItem(i == 0 ? "gcv" : "gcr");
        REQUIRE(pGem != nullptr);
        REQUIRE(d2game_items::PickUp(pUnit, pGem));
        int32_t nOut = 0;
        REQUIRE(IMode::PutItemInItem(pGame, pUnit, UnitGetId(pGem), UnitGetId(pFrom), &nOut, 0, 1, 1, 1));
    }
    REQUIRE(Inv::ItemItemsInItem(pFrom->pInventory) == 2);
    // An item without items.txt HasInv (a potion) has nothing to copy: 1.
    D2UnitStrc * pPotion = d2game_items::NewItem("hp1");
    REQUIRE(pPotion != nullptr);
    CHECK(IMode::ProcessCorpsePickup(pGame, pUnit, pPotion, pTo, 0));
    d2game_items::FreeItem(pPotion);
    // HasInv but no inventory yet (nothing ever socketed): 0.
    D2UnitStrc * pEmpty = d2game_items::NewItem("lsd");
    REQUIRE(pEmpty != nullptr);
    REQUIRE(pEmpty->pInventory == nullptr);
    CHECK_FALSE(IMode::ProcessCorpsePickup(pGame, pUnit, pEmpty, pTo, 0));
    d2game_items::FreeItem(pEmpty);
    // Each filling duplicated (DuplicateFromSerializedData), put on the cursor mode and socketed.
    CHECK(IMode::ProcessCorpsePickup(pGame, pUnit, pFrom, pTo, 0));
    REQUIRE(pTo->pInventory != nullptr);
    CHECK(Inv::ItemItemsInItem(pTo->pInventory) == 2);
    int nCv = 0;
    int nCr = 0;
    for (D2UnitStrc * p = Inv::GetFirstItem(pTo->pInventory); p; p = Inv::GetNextItem(p)) {
        CHECK(UnitGetMode(p) == eD2ItemAnimMode_ns::InItem);
        nCv += D2GamePlayer2Msg::ItemCode(p) == Code("gcv") ? 1 : 0;
        nCr += D2GamePlayer2Msg::ItemCode(p) == Code("gcr") ? 1 : 0;
    }
    CHECK(nCv == 1);
    CHECK(nCr == 1);
    CHECK(Inv::ItemItemsInItem(pFrom->pInventory) == 2);
    // Full now: a second copy fails at the first filling.
    CHECK_FALSE(IMode::ProcessCorpsePickup(pGame, pUnit, pFrom, pTo, 0));
}

TEST_CASE("items4: RemoveItemFromCurrentLocation takes an item out of the pack, off the body or off the cursor") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4RemoveLoc");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    ::SGAMEDATA * pGame = tPlayer.pGame;
    // Pack: DeleteItemFromInventory, which ends in DeleteItemAndFreeUnit.
    D2UnitStrc * pPacked = d2game_items::GiveItem(pUnit, "cap", 0, 0, true);
    REQUIRE(pPacked != nullptr);
    const uint32_t nPacked = UnitGetId(pPacked);
    IMode::RemoveItemFromCurrentLocation(pGame, pUnit, pPacked);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nPacked) == nullptr);
    // Body: TakeItemFromBodyLoc with bRemoveItem; the slot is empty after.
    D2UnitStrc * pWorn = d2game_items::WearItem(pUnit, "cap", BODYLOC_HEAD);
    REQUIRE(pWorn != nullptr);
    const uint32_t nWorn = UnitGetId(pWorn);
    IMode::RemoveItemFromCurrentLocation(pGame, pUnit, pWorn);
    CHECK(Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_HEAD) == nullptr);
    D2UnitStrc * pStill = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nWorn);
    if (pStill && HandItem(pUnit) == pStill) {
        Inv::SetCursorItem(pUnit->pInventory, nullptr);
        d2game_items::FreeItem(pStill);
    }
    // Cursor: RemoveItemIfOnCursor destroys it.
    D2UnitStrc * pHeld = d2game_items::GroundItem("cap");
    REQUIRE(pHeld != nullptr);
    REQUIRE(d2game_items::PickUp(pUnit, pHeld));
    const uint32_t nHeld = UnitGetId(pHeld);
    IMode::RemoveItemFromCurrentLocation(pGame, pUnit, pHeld);
    CHECK(HandItem(pUnit) == nullptr);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nHeld) == nullptr);
    // A non-item or a missing player does nothing.
    IMode::RemoveItemFromCurrentLocation(pGame, nullptr, pUnit);
    IMode::RemoveItemFromCurrentLocation(pGame, pUnit, pUnit);
    CHECK(Inv::GetFirstItem(pUnit->pInventory) != nullptr);
}

TEST_CASE("items4: GetPlayerOrOwnerClient gives a player's own client and none for an ownerless item") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4OwnerCli");
    REQUIRE(tPlayer.Ok());
    // A player answers UnitGetClient; another unit its owner's client, or null.
    CHECK(IMode::GetPlayerOrOwnerClient(tPlayer.pUnit) == tPlayer.pClient);
    D2UnitStrc * pItem = d2game_items::NewItem("cap");
    REQUIRE(pItem != nullptr);
    CHECK(IMode::GetPlayerOrOwnerClient(pItem) == nullptr);
    d2game_items::FreeItem(pItem);
}
