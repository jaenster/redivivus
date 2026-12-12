// Redivivus' own code, not recovered from any Blizzard binary.
//
// Unique and set generation (D2Game Drop ApplyQualityAndAffixes, RollUniqueItem and the quality
// fallbacks): an item made unique takes an enabled uniqueitems.txt row of its base whose lvl the item
// level reaches, a unique drops once per game, and a failed unique becomes rare with three times the
// durability (twice for a failed set item, which becomes magic). Expected values come from the
// decompiled branches and the .txt tables; the game's dropped-unique bits are put back.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include <string.h>

#include <set>

using namespace d2game_items;

namespace d2game_items2_quality {

struct UniqueBitsGuard {
    ::SGAMEDATA * pGame;
    uint32_t aBits[128];
    explicit UniqueBitsGuard(::SGAMEDATA * g) : pGame(g) { memcpy(aBits, g->fUniqueSpawn, sizeof(aBits)); }
    ~UniqueBitsGuard() { memcpy(pGame->fUniqueSpawn, aBits, sizeof(aBits)); }
};

uint32_t CodeOf(const char * szCode) {
    uint32_t nTag = 0x20202020;
    memcpy(&nTag, szCode, strlen(szCode));
    return nTag;
}

D2UnitStrc * Make(const char * szCode, eD2ItemQuality eQuality, int32_t nLevel, int32_t nSeed) {
    return Drop::CreateFromTemplate(nullptr, ClassIdOf(szCode), Town().pGame, 0, eQuality, FALSE, FALSE, nLevel, 1, nSeed, nSeed ^ 0x5a5a);
}

// The uniqueitems.txt rows a unique of the base may take at the item level: enabled, same code, lvl
// reached (RollUniqueItem's candidate scan).
std::set<int> UniqueRows(uint32_t nCode, int32_t nLevel) {
    std::set<int> tRows;
    D2DataTableTxtStrc * pTables = CItems::sgptDataTable;
    for (int i = 0; i < pTables->nTxtUniqueItemsSize; i++) {
        const D2UniqueItemsTxt * p = pTables->pTxtUniqueItems + i;
        const uint8_t nFlags = p->aFlagBytes[0];
        const uint32_t nRowCode = p->dwItemCode;
        const int nLvl = p->lvl;
        if ((nFlags & 1) && nRowCode == nCode && nLvl <= nLevel) {
            tRows.insert(i);
        }
    }
    return tRows;
}

}  // namespace d2game_items2_quality

using namespace d2game_items2_quality;

TEST_CASE("d2game items2: each unique of a base drops once per game, then the roll falls back to rare") {
    ITEMS_TEST_REQUIRE_TOWN();
    UniqueBitsGuard tGuard(Town().pGame);
    memset(Town().pGame->fUniqueSpawn, 0, sizeof(Town().pGame->fUniqueSpawn));
    const char * const kCodes[] = {"cap", "hax", "lbt", "ssd"};
    int nUniques = 0;
    for (const char * szCode : kCodes) {
        CAPTURE(szCode);
        const std::set<int> tRows = UniqueRows(CodeOf(szCode), 99);
        REQUIRE_FALSE(tRows.empty());
        std::set<int> tSeen;
        D2UnitStrc * pNormal = Make(szCode, QUALITY_NORMAL, 99, 0x100);
        REQUIRE(pNormal != nullptr);
        const int32_t nBaseDur = D2Common::Stats::StatsEx::GetUnitStat(pNormal, UNITSTAT_maxdurability, 0);
        FreeItem(pNormal);
        bool bFellBack = false;
        for (int nTry = 0; nTry < (int)tRows.size() + 2 && !bFellBack; nTry++) {
            D2UnitStrc * pItem = Make(szCode, QUALITY_UNIQUE, 99, 0x200 + nTry);
            REQUIRE(pItem != nullptr);
            if (CItems::GetItemQuality(pItem) == QUALITY_UNIQUE) {
                const int nRow = (int)CItems::GetItemDataFileIndex(pItem);
                CAPTURE(nRow);
                // A candidate row, not one this game dropped already, and now marked as dropped.
                CHECK(tRows.count(nRow) == 1);
                CHECK(tSeen.count(nRow) == 0);
                tSeen.insert(nRow);
                CHECK(Drop::IsUniqueAlreadyDropped(Town().pGame, pItem) != 0);
                nUniques++;
            } else {
                // Every row of the base dropped: RollUniqueItem fails, ApplyQualityAndAffixes
                // triples the durability (capped at 0xff) and falls back to rare.
                CHECK(tSeen.size() == tRows.size());
                CHECK(CItems::GetItemQuality(pItem) == QUALITY_RARE);
                const int32_t nWant = 3 * nBaseDur < 0xff ? 3 * nBaseDur : 0xff;
                CHECK(D2Common::Stats::StatsEx::GetUnitStat(pItem, UNITSTAT_maxdurability, 0) >= nWant);
                bFellBack = true;
            }
            FreeItem(pItem);
        }
        CHECK(bFellBack);
    }
    CHECK(nUniques >= 4);
}

TEST_CASE("d2game items2: a unique roll below every row's level falls back without marking anything") {
    ITEMS_TEST_REQUIRE_TOWN();
    UniqueBitsGuard tGuard(Town().pGame);
    memset(Town().pGame->fUniqueSpawn, 0, sizeof(Town().pGame->fUniqueSpawn));
    // Find a base whose uniques all need a higher item level than 1.
    const char * const kCodes[] = {"crn", "gth", "fla", "bsw", "cap"};
    int nChecked = 0;
    for (const char * szCode : kCodes) {
        if (!UniqueRows(CodeOf(szCode), 1).empty() || UniqueRows(CodeOf(szCode), 99).empty()) {
            continue;
        }
        CAPTURE(szCode);
        nChecked++;
        D2UnitStrc * pItem = Make(szCode, QUALITY_UNIQUE, 1, 0x300);
        REQUIRE(pItem != nullptr);
        // No candidate: the file index is set to -1 and the roll falls back.
        CHECK(CItems::GetItemQuality(pItem) != QUALITY_UNIQUE);
        FreeItem(pItem);
        uint32_t nAny = 0;
        for (int i = 0; i < 128; i++) {
            nAny |= Town().pGame->fUniqueSpawn[i];
        }
        CHECK(nAny == 0);
    }
    CHECK(nChecked > 0);
}

TEST_CASE("d2game items2: a set item takes a setitems.txt row of its base, else becomes magic with doubled durability") {
    ITEMS_TEST_REQUIRE_TOWN();
    D2DataTableTxtStrc * pTables = CItems::sgptDataTable;
    // Bases with setitems.txt rows and bases without; which is which is read from the table.
    const char * const kCodes[] = {"cap", "lrg", "rin", "amu", "hax", "spt"};
    int nSet = 0;
    int nFallback = 0;
    for (const char * szCode : kCodes) {
        CAPTURE(szCode);
        const uint32_t nCode = CodeOf(szCode);
        int nRows = 0;
        for (int i = 0; i < pTables->nTxtSetItemsSize; i++) {
            const uint32_t nRowCode = pTables->pTxtSetItems[i].dwItemCode;
            nRows += nRowCode == nCode ? 1 : 0;
        }
        D2UnitStrc * pNormal = Make(szCode, QUALITY_NORMAL, 99, 0x400);
        REQUIRE(pNormal != nullptr);
        const int32_t nBaseDur = D2Common::Stats::StatsEx::GetUnitStat(pNormal, UNITSTAT_maxdurability, 0);
        FreeItem(pNormal);
        D2UnitStrc * pItem = Make(szCode, QUALITY_SET, 99, 0x500);
        REQUIRE(pItem != nullptr);
        if (CItems::GetItemQuality(pItem) == QUALITY_SET) {
            const int nRow = (int)CItems::GetItemDataFileIndex(pItem);
            REQUIRE(nRow >= 0);
            REQUIRE(nRow < (int)pTables->nTxtSetItemsSize);
            const uint32_t nRowCode = pTables->pTxtSetItems[nRow].dwItemCode;
            const int nLvl = pTables->pTxtSetItems[nRow].lvl;
            CHECK(nRowCode == nCode);
            CHECK(nLvl <= 99);
            nSet++;
        } else {
            // No set row for the base: durability doubled (capped at 0xff), then magic.
            CHECK(nRows == 0);
            CHECK(CItems::GetItemQuality(pItem) == QUALITY_MAGIC);
            const int32_t nWant = 2 * nBaseDur < 0xff ? 2 * nBaseDur : 0xff;
            CHECK(D2Common::Stats::StatsEx::GetUnitStat(pItem, UNITSTAT_maxdurability, 0) >= nWant);
            nFallback++;
        }
        FreeItem(pItem);
    }
    CHECK(nSet > 0);
    CHECK(nFallback > 0);
}
