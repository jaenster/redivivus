// Redivivus' own code, not recovered from any Blizzard binary.
//
// Body locations (D2Game ItemMode FindBestBodyLocForItem, EquipItemAtBestBodyLoc,
// TakeItemFromBodyLoc): every items.txt row made by CreateFromTemplate, the slot the auto-equip picks
// for a bare player checked against its itemtypes.txt BodyLoc1 and BodyLoc2, worn there, and taken
// back off to the cursor.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Common/D2Common.globals.h"

using namespace d2game_items;

namespace d2game_objects_bodyloc {

D2ItemTypesTxt * TypeRow(int nType) {
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    return nType >= 0 && nType < pTables->nTxtItemTypesSize ? pTables->pTxtItemTypes + nType : nullptr;
}

D2UnitStrc * Make(int32_t nClassId) {
    return Drop::CreateFromTemplate(nullptr, nClassId, Town().pGame, 0, QUALITY_NORMAL, FALSE, FALSE, 30, 1, 0x1234, 0x5678);
}

}  // namespace d2game_objects_bodyloc

using namespace d2game_objects_bodyloc;

TEST_CASE("d2game objects: auto-equip puts every items.txt row on its itemtypes.txt BodyLoc1 and takes it off again") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "bodyloc");
    REQUIRE(tHero.pPlayer != nullptr);
    D2InventoryStrc * pInv = InvOf(tHero.pPlayer);
    int nWorn = 0;
    int nRefused = 0;
    for (int32_t nClass = 0; D2Common::DATATBLS::ItemTbls::ItemsGetLine((uint32_t)nClass); nClass++) {
        const D2ItemsTxt * pRow = D2Common::DATATBLS::ItemTbls::ItemsGetLine((uint32_t)nClass);
        D2ItemTypesTxt * pType = TypeRow(pRow->wType);
        if (!pType) {
            continue;
        }
        CAPTURE(nClass);
        D2UnitStrc * pItem = Make(nClass);
        if (!pItem) {
            continue;
        }
        CItems::EditItemDataItemFlag(pItem, ITEMFLAG_IDENTIFIED, 1);
        uint32_t nLoc = 0;
        const BOOL bFound = IMode::FindBestBodyLocForItem(tHero.pPlayer, pItem, &nLoc, 1);
        // FindBestBodyLocForItem with bAutoEquip: no slot for a type whose BodyLoc1 is none, for a
        // missile potion, or for a quiver with no bow or crossbow in either hand; on a bare body any
        // other type gets BodyLoc1.
        const bool bQuiver = pType->bodyloc1 != 0 && CItems::IsQuiver((eD2ItemTypes)pRow->wType);
        if (pType->bodyloc1 == 0 || pRow->wType == ITEMTYPE_MissilePotion || bQuiver) {
            CHECK_FALSE(bFound);
            nRefused++;
            FreeItem(pItem);
            continue;
        }
        REQUIRE(bFound);
        CHECK(nLoc == pType->bodyloc1);
        REQUIRE(IMode::EquipItemAtBestBodyLoc(Town().pGame, tHero.pPlayer, pItem, 1));
        CHECK(Inv::GetItemByGridOffset(pInv, (eD2BodyLoc)nLoc) == pItem);
        CHECK(ModeOf(pItem) == eD2ItemAnimMode_ns::Equipment);
        CHECK((pItem->eUnitFlags & UNITFLAG_TARGETABLE) == 0);
        nWorn++;
        uint32_t bBad = 0;
        REQUIRE(IMode::TakeItemFromBodyLoc(Town().pGame, tHero.pPlayer, (eD2BodyLoc)nLoc, 0, &bBad));
        CHECK(Inv::INVENTORYGetHandItem(pInv) == pItem);
        CHECK(Inv::GetItemByGridOffset(pInv, (eD2BodyLoc)nLoc) == nullptr);
        Inv::SetCursorItem(pInv, nullptr);
        FreeItem(pItem);
    }
    CHECK(nWorn > 300);
    CHECK(nRefused > 50);
}

TEST_CASE("d2game objects: a second ring goes to the other hand and a third finds no slot") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "rings");
    REQUIRE(tHero.pPlayer != nullptr);
    D2ItemTypesTxt * pType = TypeRow(ItemsTxt("rin")->wType);
    REQUIRE(pType != nullptr);
    // itemtypes.txt Ring: BodyLoc1 rrin (6), BodyLoc2 lrin (7).
    CHECK(pType->bodyloc1 == 6);
    CHECK(pType->bodyloc2 == 7);
    D2UnitStrc * aRings[3];
    uint32_t aLoc[3] = {0, 0, 0};
    BOOL aFound[3];
    for (int i = 0; i < 3; i++) {
        aRings[i] = NewItem("rin");
        REQUIRE(aRings[i] != nullptr);
        CItems::EditItemDataItemFlag(aRings[i], ITEMFLAG_IDENTIFIED, 1);
        aFound[i] = IMode::FindBestBodyLocForItem(tHero.pPlayer, aRings[i], &aLoc[i], 1);
        if (aFound[i]) {
            REQUIRE(IMode::EquipItemAtBestBodyLoc(Town().pGame, tHero.pPlayer, aRings[i], 1));
        }
    }
    CHECK(aFound[0]);
    CHECK(aLoc[0] == 6u);
    CHECK(aFound[1]);
    CHECK(aLoc[1] == 7u);
    CHECK_FALSE(aFound[2]);
    FreeItem(aRings[2]);
}
