// Redivivus' own code, not recovered from any Blizzard binary.
//
// The quality rolls Skills/Items.cpp keeps for items of version 0 (made before the expansion's item
// format): the crude quality, the legacy set pick and the classic staff mods, called on fresh items.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Game/Skills/Items.h"

#include <string.h>

using namespace d2game_skills;
namespace GItems = D2Game::SKILLS::Items;

namespace {

D2UnitStrc * Make(const char * szCode, int nSeed) {
    const int32_t nClassId = d2game_items::ClassIdOf(szCode);
    if (nClassId < 0) {
        return nullptr;
    }
    return d2game_items::Drop::CreateFromTemplate(nullptr, nClassId, Game(), 0, QUALITY_NORMAL, FALSE, FALSE, 30, 1, 0x3000 + nSeed * 7919, 0x4000 + nSeed * 104729);
}

int32_t Base(D2UnitStrc * pItem, eD2UnitStat eStat) {
    return D2Common::Stats::StatsEx::GetUnitStat(pItem, eStat, 0);
}

}  // namespace

TEST_CASE("skills: the legacy crude quality cuts damage or defence to 75% and durability to a third") {
    SKILLS_TEST_REQUIRE_WORLD();
    D2ItemGenContextStrc tCtx;
    memset(&tCtx, 0, sizeof(tCtx));
    tCtx.pGame = Game();
    tCtx.nItemLevel = 10;
    // ApplyCrudeQuality (mac 001c9e53): a lowqualityitems.txt row as the file index; a durable item
    // gets maxdurability = items.txt durability / 3 and durability in [third/2, third); a weapon's
    // damage * 75 / 100 (max at least 2, min at least 1), an armour's defence * 75 / 100.
    for (int nSeed = 0; nSeed < 6; nSeed++) {
        CAPTURE(nSeed);
        D2UnitStrc * pAxe = Make("hax", nSeed);
        REQUIRE(pAxe != nullptr);
        const int32_t nMax = Base(pAxe, UNITSTAT_maxdamage);
        const int32_t nMin = Base(pAxe, UNITSTAT_mindamage);
        CHECK(GItems::ApplyCrudeQuality(pAxe, &tCtx));
        CHECK(D2Common::DATATBLS::ItemTbls::LowQualityItemsGetLine(D2Common::ITEMS::Items::GetItemDataFileIndex(pAxe)) != nullptr);
        CHECK(Base(pAxe, UNITSTAT_maxdamage) == (nMax * 75 / 100 < 2 ? 2 : nMax * 75 / 100));
        CHECK(Base(pAxe, UNITSTAT_mindamage) == (nMin * 75 / 100 < 1 ? 1 : nMin * 75 / 100));
        const int nThird = D2Common::DATATBLS::ItemTbls::ItemsGetLine(pAxe->nClassId)->bDurability / 3;
        CHECK(Base(pAxe, UNITSTAT_maxdurability) == nThird);
        CHECK(Base(pAxe, UNITSTAT_durability) >= nThird / 2);
        CHECK(Base(pAxe, UNITSTAT_durability) <= nThird);
        d2game_items::FreeItem(pAxe);

        D2UnitStrc * pCap = Make("cap", nSeed);
        REQUIRE(pCap != nullptr);
        const int32_t nAc = Base(pCap, UNITSTAT_armorclass);
        CHECK(GItems::ApplyCrudeQuality(pCap, &tCtx));
        CHECK(Base(pCap, UNITSTAT_armorclass) == (nAc * 75 / 100 <= 0 ? 1 : nAc * 75 / 100));
        d2game_items::FreeItem(pCap);
    }
    // A ring is neither weapon nor armour: FALSE.
    D2UnitStrc * pRing = Make("rin", 0);
    REQUIRE(pRing != nullptr);
    CHECK_FALSE(GItems::ApplyCrudeQuality(pRing, &tCtx));
    d2game_items::FreeItem(pRing);
}

TEST_CASE("skills: the legacy set pick names a set item of the base and doubles durability") {
    SKILLS_TEST_REQUIRE_WORLD();
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    // GenerateLegacySetItem: durability and maxdurability double (at most 255), then a pre-expansion
    // set (sets.txt version below 100) with a set item of this base gives the file index. Gothic
    // Plate is Sigon's Shelter (setitems.txt, classic Sigon's Complete Steel).
    D2UnitStrc * pPlate = Make("gth", 0);
    REQUIRE(pPlate != nullptr);
    const int32_t nDur = Base(pPlate, UNITSTAT_durability);
    const int32_t nMaxDur = Base(pPlate, UNITSTAT_maxdurability);
    REQUIRE(GItems::GenerateLegacySetItem(pPlate));
    CHECK(Base(pPlate, UNITSTAT_durability) == (2 * nDur >= 255 ? 255 : 2 * nDur));
    CHECK(Base(pPlate, UNITSTAT_maxdurability) == (2 * nMaxDur >= 255 ? 255 : 2 * nMaxDur));
    const int nIndex = D2Common::ITEMS::Items::GetItemDataFileIndex(pPlate);
    REQUIRE(nIndex >= 0);
    REQUIRE(nIndex < (int)pTables->nTxtSetItemsSize);
    CHECK(pTables->pTxtSetItems[nIndex].dwItemCode == D2Common::DATATBLS::ItemTbls::ItemsGetLine(pPlate->nClassId)->dwCode);
    d2game_items::FreeItem(pPlate);
    // An orb (an expansion base) is in no classic set.
    D2UnitStrc * pOrb = Make("ob1", 0);
    REQUIRE(pOrb != nullptr);
    CHECK_FALSE(GItems::GenerateLegacySetItem(pOrb));
    d2game_items::FreeItem(pOrb);
}

TEST_CASE("skills: the classic staff mods give up to three class skills of levels 1 to 3") {
    SKILLS_TEST_REQUIRE_WORLD();
    // RollStaffModSkills: 0-3 skills (roll > 30, > 70, > 90), each first skill + 5 * (tier - 1) + 0..4
    // with tier 1..5 at item level 30, level 1-3, as item_singleskill on an item-mod (0x40) list.
    constexpr int kSorceress = 1;
    const int nFirst = D2Common::Skills::GetClassSkillByIndex(kSorceress, 0);
    int nWithSkills = 0;
    for (int nSeed = 0; nSeed < 12; nSeed++) {
        CAPTURE(nSeed);
        D2UnitStrc * pStaff = Make("sst", nSeed);
        REQUIRE(pStaff != nullptr);
        D2StatListExStrc * pBefore = D2Common::Stats::StatsEx::GetStatList(pStaff, STATE_none, 0x40);
        std::vector<int> aOld;
        for (int s = nFirst; s < nFirst + 25; s++) {
            aOld.push_back(pBefore ? D2Common::Stats::StatsEx::GetBaseStatValue(pBefore, UNITSTAT_item_singleskill, s) : 0);
        }
        GItems::RollStaffModSkills(pStaff, 30, nFirst);
        D2StatListExStrc * pMods = D2Common::Stats::StatsEx::GetStatList(pStaff, STATE_none, 0x40);
        int nAdded = 0;
        for (int s = nFirst; s < nFirst + 25 && pMods; s++) {
            const int nGain = D2Common::Stats::StatsEx::GetBaseStatValue(pMods, UNITSTAT_item_singleskill, s) - aOld[s - nFirst];
            if (nGain != 0) {
                CHECK(nGain >= 1);
                CHECK(nGain <= 3);
                nAdded++;
            }
        }
        CHECK(nAdded <= 3);
        nWithSkills += nAdded > 0 ? 1 : 0;
        d2game_items::FreeItem(pStaff);
    }
    // 70% of the rolls give skills: a dozen staves see some.
    CHECK(nWithSkills > 0);
}

TEST_CASE("skills: version-0 items roll rare names and affixes the legacy way") {
    SKILLS_TEST_REQUIRE_WORLD();
    D2ItemGenContextStrc tCtx;
    memset(&tCtx, 0, sizeof(tCtx));
    tCtx.pGame = Game();
    tCtx.nItemLevel = 40;
    int nRare = 0;
    int nAffixes = 0;
    for (const char * szCode : {"hax", "cap", "lsd", "rin", "amu"}) {
        for (int nSeed = 0; nSeed < 8; nSeed++) {
            CAPTURE(szCode);
            CAPTURE(nSeed);
            D2UnitStrc * pItem = Make(szCode, nSeed);
            REQUIRE(pItem != nullptr);
            // An item from a pre-expansion save: version 0 (RollRareAffixes then takes sRollPrefixes,
            // RollMagicAffixVersioned takes RollMagicAffixLegacy).
            D2Common::ITEMS::Items::SetItemDataItemVersion(pItem, 0);
            if (GItems::RollRareAffixes(pItem, &tCtx)) {
                // A rare name from rareprefix/raresuffix and at least one affix.
                CHECK(D2Common::ITEMS::Items::GetRarePrefix(pItem) != 0);
                CHECK(D2Common::ITEMS::Items::GetRareSuffix(pItem) != 0);
                bool bAffix = false;
                for (int i = 0; i < 3; i++) {
                    bAffix = bAffix || D2Common::ITEMS::Items::GetMagicPrefix(pItem, i) != 0 || D2Common::ITEMS::Items::GetMagicSuffix(pItem, i) != 0;
                }
                CHECK(bAffix);
                nRare++;
            }
            d2game_items::FreeItem(pItem);
            // The uniform legacy pick: a prefix or suffix row the base can take, or none.
            pItem = Make(szCode, nSeed);
            REQUIRE(pItem != nullptr);
            D2Common::ITEMS::Items::SetItemDataItemVersion(pItem, 0);
            for (int bPrefix : {1, 0}) {
                const int nAffix = GItems::RollMagicAffixLegacy(pItem, 1, 1, 1, bPrefix, 0);
                nAffixes += nAffix != 0 ? 1 : 0;
                CHECK(nAffix >= 0);
                CHECK(nAffix <= D2Common::DATATBLS::ItemTbls::MagicAffixesGetTableInfo()->nSize);
            }
            d2game_items::FreeItem(pItem);
        }
    }
    CHECK(nRare > 0);
    CHECK(nAffixes > 0);
}
