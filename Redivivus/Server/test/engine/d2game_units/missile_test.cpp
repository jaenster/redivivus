// Redivivus' own code, not recovered from any Blizzard binary.
//
// Missiles (D2Game Missiles/Missiles, Missiles/MissilesMode and the hit and damage functions they
// dispatch): every missiles.txt row fired by CreateMissileFromUnit from a monster at a good-aligned
// one six tiles east, checked against its missiles.txt row as CreatingMissile reads it, flown for
// two and a half seconds of timers, and freed with everything it spawned.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"

#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Source/D2Common/Units/Missile.h"
#include "Source/D2Game/Skills/SkillsServer.h"

using namespace d2game_units;

namespace {

// baalfx control (625): its do-function reads the quest record (QUESTS.cpp 0x7c5), which halts in a
// game whose quest set is not picked.
bool NeedsQuests(int nMissile) {
    return nMissile == 625;
}

D2MissilesTxt * MissileTxt(int nMissile) {
    return D2Common::ITEMS::Items::sgptDataTable->pTxtMissiles + nMissile;
}

struct Volley {
    D2UnitStrc * pShooter = nullptr;
    D2UnitStrc * pTarget = nullptr;
};

Volley MakeVolley() {
    World * pWorld = GetWorld();
    Volley t;
    t.pShooter = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, 0, pWorld->nX, pWorld->nY, 1);
    t.pTarget = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, 0, pWorld->nX + 6, pWorld->nY, 1);
    if (t.pTarget) {
        D2Game::UNIT::SUnit::SetAlignment(t.pTarget, 2, 0);
    }
    return t;
}

D2UnitStrc * FireAt(Volley & t, int nMissile, int nSkillLevel) {
    World * pWorld = GetWorld();
    const int nX = D2Common::Units::GetXPosFromDynamicPathUnit(t.pTarget);
    const int nY = D2Common::Units::GetYPosFromDynamicPathUnit(t.pTarget);
    return D2Game::SKILLS::SkillsServer::CreateMissileFromUnit(pWorld->pGame, nMissile, t.pShooter, 0, nSkillLevel, 0, 0, nX, nY, 0);
}

}  // namespace

TEST_CASE("units: an arrow flies at missiles.txt speed and is gone by the end of its range") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    ResetSeed(11);
    Volley t = MakeVolley();
    REQUIRE(t.pTarget != nullptr);
    D2UnitStrc * pArrow = FireAt(t, 0, 1);
    REQUIRE(pArrow != nullptr);
    // missiles.txt arrow (row 0): Vel 24, VelLev 0, Range 40, LevRange 0. CreatingMissile: velocity
    // (Vel + level * VelLev / 8) << 8, times 75 / 100; total frames Range + level * LevRange.
    CHECK(D2Common::PATH::DynamicPath::GetVelocity(pArrow->pPath.pDynamicPath) == 75 * (24 << 8) / 100);
    CHECK(D2Common::Units::Missile::GetTotalFrames(pArrow) == 40);
    const uint32_t nGuid = pArrow->nUnitGUID;
    Tick(41);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(GetWorld()->pGame, UNIT_MISSILE, nGuid) == nullptr);
}

TEST_CASE("units: every missiles.txt row is created with its owner, range and speed, and flies out") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMissilesSize;
    CHECK(nRows == 684);  // missiles.txt 1.14d: 684 rows
    int nCreated = 0;
    for (int nMissile = 0; nMissile < nRows; nMissile++) {
        if (NeedsQuests(nMissile)) {
            continue;
        }
        CAPTURE(nMissile);
        UnitScope tScope;
        ResetSeed(0x4000 + nMissile);
        Volley t = MakeVolley();
        REQUIRE(t.pTarget != nullptr);
        const int nLevel = 1 + nMissile % 5;
        D2UnitStrc * pMissile = FireAt(t, nMissile, nLevel);
        if (pMissile) {
            nCreated++;
            D2MissilesTxt * pTxt = MissileTxt(nMissile);
            CHECK(pMissile->eUnitType == UNIT_MISSILE);
            CHECK(pMissile->nClassId == nMissile);
            CHECK(pMissile->eOwnerType == UNIT_MONSTER);
            CHECK(pMissile->nOwnerGUID == t.pShooter->nUnitGUID);
            CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pWorld->pGame, UNIT_MISSILE, pMissile->nUnitGUID) == pMissile);
            CHECK(D2Common::Units::UnitGetRoom(pMissile) != nullptr);
            CHECK(D2Common::Units::Missile::GetTotalFrames(pMissile) == pTxt->Range + nLevel * pTxt->LevRange);
            const int nVelocity = 75 * ((pTxt->Vel + nLevel * pTxt->VelLev / 8) << 8) / 100;
            CHECK(D2Common::PATH::DynamicPath::GetVelocity(pMissile->pPath.pDynamicPath) == nVelocity);
        }
        Tick(60);
        // Whatever hit the shooter or the target left them sound.
        for (D2UnitStrc * pUnit : {t.pShooter, t.pTarget}) {
            D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(pWorld->pGame, UNIT_MONSTER, pUnit->nUnitGUID);
            if (p) {
                CHECK(Stat(p, UNITSTAT_hitpoints) >= 0);
                CHECK(Stat(p, UNITSTAT_hitpoints) <= Stat(p, UNITSTAT_maxhp));
            }
        }
    }
    CHECK(nCreated > 0);
}
