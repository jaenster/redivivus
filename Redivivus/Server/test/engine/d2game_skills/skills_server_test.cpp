// Redivivus' own code, not recovered from any Blizzard binary.
//
// The SkillsServer helpers under the skill handlers: target filtering (CheckTargetFlags), spending and
// refunding skill points, the mana deduction, the stun and the item drop, on units of the shared game.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/D2SkillArgStrc.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Game/Missiles/Missiles.h"

#include <stdlib.h>
#include <string.h>

using namespace d2game_skills;

namespace {

constexpr int kSkeleton = 0;   // monstats skeleton1: undead
constexpr int kQuillRat = 63;  // quillrat1: an animal
constexpr int kFireBolt = 36;
constexpr int kWarmth = 37;

void SetStat(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue) {
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, eStat, nValue, 0);
}

int BaseLevel(D2UnitStrc * pUnit, int nSkill) {
    D2SkillStrc * pSkill = D2Common::Skills::GetSkillByIdAndOwner(pUnit, (eD2Skills)nSkill, -1);
    return pSkill ? D2Common::Skills::GetSkillLevel(pUnit, pSkill, 0) : 0;
}

}  // namespace

TEST_CASE("skills: CheckTargetFlags filters by unit type, life, undead and town") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(0, "SkillFlags");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, kSkeleton, 3, 0);
    D2UnitStrc * pRat = SpawnNear(pUnit, kQuillRat, 0, 3);
    D2UnitStrc * pCorpse = SpawnCorpse(pUnit, pUnit, kQuillRat, -3, 0);
    D2UnitStrc * pItem = DropNear(pUnit, "hax", 0, -3);
    REQUIRE(pSkeleton != nullptr);
    REQUIRE(pRat != nullptr);
    REQUIRE(pCorpse != nullptr);
    REQUIRE(pItem != nullptr);
    D2GamePlayersTest::TestPlayer tTown(1, "SkillFlagsTown");
    REQUIRE(tTown.Ok());
    // CheckTargetFlags (SkillsServer): bit 1 players, 2 monsters, 0x20 items; 0x1000 asks for a corpse
    // (dead mode) and otherwise a dead or dying unit fails; 4 keeps the undead; 0x100 refuses a unit
    // standing in town.
    CHECK(SkSrv::CheckTargetFlags(pUnit, pSkeleton, 2) == 1);
    CHECK(SkSrv::CheckTargetFlags(pUnit, pSkeleton, 1) == 0);
    CHECK(SkSrv::CheckTargetFlags(pUnit, pSkeleton, 2 | 4) == 1);
    CHECK(SkSrv::CheckTargetFlags(pUnit, pRat, 2 | 4) == 0);
    CHECK(SkSrv::CheckTargetFlags(pUnit, pSkeleton, 2 | 0x1000) == 0);
    CHECK(SkSrv::CheckTargetFlags(pUnit, pCorpse, 2) == 0);
    CHECK(SkSrv::CheckTargetFlags(pUnit, pCorpse, 2 | 0x1000) == 1);
    CHECK(SkSrv::CheckTargetFlags(pUnit, pItem, 0x20) == 1);
    CHECK(SkSrv::CheckTargetFlags(pUnit, pItem, 2) == 0);
    CHECK(SkSrv::CheckTargetFlags(pSkeleton, pUnit, 1) == 1);
    CHECK(SkSrv::CheckTargetFlags(pSkeleton, pUnit, 1 | 0x100) == 1);
    CHECK(SkSrv::CheckTargetFlags(pSkeleton, tTown.pUnit, 1) == 1);
    CHECK(SkSrv::CheckTargetFlags(pSkeleton, tTown.pUnit, 1 | 0x100) == 0);
    // 0x8000: the caster must be able to attack it; a monster can attack the player.
    CHECK(SkSrv::CheckTargetFlags(pSkeleton, pUnit, 1 | 0x8000) == 1);
}

TEST_CASE("skills: CheckTargetFlags filters by reach, the hit state, allies and a missile's owner") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(0, "SkillFlags2");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pNear = SpawnNear(pUnit, kSkeleton, 1, 0);
    D2UnitStrc * pFar = SpawnNear(pUnit, kSkeleton, 12, 0);
    REQUIRE(pNear != nullptr);
    REQUIRE(pFar != nullptr);
    D2Game::UNIT::SUnit::RelocateUnit(Game(), pUnit, D2Common::Units::UnitGetRoom(pNear), X(pNear) - 1, Y(pNear), 1, 0);
    CAPTURE(D2Common::Collision::GetDistanceBetweenUnits(pUnit, pFar));
    CAPTURE(D2Common::Units::GetMeleeRange(pUnit));
    REQUIRE(abs(X(pFar) - X(pUnit)) + abs(Y(pFar) - Y(pUnit)) > 6);
    // 0x1000 asks for a corpse: a living player fails it.
    CHECK(SkSrv::CheckTargetFlags(pNear, pUnit, 1 | 0x1000) == 0);
    // 0x4000 leaves out bosses: a plain skeleton passes.
    CHECK(SkSrv::CheckTargetFlags(pUnit, pNear, 2 | 0x4000) == 1);
    // 0x20000: within melee reach (IsInMeleeRange).
    CHECK(SkSrv::CheckTargetFlags(pUnit, pNear, 2 | 0x20000) == 1);
    CHECK(SkSrv::CheckTargetFlags(pUnit, pFar, 2 | 0x20000) == 0);
    // 0x80000 refuses a unit under STATE_justhit.
    CHECK(SkSrv::CheckTargetFlags(pUnit, pNear, 2 | 0x80000) == 1);
    D2Common::DATATBLS::ItemStats::SetState(pNear, STATE_justhit, 1);
    CHECK(SkSrv::CheckTargetFlags(pUnit, pNear, 2 | 0x80000) == 0);
    D2Common::DATATBLS::ItemStats::SetState(pNear, STATE_justhit, 0);
    // 0x200: a clear line of sight to the skeleton beside the player.
    CHECK(SkSrv::CheckTargetFlags(pUnit, pNear, 2 | 0x200) == 1);
    // 0x10000: an ally. Monsters are allies of each other, not of the player; the player of itself.
    CHECK(SkSrv::CheckTargetFlags(pNear, pFar, 2 | 0x10000) == 1);
    CHECK(SkSrv::CheckTargetFlags(pUnit, pNear, 2 | 0x10000) == 0);
    CHECK(SkSrv::CheckTargetFlags(pUnit, pUnit, 1 | 0x10000) == 1);
    // A missile caster answers for its owner: the player's missile may hit the skeleton.
    D2SkillArgStrc tArg;
    memset(&tArg, 0, sizeof(tArg));
    tArg.pOwner = pUnit;
    tArg.pMissile = pUnit;
    tArg.nMissileTxtNo = (eMissilesId)SkillTxt(kFireBolt)->srvmissile[0];
    tArg.nUnitX = X(pFar);
    tArg.nUnitY = Y(pFar);
    tArg.eSkillNo = (eD2Skills)kFireBolt;
    tArg.nSkillLevel = 1;
    D2UnitStrc * pMissile = D2Game::MISSILES::Missiles::CreatingMissile(Game(), &tArg);
    REQUIRE(pMissile != nullptr);
    CHECK(SkSrv::CheckTargetFlags(pMissile, pNear, 2 | 0x8000) == 1);
    CHECK(SkSrv::CheckTargetFlags(pMissile, pUnit, 1 | 0x8000) == 0);
    CHECK(SkSrv::CheckTargetFlags(pMissile, pNear, 2 | 0x20000) == 1);
    CHECK(SkSrv::CheckTargetFlags(pMissile, pUnit, 1 | 0x10000) == 1);
    // A missile as the candidate needs bit 8.
    CHECK(SkSrv::CheckTargetFlags(pUnit, pMissile, 2) == 0);
}

TEST_CASE("skills: a skill point buys one skill level and a reset refunds every level") {
    SKILLS_TEST_REQUIRE_WORLD();
    D2GamePlayersTest::TestPlayer tPlayer(1, "SkillPoints");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    REQUIRE(BaseLevel(pUnit, kFireBolt) == 0);
    // A level costs one point (skills.txt skpoints is empty for every class skill: AllocSkillPoint's
    // default cost of 1).
    SetStat(pUnit, UNITSTAT_newskills, 3);
    CHECK(SkSrv::AllocSkillPoint(pUnit, (eD2Skills)kFireBolt));
    CHECK(BaseLevel(pUnit, kFireBolt) == 1);
    CHECK(Stat(pUnit, UNITSTAT_newskills) == 2);
    CHECK(SkSrv::AllocSkillPoint(pUnit, (eD2Skills)kFireBolt));
    CHECK(SkSrv::AllocSkillPoint(pUnit, (eD2Skills)kWarmth));
    CHECK(BaseLevel(pUnit, kFireBolt) == 2);
    CHECK(BaseLevel(pUnit, kWarmth) == 1);
    CHECK(Stat(pUnit, UNITSTAT_newskills) == 0);
    // No points left: refused, nothing changes.
    CHECK_FALSE(SkSrv::AllocSkillPoint(pUnit, (eD2Skills)kFireBolt));
    CHECK(BaseLevel(pUnit, kFireBolt) == 2);
    CHECK_FALSE(SkSrv::AllocSkillPoint(pUnit, (eD2Skills)-1));
    // Warmth is a passive: its passivestate goes on with the first point (AllocSkillPoint).
    if (SkillTxt(kWarmth)->passivestate > 0) {
        CHECK(HasState(pUnit, SkillTxt(kWarmth)->passivestate));
    }
    // ClearSkills refunds the three levels and zeroes both skills.
    SkSrv::ClearSkills(Game(), pUnit);
    CHECK(Stat(pUnit, UNITSTAT_newskills) == 3);
    CHECK(BaseLevel(pUnit, kFireBolt) == 0);
    CHECK(BaseLevel(pUnit, kWarmth) == 0);
    SetStat(pUnit, UNITSTAT_newskills, 0);
}

TEST_CASE("skills: DeductManaCost takes the cost from a player who has it and spares monsters") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "SkillMana");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    SetStat(pUnit, UNITSTAT_maxmana, 100 << 8);
    SetStat(pUnit, UNITSTAT_mana, 10 << 8);
    CHECK(SkSrv::DeductManaCost(pUnit, 4 << 8));
    CHECK(Stat(pUnit, UNITSTAT_mana) == 6 << 8);
    CHECK_FALSE(SkSrv::DeductManaCost(pUnit, 7 << 8));
    CHECK(Stat(pUnit, UNITSTAT_mana) == 6 << 8);
    CHECK(SkSrv::DeductManaCost(pUnit, 6 << 8));
    CHECK(Stat(pUnit, UNITSTAT_mana) == 0);
    // Anything but a player always pays.
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, kSkeleton, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    CHECK(SkSrv::DeductManaCost(pSkeleton, 1000 << 8));
    CHECK(SkSrv::DeductManaCost(nullptr, 1));
    tPlayer.Reset();
}

TEST_CASE("skills: ApplyStunState stuns a plain monster and leaves a player alone") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "SkillStun");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, kSkeleton, 2, 0);
    REQUIRE(pSkeleton != nullptr);
    // ApplyStunState: a monster that is no boss gets STATE_stunned for 100 frames and is put in
    // Neutral (mode 1).
    SkSrv::ApplyStunState(Game(), pUnit, pSkeleton, STATE_stunned);
    CHECK(HasState(pSkeleton, STATE_stunned));
    CHECK(pSkeleton->eAnimMode.eMonsterMode == eD2MonsterAnimMode_ns::Neutral);
    d2game_units::Tick(102);
    CHECK_FALSE(HasState(pSkeleton, STATE_stunned));
    SkSrv::ApplyStunState(Game(), pSkeleton, pUnit, STATE_stunned);
    CHECK_FALSE(HasState(pUnit, STATE_stunned));
}

TEST_CASE("skills: DropItemByCode drops an item of the code beside the unit") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "SkillDrop");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    // The code as the game packs it: four characters, little-endian ("hp1 ").
    const uint32_t nCode = (uint32_t)'h' | ((uint32_t)'p' << 8) | ((uint32_t)'1' << 16) | ((uint32_t)' ' << 24);
    int nClass = -1;
    REQUIRE(D2Common::DATATBLS::ItemTbls::ConvertItemCodeToClassIdAndGetItemsTxtLine(nCode, &nClass) != nullptr);
    D2UnitStrc * pItem = SkSrv::DropItemByCode(Game(), pUnit, nCode, QUALITY_NORMAL);
    REQUIRE(pItem != nullptr);
    CHECK(pItem->eUnitType == UNIT_ITEM);
    CHECK((int)pItem->nClassId == nClass);
    CHECK(abs(X(pItem) - X(pUnit)) <= 3);
    CHECK(abs(Y(pItem) - Y(pUnit)) <= 3);
}

TEST_CASE("skills: a skill cast from an item's charges spends one charge instead of mana") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "SkillCharges");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pWand = d2game_items::NewItem("wnd");
    REQUIRE(pWand != nullptr);
    // The charged-skill stat (204) sits on an item-mod list (flag 0x40, where FindChargedSkill looks),
    // layer level | skill << nChargedSkillLevelBits (6), value charges | max << 8: 3 of 5 at level 4.
    constexpr int kChargeLevel = 4;
    const uint16_t nLayer = (uint16_t)(kChargeLevel + (kFireBolt << 6));
    D2StatListExStrc * pMods = (D2StatListExStrc *)D2Common::Stats::StatsEx::AllocStatList(Game()->pMemoryPool, 0x40, 0, UNIT_ITEM, (int32_t)pWand->nUnitGUID);
    REQUIRE(pMods != nullptr);
    D2Common::Stats::StatsEx::SetStatValue(pMods, UNITSTAT_item_charged_skill, 3 | (5 << 8), nLayer);
    D2Common::Stats::StatsEx::AttachStatListToUnit(pWand, pMods, 1);
    D2Common::Skills::AddOrRemoveItemSkill(pUnit, (int32_t)pWand->nUnitGUID, (eD2Skills)kFireBolt, kChargeLevel, 3, 0);
    D2SkillStrc * pSkill = D2Common::Skills::GetSkillByIdAndOwner(pUnit, (eD2Skills)kFireBolt, (int32_t)pWand->nUnitGUID);
    REQUIRE(pSkill != nullptr);
    D2Common::Units::SetCurrentSkill(pUnit, pSkill);
    SetStat(pUnit, UNITSTAT_mana, 0);
    // CalcManaUse: the current skill has an owner item, so sUseChargedSkillCharge takes one charge
    // (max kept in the high byte) and no mana is needed.
    for (int nLeft : {2, 1, 0}) {
        CAPTURE(nLeft);
        CHECK(SkSrv::CalcManaUse(Game(), pUnit, (eD2Skills)kFireBolt, kChargeLevel));
        CHECK(D2Common::Stats::StatsEx::GetBaseStatValue(pMods, UNITSTAT_item_charged_skill, nLayer) == (nLeft | (5 << 8)));
    }
    // No charge left: refused.
    CHECK_FALSE(SkSrv::CalcManaUse(Game(), pUnit, (eD2Skills)kFireBolt, kChargeLevel));
    D2Common::Skills::AddOrRemoveItemSkill(pUnit, (int32_t)pWand->nUnitGUID, (eD2Skills)kFireBolt, kChargeLevel, 0, 1);
    D2Common::Units::SetCurrentSkill(pUnit, nullptr);
    d2game_items::FreeItem(pWand);
    tPlayer.Reset();
}

TEST_CASE("skills: under Blood Mana a player pays mana costs with life") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "SkillBloodMana");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    D2UnitStrc * pCaster = SpawnNear(pUnit, kSkeleton, 3, 0);
    REQUIRE(pCaster != nullptr);
    // skills.txt Blood Mana (310): a monster curse, auratargetstate blood_mana, Param5 = 40 (the
    // life under which the curse lifts).
    constexpr int kBloodMana = 310;
    SetStat(pUnit, UNITSTAT_maxhp, 1000 << 8);
    SetStat(pUnit, UNITSTAT_hitpoints, 100 << 8);
    SetStat(pUnit, UNITSTAT_mana, 50 << 8);
    Aim(pCaster, pUnit);
    Cast(pCaster, kBloodMana, 5);
    REQUIRE(HasState(pUnit, STATE_blood_mana));
    // ProcessBloodMana: the cost comes off life, mana stays.
    CHECK(SkSrv::DeductManaCost(pUnit, 30 << 8));
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == 70 << 8);
    CHECK(Stat(pUnit, UNITSTAT_mana) == 50 << 8);
    CHECK(HasState(pUnit, STATE_blood_mana));
    // Below Param5's 40 life the curse lifts.
    CHECK(SkSrv::DeductManaCost(pUnit, 35 << 8));
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == 35 << 8);
    CHECK_FALSE(HasState(pUnit, STATE_blood_mana));
    // Again under the curse, a cost above the life left leaves one point of life and is refused.
    Aim(pCaster, pUnit);
    Cast(pCaster, kBloodMana, 5);
    REQUIRE(HasState(pUnit, STATE_blood_mana));
    CHECK_FALSE(SkSrv::DeductManaCost(pUnit, 100 << 8));
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == 0x100);
    CHECK_FALSE(HasState(pUnit, STATE_blood_mana));
    Uncast(pUnit, aBefore);
    SetStat(pUnit, UNITSTAT_maxhp, 50000 << 8);
    tPlayer.Reset();
}
