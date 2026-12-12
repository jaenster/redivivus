// Redivivus' own code, not recovered from any Blizzard binary.
//
// Two players of the fixture (player_fixture.h) in the shared game: chat and whispers (0x15, 0x14),
// the party screen (0x5D, 0x5E: invite, accept, leave, hostility, mute, squelch) and the packets the
// other player receives for each.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Game/Unit/Party.h"
#include "Source/D2Game/Unit/PlayerList.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <string.h>
#if !defined(_WIN32)
#include <sys/mman.h>
#include <unistd.h>
#endif

#include <string>

using namespace D2GamePlayersTest;

namespace {

int32_t SendRaw(TestPlayer & tPlayer, const std::vector<uint8_t> & aBytes) {
    std::vector<char> aPacket(aBytes.begin(), aBytes.end());
    aPacket.resize(aBytes.size() + 8, 0);
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(
        tPlayer.pGame, tPlayer.pUnit, aPacket.data(), (uint32_t)aBytes.size());
}

void PushU32(std::vector<uint8_t> & a, uint32_t n) {
    for (int i = 0; i < 4; i++) {
        a.push_back((uint8_t)(n >> (8 * i)));
    }
}

// [0x15][msg id][msg type][locale][message\0][target\0]
std::vector<uint8_t> ChatPacket(const char * szMessage, const char * szTarget) {
    std::vector<uint8_t> a = {0x15, 0x01, 0x00};
    a.insert(a.end(), szMessage, szMessage + strlen(szMessage) + 1);
    a.insert(a.end(), szTarget, szTarget + strlen(szTarget) + 1);
    a.push_back(0);
    return a;
}

// Where aPrefix starts in aStream, or -1.
int64_t Find(const std::vector<uint8_t> & aStream, const std::vector<uint8_t> & aPrefix) {
    for (size_t i = 0; i + aPrefix.size() <= aStream.size(); i++) {
        if (memcmp(&aStream[i], aPrefix.data(), aPrefix.size()) == 0) {
            return (int64_t)i;
        }
    }
    return -1;
}

// The 0x5A event packet SendPlayerEvent (PlayerScreen, 1.14d mac 001f69c3) builds: type 7, the colour
// of the event code, the other player's GUID, the code; 40 bytes, the names zero.
std::vector<uint8_t> PlayerEvent(uint8_t nColor, uint32_t nGuid, uint8_t nCode) {
    std::vector<uint8_t> a = {0x5a, 0x07, nColor};
    PushU32(a, nGuid);
    a.push_back(nCode);
    a.resize(40, 0);
    return a;
}

uint16_t PartyOf(D2UnitStrc * pUnit) {
    return D2Game::UNIT::SUnit::GetPartyId(pUnit);
}

}  // namespace

TEST_CASE("d2game players: public chat reaches both players as an 0x26 packet") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "ChatA");
    TestPlayer tB(4, "ChatB");
    REQUIRE(tA.Ok());
    REQUIRE(tB.Ok());
    tA.Drain();
    tB.Drain();
    CHECK(SendRaw(tA, ChatPacket("hello", "")) == 0);
    // ReceiveChatMessage (1.14d mac 00200df5) then SendChatStart: [0x26][type 1 public][language]
    // [subtype 2][guid 0][message colour 0][colour = sender level 1][name\0][message\0].
    std::vector<uint8_t> aExpected = {0x26, 0x01, 0x00, 0x02, 0, 0, 0, 0, 0x00, 0x01};
    aExpected.insert(aExpected.end(), {'C', 'h', 'a', 't', 'A', 0, 'h', 'e', 'l', 'l', 'o', 0});
    CHECK(tB.Drain() == aExpected);
    CHECK(tA.Drain() == aExpected);
}

TEST_CASE("d2game players: a whisper reaches only its target and is echoed to the sender") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "WhisA");
    TestPlayer tB(4, "WhisB");
    TestPlayer tC(0, "WhisC");
    REQUIRE(tA.Ok());
    REQUIRE(tB.Ok());
    REQUIRE(tC.Ok());
    tA.Drain();
    tB.Drain();
    tC.Drain();
    CHECK(SendRaw(tA, ChatPacket("psst", "WhisB")) == 0);
    std::vector<uint8_t> aToB = {0x26, 0x02, 0x00, 0x02, 0, 0, 0, 0, 0x00, 0x01};
    aToB.insert(aToB.end(), {'W', 'h', 'i', 's', 'A', 0, 'p', 's', 's', 't', 0});
    CHECK(tB.Drain() == aToB);
    CHECK(tC.Drain().empty());
    // The echo: type 6, the target's name, language 0, colour byte untouched by the handler (the
    // stack packet is zeroed on the hardened build, D2_HARDENED).
    const std::vector<uint8_t> aEcho = tA.Drain();
    REQUIRE(aEcho.size() == 10 + 6 + 5);
    CHECK(aEcho[0] == 0x26);
    CHECK(aEcho[1] == 0x06);
    CHECK(aEcho[2] == 0x00);
    CHECK(aEcho[3] == 0x02);
    CHECK(ReadU32(&aEcho[4]) == 0);
    CHECK(aEcho[8] == 0x00);
    CHECK(memcmp(&aEcho[10], "WhisB\0psst", 11) == 0);
}

TEST_CASE("d2game players: a whisper to a name not in the game answers event 4") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "WhisLone");
    REQUIRE(tA.Ok());
    tA.Drain();
    CHECK(SendRaw(tA, ChatPacket("anyone", "Nobody")) == 0);
    // ReceiveChatMessage: not delivered, not squelched: 0x5A type 4, colour 0, the target in szName1.
    std::vector<uint8_t> aExpected = {0x5a, 0x04, 0x00, 0, 0, 0, 0, 0x00};
    aExpected.insert(aExpected.end(), {'N', 'o', 'b', 'o', 'd', 'y'});
    aExpected.resize(40, 0);
    CHECK(tA.Drain() == aExpected);
}

TEST_CASE("d2game players: chat refuses an unterminated message and ignores an 0xFF escape") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "ChatBad");
    REQUIRE(tA.Ok());
    tA.Drain();
    // The message length plus four must stay below the packet size: bad data.
    std::vector<uint8_t> aShort = {0x15, 0x01, 0x00, 'a', 'b', 'c', 'd'};
    CHECK(SendRaw(tA, aShort) == 2);
    // A message with the 0xFF colour escape is dropped, ok.
    const char szEscaped[] = {'h', 'i', (char)0xff, 'c', '1', 0};
    CHECK(SendRaw(tA, ChatPacket(szEscaped, "")) == 0);
    CHECK(tA.Drain().empty());
}

TEST_CASE("d2game players: an overhead message sets the hover text and its unit flag") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "Overhead");
    REQUIRE(tA.Ok());
    // [0x14][unknown][language][message\0][sender\0]; ReceiveOverheadMessage takes sizes 4..0x113.
    std::vector<uint8_t> aPacket = {0x14, 0x00, 0x00, 'h', 'e', 'y', 0, 0, 0};
    CHECK(SendRaw(tA, std::vector<uint8_t>(aPacket.begin(), aPacket.begin() + 3)) == 3);
    CHECK(SendRaw(tA, aPacket) == 0);
    CHECK(tA.pUnit->pHoverText != nullptr);
    CHECK((tA.pUnit->eUnitFlags & UNITFLAG_HASTXTMSG) != 0);
}

// The sender name follows the message's terminator (1.14d 0054a315: lea eax, [packet + len + 4]).
// Written as pPacket[1].szMsg + (uint32_t)(len - 3), a one- or two-character message made the
// offset wrap: harmless with 32-bit pointers, 4 GB past the packet on a 64-bit build.
TEST_CASE("d2game players: a one- or two-character overhead message is shown") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "OverheadShort");
    REQUIRE(tA.Ok());
    CHECK(SendRaw(tA, std::vector<uint8_t>{0x14, 0x00, 0x00, 'k', 0, 0}) == 0);
    REQUIRE(tA.pUnit->pHoverText != nullptr);
    CHECK((tA.pUnit->eUnitFlags & UNITFLAG_HASTXTMSG) != 0);
    CHECK(SendRaw(tA, std::vector<uint8_t>{0x14, 0x00, 0x00, 'o', 'k', 0, 'A', 0}) == 0);
    CHECK(tA.pUnit->pHoverText != nullptr);
#if !defined(_WIN32) && UINTPTR_MAX > 0xffffffffu
    // Whatever lies 4 GB past a heap packet may be mapped, so the reads above need not fault. Here the
    // packet ends the one readable page of a reserved 4 GB range: the rest, the page the wrapped
    // offset names included, is unreadable.
    const size_t nPage = (size_t)sysconf(_SC_PAGESIZE);
    const size_t nRange = (size_t)0x100000000ull + 2 * nPage;
    char * pRange = (char *)mmap(nullptr, nRange, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
    REQUIRE(pRange != (char *)MAP_FAILED);
    REQUIRE(mprotect(pRange, nPage, PROT_READ | PROT_WRITE) == 0);
    const uint8_t aShort[] = {0x14, 0x00, 0x00, 'k', 0, 0};
    char * pPacket = pRange + nPage - sizeof(aShort);
    memcpy(pPacket, aShort, sizeof(aShort));
    CHECK(D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(tA.pGame, tA.pUnit, pPacket, sizeof(aShort)) == 0);
    munmap(pRange, nRange);
#endif
}

TEST_CASE("d2game players: an invite and its acceptance put two players in one party") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "PartyA");
    TestPlayer tB(4, "PartyB");
    REQUIRE(tA.Ok());
    REQUIRE(tB.Ok());
    const uint32_t nA = UnitGetId(tA.pUnit);
    const uint32_t nB = UnitGetId(tB.pUnit);
    CHECK(PartyOf(tA.pUnit) == 0xffff);
    tA.Drain();
    tB.Drain();
    // 0x5E action 6, invite (PartyScreenSendPartyInvite): A -> B relation 4, B -> A relation 2, and B
    // hears event 5 (colour 2) naming A.
    std::vector<uint8_t> aInvite = {0x5e, 0x06};
    PushU32(aInvite, nB);
    CHECK(SendRaw(tA, aInvite) == 0);
    CHECK(D2Game::UNIT::PlayerList::IsPartied(tA.pUnit, tB.pUnit) == 4);
    CHECK(D2Game::UNIT::PlayerList::IsPartied(tB.pUnit, tA.pUnit) == 2);
    CHECK(Find(tB.Drain(), PlayerEvent(0x02, nA, 0x05)) >= 0);
    // A second invite while one is open changes nothing.
    CHECK(SendRaw(tA, aInvite) == 0);
    CHECK(D2Game::UNIT::PlayerList::IsPartied(tA.pUnit, tB.pUnit) == 4);
    // 0x5E action 8 from B naming A (PartyScreenAcceptPartyInvite): a new party holds both, and B
    // hears event 8 (colour 2).
    std::vector<uint8_t> aAccept = {0x5e, 0x08};
    PushU32(aAccept, nA);
    CHECK(SendRaw(tB, aAccept) == 0);
    CHECK(PartyOf(tA.pUnit) != 0xffff);
    CHECK(PartyOf(tA.pUnit) == PartyOf(tB.pUnit));
    CHECK(D2Game::UNIT::Party::GetPartyIdFromUnit(tA.pGame, tA.pUnit) == (int16_t)PartyOf(tA.pUnit));
    CHECK(Find(tB.Drain(), PlayerEvent(0x02, nA, 0x08)) >= 0);
    // The party's level sum: both are level 1 and in the same level (GetPartiedUnitsLevelSum).
    CHECK(D2Game::UNIT::Party::GetPartiedUnitsLevelSum(tA.pGame, tA.pUnit) == 2);
    // 0x5E action 9, leave: A is out; a party of one is disbanded (RemoveUnitFromParty).
    std::vector<uint8_t> aLeave = {0x5e, 0x09};
    PushU32(aLeave, nA);
    CHECK(SendRaw(tA, aLeave) == 0);
    CHECK(PartyOf(tA.pUnit) == 0xffff);
    CHECK(PartyOf(tB.pUnit) == 0xffff);
}

TEST_CASE("d2game players: a cancelled invite clears both relations") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "CancelA");
    TestPlayer tB(4, "CancelB");
    REQUIRE(tA.Ok());
    REQUIRE(tB.Ok());
    const uint32_t nA = UnitGetId(tA.pUnit);
    const uint32_t nB = UnitGetId(tB.pUnit);
    std::vector<uint8_t> aInvite = {0x5e, 0x06};
    PushU32(aInvite, nB);
    CHECK(SendRaw(tA, aInvite) == 0);
    tB.Drain();
    // Action 7 (PartyScreenCancelPartyInvite): with relation 4 both go back to 0 (no party), and the
    // invitee hears event 6 (colour 9).
    std::vector<uint8_t> aCancel = {0x5e, 0x07};
    PushU32(aCancel, nB);
    CHECK(SendRaw(tA, aCancel) == 0);
    CHECK(D2Game::UNIT::PlayerList::IsPartied(tA.pUnit, tB.pUnit) == 0);
    CHECK(D2Game::UNIT::PlayerList::IsPartied(tB.pUnit, tA.pUnit) == 0);
    CHECK(Find(tB.Drain(), PlayerEvent(0x09, nA, 0x06)) >= 0);
    // An action on a GUID that is no player is ignored, ok; action 11 is bad data.
    std::vector<uint8_t> aNobody = {0x5e, 0x06};
    PushU32(aNobody, 0x7fffffff);
    CHECK(SendRaw(tA, aNobody) == 0);
    std::vector<uint8_t> aBad = {0x5e, 0x0b};
    PushU32(aBad, nB);
    CHECK(SendRaw(tA, aBad) == 2);
}

TEST_CASE("d2game players: hostility needs level 9 in town and toggles relation bit 8") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "HostA");
    TestPlayer tB(4, "HostB");
    REQUIRE(tA.Ok());
    REQUIRE(tB.Ok());
    const uint32_t nA = UnitGetId(tA.pUnit);
    const uint32_t nB = UnitGetId(tB.pUnit);
    // 0x5D [op][action][param][guid] (D2CCmdPartyParamStrc): action 4 toggles hostility (PartyScreenToggleHostile).
    std::vector<uint8_t> aHostile = {0x5d, 0x04, 1};
    PushU32(aHostile, nB);
    // Level 1 players: refused (the handler's error turns into bad params).
    CHECK(SendRaw(tA, aHostile) == 3);
    CHECK(D2Game::UNIT::PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 8) == 0);
    D2Common::Stats::StatsEx::SetUnitStat(tA.pUnit, UNITSTAT_level, 9, 0);
    D2Common::Stats::StatsEx::SetUnitStat(tB.pUnit, UNITSTAT_level, 9, 0);
    tA.Drain();
    tB.Drain();
    CHECK(SendRaw(tA, aHostile) == 0);
    CHECK(D2Game::UNIT::PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 8) != 0);
    CHECK(D2Game::UNIT::PlayerList::GetFlagsMasked(tB.pUnit, tA.pUnit, 8) != 0);
    // sPartyScreenSetHostileWithParty: B (no party) hears event 3 (colour 8) naming A.
    CHECK(Find(tB.Drain(), PlayerEvent(0x08, nA, 0x03)) >= 0);
    // Param 0 makes peace.
    std::vector<uint8_t> aPeace = {0x5d, 0x04, 0};
    PushU32(aPeace, nB);
    CHECK(SendRaw(tA, aPeace) == 0);
    CHECK(D2Game::UNIT::PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 8) == 0);
    // PartyScreenClearHostileRelation clears only A's side; B hears event 4 (colour 0).
    CHECK(Find(tB.Drain(), PlayerEvent(0x00, nA, 0x04)) >= 0);
}

TEST_CASE("d2game players: mute and squelch set relation bits 2 and 4") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "MuteA");
    TestPlayer tB(4, "MuteB");
    REQUIRE(tA.Ok());
    REQUIRE(tB.Ok());
    const uint32_t nB = UnitGetId(tB.pUnit);
    // 0x5D action 2 (PartyScreenUpdateMuteRelation) and 3 (PartyScreenUpdateSquelchRelation), param 1.
    for (uint8_t nAction : {2, 3}) {
        std::vector<uint8_t> aOn = {0x5d, nAction, 1};
        PushU32(aOn, nB);
        CHECK(SendRaw(tA, aOn) == 0);
    }
    CHECK(D2Game::UNIT::PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 2) != 0);
    CHECK(D2Game::UNIT::PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 4) != 0);
    // A squelched sender's public chat does not reach the squelcher (ChatBroadcastToClient).
    tA.Drain();
    tB.Drain();
    CHECK(SendRaw(tB, ChatPacket("hey", "")) == 0);
    CHECK(tA.Drain().empty());
    CHECK(!tB.Drain().empty());
    // A whisper to the squelcher answers event 0xD.
    CHECK(SendRaw(tB, ChatPacket("hey", "MuteA")) == 0);
    std::vector<uint8_t> aExpected = {0x5a, 0x0d, 0x00, 0, 0, 0, 0, 0x00};
    aExpected.insert(aExpected.end(), {'M', 'u', 't', 'e', 'A'});
    aExpected.resize(40, 0);
    CHECK(tB.Drain() == aExpected);
    for (uint8_t nAction : {2, 3}) {
        std::vector<uint8_t> aOff = {0x5d, nAction, 0};
        PushU32(aOff, nB);
        CHECK(SendRaw(tA, aOff) == 0);
    }
    CHECK(D2Game::UNIT::PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 2) == 0);
    CHECK(D2Game::UNIT::PlayerList::GetFlagsMasked(tA.pUnit, tB.pUnit, 4) == 0);
}
