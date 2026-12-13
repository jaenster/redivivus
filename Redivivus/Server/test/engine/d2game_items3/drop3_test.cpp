// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Game Drop: wear on use (ReduceDurability, 0x00559e30) for armour, weapons and throwing weapons,
// the forced magic affixes of a charm, and items made in a classic game (pGame->bExpansion and
// wItemFormat 0): version-0 items take the classic type fixups and the classic unique pick.
#include "Redivivus/Server/test/engine/d2game_items3/items3_fixture.h"

#include "Source/D2Common/DataTbls/ItemTbls.h"

using namespace d2game_items3;
namespace CItems = D2Common::ITEMS::Items;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace StatsEx = D2Common::Stats::StatsEx;
namespace Drop = D2Game::ITEMS::Items::Drop;

namespace {

int32_t Stat(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return StatsEx::GetUnitStat(pUnit, eStat, 0);
}

void SetStat(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue) {
    StatsEx::SetUnitStat(pUnit, eStat, nValue, 0);
}

bool Broken(D2UnitStrc * pItem) {
    return CItems::CheckItemFlag(pItem, ITEMFLAG_BROKEN, __LINE__, (char *)__FILE__) != 0;
}

// The shared game as a classic game for the scope's lifetime: no expansion, item format 0.
struct ClassicGame {
    ::SGAMEDATA * pGame;
    int32_t bSavedExpansion;
    uint16_t wSavedFormat;
    explicit ClassicGame(::SGAMEDATA * p) : pGame(p), bSavedExpansion(p->bExpansion), wSavedFormat(p->wItemFormat) {
        pGame->bExpansion = 0;
        pGame->wItemFormat = 0;
    }
    ~ClassicGame() {
        pGame->bExpansion = bSavedExpansion;
        pGame->wItemFormat = wSavedFormat;
    }
};

// ReduceDurability calls until the item's durability or quantity changes; the number of calls.
int RollUntilChanged(::SGAMEDATA * pGame, D2UnitStrc * pUnit, D2UnitStrc * pItem, int nLimit = 4000) {
    const int32_t nDur = Stat(pItem, UNITSTAT_durability);
    const int32_t nQty = Stat(pItem, UNITSTAT_quantity);
    for (int i = 1; i <= nLimit; i++) {
        Drop::ReduceDurability(pGame, pUnit, pItem);
        if (Stat(pItem, UNITSTAT_durability) != nDur || Stat(pItem, UNITSTAT_quantity) != nQty || Broken(pItem)) {
            return i;
        }
    }
    return -1;
}

D2UnitStrc * Make(const char * szCode, eD2ItemQuality eQuality, int nSeed) {
    const int32_t nClassId = d2game_items::ClassIdOf(szCode);
    if (nClassId < 0) {
        return nullptr;
    }
    return Drop::CreateFromTemplate(nullptr, nClassId, d2game_items::Town().pGame, 0, eQuality, FALSE, FALSE, 30, 1,
                                    0x5100 + nSeed * 7919, 0x6200 + nSeed * 104729);
}

}  // namespace

TEST_CASE("d2game items3: armour wears at 10 in 100 hits, weapons at 4, from the owner's seed") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I3Wear");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pAxe = Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_R_ARM);
    REQUIRE(pAxe != nullptr);
    D2UnitStrc * pCap = d2game_items::NewItem("cap");
    REQUIRE(pCap != nullptr);
    D2Common::Seed::InitSeedParam666(&pUnit->sSeed, 0x1234567);

    // 0x00559e30: the owner's seed against 4 (a weapon) or 10 (armour, a throwing weapon in the
    // expansion); a hit takes exactly one point. 3000 rolls each: about 120 and 300.
    const int kRolls = 3000;
    int nAxeHits = 0;
    int nCapHits = 0;
    const int32_t nAxeMax = StatsEx::GetMaxDurabilityFromUnit(pAxe);
    const int32_t nCapMax = StatsEx::GetMaxDurabilityFromUnit(pCap);
    REQUIRE(nAxeMax > 1);
    REQUIRE(nCapMax > 1);
    for (int i = 0; i < kRolls; i++) {
        SetStat(pAxe, UNITSTAT_durability, nAxeMax);
        Drop::ReduceDurability(pGame, pUnit, pAxe);
        const int32_t nAxe = Stat(pAxe, UNITSTAT_durability);
        CHECK((nAxe == nAxeMax || nAxe == nAxeMax - 1));
        nAxeHits += nAxe != nAxeMax ? 1 : 0;
        SetStat(pCap, UNITSTAT_durability, nCapMax);
        Drop::ReduceDurability(pGame, pUnit, pCap);
        const int32_t nCap = Stat(pCap, UNITSTAT_durability);
        CHECK((nCap == nCapMax || nCap == nCapMax - 1));
        nCapHits += nCap != nCapMax ? 1 : 0;
    }
    CHECK(nAxeHits > kRolls * 2 / 100);
    CHECK(nAxeHits < kRolls * 6 / 100);
    CHECK(nCapHits > kRolls * 7 / 100);
    CHECK(nCapHits < kRolls * 13 / 100);

    // A ring is neither: nothing happens.
    D2UnitStrc * pRing = d2game_items::NewItem("rin");
    REQUIRE(pRing != nullptr);
    CHECK(RollUntilChanged(pGame, pUnit, pRing, 300) == -1);
    d2game_items::FreeItem(pRing);

    // Armour at its last point breaks (BreakItem: broken flag, durability 0).
    SetStat(pCap, UNITSTAT_durability, 1);
    CHECK(RollUntilChanged(pGame, pUnit, pCap) > 0);
    CHECK(Broken(pCap));
    CHECK(Stat(pCap, UNITSTAT_durability) == 0);
    d2game_items::FreeItem(pCap);

    // A weapon at its last point is not broken here: durability and quantity go to 0.
    SetStat(pAxe, UNITSTAT_durability, 1);
    CHECK(RollUntilChanged(pGame, pUnit, pAxe) > 0);
    CHECK_FALSE(Broken(pAxe));
    CHECK(Stat(pAxe, UNITSTAT_durability) == 0);
    CHECK(Stat(pAxe, UNITSTAT_quantity) == 0);
    SetStat(pAxe, UNITSTAT_durability, nAxeMax);
}

TEST_CASE("d2game items3: a throwing weapon at its last point gives up one of its stack instead") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "I3Throw");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    // The amazon's starting javelins (CharStats.txt), throwable and stackable, in the right hand.
    D2UnitStrc * pJav = Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_R_ARM);
    REQUIRE(pJav != nullptr);
    REQUIRE(CItems::GetTxtItemTypesThrowable(pJav));
    REQUIRE(CItems::IsStackable(pJav));
    const int32_t nMax = StatsEx::GetMaxDurabilityFromUnit(pJav);
    REQUIRE(nMax > 0);
    D2Common::Seed::InitSeedParam666(&pUnit->sSeed, 0x7654321);

    // Quantity 5 at durability 1: one fewer in the stack and the durability back to the maximum.
    SetStat(pJav, UNITSTAT_quantity, 5);
    SetStat(pJav, UNITSTAT_durability, 1);
    CHECK(RollUntilChanged(pGame, pUnit, pJav) > 0);
    CHECK(Stat(pJav, UNITSTAT_quantity) == 4);
    CHECK(Stat(pJav, UNITSTAT_durability) == nMax);
    // The last one: durability and quantity 0.
    SetStat(pJav, UNITSTAT_quantity, 1);
    SetStat(pJav, UNITSTAT_durability, 1);
    CHECK(RollUntilChanged(pGame, pUnit, pJav) > 0);
    CHECK(Stat(pJav, UNITSTAT_quantity) == 0);
    CHECK(Stat(pJav, UNITSTAT_durability) == 0);
    CHECK_FALSE(Broken(pJav));
    // A classic game never wears a throwing weapon (the bExpansion test returns first).
    {
        ClassicGame tClassic(pGame);
        SetStat(pJav, UNITSTAT_quantity, 5);
        SetStat(pJav, UNITSTAT_durability, 1);
        CHECK(RollUntilChanged(pGame, pUnit, pJav, 400) == -1);
    }
}

TEST_CASE("d2game items3: a normal charm is given a magic affix") {
    ITEMS_TEST_REQUIRE_TOWN();
    // sApplySpecialTypePropertiesExp: a charm always takes sRollForcedMagicAffix, which rolls a
    // prefix or a suffix (halting if neither).
    for (const char * szCode : {"cm1", "cm2", "cm3"}) {
        for (int nSeed = 0; nSeed < 4; nSeed++) {
            CAPTURE(szCode);
            CAPTURE(nSeed);
            D2UnitStrc * pCharm = Make(szCode, QUALITY_NORMAL, nSeed);
            REQUIRE(pCharm != nullptr);
            CHECK(CItems::ITEMSIsA(pCharm, ITEMTYPE_Charm));
            CHECK((CItems::GetMagicPrefix(pCharm, 0) != 0 || CItems::GetMagicSuffix(pCharm, 0) != 0));
            d2game_items::FreeItem(pCharm);
        }
    }
}

TEST_CASE("d2game items3: a classic game makes version-0 items and refuses expansion bases") {
    ITEMS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = d2game_items::Town().pGame;
    ClassicGame tClassic(pGame);
    // CreateItemInstance: a base with items.txt version 100 (a charm, a rune) has no classic item.
    CHECK(Make("cm1", QUALITY_NORMAL, 0) == nullptr);
    CHECK(Make("r01", QUALITY_NORMAL, 0) == nullptr);

    // sApplySpecialTypeProperties: scrolls and tomes take their books.txt row as the magic suffix
    // (row 0 the town portal, row 1 identify).
    const char * aCodes[4] = {"tsc", "tbk", "isc", "ibk"};
    const int aRows[4] = {0, 0, 1, 1};
    for (int i = 0; i < 4; i++) {
        CAPTURE(aCodes[i]);
        D2UnitStrc * pItem = Make(aCodes[i], QUALITY_NORMAL, i);
        REQUIRE(pItem != nullptr);
        CHECK(CItems::GetItemDataItemVersion(pItem) == 0);
        CHECK(CItems::GetMagicSuffix(pItem, 0) == aRows[i]);
        d2game_items::FreeItem(pItem);
    }

    // A classic weapon: version 0 and one of the qualities RollItemQuality can give.
    for (int nSeed = 0; nSeed < 8; nSeed++) {
        D2UnitStrc * pAxe = Make("hax", QUALITY_INVALID, nSeed);
        REQUIRE(pAxe != nullptr);
        CHECK(CItems::GetItemDataItemVersion(pAxe) == 0);
        const int nQuality = CItems::GetItemQuality(pAxe);
        CHECK(nQuality >= QUALITY_LOW);
        CHECK(nQuality <= QUALITY_UNIQUE);
        d2game_items::FreeItem(pAxe);
    }
}

TEST_CASE("d2game items3: a classic unique hand axe is The Gnasher, uniqueitems.txt row 0") {
    ITEMS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = d2game_items::Town().pGame;
    // RollUniqueItem's classic pick: the first enabled version-0 row of the base whose bit in
    // pGame->fUniqueSpawn is clear. The Gnasher (row 0, hax) has bit 0 of word 0; the case clears it
    // and puts the word back.
    REQUIRE(D2Common::DATATBLS::ItemTbls::InvGetUniqueItemsTxtLine(0) != nullptr);
    const uint32_t nSaved = pGame->fUniqueSpawn[0];
    pGame->fUniqueSpawn[0] &= ~1u;
    {
        ClassicGame tClassic(pGame);
        D2UnitStrc * pAxe = Make("hax", QUALITY_UNIQUE, 3);
        REQUIRE(pAxe != nullptr);
        CHECK(CItems::GetItemQuality(pAxe) == QUALITY_UNIQUE);
        CHECK(CItems::GetItemDataFileIndex(pAxe) == 0);
        d2game_items::FreeItem(pAxe);
    }
    pGame->fUniqueSpawn[0] = nSaved;
}
