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
    D2UnitStrc * p[16] = {};
    int n = 0;
    D2UnitStrc * Make(const char * szCode) {
        D2UnitStrc * pItem = NewItem(szCode);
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
uint32_t Allowed(D2UnitStrc * pWielder, D2UnitStrc * pItem, D2UnitStrc * pOther, eD2BodyLocDWORD eLoc = BODYLOC_R_ARM) {
    D2UnitStrc * pConflict1 = nullptr;
    D2UnitStrc * pConflict2 = pOther;
    eD2BodyLocDWORD e = eLoc;
    return IMode::ResolveEquipConflict(pWielder, pItem, &pConflict1, &pConflict2, &e);
}

}  // namespace d2game_items2_conflict

using namespace d2game_items2_conflict;

TEST_CASE("d2game items2: GetAlternateBodyLoc pairs the hands, the rings and the swapped hands") {
    CHECK(IMode::GetAlternateBodyLoc(BODYLOC_R_ARM) == BODYLOC_L_ARM);
    CHECK(IMode::GetAlternateBodyLoc(BODYLOC_L_ARM) == BODYLOC_R_ARM);
    CHECK(IMode::GetAlternateBodyLoc(BODYLOC_R_RING) == BODYLOC_L_RING);
    CHECK(IMode::GetAlternateBodyLoc(BODYLOC_L_RING) == BODYLOC_R_RING);
    CHECK(IMode::GetAlternateBodyLoc(BODYLOC_SWAPPED_R_ARM) == BODYLOC_SWAPPED_L_ARM);
    CHECK(IMode::GetAlternateBodyLoc(BODYLOC_SWAPPED_L_ARM) == BODYLOC_SWAPPED_R_ARM);
    CHECK(IMode::GetAlternateBodyLoc(BODYLOC_HEAD) == 0);
    CHECK(IMode::GetAlternateBodyLoc(BODYLOC_TORSO) == 0);
}

TEST_CASE("d2game items2: ResolveEquipConflict refuses bad input and takes an empty other hand") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tAmazon(0, "conflict0");
    REQUIRE(tAmazon.pPlayer != nullptr);
    Items t;
    D2UnitStrc * pAxe = t.Make("hax");
    D2UnitStrc * pShield = t.Make("buc");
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
        D2UnitStrc * p1 = pShield;
        D2UnitStrc * p2 = pShield;
        eD2BodyLocDWORD e = BODYLOC_R_ARM;
        CHECK(IMode::ResolveEquipConflict(tAmazon.pPlayer, pAxe, &p1, &p2, &e) == 0);
    }
    // Only the first slot taken: the two swap and the body location becomes the other hand.
    {
        D2UnitStrc * p1 = pShield;
        D2UnitStrc * p2 = nullptr;
        eD2BodyLocDWORD e = BODYLOC_R_ARM;
        CHECK(IMode::ResolveEquipConflict(tAmazon.pPlayer, pAxe, &p1, &p2, &e) == 1);
        CHECK(p1 == nullptr);
        CHECK(p2 == pShield);
        CHECK(e == BODYLOC_L_ARM);
    }
    // Off the arms (a ring beside a ring) only the swap counts: allowed.
    D2UnitStrc * pRing1 = t.Make("rin");
    D2UnitStrc * pRing2 = t.Make("rin");
    REQUIRE(pRing1 != nullptr);
    REQUIRE(pRing2 != nullptr);
    CHECK(Allowed(tAmazon.pPlayer, pRing1, pRing2, BODYLOC_R_RING) == 1);
    {
        D2UnitStrc * p1 = pRing2;
        D2UnitStrc * p2 = nullptr;
        eD2BodyLocDWORD e = BODYLOC_R_RING;
        CHECK(IMode::ResolveEquipConflict(tAmazon.pPlayer, pRing1, &p1, &p2, &e) == 1);
        CHECK(e == BODYLOC_L_RING);
    }
}

TEST_CASE("d2game items2: ResolveEquipConflict pairs bows with their own ammunition") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tAmazon(0, "conflict1");
    REQUIRE(tAmazon.pPlayer != nullptr);
    Items t;
    D2UnitStrc * pBow = t.Make("sbw");
    D2UnitStrc * pArrows = t.Make("aqv");
    D2UnitStrc * pXbow = t.Make("lxb");
    D2UnitStrc * pBolts = t.Make("cqv");
    D2UnitStrc * pShield = t.Make("buc");
    D2UnitStrc * pAxe = t.Make("hax");
    for (int i = 0; i < t.n; i++) {
        REQUIRE(t.p[i] != nullptr);
    }
    const eD2BodyLocDWORD aLocs[4] = {BODYLOC_R_ARM, BODYLOC_L_ARM, BODYLOC_SWAPPED_R_ARM, BODYLOC_SWAPPED_L_ARM};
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
    D2UnitStrc * pAxe = t.Make("hax");
    D2UnitStrc * pAxe2 = t.Make("hax");
    D2UnitStrc * pShield = t.Make("buc");
    D2UnitStrc * pShield2 = t.Make("buc");
    D2UnitStrc * pClaw = t.Make("ktr");
    D2UnitStrc * pClaw2 = t.Make("ktr");
    D2UnitStrc * pTwoHandSword = t.Make("2hs");
    D2UnitStrc * pGiantAxe = t.Make("gix");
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
