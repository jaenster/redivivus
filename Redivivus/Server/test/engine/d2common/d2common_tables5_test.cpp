// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's data tables, fifth round: the token table getters (TokTbls.cpp), the inventory panel
// rectangles (InvTbls.cpp), arena.txt and chartemplate.txt (Arena.cpp), AnimData lookups
// (AnimTbls.cpp), the automap cell picker (LvlTbls.cpp), the hireling row search (MonsterTbls.cpp)
// and DataTbls.cpp's buffer and name helpers. Expected values come from the 1.13c/1.14d txt tables.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2Common.globals.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/AnimTbls.h"
#include "Source/D2Common/DataTbls/ArenaTbls.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/DataTbls/LvlTbls.h"
#include "Source/D2Common/DataTbls/LvlTbls.data.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/DataTbls/TokTbls.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <string.h>

namespace Tok = D2Common::DATATBLS::TokTbls;
namespace Arena = D2Common::DATATBLS::ArenaTbls;
namespace Anim = D2Common::DATATBLS::AnimTbls;
namespace Lvl = D2Common::DATATBLS::LvlTbls;
namespace MT = D2Common::DATATBLS::MonsterTbls;
namespace DT = D2Common::DATATBLS::DataTbls;
namespace IT = D2Common::DATATBLS::ItemTbls;

namespace {

D2DataTableTxtStrc * Data() {
    return D2Common::ITEMS::Items::sgptDataTable;
}

uint32_t SizeAt(void * p) {
    uint32_t n;
    memcpy(&n, p, sizeof(n));
    return n;
}

// The first two characters of a token column (RAW4: the rest is padding).
bool TokenIs(const char * pToken, const char * sz) {
    return pToken[0] == sz[0] && pToken[1] == sz[1];
}

// The same for a three-character token.
bool Token3Is(const char * pToken, const char * sz) {
    return TokenIs(pToken, sz) && pToken[2] == sz[2];
}

// The AnimData record named sz (upper case, at most 8 characters), found by walking its bucket:
// the bucket is the low byte of the sum of the name's bytes (AnimTbls.cpp AnimDataHashName).
D2AnimDataRecordStrc * FindAnimRecord(const char * sz) {
    char aName[8];
    memset(aName, 0, sizeof(aName));
    strncpy(aName, sz, sizeof(aName));
    int nHash = 0;
    for (const char * p = sz; *p; ++p) {
        nHash += (uint8_t)*p;
    }
    D2AnimDataBucketStrc * pBucket = DT::AnimTblsGet()->pHashTable[nHash & 0xff];
    int nCount = 0;
    memcpy(&nCount, &pBucket->nCount, sizeof(nCount));
    for (int i = 0; i < nCount; ++i) {
        D2AnimDataRecordStrc * pRecord = &pBucket->aRecords[i];
        if (memcmp(pRecord->szAnimDataName, aName, sizeof(aName)) == 0) {
            return pRecord;
        }
    }
    return nullptr;
}

}  // namespace

// plrtype.txt (7 rows once the Expansion marker is dropped) and plrmode.txt (20 rows) share one
// allocation: mode index 0 reads it from the start (the types), 1 from the modes. The bound is the
// two counts together, 27.
TEST_CASE("d2common: player type and mode token rows") {
    ENGINE_TEST_REQUIRE_DATA();
    CHECK(SizeAt(IT::GetPlrTypeModeDataTables()) == 27u);
    D2PlrTypeModeTxt * p = Tok::TxtGetPlrTypeModeLine(0, 0);
    REQUIRE(p != nullptr);
    CHECK(strcmp(p->szName, "Amazon") == 0);
    CHECK(TokenIs(p->szToken, "AM"));
    p = Tok::TxtGetPlrTypeModeLine(3, 0);
    REQUIRE(p != nullptr);
    CHECK(strcmp(p->szName, "Paladin") == 0);
    CHECK(TokenIs(p->szToken, "PA"));
    p = Tok::TxtGetPlrTypeModeLine(5, 0);  // Druid, after the dropped Expansion row
    REQUIRE(p != nullptr);
    CHECK(TokenIs(p->szToken, "DZ"));
    p = Tok::TxtGetPlrTypeModeLine(0, 1);
    REQUIRE(p != nullptr);
    CHECK(strcmp(p->szName, "Death") == 0);
    CHECK(TokenIs(p->szToken, "DT"));
    p = Tok::TxtGetPlrTypeModeLine(2, 1);
    REQUIRE(p != nullptr);
    CHECK(strcmp(p->szName, "Walk") == 0);
    CHECK(TokenIs(p->szToken, "WL"));
    // Past the bound, or another mode index: none.
    CHECK(Tok::TxtGetPlrTypeModeLine(27, 0) == nullptr);
    CHECK(Tok::TxtGetPlrTypeModeLine(0xffffffffu, 1) == nullptr);
    CHECK(Tok::TxtGetPlrTypeModeLine(0, 2) == nullptr);
}

// monmode.txt: 16 rows, its names lower case (death, neutral, walk, ...); both mode indexes read
// the same table.
TEST_CASE("d2common: monster mode token rows") {
    ENGINE_TEST_REQUIRE_DATA();
    CHECK(SizeAt(IT::GetMonModeDataTables()) == 16u);
    D2MonModeTxt * p = Tok::TxtGetMonModeLine(0, 0);
    REQUIRE(p != nullptr);
    CHECK(strcmp(p->name, "death") == 0);
    CHECK(TokenIs(p->token, "DT"));
    CHECK(Tok::TxtGetMonModeLine(4, 1) == Tok::TxtGetMonModeLine(4, 0));
    p = Tok::TxtGetMonModeLine(4, 1);
    REQUIRE(p != nullptr);
    CHECK(strcmp(p->name, "attack1") == 0);
    CHECK(TokenIs(p->token, "A1"));
    p = Tok::TxtGetMonModeLine(15, 0);
    REQUIRE(p != nullptr);
    CHECK(strcmp(p->name, "run") == 0);
    CHECK(TokenIs(p->token, "RN"));
    CHECK(Tok::TxtGetMonModeLine(16, 0) == nullptr);
    CHECK(Tok::TxtGetMonModeLine(0, 2) == nullptr);
}

// objtype.txt (574 rows less the Expansion marker, 573) and objmode.txt (8 rows) share one
// allocation the way the player tables do: 581 together.
TEST_CASE("d2common: object type and mode token rows") {
    ENGINE_TEST_REQUIRE_DATA();
    CHECK(SizeAt(IT::GetObjTypeModeDataTables()) == 581u);
    D2ObjTypeTxt * p = Tok::TxtGetObjTypeModeLine(0, 0);
    REQUIRE(p != nullptr);
    CHECK(strcmp(p->name, "Not Used") == 0);
    p = Tok::TxtGetObjTypeModeLine(1, 0);
    REQUIRE(p != nullptr);
    CHECK(strcmp(p->name, "Casket #5") == 0);
    CHECK(TokenIs(p->token, "C5"));
    p = Tok::TxtGetObjTypeModeLine(0, 1);
    REQUIRE(p != nullptr);
    CHECK(strcmp(p->name, "Neutral") == 0);
    CHECK(TokenIs(p->token, "NU"));
    p = Tok::TxtGetObjTypeModeLine(2, 1);
    REQUIRE(p != nullptr);
    CHECK(strcmp(p->name, "Opened") == 0);
    CHECK(TokenIs(p->token, "ON"));
    // The modes follow the types in the one allocation.
    CHECK((char *)Tok::TxtGetObjTypeModeLine(0, 1) == (char *)Tok::TxtGetObjTypeModeLine(573, 0));
    CHECK(Tok::TxtGetObjTypeModeLine(581, 0) == nullptr);
    CHECK(Tok::TxtGetObjTypeModeLine(0, 5) == nullptr);
}

// composit.txt: HD TR LG RA LA RH LH SH S1..S8; armtype.txt: lit med hvy.
TEST_CASE("d2common: composit and armor type token rows") {
    ENGINE_TEST_REQUIRE_DATA();
    D2CompositTxt * pComp = Tok::TxtCompositGetLine(0);
    CHECK(strcmp(pComp->name, "Head") == 0);
    CHECK(TokenIs(pComp->token, "HD"));
    pComp = Tok::TxtCompositGetLine(7);
    CHECK(strcmp(pComp->name, "Shield") == 0);
    CHECK(TokenIs(pComp->token, "SH"));
    pComp = Tok::TxtCompositGetLine(15);
    CHECK(TokenIs(pComp->token, "S8"));
    D2ArmTypeTxt * pArm = Tok::TxtGetArmTypeLine(0);
    CHECK(strcmp(pArm->name, "Lite") == 0);
    CHECK(Token3Is(pArm->token, "lit"));
    pArm = Tok::TxtGetArmTypeLine(2);
    CHECK(strcmp(pArm->name, "Heavy") == 0);
    CHECK(Token3Is(pArm->token, "hvy"));
}

// inventory.txt: row = screen mode * 16 + page, the Expansion marker dropped (32 rows). Page 0 is
// the Amazon panel, 13 the hireling's, 15 the Assassin's; mode 1 is the 800x600 copy.
TEST_CASE("d2common: inventory panel rectangles by page and screen mode") {
    ENGINE_TEST_REQUIRE_DATA();
    D2InventoryScreenCoordinates r;
    memset(&r, 0, sizeof(r));
    Tok::GetInvDimensions(0, 0, &r);
    CHECK(r.nLeft == 320);
    CHECK(r.nRight == 640);
    CHECK(r.nTop == 0);
    CHECK(r.nBottom == 441);
    Tok::GetInvDimensions(0, 1, &r);
    CHECK(r.nLeft == 400);
    CHECK(r.nRight == 720);
    CHECK(r.nTop == 60);
    CHECK(r.nBottom == 501);
    Tok::GetInvDimensions(13, 0, &r);  // Hireling: no panel of its own
    CHECK(r.nLeft == -1);
    CHECK(r.nBottom == -1);
    Tok::GetInvDimensions(15, 1, &r);  // Assassin2, the last row
    CHECK(r.nLeft == 400);
    CHECK(r.nBottom == 501);
}

// The body slots follow rArm in column order (rArm torso lArm head neck rHand lHand belt feet
// gloves), 0x14 bytes apart.
TEST_CASE("d2common: inventory body slot rectangles") {
    ENGINE_TEST_REQUIRE_DATA();
    D2InventoryEntryStrc e;
    memset(&e, 0, sizeof(e));
    Tok::GetBodyDimensions(0, 0, &e, 0);  // Amazon rArm
    CHECK(e.nLeft == 340);
    CHECK(e.nRight == 395);
    CHECK(e.nTop == 47);
    CHECK(e.nBottom == 159);
    uint8_t nW = e.nWidth;
    uint8_t nH = e.nHeight;
    CHECK(nW == 55);
    CHECK(nH == 112);
    Tok::GetBodyDimensions(0, 0, &e, 1);  // torso
    CHECK(e.nLeft == 453);
    CHECK(e.nBottom == 159);
    nW = e.nWidth;
    nH = e.nHeight;
    CHECK(nW == 56);
    CHECK(nH == 82);
    Tok::GetBodyDimensions(0, 0, &e, 3);  // head
    CHECK(e.nLeft == 455);
    CHECK(e.nTop == 8);
    Tok::GetBodyDimensions(0, 0, &e, 7);  // belt
    CHECK(e.nLeft == 456);
    CHECK(e.nTop == 179);
    nH = e.nHeight;
    CHECK(nH == 25);
    Tok::GetBodyDimensions(0, 0, &e, 9);  // gloves
    CHECK(e.nLeft == 341);
    CHECK(e.nRight == 395);
    CHECK(e.nTop == 181);
    CHECK(e.nBottom == 234);
    Tok::GetBodyDimensions(13, 0, &e, 0);  // the hireling's weapon slot
    CHECK(e.nLeft == 20);
    CHECK(e.nRight == 75);
    Tok::GetBodyDimensions(14, 1, &e, 3);  // Druid2 head
    CHECK(e.nLeft == 535);
    CHECK(e.nTop == 68);
    Tok::GetBodyDimensions(5, 0, &e, 9);  // Monster page: no gloves
    CHECK(e.nLeft == -1);
    CHECK(e.nBottom == -1);
}

// arena.txt has one row, Deathmatch.
TEST_CASE("d2common: arena scoring row") {
    ENGINE_TEST_REQUIRE_DATA();
    D2ArenaTxt * p = Arena::GetArenaTxtRecord(0);
    REQUIRE(p != nullptr);
    CHECK(p->dwSuicide == -6);
    CHECK(p->dwPlayerKill == 2);
    CHECK(p->dwPlayerKillPercent == 10);
    CHECK(p->dwMonsterKill == 1);
    CHECK(p->dwPlayerDeath == -2);
    CHECK(p->dwPlayerDeathPercent == -10);
    CHECK(p->dwMonsterDeath == -1);
}

// chartemplate.txt: 15 templates at level 3 (rows 0-14), 15 at level 9 (rows 15-29). Template n of a
// level is row first-of-level + n - 1; class is the playerclass index (ama 0 .. bar 4).
TEST_CASE("d2common: arena character templates by level") {
    ENGINE_TEST_REQUIRE_DATA();
    D2CharTemplateTxt * p = Arena::CharTemplateGetLine(1, 3);  // Amazon Bow
    REQUIRE(p != nullptr);
    uint8_t n = p->level;
    CHECK(n == 3);
    n = p->_class;
    CHECK(n == 0);
    int8_t c = p->str;
    CHECK(c == 22);
    c = p->dex;
    CHECK(c == 32);
    p = Arena::CharTemplateGetLine(4, 3);  // Sorceress Fire
    n = p->_class;
    CHECK(n == 1);
    c = p->str;
    CHECK(c == 10);
    p = Arena::CharTemplateGetLine(1, 9);  // Amazon Bow, level 9
    n = p->level;
    CHECK(n == 9);
    c = p->str;
    CHECK(c == 20);
    c = p->dex;
    CHECK(c == 25);
    p = Arena::CharTemplateGetLine(15, 9);  // the last row, Barbarian
    n = p->level;
    CHECK(n == 9);
    n = p->_class;
    CHECK(n == 4);
    c = p->str;
    CHECK(c == 35);
    CHECK(Arena::GetClassFromCharTemplateTxt(7, 3) == 2u);   // Necromancer
    CHECK(Arena::GetClassFromCharTemplateTxt(10, 3) == 3u);  // Paladin heal
    CHECK(Arena::GetClassFromCharTemplateTxt(13, 3) == 4u);  // Barbarian axe
    CHECK(Arena::GetClassFromCharTemplateTxt(15, 9) == 4u);
    // A level no row has indexes from row 0.
    CHECK(Arena::CharTemplateGetLine(1, 0) == Arena::CharTemplateGetLine(1, 3));
}

// AnimDataGetFramesSpeedAndTrigger upper-cases the name in place, finds its record by the byte-sum
// bucket and returns its frames, speed and first flagged (action) frame. An attack has one.
TEST_CASE("d2common: anim data frames, speed and trigger by name") {
    ENGINE_TEST_REQUIRE_DATA();
    REQUIRE(DT::AnimTblsGet() != nullptr);
    D2AnimDataRecordStrc * pRecord = FindAnimRecord("AMA1HTH");
    REQUIRE(pRecord != nullptr);
    int nFrames = 0;
    memcpy(&nFrames, &pRecord->nFrames, sizeof(nFrames));
    uint32_t nSpeed = 0;
    memcpy(&nSpeed, &pRecord->nAnimSpeed, sizeof(nSpeed));
    REQUIRE(nFrames > 0);
    uint32_t nExpectTrigger = 0;
    while (nExpectTrigger < (uint32_t)nFrames && nExpectTrigger < 0x90 && !pRecord->pFrameFlags[nExpectTrigger]) {
        ++nExpectTrigger;
    }
    CHECK(nExpectTrigger < (uint32_t)nFrames);

    char szName[16];
    memset(szName, 0, sizeof(szName));
    strcpy(szName, "ama1hth");
    uint32_t nGotFrames = 0;
    int nGotSpeed = 0;
    uint32_t nGotTrigger = 0;
    CHECK(Anim::AnimDataGetFramesSpeedAndTrigger(szName, &nGotFrames, &nGotSpeed, &nGotTrigger) == TRUE);
    CHECK(strcmp(szName, "AMA1HTH") == 0);
    CHECK(nGotFrames == (uint32_t)nFrames);
    CHECK((uint32_t)nGotSpeed == nSpeed);
    CHECK(nGotTrigger == nExpectTrigger);

    // A name AnimData.d2 does not hold: the default record, 0x800 frames at speed 0x100
    // (AllocTxtAnimTbls), its trigger the frame count.
    memset(szName, 0, sizeof(szName));
    strcpy(szName, "QQ9ZQQ9");
    REQUIRE(FindAnimRecord("QQ9ZQQ9") == nullptr);
    CHECK(Anim::AnimDataGetFramesSpeedAndTrigger(szName, &nGotFrames, &nGotSpeed, &nGotTrigger) == FALSE);
    CHECK(nGotFrames == 0x800u);
    CHECK(nGotSpeed == 0x100);
    CHECK(nGotTrigger == 0x800u);
}

// GetRandomCellNo walks the automap.txt rows of a level type for the first that matches the tile
// (fl = 0), the style and the sequence range, and picks one of its cells with the automap seed.
// Rows of "1 Town" (type 1) fl: style 2 seq 4-7 is cell 4 alone, style 4 seq 7 is 73, style 8
// seq 8 is 405, style 0 seq 1-46 is one of 0-3. "5 Town" (type 29) has no rows.
TEST_CASE("d2common: automap cells by level type, tile, style and sequence") {
    ENGINE_TEST_REQUIRE_DATA();
    const D2SeedStrc sSaved = Lvl::gsAutoMapSeed;
    CHECK(Lvl::GetRandomCellNo(1, 0, 2, 5) == 4);
    CHECK(Lvl::GetRandomCellNo(1, 0, 4, 7) == 73);
    CHECK(Lvl::GetRandomCellNo(1, 0, 8, 8) == 405);
    for (int i = 0; i < 8; ++i) {
        const int n = Lvl::GetRandomCellNo(1, 0, 0, 10);
        CHECK(n >= 0);
        CHECK(n <= 3);
    }
    // No 1 Town fl row has style 77, and 5 Town has none at all.
    CHECK(Lvl::GetRandomCellNo(1, 0, 77, 0) == -1);
    CHECK(Lvl::GetRandomCellNo(29, 0, 0, 0) == -1);
    Lvl::gsAutoMapSeed = sSaved;
}

// GetHirelingText: no row with the id is none; asked above every level, the search runs to the
// id's last row (the end of the id's run, or of the table).
TEST_CASE("d2common: hireling rows for a missing id and above every level") {
    ENGINE_TEST_REQUIRE_DATA();
    CHECK(MT::GetHirelingText(1, 200, 30) == nullptr);
    CHECK(MT::GetHirelingText(0, 255, 30) == nullptr);
    const int nRows = Data()->nTxtHirelingSize;
    REQUIRE(nRows > 0);
    // Every expansion id, asked at level 99, gives its highest-level row; ids run in order.
    int nChecked = 0;
    for (int nId = 0; nId < 64; ++nId) {
        const D2HirelingTxt * pBest = nullptr;
        for (int i = 0; i < nRows; ++i) {
            const D2HirelingTxt * p = Data()->pTxtHireling + i;
            const int nRowId = p->id;
            const uint16_t nVersion = p->version;
            if (nRowId == nId && nVersion == 100 && (!pBest || p->level >= pBest->level)) {
                pBest = p;
            }
        }
        if (!pBest) {
            continue;
        }
        CAPTURE(nId);
        const D2HirelingTxt * pGot = MT::GetHirelingText(1, nId, 99);
        REQUIRE(pGot != nullptr);
        const int nGotId = pGot->id;
        CHECK(nGotId == nId);
        const int nGotLevel = pGot->level;
        const int nBestLevel = pBest->level;
        CHECK(nGotLevel == nBestLevel);
        ++nChecked;
    }
    CHECK(nChecked >= 10);
}

// AppendDataToBuffer grows the capacity by 0x400 until the data fits and gives up (offset 0,
// nothing copied) once the capacity would reach 0x7fffffff.
TEST_CASE("d2common: appending past the largest buffer gives up") {
    void * pBuffer = nullptr;
    int nSize = 0x7ffffbff;
    int nCapacity = 0x7ffffbff;
    uint8_t b = 1;
    CHECK(DT::AppendDataToBuffer(&pBuffer, &nSize, &nCapacity, &b, sizeof(b)) == 0);
    CHECK(pBuffer == nullptr);
    CHECK(nSize == 0x7ffffbff);
    CHECK(nCapacity == 0x7fffffff);
}

// The class name helpers write nothing past the cleared first byte when the buffer has no room.
TEST_CASE("d2common: class names into an empty buffer") {
    ENGINE_TEST_REQUIRE_DATA();
    char sz[4];
    for (int i = 0; i < 3; ++i) {
        const eD2UnitType eType = i == 0 ? UNIT_PLAYER : (i == 1 ? UNIT_MONSTER : UNIT_OBJECT);
        memset(sz, 'x', sizeof(sz));
        CHECK(DT::GetNameByClassIdAndType(eType, 0, sz, 0) == sz);
        CHECK(sz[0] == '\0');
        CHECK(sz[1] == 'x');
    }
    memset(sz, 'x', sizeof(sz));
    D2UnitStrc u;
    memset(&u, 0, sizeof(u));
    u.eUnitType = UNIT_MISSILE;
    u.nClassId = 7;
    CHECK(DT::GetUnitClassIdToName(&u, sz, 0) == sz);
    CHECK(sz[0] == '\0');
    CHECK(sz[1] == 'x');
}

// LoggingGetLogFile hands out the logging module's file pointer.
TEST_CASE("d2common: the data tables' log file is the logging module's") {
    CHECK((void *)DT::LoggingGetLogFile() == (void *)D2Common::Logging::pLOGFILE);
}
