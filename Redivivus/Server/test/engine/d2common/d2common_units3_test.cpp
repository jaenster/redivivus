// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common unit helpers (Units/Units.cpp, Units/UnitFinds.cpp) on monsters and missiles spawned
// into a room of the shared game: sizes, distances, collision between units and to a point, melee
// reach, corpses, moving modes, anim speed, owners, directions and the unit-find filters that need
// a real room. Expected values are vanilla 1.13c/1.14d monstats(2).txt and missiles.txt columns
// (identical in both) or the decompiled code worked by hand.
#include "Redivivus/Server/test/engine/d2common/d2common_world.h"

#include "Source/D2Common/Collision.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/Monsters/MONSTERS.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Source/D2Common/Units/UnitFinds.h"

#include <stdlib.h>
#include <string.h>

namespace Units = D2Common::Units;
namespace Finds = D2Common::Units::UnitFinds;
namespace SE = D2Common::Stats::StatsEx;
namespace MT = D2Common::DATATBLS::MonsterTbls;

namespace {

// How many spots the row-of-three collision case tries before it gives up.
const int kRowTries = 8;

// monstats.txt rows (1.13c/1.14d): skeleton1 (undead), fallen1 (not), vulture1 (base 110, flies),
// tentacle1 (base 258, the water watcher's limb).
constexpr int kSkeleton = 0;
constexpr int kFallen = 19;
constexpr int kVulture = 110;
constexpr int kWaterWatcherLimb = 258;
// missiles.txt: arrow (0, flag bit 1 clear), firearrowexplode2 (29, flag bit 1 set).
constexpr int kArrow = 0;
constexpr int kFireArrowExplode = 29;

// Monster modes (monmode.txt): neutral 1, walk 2, skill1 8, skill2 9, dead 12, run 15.
constexpr int kNeutral = 1;
constexpr int kWalk = 2;
constexpr int kSkill1 = 8;
constexpr int kSkill2 = 9;
constexpr int kDead = 12;
constexpr int kRun = 15;

int Mode(D2UnitStrc * pUnit) {
    return pUnit->eAnimMode.field_1c;
}

void SetMode(D2UnitStrc * pUnit, int nMode) {
    pUnit->eAnimMode.field_1c = nMode;
}

D2MonStats2Txt * MonStats2(int nClass) {
    return MT::MonStatsGetMonStats2(nClass);
}

}  // namespace

TEST_CASE("d2common: a monster's size comes from monstats2.txt") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    for (int nClass : {kSkeleton, kFallen, kVulture}) {
        CAPTURE(nClass);
        D2UnitStrc * pUnit = D2cSpawnMonster(nClass, 0, 0);
        REQUIRE(pUnit != nullptr);
        D2MonStats2Txt * p = MonStats2(nClass);
        REQUIRE(p != nullptr);
        CHECK(Units::GetUnitSizeX(pUnit) == p->SizeX);
        CHECK(Units::GetUnitSizeY(pUnit) == p->SizeY);
    }
}

TEST_CASE("d2common: the absolute distances between units are |dx| and |dy|") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2UnitStrc * pA = D2cSpawnMonster(kSkeleton, 0, 0);
    D2UnitStrc * pB = D2cSpawnMonster(kFallen, 7, 4);
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    const int nDx = abs(D2cX(pA) - D2cX(pB));
    const int nDy = abs(D2cY(pA) - D2cY(pB));
    CHECK(nDx + nDy > 0);
    CHECK(Units::GetAbsoluteXDistance(pA, pB) == nDx);
    CHECK(Units::GetAbsoluteXDistance(pB, pA) == nDx);
    CHECK(Units::GetAbsoluteYDistance(pA, pB) == nDy);
    CHECK(Units::GetAbsoluteYDistance(pB, pA) == nDy);
    CHECK(Units::GetAbsoluteXDistance(pA, pA) == 0);
    CHECK(Units::GetAbsoluteYDistance(pB, pB) == 0);
    // A missile leaves from its shooter's tile.
    D2UnitStrc * pArrow = D2cFire(pA, kArrow, 1, D2cX(pB), D2cY(pB));
    REQUIRE(pArrow != nullptr);
    CHECK(Units::GetAbsoluteXDistance(pArrow, pB) == abs(D2cX(pArrow) - D2cX(pB)));
    CHECK(Units::GetAbsoluteYDistance(pArrow, pB) == abs(D2cY(pArrow) - D2cY(pB)));
}

TEST_CASE("d2common: a monster's walk speed is its monstats walk or run speed times velocity percent") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2UnitStrc * pUnit = D2cSpawnMonster(kSkeleton, 0, 0);
    REQUIRE(pUnit != nullptr);
    D2MonStatsTxt * pTxt = D2Common::ITEMS::Items::sgptDataTable->pTxtMonStats + kSkeleton;
    const int nWalk = pTxt->wWalkAnimSpeed;
    const int nRun = pTxt->wRunAnimSpeed;
    const int16_t nSavedSpeed = pUnit->nAnimSpeed;
    const int nSavedMode = Mode(pUnit);
    const int32_t nSavedVelocity = SE::GetUnitStat(pUnit, UNITSTAT_velocitypercent, 0);

    SE::SetUnitStat(pUnit, UNITSTAT_velocitypercent, 150, 0);
    REQUIRE(D2cStat(pUnit, UNITSTAT_velocitypercent) == 150);
    SetMode(pUnit, kWalk);
    Units::SetAnimSpeedForMonster(pUnit);
    CHECK(pUnit->nAnimSpeed == nWalk * 150 / 100);
    SetMode(pUnit, kRun);
    Units::SetAnimSpeedForMonster(pUnit);
    CHECK(pUnit->nAnimSpeed == nRun * 150 / 100);
    // A negative percent would give a negative speed: it stops at 0.
    SE::SetUnitStat(pUnit, UNITSTAT_velocitypercent, -40, 0);
    Units::SetAnimSpeedForMonster(pUnit);
    CHECK(pUnit->nAnimSpeed == 0);
    // Only monsters are touched.
    D2UnitStrc * pArrow = D2cFire(pUnit, kArrow, 1, D2cX(pUnit) + 5, D2cY(pUnit));
    REQUIRE(pArrow != nullptr);
    const int16_t nArrowSpeed = pArrow->nAnimSpeed;
    Units::SetAnimSpeedForMonster(pArrow);
    CHECK(pArrow->nAnimSpeed == nArrowSpeed);
    Units::SetAnimSpeedForMonster(nullptr);

    SE::SetUnitStat(pUnit, UNITSTAT_velocitypercent, nSavedVelocity, 0);
    SetMode(pUnit, nSavedMode);
    pUnit->nAnimSpeed = nSavedSpeed;
}

TEST_CASE("d2common: monsters move in walk and run; base 110 also in its two skill modes") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2UnitStrc * pSkeleton = D2cSpawnMonster(kSkeleton, 0, 0);
    D2UnitStrc * pVulture = D2cSpawnMonster(kVulture, 4, 0);
    REQUIRE(pSkeleton != nullptr);
    REQUIRE(pVulture != nullptr);
    REQUIRE(MT::MonStatsGetBaseId(pVulture) == kVulture);
    for (D2UnitStrc * p : {pSkeleton, pVulture}) {
        const int nSaved = Mode(p);
        const bool bBase110 = p == pVulture;
        CAPTURE(bBase110);
        SetMode(p, kWalk);
        CHECK(Units::IsInMovingMode(p) == 1);
        SetMode(p, kRun);
        CHECK(Units::IsInMovingMode(p) == 1);
        SetMode(p, kSkill1);
        CHECK(Units::IsInMovingMode(p) == (bBase110 ? 1 : 0));
        SetMode(p, kSkill2);
        CHECK(Units::IsInMovingMode(p) == (bBase110 ? 1 : 0));
        SetMode(p, kNeutral);
        CHECK(Units::IsInMovingMode(p) == 0);
        SetMode(p, nSaved);
    }
}

TEST_CASE("d2common: only a dead monster with a selectable corpse is a usable corpse") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    for (int nClass : {kSkeleton, kFallen, kVulture}) {
        CAPTURE(nClass);
        D2UnitStrc * pUnit = D2cSpawnMonster(nClass, 0, 0);
        REQUIRE(pUnit != nullptr);
        const int nSaved = Mode(pUnit);
        CHECK(Units::IsCorpseUseable(pUnit) == 0);
        // Dead (12): usable when monstats2 has flag bit 7 and not bit 19, and no state forbids it.
        SetMode(pUnit, kDead);
        D2MonStats2Txt * p = MonStats2(nClass);
        const bool bFlags = (p->aFlagBytes[0] & 0x80) && !(p->aFlagBytes[2] & 0x08);
        CHECK(D2Common::DATATBLS::ItemStats::StatesHasUdeadFlagState(pUnit) == 0);
        CHECK(Units::IsCorpseUseable(pUnit) == (bFlags ? 1 : 0));
        SetMode(pUnit, nSaved);
    }
    CHECK(Units::IsCorpseUseable(nullptr) == 0);
}

TEST_CASE("d2common: StoreOwner keeps the owner in the unit and its source-unit stats") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2UnitStrc * pOwner = D2cSpawnMonster(kSkeleton, 0, 0);
    D2UnitStrc * pUnit = D2cSpawnMonster(kFallen, 3, 0);
    REQUIRE(pOwner != nullptr);
    REQUIRE(pUnit != nullptr);
    REQUIRE(pUnit->pStatsEx != nullptr);
    Units::StoreOwner(pUnit, pOwner);
    CHECK(pUnit->eOwnerType == UNIT_MONSTER);
    CHECK(pUnit->nOwnerGUID == pOwner->nUnitGUID);
    CHECK((pUnit->eUnitFlagsEx & UNITFLAGEX_STOREOWNERINFO) != 0);
    CHECK(D2cStat(pUnit, UNITSTAT_source_unit_type) == UNIT_MONSTER);
    CHECK((uint32_t)D2cStat(pUnit, UNITSTAT_source_unit_id) == pOwner->nUnitGUID);
    CHECK(SE::GetStatsByState(pUnit, STATE_sourceunit) != nullptr);
    // No owner: player type, guid 0, the flag, state and its stats gone.
    Units::StoreOwner(pUnit, nullptr);
    CHECK(pUnit->eOwnerType == UNIT_PLAYER);
    CHECK(pUnit->nOwnerGUID == 0);
    CHECK((pUnit->eUnitFlagsEx & UNITFLAGEX_STOREOWNERINFO) == 0);
    CHECK(SE::GetStatsByState(pUnit, STATE_sourceunit) == nullptr);
    CHECK(D2cStat(pUnit, UNITSTAT_source_unit_id) == 0);
    Units::StoreOwner(nullptr, nullptr);
}

TEST_CASE("d2common: a unit turns towards a point; opposite points are half a turn apart") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2UnitStrc * pUnit = D2cSpawnMonster(kSkeleton, 0, 0);
    REQUIRE(pUnit != nullptr);
    D2DynamicPathStrc * pPath = pUnit->pPath.pDynamicPath;
    const uint8_t nSavedNew = pPath->nNewDirection;
    const int nX = D2cX(pUnit);
    const int nY = D2cY(pUnit);
    // 64 directions: east and west, north and south are half a turn apart, east and south a
    // quarter, give or take the one direction the isometric rounding moves them.
    const int nEast = Units::GetDirectionToCoords(pUnit, nX + 10, nY);
    const int nWest = Units::GetDirectionToCoords(pUnit, nX - 10, nY);
    const int nSouth = Units::GetDirectionToCoords(pUnit, nX, nY + 10);
    const int nNorth = Units::GetDirectionToCoords(pUnit, nX, nY - 10);
    for (int n : {nEast, nWest, nSouth, nNorth}) {
        CHECK(n >= 0);
        CHECK(n < 64);
    }
    CHECK(abs(((nWest - nEast) & 63) - 32) <= 1);
    CHECK(abs(((nNorth - nSouth) & 63) - 32) <= 1);
    CHECK(abs(((nSouth - nEast) & 63) - 16) <= 1);
    // UpdateDirectionAndSpeed starts a monster turning to the point: its new direction.
    for (int nDir : {nEast, nWest, nSouth}) {
        const int nTx = nDir == nEast ? nX + 10 : nDir == nWest ? nX - 10 : nX;
        const int nTy = nDir == nSouth ? nY + 10 : nY;
        Units::UpdateDirectionAndSpeed(pUnit, nTx, nTy);
        const int nNew = pPath->nNewDirection;
        CHECK(nNew == nDir);
    }
    pPath->nNewDirection = nSavedNew;
}

TEST_CASE("d2common: collision between units and to a point sees monsters in the way") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    // Three monsters in a row on open ground, B between A and C. The spawn may still move a
    // monster off its tile, so the case takes where they landed, and tries another spot (the
    // monsters of a failed try stay until the scope ends and block that spot) until the three
    // stand in one row, in order, with a tile or more between them.
    D2UnitStrc * pA = nullptr;
    D2UnitStrc * pB = nullptr;
    D2UnitStrc * pC = nullptr;
    bool bRow = false;
    std::vector<D2UnitStrc *> aEarlier;
    for (int nTry = 0; !bRow && nTry < kRowTries; nTry++) {
        int nX = 0;
        int nY = 0;
        REQUIRE(D2cClearSpot(13, 1, &nX, &nY));
        if (pA) {
            aEarlier.push_back(pA);
            aEarlier.push_back(pB);
            aEarlier.push_back(pC);
        }
        pA = D2cSpawnMonsterAt(kSkeleton, nX, nY);
        pB = D2cSpawnMonsterAt(kFallen, nX + 4, nY);
        pC = D2cSpawnMonsterAt(kFallen, nX + 8, nY);
        REQUIRE(pA != nullptr);
        REQUIRE(pB != nullptr);
        REQUIRE(pC != nullptr);
        bRow = D2cY(pA) == D2cY(pB) && D2cY(pB) == D2cY(pC) && D2cX(pA) + 1 < D2cX(pB) && D2cX(pB) + 1 < D2cX(pC);
        // A monster of an earlier try next to the row would lie in the way of the tests below.
        for (D2UnitStrc * p : aEarlier) {
            bRow = bRow && !(abs(D2cY(p) - D2cY(pA)) <= 3 && D2cX(p) >= D2cX(pA) - 3 && D2cX(p) <= D2cX(pC) + 3);
        }
    }
    REQUIRE(bRow);
    const int nAx = D2cX(pA);
    const int nBx = D2cX(pB);
    const int nCx = D2cX(pC);
    const int nAy = D2cY(pA);
    D2RoomStrc * pRoom = Units::UnitGetRoom(pA);
    REQUIRE(pRoom != nullptr);
    // The middle monster stands on the line from A to C.
    CHECK(Units::TestCollisionByCoordinates(pA, nCx, nAy, COLLIDE_MONSTER) == 1);
    CHECK(Units::TestCollisionBetweenInteractingUnits(pA, pC, COLLIDE_MONSTER) == 1);
    // From C to free ground beyond it nothing lies in the way.
    if (D2cAreaFree(nCx + 2, nAy, 3, 1, 0)) {
        CHECK(Units::TestCollisionByCoordinates(pC, nCx + 4, nAy, COLLIDE_MONSTER) == 0);
    }
    // Between neighbours only their own collision lies, and that is lifted for the test.
    CHECK(Units::TestCollisionBetweenInteractingUnits(pA, pB, COLLIDE_MONSTER) == 0);
    CHECK(Units::TestCollisionBetweenInteractingUnits(pB, pC, COLLIDE_MONSTER) == 0);
    // ... and put back afterwards.
    CHECK((D2Common::Collision::CheckCollisionVector(pRoom, nAx, nAy, 1, 1, COLLIDE_MONSTER) & COLLIDE_MONSTER) != 0);
    CHECK((D2Common::Collision::CheckCollisionVector(Units::UnitGetRoom(pB), nBx, nAy, 1, 1, COLLIDE_MONSTER) & COLLIDE_MONSTER) != 0);
    CHECK(Units::TestCollisionByCoordinates(pA, nCx, nAy, COLLIDE_MONSTER) == 1);
    // Points closer than the sizes never collide; no unit never does.
    CHECK(Units::TestCollisionByCoordinates(pA, nAx, nAy, COLLIDE_MONSTER) == 0);
    CHECK(Units::TestCollisionByCoordinates(nullptr, nAx, nAy, COLLIDE_MONSTER) == 0);
    CHECK(Units::TestCollisionBetweenInteractingUnits(pA, nullptr, COLLIDE_MONSTER) == 0);
    CHECK(Units::TestCollisionBetweenInteractingUnits(nullptr, pA, COLLIDE_MONSTER) == 0);
}

TEST_CASE("d2common: melee reach is monstats2 MeleeRng + 1, + 8 against a water watcher") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    int nX = 0;
    int nY = 0;
    // Free ground under the attacker, the near and far fallen and the water watcher limb.
    const int aRects[4][4] = {{0, 0, 3, 1}, {14, 0, 1, 1}, {-1, 5, 3, 3}, {0, 0, 1, 1}};
    REQUIRE(D2cClearRects(aRects, 4, &nX, &nY));
    D2UnitStrc * pA = D2cSpawnMonsterAt(kSkeleton, nX, nY);
    D2UnitStrc * pNear = D2cSpawnMonsterAt(kFallen, nX + 2, nY);
    D2UnitStrc * pFar = D2cSpawnMonsterAt(kFallen, nX + 14, nY);
    D2UnitStrc * pLimb = D2cSpawnMonsterAt(kWaterWatcherLimb, nX, nY + 6);
    REQUIRE(pA != nullptr);
    REQUIRE(pNear != nullptr);
    REQUIRE(pFar != nullptr);
    REQUIRE(pLimb != nullptr);
    const int nRange = Units::GetMeleeRange(pA);
    REQUIRE(nRange == MonStats2(kSkeleton)->MeleeRng);
    const int nNear = D2Common::Collision::GetDistanceBetweenUnits(pA, pNear);
    const int nFar = D2Common::Collision::GetDistanceBetweenUnits(pA, pFar);
    const int nLimb = D2Common::Collision::GetDistanceBetweenUnits(pA, pLimb);
    REQUIRE(nNear <= nRange + 1);
    REQUIRE(nFar > nRange + 9);
    CHECK(Units::IsInMeleeRange(pA, pNear, 0) == 1);
    CHECK(Units::IsInMeleeRange(pA, pFar, 0) == 0);
    // The extend range adds to the reach.
    CHECK(Units::IsInMeleeRange(pA, pFar, nFar) == 1);
    CHECK(Units::IsInMeleeRange(pA, pFar, nFar - nRange - 2) == 0);
    // A water watcher (base 258) is in reach up to MeleeRng + 7 away.
    REQUIRE(MT::MonStatsGetBaseId(pLimb) == kWaterWatcherLimb);
    REQUIRE(nLimb > nRange + 1);
    REQUIRE(nLimb < nRange + 8);
    CHECK(Units::IsInMeleeRange(pA, pLimb, 0) == 1);
    // Farther than that a water watcher is out of reach like anyone (the far fallen read as one).
    const int32_t nFarClass = pFar->nClassId;
    pFar->nClassId = kWaterWatcherLimb;
    CHECK(Units::IsInMeleeRange(pA, pFar, 0) == 0);
    pFar->nClassId = nFarClass;
    CHECK(Units::IsInMeleeRange(pA, nullptr, 0) == 0);
    CHECK(Units::IsInMeleeRange(nullptr, pA, 0) == 0);
}

TEST_CASE("d2common: RemoveCollisionVector clears a missile's collision type from its cell") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2UnitStrc * pA = D2cSpawnMonster(kSkeleton, 0, 0);
    REQUIRE(pA != nullptr);
    D2UnitStrc * pArrow = D2cFire(pA, kArrow, 1, D2cX(pA) + 6, D2cY(pA));
    REQUIRE(pArrow != nullptr);
    D2RoomStrc * pRoom = Units::UnitGetRoom(pArrow);
    REQUIRE(pRoom != nullptr);
    const int nX = D2cX(pArrow);
    const int nY = D2cY(pArrow);
    const int nType = Units::GetCollisionType(pArrow);
    const int nBefore = D2Common::Collision::CheckCollisionVector(pRoom, nX, nY, 1, 1, 0xffff);
    Units::RemoveCollisionVector(pArrow);
    const int nAfter = D2Common::Collision::CheckCollisionVector(pRoom, nX, nY, 1, 1, 0xffff);
    // missiles.txt arrow Size 1: one cell, losing exactly the missile's type bits.
    CHECK((nAfter & nType) == 0);
    CHECK(nAfter == (nBefore & ~nType));
    if (nBefore & nType) {
        D2Common::Collision::AddCollisionVector(pRoom, nX, nY, 1, 1, nBefore & nType);
    }
    CHECK(D2Common::Collision::CheckCollisionVector(pRoom, nX, nY, 1, 1, 0xffff) == nBefore);
}

TEST_CASE("d2common: TestUnit's undead, missile, town and line-of-sight filters on real units") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2UnitStrc * pSkeleton = D2cSpawnMonster(kSkeleton, 0, 0);
    D2UnitStrc * pFallen = D2cSpawnMonster(kFallen, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    REQUIRE(pFallen != nullptr);
    D2UnitFindArgStrc arg;
    memset(&arg, 0, sizeof(arg));
    arg.nX = D2cX(pSkeleton);
    arg.nY = D2cY(pSkeleton);
    arg.nDistance = 10;

    // 4: undead monsters only (monstats lUndead/hUndead): skeletons are, fallen are not.
    arg.nFlags = 2 | 4;
    CHECK(D2Common::Monsters::MONSTERS::IsMonsterUndead(pSkeleton) == 1);
    CHECK(Finds::TestUnit(pSkeleton, &arg) == 1);
    CHECK(Finds::TestUnit(pFallen, &arg) == 0);

    // 8: missiles, except those with missiles.txt flag bit 1.
    D2UnitStrc * pArrow = D2cFire(pSkeleton, kArrow, 1, D2cX(pFallen), D2cY(pFallen));
    REQUIRE(pArrow != nullptr);
    arg.nFlags = 2;
    CHECK(Finds::TestUnit(pArrow, &arg) == 0);
    arg.nFlags = 8;
    CHECK(Finds::TestUnit(pArrow, &arg) == 1);
    REQUIRE((D2Common::ITEMS::Items::sgptDataTable->pTxtMissiles[kFireArrowExplode].aFlagBytes[0] & 2) != 0);
    const int32_t nClass = pArrow->nClassId;
    pArrow->nClassId = kFireArrowExplode;
    CHECK(Finds::TestUnit(pArrow, &arg) == 0);
    pArrow->nClassId = -1;
    CHECK(Finds::TestUnit(pArrow, &arg) == 0);
    pArrow->nClassId = nClass;

    // 0x100: not in town. 0x200: in sight of pCoords, across open ground here.
    const bool bTown = D2Common::DUNGEON::Dungeon::DrlgRoomIsRoomInTown(Units::UnitGetRoom(pFallen)) != 0;
    arg.nFlags = 2 | 0x100;
    CHECK(Finds::TestUnit(pFallen, &arg) == (bTown ? 0 : 1));
    POINT tFrom;
    tFrom.x = D2cX(pSkeleton);
    tFrom.y = D2cY(pSkeleton);
    arg.pCoords = &tFrom;
    arg.nFlags = 2 | 0x200;
    CHECK(Finds::TestUnit(pFallen, &arg) == 1);
    CHECK(arg.nIndex == 4 - (bTown ? 1 : 0));
}

TEST_CASE("d2common: a range cull with flag 0x2000 skips the town's rooms") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2cWorld * pWorld = D2cGetWorld();
    int nX = 0;
    int nY = 0;
    D2RoomStrc * pTown = D2Common::DUNGEON::Dungeon::SpawnUnit(pWorld->pGame->pAct[0], LEVEL_RogueEncampment, 0, &nX, &nY, 1);
    REQUIRE(pTown != nullptr);
    REQUIRE(D2Common::DUNGEON::Dungeon::DrlgRoomIsRoomInTown(pTown) != 0);
    D2UnitStrc * pUnit = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pTown, kFallen, nX, nY, 1);
    REQUIRE(pUnit != nullptr);
    D2UnitFindArgStrc arg;
    memset(&arg, 0, sizeof(arg));
    arg.nFlags = 2;
    arg.nX = D2cX(pUnit);
    arg.nY = D2cY(pUnit);
    arg.nDistance = 6;
    D2UnitFindDataStrc data;
    memset(&data, 0, sizeof(data));
    Finds::InitUnitFindData(nullptr, &data, Units::UnitGetRoom(pUnit), arg.nX, arg.nY, 6, nullptr, &arg);
    const int nFound = Finds::UnitFindCullRange(&data);
    CHECK(nFound >= 1);
    bool bSeen = false;
    for (int i = 0; i < nFound; i++) {
        bSeen = bSeen || data.pUnitsArray->aFoundUnitsList[i] == pUnit;
    }
    CHECK(bSeen);
    // TestUnit's flag 0x100 refuses units in town.
    arg.nFlags = 2 | 0x100;
    CHECK(Finds::TestUnit(pUnit, &arg) == 0);
    arg.nFlags = 2;
    data.nFlags = 0x2000;
    CHECK(Finds::UnitFindCullRange(&data) == 0);
    CHECK(data.nCountedUnits == 0);
    Finds::FreeUnitFindData(&data);
}

TEST_CASE("d2common: TestUnit wants flag 0x10 for objects and 0x20 for items") {
    // An object and an item on static paths at the centre of the search.
    D2UnitStrc tObject;
    D2UnitStrc tItem;
    D2StaticPathStrc tPath;
    memset(&tObject, 0, sizeof(tObject));
    memset(&tItem, 0, sizeof(tItem));
    memset(&tPath, 0, sizeof(tPath));
    tPath.nPosX = 50;
    tPath.nPosY = 60;
    tObject.eUnitType = UNIT_OBJECT;
    tObject.pPath.pStaticPath = &tPath;
    tItem.eUnitType = UNIT_ITEM;
    tItem.pPath.pStaticPath = &tPath;
    D2UnitFindArgStrc arg;
    memset(&arg, 0, sizeof(arg));
    arg.nX = 50;
    arg.nY = 60;
    arg.nDistance = 1;
    arg.nFlags = 1 | 2 | 8;
    CHECK(Finds::TestUnit(&tObject, &arg) == 0);
    CHECK(Finds::TestUnit(&tItem, &arg) == 0);
    arg.nFlags = 0x10;
    CHECK(Finds::TestUnit(&tObject, &arg) == 1);
    CHECK(Finds::TestUnit(&tItem, &arg) == 0);
    arg.nFlags = 0x20;
    CHECK(Finds::TestUnit(&tObject, &arg) == 0);
    CHECK(Finds::TestUnit(&tItem, &arg) == 1);
    CHECK(arg.nIndex == 2);
}

TEST_CASE("d2common: size, overlay, corpse and walk speed of a monster whose row is missing") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2UnitStrc * pUnit = D2cSpawnMonster(kSkeleton, 0, 0);
    REQUIRE(pUnit != nullptr);
    const int32_t nClass = pUnit->nClassId;
    const int nMode = Mode(pUnit);
    const int16_t nSpeed = pUnit->nAnimSpeed;
    // monstats2 overlay height less one for a monster's row.
    CHECK(Units::GetOverlayHeight(pUnit) == MonStats2(kSkeleton)->overlayHeight - 1);

    // A class past monstats.txt has no monstats2 row: size 0, overlay height 0, no corpse, speed 0.
    pUnit->nClassId = D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize;
    CHECK(Units::GetUnitSizeX(pUnit) == 0);
    CHECK(Units::GetUnitSizeY(pUnit) == 0);
    CHECK(Units::GetOverlayHeight(pUnit) == 0);
    SetMode(pUnit, kDead);
    CHECK(Units::IsCorpseUseable(pUnit) == 0);
    Units::SetAnimSpeedForMonster(pUnit);
    CHECK(pUnit->nAnimSpeed == 0);
    pUnit->nClassId = nClass;

    // Without a stat list the walk speed is monstats' own.
    D2StatListExStrc * pStats = pUnit->pStatsEx;
    pUnit->pStatsEx = nullptr;
    Units::SetAnimSpeedForMonster(pUnit);
    const int nWalk = D2Common::ITEMS::Items::sgptDataTable->pTxtMonStats[kSkeleton].wWalkAnimSpeed;
    CHECK(pUnit->nAnimSpeed == nWalk);
    pUnit->pStatsEx = pStats;

    // Dead monsters whose monstats2 row lacks flag bit 7 or has bit 19 leave no usable corpse.
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    int nNoBit7 = -1;
    int nBit19 = -1;
    for (int i = 0; i < pTables->nTxtMonStatsSize && (nNoBit7 < 0 || nBit19 < 0); i++) {
        D2MonStats2Txt * p = MonStats2(i);
        if (!p) {
            continue;
        }
        if (nNoBit7 < 0 && !(p->aFlagBytes[0] & 0x80)) {
            nNoBit7 = i;
        }
        if (nBit19 < 0 && (p->aFlagBytes[0] & 0x80) && (p->aFlagBytes[2] & 0x08)) {
            nBit19 = i;
        }
    }
    REQUIRE(nNoBit7 >= 0);
    REQUIRE(nBit19 >= 0);
    pUnit->nClassId = nNoBit7;
    CHECK(Units::IsCorpseUseable(pUnit) == 0);
    pUnit->nClassId = nBit19;
    CHECK(Units::IsCorpseUseable(pUnit) == 0);
    pUnit->nClassId = kSkeleton;
    const bool bSkeleton = (MonStats2(kSkeleton)->aFlagBytes[0] & 0x80) && !(MonStats2(kSkeleton)->aFlagBytes[2] & 0x08);
    CHECK(Units::IsCorpseUseable(pUnit) == (bSkeleton ? 1 : 0));

    pUnit->nClassId = nClass;
    SetMode(pUnit, nMode);
    pUnit->nAnimSpeed = nSpeed;
}

TEST_CASE("d2common: CanSwitchAI is monstats switchai for non-bosses with a walk mode") {
    ENGINE_TEST_REQUIRE_DATA();
    // monstats.txt switchai (flag byte 2 bit 0), not boss (byte 0 bit 6), monstats2 mode bit 2 (WL).
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    int nYes = 0;
    for (int i = 0; i < pTables->nTxtMonStatsSize; i++) {
        CAPTURE(i);
        D2MonStatsTxt * p = pTables->pTxtMonStats + i;
        const bool bExpected = MT::GetSomeMonsterStatFlag(i, 2) && !(p->aFlagBytes[0] & 0x40) && (p->aFlagBytes[2] & 0x01);
        CHECK(Units::CanSwitchAI(i) == (bExpected ? 1 : 0));
        nYes += bExpected ? 1 : 0;
    }
    CHECK(nYes > 0);
    CHECK(Units::CanSwitchAI(-1) == 0);
    CHECK(Units::CanSwitchAI(pTables->nTxtMonStatsSize) == 0);
}
