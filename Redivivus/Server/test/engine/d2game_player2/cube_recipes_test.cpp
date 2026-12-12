// Redivivus' own code, not recovered from any Blizzard binary.
//
// Horadric Cube recipes through the transmute button (PlayerTrade ClickButton 0x18,
// sCubeMatchAndExecuteRecipe, CubeMatchInputDescriptorToCubeItems, CubeGenerateOutput): the input
// qualifiers of cubemain.txt (type codes, mag/rar/uni/low/nor, sock/nos/noe, bas, qty) and the output
// forms (a new item, usetype, useitem with rep/rch/uns/mod/exc, crafted, a forced prefix). Every
// expected value is the recipe row of cubemain.txt (1.10 to 1.14 are the same file). The three-gem,
// three-rune and rejuvenation recipes are d2game_items/cube_test.cpp's.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Common/D2Common.h"
#include "Source/D2Game/Player/PlayerTrade.h"

#include <string.h>

#include <utility>
#include <vector>

using namespace d2game_items;

namespace {

namespace Trade = D2Game::PLAYER::PlayerTrade;

constexpr int32_t kTransmute = 0x18;
constexpr int32_t kCloseCube = 0x17;

struct Cube {
    Hero tHero{0, "cuber"};
    D2UnitStrc * pCube = nullptr;
    Cube() {
        if (tHero.pPlayer) {
            SetStat(tHero.pPlayer, UNITSTAT_level, 60);
            pCube = GiveItem(tHero.pPlayer, "box", 0, 0);
        }
    }
    bool Ok() const { return pCube != nullptr; }
    // A new item auto-placed in the cube's grid.
    D2UnitStrc * Put(const char * szCode, eD2ItemQuality eQuality = QUALITY_NORMAL) {
        return GiveItem(tHero.pPlayer, szCode, 0, 0, true, eQuality, INVPAGE_CUBE);
    }
    // Opens the cube as the client's use-item does, presses transmute, closes it again.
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
    // The single item left in the cube, or null when there is not exactly one.
    D2UnitStrc * Only() {
        const std::vector<D2UnitStrc *> a = Contents();
        return a.size() == 1 ? a[0] : nullptr;
    }
};

int Filled(D2UnitStrc * pItem) {
    return pItem->pInventory ? Inv::ItemItemsInItem(pItem->pInventory) : 0;
}

// A new socketable picked up and put into pInto.
bool SocketInto(Cube & c, const char * szCode, D2UnitStrc * pInto) {
    D2UnitStrc * pGem = GroundItem(szCode);
    if (!pGem || !PickUp(c.tHero.pPlayer, pGem)) {
        FreeGround(pGem);
        return false;
    }
    int32_t nResult = 0;
    return IMode::PutItemInItem(Town().pGame, c.tHero.pPlayer, UnitGetId(pGem), UnitGetId(pInto), &nResult, 0, 1, 1, 1) != 0;
}

}  // namespace

// Row 13: "rin,mag,qty=3" -> "amu,mag"; row 14 the other way.
TEST_CASE("d2game player: cube three magic rings make a magic amulet and back") {
    ITEMS_TEST_REQUIRE_TOWN();
    {
        Cube c;
        REQUIRE(c.Ok());
        for (int i = 0; i < 3; i++) {
            REQUIRE(c.Put("rin", QUALITY_MAGIC) != nullptr);
        }
        c.Transmute();
        D2UnitStrc * pOut = c.Only();
        REQUIRE(pOut != nullptr);
        CHECK(pOut->nClassId == ClassIdOf("amu"));
        CHECK(CItems::GetItemQuality(pOut) == QUALITY_MAGIC);
    }
    {
        Cube c;
        REQUIRE(c.Ok());
        for (int i = 0; i < 3; i++) {
            REQUIRE(c.Put("amu", QUALITY_MAGIC) != nullptr);
        }
        c.Transmute();
        D2UnitStrc * pOut = c.Only();
        REQUIRE(pOut != nullptr);
        CHECK(pOut->nClassId == ClassIdOf("rin"));
        CHECK(CItems::GetItemQuality(pOut) == QUALITY_MAGIC);
    }
    // Normal-quality rings do not exist, but rare ones do: "mag" refuses them.
    {
        Cube c;
        REQUIRE(c.Ok());
        for (int i = 0; i < 3; i++) {
            REQUIRE(c.Put("rin", QUALITY_RARE) != nullptr);
        }
        c.Transmute();
        CHECK(c.Contents().size() == 3);
    }
}

// Row 11: "axe" + "knif" -> "tax,nor"; row 21: "aqv,qty=2" -> cqv; row 20: gpl + "hpot" -> yps.
TEST_CASE("d2game player: cube item-type inputs make a new normal item") {
    ITEMS_TEST_REQUIRE_TOWN();
    const char * const kRecipes[][3] = {{"hax", "dgr", "tax"}, {"aqv", "aqv", "cqv"}, {"gpl", "hp1", "yps"}};
    for (const auto & r : kRecipes) {
        INFO(r[2]);
        Cube c;
        REQUIRE(c.Ok());
        REQUIRE(c.Put(r[0]) != nullptr);
        REQUIRE(c.Put(r[1]) != nullptr);
        c.Transmute();
        D2UnitStrc * pOut = c.Only();
        REQUIRE(pOut != nullptr);
        CHECK(pOut->nClassId == ClassIdOf(r[2]));
        CHECK(CItems::GetItemQuality(pOut) == QUALITY_NORMAL);
    }
}

// Row 7: "rin,mag" + gpr + opm -> "rin,mag,pre=372" (the Garnet prefix, magicprefix.txt row 372).
TEST_CASE("d2game player: cube the garnet ring recipe forces its prefix") {
    ITEMS_TEST_REQUIRE_TOWN();
    Cube c;
    REQUIRE(c.Ok());
    D2UnitStrc * pRing = c.Put("rin", QUALITY_MAGIC);
    REQUIRE(pRing != nullptr);
    const uint32_t nOld = UnitGetId(pRing);
    REQUIRE(c.Put("gpr") != nullptr);
    REQUIRE(c.Put("opm") != nullptr);
    c.Transmute();
    D2UnitStrc * pOut = c.Only();
    REQUIRE(pOut != nullptr);
    CHECK(UnitGetId(pOut) != nOld);
    CHECK(pOut->nClassId == ClassIdOf("rin"));
    CHECK(CItems::GetItemQuality(pOut) == QUALITY_MAGIC);
    // The engine numbers affixes over one table, suffixes first; the row it names is magicprefix.txt
    // row 372, "Garnet".
    const D2MagicAffixTxt * pAffix = D2Common::DATATBLS::ItemTbls::MagicaffixesGetLine(CItems::GetMagicPrefix(pOut, 0));
    REQUIRE(pAffix != nullptr);
    CHECK(strcmp(pAffix->name, "Garnet") == 0);
}

// Row 60: "any,mag" + "gem4,qty=3" (perfect gems of any kind) -> "usetype,mag": a new magic item of
// the same base.
TEST_CASE("d2game player: cube three perfect gems reroll a magic item of the same base") {
    ITEMS_TEST_REQUIRE_TOWN();
    Cube c;
    REQUIRE(c.Ok());
    D2UnitStrc * pSword = c.Put("ssd", QUALITY_MAGIC);
    REQUIRE(pSword != nullptr);
    const uint32_t nOld = UnitGetId(pSword);
    for (const char * sz : {"gpv", "gpr", "gpb"}) {
        REQUIRE(c.Put(sz) != nullptr);
    }
    c.Transmute();
    D2UnitStrc * pOut = c.Only();
    REQUIRE(pOut != nullptr);
    CHECK(UnitGetId(pOut) != nOld);
    CHECK(pOut->nClassId == ClassIdOf("ssd"));
    CHECK(CItems::GetItemQuality(pOut) == QUALITY_MAGIC);
}

// Row 61: "any,rar" + "skz,qty=6" -> "usetype,rar".
TEST_CASE("d2game player: cube six perfect skulls reroll a rare item") {
    ITEMS_TEST_REQUIRE_TOWN();
    Cube c;
    REQUIRE(c.Ok());
    REQUIRE(c.Put("rin", QUALITY_RARE) != nullptr);
    for (int i = 0; i < 5; i++) {
        REQUIRE(c.Put("skz") != nullptr);
    }
    // Five skulls are not the recipe.
    c.Transmute();
    CHECK(c.Contents().size() == 6);
    REQUIRE(c.Put("skz") != nullptr);
    c.Transmute();
    D2UnitStrc * pOut = c.Only();
    REQUIRE(pOut != nullptr);
    CHECK(pOut->nClassId == ClassIdOf("rin"));
    CHECK(CItems::GetItemQuality(pOut) == QUALITY_RARE);
}

// Row 71: "ring,mag" + jew + r11 + gpb -> "usetype,crf" (the hit power ring), mods thorns 3..6 and
// dexterity 1..5 among them.
TEST_CASE("d2game player: cube a crafting recipe makes a crafted item with its row's mods") {
    ITEMS_TEST_REQUIRE_TOWN();
    Cube c;
    REQUIRE(c.Ok());
    REQUIRE(c.Put("rin", QUALITY_MAGIC) != nullptr);
    REQUIRE(c.Put("jew", QUALITY_MAGIC) != nullptr);
    REQUIRE(c.Put("r11") != nullptr);
    REQUIRE(c.Put("gpb") != nullptr);
    c.Transmute();
    D2UnitStrc * pOut = c.Only();
    REQUIRE(pOut != nullptr);
    CHECK(pOut->nClassId == ClassIdOf("rin"));
    CHECK(CItems::GetItemQuality(pOut) == QUALITY_CRAFTED);
    const int32_t nThorns = Stat(pOut, UNITSTAT_item_attackertakesdamage);
    CHECK(nThorns >= 3);
    CHECK(nThorns <= 6);
}

// Row 127: "weap,low" + r02 + gem0 -> "usetype,nor"; a normal weapon does not match "low".
TEST_CASE("d2game player: cube a low quality weapon becomes a normal one") {
    ITEMS_TEST_REQUIRE_TOWN();
    for (eD2ItemQuality eQuality : {QUALITY_LOW, QUALITY_NORMAL}) {
        INFO("quality " << (int)eQuality);
        Cube c;
        REQUIRE(c.Ok());
        REQUIRE(c.Put("ssd", eQuality) != nullptr);
        REQUIRE(c.Put("r02") != nullptr);
        REQUIRE(c.Put("gcv") != nullptr);
        c.Transmute();
        if (eQuality == QUALITY_LOW) {
            D2UnitStrc * pOut = c.Only();
            REQUIRE(pOut != nullptr);
            CHECK(pOut->nClassId == ClassIdOf("ssd"));
            CHECK(CItems::GetItemQuality(pOut) == QUALITY_NORMAL);
        } else {
            CHECK(c.Contents().size() == 3);
        }
    }
}

// Rows 137 and 139: "weap,noe" + r09 (+ gem0) -> "useitem,rep(,rch)": the same item at full
// durability; an ethereal weapon is refused by "noe".
TEST_CASE("d2game player: cube Ort repairs a weapon that is not ethereal") {
    ITEMS_TEST_REQUIRE_TOWN();
    for (int nForm = 0; nForm < 3; nForm++) {
        INFO("form " << nForm);
        Cube c;
        REQUIRE(c.Ok());
        D2UnitStrc * pSword = c.Put("lsd");
        REQUIRE(pSword != nullptr);
        const int32_t nMax = Stat(pSword, UNITSTAT_maxdurability);
        REQUIRE(nMax > 1);
        SetStat(pSword, UNITSTAT_durability, 1);
        if (nForm == 2) {
            CItems::EditItemDataItemFlag(pSword, ITEMFLAG_ETHEREAL, 1);
        }
        REQUIRE(c.Put("r09") != nullptr);
        if (nForm == 1) {
            REQUIRE(c.Put("gcv") != nullptr);
        }
        c.Transmute();
        if (nForm == 2) {
            CHECK(Stat(pSword, UNITSTAT_durability) == 1);
            CHECK(c.Contents().size() == 2);
        } else {
            // useitem hands back the same item as a new unit.
            D2UnitStrc * pOut = c.Only();
            REQUIRE(pOut != nullptr);
            CHECK(pOut->nClassId == ClassIdOf("lsd"));
            CHECK(Stat(pOut, UNITSTAT_durability) == nMax);
        }
    }
}

// Row 141: "any,sock" + r15 + tsc -> "useitem,uns": the gems are destroyed, the sockets stay.
TEST_CASE("d2game player: cube Hel and a town portal scroll empty an item's sockets") {
    ITEMS_TEST_REQUIRE_TOWN();
    Cube c;
    REQUIRE(c.Ok());
    D2UnitStrc * pSword = c.Put("lsd");
    REQUIRE(pSword != nullptr);
    CItems::SetSocketCount(pSword, 2);
    REQUIRE(SocketInto(c, "gcv", pSword));
    REQUIRE(SocketInto(c, "gcr", pSword));
    REQUIRE(Filled(pSword) == 2);
    REQUIRE(c.Put("r15") != nullptr);
    REQUIRE(c.Put("tsc") != nullptr);
    c.Transmute();
    D2UnitStrc * pOut = c.Only();
    REQUIRE(pOut != nullptr);
    CHECK(pOut->nClassId == ClassIdOf("lsd"));
    CHECK(Filled(pOut) == 0);
    CHECK(CItems::GetSocketsCount(pOut) == 2);
}

// Row 123: "tors,nor,nos" + r07 + r10 + gpy -> "useitem" with mod sock 1..6, clamped to items.txt
// gemsockets (quilted armor: 2). An armor that has sockets already is refused by "nos".
TEST_CASE("d2game player: cube Tal Thul and a perfect topaz socket a normal armor") {
    ITEMS_TEST_REQUIRE_TOWN();
    for (int nSockets : {0, 1}) {
        INFO("sockets before " << nSockets);
        Cube c;
        REQUIRE(c.Ok());
        D2UnitStrc * pArmor = c.Put("qui");
        REQUIRE(pArmor != nullptr);
        if (nSockets) {
            CItems::SetSocketCount(pArmor, nSockets);
        }
        for (const char * sz : {"r07", "r10", "gpy"}) {
            REQUIRE(c.Put(sz) != nullptr);
        }
        c.Transmute();
        if (nSockets) {
            CHECK(c.Contents().size() == 4);
        } else {
            D2UnitStrc * pOut = c.Only();
            REQUIRE(pOut != nullptr);
            CHECK(pOut->nClassId == ClassIdOf("qui"));
            CHECK(CItems::GetSocketsCount(pOut) >= 1);
            CHECK(CItems::GetSocketsCount(pOut) <= 2);
        }
    }
}

// Row 129: "weap,bas,uni" + r08 + r12 + gpg -> "useitem,mod,exc": a unique hand axe (items.txt hax,
// ubercode 9ha) becomes the exceptional Hatchet, still unique.
TEST_CASE("d2game player: cube a basic unique weapon is upgraded to its exceptional base") {
    ITEMS_TEST_REQUIRE_TOWN();
    // A unique spawns once per game (Drop.cpp marks fUniqueSpawn), and other cases may already have
    // made The Gnasher: start from a new game's empty marks (Server.cpp clears them) and give the
    // shared game's back afterwards.
    ::SGAMEDATA * pGame = Town().pGame;
    std::vector<uint32_t> aSpawned(pGame->fUniqueSpawn, pGame->fUniqueSpawn + 128);
    memset(pGame->fUniqueSpawn, 0, sizeof(pGame->fUniqueSpawn));
    struct Restore {
        ::SGAMEDATA * pGame;
        const std::vector<uint32_t> & a;
        ~Restore() { memcpy(pGame->fUniqueSpawn, a.data(), sizeof(pGame->fUniqueSpawn)); }
    } tRestore{pGame, aSpawned};
    Cube c;
    REQUIRE(c.Ok());
    D2UnitStrc * pAxe = c.Put("hax", QUALITY_UNIQUE);
    REQUIRE(pAxe != nullptr);
    REQUIRE(CItems::GetItemQuality(pAxe) == QUALITY_UNIQUE);
    for (const char * sz : {"r08", "r12", "gpg"}) {
        REQUIRE(c.Put(sz) != nullptr);
    }
    c.Transmute();
    D2UnitStrc * pOut = c.Only();
    REQUIRE(pOut != nullptr);
    CHECK(pOut->nClassId == ClassIdOf("9ha"));
    CHECK(CItems::GetItemQuality(pOut) == QUALITY_UNIQUE);
}

// Rows 15 and 147: "weap,sock" + "gem2,qty=3" and "weap,mag" + "gem0,qty=3" -> "usetype,mag" with
// mod sock 1..2.
TEST_CASE("d2game player: cube three gems make a magic weapon with one or two sockets") {
    ITEMS_TEST_REQUIRE_TOWN();
    struct Recipe {
        eD2ItemQuality eQuality;
        int nSockets;
        const char * aGems[3];
    };
    const Recipe aRecipes[] = {{QUALITY_NORMAL, 2, {"gsv", "gsr", "gsb"}}, {QUALITY_MAGIC, 0, {"gcv", "gcr", "gcb"}}};
    for (const Recipe & r : aRecipes) {
        INFO("quality " << (int)r.eQuality);
        Cube c;
        REQUIRE(c.Ok());
        D2UnitStrc * pSword = c.Put("lsd", r.eQuality);
        REQUIRE(pSword != nullptr);
        if (r.nSockets) {
            CItems::SetSocketCount(pSword, r.nSockets);
        }
        for (const char * sz : r.aGems) {
            REQUIRE(c.Put(sz) != nullptr);
        }
        c.Transmute();
        D2UnitStrc * pOut = c.Only();
        REQUIRE(pOut != nullptr);
        CHECK(pOut->nClassId == ClassIdOf("lsd"));
        CHECK(CItems::GetItemQuality(pOut) == QUALITY_MAGIC);
        CHECK(CItems::GetSocketsCount(pOut) >= 1);
        CHECK(CItems::GetSocketsCount(pOut) <= 2);
    }
}

// Row 64: "fhl,mag,upg" + jew + r06 + gpb: an unrelated mix of the same item count matches nothing,
// and the items stay.
TEST_CASE("d2game player: cube an item mix that is no recipe changes nothing") {
    ITEMS_TEST_REQUIRE_TOWN();
    Cube c;
    REQUIRE(c.Ok());
    const char * const kCodes[] = {"cap", "r06", "gpb", "hp1"};
    for (const char * sz : kCodes) {
        REQUIRE(c.Put(sz, QUALITY_NORMAL) != nullptr);
    }
    c.Transmute();
    const std::vector<D2UnitStrc *> a = c.Contents();
    REQUIRE(a.size() == 4);
    int nFound = 0;
    for (D2UnitStrc * p : a) {
        for (const char * sz : kCodes) {
            nFound += p->nClassId == ClassIdOf(sz) ? 1 : 0;
        }
    }
    CHECK(nFound == 4);
}

// Rows 0 and 1 (op 28): msf + vip -> hst, the Horadric Staff; qf1 + qhr + qey + qbr -> qf2, Khalim's
// Will. Quest items of the game's difficulty pass the questdiffcheck.
TEST_CASE("d2game player: cube the quest recipes make the Horadric Staff and Khalim's Will") {
    ITEMS_TEST_REQUIRE_TOWN();
    struct Recipe {
        const char * aIn[4];
        int nIn;
        const char * szOut;
    };
    const Recipe aRecipes[] = {{{"msf", "vip"}, 2, "hst"}, {{"qf1", "qhr", "qey", "qbr"}, 4, "qf2"}};
    for (const Recipe & r : aRecipes) {
        INFO(r.szOut);
        Cube c;
        REQUIRE(c.Ok());
        for (int i = 0; i < r.nIn; i++) {
            REQUIRE(c.Put(r.aIn[i]) != nullptr);
        }
        c.Transmute();
        D2UnitStrc * pOut = c.Only();
        REQUIRE(pOut != nullptr);
        CHECK(pOut->nClassId == ClassIdOf(r.szOut));
    }
}

// Row 19: kri + gemd + staf + belt -> "pole,mag,pre=191": a random item of type pole (ItemSelectRandom-
// ItemClassByType), magic, with the Savage prefix (magicprefix.txt row 191).
TEST_CASE("d2game player: cube an item-type output picks a random polearm") {
    ITEMS_TEST_REQUIRE_TOWN();
    Cube c;
    REQUIRE(c.Ok());
    for (const char * sz : {"kri", "gsw", "sst", "lbl"}) {
        REQUIRE(c.Put(sz) != nullptr);
    }
    c.Transmute();
    D2UnitStrc * pOut = c.Only();
    REQUIRE(pOut != nullptr);
    CHECK(CItems::ITEMSIsA(pOut, ITEMTYPE_Polearm) != 0);
    CHECK(CItems::GetItemQuality(pOut) == QUALITY_MAGIC);
    const D2MagicAffixTxt * pAffix = D2Common::DATATBLS::ItemTbls::MagicaffixesGetLine(CItems::GetMagicPrefix(pOut, 0));
    REQUIRE(pAffix != nullptr);
    CHECK(strcmp(pAffix->name, "Savage") == 0);
}
