// Redivivus' own code, not recovered from any Blizzard binary.
//
// A ground item saved with its room as the room leaves play (D2Game Unit/SUnitInactive
// SaveOrFreeUnit) and brought back when it returns (RoomInit), in the shared game's Blood Moor.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"

#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Game/Items/Items/Drop.h"
#include "Source/D2Game/Unit/SUnitInactive.h"

#include <string.h>

#include <vector>

using namespace d2game_units;

namespace units_inactive_item {

std::vector<D2UnitStrc *> ItemsInRoom(D2RoomStrc * pRoom, int nClass) {
    std::vector<D2UnitStrc *> t;
    for (D2UnitStrc * p = pRoom->pUnitList; p; p = p->pRoomNext) {
        if ((int)p->eUnitType == UNIT_ITEM && p->nClassId == nClass) {
            t.push_back(p);
        }
    }
    return t;
}

}  // namespace units_inactive_item

using namespace units_inactive_item;

// sSerializeAndDeactivateItem (00541b10) sizes the record as the item's bitstream plus
// sizeof(D2InactiveItemRecordStrc) (0xf in 1.14d: the 0xe header and one byte); a literal 0xf drops
// the bitstream's tail where the header is wider (0x12 with 8-byte pointers). sRestoreInactiveItem
// (00541990) puts the despawn frame back in the item's nActionStamp (+0x24 in 1.14d), which the object
// arm's nLinkedPortalY shares only on i686: on 64-bit that store lands on wItemVersion and wRarePrefix.
// DropItem (Drop.cpp) stores the first despawn frame the same way.
TEST_CASE("units: a ground item saved with its room comes back with its class, quality, seed, version and despawn frame") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    uint32_t nTag = 0x20202020;
    memcpy(&nTag, "lsd", 3);
    const int32_t nClass = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nTag);
    REQUIRE(nClass >= 0);
    D2UnitStrc * pItem = D2Game::ITEMS::Items::Drop::CreateFromTemplate(nullptr, nClass, pWorld->pGame, 0, QUALITY_SUPERIOR, FALSE, FALSE, 20, 1, 0x2468, 0x1357);
    REQUIRE(pItem != nullptr);
    const uint16_t wVersion = pItem->pUnitData.pUnitDataItem->wItemVersion;
    D2Game::ITEMS::Items::Drop::DropItem(pWorld->pGame, nullptr, pItem, pWorld->pRoom, pWorld->nX + 2, pWorld->nY + 2);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pItem);
    REQUIRE(pRoom != nullptr);
    const uint32_t nSeed = (uint32_t)pItem->nInitSeed;
    const int32_t nLevel = pItem->pUnitData.pUnitDataItem->nItemLevel;
    // DropItem stores the despawn frame the same way, and must leave the version alone.
    CHECK(pItem->pUnitData.pUnitDataItem->wItemVersion == wVersion);
    CHECK(pItem->pUnitData.pUnitDataItem->nActionStamp >= (int)pWorld->pGame->dwGameFrame + 15000);
    const size_t nBefore = ItemsInRoom(pRoom, nClass).size();

    D2Game::UNIT::SUnitInactive::SaveOrFreeUnit(pWorld->pGame, pItem);
    CHECK(ItemsInRoom(pRoom, nClass).size() == nBefore - 1);

    D2Game::UNIT::SUnitInactive::RoomInit(pWorld->pGame, pRoom);
    std::vector<D2UnitStrc *> tAfter = ItemsInRoom(pRoom, nClass);
    REQUIRE(tAfter.size() == nBefore);
    D2UnitStrc * pBack = nullptr;
    for (D2UnitStrc * p : tAfter) {
        if ((uint32_t)p->nInitSeed == nSeed && p->pUnitData.pUnitDataItem->nItemLevel == nLevel &&
            D2Common::ITEMS::Items::GetItemQuality(p) == QUALITY_SUPERIOR) {
            pBack = p;
        }
    }
    REQUIRE(pBack != nullptr);
    CHECK(pBack->pUnitData.pUnitDataItem->wItemVersion == wVersion);
    // A dropped item keeps a despawn frame: never in the past, and at least 15000 frames ahead.
    CHECK(pBack->pUnitData.pUnitDataItem->nActionStamp >= (int)pWorld->pGame->dwGameFrame + 15000);
}
