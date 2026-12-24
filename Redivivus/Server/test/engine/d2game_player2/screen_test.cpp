// Redivivus' own code, not recovered from any Blizzard binary.
//
// The party screen actions d2game_players/player_social_test.cpp leaves out: the hardcore corpse loot
// permission, hostility spreading over the target's party, the 60 s hostile delay, leaving the own
// party on declaring a member hostile, the empty dispatch slots and CheckUnitsCanSeeEachOther.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Player/PlayerScreen.h"
#include "Source/D2Game/Unit/PlayerList.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"
#include "Source/D2Headers/D2OriginalLimits.h"

#include <algorithm>
#include <vector>

using namespace D2GamePlayersTest;

namespace {

namespace Screen = D2Game::PLAYER::PlayerScreen;
namespace PlayerList = D2Game::UNIT::PlayerList;

// SendPlayerEvent's 0x5a packet (001f69c3): type 7, the colour of the event code, the GUID, the code.
std::vector<uint8_t> Event(uint8_t nColor, uint32_t nGuid, uint8_t nCode) {
    std::vector<uint8_t> a = {0x5a, 0x07, nColor};
    for (int i = 0; i < 4; i++) {
        a.push_back((uint8_t)(nGuid >> (8 * i)));
    }
    a.push_back(nCode);
    a.resize(40, 0);
    return a;
}

bool Has(const std::vector<uint8_t> & aStream, const std::vector<uint8_t> & aPart) {
    return std::search(aStream.begin(), aStream.end(), aPart.begin(), aPart.end()) != aStream.end();
}

void Level(TestPlayer & t, int32_t n) {
    D2Common::Stats::StatsEx::SetUnitStat(t.pUnit, STATS_LEVEL, n, 0);
}

uint16_t PartyOf(TestPlayer & t) {
    return D2Game::UNIT::SUnit::GetPartyId(t.pUnit);
}

// pUnit invites pOther and pOther accepts (actions 6 and 8).
void Join(TestPlayer & tUnit, TestPlayer & tOther) {
    int nError = 0;
    Screen::PartyScreenSendPartyInvite(tUnit.pGame, tUnit.pUnit, tOther.pUnit, 0, &nError);
    Screen::PartyScreenAcceptPartyInvite(tUnit.pGame, tOther.pUnit, tUnit.pUnit, 0, &nError);
}

void Leave(TestPlayer & t) {
    if (PartyOf(t) != 0xffff) {
        int nError = 0;
        Screen::PartyScreenLeaveParty(t.pGame, t.pUnit, nullptr, 0, &nError);
    }
}

}  // namespace

// 001f5fc3: only for a hardcore character (file flag 4): relation bit 1 follows the state, and the
// target hears event 1/10 (colour 4/9) from a male class, 2/11 from the amazon, sorceress and assassin
// (classes 0, 1 and 6).
TEST_CASE("d2game player: a hardcore player sets the corpse loot permission") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(4, "LootA");
    TestPlayer tF(1, "LootF");
    TestPlayer tB(3, "LootB");
    REQUIRE(tA.Ok());
    REQUIRE(tF.Ok());
    REQUIRE(tB.Ok());
    const uint32_t nA = UnitGetId(tA.pUnit);
    const uint32_t nF = UnitGetId(tF.pUnit);
    int nError = 0;
    tB.Drain();
    // Softcore: nothing.
    REQUIRE(D2Game::GAME::Clients::ClientTestFlag(tA.pClient, SAVE_FLAG_HARDCORE) == 0);
    Screen::PartyScreenSetCorpseLootPermission(tA.pGame, tA.pUnit, tB.pUnit, 1, &nError);
    CHECK(PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 1) == 0);
    CHECK(tB.Drain().empty());
    const uint32_t nStatusA = D2Game::GAME::Clients::GetCharacterStatus(tA.pClient);
    const uint32_t nStatusF = D2Game::GAME::Clients::GetCharacterStatus(tF.pClient);
    D2Game::GAME::Clients::SetFileFlags(tA.pClient, (int16_t)(nStatusA | 4));
    D2Game::GAME::Clients::SetFileFlags(tF.pClient, (int16_t)(nStatusF | 4));
    Screen::PartyScreenSetCorpseLootPermission(tA.pGame, tA.pUnit, tB.pUnit, 1, &nError);
    CHECK(PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 1) != 0);
    CHECK(Has(tB.Drain(), Event(4, nA, 1)));
    Screen::PartyScreenSetCorpseLootPermission(tA.pGame, tA.pUnit, tB.pUnit, 0, &nError);
    CHECK(PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 1) == 0);
    CHECK(Has(tB.Drain(), Event(9, nA, 10)));
    Screen::PartyScreenSetCorpseLootPermission(tF.pGame, tF.pUnit, tB.pUnit, 1, &nError);
    CHECK(Has(tB.Drain(), Event(4, nF, 2)));
    // Through the 0x5d dispatcher, action 1.
    CHECK(Screen::PartyScreenDispatchAction(tF.pGame, tF.pUnit, 1, UnitGetId(tB.pUnit), 0) == 0);
    CHECK(PlayerList::GetFlagsMasked(tF.pUnit, tB.pUnit, 1) == 0);
    CHECK(Has(tB.Drain(), Event(9, nF, 11)));
    CHECK(nError == 0);
    D2Game::GAME::Clients::SetFileFlags(tA.pClient, (int16_t)nStatusA);
    D2Game::GAME::Clients::SetFileFlags(tF.pClient, (int16_t)nStatusF);
}

// sPartyScreenSetHostileWithParty: a target in a party makes every member of level 9 or more hostile
// (PartyScreenSetHostileForPlayer, 001f6c79), each hearing event 3 (colour 8); a member below level 9
// is skipped.
TEST_CASE("d2game player: declaring a party member hostile declares the whole party") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(0, "HostPA");
    TestPlayer tB(1, "HostPB");
    TestPlayer tC(2, "HostPC");
    TestPlayer tD(3, "HostPD");
    REQUIRE(tA.Ok());
    REQUIRE(tB.Ok());
    REQUIRE(tC.Ok());
    REQUIRE(tD.Ok());
    for (TestPlayer * p : {&tA, &tB, &tC}) {
        Level(*p, 9);
    }
    Join(tB, tC);
    Join(tB, tD);
    REQUIRE(PartyOf(tB) != 0xffff);
    REQUIRE(PartyOf(tC) == PartyOf(tB));
    REQUIRE(PartyOf(tD) == PartyOf(tB));
    tC.Drain();
    tD.Drain();
    int nError = 0;
    Screen::PartyScreenToggleHostile(tA.pGame, tA.pUnit, tB.pUnit, 1, &nError);
    CHECK(nError == 0);
    CHECK(PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 8) != 0);
    CHECK(PlayerList::GetFlagsMasked(tA.pUnit, tC.pUnit, 8) != 0);
    CHECK(PlayerList::GetFlagsMasked(tC.pUnit, tA.pUnit, 8) != 0);
    CHECK(Has(tC.Drain(), Event(8, UnitGetId(tA.pUnit), 3)));
    // D is level 1.
    CHECK(PlayerList::GetFlagsMasked(tA.pUnit, tD.pUnit, 8) == 0);
    CHECK(!Has(tD.Drain(), Event(8, UnitGetId(tA.pUnit), 3)));
    for (TestPlayer * p : {&tB, &tC}) {
        PlayerList::SetHostileDelay(tA.pUnit, p->pUnit, 0);
        Screen::PartyScreenToggleHostile(tA.pGame, tA.pUnit, p->pUnit, 0, &nError);
        Screen::PartyScreenToggleHostile(tA.pGame, p->pUnit, tA.pUnit, 0, &nError);
    }
    Leave(tB);
    Leave(tC);
    Leave(tD);
}

// PartyScreenToggleHostile sets a 60000 ms hostile delay; asking again inside it answers 0x5a event
// 0x10 and leaves the relation as it is.
TEST_CASE("d2game player: hostility again within a minute is refused with event 0x10") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(0, "DelayA");
    TestPlayer tB(1, "DelayB");
    REQUIRE(tA.Ok());
    REQUIRE(tB.Ok());
    Level(tA, 9);
    Level(tB, 9);
    int nError = 0;
    const uint32_t nBefore = GetTickCount();
    Screen::PartyScreenToggleHostile(tA.pGame, tA.pUnit, tB.pUnit, 1, &nError);
    REQUIRE(PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 8) != 0);
    const uint32_t nDelay = PlayerList::GetHostileDelay(tA.pUnit, tB.pUnit);
    CHECK(nDelay - nBefore >= 60000u);
    CHECK(nDelay - nBefore <= 60000u + (GetTickCount() - nBefore));
    Screen::PartyScreenToggleHostile(tA.pGame, tA.pUnit, tB.pUnit, 0, &nError);
    REQUIRE(PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 8) == 0);
    tA.Drain();
    Screen::PartyScreenToggleHostile(tA.pGame, tA.pUnit, tB.pUnit, 1, &nError);
    CHECK(PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 8) == 0);
    std::vector<uint8_t> aRefused = {0x5a, 0x10};
    CHECK(Has(tA.Drain(), aRefused));
    Screen::PartyScreenToggleHostile(tA.pGame, tB.pUnit, tA.pUnit, 0, &nError);
}

// Declaring hostility on a member of one's own party also leaves that party (PartyScreenLeaveParty);
// a party of two is gone.
TEST_CASE("d2game player: declaring the own party member hostile leaves the party") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(0, "OwnPA");
    TestPlayer tB(4, "OwnPB");
    REQUIRE(tA.Ok());
    REQUIRE(tB.Ok());
    Level(tA, 9);
    Level(tB, 9);
    Join(tA, tB);
    REQUIRE(PartyOf(tA) != 0xffff);
    int nError = 0;
    Screen::PartyScreenToggleHostile(tA.pGame, tA.pUnit, tB.pUnit, 1, &nError);
    CHECK(PlayerList::GetFlagsMasked(tB.pUnit, tA.pUnit, 8) != 0);
    CHECK(PartyOf(tA) == 0xffff);
    CHECK(PartyOf(tB) == 0xffff);
    PlayerList::SetHostileDelay(tA.pUnit, tB.pUnit, 0);
    Screen::PartyScreenToggleHostile(tA.pGame, tA.pUnit, tB.pUnit, 0, &nError);
    Screen::PartyScreenToggleHostile(tA.pGame, tB.pUnit, tA.pUnit, 0, &nError);
}

// The dispatcher's slots 0 and 5 are empty: OK without effect. CheckUnitsCanSeeEachOther: two players
// see each other unless hostile (relation bit 8); a null first unit sees nothing.
TEST_CASE("d2game player: empty party actions and players seeing each other") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(0, "SeeA");
    TestPlayer tB(1, "SeeB");
    REQUIRE(tA.Ok());
    REQUIRE(tB.Ok());
    tB.Drain();
    for (int nAction : {0, 5}) {
        CHECK(Screen::PartyScreenDispatchAction(tA.pGame, tA.pUnit, nAction, UnitGetId(tB.pUnit), 1) == 0);
    }
    CHECK(PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 0xff) == 0);
    CHECK(Screen::CheckUnitsCanSeeEachOther(0, tA.pUnit, tB.pUnit) == 1);
    CHECK(Screen::CheckUnitsCanSeeEachOther(0, nullptr, tB.pUnit) == 0);
    Level(tA, 9);
    Level(tB, 9);
    int nError = 0;
    Screen::PartyScreenToggleHostile(tA.pGame, tA.pUnit, tB.pUnit, 1, &nError);
    CHECK(Screen::CheckUnitsCanSeeEachOther(0, tA.pUnit, tB.pUnit) == 0);
    CHECK(Screen::CheckUnitsCanSeeEachOther(0, tB.pUnit, tA.pUnit) == 0);
    PlayerList::SetHostileDelay(tA.pUnit, tB.pUnit, 0);
    Screen::PartyScreenToggleHostile(tA.pGame, tA.pUnit, tB.pUnit, 0, &nError);
    Screen::PartyScreenToggleHostile(tA.pGame, tB.pUnit, tA.pUnit, 0, &nError);
    CHECK(Screen::CheckUnitsCanSeeEachOther(0, tA.pUnit, tB.pUnit) == 1);
}
