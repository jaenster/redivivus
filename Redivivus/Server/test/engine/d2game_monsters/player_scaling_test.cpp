// Redivivus' own code, not recovered from any Blizzard binary.
//
// Monster life, experience and corpse-explosion damage by the players of a game
// (PlayerMultiplyer, PlayerMultiplyer2, CalcCorpseBombDamage; cases of redivivus_engine_test,
// engine_test.h): the 1.14d tables for 0 to 8 players, and past them, in a build that holds more
// players (D2_MAX_PLAYERS above eight), the tables continued: fifty a player for life and
// experience, eight for damage.
#include <cstdlib>

#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Game/Monster/Monster.h"
#include "Source/D2Game/Monster/Monsters.h"
#include "Source/D2Headers/D2MaxPlayers.h"
#include "Redivivus/Server/test/engine/engine_test.h"

namespace {

int Life(int n) { return D2Game::Monster::PlayerMultiplyer(n); }
int Experience(int n) { return D2Game::Monster::PlayerMultiplyer2(n); }

}  // namespace

TEST_CASE("monster scaling: life and experience by players, 0 to 8 as 1.14d's tables") {
    const int kTable[9] = {0, 0, 50, 100, 150, 200, 250, 300, 350};
    for (int n = 0; n < (int)(sizeof(kTable) / sizeof(kTable[0])); n++) {
        CHECK(Life(n) == kTable[n]);
        CHECK(Experience(n) == kTable[n]);
    }
}

TEST_CASE("monster scaling: corpse explosion damage by players, 0 to 8 as 1.14d's table") {
    ::SGAMEDATA * pGame = (::SGAMEDATA *)calloc(1, sizeof(::SGAMEDATA));
    REQUIRE(pGame != nullptr);
    // normal difficulty: none at all
    CHECK(D2Game::Monsters::CalcCorpseBombDamage(pGame, 8) == 0);
    pGame->bDifficultyLevel = 1;
    const int kTable[9] = {0, 0, 8, 16, 24, 32, 40, 48, 56};
    for (int n = 0; n < (int)(sizeof(kTable) / sizeof(kTable[0])); n++) {
        CHECK(D2Game::Monsters::CalcCorpseBombDamage(pGame, n) == kTable[n]);
    }
#if D2_MAX_PLAYERS > 8
    // past the table: eight a player
    for (int n = 9; n <= D2_MAX_PLAYERS; n++) {
        CHECK(D2Game::Monsters::CalcCorpseBombDamage(pGame, n) == (n - 1) * 8);
    }
#endif
    free(pGame);
}

#if D2_MAX_PLAYERS > 8
TEST_CASE("monster scaling: past eight players the tables go on, fifty a player") {
    // For 9 to 16 players: 400, 450, ... 750 for life and experience, 64 ... 120 for damage
    // (above). Nine players are more than eight.
    for (int n = 9; n <= D2_MAX_PLAYERS; n++) {
        CHECK(Life(n) == (n - 1) * 50);
        CHECK(Experience(n) == (n - 1) * 50);
        CHECK(Life(n) > Life(n - 1));
        CHECK(Experience(n) > Experience(n - 1));
    }
#if D2_MAX_PLAYERS >= 16
    CHECK(Life(9) == 400);
    CHECK(Life(16) == 750);
    CHECK(Experience(16) == 750);
#endif
}
#endif
