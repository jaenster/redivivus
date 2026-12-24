// Redivivus' own code, not recovered from any Blizzard binary.
//
// PlayerMsg packets about the world around a joined fixture player: 0x5F position sync and the
// NPC dialog packets 0x13, 0x2F, 0x30 and 0x38 with a town NPC.
#include "Redivivus/Server/test/engine/d2game_player2/msg_common.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Redivivus/Server/test/engine/d2game_items/npc_fixture.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace D2GamePlayer2Msg;

namespace D2GamePlayer2Msg {
namespace {

POINT PosOf(UNIT * pUnit) {
    POINT tAt;
    D2Common::Units::GetCoords(pUnit, &tAt);
    return tAt;
}

}  // namespace
}  // namespace D2GamePlayer2Msg

TEST_CASE("d2game player: 0x5F ignores a near position, walks to a mid one and warps to a far one") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgSync");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    const POINT tAt = PosOf(pUnit);
    const uint32_t eMode = UnitGetMode(pUnit);
    // ReceiveSyncPosition: under 5 tiles away nothing happens.
    CHECK(Send(tPlayer, Pkt(0x5f).U16(tAt.x + 3).U16(tAt.y)) == kOk);
    CHECK(UnitGetMode(pUnit) == eMode);
    CHECK(PosOf(pUnit).x == tAt.x);
    // 15 to 45 tiles away the server checks the path: either it relocates the player there and sets
    // the sync_warped state, or it answers with a 0x15 reassign at the player's own position.
    tPlayer.Drain();
    const int32_t nFarX = tAt.x + 20;
    CHECK(Send(tPlayer, Pkt(0x5f).U16(nFarX).U16(tAt.y)) == kOk);
    const bool bWarped = D2Common::DATATBLS::ItemStats::StatsGetState(pUnit, UNIT_STATE_SYNC_WARPED) != 0;
    if (bWarped) {
        CHECK(PosOf(pUnit).x == nFarX);
        CHECK(PosOf(pUnit).y == tAt.y);
    } else {
        // 0x15 [op][type:1][guid:4][x:2][y:2][fade:1] (SendWarpXY).
        const std::vector<uint8_t> aWarp = FindFramedPacket(tPlayer.Drain(), 0x15, 11);
        REQUIRE(aWarp.size() == 11);
        CHECK(aWarp[1] == UNIT_PLAYER);
        CHECK(D2GamePlayersTest::ReadU32(&aWarp[2]) == UnitGetId(pUnit));
        CHECK(D2GamePlayersTest::ReadU16(&aWarp[6]) == (uint16_t)tAt.x);
        // Mark the state as a warp would, so the next step takes the walking branch either way.
        D2Common::DATATBLS::ItemStats::SetState(pUnit, UNIT_STATE_SYNC_WARPED, 1);
    }
    // While sync_warped is set (or 5 to 14 tiles away) the player is sent walking to the point: mode
    // walk (2) or town walk (6) as PlrModesMoveToLocation picks it for the level.
    const POINT tNow = PosOf(pUnit);
    CHECK(Send(tPlayer, Pkt(0x5f).U16(tNow.x - 20).U16(tNow.y)) == kOk);
    const uint32_t eWalk = UnitGetMode(pUnit);
    CHECK((eWalk == 2 || eWalk == 6));
    D2Common::DATATBLS::ItemStats::SetState(pUnit, UNIT_STATE_SYNC_WARPED, 0);
    if (bWarped) {
        D2Game::UNIT::SUnit::RelocateUnit(tPlayer.pGame, pUnit, nullptr, tAt.x, tAt.y, 1, 0);
    }
    // A dead player is never synced.
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_DEAD);
    const POINT tDead = PosOf(pUnit);
    CHECK(Send(tPlayer, Pkt(0x5f).U16(tDead.x + 20).U16(tDead.y)) == kOk);
    CHECK(PosOf(pUnit).x == tDead.x);
    CHECK(UnitGetMode(pUnit) == PMODE_DEAD);
    D2Common::Units::ChangeAnimMode(pUnit, eMode);
}

TEST_CASE("d2game player: 0x13 talks to a town NPC, 0x2F and 0x30 move and end the dialog") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgNpc");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    d2game_items::Npc tAkara(d2game_items::kAkara);
    REQUIRE(tAkara.pNpc != nullptr);
    D2Game::Quests::QUESTS::OnPlayerJoinGame(tPlayer.pGame, pUnit, 0);
    // Unknown NPC guids: bad target for 0x13, 0x2F and 0x30.
    CHECK(Send(tPlayer, Pkt(0x13).U32(UNIT_MONSTER).U32(0x7fffff00)) == kBadTarget);
    CHECK(Send(tPlayer, Pkt(0x2f).U32(UNIT_MONSTER).U32(0x7fffff00)) == kBadTarget);
    CHECK(Send(tPlayer, Pkt(0x30).U32(UNIT_MONSTER).U32(0x7fffff00)) == kBadTarget);
    REQUIRE(D2Common::Collision::GetDistanceBetweenUnits(pUnit, tAkara.pNpc) <= 6);
    // InteractOrPick: within 6 tiles the NPC interaction starts and the NPC is the interacted unit.
    CHECK(Send(tPlayer, Pkt(0x13).U32(UNIT_MONSTER).U32(tAkara.Guid())) == kOk);
    CHECK(D2Game::UNIT::SUnit::GetInteractedNpc(tPlayer.pGame, pUnit) == tAkara.pNpc);
    // [op][unit type][npc guid]: 0x2F moves the dialog on (within 10 tiles), 0x30 ends it.
    CHECK(Send(tPlayer, Pkt(0x2f).U32(UNIT_MONSTER).U32(tAkara.Guid())) == kOk);
    CHECK(Send(tPlayer, Pkt(0x30).U32(UNIT_MONSTER).U32(tAkara.Guid())) == kOk);
    // 0x38 [op][menu][npc guid][param]: an unknown NPC is a bad target before UseMenu runs.
    CHECK(Send(tPlayer, Pkt(0x38).U32(1).U32(0x7fffff00).U32(0)) == kBadTarget);
    tAkara.Close(pUnit);
}
