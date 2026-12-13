// Redivivus' own code, not recovered from any Blizzard binary.
//
// SkillItem's item spells and aura bookkeeping called the way the item and timer tables call them:
// the stat elixir (pspell 8), the cube opener (pspell 7), the fireball and exploding potion spells,
// a skill cast from a scroll or tome in the inventory, and the periodic aura tick and its removal.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/ITEMS/Items.h"
#include "Source/D2Game/Skills/SkillItem.h"

using namespace d2game_skills;

namespace classsk4 {

namespace SkItem = D2Game::SKILLS::SkillItem;

constexpr int kMight = 98;
constexpr int kFireBall = 47;
constexpr int kTownPortal = 220;  // skills.txt: the scroll and tome skill of books.txt tbk/tsc

std::vector<std::pair<int, uint32_t>> NewOfType(const UnitSet & tBefore, int eType) {
    std::vector<std::pair<int, uint32_t>> a;
    for (const auto & k : d2game_units::AllUnits()) {
        if (k.first != eType || tBefore.count(k)) {
            continue;
        }
        D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(Game(), (eD2UnitType)eType, k.second);
        if (p) {
            a.push_back(std::make_pair((int)p->nClassId, k.second));
        }
    }
    return a;
}

}  // namespace classsk4

using namespace classsk4;

TEST_CASE("classsk4: the stat elixir spell adds the item's value to the stat its file index names") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "Sk4Elixir");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pItem = d2game_items::NewItem("hp1");
    REQUIRE(pItem != nullptr);
    // PSpell08AddItemValueToStat (mac 0025c1c4): the file index is an itemstatcost row; the item's
    // UNITSTAT_value is added to it on the user (AddUnitStat) and the spell is TRUE.
    const int32_t nVit = Stat(pUnit, UNITSTAT_vitality);
    D2Common::ITEMS::Items::SetItemDataFileIndex(pItem, UNITSTAT_vitality);
    D2Common::Stats::StatsEx::SetUnitStat(pItem, UNITSTAT_value, 7, 0);
    CHECK(SkItem::PSpell08AddItemValueToStat(Game(), pUnit, pItem, nullptr, 0, 0, 0));
    CHECK(Stat(pUnit, UNITSTAT_vitality) == nVit + 7);
    // A value of 0 adds nothing and is FALSE.
    D2Common::Stats::StatsEx::SetUnitStat(pItem, UNITSTAT_value, 0, 0);
    CHECK_FALSE(SkItem::PSpell08AddItemValueToStat(Game(), pUnit, pItem, nullptr, 0, 0, 0));
    CHECK(Stat(pUnit, UNITSTAT_vitality) == nVit + 7);
    // A file index past itemstatcost.txt is refused before the value is read.
    D2Common::ITEMS::Items::SetItemDataFileIndex(pItem, 0xffff);
    D2Common::Stats::StatsEx::SetUnitStat(pItem, UNITSTAT_value, 7, 0);
    CHECK_FALSE(SkItem::PSpell08AddItemValueToStat(Game(), pUnit, pItem, nullptr, 0, 0, 0));
    CHECK(Stat(pUnit, UNITSTAT_vitality) == nVit + 7);
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_vitality, nVit, 0);
    d2game_items::FreeItem(pItem);
}

TEST_CASE("classsk4: the cube spell points the player's interaction at the item and opens the cube") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(0, "Sk4Cube");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pItem = d2game_items::NewItem("box");
    REQUIRE(pItem != nullptr);
    tPlayer.tPlayer.Drain();
    // PSpell07OpenCube (mac 0025c0c7): a player not trading gets SetInteractInfo(UNIT_ITEM, the
    // item's GUID) and the trade action 0x15 (0x77 0x15); the spell returns 0 either way.
    CHECK_FALSE(SkItem::PSpell07OpenCube(Game(), pUnit, pItem, nullptr, 0, 0, 0));
    const std::vector<uint8_t> aStream = tPlayer.tPlayer.Drain();
    const std::vector<uint8_t> aTrade = D2GamePlayersTest::FindFramedPacket(aStream, 0x77, 2);
    REQUIRE(aTrade.size() == 2);
    CHECK(aTrade[1] == 0x15);
    // A monster is no player: nothing happens.
    d2game_units::UnitScope tScope;
    D2UnitStrc * pMonster = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pMonster != nullptr);
    CHECK_FALSE(SkItem::PSpell07OpenCube(Game(), pMonster, pItem, nullptr, 0, 0, 0));
    CHECK(D2GamePlayersTest::FindFramedPacket(tPlayer.tPlayer.Drain(), 0x77, 2).empty());
    D2Game::UNIT::SUnit::ClearInteractInfo(pUnit);
    d2game_items::FreeItem(pItem);
}

TEST_CASE("classsk4: the fireball item spell casts Fire Ball at the target or the aimed point") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4Fireball");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    d2game_units::UnitScope tScope;
    D2UnitStrc * pItem = d2game_items::NewItem("hp1");
    REQUIRE(pItem != nullptr);
    const int nMissile = SkillTxt(kFireBall)->srvmissile[0];
    REQUIRE(nMissile >= 0);
    // ItemCastFireballOnTarget (mac 0025c4db): no item, no items.txt row: FALSE.
    CHECK_FALSE(SkItem::ItemCastFireballOnTarget(Game(), pUnit, nullptr, nullptr, 0, 0, 0));
    CHECK_FALSE(SkItem::CastExplosivePotionSkill(Game(), pUnit, nullptr, nullptr, 0, 0, 0));
    // With a target unit: SkillCastOnTargetUnit(SKILL_FireBall, level 1) spawns its srvmissile.
    D2UnitStrc * pTarget = SpawnNear(pUnit, 0, 5, 0);
    REQUIRE(pTarget != nullptr);
    Aim(pUnit, pTarget);
    UnitSet tBefore = d2game_units::AllUnits();
    CHECK(SkItem::ItemCastFireballOnTarget(Game(), pUnit, pItem, nullptr, 0, 0, 0));
    CHECK(CountClass(NewOfType(tBefore, UNIT_MISSILE), nMissile) == 1);
    // Without one: CastItemEffectSkill at the path's point.
    Aim(pUnit, nullptr, X(pUnit) + 5, Y(pUnit) + 2);
    tBefore = d2game_units::AllUnits();
    CHECK(SkItem::ItemCastFireballOnTarget(Game(), pUnit, pItem, nullptr, 0, 0, 0));
    CHECK(CountClass(NewOfType(tBefore, UNIT_MISSILE), nMissile) == 1);
    // The exploding potion casts the same Fire Ball at the coordinates it is handed.
    tBefore = d2game_units::AllUnits();
    CHECK(SkItem::CastExplosivePotionSkill(Game(), pUnit, pItem, nullptr, X(pUnit) - 4, Y(pUnit) + 1, 0));
    CHECK(CountClass(NewOfType(tBefore, UNIT_MISSILE), nMissile) == 1);
    d2game_items::FreeItem(pItem);
    tScope.FreeAdded();
    tPlayer.Reset();
}

TEST_CASE("classsk4: a skill cast from the inventory uses the tome or scroll whose books.txt row names it") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(2, "Sk4Tome");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    d2game_units::UnitScope tScope;
    // Without a matching book or scroll in the inventory: 0.
    UnitSet tBefore = d2game_units::AllUnits();
    CHECK_FALSE(SkItem::SrvDoFuncUseScrollOrBook(Game(), pUnit, (eD2Skills)kFireBall, 1));
    // A tome of town portal (books.txt tbk: bookskill 220) in the grid: SrvDoFuncUseScrollOrBook
    // (mac 00258d5a) finds it by its spell and uses it where it lies (grid 2: UseItemAtCoords),
    // which opens a portal pair out in the field (TownPortalScrollSpell spawns object 0x3b twice).
    D2UnitStrc * pTome = d2game_items::GiveItem(pUnit, "tbk", 0, 0, true);
    REQUIRE(pTome != nullptr);
    D2Common::Stats::StatsEx::SetUnitStat(pTome, UNITSTAT_quantity, 5, 0);
    tBefore = d2game_units::AllUnits();
    CHECK(SkItem::SrvDoFuncUseScrollOrBook(Game(), pUnit, (eD2Skills)kTownPortal, 1));
    CHECK(CountClass(NewOfType(tBefore, UNIT_OBJECT), 0x3b) == 2);
    D2Game::PLAYER::Player::DestroyPortalPair(Game(), pUnit);
    // An empty tome is passed over: nothing else carries the spell, so 0.
    D2Common::Stats::StatsEx::SetUnitStat(pTome, UNITSTAT_quantity, 0, 0);
    CHECK_FALSE(SkItem::SrvDoFuncUseScrollOrBook(Game(), pUnit, (eD2Skills)kTownPortal, 1));
    tPlayer.Reset();
}

TEST_CASE("classsk4: an aura's periodic tick re-arms it and DeactivateAura takes its state off") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "Sk4AuraTick");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    const int nState = SkillTxt(kMight)->aurastate;
    REQUIRE(nState > 0);
    Aim(pUnit, nullptr, X(pUnit), Y(pUnit));
    Cast(pUnit, kMight, 5);
    d2game_units::Tick(60);
    REQUIRE(HasState(pUnit, nState));
    // DeactivateAura (mac 002590be): only for an aura row (flag bit 5); it clears the aurastate and
    // frees its stat list. A row without the aura flag (Attack) leaves the state alone.
    SkItem::DeactivateAura(Game(), pUnit, D2Common::Units::GetGUID(pUnit), SKILL_Attack);
    CHECK(HasState(pUnit, nState));
    SkItem::DeactivateAura(Game(), nullptr, 0, (eD2Skills)kMight);
    CHECK(HasState(pUnit, nState));
    SkItem::DeactivateAura(Game(), pUnit, D2Common::Units::GetGUID(pUnit), (eD2Skills)kMight);
    CHECK_FALSE(HasState(pUnit, nState));
    CHECK(D2Common::Stats::StatsEx::GetStatsByState(pUnit, (eD2States)nState) == nullptr);
    Uncast(pUnit, aBefore);
    // ProcessPeriodicAuraTick (mac 00258f7e), which the item stat callback runs for an item aura
    // (UNITSTAT_item_aura): an aura row re-arms the periodic-stats timer (9) at the row's perdelay
    // (CalcPerDelayInterval, a frame ahead of now); a non-aura row or no unit arms nothing.
    const uint32_t nGuid = D2Common::Units::GetGUID(pUnit);
    D2Game::GAME::Event::RemoveUnitTimersByType(Game(), pUnit, UNITEVENTCALLBACK_PERIODICSTATS, nGuid);
    SkItem::ProcessPeriodicAuraTick(Game(), pUnit, nGuid, SKILL_Attack, 1);
    SkItem::ProcessPeriodicAuraTick(Game(), nullptr, nGuid, (eD2Skills)kMight, 1);
    CHECK(D2Game::GAME::Event::GetTimerFrame(Game(), pUnit, UNITEVENTCALLBACK_PERIODICSTATS) == 0);
    SkItem::ProcessPeriodicAuraTick(Game(), pUnit, nGuid, (eD2Skills)kMight, 5);
    CHECK(D2Game::GAME::Event::GetTimerFrame(Game(), pUnit, UNITEVENTCALLBACK_PERIODICSTATS) > Game()->dwGameFrame);
    // DeactivateAura drops that timer again.
    SkItem::DeactivateAura(Game(), pUnit, nGuid, (eD2Skills)kMight);
    CHECK(D2Game::GAME::Event::GetTimerFrame(Game(), pUnit, UNITEVENTCALLBACK_PERIODICSTATS) == 0);
    Uncast(pUnit, aBefore);
    tPlayer.Reset();
}
