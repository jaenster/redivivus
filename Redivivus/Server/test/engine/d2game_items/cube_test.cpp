// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Horadric Cube and the stash on the server (D2Game PlayerTrade, ItemMode): opening the cube,
// transmuting by cubemain.txt recipes, and moving gold between the pack and the stash within the
// level x 10000 and 2500000 limits (D2Common GetInventoryGoldLimit, GetStashGoldLimit).
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Game/D2ObjectOperateFnArg.h"
#include "Source/D2Game/Player/PlayerTrade.h"

using namespace d2game_items;

namespace {

namespace Trade = D2Game::PLAYER::PlayerTrade;

// The cube in the pack at (0,0), opened the way the client uses it: the 0x20 use-item handler's
// server half (SpecialItemsBonuses) dispatches the cube's item spell, which sets the player's
// interaction to the cube.
// The player is busy while the cube is open (no ground pick-ups), so items go in before it opens.
D2UnitStrc * GiveCube(D2UnitStrc * pPlayer) {
    return GiveItem(pPlayer, "box", 0, 0);
}

void Open(D2UnitStrc * pPlayer, D2UnitStrc * pCube) {
    BOOL bResult = 0;
    IMode::SpecialItemsBonuses(Town().pGame, pPlayer, UnitGetId(pCube), GridX(pPlayer), GridY(pPlayer), &bResult);
}

D2UnitStrc * OpenCube(D2UnitStrc * pPlayer) {
    D2UnitStrc * pCube = GiveCube(pPlayer);
    if (pCube) {
        Open(pPlayer, pCube);
    }
    return pCube;
}

// A new item put into the cube's grid at (x, y).
D2UnitStrc * IntoCube(D2UnitStrc * pPlayer, const char * szCode, int nX, int nY) {
    return GiveItem(pPlayer, szCode, nX, nY, false, QUALITY_NORMAL, INVPAGE_CUBE);
}

int CountInCube(D2UnitStrc * pPlayer, int32_t nClassId) {
    int n = 0;
    for (D2UnitStrc * pItem = Inv::GetFirstItem(InvOf(pPlayer)); pItem; pItem = Inv::GetNextItem(pItem)) {
        if (CItems::GetContainingInventoryPage(pItem) == INVPAGE_CUBE && (nClassId < 0 || pItem->nClassId == nClassId)) {
            n++;
        }
    }
    return n;
}

// The stash object (objects.txt row 0x10b) beside the spawn point.
struct Stash {
    D2UnitStrc * pStash = nullptr;
    Stash() {
        Where & w = Town();
        pStash = SUnit::CreateUnit(UNIT_OBJECT, 0x10b, w.nX + 3, w.nY + 3, w.pGame, w.pRoom, 1, 0, 0);
    }
    ~Stash() {
        if (pStash) {
            SUnit::FreeServerUnit(Town().pGame, pStash);
        }
    }
    // The player operates it, as the object dispatcher calls the stash's operate function.
    void Open(D2UnitStrc * pPlayer) {
        D2ObjectOperateFnArg tArg;
        memset(&tArg, 0, sizeof(tArg));
        tArg.sArg.pGame = Town().pGame;
        tArg.sArg.pVictim = pStash;
        tArg.pAttacker = pPlayer;
        tArg.nObjectClassId = 0x10b;
        Trade::OperateFuncOpenStash(&tArg);
    }
};

}  // namespace

TEST_CASE("d2game items: using the cube opens it as the player's interaction") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    D2UnitStrc * pCube = OpenCube(tHero.pPlayer);
    REQUIRE(pCube != nullptr);
    eD2UnitType eType = NUM_UNITTYPE;
    uint32_t nGuid = 0;
    REQUIRE(SUnit::GetInteractInfo(tHero.pPlayer, &eType, &nGuid));
    CHECK(eType == UNIT_ITEM);
    CHECK(nGuid == UnitGetId(pCube));
    // Button 0x17 closes it.
    CHECK(Trade::ClickButton(Town().pGame, tHero.pPlayer, 0x17, 0) == SERVERSTATUS_OK);
    CHECK_FALSE(SUnit::GetInteractInfo(tHero.pPlayer, &eType, &nGuid));
}

TEST_CASE("d2game items: the cube's grid is 3 x 4 and takes items by their items.txt size") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    REQUIRE(GiveCube(tHero.pPlayer) != nullptr);
    // inventory.txt: the expansion cube grid is 3 wide and 4 high.
    D2UnitStrc * pAxe = IntoCube(tHero.pPlayer, "hax", 2, 1);  // 1x3
    REQUIRE(pAxe != nullptr);
    CHECK(CItems::GetContainingInventoryPage(pAxe) == INVPAGE_CUBE);
    CHECK(IntoCube(tHero.pPlayer, "hax", 0, 2) == nullptr);   // rows 2..4: past the bottom
    CHECK(IntoCube(tHero.pPlayer, "cap", 2, 0) == nullptr);   // 2 wide from column 2
    CHECK(IntoCube(tHero.pPlayer, "cap", 0, 0) != nullptr);
    CHECK(CountInCube(tHero.pPlayer, -1) == 2);
}

TEST_CASE("d2game items: three chipped gems of a kind transmute into the flawed gem") {
    ITEMS_TEST_REQUIRE_TOWN();
    // cubemain.txt: "3 Chipped Amethysts -> Flawed Amethyst", and the same for each gem kind.
    const char * const kPairs[][2] = {{"gcv", "gfv"}, {"gcr", "gfr"}, {"gcy", "gfy"}, {"skc", "skf"}};
    for (const auto & tPair : kPairs) {
        INFO(tPair[0]);
        Hero tHero(0);
        SetStat(tHero.pPlayer, UNITSTAT_level, 30);
        D2UnitStrc * pCube = GiveCube(tHero.pPlayer);
        REQUIRE(pCube != nullptr);
        REQUIRE(IntoCube(tHero.pPlayer, tPair[0], 0, 0) != nullptr);
        REQUIRE(IntoCube(tHero.pPlayer, tPair[0], 1, 0) != nullptr);
        // Two are not a recipe: the transmute leaves them.
        Open(tHero.pPlayer, pCube);
        CHECK(Trade::ClickButton(Town().pGame, tHero.pPlayer, 0x18, 0) == SERVERSTATUS_OK);
        CHECK(CountInCube(tHero.pPlayer, ClassIdOf(tPair[0])) == 2);
        CHECK(CountInCube(tHero.pPlayer, ClassIdOf(tPair[1])) == 0);
        Trade::ClickButton(Town().pGame, tHero.pPlayer, 0x17, 0);
        REQUIRE(IntoCube(tHero.pPlayer, tPair[0], 2, 0) != nullptr);
        Open(tHero.pPlayer, pCube);
        CHECK(Trade::ClickButton(Town().pGame, tHero.pPlayer, 0x18, 0) == SERVERSTATUS_OK);
        CHECK(CountInCube(tHero.pPlayer, ClassIdOf(tPair[0])) == 0);
        CHECK(CountInCube(tHero.pPlayer, ClassIdOf(tPair[1])) == 1);
        CHECK(CountInCube(tHero.pPlayer, -1) == 1);
    }
}

TEST_CASE("d2game items: three runes of a kind transmute into the next rune") {
    ITEMS_TEST_REQUIRE_TOWN();
    // cubemain.txt: 3 El -> Eld, 3 Eld -> Tir, 3 Tir -> Nef (the 1.10 rune upgrades, no gem needed).
    const char * const kPairs[][2] = {{"r01", "r02"}, {"r02", "r03"}, {"r03", "r04"}};
    for (const auto & tPair : kPairs) {
        INFO(tPair[0]);
        Hero tHero(0);
        SetStat(tHero.pPlayer, UNITSTAT_level, 30);
        D2UnitStrc * pCube = GiveCube(tHero.pPlayer);
        REQUIRE(pCube != nullptr);
        for (int i = 0; i < 3; i++) {
            REQUIRE(IntoCube(tHero.pPlayer, tPair[0], i, 0) != nullptr);
        }
        Open(tHero.pPlayer, pCube);
        Trade::ClickButton(Town().pGame, tHero.pPlayer, 0x18, 0);
        CHECK(CountInCube(tHero.pPlayer, ClassIdOf(tPair[1])) == 1);
        CHECK(CountInCube(tHero.pPlayer, -1) == 1);
    }
}

TEST_CASE("d2game items: three healing and three mana potions with a chipped gem make a rejuvenation") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    SetStat(tHero.pPlayer, UNITSTAT_level, 30);
    D2UnitStrc * pCube = GiveCube(tHero.pPlayer);
    REQUIRE(pCube != nullptr);
    // cubemain.txt: "hpot,qty=3" + "mpot,qty=3" + "gem0" -> rvs (Rejuvenation Potion).
    for (int i = 0; i < 3; i++) {
        REQUIRE(IntoCube(tHero.pPlayer, "hp1", i, 0) != nullptr);
        REQUIRE(IntoCube(tHero.pPlayer, "mp1", i, 1) != nullptr);
    }
    REQUIRE(IntoCube(tHero.pPlayer, "gcb", 0, 2) != nullptr);
    Open(tHero.pPlayer, pCube);
    Trade::ClickButton(Town().pGame, tHero.pPlayer, 0x18, 0);
    CHECK(CountInCube(tHero.pPlayer, ClassIdOf("rvs")) == 1);
    CHECK(CountInCube(tHero.pPlayer, -1) == 1);
}

TEST_CASE("d2game items: transmuting with the cube closed does nothing") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    REQUIRE(GiveCube(tHero.pPlayer) != nullptr);
    for (int i = 0; i < 3; i++) {
        REQUIRE(IntoCube(tHero.pPlayer, "gcv", i, 0) != nullptr);
    }
    // No interaction: ClickButton only answers the client (trade request 0xc).
    Trade::ClickButton(Town().pGame, tHero.pPlayer, 0x18, 0);
    CHECK(CountInCube(tHero.pPlayer, ClassIdOf("gcv")) == 3);
    CHECK(CountInCube(tHero.pPlayer, ClassIdOf("gfv")) == 0);
}

TEST_CASE("d2game items: gold moves between pack and stash within both limits") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    SetStat(tHero.pPlayer, UNITSTAT_level, 10);  // pack limit 10 x 10000
    SetStat(tHero.pPlayer, UNITSTAT_gold, 60000);
    Stash tStash;
    REQUIRE(tStash.pStash != nullptr);
    tStash.Open(tHero.pPlayer);
    eD2UnitType eType = NUM_UNITTYPE;
    uint32_t nGuid = 0;
    REQUIRE(SUnit::GetInteractInfo(tHero.pPlayer, &eType, &nGuid));
    CHECK(eType == UNIT_OBJECT);
    // 0x14 deposits.
    Trade::ClickButton(Town().pGame, tHero.pPlayer, 0x14, 25000);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 35000);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_goldbank) == 25000);
    // More than carried: nothing moves.
    Trade::ClickButton(Town().pGame, tHero.pPlayer, 0x14, 35001);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 35000);
    // 0x13 withdraws.
    Trade::ClickButton(Town().pGame, tHero.pPlayer, 0x13, 5000);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 40000);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_goldbank) == 20000);
    // A withdrawal past the pack limit (100000) is refused whole.
    SetStat(tHero.pPlayer, UNITSTAT_goldbank, 90000);
    Trade::ClickButton(Town().pGame, tHero.pPlayer, 0x13, 70000);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 40000);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_goldbank) == 90000);
    // A deposit past the stash limit (2500000) fills the stash to the limit.
    SetStat(tHero.pPlayer, UNITSTAT_goldbank, 2500000 - 1000);
    Trade::ClickButton(Town().pGame, tHero.pPlayer, 0x14, 5000);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_goldbank) == 2500000);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 39000);
    // 0x12 closes the stash.
    Trade::ClickButton(Town().pGame, tHero.pPlayer, 0x12, 0);
    CHECK_FALSE(SUnit::GetInteractInfo(tHero.pPlayer, &eType, &nGuid));
}

TEST_CASE("d2game items: an item placed in the stash grid stays on the stash page") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    // inventory.txt: the expansion stash is 6 wide and 8 high.
    const D2ItemsTxt * pSword = ItemsTxt("lsd");
    D2UnitStrc * pItem = GiveItem(tHero.pPlayer, "lsd", 6 - pSword->bInvWidth, 8 - pSword->bInvHeight, false,
                                  QUALITY_NORMAL, INVPAGE_STASH);
    REQUIRE(pItem != nullptr);
    CHECK(CItems::GetContainingInventoryPage(pItem) == INVPAGE_STASH);
    CHECK(GridX(pItem) == 6 - pSword->bInvWidth);
    CHECK(GridY(pItem) == 8 - pSword->bInvHeight);
    const D2ItemsTxt * pTxt = ItemsTxt("cap");
    CHECK(GiveItem(tHero.pPlayer, "cap", 6 - pTxt->bInvWidth + 1, 0, false, QUALITY_NORMAL, INVPAGE_STASH) == nullptr);
    CHECK(GiveItem(tHero.pPlayer, "cap", 0, 8 - pTxt->bInvHeight + 1, false, QUALITY_NORMAL, INVPAGE_STASH) == nullptr);
    CHECK(GiveItem(tHero.pPlayer, "cap", 0, 8 - pTxt->bInvHeight, false, QUALITY_NORMAL, INVPAGE_STASH) != nullptr);
}
