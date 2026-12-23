// Redivivus' own code, not recovered from any Blizzard binary.
//
// The item spells of D2Game SkillItem: potions, scrolls and the town portal, used through
// DispatchItemSpell as the use-item handlers call it, by a player in the Blood Moor, each checked
// against its misc.txt row (pSpell, state, len, stat1/calc1, stat2/calc2) and the spell's asm.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/D2StatListExStrc.h"
#include "Source/D2Game/Skills/SkillItem.h"

using namespace d2game_skills;
namespace SkItem = D2Game::SKILLS::SkillItem;

namespace {

void SetStat(UNIT * pUnit, eD2UnitStat eStat, int32_t nValue) {
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, eStat, nValue, 0);
}

// A potion or scroll of szCode, used by the player on itself.
BOOL Use(UNIT * pUnit, const char * szCode, UNIT * pTarget = nullptr) {
    UNIT * pItem = d2game_items::NewItem(szCode);
    REQUIRE(pItem != nullptr);
    const BOOL bResult = SkItem::DispatchItemSpell(Game(), pUnit, pItem, pTarget ? pTarget : pItem, 0, 0);
    d2game_items::FreeItem(pItem);
    return bResult;
}

using UnitKey = std::pair<int, uint32_t>;

int32_t StateStat(UNIT * pUnit, eD2States eState, eD2UnitStat eStat) {
    D2StatListExStrc * pList = D2Common::Stats::StatsEx::GetStatsByState(pUnit, eState);
    return pList ? D2Common::Stats::StatsEx::GetStatByState(pList, eStat) : 0;
}

}  // namespace

TEST_CASE("skills: rejuvenation potions restore 35 and 100 percent of life and mana at once") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(0, "SkillPotion");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.Unit();
    const int32_t nMaxHp = Stat(pUnit, UNITSTAT_maxhp);
    const int32_t nMaxMana = Stat(pUnit, UNITSTAT_maxmana);
    REQUIRE(nMaxMana > 0);
    // misc.txt rvs: pSpell 5 (ItemApplyPercentRestoration), hitpoints 35, mana 35, no len: instant.
    SetStat(pUnit, UNITSTAT_hitpoints, 1 << 8);
    SetStat(pUnit, UNITSTAT_mana, 0);
    CHECK(Use(pUnit, "rvs"));
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == (1 << 8) + (int32_t)((int64_t)nMaxHp * 35 / 100));
    CHECK(Stat(pUnit, UNITSTAT_mana) == (int32_t)((int64_t)nMaxMana * 35 / 100));
    // rvl: 100 of each, capped at the maximum.
    CHECK(Use(pUnit, "rvl"));
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == nMaxHp);
    CHECK(Stat(pUnit, UNITSTAT_mana) == nMaxMana);
}

TEST_CASE("skills: healing and mana potions regenerate over their length under their state") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(0, "SkillPotion");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.Unit();
    // misc.txt hp1: pSpell 3 (ItemApplyConsumableEffects), state healthpot, len 192, hpregen 30;
    // mp1: state manapot, len 128, manarecovery 20. The over-time stat goes on a list under the state
    // (value << 8, spread over the length), not onto the unit at once.
    const int32_t nHp = Stat(pUnit, UNITSTAT_hitpoints);
    CHECK(Use(pUnit, "hp1"));
    CHECK(HasState(pUnit, UNIT_STATE_HEALTHPOT));
    CHECK(StateStat(pUnit, UNIT_STATE_HEALTHPOT, UNITSTAT_hpregen) > 0);
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == nHp);
    CHECK(Use(pUnit, "mp1"));
    CHECK(HasState(pUnit, UNIT_STATE_MANAPOT));
    CHECK(StateStat(pUnit, UNIT_STATE_MANAPOT, UNITSTAT_manarecovery) > 0);
    // The second healing potion goes onto the first's list (ItemApplyConsumableEffects: rate =
    // (rate * remaining + value) / (remaining + len)). Either potion may roll the vitality double, so
    // the new rate is not ordered against the old one.
    CHECK(Use(pUnit, "hp1"));
    CHECK(HasState(pUnit, UNIT_STATE_HEALTHPOT));
    CHECK(StateStat(pUnit, UNIT_STATE_HEALTHPOT, UNITSTAT_hpregen) > 0);
    // The states end within the stacked length (the remove-state event at the expire frame).
    d2game_units::Tick(2 * 192 + 2);
    CHECK_FALSE(HasState(pUnit, UNIT_STATE_HEALTHPOT));
    CHECK_FALSE(HasState(pUnit, UNIT_STATE_MANAPOT));
}

TEST_CASE("skills: antidote, thawing and stamina potions grant their resist and clear their curse states") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(0, "SkillPotion");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.Unit();
    // misc.txt yps: pSpell 6 (ItemRefreshBuffStates), state antidote, cstate1 poison, len 750,
    // poisonresist 50, maxpoisonresist 10.
    D2Common::DATATBLS::ItemStats::SetState(pUnit, UNIT_STATE_POISON, 1);
    CHECK(Use(pUnit, "yps"));
    CHECK(HasState(pUnit, UNIT_STATE_ANTIDOTE));
    CHECK_FALSE(HasState(pUnit, UNIT_STATE_POISON));
    CHECK(StateStat(pUnit, UNIT_STATE_ANTIDOTE, UNITSTAT_poisonresist) == 50);
    CHECK(StateStat(pUnit, UNIT_STATE_ANTIDOTE, UNITSTAT_maxpoisonresist) == 10);
    // wms: state thawing, cstate1 freeze, cstate2 cold, coldresist 50, maxcoldresist 10.
    D2Common::DATATBLS::ItemStats::SetState(pUnit, UNIT_STATE_FREEZE, 1);
    D2Common::DATATBLS::ItemStats::SetState(pUnit, UNIT_STATE_COLD, 1);
    CHECK(Use(pUnit, "wms"));
    CHECK(HasState(pUnit, UNIT_STATE_THAWING));
    CHECK_FALSE(HasState(pUnit, UNIT_STATE_FREEZE));
    CHECK_FALSE(HasState(pUnit, UNIT_STATE_COLD));
    CHECK(StateStat(pUnit, UNIT_STATE_THAWING, UNITSTAT_coldresist) == 50);
    CHECK(StateStat(pUnit, UNIT_STATE_THAWING, UNITSTAT_maxcoldresist) == 10);
    // vps: pSpell 9, state staminapot, len 750, staminarecoverybonus 5000.
    CHECK(Use(pUnit, "vps"));
    CHECK(HasState(pUnit, UNIT_STATE_STAMINAPOT));
    CHECK(StateStat(pUnit, UNIT_STATE_STAMINAPOT, UNITSTAT_staminarecoverybonus) == 5000);
}

TEST_CASE("skills: a town portal scroll in the field opens a portal at the player") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(0, "SkillPortal");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    UNIT * pUnit = tPlayer.Unit();
    const std::set<std::pair<int, uint32_t>> tBefore = d2game_units::AllUnits();
    // misc.txt tsc: pSpell 2 (TownPortalScrollSpell): out of town it spawns object 0x3b (TownPortal) at
    // the player and links it to its twin in the act's town.
    CHECK(Use(pUnit, "tsc"));
    int nPortals = 0;
    for (const auto & k : d2game_units::AllUnits()) {
        if (k.first != UNIT_OBJECT || tBefore.count(k)) {
            continue;
        }
        UNIT * pObject = D2Game::UNIT::SUnit::FindUnitFromTable(Game(), UNIT_OBJECT, k.second);
        REQUIRE(pObject != nullptr);
        nPortals += pObject->nClassId == 0x3b ? 1 : 0;
    }
    CHECK(nPortals == 2);
    D2Game::PLAYER::Player::DestroyPortalPair(Game(), pUnit);
}

TEST_CASE("skills: a town portal scroll does nothing in town or for a monster") {
    SKILLS_TEST_REQUIRE_WORLD();
    D2GamePlayersTest::TestPlayer tTown(0, "SkillTown");
    REQUIRE(tTown.Ok());
    d2game_units::UnitScope tScope;
    const std::set<std::pair<int, uint32_t>> tBefore = d2game_units::AllUnits();
    CHECK_FALSE(Use(tTown.pUnit, "tsc"));
    UNIT * pMonster = d2game_units::GetWorld() ? SpawnNear(tTown.pUnit, 0, 2, 0) : nullptr;
    if (pMonster) {
        UNIT * pScroll = d2game_items::NewItem("tsc");
        REQUIRE(pScroll != nullptr);
        CHECK_FALSE(SkItem::TownPortalScrollSpell(Game(), pMonster, pScroll, nullptr, 0, 0, 0));
        d2game_items::FreeItem(pScroll);
    }
    int nObjects = 0;
    for (const auto & k : d2game_units::AllUnits()) {
        nObjects += k.first == UNIT_OBJECT && !tBefore.count(k) ? 1 : 0;
    }
    CHECK(nObjects == 0);
}

TEST_CASE("skills: an identify scroll identifies an unidentified item the player carries") {
    SKILLS_TEST_REQUIRE_WORLD();
    d2game_items::Hero tHero(0, "skillid");
    REQUIRE(tHero.pPlayer != nullptr);
    UNIT * pItem = d2game_items::GiveItem(tHero.pPlayer, "hax", 0, 0, true, QUALITY_MAGIC);
    REQUIRE(pItem != nullptr);
    D2Common::ITEMS::Items::EditItemDataItemFlag(pItem, ITEM_FLAG_IDENTIFIED, 0);
    REQUIRE_FALSE(D2Common::ITEMS::Items::CheckItemFlag(pItem, ITEM_FLAG_IDENTIFIED, 0, (char *)__FILE__));
    // misc.txt isc: pSpell 1. Used from the inventory, DispatchItemSpell runs the spell's init
    // (ItemSpellInitUseStackable: the scroll goes to the cursor) and returns 0; the click on the target
    // then runs IdentifyScrollSpell, which identifies an unidentified item in the user's inventory and
    // refuses an identified one.
    UNIT * pScroll = d2game_items::NewItem("isc");
    REQUIRE(pScroll != nullptr);
    CHECK(SkItem::IdentifyScrollSpell(Game(), tHero.pPlayer, pScroll, pItem, 0, 0, (eD2Skills)0));
    CHECK(D2Common::ITEMS::Items::CheckItemFlag(pItem, ITEM_FLAG_IDENTIFIED, 0, (char *)__FILE__));
    CHECK_FALSE(SkItem::IdentifyScrollSpell(Game(), tHero.pPlayer, pScroll, pItem, 0, 0, (eD2Skills)0));
    d2game_items::FreeItem(pScroll);
}

TEST_CASE("skills: the plain consumable spell adds a potion's stats flat, without the critical double") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(0, "SkillPotion");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.Unit();
    SetStat(pUnit, UNITSTAT_maxhp, 1000 << 8);
    SetStat(pUnit, UNITSTAT_maxmana, 1000 << 8);
    SetStat(pUnit, UNITSTAT_hitpoints, 100 << 8);
    SetStat(pUnit, UNITSTAT_mana, 100 << 8);
    // ItemApplyConsumableEffectsSimple (mac 0025b6ab) on misc.txt rvs (hitpoints 35, mana 35, no
    // len): each value shifted by its itemstatcost ValShift (8 for both) and added at once.
    UNIT * pItem = d2game_items::NewItem("rvs");
    REQUIRE(pItem != nullptr);
    CHECK(SkItem::ItemApplyConsumableEffectsSimple(Game(), pUnit, pItem, pItem, 0, 0, (eD2Skills)0));
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == (135 << 8));
    CHECK(Stat(pUnit, UNITSTAT_mana) == (135 << 8));
    // Near the maximum it tops up to the maximum.
    SetStat(pUnit, UNITSTAT_hitpoints, 990 << 8);
    CHECK(SkItem::ItemApplyConsumableEffectsSimple(Game(), pUnit, pItem, pItem, 0, 0, (eD2Skills)0));
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == (1000 << 8));
    d2game_items::FreeItem(pItem);
    // hp1 (state healthpot, len 192, hpregen 30): a timed list under the state, nothing at once.
    pItem = d2game_items::NewItem("hp1");
    REQUIRE(pItem != nullptr);
    SetStat(pUnit, UNITSTAT_hitpoints, 100 << 8);
    CHECK(SkItem::ItemApplyConsumableEffectsSimple(Game(), pUnit, pItem, pItem, 0, 0, (eD2Skills)0));
    CHECK(HasState(pUnit, UNIT_STATE_HEALTHPOT));
    CHECK(StateStat(pUnit, UNIT_STATE_HEALTHPOT, UNITSTAT_hpregen) > 0);
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == (100 << 8));
    d2game_items::FreeItem(pItem);
    d2game_units::Tick(194);
    CHECK_FALSE(HasState(pUnit, UNIT_STATE_HEALTHPOT));
    SetStat(pUnit, UNITSTAT_maxhp, 50000 << 8);
    tPlayer.Reset();
}
