// Redivivus' own code, not recovered from any Blizzard binary.
//
// Missile hits (D2Game MissilesMode Hits and the server hit and damage functions missiles.txt
// SrvHitFunc and SrvDmgFunc pick): every missiles.txt row created by a monster beside a hostile one,
// made to hit it through Hits with bForceHit, and checked against the return codes and the
// already-hit guard the decompiled Hits gives; then the rows without a hit function made to hit
// nothing. Everything spawned is freed.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Game/Missiles/MissilesMode.h"
#include "Source/D2Game/Monsters/Spawn.h"
#include "Source/D2Game/Skills/SkillsServer.h"

using namespace d2game_units;

namespace d2game_objects_missiles {

// baalfx control (625) reads the quest record in its do-function, which halts in a game whose
// quest set is not picked (d2game_units missile_test).
bool NeedsQuests(int nMissile) {
    return nMissile == 625;
}

D2MissilesTxt * MissileTxt(int nMissile) {
    return D2Common::ITEMS::Items::sgptDataTable->pTxtMissiles + nMissile;
}

struct Pair {
    D2UnitStrc * pShooter = nullptr;
    D2UnitStrc * pTarget = nullptr;
};

// A fallen (monstats 0) and a good-aligned one two tiles east of it.
Pair MakePair() {
    World * pWorld = GetWorld();
    Pair t;
    t.pShooter = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, 0, pWorld->nX, pWorld->nY, 1);
    t.pTarget = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, 0, pWorld->nX + 2, pWorld->nY, 1);
    if (t.pTarget) {
        D2Game::UNIT::SUnit::SetAlignment(t.pTarget, 2, 0);
    }
    return t;
}

D2UnitStrc * FireAtTarget(Pair & t, int nMissile, int nLevel) {
    const int nX = D2Common::Units::GetXPosFromDynamicPathUnit(t.pTarget);
    const int nY = D2Common::Units::GetYPosFromDynamicPathUnit(t.pTarget);
    return D2Game::SKILLS::SkillsServer::CreateMissileFromUnit(GetWorld()->pGame, nMissile, t.pShooter, 0, nLevel, 0, 0, nX, nY, 0);
}

bool Alive(D2UnitStrc * pUnit, int eType) {
    return D2Game::UNIT::SUnit::FindUnitFromTable(GetWorld()->pGame, (eD2UnitType)eType, pUnit->nUnitGUID) == pUnit;
}

}  // namespace d2game_objects_missiles

using namespace d2game_objects_missiles;

TEST_CASE("d2game objects: every missile forced onto a target returns a Hits code and is not let hit it twice") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMissilesSize;
    int nHit = 0;
    int nGuarded = 0;
    for (int nMissile = 0; nMissile < nRows; nMissile++) {
        if (NeedsQuests(nMissile)) {
            continue;
        }
        CAPTURE(nMissile);
        UnitScope tScope;
        ResetSeed(0x6000 + nMissile);
        Pair t = MakePair();
        REQUIRE(t.pTarget != nullptr);
        const int nLevel = 1 + nMissile % 7;
        D2UnitStrc * pMissile = FireAtTarget(t, nMissile, nLevel);
        if (!pMissile) {
            continue;
        }
        nHit++;
        // Hits returns 1 (the missile flies on) or 2 (it is spent), nothing else.
        const int nFirst = D2Game::MISSILES::MissilesMode::Hits(pWorld->pGame, pMissile, t.pTarget, 1);
        CHECK((nFirst == 1 || nFirst == 2));
        if (Alive(pMissile, UNIT_MISSILE) && Alive(t.pTarget, UNIT_MONSTER)) {
            // For a row with the LastCollide flag (flag byte 0 bit 0) the first call recorded the
            // target (Missile::SetOwner) and CheckUnitIfOwner turns it away with 1; NextHit rows
            // do the same through the justhit state the first hit set.
            D2MissilesTxt * pTxt = MissileTxt(nMissile);
            const int nSecond = D2Game::MISSILES::MissilesMode::Hits(pWorld->pGame, pMissile, t.pTarget, 1);
            if (pTxt->aFlagBytes[0] & 1) {
                nGuarded++;
                CHECK(nSecond == 1);
            } else {
                CHECK((nSecond == 1 || nSecond == 2));
            }
            const int32_t nLife = Stat(t.pTarget, UNITSTAT_hitpoints);
            CHECK(nLife <= Stat(t.pTarget, UNITSTAT_maxhp));
        }
        Tick(20);
    }
    CHECK(nHit > 600);
    CHECK(nGuarded > 0);
}

TEST_CASE("d2game objects: a missile with no hit function forced to hit nothing is spent") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMissilesSize;
    int nChecked = 0;
    for (int nMissile = 0; nMissile < nRows; nMissile++) {
        if (NeedsQuests(nMissile)) {
            continue;
        }
        D2MissilesTxt * pTxt = MissileTxt(nMissile);
        CAPTURE(nMissile);
        UnitScope tScope;
        ResetSeed(0x7000 + nMissile);
        Pair t = MakePair();
        REQUIRE(t.pTarget != nullptr);
        D2UnitStrc * pMissile = FireAtTarget(t, nMissile, 3);
        if (!pMissile) {
            continue;
        }
        const int nResult = D2Game::MISSILES::MissilesMode::Hits(pWorld->pGame, pMissile, nullptr, 1);
        if (pTxt->nSrvHitFunc == 0) {
            // No target and no hit function: nKillFlags keeps 2 or 0, bForceHit with nHitResult 3
            // reaches the last branch, which returns 2.
            nChecked++;
            CHECK(nResult == 2);
        } else {
            CHECK((nResult == 1 || nResult == 2));
        }
        Tick(10);
    }
    CHECK(nChecked > 100);
}

TEST_CASE("d2game objects: every missile a player owns, forced onto a monster, returns a Hits code") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    D2GamePlayersTest::TestPlayer tPlayer(1, "MisOwner");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pPlayer = tPlayer.pUnit;
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pPlayer);
    REQUIRE(pRoom != nullptr);
    const int nX = D2Common::Units::GetXPosFromDynamicPathUnit(pPlayer);
    const int nY = D2Common::Units::GetYPosFromDynamicPathUnit(pPlayer);
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMissilesSize;
    int nCreated = 0;
    for (int nMissile = 0; nMissile < nRows; nMissile++) {
        if (NeedsQuests(nMissile)) {
            continue;
        }
        CAPTURE(nMissile);
        UnitScope tScope;
        ResetSeed(0x7800 + nMissile);
        D2UnitStrc * pTarget = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pRoom, 0, nX + 3, nY, 1);
        if (!pTarget) {
            continue;
        }
        const int nLevel = 1 + nMissile % 9;
        D2UnitStrc * pMissile = D2Game::SKILLS::SkillsServer::CreateMissileFromUnit(
            pWorld->pGame, nMissile, pPlayer, 0, nLevel, 0, 0, nX + 3, nY, 0);
        if (!pMissile) {
            continue;
        }
        nCreated++;
        CHECK(pMissile->eOwnerType == UNIT_PLAYER);
        CHECK(pMissile->nOwnerGUID == pPlayer->nUnitGUID);
        const int nResult = D2Game::MISSILES::MissilesMode::Hits(pWorld->pGame, pMissile, pTarget, 1);
        CHECK((nResult == 1 || nResult == 2));
        Tick(30);
        // The player's own missiles never take the owner below 0 life or above its maximum.
        CHECK(Stat(pPlayer, UNITSTAT_hitpoints) >= 0);
        CHECK(Stat(pPlayer, UNITSTAT_hitpoints) <= Stat(pPlayer, UNITSTAT_maxhp));
    }
    CHECK(nCreated > 600);
}
