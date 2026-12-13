// Redivivus' own code, not recovered from any Blizzard binary.
//
// Object and item-spell paths the earlier lanes stopped short of: an obelisk taking a player with a
// gem, a portal object sending the player to its level, a waygate (and its stair alias) opened with no warp near it, the
// Horadric Cube opened while busy with another object, and a scroll used from the belt.
#include "Redivivus/Server/test/engine/items4/items4_fixture.h"

#include "Source/D2Game/Skills/SkillItem.h"
#include "Source/D2Game/Unit/SUnit.h"

using namespace items4;

namespace {

namespace Inv = D2Common::INVENTORY::Inventory;
namespace OMode = D2Game::Objects::ObjectsMode;
namespace SUnit = D2Game::UNIT::SUnit;

bool InteractsWith(D2UnitStrc * pPlayer, eD2UnitType eType, uint32_t nGuid) {
    eD2UnitType eHas = (eD2UnitType)0;
    uint32_t nHas = 0;
    return SUnit::GetInteractInfo(pPlayer, &eHas, &nHas) && eHas == eType && nHas == nGuid;
}

bool HasWarp(D2RoomStrc * pRoom) {
    for (D2UnitStrc * p = pRoom ? pRoom->pUnitList : nullptr; p; p = p->pRoomNext) {
        if (UnitGetType(p) == UNIT_WARP) {
            return true;
        }
    }
    return false;
}

// An identify scroll picked up to the cursor and put into the belt's first free box (scrolls are
// beltable in itemtypes.txt but do not auto-belt) into belt box nSlot.
D2UnitStrc * ScrollToBelt(D2UnitStrc * pPlayer, int nSlot) {
    D2UnitStrc * pItem = d2game_items::GroundItem("isc");
    if (!pItem) {
        return nullptr;
    }
    if (!d2game_items::PickUp(pPlayer, pItem)) {
        d2game_items::FreeGround(pItem);
        return nullptr;
    }
    BOOL bBad = 0;
    if (!D2Game::ITEMS::ItemMode::TryPlaceInBelt(d2game_items::Town().pGame, pPlayer, UnitGetId(pItem), (uint32_t)nSlot, 0, &bBad)) {
        Inv::SetCursorItem(pPlayer->pInventory, nullptr);
        d2game_items::FreeItem(pItem);
        return nullptr;
    }
    return pItem;
}

}  // namespace

TEST_CASE("items4: an obelisk opens for a player with a gem and closes on the second use") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4Obelisk");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    const int nClass = d2game_objects::FirstWithOperateFn(17);
    REQUIRE(nClass >= 0);
    D2UnitStrc * pObelisk = d2game_objects::SpawnObject(tPlayer.pUnit, nClass);
    REQUIRE(pObelisk != nullptr);
    D2Common::Units::ChangeAnimMode(pObelisk, 0);
    REQUIRE(d2game_items::GiveItem(tPlayer.pUnit, "gcv", 0, 0, true) != nullptr);
    D2ObjectOperateFnArg tArg = OperateArg(tPlayer.pUnit, pObelisk);
    // OperateFuncUseObelisk (0x00582610): mode 0 and a Gem-type item in the pack -> the player
    // interacts with the obelisk, it goes to mode 3 and SCMD 0x58 opens the gem dialog.
    CHECK(OMode::OperateFuncUseObelisk(&tArg) == 1);
    CHECK(d2game_objects::ModeOf(pObelisk) == 3u);
    CHECK(InteractsWith(tPlayer.pUnit, UNIT_OBJECT, pObelisk->nUnitGUID));
    // The second use, with the obelisk in mode 3 and the player's interacted unit being it, ends the
    // interaction and sets mode 1.
    CHECK(OMode::OperateFuncUseObelisk(&tArg) == 1);
    CHECK(d2game_objects::ModeOf(pObelisk) == 1u);
    CHECK_FALSE(InteractsWith(tPlayer.pUnit, UNIT_OBJECT, pObelisk->nUnitGUID));
    SUnit::ClearInteractInfo(tPlayer.pUnit);
}

TEST_CASE("items4: a portal object of class 0x179 sends the player to the level in its shrine id") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4PortalObj");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    UnitScope tScope;
    D2UnitStrc * pPortal = d2game_objects::SpawnObject(tPlayer.pUnit, 0x179, 3, 3);
    REQUIRE(pPortal != nullptr);
    pPortal->pUnitData.pUnitDataObject->nShrineId = LEVEL_BloodMoor;
    D2ObjectOperateFnArg tArg = OperateArg(tPlayer.pUnit, pPortal);
    // OperateFuncActivatePortalObject (0x00584d00): portal flags |= 5; class 0x179 reads the
    // destination from nShrineId (class 100 is Duriel's Lair), SpawnUnit picks a spot in it and the
    // player is relocated there. Answers 0.
    CHECK(OMode::OperateFuncActivatePortalObject(&tArg) == 0);
    CHECK((D2Common::Units::GetObjectPortalFlags(pPortal) & 5) == 5);
    CHECK(EngineTest::PlayerLevel(tPlayer.pUnit) == LEVEL_BloodMoor);
}

TEST_CASE("items4: an opened waygate takes the warp in its room or a neighbour, else does nothing") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4Waygate");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    UnitScope tScope;
    const int nClass = d2game_objects::FirstWithOperateFn(47);
    REQUIRE(nClass >= 0);
    D2UnitStrc * pGate = d2game_objects::SpawnObject(tPlayer.pUnit, nClass, 3, 3);
    REQUIRE(pGate != nullptr);
    D2Common::Units::ChangeAnimMode(pGate, 2);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pGate);
    bool bWarp = HasWarp(pRoom);
    D2RoomStrc ** ppNear = nullptr;
    int nNear = 0;
    D2Common::DUNGEON::Dungeon::DrlgRoomGetAdjacentRoomsList(pRoom, &ppNear, &nNear);
    for (int i = 0; i < nNear; i++) {
        bWarp = bWarp || (ppNear[i] != pRoom && HasWarp(ppNear[i]));
    }
    D2ObjectOperateFnArg tArg = OperateArg(tPlayer.pUnit, pGate);
    // OperateFuncUseWaygate (0x00581f60), mode 2: the first UNIT_WARP of the room, then of each other
    // adjacent room, is taken with TakeStairs; with none the call only answers 1.
    CHECK(OMode::OperateFuncUseWaygate(&tArg) == 1);
    CHECK(d2game_objects::ModeOf(pGate) == 2u);
    if (!bWarp) {
        CHECK(EngineTest::PlayerLevel(tPlayer.pUnit) == LEVEL_ColdPlains);
        // OperateFuncUseStairAlias (0x00582180): a mode of 0 or anything but 2 answers 0; mode 2
        // jumps to OperateFuncUseWaygate.
        D2Common::Units::ChangeAnimMode(pGate, 0);
        CHECK(OMode::OperateFuncUseStairAlias(&tArg) == 0);
        D2Common::Units::ChangeAnimMode(pGate, 1);
        CHECK(OMode::OperateFuncUseStairAlias(&tArg) == 0);
        D2Common::Units::ChangeAnimMode(pGate, 2);
        CHECK(OMode::OperateFuncUseStairAlias(&tArg) == 1);
        CHECK(EngineTest::PlayerLevel(tPlayer.pUnit) == LEVEL_ColdPlains);
    }
}

TEST_CASE("items4: the cube opened while busy ends an interaction with object 0x10b only") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4CubeBusy");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    D2UnitStrc * pCube = d2game_items::GiveItem(tPlayer.pUnit, "box", 0, 0, true);
    REQUIRE(pCube != nullptr);
    // PSpell07OpenCube (0x005bf0c0): busy (an interaction) with an object that is not class 0x10b ->
    // 0 and the interaction stays.
    const int nOther = d2game_objects::FirstWithOperateFn(1);
    REQUIRE(nOther >= 0);
    REQUIRE(nOther != 0x10b);
    D2UnitStrc * pOther = d2game_objects::SpawnObject(tPlayer.pUnit, nOther, 3, 3);
    REQUIRE(pOther != nullptr);
    SUnit::SetInteractInfo(tPlayer.pUnit, UNIT_OBJECT, pOther->nUnitGUID);
    CHECK(D2Game::SKILLS::SkillItem::PSpell07OpenCube(tPlayer.pGame, tPlayer.pUnit, pCube, nullptr, 0, 0, (eD2Skills)0) == 0);
    CHECK(InteractsWith(tPlayer.pUnit, UNIT_OBJECT, pOther->nUnitGUID));
    // Busy with a GUID no unit has: the interacted NPC is null -> 0, nothing changes.
    // SetInteractInfo (0x00554120) refuses while an interaction is on, so each step clears first.
    SUnit::ClearInteractInfo(tPlayer.pUnit);
    SUnit::SetInteractInfo(tPlayer.pUnit, UNIT_OBJECT, 0x7ffffff0u);
    CHECK(D2Game::SKILLS::SkillItem::PSpell07OpenCube(tPlayer.pGame, tPlayer.pUnit, pCube, nullptr, 0, 0, (eD2Skills)0) == 0);
    CHECK(InteractsWith(tPlayer.pUnit, UNIT_OBJECT, 0x7ffffff0u));
    // Busy with object 0x10b: that interaction ends (SCMD trade 0x11), then the cube becomes the
    // interacted unit (UNIT_ITEM, its GUID) and trade 0x15 opens it; the answer is still 0.
    D2UnitStrc * pInscriber = d2game_objects::SpawnObject(tPlayer.pUnit, 0x10b, -3, 3);
    REQUIRE(pInscriber != nullptr);
    SUnit::ClearInteractInfo(tPlayer.pUnit);
    SUnit::SetInteractInfo(tPlayer.pUnit, UNIT_OBJECT, pInscriber->nUnitGUID);
    CHECK(D2Game::SKILLS::SkillItem::PSpell07OpenCube(tPlayer.pGame, tPlayer.pUnit, pCube, nullptr, 0, 0, (eD2Skills)0) == 0);
    CHECK(InteractsWith(tPlayer.pUnit, UNIT_ITEM, pCube->nUnitGUID));
    SUnit::ClearInteractInfo(tPlayer.pUnit);
}

TEST_CASE("items4: an identify scroll used from the belt identifies a pack item and is used up") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4BeltIdent");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    const std::vector<uint32_t> aKeep = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM);
    D2UnitStrc * pOut = nullptr;
    for (D2UnitStrc * p = Inv::GetFirstItem(pUnit->pInventory); p; p = Inv::GetNextItem(p)) {
        if (UnitGetMode(p) == eD2ItemAnimMode_ns::Belt) {
            pOut = p;
        }
    }
    REQUIRE(pOut != nullptr);
    const int nSlot = D2Common::Units::GetXPosFromDynamicPathUnit(pOut);
    Inv::RemoveItem(pUnit->pInventory, pOut);
    d2game_items::FreeItem(pOut);
    // charstats.txt gives every class a starting isc in the pack; take it out so the belt scroll is
    // the one found.
    for (D2UnitStrc * p = Inv::GetFirstItem(pUnit->pInventory); p;) {
        D2UnitStrc * pNext = Inv::GetNextItem(p);
        if (D2GamePlayer2Msg::ItemCode(p) == D2GamePlayer2Msg::ItemCode("isc")) {
            Inv::RemoveItem(pUnit->pInventory, p);
            d2game_items::FreeItem(p);
        }
        p = pNext;
    }
    D2UnitStrc * pScroll = ScrollToBelt(pUnit, nSlot);
    REQUIRE(pScroll != nullptr);
    REQUIRE(UnitGetMode(pScroll) == eD2ItemAnimMode_ns::Belt);
    const uint32_t nScrollGuid = UnitGetId(pScroll);
    D2UnitStrc * pCap = d2game_items::GiveItem(pUnit, "cap", 0, 0, true, QUALITY_MAGIC);
    REQUIRE(pCap != nullptr);
    D2Common::ITEMS::Items::EditItemDataItemFlag(pCap, ITEMFLAG_IDENTIFIED, 0);
    REQUIRE_FALSE(D2Common::ITEMS::Items::CheckItemFlag(pCap, ITEMFLAG_IDENTIFIED, __LINE__, __FILE__));
    // The client's two steps. First the scroll is used: books.txt isc has scrollskill 217 (Identify);
    // SrvDoFuncUseScrollOrBook (0x005bf3d0) finds it, its grid type 2 (belt) routes to
    // UseItemAtCoords, the spell's init arms the scroll, and it answers 1.
    CHECK(D2Game::SKILLS::SkillItem::SrvDoFuncUseScrollOrBook(tPlayer.pGame, pUnit, (eD2Skills)217, 1));
    CHECK(D2Common::ITEMS::Items::CheckItemFlag(pScroll, ITEMFLAG_CURSOR, __LINE__, __FILE__));
    // Then it is used on the item. Game fact: an identify scroll used from the belt on an unidentified
    // item identifies it and is consumed. UseItemOnItem (0x00561ed0): a belt item must be a Scroll;
    // the belt branch of the spell success path consumes it (ConsumeItemAndRemove).
    BOOL bResult = 7;
    CHECK(D2Game::ITEMS::ItemMode::UseItemOnItem(tPlayer.pGame, pUnit, (int32_t)UnitGetId(pCap), (int32_t)nScrollGuid, &bResult));
    CHECK(D2Common::ITEMS::Items::CheckItemFlag(pCap, ITEMFLAG_IDENTIFIED, __LINE__, __FILE__));
    CHECK(SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, nScrollGuid) == nullptr);
    D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aKeep);
}
