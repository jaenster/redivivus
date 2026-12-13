// Redivivus' own code, not recovered from any Blizzard binary.
//
// Two ItemMode clean-up paths: taking a belt off with 0x1C moves the potions above the default
// belt's four boxes into the pack (TakeItemFromBodyLoc -> RemoveItemFromBelt), and picking a corpse
// up puts what the player can no longer wear into the pack (PlrModesPickupCorpse -> EquipCorpseItems).
#include "Redivivus/Server/test/engine/d2game_items3/items3_fixture.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Player/PlayerModes.h"
#include "Source/D2Game/Player/PlayerMsg.h"

using namespace d2game_items3;
namespace CItems = D2Common::ITEMS::Items;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace StatsEx = D2Common::Stats::StatsEx;
namespace Modes = D2Game::PLAYER::PlayerModes;

namespace {

int CountMode(D2UnitStrc * pUnit, const char * szCode, int nMode) {
    int n = 0;
    for (D2UnitStrc * p = Inv::GetFirstItem(pUnit->pInventory); p; p = Inv::GetNextItem(p)) {
        if (D2GamePlayer2Msg::ItemCode(p) == D2GamePlayer2Msg::ItemCode(szCode) && (int)UnitGetMode(p) == nMode) {
            n++;
        }
    }
    return n;
}

struct NormalDifficulty {
    ::SGAMEDATA * pGame;
    uint8_t nSaved;
    explicit NormalDifficulty(::SGAMEDATA * p) : pGame(p), nSaved(p->nDifficulty) { pGame->nDifficulty = 0; }
    ~NormalDifficulty() { pGame->nDifficulty = nSaved; }
};

}  // namespace

TEST_CASE("d2game items3: 0x1C takes a sash off and its upper four potions go to the pack") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I3Sash");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    // The starter's four hp1 sit in the default belt's four boxes (belts.txt default: 4).
    REQUIRE(CountMode(pUnit, "hp1", eD2ItemAnimMode_ns::Belt) == 4);
    // armor.txt lbl (Sash): belt type 1, belts.txt sash 8 boxes.
    D2UnitStrc * pSash = d2game_items::WearItem(pUnit, "lbl", BODYLOC_BELT);
    REQUIRE(pSash != nullptr);
    for (int i = 0; i < 4; i++) {
        D2UnitStrc * pPotion = d2game_items::GiveItem(pUnit, "hp1", i, 0);
        REQUIRE(pPotion != nullptr);
        REQUIRE(Send(tPlayer, Pkt(0x63).U32(UnitGetId(pPotion))) == kOk);
    }
    REQUIRE(CountMode(pUnit, "hp1", eD2ItemAnimMode_ns::Belt) == 8);
    REQUIRE(CountMode(pUnit, "hp1", eD2ItemAnimMode_ns::Container) == 0);

    // [op][body location u16]: a wrong size is bad params, then the belt (8) comes off to the cursor.
    {
        Pkt tLong(0x1c);
        tLong.U32(BODYLOC_BELT);
        CHECK(Send(tPlayer, tLong) == kBadParams);
    }
    CHECK(Send(tPlayer, Pkt(0x1c).U16(BODYLOC_BELT)) == kOk);
    CHECK(HandItem(pUnit) == pSash);
    // RemoveItemFromBelt with the default belt: slots 4..15 empty into the pack.
    CHECK(CountMode(pUnit, "hp1", eD2ItemAnimMode_ns::Belt) == 4);
    CHECK(CountMode(pUnit, "hp1", eD2ItemAnimMode_ns::Container) == 4);
    for (D2UnitStrc * p = Inv::GetFirstItem(pUnit->pInventory); p; p = Inv::GetNextItem(p)) {
        if (UnitGetMode(p) == eD2ItemAnimMode_ns::Belt) {
            CHECK(d2game_items::GridX(p) < 4);
        }
    }
    Inv::SetCursorItem(pUnit->pInventory, nullptr);
    d2game_items::FreeItem(pSash);
}

TEST_CASE("d2game items3: corpse gear the player is too weak to wear goes into the pack") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I3Corpse");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    const std::vector<uint32_t> aItems = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
    // armor.txt hlm (Helm): strength 26.
    REQUIRE(d2game_items::ItemsTxt("hlm")->nReqStr == 26);
    D2UnitStrc * pHelm = d2game_items::WearItem(pUnit, "hlm", BODYLOC_HEAD);
    REQUIRE(pHelm != nullptr);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_gold, 0, 0);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_goldbank, 0, 0);
    {
        NormalDifficulty tNormal(pGame);
        Modes::PlrModesDeath(pGame, pUnit, 0, nullptr);
        Modes::PlrModesOnModeComplete(pGame, pUnit, 0, 0);
    }
    REQUIRE(Inv::GetCorpseCount(pUnit->pInventory) == 1);
    D2UnitStrc * pCorpse = D2Game::UNIT::SUnit::FindUnitFromTable(
        pGame, UNIT_PLAYER, (uint32_t)Inv::RoomCorpseGetGUID(Inv::GetCorpse(pUnit->pInventory)));
    REQUIRE(pCorpse != nullptr);
    // The corpse wears the helm at the head (PlrModesCreateDeadBody moves the gear by body location).
    D2UnitStrc * pCorpseHelm = Inv::GetItemByGridOffset(pCorpse->pInventory, BODYLOC_HEAD);
    REQUIRE(pCorpseHelm != nullptr);
    REQUIRE(pCorpseHelm->nClassId == d2game_items::ClassIdOf("hlm"));
    char aRestart[1] = {0x41};
    REQUIRE(D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(pGame, pUnit, aRestart, 1) == 0);

    // Strength 10: the helm fails CheckEquipRequirements in the body-location pass and stays on the
    // corpse; the second pass finds no body location for it, then allows the pack.
    StatsEx::SetUnitStat(pUnit, UNITSTAT_strength, 10, 0);
    Modes::PlrModesPickupCorpse(pGame, pUnit, pCorpse);
    CHECK(Inv::GetCorpseCount(pUnit->pInventory) == 0);
    CHECK(Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_HEAD) == nullptr);
    D2UnitStrc * pBack = FindCarried(pUnit, "hlm");
    REQUIRE(pBack != nullptr);
    CHECK(UnitGetMode(pBack) == eD2ItemAnimMode_ns::Container);
    CHECK(CItems::GetContainingInventoryPage(pBack) == INVPAGE_INVENTORY);
    // The axe the barbarian can still wield went back to the right hand.
    D2UnitStrc * pAxe = Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_R_ARM);
    REQUIRE(pAxe != nullptr);
    CHECK(UnitGetMode(pAxe) == eD2ItemAnimMode_ns::Equipment);

    D2GamePlayersTest::RemoveGroundItemsExcept(pGame, aItems);
    D2Game::GAME::Clients::SetFlagIf(tPlayer.pClient, 8, 0);
}
