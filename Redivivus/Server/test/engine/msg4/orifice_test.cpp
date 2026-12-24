// Redivivus' own code, not recovered from any Blizzard binary.
//
// The 0x44 insert-item-into-object packet ([44][4 unused][object GUID][staff GUID][item id i16][pad], 17 bytes):
// ReceiveStaffInOrifice and its check sOrficeStaffCheck. The object must be within 0x32 of the player
// (sCloseEnoughToInteract); item id 2 is the plain "close" form, 3 needs the staff on the cursor,
// any other id is bad data. A passing packet goes to ObjectsMode::ReceiveItemToObject, whose id-2 arm
// answers 0x58 with ui type 1 and puts the object back in mode 0.
#include "Redivivus/Server/test/engine/d2game_player2/msg_common.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_quests_a1_fixture.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace D2GamePlayer2Msg;

namespace msg4_orifice {

int32_t Insert(TestPlayer & tPlayer, uint32_t nObject, uint32_t nStaff, uint16_t nItemId) {
    return Send(tPlayer, Pkt(0x44).U32(0).U32(nObject).U32(nStaff).U16(nItemId).U16(0));
}

}  // namespace msg4_orifice

using namespace msg4_orifice;

TEST_CASE("msg4: 0x44 checks the object's range and the item id before the object takes the item") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "Msg4Orifice");
    REQUIRE(tPlayer.Ok());
    // objects.txt row 1 (a casket), three tiles off.
    d2game_quests_a1::ScopedUnit tObject(tPlayer, 1);
    REQUIRE(tObject.Get() != nullptr);
    const uint32_t nObject = tObject.Guid();
    UNIT * pStaff = d2game_items::GroundItem("msf");
    REQUIRE(pStaff != nullptr);
    const uint32_t nStaff = UnitGetId(pStaff);
    tPlayer.Drain();
    // An object GUID nothing has: the range check's "no such unit", bad target.
    CHECK(Insert(tPlayer, 0x7fff0001, nStaff, 2) == kBadTarget);
    // Ids other than 2 and 3: bad data.
    CHECK(Insert(tPlayer, nObject, nStaff, 0) == kBadData);
    CHECK(Insert(tPlayer, nObject, nStaff, 4) == kBadData);
    // Id 3 with the staff on the ground, not on the cursor (IsItemOnCursor): bad target.
    CHECK(Insert(tPlayer, nObject, nStaff, 3) == kBadTarget);
    CHECK(D2GamePlayersTest::FindFramedPacket(tPlayer.Drain(), 0x58, 7).empty());
    // Id 2: ok, and the object answers [58][object][ui type 1][state] and drops to mode 0.
    D2Common::Units::ChangeAnimMode(tObject.Get(), OBJECT_MODE_OPERATING);
    CHECK(Insert(tPlayer, nObject, nStaff, 2) == kOk);
    const std::vector<uint8_t> aAccept = D2GamePlayersTest::FindFramedPacket(tPlayer.Drain(), 0x58, 7);
    REQUIRE(aAccept.size() == 7);
    CHECK(D2GamePlayersTest::ReadU32(&aAccept[1]) == nObject);
    CHECK(aAccept[5] == 1);
    CHECK(UnitGetMode(tObject.Get()) == OBJECT_MODE_NEUTRAL);
    d2game_items::FreeGround(pStaff);
}
