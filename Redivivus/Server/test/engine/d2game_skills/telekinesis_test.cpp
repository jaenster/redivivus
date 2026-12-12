// Redivivus' own code, not recovered from any Blizzard binary.
//
// Telekinesis (skills.txt 43, srvdofunc 21: SrvDoFuncTelekenis) on each kind of target: it hurts a
// monster, pulls a potion, scroll or key into the caster's inventory and leaves other items lying.
// Blaze, whose fire trail is laid by the walk mode, sits here with it.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Game/Player/PlayerModes.h"

using namespace d2game_skills;

namespace {

constexpr int kTelekinesis = 43;
constexpr int kSkeleton = 0;

bool InInventory(D2UnitStrc * pUnit, D2UnitStrc * pItem) {
    for (D2UnitStrc * p = D2Common::INVENTORY::Inventory::GetFirstItem(pUnit->pInventory); p;
         p = D2Common::INVENTORY::Inventory::GetNextItem(p)) {
        if (p == pItem) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("skills: Telekinesis hurts a monster from afar") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "SkillTK");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    D2UnitStrc * pMonster = SpawnNear(pUnit, kSkeleton, 5, 0);
    REQUIRE(pMonster != nullptr);
    D2Common::Stats::StatsEx::SetUnitStat(pMonster, UNITSTAT_maxhp, 100000 << 8, 0);
    D2Common::Stats::StatsEx::SetUnitStat(pMonster, UNITSTAT_hitpoints, 100000 << 8, 0);
    D2Common::Stats::StatsEx::SetUnitStat(pMonster, UNITSTAT_hpregen, 0, 0);
    // skills.txt Telekinesis has a lightning damage range (EMin/EMax) and no to-hit roll: the damage
    // goes straight to DamageApplyDamageToUnit.
    Aim(pUnit, pMonster);
    const CastReport r = Cast(pUnit, kTelekinesis, 5);
    CHECK(r.bStarted);
    CHECK(Stat(pMonster, UNITSTAT_hitpoints) < (100000 << 8));
    Uncast(pUnit, aBefore);
    tPlayer.Reset();
}

TEST_CASE("skills: Telekinesis picks up potions, scrolls and gold but not a weapon") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "SkillTKItem");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    // The item types SrvDoFuncTelekenis takes: scroll, gold, missile potion, missile, potion, key.
    for (const char * szCode : {"hp1 ", "tsc ", "key "}) {
        CAPTURE(szCode);
        char szShort[4] = {szCode[0], szCode[1], szCode[2], 0};
        D2UnitStrc * pItem = DropNear(pUnit, szShort, 4, 0);
        REQUIRE(pItem != nullptr);
        Aim(pUnit, pItem);
        Cast(pUnit, kTelekinesis, 5);
        CHECK(InInventory(pUnit, pItem));
    }
    D2UnitStrc * pAxe = DropNear(pUnit, "hax", 4, 0);
    REQUIRE(pAxe != nullptr);
    Aim(pUnit, pAxe);
    Cast(pUnit, kTelekinesis, 5);
    CHECK_FALSE(InInventory(pUnit, pAxe));
    Uncast(pUnit, aBefore);
    tPlayer.Reset();
}

TEST_CASE("skills: Blaze leaves fire along the path the caster walks") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "SkillBlaze");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    constexpr int kBlaze = 46;
    Aim(pUnit, nullptr, X(pUnit), Y(pUnit));
    Cast(pUnit, kBlaze, 5);
    REQUIRE(HasState(pUnit, STATE_blaze));
    // PlrModesModeCallbackWalkRunBlock calls BlazePath each moving frame under STATE_blaze; BlazePath
    // drops skills.txt Blaze srvmissileb at the caster's feet.
    const int nFire = SkillTxt(kBlaze)->srvmissile[1];
    REQUIRE(nFire >= 0);
    std::set<std::pair<int, uint32_t>> tSeen = d2game_units::AllUnits();
    D2SkillStrc * pSkill = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)0);
    D2Game::PLAYER::PlayerModes::PlrModesMoveToLocation(Game(), pUnit, pSkill, eD2PlayerAnimMode_ns::Walk, X(pUnit) + 8, Y(pUnit), 0);
    int nFires = 0;
    for (int i = 0; i < 60 && UnitGetMode(pUnit) != eD2PlayerAnimMode_ns::Neutral; i++) {
        d2game_units::Tick(1);
        D2Game::PLAYER::PlayerModes::PlrModesProcessPlayerMode(Game(), pUnit, 0, 0);
        for (D2UnitStrc * p : d2game_units::UnitsOfType(UNIT_MISSILE)) {
            if (tSeen.insert(std::make_pair((int)UNIT_MISSILE, p->nUnitGUID)).second && (int)p->nClassId == nFire) {
                nFires++;
            }
        }
    }
    CHECK(nFires > 0);
    Uncast(pUnit, aBefore);
    D2Game::PLAYER::PlayerModes::PlrModesSetIdleMode(Game(), pUnit, eD2PlayerAnimMode_ns::Neutral, 0, 0);
    tPlayer.Reset();
}
