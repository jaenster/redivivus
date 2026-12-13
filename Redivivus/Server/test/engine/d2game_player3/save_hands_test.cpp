// Redivivus' own code, not recovered from any Blizzard binary.
//
// The order SaveSerializeInventoryItems (005317b0) writes the hands and the cursor in, and the way the
// loader puts them back (PlrSaveRestoreItemToUnit 00531210): every other item first, then the equipped
// weapon's hand and the other hand, then the cursor item. A bow is held in the left hand, so its
// record comes before the right hand's quiver.
#include "Redivivus/Server/test/engine/d2game_player2/save_util.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include <algorithm>

using namespace D2GamePlayersTest;
using namespace D2GamePlayer2Save;

namespace player3_save {

namespace It = d2game_items;

// The offset of the item's own save record (made by the same serializer) inside the image, or -1.
int64_t RecordAt(const std::vector<uint8_t> & aImage, ::SGAMEDATA * pGame, D2UnitStrc * pOwner, D2UnitStrc * pItem) {
    const std::vector<uint8_t> aRecord = ItemRecord(pGame, pOwner, pItem);
    if (aRecord.empty()) {
        return -1;
    }
    std::vector<uint8_t>::const_iterator it = std::search(aImage.begin(), aImage.end(), aRecord.begin(), aRecord.end());
    return it == aImage.end() ? -1 : (int64_t)(it - aImage.begin());
}

D2UnitStrc * FirstOf(D2UnitStrc * pPlayer, const char * szCode) {
    for (D2UnitStrc * p = It::Inv::GetFirstItem(pPlayer->pInventory); p; p = It::Inv::GetNextItem(p)) {
        if (p->nClassId == It::ClassIdOf(szCode)) {
            return p;
        }
    }
    return nullptr;
}

// The image of a new character saved and loaded once, so its starting items lose the new flag.
std::vector<uint8_t> BaseImage(uint8_t nClass, const char * szName) {
    std::vector<uint8_t> a;
    {
        TestPlayer tPlayer(nClass, szName);
        if (!tPlayer.Ok()) {
            return a;
        }
        a = tPlayer.Save();
    }
    TestPlayer tLoaded(a.data(), (uint32_t)a.size(), nClass, szName);
    return tLoaded.Ok() ? tLoaded.Save() : std::vector<uint8_t>();
}

// Takes the starting weapon and shield off the body, so the hands hold only what the case puts there.
void EmptyHands(TestPlayer & tPlayer) {
    for (int nLoc : {BODYLOC_R_ARM, BODYLOC_L_ARM}) {
        D2UnitStrc * pItem = It::Inv::GetItemByGridOffset(tPlayer.pUnit->pInventory, nLoc);
        if (pItem) {
            It::Inv::RemoveItem(tPlayer.pUnit->pInventory, pItem);
            It::SUnit::FreeServerUnit(tPlayer.pGame, pItem);
        }
    }
}

}  // namespace player3_save

using namespace player3_save;

TEST_CASE("player3: a save writes the bow hand before the quiver hand, the cursor last, and loads them back") {
    ENGINE_TEST_REQUIRE_DATA();
    std::vector<uint8_t> aBase = BaseImage(0, "P3SaveBow");
    REQUIRE(!aBase.empty());
    std::vector<uint8_t> aSave;
    {
        TestPlayer tPlayer(aBase.data(), (uint32_t)aBase.size(), 0, "P3SaveBow");
        REQUIRE(tPlayer.Ok());
        EmptyHands(tPlayer);
        It::SetStat(tPlayer.pUnit, UNITSTAT_level, 30);
        D2UnitStrc * pBow = It::WearItem(tPlayer.pUnit, "sbw", BODYLOC_L_ARM);
        REQUIRE(pBow != nullptr);
        D2UnitStrc * pQuiver = It::WearItem(tPlayer.pUnit, "aqv", BODYLOC_R_ARM);
        REQUIRE(pQuiver != nullptr);
        REQUIRE(It::Inv::GetEquipedWeapon(tPlayer.pUnit->pInventory) == pBow);
        D2UnitStrc * pRing = It::GroundItem("rin", QUALITY_MAGIC);
        REQUIRE(pRing != nullptr);
        REQUIRE(It::PickUp(tPlayer.pUnit, pRing));
        REQUIRE(It::Inv::INVENTORYGetHandItem(tPlayer.pUnit->pInventory) == pRing);
        D2UnitStrc * pGrid = FirstOf(tPlayer.pUnit, "tsc");
        aSave = tPlayer.Save();
        REQUIRE(!aSave.empty());
        const int64_t nBow = RecordAt(aSave, tPlayer.pGame, tPlayer.pUnit, pBow);
        const int64_t nQuiver = RecordAt(aSave, tPlayer.pGame, tPlayer.pUnit, pQuiver);
        const int64_t nRing = RecordAt(aSave, tPlayer.pGame, tPlayer.pUnit, pRing);
        REQUIRE(nBow > 0);
        REQUIRE(nQuiver > 0);
        REQUIRE(nRing > 0);
        CHECK(nBow < nQuiver);
        CHECK(nQuiver < nRing);
        if (pGrid) {
            const int64_t nGrid = RecordAt(aSave, tPlayer.pGame, tPlayer.pUnit, pGrid);
            CHECK(nGrid > 0);
            CHECK(nGrid < nBow);
        }
        // The item count (after "JM") counts the cursor item too.
        const size_t nList = ItemListAt(aSave);
        REQUIRE(nList > 0);
        int nCarried = 0;
        for (D2UnitStrc * p = It::Inv::GetFirstItem(tPlayer.pUnit->pInventory); p; p = It::Inv::GetNextItem(p)) {
            nCarried++;
        }
        CHECK((int)ReadU16(&aSave[nList + 2]) == nCarried + 1);
        // The cursor ring goes away with the player (CleanUpClient frees the inventory, not the hand).
        It::Inv::SetCursorItem(tPlayer.pUnit->pInventory, nullptr);
        It::SUnit::FreeServerUnit(tPlayer.pGame, pRing);
    }
    TestPlayer tLoaded(aSave.data(), (uint32_t)aSave.size(), 0, "P3SaveBow");
    INFO("join result " << tLoaded.nJoinResult);
    REQUIRE(tLoaded.Ok());
    D2UnitStrc * pBow = It::Inv::GetItemByGridOffset(tLoaded.pUnit->pInventory, BODYLOC_L_ARM);
    D2UnitStrc * pQuiver = It::Inv::GetItemByGridOffset(tLoaded.pUnit->pInventory, BODYLOC_R_ARM);
    REQUIRE(pBow != nullptr);
    REQUIRE(pQuiver != nullptr);
    CHECK(pBow->nClassId == It::ClassIdOf("sbw"));
    CHECK(pQuiver->nClassId == It::ClassIdOf("aqv"));
    D2UnitStrc * pCursor = It::Inv::INVENTORYGetHandItem(tLoaded.pUnit->pInventory);
    REQUIRE(pCursor != nullptr);
    CHECK(pCursor->nClassId == It::ClassIdOf("rin"));
    CHECK(It::CItems::GetItemQuality(pCursor) == QUALITY_MAGIC);
    It::Inv::SetCursorItem(tLoaded.pUnit->pInventory, nullptr);
    It::SUnit::FreeServerUnit(tLoaded.pGame, pCursor);
}
