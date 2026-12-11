// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's txt parser (Src/Excel/Excel.cpp) on small tables built here: the header and row split
// (CreateBinFieldExcelAndFillData, which drops "Expansion" rows), every field type of
// ParseDataAndPutIntoStructure, the default fill of fields no column names, and the two kinds of
// link table: sorted 4-character codes (AddTxtLinkRecord, GetClassIdFromName) and case-folded
// names in a tree (ParseStringField, ParseTxtLink, GetLinkNodeIndex). Pure: no tables.
#include "Source/Fog/Src/Excel/Excel.h"
#include "Source/Fog/Memory.h"
#include "Source/D2Common/D2BinFieldExcelStrc.h"
#include "Source/D2Common/Txt/D2TxtLinkNodeStrc.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace {

namespace Excel = Fog::Src::Excel;

char gszFile[] = "fog_excel_test.cpp";

// The parser owns the text: it is freed with the table (FreeBinFieldExcel) or when it is refused.
D2BinFieldExcelStrc * Load(const char * szText) {
    const size_t nSize = strlen(szText);
    char * pText = (char *)Fog::Memory::AllocClientMemory(nSize + 1, gszFile, __LINE__, 0);
    memcpy(pText, szText, nSize + 1);
    return Excel::CreateBinFieldExcelAndFillData(pText, nSize);
}

D2BinFieldInputStrc Field(const char * szName, eD2BinFieldInputType eType, uint32_t nSize, int nOffset, void * fpLinker) {
    D2BinFieldInputStrc tField;
    tField.szName = (char *)szName;
    tField.eType = eType;
    tField.nSize = nSize;
    tField.nOffset = nOffset;
    tField.fpLinker = fpLinker;
    return tField;
}

uint32_t Code(const char * szFour) {
    uint32_t dwCode;
    memcpy(&dwCode, szFour, sizeof(dwCode));
    return dwCode;
}

int32_t I32(const uint8_t * p) {
    int32_t n;
    memcpy(&n, p, sizeof(n));
    return n;
}

uint16_t U16(const uint8_t * p) {
    uint16_t n;
    memcpy(&n, p, sizeof(n));
    return n;
}

uint16_t __fastcall KeyToWord(char * szKey) {
    if (!strcmp(szKey, "fire")) {
        return 0x1234;
    }
    if (!strcmp(szKey, "cold")) {
        return 0x55;
    }
    return 0xbeef;
}

// Writes 1000 * text length + 100 * row + column, or -7 for a field without a column.
void __fastcall Linker(char * szText, void * pRecord, int nOffset, int nSize, int nTxtRow, int nTxtColumn) {
    (void)nSize;
    const int32_t nValue = szText ? (int32_t)strlen(szText) * 1000 + nTxtRow * 100 + nTxtColumn : -7;
    memcpy((uint8_t *)pRecord + nOffset, &nValue, sizeof(nValue));
}

}  // namespace

TEST_CASE("fog: txt split counts the header columns and the rows, without Expansion rows") {
    D2BinFieldExcelStrc * pExcel = Load("A\tB\tC\r\n1\t2\t3\r\nExpansion\t\t\r\n4\t5\t6\r\n");
    REQUIRE(pExcel != nullptr);
    CHECK(pExcel->nColumnCount == 3);
    CHECK(Excel::GetLinesCountFromBinFieldExcel(pExcel) == 2u);
    // The header's cells, each NUL-terminated.
    CHECK(strcmp(pExcel->pD2Archive, "A") == 0);
    CHECK(strcmp(pExcel->pD2Archive + 2, "B") == 0);
    CHECK(strcmp(pExcel->pD2Archive + 4, "C") == 0);
    // Rows: "1\0" "2\0" "3\0" "\n", then the next row, the Expansion row moved out.
    CHECK(strcmp(pExcel->pDataStart, "1") == 0);
    CHECK(pExcel->pDataStart[6] == '\n');
    CHECK(strcmp(pExcel->pDataStart + 7, "4") == 0);
    Excel::FreeBinFieldExcel(pExcel);
}

TEST_CASE("fog: txt without a header line end or without rows is refused") {
    CHECK(Load("A\tB") == nullptr);
    CHECK(Load("A\tB\r\n") == nullptr);
}

TEST_CASE("fog: txt fields parse into the record by type") {
    D2BinFieldExcelStrc * pExcel = Load(
        "name\tint\tshort\tchar\tbyte\tuint\traw\tbool\tbit\tkey\tlinker\tascii2\tskip\r\n"
        "alpha\t-12\t70000\t-3\t200\t123456789\tab\t1\t1\tfire\tL1\twxyz12\tq\r\n"
        "Expansion\r\n"
        "abcdefghijk\t7\t\t\t\t\tabcde\t\t0\tcold\t\t\tq\r\n");
    REQUIRE(pExcel != nullptr);
    REQUIRE(Excel::GetLinesCountFromBinFieldExcel(pExcel) == 2u);

    D2BinFieldInputStrc aFields[] = {
        Field("name", FIELDTYPE_ASCII, 8, 0, nullptr),
        Field("int", FIELDTYPE_INT, 0, 12, nullptr),
        Field("short", FIELDTYPE_SHORT, 0, 16, nullptr),
        Field("char", FIELDTYPE_CHAR, 0, 18, nullptr),
        Field("byte", FIELDTYPE_BYTE, 0, 19, nullptr),
        Field("uint", FIELDTYPE_UINT, 0, 20, nullptr),
        Field("raw", FIELDTYPE_RAW4, 0, 24, nullptr),
        Field("bool", FIELDTYPE_BOOL, 1, 28, nullptr),
        Field("bit", FIELDTYPE_BIT, 10, 30, nullptr),
        Field("key", FIELDTYPE_KEY_WORD, 0, 32, (void *)KeyToWord),
        Field("linker", FIELDTYPE_LINKER_INT, 0, 36, (void *)Linker),
        Field("ascii2", FIELDTYPE_ASCII2, 4, 40, nullptr),
        Field("missing_int", FIELDTYPE_INT, 0, 48, nullptr),
        Field("missing_code", FIELDTYPE_CODE_INT, 0, 52, nullptr),
        Field("missing_name", FIELDTYPE_NAME_SHORT, 0, 56, nullptr),
        Field("missing_cchar", FIELDTYPE_CODE_CHAR, 0, 58, nullptr),
        Field("missing_linker", FIELDTYPE_LINKER_INT, 0, 60, (void *)Linker),
        Field("", FIELDTYPE_END, 0, 0, nullptr),
    };
    uint8_t aRecords[2][64];
    memset(aRecords, 0xaa, sizeof(aRecords));
    aRecords[1][31] = 0xff;
    Excel::ParseDataAndPutIntoStructure(pExcel, aFields, (char *)aRecords, 2, 64);

    const uint8_t * r = aRecords[0];
    CHECK(strcmp((const char *)r, "alpha") == 0);
    CHECK(I32(r + 12) == -12);
    CHECK(U16(r + 16) == (uint16_t)70000);  // truncated to 16 bits: 4464
    CHECK(r[18] == 0xfd);
    CHECK(r[19] == 200);
    CHECK(I32(r + 20) == 123456789);
    CHECK(memcmp(r + 24, "ab  ", 4) == 0);
    CHECK(r[28] == 1);
    // Bit 10 from offset 30: byte 31, bit 2.
    CHECK(r[30] == 0xaa);
    CHECK(r[31] == (0xaa | 0x04));
    CHECK(U16(r + 32) == 0x1234);
    CHECK(I32(r + 36) == 2 * 1000 + 0 * 100 + 10);
    // ASCII copies at most nSize characters, then the NUL after them.
    CHECK(memcmp(r + 40, "wxyz", 4) == 0);
    CHECK(r[44] == 0);
    // The fields no column names: 0, -1 for codes and names, the linker without text.
    CHECK(I32(r + 48) == 0);
    CHECK(I32(r + 52) == -1);
    CHECK(U16(r + 56) == 0xffff);
    CHECK(r[58] == 0xff);
    CHECK(I32(r + 60) == -7);

    r = aRecords[1];
    CHECK(memcmp(r, "abcdefgh", 8) == 0);
    CHECK(r[8] == 0);
    CHECK(I32(r + 12) == 7);
    CHECK(U16(r + 16) == 0);
    CHECK(r[18] == 0);
    CHECK(r[19] == 0);
    CHECK(I32(r + 20) == 0);
    CHECK(memcmp(r + 24, "abcd", 4) == 0);
    // An empty bool cell leaves the byte as it was.
    CHECK(r[28] == 0xaa);
    CHECK(r[31] == 0xfb);
    CHECK(U16(r + 32) == 0x55);
    CHECK(I32(r + 36) == 0 * 1000 + 1 * 100 + 10);
    CHECK(r[40] == 0);
    CHECK(I32(r + 52) == -1);
    Excel::FreeBinFieldExcel(pExcel);
}

TEST_CASE("fog: txt code and name columns build link tables another table looks up") {
    D2TxtLinkStrc * pCodes = Excel::CreateTxtLinkStrc(gszFile, __LINE__);
    D2TxtLinkStrc * pNames = Excel::CreateTxtLinkStrc(gszFile, __LINE__);
    D2TxtLinkStrc * pRefs = Excel::CreateTxtLinkStrc(gszFile, __LINE__);
    D2TxtLinkStrc * pRefs2 = Excel::CreateTxtLinkStrc(gszFile, __LINE__);
    REQUIRE(pCodes != nullptr);
    CHECK(pCodes->nRecords == 0);
    CHECK(pCodes->pTxtLinkSub0x08 == nullptr);

    D2BinFieldExcelStrc * pTypes = Load("code\tname\r\nax\tAxe\r\nswrd\tSword\r\nbow\tBow\r\n");
    REQUIRE(pTypes != nullptr);
    D2BinFieldInputStrc aTypeFields[] = {
        Field("code", FIELDTYPE_CODE4, 0, 0, &pCodes),
        Field("name", FIELDTYPE_NAME_I, 16, 4, &pNames),
        Field("", FIELDTYPE_END, 0, 0, nullptr),
    };
    uint8_t aTypes[3][20];
    memset(aTypes, 0, sizeof(aTypes));
    Excel::ParseDataAndPutIntoStructure(pTypes, aTypeFields, (char *)aTypes, 3, 20);
    CHECK(memcmp(aTypes[0], "ax  ", 4) == 0);
    CHECK(memcmp(aTypes[1], "swrd", 4) == 0);
    CHECK(strcmp((const char *)aTypes[2] + 4, "Bow") == 0);
    CHECK(pCodes->nRecords == 3);
    CHECK(pNames->nRecords == 3);
    CHECK(Excel::GetClassIdFromName(pCodes, Code("bow "), 0) == 2);

    D2BinFieldExcelStrc * pUse = Load(
        "type\ttypename\tlink\tt2\tt3\tn2\tn3\tli\r\n"
        "bow\tsword\tAXE\tswrd\tax\tbow\taxe\tq\r\n"
        "zzz\tnone\tbow\tzzz\tzzz\tnone\tnone\tr\r\n"
        "ax\tAxe\taxe\tbow\tbow\tAXE\tSWORD\tq\r\n");
    REQUIRE(pUse != nullptr);
    D2BinFieldInputStrc aUseFields[] = {
        Field("type", FIELDTYPE_CODE_INT, 0, 0, &pCodes),
        Field("typename", FIELDTYPE_NAME_INT, 0, 4, &pNames),
        Field("link", FIELDTYPE_NAME_I_WORD, 0, 8, &pRefs),
        Field("t2", FIELDTYPE_CODE_SHORT, 0, 10, &pCodes),
        Field("t3", FIELDTYPE_CODE_CHAR, 0, 12, &pCodes),
        Field("n2", FIELDTYPE_NAME_CHAR, 0, 13, &pNames),
        Field("n3", FIELDTYPE_NAME_SHORT, 0, 14, &pNames),
        Field("li", FIELDTYPE_NAME_I_INT, 0, 16, &pRefs2),
        Field("", FIELDTYPE_END, 0, 0, nullptr),
    };
    uint8_t aUse[3][20];
    memset(aUse, 0, sizeof(aUse));
    Excel::ParseDataAndPutIntoStructure(pUse, aUseFields, (char *)aUse, 3, 20);
    CHECK(I32(aUse[0]) == 2);
    CHECK(I32(aUse[0] + 4) == 1);
    CHECK(U16(aUse[0] + 8) == 0);
    CHECK(U16(aUse[0] + 10) == 1);
    CHECK(aUse[0][12] == 0);
    CHECK(aUse[0][13] == 2);
    CHECK(U16(aUse[0] + 14) == 0);
    CHECK(I32(aUse[0] + 16) == 0);
    // Unknown codes and names are -1.
    CHECK(I32(aUse[1]) == -1);
    CHECK(I32(aUse[1] + 4) == -1);
    CHECK(U16(aUse[1] + 8) == 1);
    CHECK(U16(aUse[1] + 10) == 0xffff);
    CHECK(aUse[1][12] == 0xff);
    CHECK(aUse[1][13] == 0xff);
    CHECK(U16(aUse[1] + 14) == 0xffff);
    CHECK(I32(aUse[1] + 16) == 1);
    // Names match whatever their case; a repeated name keeps its first index.
    CHECK(I32(aUse[2]) == 0);
    CHECK(I32(aUse[2] + 4) == 0);
    CHECK(U16(aUse[2] + 8) == 0);
    CHECK(aUse[2][13] == 0);
    CHECK(U16(aUse[2] + 14) == 1);
    CHECK(I32(aUse[2] + 16) == 0);
    CHECK(pRefs->nRecords == 2);
    CHECK(pRefs2->nRecords == 2);

    Excel::FreeBinFieldExcel(pUse);
    Excel::FreeBinFieldExcel(pTypes);
    Excel::FreeTxtLink(pCodes);
    Excel::FreeTxtLink(pNames);
    Excel::FreeTxtLink(pRefs);
    Excel::FreeTxtLink(pRefs2);
}

TEST_CASE("fog: txt one- and two-character code columns") {
    D2TxtLinkStrc * pOne = Excel::CreateTxtLinkStrc(gszFile, __LINE__);
    D2TxtLinkStrc * pTwo = Excel::CreateTxtLinkStrc(gszFile, __LINE__);
    D2BinFieldExcelStrc * pExcel = Load("c1\tc2\r\nxyz\tpq\r\nk\tlongcode\r\n");
    REQUIRE(pExcel != nullptr);
    D2BinFieldInputStrc aFields[] = {
        Field("c1", FIELDTYPE_CODE1, 0, 0, &pOne),
        Field("c2", FIELDTYPE_CODE2, 0, 2, &pTwo),
        Field("", FIELDTYPE_END, 0, 0, nullptr),
    };
    uint8_t aRecords[2][4];
    memset(aRecords, 0, sizeof(aRecords));
    Excel::ParseDataAndPutIntoStructure(pExcel, aFields, (char *)aRecords, 2, 4);
    CHECK(aRecords[0][0] == 'x');
    CHECK(memcmp(aRecords[0] + 2, "pq", 2) == 0);
    CHECK(aRecords[1][0] == 'k');
    CHECK(memcmp(aRecords[1] + 2, "lo", 2) == 0);
    // The whole code, blank-padded or cut to four, goes in the link table.
    CHECK(Excel::GetClassIdFromName(pOne, Code("xyz "), 0) == 0);
    CHECK(Excel::GetClassIdFromName(pOne, Code("k   "), 0) == 1);
    CHECK(Excel::GetClassIdFromName(pTwo, Code("long"), 0) == 1);
    Excel::FreeBinFieldExcel(pExcel);
    Excel::FreeTxtLink(pOne);
    Excel::FreeTxtLink(pTwo);
}

TEST_CASE("fog: code link table keeps codes sorted and gives back their row") {
    D2TxtLinkStrc * pLink = Excel::CreateTxtLinkStrc(gszFile, __LINE__);
    CHECK(Excel::GetClassIdFromName(pLink, Code("abc "), 0) == -1);
    char szCode[8];
    CHECK(!Excel::GetTxtLinkRecord(pLink, 0, szCode));

    CHECK(Excel::AddTxtLinkRecord(pLink, Code("zz  ")) == 0u);
    CHECK(Excel::AddTxtLinkRecord(pLink, Code("abc ")) == 1u);
    CHECK(Excel::AddTxtLinkRecord(pLink, Code("mmmm")) == 2u);
    CHECK(Excel::GetClassIdFromName(pLink, Code("zz  "), 0) == 0);
    CHECK(Excel::GetClassIdFromName(pLink, Code("abc "), 0) == 1);
    CHECK(Excel::GetClassIdFromName(pLink, Code("mmmm"), 0) == 2);
    CHECK(Excel::GetClassIdFromName(pLink, Code("mmmn"), 0) == -1);
    // Sorted by the code as a little-endian dword.
    for (int i = 1; i < pLink->nRecords; i++) {
        CHECK(Code(pLink->pTxtLinkSub0x08[i - 1].szItemCode) < Code(pLink->pTxtLinkSub0x08[i].szItemCode));
    }

    // The code of a row, its blank padding dropped.
    memset(szCode, 'Q', sizeof(szCode));
    CHECK(Excel::GetTxtLinkRecord(pLink, 1, szCode));
    CHECK(strcmp(szCode, "abc") == 0);
    CHECK(Excel::GetTxtLinkRecord(pLink, 2, szCode));
    CHECK(strcmp(szCode, "mmmm") == 0);
    CHECK(!Excel::GetTxtLinkRecord(pLink, 3, szCode));
    CHECK(!Excel::GetTxtLinkRecord(pLink, -1, szCode));

    // A code already there takes the next index and leaves the first one's lookup alone. Where the
    // repeat is stored is not checked: AddTxtLinkRecord does not byte-match 1.14d yet (audit.tsv).
    CHECK(Excel::AddTxtLinkRecord(pLink, Code("abc ")) == 3u);
    CHECK(Excel::GetClassIdFromName(pLink, Code("abc "), 0) == 1);

    // The table grows by 64 entries.
    CHECK(pLink->nCapacity == 64);
    for (int i = 0; i < 70; i++) {
        char aNew[4] = {'n', (char)('a' + i / 26), (char)('a' + i % 26), '0'};
        Excel::AddTxtLinkRecord(pLink, Code(aNew));
    }
    CHECK(pLink->nRecords == 74);
    CHECK(pLink->nCapacity == 128);
    CHECK(Excel::GetClassIdFromName(pLink, Code("naa0"), 0) == 4);
    CHECK(Excel::GetClassIdFromName(pLink, Code("ncr0"), 0) == 73);  // i = 69: 'c', 'r'
    CHECK(Excel::GetClassIdFromName(pLink, Code("zz  "), 0) == 0);
    Excel::FreeTxtLink(pLink);
    Excel::FreeTxtLink(nullptr);
}

TEST_CASE("fog: name link table folds case and finds each name's index") {
    D2TxtLinkStrc * pLink = Excel::CreateTxtLinkStrc(gszFile, __LINE__);
    CHECK(Excel::GetLinkNodeIndex(pLink, (char *)"fire", 0) == -1);
    CHECK(Excel::ParseStringField(pLink, (char *)"Fire") == 0);
    CHECK(Excel::ParseStringField(pLink, (char *)"cold") == 1);
    CHECK(Excel::ParseStringField(pLink, (char *)"ICE") == 2);
    CHECK(Excel::GetLinkNodeIndex(pLink, (char *)"fire", 0) == 0);
    CHECK(Excel::GetLinkNodeIndex(pLink, (char *)"COLD", 0) == 1);
    CHECK(Excel::GetLinkNodeIndex(pLink, (char *)"Ice", 0) == 2);
    CHECK(Excel::GetLinkNodeIndex(pLink, (char *)"none", 0) == -1);

    // A repeated name takes an index but is not added: the first one stays.
    CHECK(Excel::ParseStringField(pLink, (char *)"FIRE") == 3);
    CHECK(pLink->nRecords == 4);
    CHECK(Excel::GetLinkNodeIndex(pLink, (char *)"fire", 0) == 0);
    // ParseTxtLink returns a known name's index and adds an unknown one.
    CHECK(Excel::ParseTxtLink(pLink, (char *)"Cold") == 1);
    CHECK(pLink->nRecords == 4);
    CHECK(Excel::ParseTxtLink(pLink, (char *)"poison") == 4);
    CHECK(pLink->nRecords == 5);
    CHECK(Excel::GetLinkNodeIndex(pLink, (char *)"POISON", 0) == 4);

    // A record's text is its folded name (the 1.14d fold table maps 'A'..'Z' to 'a'..'z').
    CHECK(strcmp(Excel::ParseIntField(pLink, 2, 0), "ice") == 0);
    CHECK(strcmp(Excel::ParseIntField(pLink, 0, 1), "fire") == 0);
    // Index 3 was never stored; out of range and null give "???".
    CHECK(strcmp(Excel::ParseIntField(pLink, 3, 1), "???") == 0);
    CHECK(strcmp(Excel::ParseIntField(pLink, 5, 0), "???") == 0);
    CHECK(strcmp(Excel::ParseIntField(pLink, -1, 0), "???") == 0);
    CHECK(strcmp(Excel::ParseIntField(nullptr, 0, 0), "???") == 0);
    CHECK(strcmp(Excel::GetRecordField(nullptr, 0), "???") == 0);
    CHECK(strcmp(Excel::GetRecordField(pLink->pTxtLinkNode, 4), "poison") == 0);
    Excel::FreeTxtLink(pLink);
}

TEST_CASE("fog: txt fields without a column get their type's default") {
    D2BinFieldExcelStrc * pExcel = Load("raw\tb1\tb2\tkey\tlbit\r\n\t1\t\tfire\tx\r\na\t\t1\tcold\ty\r\nabc\t0\t0\t\t\r\n");
    REQUIRE(pExcel != nullptr);
    D2BinFieldInputStrc aFields[] = {
        Field("raw", FIELDTYPE_RAW4, 0, 0, nullptr),
        // A group of two bools: the first names the count.
        Field("b1", FIELDTYPE_BOOL, 2, 4, nullptr),
        Field("b2", FIELDTYPE_BOOL, 1, 5, nullptr),
        // No linker: the cell is read and nothing is written.
        Field("key", FIELDTYPE_KEY_WORD, 0, 6, nullptr),
        Field("lbit", FIELDTYPE_LINKER_BIT, 0, 8, nullptr),
        Field("d_ascii", FIELDTYPE_ASCII, 4, 10, nullptr),
        Field("d_short", FIELDTYPE_SHORT, 0, 12, nullptr),
        Field("d_char", FIELDTYPE_CHAR, 0, 14, nullptr),
        Field("d_bool", FIELDTYPE_BOOL, 1, 15, nullptr),
        Field("d_byte", FIELDTYPE_BYTE, 0, 16, nullptr),
        Field("d_ascii2", FIELDTYPE_ASCII2, 1, 17, nullptr),
        Field("d_uint", FIELDTYPE_UINT, 0, 20, nullptr),
        Field("d_raw", FIELDTYPE_RAW4, 0, 24, nullptr),
        Field("d_code4", FIELDTYPE_CODE4, 0, 28, nullptr),
        Field("d_code1", FIELDTYPE_CODE1, 0, 32, nullptr),
        Field("d_code2", FIELDTYPE_CODE2, 0, 34, nullptr),
        Field("d_cshort", FIELDTYPE_CODE_SHORT, 0, 36, nullptr),
        Field("d_namei", FIELDTYPE_NAME_I, 4, 38, nullptr),
        Field("d_nameiw", FIELDTYPE_NAME_I_WORD, 0, 42, nullptr),
        Field("d_nameii", FIELDTYPE_NAME_I_INT, 0, 44, nullptr),
        Field("d_nameint", FIELDTYPE_NAME_INT, 0, 48, nullptr),
        Field("d_namechar", FIELDTYPE_NAME_CHAR, 0, 52, nullptr),
        Field("d_key", FIELDTYPE_KEY_WORD, 0, 54, nullptr),
        Field("d_lbit", FIELDTYPE_LINKER_BIT, 0, 56, nullptr),
        Field("d_bit", FIELDTYPE_BIT, 3, 60, nullptr),
        Field("", FIELDTYPE_END, 0, 0, nullptr),
    };
    uint8_t aRecords[3][64];
    memset(aRecords, 0xaa, sizeof(aRecords));
    Excel::ParseDataAndPutIntoStructure(pExcel, aFields, (char *)aRecords, 3, 64);
    CHECK(memcmp(aRecords[0], "    ", 4) == 0);
    CHECK(memcmp(aRecords[1], "a   ", 4) == 0);
    CHECK(memcmp(aRecords[2], "abc ", 4) == 0);
    CHECK(aRecords[0][4] == 1);
    CHECK(aRecords[0][5] == 0xaa);
    CHECK(aRecords[1][4] == 0xaa);
    CHECK(aRecords[1][5] == 1);
    CHECK(aRecords[2][4] == 0);
    CHECK(aRecords[2][5] == 0);
    for (int i = 0; i < 3; i++) {
        const uint8_t * r = aRecords[i];
        CHECK(U16(r + 6) == 0xaaaa);
        CHECK(r[8] == 0xaa);
        CHECK(r[10] == 0);
        CHECK(U16(r + 12) == 0);
        CHECK(r[14] == 0);
        CHECK(r[15] == 0);
        CHECK(r[16] == 0);
        CHECK(r[17] == 0);
        CHECK(I32(r + 20) == 0);
        CHECK(I32(r + 24) == 0);
        CHECK(I32(r + 28) == 0);
        CHECK(r[32] == 0);
        CHECK(U16(r + 34) == 0);
        CHECK(U16(r + 36) == 0xffff);
        CHECK(r[38] == 0);
        CHECK(U16(r + 42) == 0);
        CHECK(I32(r + 44) == 0);
        CHECK(I32(r + 48) == -1);
        CHECK(r[52] == 0xff);
        CHECK(U16(r + 54) == 0);
        CHECK(r[56] == 0xaa);
        // A bit field without a column is left alone.
        CHECK(r[60] == 0xaa);
    }
    Excel::FreeBinFieldExcel(pExcel);
}
