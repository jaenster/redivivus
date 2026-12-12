// Redivivus' own code, not recovered from any Blizzard binary.
//
// The checks a join request passes before a client is admitted (D2Game Game/Server.cpp
// IsValidChecks, InitGameChecks) and the active-game counters over the token table.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Game/D2Game.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Game/Server.data.h"

#include <string.h>

using namespace d2game_units;

// Defined in Server.cpp, not declared in its header (unreferenced in 1.14d).
namespace D2Game::GAME::Server {
int GetActiveGameTokenCount();
}

namespace unitgame_join {

namespace Srv = D2Game::GAME::Server;
using D2GamePlayersTest::TestPlayer;

// The server host installs its realm table as the Battle.net service, and with no realm issuing
// the join its FindPlayerToken refuses every request. These cases are about D2Game's own checks, so
// the service is taken away for their duration and put back afterwards.
struct NoBnetService {
    D2BattleNetEventCallbackTable * pSaved;
    NoBnetService() : pSaved(BattleNetServerService) { BattleNetServerService = nullptr; }
    ~NoBnetService() { BattleNetServerService = pSaved; }
};

// A client id no connection holds.
constexpr int32_t kNewId = 0x7ffe0001;

// IsValidChecks with every out-parameter pointing at scratch; only the name, class, language,
// token and client vary.
BOOL Valid(int32_t nClientId, uint16_t nToken, uint8_t nClass, const char * szName, uint8_t nLanguage) {
    char szName16[17] = {};
    memcpy(szName16, szName, strlen(szName) < 16 ? strlen(szName) : 16);
    char szRef[32] = {};
    uint32_t a = 0, b = 0, c = 0, d = 0, e = 0;
    return Srv::IsValidChecks(nClientId, nToken, nClass, szName16, 0, szRef, &a, nLanguage, &b, &c, &d, &e, 0);
}

D2GSMsg67GameLogonSPStrc Logon(const char * szName, uint8_t nClass, uint32_t eFlags, uint8_t nLanguage) {
    D2GSMsg67GameLogonSPStrc t;
    memset(&t, 0, sizeof(t));
    t.nOpcode = 0x67;
    strcpy(t.szGameName, "JOINTEST");
    strcpy(t.szCharName, szName);
    t.ePlayerClass = nClass;
    t.eArenaFlags = eFlags;
    t.nLanguageCode = nLanguage;
    return t;
}

}  // namespace unitgame_join

using namespace unitgame_join;

TEST_CASE("unitgame: a join request needs a free, well-formed name, a live token and a real class") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(0, "JoinAma");
    REQUIRE(tP.Ok());
    const uint16_t nToken = tP.pGame->nServerToken;
    REQUIRE(Srv::IsTokenValid(nToken) != 0);
    NoBnetService tNoBnet;
    // GetPlayerNameByClientId returns 1 when the id is NOT in the QServer table (00538b70: EDI starts
    // at 1 and is cleared on a match), so a request from an id that is already in a game is refused.
    CHECK(Valid(tP.nClientId, nToken, 1, "Freshname", 0) == 0);
    // The name a joining character asks for must not be held by any client already.
    CHECK(Valid(kNewId, nToken, 1, "Freshname", 0) == 1);
    CHECK(Valid(kNewId, nToken, 1, "JoinAma", 0) == 0);
    CHECK(Valid(kNewId, nToken, 1, "joinama", 0) == 0);  // compared case-insensitively
    // Class ids run 0..6 (Amazon..Assassin), languages 0..13.
    CHECK(Valid(kNewId, nToken, 6, "Freshname", 13) == 1);
    CHECK(Valid(kNewId, nToken, 7, "Freshname", 0) == 0);
    CHECK(Valid(kNewId, nToken, 1, "Freshname", 14) == 0);
    // A token with no game in its slot.
    CHECK(Valid(kNewId, 0x3ff, 1, "Freshname", 0) == 0);

    // Character names: letters only, plus at most one of ' - _ that is neither first nor last
    // (sStringCheckIfPlayerNameDoNotContainForbidenChars never clears its separator flag, so a second
    // separator anywhere is refused, the one-dash rule of Battle.net names).
    CHECK(Valid(kNewId, nToken, 1, "Fresh-name", 0) == 1);
    CHECK(Valid(kNewId, nToken, 1, "Fresh_name", 0) == 1);
    CHECK(Valid(kNewId, nToken, 1, "Fresh'name", 0) == 1);
    CHECK(Valid(kNewId, nToken, 1, "-Freshname", 0) == 0);
    CHECK(Valid(kNewId, nToken, 1, "Freshname-", 0) == 0);
    CHECK(Valid(kNewId, nToken, 1, "Fr-esh-name", 0) == 0);
    CHECK(Valid(kNewId, nToken, 1, "Fr--eshname", 0) == 0);
    CHECK(Valid(kNewId, nToken, 1, "Fresh1name", 0) == 0);
    CHECK(Valid(kNewId, nToken, 1, "Fresh name", 0) == 0);
    CHECK(Valid(kNewId, nToken, 1, "", 0) == 0);
    // Sixteen characters leave no room for the terminator inside the 16-byte field.
    CHECK(Valid(kNewId, nToken, 1, "Abcdefghijklmno", 0) == 1);
    CHECK(Valid(kNewId, nToken, 1, "Abcdefghijklmnop", 0) == 0);
}

TEST_CASE("unitgame: a single-player logon is checked for name, language, arena flags and class") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(1, "LogonSorc");
    REQUIRE(tP.Ok());
    NoBnetService tNoBnet;
    D2GSMsg67GameLogonSPStrc tFirst = Logon("Newsorc", 1, 4, 0);
    CHECK(Srv::InitGameChecks(tP.nClientId, &tFirst) == 0);  // the id is already in a game
    // The arena flags must carry the client-update (4) or arena-level (2) bit.
    D2GSMsg67GameLogonSPStrc t = Logon("Newsorc", 1, 4, 0);
    CHECK(Srv::InitGameChecks(kNewId, &t) == 1);
    t = Logon("Newsorc", 1, 2, 0);
    CHECK(Srv::InitGameChecks(kNewId, &t) == 1);
    t = Logon("Newsorc", 1, 0x100, 0);
    CHECK(Srv::InitGameChecks(kNewId, &t) == 0);
    // Unlike IsValidChecks (< 14), the logon accepts language 14 and refuses only above it.
    t = Logon("Newsorc", 1, 4, 14);
    CHECK(Srv::InitGameChecks(kNewId, &t) == 1);
    t = Logon("Newsorc", 1, 4, 15);
    CHECK(Srv::InitGameChecks(kNewId, &t) == 0);
    t = Logon("Newsorc", 7, 4, 0);
    CHECK(Srv::InitGameChecks(kNewId, &t) == 0);
    t = Logon("LogonSorc", 1, 4, 0);
    CHECK(Srv::InitGameChecks(kNewId, &t) == 0);
    // A game name filling all 16 bytes has no terminator.
    t = Logon("Newsorc", 1, 4, 0);
    memset(t.szGameName, 'A', sizeof(t.szGameName));
    CHECK(Srv::InitGameChecks(kNewId, &t) == 0);
}

TEST_CASE("unitgame: the active-game counters count the live token slots") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    // The shared game holds one live slot; both counters scan the same table.
    const int nCount = Srv::GetActiveGameCount();
    CHECK(nCount >= 1);
    CHECK(Srv::GetActiveGameTokenCount() == nCount);
    // The first slot belongs to token 1; when that is the shared game, the lookups return it.
    if (pGame->nServerToken == 1) {
        ::SGAMEDATA * pFirst = Srv::QServerGetFirstActiveGame();
        CHECK(pFirst == pGame);
        if (pFirst) {
            LeaveCriticalSection(pFirst->lpCriticalSection);
        }
        CHECK(Srv::QServerGetFirstActiveGameSeed() == pGame->pInitSeed.nSeedLow);
    }
}
