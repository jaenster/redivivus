// Redivivus' own code, not recovered from any Blizzard binary.
//
// Reading an item back into a generation context (D2Game Drop FillItemGenerationData, mac 001c5ad7):
// level (at least 1), class, mode, quality, ground position, gold or stack quantity, seeds, file
// index, flags, durability, and the owner name of an ear or a personalised item. Expected values are
// the item's own fields as set by the case; the ground items are freed again.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include <string.h>

using namespace d2game_items;

namespace d2game_items2_fill {

D2ItemGenContextStrc Fill(D2UnitStrc * pItem) {
    D2ItemGenContextStrc s;
    memset(&s, 0xcd, sizeof(s));
    Drop::FillItemGenerationData(Town().pGame, &s, pItem);
    return s;
}

}  // namespace d2game_items2_fill

using namespace d2game_items2_fill;

TEST_CASE("d2game items2: FillItemGenerationData copies a ground item's level, class, mode, place, seeds and durability") {
    ITEMS_TEST_REQUIRE_TOWN();
    D2UnitStrc * pCap = GroundItem("cap", QUALITY_MAGIC, 17);
    REQUIRE(pCap != nullptr);
    SetStat(pCap, UNITSTAT_durability, 7);
    const D2ItemGenContextStrc s = Fill(pCap);
    const int nLevel = s.nItemLevel;
    const int nClass = s.nItemClassid;
    const int nMode = s.dwMode;
    const int nQuality = (int)s.eQuality;
    const int nX = s.nPosX;
    const int nY = s.nPosY;
    const int nQuantity = s.nQuantity;
    const uint32_t nDur = s.durability;
    const uint32_t nMaxDur = s.maxDurability;
    const uint32_t nFile = s.dwFileIndex;
    const int nInit = s.nInitSeed;
    const int nMod = s.nModSeed;
    const int nFromCustom = s.bFromCustomData;
    const int nOne = s.usually_one;
    const int nFormat = s.wItemFormat;
    const uint32_t nFlags = (uint32_t)s.neD2ItemFlag;
    ::SGAMEDATA * const pCtxGame = s.pGame;
    D2SeedStrc * const pCtxSeed = s.pSeed;
    CHECK(pCtxGame == Town().pGame);
    CHECK(pCtxSeed == &pCap->sSeed);
    CHECK(nLevel == 17);
    CHECK(nClass == ClassIdOf("cap"));
    CHECK(nMode == eD2ItemAnimMode_ns::Ground);
    CHECK(nQuality == QUALITY_MAGIC);
    // An item has a static path: the position is its nPosX / nPosY.
    const int nWantX = pCap->pPath.pStaticPath->nPosX;
    const int nWantY = pCap->pPath.pStaticPath->nPosY;
    CHECK(nX == nWantX);
    CHECK(nY == nWantY);
    // Neither gold nor stackable: the quantity stays as the memset left it (0).
    CHECK(nQuantity == 0);
    CHECK(nDur == 7u);
    CHECK(nMaxDur == (uint32_t)D2Common::Stats::StatsEx::GetUnitStat(pCap, UNITSTAT_maxdurability, 0));
    CHECK(nFile == CItems::GetItemDataFileIndex(pCap));
    CHECK(nInit == (int)pCap->nInitSeed);
    CHECK(nMod == (int)CItems::GetModSeed(pCap));
    CHECK(nFromCustom == 0);
    CHECK(nOne == 1);
    CHECK(nFormat == (int)CItems::GetItemDataItemVersion(pCap));
    CHECK(nFlags == (uint32_t)CItems::GetItemDataD2ItemFlag(pCap));
    const char cName = s.szCustomName[0];
    CHECK(cName == '\0');

    // A level of 0 reads back as 1.
    CItems::SetItemDataItemLevel(pCap, 0);
    const D2ItemGenContextStrc s0 = Fill(pCap);
    const int nLevel0 = s0.nItemLevel;
    CHECK(nLevel0 == 1);
    FreeGround(pCap);
}

TEST_CASE("d2game items2: FillItemGenerationData takes gold's amount and a stack's quantity") {
    ITEMS_TEST_REQUIRE_TOWN();
    D2UnitStrc * pGold = GroundItem("gld");
    REQUIRE(pGold != nullptr);
    SetStat(pGold, UNITSTAT_gold, 1234);
    const D2ItemGenContextStrc sGold = Fill(pGold);
    const int nGold = sGold.nQuantity;
    CHECK(nGold == 1234);
    FreeGround(pGold);

    D2UnitStrc * pArrows = GroundItem("aqv");
    REQUIRE(pArrows != nullptr);
    REQUIRE(CItems::IsStackable(pArrows));
    SetStat(pArrows, UNITSTAT_quantity, 77);
    const D2ItemGenContextStrc sArrows = Fill(pArrows);
    const int nArrows = sArrows.nQuantity;
    CHECK(nArrows == 77);
    FreeGround(pArrows);
}

TEST_CASE("d2game items2: FillItemGenerationData copies the owner name of a personalised item") {
    ITEMS_TEST_REQUIRE_TOWN();
    char szName[16] = "Rakanishu";
    // Not a body part: the name only with ITEMFLAG_PLAYERNAME. (An ear cannot be made from the
    // template, CreateFromTemplate refuses it, so the body-part branch is left to the save tests.)
    D2UnitStrc * pCap = GroundItem("cap");
    REQUIRE(pCap != nullptr);
    CItems::SetPlayerName(pCap, szName);
    CItems::EditItemDataItemFlag(pCap, ITEMFLAG_PLAYERNAME, 0);
    const D2ItemGenContextStrc sNo = Fill(pCap);
    const char cNoName = sNo.szCustomName[0];
    CHECK(cNoName == '\0');
    const int nNoGrade = sNo.bGrade;
    CHECK(nNoGrade == 0);
    CItems::EditItemDataItemFlag(pCap, ITEMFLAG_PLAYERNAME, 1);
    const D2ItemGenContextStrc sYes = Fill(pCap);
    CHECK(strcmp(sYes.szCustomName, "Rakanishu") == 0);
    FreeGround(pCap);
}
