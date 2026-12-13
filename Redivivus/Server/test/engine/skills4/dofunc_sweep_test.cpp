// Redivivus' own code, not recovered from any Blizzard binary.
//
// Every SKILLSRVDOFUNCS entry called through DispatchSrvDoFunc the way a missile hit or a skill event
// calls it (no SrvStartSkill before it): first with a skill id past the end of skills.txt, which each
// do-function must refuse without touching the caster or the world, then with the first skills.txt
// row that names it, by a player and by a skeleton, aimed at a point and at a unit. The row checks of
// the do-functions are the decompiled guards at their entries.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"
#include "Redivivus/Server/test/engine/d2game_skills/sweep.h"


#include <string.h>

using namespace d2game_skills;

namespace skills4_sweep {

// The dispatch table's last index (DispatchSrvDoFunc tests nSrvDoFuncIdx <= 0xbe).
constexpr int kDoFuncs = 0xbf;
// SKILLSRVDOFUNCS[140] is SkillEMonst::SrvDoFuncBaalTentacle.
constexpr int kBaalTentacle = 140;

// Entries a sweep leaves out, each with the reason it cannot run there:
//  5  SrvDoFuncLeftHandThrow reads the throwable stat of the empty other hand's item without a null
//     check (UnitGetStatValueUnchecked) when the player holds a one-handed weapon only;
//  4  SrvDoFuncThrow halts (UnrecoverableInternalErrorHalt) on a monster without an inventory;
//  56, 58, 63 read the skill's row or missile unchecked with the out-of-range id;
//  56 (monster) halts in the summon code on a caster without a player's pet list;
//  84, 87 read the caster's monster AI block (GetMinionSpawnClassId), which a player has not.
bool SkipInvalid(int i) {
    return i == 5 || i == 56 || i == 58 || i == 63;
}
bool SkipPlayer(int i) {
    return i == 5 || i == 84 || i == 87;
}
bool SkipMonster(int i) {
    return i == 4 || i == 56;
}

// monstats 413 bladecreeper, the first class with Blade Sentinel: spawned on its own, with no
// sentinel behind it, its AI (ThinkBladeCreeper) halts in GetAttackRate on its first think.
int CasterClassFor(int nSkill) {
    const int nClass = nSkill >= 0 ? MonsterWithSkill(nSkill) : -1;
    return nClass == 413 ? -1 : nClass;
}

// The first skills.txt row whose srvdofunc is i, -1 for none.
int SkillOfDoFunc(int i) {
    for (int n = 0; n < SkillCount(); n++) {
        if (SkillTxt(n)->srvdofunc == i) {
            return n;
        }
    }
    return -1;
}

// A movement do-function leaves the player mid-move (path type, move-test mask, landing cell reserved
// until the move ends). Lets the move finish and puts the path back, so the next case can walk.
struct PathGuard {
    D2UnitStrc * pUnit;
    int32_t nMask;
    int nType;
    explicit PathGuard(D2UnitStrc * p) : pUnit(p), nMask(0), nType(0) {
        if (p->pPath.pDynamicPath) {
            nMask = D2Common::PATH::DynamicPath::GetMoveTestCollisionMask(p->pPath.pDynamicPath);
            nType = D2Common::PATH::DynamicPath::GetPathType(p->pPath.pDynamicPath);
        }
    }
    ~PathGuard() {
        for (int n = 0; n < 40 && HasState(pUnit, STATE_skill_move); n++) {
            d2game_units::Tick(1);
        }
        D2Game::UNIT::SUnit::SetUninterruptableState(pUnit, 0);
        if (pUnit->pPath.pDynamicPath) {
            D2Common::PATH::DynamicPath::SetMoveTestCollisionMask(pUnit->pPath.pDynamicPath, nMask);
            D2Common::PATH::DynamicPath::SetPathType(pUnit->pPath.pDynamicPath, nType);
        }
    }
};

// What a sweep checks on the caster after each call.
struct CasterSnapshot {
    int32_t nHp;
    int32_t nMana;
    int nMode;
    explicit CasterSnapshot(D2UnitStrc * p) : nHp(Stat(p, UNITSTAT_hitpoints)), nMana(Stat(p, UNITSTAT_mana)), nMode((int)p->eAnimMode.ePlayerMode) {}
};

// Runs entry i with a row of its own on pCaster (a player or a skeleton) aimed at a point or at
// pTarget, then three frames; checks the caster lives with its life in bounds and every missile made
// is the caster's. Returns false when the entry has no skills.txt row.
bool CastRow(D2UnitStrc * pPlayer, D2UnitStrc * pCaster, D2UnitStrc * pTarget, int i, int nLevel) {
    const int nSkill = SkillOfDoFunc(i);
    if (nSkill < 0) {
        return false;
    }
    CAPTURE(i);
    CAPTURE(nSkill);
    SkSrv::SetSkill(pCaster, (eD2Skills)nSkill, nLevel, 1);
    D2Common::Units::SetCurrentSkill(pCaster, D2Common::Skills::GetSkillByEnum(pCaster, (eD2Skills)nSkill));
    if (pTarget) {
        Aim(pCaster, pTarget);
    } else {
        Aim(pCaster, nullptr, X(pCaster) + 4, Y(pCaster) + 1);
    }
    const UnitSet tBefore = d2game_units::AllUnits();
    SkSrv::DispatchSrvDoFunc(Game(), pCaster, (uint32_t)i, (eD2Skills)nSkill, nLevel);
    for (const auto & k : d2game_units::AllUnits()) {
        if (tBefore.count(k) || k.first != UNIT_MISSILE) {
            continue;
        }
        D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(Game(), UNIT_MISSILE, k.second);
        if (p) {
            CHECK(p->nOwnerGUID == pCaster->nUnitGUID);
        }
    }
    d2game_units::Tick(3);
    CHECK_FALSE(UnitIsDead(pPlayer));
    CHECK(Stat(pPlayer, UNITSTAT_hitpoints) <= Stat(pPlayer, UNITSTAT_maxhp));
    return true;
}

}  // namespace skills4_sweep

using namespace skills4_sweep;

TEST_CASE("skills4: every skill do-function refuses a skill id past skills.txt and changes nothing") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4SwBad");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    const eD2Skills eBad = (eD2Skills)SkillCount();
    int nCalls = 0;
    for (int i = 1; i < kDoFuncs; i++) {
        if (SkipInvalid(i)) {
            continue;
        }
        CAPTURE(i);
        PathGuard tPath(pUnit);
        d2game_units::UnitScope tScope;
        const UnitSet tUnits = d2game_units::AllUnits();
        const CasterSnapshot tSnap(pUnit);
        SkSrv::DispatchSrvDoFunc(Game(), pUnit, (uint32_t)i, eBad, 1);
        nCalls++;
        if (i == kBaalTentacle) {
            // SrvDoFuncBaalTentacle (0x005d2c20) reads no skills.txt row: it rolls difficulty +
            // seed % 3 + 2 tentacles (2 to 4 in normal) around the caster, whatever the skill id; each
            // spawn may find no free spot, so at most 4.
            int nNew = 0;
            for (const auto & k : d2game_units::AllUnits()) {
                nNew += !tUnits.count(k) && k.first == UNIT_MONSTER ? 1 : 0;
            }
            CHECK(nNew <= 4);
            continue;
        }
        CHECK(d2game_units::AllUnits() == tUnits);
        CHECK(Stat(pUnit, UNITSTAT_hitpoints) == tSnap.nHp);
        CHECK(Stat(pUnit, UNITSTAT_mana) == tSnap.nMana);
        CHECK((int)pUnit->eAnimMode.ePlayerMode == tSnap.nMode);
        CHECK(States(pUnit) == aBefore);
        RestoreStates(pUnit, aBefore);
    }
    // Past the table (0xbf and up) the dispatch itself refuses.
    const UnitSet tUnits = d2game_units::AllUnits();
    SkSrv::DispatchSrvDoFunc(Game(), pUnit, kDoFuncs, (eD2Skills)36, 1);
    CHECK(d2game_units::AllUnits() == tUnits);
    CHECK(nCalls > 150);
    tPlayer.Reset();
}

TEST_CASE("skills4: every skill do-function runs its own row for a player aimed at a point and at a monster") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4SwPlr");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    int nRows = 0;
    for (int bAtUnit = 0; bAtUnit < 2; bAtUnit++) {
        for (int i = 1; i < kDoFuncs; i++) {
            if (SkipPlayer(i)) {
                continue;
            }
            PathGuard tPath(pUnit);
            d2game_units::UnitScope tScope;
            d2game_units::ResetSeed(0x5100 + i);
            const std::vector<bool> aBefore = States(pUnit);
            D2UnitStrc * pTarget = bAtUnit ? SpawnNear(pUnit, 0, 4, 1) : nullptr;
            nRows += CastRow(pUnit, pUnit, pTarget, i, 1 + 19 * bAtUnit) ? 1 : 0;
            Uncast(pUnit, aBefore);
            tPlayer.Reset();
            tScope.FreeAdded();
        }
    }
    CHECK(nRows > 200);
}

TEST_CASE("skills4: every skill do-function runs its own row for a skeleton aimed at a point and at a player") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4SwMon");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    int nRows = 0;
    for (int bAtUnit = 0; bAtUnit < 2; bAtUnit++) {
        for (int i = 1; i < kDoFuncs; i++) {
            if (SkipMonster(i)) {
                continue;
            }
            d2game_units::UnitScope tScope;
            d2game_units::ResetSeed(0x5300 + i);
            D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
            REQUIRE(pSkeleton != nullptr);
            nRows += CastRow(pUnit, pSkeleton, bAtUnit ? pUnit : nullptr, i, 1) ? 1 : 0;
            tPlayer.Reset();
            tScope.FreeAdded();
        }
    }
    CHECK(nRows > 200);
}

TEST_CASE("skills4: every skill do-function runs its own row for the first monster class that has it") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4SwOwn");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    int nRows = 0;
    for (int bAtUnit = 0; bAtUnit < 2; bAtUnit++) {
        for (int i = 1; i < kDoFuncs; i++) {
            const int nSkill = SkillOfDoFunc(i);
            const int nClass = CasterClassFor(nSkill);
            if (nClass < 0) {
                continue;
            }
            d2game_units::UnitScope tScope;
            d2game_units::ResetSeed(0x5400 + i);
            D2UnitStrc * pCaster = SpawnNear(pUnit, nClass, 3, 0);
            if (!pCaster) {
                continue;
            }
            nRows += CastRow(pUnit, pCaster, bAtUnit ? pUnit : nullptr, i, 3) ? 1 : 0;
            tPlayer.Reset();
            tScope.FreeAdded();
        }
    }
    CHECK(nRows > 60);
}

TEST_CASE("skills4: every skill do-function runs its own row for its monster class at a corpse, far off and twice") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4SwVar");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    int nRows = 0;
    for (int nVariant = 0; nVariant < 3; nVariant++) {
        for (int i = 1; i < kDoFuncs; i++) {
            const int nSkill = SkillOfDoFunc(i);
            const int nClass = CasterClassFor(nSkill);
            if (nClass < 0) {
                continue;
            }
            d2game_units::UnitScope tScope;
            d2game_units::ResetSeed(0x5600 + i * 4 + nVariant);
            // 0 at a skeleton corpse, 1 at the player 12 away, 2 at the player twice, a frame apart.
            D2UnitStrc * pCaster = SpawnNear(pUnit, nClass, nVariant == 1 ? 12 : 3, 0);
            if (!pCaster) {
                continue;
            }
            D2UnitStrc * pTarget = nVariant == 0 ? SpawnCorpse(pUnit, pUnit, 0, 4, 2) : pUnit;
            nRows += CastRow(pUnit, pCaster, pTarget, i, 8) ? 1 : 0;
            if (nVariant == 2 && !UnitIsDead(pCaster)) {
                CastRow(pUnit, pCaster, pTarget, i, 8);
            }
            tPlayer.Reset();
            tScope.FreeAdded();
        }
    }
    CHECK(nRows > 150);
}
