// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common missile data (Units/Missile.cpp) on missiles spawned into the shared game: the getters
// and setters of the missile data (level, skill, frames, flags, stream, owner, target), the damage
// read from missiles.txt with its level breakpoints, the special params, SetDamageStats and the
// mastery bonus of EvaluateMissileFormula. Expected values are vanilla 1.13c/1.14d missiles.txt
// columns (identical in both) or the decompiled code worked by hand.
#include "Redivivus/Server/test/engine/d2common/d2common_world.h"

#include "Source/D2Common/D2MissileDamageDataStrc.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Units/Missile.h"

#include <string.h>

#include <algorithm>

namespace Mi = D2Common::Units::Missile;
namespace SE = D2Common::Stats::StatsEx;

namespace {

// missiles.txt rows (1.13c/1.14d).
constexpr int kArrow = 0;              // Size 1, HitClass 10, flag bit 0 set
constexpr int kShamanFireball = 22;    // EType 1 (fire), EMin 1, EMax 4, HitShift 8
constexpr int kAndarielSpell = 32;     // ELen 400, ELevLen1-3 10/10/10
constexpr int kPoisonSparks = 39;      // Range 60, Param1 2, Param2 4
constexpr int kGleam = 57;             // flag bit 0 clear
constexpr int kGroundFireBig = 67;     // Range 90, LevRange 25
constexpr int kSandMaggotSpit = 70;    // MinDamage 1, MaxDamage 3, HitShift 1
constexpr int kHolyBoltMissile = 234;  // EDmgSymPerCalc set, Holy 3
constexpr int kGroundFireMastery = 681;  // ApplyMastery, EType 1, EMin 10, EMax 14, HitShift 3

D2MissilesTxt * Txt(int nMissile) {
    return D2Common::ITEMS::Items::sgptDataTable->pTxtMissiles + nMissile;
}

// Skills::GetValueByLevelBreakpoints, from its decompilation: levels 2-8 add a[0] each, 9-16 a[1],
// 17-22 a[2], 23-28 a[3], above that a[4].
int Breakpoints(int nLevel, const int * a) {
    if (nLevel <= 1) {
        return 0;
    }
    int n = 0;
    for (int l = 2; l <= nLevel; l++) {
        n += l <= 8 ? a[0] : l <= 16 ? a[1] : l <= 22 ? a[2] : l <= 28 ? a[3] : a[4];
    }
    return n;
}

int Diminishing(int nLevel, int nMin, int nMax) {
    const int n = nLevel * 110 / (nLevel + 6) * (nMax - nMin) / 100 + nMin;
    return n <= nMax ? n : nMax;
}

// The damage of a missiles.txt row without a calc, as GetMinDamage & co. compute it.
int MinDamage(int nMissile, int nLevel) {
    D2MissilesTxt * p = Txt(nMissile);
    return (p->MinDamage + Breakpoints(nLevel, &p->MinLevDam1)) << p->HitShift;
}
int MaxDamage(int nMissile, int nLevel) {
    D2MissilesTxt * p = Txt(nMissile);
    return (p->MaxDamage + Breakpoints(nLevel, &p->MaxLevDam1)) << p->HitShift;
}
int MinElem(int nMissile, int nLevel) {
    D2MissilesTxt * p = Txt(nMissile);
    return (p->EMin + Breakpoints(nLevel, &p->MinELev1)) << p->HitShift;
}
int MaxElem(int nMissile, int nLevel) {
    D2MissilesTxt * p = Txt(nMissile);
    return (p->EMax + Breakpoints(nLevel, &p->MaxELev1)) << p->HitShift;
}
int ElemLength(int nMissile, int nLevel) {
    D2MissilesTxt * p = Txt(nMissile);
    if (nLevel <= 0) {
        return p->ELen;
    }
    int n = 0;
    for (int l = 2; l <= nLevel; l++) {
        n += l <= 8 ? p->ELevLen1 : l <= 16 ? p->ELevLen2 : p->ELevLen3;
    }
    return p->ELen + n;
}

// GetSpecialParamValue's switch, from its decompilation, for rows without a damage calc.
int SpecialParam(int nParam, int nMissile, int nLevel) {
    D2MissilesTxt * p = Txt(nMissile);
    const int aRaw[18] = {p->Param1, p->Param2, p->Param3, p->Param4, p->Param5, p->CltParam1, p->CltParam2, p->CltParam3, p->CltParam4,
                          p->CltParam5, p->sHitPar1, p->sHitPar2, p->sHitPar3, p->cHitPar1, p->cHitPar2, p->cHitPar3, p->dParam1, p->dParam2};
    if (nParam < 18) {
        return aRaw[nParam];
    }
    switch (nParam) {
        case 0x12: return nLevel;
        case 0x13: return MinElem(nMissile, nLevel) >> 8;
        case 0x14: return MaxElem(nMissile, nLevel) >> 8;
        case 0x15: return ElemLength(nMissile, nLevel);
        case 0x16: return MinElem(nMissile, nLevel);
        case 0x17: return MaxElem(nMissile, nLevel);
        case 0x18: return MinDamage(nMissile, nLevel) >> 8;
        case 0x19: return MaxDamage(nMissile, nLevel) >> 8;
        case 0x1a: return MinDamage(nMissile, nLevel);
        case 0x1b: return MaxDamage(nMissile, nLevel);
        case 0x1c: return p->LevRange * nLevel + p->Range;
        case 0x1d: return p->Param1 + (nLevel - 1) * p->Param2;
        case 0x1e: return Diminishing(nLevel, p->Param1, p->Param2);
        case 0x1f: return p->Param3 + (nLevel - 1) * p->Param4;
        case 0x20: return Diminishing(nLevel, p->Param3, p->Param4);
        case 0x21: return p->CltParam1 + (nLevel - 1) * p->CltParam2;
        case 0x22: return Diminishing(nLevel, p->CltParam1, p->CltParam2);
        case 0x23: return p->CltParam3 + (nLevel - 1) * p->CltParam4;
        case 0x24: return Diminishing(nLevel, p->CltParam3, p->CltParam4);
        case 0x25: return p->sHitPar1 + (nLevel - 1) * p->sHitPar2;
        case 0x26: return Diminishing(nLevel, p->sHitPar1, p->sHitPar2);
        case 0x27: return p->cHitPar1 + (nLevel - 1) * p->cHitPar2;
        case 0x28: return Diminishing(nLevel, p->cHitPar1, p->cHitPar2);
        case 0x29: return p->dParam1 + (nLevel - 1) * p->dParam2;
        case 0x2a: return Diminishing(nLevel, p->dParam1, p->dParam2);
    }
    return 0;
}

// A skeleton (monstats row 0) and a fallen (row 19) six tiles east to aim at.
struct Range {
    D2UnitStrc * pShooter;
    D2UnitStrc * pTarget;
};

Range MakeRange() {
    Range t;
    t.pShooter = D2cSpawnMonster(0, 0, 0);
    t.pTarget = D2cSpawnMonster(19, 6, 0);
    return t;
}

D2UnitStrc * FireAt(const Range & t, int nMissile, int nLevel) {
    return D2cFire(t.pShooter, nMissile, nLevel, D2cX(t.pTarget), D2cY(t.pTarget));
}

}  // namespace

TEST_CASE("d2common: missile level, skill, frames and flags round trip and clamp to 16 bits") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    Range t = MakeRange();
    REQUIRE(t.pShooter != nullptr);
    REQUIRE(t.pTarget != nullptr);
    D2UnitStrc * pMissile = FireAt(t, kArrow, 3);
    REQUIRE(pMissile != nullptr);
    REQUIRE(pMissile->pUnitData.pUnitDataMissile != nullptr);
    D2UnitDataMissileStrc tSaved;
    memcpy(&tSaved, pMissile->pUnitData.pUnitDataMissile, sizeof(tSaved));

    CHECK(Mi::GetClassId(pMissile) == kArrow);
    CHECK(Mi::GetLevel(pMissile) == 3);
    Mi::SetLevel(pMissile, 17);
    CHECK(Mi::GetLevel(pMissile) == 17);

    // SetSkill clamps to [0, 0x7fff].
    Mi::SetSkill(pMissile, 47);
    CHECK(Mi::GetSkillId(pMissile) == 47);
    Mi::SetSkill(pMissile, (eD2Skills)-5);
    CHECK(Mi::GetSkillId(pMissile) == 0);
    Mi::SetSkill(pMissile, 0x9000);
    CHECK(Mi::GetSkillId(pMissile) == 0x7fff);

    // Frames clamp to a signed 16-bit value; the remainder is total minus current.
    Mi::SetTotalFrames(pMissile, 100000);
    CHECK(Mi::GetTotalFrames(pMissile) == 0x7fff);
    Mi::SetTotalFrames(pMissile, -100000);
    CHECK(Mi::GetTotalFrames(pMissile) == -0x8000);
    Mi::SetTotalFrames(pMissile, 55);
    Mi::SetCurrentFrame(pMissile, 20);
    CHECK(Mi::GetTotalFrames(pMissile) == 55);
    CHECK(Mi::GetCurrentFrame(pMissile) == 20);
    CHECK(Mi::GetRemainingFrames(pMissile) == 35);
    Mi::SetCurrentFrame(pMissile, 70000);
    CHECK(Mi::GetCurrentFrame(pMissile) == 0x7fff);
    Mi::SetCurrentFrame(pMissile, -70000);
    CHECK(Mi::GetCurrentFrame(pMissile) == -0x8000);
    Mi::SetActivateFrame(pMissile, 9);
    CHECK(Mi::GetActivateFrame(pMissile) == 9);
    Mi::SetActivateFrame(pMissile, 40000);
    CHECK(Mi::GetActivateFrame(pMissile) == 0x7fff);
    Mi::SetActivateFrame(pMissile, -40000);
    CHECK(Mi::GetActivateFrame(pMissile) == -0x8000);

    Mi::SetFlags(pMissile, 0x15);
    CHECK(Mi::GetFlags(pMissile) == 0x15);
    Mi::SetTargetX(pMissile, 1234);
    Mi::SetTargetY(pMissile, -77);
    CHECK(Mi::GetTargetX(pMissile) == 1234);
    CHECK(Mi::GetTargetY(pMissile) == -77);

    // The anim speed is the unit's, clamped to 16 bits.
    const int16_t nAnimSpeed = pMissile->nAnimSpeed;
    Mi::SetAnimSpeed(pMissile, 300);
    CHECK(Mi::GetAnimSpeed(pMissile) == 300);
    Mi::SetAnimSpeed(pMissile, 0x12345);
    CHECK(Mi::GetAnimSpeed(pMissile) == 0x7fff);
    Mi::SetAnimSpeed(pMissile, -0x12345);
    CHECK(Mi::GetAnimSpeed(pMissile) == -0x8000);
    pMissile->nAnimSpeed = nAnimSpeed;

    // The stream missile and range share one dword: low and high 16 bits, each sign extended.
    Mi::SetStreamMissile(pMissile, 0x1234);
    Mi::SetStreamRange(pMissile, -5);
    CHECK(Mi::GetStreamMissile(pMissile) == 0x1234);
    CHECK(Mi::GetStreamRange(pMissile) == -5);
    Mi::SetStreamMissile(pMissile, 0xffff);
    CHECK(Mi::GetStreamMissile(pMissile) == -1);
    CHECK(Mi::GetStreamRange(pMissile) == -5);
    D2MissileStreamStrc tStream;
    tStream.pStream = nullptr;
    tStream.nStreamSize = 0;
    Mi::SetStream(pMissile, &tStream);
    CHECK(Mi::GetStream(pMissile) == &tStream);

    // Allocating again keeps the data the missile has.
    D2UnitDataMissileStrc * pData = pMissile->pUnitData.pUnitDataMissile;
    Mi::AllocMissileData(pMissile);
    CHECK(pMissile->pUnitData.pUnitDataMissile == pData);

    memcpy(pMissile->pUnitData.pUnitDataMissile, &tSaved, sizeof(tSaved));
    CHECK(Mi::GetLevel(pMissile) == 3);
}

TEST_CASE("d2common: missile getters answer defaults for other units and null") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    D2UnitStrc * pMonster = D2cSpawnMonster(19, 0, 0);
    REQUIRE(pMonster != nullptr);
    void * pMonsterData = pMonster->pUnitData.pUnitDataMonster;
    const int16_t nAnimSpeed = pMonster->nAnimSpeed;
    for (D2UnitStrc * p : {pMonster, (D2UnitStrc *)nullptr}) {
        CHECK(Mi::GetFlags(p) == 0);
        CHECK(Mi::GetLevel(p) == 0);
        CHECK(Mi::GetSkillId(p) == SKILL_Attack);
        CHECK(Mi::GetTotalFrames(p) == 0);
        CHECK(Mi::GetCurrentFrame(p) == 0);
        CHECK(Mi::GetRemainingFrames(p) == 0);
        CHECK(Mi::GetClassId(p) == 0);
        CHECK(Mi::GetStreamMissile(p) == -1);
        CHECK(Mi::GetStreamRange(p) == 0);
        CHECK(Mi::GetHitClass(p) == 0);
        CHECK(Mi::GetActivateFrame(p) == 0);
        CHECK(Mi::GetAnimSpeed(p) == 0);
        CHECK(Mi::GetStream(p) == nullptr);
        CHECK(Mi::GetTargetX(p) == 0);
        CHECK(Mi::GetTargetY(p) == 0);
        int nType = 7;
        int nGuid = 7;
        Mi::GetHomeType(p, &nType, &nGuid);
        CHECK(nType == 0);
        CHECK(nGuid == -1);
        CHECK(Mi::CheckUnitIfOwner(p, pMonster) == 0);
        // The setters leave anything but a missile alone.
        Mi::SetFlags(p, 1);
        Mi::SetLevel(p, 1);
        Mi::SetSkill(p, 1);
        Mi::SetTotalFrames(p, 1);
        Mi::SetCurrentFrame(p, 1);
        Mi::SetOwner(p, pMonster);
        Mi::SetStreamMissile(p, 1);
        Mi::SetStreamRange(p, 1);
        Mi::SetActivateFrame(p, 1);
        Mi::SetAnimSpeed(p, 1);
        Mi::SetStream(p, nullptr);
        Mi::SetTargetX(p, 1);
        Mi::SetTargetY(p, 1);
        Mi::SetHomeType(p, pMonster);
        Mi::AllocMissileData(p);
        Mi::FreeMissileData(p);
    }
    CHECK(pMonster->pUnitData.pUnitDataMonster == pMonsterData);
    CHECK(pMonster->nAnimSpeed == nAnimSpeed);

    // A missile without its data: getters default, setters do nothing, damage is at level 0.
    D2UnitStrc * pArrow = D2cFire(pMonster, kArrow, 4, D2cX(pMonster) + 6, D2cY(pMonster));
    REQUIRE(pArrow != nullptr);
    D2UnitDataMissileStrc * pData = pArrow->pUnitData.pUnitDataMissile;
    pArrow->pUnitData.pUnitDataMissile = nullptr;
    Mi::SetTotalFrames(pArrow, 5);
    Mi::SetCurrentFrame(pArrow, 5);
    Mi::SetActivateFrame(pArrow, 5);
    Mi::SetOwner(pArrow, pMonster);
    Mi::SetHomeType(pArrow, pMonster);
    CHECK(Mi::GetTotalFrames(pArrow) == 0);
    CHECK(Mi::GetLevel(pArrow) == 0);
    CHECK(Mi::GetClassId(pArrow) == kArrow);
    CHECK(Mi::CheckUnitIfOwner(pArrow, pMonster) == 0);
    int nType = 7;
    int nGuid = 7;
    Mi::GetHomeType(pArrow, &nType, &nGuid);
    CHECK(nType == 0);
    CHECK(nGuid == -1);
    CHECK(Mi::GetMinDamage(pArrow, nullptr, kSandMaggotSpit, 0) == MinDamage(kSandMaggotSpit, 0));
    CHECK(Mi::GetMaxDamage(pArrow, nullptr, kSandMaggotSpit, 0) == MaxDamage(kSandMaggotSpit, 0));
    CHECK(Mi::GetMinElemDamage(pArrow, nullptr, kShamanFireball, 0) == MinElem(kShamanFireball, 0));
    CHECK(Mi::GetMaxElemDamage(pArrow, nullptr, kShamanFireball, 0) == MaxElem(kShamanFireball, 0));
    D2MissileDamageDataStrc tData;
    memset(&tData, 0, sizeof(tData));
    tData.nFlags = 5;
    Mi::SetDamageStats(nullptr, pArrow, &tData, 2);
    CHECK(D2cStat(pArrow, UNITSTAT_level) == 2);
    pArrow->pUnitData.pUnitDataMissile = pData;
    CHECK(Mi::GetLevel(pArrow) == 4);
}

TEST_CASE("d2common: a missile's owner and homing target are stored by type and guid") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    Range t = MakeRange();
    REQUIRE(t.pTarget != nullptr);
    D2UnitStrc * pMissile = FireAt(t, kArrow, 1);
    REQUIRE(pMissile != nullptr);
    D2UnitDataMissileStrc tSaved;
    memcpy(&tSaved, pMissile->pUnitData.pUnitDataMissile, sizeof(tSaved));

    // missiles.txt arrow has flag bit 0 set: its owner is kept.
    REQUIRE((Txt(kArrow)->aFlagBytes[0] & 1) != 0);
    CHECK(Mi::CheckUnitIfOwner(pMissile, t.pShooter) == 1);
    CHECK(Mi::CheckUnitIfOwner(pMissile, t.pTarget) == 0);
    CHECK(Mi::CheckUnitIfOwner(pMissile, nullptr) == 0);
    Mi::SetOwner(pMissile, t.pTarget);
    CHECK(Mi::CheckUnitIfOwner(pMissile, t.pTarget) == 1);
    CHECK(Mi::CheckUnitIfOwner(pMissile, t.pShooter) == 0);
    Mi::SetOwner(pMissile, nullptr);
    const int32_t nOwnerGuid = pMissile->pUnitData.pUnitDataMissile->nOwnerGUID;
    CHECK(nOwnerGuid == -1);
    CHECK(Mi::CheckUnitIfOwner(pMissile, t.pTarget) == 0);
    Mi::SetOwner(pMissile, t.pShooter);
    CHECK(Mi::CheckUnitIfOwner(pMissile, t.pShooter) == 1);

    // A row without flag bit 0 (gleam) neither stores nor answers an owner.
    REQUIRE((Txt(kGleam)->aFlagBytes[0] & 1) == 0);
    const int32_t nClass = pMissile->nClassId;
    pMissile->nClassId = kGleam;
    Mi::SetOwner(pMissile, t.pTarget);
    CHECK(Mi::CheckUnitIfOwner(pMissile, t.pShooter) == 0);
    CHECK(Mi::CheckUnitIfOwner(pMissile, t.pTarget) == 0);
    pMissile->nClassId = nClass;
    CHECK(Mi::CheckUnitIfOwner(pMissile, t.pShooter) == 1);

    // The homing target: a unit's type and guid, or player type and -1 for none.
    int nType = -1;
    int nGuid = 0;
    Mi::SetHomeType(pMissile, t.pTarget);
    Mi::GetHomeType(pMissile, &nType, &nGuid);
    CHECK(nType == UNIT_MONSTER);
    CHECK((uint32_t)nGuid == t.pTarget->nUnitGUID);
    Mi::SetHomeType(pMissile, nullptr);
    Mi::GetHomeType(pMissile, &nType, &nGuid);
    CHECK(nType == UNIT_PLAYER);
    CHECK(nGuid == -1);

    memcpy(pMissile->pUnitData.pUnitDataMissile, &tSaved, sizeof(tSaved));
}

TEST_CASE("d2common: a missile's size and hit class come from missiles.txt") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    Range t = MakeRange();
    REQUIRE(t.pTarget != nullptr);
    D2UnitStrc * pArrow = FireAt(t, kArrow, 1);
    D2UnitStrc * pSparks = FireAt(t, kPoisonSparks, 1);
    REQUIRE(pArrow != nullptr);
    REQUIRE(pSparks != nullptr);
    // missiles.txt: arrow Size 1, HitClass 10; poisonsparks (39) Size 2, HitClass 6.
    CHECK(Mi::GetHitClass(pArrow) == 10);
    CHECK(Mi::GetHitClass(pSparks) == 6);
    CHECK(D2Common::Units::GetUnitSizeX(pArrow) == 1);
    CHECK(D2Common::Units::GetUnitSizeY(pArrow) == 1);
    CHECK(D2Common::Units::GetUnitSizeX(pSparks) == 2);
    CHECK(D2Common::Units::GetUnitSizeY(pSparks) == 2);
}

TEST_CASE("d2common: missile damage is missiles.txt's base plus level breakpoints, shifted") {
    D2C_REQUIRE_WORLD();
    // missiles.txt shamanfireball (22): EType fire, EMin 1, EMax 4, HitShift 8, no calc.
    CHECK(Mi::GetElemTypeFromMissileId(kShamanFireball) == 1);
    CHECK(Mi::GetElemTypeFromMissileId(-1) == 0);
    CHECK(Mi::GetMinElemDamage(nullptr, nullptr, kShamanFireball, 1) == 1 << 8);
    CHECK(Mi::GetMaxElemDamage(nullptr, nullptr, kShamanFireball, 1) == 4 << 8);
    // sandmaggotgoospit (70): MinDamage 1, MaxDamage 3, HitShift 1.
    CHECK(Mi::GetMinDamage(nullptr, nullptr, kSandMaggotSpit, 1) == 2);
    CHECK(Mi::GetMaxDamage(nullptr, nullptr, kSandMaggotSpit, 1) == 6);
    // andarielspell (32): ELen 400, +10 a level to 8, +10 to 16, +10 after.
    CHECK(Mi::GetElementalLength(nullptr, nullptr, kAndarielSpell, 0) == 400);
    CHECK(Mi::GetElementalLength(nullptr, nullptr, kAndarielSpell, 1) == 400);
    CHECK(Mi::GetElementalLength(nullptr, nullptr, kAndarielSpell, 5) == 440);
    CHECK(Mi::GetElementalLength(nullptr, nullptr, kAndarielSpell, 12) == 510);
    CHECK(Mi::GetElementalLength(nullptr, nullptr, kAndarielSpell, 20) == 590);
    CHECK(Mi::GetElementalLength(nullptr, nullptr, -1, 5) == 0);

    // Every row without a calc, at levels across all five breakpoint bands.
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMissilesSize;
    for (int nMissile = 0; nMissile < nRows; nMissile++) {
        D2MissilesTxt * p = Txt(nMissile);
        for (int nLevel : {1, 6, 12, 20, 25, 33}) {
            CAPTURE(nMissile);
            CAPTURE(nLevel);
            if (p->DmgSymPerCalc == -1) {
                CHECK(Mi::GetMinDamage(nullptr, nullptr, nMissile, nLevel) == MinDamage(nMissile, nLevel));
                CHECK(Mi::GetMaxDamage(nullptr, nullptr, nMissile, nLevel) == MaxDamage(nMissile, nLevel));
            }
            if (p->EDmgSymPerCalc == -1) {
                CHECK(Mi::GetMinElemDamage(nullptr, nullptr, nMissile, nLevel) == MinElem(nMissile, nLevel));
                CHECK(Mi::GetMaxElemDamage(nullptr, nullptr, nMissile, nLevel) == MaxElem(nMissile, nLevel));
            }
            CHECK(Mi::GetElementalLength(nullptr, nullptr, nMissile, nLevel) == ElemLength(nMissile, nLevel));
        }
    }
    // Rows out of range have no damage.
    for (int nMissile : {-1, nRows}) {
        CHECK(Mi::GetMinDamage(nullptr, nullptr, nMissile, 1) == 0);
        CHECK(Mi::GetMaxDamage(nullptr, nullptr, nMissile, 1) == 0);
        CHECK(Mi::GetMinElemDamage(nullptr, nullptr, nMissile, 1) == 0);
        CHECK(Mi::GetMaxElemDamage(nullptr, nullptr, nMissile, 1) == 0);
    }
}

TEST_CASE("d2common: missile damage takes the row and level from the missile unit") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    Range t = MakeRange();
    REQUIRE(t.pTarget != nullptr);
    D2UnitStrc * pFireball = FireAt(t, kShamanFireball, 9);
    REQUIRE(pFireball != nullptr);
    REQUIRE(Mi::GetLevel(pFireball) == 9);
    // A negative row and a level <= 0 mean "the missile's own".
    CHECK(Mi::GetMinElemDamage(pFireball, t.pShooter, -1, 0) == MinElem(kShamanFireball, 9));
    CHECK(Mi::GetMaxElemDamage(pFireball, t.pShooter, -1, 0) == MaxElem(kShamanFireball, 9));
    CHECK(Mi::GetMinDamage(pFireball, t.pShooter, -1, 0) == MinDamage(kShamanFireball, 9));
    CHECK(Mi::GetMaxDamage(pFireball, t.pShooter, -1, 0) == MaxDamage(kShamanFireball, 9));
    CHECK(Mi::GetMinElemDamage(pFireball, t.pShooter, kSandMaggotSpit, 2) == MinElem(kSandMaggotSpit, 2));
    // A unit that is not a missile has none.
    CHECK(Mi::GetMinDamage(t.pShooter, nullptr, kSandMaggotSpit, 1) == 0);
    CHECK(Mi::GetMaxDamage(t.pShooter, nullptr, kSandMaggotSpit, 1) == 0);
    CHECK(Mi::GetMinElemDamage(t.pShooter, nullptr, kShamanFireball, 1) == 0);
    CHECK(Mi::GetMaxElemDamage(t.pShooter, nullptr, kShamanFireball, 1) == 0);
    CHECK(Mi::GetSpecialParamValue(t.pShooter, nullptr, 0, kPoisonSparks, 1) == 0);
    CHECK(Mi::EvalMissileCalc(t.pShooter, nullptr, 0, kShamanFireball, 1) == 0);

    // A row with a damage calc adds the calc's percent before the shift (holyboltmissile, 234).
    D2MissilesTxt * pHoly = Txt(kHolyBoltMissile);
    REQUIRE(pHoly->EDmgSymPerCalc != -1);
    const int nPercent = Mi::EvalMissileCalc(pFireball, t.pShooter, pHoly->EDmgSymPerCalc, kHolyBoltMissile, 4);
    const int nBase = pHoly->EMin + Breakpoints(4, &pHoly->MinELev1);
    const int nExpected = (nBase + D2Common::DATATBLS::DataTbls::D2ApplyPercent(nBase, nPercent, 100)) << pHoly->HitShift;
    CHECK(Mi::GetMinElemDamage(pFireball, t.pShooter, kHolyBoltMissile, 4) == nExpected);
    // A calc offset past the end of the code is refused.
    CHECK(Mi::EvalMissileCalc(pFireball, t.pShooter, 0x7fffffff, kHolyBoltMissile, 4) == 0);
}

TEST_CASE("d2common: missile special params read missiles.txt columns and their level formulas") {
    D2C_REQUIRE_WORLD();
    // poisonsparks (39): Param1 2, Param2 4, Range 60, LevRange 0.
    CHECK(Mi::GetSpecialParamValue(nullptr, nullptr, 0, kPoisonSparks, 3) == 2);
    CHECK(Mi::GetSpecialParamValue(nullptr, nullptr, 1, kPoisonSparks, 3) == 4);
    CHECK(Mi::GetSpecialParamValue(nullptr, nullptr, 0x12, kPoisonSparks, 3) == 3);
    CHECK(Mi::GetSpecialParamValue(nullptr, nullptr, 0x1c, kPoisonSparks, 3) == 60);
    CHECK(Mi::GetSpecialParamValue(nullptr, nullptr, 0x1d, kPoisonSparks, 3) == 2 + 2 * 4);
    // 3 * 110 / 9 = 36; 36 * (4 - 2) / 100 = 0; + 2.
    CHECK(Mi::GetSpecialParamValue(nullptr, nullptr, 0x1e, kPoisonSparks, 3) == 2);
    // groundfirebig (67): Range 90 + 25 a level.
    CHECK(Mi::GetSpecialParamValue(nullptr, nullptr, 0x1c, kGroundFireBig, 4) == 190);
    // Unknown params and rows give 0.
    CHECK(Mi::GetSpecialParamValue(nullptr, nullptr, 0x2b, kPoisonSparks, 3) == 0);
    CHECK(Mi::GetSpecialParamValue(nullptr, nullptr, 0, -1, 3) == 0);

    const int aRows[7] = {kArrow, kShamanFireball, kAndarielSpell, kPoisonSparks, kGroundFireBig, kSandMaggotSpit, kGroundFireMastery};
    for (int nMissile : aRows) {
        D2MissilesTxt * p = Txt(nMissile);
        REQUIRE(p->DmgSymPerCalc == -1);
        REQUIRE(p->EDmgSymPerCalc == -1);
        for (int nLevel : {1, 7, 20}) {
            for (int nParam = 0; nParam <= 0x2a; nParam++) {
                CAPTURE(nMissile);
                CAPTURE(nLevel);
                CAPTURE(nParam);
                CHECK(Mi::GetSpecialParamValue(nullptr, nullptr, (uint8_t)nParam, nMissile, nLevel) == SpecialParam(nParam, nMissile, nLevel));
            }
        }
    }
}

TEST_CASE("d2common: the missile calc's min, max and random range operators") {
    CHECK(Mi::Min(3, 5, 0, nullptr) == 3);
    CHECK(Mi::Min(5, 3, 0, nullptr) == 3);
    CHECK(Mi::Min(-4, -4, 0, nullptr) == -4);
    CHECK(Mi::Max(3, 5, 0, nullptr) == 5);
    CHECK(Mi::Max(5, 3, 0, nullptr) == 5);
    CHECK(Mi::Max(-4, -9, 0, nullptr) == -4);
    CHECK(Mi::GetSpecialParamValueForSkillMissile(0, 0, 0, nullptr) == 0);

    // rand(min, max) draws from the context's seed: min when the range is empty, else in [min, max].
    CHECK(Mi::GetRandomNumberInRange(1, 10, 0, nullptr) == 0);
    D2MissileRandCalcStrc tA;
    D2MissileRandCalcStrc tB;
    memset(&tA, 0, sizeof(tA));
    D2Common::Seed::InitSeedParam666(&tA.pSeed, 1234);
    tB = tA;
    CHECK(Mi::GetRandomNumberInRange(7, 7, 0, &tA) == 7);
    CHECK(Mi::GetRandomNumberInRange(9, 2, 0, &tA) == 9);
    bool bLow = false;
    bool bHigh = false;
    for (int i = 0; i < 400; i++) {
        const int n = Mi::GetRandomNumberInRange(3, 8, 0, &tA);
        CHECK(n >= 3);
        CHECK(n <= 8);
        bLow = bLow || n == 3;
        bHigh = bHigh || n == 8;
        // The same seed gives the same draws.
        CHECK(Mi::GetRandomNumberInRange(3, 8, 0, &tB) == n);
    }
    CHECK(bLow);
    CHECK(bHigh);
}

TEST_CASE("d2common: SetDamageStats writes the damage profile onto the missile's stats") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    Range t = MakeRange();
    REQUIRE(t.pTarget != nullptr);
    D2UnitStrc * pMissile = FireAt(t, kArrow, 1);
    REQUIRE(pMissile != nullptr);
    const int32_t nFlags = Mi::GetFlags(pMissile);
    D2MissileDamageDataStrc tData;
    memset(&tData, 0, sizeof(tData));
    // Flag 1 sets missile flag 1, flag 4 sets missile flag 2; 0x100/0x200/0x400 the bypasses, 2 deadly strike.
    tData.nFlags = 1 | 2 | 4 | 0x100 | 0x200 | 0x400;
    tData.nMinDamage = 11;
    tData.nMaxDamage = 22;
    tData.nFireMinDamage = 3;
    tData.nFireMaxDamage = 4;
    tData.nColdLength = 25;
    tData.nPoisonCount = 2;
    tData.nStaminaDrainMaxDamage = 9;
    tData.nBurnLength = 30;
    tData.nDamagePercent = 40;
    Mi::SetFlags(pMissile, 0);
    Mi::SetDamageStats(t.pShooter, pMissile, &tData, 6);
    CHECK(Mi::GetFlags(pMissile) == 3);
    CHECK(D2cStat(pMissile, UNITSTAT_level) == 6);
    CHECK(D2cStat(pMissile, UNITSTAT_mindamage) == 11);
    CHECK(D2cStat(pMissile, UNITSTAT_maxdamage) == 22);
    CHECK(D2cStat(pMissile, UNITSTAT_firemindam) == 3);
    CHECK(D2cStat(pMissile, UNITSTAT_firemaxdam) == 4);
    CHECK(D2cStat(pMissile, UNITSTAT_coldlength) == 25);
    CHECK(D2cStat(pMissile, UNITSTAT_poison_count) == 2);
    CHECK(D2cStat(pMissile, UNITSTAT_stamdrainmaxdam) == 9);
    // firelength is written twice: the fire length, then the burn length wins.
    CHECK(D2cStat(pMissile, UNITSTAT_firelength) == 30);
    CHECK(D2cStat(pMissile, UNITSTAT_damagepercent) == 40);
    CHECK(D2cStat(pMissile, UNITSTAT_skill_bypass_undead) == 1);
    CHECK(D2cStat(pMissile, UNITSTAT_skill_bypass_demons) == 1);
    CHECK(D2cStat(pMissile, UNITSTAT_skill_bypass_beasts) == 1);
    CHECK(D2cStat(pMissile, UNITSTAT_item_deadlystrike) == 1);
    // Not a missile: nothing is written.
    const int32_t nLevel = D2cStat(t.pShooter, UNITSTAT_level);
    Mi::SetDamageStats(nullptr, t.pShooter, &tData, nLevel + 5);
    CHECK(D2cStat(t.pShooter, UNITSTAT_level) == nLevel);
    Mi::SetFlags(pMissile, nFlags);
}

TEST_CASE("d2common: EvaluateMissileFormula adds the owner's mastery to ApplyMastery missiles") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    Range t = MakeRange();
    REQUIRE(t.pTarget != nullptr);
    D2UnitStrc * pMissile = FireAt(t, kGroundFireMastery, 1);
    REQUIRE(pMissile != nullptr);
    D2MissilesTxt * p = Txt(kGroundFireMastery);
    // missiles.txt groundfiremedium (681): ApplyMastery, no skill, EType fire, EMin 10, EMax 14, HitShift 3.
    REQUIRE((p->aFlagBytes[1] & 1) != 0);
    REQUIRE(p->Skill <= 0);
    REQUIRE(p->EType == 1);
    REQUIRE(p->SrcDamage == 0);
    REQUIRE(p->SrcMissDmg == 0);
    D2MissileDamageDataStrc tData;
    Mi::EvaluateMissileFormula(&tData, t.pShooter, nullptr, pMissile, 1);
    CHECK(tData.nFireMinDamage == 10 << 3);
    CHECK(tData.nFireMaxDamage == 14 << 3);
    CHECK(tData.nFireLength == ElemLength(kGroundFireMastery, 1));

    // With 50% fire mastery the elemental damage gains half: 80 + 40, 112 + 56.
    SE::SetUnitStat(t.pShooter, UNITSTAT_passive_fire_mastery, 50, 0);
    Mi::EvaluateMissileFormula(&tData, t.pShooter, nullptr, pMissile, 1);
    CHECK(tData.nFireMinDamage == 120);
    CHECK(tData.nFireMaxDamage == 168);
    // Mastery of another element does nothing for fire.
    SE::SetUnitStat(t.pShooter, UNITSTAT_passive_fire_mastery, 0, 0);
    SE::SetUnitStat(t.pShooter, UNITSTAT_passive_cold_mastery, 50, 0);
    Mi::EvaluateMissileFormula(&tData, t.pShooter, nullptr, pMissile, 1);
    CHECK(tData.nFireMinDamage == 80);
    SE::SetUnitStat(t.pShooter, UNITSTAT_passive_cold_mastery, 0, 0);

    // The same row read as each other element takes that element's mastery (the row's EType is put
    // back after): lightning 2, cold 4 and freeze 12 (cold mastery), poison 5.
    const char nEType = p->EType;
    struct ElementCase {
        int nType;
        eD2UnitStat eMastery;
    };
    const ElementCase aCases[4] = {{2, UNITSTAT_passive_ltng_mastery}, {4, UNITSTAT_passive_cold_mastery},
                                   {12, UNITSTAT_passive_cold_mastery}, {5, UNITSTAT_passive_pois_mastery}};
    for (const ElementCase & c : aCases) {
        CAPTURE(c.nType);
        p->EType = (char)c.nType;
        for (int nMastery : {0, 25}) {
            SE::SetUnitStat(t.pShooter, c.eMastery, nMastery, 0);
            Mi::EvaluateMissileFormula(&tData, t.pShooter, nullptr, pMissile, 1);
            const int nMin = c.nType == 2 ? tData.nLightMinDamage : c.nType == 5 ? tData.nPoisonMinDamage : tData.nColdMinDamage;
            const int nMax = c.nType == 2 ? tData.nLightMaxDamage : c.nType == 5 ? tData.nPoisonMaxDamage : tData.nColdMaxDamage;
            CHECK(nMin == 80 + 80 * nMastery / 100);
            CHECK(nMax == 112 + 112 * nMastery / 100);
            CHECK(tData.nFireMinDamage == 0);
        }
        SE::SetUnitStat(t.pShooter, c.eMastery, 0, 0);
    }
    p->EType = nEType;

    // No owner, no missile, or a missile that is not one: all zero.
    for (int i = 0; i < 3; i++) {
        memset(&tData, 0x55, sizeof(tData));
        if (i == 0) {
            Mi::EvaluateMissileFormula(&tData, nullptr, nullptr, pMissile, 1);
        } else if (i == 1) {
            Mi::EvaluateMissileFormula(&tData, t.pShooter, nullptr, nullptr, 1);
        } else {
            Mi::EvaluateMissileFormula(&tData, t.pShooter, nullptr, t.pTarget, 1);
        }
        D2MissileDamageDataStrc tZero;
        memset(&tZero, 0, sizeof(tZero));
        CHECK(memcmp(&tData, &tZero, sizeof(tData)) == 0);
    }
}

TEST_CASE("d2common: EvaluateMissileFormula gives a SrcDamage missile its monster owner's damage") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    // missiles.txt arrow: SrcDamage 128 (all of the source's damage), no damage of its own.
    REQUIRE(Txt(kArrow)->SrcDamage == 128);
    REQUIRE(Txt(kArrow)->MinDamage == 0);
    // A skeleton, and a rogue hireling (monstats 271, merc type 1) whose dexterity is its damage percent.
    for (int nClass : {0, 271}) {
        CAPTURE(nClass);
        D2UnitStrc * pOwner = D2cSpawnMonster(nClass, 0, 0);
        REQUIRE(pOwner != nullptr);
        D2UnitStrc * pArrow = D2cFire(pOwner, kArrow, 1, D2cX(pOwner) + 6, D2cY(pOwner));
        REQUIRE(pArrow != nullptr);
        D2MissileDamageDataStrc tData;
        Mi::EvaluateMissileFormula(&tData, pOwner, nullptr, pArrow, 1);
        CHECK((tData.nFlags & 1) != 0);
        CHECK((tData.nFlags & 2) == 0);
        CHECK(tData.nMinDamage == D2cStat(pOwner, UNITSTAT_mindamage) << 8);
        CHECK(tData.nMaxDamage == D2cStat(pOwner, UNITSTAT_maxdamage) << 8);
        int nPercent = D2cStat(pOwner, UNITSTAT_damagepercent) + D2cStat(pArrow, UNITSTAT_damagepercent);
        nPercent += std::max(D2cStat(pOwner, UNITSTAT_item_mindamage_percent), D2cStat(pOwner, UNITSTAT_item_maxdamage_percent));
        if (nClass == 271) {
            nPercent += D2cStat(pOwner, UNITSTAT_dexterity);
        }
        CHECK(tData.nDamagePercent == std::max(-90, nPercent));
        // 100% critical strike, or 100% deadly strike, marks the hit (flag 2).
        SE::SetUnitStat(pOwner, UNITSTAT_passive_critical_strike, 100, 0);
        Mi::EvaluateMissileFormula(&tData, pOwner, nullptr, pArrow, 1);
        CHECK((tData.nFlags & 2) != 0);
        SE::SetUnitStat(pOwner, UNITSTAT_passive_critical_strike, 0, 0);
        SE::SetUnitStat(pOwner, UNITSTAT_item_deadlystrike, 100, 0);
        Mi::EvaluateMissileFormula(&tData, pOwner, nullptr, pArrow, 1);
        CHECK((tData.nFlags & 2) != 0);
        SE::SetUnitStat(pOwner, UNITSTAT_item_deadlystrike, 0, 0);
        // The owner's bypass stats become the 0x100, 0x200, 0x400 flags.
        SE::SetUnitStat(pOwner, UNITSTAT_skill_bypass_undead, 1, 0);
        SE::SetUnitStat(pOwner, UNITSTAT_skill_bypass_demons, 1, 0);
        SE::SetUnitStat(pOwner, UNITSTAT_skill_bypass_beasts, 1, 0);
        Mi::EvaluateMissileFormula(&tData, pOwner, nullptr, pArrow, 1);
        CHECK((tData.nFlags & 0x700) == 0x700);
        SE::SetUnitStat(pOwner, UNITSTAT_skill_bypass_undead, 0, 0);
        SE::SetUnitStat(pOwner, UNITSTAT_skill_bypass_demons, 0, 0);
        SE::SetUnitStat(pOwner, UNITSTAT_skill_bypass_beasts, 0, 0);
        // A damage percent below -90 is held at -90.
        const int32_t nSaved = SE::GetUnitStat(pOwner, UNITSTAT_damagepercent, 0);
        SE::SetUnitStat(pOwner, UNITSTAT_damagepercent, -500, 0);
        Mi::EvaluateMissileFormula(&tData, pOwner, nullptr, pArrow, 1);
        CHECK(tData.nDamagePercent == -90);
        SE::SetUnitStat(pOwner, UNITSTAT_damagepercent, nSaved, 0);
    }
}
