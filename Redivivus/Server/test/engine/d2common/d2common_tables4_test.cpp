// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's data tables, fourth round (DataTbls/ItemTbls.cpp, MonsterTbls.cpp, DataTbls.cpp): the
// field linkers the txt compiler calls (stat or base, numeric par ids, monstats skill sequences),
// the code expression compilers, the row getters' bounds, the old-to-current item index map and the
// runeword record copy. Values come from items.txt, gems.txt and lowqualityitems.txt (1.13c/1.14d).
// Once the tables are built the name links hold no names and the skillcalc, misscalc, monmode and
// monplace links are gone, so only the paths that reach neither run here.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2Common.globals.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/Logging/ProfCore.data.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace IT = D2Common::DATATBLS::ItemTbls;
namespace MT = D2Common::DATATBLS::MonsterTbls;
namespace DT = D2Common::DATATBLS::DataTbls;

namespace {

D2DataTableTxtStrc * Tables() {
    return D2Common::ITEMS::Items::sgptDataTable;
}

int16_t ShortAt(const char * p) {
    int16_t n;
    memcpy(&n, p, sizeof(n));
    return n;
}

int32_t IntAt(const char * p) {
    int32_t n;
    memcpy(&n, p, sizeof(n));
    return n;
}

}  // namespace

// ParseItemStatCostOrBase (properties' stat column): only field type 1 of table 3 is parsed; a name
// the itemstatcost link does not hold is "base" 1 or "mod" 2 with type 0, and anything else 0.
TEST_CASE("d2common: a stat column that names no stat is base, mod or 0") {
    ENGINE_TEST_REQUIRE_DATA();
    int32_t nType = 7;
    CHECK(IT::ParseItemStatCostOrBase((char *)"base", &nType, 1, 3) == 1);
    CHECK(nType == 0);
    nType = 7;
    CHECK(IT::ParseItemStatCostOrBase((char *)"mod", &nType, 1, 3) == 2);
    CHECK(nType == 0);
    nType = 7;
    CHECK(IT::ParseItemStatCostOrBase((char *)"accr", &nType, 1, 3) == 0);
    CHECK(nType == 0);
    // Another field type or table: nothing parsed, the type left alone.
    nType = 7;
    CHECK(IT::ParseItemStatCostOrBase((char *)"dexterity", &nType, 2, 3) == 0);
    CHECK(IT::ParseItemStatCostOrBase((char *)"dexterity", &nType, 1, 4) == 0);
    CHECK(nType == 7);
}

// ParseSkillMonTypeOrStateId (the par columns of uniqueitems/setitems): a number is itself; a name
// is looked up in the skills, montype and states links, and one none of them holds, an empty text
// or none at all is 0.
TEST_CASE("d2common: a par column is a number, a linked name or 0") {
    ENGINE_TEST_REQUIRE_DATA();
    char aRecord[16];
    memset(aRecord, 0x5a, sizeof(aRecord));
    IT::ParseSkillMonTypeOrStateId((char *)"17", aRecord, 4, 4, 0, 0);
    CHECK(IntAt(aRecord + 4) == 17);
    IT::ParseSkillMonTypeOrStateId((char *)"-3", aRecord, 4, 4, 0, 0);
    CHECK(IntAt(aRecord + 4) == -3);
    IT::ParseSkillMonTypeOrStateId((char *)"no such name", aRecord, 4, 4, 0, 0);
    CHECK(IntAt(aRecord + 4) == 0);
    IT::ParseSkillMonTypeOrStateId((char *)"9", aRecord, 8, 4, 0, 0);
    IT::ParseSkillMonTypeOrStateId((char *)"", aRecord, 8, 4, 0, 0);
    CHECK(IntAt(aRecord + 8) == 0);
    IT::ParseSkillMonTypeOrStateId((char *)"9", aRecord, 8, 4, 0, 0);
    CHECK(IntAt(aRecord + 8) == 9);
    IT::ParseSkillMonTypeOrStateId(nullptr, aRecord, 8, 4, 0, 0);
    CHECK(IntAt(aRecord + 8) == 0);
    // The bytes around the field are untouched; no record, no write.
    CHECK((uint8_t)aRecord[0] == 0x5a);
    CHECK((uint8_t)aRecord[12] == 0x5a);
    IT::ParseSkillMonTypeOrStateId((char *)"17", nullptr, 4, 4, 0, 0);
}

// CompileItemCodeExpression and CompileSkillDescCode: no record, nothing; no text or a text that
// does not parse, -1; a formula is appended to its code buffer and the record holds its offset.
// The buffers' sizes are put back afterwards.
TEST_CASE("d2common: item and skill desc formulas compile into their code buffers") {
    ENGINE_TEST_REQUIRE_DATA();
    D2DataTableTxtStrc * t = Tables();
    char aRecord[8];
    memset(aRecord, 0, sizeof(aRecord));
    IT::CompileItemCodeExpression((char *)"1+2", nullptr, 0, 4, 0, 0);
    IT::CompileItemCodeExpression(nullptr, aRecord, 0, 4, 0, 0);
    CHECK(IntAt(aRecord) == -1);
    memset(aRecord, 0, sizeof(aRecord));
    IT::CompileItemCodeExpression((char *)"", aRecord, 0, 4, 0, 0);
    CHECK(IntAt(aRecord) == -1);

    const int nItemsCode = t->nItemsCodeSize;
    IT::CompileItemCodeExpression((char *)"1+2", aRecord, 4, 4, 0, 0);
    CHECK(IntAt(aRecord + 4) == nItemsCode);
    const int nItemsGrown = t->nItemsCodeSize;
    CHECK(nItemsGrown > nItemsCode);
    t->nItemsCodeSize = nItemsCode;

    memset(aRecord, 0, sizeof(aRecord));
    DT::CompileSkillDescCode((char *)"1+2", nullptr, 0, 4, 0, 0);
    DT::CompileSkillDescCode(nullptr, aRecord, 0, 4, 0, 0);
    CHECK(IntAt(aRecord) == -1);
    memset(aRecord, 0, sizeof(aRecord));
    DT::CompileSkillDescCode((char *)"", aRecord, 0, 4, 0, 0);
    CHECK(IntAt(aRecord) == -1);
    const int nDescCode = t->nSkillDescCodeSize;
    DT::CompileSkillDescCode((char *)"3*4", aRecord, 4, 4, 0, 0);
    CHECK(IntAt(aRecord + 4) == nDescCode);
    const int nDescGrown = t->nSkillDescCodeSize;
    CHECK(nDescGrown > nDescCode);
    t->nSkillDescCodeSize = nDescCode;
}

// ParseMonStatsField (monstats Sk1mode..Sk8mode): slot n's mode byte is at 0x180 + n and its
// sequence at 0x188 + 2n, gated by the slot's skill at 0x170 + 2n. A name longer than three
// characters is no monmode code: the mode becomes 14 (sequence) and the sequence a monseq.txt
// lookup, -1 for a name it does not hold. No skill: mode 0, sequence -1.
TEST_CASE("d2common: a monstats skill mode longer than a code is a sequence") {
    ENGINE_TEST_REQUIRE_DATA();
    REQUIRE(Tables()->pTxtMonSeqLink != nullptr);
    const size_t kRecord = 0x1a0;
    char * pRecord = (char *)calloc(1, kRecord);
    REQUIRE(pRecord != nullptr);
    const int16_t nSkill = 10;
    const int16_t nNoSkill = -1;
    memcpy(pRecord + 0x170 + 2 * 3, &nSkill, sizeof(nSkill));
    memcpy(pRecord + 0x170 + 2 * 5, &nNoSkill, sizeof(nNoSkill));
    pRecord[0x180 + 3] = 7;
    MT::ParseMonStatsField((char *)"nosuchsequence", pRecord, 3, 0, 0, 0);
    CHECK(pRecord[0x180 + 3] == 14);
    CHECK(ShortAt(pRecord + 0x188 + 2 * 3) == -1);
    // No skill in the slot.
    pRecord[0x180 + 5] = 7;
    MT::ParseMonStatsField((char *)"nosuchsequence", pRecord, 5, 0, 0, 0);
    CHECK(pRecord[0x180 + 5] == 0);
    CHECK(ShortAt(pRecord + 0x188 + 2 * 5) == -1);
    // A skill but no text: mode 0.
    pRecord[0x180 + 3] = 7;
    MT::ParseMonStatsField(nullptr, pRecord, 3, 0, 0, 0);
    CHECK(pRecord[0x180 + 3] == 0);
    // Slot 8 does not exist: nothing is written.
    pRecord[0x180 + 8] = 7;
    MT::ParseMonStatsField((char *)"nosuchsequence", pRecord, 8, 0, 0, 0);
    CHECK(pRecord[0x180 + 8] == 7);
    MT::ParseMonStatsField((char *)"nosuchsequence", nullptr, 3, 0, 0, 0);
    free(pRecord);
}

// The random unique-monster name parts fall back to one shared empty name without a unit.
TEST_CASE("d2common: unique monster names without a unit are the empty default") {
    ENGINE_TEST_REQUIRE_DATA();
    uint16_t * pDefault = MT::GetRandomUniquePrefix(nullptr);
    REQUIRE(pDefault != nullptr);
    CHECK(*pDefault == 0);
    CHECK(MT::GetRandomUniquePrefix2(nullptr) == pDefault);
    CHECK(MT::GetRandomUniqueSuffix(nullptr) == pDefault);
    CHECK(MT::GetRandomUniqueAppelation(nullptr) == pDefault);
    for (int i = 0; i < 4; i++) {
        CHECK(MT::GetRandomUniqueName(nullptr, i) == pDefault);
    }
}

// MapOldItemIndexToCurrent (00142b48's neighbour): the n-th classic item (items.txt version 0) in
// table order; out of range is -1, and the slots past the classic items are 0.
TEST_CASE("d2common: an old item index maps to the n-th classic item") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nItems = IT::ItemsGetSize()->nSize;
    REQUIRE(nItems > 0);
    CHECK(IT::MapOldItemIndexToCurrent(-1) == 0xffffffffu);
    CHECK(IT::MapOldItemIndexToCurrent(nItems) == 0xffffffffu);
    int nClassic = 0;
    for (int i = 0; i < nItems; i++) {
        D2ItemsTxt * pTxt = IT::ItemsGetLine(i);
        const uint16_t nVersion = pTxt ? pTxt->wVersion : 1;
        if (nVersion == 0) {
            nClassic++;
        }
    }
    REQUIRE(nClassic > 0);
    REQUIRE(nClassic < nItems);
    bool bClassicInOrder = true;
    uint32_t nPrev = 0;
    for (int i = 0; i < nClassic; i++) {
        const uint32_t nClass = IT::MapOldItemIndexToCurrent(i);
        D2ItemsTxt * pTxt = IT::ItemsGetLine((int)nClass);
        const uint16_t nVersion = pTxt ? pTxt->wVersion : 1;
        bClassicInOrder = bClassicInOrder && nVersion == 0 && (i == 0 || nClass > nPrev);
        nPrev = nClass;
    }
    CHECK(bClassicInOrder);
    // Hand Axe (items.txt row 0) is a classic item.
    CHECK(IT::MapOldItemIndexToCurrent(0) == 0u);
    CHECK(IT::MapOldItemIndexToCurrent(nClassic) == 0u);
    CHECK(IT::MapOldItemIndexToCurrent(nItems - 1) == 0u);
}

// The row getters of the small item tables: -1 and the row count are out of range; rare affixes
// count from 1.
TEST_CASE("d2common: the item affix and gem tables give their rows in range only") {
    ENGINE_TEST_REQUIRE_DATA();
    D2RareAffixTableStrc * pRare = IT::RareAffixesGetTableInfo();
    REQUIRE(pRare->nSize > 0);
    CHECK(IT::RareAffixesGetLine(0) == nullptr);
    CHECK(IT::RareAffixesGetLine(-1) == nullptr);
    CHECK(IT::RareAffixesGetLine(pRare->nSize + 1) == nullptr);
    CHECK(IT::RareAffixesGetLine(1) == pRare->ptItemMods);
    CHECK(IT::RareAffixesGetLine(pRare->nSize) == pRare->ptItemMods + pRare->nSize - 1);

    // lowqualityitems.txt: Crude, Cracked, Damaged, Low Quality.
    D2LowQualityItemsTableStrc * pLow = IT::LowQualityItemsGetTableInfo();
    REQUIRE(pLow->nSize == 4);
    CHECK(IT::LowQualityItemsGetLine(-1) == nullptr);
    CHECK(IT::LowQualityItemsGetLine(4) == nullptr);
    CHECK(strcmp(IT::LowQualityItemsGetLine(0)->Name, "Crude") == 0);
    CHECK(strcmp(IT::LowQualityItemsGetLine(3)->Name, "Low Quality") == 0);

    // gems.txt: 7 kinds of gem in 5 grades and the 33 runes.
    const int nGems = *(int *)IT::GetGemDataTables();
    CHECK(nGems == 35 + 33);
    CHECK(IT::GemsGetLine(-1) == nullptr);
    CHECK(IT::GemsGetLine(nGems) == nullptr);
    CHECK(IT::GemsGetLine(nGems - 1) == IT::GemsGetLine(0) + nGems - 1);

    const int nQuality = IT::QualityItemsGetTableInfo()->nSize;
    CHECK(IT::QualityItemsGetLine(-1) == nullptr);
    CHECK(IT::QualityItemsGetLine(nQuality) == nullptr);
    const int nBooks = IT::BooksGetTableInfo()->nSize;
    CHECK(IT::BooksGetLine(-1) == nullptr);
    CHECK(IT::BooksGetLine(nBooks) == nullptr);
    CHECK(IT::BooksGetLine(0) == IT::BooksGetTableInfo()->ptItemMods);

    void * pRatio = IT::GetItemRatioDataTables();
    REQUIRE(pRatio != nullptr);
    CHECK(*(int *)pRatio > 0);
    CHECK(IT::GetItemRatioDataTables() == pRatio);
}

// monitempercent.txt rows and the hireling lookup's id bound (hireling ids are below 0x100).
TEST_CASE("d2common: monitempercent rows in range and hirelings below id 256") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nRows = (int)*(unsigned int *)IT::GetMonItemPercentDataTables();
    REQUIRE(nRows > 1);
    CHECK(MT::GetMonItemPercentTxtRecord(-1) == nullptr);
    CHECK(MT::GetMonItemPercentTxtRecord(nRows) == nullptr);
    D2MonItemPercentTxt * p0 = MT::GetMonItemPercentTxtRecord(0);
    REQUIRE(p0 != nullptr);
    CHECK(MT::GetMonItemPercentTxtRecord(nRows - 1) == p0 + nRows - 1);
    CHECK(MT::GetHirelingText(0, 0x100, 1) == nullptr);
    CHECK(MT::GetHirelingText(1, 0x7fff, 99) == nullptr);
}

// GetRunewordTxtRecord gives rows 1 .. count-1; CopyRunewordRecord writes a row in place and,
// past the end, grows the table (zeroing the rows between) and the count. The table is put back.
TEST_CASE("d2common: runeword records are read and copied in place or past the end") {
    ENGINE_TEST_REQUIRE_DATA();
    D2RunesTxtTableStrc & tRunes = IT::sgtRuneWordsTblDesc;
    const int nRunes = tRunes.nSize;
    REQUIRE(nRunes > 3);
    CHECK(IT::GetRunewordTxtRecord(1) == tRunes.pTable + 1);
    CHECK(IT::GetRunewordTxtRecord(nRunes - 1) == tRunes.pTable + nRunes - 1);

    const size_t kRow = sizeof(D2RunesTxt);
    char * pSaved = (char *)malloc(kRow);
    char * pOther = (char *)malloc(kRow);
    REQUIRE(pSaved != nullptr);
    REQUIRE(pOther != nullptr);
    memcpy(pSaved, IT::GetRunewordTxtRecord(1), kRow);
    memcpy(pOther, IT::GetRunewordTxtRecord(2), kRow);
    IT::CopyRunewordRecord(1, pOther);
    CHECK(memcmp(IT::GetRunewordTxtRecord(1), pOther, kRow) == 0);
    CHECK(tRunes.nSize == nRunes);
    IT::CopyRunewordRecord(1, pSaved);
    CHECK(memcmp(IT::GetRunewordTxtRecord(1), pSaved, kRow) == 0);

    // The grown table is (n + 1) * 0x120 bytes, so this needs the 1.14d row size.
    if (kRow == 0x120) {
        const int32_t nHeader = gbTxtAllocCountHeader ? IntAt((char *)tRunes.pTable - sizeof(int32_t)) : 0;
        IT::CopyRunewordRecord(nRunes + 1, pOther);
        CHECK(tRunes.nSize == nRunes + 2);
        char * pZeros = (char *)calloc(1, kRow);
        REQUIRE(pZeros != nullptr);
        CHECK(memcmp(IT::GetRunewordTxtRecord(nRunes), pZeros, kRow) == 0);
        CHECK(memcmp(IT::GetRunewordTxtRecord(nRunes + 1), pOther, kRow) == 0);
        CHECK(memcmp(IT::GetRunewordTxtRecord(1), pSaved, kRow) == 0);
        free(pZeros);
        tRunes.nSize = nRunes;
        if (gbTxtAllocCountHeader) {
            memcpy((char *)tRunes.pTable - sizeof(int32_t), &nHeader, sizeof(nHeader));
        }
    }
    free(pOther);
    free(pSaved);
}
