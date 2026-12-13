// Redivivus' own code, not recovered from any Blizzard binary.
//
// Every player skill driven through the player's mode machine as a client's skill request drives it:
// StartModeID (or PlrModesMoveToLocation for a point) in the skill's PlrMode, then the per-frame mode
// callback until the player is back in Neutral. This runs the movement skills (Leap, Charge,
// Whirlwind, Teleport, Dragon Flight) frame by frame, which a single start-and-do call cannot.
#include "Redivivus/Server/test/engine/d2game_skills/sweep.h"

#include "Source/D2Game/Player/PlayerModes.h"

#include <stdlib.h>

using namespace d2game_skills;
namespace Modes = D2Game::PLAYER::PlayerModes;

namespace {

constexpr int kNeutral = 1;  // PlrMode.txt NU, the idle mode outside town
constexpr int kMaxFrames = 400;
constexpr int kLeap = 132;

// Rows the mode machine refuses to start from a server-side request here: Find Potion (131) and Grim
// Ward (150) take the corpse through their SelectProc on the client. The direct cast sweep covers them.
bool NotDriven(int nSkill) {
    return nSkill == 131 || nSkill == 150;
}

struct ModeRow {
    int nSkill = 0;
    bool bStarted = false;   // the player entered the skill's mode
    bool bEnded = false;     // and came back to Neutral within kMaxFrames
    int nFrames = 0;
    std::vector<int> aMissiles;  // missile classes seen while the mode ran
    bool bAlive = true;
    int nMovedX = 0;
    int nMovedY = 0;
};

void Toughen(D2UnitStrc * pMonster) {
    D2Common::Stats::StatsEx::SetUnitStat(pMonster, UNITSTAT_maxhp, 1000000 << 8, 0);
    D2Common::Stats::StatsEx::SetUnitStat(pMonster, UNITSTAT_hitpoints, 1000000 << 8, 0);
}

// Starts the skill's mode at pTarget (or at the point beside it when the skill wants a location) and
// runs it to its end.
ModeRow Drive(D2UnitStrc * pUnit, int nSkill, D2UnitStrc * pTarget, bool bAtPoint) {
    ModeRow t;
    t.nSkill = nSkill;
    ::SGAMEDATA * pGame = Game();
    SkSrv::SetSkill(pUnit, (eD2Skills)nSkill, kSweepLevel, 1);
    D2SkillStrc * pSkill = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)nSkill);
    if (!pSkill) {
        return t;
    }
    const int nMode = D2Common::Skills::GetSkillMode(pUnit, pSkill);
    const int nX0 = X(pUnit);
    const int nY0 = Y(pUnit);
    Modes::PlrModesSetIdleMode(pGame, pUnit, kNeutral, 0, 0);
    if (bAtPoint || !pTarget) {
        Modes::PlrModesMoveToLocation(pGame, pUnit, pSkill, nMode, pTarget ? X(pTarget) : nX0 + 4, pTarget ? Y(pTarget) + 1 : nY0, 0);
    } else {
        Modes::StartModeID(pGame, pUnit, pSkill, nMode, (eD2UnitType)pTarget->eUnitType, pTarget->nUnitGUID, 0);
    }
    t.bStarted = UnitGetMode(pUnit) != (uint32_t)kNeutral;
    // A start function that rolls to hit refuses the start on a miss (SrvStFuncDragonTail returns 0
    // without result flag 1); the hit roll is at most 95%, so a few tries.
    for (int i = 0; i < 8 && !t.bStarted && !bAtPoint && pTarget; i++) {
        Modes::StartModeID(pGame, pUnit, pSkill, nMode, (eD2UnitType)pTarget->eUnitType, pTarget->nUnitGUID, 0);
        t.bStarted = UnitGetMode(pUnit) != (uint32_t)kNeutral;
    }
    // Self and summon skills refuse a unit target (a client sends them at a point).
    if (!t.bStarted && !bAtPoint && pTarget) {
        Modes::PlrModesMoveToLocation(pGame, pUnit, pSkill, nMode, X(pTarget), Y(pTarget) + 1, 0);
        t.bStarted = UnitGetMode(pUnit) != (uint32_t)kNeutral;
    }
    std::set<std::pair<int, uint32_t>> tSeen = d2game_units::AllUnits();
    // The target can go during a frame (a corpse skill such as Raise Skeleton frees its corpse):
    // looked up again by its type and GUID each frame.
    const eD2UnitType eTargetType = pTarget ? (eD2UnitType)pTarget->eUnitType : UNIT_MONSTER;
    const uint32_t nTargetGuid = pTarget ? pTarget->nUnitGUID : 0;
    while (t.bStarted && UnitGetMode(pUnit) != (uint32_t)kNeutral && t.nFrames < kMaxFrames && !UnitIsDead(pUnit)) {
        pTarget = pTarget ? D2Game::UNIT::SUnit::FindUnitFromTable(pGame, eTargetType, nTargetGuid) : nullptr;
        if (pTarget && pTarget->eUnitType == UNIT_MONSTER && !UnitIsDead(pTarget)) {
            Toughen(pTarget);
        }
        d2game_units::Tick(1);
        Modes::PlrModesProcessPlayerMode(pGame, pUnit, 0, 0);
        for (D2UnitStrc * p : d2game_units::UnitsOfType(UNIT_MISSILE)) {
            if (tSeen.insert(std::make_pair((int)UNIT_MISSILE, p->nUnitGUID)).second) {
                t.aMissiles.push_back(p->nClassId);
            }
        }
        t.nFrames++;
    }
    t.bEnded = t.bStarted && UnitGetMode(pUnit) == (uint32_t)kNeutral;
    t.bAlive = !UnitIsDead(pUnit);
    t.nMovedX = X(pUnit) - nX0;
    t.nMovedY = Y(pUnit) - nY0;
    return t;
}

// Drives every non-passive skill of the class (its skills.txt charclass) at a fresh skeleton, a corpse
// for the corpse skills, or a point for the rest.
std::vector<ModeRow> ModeSweep(int nClass) {
    std::vector<ModeRow> aRows;
    std::vector<std::unique_ptr<FieldPlayer>> aPlayers;
    for (const Loadout & tLoadout : ClassLoadouts(nClass)) {
        aPlayers.emplace_back(new FieldPlayer((uint8_t)nClass, "SkillMode", tLoadout));
        if (!aPlayers.back()->Ok()) {
            return aRows;
        }
        // Mana for the dearest skill (the mode refuses to start what the player cannot pay for).
        D2Common::Stats::StatsEx::SetUnitStat(aPlayers.back()->Unit(), UNITSTAT_maxmana, 5000 << 8, 0);
        aPlayers.back()->Reset();
    }
    for (int nSkill = 0; nSkill < SkillCount(); nSkill++) {
        D2SkillsTxt * pTxt = SkillTxt(nSkill);
        if (pTxt->charclass != nClass || SkillFlag(pTxt, kFlagPassive) || SkillFlag(pTxt, kFlagTargetItem) || NotDriven(nSkill)) {
            continue;
        }
        FieldPlayer * pPlayer = aPlayers[0].get();
        int nUse = 0;
        for (auto & p : aPlayers) {
            SkSrv::SetSkill(p->Unit(), (eD2Skills)nSkill, kSweepLevel, 1);
            nUse = D2Common::Skills::CanUseSkill(p->Unit(), D2Common::Skills::GetSkillByEnum(p->Unit(), (eD2Skills)nSkill));
            if (nUse != 2) {
                pPlayer = p.get();
                break;
            }
        }
        if (nUse != 0 && nUse != 1) {
            continue;  // a shape skill outside its shape, or no weapon for it
        }
        D2UnitStrc * pUnit = pPlayer->Unit();
        d2game_units::UnitScope tScope;
        const std::vector<bool> aBefore = States(pUnit);
        D2UnitStrc * pTarget = nullptr;
        if (SkillFlag(pTxt, kFlagTargetCorpse)) {
            pTarget = SpawnCorpse(pUnit, pUnit, 0, 3, 0);
        } else if (nSkill != kLeap) {
            pTarget = SpawnNear(pUnit, 0, 2, 0);
            if (pTarget) {
                Toughen(pTarget);
                // Beside it, so a melee skill starts without the walk to the target.
                D2Game::UNIT::SUnit::RelocateUnit(Game(), pUnit, D2Common::Units::UnitGetRoom(pTarget), X(pTarget) - 1, Y(pTarget), 1, 0);
            }
        }
        // A skill whose mode is a point skill on the client (left-side casts like Teleport) still
        // takes a unit target here; StartModeID aims at the unit's position.
        // Leap ends only on its destination tile (sUpdateLeap), so it goes to a free point, not onto
        // the skeleton's tile; the client sends it at a point too.
        // Two more skeletons beside the target for the area and multi-target skills.
        std::vector<D2UnitStrc *> aCrowd;
        if (pTarget && pTarget->eUnitType == UNIT_MONSTER && !UnitIsDead(pTarget)) {
            aCrowd.push_back(pTarget);
            for (int d : {1, -1}) {
                D2UnitStrc * p = SpawnNear(pTarget, 0, 1, d);
                if (p) {
                    Toughen(p);
                    aCrowd.push_back(p);
                }
            }
        }
        ModeRow t = nSkill == kLeap ? Drive(pUnit, nSkill, nullptr, true) : Drive(pUnit, nSkill, pTarget, false);
        // A summon cast twice more meets its pet limit (the oldest goes, or the cast is refused). The
        // corpse summons used their corpse up.
        if (pTxt->summon >= 0 && t.bEnded && !SkillFlag(pTxt, kFlagTargetCorpse)) {
            for (int i = 0; i < 2; i++) {
                const ModeRow tAgain = Drive(pUnit, nSkill, pTarget, false);
                CAPTURE(nSkill);
                CAPTURE(tAgain.bStarted);
                CHECK(tAgain.bEnded);
            }
        }
        // What the cast left behind (missiles, auras, summons) runs on for a second.
        for (int i = 0; i < 25; i++) {
            for (D2UnitStrc * p : aCrowd) {
                if (D2Game::UNIT::SUnit::FindUnitFromTable(Game(), UNIT_MONSTER, p->nUnitGUID) == p && !UnitIsDead(p)) {
                    Toughen(p);
                }
            }
            d2game_units::Tick(1);
            Modes::PlrModesProcessPlayerMode(Game(), pUnit, 0, 0);
        }
        if (nSkill == kLeap) {
            // Drive's point is four tiles east of the start: Leap lands there.
            CHECK(t.nMovedX == 4);
            CHECK(t.nMovedY == 0);
        }
        aRows.push_back(t);
        Uncast(pUnit, aBefore);
        Modes::PlrModesSetIdleMode(Game(), pUnit, kNeutral, 0, 0);
        tScope.FreeAdded();
        pPlayer->Reset();
    }
    return aRows;
}

// What every driven row is held to: the mode began and came back to Neutral (every PlrMode animation
// ends: PlrModesModeCallbackAttackSkill returns 2 at the sequence end), the player is alive, and a
// skill whose srvmissile is a valid missiles.txt row made at least one missile of it.
void CheckModeRows(const std::vector<ModeRow> & aRows) {
    for (const ModeRow & t : aRows) {
        CAPTURE(t.nSkill);
        CAPTURE(t.nFrames);
        CHECK(t.bStarted);
        CHECK(t.bEnded);
        CHECK(t.bAlive);
        const D2SkillsTxt * pTxt = SkillTxt(t.nSkill);
        if (t.bEnded && pTxt->srvmissile[0] >= 0 && pTxt->srvmissile[0] < MissileCount()) {
            CHECK(Contains(t.aMissiles, pTxt->srvmissile[0]));
        }
    }
}

}  // namespace

TEST_CASE("skills: every Amazon skill runs its mode to the end") {
    SKILLS_TEST_REQUIRE_WORLD();
    const std::vector<ModeRow> aRows = ModeSweep(0);
    CHECK(aRows.size() >= 20);
    CheckModeRows(aRows);
}

TEST_CASE("skills: every Sorceress skill runs its mode to the end") {
    SKILLS_TEST_REQUIRE_WORLD();
    const std::vector<ModeRow> aRows = ModeSweep(1);
    CHECK(aRows.size() >= 20);
    CheckModeRows(aRows);
}

TEST_CASE("skills: every Necromancer skill runs its mode to the end") {
    SKILLS_TEST_REQUIRE_WORLD();
    const std::vector<ModeRow> aRows = ModeSweep(2);
    CHECK(aRows.size() >= 20);
    CheckModeRows(aRows);
}

TEST_CASE("skills: every Paladin skill runs its mode to the end") {
    SKILLS_TEST_REQUIRE_WORLD();
    const std::vector<ModeRow> aRows = ModeSweep(3);
    CHECK(aRows.size() >= 9);
    CheckModeRows(aRows);
}

TEST_CASE("skills: every Barbarian skill runs its mode to the end") {
    SKILLS_TEST_REQUIRE_WORLD();
    const std::vector<ModeRow> aRows = ModeSweep(4);
    CHECK(aRows.size() >= 15);
    CheckModeRows(aRows);
}

TEST_CASE("skills: every Druid skill runs its mode to the end") {
    SKILLS_TEST_REQUIRE_WORLD();
    const std::vector<ModeRow> aRows = ModeSweep(5);
    CHECK(aRows.size() >= 15);
    CheckModeRows(aRows);
}

TEST_CASE("skills: every Assassin skill runs its mode to the end") {
    SKILLS_TEST_REQUIRE_WORLD();
    const std::vector<ModeRow> aRows = ModeSweep(6);
    CHECK(aRows.size() >= 15);
    CheckModeRows(aRows);
}
