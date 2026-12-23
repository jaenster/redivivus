// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's table loader (DataTbls/DataTbls.cpp): CompileTxt reading a table both ways (the .bin
// with its record-count header, and the .txt parsed by Fog's Excel reader when
// gbTxtAllocCountHeader is clear), and the teardown of tables compiled here: FreeMiscTxtTables
// over the small code tables the bUseTxt build keeps, and FreePetTypeTxtTables. Every table is a
// fresh copy; the live sgtDataTables is saved and put back, so the game never sees them.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2Common.globals.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/Logging/ProfCore.data.h"
#include "Source/Fog/Fog.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace c6_datatbls {

namespace DT = D2Common::DATATBLS::DataTbls;
namespace MT = D2Common::DATATBLS::MonsterTbls;
namespace XL = Fog::Src::Excel;

// The live table and the loader mode, restored however the case ends.
struct SavedTables {
    D2DataTableTxtStrc tables;
    int nHeader;
    SavedTables() : nHeader(gbTxtAllocCountHeader) { memcpy(&tables, &MT::sgtDataTables, sizeof(tables)); }
    ~SavedTables() {
        memcpy(&MT::sgtDataTables, &tables, sizeof(tables));
        gbTxtAllocCountHeader = nHeader;
    }
};

// One of the small one-column tables sAllocTxtVariousSmallTables compiles under bUseTxt
// (DataTbls.cpp, the D2Common.dll 1.14d loader): its file, key column, key type and record size.
struct SmallTable {
    const char * szName;
    const char * szColumn;
    eD2BinFieldInputType eType;
    int32_t nRecord;
    bool bOwnBin;   // its .bin holds only this column (monmode, plrmode and skills .bin are the full tables)
};

const SmallTable kSmall[] = {
    {"playerclass", "code", FIELDTYPE_CODE4, 4, true},
    {"bodylocs", "code", FIELDTYPE_CODE4, 4, true},
    {"storepage", "code", FIELDTYPE_CODE4, 4, true},
    {"elemtypes", "code", FIELDTYPE_CODE4, 4, true},
    {"hitclass", "code", FIELDTYPE_CODE4, 4, true},
    {"colors", "code", FIELDTYPE_CODE4, 4, true},
    {"hiredesc", "code", FIELDTYPE_CODE4, 4, true},
    {"monmode", "code", FIELDTYPE_CODE4, 4, false},
    {"plrmode", "code", FIELDTYPE_CODE4, 4, false},
    {"monai", "AI", FIELDTYPE_NAME_I_WORD, 2, true},
    {"monplace", "code", FIELDTYPE_NAME_I_WORD, 2, true},
    {"skillcalc", "code", FIELDTYPE_CODE4, 4, true},
    {"misscalc", "code", FIELDTYPE_CODE4, 4, true},
    {"skills", "skill", FIELDTYPE_NAME_I_WORD, 2, false},
    {"events", "event", FIELDTYPE_NAME_I_WORD, 2, true},
};
const int kSmallCount = (int)(sizeof(kSmall) / sizeof(kSmall[0]));

// The table pointer and link slot of kSmall[i] in sgtDataTables, in the same order.
void ** TableSlot(int i) {
    D2DataTableTxtStrc & t = MT::sgtDataTables;
    void ** a[] = {
        (void **)&t.pTxtPlayerClass, (void **)&t.pTxtBodyLocs, (void **)&t.pTxtStorePage,
        (void **)&t.pTxtElemTypes, (void **)&t.pTxtHitClass, (void **)&t.pTxtColors,
        (void **)&t.pTxtHireDesc, (void **)&t.pTxtMonMode, (void **)&t.pTxtPlrMode,
        (void **)&t.pTxtMonAi, (void **)&t.pTxtMonPlace, (void **)&t.pTxtSkillCalc,
        (void **)&t.pTxtMissCalc, (void **)&t.pTxtSkillsHeader, (void **)&t.pTxtEvents,
    };
    return a[i];
}

D2TxtLinkStrc ** LinkSlot(int i) {
    D2DataTableTxtStrc & t = MT::sgtDataTables;
    D2TxtLinkStrc ** a[] = {
        &t.pTxtPlayerClassLink, &t.pTxtBodyLocsLink, &t.pTxtStorePageLink, &t.pTxtElemTypesLink,
        &t.pTxtHitClassLink, &t.pTxtColorsLink, &t.pTxtHireDescLink, &t.pTxtMonModeLink,
        &t.pTxtPlrModeLink, &t.pTxtMonAiLink, &t.pTxtMonPlaceLink, &t.pTxtSkillCalcLink,
        &t.pTxtMissCalcLink, &t.pTxtSkillsHeaderLink, &t.pTxtEventsLink,
    };
    return a[i];
}

// Compiles kSmall[i] as the loader does, into a fresh link, in the current header mode.
void * CompileSmall(int i, D2TxtLinkStrc ** ppLink, int * pnLines) {
    *ppLink = XL::CreateTxtLinkStrc((char *)__FILE__, __LINE__);
    D2BinFieldInputStrc fields[2] = {
        {(char *)kSmall[i].szColumn, kSmall[i].eType, 0, 0, ppLink},
        {(char *)"end", FIELDTYPE_END, 0, 0, nullptr},
    };
    return DT::CompileTxt(nullptr, (char *)kSmall[i].szName, fields, pnLines, kSmall[i].nRecord);
}

// Compiles every small table and compcode into sgtDataTables, frees them with FreeMiscTxtTables
// under bUseTxt (the build that loads them), and checks a few rows on the way.
void CompileAndFreeAll() {
    D2DataTableTxtStrc & t = MT::sgtDataTables;
    t.bUseTxt = 0;   // only while compiling: CompileTxt writes .bin caches under bUseTxt
    int nCompCode = 0;
    D2TxtLinkStrc * pCompLink = nullptr;
    D2BinFieldInputStrc comp[2] = {
        {(char *)"code", FIELDTYPE_CODE4, 0, 0, &pCompLink},
        {(char *)"end", FIELDTYPE_END, 0, 0, nullptr},
    };
    pCompLink = XL::CreateTxtLinkStrc((char *)__FILE__, __LINE__);
    t.pTxtCompCode = (D2CompCodeTxt *)DT::CompileTxt(nullptr, (char *)"compcode", comp, &nCompCode, 4);
    t.pTxtCompCodeLink = pCompLink;
    REQUIRE(t.pTxtCompCode != nullptr);
    CHECK(nCompCode > 0);
    for (int i = 0; i < kSmallCount; ++i) {
        int nLines = 0;
        D2TxtLinkStrc * pLink = nullptr;
        *TableSlot(i) = CompileSmall(i, &pLink, &nLines);
        *LinkSlot(i) = pLink;
        CAPTURE(i);
        REQUIRE(*TableSlot(i) != nullptr);
        CHECK(nLines > 0);
    }
    // playerclass.txt: Amazon "ama" first; the "Expansion" divider row is not a record, so Druid
    // and Assassin are rows 5 and 6.
    CHECK(memcmp(t.pTxtPlayerClass[0].code, "ama", 3) == 0);
    CHECK(memcmp(t.pTxtPlayerClass[5].code, "dru", 3) == 0);
    CHECK(memcmp(t.pTxtPlayerClass[6].code, "ass", 3) == 0);
    t.bUseTxt = 1;
    DT::FreeMiscTxtTables();
}

}  // namespace c6_datatbls

using namespace c6_datatbls;

// The .bin files carry the row count in front of the records (gbTxtAllocCountHeader set, the
// retail mode); with it clear CompileTxt parses the .txt instead. Both are the same table, so
// each small table must compile to the same rows either way.
TEST_CASE("d2common: c6 tables compile the same rows from the .txt as from the .bin") {
    ENGINE_TEST_REQUIRE_DATA();
    SavedTables saved;
    MT::sgtDataTables.bUseTxt = 0;
    for (int i = 0; i < kSmallCount; ++i) {
        CAPTURE(i);
        gbTxtAllocCountHeader = 1;
        int nBin = -1;
        D2TxtLinkStrc * pBinLink = nullptr;
        void * pBin = CompileSmall(i, &pBinLink, &nBin);
        gbTxtAllocCountHeader = 0;
        int nTxt = -1;
        D2TxtLinkStrc * pTxtLink = nullptr;
        void * pTxt = CompileSmall(i, &pTxtLink, &nTxt);
        REQUIRE(pBin != nullptr);
        REQUIRE(pTxt != nullptr);
        // The .bin header holds the count in the 4 bytes before the records.
        CHECK(((int32_t *)pBin)[-1] == nBin);
        CHECK(nTxt == nBin);
        if (i == 0) {
            CHECK(nBin == 7);   // playerclass.txt: the seven classes, its Expansion divider skipped
        }
        if (nTxt == nBin && kSmall[i].bOwnBin && kSmall[i].eType == FIELDTYPE_CODE4) {
            CHECK(memcmp(pBin, pTxt, (size_t)nBin * kSmall[i].nRecord) == 0);
        }
        if (nTxt == nBin && kSmall[i].bOwnBin && kSmall[i].eType == FIELDTYPE_NAME_I_WORD) {
            // A NAME_I_WORD key column stores the row's own index in its link.
            for (int r = 0; r < nTxt; ++r) {
                CHECK(((uint16_t *)pTxt)[r] == ((uint16_t *)pBin)[r]);
            }
        }
        gbTxtAllocCountHeader = 1;
        DT::UnloadBin(pBin);
        gbTxtAllocCountHeader = 0;
        DT::UnloadBin(pTxt);
        XL::FreeTxtLink(pBinLink);
        XL::FreeTxtLink(pTxtLink);
    }
    // "leveldefs" has no file of its own: CompileTxt reads levels.txt for it.
    gbTxtAllocCountHeader = 0;
    D2BinFieldInputStrc none[1] = {{(char *)"end", FIELDTYPE_END, 0, 0, nullptr}};
    int nDefs = 0;
    int nLevels = 0;
    void * pDefs = DT::CompileTxt(nullptr, (char *)"leveldefs", none, &nDefs, 4);
    void * pLevels = DT::CompileTxt(nullptr, (char *)"levels", none, &nLevels, 4);
    CHECK(nDefs == nLevels);
    CHECK(nDefs > 136);   // levels.txt: 137 areas through Baal's chamber plus the Null row
    DT::UnloadBin(pDefs);
    DT::UnloadBin(pLevels);
    DT::UnloadBin(nullptr);   // a null table is ignored
}

// FreeMiscTxtTables frees compcode always and, under bUseTxt, the fifteen small tables; each free
// steps back over the header exactly when gbTxtAllocCountHeader says the table has one. Run in
// both modes over tables compiled in that mode: a wrong step would corrupt the heap.
TEST_CASE("d2common: c6 tables FreeMiscTxtTables frees the small tables in both header modes") {
    ENGINE_TEST_REQUIRE_DATA();
    SavedTables saved;
    gbTxtAllocCountHeader = 1;
    CompileAndFreeAll();
    gbTxtAllocCountHeader = 0;
    CompileAndFreeAll();
    // Without bUseTxt only compcode goes; the rest are left alone (null here).
    for (int i = 0; i < kSmallCount; ++i) {
        *TableSlot(i) = nullptr;
        *LinkSlot(i) = nullptr;
    }
    gbTxtAllocCountHeader = 1;
    int nCompCode = 0;
    D2BinFieldInputStrc comp[1] = {{(char *)"end", FIELDTYPE_END, 0, 0, nullptr}};
    MT::sgtDataTables.bUseTxt = 0;
    MT::sgtDataTables.pTxtCompCode = (D2CompCodeTxt *)DT::CompileTxt(nullptr, (char *)"compcode", comp, &nCompCode, 4);
    MT::sgtDataTables.pTxtCompCodeLink = nullptr;
    CHECK(nCompCode == ((int32_t *)MT::sgtDataTables.pTxtCompCode)[-1]);
    DT::FreeMiscTxtTables();
    MT::sgtDataTables.bUseTxt = 1;
    MT::sgtDataTables.pTxtCompCode = nullptr;   // and a missing table is skipped
    DT::FreeMiscTxtTables();
}

// AllocTxtPettype compiles pettype.txt (stride 0xE0); FreePetTypeTxtTables gives it back, from
// the header 4 bytes in front of row 0 in the .bin mode. The .txt parse fills the same columns.
TEST_CASE("d2common: c6 tables pettype compiles alike from .txt and .bin and frees in both modes") {
    ENGINE_TEST_REQUIRE_DATA();
    SavedTables saved;
    D2DataTableTxtStrc & t = MT::sgtDataTables;
    t.bUseTxt = 0;
    gbTxtAllocCountHeader = 1;
    DT::AllocTxtPettype(nullptr);
    D2PetTypeTxt * pBin = t.pTxtPetType;
    int nBin = t.nTxtPetTypeSize;
    D2TxtLinkStrc * pBinLink = t.pTxtPetTypeLink;
    REQUIRE(pBin != nullptr);
    CHECK(nBin == ((int32_t *)pBin)[-1]);
    CHECK(nBin == (int)saved.tables.nTxtPetTypeSize);

    gbTxtAllocCountHeader = 0;
    DT::AllocTxtPettype(nullptr);
    D2PetTypeTxt * pTxt = t.pTxtPetType;
    REQUIRE(pTxt != nullptr);
    CHECK(t.nTxtPetTypeSize == nBin);
    if (t.nTxtPetTypeSize == nBin) {
        for (int r = 0; r < nBin; ++r) {
            CAPTURE(r);
            // Every column AllocTxtPettype parses lies in 0x00..0xBA; the skill list after it is
            // filled later by AllocTxtSkillSkilldesc.
            CHECK(memcmp((char *)pBin + r * 0xE0, (char *)pTxt + r * 0xE0, 0xBA) == 0);
        }
    }
    // pettype.txt row 0 is "none"; the warp flag is set on the summons, not on it.
    CHECK(pTxt[0].petType == 0);
    DT::FreePetTypeTxtTables();
    gbTxtAllocCountHeader = 1;
    t.pTxtPetType = pBin;
    t.pTxtPetTypeLink = pBinLink;
    DT::FreePetTypeTxtTables();
    t.pTxtPetType = nullptr;
    t.pTxtPetTypeLink = nullptr;
    DT::FreePetTypeTxtTables();
}
