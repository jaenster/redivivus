// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's txt field linkers and calc-code resolvers with their name and code links filled
// (DataTbls.cpp FindCalcCode, MissileTbls.cpp CheckCalcCode and MissileCalcLinker, MonsterTbls.cpp
// ParseMonStatsField and LinkerMonsterPreset, ItemTbls.cpp ParseSkillMonTypeOrStateId and
// ParseItemStatCostOrBase). Loaded from the 1.14d .bin files those links are empty or missing, so
// each case puts small links of its own in their place and puts the originals back. Expected
// indexes are the links' own row numbers: the order the case adds the names in.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2Common.globals.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/DataTbls/MissileTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/Fog/Fog.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace DT = D2Common::DATATBLS::DataTbls;
namespace IT = D2Common::DATATBLS::ItemTbls;
namespace MT = D2Common::DATATBLS::MonsterTbls;
namespace Miss = D2Common::DATATBLS::MissileTbls;
namespace Excel = Fog::Src::Excel;

namespace {

D2DataTableTxtStrc * Data() {
    return D2Common::ITEMS::Items::sgptDataTable;
}

// A code link (CODE4 columns): each code space-padded to four characters. Row i is codes[i].
D2TxtLinkStrc * NewCodeLink(const char * const * apCodes, int nCodes) {
    D2TxtLinkStrc * pLink = Excel::CreateTxtLinkStrc((char *)__FILE__, __LINE__);
    for (int i = 0; i < nCodes; ++i) {
        char aCode[4] = {' ', ' ', ' ', ' '};
        for (int j = 0; j < (int)sizeof(aCode) && apCodes[i][j]; ++j) {
            aCode[j] = apCodes[i][j];
        }
        uint32_t dwCode;
        memcpy(&dwCode, aCode, sizeof(dwCode));
        Excel::AddTxtLinkRecord(pLink, dwCode);
    }
    return pLink;
}

// A name link (NAME columns): row i is names[i].
D2TxtLinkStrc * NewNameLink(const char * const * apNames, int nNames) {
    D2TxtLinkStrc * pLink = Excel::CreateTxtLinkStrc((char *)__FILE__, __LINE__);
    for (int i = 0; i < nNames; ++i) {
        Excel::ParseStringField(pLink, (char *)apNames[i]);
    }
    return pLink;
}

// Puts pLink in a data table slot until the end of the scope, then puts the original back and
// frees pLink. The slot is named by member pointer: the table is packed.
typedef D2TxtLinkStrc * D2DataTableTxtStrc::*LinkSlot;

class LinkSwap {
public:
    LinkSwap(LinkSlot pSlot, D2TxtLinkStrc * pLink) : mpSlot(pSlot), mpOld(Data()->*pSlot), mpLink(pLink) {
        Data()->*pSlot = pLink;
    }
    ~LinkSwap() {
        Data()->*mpSlot = mpOld;
        Excel::FreeTxtLink(mpLink);
    }

private:
    LinkSwap(const LinkSwap &);
    LinkSwap & operator=(const LinkSwap &);
    LinkSlot mpSlot;
    D2TxtLinkStrc * mpOld;
    D2TxtLinkStrc * mpLink;
};

const char * const kSkillCalc[] = {"ln12", "x", "ab", "abc", "", "abcd"};
const char * const kMissCalc[] = {"mps", "q", "dm12", "zz"};
const char * const kSkills[] = {"Magic Arrow", "Fire Arrow", "Inner Sight"};
const char * const kMissiles[] = {"arrow", "firearrow", "javelin", "bighead1"};

char * Str(char * sz, const char * szText) {
    strcpy(sz, szText);
    return sz;
}

int16_t ShortAt(const char * p) {
    int16_t n;
    memcpy(&n, p, sizeof(n));
    return n;
}

}  // namespace

// FindCalcCode with skills, missiles, skillcalc and misscalc links: a skill or missile name is its
// row, "resolved"; anything else is padded to a four-character code and looked up in the calc
// codes (skill calc for skill() and sklvl(), missile calc for miss()), not resolved.
TEST_CASE("d2common: calc names resolve to skills, missiles or calc codes") {
    ENGINE_TEST_REQUIRE_DATA();
    LinkSwap a(&D2DataTableTxtStrc::pTxtSkillsLink, NewNameLink(kSkills, (int)_countof(kSkills)));
    LinkSwap b(&D2DataTableTxtStrc::pTxtMissilesLink, NewNameLink(kMissiles, (int)_countof(kMissiles)));
    LinkSwap c(&D2DataTableTxtStrc::pTxtSkillCalcLink, NewCodeLink(kSkillCalc, (int)_countof(kSkillCalc)));
    LinkSwap d(&D2DataTableTxtStrc::pTxtMissCalcLink, NewCodeLink(kMissCalc, (int)_countof(kMissCalc)));
    char sz[32];
    int nResolved = -1;
    // skill(): keyword 3.
    CHECK(DT::FindCalcCode(Str(sz, "Fire Arrow"), &nResolved, 1, 3) == 1);
    CHECK(nResolved == 1);
    CHECK(DT::FindCalcCode(Str(sz, "inner sight"), &nResolved, 1, 3) == 2);  // names ignore case
    CHECK(nResolved == 1);
    CHECK(DT::FindCalcCode(Str(sz, "ln12"), &nResolved, 1, 3) == 0);
    CHECK(nResolved == 0);
    CHECK(DT::FindCalcCode(Str(sz, "x"), &nResolved, 1, 3) == 1);
    CHECK(DT::FindCalcCode(Str(sz, "ab"), &nResolved, 1, 3) == 2);
    CHECK(DT::FindCalcCode(Str(sz, "abc"), &nResolved, 1, 3) == 3);
    CHECK(DT::FindCalcCode(Str(sz, ""), &nResolved, 1, 3) == 4);
    CHECK(DT::FindCalcCode(Str(sz, "abcdef"), &nResolved, 1, 3) == 5);  // cut to four
    CHECK(DT::FindCalcCode(Str(sz, "mps"), &nResolved, 1, 3) == -1);
    // sklvl(): keyword 6, the same links.
    nResolved = -1;
    CHECK(DT::FindCalcCode(Str(sz, "Magic Arrow"), &nResolved, 1, 6) == 0);
    CHECK(nResolved == 1);
    CHECK(DT::FindCalcCode(Str(sz, "abc"), &nResolved, 1, 6) == 3);
    CHECK(nResolved == 0);
    // miss(): keyword 4, missiles then missile calc.
    CHECK(DT::FindCalcCode(Str(sz, "javelin"), &nResolved, 1, 4) == 2);
    CHECK(nResolved == 1);
    CHECK(DT::FindCalcCode(Str(sz, "mps"), &nResolved, 1, 4) == 0);
    CHECK(nResolved == 0);
    CHECK(DT::FindCalcCode(Str(sz, "q"), &nResolved, 1, 4) == 1);
    CHECK(DT::FindCalcCode(Str(sz, "dm12"), &nResolved, 1, 4) == 2);
    CHECK(DT::FindCalcCode(Str(sz, "ln12"), &nResolved, 1, 4) == -1);
    // Outside a function call: always the skill calc codes, names not consulted.
    nResolved = -1;
    CHECK(DT::FindCalcCode(Str(sz, "Fire Arrow"), &nResolved, 0, 0) == -1);
    CHECK(nResolved == 0);
    CHECK(DT::FindCalcCode(Str(sz, "ln12"), &nResolved, 0, 0) == 0);
    CHECK(DT::FindCalcCode(Str(sz, "x"), &nResolved, 0, 3) == 1);
    CHECK(DT::FindCalcCode(Str(sz, "ab"), &nResolved, 2, 0) == 2);
    CHECK(DT::FindCalcCode(Str(sz, "abc"), &nResolved, 1, 0) == 3);
    CHECK(DT::FindCalcCode(Str(sz, ""), &nResolved, 0, 0) == 4);
    CHECK(DT::FindCalcCode(Str(sz, "abcdz"), &nResolved, 0, 0) == 5);
}

// CheckCalcCode (the missile tables' resolver): skill() names come from the skills header link,
// miss() names from the missiles link, and the rest from the missile calc codes, except an
// unknown skill() name, which is a skill calc code.
TEST_CASE("d2common: missile calc names resolve to skills, missiles or calc codes") {
    ENGINE_TEST_REQUIRE_DATA();
    LinkSwap a(&D2DataTableTxtStrc::pTxtSkillsHeaderLink, NewNameLink(kSkills, (int)_countof(kSkills)));
    LinkSwap b(&D2DataTableTxtStrc::pTxtMissilesLink, NewNameLink(kMissiles, (int)_countof(kMissiles)));
    LinkSwap c(&D2DataTableTxtStrc::pTxtSkillCalcLink, NewCodeLink(kSkillCalc, (int)_countof(kSkillCalc)));
    LinkSwap d(&D2DataTableTxtStrc::pTxtMissCalcLink, NewCodeLink(kMissCalc, (int)_countof(kMissCalc)));
    char sz[32];
    int nResolved = -1;
    CHECK(Miss::CheckCalcCode(Str(sz, "Inner Sight"), &nResolved, 1, 3) == 2);
    CHECK(nResolved == 1);
    CHECK(Miss::CheckCalcCode(Str(sz, "abc"), &nResolved, 1, 3) == 3);
    CHECK(nResolved == 0);
    CHECK(Miss::CheckCalcCode(Str(sz, "bighead1"), &nResolved, 1, 4) == 3);
    CHECK(nResolved == 1);
    CHECK(Miss::CheckCalcCode(Str(sz, "dm12"), &nResolved, 1, 4) == 2);
    CHECK(nResolved == 0);
    CHECK(Miss::CheckCalcCode(Str(sz, "ln12"), &nResolved, 1, 4) == -1);
    // Anything else: the missile calc codes, padded or cut to four characters.
    CHECK(Miss::CheckCalcCode(Str(sz, "mps"), &nResolved, 0, 0) == 0);
    CHECK(Miss::CheckCalcCode(Str(sz, "q"), &nResolved, 1, 5) == 1);
    CHECK(Miss::CheckCalcCode(Str(sz, "zz"), &nResolved, 2, 3) == 3);
    CHECK(Miss::CheckCalcCode(Str(sz, "dm123"), &nResolved, 0, 0) == 2);
    CHECK(Miss::CheckCalcCode(Str(sz, ""), &nResolved, 0, 0) == -1);
    CHECK(nResolved == 0);
}

// MissileCalcLinker compiles a missiles.txt formula into the missile code buffer and stores its
// offset; no record, nothing; no text or one that does not parse, -1. The buffer size is put back.
TEST_CASE("d2common: missile formulas compile into the missile code buffer") {
    ENGINE_TEST_REQUIRE_DATA();
    D2DataTableTxtStrc * t = Data();
    LinkSwap a(&D2DataTableTxtStrc::pTxtSkillsHeaderLink, NewNameLink(kSkills, (int)_countof(kSkills)));
    LinkSwap b(&D2DataTableTxtStrc::pTxtMissilesLink, NewNameLink(kMissiles, (int)_countof(kMissiles)));
    LinkSwap c(&D2DataTableTxtStrc::pTxtSkillCalcLink, NewCodeLink(kSkillCalc, (int)_countof(kSkillCalc)));
    LinkSwap d(&D2DataTableTxtStrc::pTxtMissCalcLink, NewCodeLink(kMissCalc, (int)_countof(kMissCalc)));
    int32_t aRecord[3];
    memset(aRecord, 0x11, sizeof(aRecord));
    char sz[32];
    Miss::MissileCalcLinker(Str(sz, "1+2"), nullptr, 0, 4, 0, 0);
    Miss::MissileCalcLinker(nullptr, aRecord, 0, 4, 0, 0);
    CHECK(aRecord[0] == -1);
    Miss::MissileCalcLinker(Str(sz, ""), aRecord, 4, 4, 0, 0);
    CHECK(aRecord[1] == -1);
    const int nSize = t->nMissCodeSize;
    Miss::MissileCalcLinker(Str(sz, "(dm12)*3"), aRecord, 8, 4, 0, 0);
    CHECK(aRecord[2] == nSize);
    const int nGrown = t->nMissCodeSize;
    CHECK(nGrown > nSize);
    const int nFirst = nGrown - nSize;
    Miss::MissileCalcLinker(Str(sz, "(dm12)*3"), aRecord, 8, 4, 0, 0);
    CHECK(aRecord[2] == nGrown);
    const int nSecond = t->nMissCodeSize - nGrown;
    CHECK(nSecond == nFirst);  // the same formula, the same code
    t->nMissCodeSize = nSize;
}

// ParseMonStatsField with a monster mode code link (the modes in order DT NU WL GH A1 A2 BL SC S1
// S2 S3 S4 DD KB SQ RN): a name of up to three characters that is a mode other than 14 (sequence)
// is that mode, with no sequence; anything else is mode 14 and a monseq.txt lookup.
TEST_CASE("d2common: a monstats skill mode code names a monster mode") {
    ENGINE_TEST_REQUIRE_DATA();
    REQUIRE(Data()->pTxtMonSeqLink != nullptr);
    const char * const kModes[] = {"DT", "NU", "WL", "GH", "A1", "A2", "BL", "SC",
                                   "S1", "S2", "S3", "S4", "DD", "KB", "SQ", "RN"};
    LinkSwap a(&D2DataTableTxtStrc::pTxtMonModeLink, NewCodeLink(kModes, (int)_countof(kModes)));
    char aRecord[0x1a0];
    memset(aRecord, 0, sizeof(aRecord));
    const int16_t nSkill = 12;
    for (int i = 0; i < 8; ++i) {
        memcpy(aRecord + 0x170 + 2 * i, &nSkill, sizeof(nSkill));
    }
    char sz[16];
    MT::ParseMonStatsField(Str(sz, "A1"), aRecord, 0, 0, 0, 0);
    CHECK(aRecord[0x180] == 4);
    CHECK(ShortAt(aRecord + 0x188) == -1);
    MT::ParseMonStatsField(Str(sz, "RN"), aRecord, 7, 0, 0, 0);
    CHECK(aRecord[0x187] == 15);
    CHECK(ShortAt(aRecord + 0x188 + 2 * 7) == -1);
    MT::ParseMonStatsField(Str(sz, "DT"), aRecord, 2, 0, 0, 0);
    CHECK(aRecord[0x182] == 0);
    // The sequence mode itself, a one-letter, an empty and a three-letter name no mode has: all
    // sequences, and monseq.txt has none of these names.
    MT::ParseMonStatsField(Str(sz, "SQ"), aRecord, 1, 0, 0, 0);
    CHECK(aRecord[0x181] == 14);
    CHECK(ShortAt(aRecord + 0x188 + 2) == -1);
    MT::ParseMonStatsField(Str(sz, "Q"), aRecord, 3, 0, 0, 0);
    CHECK(aRecord[0x183] == 14);
    CHECK(ShortAt(aRecord + 0x188 + 2 * 3) == -1);
    MT::ParseMonStatsField(Str(sz, ""), aRecord, 4, 0, 0, 0);
    CHECK(aRecord[0x184] == 14);
    MT::ParseMonStatsField(Str(sz, "QQQ"), aRecord, 5, 0, 0, 0);
    CHECK(aRecord[0x185] == 14);
    CHECK(ShortAt(aRecord + 0x188 + 2 * 5) == -1);
}

// LinkerMonsterPreset (monpreset.txt Place): a super unique name is type 2, a monstats name type
// 1, a monplace name type 0, each with its row; a name none of them holds stays type 0, row 0.
TEST_CASE("d2common: preset places resolve to super uniques, monsters or places") {
    ENGINE_TEST_REQUIRE_DATA();
    const char * const kSuper[] = {"Bishibosh", "Bonebreak", "Coldcrow"};
    const char * const kMonStats[] = {"skeleton1", "zombie1", "bighead1"};
    const char * const kPlace[] = {"fallenshaman", "trap1", "npc_pack"};
    LinkSwap a(&D2DataTableTxtStrc::pTxtSuperUniquesLink, NewNameLink(kSuper, (int)_countof(kSuper)));
    LinkSwap b(&D2DataTableTxtStrc::pTxtMonStatsLink, NewNameLink(kMonStats, (int)_countof(kMonStats)));
    LinkSwap c(&D2DataTableTxtStrc::pTxtMonPlaceLink, NewNameLink(kPlace, (int)_countof(kPlace)));
    char aRecord[4];
    char sz[32];
    memset(aRecord, 0x55, sizeof(aRecord));
    MT::LinkerMonsterPreset(Str(sz, "Coldcrow"), aRecord, 0, 0, 0, 0);
    CHECK(aRecord[1] == 2);
    CHECK(ShortAt(aRecord + 2) == 2);
    CHECK(aRecord[0] == 0x55);  // byte 0 is the act, not the linker's
    MT::LinkerMonsterPreset(Str(sz, "zombie1"), aRecord, 0, 0, 0, 0);
    CHECK(aRecord[1] == 1);
    CHECK(ShortAt(aRecord + 2) == 1);
    MT::LinkerMonsterPreset(Str(sz, "npc_pack"), aRecord, 0, 0, 0, 0);
    CHECK(aRecord[1] == 0);
    CHECK(ShortAt(aRecord + 2) == 2);
    MT::LinkerMonsterPreset(Str(sz, "no such place"), aRecord, 0, 0, 0, 0);
    CHECK(aRecord[1] == 0);
    CHECK(ShortAt(aRecord + 2) == 0);
}

// ParseSkillMonTypeOrStateId: a name is looked up in the skills, montype and states links in that
// order, the first that holds it giving its row.
TEST_CASE("d2common: a par column name resolves to a skill, a monster type or a state") {
    ENGINE_TEST_REQUIRE_DATA();
    const char * const kMonType[] = {"undead", "demon", "fallen"};
    const char * const kStates[] = {"freeze", "poison", "resistfire", "Fire Arrow"};
    LinkSwap a(&D2DataTableTxtStrc::pTxtSkillsLink, NewNameLink(kSkills, (int)_countof(kSkills)));
    LinkSwap b(&D2DataTableTxtStrc::pTxtMonTypeLink, NewNameLink(kMonType, (int)_countof(kMonType)));
    LinkSwap c(&D2DataTableTxtStrc::pTxtStatesLink, NewNameLink(kStates, (int)_countof(kStates)));
    int32_t aRecord[2];
    memset(aRecord, 0x5a, sizeof(aRecord));
    char sz[32];
    IT::ParseSkillMonTypeOrStateId(Str(sz, "Inner Sight"), (char *)aRecord, 4, 4, 0, 0);
    CHECK(aRecord[1] == 2);
    IT::ParseSkillMonTypeOrStateId(Str(sz, "Fire Arrow"), (char *)aRecord, 4, 4, 0, 0);
    CHECK(aRecord[1] == 1);  // the skill wins over the state of the same name
    IT::ParseSkillMonTypeOrStateId(Str(sz, "demon"), (char *)aRecord, 4, 4, 0, 0);
    CHECK(aRecord[1] == 1);
    IT::ParseSkillMonTypeOrStateId(Str(sz, "resistfire"), (char *)aRecord, 4, 4, 0, 0);
    CHECK(aRecord[1] == 2);
    IT::ParseSkillMonTypeOrStateId(Str(sz, "nothing"), (char *)aRecord, 4, 4, 0, 0);
    CHECK(aRecord[1] == 0);
    CHECK(aRecord[0] == 0x5a5a5a5a);
}

// ParseItemStatCostOrBase: a name the itemstatcost link holds is its stat, type 1.
TEST_CASE("d2common: a properties stat column names a stat") {
    ENGINE_TEST_REQUIRE_DATA();
    const char * const kStats[] = {"strength", "energy", "dexterity", "vitality"};
    LinkSwap a(&D2DataTableTxtStrc::pTxtItemStatCostLink, NewNameLink(kStats, (int)_countof(kStats)));
    char sz[32];
    int32_t nType = 0;
    CHECK(IT::ParseItemStatCostOrBase(Str(sz, "dexterity"), &nType, 1, 3) == 2);
    CHECK(nType == 1);
    nType = 7;
    CHECK(IT::ParseItemStatCostOrBase(Str(sz, "base"), &nType, 1, 3) == 1);
    CHECK(nType == 0);
    // FindCalcCode's stat() reads the same link.
    int nResolved = 0;
    CHECK(DT::FindCalcCode(Str(sz, "vitality"), &nResolved, 1, 5) == 3);
    CHECK(nResolved == 1);
}
