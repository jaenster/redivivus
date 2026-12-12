// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's table helpers, third round (DataTbls/DataTbls.cpp, DataTbls/MonsterTbls.cpp): the
// treasure-class rarity fix-up on a class built here, the txt linker callbacks (monster
// component variants, preset names, mode fields, skill calc code) on records of the case's
// own, monster type nesting past the table, monster velocity, the preset lookup's bounds and the
// class-name fallbacks.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/D2ParsedTreasureClassStrc.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace Tbls = D2Common::DATATBLS::DataTbls;
namespace MonTbls = D2Common::DATATBLS::MonsterTbls;

namespace {

D2DataTableTxtStrc * Data() {
    return D2Common::ITEMS::Items::sgptDataTable;
}

// A name link GetLinkNodeIndex can search without halting: one with records has its node tree.
bool LinkSearchable(D2TxtLinkStrc * pLink) {
    return pLink && (pLink->nRecords == 0 || pLink->pTxtLinkNode);
}

// A treasure class of three entries weighing 10, 20 and 30 in both modes.
struct ThreeEntryTc {
    D2ParsedTreasureClassStrc tc;
    D2ParsedTreasureClassEntriesStrc e[3];
    ThreeEntryTc() {
        memset(&tc, 0, sizeof(tc));
        memset(e, 0, sizeof(e));
        e[0].nCumulativeWeightClassic = 0;
        e[1].nCumulativeWeightClassic = 10;
        e[2].nCumulativeWeightClassic = 30;
        e[0].nCumulativeWeightExpansion = 0;
        e[1].nCumulativeWeightExpansion = 10;
        e[2].nCumulativeWeightExpansion = 30;
        tc.nEntriesCount = 3;
        tc.nTotalWeightClassic = 60;
        tc.nTotalWeightExpansion = 60;
        tc.pEntries = e;
    }
    int Classic(int i) const { return e[i].nCumulativeWeightClassic; }
    int Expansion(int i) const { return e[i].nCumulativeWeightExpansion; }
};

}  // namespace

TEST_CASE("d2common: AdjustRarities sets one entry's weight and shifts the ones after it") {
    // Middle entry 20 -> 5: every later cumulative weight and the total drop by 15.
    {
        ThreeEntryTc t;
        MonTbls::AdjustRarities(&t.tc, &t.e[1], 5, FALSE);
        CHECK(t.Expansion(0) == 0);
        CHECK(t.Expansion(1) == 10);
        CHECK(t.Expansion(2) == 15);
        const int nExp = t.tc.nTotalWeightExpansion;
        CHECK(nExp == 45);
        CHECK(t.Classic(1) == 10);
        CHECK(t.Classic(2) == 15);
        const int nClassic = t.tc.nTotalWeightClassic;
        CHECK(nClassic == 45);
    }
    // First entry 10 -> 40 for the expansion only: classic weights stay.
    {
        ThreeEntryTc t;
        MonTbls::AdjustRarities(&t.tc, &t.e[0], 40, TRUE);
        CHECK(t.Expansion(1) == 40);
        CHECK(t.Expansion(2) == 60);
        const int nExp = t.tc.nTotalWeightExpansion;
        CHECK(nExp == 90);
        CHECK(t.Classic(1) == 10);
        CHECK(t.Classic(2) == 30);
        const int nClassic = t.tc.nTotalWeightClassic;
        CHECK(nClassic == 60);
    }
    // Last entry 30 -> 30: nothing to change. Then 30 -> 1: only the totals move.
    {
        ThreeEntryTc t;
        MonTbls::AdjustRarities(&t.tc, &t.e[2], 30, FALSE);
        int nExp = t.tc.nTotalWeightExpansion;
        int nClassic = t.tc.nTotalWeightClassic;
        CHECK(nExp == 60);
        CHECK(nClassic == 60);
        MonTbls::AdjustRarities(&t.tc, &t.e[2], 1, FALSE);
        nExp = t.tc.nTotalWeightExpansion;
        nClassic = t.tc.nTotalWeightClassic;
        CHECK(nExp == 31);
        CHECK(nClassic == 31);
        CHECK(t.Expansion(2) == 30);
        CHECK(t.Classic(2) == 30);
    }
    // Classic and expansion weights may differ; each is fixed up from its own column.
    {
        ThreeEntryTc t;
        t.e[2].nCumulativeWeightClassic = 25;  // classic weights 10, 15, 35
        MonTbls::AdjustRarities(&t.tc, &t.e[1], 20, FALSE);
        CHECK(t.Expansion(2) == 30);  // expansion weight was already 20
        CHECK(t.Classic(2) == 30);    // classic 15 -> 20
        const int nClassic = t.tc.nTotalWeightClassic;
        CHECK(nClassic == 65);
    }
}

TEST_CASE("d2common: monster type nesting stops at the end of the table") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nSize = Data()->nTxtMonTypeSize;
    REQUIRE(nSize > 1);
    // A type is its own type inside the table; one at or past its end is nothing, not even itself.
    CHECK(MonTbls::CheckNestedMonsterTypes(nSize - 1, nSize - 1) == 1);
    CHECK(MonTbls::CheckNestedMonsterTypes(nSize, nSize) == 0);
    CHECK(MonTbls::CheckNestedMonsterTypes(nSize + 5, nSize + 5) == 0);
    CHECK(MonTbls::CheckNestedMonsterTypes(nSize + 5, 1) == 0);
}

TEST_CASE("d2common: monster velocity is set by monstats row and restored") {
    ENGINE_TEST_REQUIRE_DATA();
    const int kZombie1 = 7;  // monstats.txt hcIdx
    D2MonStatsTxt * pZombie = Data()->pTxtMonStats + kZombie1;
    const short nOld = pZombie->Velocity;
    MonTbls::SetVelocityByIndex(kZombie1, 13);
    const short nSet = pZombie->Velocity;
    MonTbls::SetVelocityByIndex(kZombie1, nOld);
    const short nBack = pZombie->Velocity;
    CHECK(nSet == 13);
    CHECK(nBack == nOld);
    // Out of range: ignored.
    const short nFirst = Data()->pTxtMonStats[0].Velocity;
    MonTbls::SetVelocityByIndex(-1, 99);
    MonTbls::SetVelocityByIndex(Data()->nTxtMonStatsSize, 99);
    const short nFirstAfter = Data()->pTxtMonStats[0].Velocity;
    CHECK(nFirstAfter == nFirst);
}

TEST_CASE("d2common: the act preset lookup checks its act and count") {
    ENGINE_TEST_REQUIRE_DATA();
    int nCount = -1;
    CHECK(MonTbls::GetMonPresetRecord(5, &nCount) == nullptr);
    CHECK(nCount == 0);
    CHECK(MonTbls::GetMonPresetRecord(0, nullptr) == nullptr);
    // Each act has its own run of monpreset.txt rows.
    int nAct1 = 0;
    int nAct5 = 0;
    D2MonPresetTxt * p1 = MonTbls::GetMonPresetRecord(0, &nAct1);
    D2MonPresetTxt * p5 = MonTbls::GetMonPresetRecord(4, &nAct5);
    if (p1 && p5) {
        CHECK(nAct1 > 0);
        CHECK(nAct5 > 0);
        CHECK(p1 != p5);
    }
}

TEST_CASE("d2common: component variant lists parse into component code indices") {
    ENGINE_TEST_REQUIRE_DATA();
    if (!Data()->pTxtCompCodeLink) {
        MESSAGE("no component code link");
        return;
    }
    const int nCodes = Data()->nTxtCompCodeSize;
    REQUIRE(nCodes >= 3);
    // Three codes of compcode.txt, written back as text: each parses to its own row.
    char aName[3][5];
    for (int i = 0; i < 3; ++i) {
        memcpy(aName[i], Data()->pTxtCompCode[i].code, sizeof(Data()->pTxtCompCode[i].code));
        aName[i][4] = 0;
        for (int j = 3; j > 0 && aName[i][j] == ' '; --j) {
            aName[i][j] = 0;
        }
    }
    D2MonStats2Txt t;
    memset(&t, 0, sizeof(t));
    // Quoted and comma separated, as monstats2.txt writes them (HDv "lit,med,hvy").
    char sz[64];
    sprintf(sz, "\"%s,%s,%s\"", aName[0], aName[1], aName[2]);
    MonTbls::ParseMonStats2ComponentVariants(sz, (char *)&t, 0, 0, 0, 0);
    CHECK(t.aComponents[0] == 3);
    // The link is only filled when the tables compile from .txt; loaded from the 1.14d .bin files
    // it is empty and every code resolves to no row (0xff).
    const bool bLinked = Data()->pTxtCompCodeLink->nRecords > 0;
    CHECK(t.aCompCodes[0] == (bLinked ? 0 : 0xff));
    CHECK(t.aCompCodes[1] == (bLinked ? 1 : 0xff));
    CHECK(t.aCompCodes[2] == (bLinked ? 2 : 0xff));
    CHECK(t.aCompCodes[3] == 0xff);  // the rest of the slot's twelve stay unset
    CHECK(t.aCompCodes[11] == 0xff);

    // One variant in slot 1, none (null text) in slot 2.
    strcpy(sz, aName[1]);
    MonTbls::ParseMonStats2ComponentVariants(sz, (char *)&t, 1, 0, 0, 0);
    CHECK(t.aComponents[1] == 1);
    CHECK(t.aCompCodes[12] == (bLinked ? 1 : 0xff));
    // A code compcode.txt does not have is kept as a variant with no row.
    strcpy(sz, "@@@");
    MonTbls::ParseMonStats2ComponentVariants(sz, (char *)&t, 4, 0, 0, 0);
    CHECK(t.aComponents[4] == 1);
    CHECK(t.aCompCodes[48] == 0xff);
    t.aComponents[2] = 7;
    MonTbls::ParseMonStats2ComponentVariants(nullptr, (char *)&t, 2, 0, 0, 0);
    CHECK(t.aComponents[2] == 0);
    CHECK(t.aCompCodes[24] == 0xff);

    // The last slot (15) totals the extra variants of all sixteen: (3 - 1) + (2 - 1); the
    // single-variant slots 1 and 4 add nothing.
    sprintf(sz, "%s,%s", aName[0], aName[1]);
    MonTbls::ParseMonStats2ComponentVariants(sz, (char *)&t, 15, 0, 0, 0);
    CHECK(t.aComponents[15] == 2);
    CHECK(t.byTotalFrames == 3);

    // At most twelve variants are kept.
    sprintf(sz, "%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s", aName[0], aName[0], aName[0], aName[0],
            aName[0], aName[0], aName[0], aName[0], aName[0], aName[0], aName[0], aName[0], aName[0], aName[0]);
    MonTbls::ParseMonStats2ComponentVariants(sz, (char *)&t, 3, 0, 0, 0);
    CHECK(t.aComponents[3] == 12);

    // Slot 16 does not exist: nothing is written.
    const uint8_t nBefore = t.aComponents[15];
    strcpy(sz, aName[2]);
    MonTbls::ParseMonStats2ComponentVariants(sz, (char *)&t, 16, 0, 0, 0);
    CHECK(t.aComponents[15] == nBefore);
    MonTbls::ParseMonStats2ComponentVariants(sz, nullptr, 0, 0, 0, 0);
}

TEST_CASE("d2common: preset names link to super uniques, monsters or places") {
    ENGINE_TEST_REQUIRE_DATA();
    char aRecord[4];
    char sz[32];
    // Empty or missing names leave the record cleared.
    memset(aRecord, 0x55, sizeof(aRecord));
    MonTbls::LinkerMonsterPreset(nullptr, aRecord, 0, 0, 0, 0);
    CHECK(aRecord[1] == 0);
    short nIdx = 0;
    memcpy(&nIdx, aRecord + 2, sizeof(nIdx));
    CHECK(nIdx == 0);
    strcpy(sz, "");
    memset(aRecord, 0x55, sizeof(aRecord));
    MonTbls::LinkerMonsterPreset(sz, aRecord, 0, 0, 0, 0);
    CHECK(aRecord[1] == 0);
    MonTbls::LinkerMonsterPreset(sz, nullptr, 0, 0, 0, 0);
    if (!LinkSearchable(Data()->pTxtSuperUniquesLink) || !LinkSearchable(Data()->pTxtMonStatsLink) ||
        !LinkSearchable(Data()->pTxtMonPlaceLink)) {
        MESSAGE("the preset links are only built when the tables compile from .txt");
        return;
    }
    // superuniques.txt row 0 is Bishibosh; monstats.txt hcIdx 7 is zombie1.
    strcpy(sz, "Bishibosh");
    MonTbls::LinkerMonsterPreset(sz, aRecord, 0, 0, 0, 0);
    CHECK(aRecord[1] == 2);
    memcpy(&nIdx, aRecord + 2, sizeof(nIdx));
    CHECK(nIdx == 0);
    strcpy(sz, "zombie1");
    MonTbls::LinkerMonsterPreset(sz, aRecord, 0, 0, 0, 0);
    CHECK(aRecord[1] == 1);
    memcpy(&nIdx, aRecord + 2, sizeof(nIdx));
    CHECK(nIdx == 7);
}

TEST_CASE("d2common: a monster skill's mode field names a mode or a sequence") {
    ENGINE_TEST_REQUIRE_DATA();
    // The record layout of monstats.txt: skill ids at 0x170 (8 shorts), modes at 0x180 (8 bytes),
    // sequences at 0x188 (8 shorts).
    char aRecord[0x200];
    memset(aRecord, 0, sizeof(aRecord));
    char sz[32];
    short nSeq = 0;
    // No skill in the slot: the fields are only cleared.
    const short nNoSkill = -1;
    memcpy(aRecord + 0x172, &nNoSkill, sizeof(nNoSkill));
    aRecord[0x181] = 9;
    aRecord[0x18a] = 0x33;
    strcpy(sz, "A1");
    MonTbls::ParseMonStatsField(sz, aRecord, 1, 0, 0, 0);
    CHECK(aRecord[0x181] == 0);
    memcpy(&nSeq, aRecord + 0x18a, sizeof(nSeq));
    CHECK(nSeq == -1);
    // A skill but no text: cleared too.
    const short nSkill = 5;
    memcpy(aRecord + 0x170, &nSkill, sizeof(nSkill));
    aRecord[0x180] = 9;
    MonTbls::ParseMonStatsField(nullptr, aRecord, 0, 0, 0, 0);
    CHECK(aRecord[0x180] == 0);
    memcpy(&nSeq, aRecord + 0x188, sizeof(nSeq));
    CHECK(nSeq == -1);
    // Slot 8 does not exist, nor does a missing record.
    aRecord[0x188] = 0x42;
    MonTbls::ParseMonStatsField(sz, aRecord, 8, 0, 0, 0);
    CHECK(aRecord[0x188] == 0x42);
    MonTbls::ParseMonStatsField(sz, nullptr, 0, 0, 0, 0);

    if (!Data()->pTxtMonModeLink || !LinkSearchable(Data()->pTxtMonSeqLink)) {
        MESSAGE("no monster mode or sequence link");
        return;
    }
    // monmode.txt: DT NU WL GH A1 A2 BL SC S1 S2 S3 S4 DD KB SQ RN, so A1 is mode 4.
    if (Data()->pTxtMonModeLink->nRecords > 0) {
        strcpy(sz, "A1");
        MonTbls::ParseMonStatsField(sz, aRecord, 0, 0, 0, 0);
        CHECK(aRecord[0x180] == 4);
        memcpy(&nSeq, aRecord + 0x188, sizeof(nSeq));
        CHECK(nSeq == -1);
        strcpy(sz, "S4");
        MonTbls::ParseMonStatsField(sz, aRecord, 0, 0, 0, 0);
        CHECK(aRecord[0x180] == 11);
    }
    // A longer name is a monseq.txt sequence: the mode is SQ (14) and the sequence its row.
    strcpy(sz, "notasequencename");
    MonTbls::ParseMonStatsField(sz, aRecord, 0, 0, 0, 0);
    CHECK(aRecord[0x180] == 14);
    memcpy(&nSeq, aRecord + 0x188, sizeof(nSeq));
    CHECK(nSeq < 0);
}

TEST_CASE("d2common: a skill calc column compiles to an offset in the shared code buffer") {
    ENGINE_TEST_REQUIRE_DATA();
    D2DataTableTxtStrc * d = Data();
    char aRecord[16];
    memset(aRecord, 0, sizeof(aRecord));
    uint32_t nOffset = 0;
    // No text: -1. No record: nothing.
    Tbls::CompileSkillCode(nullptr, aRecord, 4, 4, 0, 0);
    memcpy(&nOffset, aRecord + 4, sizeof(nOffset));
    CHECK(nOffset == 0xffffffffu);
    char sz[32];
    strcpy(sz, "1+2");
    Tbls::CompileSkillCode(sz, nullptr, 4, 4, 0, 0);
    // A constant expression needs no names: it is appended at the end of the buffer, whose size
    // is put back afterwards so the skills' own code is as it was.
    const int nSizeBefore = d->nSkillsCodeSize;
    Tbls::CompileSkillCode(sz, aRecord, 4, 4, 0, 0);
    memcpy(&nOffset, aRecord + 4, sizeof(nOffset));
    const int nSizeAfter = d->nSkillsCodeSize;
    d->nSkillsCodeSize = nSizeBefore;
    CHECK(nOffset == (uint32_t)nSizeBefore);
    CHECK(nSizeAfter > nSizeBefore);
    // An expression that does not parse compiles to -1 and appends nothing.
    strcpy(sz, "2)");  // unbalanced
    Tbls::CompileSkillCode(sz, aRecord, 8, 4, 0, 0);
    memcpy(&nOffset, aRecord + 8, sizeof(nOffset));
    const int nSizeBad = d->nSkillsCodeSize;
    d->nSkillsCodeSize = nSizeBefore;
    CHECK(nOffset == 0xffffffffu);
    CHECK(nSizeBad == nSizeBefore);
}

TEST_CASE("d2common: class names into an empty buffer write only the terminator") {
    ENGINE_TEST_REQUIRE_DATA();
    char sz[32];
    // A size of 0 writes nothing past the cleared first byte.
    strcpy(sz, "abc");
    Tbls::GetNameByClassIdAndType(UNIT_MISSILE, 3, sz, 0);
    CHECK(sz[0] == 0);
    CHECK(sz[1] == 'b');
    strcpy(sz, "abc");
    Tbls::GetNameByClassIdAndType(UNIT_OBJECT, 0, sz, 0);  // objects.txt row 0 (a class past the table halts)
    CHECK(sz[0] == 0);
    CHECK(sz[1] == 'b');
    strcpy(sz, "abc");
    Tbls::GetNameByClassIdAndType(UNIT_ITEM, 30000, sz, 0);
    CHECK(sz[0] == 0);
    CHECK(sz[1] == 'b');
    CHECK(Tbls::GetCharStatsTable() == (D2AnimDataStrc *)Data()->pTxtCharStats);
}
