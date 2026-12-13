// Redivivus' own code, not recovered from any Blizzard binary.
//
// Skills/Items.cpp's rare roller by item version (RollingItem: version 0 takes the legacy prefix
// roller, later versions the expansion one) and the crude-quality dispatch by version, on fresh
// items with fixed seeds.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Game/Skills/Items.h"

#include <set>
#include <string.h>

using namespace d2game_skills;

namespace classsk4 {

namespace GItems = D2Game::SKILLS::Items;
namespace CItems = D2Common::ITEMS::Items;

D2UnitStrc * MakeSeeded(const char * szCode, int nSeed) {
    const int32_t nClassId = d2game_items::ClassIdOf(szCode);
    if (nClassId < 0) {
        return nullptr;
    }
    return d2game_items::Drop::CreateFromTemplate(nullptr, nClassId, Game(), 0, QUALITY_NORMAL, FALSE, FALSE, 40, 1, 0x5100 + nSeed * 7919, 0x6200 + nSeed * 104729);
}

// The affixes a rare roll left: prefixes and suffixes, three slots each.
struct Affixes {
    int nPrefixes = 0;
    int nSuffixes = 0;
    bool bDistinctGroups = true;
};

Affixes Read(D2UnitStrc * pItem) {
    Affixes t;
    std::set<int> aGroups;
    for (int i = 0; i < 3; i++) {
        for (int bPrefix : {1, 0}) {
            const int nAffix = bPrefix ? CItems::GetMagicPrefix(pItem, i) : CItems::GetMagicSuffix(pItem, i);
            if (!nAffix) {
                continue;
            }
            (bPrefix ? t.nPrefixes : t.nSuffixes)++;
            const D2MagicAffixTxt * pTxt = D2Common::DATATBLS::ItemTbls::MagicaffixesGetLine((uint16_t)nAffix);
            if (pTxt && pTxt->group && !aGroups.insert(pTxt->group).second) {
                t.bDistinctGroups = false;
            }
        }
    }
    return t;
}

}  // namespace classsk4

using namespace classsk4;

TEST_CASE("classsk4: RollingItem rolls a rare name and up to three prefixes and three suffixes in either version") {
    SKILLS_TEST_REQUIRE_WORLD();
    D2ItemGenContextStrc tCtx;
    memset(&tCtx, 0, sizeof(tCtx));
    tCtx.pGame = Game();
    tCtx.nItemLevel = 40;
    int nRolled[2] = {0, 0};
    for (int nVersion : {0, 101}) {
        for (const char * szCode : {"hax", "cap", "lsd", "rin", "amu", "jew"}) {
            for (int nSeed = 0; nSeed < 6; nSeed++) {
                CAPTURE(nVersion);
                CAPTURE(szCode);
                CAPTURE(nSeed);
                D2UnitStrc * pItem = MakeSeeded(szCode, nSeed);
                REQUIRE(pItem != nullptr);
                CItems::SetItemDataItemVersion(pItem, (uint16_t)nVersion);
                // sRollPrefixes (version 0) and sGenerateRareAffixes (later): the rare name pair from
                // rareprefix/raresuffix, then each affix rolled as prefix or suffix (a side with three
                // already takes the other), an affix whose group the item has is re-rolled; TRUE when
                // at least one affix landed.
                if (GItems::RollingItem(pItem, &tCtx)) {
                    const Affixes t = Read(pItem);
                    CHECK(CItems::GetRarePrefix(pItem) != 0);
                    CHECK(CItems::GetRareSuffix(pItem) != 0);
                    CHECK(t.nPrefixes + t.nSuffixes >= 1);
                    CHECK(t.nPrefixes <= 3);
                    CHECK(t.nSuffixes <= 3);
                    CHECK(t.bDistinctGroups);
                    nRolled[nVersion ? 1 : 0]++;
                }
                d2game_items::FreeItem(pItem);
            }
        }
    }
    CHECK(nRolled[0] > 0);
    CHECK(nRolled[1] > 0);
    // A potion's item type cannot be rare (itemtypes.txt Rare 0): FALSE without a roll.
    D2UnitStrc * pPotion = MakeSeeded("hp1", 0);
    REQUIRE(pPotion != nullptr);
    CHECK_FALSE(GItems::RollingItem(pPotion, &tCtx));
    CHECK(CItems::GetRarePrefix(pPotion) == 0);
    d2game_items::FreeItem(pPotion);
}

TEST_CASE("classsk4: the crude quality dispatch keeps 75 percent of a weapon's damage in both versions") {
    SKILLS_TEST_REQUIRE_WORLD();
    D2ItemGenContextStrc tCtx;
    memset(&tCtx, 0, sizeof(tCtx));
    tCtx.pGame = Game();
    tCtx.nItemLevel = 10;
    // ApplyCrudeQualityVersioned: version 0 takes ApplyCrudeQuality, later ones ApplyCrudeQualityClassic;
    // both cut a weapon's damage to 75 percent (max at least 2, min at least 1) and point the item at a
    // lowqualityitems.txt row.
    for (int nVersion : {0, 101}) {
        for (int nSeed = 0; nSeed < 4; nSeed++) {
            CAPTURE(nVersion);
            CAPTURE(nSeed);
            D2UnitStrc * pAxe = MakeSeeded("lsd", nSeed);
            REQUIRE(pAxe != nullptr);
            CItems::SetItemDataItemVersion(pAxe, (uint16_t)nVersion);
            const int32_t nMax = D2Common::Stats::StatsEx::GetUnitStat(pAxe, UNITSTAT_maxdamage, 0);
            const int32_t nMin = D2Common::Stats::StatsEx::GetUnitStat(pAxe, UNITSTAT_mindamage, 0);
            CHECK(GItems::ApplyCrudeQualityVersioned(pAxe, &tCtx));
            CHECK(D2Common::DATATBLS::ItemTbls::LowQualityItemsGetLine(CItems::GetItemDataFileIndex(pAxe)) != nullptr);
            CHECK(D2Common::Stats::StatsEx::GetUnitStat(pAxe, UNITSTAT_maxdamage, 0) == (nMax * 75 / 100 < 2 ? 2 : nMax * 75 / 100));
            CHECK(D2Common::Stats::StatsEx::GetUnitStat(pAxe, UNITSTAT_mindamage, 0) == (nMin * 75 / 100 < 1 ? 1 : nMin * 75 / 100));
            d2game_items::FreeItem(pAxe);
        }
    }
}
