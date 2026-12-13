// Redivivus' own code, not recovered from any Blizzard binary.
//
// Every missiles.txt row fired by a player through the skill that names it (skills.txt srvmissile,
// srvmissilea..c) at a hostile monster in its path, and flown to the end of its range: the do- and
// hit-functions that read the skill, the level and the owner (the monster-owned sweep of
// d2game_units fires with no skill and stops after 60 frames). Checked against the missile's
// missiles.txt row as CreatingMissile reads it.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/Units/Missile.h"

using namespace d2game_skills;

namespace d2game_skills3_flight {

D2MissilesTxt * MissileTxt(int nMissile) {
    return D2Common::ITEMS::Items::sgptDataTable->pTxtMissiles + nMissile;
}

// The first skills.txt row whose srvmissile columns name the missile, -1 for none.
int SkillOfMissile(int nMissile) {
    for (int s = 1; s < SkillCount(); s++) {
        for (int k = 0; k < 4; k++) {
            if (SkillTxt(s)->srvmissile[k] == nMissile) {
                return s;
            }
        }
    }
    return -1;
}

// baalfx control (625) reads the quest record and halts in a game without the quest set picked;
// the Baal taunt control (do-function 34) drives the Worldstone throne event the same way.
bool Skip(int nMissile) {
    return nMissile == 625 || MissileTxt(nMissile)->nSrvDoFunc == 34;
}

}  // namespace d2game_skills3_flight

using namespace d2game_skills3_flight;

TEST_CASE("skills3: every skill missile fired by a player flies with its skill and level to the end of its range") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "SkFlight");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    const int nRows = MissileCount();
    int nFired = 0;
    int nCandidates = 0;
    for (int nMissile = 0; nMissile < nRows; nMissile++) {
        const int nSkill = SkillOfMissile(nMissile);
        if (nSkill < 0 || Skip(nMissile)) {
            continue;
        }
        CAPTURE(nMissile);
        CAPTURE(nSkill);
        nCandidates++;
        d2game_units::UnitScope tScope;
        d2game_units::ResetSeed(0x5300 + nMissile);
        const std::vector<bool> aBefore = States(pUnit);
        const int nLevel = 1 + nMissile % 4;
        SkSrv::SetSkill(pUnit, (eD2Skills)nSkill, nLevel, 1);
        D2UnitStrc * pTarget = SpawnNear(pUnit, 0, 5, 0);
        REQUIRE(pTarget != nullptr);
        D2UnitStrc * pMissile = SkSrv::CreateMissileFromUnit(pGame, (eMissilesId)nMissile, pUnit, (eD2Skills)nSkill, nLevel, 0, 0, X(pTarget), Y(pTarget), 0);
        CHECK(pMissile != nullptr);
        if (pMissile) {
            nFired++;
            const D2MissilesTxt * pTxt = MissileTxt(nMissile);
            // CreatingMissile: the owner, the skill and level, total frames Range + level * LevRange.
            CHECK(pMissile->eOwnerType == UNIT_PLAYER);
            CHECK(pMissile->nOwnerGUID == pUnit->nUnitGUID);
            CHECK((int)D2Common::Units::Missile::GetSkillId(pMissile) == nSkill);
            CHECK(D2Common::Units::Missile::GetLevel(pMissile) == nLevel);
            const int nTotal = pTxt->Range + nLevel * pTxt->LevRange;
            CHECK(D2Common::Units::Missile::GetTotalFrames(pMissile) == nTotal);
            int nFrames = nTotal + 2;
            if (nFrames > 420) {
                nFrames = 420;
            }
            d2game_units::Tick(nFrames);
        }
        // The caster lives through its own missile with 0 <= hit points <= max.
        CHECK_FALSE(UnitIsDead(pUnit));
        CHECK(Stat(pUnit, UNITSTAT_hitpoints) > 0);
        CHECK(Stat(pUnit, UNITSTAT_hitpoints) <= Stat(pUnit, UNITSTAT_maxhp));
        D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, pTarget->nUnitGUID);
        if (p) {
            CHECK(Stat(p, UNITSTAT_hitpoints) >= 0);
            CHECK(Stat(p, UNITSTAT_hitpoints) <= Stat(p, UNITSTAT_maxhp));
        }
        Uncast(pUnit, aBefore);
        tScope.FreeAdded();
        tPlayer.Reset();
    }
    CHECK(nCandidates > 0);
    CHECK(nFired == nCandidates);
}

TEST_CASE("skills3: every skill missile whose owner is gone flies out and makes nothing owned by it") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "SkOrphan");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    const int nRows = MissileCount();
    int nFired = 0;
    for (int nMissile = 0; nMissile < nRows; nMissile++) {
        const int nSkill = SkillOfMissile(nMissile);
        if (nSkill < 0 || Skip(nMissile)) {
            continue;
        }
        CAPTURE(nMissile);
        d2game_units::UnitScope tScope;
        d2game_units::ResetSeed(0x5700 + nMissile);
        const int nLevel = 1 + nMissile % 3;
        // A skeleton fires the missile at a point beside the player and is freed at once: the missile
        // flies on with an owner GUID no unit has (GetOwnerUnit null in every do- and hit-function).
        D2UnitStrc * pOwner = SpawnNear(pUnit, 0, 3, 3);
        REQUIRE(pOwner != nullptr);
        const uint32_t nOwnerGuid = pOwner->nUnitGUID;
        D2UnitStrc * pMissile = SkSrv::CreateMissileFromUnit(pGame, (eMissilesId)nMissile, pOwner, (eD2Skills)nSkill, nLevel, 0, 0, X(pUnit) + 6, Y(pUnit), 0);
        D2GamePlayersTest::ClearUnitCollision(pOwner);
        d2game_units::FreeUnit(pOwner);
        if (!pMissile) {
            continue;
        }
        nFired++;
        const int nTotal = MissileTxt(nMissile)->Range + nLevel * MissileTxt(nMissile)->LevRange;
        int nFrames = nTotal + 2;
        if (nFrames > 420) {
            nFrames = 420;
        }
        d2game_units::Tick(nFrames);
        // Nothing new is owned by the freed skeleton.
        for (D2UnitStrc * p : d2game_units::UnitsOfType(UNIT_MONSTER)) {
            CHECK_FALSE((p->eOwnerType == UNIT_MONSTER && p->nOwnerGUID == nOwnerGuid && (p->eUnitFlagsEx & (1u << 10)) != 0));
        }
        CHECK_FALSE(UnitIsDead(pUnit));
        tScope.FreeAdded();
        tPlayer.Reset();
    }
    CHECK(nFired > 0);
}
