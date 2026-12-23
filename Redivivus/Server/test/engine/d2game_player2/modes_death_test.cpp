// Redivivus' own code, not recovered from any Blizzard binary.
//
// A player's death on the server (PlayerModes.cpp, Player.cpp): PlrModesDeath and its penalties
// (HandleDeathPenalties), the death animation's end (PlrModesOnModeComplete ->
// PlrModesHandlePlayerDeath -> PlrModesCreateDeadBody), resurrection and picking the corpse up
// (PlrModesPickupCorpse), with the fixture's players (d2game_players/player_fixture.h).
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/SCLIENT.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2InventoryStrc.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Player/Player.h"
#include "Source/D2Game/Player/PlayerModes.h"
#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Game/Unit/PlayerList.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

using namespace D2GamePlayersTest;

namespace D2GamePlayer2Modes {

namespace StatsEx = D2Common::Stats::StatsEx;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace Modes = D2Game::PLAYER::PlayerModes;
namespace Player = D2Game::PLAYER::Player;

int32_t Stat(UNIT * pUnit, eD2UnitStat eStat) {
    return StatsEx::GetUnitStat(pUnit, eStat, 0);
}

void SetStat(UNIT * pUnit, eD2UnitStat eStat, int32_t nValue) {
    StatsEx::SetUnitStat(pUnit, eStat, nValue, 0);
}

// The item class at each body location 1..12 (head .. gloves), -1 where nothing is worn.
std::vector<int32_t> Worn(UNIT * pUnit) {
    std::vector<int32_t> a;
    for (int nLoc = 1; nLoc < 13; nLoc++) {
        UNIT * pItem = Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, nLoc);
        a.push_back(pItem ? (int32_t)UnitGetClass(pItem) : -1);
    }
    return a;
}

// The gold of the items lying on the ground that are not in aBefore.
int32_t NewGroundGold(::SGAMEDATA * pGame, const std::vector<uint32_t> & aBefore) {
    int32_t nGold = 0;
    for (uint32_t nGuid : UnitGuids(pGame, UNIT_ITEM)) {
        bool bOld = false;
        for (uint32_t n : aBefore) {
            bOld = bOld || n == nGuid;
        }
        UNIT * pItem = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid);
        if (!bOld && pItem && D2Common::Units::UnitGetRoom(pItem)) {
            nGold += Stat(pItem, UNITSTAT_gold);
        }
    }
    return nGold;
}

// DifficultyLevels.txt DeathExpPenalty: Normal 0, Nightmare 5, Hell 10 (percent of the level's span).
constexpr int32_t kHellExpPenaltyPct = 10;

// ExpApplyDeathExpPenalty (Player.cpp): the span between ExperienceGetLineLevel(level - 1) and
// (level), times the difficulty's percentage.
int32_t ExpPenalty(int32_t nClass, int32_t nLevel, int32_t nPct) {
    const int32_t nPrev = (int32_t)D2Common::DATATBLS::DataTbls::ExperienceGetLineLevel(nClass, nLevel - 1);
    const int32_t nNext = (int32_t)D2Common::DATATBLS::DataTbls::ExperienceGetLineLevel(nClass, nLevel);
    return nPct * (nNext - nPrev) / 100;
}

struct Difficulty {
    ::SGAMEDATA * pGame;
    uint8_t nSaved;
    Difficulty(::SGAMEDATA * p, uint8_t n) : pGame(p), nSaved(p->nDifficulty) { pGame->nDifficulty = n; }
    ~Difficulty() { pGame->nDifficulty = nSaved; }
};

}  // namespace D2GamePlayer2Modes

using namespace D2GamePlayer2Modes;

TEST_CASE("d2game player: death in hell takes gold and experience, the corpse keeps the gear and 75% of the loss") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestP2Death");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    const int32_t nFloor = (int32_t)D2Common::DATATBLS::DataTbls::ExperienceGetLineLevel(1, 9);
    SetStat(pUnit, UNITSTAT_level, 10);
    SetStat(pUnit, UNITSTAT_experience, nFloor + 5000);
    SetStat(pUnit, UNITSTAT_gold, 1000);
    SetStat(pUnit, UNITSTAT_goldbank, 0);
    const std::vector<int32_t> aWorn = Worn(pUnit);
    int nWorn = 0;
    for (int32_t n : aWorn) {
        nWorn += n >= 0 ? 1 : 0;
    }
    REQUIRE(nWorn > 0);
    const std::vector<uint32_t> aItems = UnitGuids(pGame, UNIT_ITEM);
    const int32_t nPenalty = ExpPenalty(1, 10, kHellExpPenaltyPct);
    REQUIRE(nPenalty > 0);
    REQUIRE(nPenalty < 5000);

    {
        Difficulty tHell(pGame, 2);
        Modes::PlrModesDeath(pGame, pUnit, PMODE_DEATH, nullptr);
    }
    // Mode 0 (Death) with no life; the client's dead flag (8) is set.
    CHECK(UnitGetMode(pUnit) == PMODE_DEATH);
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == 0);
    // sApplyGoldPenaltyOnDeath: min(level, 20) = 10% of the 1000 gold is lost, the other 900 is
    // dropped on the ground and the inventory gold zeroed; goldlost records the 100.
    CHECK(Stat(pUnit, UNITSTAT_gold) == 0);
    CHECK(Stat(pUnit, UNITSTAT_goldlost) == 100);
    CHECK(NewGroundGold(pGame, aItems) == 900);
    CHECK(Stat(pUnit, UNITSTAT_experience) == nFloor + 5000 - nPenalty);
    CHECK(D2Game::GAME::Clients::GetExperienceLoss(tPlayer.pClient) == nPenalty);

    // The death animation ends: PlrModesHandlePlayerDeath makes the corpse and sets mode 0x11.
    Modes::PlrModesOnModeComplete(pGame, pUnit, 0, 0);
    CHECK(UnitGetMode(pUnit) == PMODE_DEAD);
    REQUIRE(Inv::GetCorpseCount(pUnit->pInventory) == 1);
    const uint32_t nCorpse = (uint32_t)Inv::RoomCorpseGetGUID(Inv::GetCorpse(pUnit->pInventory));
    UNIT * pCorpse = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_PLAYER, nCorpse);
    REQUIRE(pCorpse != nullptr);
    CHECK(pCorpse != pUnit);
    CHECK(UnitGetClass(pCorpse) == 1);
    CHECK(UnitGetMode(pCorpse) == PMODE_DEAD);
    CHECK(D2Common::DATATBLS::ItemStats::StatsGetState(pCorpse, UNIT_STATE_PLAYERBODY));
    CHECK((pCorpse->eUnitFlagsEx & UNITFLAGEX_ISCORPSE) != 0);
    CHECK((uint32_t)Inv::GetOwnerGUID(pCorpse->pInventory) == UnitGetId(pUnit));
    // D2ApplyPercent(loss, 75, 100) on the corpse; the client's loss is cleared.
    CHECK(Stat(pCorpse, UNITSTAT_experience) == nPenalty * 75 / 100);
    CHECK(D2Game::GAME::Clients::GetExperienceLoss(tPlayer.pClient) == 0);
    // Every worn item moved to the same body location of the corpse.
    CHECK(Worn(pCorpse) == aWorn);
    for (int32_t n : Worn(pUnit)) {
        CHECK(n == -1);
    }

    // 0x41 resurrects in town with full life, mana and stamina.
    char aRestart[1] = {0x41};
    CHECK(D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(pGame, pUnit, aRestart, 1) == 0);
    CHECK(UnitGetMode(pUnit) != PMODE_DEAD);
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == StatsEx::GetMaxLifeFromUnit(pUnit));
    CHECK(Stat(pUnit, UNITSTAT_mana) == StatsEx::GetMaxManaFromUnit(pUnit));

    // Picking the corpse up gives back the gear and the corpse's experience and frees the corpse.
    const int32_t nExpBefore = Stat(pUnit, UNITSTAT_experience);
    Modes::PlrModesPickupCorpse(pGame, pUnit, pCorpse);
    CHECK(Inv::GetCorpseCount(pUnit->pInventory) == 0);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_PLAYER, nCorpse) == nullptr);
    CHECK(Worn(pUnit) == aWorn);
    CHECK(Stat(pUnit, UNITSTAT_experience) == nExpBefore + nPenalty * 75 / 100);

    CHECK(RemoveGroundItemsExcept(pGame, aItems) >= 1);
    D2Game::GAME::Clients::SetFlagIf(tPlayer.pClient, 8, 0);
}

TEST_CASE("d2game player: the experience penalty never drops below the previous level's floor") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "TestP2ExpFloor");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    const int32_t nFloor = (int32_t)D2Common::DATATBLS::DataTbls::ExperienceGetLineLevel(0, 9);
    const int32_t nPenalty = ExpPenalty(0, 10, kHellExpPenaltyPct);
    REQUIRE(nPenalty > 100);
    SetStat(pUnit, UNITSTAT_level, 10);
    SetStat(pUnit, UNITSTAT_gold, 0);
    SetStat(pUnit, UNITSTAT_goldbank, 0);
    // 100 above the floor: the new value would pass it, so it is set to floor + 1 and the recorded
    // loss becomes penalty + (exp - penalty - floor) = 100.
    SetStat(pUnit, UNITSTAT_experience, nFloor + 100);
    {
        Difficulty tHell(pGame, 2);
        Player::HandleDeathPenalties(pGame, pUnit, nullptr);
    }
    CHECK(Stat(pUnit, UNITSTAT_experience) == nFloor + 1);
    CHECK(D2Game::GAME::Clients::GetExperienceLoss(tPlayer.pClient) == 100);
    // Normal difficulty has no experience penalty at all.
    D2Game::GAME::Clients::SetExperienceLoss(tPlayer.pClient, 0);
    SetStat(pUnit, UNITSTAT_experience, nFloor + 5000);
    {
        Difficulty tNormal(pGame, 0);
        Player::HandleDeathPenalties(pGame, pUnit, nullptr);
    }
    CHECK(Stat(pUnit, UNITSTAT_experience) == nFloor + 5000);
    CHECK(D2Game::GAME::Clients::GetExperienceLoss(tPlayer.pClient) == 0);
    // Level 1 is never penalised (the level <= 1 return).
    SetStat(pUnit, UNITSTAT_level, 1);
    SetStat(pUnit, UNITSTAT_experience, 300);
    {
        Difficulty tHell(pGame, 2);
        Player::HandleDeathPenalties(pGame, pUnit, nullptr);
    }
    CHECK(Stat(pUnit, UNITSTAT_experience) == 300);
}

TEST_CASE("d2game player: a player's kill drops only the lost gold and costs no experience") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tVictim(0, "TestP2Victim");
    REQUIRE(tVictim.Ok());
    TestPlayer tKiller(4, "TestP2Killer", tVictim);
    REQUIRE(tKiller.Ok());
    ::SGAMEDATA * pGame = tVictim.pGame;
    UNIT * pUnit = tVictim.pUnit;
    const std::vector<uint32_t> aItems = UnitGuids(pGame, UNIT_ITEM);
    const int32_t nFloor = (int32_t)D2Common::DATATBLS::DataTbls::ExperienceGetLineLevel(0, 9);
    SetStat(pUnit, UNITSTAT_level, 10);
    SetStat(pUnit, UNITSTAT_experience, nFloor + 5000);
    SetStat(pUnit, UNITSTAT_gold, 1000);
    SetStat(pUnit, UNITSTAT_goldbank, 0);
    {
        Difficulty tHell(pGame, 2);
        Player::HandleDeathPenalties(pGame, pUnit, tKiller.pUnit);
    }
    // Killed by a player: the 10% (100) goes on the ground, the rest stays carried.
    CHECK(Stat(pUnit, UNITSTAT_gold) == 900);
    CHECK(Stat(pUnit, UNITSTAT_goldlost) == 100);
    CHECK(NewGroundGold(pGame, aItems) == 100);
    CHECK(Stat(pUnit, UNITSTAT_experience) == nFloor + 5000);
    RemoveGroundItemsExcept(pGame, aItems);

    // A loss larger than the carried gold comes out of the stash: 10% of 50 + 10000 is 1005; the
    // stash keeps 10000 - 1005 + 50, the carried gold is set to the 1005 and dropped.
    SetStat(pUnit, UNITSTAT_gold, 50);
    SetStat(pUnit, UNITSTAT_goldbank, 10000);
    Player::HandleDeathPenalties(pGame, pUnit, tKiller.pUnit);
    CHECK(Stat(pUnit, UNITSTAT_goldbank) == 9045);
    CHECK(Stat(pUnit, UNITSTAT_gold) == 0);
    CHECK(Stat(pUnit, UNITSTAT_goldlost) == 1005);
    CHECK(NewGroundGold(pGame, aItems) == 1005);
    RemoveGroundItemsExcept(pGame, aItems);
}

TEST_CASE("d2game player: a monster's kill takes a large loss out of the stash") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "TestP2Stash");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    const std::vector<uint32_t> aItems = UnitGuids(pGame, UNIT_ITEM);
    SetStat(pUnit, UNITSTAT_level, 10);
    SetStat(pUnit, UNITSTAT_gold, 50);
    SetStat(pUnit, UNITSTAT_goldbank, 10000);
    Player::HandleDeathPenalties(pGame, pUnit, nullptr);
    if (pGame->nGameType != SGAMETYPE_SINGLEPLAYER) {
        // 1005 lost: more than carried, so the stash pays 10000 - 1005 + 50; nothing is dropped.
        CHECK(Stat(pUnit, UNITSTAT_goldbank) == 9045);
        CHECK(Stat(pUnit, UNITSTAT_goldlost) == 1005);
        CHECK(NewGroundGold(pGame, aItems) == 0);
    } else {
        // Single player caps the loss at the carried gold.
        CHECK(Stat(pUnit, UNITSTAT_goldbank) == 10000);
        CHECK(Stat(pUnit, UNITSTAT_goldlost) == 50);
    }
    CHECK(Stat(pUnit, UNITSTAT_gold) == 0);
    // A stash past GetStashGoldLimit (2,500,000) after the payment is emptied instead.
    SetStat(pUnit, UNITSTAT_gold, 0);
    SetStat(pUnit, UNITSTAT_goldbank, 2600000);
    Player::HandleDeathPenalties(pGame, pUnit, nullptr);
    if (pGame->nGameType != SGAMETYPE_SINGLEPLAYER) {
        CHECK(Stat(pUnit, UNITSTAT_goldbank) == 2340000);
        SetStat(pUnit, UNITSTAT_goldbank, 2800000);
        Player::HandleDeathPenalties(pGame, pUnit, nullptr);
        // 2,800,000 - 280,000 is past the limit.
        CHECK(Stat(pUnit, UNITSTAT_goldbank) == 0);
        CHECK(Stat(pUnit, UNITSTAT_goldlost) == 280000);
    }
    RemoveGroundItemsExcept(pGame, aItems);
}

TEST_CASE("d2game player: counting living players skips the dead and other levels") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(0, "TestP2CountA");
    REQUIRE(tA.Ok());
    ::SGAMEDATA * pGame = tA.pGame;
    const int32_t nAll = Player::CountPlayers(pGame);
    const int32_t nTown = Player::CountLivingPlayersInLevel(pGame, LEVEL_RogueEncampment);
    CHECK(nAll >= 1);
    CHECK(nTown >= 1);
    CHECK(Player::CountLivingPlayersInLevel(pGame, LEVEL_Harrogath) == 0);
    {
        TestPlayer tB(2, "TestP2CountB", tA);
        REQUIRE(tB.Ok());
        CHECK(Player::CountPlayers(pGame) == nAll + 1);
        CHECK(Player::CountLivingPlayersInLevel(pGame, LEVEL_RogueEncampment) == nTown + 1);
        // Mode 0x11 (Dead) and 0 (Death) are not counted.
        const uint32_t eMode = UnitGetMode(tB.pUnit);
        D2Common::Units::ChangeAnimMode(tB.pUnit, PMODE_DEAD);
        CHECK(Player::CountPlayers(pGame) == nAll);
        CHECK(Player::CountLivingPlayersInLevel(pGame, LEVEL_RogueEncampment) == nTown);
        D2Common::Units::ChangeAnimMode(tB.pUnit, PMODE_DEATH);
        CHECK(Player::CountLivingPlayersInLevel(pGame, LEVEL_RogueEncampment) == nTown);
        D2Common::Units::ChangeAnimMode(tB.pUnit, eMode);
    }
    CHECK(Player::CountPlayers(pGame) == nAll);
}

TEST_CASE("d2game player: hostility toward a player is found from either side") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(0, "TestP2HostA");
    REQUIRE(tA.Ok());
    TestPlayer tB(3, "TestP2HostB", tA);
    REQUIRE(tB.Ok());
    ::SGAMEDATA * pGame = tA.pGame;
    CHECK(Player::HasHostilePlayer(pGame, tA.pUnit) == 0);
    CHECK(Player::CountPlayersWithFilter2(pGame, tA.pUnit) == 0);
    // Relation bit 8 is hostility; A's entry about B.
    D2Game::UNIT::PlayerList::SendRelationshipStatus(pGame, tA.pUnit, tB.pUnit, 8, 1);
    REQUIRE(D2Game::UNIT::PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 8) != 0);
    // HasHostilePlayer asks A's list about every unit; CountPlayersWithFilter2 asks every unit's
    // list about A.
    CHECK(Player::HasHostilePlayer(pGame, tA.pUnit) == 1);
    CHECK(Player::CountPlayersWithFilter2(pGame, tB.pUnit) == 1);
    CHECK(Player::CountPlayersWithFilter2(pGame, tA.pUnit) == 0);
    // Not players: false.
    CHECK(Player::HasHostilePlayer(pGame, nullptr) == 0);
    D2Game::UNIT::PlayerList::SendRelationshipStatus(pGame, tA.pUnit, tB.pUnit, 8, 0);
    CHECK(Player::HasHostilePlayer(pGame, tA.pUnit) == 0);
}

TEST_CASE("d2game player: interaction helpers and the unique id") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "TestP2Inter");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    D2UnitDataPlayerStrc * pData = D2Common::Units::UnitGetPlayerInfo(pUnit);
    // Idle: not busy. A pending cutscene is returned as is.
    CHECK(Player::GetPlayerTradeTickOrBusy(pUnit) == 0);
    pData->bBusy = 1;
    CHECK(Player::GetPlayerTradeTickOrBusy(pUnit) == 1);
    // A pending cutscene forbids moving items (CheckItemMovePermission returns 0 before the trade check).
    CHECK(Player::CheckItemMovePermission(pGame, pUnit, nullptr) == 0);
    Player::ClearCutsceneFlag(pUnit);
    CHECK(pData->bBusy == 0);
    CHECK(Player::GetPlayerTradeTickOrBusy(nullptr) == 0);
    // An interaction makes the player busy; one with a unit that is gone is cleared.
    D2Game::UNIT::SUnit::SetInteractInfo(pUnit, UNIT_MONSTER, 0x7fff0001);
    CHECK(Player::GetPlayerTradeTickOrBusy(pUnit) == 1);
    CHECK(Player::CheckItemMovePermission(pGame, pUnit, nullptr) == 0);
    UNIT_TYPE eType = NUM_UNITTYPE;
    uint32_t nGuid = 0;
    CHECK(D2Game::UNIT::SUnit::GetInteractInfo(pUnit, &eType, &nGuid) == 0);
    // CancelInteraction with nothing to cancel still sends 0x62 with unit type 6 (NUM_UNITTYPE).
    tPlayer.Drain();
    Player::CancelInteraction(pGame, pUnit);
    const std::vector<uint8_t> aStop = FindFramedPacket(tPlayer.Drain(), 0x62, 7);
    REQUIRE(aStop.size() == 7);
    CHECK(aStop[1] == NUM_UNITTYPE);
    CHECK(ReadU32(&aStop[2]) == 0);
    Player::EndInteraction(pGame, pUnit);
    // The unique id round trips; it names no portal, so DestroyPortalPair does nothing.
    const uint32_t nSaved = Player::GetPlayerUniqueId(pUnit);
    Player::SetUniqueId(pUnit, 0x7ffffff0);
    CHECK(Player::GetPlayerUniqueId(pUnit) == 0x7ffffff0);
    CHECK(pData->dwUniqueId == 0x7ffffff0);
    Player::DestroyPortalPair(pGame, pUnit);
    Player::SetUniqueId(pUnit, nSaved);
    // SetHotkey stores through the client.
    CHECK(Player::SetHotkey(pGame, pUnit, 5, 36, 1, -1) == 1);
    int nSkill = 0;
    uint32_t nHand = 0;
    int nItem = 0;
    D2Game::GAME::Clients::GetHotKey(tPlayer.pClient, 5, &nSkill, &nHand, &nItem);
    CHECK(nSkill == 36);
    CHECK(nHand == 1);
    CHECK(nItem == -1);
}

TEST_CASE("d2game player: dropping gold checks the requester, the amount and the carried gold") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "TestP2GoldDrop");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    const std::vector<uint32_t> aItems = UnitGuids(pGame, UNIT_ITEM);
    SetStat(pUnit, UNITSTAT_gold, 5000);
    // Another GUID, a negative amount, more than carried: refused.
    CHECK(Player::GoldDropGoldFromInventory(pGame, pUnit, UnitGetId(pUnit) + 1, 10) == 0);
    CHECK(Player::GoldDropGoldFromInventory(pGame, pUnit, UnitGetId(pUnit), -1) == 0);
    CHECK(Player::GoldDropGoldFromInventory(pGame, pUnit, UnitGetId(pUnit), 5001) == 0);
    // GetInventoryGoldLimit is level * 10000; at level 1 at most 10000 may be dropped at once.
    SetStat(pUnit, UNITSTAT_gold, 20000);
    CHECK(Player::GoldDropGoldFromInventory(pGame, pUnit, UnitGetId(pUnit), 10001) == 0);
    CHECK(Player::GoldDropGoldFromInventory(pGame, pUnit, UnitGetId(pUnit), 0) == 1);
    CHECK(Stat(pUnit, UNITSTAT_gold) == 20000);
    CHECK(Player::GoldDropGoldFromInventory(pGame, pUnit, UnitGetId(pUnit), 10000) == 1);
    CHECK(Stat(pUnit, UNITSTAT_gold) == 10000);
    CHECK(NewGroundGold(pGame, aItems) == 10000);
    RemoveGroundItemsExcept(pGame, aItems);
    SetStat(pUnit, UNITSTAT_gold, 0);
}

TEST_CASE("d2game player: a player's kill drops the victim's ear and announces the death") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tVictim(1, "TestP2EarV");
    REQUIRE(tVictim.Ok());
    TestPlayer tKiller(4, "TestP2EarK", tVictim);
    REQUIRE(tKiller.Ok());
    ::SGAMEDATA * pGame = tVictim.pGame;
    UNIT * pUnit = tVictim.pUnit;
    const std::vector<uint32_t> aItems = UnitGuids(pGame, UNIT_ITEM);
    SetStat(pUnit, UNITSTAT_level, 7);
    SetStat(pUnit, UNITSTAT_gold, 0);
    tKiller.Drain();
    // Mode index 0 with a target is PlrModesDeath with the killer (StartModeID's mode table).
    Modes::StartModeID(pGame, pUnit, nullptr, PMODE_DEATH, UNIT_PLAYER, UnitGetId(tKiller.pUnit), 1);
    CHECK(UnitGetMode(pUnit) == PMODE_DEATH);
    // DropEarOnPvpDeath: an "ear " item of the victim's level on the ground.
    int nEars = 0;
    for (uint32_t nGuid : UnitGuids(pGame, UNIT_ITEM)) {
        bool bOld = false;
        for (uint32_t n : aItems) {
            bOld = bOld || n == nGuid;
        }
        UNIT * pItem = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid);
        if (!bOld && pItem && (int32_t)UnitGetClass(pItem) == D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(0x20726165)) {
            nEars++;
            CHECK(D2Common::ITEMS::Items::GetItemDataItemLevel(pItem) == 7);
        }
    }
    CHECK(nEars == 1);
    // BroadcastPlayerSlain: 0x5A event 6, colour 4, the killer's class and type, victim then killer.
    const std::vector<uint8_t> aSlain = FindFramedPacket(tKiller.Drain(), 0x5a, 40);
    REQUIRE(aSlain.size() == 40);
    CHECK(aSlain[1] == 6);
    CHECK(aSlain[2] == 4);
    CHECK(ReadU32(&aSlain[3]) == 4);
    CHECK(aSlain[7] == UNIT_PLAYER);
    CHECK(strcmp((const char *)&aSlain[8], "TestP2EarV") == 0);
    CHECK(strcmp((const char *)&aSlain[24], "TestP2EarK") == 0);
    // The animation's end makes the corpse; resurrect and take it back.
    Modes::PlrModesOnModeComplete(pGame, pUnit, 0, 0);
    REQUIRE(Inv::GetCorpseCount(pUnit->pInventory) == 1);
    UNIT * pCorpse = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_PLAYER, (uint32_t)Inv::RoomCorpseGetGUID(Inv::GetCorpse(pUnit->pInventory)));
    REQUIRE(pCorpse != nullptr);
    // Not the owner and not partied: the killer cannot take it.
    Modes::PlrModesPickupCorpse(pGame, tKiller.pUnit, pCorpse);
    CHECK(Inv::GetCorpseCount(pUnit->pInventory) == 1);
    char aRestart[1] = {0x41};
    D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(pGame, pUnit, aRestart, 1);
    Modes::PlrModesPickupCorpse(pGame, pUnit, pCorpse);
    CHECK(Inv::GetCorpseCount(pUnit->pInventory) == 0);
    RemoveGroundItemsExcept(pGame, aItems);
    D2Game::GAME::Clients::SetFlagIf(tVictim.pClient, 8, 0);
}

TEST_CASE("d2game player: after sixteen corpses the next death makes no corpse and loses the gold") {
    ENGINE_TEST_REQUIRE_DATA();
    std::vector<uint32_t> aCorpses;
    const std::vector<uint32_t> aItems = UnitGuids(EngineTest::SharedGame(), UNIT_ITEM);
    {
        TestPlayer tPlayer(1, "TestP2Corpses");
        REQUIRE(tPlayer.Ok());
        ::SGAMEDATA * pGame = tPlayer.pGame;
        UNIT * pUnit = tPlayer.pUnit;
        POINT tAt;
        D2Common::Units::GetCoords(pUnit, &tAt);
        ROOM * pRoom = D2Common::Units::UnitGetRoom(pUnit);
        const std::vector<int32_t> aWorn = Worn(pUnit);
        SetStat(pUnit, UNITSTAT_gold, 300);
        // The first corpse takes the gear and the gold (ServerUnitGoldAmmountForDeadBody spawns it
        // as a pile owned by the player); the next fifteen are empty.
        for (int i = 0; i < 16; i++) {
            UNIT * pCorpse = Modes::PlrModesCreateDeadBody(pGame, pUnit, tAt.x, tAt.y, pRoom);
            REQUIRE(pCorpse != nullptr);
            aCorpses.push_back(UnitGetId(pCorpse));
            if (i == 0) {
                CHECK(Worn(pCorpse) == aWorn);
                CHECK(Stat(pUnit, UNITSTAT_gold) == 0);
                CHECK(NewGroundGold(pGame, aItems) == 300);
            }
        }
        CHECK(Inv::GetCorpseCount(pUnit->pInventory) == 16);
        // Picking the first back returns the gear; a new corpse takes it again (16 corpses).
        RemoveGroundItemsExcept(pGame, aItems);
        D2Game::PLAYER::PlayerModes::PlrModesPickupCorpse(pGame, pUnit, D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_PLAYER, aCorpses[0]));
        CHECK(Worn(pUnit) == aWorn);
        CHECK(Inv::GetCorpseCount(pUnit->pInventory) == 15);
        aCorpses.erase(aCorpses.begin());
        // A cap held on the cursor goes into the corpse's grid (a copy; the cursor is emptied).
        const int32_t nCap = d2game_items::ClassIdOf("cap");
        UNIT * pHeld = d2game_items::GroundItem("cap");
        REQUIRE(pHeld != nullptr);
        REQUIRE(d2game_items::PickUp(pUnit, pHeld));
        UNIT * pSixteenth = D2Game::PLAYER::PlayerModes::PlrModesCreateDeadBody(pGame, pUnit, tAt.x, tAt.y, pRoom);
        REQUIRE(pSixteenth != nullptr);
        aCorpses.push_back(UnitGetId(pSixteenth));
        CHECK(Worn(pSixteenth) == aWorn);
        CHECK(Inv::GetCorpseCount(pUnit->pInventory) == 16);
        CHECK(Inv::INVENTORYGetHandItem(pUnit->pInventory) == nullptr);
        CHECK(d2game_items::CountItems(pSixteenth, nCap) == 1);
        // For the seventeenth the player wears a cap and holds another.
        REQUIRE(d2game_items::WearItem(pUnit, "cap", INVBODYLOC_HEAD) != nullptr);
        pHeld = d2game_items::GroundItem("cap");
        REQUIRE(pHeld != nullptr);
        REQUIRE(d2game_items::PickUp(pUnit, pHeld));
        std::vector<uint32_t> aGround;
        for (uint32_t nGuid : UnitGuids(pGame, UNIT_ITEM)) {
            UNIT * pItem = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid);
            if (pItem && D2Common::Units::UnitGetRoom(pItem)) {
                aGround.push_back(nGuid);
            }
        }
        // The seventeenth makes no corpse (more than 15 already): sPlrModesDropAllEquipmentAndGold.
        // Its asm (0057f632-0057f65f) zeroes the gold stat before calling GoldDropGoldFromInventory,
        // which refuses more than is carried, so in the original the gold is simply lost.
        SetStat(pUnit, UNITSTAT_gold, 200);
        CHECK(D2Game::PLAYER::PlayerModes::PlrModesCreateDeadBody(pGame, pUnit, tAt.x, tAt.y, pRoom) == nullptr);
        CHECK(Inv::GetCorpseCount(pUnit->pInventory) == 16);
        CHECK(Stat(pUnit, UNITSTAT_gold) == 0);
        CHECK(NewGroundGold(pGame, aItems) == 0);
        // Both caps (worn and held) are copied onto the ground; head and cursor are empty.
        CHECK(Inv::INVENTORYGetBodyItemByLocation(pUnit->pInventory, INVBODYLOC_HEAD) == nullptr);
        CHECK(Inv::INVENTORYGetHandItem(pUnit->pInventory) == nullptr);
        int nCaps = 0;
        for (uint32_t nGuid : UnitGuids(pGame, UNIT_ITEM)) {
            bool bOld = false;
            for (uint32_t n : aGround) {
                bOld = bOld || n == nGuid;
            }
            UNIT * pItem = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid);
            if (!bOld && pItem && D2Common::Units::UnitGetRoom(pItem) && (int32_t)UnitGetClass(pItem) == nCap) {
                nCaps++;
            }
        }
        CHECK(nCaps == 2);
        // PlaceCorpse puts a loaded corpse in its room: mode 0x11, the playerbody state.
        UNIT * pLast = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_PLAYER, aCorpses.back());
        REQUIRE(pLast != nullptr);
        POINT tPlace = tAt;
        Player::PlaceCorpse(pGame, pRoom, UnitGetId(pLast), &tPlace);
        CHECK(UnitGetMode(pLast) == PMODE_DEAD);
        CHECK(D2Common::DATATBLS::ItemStats::StatsGetState(pLast, UNIT_STATE_PLAYERBODY));
        RemoveGroundItemsExcept(pGame, aItems);
    }
    // Leaving frees every corpse the player still owns (sFreeAllCorpseUnits).
    for (uint32_t nCorpse : aCorpses) {
        CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(EngineTest::SharedGame(), UNIT_PLAYER, nCorpse) == nullptr);
    }
}

TEST_CASE("d2game player: a player's kill past the stash limit empties the stash; single player keeps level x 500") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tVictim(0, "TestP2GoldPvp");
    REQUIRE(tVictim.Ok());
    TestPlayer tKiller(4, "TestP2GoldKill", tVictim);
    REQUIRE(tKiller.Ok());
    ::SGAMEDATA * pGame = tVictim.pGame;
    UNIT * pUnit = tVictim.pUnit;
    const std::vector<uint32_t> aItems = UnitGuids(pGame, UNIT_ITEM);
    SetStat(pUnit, UNITSTAT_level, 10);
    // sApplyGoldPenaltyOnDeath, killed by a player: 10% of 2,800,000 is 280,000, more than carried.
    // The stash would hold 2,520,000, past GetStashGoldLimit, so it is set to 0; the carried gold
    // would be 280,000, past GetInventoryGoldLimit (level x 10000), so it is set to 0 as well and
    // GoldDropGoldFromInventory refuses to drop more than is carried.
    SetStat(pUnit, UNITSTAT_gold, 0);
    SetStat(pUnit, UNITSTAT_goldbank, 2800000);
    Player::HandleDeathPenalties(pGame, pUnit, tKiller.pUnit);
    CHECK(Stat(pUnit, UNITSTAT_goldbank) == 0);
    CHECK(Stat(pUnit, UNITSTAT_gold) == 0);
    CHECK(Stat(pUnit, UNITSTAT_goldlost) == 280000);
    CHECK(NewGroundGold(pGame, aItems) == 0);

    // Single player (game type 3): the loss is cut so that level x 500 (5000) stays, and never
    // more than carried. 10% of 1000 leaves 900 < 5000: nothing lost, and the monster-kill branch
    // drops gold - lost (all 1000).
    const eD2HostGameType eSavedType = pGame->nGameType;
    pGame->nGameType = SGAMETYPE_SINGLEPLAYER;
    SetStat(pUnit, UNITSTAT_gold, 1000);
    SetStat(pUnit, UNITSTAT_goldbank, 0);
    Player::HandleDeathPenalties(pGame, pUnit, nullptr);
    CHECK(Stat(pUnit, UNITSTAT_gold) == 0);
    CHECK(Stat(pUnit, UNITSTAT_goldlost) == 0);
    CHECK(NewGroundGold(pGame, aItems) == 1000);
    RemoveGroundItemsExcept(pGame, aItems);
    // 1000 + 10000: 1100 lost leaves 9900 >= 5000, then capped at the 1000 carried, so nothing drops
    // and the stash is untouched.
    SetStat(pUnit, UNITSTAT_gold, 1000);
    SetStat(pUnit, UNITSTAT_goldbank, 10000);
    Player::HandleDeathPenalties(pGame, pUnit, nullptr);
    CHECK(Stat(pUnit, UNITSTAT_gold) == 0);
    CHECK(Stat(pUnit, UNITSTAT_goldbank) == 10000);
    CHECK(Stat(pUnit, UNITSTAT_goldlost) == 1000);
    CHECK(NewGroundGold(pGame, aItems) == 0);
    pGame->nGameType = eSavedType;
    SetStat(pUnit, UNITSTAT_goldbank, 0);
    RemoveGroundItemsExcept(pGame, aItems);
}

TEST_CASE("d2game player: a shapeshifted druid's death only ends the shapeshift") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(5, "TestP2DruShift");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    // PlrModesDeath (001fe800 mac): when StatesRemoveDisguiseStates reports a shapeshift (unit flag
    // Ex bit 3) and the class is 5 (the druid; the code calls it bIsNecro), the death is replaced by
    // mode index 1 (idle, TownNeutral in town), unless an item is on the cursor: then nothing.
    const int32_t nHp = Stat(pUnit, UNITSTAT_hitpoints);
    REQUIRE(nHp > 0);
    pUnit->eUnitFlagsEx = (decltype(pUnit->eUnitFlagsEx))(pUnit->eUnitFlagsEx | 8);
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_GETHIT);
    UNIT * pHeld = d2game_items::GroundItem("cap");
    REQUIRE(pHeld != nullptr);
    REQUIRE(d2game_items::PickUp(pUnit, pHeld));
    Modes::PlrModesDeath(pGame, pUnit, PMODE_DEATH, nullptr);
    CHECK(UnitGetMode(pUnit) == PMODE_GETHIT);
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == nHp);
    // Knock-back completion with an item on the cursor also does nothing.
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_KNOCKBACK);
    Modes::PlrModesOnModeComplete(pGame, pUnit, 0, 0);
    CHECK(UnitGetMode(pUnit) == PMODE_KNOCKBACK);
    Inv::SetCursorItem(pUnit->pInventory, nullptr);
    d2game_items::FreeItem(pHeld);
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_GETHIT);
    Modes::PlrModesDeath(pGame, pUnit, PMODE_DEATH, nullptr);
    CHECK(UnitGetMode(pUnit) == PMODE_TOWNNEUTRAL);
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == nHp);
    pUnit->eUnitFlagsEx = (decltype(pUnit->eUnitFlagsEx))(pUnit->eUnitFlagsEx & ~8u);
}
