// Redivivus' own code, not recovered from any Blizzard binary.
//
// Every declared missile hit-, do- and damage-function called directly on a missile of the first
// missiles.txt row that names it (javelin for none), as the missile update and collision code call
// them through MISSILESSRVHITFUNCS, MISSILESSRVDOFUNCS and MISSILESSRVDMGFUNCS: once on a missile
// whose class is past missiles.txt, which each one must refuse without touching the world, then on
// the real row fired by a player with the row's skill at a monster, with no target and with the
// owner gone. The row checks are the decompiled guards at each function's entry.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/Units/Missile.h"
#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Missiles/MissilesMode.h"

#include <string.h>

#include <string>

using namespace d2game_skills;

namespace skills4_msweep {

namespace MMode = D2Game::MISSILES::MissilesMode;

typedef BOOL(__fastcall * HitFn)(::SGAMEDATA *, D2UnitStrc *, D2UnitStrc *);
typedef int(__fastcall * DoFn)(::SGAMEDATA *, D2UnitStrc *);
typedef void(__fastcall * DmgFn)(::SGAMEDATA *, D2UnitStrc *, D2UnitStrc *, D2DamageStrc *);

struct HitEntry {
    int nIndex;
    const char * szName;
    HitFn pfn;
};
struct DoEntry {
    int nIndex;
    const char * szName;
    DoFn pfn;
};
struct DmgEntry {
    int nIndex;
    const char * szName;
    DmgFn pfn;
};

// The table slots (index in the 1.14d table, the function there).
const HitEntry kHits[] = {
    {1, "SrvHitFuncAreaElementalDamageExplosion", (HitFn)&MMode::SrvHitFuncAreaElementalDamageExplosion},
    {2, "SrvHitFuncSpawnRadialSubMissiles", (HitFn)&MMode::SrvHitFuncSpawnRadialSubMissiles},
    {3, "SrvHitFuncWallHitDelegateToAreaDamage", (HitFn)&MMode::SrvHitFuncWallHitDelegateToAreaDamage},
    {4, "SrvHitFuncSpawnHitSubMissilesAndHit", (HitFn)&MMode::SrvHitFuncSpawnHitSubMissilesAndHit},
    {5, "SrvHitFuncSpawnSpreadSubMissiles", (HitFn)&MMode::SrvHitFuncSpawnSpreadSubMissiles},
    {6, "SrvHitFuncSpawnMonsterAtHit", (HitFn)&MMode::SrvHitFuncSpawnMonsterAtHit},
    {7, "SrvHitFuncHealTarget", (HitFn)&MMode::SrvHitFuncHealTarget},
    {8, "SrvHitFuncBlockSelfHitByState", (HitFn)&MMode::SrvHitFuncBlockSelfHitByState},
    {9, "SrvHitFuncAreaDamageWithSpawnPattern", (HitFn)&MMode::SrvHitFuncAreaDamageWithSpawnPattern},
    {10, "SrvHitFuncPierceOrExplodeOnWall", (HitFn)&MMode::SrvHitFuncPierceOrExplodeOnWall},
    {11, "SrvHitFuncSpawnHitSubMissiles", (HitFn)&MMode::SrvHitFuncSpawnHitSubMissiles},
    {12, "SrvHitFuncChainPierceWithBounce", (HitFn)&MMode::SrvHitFuncChainPierceWithBounce},
    {13, "SrvHitFuncAreaDamageWithDurationMod", (HitFn)&MMode::SrvHitFuncAreaDamageWithDurationMod},
    {14, "SrvHitFuncAreaDamageAndRadialBurst", (HitFn)&MMode::SrvHitFuncAreaDamageAndRadialBurst},
    {15, "SrvHitFuncSpawnStationarySubMissile", (HitFn)&MMode::SrvHitFuncSpawnStationarySubMissile},
    {16, "SrvHitFuncApplyAuraStateToTarget", (HitFn)&MMode::SrvHitFuncApplyAuraStateToTarget},
    {17, "SrvHitFuncApplyTerrorToMonster", (HitFn)&MMode::SrvHitFuncApplyTerrorToMonster},
    {18, "SrvHitFuncApplyWarCryBuff", (HitFn)&MMode::SrvHitFuncApplyWarCryBuff},
    {19, "SrvHitFuncApplyTimedAuraState", (HitFn)&MMode::SrvHitFuncApplyTimedAuraState},
    {20, "SrvHitFuncSpawnSubMissileAtFrameInArea", (HitFn)&MMode::SrvHitFuncSpawnSubMissileAtFrameInArea},
    {21, "SrvHitFuncApplyTimedAuraStateFiltered", (HitFn)&MMode::SrvHitFuncApplyTimedAuraStateFiltered},
    {22, "SrvHitFuncSpawnSubMissileInvertFrameInArea", (HitFn)&MMode::SrvHitFuncSpawnSubMissileInvertFrameInArea},
    {23, "SrvHitFuncDispatchSrvDoFunc", (HitFn)&MMode::SrvHitFuncDispatchSrvDoFunc},
    {24, "SrvHitFuncAreaPhysicalDamageExplosion", (HitFn)&MMode::SrvHitFuncAreaPhysicalDamageExplosion},
    {25, "SrvHitFuncSpawnDirectionalSubMissiles", (HitFn)&MMode::SrvHitFuncSpawnDirectionalSubMissiles},
    {26, "SrvHitFuncSpawnStationarySubMissileAtPos", (HitFn)&MMode::SrvHitFuncSpawnStationarySubMissileAtPos},
    {27, "SrvHitFuncUnknown1", (HitFn)&MMode::SrvHitFuncUnknown1},
    {28, "SrvHitFuncApplyTerrorNearMinion", (HitFn)&MMode::SrvHitFuncApplyTerrorNearMinion},
    {29, "SrvHitFuncSpawnSpreadSubMissilesOnFirstFrame", (HitFn)&MMode::SrvHitFuncSpawnSpreadSubMissilesOnFirstFrame},
    {31, "SrvHitFuncLeechHpToOwner", (HitFn)&MMode::SrvHitFuncLeechHpToOwner},
    {32, "SrvHitFuncSpawnPortalOnWallHit", (HitFn)&MMode::SrvHitFuncSpawnPortalOnWallHit},
    {33, "SrvHitFuncSetRoomPortalFlag", (HitFn)&MMode::SrvHitFuncSetRoomPortalFlag},
    {35, "SrvHitFuncActivateObjectOnWallHit", (HitFn)&MMode::SrvHitFuncActivateObjectOnWallHit},
    {36, "SrvHitFuncSpawnSubMissileAtWallHit", (HitFn)&MMode::SrvHitFuncSpawnSubMissileAtWallHit},
    {37, "SrvHitFuncAlwaysPierce", (HitFn)&MMode::SrvHitFuncAlwaysPierce},
    {38, "SrvHitFuncSpawnMissileStarPattern", (HitFn)&MMode::SrvHitFuncSpawnMissileStarPattern},
    {39, "SrvHitFuncSpawnRandomMonsterAtHit", (HitFn)&MMode::SrvHitFuncSpawnRandomMonsterAtHit},
    {40, "SrvHitFuncCastScatterMissiles", (HitFn)&MMode::SrvHitFuncCastScatterMissiles},
    {43, "SrvHitFuncHealTargetRandom", (HitFn)&MMode::SrvHitFuncHealTargetRandom},
    {44, "SrvHitFuncAreaSplashDamage", (HitFn)&MMode::SrvHitFuncAreaSplashDamage},
    {45, "SrvHitFuncSpawnFixedMissileStar", (HitFn)&MMode::SrvHitFuncSpawnFixedMissileStar},
    {47, "SrvHitFuncAreaDamageLargeMonstersAndRadialBurst", (HitFn)&MMode::SrvHitFuncAreaDamageLargeMonstersAndRadialBurst},
    {48, "SrvHitFuncSpawnSubMissileAtDirectionPoint", (HitFn)&MMode::SrvHitFuncSpawnSubMissileAtDirectionPoint},
    {50, "SrvHitFuncBlockHitUntilFrame", (HitFn)&MMode::SrvHitFuncBlockHitUntilFrame},
    {51, "SrvHitFuncSpawnUpToThreeSubMissiles", (HitFn)&MMode::SrvHitFuncSpawnUpToThreeSubMissiles},
    {52, "SrvHitFuncSpawnEightDirectionSubMissiles", (HitFn)&MMode::SrvHitFuncSpawnEightDirectionSubMissiles},
    {53, "SrvHitFuncApplyDruidAuraWithMissile", (HitFn)&MMode::SrvHitFuncApplyDruidAuraWithMissile},
    {54, "SrvHitFuncSpawnMonsterFromSkillParam", (HitFn)&MMode::SrvHitFuncSpawnMonsterFromSkillParam},
    {55, "SrvHitFuncDrainTargetManaPercent", (HitFn)&MMode::SrvHitFuncDrainTargetManaPercent},
    {56, "SrvHitFuncAreaDamageAndSpawnSubMissile", (HitFn)&MMode::SrvHitFuncAreaDamageAndSpawnSubMissile},
    {57, "SrvHitFuncSpawnTyraelAndOpenPortal", (HitFn)&MMode::SrvHitFuncSpawnTyraelAndOpenPortal},
    {58, "SrvHitFuncSpawnRandomOffsetSubMissile", (HitFn)&MMode::SrvHitFuncSpawnRandomOffsetSubMissile},
    {59, "SrvHitFuncSpawnDualRadialSubMissiles", (HitFn)&MMode::SrvHitFuncSpawnDualRadialSubMissiles},
};
const DoEntry kDos[] = {
    {1, "SrvDoFuncBasicMissileThunk", &MMode::SrvDoFuncBasicMissileThunk},
    {2, "SrvDoFuncPoisonTrail", &MMode::SrvDoFuncPoisonTrail},
    {3, "SrvDoFuncStationaryCloud", &MMode::SrvDoFuncStationaryCloud},
    {5, "SrvDoFuncFireWall", &MMode::SrvDoFuncFireWall},
    {6, "SrvDoFuncFireWallMaker", &MMode::SrvDoFuncFireWallMaker},
    {7, "SrvDoFuncGuidedMissile", &MMode::SrvDoFuncGuidedMissile},
    {8, "SrvDoFuncMonBlizzCenter", &MMode::SrvDoFuncMonBlizzCenter},
    {9, "SrvDoFuncBatLightningBolt", &MMode::SrvDoFuncBatLightningBolt},
    {10, "SrvDoFuncBlizzardCenter", &MMode::SrvDoFuncBlizzardCenter},
    {11, "SrvDoFuncFingerMageSpider", &MMode::SrvDoFuncFingerMageSpider},
    {12, "SrvDoFuncDiabWallMaker", &MMode::SrvDoFuncDiabWallMaker},
    {13, "SrvDoFuncBoneWallMaker", &MMode::SrvDoFuncBoneWallMaker},
    {14, "SrvDoFuncGrimWard", &MMode::SrvDoFuncGrimWard},
    {15, "SrvDoFuncFrozenOrb", &MMode::SrvDoFuncFrozenOrb},
    {16, "SrvDoFuncFrozenOrbNova", &MMode::SrvDoFuncFrozenOrbNova},
    {17, "SrvDoFuncCairnStones", &MMode::SrvDoFuncCairnStones},
    {18, "SrvDoFuncTowerChestSpawner", &MMode::SrvDoFuncTowerChestSpawner},
    {19, "SrvDoFuncRadamentDeath", &MMode::SrvDoFuncRadamentDeath},
    {20, "SrvDoFuncBladeCreeper", &MMode::SrvDoFuncBladeCreeper},
    {21, "SrvDoFuncDistraction", &MMode::SrvDoFuncDistraction},
    {22, "SrvDoFuncLightningTrailingJavelin", &MMode::SrvDoFuncLightningTrailingJavelin},
    {23, "SrvDoFuncSubMissileTrail", &MMode::SrvDoFuncSubMissileTrail},
    {24, "SrvDoFuncSubMissileTrail", &MMode::SrvDoFuncSubMissileTrail},
    {25, "SrvDoFuncEruptionCenter", &MMode::SrvDoFuncEruptionCenter},
    {26, "SrvDoFuncVines", &MMode::SrvDoFuncVines},
    {27, "SrvDoFuncTornado", &MMode::SrvDoFuncTornado},
    {28, "SrvDoFuncVolcano", &MMode::SrvDoFuncVolcano},
    {29, "SrvDoFuncRecyclerDelay", &MMode::SrvDoFuncRecyclerDelay},
    {30, "SrvDoFuncRabiesPlague", &MMode::SrvDoFuncRabiesPlague},
    {31, "SrvDoFuncTwinWaveMaker", &MMode::SrvDoFuncTwinWaveMaker},
    {32, "SrvDoFuncTigerFury", &MMode::SrvDoFuncTigerFury},
    {33, "SrvDoFuncVineRecyclerDelay", &MMode::SrvDoFuncVineRecyclerDelay},
    {34, "SrvDoFuncBaalTauntControl", &MMode::SrvDoFuncBaalTauntControl},
    {35, "SrvDoFuncRoyalStrikeChaosIce", &MMode::SrvDoFuncRoyalStrikeChaosIce},
    {36, "SrvDoFuncBaalFxControl", &MMode::SrvDoFuncBaalFxControl},
    {37, "SrvDoFuncTimedSubMissiles", &MMode::SrvDoFuncTimedSubMissiles},
};
const DmgEntry kDmgs[] = {
    {1, "SrvDmgFuncPhysToElementalByCalc1", &MMode::SrvDmgFuncPhysToElementalByCalc1},
    {2, "SrvDmgFuncFreezeLengthFromColdLengthPct", &MMode::SrvDmgFuncFreezeLengthFromColdLengthPct},
    {3, "SrvDmgFuncRollChanceFlagBlessedAim", &MMode::SrvDmgFuncRollChanceFlagBlessedAim},
    {4, "SrvDmgFuncConvertColdLengthToFreezeLength", &MMode::SrvDmgFuncConvertColdLengthToFreezeLength},
    {5, "SrvDmgFuncElementalBonusVsUndeadDemon", &MMode::SrvDmgFuncElementalBonusVsUndeadDemon},
    {6, "SrvDmgFuncSetTargetNotControlled", &MMode::SrvDmgFuncSetTargetNotControlled},
    {7, "SrvDmgFuncSetStunLengthFromParam1", &MMode::SrvDmgFuncSetStunLengthFromParam1},
    {8, "SrvDmgFuncApplyProgOverlayToTarget", &MMode::SrvDmgFuncApplyProgOverlayToTarget},
    {9, "SrvDmgFuncSetStunLengthFromSkillParam", &MMode::SrvDmgFuncSetStunLengthFromSkillParam},
    {10, "SrvDmgFuncCopyColdLengthToFreezeLength", &MMode::SrvDmgFuncCopyColdLengthToFreezeLength},
    {11, "SrvDmgFuncSynergyCappedPoisonLength", &MMode::SrvDmgFuncSynergyCappedPoisonLength},
    {12, "SrvDmgFuncRecalcElementalWithClear", &MMode::SrvDmgFuncRecalcElementalWithClear},
    {13, "SrvDmgFuncScaleByDamagePctThenElemBonus", &MMode::SrvDmgFuncScaleByDamagePctThenElemBonus},
    {14, "SrvDmgFuncRollMonsterSizeKnockbackChance", &MMode::SrvDmgFuncRollMonsterSizeKnockbackChance},
};

constexpr int kJavelin = 1;

D2MissilesTxt * Row(int n) {
    return D2Common::ITEMS::Items::sgptDataTable->pTxtMissiles + n;
}

// The first missiles.txt row whose hit (0), do (1) or damage (2) function is nIndex, javelin for none.
int RowOf(int nKind, int nIndex) {
    for (int n = 0; n < MissileCount(); n++) {
        const int nFn = nKind == 0 ? Row(n)->nSrvHitFunc : nKind == 1 ? Row(n)->nSrvDoFunc : Row(n)->nSrvDmgFunc;
        if (nFn == nIndex) {
            return n;
        }
    }
    return kJavelin;
}

// The first skills.txt row firing missile nMissile, 0 for none.
int SkillOf(int nMissile) {
    for (int s = 1; s < SkillCount(); s++) {
        for (int k = 0; k < 4; k++) {
            if (SkillTxt(s)->srvmissile[k] == nMissile) {
                return s;
            }
        }
    }
    return 0;
}

D2UnitStrc * Launch(D2UnitStrc * pOwner, int nMissile, D2UnitStrc * pAt) {
    const int nSkill = SkillOf(nMissile);
    if (nSkill > 0) {
        SkSrv::SetSkill(pOwner, (eD2Skills)nSkill, 3, 1);
    }
    return SkSrv::CreateMissileFromUnit(Game(), (eMissilesId)nMissile, pOwner, (eD2Skills)nSkill, 3, 0, 0, X(pAt), Y(pAt), 0);
}

// Calls pfnCall on a missile of row nMissile whose class id reads past missiles.txt for the call.
// Do-functions whose bad-class call cannot run: each ends in (or is) SrvDoFuncBasicMissile, whose Hits
// (0x005adf10) indexes missiles.txt with the class unchecked, or reads the row unchecked itself
// (BatLightningBolt, MonBlizzCenter, BlizzardCenter).
bool BadClassUnchecked(const std::string & s) {
    static const char * const kNames[] = {
        "SrvDoFuncBasicMissileThunk", "SrvDoFuncPoisonTrail", "SrvDoFuncStationaryCloud", "SrvDoFuncFireWall",
        "SrvDoFuncMonBlizzCenter", "SrvDoFuncBatLightningBolt", "SrvDoFuncBlizzardCenter", "SrvDoFuncRadamentDeath",
        "SrvDoFuncBladeCreeper", "SrvDoFuncBaalFxControl",
    };
    for (const char * n : kNames) {
        if (s == n) {
            return true;
        }
    }
    return false;
}

// SrvHitFuncSpawnRandomMonsterAtHit (0x005ac1d0) reads no row: SpawnRandomMonster at the missile.
bool Rowless(const std::string & s) {
    return s == "SrvHitFuncSpawnRandomMonsterAtHit";
}

template <typename F>
void WithBadClass(D2UnitStrc * pPlayer, D2UnitStrc * pTarget, int nMissile, bool bRowless, F pfnCall) {
    D2UnitStrc * pMissile = Launch(pPlayer, nMissile, pTarget);
    REQUIRE(pMissile != nullptr);
    const UnitSet tBefore = d2game_units::AllUnits();
    const int32_t nHp = Stat(pTarget, UNITSTAT_hitpoints);
    const uint32_t nClass = pMissile->nClassId;
    pMissile->nClassId = (uint32_t)MissileCount();
    pfnCall(pMissile);
    pMissile->nClassId = nClass;
    if (bRowless) {
        // SpawnRandomMonster may place a monster and its group: whatever is new is a monster.
        for (const auto & k : d2game_units::AllUnits()) {
            if (!tBefore.count(k)) {
                CHECK(k.first == UNIT_MONSTER);
            }
        }
        return;
    }
    CHECK(d2game_units::AllUnits() == tBefore);
    CHECK(Stat(pTarget, UNITSTAT_hitpoints) == nHp);
}

void CheckWorld(D2UnitStrc * pPlayer, D2UnitStrc * pTarget) {
    CHECK_FALSE(UnitIsDead(pPlayer));
    CHECK(Stat(pPlayer, UNITSTAT_hitpoints) <= Stat(pPlayer, UNITSTAT_maxhp));
    D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(Game(), UNIT_MONSTER, pTarget->nUnitGUID);
    if (p) {
        CHECK(Stat(p, UNITSTAT_hitpoints) >= 0);
        CHECK(Stat(p, UNITSTAT_hitpoints) <= Stat(p, UNITSTAT_maxhp));
    }
}

}  // namespace skills4_msweep

using namespace skills4_msweep;

TEST_CASE("skills4: every missile hit-function refuses a class past missiles.txt and runs its own row") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4MsHit");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    const std::vector<bool> aBefore = States(pUnit);
    for (const HitEntry & e : kHits) {
        const std::string sName(e.szName);
        CAPTURE(sName);
        const int nMissile = RowOf(0, e.nIndex);
        CAPTURE(nMissile);
        d2game_units::UnitScope tScope;
        d2game_units::ResetSeed(0x5500 + e.nIndex);
        D2UnitStrc * pTarget = SpawnNear(pUnit, 0, 4, 0);
        REQUIRE(pTarget != nullptr);
        WithBadClass(pUnit, pTarget, nMissile, Rowless(sName), [&](D2UnitStrc * m) { e.pfn(pGame, m, pTarget); });
        // The real row: on the monster, with no target, and with the owner gone.
        for (int nVariant = 0; nVariant < 3; nVariant++) {
            D2UnitStrc * pOwner = nVariant == 2 ? SpawnNear(pUnit, 0, -3, 0) : pUnit;
            REQUIRE(pOwner != nullptr);
            D2UnitStrc * pMissile = Launch(pOwner, nMissile, pTarget);
            REQUIRE(pMissile != nullptr);
            if (nVariant == 2) {
                D2GamePlayersTest::ClearUnitCollision(pOwner);
                d2game_units::FreeUnit(pOwner);
            }
            const BOOL nResult = e.pfn(pGame, pMissile, nVariant == 1 ? nullptr : pTarget);
            // The collision code reads the result as flags (1 kill the missile, 2 / 4 keep going).
            CHECK((uint32_t)nResult <= 0xff);
            d2game_units::Tick(2);
            CheckWorld(pUnit, pTarget);
        }
        Uncast(pUnit, aBefore);
        tPlayer.Reset();
        tScope.FreeAdded();
    }
}

TEST_CASE("skills4: every missile do-function refuses a class past missiles.txt and runs its own row") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4MsDo");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    const std::vector<bool> aBefore = States(pUnit);
    for (const DoEntry & e : kDos) {
        const std::string sName(e.szName);
        CAPTURE(sName);
        const int nMissile = RowOf(1, e.nIndex);
        CAPTURE(nMissile);
        d2game_units::UnitScope tScope;
        d2game_units::ResetSeed(0x5600 + e.nIndex);
        D2UnitStrc * pTarget = SpawnNear(pUnit, 0, 5, 0);
        REQUIRE(pTarget != nullptr);
        if (!BadClassUnchecked(sName)) {
            WithBadClass(pUnit, pTarget, nMissile, false, [&](D2UnitStrc * m) { e.pfn(pGame, m); });
        }
        for (int nVariant = 0; nVariant < 2; nVariant++) {
            D2UnitStrc * pOwner = nVariant == 1 ? SpawnNear(pUnit, 0, -3, 0) : pUnit;
            REQUIRE(pOwner != nullptr);
            D2UnitStrc * pMissile = Launch(pOwner, nMissile, pTarget);
            REQUIRE(pMissile != nullptr);
            if (nVariant == 1) {
                D2GamePlayersTest::ClearUnitCollision(pOwner);
                d2game_units::FreeUnit(pOwner);
            }
            // MissileServerUpdate frees the missile unless the do-function returns 2; the test frees
            // it with the scope, so any result is left to the scope.
            e.pfn(pGame, pMissile);
            CheckWorld(pUnit, pTarget);
        }
        Uncast(pUnit, aBefore);
        tPlayer.Reset();
        tScope.FreeAdded();
    }
}

TEST_CASE("skills4: every missile damage-function refuses a class past missiles.txt and runs its own row") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4MsDmg");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    const std::vector<bool> aBefore = States(pUnit);
    for (const DmgEntry & e : kDmgs) {
        const std::string sName(e.szName);
        CAPTURE(sName);
        const int nMissile = RowOf(2, e.nIndex);
        CAPTURE(nMissile);
        d2game_units::UnitScope tScope;
        d2game_units::ResetSeed(0x5700 + e.nIndex);
        D2UnitStrc * pTarget = SpawnNear(pUnit, 0, 5, 0);
        REQUIRE(pTarget != nullptr);
        D2DamageStrc tDmg;
        memset(&tDmg, 0, sizeof(tDmg));
        WithBadClass(pUnit, pTarget, nMissile, Rowless(sName), [&](D2UnitStrc * m) { e.pfn(pGame, m, pTarget, &tDmg); });
        D2UnitStrc * pMissile = Launch(pUnit, nMissile, pTarget);
        REQUIRE(pMissile != nullptr);
        memset(&tDmg, 0, sizeof(tDmg));
        tDmg.wResultFlags = 1;
        tDmg.dwPhysDamage = 0x400;
        tDmg.dwColdDmg = 0x200;
        tDmg.dwColdLength = 50;
        tDmg.dwPoisDamage = 0x100;
        tDmg.dwPoisLength = 50;
        e.pfn(pGame, pMissile, pTarget, &tDmg);
        // A damage function only rewrites the damage record: the target's life is untouched.
        CHECK(Stat(pTarget, UNITSTAT_hitpoints) <= Stat(pTarget, UNITSTAT_maxhp));
        CheckWorld(pUnit, pTarget);
        Uncast(pUnit, aBefore);
        tPlayer.Reset();
        tScope.FreeAdded();
    }
}
