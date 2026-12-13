// Redivivus' own code, not recovered from any Blizzard binary.
//
// The item packets that act on two items or on a grid spot (PlayerMsg): 0x28 socket the cursor item
// into a held item (ReceiveSocketItem with IsItemOnCursor and ItemBelongsToUnit), 0x27 apply a
// scroll to an item (ReceiveUseItemOnItem, its ownership checks), and 0x20 use an item at a spot (ReceiveUseItemAtLocation
// with IsPlayerTheOwner, the 0x32 range and SpecialItemsBonuses' bad-request answer).
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Game/Player/PlayerMsg.h"

using namespace d2game_items;

namespace player3_itempkt {

namespace PM = D2Game::PLAYER::PlayerMsg;

eD2ServerIncomingStatus Socket(D2UnitStrc * pPlayer, D2UnitStrc * pGem, D2UnitStrc * pInto) {
    D2CCmdInsertItemItemInvStrc t;
    t.nCmd = 0x28;
    t.dwGemGUID = UnitGetId(pGem);
    t.dwSocketableGUID = UnitGetId(pInto);
    return PM::ReceiveSocketItem(Town().pGame, pPlayer, &t, 9);
}

eD2ServerIncomingStatus Apply(D2UnitStrc * pPlayer, D2UnitStrc * pTarget, D2UnitStrc * pScroll) {
    D2CCmdUseItemOnItemStrc t;
    t.nCmd = 0x27;
    t.dwTargetItemGUID = UnitGetId(pTarget);
    t.dwScrollGUID = UnitGetId(pScroll);
    return PM::ReceiveUseItemOnItem(Town().pGame, pPlayer, &t, 9);
}

eD2ServerIncomingStatus UseAt(D2UnitStrc * pPlayer, D2UnitStrc * pItem, int nX, int nY) {
    D2CCmdUseItemInvGridStrc t;
    t.nCmd = 0x20;
    t.dwItemGUID = UnitGetId(pItem);
    t.nX = nX;
    t.nY = nY;
    return PM::ReceiveUseItemAtLocation(Town().pGame, pPlayer, &t, 0xd);
}

int PlayerX(D2UnitStrc * p) {
    return D2Common::Units::GetXPosFromDynamicPathUnit(p);
}

int PlayerY(D2UnitStrc * p) {
    return D2Common::Units::GetYPosFromDynamicPathUnit(p);
}

}  // namespace player3_itempkt

using namespace player3_itempkt;

TEST_CASE("player3: 0x28 sockets the cursor gem into a held item and refuses the rest") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "p3socket");
    REQUIRE(tHero.pPlayer != nullptr);
    SetStat(tHero.pPlayer, UNITSTAT_level, 30);
    D2UnitStrc * pSword = GiveItem(tHero.pPlayer, "lsd", 0, 0, true);
    REQUIRE(pSword != nullptr);
    CItems::SetSocketCount(pSword, 2);
    D2UnitStrc * pGem = GroundItem("gcv");
    REQUIRE(pGem != nullptr);
    // The gem still on the ground: IsItemOnCursor refuses it.
    CHECK(Socket(tHero.pPlayer, pGem, pSword) == SERVERSTATUS_BAD_TARGET);
    REQUIRE(PickUp(tHero.pPlayer, pGem));
    // A socketable on the ground is not the player's: ItemBelongsToUnit refuses it.
    D2UnitStrc * pLoose = GroundItem("lsd");
    REQUIRE(pLoose != nullptr);
    CHECK(Socket(tHero.pPlayer, pGem, pLoose) == SERVERSTATUS_BAD_TARGET);
    FreeGround(pLoose);
    CHECK(Inv::INVENTORYGetHandItem(InvOf(tHero.pPlayer)) == pGem);
    // Into the held sword: the cursor empties and the gem sits in the sword.
    CHECK(Socket(tHero.pPlayer, pGem, pSword) == SERVERSTATUS_OK);
    CHECK(Inv::INVENTORYGetHandItem(InvOf(tHero.pPlayer)) == nullptr);
    REQUIRE(pSword->pInventory != nullptr);
    CHECK(Inv::GetFirstItem(pSword->pInventory) == pGem);
    CHECK(ModeOf(pGem) == eD2ItemAnimMode_ns::InItem);
}

TEST_CASE("player3: 0x27 refuses items that are not the player's") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "p3identify");
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pRing = GiveItem(tHero.pPlayer, "rin", 0, 0, true, QUALITY_MAGIC);
    REQUIRE(pRing != nullptr);
    D2UnitStrc * pScroll = GiveItem(tHero.pPlayer, "isc", 0, 0, true);
    REQUIRE(pScroll != nullptr);
    CItems::EditItemDataItemFlag(pRing, ITEMFLAG_IDENTIFIED, 0);
    REQUIRE_FALSE(CItems::CheckItemFlag(pRing, ITEMFLAG_IDENTIFIED, __LINE__, __FILE__));
    // Either item not the player's: sItemIsOfPlayerAndNotOnCursor answers BAD_TARGET (1).
    D2UnitStrc * pLoose = GroundItem("rin", QUALITY_MAGIC);
    REQUIRE(pLoose != nullptr);
    CHECK(Apply(tHero.pPlayer, pLoose, pScroll) == SERVERSTATUS_BAD_TARGET);
    CHECK(Apply(tHero.pPlayer, pRing, pLoose) == SERVERSTATUS_BAD_TARGET);
    FreeGround(pLoose);
    // The scroll on itself: UseItemOnItem answers 0 without the bad-request flag, so the handler says OK
    // and nothing is identified.
    CHECK(Apply(tHero.pPlayer, pScroll, pScroll) == SERVERSTATUS_OK);
    CHECK_FALSE(CItems::CheckItemFlag(pRing, ITEMFLAG_IDENTIFIED, __LINE__, __FILE__));
}

TEST_CASE("player3: 0x20 uses a held item at a spot in range and refuses the rest") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "p3useat");
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pRing = GiveItem(tHero.pPlayer, "rin", 0, 0, true);
    REQUIRE(pRing != nullptr);
    D2UnitStrc * pPotion = GiveItem(tHero.pPlayer, "hp1", 0, 0, true);
    REQUIRE(pPotion != nullptr);
    const int nX = PlayerX(tHero.pPlayer);
    const int nY = PlayerY(tHero.pPlayer);
    // Not the player's item: IsPlayerTheOwner refuses.
    D2UnitStrc * pLoose = GroundItem("hp1");
    REQUIRE(pLoose != nullptr);
    CHECK(UseAt(tHero.pPlayer, pLoose, nX, nY) == SERVERSTATUS_BAD_TARGET);
    FreeGround(pLoose);
    // Further than 0x32 subtiles on either axis: BAD_TARGET.
    CHECK(UseAt(tHero.pPlayer, pPotion, nX + 0x33, nY) == SERVERSTATUS_BAD_TARGET);
    CHECK(UseAt(tHero.pPlayer, pPotion, nX, nY - 0x33) == SERVERSTATUS_BAD_TARGET);
    // A ring is not usable: SpecialItemsBonuses sets the bad-request flag, BAD_PARAMS.
    CHECK(UseAt(tHero.pPlayer, pRing, nX, nY) == SERVERSTATUS_BAD_PARAMS);
    // The potion at the player's spot is drunk.
    const uint32_t nPotionGuid = UnitGetId(pPotion);
    CHECK(UseAt(tHero.pPlayer, pPotion, nX + 0x32, nY) == SERVERSTATUS_OK);
    CHECK(SUnit::FindUnitFromTable(Town().pGame, UNIT_ITEM, nPotionGuid) == nullptr);
}
