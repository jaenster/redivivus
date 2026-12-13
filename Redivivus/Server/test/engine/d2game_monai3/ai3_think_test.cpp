// Redivivus' own code, not recovered from any Blizzard binary.
//
// Monster thinks of Monster/Ai AI.cpp and AiThink4.cpp called directly, each branch reached with the
// AI state, target, distance and seed it needs: the baboon's retreat (ThinkBaboon 0x005f0cd0), the
// regurgitator's corpse states (ThinkRegurgitator 0x005fa710), the mosquito nest (ThinkMosquitoNest
// 0x005e0260), Diablo's inferno reset (DiabloAiResetInfernoAndReattach 0x005e8480) and the shadow
// master's init (InitShadowMasterNoInit 0x005eb5c0).
#include "Redivivus/Server/test/engine/d2game_monai3/ai3_world.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/Monster/Monster.h"

using namespace d2game_monai3;
using d2game_units::Stat;
using d2game_units::UnitScope;

namespace {

namespace AI = D2Game::Monster::AI;

// monstats.txt rows.
constexpr int kFallen = 19;
constexpr int kBaboon = 48;          // baboon1, AI Baboon
constexpr int kRegurgitator = 307;   // regurgitator1, AI Regurgitator
constexpr int kSuckerNest = 334;     // suckernest1, AI MosquitoNest (Skill1 Nest)
constexpr int kShadowMaster = 418;   // shadowmaster, AI ShadowMaster (aip8 279, Shadow Master)

void SetLifePct(D2UnitStrc * p, int nPct) {
    const int nMax = D2Common::Stats::StatsEx::StatsGetCurrentStat(p, UNITSTAT_maxhp, 0);
    D2Common::Stats::StatsEx::SetUnitStat(p, UNITSTAT_hitpoints, nMax / 100 * nPct, 0);
}

}  // namespace

TEST_CASE("ai3 baboon: the retreat counter runs down and gives back the regeneration it took") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3bab1");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kBaboon, 5, 0, 0x5201);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    ::SGAMEDATA * pGame = f.Game();
    D2Common::Stats::StatsEx::SetUnitStat(pMon, UNITSTAT_hpregen, 40, 0);
    // nArgs[0] 3 at full life (> 0x4b percent): nArgs[0] - 1, nArgs[1] = 0, hpregen - nArgs[2]; out
    // of combat and above 0x4b percent the retreat ends, nArgs[0] = 0, and it walks back.
    pAi->nArgs[0] = 3;
    pAi->nArgs[1] = 1;
    pAi->nArgs[2] = 15;
    Think(&AI::ThinkBaboon, pGame, pMon, f.Player(), 10, 0);
    CHECK(V(pAi->nArgs[0]) == 0);
    CHECK(V(pAi->nArgs[1]) == 0);
    CHECK(Stat(pMon, UNITSTAT_hpregen) == 25);
    // Below 0x4b percent with turns left the regeneration stays and the retreat goes on.
    SetLifePct(pMon, 30);
    pAi->nArgs[0] = 3;
    pAi->nArgs[2] = 5;
    Think(&AI::ThinkBaboon, pGame, pMon, f.Player(), 10, 0);
    CHECK(V(pAi->nArgs[0]) == 2);
    CHECK(Stat(pMon, UNITSTAT_hpregen) == 25);
    // The last turn (nArgs[0] 1 -> 0) gives it back whatever the life.
    pAi->nArgs[0] = 1;
    Think(&AI::ThinkBaboon, pGame, pMon, f.Player(), 10, 0);
    CHECK(V(pAi->nArgs[0]) == 0);
    CHECK(Stat(pMon, UNITSTAT_hpregen) == 20);
    f.Free(pMon);
}

TEST_CASE("ai3 baboon: retreating and engaged it strikes one time in three, else keeps away") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3bab2");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kBaboon, 4, 1, 0x5202);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    ::SGAMEDATA * pGame = f.Game();
    SetLifePct(pMon, 30);
    int nStrike = 0;
    int nAway = 0;
    for (uint32_t nSeed = 1; nSeed <= 30; nSeed++) {
        CAPTURE(nSeed);
        ToNeutral(pGame, pMon);
        D2Game::Monster::SetAiState(pMon, 0);
        pAi->nArgs[0] = 4;
        pAi->nArgs[2] = 0;
        SetSeed(pMon, nSeed);
        // Engaged: roll % 100 < 0x21, then roll % 100 < aip4 Attack1 else Attack2; otherwise, at
        // distance 0x18 or more and not attacking, a roll for an approach and PlanNextAiMove(0x14).
        const uint32_t r0 = Roll(pMon, 0, 100), r1 = Roll(pMon, 1, 100);
        Think(&AI::ThinkBaboon, pGame, pMon, f.Player(), 30, 1);
        CHECK(V(pAi->nArgs[0]) == 3);
        if (r0 < 0x21) {
            CHECK(Mode(pMon) == ((int)r1 < Aip(pMon, pGame, 4) ? kModeAttack1 : kModeAttack2));
            nStrike++;
        } else {
            CHECK(Mode(pMon) != kModeAttack1);
            CHECK(Mode(pMon) != kModeAttack2);
            nAway++;
        }
    }
    CHECK(nStrike > 0);
    CHECK(nAway > 0);
    f.Free(pMon);
}

TEST_CASE("ai3 baboon: hurt while attacking it may start a retreat with boosted regeneration") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3bab3");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kBaboon, 3, -1, 0x5203);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    ::SGAMEDATA * pGame = f.Game();
    REQUIRE(Aip(pMon, pGame, 1) > 10);
    int nRetreats = 0;
    for (uint32_t nSeed = 1; nSeed <= 30; nSeed++) {
        CAPTURE(nSeed);
        ToNeutral(pGame, pMon);
        SetLifePct(pMon, 5);
        D2Common::Stats::StatsEx::SetUnitStat(pMon, UNITSTAT_hpregen, 64, 0);
        // AI state 3 is "attacking" (IsMonsterAttacking 0x005dd0e0).
        D2Game::Monster::SetAiState(pMon, 3);
        REQUIRE(AI::IsMonsterAttacking(pMon));
        pAi->nArgs[0] = 0;
        pAi->nArgs[1] = 0;
        pAi->nArgs[2] = 0;
        SetSeed(pMon, nSeed);
        // Life under aip1 percent and roll % 100 < 0x32: nArgs[0] = roll % 5 + 2, nArgs[2] =
        // aip5 * hpregen / 8 added to hpregen.
        const uint32_t r0 = Roll(pMon, 0, 100), r1 = Roll(pMon, 1, 5);
        Think(&AI::ThinkBaboon, pGame, pMon, f.Player(), 3, 1);
        if (r0 < 0x32) {
            const int nBonus = Aip(pMon, pGame, 5) * 64 / 8;
            CHECK(V(pAi->nArgs[0]) == (int)r1 + 2);
            CHECK(V(pAi->nArgs[2]) == nBonus);
            CHECK(Stat(pMon, UNITSTAT_hpregen) == 64 + nBonus);
            nRetreats++;
        } else {
            CHECK(V(pAi->nArgs[0]) == 0);
            CHECK(Stat(pMon, UNITSTAT_hpregen) == 64);
        }
    }
    CHECK(nRetreats > 0);
    // Without regeneration the retreat stores no bonus.
    SetLifePct(pMon, 5);
    D2Common::Stats::StatsEx::SetUnitStat(pMon, UNITSTAT_hpregen, 0, 0);
    for (uint32_t nSeed = 1; nSeed <= 30; nSeed++) {
        D2Game::Monster::SetAiState(pMon, 3);
        pAi->nArgs[0] = 0;
        pAi->nArgs[2] = 7;
        SetSeed(pMon, nSeed);
        if (Roll(pMon, 0, 100) < 0x32) {
            Think(&AI::ThinkBaboon, pGame, pMon, f.Player(), 3, 1);
            CHECK(V(pAi->nArgs[2]) == 0);
            CHECK(V(pAi->nArgs[0]) >= 2);
            break;
        }
    }
    D2Game::Monster::SetAiState(pMon, 0);
    f.Free(pMon);
}

TEST_CASE("ai3 regurgitator: the corpse states fall back to 0 when the corpse is gone") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3reg1");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kRegurgitator, 5, 0, 0x5204);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    ::SGAMEDATA * pGame = f.Game();
    // State 5: a last step toward the target, then 0.
    pAi->nArgs[0] = 5;
    Think(&AI::ThinkRegurgitator, pGame, pMon, f.Player(), 5, 0);
    CHECK(V(pAi->nArgs[0]) == 0);
    // States 2 and 3 with no unit under nArgs[1]: all three arguments 0.
    for (int nState = 2; nState <= 3; nState++) {
        CAPTURE(nState);
        pAi->nArgs[0] = nState;
        pAi->nArgs[1] = 0x7ffffff0;
        pAi->nArgs[2] = 3;
        Think(&AI::ThinkRegurgitator, pGame, pMon, f.Player(), 5, 0);
        CHECK(V(pAi->nArgs[0]) == 0);
        CHECK(V(pAi->nArgs[1]) == 0);
        CHECK(V(pAi->nArgs[2]) == 0);
    }
    // State 4: out of combat Attack2 and state 5; in combat it only closes in.
    pAi->nArgs[0] = 4;
    Think(&AI::ThinkRegurgitator, pGame, pMon, f.Player(), 5, 1);
    CHECK(V(pAi->nArgs[0]) == 4);
    ToNeutral(pGame, pMon);
    Think(&AI::ThinkRegurgitator, pGame, pMon, f.Player(), 5, 0);
    CHECK(V(pAi->nArgs[0]) == 5);
    CHECK(Mode(pMon) == kModeAttack2);
    f.Free(pMon);
}

TEST_CASE("ai3 regurgitator: a dead monster is walked to, then eaten") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3reg2");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kRegurgitator, 3, 0, 0x5205);
    REQUIRE(pMon != nullptr);
    D2UnitStrc * pCorpse = f.Spawn(kFallen, 12, 0, 0x5206, (int)kModeDead);
    REQUIRE(pCorpse != nullptr);
    REQUIRE(Mode(pCorpse) == kModeDead);
    REQUIRE(AI::GetDistanceBetween(pMon, pCorpse) > 4);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    ::SGAMEDATA * pGame = f.Game();
    // State 2, corpse farther than 4: a step toward it, nArgs[2] + 1, state 3, think in 8.
    pAi->nArgs[0] = 2;
    pAi->nArgs[1] = (int)pCorpse->nUnitGUID;
    pAi->nArgs[2] = 0;
    Think(&AI::ThinkRegurgitator, pGame, pMon, f.Player(), 5, 0);
    CHECK(V(pAi->nArgs[0]) == 3);
    CHECK(V(pAi->nArgs[2]) == 1);
    CHECK(ThinkIn(pGame, pMon) == 8);
    // More than 5 tries: give up, all 0.
    pAi->nArgs[0] = 2;
    pAi->nArgs[2] = 6;
    Think(&AI::ThinkRegurgitator, pGame, pMon, f.Player(), 5, 0);
    CHECK(V(pAi->nArgs[0]) == 0);
    CHECK(V(pAi->nArgs[1]) == 0);
    // State 3 with the corpse: Skill1 cast on it, state 4.
    pAi->nArgs[0] = 3;
    pAi->nArgs[1] = (int)pCorpse->nUnitGUID;
    Think(&AI::ThinkRegurgitator, pGame, pMon, f.Player(), 5, 0);
    CHECK(V(pAi->nArgs[0]) == 4);
    f.Free(pMon);
    f.Free(pCorpse);
}

TEST_CASE("ai3 regurgitator: with no corpse about, state 0 attacks or waits by aip1 and aip3") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3reg3");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.SpawnInReach(kRegurgitator, 0x5207);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    ::SGAMEDATA * pGame = f.Game();
    int nWait = 0;
    for (uint32_t nSeed = 1; nSeed <= 30; nSeed++) {
        CAPTURE(nSeed);
        ToNeutral(pGame, pMon);
        pAi->nArgs[0] = 0;
        SetSeed(pMon, nSeed);
        const uint32_t r0 = Roll(pMon, 0, 100);
        // Engaged: roll < aip1 Attack1, else PlanNextAiMove(0xf).
        Think(&AI::ThinkRegurgitator, pGame, pMon, f.Player(), 1, 1);
        if ((int)r0 < Aip(pMon, pGame, 1)) {
            CHECK(Mode(pMon) == kModeAttack1);
        } else {
            CHECK(ThinkIn(pGame, pMon) == 15);
            nWait++;
        }
        // Not engaged: roll < aip3 a walk to the target, else PlanNextAiMove(8).
        ToNeutral(pGame, pMon);
        SetSeed(pMon, nSeed + 100);
        const uint32_t r1 = Roll(pMon, 0, 100);
        Think(&AI::ThinkRegurgitator, pGame, pMon, f.Player(), 1, 0);
        if ((int)r1 >= Aip(pMon, pGame, 3)) {
            CHECK(Mode(pMon) == kModeNeutral);
            CHECK(ThinkIn(pGame, pMon) == 8);
        }
        CHECK(V(pAi->nArgs[0]) == 0);
    }
    CHECK(nWait > 0);
    // State 1 with no corpse: roll < 0x14 resets to 0, else a random step and state 1 stays.
    for (uint32_t nSeed = 1; nSeed <= 20; nSeed++) {
        ToNeutral(pGame, pMon);
        pAi->nArgs[0] = 1;
        SetSeed(pMon, nSeed);
        const uint32_t r0 = Roll(pMon, 0, 100);
        Think(&AI::ThinkRegurgitator, pGame, pMon, f.Player(), 1, 0);
        CHECK(V(pAi->nArgs[0]) == (r0 < 0x14 ? 0 : 1));
    }
    f.Free(pMon);
}

TEST_CASE("ai3 nest: the mosquito nest waits out of range, on cooldown and past its spawn cap") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3nest");
    REQUIRE(f.Ok());
    // CreateUnit refuses the nest rows (enabled is empty); a fallen carries the think.
    D2UnitStrc * pMon = f.Spawn(kFallen, 6, 0, 0x5208);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    ::SGAMEDATA * pGame = f.Game();
    pAi->nArgs[0] = 0;
    pAi->nArgs[1] = 0;
    // Farther than aip2: PlanNextAiMove(0x19).
    ThinkAs(&AI::ThinkMosquitoNest, pGame, pMon, kSuckerNest, f.Player(), Aip(kSuckerNest, pGame, 2) + 1, 0);
    CHECK(ThinkIn(pGame, pMon) == 25);
    CHECK(Mode(pMon) == kModeNeutral);
    // In range, cooldown (nArgs[0]) not yet past: the same wait, the count untouched.
    pAi->nArgs[0] = (int)pGame->dwGameFrame + 50;
    ThinkAs(&AI::ThinkMosquitoNest, pGame, pMon, kSuckerNest, f.Player(), 3, 0);
    CHECK(ThinkIn(pGame, pMon) == 25);
    CHECK(V(pAi->nArgs[1]) == 0);
    // More spawns than aip1: UNITFLAG_NOTC set (CommandSkillAtPosition follows).
    pMon->eUnitFlags &= ~UNITFLAG_NOTC;
    pAi->nArgs[1] = Aip(kSuckerNest, pGame, 1) + 1;
    ThinkAs(&AI::ThinkMosquitoNest, pGame, pMon, kSuckerNest, f.Player(), 3, 0);
    CHECK((V(pMon->eUnitFlags) & UNITFLAG_NOTC) != 0);
    pMon->eUnitFlags &= ~UNITFLAG_NOTC;
    // At aip1 exactly it is not past the cap.
    pAi->nArgs[1] = Aip(kSuckerNest, pGame, 1);
    ThinkAs(&AI::ThinkMosquitoNest, pGame, pMon, kSuckerNest, f.Player(), 3, 0);
    CHECK((V(pMon->eUnitFlags) & UNITFLAG_NOTC) == 0);
    f.Free(pMon);
}

TEST_CASE("ai3 diablo: the inferno reset clears the state and keeps the home command") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3dres");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kFallen, 5, 1, 0x5209);
    REQUIRE(pMon != nullptr);
    ::SGAMEDATA * pGame = f.Game();
    const POINT tAt = Coords(pMon);
    D2MonsterAiCmdStrc tCmd;
    memset(&tCmd, 0, sizeof(tCmd));
    tCmd.nCmdArg[0] = 10;
    tCmd.nCmdArg[1] = tAt.x + 2;
    tCmd.nCmdArg[2] = tAt.y + 3;
    if (!D2Game::Ai::AiGeneral::FindMonsterAiCmd(pMon, 10, 0)) {
        D2Game::Ai::AiGeneral::CreateAiCmdAndFill(pGame, pMon, &tCmd);
    }
    D2MonsterAiCmdStrc * pHome = D2Game::Ai::AiGeneral::FindMonsterAiCmd(pMon, 10, 0);
    REQUIRE(pHome != nullptr);
    const int nHomeX = pHome->nCmdArg[1];
    const int nHomeY = pHome->nCmdArg[2];
    D2Common::DATATBLS::ItemStats::SetState(pMon, STATE_inferno, 1);
    REQUIRE(D2Common::DATATBLS::ItemStats::StatsGetState(pMon, STATE_inferno));
    Think(&AI::DiabloAiResetInfernoAndReattach, pGame, pMon, f.Player(), 5, 0);
    CHECK_FALSE(D2Common::DATATBLS::ItemStats::StatsGetState(pMon, STATE_inferno));
    // The command type 10 with the same spot is there after the AI was re-attached.
    pHome = D2Game::Ai::AiGeneral::FindMonsterAiCmd(pMon, 10, 0);
    REQUIRE(pHome != nullptr);
    CHECK(pHome->nCmdArg[1] == nHomeX);
    CHECK(pHome->nCmdArg[2] == nHomeY);
    // PlanNextAiMove(1).
    CHECK(ThinkIn(pGame, pMon) == 1);
    CHECK(Mode(pMon) == kModeNeutral);
    f.Free(pMon);
}

TEST_CASE("ai3 shadow: the shadow master init takes the owner's skill level and selects Attack") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3shm");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kFallen, 5, -1, 0x520a);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    ::SGAMEDATA * pGame = f.Game();
    // No owner: nArgs[2] = 1 and nothing else.
    pAi->nArgs[2] = 9;
    ThinkAs(&AI::InitShadowMasterNoInit, pGame, pMon, kShadowMaster, f.Player(), 0, 0);
    CHECK(V(pAi->nArgs[2]) == 1);
    // A player owner without the aip8 skill (279, a sorceress has none): nArgs[2] stays 1, Attack is
    // added if missing and selected left, no right skill.
    const int nSavedGuid = pAi->nOwnerGUIDEx;
    const eD2UnitType eSavedType = pAi->eOwnerTypeEx;
    pAi->nOwnerGUIDEx = (int)f.Player()->nUnitGUID;
    pAi->eOwnerTypeEx = UNIT_PLAYER;
    REQUIRE(D2Game::Ai::AiGeneral::GetOwnerUnit(pMon) == f.Player());
    pAi->nArgs[2] = 9;
    ThinkAs(&AI::InitShadowMasterNoInit, pGame, pMon, kShadowMaster, f.Player(), 0, 0);
    CHECK(V(pAi->nArgs[2]) == 1);
    D2SkillStrc * pAttack = D2Common::Skills::GetSkillByIdAndOwner(pMon, SKILL_Attack, -1);
    REQUIRE(pAttack != nullptr);
    CHECK(D2Common::Units::GetLeftSkill(pMon) == pAttack);
    pAi->nOwnerGUIDEx = nSavedGuid;
    pAi->eOwnerTypeEx = eSavedType;
    f.Free(pMon);
}
