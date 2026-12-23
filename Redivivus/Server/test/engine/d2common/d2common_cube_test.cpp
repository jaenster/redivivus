// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's cube recipe table (Txt/Cube.cpp): the cubemain.txt input and output field parsers
// on records of the case's own (wildcards, portals, quality and flag keywords, item codes, item
// types, unique and set names), the stat linker, and the loaded table's well-known recipes (the
// Cow, Pandemonium and Finale portals, the rune and gem upgrades). The parsers' keyword cases are
// pure; code and name lookups and the table need the tables.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/Txt/Cube.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Items/Items.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace Cube = D2Common::Txt::Cube;
namespace ItemTbls = D2Common::DATATBLS::ItemTbls;

namespace {

D2DataTableTxtStrc * Data() {
    return D2Common::ITEMS::Items::sgptDataTable;
}

// A name link GetLinkNodeIndex can search without halting: one with records has its node tree.
bool LinkSearchable(D2TxtLinkStrc * pLink) {
    return pLink && (pLink->nRecords == 0 || pLink->pStrTbl);
}

uint32_t Code(const char * sz) {
    uint32_t n = 0;
    memcpy(&n, sz, sizeof(n));
    return n;
}

// The items.txt code of an item class, as a fourcc.
uint32_t ItemCode(int nClass) {
    D2ItemsTxt * pItem = ItemTbls::ItemsGetLine(nClass);
    return pItem ? (uint32_t)pItem->dwCode : 0;
}

uint32_t ItemTypeCode(int nType) {
    if (nType < 0 || nType >= Data()->nTxtItemTypesSize) {
        return 0;
    }
    return Code(Data()->pTxtItemTypes[nType].code);
}

// The parsers write into a zeroed record; they cut the field in place, so give them a copy.
struct Line {
    D2CubeMainTxt line;
    char buf[128];
    Line() { memset(&line, 0, sizeof(line)); }
    D2CubeInputStrc In(const char * szField, int nIndex = 0) {
        snprintf(buf, sizeof(buf), "%s", szField);
        Cube::ParseInputItemField(buf, &line, nIndex, 0, 0, 0);
        D2CubeInputStrc r;
        memcpy(&r, &line.pInputItem[nIndex], sizeof(r));
        return r;
    }
    D2CubeOutputStrc Out(const char * szField, int nIndex = 0) {
        snprintf(buf, sizeof(buf), "%s", szField);
        Cube::ParseOutputItemField(buf, &line, nIndex, 0, 0, 0);
        D2CubeOutputStrc r;
        memcpy(&r, &line.pOutputItem[nIndex], sizeof(r));
        return r;
    }
};

D2CubeInputStrc InputOf(D2CubeMainTxt * pRecipe, int i) {
    D2CubeInputStrc r;
    memcpy(&r, &pRecipe->pInputItem[i], sizeof(r));
    return r;
}

D2CubeOutputStrc OutputOf(D2CubeMainTxt * pRecipe, int i) {
    D2CubeOutputStrc r;
    memcpy(&r, &pRecipe->pOutputItem[i], sizeof(r));
    return r;
}

// Whether the recipe's first nInputs inputs are exactly these item codes, in any order.
bool InputsAre(D2CubeMainTxt * pRecipe, const char * const * aCodes, int nInputs) {
    const int nNum = pRecipe->nNumInputs;
    if (nNum != nInputs) {
        return false;
    }
    bool aUsed[7] = {};
    for (int c = 0; c < nInputs; ++c) {
        bool bFound = false;
        for (int i = 0; i < nInputs && !bFound; ++i) {
            D2CubeInputStrc in = InputOf(pRecipe, i);
            if (!aUsed[i] && (in.wFlagsAndUpgrade & 1) && ItemCode(in.nItemClassId) == Code(aCodes[c])) {
                aUsed[i] = true;
                bFound = true;
            }
        }
        if (!bFound) {
            return false;
        }
    }
    return true;
}

}  // namespace

TEST_CASE("d2common: a cube input of any item takes the wildcard class and its keywords") {
    Line l;
    D2CubeInputStrc in = l.In("any");
    CHECK(in.wFlagsAndUpgrade == 1);
    CHECK(in.nItemClassId == 0xffff);
    CHECK(in.nQuantity == 0);

    // Quoted, upper case, with a quantity and the no-socket and ethereal flags (4 and 0x10).
    Line q;
    in = q.In("\"ANY,qty=3,nos,eth\"");
    CHECK(in.wFlagsAndUpgrade == (1 | 4 | 0x10));
    CHECK(in.nItemClassId == 0xffff);
    CHECK(in.nQuantity == 3);

    // The other flags: sock 8, noe 0x20, upg 0x80, bas 0x100, exc 0x200, eli 0x400, nru 0x800.
    Line f;
    in = f.In("any,sock,noe,upg,bas,exc,eli,nru", 6);
    CHECK(in.wFlagsAndUpgrade == (1 | 8 | 0x20 | 0x80 | 0x100 | 0x200 | 0x400 | 0x800));
    D2CubeInputStrc first;
    memcpy(&first, &f.line.pInputItem[0], sizeof(first));
    CHECK(first.wFlagsAndUpgrade == 0);  // only the slot named was written

    // An unknown keyword ends the list.
    Line u;
    in = u.In("any,zzz,eth");
    CHECK(in.wFlagsAndUpgrade == 1);
}

TEST_CASE("d2common: a cube input's quality keywords are the item qualities 1 to 9") {
    struct Row {
        const char * sz;
        int nQuality;
    };
    const Row rows[] = {
        {"any,low", QUALITY_LOW}, {"any,nor", QUALITY_NORMAL}, {"any,hiq", QUALITY_SUPERIOR},
        {"any,mag", QUALITY_MAGIC}, {"any,set", QUALITY_SET}, {"any,rar", QUALITY_RARE},
        {"any,uni", QUALITY_UNIQUE}, {"any,crf", QUALITY_CRAFTED}, {"any,tmp", QUALITY_TAMPERED},
    };
    int nExpected = 1;
    for (const Row & row : rows) {
        CAPTURE(row.sz);
        Line l;
        D2CubeInputStrc in = l.In(row.sz);
        CHECK(in.nQuality == row.nQuality);
        CHECK(row.nQuality == nExpected++);
    }
}

TEST_CASE("d2common: an empty cube field leaves the record alone") {
    Line l;
    D2CubeInputStrc in = l.In("");
    CHECK(in.wFlagsAndUpgrade == 0);
    in = l.In("\"\"");
    CHECK(in.wFlagsAndUpgrade == 0);
    CHECK(in.nItemClassId == 0);
    D2CubeOutputStrc out = l.Out("");
    CHECK(out.nType == 0);
    char sz[] = "any";
    Cube::ParseInputItemField(sz, nullptr, 0, 0, 0, 0);
    Cube::ParseOutputItemField(sz, nullptr, 0, 0, 0, 0);
    Cube::ParseInputItemField(nullptr, &l.line, 0, 0, 0, 0);
    CHECK(InputOf(&l.line, 0).wFlagsAndUpgrade == 0);
}

TEST_CASE("d2common: cube outputs name the portals and the input's own item or type") {
    struct Row {
        const char * sz;
        int nType;
    };
    const Row rows[] = {
        {"Cow Portal", 1}, {"cow portal", 1}, {"Pandemonium Portal", 2},
        {"\"Pandemonium Finale Portal\"", 3}, {"usetype", 0xff}, {"useitem", 0xfe},
    };
    for (const Row & row : rows) {
        CAPTURE(row.sz);
        Line l;
        D2CubeOutputStrc out = l.Out(row.sz, 2);
        CHECK(out.nType == row.nType);
        CHECK(out.wFlagsAndUpgrade == 0);
    }
}

TEST_CASE("d2common: a cube output's keywords set its quality, affixes and flags") {
    Line l;
    D2CubeOutputStrc out =
        l.Out("useitem,mod,qty=2,pre=10,pre=20,suf=30,mag,eth,uns,rem,exc,eli,rep,rch,sock=3");
    CHECK(out.nType == 0xfe);
    // mod 1, sock 2, eth 4, uns 0x10, rem 0x20, exc 0x80, eli 0x100, rep 0x200, rch 0x400.
    CHECK(out.wFlagsAndUpgrade == (1 | 2 | 4 | 0x10 | 0x20 | 0x80 | 0x100 | 0x200 | 0x400));
    CHECK(out.nQuality == QUALITY_MAGIC);
    // The socket count goes where the quantity is.
    CHECK(out.nQuantity == 3);
    CHECK(out.wPrefixId[0] == 10);
    CHECK(out.wPrefixId[1] == 20);
    CHECK(out.wPrefixId[2] == 0);
    CHECK(out.wSuffixId[0] == 30);
    CHECK(out.wSuffixId[1] == 0);

    // reg (0x40) makes the output the input's type; an unknown keyword ends the list.
    Line r;
    out = r.Out("useitem,reg,zzz,eth");
    CHECK(out.nType == 0xff);
    CHECK(out.wFlagsAndUpgrade == 0x40);

    const char * const quals[] = {"low", "nor", "hiq", "mag", "set", "rar", "uni", "crf", "tmp"};
    for (int i = 0; i < 9; ++i) {
        CAPTURE(quals[i]);
        char sz[32];
        snprintf(sz, sizeof(sz), "usetype,%s,qty=4", quals[i]);
        Line q;
        out = q.Out(sz);
        CHECK(out.nQuality == i + 1);
        CHECK(out.nQuantity == 4);
    }
}

TEST_CASE("d2common: the cube's stat linker takes a number as it is") {
    int32_t n = 99;
    char a[] = "17";
    Cube::DataTblsLinkerItemStatCost(a, &n, 0, 0, 0, 0);
    CHECK(n == 17);
    char b[] = "-3";
    Cube::DataTblsLinkerItemStatCost(b, &n, 0, 0, 0, 0);
    CHECK(n == -3);
    char c[] = "";
    Cube::DataTblsLinkerItemStatCost(c, &n, 0, 0, 0, 0);
    CHECK(n == -3);
    Cube::DataTblsLinkerItemStatCost(a, nullptr, 0, 0, 0, 0);
    Cube::DataTblsLinkerItemStatCost(nullptr, &n, 0, 0, 0, 0);
    CHECK(n == -3);
}

TEST_CASE("d2common: the cube's stat linker finds a stat by its itemstatcost name") {
    ENGINE_TEST_REQUIRE_DATA();
    D2TxtLinkStrc * pLink = Data()->pTxtItemStatCostLink;
    REQUIRE(LinkSearchable(pLink));
    // itemstatcost.txt: strength 0, energy 1, dexterity 2, vitality 3. The names are linked only
    // when the table is compiled from its .txt; from the .bin the link is empty and every name
    // is 0.
    const bool bNamed = pLink->nRecords > 0;
    int32_t n = 99;
    char a[] = "dexterity";
    Cube::DataTblsLinkerItemStatCost(a, &n, 0, 0, 0, 0);
    CHECK(n == (bNamed ? 2 : 0));
    char b[] = "vitality";
    Cube::DataTblsLinkerItemStatCost(b, &n, 0, 0, 0, 0);
    CHECK(n == (bNamed ? 3 : 0));
    char c[] = "nosuchstat";
    Cube::DataTblsLinkerItemStatCost(c, &n, 0, 0, 0, 0);
    CHECK(n == 0);
}

TEST_CASE("d2common: a cube input names an item code, an item type, a unique or a set item") {
    ENGINE_TEST_REQUIRE_DATA();
    // An items.txt code: flag 1, its class.
    Line r;
    D2CubeInputStrc in = r.In("r01,qty=3");
    CHECK(in.wFlagsAndUpgrade == 1);
    CHECK(ItemCode(in.nItemClassId) == Code("r01 "));
    CHECK(in.nQuantity == 3);
    // An itemtypes.txt code is tried first: flag 2, the type's row.
    Line t;
    in = t.In("hpot,qty=3");
    CHECK(in.wFlagsAndUpgrade == 2);
    CHECK(ItemTypeCode(in.nItemClassId) == Code("hpot"));
    CHECK(in.nQuantity == 3);
    // Nothing by that name: not parsed.
    Line n;
    in = n.In("nosuchitemname,eth");
    CHECK(in.wFlagsAndUpgrade == 0);
    CHECK(in.nItemClassId == 0);

    if (LinkSearchable(Data()->pTxtUniqueItemsLink)) {
        // uniqueitems.txt row 0 is The Gnasher, a hand axe (hax): flags 0x41, quality 7, id 1.
        Line u;
        in = u.In("The Gnasher");
        CHECK(in.wFlagsAndUpgrade == 0x41);
        CHECK(in.nQuality == QUALITY_UNIQUE);
        CHECK(in.nUniqueItemId == 1);
        CHECK(ItemCode(in.nItemClassId) == Code("hax "));
    }
    if (LinkSearchable(Data()->pTxtSetItemsLink)) {
        // setitems.txt row 0 is Civerb's Ward, a large shield (lrg).
        Line s;
        in = s.In("Civerb's Ward");
        CHECK(in.wFlagsAndUpgrade == 0x41);
        CHECK(in.nQuality == QUALITY_SET);
        CHECK(in.nUniqueItemId == 1);
        CHECK(ItemCode(in.nItemClassId) == Code("lrg "));
    }
}

TEST_CASE("d2common: a cube output names an item code, an item type or a unique item") {
    ENGINE_TEST_REQUIRE_DATA();
    Line r;
    D2CubeOutputStrc out = r.Out("r02,qty=2");
    CHECK(out.nType == 0xfc);
    CHECK(ItemCode(out.nItemClassId) == Code("r02 "));
    CHECK(out.nQuantity == 2);
    // "ring" is no item code but the rings' item type: 0xfd.
    Line t;
    out = t.Out("ring");
    CHECK(out.nType == 0xfd);
    CHECK(ItemTypeCode(out.nItemClassId) == Code("ring"));
    Line n;
    out = n.Out("nosuchitemname");
    CHECK(out.nType == 0);
    if (LinkSearchable(Data()->pTxtUniqueItemsLink)) {
        // A unique: type 0xfc, flag 8, quality 7, id row + 1 and the unique's own level.
        Line u;
        out = u.Out("The Gnasher");
        CHECK(out.nType == 0xfc);
        CHECK(out.wFlagsAndUpgrade == 8);
        CHECK(out.nQuality == QUALITY_UNIQUE);
        CHECK(out.nUniqueItemId == 1);
        CHECK(ItemCode(out.nItemClassId) == Code("hax "));
        const short nLvl = Data()->pTxtUniqueItems[0].lvl;
        CHECK(out.nILvl == (uint8_t)nLvl);
    }
}

TEST_CASE("d2common: the cube recipes are indexed from the loaded table") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nCount = Cube::GetRecipeCount();
    REQUIRE(nCount > 0);
    CHECK(Cube::GetRecipeByIndex(0) == Cube::sgptCubeRecipes);
    CHECK(Cube::GetRecipeByIndex(nCount - 1) == Cube::sgptCubeRecipes + (nCount - 1));
    // Every recipe takes 1 to 7 inputs.
    for (int i = 0; i < nCount; ++i) {
        const int nNum = Cube::GetRecipeByIndex(i)->nNumInputs;
        CAPTURE(i);
        CHECK(nNum >= 1);
        CHECK(nNum <= 7);
    }
}

TEST_CASE("d2common: the cube opens the Cow, Pandemonium and Finale portals from their items") {
    ENGINE_TEST_REQUIRE_DATA();
    // Wirt's Leg and a Tome of Town Portal open the Cow Level; the three keys (Terror, Hate,
    // Destruction) a Pandemonium portal; Diablo's Horn, Baal's Eye and Mephisto's Brain the
    // finale portal.
    const char * const cow[] = {"leg ", "tbk "};
    const char * const keys[] = {"pk1 ", "pk2 ", "pk3 "};
    const char * const organs[] = {"dhn ", "bey ", "mbr "};
    int nFound[4] = {};
    const int nCount = Cube::GetRecipeCount();
    for (int i = 0; i < nCount; ++i) {
        D2CubeMainTxt * p = Cube::GetRecipeByIndex(i);
        const int nType = OutputOf(p, 0).nType;
        if (nType < 1 || nType > 3) {
            continue;
        }
        CAPTURE(i);
        ++nFound[nType];
        if (nType == 1) {
            CHECK(InputsAre(p, cow, 2));
        } else if (nType == 2) {
            CHECK(InputsAre(p, keys, 3));
        } else {
            CHECK(InputsAre(p, organs, 3));
        }
    }
    CHECK(nFound[1] == 1);
    CHECK(nFound[2] >= 1);
    CHECK(nFound[3] >= 1);
}

TEST_CASE("d2common: three El runes make an Eld and three chipped amethysts a flawed one") {
    ENGINE_TEST_REQUIRE_DATA();
    struct Upgrade {
        const char * szIn;
        const char * szOut;
        bool bFound;
    };
    Upgrade ups[] = {{"r01 ", "r02 ", false}, {"gcv ", "gfv ", false}};
    const int nCount = Cube::GetRecipeCount();
    for (int i = 0; i < nCount; ++i) {
        D2CubeMainTxt * p = Cube::GetRecipeByIndex(i);
        D2CubeInputStrc in = InputOf(p, 0);
        D2CubeOutputStrc out = OutputOf(p, 0);
        const int nNum = p->nNumInputs;
        for (Upgrade & u : ups) {
            if (nNum == 3 && in.nQuantity == 3 && (in.wFlagsAndUpgrade & 1) &&
                ItemCode(in.nItemClassId) == Code(u.szIn) && out.nType == 0xfc &&
                ItemCode(out.nItemClassId) == Code(u.szOut)) {
                u.bFound = true;
            }
        }
    }
    CHECK(ups[0].bFound);
    CHECK(ups[1].bFound);
}
