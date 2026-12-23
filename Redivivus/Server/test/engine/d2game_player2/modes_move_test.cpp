// Redivivus' own code, not recovered from any Blizzard binary.
//
// Player modes on the server (PlayerModes.cpp): the interrupt rules, the mode table dispatch of
// PlrModesMoveToLocation and StartModeID, walking and running in town through the per-frame mode
// callback, the periodic regeneration of life, stamina and mana, and the per-client packet flush.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/SCLIENT.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2CharStatsTxt.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Player/PlayerModes.h"
#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

using namespace D2GamePlayersTest;

namespace D2GamePlayer2ModesMove {

namespace StatsEx = D2Common::Stats::StatsEx;
namespace Modes = D2Game::PLAYER::PlayerModes;

// eD2PlayerAnimMode (PlrMode.txt order).
enum : uint32_t {
    kDeath = 0, kNeutral = 1, kWalk = 2, kRun = 3, kGetHit = 4, kTownNeutral = 5, kTownWalk = 6,
    kAttack1 = 7, kAttack2 = 8, kBlock = 9, kCast = 10, kThrow = 11, kKick = 12, kSkill1 = 13,
    kSkill2 = 14, kSkill3 = 15, kSkill4 = 16, kDead = 17, kSequence = 18, kKnockBack = 19,
};

int32_t Stat(UNIT * pUnit, eD2UnitStat eStat) {
    return StatsEx::GetUnitStat(pUnit, eStat, 0);
}

void SetStat(UNIT * pUnit, eD2UnitStat eStat, int32_t nValue) {
    StatsEx::SetUnitStat(pUnit, eStat, nValue, 0);
}

POINT Coords(UNIT * pUnit) {
    POINT t;
    D2Common::Units::GetCoords(pUnit, &t);
    return t;
}

BOOL CanInterrupt(UNIT * pUnit, ::SGAMEDATA * pGame, uint32_t nNewMode) {
    return Modes::PLRMODES_CanInterruptCurrentMode_Extern(nNewMode, pGame, pUnit);
}

// Starts a walk (mode index 2) to the first of a few nearby points the path finder reaches.
bool StartWalk(::SGAMEDATA * pGame, UNIT * pUnit, uint32_t nModeIndex, POINT & tTarget) {
    const POINT tFrom = Coords(pUnit);
    static const int aOffsets[][2] = {{4, 0}, {0, 4}, {-4, 0}, {0, -4}, {3, 3}, {-3, -3}, {6, 0}, {0, 6}};
    for (const auto & o : aOffsets) {
        Modes::PlrModesMoveToLocation(pGame, pUnit, nullptr, (int32_t)nModeIndex, tFrom.x + o[0], tFrom.y + o[1], 0);
        const uint32_t eMode = UnitGetMode(pUnit);
        if (eMode != kTownNeutral && eMode != kNeutral) {
            tTarget.x = tFrom.x + o[0];
            tTarget.y = tFrom.y + o[1];
            return true;
        }
    }
    return false;
}

// The first nSize-byte packet nOpcode about the unit: [opcode][type][guid]. The stream is not framed,
// so a GUID byte equal to the opcode (GUID 0x20d against 0x0d) is passed over by the header.
std::vector<uint8_t> FindUnitPacket(const std::vector<uint8_t> & aStream, uint8_t nOpcode, size_t nSize, UNIT * pUnit) {
    for (size_t i = 0; i + nSize <= aStream.size(); i++) {
        if (aStream[i] == nOpcode && aStream[i + 1] == (uint8_t)UnitGetType(pUnit) && ReadU32(&aStream[i + 2]) == UnitGetId(pUnit)) {
            return std::vector<uint8_t>(aStream.begin() + (ptrdiff_t)i, aStream.begin() + (ptrdiff_t)(i + nSize));
        }
    }
    return std::vector<uint8_t>();
}

}  // namespace D2GamePlayer2ModesMove

using namespace D2GamePlayer2ModesMove;

TEST_CASE("d2game player: the interrupt rules follow the current mode and the cursor") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "TestP2Intr");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    const uint32_t eMode = UnitGetMode(pUnit);
    // Death, Neutral, TownNeutral and Dead may always start.
    for (uint32_t nNew : {kDeath, kNeutral, kTownNeutral, kDead}) {
        D2Common::Units::ChangeAnimMode(pUnit, kGetHit);
        CHECK(CanInterrupt(pUnit, pGame, nNew) == 1);
    }
    // Get hit, block, death and dead cannot be interrupted by a walk.
    for (uint32_t nCur : {kDeath, kGetHit, kBlock, kDead}) {
        INFO("mode " << nCur);
        D2Common::Units::ChangeAnimMode(pUnit, nCur);
        CHECK(CanInterrupt(pUnit, pGame, kWalk) == 0);
    }
    // An attack is interrupted only near its end, except by get hit (4) and block (9).
    D2Common::Units::ChangeAnimMode(pUnit, kAttack1);
    const int32_t bNearEnd = Modes::PlrModesHasAnimEventLastOrComing5Frames(pGame, pUnit);
    CHECK(CanInterrupt(pUnit, pGame, kWalk) == bNearEnd);
    CHECK(CanInterrupt(pUnit, pGame, kGetHit) == 1);
    CHECK(CanInterrupt(pUnit, pGame, kBlock) == 1);
    D2Common::Units::ChangeAnimMode(pUnit, kKick);
    CHECK(CanInterrupt(pUnit, pGame, kWalk) == bNearEnd);
    // Skill1 is uninterruptible for the amazon (class 0) only, Skill3 for the necromancer only.
    D2Common::Units::ChangeAnimMode(pUnit, kSkill1);
    CHECK(CanInterrupt(pUnit, pGame, kWalk) == 0);
    D2Common::Units::ChangeAnimMode(pUnit, kSkill3);
    CHECK(CanInterrupt(pUnit, pGame, kWalk) == 1);
    D2Common::Units::ChangeAnimMode(pUnit, kWalk);
    CHECK(CanInterrupt(pUnit, pGame, kRun) == 1);
    D2Common::Units::ChangeAnimMode(pUnit, eMode);
    {
        TestPlayer tNecro(5, "TestP2IntrN");
        REQUIRE(tNecro.Ok());
        D2Common::Units::ChangeAnimMode(tNecro.pUnit, kSkill3);
        CHECK(CanInterrupt(tNecro.pUnit, pGame, kWalk) == 0);
        D2Common::Units::ChangeAnimMode(tNecro.pUnit, kSkill1);
        CHECK(CanInterrupt(tNecro.pUnit, pGame, kWalk) == 1);
        D2Common::Units::ChangeAnimMode(tNecro.pUnit, kTownNeutral);
    }
}

TEST_CASE("d2game player: cancelling a mode needs no uninterruptable state and a living player") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestP2Cancel");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    const uint32_t eMode = UnitGetMode(pUnit);
    // Index 0 or no interrupt check: allowed; no current skill: allowed.
    CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_DEATH, 1, nullptr) == 1);
    CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_WALK, 0, nullptr) == 1);
    D2Common::Units::SetCurrentSkill(pUnit, nullptr);
    CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_WALK, 1, nullptr) == 1);
    // Dying or dead: refused.
    D2Common::Units::ChangeAnimMode(pUnit, kDeath);
    CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_WALK, 1, nullptr) == 0);
    D2Common::Units::ChangeAnimMode(pUnit, kDead);
    CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_WALK, 1, nullptr) == 0);
    D2Common::Units::ChangeAnimMode(pUnit, eMode);
    // The uninterruptable state refuses everything.
    D2Common::DATATBLS::ItemStats::SetState(pUnit, UNIT_STATE_UNINTERRUPTABLE, 1);
    CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_DEATH, 0, nullptr) == 0);
    D2Common::DATATBLS::ItemStats::SetState(pUnit, UNIT_STATE_UNINTERRUPTABLE, 0);
    // A current skill: from neutral the cancel puts the player to idle and allows it; in an attack
    // mode only near the end of the animation.
    D2SkillStrc * pFireBolt = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)36);
    REQUIRE(pFireBolt != nullptr);
    D2Common::Units::ChangeAnimMode(pUnit, kNeutral);
    D2Common::Units::SetCurrentSkill(pUnit, pFireBolt);
    CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_WALK, 1, nullptr) == 1);
    D2Common::Units::ChangeAnimMode(pUnit, kCast);
    D2Common::Units::SetCurrentSkill(pUnit, pFireBolt);
    // Skills.txt flag byte 3 bit 7: without the concentrate state such a skill may always be cancelled.
    const bool bFlag = (D2Common::Skills::GetSkillsTxt(pFireBolt)->aFlagBytes[3] & 0x80) != 0;
    const int32_t bNearEnd = Modes::PlrModesHasAnimEventLastOrComing5Frames(pGame, pUnit);
    CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_CAST, 1, nullptr) == (bFlag ? 1 : bNearEnd));
    CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_WALK, 1, nullptr) == (bFlag ? 1 : 0));
    D2Common::Units::SetCurrentSkill(pUnit, nullptr);
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    // In town the idle mode is TownNeutral (5) whatever is asked.
    CHECK(UnitGetMode(pUnit) == kTownNeutral);
}

TEST_CASE("d2game player: walking in town ends idle at the target") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestP2Walk");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    POINT tTarget = {0, 0};
    REQUIRE(StartWalk(pGame, pUnit, kWalk, tTarget));
    // Walk is promoted to TownWalk (6) in town.
    CHECK(UnitGetMode(pUnit) == kTownWalk);
    int nFrames = 0;
    while (UnitGetMode(pUnit) == kTownWalk && nFrames < 400) {
        Modes::PlrModesProcessPlayerMode(pGame, pUnit, 0, 0);
        nFrames++;
    }
    CHECK(nFrames > 1);
    CHECK(UnitGetMode(pUnit) == kTownNeutral);
    const POINT tAt = Coords(pUnit);
    CHECK(abs(tAt.x - tTarget.x) <= 1);
    CHECK(abs(tAt.y - tTarget.y) <= 1);
}

TEST_CASE("d2game player: running in town costs no stamina and needs some to start") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "TestP2RunTown");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    const int32_t nStamina = Stat(pUnit, UNITSTAT_stamina);
    REQUIRE(nStamina > 0);
    POINT tTarget = {0, 0};
    REQUIRE(StartWalk(pGame, pUnit, kRun, tTarget));
    CHECK(UnitGetMode(pUnit) == kRun);
    for (int i = 0; i < 3 && UnitGetMode(pUnit) == kRun; i++) {
        Modes::PlrModesProcessPlayerMode(pGame, pUnit, 0, 0);
    }
    // sPlrModesDrainStamina returns at once in town.
    CHECK(Stat(pUnit, UNITSTAT_stamina) == nStamina);
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    // Without stamina a run becomes a (town) walk.
    SetStat(pUnit, UNITSTAT_stamina, 0);
    REQUIRE(StartWalk(pGame, pUnit, kRun, tTarget));
    CHECK(UnitGetMode(pUnit) == kTownWalk);
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    SetStat(pUnit, UNITSTAT_stamina, nStamina);
}

TEST_CASE("d2game player: StartModeID needs a target and the mode table dispatches block and get hit") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "TestP2Start");
    REQUIRE(tPlayer.Ok());
    TestPlayer tOther(0, "TestP2StartB", tPlayer);
    REQUIRE(tOther.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    // A target that is not in the unit table: nothing happens.
    Modes::StartModeID(pGame, pUnit, nullptr, kWalk, UNIT_PLAYER, 0x7ffffff3, 1);
    CHECK(UnitGetMode(pUnit) == kTownNeutral);
    // Index 2 with a target walks toward the unit (PlrModesSetTargetAndStartPath) and clears the
    // pending interaction; a target one tile away needs no path, so the player stays idle.
    D2Common::Units::UnitGetPlayerInfo(pUnit)->bHasPendingInteract = 1;
    Modes::StartModeID(pGame, pUnit, nullptr, kWalk, UNIT_PLAYER, UnitGetId(tOther.pUnit), 1);
    CHECK(D2Common::Units::UnitGetPlayerInfo(pUnit)->bHasPendingInteract == 0);
    CHECK((UnitGetMode(pUnit) == kTownNeutral || UnitGetMode(pUnit) == kTownWalk));
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    // Index 9 (Block) moves through PlrModesStartModeWithTarget; its end returns to idle.
    Modes::PlrModesMoveToLocation(pGame, pUnit, nullptr, kBlock, 0, 0, 1);
    CHECK(UnitGetMode(pUnit) == kBlock);
    // While blocking a walk may not start.
    POINT tFrom = Coords(pUnit);
    Modes::PlrModesMoveToLocation(pGame, pUnit, nullptr, kWalk, tFrom.x + 3, tFrom.y, 0);
    CHECK(UnitGetMode(pUnit) == kBlock);
    Modes::PlrModesOnModeComplete(pGame, pUnit, 0, 0);
    CHECK(UnitGetMode(pUnit) == kTownNeutral);
    // Index 4 (GetHit) resets the skill and the mode; index 1 is the idle mode.
    Modes::PlrModesMoveToLocation(pGame, pUnit, nullptr, kGetHit, 0, 0, 1);
    CHECK(UnitGetMode(pUnit) == kGetHit);
    CHECK(Modes::PlrModesModeCallbackGetHitCast(pGame, pUnit, 0, 0) == 1);
    Modes::PlrModesMoveToLocation(pGame, pUnit, nullptr, kNeutral, 0, 0, 1);
    CHECK(UnitGetMode(pUnit) == kTownNeutral);
    // The end of a knock back with an empty cursor goes through mode index 4 (GetHit).
    D2Common::Units::ChangeAnimMode(pUnit, kKnockBack);
    Modes::PlrModesOnModeComplete(pGame, pUnit, 0, 0);
    CHECK(UnitGetMode(pUnit) == kGetHit);
    // The callbacks of the death and neutral modes only report "continue".
    CHECK(Modes::PlrModesModeCallbackDeathDead(pGame, pUnit, 0, 0) == 1);
    CHECK(Modes::PlrModesModeCallbackDeathDead2(pGame, pUnit, 0, 0) == 1);
    CHECK(Modes::PlrModesModeCallbackNeutral(pGame, pUnit, 0, 0) == 1);
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
}

TEST_CASE("d2game player: periodic regeneration of life, stamina and mana") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestP2Regen");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    REQUIRE(UnitGetMode(pUnit) == kTownNeutral);
    // Sorceress, CharStats.txt: 40 life, 35 mana, 74 stamina (8 fraction bits).
    const int32_t nMaxHp = StatsEx::GetMaxLifeFromUnit(pUnit);
    const int32_t nMaxMana = StatsEx::GetMaxManaFromUnit(pUnit);
    const int32_t nMaxStamina = StatsEx::GetMaxStaminaFromUnit(pUnit);
    REQUIRE(nMaxHp == 40 << 8);
    REQUIRE(nMaxStamina == 74 << 8);
    SetStat(pUnit, UNITSTAT_hitpoints, 20 << 8);
    SetStat(pUnit, UNITSTAT_hpregen, 1 << 8);
    SetStat(pUnit, UNITSTAT_last_sent_hp_pct, 0);
    SetStat(pUnit, UNITSTAT_stamina, 0);
    SetStat(pUnit, UNITSTAT_mana, 0);
    Modes::PlrModesPeriodicStatRegen(pGame, pUnit, 0, 0);
    // Life: one point of hpregen; the 7-bit percent 21 * 128 / 40 = 67 is sent (more than 4 off).
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == 21 << 8);
    CHECK(Stat(pUnit, UNITSTAT_last_sent_hp_pct) == 67);
    CHECK(Modes::PlrModesGetHpPercent128(pUnit) == 67);
    // Stamina standing in town: max >> 8 per tick.
    CHECK(Stat(pUnit, UNITSTAT_stamina) == nMaxStamina >> 8);
    // Mana: max / (CharStats ManaRegen * 25), at least 1.
    const D2CharStatsTxt * pCharStats = D2Common::ITEMS::Items::sgptDataTable->pTxtCharStats + 1;
    int32_t nManaTick = nMaxMana / (pCharStats->ManaRegen * 25);
    if (nManaTick < 1) {
        nManaTick = 1;
    }
    CHECK(Stat(pUnit, UNITSTAT_mana) == nManaTick);
    // The next tick changes the percent by 3 (70): not resent.
    Modes::PlrModesPeriodicStatRegen(pGame, pUnit, 0, 0);
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == 22 << 8);
    CHECK(Stat(pUnit, UNITSTAT_last_sent_hp_pct) == 67);
    CHECK(Stat(pUnit, UNITSTAT_stamina) == 2 * (nMaxStamina >> 8));
    // Regeneration stops at the maximum.
    SetStat(pUnit, UNITSTAT_hitpoints, nMaxHp - 0x10);
    SetStat(pUnit, UNITSTAT_stamina, nMaxStamina - 1);
    SetStat(pUnit, UNITSTAT_mana, nMaxMana - 1);
    Modes::PlrModesPeriodicStatRegen(pGame, pUnit, 0, 0);
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == nMaxHp);
    CHECK(Stat(pUnit, UNITSTAT_stamina) == nMaxStamina);
    CHECK(Stat(pUnit, UNITSTAT_mana) == nMaxMana);
    CHECK(Modes::PlrModesGetHpPercent128(pUnit) == 0x80);
    // A negative regeneration never takes life below one point (0x100).
    SetStat(pUnit, UNITSTAT_hitpoints, 1 << 8);
    SetStat(pUnit, UNITSTAT_hpregen, -(4 << 8));
    Modes::PlrModesPeriodicStatRegen(pGame, pUnit, 0, 0);
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == 0x100);
    // The bonus scales the stamina tick: +100% doubles it.
    SetStat(pUnit, UNITSTAT_hpregen, 0);
    SetStat(pUnit, UNITSTAT_stamina, 0);
    SetStat(pUnit, UNITSTAT_staminarecoverybonus, 100);
    Modes::PlrModesPeriodicStatRegen(pGame, pUnit, 0, 0);
    CHECK(Stat(pUnit, UNITSTAT_stamina) == 2 * (nMaxStamina >> 8));
    SetStat(pUnit, UNITSTAT_staminarecoverybonus, 0);
    // A walking player recovers at half the rate (shift 9), a dead one not at all.
    SetStat(pUnit, UNITSTAT_stamina, 0x100);
    D2Common::Units::ChangeAnimMode(pUnit, kTownWalk);
    Modes::PlrModesPeriodicStatRegen(pGame, pUnit, 0, 0);
    CHECK(Stat(pUnit, UNITSTAT_stamina) == 0x100 + (nMaxStamina >> 9));
    D2Common::Units::ChangeAnimMode(pUnit, kDead);
    Modes::PlrModesPeriodicStatRegen(pGame, pUnit, 0, 0);
    CHECK(Stat(pUnit, UNITSTAT_stamina) == 0x100 + (nMaxStamina >> 9));
    // Attacking recovers nothing unless the bonus is 1000% or more.
    D2Common::Units::ChangeAnimMode(pUnit, kAttack1);
    Modes::PlrModesPeriodicStatRegen(pGame, pUnit, 0, 0);
    CHECK(Stat(pUnit, UNITSTAT_stamina) == 0x100 + (nMaxStamina >> 9));
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    Modes::PlrModesRemoveExpiredStatLists(pGame, pUnit, 0, 0);
    CHECK(Modes::PlrModesGetHpPercent128(nullptr) == 0x80);
}

TEST_CASE("d2game player: the packet flush sends the warp and life-class packets the flags ask for") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestP2Flush");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    const POINT tAt = Coords(pUnit);
    tPlayer.Drain();
    // eUnitFlagsEx bit 16: SendReassignPlayer with the fade, 0x15 [type][guid][x][y][fade].
    pUnit->eUnitFlagsEx = (eD2UnitFlagsEx)(pUnit->eUnitFlagsEx | (1u << 16));
    Modes::PacketUpdateForClient(pGame, pUnit, tPlayer.pClient, 0);
    pUnit->eUnitFlagsEx = (eD2UnitFlagsEx)(pUnit->eUnitFlagsEx & ~(1u << 16));
    std::vector<uint8_t> aStream = tPlayer.Drain();
    std::vector<uint8_t> aWarp = FindUnitPacket(aStream, 0x15, 11, pUnit);
    REQUIRE(aWarp.size() == 11);
    CHECK(aWarp[1] == UNIT_PLAYER);
    CHECK(ReadU32(&aWarp[2]) == UnitGetId(pUnit));
    CHECK(ReadU16(&aWarp[6]) == (uint16_t)tAt.x);
    CHECK(ReadU16(&aWarp[8]) == (uint16_t)tAt.y);
    CHECK(aWarp[10] == 1);
    // eUnitFlags bit 15: UpgradeLifeAndHitClass, 0x0D with message type 0x13 and the life percent.
    pUnit->eUnitFlags = (eD2UnitFlags)(pUnit->eUnitFlags | (1u << 15));
    Modes::PacketUpdateForClient(pGame, pUnit, tPlayer.pClient, 0);
    pUnit->eUnitFlags = (eD2UnitFlags)(pUnit->eUnitFlags & ~(1u << 15));
    aStream = tPlayer.Drain();
    std::vector<uint8_t> aLife = FindUnitPacket(aStream, 0x0d, 13, pUnit);
    REQUIRE(aLife.size() == 13);
    CHECK(ReadU32(&aLife[2]) == UnitGetId(pUnit));
    CHECK(aLife[6] == 0x13);
    CHECK(ReadU16(&aLife[7]) == (uint16_t)tAt.x);
    // GetCurrentLifePercentage: full life is 100.
    CHECK(aLife[12] == 100);
}

TEST_CASE("d2game player: hover text expires through its event") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestP2Hover");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    Modes::HoverTextEvent(pGame, pUnit, 0, 0);
    CHECK(pUnit->pHoverText == nullptr);
    // 0x14 overhead message: [op][0][0]["hey"\0][sender\0], three characters at least (see
    // d2game_players/player_social_test.cpp).
    char aPacket[] = {0x14, 0, 0, 'h', 'e', 'y', 0, 0, 0};
    REQUIRE(D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(pGame, pUnit, aPacket, sizeof(aPacket)) == 0);
    REQUIRE(pUnit->pHoverText != nullptr);
    // Before its expiry frame the event re-arms and the text stays.
    Modes::HoverTextEvent(pGame, pUnit, 0, 0);
    CHECK(pUnit->pHoverText != nullptr);
    // Past it the text is freed and the hover flag (bit 8) set for the update.
    const int nFrame = pGame->dwGameFrame;
    pGame->dwGameFrame += 100000;
    Modes::HoverTextEvent(pGame, pUnit, 0, 0);
    pGame->dwGameFrame = nFrame;
    CHECK(pUnit->pHoverText == nullptr);
    CHECK((pUnit->eUnitFlags & UNITFLAG_HASTXTMSG) != 0);
}

TEST_CASE("d2game player: a walk that ends with a pending interaction resolves it") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestP2Pending");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    D2UnitDataPlayerStrc * pData = pUnit->uTypeData.ptPlrInfo;
    // Two walks: one with a queued skill the sorceress lacks (Raise Skeleton, 70), which goes idle;
    // one with no skill (-1), which goes idle and tries InteractOrPick on the target (a missing
    // object: SERVERSTATUS_BAD_TARGET, nothing happens). Either way the pending flag is cleared
    // (PlrModesModeCallbackWalkRunBlock at the end of the path).
    const uint32_t aSaved[3] = {pData->eQueuedSkillId, pData->eTargetUnitType, pData->nTargetUnitGUID};
    static const int32_t aQueued[2] = {70, -1};
    for (int32_t nQueued : aQueued) {
        INFO("queued " << nQueued);
        Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
        POINT tTarget = {0, 0};
        REQUIRE(StartWalk(pGame, pUnit, kWalk, tTarget));
        pData->bHasPendingInteract = 1;
        pData->eQueuedSkillId = (uint32_t)nQueued;
        pData->eTargetUnitType = UNIT_OBJECT;
        pData->nTargetUnitGUID = 0x7fff0002;
        int nFrames = 0;
        while (UnitGetMode(pUnit) == kTownWalk && nFrames < 400) {
            Modes::PlrModesProcessPlayerMode(pGame, pUnit, 0, 0);
            nFrames++;
        }
        CHECK(nFrames < 400);
        CHECK(UnitGetMode(pUnit) == kTownNeutral);
        CHECK(pData->bHasPendingInteract == 0);
    }
    pData->eQueuedSkillId = aSaved[0];
    pData->eTargetUnitType = aSaved[1];
    pData->nTargetUnitGUID = aSaved[2];
}

TEST_CASE("d2game player: cancelling a skill mode depends on Skills.txt flag byte 3 and concentrate") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestP2Cancel2");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    D2SkillStrc * pFireBolt = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)36);
    REQUIRE(pFireBolt != nullptr);
    // The first skill without the flag (Skills.txt aFlagBytes[3] bit 7).
    char szFile[] = "modes_move_test";
    D2SkillStrc * pAttack = nullptr;
    const int nSkills = D2Common::ITEMS::Items::sgptDataTable->nNumSkills;
    for (int nSkill = 1; nSkill < nSkills && !pAttack; nSkill++) {
        if (!(D2Common::Skills::GetLine((eD2Skills)nSkill)->aFlagBytes[3] & 0x80)) {
            D2Common::Skills::AddSkill(pUnit, (eD2Skills)nSkill, 1, 0, szFile, 0);
            pAttack = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)nSkill);
        }
    }
    REQUIRE(pAttack != nullptr);
    // Unflagged: from Neutral the cancel goes idle (TownNeutral in town) and allows it; from GetHit
    // a move (index 2, not an attack index) is refused.
    D2Common::Units::SetCurrentSkill(pUnit, pAttack);
    D2Common::Units::ChangeAnimMode(pUnit, kNeutral);
    CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_WALK, 1, nullptr) == 1);
    CHECK(UnitGetMode(pUnit) == kTownNeutral);
    D2Common::Units::SetCurrentSkill(pUnit, pAttack);
    D2Common::Units::ChangeAnimMode(pUnit, kGetHit);
    CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_WALK, 1, nullptr) == 0);
    CHECK(UnitGetMode(pUnit) == kGetHit);
    // An attack index (7) is allowed exactly when the animation is near its end.
    const int32_t bNearEnd = Modes::PlrModesHasAnimEventLastOrComing5Frames(pGame, pUnit);
    CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_ATTACK1, 1, nullptr) == bNearEnd);
    // A flagged skill under the concentrate state (and no concentration aura) behaves like an
    // unflagged one: Neutral goes idle and allows it, GetHit refuses.
    if (D2Common::Skills::GetSkillsTxt(pFireBolt)->aFlagBytes[3] & 0x80) {
        D2Common::DATATBLS::ItemStats::SetState(pUnit, UNIT_STATE_CONCENTRATE, 1);
        D2Common::Units::SetCurrentSkill(pUnit, pFireBolt);
        D2Common::Units::ChangeAnimMode(pUnit, kGetHit);
        CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_WALK, 1, nullptr) == 0);
        D2Common::Units::ChangeAnimMode(pUnit, kNeutral);
        CHECK(Modes::PlrModesTryCancelModeAndMoveToLocation(pGame, pUnit, PMODE_WALK, 1, nullptr) == 1);
        CHECK(UnitGetMode(pUnit) == kTownNeutral);
        D2Common::DATATBLS::ItemStats::SetState(pUnit, UNIT_STATE_CONCENTRATE, 0);
    }
    D2Common::Units::SetCurrentSkill(pUnit, nullptr);
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    CHECK(UnitGetMode(pUnit) == kTownNeutral);
}

TEST_CASE("d2game player: without mana regeneration only manarecovery counts, and mana stops at 0") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestP2NoMana");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    Modes::PlrModesSetIdleMode(pGame, pUnit, PMODE_NEUTRAL, 0, 0);
    // sPlrModesRegenMana: UNIT_STATE_NOMANAREGEN skips the CharStats.txt part; UNITSTAT_manarecovery is
    // added either way, and the result is clamped to [-mana, max - mana].
    D2Common::DATATBLS::ItemStats::SetState(pUnit, UNIT_STATE_NOMANAREGEN, 1);
    SetStat(pUnit, UNITSTAT_mana, 0x200);
    Modes::PlrModesPeriodicStatRegen(pGame, pUnit, 0, 0);
    CHECK(Stat(pUnit, UNITSTAT_mana) == 0x200);
    SetStat(pUnit, UNITSTAT_manarecovery, 5);
    Modes::PlrModesPeriodicStatRegen(pGame, pUnit, 0, 0);
    CHECK(Stat(pUnit, UNITSTAT_mana) == 0x205);
    SetStat(pUnit, UNITSTAT_manarecovery, -(10 << 8));
    Modes::PlrModesPeriodicStatRegen(pGame, pUnit, 0, 0);
    CHECK(Stat(pUnit, UNITSTAT_mana) == 0);
    Modes::PlrModesPeriodicStatRegen(pGame, pUnit, 0, 0);
    CHECK(Stat(pUnit, UNITSTAT_mana) == 0);
    SetStat(pUnit, UNITSTAT_manarecovery, 0);
    D2Common::DATATBLS::ItemStats::SetState(pUnit, UNIT_STATE_NOMANAREGEN, 0);
    // With regeneration back the tick is max / (ManaRegen * 25), raised by manarecoverybonus:
    // +100% doubles it (D2ApplyPercent(base, 200, 100)).
    const int32_t nMaxMana = StatsEx::GetMaxManaFromUnit(pUnit);
    const D2CharStatsTxt * pCharStats = D2Common::ITEMS::Items::sgptDataTable->pTxtCharStats + 1;
    int32_t nBase = nMaxMana / (pCharStats->ManaRegen * 25);
    if (nBase < 1) {
        nBase = 1;
    }
    SetStat(pUnit, UNITSTAT_manarecoverybonus, 100);
    Modes::PlrModesPeriodicStatRegen(pGame, pUnit, 0, 0);
    CHECK(Stat(pUnit, UNITSTAT_mana) == 2 * nBase);
    SetStat(pUnit, UNITSTAT_manarecoverybonus, 0);
}
