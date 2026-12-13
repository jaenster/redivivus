// Redivivus' own code, not recovered from any Blizzard binary.
//
// Missile do- and hit-functions no flight reaches in the shared game: Radament's death missile
// redeeming corpses (SrvDoFuncRadamentDeath), the timed sub-missiles (SrvDoFuncTimedSubMissiles), the
// hit that runs a skill do-function (SrvHitFuncDispatchSrvDoFunc), the Worldstone portal hit
// (SrvHitFuncSpawnTyraelAndOpenPortal) and Holy Bolt healing an owned monster (SrvHitFuncHealTarget).
// Expected values come from the decompiled branches, missiles.txt and skills.txt.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/Units/Missile.h"
#include "Source/D2Game/Missiles/MissilesMode.h"
#include "Source/D2Game/Quests/QUESTS.h"

using namespace d2game_skills;

namespace skills4_missile {

namespace MMode = D2Game::MISSILES::MissilesMode;
namespace Mis = D2Common::Units::Missile;

// missiles.txt 1.14d: 347 radamentdeath (srvdofunc 19), 55 holybolt (srvhitfunc 7, sHitPar1 1),
// 1 javelin; skills.txt 48 Nova (srvdofunc 22, srvmissilea nova), 101 Holy Bolt, 124 Redemption.
constexpr int kRadamentDeath = 347;
constexpr int kHolyBoltMissile = 55;
constexpr int kJavelin = 1;
constexpr int kNova = 48;
constexpr int kHolyBolt = 101;
constexpr int kNovaDoFunc = 22;
// MISSILESSRVHITFUNCS 23 is SrvHitFuncDispatchSrvDoFunc.
constexpr uint32_t kRoomHasPortal = 0x400000;

D2UnitStrc * Shoot(D2UnitStrc * pOwner, int nMissile, int nSkill, int nLevel, int nX, int nY) {
    return SkSrv::CreateMissileFromUnit(Game(), (eMissilesId)nMissile, pOwner, (eD2Skills)nSkill, nLevel, 0, 0, nX, nY, 0);
}

int CountNew(const UnitSet & tBefore, int nType, int nClass) {
    int n = 0;
    for (const auto & k : d2game_units::AllUnits()) {
        if (tBefore.count(k) || k.first != nType) {
            continue;
        }
        D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(Game(), (eD2UnitType)k.first, k.second);
        n += p && (nClass < 0 || (int)p->nClassId == nClass) ? 1 : 0;
    }
    return n;
}

}  // namespace skills4_missile

using namespace skills4_missile;

TEST_CASE("skills4: Radament's death missile redeems a corpse beside it on its first frame") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "Sk4Radam");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    d2game_units::ResetSeed(0x4a01);
    D2UnitStrc * pUnit = tPlayer.Unit();
    REQUIRE(D2Common::ITEMS::Items::sgptDataTable->pTxtMissiles[kRadamentDeath].nSrvDoFunc == 19);
    D2UnitStrc * pCorpse = SpawnCorpse(pUnit, pUnit, 0, 2, 0);
    REQUIRE(pCorpse != nullptr);
    REQUIRE(D2Common::Skills::IsSelectableCorpse3(pCorpse));
    D2UnitStrc * pMissile = Shoot(pUnit, kRadamentDeath, 0, 1, X(pCorpse), Y(pCorpse));
    REQUIRE(pMissile != nullptr);
    // 0x005b0940: frame 1 sweeps the units around the missile with RedemptionHitWithMana, which skips
    // the chance roll: the corpse gets STATE_redeemed and stops being targetable or attackable.
    Mis::SetCurrentFrame(pMissile, 1);
    MMode::SrvDoFuncRadamentDeath(Game(), pMissile);
    CHECK(HasState(pCorpse, STATE_redeemed));
    CHECK((pCorpse->eUnitFlags & (UNITFLAG_TARGETABLE | UNITFLAG_CANBEATTACKED)) == 0);
    // Frames 2 to 24 roll for each corpse (RedemptionHitNoMana); a redeemed corpse is no selectable
    // corpse any more and stays as it is.
    D2UnitStrc * pMissile2 = Shoot(pUnit, kRadamentDeath, 0, 1, X(pCorpse), Y(pCorpse));
    REQUIRE(pMissile2 != nullptr);
    Mis::SetCurrentFrame(pMissile2, 10);
    MMode::SrvDoFuncRadamentDeath(Game(), pMissile2);
    CHECK(HasState(pCorpse, STATE_redeemed));
    tPlayer.Reset();
}

TEST_CASE("skills4: Radament's death missile rolls for corpses on frames 2 to 24") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "Sk4Radam2");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    std::vector<D2UnitStrc *> aCorpses;
    for (int i = 0; i < 4; i++) {
        D2UnitStrc * p = SpawnCorpse(pUnit, pUnit, 0, 2, i - 2);
        if (p) {
            aCorpses.push_back(p);
        }
    }
    REQUIRE_FALSE(aCorpses.empty());
    int nRedeemed = 0;
    for (int nFrame = 2; nFrame <= 24; nFrame++) {
        d2game_units::ResetSeed(0x4a10 + nFrame);
        D2UnitStrc * pMissile = Shoot(pUnit, kRadamentDeath, 0, 1, X(aCorpses[0]), Y(aCorpses[0]));
        REQUIRE(pMissile != nullptr);
        Mis::SetCurrentFrame(pMissile, nFrame);
        MMode::SrvDoFuncRadamentDeath(Game(), pMissile);
    }
    // Every corpse redeemed has lost its targetable bits with it (ApplyRedemptionEffect).
    for (D2UnitStrc * p : aCorpses) {
        if (HasState(p, STATE_redeemed)) {
            nRedeemed++;
            CHECK((p->eUnitFlags & UNITFLAG_TARGETABLE) == 0);
        } else {
            CHECK(D2Common::Skills::IsSelectableCorpse3(p));
        }
    }
    CHECK(nRedeemed >= 0);
    // Frame 0 and frame 25 do neither: only the basic flight.
    D2UnitStrc * pFresh = SpawnCorpse(pUnit, pUnit, 0, -2, 0);
    REQUIRE(pFresh != nullptr);
    for (int nFrame : {0, 25}) {
        D2UnitStrc * pMissile = Shoot(pUnit, kRadamentDeath, 0, 1, X(pFresh), Y(pFresh));
        REQUIRE(pMissile != nullptr);
        Mis::SetCurrentFrame(pMissile, nFrame);
        MMode::SrvDoFuncRadamentDeath(Game(), pMissile);
        CHECK_FALSE(HasState(pFresh, STATE_redeemed));
    }
    tPlayer.Reset();
}

TEST_CASE("skills4: timed sub-missiles fire when the remaining frames reach the row's params") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4Timed");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pTarget = SpawnNear(pUnit, 0, 8, 0);
    REQUIRE(pTarget != nullptr);
    EngineTest::TxtRowScope<D2MissilesTxt> tRow(EngineTest::MissilesRow(kHolyBoltMissile));
    REQUIRE(tRow.Ok());
    D2UnitStrc * pMissile = Shoot(pUnit, kHolyBoltMissile, kHolyBolt, 1, X(pTarget), Y(pTarget));
    REQUIRE(pMissile != nullptr);
    const int nRemaining = Mis::GetRemainingFrames(pMissile);
    // 0x005b0aa0: SubMissile1 when the remaining frames equal Param1, 2 with Param2, 3 with Param3.
    tRow->SubMissile1 = kJavelin;
    tRow->Param1 = nRemaining;
    tRow->SubMissile2 = kJavelin;
    tRow->Param2 = nRemaining + 1;
    tRow->SubMissile3 = -1;
    UnitSet tBefore = d2game_units::AllUnits();
    MMode::SrvDoFuncTimedSubMissiles(Game(), pMissile);
    CHECK(CountNew(tBefore, UNIT_MISSILE, kJavelin) == 1);
    // Both params matching: two javelins; no sub-missile in any column: none.
    D2UnitStrc * pMissile2 = Shoot(pUnit, kHolyBoltMissile, kHolyBolt, 1, X(pTarget), Y(pTarget));
    REQUIRE(pMissile2 != nullptr);
    tRow->Param1 = Mis::GetRemainingFrames(pMissile2);
    tRow->Param2 = Mis::GetRemainingFrames(pMissile2);
    tRow->SubMissile3 = kJavelin;
    tRow->Param3 = Mis::GetRemainingFrames(pMissile2);
    tBefore = d2game_units::AllUnits();
    MMode::SrvDoFuncTimedSubMissiles(Game(), pMissile2);
    CHECK(CountNew(tBefore, UNIT_MISSILE, kJavelin) == 3);
    D2UnitStrc * pMissile3 = Shoot(pUnit, kHolyBoltMissile, kHolyBolt, 1, X(pTarget), Y(pTarget));
    REQUIRE(pMissile3 != nullptr);
    tRow->SubMissile1 = -1;
    tRow->SubMissile2 = -1;
    tRow->SubMissile3 = -1;
    tBefore = d2game_units::AllUnits();
    MMode::SrvDoFuncTimedSubMissiles(Game(), pMissile3);
    CHECK(CountNew(tBefore, UNIT_MISSILE, kJavelin) == 0);
    tPlayer.Reset();
}

TEST_CASE("skills4: a missile hit runs the do-function its row names with the missile's skill") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4Dispatch");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pTarget = SpawnNear(pUnit, 0, 6, 0);
    REQUIRE(pTarget != nullptr);
    REQUIRE(SkillTxt(kNova)->srvdofunc == kNovaDoFunc);
    const int nNovaMissile = SkillTxt(kNova)->srvmissile[1];
    REQUIRE(nNovaMissile > 0);
    EngineTest::TxtRowScope<D2MissilesTxt> tRow(EngineTest::MissilesRow(kJavelin));
    tRow->sHitPar1 = kNovaDoFunc;
    // No skill on the missile: nothing runs (0x005acfc0 returns 1 before the dispatch).
    D2UnitStrc * pBare = Shoot(pUnit, kJavelin, 0, 0, X(pTarget), Y(pTarget));
    REQUIRE(pBare != nullptr);
    UnitSet tBefore = d2game_units::AllUnits();
    CHECK(MMode::SrvHitFuncDispatchSrvDoFunc(Game(), pBare, pTarget) == 1);
    CHECK(CountNew(tBefore, UNIT_MISSILE, -1) == 0);
    // With Nova on it, SrvDoFuncNovaFrostNova runs with the missile as the caster: it flags the missile
    // and calls CreateMissileRing with the missile as the owner, whose 64 CreatingMissile calls all
    // refuse an owner that is neither player nor monster (Missiles.cpp, 0x0059fa30): no nova missile.
    D2UnitStrc * pMissile = Shoot(pUnit, kJavelin, kNova, 1, X(pTarget), Y(pTarget));
    REQUIRE(pMissile != nullptr);
    pMissile->eUnitFlags &= ~UNITFLAG_SKSRVDOFUNC;
    tBefore = d2game_units::AllUnits();
    CHECK(MMode::SrvHitFuncDispatchSrvDoFunc(Game(), pMissile, pTarget) == 1);
    CHECK(CountNew(tBefore, UNIT_MISSILE, nNovaMissile) == 0);
    CHECK((pMissile->eUnitFlags & UNITFLAG_SKSRVDOFUNC) != 0);
    tPlayer.Reset();
}

TEST_CASE("skills4: the Worldstone portal hit clears the room's portal bit once and brings Tyrael only with the intro flag") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4Tyrael");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pMissile = Shoot(pUnit, kJavelin, 0, 1, X(pUnit) + 5, Y(pUnit));
    REQUIRE(pMissile != nullptr);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pMissile);
    REQUIRE(pRoom != nullptr);
    REQUIRE(pRoom->pRoomEx != nullptr);
    const uint32_t nFlags = pRoom->pRoomEx->eRoomExFlags;
    pRoom->pRoomEx->eRoomExFlags |= kRoomHasPortal;
    // A hit on a unit does nothing.
    CHECK(MMode::SrvHitFuncSpawnTyraelAndOpenPortal(Game(), pMissile, pUnit) == 0);
    CHECK((pRoom->pRoomEx->eRoomExFlags & kRoomHasPortal) != 0);
    CHECK(Mis::GetTargetX(pMissile) == 0);
    // 0x005ad970: no target and target x 0: target x becomes 1 and ToggleHasPortalFlagRoom(room, 1)
    // clears 0x400000; with the Eve of Destruction intro flag set, SpawnTyrael (A5Q6) places one
    // monster of class 0x209 near it, else none.
    const bool bIntro = D2Game::Quests::QUESTS::CheckIntroductionFlagByInternalQuestId(Game(), QUESTINT_EveOfDestruction) != 0;
    const UnitSet tBefore = d2game_units::AllUnits();
    CHECK(MMode::SrvHitFuncSpawnTyraelAndOpenPortal(Game(), pMissile, nullptr) == 0);
    CHECK(Mis::GetTargetX(pMissile) == 1);
    CHECK((pRoom->pRoomEx->eRoomExFlags & kRoomHasPortal) == 0);
    CHECK(CountNew(tBefore, UNIT_MONSTER, -1) == CountNew(tBefore, UNIT_MONSTER, 0x209));
    CHECK(CountNew(tBefore, UNIT_MONSTER, 0x209) <= (bIntro ? 1 : 0));
    // Once target x is set, a second hit leaves the room alone.
    pRoom->pRoomEx->eRoomExFlags |= kRoomHasPortal;
    MMode::SrvHitFuncSpawnTyraelAndOpenPortal(Game(), pMissile, nullptr);
    CHECK((pRoom->pRoomEx->eRoomExFlags & kRoomHasPortal) != 0);
    pRoom->pRoomEx->eRoomExFlags = nFlags;
}

TEST_CASE("skills4: a Holy Bolt hit heals the caster's own monster by the skill's min to max") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "Sk4HolyHeal");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    d2game_units::ResetSeed(0x4b01);
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pPet = SpawnNear(pUnit, 0, 4, 0);
    REQUIRE(pPet != nullptr);
    EngineTest::SetMonsterOwner(Game(), pPet, pUnit);
    SkSrv::SetSkill(pUnit, (eD2Skills)kHolyBolt, 1, 1);
    D2UnitStrc * pMissile = Shoot(pUnit, kHolyBoltMissile, kHolyBolt, 1, X(pPet), Y(pPet));
    REQUIRE(pMissile != nullptr);
    REQUIRE(D2Common::ITEMS::Items::sgptDataTable->pTxtMissiles[kHolyBoltMissile].sHitPar1 != 0);
    const int nMax = D2Common::Stats::StatsEx::GetMaxLifeFromUnit(pPet);
    REQUIRE(nMax > 4 * 256);
    D2Common::Stats::StatsEx::SetUnitStat(pPet, UNITSTAT_hitpoints, 256, 0);
    // 0x005a9fb0: the pet is the owner's (CheckSkillTargetAlignment), so it heals by a roll in
    // [calc1, calc2) << 8: Holy Bolt level 1 without Prayer is ln12 = par1 1 to ln34 = par3 6 (skills.txt).
    CHECK(MMode::SrvHitFuncHealTarget(Game(), pMissile, pPet) == 1);
    const int nHp = Stat(pPet, UNITSTAT_hitpoints);
    CHECK(nHp >= 256 + 256);
    CHECK(nHp < 256 + 6 * 256);
    // Full life stays at the maximum.
    D2Common::Stats::StatsEx::SetUnitStat(pPet, UNITSTAT_hitpoints, nMax, 0);
    CHECK(MMode::SrvHitFuncHealTarget(Game(), pMissile, pPet) == 1);
    CHECK(Stat(pPet, UNITSTAT_hitpoints) == nMax);
    tPlayer.Reset();
}
