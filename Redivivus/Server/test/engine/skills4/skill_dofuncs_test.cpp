// Redivivus' own code, not recovered from any Blizzard binary.
//
// Skill do- and start-functions no skills.txt row of a spawning caster reaches: the perpendicular
// missile line (SkillEMonst), the venom area pulse (SkillAss), Jump's charge-leap states
// (SkillMonst), Unsummon on an owned pet, the curse and stun expiry callbacks and SkillNec's
// Unknown1 lookup. Expected values come from the decompiled branches (addresses on each case),
// skills.txt and missiles.txt.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/Units/Missile.h"
#include "Source/D2Game/Player/PlayerPets.h"
#include "Source/D2Game/Skills/SkillAss.h"
#include "Source/D2Game/Skills/SkillEMonst.h"
#include "Source/D2Game/Skills/SkillMonst.h"
#include "Source/D2Game/Skills/SkillNec.h"

using namespace d2game_skills;

namespace skills4_dofunc {

namespace StatsEx = D2Common::Stats::StatsEx;
namespace Pets = D2Game::PLAYER::PlayerPets;
namespace Sk = D2Common::Skills;

// skills.txt 1.14d: 206 Mosquito (calc1 4, calc2 7), 165 Jump (srvdofunc 89), 3 Unsummon,
// 102 Holy Fire (aurarangecalc, fire damage), 66 Amplify Damage; missiles.txt 1 javelin;
// monstats 78 sandleaper1 (BaseId 0x4e).
constexpr int kMosquito = 206;
constexpr int kJump = 165;
constexpr int kUnsummon = 3;
constexpr int kHolyFire = 102;
constexpr int kJavelin = 1;
constexpr int kSandLeaper = 78;

std::vector<D2UnitStrc *> NewMissiles(const UnitSet & tBefore, int nClass) {
    std::vector<D2UnitStrc *> a;
    for (const auto & k : d2game_units::AllUnits()) {
        if (tBefore.count(k) || k.first != UNIT_MISSILE) {
            continue;
        }
        D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(Game(), UNIT_MISSILE, k.second);
        if (p && (int)p->nClassId == nClass) {
            a.push_back(p);
        }
    }
    return a;
}

// A stat list carrying eState attached to pUnit, as SetStateWithExpiryTime leaves one.
D2StatListExStrc * AddStateList(D2UnitStrc * pUnit, eD2States eState) {
    D2StatListExStrc * p = (D2StatListExStrc *)StatsEx::AllocStatList(Game()->pMemoryPool, 2, 0, UnitGetType(pUnit), (int32_t)pUnit->nUnitGUID);
    if (!p) {
        return nullptr;
    }
    StatsEx::SetState(p, eState);
    StatsEx::AttachStatListToUnit(pUnit, p, 1);
    D2Common::DATATBLS::ItemStats::SetState(pUnit, eState, 1);
    return p;
}

D2SkillStrc * GiveCurrent(D2UnitStrc * pUnit, int nSkill) {
    SkSrv::SetSkill(pUnit, (eD2Skills)nSkill, 1, 1);
    D2SkillStrc * pSkill = Sk::GetSkillByEnum(pUnit, (eD2Skills)nSkill);
    if (pSkill) {
        D2Common::Units::SetCurrentSkill(pUnit, pSkill);
    }
    return pSkill;
}

}  // namespace skills4_dofunc

using namespace skills4_dofunc;

TEST_CASE("skills4: SkillNec Unknown1 maps 0x17, 0x1b and 0x38 and nothing else") {
    // 0x005c33d0: a three-way switch.
    namespace Nec = D2Game::SKILLS::SkillNec;
    CHECK(Nec::Unknown1(0x17) == 10);
    CHECK(Nec::Unknown1(0x1b) == 0xc);
    CHECK(Nec::Unknown1(0x38) == 0xb);
    CHECK(Nec::Unknown1(0) == 0);
    CHECK(Nec::Unknown1(0x18) == 0);
    CHECK(Nec::Unknown1(-1) == 0);
}

TEST_CASE("skills4: the perpendicular missile line fires calc1 missiles across the aim for calc2 frames") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4Perp");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    EngineTest::TxtRowScope<D2SkillsTxt> tRow(EngineTest::SkillsRow(kMosquito));
    REQUIRE(tRow.Ok());
    namespace EMon = D2Game::SKILLS::SkillEMonst;
    // No srvmissilea: 0x005d27b0 returns 0 before aiming.
    tRow->srvmissile[1] = -1;
    CHECK(EMon::SrvDoFuncFirePerpendicularMissileLine(Game(), pUnit, (eD2Skills)kMosquito, 1) == 0);
    tRow->srvmissile[1] = kJavelin;
    SkSrv::SetSkill(pUnit, (eD2Skills)kMosquito, 1, 1);
    const int nX = X(pUnit);
    const int nY = Y(pUnit);
    Aim(pUnit, nullptr, nX + 6, nY);
    // Aimed east (6, 0): NormalizeDirectionMin keeps it, NormalizeDirectionPerp halves to (0, -1).
    // calc1 = 4 missiles from (x+6, y+2) stepping (0, -1). calc2 (7) goes into nTotalFrames, but
    // CreatingMissile only takes it with flag 0x8000 and the line passes 0x20 (0x0059fa30): each
    // javelin flies its own missiles.txt Range + level * LevRange.
    UnitSet tBefore = d2game_units::AllUnits();
    CHECK(EMon::SrvDoFuncFirePerpendicularMissileLine(Game(), pUnit, (eD2Skills)kMosquito, 1) == 1);
    std::vector<D2UnitStrc *> aLine = NewMissiles(tBefore, kJavelin);
    CHECK(aLine.size() == 4);
    for (D2UnitStrc * p : aLine) {
        CHECK(p->nOwnerGUID == pUnit->nUnitGUID);
        CHECK(D2Common::Units::Missile::GetTotalFrames(p) == EngineTest::MissilesRow(kJavelin)->Range + EngineTest::MissilesRow(kJavelin)->LevRange);
        CHECK(D2Common::Units::Missile::GetLevel(p) == 1);
    }
    // With STATE_inferno on the caster the frame is set to 8 and the frame count to 0x600.
    D2Common::DATATBLS::ItemStats::SetState(pUnit, STATE_inferno, 1);
    tBefore = d2game_units::AllUnits();
    CHECK(EMon::SrvDoFuncFirePerpendicularMissileLine(Game(), pUnit, (eD2Skills)kMosquito, 1) == 1);
    CHECK(NewMissiles(tBefore, kJavelin).size() == 4);
    CHECK(pUnit->nFrameCount == 0x600);
    D2Common::DATATBLS::ItemStats::SetState(pUnit, STATE_inferno, 0);
    Uncast(pUnit, aBefore);
    tPlayer.Reset();
}

TEST_CASE("skills4: the venom area pulse hands an unflagged damage to the area and hurts nobody") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "Sk4Pulse");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    d2game_units::ResetSeed(0x4c01);
    D2UnitStrc * pUnit = tPlayer.Unit();
    SkSrv::SetSkill(pUnit, (eD2Skills)kHolyFire, 20, 1);
    D2UnitStrc * pTarget = SpawnNear(pUnit, 0, 2, 0);
    REQUIRE(pTarget != nullptr);
    const int nHp = Stat(pTarget, UNITSTAT_hitpoints);
    // 0x005d7b60: the skill's damage (AddRandomSkillDamage, SetDamageOnEvent) with hit flags 2 and
    // result flags 0 goes to every unit within aurarangecalc through AreaCallbackApplyCopiedDamage,
    // and ApplyDamageToTarget (0x0056b9c0) returns at once on result flags 0: no hit lands.
    namespace Ass = D2Game::SKILLS::SkillAss;
    CHECK(Ass::SrvDoFuncVenomBladeShieldAreaPulse(Game(), pUnit, (eD2Skills)kHolyFire, 20) == 1);
    CHECK(Stat(pTarget, UNITSTAT_hitpoints) == nHp);
    CHECK_FALSE(UnitIsDead(pTarget));
    // An out-of-range skill id returns 0.
    CHECK(Ass::SrvDoFuncVenomBladeShieldAreaPulse(Game(), pUnit, (eD2Skills)SkillCount(), 1) == 0);
    tPlayer.Reset();
}

TEST_CASE("skills4: Jump's charge leap waits for the landing, then clears its flags") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "Sk4Leap");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    namespace Mon = D2Game::SKILLS::SkillMonst;
    D2UnitStrc * pMonster = SpawnNear(pUnit, 0, 5, 0);
    REQUIRE(pMonster != nullptr);
    D2SkillStrc * pSkill = GiveCurrent(pMonster, kJump);
    REQUIRE(pSkill != nullptr);
    // 0x005cb940, flag 0x100 and away from the leap point (param1, param2): back to frame 0 and one
    // frame on; the flags stay.
    Sk::SetFlags(pSkill, 0x100);
    Sk::SetParam1(pSkill, X(pMonster) + 3);
    Sk::SetParam2(pSkill, Y(pMonster) + 3);
    CHECK(Mon::SrvDoFuncChargeLeapAttack(Game(), pMonster, (eD2Skills)kJump, 1) == 1);
    CHECK(Sk::GetFlags(pSkill) == 0x100);
    CHECK((pMonster->nFrameCount & 0xff) == 0);
    // At the leap point the flags clear; a skeleton is no sand leaper, so nothing more.
    Sk::SetParam1(pSkill, X(pMonster));
    Sk::SetParam2(pSkill, Y(pMonster));
    CHECK(Mon::SrvDoFuncChargeLeapAttack(Game(), pMonster, (eD2Skills)kJump, 1) == 1);
    CHECK(Sk::GetFlags(pSkill) == 0);
    // Neither 0x100 nor 0x80: the flags are set to 0.
    Sk::SetFlags(pSkill, 0x4);
    CHECK(Mon::SrvDoFuncChargeLeapAttack(Game(), pMonster, (eD2Skills)kJump, 1) == 1);
    CHECK(Sk::GetFlags(pSkill) == 0);
    // Action frame 2: the frame resets to 0 and the target named by param3/param4 is hit through the
    // combat queue (DamageProcessCombatQueueEntry); a missing target falls through to return 1.
    pMonster->nActionFrame = 2;
    Sk::SetParam3(pSkill, UNIT_PLAYER);
    Sk::SetParam4(pSkill, (int32_t)pUnit->nUnitGUID);
    CHECK(Mon::SrvDoFuncChargeLeapAttack(Game(), pMonster, (eD2Skills)kJump, 1) == 1);
    CHECK(pMonster->nActionFrame == 0);
    pMonster->nActionFrame = 2;
    Sk::SetParam4(pSkill, -1);
    CHECK(Mon::SrvDoFuncChargeLeapAttack(Game(), pMonster, (eD2Skills)kJump, 1) == 1);
    CHECK(pMonster->nActionFrame == 0);
    tPlayer.Reset();
}

TEST_CASE("skills4: a sand leaper landing on its leap point turns toward its target with flag 1") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "Sk4Leaper");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    namespace Mon = D2Game::SKILLS::SkillMonst;
    REQUIRE(d2game_units::MonStats(kSandLeaper)->BaseId == 0x4e);
    D2UnitStrc * pLeaper = SpawnNear(pUnit, kSandLeaper, 5, 0);
    REQUIRE(pLeaper != nullptr);
    D2SkillStrc * pSkill = GiveCurrent(pLeaper, kJump);
    REQUIRE(pSkill != nullptr);
    // Away from the point a sand leaper goes to frame 8 instead of 0.
    Sk::SetFlags(pSkill, 0x100);
    Sk::SetParam1(pSkill, X(pLeaper) + 2);
    Sk::SetParam2(pSkill, Y(pLeaper));
    CHECK(Mon::SrvDoFuncChargeLeapAttack(Game(), pLeaper, (eD2Skills)kJump, 1) == 1);
    CHECK(Sk::GetFlags(pSkill) == 0x100);
    // On the point without a target: flags 0, return 1.
    Sk::SetParam1(pSkill, X(pLeaper));
    Sk::SetParam2(pSkill, Y(pLeaper));
    Sk::SetParam3(pSkill, UNIT_PLAYER);
    Sk::SetParam4(pSkill, -1);
    CHECK(Mon::SrvDoFuncChargeLeapAttack(Game(), pLeaper, (eD2Skills)kJump, 1) == 1);
    CHECK(Sk::GetFlags(pSkill) == 0);
    // With the player as target: flags 1 and a new path leg (frame 0xc).
    Sk::SetFlags(pSkill, 0x100);
    Sk::SetParam1(pSkill, X(pLeaper));
    Sk::SetParam2(pSkill, Y(pLeaper));
    Sk::SetParam4(pSkill, (int32_t)pUnit->nUnitGUID);
    CHECK(Mon::SrvDoFuncChargeLeapAttack(Game(), pLeaper, (eD2Skills)kJump, 1) == 1);
    CHECK(Sk::GetFlags(pSkill) == 1);
    tPlayer.Reset();
}

TEST_CASE("skills4: Unsummon picks an owned pet whose pet type allows it") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(2, "Sk4Unsum");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    if (!D2Common::Units::GetPlayerData(pUnit)->pPets) {
        Pets::AllocPets(pGame, pUnit);
    }
    // PetType.txt rows with and without the unsummon bit (flag byte 0, bit 3).
    int nYes = -1;
    int nNo = -1;
    for (int n = 1; n < D2Common::ITEMS::Items::sgptDataTable->nTxtPetTypeSize; n++) {
        D2PetTypeTxt * p = Pets::GetPetTypeTxtById(n);
        if (!p || n == 7) {
            continue;
        }
        if ((p->aFlagBytes[0] & 8) && nYes < 0) {
            nYes = n;
        } else if (!(p->aFlagBytes[0] & 8) && nNo < 0) {
            nNo = n;
        }
    }
    REQUIRE(nYes > 0);
    REQUIRE(nNo > 0);
    D2UnitStrc * pPet = SpawnNear(pUnit, 0, 3, 0);
    D2UnitStrc * pOther = SpawnNear(pUnit, 0, -3, 0);
    REQUIRE(pPet != nullptr);
    REQUIRE(pOther != nullptr);
    // The skill first: SetSkill recalculates the pet caps, which would trim pets registered before it.
    D2SkillStrc * pSkill = GiveCurrent(pUnit, kUnsummon);
    REQUIRE(pSkill != nullptr);
    EngineTest::SetMonsterOwner(pGame, pPet, pUnit);
    EngineTest::SetMonsterOwner(pGame, pOther, pUnit);
    Pets::SkillResummonPet(pGame, pUnit, pPet, nYes, 4);
    Pets::SkillResummonPet(pGame, pUnit, pOther, nNo, 4);
    REQUIRE(Pets::GetOwnersPetType(pUnit, (int32_t)pPet->nUnitGUID) == nYes);
    Sk::SetParam1(pSkill, 0);
    // 0x0056cba0: the aimed monster is the caster's pet of an unsummonable type: param1 = its GUID.
    Aim(pUnit, pPet);
    CHECK(SkSrv::SrvStFuncUnsummon(pGame, pUnit, (eD2Skills)kUnsummon, 1) == 1);
    CHECK(Sk::GetParam1(pSkill) == (int32_t)pPet->nUnitGUID);
    // A pet type without the bit: 0, param1 untouched.
    Sk::SetParam1(pSkill, 0);
    Aim(pUnit, pOther);
    CHECK(SkSrv::SrvStFuncUnsummon(pGame, pUnit, (eD2Skills)kUnsummon, 1) == 0);
    CHECK(Sk::GetParam1(pSkill) == 0);
    // A player target or no target: 0.
    Aim(pUnit, nullptr, X(pUnit) + 2, Y(pUnit));
    CHECK(SkSrv::SrvStFuncUnsummon(pGame, pUnit, (eD2Skills)kUnsummon, 1) == 0);
    Pets::RemovePetByGuidAndNotify(pGame, pUnit, pPet->nUnitGUID, 0);
    Pets::RemovePetByGuidAndNotify(pGame, pUnit, pOther->nUnitGUID, 0);
    D2Common::Units::SetCurrentSkill(pUnit, nullptr);
    tPlayer.Reset();
}

TEST_CASE("skills4: the curse and stun expiry callbacks take the state off unless uninterruptable") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(2, "Sk4Expire");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pMonster = SpawnNear(pUnit, 0, 4, 0);
    REQUIRE(pMonster != nullptr);
    // OnCurseExpire (0x005c3370): the curse's events go, the monster's AI is re-picked and
    // DefaultExpireFunc clears the state.
    D2StatListExStrc * pCurse = AddStateList(pMonster, STATE_terror);
    REQUIRE(pCurse != nullptr);
    REQUIRE(HasState(pMonster, STATE_terror));
    D2Game::SKILLS::SkillNec::OnCurseExpire(pMonster, STATE_terror, pCurse);
    CHECK_FALSE(HasState(pMonster, STATE_terror));
    CHECK_FALSE(UnitIsDead(pMonster));
    // On a player only the state goes.
    D2StatListExStrc * pPlayerCurse = AddStateList(pUnit, STATE_terror);
    REQUIRE(pPlayerCurse != nullptr);
    D2Game::SKILLS::SkillNec::OnCurseExpire(pUnit, STATE_terror, pPlayerCurse);
    CHECK_FALSE(HasState(pUnit, STATE_terror));
    // StunExpireAndRestoreAi (0x00570530): an uninterruptable unit keeps the stun.
    D2StatListExStrc * pStun = AddStateList(pMonster, STATE_stunned);
    REQUIRE(pStun != nullptr);
    D2Common::DATATBLS::ItemStats::SetState(pMonster, STATE_uninterruptable, 1);
    SkSrv::StunExpireAndRestoreAi(pMonster, STATE_stunned, pStun);
    CHECK(HasState(pMonster, STATE_stunned));
    D2Common::DATATBLS::ItemStats::SetState(pMonster, STATE_uninterruptable, 0);
    SkSrv::StunExpireAndRestoreAi(pMonster, STATE_stunned, pStun);
    CHECK_FALSE(HasState(pMonster, STATE_stunned));
    tPlayer.Reset();
}
