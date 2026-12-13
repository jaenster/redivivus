// Redivivus' own code, not recovered from any Blizzard binary.
//
// What the server tells a client about a player: the mode net messages of gaPlayerModeNetMsgTable
// (SendPlayerMoveOrObject for walk and run, SendUnitCast0x4d for the cast modes,
// SendPlayerStopAndAtributeUpdate for death) sent about a second player to the first one's client,
// and SendLifeManaStaminaLocationUpdate, the per-tick vitals sync that picks the 0x18, 0x95 or 0x96
// form against the client's cached D2PlayerBasicsData and adds the gold and experience deltas.
#include "Redivivus/Server/test/engine/d2game_player2/msg_common.h"

#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Source/D2Common/Skills/Skills.h"

using namespace D2GamePlayer2Msg;
using D2GamePlayersTest::FindFramedPacket;
using D2GamePlayersTest::ReadU16;
using D2GamePlayersTest::ReadU32;

namespace msg4_net {

namespace PlayerMsg = D2Game::PLAYER::PlayerMsg;

uint16_t X(D2UnitStrc * p) {
    return (uint16_t)D2Common::Units::GetXPosFromDynamicPathUnit(p);
}

uint16_t Y(D2UnitStrc * p) {
    return (uint16_t)D2Common::Units::GetYPosFromDynamicPathUnit(p);
}

}  // namespace msg4_net

using namespace msg4_net;

TEST_CASE("msg4: walk and run net messages name the mover's target or its path step") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(0, "Msg4NetA");
    REQUIRE(tA.Ok());
    TestPlayer tB(1, "Msg4NetB", tA);
    REQUIRE(tB.Ok());
    const uint32_t nB = UnitGetId(tB.pUnit);
    D2Common::Units::SetTargetUnitForPlayerOrMonster(tB.pUnit, nullptr);
    tA.Drain();
    // Table row 2 (walk): no target, so 0x0f [0f][type][guid][move mode 1][sp1 x][sp1 y][0][x][y].
    PlayerMsg::SendPlayerMoveOrObject(tA.pGame, tB.pUnit, tA.pClient, 2);
    std::vector<uint8_t> a = FindFramedPacket(tA.Drain(), 0x0f, 16);
    REQUIRE(a.size() == 16);
    CHECK(a[1] == UNIT_PLAYER);
    CHECK(ReadU32(&a[2]) == nB);
    CHECK(a[6] == 0x01);
    CHECK(ReadU16(&a[7]) == (uint16_t)D2Common::PATH::DynamicPath::GetXSP1(tB.pUnit->pPath.pDynamicPath));
    CHECK(ReadU16(&a[9]) == (uint16_t)D2Common::PATH::DynamicPath::GetYSP1(tB.pUnit->pPath.pDynamicPath));
    CHECK(a[11] == 0);
    CHECK(ReadU16(&a[12]) == X(tB.pUnit));
    CHECK(ReadU16(&a[14]) == Y(tB.pUnit));
    // Row 3 (run) moves with mode 0x17.
    PlayerMsg::SendPlayerMoveOrObject(tA.pGame, tB.pUnit, tA.pClient, 3);
    a = FindFramedPacket(tA.Drain(), 0x0f, 16);
    REQUIRE(a.size() == 16);
    CHECK(a[6] == 0x17);
    // A player's own moves are not echoed to its client.
    PlayerMsg::SendPlayerMoveOrObject(tA.pGame, tA.pUnit, tA.pClient, 2);
    CHECK(tA.Drain().empty());
    // With A as B's target (in A's view): 0x10 [10][type][guid][object mode][target type][target guid][x][y],
    // object mode 0 for walk, 0x18 for run.
    D2Common::Units::SetTargetUnitForPlayerOrMonster(tB.pUnit, tA.pUnit);
    PlayerMsg::SendPlayerMoveOrObject(tA.pGame, tB.pUnit, tA.pClient, 2);
    a = FindFramedPacket(tA.Drain(), 0x10, 16);
    REQUIRE(a.size() == 16);
    CHECK(ReadU32(&a[2]) == nB);
    CHECK(a[6] == 0x00);
    CHECK(a[7] == UNIT_PLAYER);
    CHECK(ReadU32(&a[8]) == UnitGetId(tA.pUnit));
    CHECK(ReadU16(&a[12]) == X(tB.pUnit));
    CHECK(ReadU16(&a[14]) == Y(tB.pUnit));
    PlayerMsg::SendPlayerMoveOrObject(tA.pGame, tB.pUnit, tA.pClient, 3);
    a = FindFramedPacket(tA.Drain(), 0x10, 16);
    REQUIRE(a.size() == 16);
    CHECK(a[6] == 0x18);
    D2Common::Units::SetTargetUnitForPlayerOrMonster(tB.pUnit, nullptr);
}

TEST_CASE("msg4: cast net messages carry the current skill at the target or the path step") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(0, "Msg4CastA");
    REQUIRE(tA.Ok());
    TestPlayer tB(1, "Msg4CastB", tA);
    REQUIRE(tB.Ok());
    const uint32_t nB = UnitGetId(tB.pUnit);
    D2SkillStrc * pSaved = D2Common::Units::GetCurrentSkill(tB.pUnit);
    // No current skill: nothing.
    D2Common::Units::SetCurrentSkill(tB.pUnit, nullptr);
    tA.Drain();
    PlayerMsg::SendUnitCast0x4d(tA.pGame, tB.pUnit, tA.pClient, tA.pGame);
    CHECK(tA.Drain().empty());
    // The left skill, Attack (skill 0, level 1 on a new character).
    D2SkillStrc * pAttack = D2Common::Skills::GetLeftSkill(tB.pUnit->pSkillsList);
    REQUIRE(pAttack != nullptr);
    REQUIRE(D2Common::Skills::GetSkillId(pAttack, (char *)__FILE__, __LINE__) == 0);
    D2Common::Units::SetCurrentSkill(tB.pUnit, pAttack);
    D2Common::Units::SetTargetUnitForPlayerOrMonster(tB.pUnit, nullptr);
    // No target: 0x4d [4d][type][guid][skill u32][level][x][y][unused] at B's path step.
    PlayerMsg::SendUnitCast0x4d(tA.pGame, tB.pUnit, tA.pClient, tA.pGame);
    std::vector<uint8_t> a = FindFramedPacket(tA.Drain(), 0x4d, 17);
    REQUIRE(a.size() == 17);
    CHECK(a[1] == 0);
    CHECK(ReadU32(&a[2]) == nB);
    CHECK(ReadU32(&a[6]) == 0);
    CHECK(a[10] == 1);
    CHECK(ReadU16(&a[11]) == (uint16_t)D2Common::PATH::DynamicPath::GetXSP1(tB.pUnit->pPath.pDynamicPath));
    CHECK(ReadU16(&a[13]) == (uint16_t)D2Common::PATH::DynamicPath::GetYSP1(tB.pUnit->pPath.pDynamicPath));
    // A target in the client's rooms: 0x4c [4c][type][guid][skill u16][level][target type][target guid][unused].
    D2Common::Units::SetTargetUnitForPlayerOrMonster(tB.pUnit, tA.pUnit);
    PlayerMsg::SendUnitCast0x4d(tA.pGame, tB.pUnit, tA.pClient, tA.pGame);
    a = FindFramedPacket(tA.Drain(), 0x4c, 16);
    REQUIRE(a.size() == 16);
    CHECK(ReadU32(&a[2]) == nB);
    CHECK(ReadU16(&a[6]) == 0);
    CHECK(a[8] == 1);
    CHECK(a[9] == UNIT_PLAYER);
    CHECK(ReadU32(&a[10]) == UnitGetId(tA.pUnit));
    D2Common::Units::SetTargetUnitForPlayerOrMonster(tB.pUnit, nullptr);
    D2Common::Units::SetCurrentSkill(tB.pUnit, pSaved);
}

TEST_CASE("msg4: the death net message stops the unit and gives its own client the gold lost") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(3, "Msg4StopA");
    REQUIRE(tA.Ok());
    TestPlayer tB(4, "Msg4StopB", tA);
    REQUIRE(tB.Ok());
    StatsEx::SetUnitStat(tA.pUnit, UNITSTAT_goldlost, 77, 0);
    tA.Drain();
    // About another player: only 0x0d [0d][type][guid][mode 8][x][y][hit class][life %].
    PlayerMsg::SendPlayerStopAndAtributeUpdate(tA.pGame, tB.pUnit, tA.pClient, 0);
    std::vector<uint8_t> aStream = tA.Drain();
    std::vector<uint8_t> a = FindFramedPacket(aStream, 0x0d, 13);
    REQUIRE(a.size() == 13);
    CHECK(ReadU32(&a[2]) == UnitGetId(tB.pUnit));
    CHECK(a[6] == 0x08);
    CHECK(ReadU16(&a[7]) == X(tB.pUnit));
    CHECK(ReadU16(&a[9]) == Y(tB.pUnit));
    CHECK(FindFramedPacket(aStream, 0x1d, 3).empty());
    // About its own player: also the goldlost attribute (stat 0xaf, 77 fits the byte form 0x1d).
    PlayerMsg::SendPlayerStopAndAtributeUpdate(tA.pGame, tA.pUnit, tA.pClient, 0);
    aStream = tA.Drain();
    CHECK(FindFramedPacket(aStream, 0x0d, 13).size() == 13);
    a = FindFramedPacket(aStream, 0x1d, 3);
    REQUIRE(a.size() == 3);
    CHECK(a[1] == 0xaf);
    CHECK(a[2] == 77);
}

TEST_CASE("msg4: the vitals sync picks its packet by what changed against the client's cache") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(5, "Msg4Vitals");
    REQUIRE(tA.Ok());
    D2UnitStrc * pUnit = tA.pUnit;
    D2PlayerBasicsData * pBasics = D2Game::GAME::Clients::GetPlayerBasicsData(tA.pClient);
    REQUIRE(pBasics != nullptr);
    CHECK(PlayerMsg::SendLifeManaStaminaLocationUpdate(nullptr, pUnit, 1) == 0);
    CHECK(PlayerMsg::SendLifeManaStaminaLocationUpdate(pUnit, nullptr, 1) == 0);
    // A cached regen that differs: the big form 0x18, and the cache takes every value.
    pBasics->hpRegen = 0xee;
    tA.Drain();
    CHECK(PlayerMsg::SendLifeManaStaminaLocationUpdate(pUnit, pUnit, 1) == 1);
    CHECK(FindFramedPacket(tA.Drain(), 0x18, 15).size() == 15);
    CHECK(pBasics->SkipTick == 0);
    CHECK(pBasics->x == X(pUnit));
    CHECK(pBasics->y == Y(pUnit));
    CHECK(pBasics->health == (uint16_t)(StatsEx::StatsGetCurrentStat(pUnit, UNITSTAT_hitpoints, 0) >> 8));
    // Nothing changed: no packet, the skip count goes up.
    CHECK(PlayerMsg::SendLifeManaStaminaLocationUpdate(pUnit, pUnit, 1) == 1);
    CHECK(tA.Drain().empty());
    CHECK(pBasics->SkipTick == 1);
    // Past three skips the position is compared: within a tile still nothing.
    pBasics->SkipTick = 4;
    CHECK(PlayerMsg::SendLifeManaStaminaLocationUpdate(pUnit, pUnit, 1) == 1);
    CHECK(tA.Drain().empty());
    CHECK(pBasics->SkipTick == 5);
    // Off by two tiles in x, then in y: the small form 0x96, and the skip count resets.
    pBasics->x = (uint16_t)(X(pUnit) + 2);
    CHECK(PlayerMsg::SendLifeManaStaminaLocationUpdate(pUnit, pUnit, 1) == 1);
    CHECK(FindFramedPacket(tA.Drain(), 0x96, 9).size() == 9);
    CHECK(pBasics->SkipTick == 0);
    CHECK(pBasics->x == X(pUnit));
    pBasics->SkipTick = 4;
    pBasics->y = (uint16_t)(Y(pUnit) - 3);
    CHECK(PlayerMsg::SendLifeManaStaminaLocationUpdate(pUnit, pUnit, 1) == 1);
    CHECK(FindFramedPacket(tA.Drain(), 0x96, 9).size() == 9);
    // Stamina changed: 0x96 too, whatever the skip count.
    pBasics->stamina = (uint16_t)(pBasics->stamina + 1);
    CHECK(PlayerMsg::SendLifeManaStaminaLocationUpdate(pUnit, pUnit, 1) == 1);
    CHECK(FindFramedPacket(tA.Drain(), 0x96, 9).size() == 9);
    // Mana changed: the medium form 0x95.
    pBasics->mana = (uint16_t)(pBasics->mana + 1);
    CHECK(PlayerMsg::SendLifeManaStaminaLocationUpdate(pUnit, pUnit, 1) == 1);
    CHECK(FindFramedPacket(tA.Drain(), 0x95, 13).size() == 13);
    // Gold up by 5 and experience up by 100: [19][5] and [1a][100] after the vitals.
    const uint32_t nGold = (uint32_t)StatsEx::StatsGetCurrentStat(pUnit, UNITSTAT_gold, 0);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_gold, (int32_t)(nGold + 5), 0);
    const uint32_t nExp = (uint32_t)StatsEx::StatsGetCurrentStat(pUnit, UNITSTAT_experience, 0);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_experience, (int32_t)(nExp + 100), 0);
    std::vector<uint8_t> aStream;
    CHECK(PlayerMsg::SendLifeManaStaminaLocationUpdate(pUnit, pUnit, 1) == 1);
    aStream = tA.Drain();
    std::vector<uint8_t> a = FindFramedPacket(aStream, 0x19, 2);
    REQUIRE(a.size() == 2);
    CHECK(a[1] == 5);
    a = FindFramedPacket(aStream, 0x1a, 2);
    REQUIRE(a.size() == 2);
    CHECK(a[1] == 100);
    CHECK(pBasics->gold == nGold + 5);
    CHECK(pBasics->experience == nExp + 100);
    // Unforced: a life change under 10% of the maximum is not worth a packet (returns 0).
    CHECK(PlayerMsg::SendLifeManaStaminaLocationUpdate(pUnit, pUnit, 0) == 0);
    pBasics->health = (uint16_t)(pBasics->health + 1);
    CHECK(PlayerMsg::SendLifeManaStaminaLocationUpdate(pUnit, pUnit, 0) == 0);
    CHECK(tA.Drain().empty());
}
