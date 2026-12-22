// Redivivus' own code, not recovered from any Blizzard binary.
//
// The game's unit tables (SGAMEDATA.pUnitList): a unit is found in its own type's table, and a
// walk over every player meets players only. The 32-bit build reaches the tables through 1.14d's
// byte offsets (SUnit.cpp ganUnitHashTableBaseOffsets), so a SGAMEDATA grown before pUnitList
// (D2_MAX_PLAYERS, D2_NUM_ACTS) must move them with it, or the player table reads the monster
// table's neighbour and PartyBroadcastPlayerToAllUnits halts in GetPlayerData on a non-player.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"

#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Game/Unit/PlayerList.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stddef.h>

#include <vector>

using namespace D2GamePlayersTest;
namespace QT = D2GamePlayersQuestTest;

namespace {

constexpr uint32_t kZombie = 2;

struct Visits {
    std::vector<D2UnitStrc *> aUnits;
};

void __fastcall CollectUnit(::SGAMEDATA *, D2UnitStrc * pUnit, void * pArgs) {
    static_cast<Visits *>(pArgs)->aUnits.push_back(pUnit);
}

}  // namespace

TEST_CASE("unit tables: the player walk meets the players only, beside monsters") {
    ENGINE_TEST_REQUIRE_DATA();
    // The tables follow the target lists directly, five rows of 128.
    CHECK(offsetof(::SGAMEDATA, pUnitList) == offsetof(::SGAMEDATA, pUnitNodes) + sizeof(((::SGAMEDATA *)nullptr)->pUnitNodes));
    TestPlayer tOne(4, "TableOne");
    REQUIRE(tOne.Ok());
    TestPlayer tTwo(1, "TableTwo", tOne);
    REQUIRE(tTwo.Ok());
    REQUIRE(tTwo.pGame == tOne.pGame);
    QT::ScopedNpc tA(tOne, kZombie);
    QT::ScopedNpc tB(tOne, kZombie);
    REQUIRE(tA.Get() != nullptr);
    REQUIRE(tB.Get() != nullptr);
    ::SGAMEDATA * pGame = tOne.pGame;

    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_PLAYER, UnitGetId(tOne.pUnit)) == tOne.pUnit);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_PLAYER, UnitGetId(tTwo.pUnit)) == tTwo.pUnit);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, UnitGetId(tA.Get())) == tA.Get());
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, UnitGetId(tB.Get())) == tB.Get());

    Visits tVisits;
    D2Game::UNIT::SUnit::IterateAllUnits(pGame, (fpSUnitIterateCallback)CollectUnit, &tVisits);
    CHECK(tVisits.aUnits.size() == 2);
    for (D2UnitStrc * pUnit : tVisits.aUnits) {
        CHECK(UnitGetType(pUnit) == UNIT_PLAYER);
    }

    // The join's broadcast (sUpdateClients): GetPlayerData halts on anything but a player.
    D2Game::UNIT::PlayerList::PartyBroadcastPlayerToAllUnits(pGame, tTwo.pUnit);
    tOne.Drain();
    tTwo.Drain();
}
