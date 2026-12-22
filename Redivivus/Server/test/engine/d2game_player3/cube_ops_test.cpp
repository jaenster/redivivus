// Redivivus' own code, not recovered from any Blizzard binary.
//
// The cubemain.txt op/param/value gates of the Horadric Cube, through the transmute button: the
// recipe-level ops 1..14 (date and player stat, sCubeMatchAndExecuteRecipe 005665f0) and the
// first-input ops 15..27 (item stat and file index, CubeMatchInputDescriptorToCubeItems 00565010),
// plus output forms no 1.14d row uses (a stack quantity, the rem flag returning socketed items).
// The shipped rows carry op 0, so each case edits one row in place and puts it back.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/Txt/Cube.h"
#include "Source/D2Game/Player/PlayerTrade.h"

#include <string.h>
#include <time.h>

#include <vector>

using namespace d2game_items;

namespace player3_cube {

namespace Trade = D2Game::PLAYER::PlayerTrade;

constexpr int32_t kTransmute = 0x18;
constexpr int32_t kCloseCube = 0x17;

struct Cube {
    Hero tHero{0, "p3cube"};
    D2UnitStrc * pCube = nullptr;
    Cube() {
        if (tHero.pPlayer) {
            SetStat(tHero.pPlayer, UNITSTAT_level, 60);
            pCube = GiveItem(tHero.pPlayer, "box", 0, 0);
        }
    }
    bool Ok() const { return pCube != nullptr; }
    D2UnitStrc * Put(const char * szCode, eD2ItemQuality eQuality = QUALITY_NORMAL) {
        return GiveItem(tHero.pPlayer, szCode, 0, 0, true, eQuality, INVPAGE_CUBE);
    }
    void Transmute() {
        BOOL bResult = 0;
        IMode::SpecialItemsBonuses(Town().pGame, tHero.pPlayer, UnitGetId(pCube), GridX(tHero.pPlayer), GridY(tHero.pPlayer), &bResult);
        Trade::ClickButton(Town().pGame, tHero.pPlayer, kTransmute, 0);
        Trade::ClickButton(Town().pGame, tHero.pPlayer, kCloseCube, 0);
    }
    std::vector<D2UnitStrc *> Contents() {
        std::vector<D2UnitStrc *> a;
        for (D2UnitStrc * p = Inv::GetFirstItem(InvOf(tHero.pPlayer)); p; p = Inv::GetNextItem(p)) {
            if (CItems::GetContainingInventoryPage(p) == INVPAGE_CUBE) {
                a.push_back(p);
            }
        }
        return a;
    }
};

// One cubemain row, edited for the case and restored byte for byte when the scope ends.
struct RowScope {
    D2CubeMainTxt * pRow = nullptr;
    std::vector<uint8_t> aSaved;
    explicit RowScope(D2CubeMainTxt * p) : pRow(p) {
        if (pRow) {
            aSaved.resize(sizeof(D2CubeMainTxt));
            memcpy(aSaved.data(), pRow, sizeof(D2CubeMainTxt));
        }
    }
    ~RowScope() {
        if (pRow) {
            memcpy(pRow, aSaved.data(), sizeof(D2CubeMainTxt));
        }
    }
    RowScope(const RowScope &) = delete;
    RowScope & operator=(const RowScope &) = delete;
};

// cubemain.txt row 13: "rin,mag,qty=3" -> "amu,mag" (one input slot, a created output of type 0xfc).
D2CubeMainTxt * RingRow() {
    const int32_t nRing = ClassIdOf("rin");
    const int32_t nAmulet = ClassIdOf("amu");
    for (int32_t i = 0; i < D2Common::Txt::Cube::GetRecipeCount(); i++) {
        D2CubeMainTxt * p = D2Common::Txt::Cube::GetRecipeByIndex(i);
        if (p && p->nNumInputs == 3 && p->pInputItem[0].nItemClassId == nRing && p->pInputItem[0].nQuantity == 3 &&
            p->pOutputItem[0].nItemClassId == nAmulet) {
            return p;
        }
    }
    return nullptr;
}

// cubemain.txt row 141: "any,sock" + r15 + tsc -> "useitem,uns".
D2CubeMainTxt * HelRow() {
    const int32_t nHel = ClassIdOf("r15");
    for (int32_t i = 0; i < D2Common::Txt::Cube::GetRecipeCount(); i++) {
        D2CubeMainTxt * p = D2Common::Txt::Cube::GetRecipeByIndex(i);
        if (!p || p->nNumInputs != 3) {
            continue;
        }
        for (int j = 0; j < 7; j++) {
            if ((p->pInputItem[j].wFlagsAndUpgrade & 1) && p->pInputItem[j].nItemClassId == nHel &&
                (p->pOutputItem[0].wFlagsAndUpgrade & 0x10)) {
                return p;
            }
        }
    }
    return nullptr;
}

void SetOp(D2CubeMainTxt * p, int nOp, int nParam, int nValue) {
    p->nOp = (uint8_t)nOp;
    p->nOpParam = nParam;
    p->nValue = nValue;
}

// Three magic rings in the cube of a player with strength nStrength, the ring row gated by the op,
// each ring carrying nItemStat as its quest item difficulty (a stat no ring affix gives). True when
// the transmute made the amulet.
bool RingsTransmute(int nOp, int nParam, int nValue, int32_t nStrength = 25, int32_t nItemStat = 0, D2UnitStrc ** ppFirstRing = nullptr,
                    int nFileIndexValue = -1) {
    D2CubeMainTxt * pRow = RingRow();
    if (!pRow) {
        return false;
    }
    RowScope tRow(pRow);
    Cube c;
    if (!c.Ok()) {
        return false;
    }
    SetStat(c.tHero.pPlayer, UNITSTAT_strength, nStrength);
    for (int i = 0; i < 3; i++) {
        D2UnitStrc * pRing = c.Put("rin", QUALITY_MAGIC);
        if (!pRing) {
            return false;
        }
        D2Common::Stats::StatsEx::SetUnitStat(pRing, UNITSTAT_questitemdifficulty, nItemStat, 0);
        if (i == 0 && ppFirstRing) {
            *ppFirstRing = pRing;
        }
    }
    if (nOp == 0x1b) {
        // op 27 compares the first ring's file index; the caller's value stands for "equal to it".
        D2UnitStrc * pFirst = c.Contents()[0];
        nValue = nFileIndexValue < 0 ? CItems::GetItemDataFileIndex(pFirst) : nFileIndexValue;
    }
    SetOp(pRow, nOp, nParam, nValue);
    c.Transmute();
    const std::vector<D2UnitStrc *> a = c.Contents();
    return a.size() == 1 && a[0]->nClassId == ClassIdOf("amu");
}

}  // namespace player3_cube

using namespace player3_cube;

// 005665f0 ops 3..6 read StatsGetCurrentStat(player, param): 3 passes on cur >= value >> valshift,
// 4 on cur <= it, 5 on cur != it, 6 on cur == it. Strength has valshift 0 (itemstatcost.txt).
TEST_CASE("player3: cube recipe ops 3 to 6 gate on the player's current stat") {
    ITEMS_TEST_REQUIRE_TOWN();
    REQUIRE(RingRow() != nullptr);
    CHECK(RingsTransmute(3, UNITSTAT_strength, 25));
    CHECK_FALSE(RingsTransmute(3, UNITSTAT_strength, 26));
    CHECK(RingsTransmute(4, UNITSTAT_strength, 25));
    CHECK_FALSE(RingsTransmute(4, UNITSTAT_strength, 24));
    CHECK(RingsTransmute(5, UNITSTAT_strength, 24));
    CHECK_FALSE(RingsTransmute(5, UNITSTAT_strength, 25));
    CHECK(RingsTransmute(6, UNITSTAT_strength, 25));
    CHECK_FALSE(RingsTransmute(6, UNITSTAT_strength, 26));
}

// Ops 7..10 are the same compares on GetUnitStat (the total; a player with nothing worn has its base).
TEST_CASE("player3: cube recipe ops 7 to 10 gate on the player's total stat") {
    ITEMS_TEST_REQUIRE_TOWN();
    CHECK(RingsTransmute(7, UNITSTAT_strength, 30, 30));
    CHECK_FALSE(RingsTransmute(7, UNITSTAT_strength, 31, 30));
    CHECK(RingsTransmute(8, UNITSTAT_strength, 30, 30));
    CHECK_FALSE(RingsTransmute(8, UNITSTAT_strength, 29, 30));
    CHECK(RingsTransmute(9, UNITSTAT_strength, 29, 30));
    CHECK_FALSE(RingsTransmute(9, UNITSTAT_strength, 30, 30));
    CHECK(RingsTransmute(10, UNITSTAT_strength, 30, 30));
    CHECK_FALSE(RingsTransmute(10, UNITSTAT_strength, 31, 30));
}

// Ops 11..14 compare GetStatBonusFromLists, total minus base: 0 for a player wearing nothing.
TEST_CASE("player3: cube recipe ops 11 to 14 gate on the player's stat bonus") {
    ITEMS_TEST_REQUIRE_TOWN();
    CHECK(RingsTransmute(11, UNITSTAT_strength, 0));
    CHECK_FALSE(RingsTransmute(11, UNITSTAT_strength, 1));
    CHECK(RingsTransmute(12, UNITSTAT_strength, 0));
    CHECK_FALSE(RingsTransmute(12, UNITSTAT_strength, -1));
    CHECK(RingsTransmute(13, UNITSTAT_strength, 1));
    CHECK_FALSE(RingsTransmute(13, UNITSTAT_strength, 0));
    CHECK(RingsTransmute(14, UNITSTAT_strength, 0));
    CHECK_FALSE(RingsTransmute(14, UNITSTAT_strength, 5));
}

// The value is shifted right by the stat's valshift, the stat is not: hitpoints (valshift 8) stored
// as 100 << 8 pass op 3 against any value up to 25600 << 8, and fail one above it.
TEST_CASE("player3: cube recipe stat ops shift the value, not the stat") {
    ITEMS_TEST_REQUIRE_TOWN();
    D2CubeMainTxt * pRow = RingRow();
    REQUIRE(pRow != nullptr);
    for (int nValue : {25600 << 8, (25600 + 1) << 8}) {
        RowScope tRow(pRow);
        Cube c;
        REQUIRE(c.Ok());
        D2Common::Stats::StatsEx::SetUnitStat(c.tHero.pPlayer, UNITSTAT_hitpoints, 100 << 8, 0);
        for (int i = 0; i < 3; i++) {
            REQUIRE(c.Put("rin", QUALITY_MAGIC) != nullptr);
        }
        SetOp(pRow, 3, UNITSTAT_hitpoints, nValue);
        c.Transmute();
        CHECK((c.Contents().size() == 1) == (nValue == (25600 << 8)));
    }
}

// Op 1 passes when param <= wDay <= value, op 2 when value == wDayOfWeek + 1 (GetLocalTime; the C
// library's tm_mday and tm_wday are the same calendar fields).
TEST_CASE("player3: cube recipe ops 1 and 2 gate on the day of the month and of the week") {
    ITEMS_TEST_REQUIRE_TOWN();
    const time_t t = time(nullptr);
    const struct tm * pTm = localtime(&t);
    REQUIRE(pTm != nullptr);
    const int nDay = pTm->tm_mday;
    const int nWeekDay = pTm->tm_wday + 1;
    CHECK(RingsTransmute(1, nDay, nDay));
    CHECK(RingsTransmute(1, 1, 31));
    CHECK_FALSE(RingsTransmute(1, nDay + 1, 31));
    CHECK_FALSE(RingsTransmute(1, 0, nDay - 1));
    CHECK(RingsTransmute(2, 0, nWeekDay));
    CHECK_FALSE(RingsTransmute(2, 0, nWeekDay % 7 + 1));
}

// 00565010 ops 15..18 test the first input's StatsGetCurrentStat: 15 cur >= value, 16 cur <= value,
// 17 cur != value, 18 cur == value; every candidate ring is tested, so all three carry the stat.
TEST_CASE("player3: cube input ops 15 to 18 gate on the item's current stat") {
    ITEMS_TEST_REQUIRE_TOWN();
    const int nStat = UNITSTAT_questitemdifficulty;
    CHECK(RingsTransmute(15, nStat, 2, 25, 2));
    CHECK_FALSE(RingsTransmute(15, nStat, 3, 25, 2));
    CHECK(RingsTransmute(16, nStat, 2, 25, 2));
    CHECK_FALSE(RingsTransmute(16, nStat, 1, 25, 2));
    CHECK(RingsTransmute(17, nStat, 1, 25, 2));
    CHECK_FALSE(RingsTransmute(17, nStat, 2, 25, 2));
    CHECK(RingsTransmute(18, nStat, 2, 25, 2));
    CHECK_FALSE(RingsTransmute(18, nStat, 0, 25, 2));
}

// Ops 19..22 are the same on GetUnitStat (base plus the ring's affixes; none gives this stat).
TEST_CASE("player3: cube input ops 19 to 22 gate on the item's total stat") {
    ITEMS_TEST_REQUIRE_TOWN();
    const int nStat = UNITSTAT_questitemdifficulty;
    CHECK(RingsTransmute(19, nStat, 1, 25, 1));
    CHECK_FALSE(RingsTransmute(19, nStat, 2, 25, 1));
    CHECK(RingsTransmute(20, nStat, 1, 25, 1));
    CHECK_FALSE(RingsTransmute(20, nStat, 0, 25, 1));
    CHECK(RingsTransmute(21, nStat, 0, 25, 1));
    CHECK_FALSE(RingsTransmute(21, nStat, 1, 25, 1));
    CHECK(RingsTransmute(22, nStat, 1, 25, 1));
    CHECK_FALSE(RingsTransmute(22, nStat, 2, 25, 1));
}

// Ops 23..26 compare GetStatBonusFromLists, total minus base: 0 for a stat set in the base list.
TEST_CASE("player3: cube input ops 23 to 26 gate on the item's stat bonus") {
    ITEMS_TEST_REQUIRE_TOWN();
    const int nStat = UNITSTAT_questitemdifficulty;
    CHECK(RingsTransmute(23, nStat, 0, 25, 2));
    CHECK_FALSE(RingsTransmute(23, nStat, 1, 25, 2));
    CHECK(RingsTransmute(24, nStat, 0, 25, 2));
    CHECK_FALSE(RingsTransmute(24, nStat, -1, 25, 2));
    CHECK(RingsTransmute(25, nStat, 2, 25, 2));
    CHECK_FALSE(RingsTransmute(25, nStat, 0, 25, 2));
    CHECK(RingsTransmute(26, nStat, 0, 25, 2));
    CHECK_FALSE(RingsTransmute(26, nStat, 2, 25, 2));
}

// Op 27 refuses an input whose file index equals the value; one refused ring leaves two of three.
TEST_CASE("player3: cube input op 27 refuses the item of a file index") {
    ITEMS_TEST_REQUIRE_TOWN();
    CHECK_FALSE(RingsTransmute(0x1b, 0, 0));
    CHECK(RingsTransmute(0x1b, 0, 0, 25, 0, nullptr, 0x7ffe));
}

// CubeGenerateOutput: a created output (type 0xfc) that stacks gets min(qty, maxstack); a key
// (misc.txt maxstack 12) asked for 5 is 5 keys, asked for 40 is 12.
TEST_CASE("player3: cube a created stackable output gets the row's quantity capped at its stack") {
    ITEMS_TEST_REQUIRE_TOWN();
    D2CubeMainTxt * pRow = RingRow();
    REQUIRE(pRow != nullptr);
    REQUIRE(pRow->pOutputItem[0].nType == 0xfc);
    for (int nQty : {5, 40}) {
        RowScope tRow(pRow);
        pRow->pOutputItem[0].nItemClassId = (uint16_t)ClassIdOf("key");
        pRow->pOutputItem[0].nQuality = QUALITY_NORMAL;
        pRow->pOutputItem[0].nQuantity = (uint8_t)nQty;
        Cube c;
        REQUIRE(c.Ok());
        for (int i = 0; i < 3; i++) {
            REQUIRE(c.Put("rin", QUALITY_MAGIC) != nullptr);
        }
        c.Transmute();
        const std::vector<D2UnitStrc *> a = c.Contents();
        REQUIRE(a.size() == 1);
        CHECK(a[0]->nClassId == ClassIdOf("key"));
        CHECK(Stat(a[0], UNITSTAT_quantity) == (nQty < 12 ? nQty : 12));
    }
}

// The Hel row with "rem" (0x20) for "uns": the socketed gems are duplicated out of the item and put
// back in the cube, identified, beside the emptied item.
TEST_CASE("player3: cube the rem output flag returns the socketed items") {
    ITEMS_TEST_REQUIRE_TOWN();
    D2CubeMainTxt * pRow = HelRow();
    REQUIRE(pRow != nullptr);
    RowScope tRow(pRow);
    pRow->pOutputItem[0].wFlagsAndUpgrade = (uint16_t)((pRow->pOutputItem[0].wFlagsAndUpgrade & ~0x10) | 0x20);
    Cube c;
    REQUIRE(c.Ok());
    D2UnitStrc * pSword = c.Put("lsd");
    REQUIRE(pSword != nullptr);
    CItems::SetSocketCount(pSword, 2);
    for (const char * sz : {"gcv", "gcr"}) {
        D2UnitStrc * pGem = GroundItem(sz);
        REQUIRE(pGem != nullptr);
        REQUIRE(PickUp(c.tHero.pPlayer, pGem));
        int32_t nResult = 0;
        REQUIRE(IMode::PutItemInItem(Town().pGame, c.tHero.pPlayer, UnitGetId(pGem), UnitGetId(pSword), &nResult, 0, 1, 1, 1) != 0);
    }
    REQUIRE(c.Put("r15") != nullptr);
    REQUIRE(c.Put("tsc") != nullptr);
    c.Transmute();
    const std::vector<D2UnitStrc *> a = c.Contents();
    REQUIRE(a.size() == 3);
    int nSwords = 0;
    int nGems = 0;
    for (D2UnitStrc * p : a) {
        if (p->nClassId == ClassIdOf("lsd")) {
            nSwords++;
            CHECK((p->pInventory ? Inv::ItemItemsInItem(p->pInventory) : 0) == 0);
        } else if (p->nClassId == ClassIdOf("gcv") || p->nClassId == ClassIdOf("gcr")) {
            nGems++;
            CHECK((CItems::GetItemDataD2ItemFlag(p) & ITEMFLAG_IDENTIFIED) != 0);
        }
    }
    CHECK(nSwords == 1);
    CHECK(nGems == 2);
}
