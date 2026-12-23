// Redivivus' own code, not recovered from any Blizzard binary.
//
// Client-to-server packets as the game server receives them (PlayerMsg's dispatcher
// HandleIncomingPacketAfterClientCheck, 1.14d mac 0020527c, and the handlers it calls), sent by a
// player of the fixture (player_fixture.h). The packet sizes are docs/packets.md's client table.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/SCLIENT.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Unit.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <initializer_list>

using namespace D2GamePlayersTest;

namespace {

namespace StatsEx = D2Common::Stats::StatsEx;

int32_t Send(TestPlayer & tPlayer, std::initializer_list<int> aBytes, uint32_t nSize = 0) {
    char aPacket[64];
    memset(aPacket, 0, sizeof(aPacket));
    size_t n = 0;
    for (int b : aBytes) {
        aPacket[n++] = (char)b;
    }
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(
        tPlayer.pGame, tPlayer.pUnit, aPacket, nSize ? nSize : (uint32_t)n);
}

int32_t SendSized(TestPlayer & tPlayer, uint8_t nOpcode, uint32_t nSize) {
    char aPacket[64];
    memset(aPacket, 0, sizeof(aPacket));
    aPacket[0] = (char)nOpcode;
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(tPlayer.pGame, tPlayer.pUnit, aPacket, nSize);
}

int32_t Stat(UNIT * pUnit, eD2UnitStat eStat) {
    return StatsEx::GetUnitStat(pUnit, eStat, 0);
}

constexpr int32_t kOk = 0;
constexpr int32_t kBadData = 2;
constexpr int32_t kBadParams = 3;

}  // namespace

TEST_CASE("d2game players: the dispatcher refuses opcodes without a handler") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestMsgOps");
    REQUIRE(tPlayer.Ok());
    // Opcode 0 and >= 0x67 are refused before the table; the table has no handler at these slots.
    CHECK(SendSized(tPlayer, 0x00, 1) == kBadParams);
    CHECK(SendSized(tPlayer, 0x67, 1) == kBadParams);
    CHECK(SendSized(tPlayer, 0xff, 1) == kBadParams);
    for (int nOpcode : {0x2b, 0x4a, 0x4e, 0x55, 0x56, 0x57, 0x5a, 0x5b, 0x5c, 0x64, 0x65}) {
        INFO("opcode " << nOpcode);
        CHECK(SendSized(tPlayer, (uint8_t)nOpcode, 1) == kBadParams);
    }
    // The stubs: 0x2c, 0x2d, 0x39, 0x45 and 0x52 answer bad params, 0x2e, 0x42, 0x43 and 0x66 ok.
    for (int nOpcode : {0x2c, 0x2d, 0x39, 0x45, 0x52}) {
        INFO("opcode " << nOpcode);
        CHECK(SendSized(tPlayer, (uint8_t)nOpcode, 1) == kBadParams);
    }
    for (int nOpcode : {0x2e, 0x42, 0x43, 0x66}) {
        INFO("opcode " << nOpcode);
        CHECK(SendSized(tPlayer, (uint8_t)nOpcode, 1) == kOk);
    }
}

TEST_CASE("d2game players: every sized client packet of the wrong size is refused") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestMsgSize");
    REQUIRE(tPlayer.Ok());
    // Each handler's first test is its size (docs/packets.md, client sizes); one byte more is refused
    // with SERVERSTATUS_BAD_PARAMS before the packet is read.
    struct Sized {
        uint8_t nOpcode;
        uint32_t nSize;
    };
    const Sized aSized[] = {
        {0x12, 1},  {0x13, 9},  {0x16, 13}, {0x17, 5},  {0x18, 17}, {0x19, 5},  {0x1a, 9},  {0x1b, 9},
        {0x1c, 3},  {0x1d, 9},  {0x1e, 9},  {0x1f, 17}, {0x20, 13}, {0x21, 9},  {0x22, 5},  {0x23, 9},
        {0x24, 5},  {0x25, 9},  {0x26, 13}, {0x27, 9},  {0x28, 9},  {0x29, 9},  {0x2a, 9},  {0x2f, 9},
        {0x30, 9},  {0x31, 9},  {0x32, 17}, {0x33, 17}, {0x34, 5},  {0x35, 17}, {0x36, 9},  {0x37, 5},
        {0x38, 13}, {0x3a, 3},  {0x3b, 3},  {0x3c, 9},  {0x3d, 5},  {0x3e, 5},  {0x3f, 3},  {0x40, 1},
        {0x44, 17}, {0x46, 13}, {0x47, 13}, {0x48, 1},  {0x49, 9},  {0x4b, 9},  {0x4c, 5},  {0x4d, 3},
        {0x4f, 7},  {0x50, 9},  {0x51, 9},  {0x53, 1},  {0x54, 1},  {0x58, 3},  {0x59, 17}, {0x5d, 7},
        {0x5e, 6},  {0x5f, 5},  {0x60, 1},  {0x61, 3},  {0x62, 5},  {0x63, 5},
    };
    for (const Sized & t : aSized) {
        INFO("opcode " << (int)t.nOpcode);
        CHECK(SendSized(tPlayer, t.nOpcode, t.nSize + 1) == kBadParams);
    }
}

TEST_CASE("d2game players: 0x3A spends stat points one at a time or with a repeat count") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestMsgStat");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    // Without points PlayerAssignStatPoint (SUnitMsg) fails: bad data.
    CHECK(Stat(pUnit, UNITSTAT_statpts) == 0);
    CHECK(Send(tPlayer, {0x3a, 0x00, 0x00}) == kBadData);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_statpts, 10, 0);
    // Stat 0 strength, 1 energy, 2 dexterity, 3 vitality (PlayerAssignStatPoint's switch).
    CHECK(Send(tPlayer, {0x3a, 0x00, 0x00}) == kOk);
    CHECK(Stat(pUnit, UNITSTAT_strength) == 11);
    CHECK(Stat(pUnit, UNITSTAT_statpts) == 9);
    // The high byte is a repeat count less one: three points into dexterity.
    CHECK(Send(tPlayer, {0x3a, 0x02, 0x02}) == kOk);
    CHECK(Stat(pUnit, UNITSTAT_dexterity) == 28);
    CHECK(Stat(pUnit, UNITSTAT_statpts) == 6);
    // Sorceress, CharStats.txt: two life per vitality and two mana per energy, 1 stamina per vitality.
    const int32_t nMaxHp = Stat(pUnit, UNITSTAT_maxhp);
    const int32_t nMaxMana = Stat(pUnit, UNITSTAT_maxmana);
    const int32_t nMaxStamina = Stat(pUnit, UNITSTAT_maxstamina);
    CHECK(Send(tPlayer, {0x3a, 0x03, 0x00}) == kOk);
    CHECK(Stat(pUnit, UNITSTAT_vitality) == 11);
    CHECK(Stat(pUnit, UNITSTAT_maxhp) == nMaxHp + (2 << 8));
    CHECK(Stat(pUnit, UNITSTAT_maxstamina) == nMaxStamina + (1 << 8));
    CHECK(Send(tPlayer, {0x3a, 0x01, 0x00}) == kOk);
    CHECK(Stat(pUnit, UNITSTAT_energy) == 36);
    CHECK(Stat(pUnit, UNITSTAT_maxmana) == nMaxMana + (2 << 8));
    CHECK(Stat(pUnit, UNITSTAT_statpts) == 4);
    // Stat ids 4..15 pass the range test but assign nothing: bad data. 16 and up: bad params.
    CHECK(Send(tPlayer, {0x3a, 0x04, 0x00}) == kBadData);
    CHECK(Send(tPlayer, {0x3a, 0x10, 0x00}) == kBadParams);
    // A repeat larger than the points left spends them all, then fails.
    CHECK(Send(tPlayer, {0x3a, 0x00, 0x09}) == kBadData);
    CHECK(Stat(pUnit, UNITSTAT_statpts) == 0);
    CHECK(Stat(pUnit, UNITSTAT_strength) == 15);
}

TEST_CASE("d2game players: 0x3B raises a skill only with a point and its requirements") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestMsgSkill");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    // Skills.txt: Fire Bolt is 36, a level 1 sorceress skill; Frozen Orb is 64, required level 30.
    CHECK(D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)36) != nullptr);  // the CharStats start skill
    StatsEx::SetUnitStat(pUnit, UNITSTAT_newskills, 2, 0);
    CHECK(Send(tPlayer, {0x3b, 37, 0}) == kOk);  // Warmth (37), level 1
    D2SkillStrc * pWarmth = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)37);
    REQUIRE(pWarmth != nullptr);
    CHECK(D2Common::Skills::GetSkillLevel(pUnit, pWarmth, 0) == 1);
    CHECK(Stat(pUnit, UNITSTAT_newskills) == 1);
    CHECK(Send(tPlayer, {0x3b, 64, 0}) != kOk);
    CHECK(D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)64) == nullptr);
    CHECK(Stat(pUnit, UNITSTAT_newskills) == 1);
    // Another class's skill (Amazon's Magic Arrow, 6) is refused.
    CHECK(Send(tPlayer, {0x3b, 6, 0}) != kOk);
    CHECK(D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)6) == nullptr);
}

TEST_CASE("d2game players: 0x3C selects an owned skill on the hand bit 31 names") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestMsgSelect");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    D2UnitDataPlayerStrc * pData = D2Common::Units::UnitGetPlayerInfo(pUnit);
    REQUIRE(pData != nullptr);
    // Fire Bolt (36) on the right hand (bit 31 clear), owner -1.
    CHECK(Send(tPlayer, {0x3c, 36, 0, 0, 0x00, 0xff, 0xff, 0xff, 0xff}) == kOk);
    CHECK(pData->eRightSkillId == 36);
    // Fire Bolt on the left hand (bit 31 set).
    CHECK(Send(tPlayer, {0x3c, 36, 0, 0, 0x80, 0xff, 0xff, 0xff, 0xff}) == kOk);
    CHECK(pData->eLeftSkillId == 36);
    // An unowned skill (Frozen Orb, 64) leaves both hands alone.
    CHECK(Send(tPlayer, {0x3c, 64, 0, 0, 0x00, 0xff, 0xff, 0xff, 0xff}) != kOk);
    CHECK(pData->eRightSkillId == 36);
}

TEST_CASE("d2game players: 0x51 binds an owned skill to a hotkey slot 0 to 15") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestMsgHotkey");
    REQUIRE(tPlayer.Ok());
    // [op][skill:15 | hand:1 | slot:16][item guid]: Fire Bolt (36), left hand, slot 3.
    CHECK(Send(tPlayer, {0x51, 36, 0x80, 3, 0, 0xff, 0xff, 0xff, 0xff}) == kOk);
    int nSkill = 0;
    uint32_t nHand = 0;
    int nItem = 0;
    D2Game::GAME::Clients::GetHotKey(tPlayer.pClient, 3, &nSkill, &nHand, &nItem);
    CHECK(nSkill == 36);
    CHECK(nHand == 1);
    CHECK(nItem == -1);
    // Slot 16 is past the 16 hotkeys; an unowned skill (64) is refused.
    CHECK(Send(tPlayer, {0x51, 36, 0x00, 16, 0, 0xff, 0xff, 0xff, 0xff}) == kBadParams);
    CHECK(Send(tPlayer, {0x51, 64, 0x00, 4, 0, 0xff, 0xff, 0xff, 0xff}) == kBadParams);
}

TEST_CASE("d2game players: 0x53 and 0x54 switch between walk and run") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "TestMsgRun");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    const uint32_t eMode = UnitGetMode(pUnit);
    // Only a walking player (mode 2) with stamina starts running (mode 3); only a runner stops.
    CHECK(Send(tPlayer, {0x53}) == kOk);
    CHECK(UnitGetMode(pUnit) == eMode);
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_WALK);
    CHECK(Send(tPlayer, {0x53}) == kOk);
    CHECK(UnitGetMode(pUnit) == PMODE_RUN);
    CHECK(Send(tPlayer, {0x54}) == kOk);
    CHECK(UnitGetMode(pUnit) == PMODE_WALK);
    CHECK(Send(tPlayer, {0x54}) == kOk);
    CHECK(UnitGetMode(pUnit) == PMODE_WALK);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_stamina, 0, 0);
    CHECK(Send(tPlayer, {0x53}) == kOk);
    CHECK(UnitGetMode(pUnit) == PMODE_WALK);
    D2Common::Units::ChangeAnimMode(pUnit, eMode);
}

TEST_CASE("d2game players: 0x3F plays only the emotes 0x19 to 0x20") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "TestMsgEmote");
    REQUIRE(tPlayer.Ok());
    // ReceivePlayEmote: an emote attaches a sound event, which sets unit flag bit 10; while it is
    // pending the next emote is refused with SERVERSTATUS_BAD_TARGET. Ids outside 0x19..0x20 are
    // ignored and ok.
    CHECK(Send(tPlayer, {0x3f, 0x19, 0x00}) == kOk);
    CHECK(Send(tPlayer, {0x3f, 0x20, 0x00}) == 1);
    CHECK(Send(tPlayer, {0x3f, 0x05, 0x00}) == kOk);
    CHECK(Send(tPlayer, {0x3f, 0x21, 0x00}) == kOk);
}

TEST_CASE("d2game players: 0x50 drops gold from the inventory onto the ground") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "TestMsgGold");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    const uint32_t nGuid = UnitGetId(pUnit);
    const std::vector<uint32_t> aItems = UnitGuids(tPlayer.pGame, UNIT_ITEM);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_gold, 100, 0);
    // [op][player guid][amount]: more than carried fails, 40 of 100 leaves 60.
    CHECK(Send(tPlayer, {0x50, (int)(nGuid & 0xff), (int)((nGuid >> 8) & 0xff), (int)((nGuid >> 16) & 0xff), (int)(nGuid >> 24), 0xe8, 0x03, 0, 0}) == kBadParams);
    CHECK(Stat(pUnit, UNITSTAT_gold) == 100);
    CHECK(Send(tPlayer, {0x50, (int)(nGuid & 0xff), (int)((nGuid >> 8) & 0xff), (int)((nGuid >> 16) & 0xff), (int)(nGuid >> 24), 40, 0, 0, 0}) == kOk);
    CHECK(Stat(pUnit, UNITSTAT_gold) == 60);
    // One pile of 40 on the ground (SpawnGoldPiles), removed again.
    CHECK(RemoveGroundItemsExcept(tPlayer.pGame, aItems) == 1);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_gold, 0, 0);
}
