// Redivivus' own code, not recovered from any Blizzard binary.
//
// redivivus_engine_test: starts the server library on the 1.14d MPQs and runs the doctest cases
// from its first tick (engine_test.h). Arguments are doctest's (-tc=<case>, -s, -ltc ...).
//
//   RD_TEST_DATA_DIR=<dir with the MPQs> redivivus_engine_test        exit 0: passed
//
// RD_TEST_EXTRA_ARCHIVES=<path>[:<path>...] (';' between them on Windows) opens more archives above
// the game's, as a host's rd_server_config.extra_archives does (a mod's MPQ). Unset, none.
//
// Built with -finstrument-functions -DD2_ENGINE_TEST_CALLS=1 (gcc), it also records every function
// the cases enter and, with RD_TEST_CALLS_OUT=<file>, writes their addresses there for
// asm_matching/msvc8/oracle closure --calls (byte-match branch): which functions a case ran, and
// their byte-match status.
#include "Redivivus/Server/test/engine/engine_test.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/Seed.h"
#include "Source/D2Game/D2QuestDataStrc.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Game/Game/Server.h"
#include "redivivus/server.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <vector>

namespace {

rd_server * gpServer = nullptr;
bool gbDataLoaded = false;
bool gbRan = false;
int gnResult = 1;
int gnArgs = 0;
char ** gpArgs = nullptr;

#if D2_ENGINE_TEST_CALLS
// Every function entered while the cases run, once: an open-addressed set of entry addresses.
constexpr uint32_t kCallSlots = 1u << 17;
uintptr_t gaCalls[kCallSlots];
bool gbRecordCalls = false;

__attribute__((no_instrument_function)) void WriteCalls() {
    const char * szOut = getenv("RD_TEST_CALLS_OUT");
    if (!szOut || !*szOut) {
        return;
    }
    FILE * f = fopen(EngineTest::HostPath(szOut).c_str(), "w");
    if (!f) {
        fprintf(stderr, "engine test: cannot write %s\n", szOut);
        return;
    }
    // The address this function has in this run, so a reader can undo the image's relocation.
    fprintf(f, "anchor WriteCalls %llx\n", (unsigned long long)(uintptr_t)&WriteCalls);
    for (uint32_t i = 0; i < kCallSlots; i++) {
        if (gaCalls[i]) {
            fprintf(f, "%llx\n", (unsigned long long)gaCalls[i]);
        }
    }
    fclose(f);
}
#endif

int RunCases() {
    doctest::Context tContext(gnArgs, gpArgs);
    tContext.setOption("no-intro", true);
#if D2_ENGINE_TEST_CALLS
    gbRecordCalls = true;
    const int nResult = tContext.run();
    gbRecordCalls = false;
    WriteCalls();
    return nResult;
#else
    return tContext.run();
#endif
}

int32_t RD_CALL OnTick(void *) {
    if (!gbRan) {
        gbRan = true;
        gnResult = RunCases();
    }
    return 1;
}

void RD_CALL QuietLog(void *, int32_t, const char *) {
}

}  // namespace

#if D2_ENGINE_TEST_CALLS
extern "C" __attribute__((no_instrument_function)) void __cyg_profile_func_enter(void * pFunction, void *) {
    if (!gbRecordCalls) {
        return;
    }
    const uintptr_t p = (uintptr_t)pFunction;
    uint32_t h = (uint32_t)((uint64_t)p * 0x9e3779b97f4a7c15ull >> 40) & (kCallSlots - 1);
    while (gaCalls[h] && gaCalls[h] != p) {
        h = (h + 1) & (kCallSlots - 1);
    }
    gaCalls[h] = p;
}

extern "C" __attribute__((no_instrument_function)) void __cyg_profile_func_exit(void *, void *) {
}
#endif

namespace EngineTest {

bool DataLoaded() {
    return gbDataLoaded;
}

const char * SkipReason() {
    return "skipped: set RD_TEST_DATA_DIR or D2_MPQ_DIR to the 1.14d MPQs";
}

std::string HostPath(const char * szPath) {
    std::string s = szPath ? szPath : "";
#ifdef _WIN32
    if (!s.empty() && s[0] == '/') {
        s = "Z:" + s;
    }
    std::replace(s.begin(), s.end(), '/', '\\');
#endif
    return s;
}

::SGAMEDATA * CreateGame(const char * szName, uint32_t nDifficulty, bool bExpansion, int32_t nInitSeed) {
    if (!gbDataLoaded) {
        return nullptr;
    }
    rd_game_params tParams = {};
    tParams.name = szName;
    tParams.difficulty = nDifficulty;
    tParams.expansion = bExpansion ? 1 : 0;
    rd_game_id nGameId = 0;
    const rd_result eCreate = rd_game_create(gpServer, &tParams, &nGameId);
    if (eCreate != RD_OK) {
        fprintf(stderr, "engine test: rd_game_create(%s): %s\n", szName, rd_result_string(eCreate));
        return nullptr;
    }
    char szToken[RD_GAME_NAME_MAX];
    snprintf(szToken, sizeof(szToken), "%s", szName);
    ::SGAMEDATA * pGame = D2Game::GAME::Server::QServerFindAndLockGame(D2Game::GAME::Server::QServerFindGameTokenByName(szToken));
    if (!pGame) {
        fprintf(stderr, "engine test: game %s is not in the game table\n", szName);
        return nullptr;
    }
    for (int i = 0; i < 5; i++) {
        if (pGame->pAct[i]) {
            fprintf(stderr, "engine test: game %s loaded act %d before its seed was set\n", szName, i + 1);
            return nullptr;
        }
    }
    D2Common::Seed::InitSeedParam666(&pGame->pInitSeed, nInitSeed);
    return pGame;
}

bool CloseGame(::SGAMEDATA * pGame) {
    const rd_game_id nGameId = pGame->nServerToken;
    D2Game::GAME::Server::Unlock(pGame);
    const rd_result eClose = rd_game_close(gpServer, nGameId);
    if (eClose != RD_OK) {
        fprintf(stderr, "engine test: rd_game_close: %s\n", rd_result_string(eClose));
        return false;
    }
    return true;
}

namespace {

// The quest set a brand-new character picks as the game's first joiner (OnPlayerJoinGame @00546270
// with nExperienceFrame 1): bPickedSet is set, the close pass and event 13 are skipped, and the five
// act-head sequence filters run (Den of Evil, Radament's Lair, The Golden Bird, The Fallen Angel,
// Siege on Haggorath). The rest of that function only sends the joiner its packets.
void PickQuestSet(::SGAMEDATA * pGame) {
    pGame->pQuestControl->bPickedSet = 1;
    static const eD2QuestsInternal aHeads[] = {QUESTINT_DenOfEvil, QUESTINT_RadamentsLair, QUESTINT_TheGoldenBird,
                                               QUESTINT_TheFallenAngel, QUESTINT_SiegeOnHaggorath};
    for (eD2QuestsInternal nQuest : aHeads) {
        D2QuestDataStrc * pQuest = D2Game::Quests::QUESTS::GetQuestDataByQuestNoInternal(pGame, nQuest);
        if (pQuest && pQuest->fpSequenceFilter) {
            pQuest->fpSequenceFilter(pQuest);
        }
    }
}

::SGAMEDATA * CreateSharedGame() {
    ::SGAMEDATA * pGame = CreateGame("shared", 0, true, 1);
    if (pGame) {
        PickQuestSet(pGame);
    }
    return pGame;
}

}  // namespace

::SGAMEDATA * SharedGame() {
    static ::SGAMEDATA * pGame = CreateSharedGame();
    return pGame;
}

}  // namespace EngineTest

int main(int argc, char ** argv) {
    gnArgs = argc;
    gpArgs = argv;
    const char * szData = getenv("RD_TEST_DATA_DIR");
    if (!szData || !*szData) {
        szData = getenv("D2_MPQ_DIR");
    }
    if (!szData || !*szData) {
        printf("redivivus_engine_test: %s; the cases without tables run\n", EngineTest::SkipReason());
        return RunCases();
    }
    const std::string sData = EngineTest::HostPath(szData);

    rd_server_config tConfig;
    rd_server_config_init(&tConfig);
    tConfig.data_dir = sData.c_str();
    // the host's archives above the game's, as a mod opens its MPQ
    std::vector<std::string> aExtra;
    std::vector<const char *> aExtraPtrs;
    if (const char * szExtra = getenv("RD_TEST_EXTRA_ARCHIVES")) {
#ifdef _WIN32
        const char cSep = ';';
#else
        const char cSep = ':';
#endif
        std::string sAll = szExtra;
        size_t nStart = 0;
        while (nStart <= sAll.size()) {
            size_t nEnd = sAll.find(cSep, nStart);
            if (nEnd == std::string::npos) {
                nEnd = sAll.size();
            }
            if (nEnd > nStart) {
                aExtra.push_back(EngineTest::HostPath(sAll.substr(nStart, nEnd - nStart).c_str()));
            }
            nStart = nEnd + 1;
        }
        for (const std::string & s : aExtra) {
            aExtraPtrs.push_back(s.c_str());
        }
        tConfig.extra_archives = aExtraPtrs.data();
        tConfig.extra_archive_count = (uint32_t)aExtraPtrs.size();
    }
    tConfig.listen_port = 47614;
    tConfig.log = QuietLog;
    rd_realm_callbacks tRealm = {};
    tRealm.on_tick = OnTick;
    if (rd_server_create(&tConfig, &tRealm, &gpServer) != RD_OK) {
        fprintf(stderr, "FAIL: rd_server_create (data %s)\n", sData.c_str());
        return 1;
    }
    gbDataLoaded = true;
    const rd_result eRun = rd_server_run(gpServer);
    rd_server_destroy(gpServer);
    if (!gbRan) {
        fprintf(stderr, "FAIL: the server never ticked (%s)\n", rd_result_string(eRun));
        return 1;
    }
    return gnResult;
}
