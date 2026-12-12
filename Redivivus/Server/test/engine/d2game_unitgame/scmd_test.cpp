// Redivivus' own code, not recovered from any Blizzard binary.
//
// The monster movement packets (D2Game Game/SCmd.cpp SendUnitChangeMonster*Path*) and the 0xac
// add-monster packet's header, as one client receives them.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Game/Game/SCmd.h"
#include "Source/D2Game/Unit/Item.h"

#include <vector>

using namespace d2game_units;

namespace unitgame_scmd {

namespace SCmd = D2Game::GAME::SCmd;
using D2GamePlayersTest::FindPacket;
using D2GamePlayersTest::ReadU16;
using D2GamePlayersTest::ReadU32;
using D2GamePlayersTest::TestPlayer;

constexpr int kSkeleton = 0;

// Saves and restores the parts of a monster's dynamic path the cases overwrite.
struct PathGuard {
    D2DynamicPathStrc * p;
    int ePathType;
    int dwPathPoints;
    uint8_t nDistMax;
    D2PathPointStrc tLast;
    explicit PathGuard(D2DynamicPathStrc * pPath)
        : p(pPath), ePathType(pPath->ePathType), dwPathPoints(pPath->dwPathPoints), nDistMax(pPath->nDistMax),
          tLast(pPath->PathPoints[1]) {}
    ~PathGuard() {
        p->ePathType = ePathType;
        p->dwPathPoints = dwPathPoints;
        p->nDistMax = nDistMax;
        p->PathPoints[1] = tLast;
    }
};

struct Setup {
    TestPlayer tP;
    UnitScope tScope;
    D2UnitStrc * pMon = nullptr;
    Setup(const char * szName, uint32_t nSeed) : tP(3, szName) {
        World * w = GetWorld();
        ResetSeed(nSeed);
        pMon = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX, w->nY, 1);
    }
};

}  // namespace unitgame_scmd

using namespace unitgame_scmd;

TEST_CASE("unitgame: the move-to-point packet carries the destination, path type and capped speed") {
    UNITS_TEST_REQUIRE_WORLD();
    Setup s("MoveXYPal", 0xc101);
    REQUIRE(s.tP.Ok());
    REQUIRE(s.pMon != nullptr);
    D2DynamicPathStrc * pPath = s.pMon->pPath.pDynamicPath;
    REQUIRE(pPath != nullptr);
    PathGuard tGuard(pPath);
    pPath->nDistMax = 17;
    pPath->dwPathPoints = 2;
    pPath->PathPoints[1] = D2PathPointStrc(0x1234, 0x2345);
    D2Common::Stats::StatsEx::SetUnitStat(s.pMon, UNITSTAT_velocitypercent, 40000, 0);
    s.tP.Drain();

    // A walk (path type 0) goes out as given: [0x67][guid][move][x][y][step][hitclass=0][type][velocity][maxdist].
    pPath->ePathType = 0;
    SCmd::SendUnitChangeMonsterXYPath(s.tP.pClient, 0x67, s.pMon->nUnitGUID, 2, 100, 200, 9);
    std::vector<uint8_t> p = FindPacket(s.tP.Drain(), 0x67, 0x10);
    REQUIRE(p.size() == 0x10);
    CHECK(ReadU32(&p[1]) == s.pMon->nUnitGUID);
    CHECK(p[5] == 2);
    CHECK(ReadU16(&p[6]) == 100);
    CHECK(ReadU16(&p[8]) == 200);
    CHECK(p[0x0a] == 9);
    CHECK(p[0x0c] == 0);
    // The velocity percent is clamped to a signed 16-bit value.
    CHECK(ReadU16(&p[0x0d]) == 0x7fff);
    CHECK(p[0x0f] == 17);

    // Path types 5 and 6 are sent as type 1 heading for the path's last point; 8 is sent as 0x0b.
    pPath->ePathType = 5;
    SCmd::SendUnitChangeMonsterXYPath(s.tP.pClient, 0x67, s.pMon->nUnitGUID, 2, 100, 200, 9);
    p = FindPacket(s.tP.Drain(), 0x67, 0x10);
    REQUIRE(p.size() == 0x10);
    CHECK(p[0x0c] == 1);
    CHECK(ReadU16(&p[6]) == 0x1234);
    CHECK(ReadU16(&p[8]) == 0x2345);
    pPath->ePathType = 8;
    D2Common::Stats::StatsEx::SetUnitStat(s.pMon, UNITSTAT_velocitypercent, -40000, 0);
    SCmd::SendUnitChangeMonsterXYPath(s.tP.pClient, 0x67, s.pMon->nUnitGUID, 2, 100, 200, 9);
    p = FindPacket(s.tP.Drain(), 0x67, 0x10);
    REQUIRE(p.size() == 0x10);
    CHECK(p[0x0c] == 0x0b);
    CHECK(ReadU16(&p[6]) == 100);
    CHECK(ReadU16(&p[0x0d]) == 0x8000);

    // The extended form carries the caller's distance, hit class and hp byte instead of the max distance.
    pPath->ePathType = 6;
    D2Common::Stats::StatsEx::SetUnitStat(s.pMon, UNITSTAT_velocitypercent, 25, 0);
    SCmd::SendUnitChangeMonsterXYPathEx(s.tP.pClient, 0x67, s.pMon->nUnitGUID, 3, 100, 200, 4, 0x60, 0x21);
    p = FindPacket(s.tP.Drain(), 0x67, 0x10);
    REQUIRE(p.size() == 0x10);
    CHECK(p[5] == 3);
    CHECK(ReadU16(&p[6]) == 0x1234);
    CHECK(ReadU16(&p[8]) == 0x2345);
    CHECK(p[0x0a] == 4);
    CHECK(p[0x0b] == 0x21);
    CHECK(p[0x0c] == 1);
    CHECK(ReadU16(&p[0x0d]) == 25);
    CHECK(p[0x0f] == 0x60);
    // An unknown monster sends nothing.
    SCmd::SendUnitChangeMonsterXYPath(s.tP.pClient, 0x67, 0x7ffffff0u, 2, 100, 200, 9);
    SCmd::SendUnitChangeMonsterXYPathEx(s.tP.pClient, 0x67, 0x7ffffff0u, 2, 100, 200, 9, 0, 0);
    CHECK(s.tP.Drain().empty());
    D2Common::Stats::StatsEx::SetUnitStat(s.pMon, UNITSTAT_velocitypercent, 0, 0);
}

TEST_CASE("unitgame: the move-to-unit packet carries the target and the monster's own position") {
    UNITS_TEST_REQUIRE_WORLD();
    Setup s("MoveIDPal", 0xc102);
    REQUIRE(s.tP.Ok());
    REQUIRE(s.pMon != nullptr);
    D2DynamicPathStrc * pPath = s.pMon->pPath.pDynamicPath;
    REQUIRE(pPath != nullptr);
    PathGuard tGuard(pPath);
    pPath->nDistMax = 12;
    const uint16_t nX = (uint16_t)D2Common::Units::GetXPosFromDynamicPathUnit(s.pMon);
    const uint16_t nY = (uint16_t)D2Common::Units::GetYPosFromDynamicPathUnit(s.pMon);
    s.tP.Drain();

    // [0x68][guid][mode][x][y][target type][target guid][step][0][type][velocity][maxdist]; type 5
    // and 6 become 2 here, 8 becomes 0x0b.
    pPath->ePathType = 6;
    SCmd::SendUnitChangeMonsterIDPath(s.tP.pClient, 0x68, s.pMon->nUnitGUID, 1, UNIT_PLAYER, s.tP.pUnit->nUnitGUID, 7);
    std::vector<uint8_t> p = FindPacket(s.tP.Drain(), 0x68, 0x15);
    REQUIRE(p.size() == 0x15);
    CHECK(ReadU32(&p[1]) == s.pMon->nUnitGUID);
    CHECK(p[5] == 1);
    CHECK(ReadU16(&p[6]) == nX);
    CHECK(ReadU16(&p[8]) == nY);
    CHECK(p[0x0a] == UNIT_PLAYER);
    CHECK(ReadU32(&p[0x0b]) == s.tP.pUnit->nUnitGUID);
    CHECK(p[0x0f] == 7);
    CHECK(p[0x11] == 2);
    CHECK(p[0x14] == 12);
    pPath->ePathType = 8;
    SCmd::SendUnitChangeMonsterIDPath(s.tP.pClient, 0x68, s.pMon->nUnitGUID, 1, UNIT_PLAYER, s.tP.pUnit->nUnitGUID, 7);
    p = FindPacket(s.tP.Drain(), 0x68, 0x15);
    REQUIRE(p.size() == 0x15);
    CHECK(p[0x11] == 0x0b);
    pPath->ePathType = 3;
    SCmd::SendUnitChangeMonsterIDPath(s.tP.pClient, 0x68, s.pMon->nUnitGUID, 1, UNIT_PLAYER, s.tP.pUnit->nUnitGUID, 7);
    p = FindPacket(s.tP.Drain(), 0x68, 0x15);
    REQUIRE(p.size() == 0x15);
    CHECK(p[0x11] == 3);

    // The extended form: the caller's distance, hit class (byte 0x10) and hp byte; only the
    // server knockback type (8) is renamed, to the client's 0x0b.
    pPath->ePathType = 6;
    SCmd::SendUnitChangeMonsterIDPathEx(s.tP.pClient, 0x68, s.pMon->nUnitGUID, 1, UNIT_PLAYER, s.tP.pUnit->nUnitGUID, 5, 0x70, 0x22);
    p = FindPacket(s.tP.Drain(), 0x68, 0x15);
    REQUIRE(p.size() == 0x15);
    CHECK(ReadU16(&p[6]) == nX);
    CHECK(p[0x0f] == 5);
    CHECK(p[0x10] == 0x22);
    CHECK(p[0x11] == 6);
    CHECK(p[0x14] == 0x70);
    pPath->ePathType = 8;
    SCmd::SendUnitChangeMonsterIDPathEx(s.tP.pClient, 0x68, s.pMon->nUnitGUID, 1, UNIT_PLAYER, s.tP.pUnit->nUnitGUID, 5, 0x70, 0x22);
    p = FindPacket(s.tP.Drain(), 0x68, 0x15);
    REQUIRE(p.size() == 0x15);
    CHECK(p[0x11] == 0x0b);
    SCmd::SendUnitChangeMonsterIDPathEx(s.tP.pClient, 0x68, 0x7ffffff0u, 1, UNIT_PLAYER, 0, 5, 0, 0);
    CHECK(s.tP.Drain().empty());
}

TEST_CASE("unitgame: the add-monster packet heads with the monster's class, place and life") {
    UNITS_TEST_REQUIRE_WORLD();
    Setup s("AddMonPal", 0xc103);
    REQUIRE(s.tP.Ok());
    REQUIRE(s.pMon != nullptr);
    s.tP.Drain();
    // [0xac][guid:4][class:2][x:2][y:2][life/128:1][size:1]...
    SCmd::SendAddMonster(s.tP.pClient, s.pMon);
    std::vector<uint8_t> a = s.tP.Drain();
    REQUIRE(!a.empty());
    CHECK(a[0] == 0xac);
    REQUIRE(a.size() >= 13);
    CHECK(ReadU32(&a[1]) == s.pMon->nUnitGUID);
    CHECK(ReadU16(&a[5]) == kSkeleton);
    CHECK(ReadU16(&a[7]) == (uint16_t)D2Common::Units::GetXPosFromDynamicPathUnit(s.pMon));
    CHECK(ReadU16(&a[9]) == (uint16_t)D2Common::Units::GetYPosFromDynamicPathUnit(s.pMon));
    // A freshly spawned monster is at full life: 128 of 128.
    CHECK(a[11] == 128);
    // The size byte counts the whole packet.
    CHECK(a[12] == a.size());
    // Only monsters are announced this way.
    SCmd::SendAddMonster(s.tP.pClient, s.tP.pUnit);
    SCmd::SendAddMonster(s.tP.pClient, nullptr);
    CHECK(s.tP.Drain().empty());
}

TEST_CASE("unitgame: a unit's pending flags flush as warp and life packets to a client") {
    UNITS_TEST_REQUIRE_WORLD();
    Setup s("FlushPal", 0xc104);
    REQUIRE(s.tP.Ok());
    REQUIRE(s.pMon != nullptr);
    D2UnitStrc * pMon = s.pMon;
    const uint32_t nFlags = pMon->eUnitFlags;
    const uint32_t nFlagsEx = pMon->eUnitFlagsEx;
    const uint32_t nHitClass = pMon->dwLastHitClass;
    s.tP.Drain();
    // Nothing pending: nothing sent (nIsNew=1 skips the state list).
    pMon->eUnitFlags = 0;
    pMon->eUnitFlagsEx = 0;
    D2Game::UNIT::PacketUpdateForClient(GetWorld()->pGame, pMon, s.tP.pClient, 1);
    CHECK(FindPacket(s.tP.Drain(), 0x15, 0x0b).empty());

    // Teleported (flagsEx bit 16): 0x15 [type][guid][x][y][fade=1].
    pMon->eUnitFlagsEx = 1u << 16;
    D2Game::UNIT::PacketUpdateForClient(GetWorld()->pGame, pMon, s.tP.pClient, 1);
    std::vector<uint8_t> p = FindPacket(s.tP.Drain(), 0x15, 0x0b);
    REQUIRE(p.size() == 0x0b);
    CHECK(p[1] == UNIT_MONSTER);
    CHECK(ReadU32(&p[2]) == pMon->nUnitGUID);
    CHECK(ReadU16(&p[6]) == (uint16_t)D2Common::Units::GetXPosFromDynamicPathUnit(pMon));
    CHECK(ReadU16(&p[8]) == (uint16_t)D2Common::Units::GetYPosFromDynamicPathUnit(pMon));
    CHECK(p[0x0a] == 1);

    // Life changed (flags bit 15): 0x0c [type=1][guid][0x13][hit class][life/128 - 1], recording the
    // sent life in last_sent_hp_pct (sMonsterSendNpcHealthUpdate). Full life is 128, sent as 127.
    pMon->eUnitFlagsEx = 0;
    pMon->eUnitFlags = 1u << 15;
    pMon->dwLastHitClass = 0x0a;
    D2Game::UNIT::PacketUpdateForClient(GetWorld()->pGame, pMon, s.tP.pClient, 1);
    p = FindPacket(s.tP.Drain(), 0x0c, 9);
    REQUIRE(p.size() == 9);
    CHECK(p[1] == UNIT_MONSTER);
    CHECK(ReadU32(&p[2]) == pMon->nUnitGUID);
    CHECK(p[6] == 0x13);
    CHECK(p[7] == 0x0a);
    CHECK(p[8] == 127);
    CHECK(Stat(pMon, UNITSTAT_last_sent_hp_pct) == 128);
    pMon->eUnitFlags = nFlags;
    pMon->eUnitFlagsEx = nFlagsEx;
    pMon->dwLastHitClass = nHitClass;
}
