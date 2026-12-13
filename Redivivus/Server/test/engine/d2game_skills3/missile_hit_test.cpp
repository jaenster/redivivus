// Redivivus' own code, not recovered from any Blizzard binary.
//
// MissilesMode hit-functions no missiles.txt row reaches in a sweep: the monster a missile leaves where
// it ends (SrvHitFuncSpawnMonsterAtHit through ExpireAndFree) and the retarget of a piercing missile at
// the end of its countdown (SrvHitFuncPierceOrExplodeOnWall, sApplyAreaHitEffect, sInitTargetAndRange).
// Expected values come from the decompiled branches (addresses on each case) and missiles.txt.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/Units/Missile.h"
#include "Source/D2Game/Missiles/MissilesMode.h"

#include <string.h>

using namespace d2game_skills;

namespace d2game_skills3_mhit {

namespace Miss = D2Game::MISSILES::MissilesMode;
namespace Mis = D2Common::Units::Missile;

// Puts a missiles.txt row back as it was when it goes out of scope.
class MissileRowGuard {
public:
    explicit MissileRowGuard(int nRow) : m_pRow(D2Common::ITEMS::Items::sgptDataTable->pTxtMissiles + nRow) {
        memcpy(&m_tSaved, m_pRow, sizeof(m_tSaved));
    }
    ~MissileRowGuard() {
        memcpy(m_pRow, &m_tSaved, sizeof(m_tSaved));
    }
    D2MissilesTxt * Row() {
        return m_pRow;
    }

private:
    D2MissilesTxt * m_pRow;
    D2MissilesTxt m_tSaved;
};

// missiles.txt 1.14d row 0: arrow, a plain flying missile.
constexpr int kArrow = 0;

int CountNewOfClass(const UnitSet & tBefore, int nClass) {
    int n = 0;
    for (D2UnitStrc * p : d2game_units::UnitsOfType(UNIT_MONSTER)) {
        if (!tBefore.count(std::make_pair((int)UNIT_MONSTER, (uint32_t)p->nUnitGUID)) && (int)p->nClassId == nClass) {
            n++;
        }
    }
    return n;
}

}  // namespace d2game_skills3_mhit

using namespace d2game_skills3_mhit;

TEST_CASE("skills3: a missile with hit-function 6 leaves a monster of sHitPar1 where it expires") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "SkSpawnHit");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    MissileRowGuard tGuard(kArrow);
    // 0x005aa1c0: SpawnMonster(room, sHitPar1, missile x, y, sHitPar2) when 0 <= sHitPar2 < 16, else 1.
    // The last argument is SpawnMonster's animation mode, not a count (the original names it a spawn
    // count; one monster is made either way).
    tGuard.Row()->nSrvHitFunc = 6;
    tGuard.Row()->sHitPar1 = 0;
    tGuard.Row()->sHitPar2 = 1;
    D2UnitStrc * pMissile = SkSrv::CreateMissileFromUnit(pGame, (eMissilesId)kArrow, pUnit, (eD2Skills)0, 1, 0, 0, X(pUnit) + 5, Y(pUnit), 0);
    REQUIRE(pMissile != nullptr);
    const uint32_t nGuid = pMissile->nUnitGUID;
    UnitSet tBefore = d2game_units::AllUnits();
    // 0x005ad9d0: on expiry the row's hit-function runs with no target, then the missile is freed.
    Miss::ExpireAndFree(pGame, pMissile, 1);
    CHECK(CountNewOfClass(tBefore, 0) == 1);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MISSILE, nGuid) == nullptr);

    // Not on expiry: freed with no hit-function.
    pMissile = SkSrv::CreateMissileFromUnit(pGame, (eMissilesId)kArrow, pUnit, (eD2Skills)0, 1, 0, 0, X(pUnit) + 5, Y(pUnit), 0);
    REQUIRE(pMissile != nullptr);
    tBefore = d2game_units::AllUnits();
    Miss::ExpireAndFree(pGame, pMissile, 0);
    CHECK(CountNewOfClass(tBefore, 0) == 0);

    // sHitPar1 outside monstats: nothing, still 1.
    tGuard.Row()->sHitPar1 = -1;
    pMissile = SkSrv::CreateMissileFromUnit(pGame, (eMissilesId)kArrow, pUnit, (eD2Skills)0, 1, 0, 0, X(pUnit) + 5, Y(pUnit), 0);
    REQUIRE(pMissile != nullptr);
    tBefore = d2game_units::AllUnits();
    CHECK(Miss::SrvHitFuncSpawnMonsterAtHit(pGame, pMissile, nullptr) == 1);
    CHECK(d2game_units::AllUnits().size() == tBefore.size());
    Miss::ExpireAndFree(pGame, pMissile, 0);
}

TEST_CASE("skills3: a piercing missile whose countdown ran out takes the nearest monster as its new target") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "SkPierceRt");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    MissileRowGuard tGuard(kArrow);
    tGuard.Row()->Param2 = 12;
    tGuard.Row()->Range = 30;
    tGuard.Row()->LevRange = 4;
    const int nLevel = 3;
    const int nFrames = 30 + (nLevel - 1) * 4;
    D2UnitStrc * pTarget = SpawnNear(pUnit, 0, 4, 0);
    REQUIRE(pTarget != nullptr);
    D2UnitStrc * pMissile = SkSrv::CreateMissileFromUnit(pGame, (eMissilesId)kArrow, pUnit, (eD2Skills)0, nLevel, 0, 0, X(pUnit) + 3, Y(pUnit), 0);
    REQUIRE(pMissile != nullptr);
    // 0x005aa650 with flag 2 in the target word and the countdown at 0: 0x005aa5b0 finds a monster within
    // Param2 of the missile and 0x005aa460 aims at it: total and current frames Range + (level - 1) *
    // LevRange, the target word 5. sApplyAreaHitEffect returns 0, so the hit result stays 4 (it is
    // 4 - 3 = 1 only when the area effect returns nonzero).
    Mis::SetTargetX(pMissile, 2);
    Mis::SetCurrentFrame(pMissile, 0);
    CHECK(Miss::SrvHitFuncPierceOrExplodeOnWall(pGame, pMissile, nullptr) == 4);
    CHECK(Mis::GetTargetX(pMissile) == 5);
    CHECK(Mis::GetTotalFrames(pMissile) == nFrames);
    CHECK(Mis::GetCurrentFrame(pMissile) == nFrames);
    // Countdown not yet out: 4 (flag 4 clear), nothing changes.
    Mis::SetTargetX(pMissile, 2);
    Mis::SetCurrentFrame(pMissile, 3);
    CHECK(Miss::SrvHitFuncPierceOrExplodeOnWall(pGame, pMissile, nullptr) == 4);
    CHECK(Mis::GetTargetX(pMissile) == 2);
    // Flag 4 already set: the area effect is skipped (1), and with flag 4 and a frame left, 3.
    Mis::SetTargetX(pMissile, 6);
    CHECK(Miss::SrvHitFuncPierceOrExplodeOnWall(pGame, pMissile, nullptr) == 1);
    CHECK(Miss::SrvHitFuncPierceOrExplodeOnWall(pGame, pMissile, pTarget) == 3);
    // Flag 1: the stored target (the monster just aimed at) 3, any other unit 4. No flags: 3.
    Mis::SetTargetX(pMissile, 1);
    CHECK(Miss::SrvHitFuncPierceOrExplodeOnWall(pGame, pMissile, pTarget) == 3);
    CHECK(Miss::SrvHitFuncPierceOrExplodeOnWall(pGame, pMissile, pUnit) == 4);
    Mis::SetTargetX(pMissile, 0);
    CHECK(Miss::SrvHitFuncPierceOrExplodeOnWall(pGame, pMissile, pTarget) == 3);

    // No monster in range: aimed at the point the target word holds, the target word 6.
    D2GamePlayersTest::ClearUnitCollision(pTarget);
    d2game_units::FreeUnit(pTarget);
    Mis::SetTargetX(pMissile, 2);
    Mis::SetTargetY(pMissile, (2 << 16) | 3);
    Mis::SetCurrentFrame(pMissile, 0);
    CHECK(Miss::SrvHitFuncPierceOrExplodeOnWall(pGame, pMissile, nullptr) == 4);
    CHECK(Mis::GetTargetX(pMissile) == 6);
    CHECK(Mis::GetCurrentFrame(pMissile) == nFrames);
    Miss::ExpireAndFree(pGame, pMissile, 0);
}
