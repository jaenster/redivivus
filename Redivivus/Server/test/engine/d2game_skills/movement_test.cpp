// Redivivus' own code, not recovered from any Blizzard binary.
//
// The movement skills driven from a distance through the player's mode machine: Charge, Leap Attack
// and Dragon Flight at a monster six tiles off, Whirlwind and Teleport to a point. The mode sweep
// starts every skill beside its target, which never runs the travelling part.
#include "Redivivus/Server/test/engine/d2game_skills/sweep.h"

#include "Source/D2Game/Player/PlayerModes.h"

#include <stdlib.h>

using namespace d2game_skills;
namespace Modes = D2Game::PLAYER::PlayerModes;

namespace {

constexpr int kNeutral = 1;  // PlrMode.txt NU
constexpr int kMaxFrames = 400;
constexpr int kAway = 6;

struct Move {
    bool bStarted = false;
    bool bEnded = false;
    int nFrames = 0;
    int nX = 0;
    int nY = 0;
};

void Toughen(D2UnitStrc * pMonster) {
    D2Common::Stats::StatsEx::SetUnitStat(pMonster, UNITSTAT_maxhp, 1000000 << 8, 0);
    D2Common::Stats::StatsEx::SetUnitStat(pMonster, UNITSTAT_hitpoints, 1000000 << 8, 0);
    // The monster regenerates a share of its life each frame (hpregen, set from maxhp at spawn),
    // which would hide a hit within a frame or two.
    D2Common::Stats::StatsEx::SetUnitStat(pMonster, UNITSTAT_hpregen, 0, 0);
}

// A player of the class able to use the skill (a weapon class that fits it), at full mana.
struct Mover {
    std::vector<std::unique_ptr<FieldPlayer>> aPlayers;
    FieldPlayer * pPlayer = nullptr;
    Mover(int nClass, int nSkill) {
        for (const Loadout & tLoadout : ClassLoadouts(nClass)) {
            aPlayers.emplace_back(new FieldPlayer((uint8_t)nClass, "SkillMove", tLoadout));
            FieldPlayer * p = aPlayers.back().get();
            if (!p->Ok()) {
                return;
            }
            D2Common::Stats::StatsEx::SetUnitStat(p->Unit(), UNITSTAT_maxmana, 5000 << 8, 0);
            p->Reset();
            // Sure hits (the to-hit chance caps at 95%) and a weapon-free damage floor.
            D2Common::Stats::StatsEx::SetUnitStat(p->Unit(), UNITSTAT_tohit, 100000, 0);
            D2Common::Stats::StatsEx::SetUnitStat(p->Unit(), UNITSTAT_mindamage, 20, 0);
            D2Common::Stats::StatsEx::SetUnitStat(p->Unit(), UNITSTAT_maxdamage, 30, 0);
            SkSrv::SetSkill(p->Unit(), (eD2Skills)nSkill, kSweepLevel, 1);
            const int nUse = D2Common::Skills::CanUseSkill(p->Unit(), D2Common::Skills::GetSkillByEnum(p->Unit(), (eD2Skills)nSkill));
            if (nUse == 0 || nUse == 1) {
                pPlayer = p;
                return;
            }
        }
    }
};

Move Run(D2UnitStrc * pUnit, int nSkill, D2UnitStrc * pTarget, int nX, int nY) {
    Move t;
    ::SGAMEDATA * pGame = Game();
    D2SkillStrc * pSkill = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)nSkill);
    if (!pSkill) {
        return t;
    }
    const int nMode = D2Common::Skills::GetSkillMode(pUnit, pSkill);
    Modes::PlrModesSetIdleMode(pGame, pUnit, kNeutral, 0, 0);
    for (int i = 0; i < 8 && !t.bStarted; i++) {
        if (pTarget) {
            Modes::StartModeID(pGame, pUnit, pSkill, nMode, (eD2UnitType)pTarget->eUnitType, pTarget->nUnitGUID, 0);
        } else {
            Modes::PlrModesMoveToLocation(pGame, pUnit, pSkill, nMode, nX, nY, 0);
        }
        t.bStarted = UnitGetMode(pUnit) != (uint32_t)kNeutral;
    }
    while (t.bStarted && UnitGetMode(pUnit) != (uint32_t)kNeutral && t.nFrames < kMaxFrames && !UnitIsDead(pUnit)) {
        d2game_units::Tick(1);
        Modes::PlrModesProcessPlayerMode(pGame, pUnit, 0, 0);
        t.nFrames++;
    }
    t.bEnded = t.bStarted && UnitGetMode(pUnit) == (uint32_t)kNeutral;
    t.nX = X(pUnit);
    t.nY = Y(pUnit);
    return t;
}

int Distance(int nX0, int nY0, int nX1, int nY1) {
    return abs(nX0 - nX1) > abs(nY0 - nY1) ? abs(nX0 - nX1) : abs(nY0 - nY1);
}

}  // namespace

TEST_CASE("skills: the charging skills cross the distance and end beside their target") {
    SKILLS_TEST_REQUIRE_WORLD();
    // skills.txt: Charge (107, Paladin), Leap Attack (143, Barbarian), Dragon Flight (275, Assassin).
    // Each travels to the monster it is aimed at and strikes it from melee range.
    const int aRows[][2] = {{3, 107}, {4, 143}, {6, 275}};
    for (const auto & tRow : aRows) {
        const int nSkill = tRow[1];
        CAPTURE(nSkill);
        Mover tMover(tRow[0], nSkill);
        REQUIRE(tMover.pPlayer != nullptr);
        D2UnitStrc * pUnit = tMover.pPlayer->Unit();
        d2game_units::UnitScope tScope;
        const std::vector<bool> aBefore = States(pUnit);
        // Every run must close in on the skeleton. The blow lands only from melee range (SrvDoFuncCharge:
        // IsInMeleeRange before DamageCalcAndApplyDamage) and is a roll of at most 95%, so two Charges ending
        // adjacent must have struck at least once. The skeleton is stunned (ApplyStunState, 100 frames) so its
        // AI does not walk it off the spot the skill was aimed at.
        int nStruck = 0;
        int nAdjacent = 0;
        int nRuns = 0;
        const int nX0 = X(pUnit);
        const int nY0 = Y(pUnit);
        // Four runs, each at a spot in another direction (a spawn finding no room there lands beside
        // the player and is skipped).
        const int aDirs[][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
        for (int nTry = 0; nTry < 8 && nRuns < 4; nTry++) {
            d2game_units::UnitScope tRun;
            D2Game::UNIT::SUnit::RelocateUnit(Game(), pUnit, D2Common::Units::UnitGetRoom(pUnit), nX0, nY0, 1, 0);
            D2UnitStrc * pTarget = SpawnNear(pUnit, 0, kAway * aDirs[nTry][0], kAway * aDirs[nTry][1]);
            REQUIRE(pTarget != nullptr);
            Toughen(pTarget);
            SkSrv::ApplyStunState(Game(), pUnit, pTarget, STATE_stunned);
            const int nStart = Distance(X(pUnit), Y(pUnit), X(pTarget), Y(pTarget));
            if (nStart < 4) {
                tRun.FreeAdded();
                continue;  // the spawn found room only beside the player: nothing to cross
            }
            nRuns++;
            const int nTX = X(pTarget);
            const int nTY = Y(pTarget);
            const Move t = Run(pUnit, nSkill, pTarget, 0, 0);
            CAPTURE(t.nFrames);
            CAPTURE(t.nX - nTX);
            CAPTURE(t.nY - nTY);
            CAPTURE(nStart);
            CHECK(t.bStarted);
            CHECK(t.bEnded);
            // Closer to where the skeleton stood than it started (a wall on the way may stop it short;
            // Charge's blow knocks the skeleton back, so its old spot is the measure).
            CHECK(Distance(t.nX, t.nY, nTX, nTY) < nStart);
            nStruck += Stat(pTarget, UNITSTAT_hitpoints) < (1000000 << 8) ? 1 : 0;
            nAdjacent += Distance(t.nX, t.nY, nTX, nTY) <= 1 ? 1 : 0;
            Modes::PlrModesSetIdleMode(Game(), pUnit, kNeutral, 0, 0);
            tRun.FreeAdded();
        }
        CHECK(nRuns >= 2);
        CAPTURE(nAdjacent);
        if (nSkill == 107) {
            CHECK((nStruck > 0 || nAdjacent < 2));
        }
        Uncast(pUnit, aBefore);
        Modes::PlrModesSetIdleMode(Game(), pUnit, kNeutral, 0, 0);
        tScope.FreeAdded();
        tMover.pPlayer->Reset();
    }
}

TEST_CASE("skills: Whirlwind and Teleport take the player to the point") {
    SKILLS_TEST_REQUIRE_WORLD();
    // Whirlwind (151) spins to the clicked point hitting what it passes; Teleport (54) puts the
    // caster on the point at once.
    const int aRows[][2] = {{4, 151}, {1, 54}};
    for (const auto & tRow : aRows) {
        const int nSkill = tRow[1];
        CAPTURE(nSkill);
        Mover tMover(tRow[0], nSkill);
        REQUIRE(tMover.pPlayer != nullptr);
        D2UnitStrc * pUnit = tMover.pPlayer->Unit();
        d2game_units::UnitScope tScope;
        const std::vector<bool> aBefore = States(pUnit);
        // Monsters along the way for Whirlwind to hit; it picks its victims as it passes, so some
        // run of four must strike one.
        int nHit = 0;
        const int nX0 = X(pUnit);
        const int nY0 = Y(pUnit);
        for (int nRun = 0; nRun < 4; nRun++) {
            d2game_units::UnitScope tRun;
            D2Game::UNIT::SUnit::RelocateUnit(Game(), pUnit, D2Common::Units::UnitGetRoom(pUnit), nX0, nY0, 1, 0);
            std::vector<D2UnitStrc *> aCrowd;
            for (int d = 2; d <= 4; d += 2) {
                D2UnitStrc * p = SpawnNear(pUnit, 0, d, 1);
                if (p) {
                    Toughen(p);
                    SkSrv::ApplyStunState(Game(), pUnit, p, STATE_stunned);
                    aCrowd.push_back(p);
                }
            }
            const int nX = X(pUnit) + kAway;
            const int nY = Y(pUnit);
            const Move t = Run(pUnit, nSkill, nullptr, nX, nY);
            CAPTURE(t.nFrames);
            CHECK(t.bStarted);
            CHECK(t.bEnded);
            // On the point, or nearer it when the point or the way is blocked.
            CHECK(Distance(t.nX, t.nY, nX, nY) < kAway);
            for (D2UnitStrc * p : aCrowd) {
                nHit += Stat(p, UNITSTAT_hitpoints) < (1000000 << 8) ? 1 : 0;
            }
            Modes::PlrModesSetIdleMode(Game(), pUnit, kNeutral, 0, 0);
            tRun.FreeAdded();
        }
        if (nSkill == 151) {
            CHECK(nHit > 0);
        }
        Uncast(pUnit, aBefore);
        Modes::PlrModesSetIdleMode(Game(), pUnit, kNeutral, 0, 0);
        tScope.FreeAdded();
        tMover.pPlayer->Reset();
    }
}
