// Redivivus' own code, not recovered from any Blizzard binary.
//
// Server packets of D2Game Game/SCmd.cpp no other case sends: the 0x83/0x88 text-and-data
// packets, the 0xa6 data-table update, the 0xae warden packet and the 0x16 nearby-players packet
// (with Clients CollectNearbyUnitPositions, which fills it), byte for byte as the client receives them.
#include "Redivivus/Server/test/engine/d2game_units4/u4_world.h"

#include "Source/D2Game/Game/SCmd.h"

#include <string.h>

using namespace units4;

namespace units4_scmd {
namespace SCmd = D2Game::GAME::SCmd;
}  // namespace units4_scmd

using namespace units4_scmd;

TEST_CASE("units4: the 0x83 and 0x88 packets carry text, flag, length, parameter and the data") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(0, "U4Text");
    REQUIRE(tP.Ok());
    tP.Drain();
    // 0053dc20 / 0053dd20: [id][text\0 at 1][flag u16 at 5][len u16 at 7][param u16 at 9][data at 0xb],
    // queued as len + 0xb bytes (the text is copied unbounded and must fit the 4 bytes before the flag).
    char szText[] = "abc";
    const uint8_t aData[5] = {9, 8, 7, 6, 5};
    SCmd::SendUnknown1(tP.pClient, szText, 5, 0x1234, 0x5678, (void *)aData);
    std::vector<uint8_t> a = tP.Drain();
    REQUIRE(a.size() == 5 + 0xb);
    CHECK(a[0] == 0x83);
    CHECK(memcmp(&a[1], "abc", 4) == 0);
    CHECK(ReadU16(&a[5]) == 0x1234);
    CHECK(ReadU16(&a[7]) == 5);
    CHECK(ReadU16(&a[9]) == 0x5678);
    CHECK(memcmp(&a[0xb], aData, 5) == 0);

    SCmd::SendUnknown3(tP.pClient, szText, 2, 1, 2, (void *)aData);
    a = tP.Drain();
    REQUIRE(a.size() == 2 + 0xb);
    CHECK(a[0] == 0x88);
    CHECK(ReadU16(&a[7]) == 2);
    CHECK(a[0xb] == 9);
    CHECK(a[0xc] == 8);
}

TEST_CASE("units4: the 0xa6 data-table update and the 0xae warden packet frame their payloads") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(0, "U4Tables");
    REQUIRE(tP.Ok());
    tP.Drain();
    // SendDataTableUpdate 0053e1c0: [0xa6][flag][size u16 = payload + 6][runes size u16][payload].
    const uint8_t aStream[7] = {1, 2, 3, 4, 5, 6, 7};
    SCmd::SendDataTableUpdate(tP.pClient, true, 0x321, sizeof(aStream), (void *)aStream);
    std::vector<uint8_t> a = tP.Drain();
    REQUIRE(a.size() == sizeof(aStream) + 6);
    CHECK(a[0] == 0xa6);
    CHECK(a[1] == 1);
    CHECK(ReadU16(&a[2]) == sizeof(aStream) + 6);
    CHECK(ReadU16(&a[4]) == 0x321);
    CHECK(memcmp(&a[6], aStream, sizeof(aStream)) == 0);

    // SendWardenData: [0xae][size u16][data], data + 3 bytes, returns 1 up to 0x1fd bytes.
    const uint8_t aWarden[4] = {0xde, 0xad, 0xbe, 0xef};
    CHECK(SCmd::SendWardenData(tP.pClient, (void *)aWarden, sizeof(aWarden)) == 1);
    a = tP.Drain();
    REQUIRE(a.size() == sizeof(aWarden) + 3);
    CHECK(a[0] == 0xae);
    CHECK(ReadU16(&a[1]) == sizeof(aWarden));
    CHECK(memcmp(&a[3], aWarden, sizeof(aWarden)) == 0);
}

TEST_CASE("units4: the 0x16 nearby-players packet lists the nearest players first") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(2, "U4NearA");
    REQUIRE(tA.Ok());
    TestPlayer tB(3, "U4NearB", tA);
    REQUIRE(tB.Ok());
    REQUIRE(tA.pClient->pRoom != nullptr);

    // An empty buffer sends nothing (0053e130 returns on count 0).
    tA.Drain();
    tA.pClient->nPacketBuffer.nCount = 0;
    SCmd::SendNearbyUnitPositionPacket(tA.pClient);
    CHECK(tA.Drain().empty());

    // CollectNearbyUnitPositions keeps the players of the adjacent rooms in a list sorted by Manhattan
    // distance, the player itself first at distance 0. Its writer (sPopulateVisibilityPacketBuffer
    // 00537ee0) loops while the NEXT node's link is non-zero (00537fbc), so the last node of the
    // list is never written: with two players only the nearest goes out (ORIGINAL).
    D2Game::GAME::Clients::CollectNearbyUnitPositions(tA.pClient, 55);
    const uint32_t nCount = tA.pClient->nPacketBuffer.nCount;
    REQUIRE(nCount == 1);
    // The packet is written straight into the client's current dispatch list, which the server's
    // caller (sSendNearbyUnitPositions) checks exists: a 6-byte packet queued first opens one.
    SCmd::SendCmdByteInt(tA.pClient, 0x76, 1, 2);
    SCmd::SendNearbyUnitPositionPacket(tA.pClient);
    std::vector<uint8_t> aAll = tA.Drain();
    REQUIRE(aAll.size() > 6);
    std::vector<uint8_t> a(aAll.begin() + 6, aAll.end());
    // 0053e130 declares count * 9 + 0xd bytes - one 9-byte record more than it writes (ORIGINAL).
    const uint32_t nDeclared = nCount * 9 + 0xd;
    REQUIRE(a.size() == nDeclared);
    CHECK(a[0] == 0x16);
    CHECK(ReadU16(&a[1]) == nDeclared);
    CHECK(a[3] == nCount);
    POINT tAt;
    D2Common::Units::GetCoords(tA.pUnit, &tAt);
    CHECK(a[4] == UNIT_PLAYER);
    CHECK(ReadU32(&a[5]) == tA.pUnit->nUnitGUID);
    CHECK(ReadU16(&a[9]) == tAt.x);
    CHECK(ReadU16(&a[11]) == tAt.y);
    tA.pClient->nPacketBuffer.nCount = 0;
}
