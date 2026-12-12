// Redivivus' own code, not recovered from any Blizzard binary.
//
// Server missile hit, damage and do functions (D2Game MissilesMode SrvHitFuncSpawnSpreadSubMissiles,
// SrvHitFuncSpawnHitSubMissiles, SrvHitFuncHealTarget, SrvDmgFuncRollMonsterSizeKnockbackChance and
// SrvDoFuncTowerChestSpawner), called directly on missiles a Cold Plains monster fires. Expected values
// come from the decompiled branches (mac 001d3900, 001d1b1c, 001d0aa3, 001d5910), missiles.txt and
// monstats.txt. Where a case needs a missiles.txt value the shipped table lacks, it edits the row in
// memory and puts it back; every unit it makes is freed.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include <string.h>

#include "Source/D2Common/Units/Missile.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Missiles/MissilesMode.h"
#include "Source/D2Game/Skills/SkillsServer.h"

using namespace d2game_units;

namespace d2game_items2_mhit {

namespace MMode = D2Game::MISSILES::MissilesMode;

D2MissilesTxt * Row(int nRow) {
    return D2Common::ITEMS::Items::sgptDataTable->pTxtMissiles + nRow;
}

int RowCount() {
    return D2Common::ITEMS::Items::sgptDataTable->nTxtMissilesSize;
}

// A missiles.txt row, restored byte for byte when the guard goes.
struct RowGuard {
    int nRow;
    D2MissilesTxt sSaved;
    explicit RowGuard(int n) : nRow(n) { memcpy(&sSaved, Row(n), sizeof(sSaved)); }
    ~RowGuard() { memcpy(Row(nRow), &sSaved, sizeof(sSaved)); }
};

// HitSubMissile1..4 sit at 0x24, 0x26, 0x28 and 0x2a of the row.
int16_t HitSub(int nRow, int i) {
    int16_t n = 0;
    memcpy(&n, (const char *)Row(nRow) + 0x24 + 2 * i, sizeof(n));
    return n;
}

struct Shooter {
    ::SGAMEDATA * pGame = nullptr;
    D2RoomStrc * pRoom = nullptr;
    D2UnitStrc * pMonster = nullptr;
    int nX = 0;
    int nY = 0;
};

Shooter MakeShooter() {
    Shooter t;
    t.pGame = GetWorld()->pGame;
    t.pRoom = EngineTest::PopulatedRoom(t.pGame, LEVEL_ColdPlains, &t.nX, &t.nY);
    if (t.pRoom) {
        t.pMonster = D2Game::Monsters::Spawn::SpawnMonster(t.pGame, t.pRoom, 0, t.nX, t.nY, 1);
    }
    return t;
}

D2UnitStrc * FireRow(const Shooter & t, int nRow) {
    // baalfx control (625) reads the quest record in its do-function.
    if (nRow == 625) {
        return nullptr;
    }
    return D2Game::SKILLS::SkillsServer::CreateMissileFromUnit(t.pGame, nRow, t.pMonster, 0, 1, 0, 0, t.nX + 3, t.nY, 0);
}

// Missiles made since the snapshot, of one class.
std::vector<D2UnitStrc *> NewMissiles(const std::set<std::pair<int, uint32_t>> & tBefore, int nClass) {
    std::vector<D2UnitStrc *> tOut;
    for (D2UnitStrc * p : UnitsOfType(UNIT_MISSILE)) {
        if (!tBefore.count(std::make_pair((int)UNIT_MISSILE, (uint32_t)p->nUnitGUID)) && (nClass < 0 || (int)p->nClassId == nClass)) {
            tOut.push_back(p);
        }
    }
    return tOut;
}

// A plain monstats.txt row (not an npc, boss or prime evil, killable) with the monstats flag byte 0x0d
// bits wanted: lUndead 0x08, hUndead 0x10, demon 0x20.
D2UnitStrc * SpawnKind(const Shooter & t, bool bUndead, bool bDemon, int nDx) {
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize;
    for (int i = 0; i < nRows && i < 400; i++) {
        D2MonStatsTxt * p = D2Common::ITEMS::Items::sgptDataTable->pTxtMonStats + i;
        const uint8_t b0 = p->aFlagBytes[0];
        const uint8_t b1 = p->aFlagBytes[1];
        if ((b0 & 0xd0) || (b1 & 0x01) || !(b1 & 0x80)) {
            continue;
        }
        if (((b1 & 0x18) != 0) != bUndead || ((b1 & 0x20) != 0) != bDemon) {
            continue;
        }
        D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(t.pGame, t.pRoom, i, t.nX + nDx, t.nY + 2, 1);
        if (pMon) {
            return pMon;
        }
    }
    return nullptr;
}

// A monster whose monstats2.txt small / large flags are as wanted.
D2UnitStrc * SpawnSize(const Shooter & t, bool bSmall, bool bLarge, int nDx) {
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize;
    for (int i = 0; i < nRows && i < 400; i++) {
        D2MonStatsTxt * p = D2Common::ITEMS::Items::sgptDataTable->pTxtMonStats + i;
        if ((p->aFlagBytes[0] & 0xd0) || (p->aFlagBytes[1] & 0x01) || !(p->aFlagBytes[1] & 0x80)) {
            continue;
        }
        const bool bIsSmall = D2Common::DATATBLS::MonsterTbls::MonStatsMonStats2GetFlagsByBitOffset(i, TXTMonStats2Field0x04DWORD_ns::small) != 0;
        const bool bIsLarge = D2Common::DATATBLS::MonsterTbls::MonStatsMonStats2GetFlagsByBitOffset(i, TXTMonStats2Field0x04DWORD_ns::large) != 0;
        if (bIsSmall != bSmall || bIsLarge != bLarge) {
            continue;
        }
        D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(t.pGame, t.pRoom, i, t.nX + nDx, t.nY - 2, 1);
        if (pMon) {
            return pMon;
        }
    }
    return nullptr;
}

}  // namespace d2game_items2_mhit

using namespace d2game_items2_mhit;

TEST_CASE("d2game items2: a spread hit spawns HitSubMissile1 every sHitPar1 steps round a 30-unit circle") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    ResetSeed(0x5e10);
    Shooter t = MakeShooter();
    REQUIRE(t.pMonster != nullptr);
    // A row that uses this hit function (index 5 of the server hit table) if the table has one,
    // else any row with a HitSubMissile1.
    int nRow = -1;
    for (int i = 0; i < RowCount() && nRow < 0; i++) {
        if (Row(i)->nSrvHitFunc == 5 && Row(i)->HitSubMissile1 >= 0) {
            nRow = i;
        }
    }
    for (int i = 0; i < RowCount() && nRow < 0; i++) {
        if (Row(i)->HitSubMissile1 > 0) {
            nRow = i;
        }
    }
    REQUIRE(nRow >= 0);
    CAPTURE(nRow);
    D2UnitStrc * pMissile = FireRow(t, nRow);
    REQUIRE(pMissile != nullptr);
    const int nSub = Row(nRow)->HitSubMissile1;
    const int nStride = Row(nRow)->sHitPar1 < 1 ? 1 : Row(nRow)->sHitPar1;
    const int nWant = (64 + nStride - 1) / nStride;

    const std::set<std::pair<int, uint32_t>> tBefore = AllUnits();
    CHECK(MMode::SrvHitFuncSpawnSpreadSubMissiles(t.pGame, pMissile, nullptr) == 3);
    const std::vector<D2UnitStrc *> tSubs = NewMissiles(tBefore, nSub);
    CHECK(!tSubs.empty());
    CHECK((int)tSubs.size() <= nWant);
    // The spread tables (mac 001d3900 data) are a 64-step ring of radius 30 (0x1e): every entry's
    // x*x + y*y is between 832 (16, 24) and 900 (30, 0).
    for (D2UnitStrc * p : tSubs) {
        const int nX = D2Common::Units::Missile::GetTargetX(p);
        const int nY = D2Common::Units::Missile::GetTargetY(p);
        CHECK(nX * nX + nY * nY >= 832);
        CHECK(nX * nX + nY * nY <= 900);
    }

    // No HitSubMissile1: 1, nothing made.
    RowGuard tGuard(nRow);
    Row(nRow)->HitSubMissile1 = -1;
    const std::set<std::pair<int, uint32_t>> tBefore2 = AllUnits();
    CHECK(MMode::SrvHitFuncSpawnSpreadSubMissiles(t.pGame, pMissile, nullptr) == 1);
    CHECK(NewMissiles(tBefore2, -1).empty());
    CHECK(MMode::SrvHitFuncSpawnSpreadSubMissiles(t.pGame, nullptr, nullptr) == 1);
}

TEST_CASE("d2game items2: SrvHitFuncSpawnHitSubMissiles makes one missile per positive HitSubMissile slot") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    ResetSeed(0x5e20);
    Shooter t = MakeShooter();
    REQUIRE(t.pMonster != nullptr);
    // A row with a HitSubMissile and sHitPar1 0, so no Hits() is run on the children.
    int nRow = -1;
    for (int i = 0; i < RowCount() && nRow < 0; i++) {
        if (i != 625 && Row(i)->HitSubMissile1 > 0 && Row(i)->sHitPar1 == 0) {
            nRow = i;
        }
    }
    REQUIRE(nRow >= 0);
    CAPTURE(nRow);
    D2UnitStrc * pMissile = FireRow(t, nRow);
    REQUIRE(pMissile != nullptr);
    std::multiset<int> tSlots;
    for (int i = 0; i < 4; i++) {
        if (HitSub(nRow, i) > 0) {
            tSlots.insert(HitSub(nRow, i));
        }
    }
    const std::set<std::pair<int, uint32_t>> tBefore = AllUnits();
    CHECK(MMode::SrvHitFuncSpawnHitSubMissiles(t.pGame, pMissile, nullptr) == 1);
    const std::vector<D2UnitStrc *> tNew = NewMissiles(tBefore, -1);
    CHECK(!tNew.empty());
    CHECK(tNew.size() <= tSlots.size());
    for (D2UnitStrc * p : tNew) {
        CHECK(tSlots.count((int)p->nClassId) >= 1);
    }
    CHECK(MMode::SrvHitFuncSpawnHitSubMissiles(t.pGame, nullptr, nullptr) == 1);
}

TEST_CASE("d2game items2: a heal missile without sHitPar1 passes through by sHitPar2 and the target's kind") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    ResetSeed(0x5e30);
    Shooter t = MakeShooter();
    REQUIRE(t.pMonster != nullptr);
    const int nRow = 0;
    D2UnitStrc * pMissile = FireRow(t, nRow);
    REQUIRE(pMissile != nullptr);
    RowGuard tGuard(nRow);
    Row(nRow)->sHitPar1 = 0;
    D2UnitStrc * pUndead = SpawnKind(t, true, false, 2);
    D2UnitStrc * pDemon = SpawnKind(t, false, true, 4);
    D2UnitStrc * pPlain = SpawnKind(t, false, false, 6);
    REQUIRE(pUndead != nullptr);
    REQUIRE(pDemon != nullptr);
    REQUIRE(pPlain != nullptr);

    // No target: 1.
    CHECK(MMode::SrvHitFuncHealTarget(t.pGame, pMissile, nullptr) == 1);
    // sHitPar2 0: every monster passes (3).
    Row(nRow)->sHitPar2 = 0;
    CHECK(MMode::SrvHitFuncHealTarget(t.pGame, pMissile, pUndead) == 3);
    CHECK(MMode::SrvHitFuncHealTarget(t.pGame, pMissile, pPlain) == 3);
    // sHitPar2 1: undead pass, the rest are stopped (4).
    Row(nRow)->sHitPar2 = 1;
    CHECK(MMode::SrvHitFuncHealTarget(t.pGame, pMissile, pUndead) == 3);
    CHECK(MMode::SrvHitFuncHealTarget(t.pGame, pMissile, pDemon) == 4);
    CHECK(MMode::SrvHitFuncHealTarget(t.pGame, pMissile, pPlain) == 4);
    // sHitPar2 2: demons pass.
    Row(nRow)->sHitPar2 = 2;
    CHECK(MMode::SrvHitFuncHealTarget(t.pGame, pMissile, pDemon) == 3);
    CHECK(MMode::SrvHitFuncHealTarget(t.pGame, pMissile, pUndead) == 4);
    CHECK(MMode::SrvHitFuncHealTarget(t.pGame, pMissile, pPlain) == 4);
    // Neither a player nor a monster (the missile itself): 4.
    CHECK(MMode::SrvHitFuncHealTarget(t.pGame, pMissile, pMissile) == 4);
}

TEST_CASE("d2game items2: the knockback damage function scales dParam2 by monster size and dParam1") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    ResetSeed(0x5e40);
    Shooter t = MakeShooter();
    REQUIRE(t.pMonster != nullptr);
    const int nRow = 0;
    D2UnitStrc * pMissile = FireRow(t, nRow);
    REQUIRE(pMissile != nullptr);
    RowGuard tGuard(nRow);
    D2UnitStrc * pSmall = SpawnSize(t, true, false, 2);
    D2UnitStrc * pLarge = SpawnSize(t, false, true, 4);
    D2UnitStrc * pMedium = SpawnSize(t, false, false, 6);
    REQUIRE(pSmall != nullptr);
    REQUIRE(pLarge != nullptr);
    REQUIRE(pMedium != nullptr);

    // Knockback is bit 0x8 of wResultFlags; a chance >= 100 always lands (roll % 100), 0 never.
    auto Knocks = [&](D2UnitStrc * pTarget, D2UnitStrc * pFrom) {
        D2DamageStrc d;
        memset(&d, 0, sizeof(d));
        MMode::SrvDmgFuncRollMonsterSizeKnockbackChance(t.pGame, pFrom, pTarget, &d);
        return (d.wResultFlags & 8) != 0;
    };
    // dParam2 50: dParam1 1 doubles it for small (100) and skips large; dParam1 2 triples small
    // (150) and doubles medium (100).
    Row(nRow)->dParam2 = 50;
    Row(nRow)->dParam1 = 1;
    for (int i = 0; i < 8; i++) {
        CHECK(Knocks(pSmall, pMissile));
        CHECK_FALSE(Knocks(pLarge, pMissile));
    }
    Row(nRow)->dParam1 = 2;
    for (int i = 0; i < 8; i++) {
        CHECK(Knocks(pSmall, pMissile));
        CHECK(Knocks(pMedium, pMissile));
    }
    // dParam1 0: only small monsters, at dParam2.
    Row(nRow)->dParam1 = 0;
    for (int i = 0; i < 8; i++) {
        CHECK_FALSE(Knocks(pLarge, pMissile));
        CHECK_FALSE(Knocks(pMedium, pMissile));
    }
    Row(nRow)->dParam2 = 100;
    CHECK(Knocks(pSmall, pMissile));
    // dParam1 2, large: dParam2 unscaled, 100 lands.
    Row(nRow)->dParam1 = 2;
    CHECK(Knocks(pLarge, pMissile));
    // dParam2 0: never.
    Row(nRow)->dParam2 = 0;
    CHECK_FALSE(Knocks(pSmall, pMissile));
    // Not a missile, or no target: nothing.
    Row(nRow)->dParam2 = 100;
    CHECK_FALSE(Knocks(pSmall, pMedium));
    CHECK_FALSE(Knocks(nullptr, pMissile));
    // A target that is neither player nor monster: nothing.
    CHECK_FALSE(Knocks(pMissile, pMissile));
}

TEST_CASE("d2game items2: the tower chest spawner breaks its chest and then drops gold every Param2*4 frames") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    ResetSeed(0x5e50);
    Shooter t = MakeShooter();
    REQUIRE(t.pMonster != nullptr);
    const int nRow = 0;
    D2UnitStrc * pMissile = FireRow(t, nRow);
    REQUIRE(pMissile != nullptr);
    RowGuard tGuard(nRow);
    Row(nRow)->Range = 40;
    Row(nRow)->Param1 = 10;
    Row(nRow)->Param2 = 2;   // every 8 frames
    Row(nRow)->Param3 = 2;   // +-2 round the missile
    const int32_t nGold = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(0x20646c67);  // 'gld '
    REQUIRE(nGold >= 0);

    // Frame Range-Param1 (30): the chest whose GUID is TargetX is broken (MissleKilled) and TargetY
    // is set to 1. No chest unit: only TargetY.
    D2Common::Units::Missile::SetTargetX(pMissile, 0x7ffffff0);
    D2Common::Units::Missile::SetTargetY(pMissile, 0);
    D2Common::Units::Missile::SetCurrentFrame(pMissile, 30);
    const std::set<std::pair<int, uint32_t>> tBefore = AllUnits();
    MMode::SrvDoFuncTowerChestSpawner(t.pGame, pMissile);
    CHECK(D2Common::Units::Missile::GetTargetY(pMissile) == 1);
    // 30 % 8 != 0: no gold yet; the basic do-function took the frame to 29.
    int nGoldMade = 0;
    for (D2UnitStrc * p : UnitsOfType(UNIT_ITEM)) {
        nGoldMade += !tBefore.count(std::make_pair((int)UNIT_ITEM, (uint32_t)p->nUnitGUID)) && (int32_t)p->nClassId == nGold ? 1 : 0;
    }
    CHECK(nGoldMade == 0);
    CHECK(D2Common::Units::Missile::GetCurrentFrame(pMissile) == 29);

    // Frame 24 with TargetY set: one gold pile on the ground near the missile.
    D2Common::Units::Missile::SetCurrentFrame(pMissile, 24);
    const int nMx = D2Common::Units::GetXPosFromDynamicPathUnit(pMissile);
    const int nMy = D2Common::Units::GetYPosFromDynamicPathUnit(pMissile);
    MMode::SrvDoFuncTowerChestSpawner(t.pGame, pMissile);
    std::vector<D2UnitStrc *> tPiles;
    for (D2UnitStrc * p : UnitsOfType(UNIT_ITEM)) {
        if (!tBefore.count(std::make_pair((int)UNIT_ITEM, (uint32_t)p->nUnitGUID)) && (int32_t)p->nClassId == nGold) {
            tPiles.push_back(p);
        }
    }
    REQUIRE(tPiles.size() == 1);
    CHECK((int)UnitGetMode(tPiles[0]) == (int)eD2ItemAnimMode_ns::Ground);
    const int nDx = D2Common::Units::GetXPosFromDynamicPathUnit(tPiles[0]) - nMx;
    const int nDy = D2Common::Units::GetYPosFromDynamicPathUnit(tPiles[0]) - nMy;
    CHECK(nDx * nDx + nDy * nDy <= 8 * 8);

    // TargetY 0 off the break frame: nothing.
    D2Common::Units::Missile::SetTargetY(pMissile, 0);
    D2Common::Units::Missile::SetCurrentFrame(pMissile, 16);
    MMode::SrvDoFuncTowerChestSpawner(t.pGame, pMissile);
    int nAfter = 0;
    for (D2UnitStrc * p : UnitsOfType(UNIT_ITEM)) {
        nAfter += !tBefore.count(std::make_pair((int)UNIT_ITEM, (uint32_t)p->nUnitGUID)) && (int32_t)p->nClassId == nGold ? 1 : 0;
    }
    CHECK(nAfter == 1);
    CHECK(MMode::SrvDoFuncTowerChestSpawner(t.pGame, nullptr) == 2);
}
