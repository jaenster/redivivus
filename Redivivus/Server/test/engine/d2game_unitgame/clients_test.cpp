// Redivivus' own code, not recovered from any Blizzard binary.
//
// Per-client unit bookkeeping (D2Game Game/Clients.cpp): telling a client about units entering and
// leaving its rooms, the ping answer, the nearest-players list and the attached unit.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Game/Game/Clients.h"

#include <vector>

using namespace d2game_units;

namespace unitgame_clients {

namespace Clients = D2Game::GAME::Clients;
using D2GamePlayersTest::FindPacket;
using D2GamePlayersTest::ReadU16;
using D2GamePlayersTest::ReadU32;
using D2GamePlayersTest::TestPlayer;

constexpr int kSkeleton = 0;

int X(D2UnitStrc * p) {
    return D2Common::Units::GetXPosFromDynamicPathUnit(p);
}

int Y(D2UnitStrc * p) {
    return D2Common::Units::GetYPosFromDynamicPathUnit(p);
}

}  // namespace unitgame_clients

using namespace unitgame_clients;

TEST_CASE("unitgame: a unit outside the client's rooms is announced and removed on request") {
    UNITS_TEST_REQUIRE_WORLD();
    TestPlayer tP(0, "RoomAma");
    REQUIRE(tP.Ok());
    World * w = GetWorld();
    UnitScope tScope;
    ResetSeed(0xe001);
    // The player stands in the Rogue Encampment; the skeleton is in the Blood Moor, so its room is
    // not one of the client's adjacent rooms.
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX, w->nY, 1);
    REQUIRE(pMon != nullptr);
    tP.Drain();
    // InitUnitForClient announces the room a unit is moving into (GetTargetRoom: the path's next room,
    // kept only while it is a room of the unit's act); with none it sends nothing.
    Clients::InitUnitForClient(tP.pClient, pMon);
    CHECK(tP.Drain().empty());
    REQUIRE(pMon->pPath.pDynamicPath != nullptr);
    pMon->pPath.pDynamicPath->pRoomNext = w->pRoom;
    // InitUnitForClient sends the init packet when the unit's room is NOT in the adjacent list
    // (the loop runs to the end before SendInitUnitPacket): a monster is the 0xac add-monster packet,
    // [0xac][guid:4][class:2][x:2][y:2]...
    Clients::InitUnitForClient(tP.pClient, pMon);
    pMon->pPath.pDynamicPath->pRoomNext = nullptr;
    std::vector<uint8_t> a = tP.Drain();
    std::vector<uint8_t> p = FindPacket(a, 0xac, 11);
    REQUIRE(p.size() == 11);
    CHECK(ReadU32(&p[1]) == pMon->nUnitGUID);
    CHECK(ReadU16(&p[5]) == kSkeleton);
    CHECK(ReadU16(&p[7]) == (uint16_t)X(pMon));
    CHECK(ReadU16(&p[9]) == (uint16_t)Y(pMon));
    // The client's own unit is never announced to it.
    Clients::InitUnitForClient(tP.pClient, tP.pUnit);
    CHECK(tP.Drain().empty());
    // RemoveUnitForClient sends 0x0a [type:1][guid:4] (SendRemoveObject) for a unit out of its rooms.
    Clients::RemoveUnitForClient(tP.pClient, pMon);
    a = tP.Drain();
    p = FindPacket(a, 0x0a, 6);
    REQUIRE(p.size() == 6);
    CHECK(p[1] == UNIT_MONSTER);
    CHECK(ReadU32(&p[2]) == pMon->nUnitGUID);
    // A unit in the client's own room is still visible: nothing removed.
    Clients::RemoveUnitForClient(tP.pClient, tP.pUnit);
    CHECK(FindPacket(tP.Drain(), 0x0a, 6).empty());
}

TEST_CASE("unitgame: a pong records the round trip and answers with a 0x8f packet") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(1, "PingSorc");
    REQUIRE(tP.Ok());
    D2ClientStrc * pClient = tP.pClient;
    const uint32_t nSamples = pClient->tQServerExt.nHeartbeatSampleCount;
    tP.Drain();
    const int32_t nSend = (int32_t)GetTickCount() - 50;
    REQUIRE(nSamples == 0u);
    Clients::SendPongByClientId(tP.nClientId, nSend, 10, 0);
    // The host's clients are found through the QServer client table (QServerGetClientGameToken has
    // no game for them), so the pre-game branch runs: the first of up to 10 samples averages to
    // now - send tick - client tick (>= 50 - 10), and the count is bumped twice, once in the
    // averaging and once after the reply, as the decompiled body does.
    CHECK(pClient->tQServerExt.nHeartbeatSampleCount == 2u);
    CHECK(pClient->tQServerExt.qwAveragePingTicks >= 40u);
    CHECK(pClient->tQServerExt.qwAveragePingTicks < 40u + 5000u);
    CHECK((uint32_t)pClient->dwTimeOut >= (uint32_t)nSend);
    // SendHeartbeatPing: a 0x21-byte packet, opcode 0x8f, the rest zero.
    std::vector<uint8_t> p = FindPacket(tP.Drain(), 0x8f, 0x21);
    REQUIRE(p.size() == 0x21);
    CHECK(ReadU32(&p[1]) == 0u);
    // An unknown client id finds no game and sends nothing.
    Clients::SendPongByClientId(0x7fff0000u, nSend, 0, 0);
    CHECK(tP.Drain().empty());
}

TEST_CASE("unitgame: the nearest-players list starts with the client's own player") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(2, "NearNecro");
    REQUIRE(tA.Ok());
    TestPlayer tB(3, "NearPal", tA);
    REQUIRE(tB.Ok());
    D2ClientStrc * pClient = tA.pClient;
    Clients::CollectNearbyUnitPositions(pClient, 8);
    // sAddUnitToProximitySortedList keeps only players, nearest (Manhattan distance) first; the
    // client's own player is at distance 0, so it heads the 9-byte records.
    REQUIRE(pClient->nPacketBuffer.nCount >= 1u);
    CHECK(pClient->nPacketBuffer.nCount <= 8u);
    const D2ClientVisibilityEntryStrc & e = pClient->nPacketBuffer.aEntries[0];
    CHECK(e.nUnitType == UNIT_PLAYER);
    CHECK(e.nUnitGUID == tA.pUnit->nUnitGUID);
    CHECK(e.nX == (uint16_t)X(tA.pUnit));
    CHECK(e.nY == (uint16_t)Y(tA.pUnit));
    for (uint32_t i = 0; i < pClient->nPacketBuffer.nCount; i++) {
        CHECK(pClient->nPacketBuffer.aEntries[i].nUnitType == UNIT_PLAYER);
    }
}

TEST_CASE("unitgame: the attached unit is returned only while flagged and near the client") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(5, "AttachDruid");
    REQUIRE(tP.Ok());
    D2ClientStrc * pClient = tP.pClient;
    const int nFlags = pClient->fClientFlags;
    const int nType = pClient->nAttachedUnitType;
    const int nGuid = pClient->dwAttachedUnitGUID;
    pClient->fClientFlags &= ~2;
    CHECK(Clients::GetAttachedUnit(tP.pGame, pClient) == nullptr);
    pClient->fClientFlags |= 2;
    pClient->nAttachedUnitType = UNIT_PLAYER;
    pClient->dwAttachedUnitGUID = (int)tP.pUnit->nUnitGUID;
    CHECK(Clients::IsUnitNearClient(tP.pUnit, pClient) != 0);
    CHECK(Clients::GetAttachedUnit(tP.pGame, pClient) == tP.pUnit);
    CHECK((pClient->fClientFlags & 2) != 0);
    // A unit that does not exist clears the flag.
    pClient->dwAttachedUnitGUID = 0x7ffffff0;
    CHECK(Clients::GetAttachedUnit(tP.pGame, pClient) == nullptr);
    CHECK((pClient->fClientFlags & 2) == 0);
    pClient->fClientFlags = nFlags;
    pClient->nAttachedUnitType = nType;
    pClient->dwAttachedUnitGUID = nGuid;
}
