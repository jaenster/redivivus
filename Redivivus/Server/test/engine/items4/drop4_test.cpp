// Redivivus' own code, not recovered from any Blizzard binary.
//
// Drop.cpp helpers no drop path of the earlier cases reached: the drop-list appender, the unique
// finder by uniqueitems.txt row, the act-wide despawn of expired ground items, taking a runeword
// back off, duplicating a socketed item with its fillings, and the tampered quality roll.
#include "Redivivus/Server/test/engine/items4/items4_fixture.h"

namespace D2Game::ITEMS::Items::Drop {
// Defined in Drop.cpp with external linkage, not declared in Drop.h.
D2UnitStrc * __fastcall FindUniqueItemByFileIndex(D2UnitStrc * pUnit, int nFileIndex);
}  // namespace D2Game::ITEMS::Items::Drop

using namespace items4;

namespace {

namespace CItems = D2Common::ITEMS::Items;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace Drop = D2Game::ITEMS::Items::Drop;
namespace IMode = D2Game::ITEMS::ItemMode;

bool Socket(::SGAMEDATA * pGame, D2UnitStrc * pUnit, const char * szCode, D2UnitStrc * pInto) {
    D2UnitStrc * pGem = d2game_items::GroundItem(szCode);
    if (!pGem || !d2game_items::PickUp(pUnit, pGem)) {
        return false;
    }
    int32_t nOut = 0;
    return IMode::PutItemInItem(pGame, pUnit, UnitGetId(pGem), UnitGetId(pInto), &nOut, 0, 1, 1, 1) != 0;
}

}  // namespace

TEST_CASE("items4: AddToDropList appends weight and row pairs up to 0x3ff entries") {
    // Pure: no tables. 0x00555cd0: [edx + n*8 + 4] = row, [edx + n*8] = weight, only below 0x3ff.
    static uint32_t aList[0x400 * 2];
    memset(aList, 0, sizeof(aList));
    int nCount = 0;
    Drop::AddToDropList(&nCount, aList, 17, 300);
    Drop::AddToDropList(&nCount, aList, 18, 500);
    CHECK(nCount == 2);
    CHECK(aList[0] == 300u);
    CHECK(aList[1] == 17u);
    CHECK(aList[2] == 500u);
    CHECK(aList[3] == 18u);
    // At 0x3ff entries the list is full and nothing is written.
    nCount = 0x3ff;
    Drop::AddToDropList(&nCount, aList, 99, 99);
    CHECK(nCount == 0x3ff);
    CHECK(aList[0x3ff * 2] == 0u);
    CHECK(aList[0x3ff * 2 + 1] == 0u);
    nCount = 0x3fe;
    Drop::AddToDropList(&nCount, aList, 5, 6);
    CHECK(nCount == 0x3ff);
    CHECK(aList[0x3fe * 2] == 6u);
    CHECK(aList[0x3fe * 2 + 1] == 5u);
}

TEST_CASE("items4: FindUniqueItemByFileIndex finds a unique by its row on the cursor or in the pack") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4FindUniq");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pUnique = d2game_items::GiveItem(pUnit, "hax", 0, 0, true, QUALITY_UNIQUE);
    REQUIRE(pUnique != nullptr);
    // Uniques drop once per game, so an earlier case may have taken The Gnasher and this one fell back
    // to rare; force it (uniqueitems.txt row 0, The Gnasher, is a hax).
    const int nRow = 0;
    CItems::SetItemQuality(pUnique, QUALITY_UNIQUE);
    CItems::SetItemDataFileIndex(pUnique, nRow);
    CHECK(Drop::FindUniqueItemByFileIndex(pUnit, nRow) == pUnique);
    CHECK(Drop::FindUniqueItemByFileIndex(pUnit, nRow + 1000) == nullptr);
    CHECK(Drop::FindUniqueItemByFileIndex(nullptr, nRow) == nullptr);
    // A magic item never matches, whatever its file index.
    D2UnitStrc * pMagic = d2game_items::NewItem("hax", QUALITY_MAGIC);
    REQUIRE(pMagic != nullptr);
    CItems::SetItemDataFileIndex(pMagic, nRow + 1);
    REQUIRE(d2game_items::PickUp(pUnit, d2game_items::OnGround(pMagic)));
    CHECK(Drop::FindUniqueItemByFileIndex(pUnit, nRow + 1) == nullptr);
    Inv::SetCursorItem(pUnit->pInventory, nullptr);
    d2game_items::FreeItem(pMagic);
    // The cursor item is checked first.
    D2UnitStrc * pHeld = d2game_items::GroundItem("hax", QUALITY_UNIQUE);
    REQUIRE(pHeld != nullptr);
    // (A second unique of the base may have fallen back to rare: uniques drop once per game.)
    CItems::SetItemQuality(pHeld, QUALITY_UNIQUE);
    CItems::SetItemDataFileIndex(pHeld, nRow);
    REQUIRE(d2game_items::PickUp(pUnit, pHeld));
    CHECK(Drop::FindUniqueItemByFileIndex(pUnit, nRow) == pHeld);
    Inv::SetCursorItem(pUnit->pInventory, nullptr);
    d2game_items::FreeItem(pHeld);
}

TEST_CASE("items4: FreeUnusedItems frees the act's ground items whose despawn frame has come") {
    ITEMS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = d2game_items::Town().pGame;
    D2UnitStrc * pOld = d2game_items::GroundItem("cap");
    D2UnitStrc * pNew = d2game_items::GroundItem("cap");
    REQUIRE(pOld != nullptr);
    REQUIRE(pNew != nullptr);
    const uint32_t nOld = UnitGetId(pOld);
    const uint32_t nNew = UnitGetId(pNew);
    // nActionStamp is the despawn frame DropItem set (CalcDespawnTimer); 0 never expires, so the
    // frame is moved past 0 for the case when no frame has run yet.
    const uint32_t nSavedFrame = pGame->dwGameFrame;
    if (pGame->dwGameFrame < 16) {
        pGame->dwGameFrame = 16;
    }
    pOld->pUnitData.pUnitDataItem->nActionStamp = (int)pGame->dwGameFrame;
    pNew->pUnitData.pUnitDataItem->nActionStamp = (int)pGame->dwGameFrame + 100000;
    // Another act that is not loaded is skipped.
    Drop::FreeUnusedItems(pGame, 4);
    if (!pGame->pAct[4]) {
        CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nOld) == pOld);
    }
    Drop::FreeUnusedItems(pGame, 0);
    pGame->dwGameFrame = nSavedFrame;
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nOld) == nullptr);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nNew) == pNew);
    d2game_items::FreeGround(pNew);
}

TEST_CASE("items4: RemoveRuneword takes the runeword flag, name and stats off and leaves other items alone") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4NoRw");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    ::SGAMEDATA * pGame = tPlayer.pGame;
    // runes.txt Stealth: Tal (r07) + Eth (r05) in two-socket body armor.
    D2UnitStrc * pArmor = d2game_items::GiveItem(pUnit, "qui", 0, 0, true);
    REQUIRE(pArmor != nullptr);
    CItems::SetSocketCount(pArmor, 2);
    REQUIRE(Socket(pGame, pUnit, "r07", pArmor));
    REQUIRE(Socket(pGame, pUnit, "r05", pArmor));
    REQUIRE(CItems::CheckItemFlag(pArmor, ITEMFLAG_RUNEWORD, __LINE__, (char *)__FILE__));
    REQUIRE(D2Common::Stats::StatsEx::GetStatsByState(pArmor, STATE_runeword) != nullptr);
    // 0x00558c50 RemoveRuneword: flag off, SetMagixPrefix(0, 0), the STATE_runeword list removed and freed.
    Drop::RemoveRuneword(pGame, pArmor);
    CHECK_FALSE(CItems::CheckItemFlag(pArmor, ITEMFLAG_RUNEWORD, __LINE__, (char *)__FILE__));
    CHECK(CItems::GetMagicPrefix(pArmor, 0) == 0);
    CHECK(D2Common::Stats::StatsEx::GetStatsByState(pArmor, STATE_runeword) == nullptr);
    // A second call and a non-item return at once.
    Drop::RemoveRuneword(pGame, pArmor);
    Drop::RemoveRuneword(pGame, pUnit);
    Drop::RemoveRuneword(pGame, nullptr);
    CHECK_FALSE(CItems::CheckItemFlag(pArmor, ITEMFLAG_RUNEWORD, __LINE__, (char *)__FILE__));
}

TEST_CASE("items4: DuplicateFromSerializedData clones a socketed item with its fillings when asked") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4DupSock");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2UnitStrc * pSword = d2game_items::GiveItem(pUnit, "lsd", 0, 0, true);
    REQUIRE(pSword != nullptr);
    CItems::SetSocketCount(pSword, 2);
    REQUIRE(Socket(pGame, pUnit, "gcv", pSword));
    REQUIRE(Socket(pGame, pUnit, "gcr", pSword));
    // The save image carries usedSockets = 2 and the fillings after the item; each is created,
    // put on the cursor mode and socketed into the clone.
    D2UnitStrc * pClone = Drop::DuplicateFromSerializedData(pGame, pSword, nullptr, 1);
    REQUIRE(pClone != nullptr);
    CHECK(pClone != pSword);
    CHECK(pClone->nClassId == pSword->nClassId);
    REQUIRE(pClone->pInventory != nullptr);
    CHECK(Inv::ItemItemsInItem(pClone->pInventory) == 2);
    int nCv = 0;
    int nCr = 0;
    for (D2UnitStrc * p = Inv::GetFirstItem(pClone->pInventory); p; p = Inv::GetNextItem(p)) {
        nCv += D2GamePlayer2Msg::ItemCode(p) == D2GamePlayer2Msg::ItemCode("gcv") ? 1 : 0;
        nCr += D2GamePlayer2Msg::ItemCode(p) == D2GamePlayer2Msg::ItemCode("gcr") ? 1 : 0;
        CHECK(UnitGetMode(p) == eD2ItemAnimMode_ns::InItem);
    }
    CHECK(nCv == 1);
    CHECK(nCr == 1);
    // Without bCloneSockets the clone has no fillings.
    D2UnitStrc * pBare = Drop::DuplicateFromSerializedData(pGame, pSword, nullptr, 0);
    REQUIRE(pBare != nullptr);
    CHECK((pBare->pInventory == nullptr || Inv::ItemItemsInItem(pBare->pInventory) == 0));
    d2game_items::FreeItem(pBare);
    // The clone's fillings free with their owner inventory.
    std::vector<D2UnitStrc *> aFill;
    for (D2UnitStrc * p = Inv::GetFirstItem(pClone->pInventory); p; p = Inv::GetNextItem(p)) {
        aFill.push_back(p);
    }
    for (D2UnitStrc * p : aFill) {
        Inv::RemoveItem(pClone->pInventory, p);
        d2game_items::FreeItem(p);
    }
    d2game_items::FreeItem(pClone);
}

TEST_CASE("items4: a tampered item takes a magic prefix and suffix into its rare slots") {
    ITEMS_TEST_REQUIRE_TOWN();
    // ApplyQualityAndAffixes, QUALITY_TAMPERED: SelectMagicAffixVersioned(item, 1) and (item, 0) into
    // the rare prefix and suffix; when either is 0 the item falls back to normal.
    int nTampered = 0;
    for (int i = 0; i < 8; i++) {
        D2UnitStrc * pItem = Drop::CreateFromTemplate(nullptr, d2game_items::ClassIdOf("lsd"), d2game_items::Town().pGame, 0,
                                                      QUALITY_TAMPERED, FALSE, FALSE, 30, 1, 0x1234 + i, 0x5678 + i);
        REQUIRE(pItem != nullptr);
        if (CItems::GetItemQuality(pItem) == QUALITY_TAMPERED) {
            nTampered++;
            CHECK(CItems::GetRarePrefix(pItem) != 0);
            CHECK(CItems::GetRareSuffix(pItem) != 0);
        } else {
            CHECK(CItems::GetItemQuality(pItem) == QUALITY_NORMAL);
        }
        d2game_items::FreeItem(pItem);
    }
    // A long sword at level 30 has prefixes and suffixes to draw from.
    CHECK(nTampered > 0);
}
