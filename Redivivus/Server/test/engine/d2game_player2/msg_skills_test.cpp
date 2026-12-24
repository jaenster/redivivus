// Redivivus' own code, not recovered from any Blizzard binary.
//
// The skill packets of PlayerMsg (0x05 to 0x12) from a joined fixture player, in the Rogue Encampment
// and moved to the Blood Moor (units_world.h) where skills may be used. Every accepted skill packet
// raises STATS_PIERCE_IDX by one before the cast (ReceiveLeftSkillOnLocation and its siblings).
#include "Redivivus/Server/test/engine/d2game_player2/msg_common.h"
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"

#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Game/Monsters/Spawn.h"
#include "Source/D2Headers/D2OriginalModes.h"

#include <stdlib.h>

using namespace D2GamePlayer2Msg;

namespace D2GamePlayer2Msg {
namespace {

// Player modes (PlrMode.txt): 1 neutral, 5 town neutral, 7 and 8 the attacks, 10 cast.
constexpr uint32_t kModeTownNeutral = 5;
constexpr uint32_t kModeAttack1 = 7;
constexpr uint32_t kModeAttack2 = 8;
constexpr uint32_t kModeCast = 10;

// Moves the player to the Blood Moor spawn point of units_world.h and back on destruction.
struct InBloodMoor {
    TestPlayer & t;
    ROOM * pHome = nullptr;
    POINT tHome = {0, 0};
    bool bOk = false;
    explicit InBloodMoor(TestPlayer & tPlayer) : t(tPlayer) {
        d2game_units::World * pWorld = d2game_units::GetWorld();
        if (!pWorld || pWorld->eLevel != LEVEL_BloodMoor) {
            return;
        }
        pHome = D2Common::Units::UnitGetRoom(t.pUnit);
        D2Common::Units::GetCoords(t.pUnit, &tHome);
        bOk = D2Game::UNIT::SUnit::RelocateUnit(t.pGame, t.pUnit, pWorld->pRoom, pWorld->nX, pWorld->nY, 1, 0) != 0;
    }
    ~InBloodMoor() {
        if (pHome) {
            D2Game::UNIT::SUnit::RelocateUnit(t.pGame, t.pUnit, pHome, tHome.x, tHome.y, 1, 0);
            D2Common::Units::ChangeAnimMode(t.pUnit, kModeTownNeutral);
        }
    }
};

POINT At(UNIT * pUnit) {
    POINT tAt;
    D2Common::Units::GetCoords(pUnit, &tAt);
    return tAt;
}

Pkt XY(uint8_t nOpcode, int32_t nX, int32_t nY) {
    return Pkt(nOpcode).U16((uint32_t)nX).U16((uint32_t)nY);
}

Pkt Target(uint8_t nOpcode, uint32_t nType, uint32_t nGuid) {
    return Pkt(nOpcode).U32(nType).U32(nGuid);
}

}  // namespace
}  // namespace D2GamePlayer2Msg

TEST_CASE("d2game player: skill packets in town count pierce_idx but start no attack") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgSkillTown");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    const POINT tAt = At(pUnit);
    const uint32_t eMode = UnitGetMode(pUnit);
    CHECK(Stat(pUnit, STATS_PIERCE_IDX) == 0);
    // A point more than 0x32 tiles away is a bad target and counts nothing.
    CHECK(Send(tPlayer, XY(0x05, tAt.x + 0x40, tAt.y)) == kBadTarget);
    CHECK(Send(tPlayer, XY(0x0c, tAt.x, tAt.y - 0x40)) == kBadTarget);
    CHECK(Stat(pUnit, STATS_PIERCE_IDX) == 0);
    // Each location packet counts once; 0x08 and 0x0F hand over to 0x05 and 0x0C after their own checks.
    int32_t nCount = 0;
    for (uint8_t nOpcode : {0x05, 0x08, 0x0c, 0x0f}) {
        INFO("opcode " << (int)nOpcode);
        CHECK(Send(tPlayer, XY(nOpcode, tAt.x + 2, tAt.y)) == kOk);
        CHECK(Stat(pUnit, STATS_PIERCE_IDX) == ++nCount);
    }
    // Attack is not usable in town (Skills.txt Attack, InTown 0): the mode stays.
    CHECK(UnitGetMode(pUnit) == eMode);
    // Unit packets: a unit type of 6 and up is bad data, an unknown unit a bad target (sCloseEnoughToInteract);
    // neither counts. Aimed at another player beside it, each counts once.
    CHECK(Send(tPlayer, Target(0x06, 6, 1)) == kBadData);
    CHECK(Send(tPlayer, Target(0x06, UNIT_MONSTER, 0x7fffff00)) == kBadTarget);
    CHECK(Stat(pUnit, STATS_PIERCE_IDX) == nCount);
    TestPlayer tOther(0, "MsgSkillOther", tPlayer);
    REQUIRE(tOther.Ok());
    for (uint8_t nOpcode : {0x06, 0x07, 0x09, 0x0a, 0x0d, 0x0e, 0x10, 0x11}) {
        INFO("opcode " << (int)nOpcode);
        CHECK(Send(tPlayer, Target(nOpcode, UNIT_PLAYER, UnitGetId(tOther.pUnit))) == kOk);
        CHECK(Stat(pUnit, STATS_PIERCE_IDX) == ++nCount);
    }
    CHECK(UnitGetMode(pUnit) == eMode);
    StatsEx::SetUnitStat(pUnit, STATS_PIERCE_IDX, 0, 0);
}

TEST_CASE("d2game player: 0x12 ends a channelled skill by clearing the inferno state") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "MsgChannel");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    D2Common::DATATBLS::ItemStats::SetState(pUnit, UNIT_STATE_INFERNO, 1);
    CHECK(D2Common::DATATBLS::ItemStats::StatsGetState(pUnit, UNIT_STATE_INFERNO) != 0);
    CHECK(Send(tPlayer, Pkt(0x12)) == kOk);
    CHECK(D2Common::DATATBLS::ItemStats::StatsGetState(pUnit, UNIT_STATE_INFERNO) == 0);
}

TEST_CASE("d2game player: outside town 0x05 starts an attack in place and it runs to its end") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgSkillMoor");
    REQUIRE(tPlayer.Ok());
    InBloodMoor tMoor(tPlayer);
    REQUIRE(tMoor.bOk);
    d2game_units::UnitScope tScope;
    UNIT * pUnit = tPlayer.pUnit;
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_NEUTRAL);
    const POINT tAt = At(pUnit);
    // The barbarian's left skill is Attack (CharStats.txt): PlrModesMoveToLocation starts attack 1 or 2.
    CHECK(Send(tPlayer, XY(0x05, tAt.x + 1, tAt.y)) == kOk);
    const uint32_t eMode = UnitGetMode(pUnit);
    CHECK((eMode == kModeAttack1 || eMode == kModeAttack2));
    // The attack animation ends and the player stands again.
    d2game_units::Tick(60);
    CHECK(UnitGetMode(pUnit) != kModeAttack1);
    CHECK(UnitGetMode(pUnit) != kModeAttack2);
    // A dead player casts nothing (sCastSkillOnLocation): the mode stays dead (17).
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_DEAD);
    CHECK(Send(tPlayer, XY(0x05, tAt.x + 1, tAt.y)) == kOk);
    CHECK(UnitGetMode(pUnit) == PMODE_DEAD);
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_NEUTRAL);
}

TEST_CASE("d2game player: outside town 0x06 goes to a monster and attacks it") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgSkillMon");
    REQUIRE(tPlayer.Ok());
    InBloodMoor tMoor(tPlayer);
    REQUIRE(tMoor.bOk);
    d2game_units::UnitScope tScope;
    UNIT * pUnit = tPlayer.pUnit;
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_NEUTRAL);
    const POINT tAt = At(pUnit);
    // Far enough that the target is out of melee reach on whatever spot SpawnMonster settles it:
    // IsInMeleeRange (mac 0019242c) reaches GetMeleeRange + 2 past both units' sizes, a few subtiles.
    UNIT * pMonster = nullptr;
    const int aOff[4][2] = {{12, 0}, {-12, 0}, {0, 12}, {0, -12}};
    for (int k = 0; k < 4 && !pMonster; k++) {
        pMonster = D2Game::Monsters::Spawn::SpawnMonster(tPlayer.pGame, D2Common::Units::UnitGetRoom(pUnit), 0, tAt.x + aOff[k][0], tAt.y + aOff[k][1], MMODE_NEUTRAL);
        if (pMonster && abs(At(pMonster).x - tAt.x) < 8 && abs(At(pMonster).y - tAt.y) < 8) {
            D2Game::UNIT::SUnit::FreeServerUnit(tPlayer.pGame, pMonster);
            pMonster = nullptr;
        }
    }
    REQUIRE(pMonster != nullptr);
    CHECK(Send(tPlayer, Target(0x06, UNIT_MONSTER, UnitGetId(pMonster))) == kOk);
    // sProcessSkillOnEntity: out of melee range the player first goes to the target (walk 2 or run 3,
    // sStartModeID), and the attack starts once it is in range.
    uint32_t eMode = UnitGetMode(pUnit);
    CHECK((eMode == PMODE_WALK || eMode == PMODE_RUN));
    bool bAttacked = eMode == kModeAttack1 || eMode == kModeAttack2;
    for (int i = 0; i < 150 && !bAttacked; i++) {
        d2game_units::Tick(1);
        eMode = UnitGetMode(pUnit);
        bAttacked = eMode == kModeAttack1 || eMode == kModeAttack2;
    }
    CHECK(bAttacked);
    CHECK(Stat(pUnit, STATS_PIERCE_IDX) == 1);
    StatsEx::SetUnitStat(pUnit, STATS_PIERCE_IDX, 0, 0);
}

TEST_CASE("d2game player: outside town the sorceress casts Fire Bolt with 0x0C and pays its mana") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "MsgSkillBolt");
    REQUIRE(tPlayer.Ok());
    InBloodMoor tMoor(tPlayer);
    REQUIRE(tMoor.bOk);
    d2game_units::UnitScope tScope;
    UNIT * pUnit = tPlayer.pUnit;
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_NEUTRAL);
    const POINT tAt = At(pUnit);
    // Fire Bolt (36) on the right hand, as 0x3C selects it.
    CHECK(Send(tPlayer, Pkt(0x3c).U16(36).U8(0).U8(0x00).U32(0xffffffff)) == kOk);
    const int32_t nMana = Stat(pUnit, STATS_MANA);
    CHECK(Send(tPlayer, XY(0x0c, tAt.x + 5, tAt.y)) == kOk);
    CHECK(UnitGetMode(pUnit) == kModeCast);
    d2game_units::Tick(40);
    // Skills.txt Fire Bolt costs mana: less after the cast, never more than the maximum.
    CHECK(Stat(pUnit, STATS_MANA) < nMana);
    CHECK(UnitGetMode(pUnit) != kModeCast);
    // Without mana the cast is refused (CanUseSkill): the mode does not become cast.
    StatsEx::SetUnitStat(pUnit, STATS_MANA, 0, 0);
    D2Common::Units::ChangeAnimMode(pUnit, PMODE_NEUTRAL);
    CHECK(Send(tPlayer, XY(0x0c, tAt.x + 5, tAt.y)) == kOk);
    CHECK(UnitGetMode(pUnit) != kModeCast);
}
