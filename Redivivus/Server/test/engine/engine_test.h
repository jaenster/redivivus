// Redivivus' own code, not recovered from any Blizzard binary.
//
// The engine tests: one program (redivivus_engine_test), doctest cases in the .cpp files beside
// this header, run on the server thread of a server library that loaded the 1.14d tables.
// engine_test_main.cpp starts the server and runs the cases from its first tick, so a case
// may call any engine function the server itself would.
//
// The tables load once, for the whole run. A game, and any seed state, is each case's own
// step: EngineTest::CreateGame makes one (a fixture of several cases keeps it), and the case
// sets the seeds it rolls from.
//
// Without the MPQs (RD_TEST_DATA_DIR or D2_MPQ_DIR) the program still runs: the cases that
// need the tables begin with ENGINE_TEST_REQUIRE_DATA(), which says they skipped and returns.
#pragma once

#include <stdint.h>

#include <string>

#include "3rdparty/doctest/doctest.h"

struct SGAMEDATA;

namespace EngineTest {

// The tables are loaded and the cases run on the server thread.
bool DataLoaded();
// Why the cases that need the tables were skipped.
const char * SkipReason();

// A path from the environment, as this process opens it: under wine a POSIX path is Z: plus it.
std::string HostPath(const char * szPath);

// A new game, created as the realm creates one (rd_game_create), locked for the rest of the
// run. Its random start seed (pGame->pInitSeed, which seeds the acts' maps) is set to
// nInitSeed before any act is loaded. Null, with the reason printed, when the engine refused.
::SGAMEDATA * CreateGame(const char * szName, uint32_t nDifficulty, bool bExpansion, int32_t nInitSeed);

// Ends a game CreateGame made (its lock released, then rd_game_close): its slot and its memory
// pool are free again. The game must have no clients left. False when the server refused.
bool CloseGame(::SGAMEDATA * pGame);

// One process holds at most RD_ENGINE_MAX_GAMES (7) games and a test game is never closed, so
// cases that only need some game share this one: normal, expansion, init seed 1, created on first
// use, with its quest set picked as a brand-new first joiner picks it (OnPlayerJoinGame). A case that
// changes it (units it spawned, quest state, seeds) undoes that before it ends.
::SGAMEDATA * SharedGame();

}  // namespace EngineTest

#define ENGINE_TEST_REQUIRE_DATA()                  \
    do {                                            \
        if (!EngineTest::DataLoaded()) {            \
            MESSAGE(EngineTest::SkipReason());      \
            return;                                 \
        }                                           \
    } while (0)
