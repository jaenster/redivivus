// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's monster tables (DataTbls/MonsterTbls.cpp): the per-table unloaders the game only
// reaches through UnloadMonsterTxts at shutdown, each run over a fresh copy its loader compiles
// here, and CompileUniqueTitleTxt. The live sgtDataTables is saved and put back around each case.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2Common.globals.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/Fog/Fog.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace c6_monstertbls {

namespace DT = D2Common::DATATBLS::DataTbls;
namespace MT = D2Common::DATATBLS::MonsterTbls;

struct SavedTables {
    D2DataTableTxtStrc tables;
    SavedTables() { memcpy(&tables, &MT::sgtDataTables, sizeof(tables)); }
    ~SavedTables() { memcpy(&MT::sgtDataTables, &tables, sizeof(tables)); }
};

// A table compiled straight from its .bin (the record layout does not matter to a free).
void * CompileBin(const char * szName, int * pnLines) {
    D2BinFieldInputStrc none[1] = {{(char *)"end", FIELDTYPE_END, 0, 0, nullptr}};
    return DT::CompileTxt(nullptr, (char *)szName, none, pnLines, 4);
}

}  // namespace c6_monstertbls

using namespace c6_monstertbls;

// Each loader rebuilt from the same file yields the row count the startup load got; each unloader
// frees what its loader made and clears what the Mac build's unloader clears: monumod (001492bf)
// the link, table and count; superuniques (001494bf) the table and count; monsounds, monprop,
// monlvl and monequip the count; monstats2 and npc nothing.
TEST_CASE("d2common: c6 tables monster unloaders free fresh copies of their tables") {
    ENGINE_TEST_REQUIRE_DATA();
    SavedTables saved;
    D2DataTableTxtStrc & t = MT::sgtDataTables;
    const D2DataTableTxtStrc & live = saved.tables;

    MT::AllocTxtMonumod(nullptr);
    CHECK(t.pTxtMonUmod != live.pTxtMonUmod);
    CHECK(t.nTxtMonUmodSize == live.nTxtMonUmodSize);
    CHECK(t.nTxtMonUmodSize > 0);
    MT::UnloadMonUModTxt();
    CHECK(t.pTxtMonUmod == nullptr);
    CHECK(t.pTxtMonUmodLink == nullptr);
    CHECK(t.nTxtMonUmodSize == 0);
    MT::UnloadMonUModTxt();   // nothing left: both frees are skipped
    CHECK(t.nTxtMonUmodSize == 0);

    MT::AllocTxtSuperuniques(nullptr);
    // superuniques.txt has 66 rows, one per hardcoded index 0..65 (the loader halts on a gap).
    CHECK(t.nTxtSuperUniquesSize == 66);
    CHECK(t.nTxtSuperUniquesSize == live.nTxtSuperUniquesSize);
    for (int i = 0; i < 66; ++i) {
        CHECK(t.aTxtSuperUniquesHardcoded[i] == live.aTxtSuperUniquesHardcoded[i]);
    }
    MT::UnloadSuperUniquesTxt();
    CHECK(t.pTxtSuperUniques == nullptr);
    CHECK(t.nTxtSuperUniquesSize == 0);
    CHECK(MT::SuperUniquesGetLine(0) == nullptr);   // row 0 is past an empty table
    t.pTxtSuperUniquesLink = nullptr;
    MT::UnloadSuperUniquesTxt();

    MT::AllocTxtMonsounds(nullptr);
    CHECK(t.nTxtMonSoundsSize == live.nTxtMonSoundsSize);
    D2MonSoundsTxt * pSounds = t.pTxtMonSounds;
    CHECK(MT::TxtGetMonSoundsLine(0) == pSounds);
    MT::UnloadMonSoundsTxt();
    CHECK(t.nTxtMonSoundsSize == 0);
    CHECK(MT::TxtGetMonSoundsLine(0) == nullptr);
    t.pTxtMonSounds = nullptr;
    MT::UnloadMonSoundsTxt();   // a missing table returns at once

    MT::AllocTxtMonstats2(nullptr);
    CHECK(t.nTxtMonStatsExSize == live.nTxtMonStatsExSize);
    CHECK(t.pTxtMonStatsEx != nullptr);
    MT::UnloadMonStats2Txt();
    t.pTxtMonStatsEx = nullptr;
    MT::UnloadMonStats2Txt();

    MT::AllocTxtMonprop(nullptr);
    CHECK(t.nTxtMonPropSize == live.nTxtMonPropSize);
    MT::UnloadMonPropTxt();
    CHECK(t.nTxtMonPropSize == 0);
    t.pTxtMonProp = nullptr;
    t.nTxtMonPropSize = 7;
    MT::UnloadMonPropTxt();   // no table: only the count is cleared
    CHECK(t.nTxtMonPropSize == 0);

    MT::AllocTxtMonlvl(nullptr);
    // monlvl.txt: one row per monster level (levels 0 to 110 in 1.14d).
    CHECK(t.nTxtMonLvlSize == live.nTxtMonLvlSize);
    CHECK(t.nTxtMonLvlSize > 100);
    MT::UnloadMonLvlTxt();
    CHECK(t.nTxtMonLvlSize == 0);
    t.pTxtMonLvl = nullptr;
    t.nTxtMonLvlSize = 3;
    MT::UnloadMonLvlTxt();    // no table: returns before the count
    CHECK(t.nTxtMonLvlSize == 3);

    MT::AllocTxtMonEquip(nullptr);
    CHECK(t.nTxtMonEquipSize == live.nTxtMonEquipSize);
    MT::UnloadMonEquipTxt();
    CHECK(t.nTxtMonEquipSize == 0);
    t.pTxtMonEquip = nullptr;
    t.nTxtMonEquipSize = 3;
    MT::UnloadMonEquipTxt();
    CHECK(t.nTxtMonEquipSize == 3);

    MT::AllocTxtNpc(nullptr);
    CHECK(t.nTxtNpcSize == live.nTxtNpcSize);
    MT::UnloadNpcTxt();

    // monstats: UnloadMonStatsTxt (0014809e) frees table and link and nulls the table.
    int nMonStats = 0;
    t.pTxtMonStats = (D2MonStatsTxt *)CompileBin("monstats", &nMonStats);
    t.pTxtMonStatsLink = Fog::Src::Excel::CreateTxtLinkStrc((char *)__FILE__, __LINE__);
    CHECK(nMonStats == live.nTxtMonStatsSize);
    MT::UnloadMonStatsTxt();
    CHECK(t.pTxtMonStats == nullptr);
    MT::UnloadMonStatsTxt();

    // sounds: only the bUseTxt build loads it; FreeTxtSounds frees whatever is there.
    int nSounds = 0;
    t.pTxtSounds = (D2SoundsTxtSmall *)CompileBin("sounds", &nSounds);
    t.pTxtSoundsLink = Fog::Src::Excel::CreateTxtLinkStrc((char *)__FILE__, __LINE__);
    t.nTxtSoundsSize = nSounds;
    CHECK(nSounds > 0);
    MT::FreeTxtSounds();
    CHECK(t.nTxtSoundsSize == 0);
}

// CompileUniqueTitleTxt fills one of the four unique-name slots and ignores an index past 3. The
// slot is refilled from uniquetitle (the file the loader puts in slot 0), so a seeded draw from it
// names the same title before and after. The old copy is not freed (the function never frees).
TEST_CASE("d2common: c6 tables CompileUniqueTitleTxt refills a unique-name slot alike") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc & unit = *(D2UnitStrc *)calloc(1, sizeof(D2UnitStrc));
    unit.sSeed.nSeedLow = 0x1234;
    unit.sSeed.nSeedHigh = 0x29a;
    uint16_t * pBefore = MT::GetRandomUniquePrefix(&unit);
    REQUIRE(pBefore != nullptr);
    MT::CompileUniqueTitleTxt(nullptr, (char *)"uniquesuffix", 4);   // no slot 4: nothing happens
    unit.sSeed.nSeedLow = 0x1234;
    unit.sSeed.nSeedHigh = 0x29a;
    CHECK(MT::GetRandomUniquePrefix(&unit) == pBefore);
    MT::CompileUniqueTitleTxt(nullptr, (char *)"uniquetitle", 0);
    unit.sSeed.nSeedLow = 0x1234;
    unit.sSeed.nSeedHigh = 0x29a;
    CHECK(MT::GetRandomUniquePrefix(&unit) == pBefore);
    unit.sSeed.nSeedLow = 0x1234;
    unit.sSeed.nSeedHigh = 0x29a;
    CHECK(MT::GetRandomUniqueName(&unit, 0) == pBefore);
    free(&unit);
}
