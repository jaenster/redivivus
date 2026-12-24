// Redivivus' own code, not recovered from any Blizzard binary.
//
// Which item may share the hands with which (D2Game ItemMode ResolveEquipConflict, used by the
// corpse re-equip, and GetAlternateBodyLoc): a bow needs its own ammunition beside it, a quiver its
// own bow, two weapons only for a Barbarian or an Assassin with two claws, and a two-hander nothing
// unless a Barbarian may hold it in one hand. Expected values come from the decompiled branches (mac
// 001c016d) and the items.txt / itemtypes.txt rows of the base items (sbw shoots bowq, aqv is bowq,
// lxb shoots xboq, cqv is xboq, 2hs is 1-or-2-handed, gix two-handed only, ktr hand-to-hand).
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

using namespace d2game_items;

namespace d2game_items2_conflict {

namespace IMode = D2Game::ITEMS::ItemMode;

struct Items {
    UNIT * p[16] = {};
    int n = 0;
    UNIT * Make(const char * szCode) {
        UNIT * pItem = NewItem(szCode);
        p[n++] = pItem;
        return pItem;
    }
    ~Items() {
        for (int i = 0; i < n; i++) {
            if (p[i]) {
                FreeItem(p[i]);
            }
        }
    }
};

// ResolveEquipConflict with the item going to eLoc beside the item in the other slot.
uint32_t Allowed(UNIT * pWielder, UNIT * pItem, UNIT * pOther, eD2BodyLocDWORD eLoc = INVBODYLOC_RARM) {
    UNIT * pConflict1 = nullptr;
    UNIT * pConflict2 = pOther;
    eD2BodyLocDWORD e = eLoc;
    return IMode::ResolveEquipConflict(pWielder, pItem, &pConflict1, &pConflict2, &e);
}

}  // namespace d2game_items2_conflict

using namespace d2game_items2_conflict;

TEST_CASE("d2game items2: GetAlternateBodyLoc pairs the hands, the rings and the swapped hands") {
    CHECK(IMode::GetAlternateBodyLoc(INVBODYLOC_RARM) == INVBODYLOC_LARM);
    CHECK(IMode::GetAlternateBodyLoc(INVBODYLOC_LARM) == INVBODYLOC_RARM);
    CHECK(IMode::GetAlternateBodyLoc(INVBODYLOC_RRING) == INVBODYLOC_LRING);
    CHECK(IMode::GetAlternateBodyLoc(INVBODYLOC_LRING) == INVBODYLOC_RRING);
    CHECK(IMode::GetAlternateBodyLoc(INVBODYLOC_RARM2) == INVBODYLOC_LARM2);
    CHECK(IMode::GetAlternateBodyLoc(INVBODYLOC_LARM2) == INVBODYLOC_RARM2);
    CHECK(IMode::GetAlternateBodyLoc(INVBODYLOC_HEAD) == 0);
    CHECK(IMode::GetAlternateBodyLoc(INVBODYLOC_TORSO) == 0);
}

TEST_CASE("d2game items2: ResolveEquipConflict refuses bad input and takes an empty other hand") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tAmazon(0, "conflict0");
    REQUIRE(tAmazon.pPlayer != nullptr);
    Items t;
    UNIT * pAxe = t.Make("hax");
    UNIT * pShield = t.Make("buc");
    REQUIRE(pAxe != nullptr);
    REQUIRE(pShield != nullptr);
    CHECK(Allowed(nullptr, pAxe, pShield) == 0);
    CHECK(Allowed(tAmazon.pPlayer, nullptr, pShield) == 0);
    // pUnit2 must be an item.
    CHECK(Allowed(tAmazon.pPlayer, tAmazon.pPlayer, pShield) == 0);
    // Neither slot taken: 1.
    CHECK(Allowed(tAmazon.pPlayer, pAxe, nullptr) == 1);
    // Both taken: 0.
    {
        UNIT * p1 = pShield;
        UNIT * p2 = pShield;
        eD2BodyLocDWORD e = INVBODYLOC_RARM;
        CHECK(IMode::ResolveEquipConflict(tAmazon.pPlayer, pAxe, &p1, &p2, &e) == 0);
    }
    // Only the first slot taken: the two swap and the body location becomes the other hand.
    {
        UNIT * p1 = pShield;
        UNIT * p2 = nullptr;
        eD2BodyLocDWORD e = INVBODYLOC_RARM;
        CHECK(IMode::ResolveEquipConflict(tAmazon.pPlayer, pAxe, &p1, &p2, &e) == 1);
        CHECK(p1 == nullptr);
        CHECK(p2 == pShield);
        CHECK(e == INVBODYLOC_LARM);
    }
    // Off the arms (a ring beside a ring) only the swap counts: allowed.
    UNIT * pRing1 = t.Make("rin");
    UNIT * pRing2 = t.Make("rin");
    REQUIRE(pRing1 != nullptr);
    REQUIRE(pRing2 != nullptr);
    CHECK(Allowed(tAmazon.pPlayer, pRing1, pRing2, INVBODYLOC_RRING) == 1);
    {
        UNIT * p1 = pRing2;
        UNIT * p2 = nullptr;
        eD2BodyLocDWORD e = INVBODYLOC_RRING;
        CHECK(IMode::ResolveEquipConflict(tAmazon.pPlayer, pRing1, &p1, &p2, &e) == 1);
        CHECK(e == INVBODYLOC_LRING);
    }
}

TEST_CASE("d2game items2: ResolveEquipConflict pairs bows with their own ammunition") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tAmazon(0, "conflict1");
    REQUIRE(tAmazon.pPlayer != nullptr);
    Items t;
    UNIT * pBow = t.Make("sbw");
    UNIT * pArrows = t.Make("aqv");
    UNIT * pXbow = t.Make("lxb");
    UNIT * pBolts = t.Make("cqv");
    UNIT * pShield = t.Make("buc");
    UNIT * pAxe = t.Make("hax");
    for (int i = 0; i < t.n; i++) {
        REQUIRE(t.p[i] != nullptr);
    }
    const eD2BodyLocDWORD aLocs[4] = {INVBODYLOC_RARM, INVBODYLOC_LARM, INVBODYLOC_RARM2, INVBODYLOC_LARM2};
    for (eD2BodyLocDWORD eLoc : aLocs) {
        CAPTURE(eLoc);
        // A bow: the other hand must hold what it shoots.
        CHECK(Allowed(tAmazon.pPlayer, pBow, pArrows, eLoc) == 1);
        CHECK(Allowed(tAmazon.pPlayer, pBow, pBolts, eLoc) == 0);
        CHECK(Allowed(tAmazon.pPlayer, pBow, pShield, eLoc) == 0);
        CHECK(Allowed(tAmazon.pPlayer, pXbow, pBolts, eLoc) == 1);
        // A quiver: the other hand must be a launcher shooting it.
        CHECK(Allowed(tAmazon.pPlayer, pArrows, pBow, eLoc) == 1);
        CHECK(Allowed(tAmazon.pPlayer, pArrows, pXbow, eLoc) == 0);
        CHECK(Allowed(tAmazon.pPlayer, pBolts, pAxe, eLoc) == 0);
        // Anything else beside a launcher or a quiver: only its ammunition or launcher.
        CHECK(Allowed(tAmazon.pPlayer, pAxe, pBow, eLoc) == 0);
        CHECK(Allowed(tAmazon.pPlayer, pShield, pArrows, eLoc) == 0);
    }
}

TEST_CASE("d2game items2: ResolveEquipConflict lets only a Barbarian or a clawed Assassin hold two weapons") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tAmazon(0, "conflict2");
    Hero tBarbarian(4, "conflict3");
    Hero tAssassin(6, "conflict4");
    REQUIRE(tAmazon.pPlayer != nullptr);
    REQUIRE(tBarbarian.pPlayer != nullptr);
    REQUIRE(tAssassin.pPlayer != nullptr);
    Items t;
    UNIT * pAxe = t.Make("hax");
    UNIT * pAxe2 = t.Make("hax");
    UNIT * pShield = t.Make("buc");
    UNIT * pShield2 = t.Make("buc");
    UNIT * pClaw = t.Make("ktr");
    UNIT * pClaw2 = t.Make("ktr");
    UNIT * pTwoHandSword = t.Make("2hs");
    UNIT * pGiantAxe = t.Make("gix");
    for (int i = 0; i < t.n; i++) {
        REQUIRE(t.p[i] != nullptr);
    }
    // A weapon and a shield either way round: allowed for anyone.
    CHECK(Allowed(tAmazon.pPlayer, pAxe, pShield) == 1);
    CHECK(Allowed(tAmazon.pPlayer, pShield, pAxe) == 1);
    // Two shields: never.
    CHECK(Allowed(tBarbarian.pPlayer, pShield, pShield2) == 0);
    // Two weapons: class 4 yes, class 6 only with two hand-to-hand weapons, others no.
    CHECK(Allowed(tAmazon.pPlayer, pAxe, pAxe2) == 0);
    CHECK(Allowed(tBarbarian.pPlayer, pAxe, pAxe2) == 1);
    CHECK(Allowed(tAssassin.pPlayer, pClaw, pClaw2) == 1);
    CHECK(Allowed(tAssassin.pPlayer, pClaw, pAxe) == 0);
    CHECK(Allowed(tAssassin.pPlayer, pAxe, pAxe2) == 0);
    // A two-hander with anything beside it: only a Barbarian, and only a 1-or-2-handed one.
    CHECK(Allowed(tAmazon.pPlayer, pTwoHandSword, pShield) == 0);
    CHECK(Allowed(tAmazon.pPlayer, pShield, pTwoHandSword) == 0);
    CHECK(Allowed(tBarbarian.pPlayer, pTwoHandSword, pAxe) == 1);
    CHECK(Allowed(tBarbarian.pPlayer, pAxe, pTwoHandSword) == 1);
    CHECK(Allowed(tBarbarian.pPlayer, pGiantAxe, pAxe) == 0);
    CHECK(Allowed(tBarbarian.pPlayer, pShield, pGiantAxe) == 0);
}
