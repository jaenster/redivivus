// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's table getters, second round (cases of redivivus_engine_test): the calc-expression
// keywords and code lookups of DataTbls.cpp and MissileTbls.cpp, experience.txt and
// difficultylevels.txt, unit names, overlay.txt getters, missile velocity, and the hireling,
// treasure-class, monlvl and lvlwarp/lvlsub/lvltypes lookups of MonsterTbls.cpp and LvlTbls.cpp.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/Fog/Memory.h"
#include "Source/Fog/Src/Excel/Excel.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/D2ParsedTreasureClassStrc.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/DataTbls/LvlTbls.h"
#include "Source/D2Common/DataTbls/MissileTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.inline.h"
#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Common/DataTbls/OverlayTbls.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace Tbls = D2Common::DATATBLS::DataTbls;
namespace Miss = D2Common::DATATBLS::MissileTbls;
namespace Ovl = D2Common::DATATBLS::OverlayTbls;
namespace MonTbls = D2Common::DATATBLS::MonsterTbls;
namespace Lvl = D2Common::DATATBLS::LvlTbls;

// Defined in LvlTbls.cpp (0061c530, no callers) without a header declaration.
namespace D2Common::DATATBLS::LvlTbls {
int GetLvlPrestTxtCount();
}

namespace {

D2DataTableTxtStrc * Data() {
    return D2Common::ITEMS::Items::sgptDataTable;
}

// monstats.txt hcIdx (1.13c/1.14d).
const int kSkeleton1 = 0;
const int kZombie1 = 7;
const int kFallen1 = 19;   // fallen1..fallen5 are 19..23, one class
const int kAkara = 148;
const int kKashya = 150;   // the act 1 hireling seller
const int kGreiz = 198;    // act 2
const int kAsheara = 252;  // act 3
const int kQualKehk = 515; // act 5
const int kRogueHire = 271;
const int kAct2Hire = 338;
const int kAct3Hire = 359;

char * Str(char * pBuf, const char * sz) {
    strcpy(pBuf, sz);
    return pBuf;
}

}  // namespace

// CalcExprParseTokenType (DataTbls.cpp) and MapMissilesTxtKeywordToNumber (1.14d mac 0014669f)
// compare case-insensitively (SStrCmpI); the missile one stops at "miss".
TEST_CASE("d2common: calc keywords map to their function numbers") {
    char sz[16];
    CHECK(Tbls::CalcExprParseTokenType(Str(sz, "min")) == 0);
    CHECK(Tbls::CalcExprParseTokenType(Str(sz, "MAX")) == 1);
    CHECK(Tbls::CalcExprParseTokenType(Str(sz, "Rand")) == 2);
    CHECK(Tbls::CalcExprParseTokenType(Str(sz, "skill")) == 3);
    CHECK(Tbls::CalcExprParseTokenType(Str(sz, "miss")) == 4);
    CHECK(Tbls::CalcExprParseTokenType(Str(sz, "stat")) == 5);
    CHECK(Tbls::CalcExprParseTokenType(Str(sz, "sklvl")) == 6);
    CHECK(Tbls::CalcExprParseTokenType(Str(sz, "skil")) == -1);
    CHECK(Tbls::CalcExprParseTokenType(Str(sz, "")) == -1);

    CHECK(Miss::MapMissilesTxtKeywordToNumber(Str(sz, "min")) == 0);
    CHECK(Miss::MapMissilesTxtKeywordToNumber(Str(sz, "max")) == 1);
    CHECK(Miss::MapMissilesTxtKeywordToNumber(Str(sz, "RAND")) == 2);
    CHECK(Miss::MapMissilesTxtKeywordToNumber(Str(sz, "skill")) == 3);
    CHECK(Miss::MapMissilesTxtKeywordToNumber(Str(sz, "Miss")) == 4);
    CHECK(Miss::MapMissilesTxtKeywordToNumber(Str(sz, "stat")) == -1);   // skills only
    CHECK(Miss::MapMissilesTxtKeywordToNumber(Str(sz, "sklvl")) == -1);

    // sklvl(skill, level, calc) takes three arguments, every other function two.
    for (int i = 0; i < 8; ++i) {
        CAPTURE(i);
        CHECK(Tbls::CalcExprGetArgCount(i) == (i == 6 ? 3 : 2));
    }
}

TEST_CASE("d2common: AppendDataToBuffer grows by 1 KiB and returns each chunk's offset") {
    void * pBuf = nullptr;
    int nSize = 0;
    int nCapacity = 0;
    // 600 bytes per append, but the last call passes 0x800 - 1210 = 838 bytes from the same buffer.
    const int nChunk = 600;
    uint8_t aChunk[0x800 - 1210];
    for (size_t i = 0; i < sizeof(aChunk); ++i) {
        aChunk[i] = (uint8_t)i;
    }
    CHECK(Tbls::AppendDataToBuffer(&pBuf, &nSize, &nCapacity, aChunk, 10) == 0);
    CHECK(nSize == 10);
    CHECK(nCapacity == 0x400);
    REQUIRE(pBuf != nullptr);
    CHECK(Tbls::AppendDataToBuffer(&pBuf, &nSize, &nCapacity, aChunk, nChunk) == 10);
    CHECK(nSize == 610);
    CHECK(nCapacity == 0x400);
    // 610 + 600 passes 0x400: one more step of 0x400; the old bytes are kept.
    CHECK(Tbls::AppendDataToBuffer(&pBuf, &nSize, &nCapacity, aChunk, nChunk) == 610);
    CHECK(nSize == 1210);
    CHECK(nCapacity == 0x800);
    const uint8_t * p = (const uint8_t *)pBuf;
    CHECK(p[9] == 9);
    CHECK(p[10] == 0);
    CHECK(p[10 + 599] == (uint8_t)599);
    CHECK(p[610 + 300] == (uint8_t)300);
    // The size is kept below the capacity: exactly filling it grows it too.
    CHECK(Tbls::AppendDataToBuffer(&pBuf, &nSize, &nCapacity, aChunk, 0x800 - 1210) == 1210);
    CHECK(nCapacity == 0xc00);
    Fog::Memory::FreeServerMemory(nullptr, pBuf, (char *)__FILE__, __LINE__, 0);
}

// experience.txt (1.13c/1.14d): MaxLvl 99 for every class; the next-level thresholds are 0, 500,
// 1500, 3750, 7875, ... and 3520485254 for level 99. ExpRatio is 1024 through level 69, then
// falls towards level 99.
TEST_CASE("d2common: experience thresholds and levels from experience") {
    ENGINE_TEST_REQUIRE_DATA();
    for (int nClass = 0; nClass < 7; ++nClass) {
        CAPTURE(nClass);
        CHECK(Tbls::ExperienceGetMaxLevel(nClass) == 99);
        CHECK(Tbls::ExperienceGetLineLevel(nClass, 0) == 0u);
        CHECK(Tbls::ExperienceGetLineLevel(nClass, 1) == 500u);
        CHECK(Tbls::ExperienceGetLineLevel(nClass, 2) == 1500u);
        CHECK(Tbls::ExperienceGetLineLevel(nClass, 3) == 3750u);
        CHECK(Tbls::ExperienceGetLineLevel(nClass, 4) == 7875u);
        CHECK(Tbls::ExperienceGetLineLevel(nClass, 98) == 3520485254u);
        CHECK(Tbls::GetLevelFromExperience(nClass, 0) == 1);
        CHECK(Tbls::GetLevelFromExperience(nClass, 499) == 1);
        CHECK(Tbls::GetLevelFromExperience(nClass, 500) == 2);
        CHECK(Tbls::GetLevelFromExperience(nClass, 1499) == 2);
        CHECK(Tbls::GetLevelFromExperience(nClass, 1500) == 3);
        CHECK(Tbls::GetLevelFromExperience(nClass, 7875) == 5);
        CHECK(Tbls::GetLevelFromExperience(nClass, 3520485253u) == 98);
        CHECK(Tbls::GetLevelFromExperience(nClass, 3520485254u) == 99);
        CHECK(Tbls::GetLevelFromExperience(nClass, 0xffffffffu) == 99);   // capped at MaxLvl
    }
    // A class outside 0..6 reads the Amazon column.
    CHECK(Tbls::ExperienceGetMaxLevel(-1) == 99);
    CHECK(Tbls::ExperienceGetLineLevel(9, 1) == 500u);
    CHECK(Tbls::GetLevelFromExperience(7, 500) == 2);

    CHECK(Tbls::ExperienceGetExpRatio(1) == 1024u);
    CHECK(Tbls::ExperienceGetExpRatio(69) == 1024u);
    CHECK(Tbls::ExperienceGetExpRatio(100) == 0u);   // past MaxLvl
    DWORD nPrev = Tbls::ExperienceGetExpRatio(1);
    for (int nLevel = 2; nLevel <= 99; ++nLevel) {
        const DWORD nRatio = Tbls::ExperienceGetExpRatio(nLevel);
        CAPTURE(nLevel);
        CHECK(nRatio > 0u);
        CHECK(nRatio <= nPrev);
        nPrev = nRatio;
    }
    CHECK(Tbls::ExperienceGetExpRatio(99) < 1024u);
    // Level 0 and below read the MaxLvl row's ratio.
    CHECK(Tbls::ExperienceGetExpRatio(0) == Tbls::ExperienceGetExpRatio(-5));
}

// difficultylevels.txt (1.13c/1.14d): ResistPenalty 0/-40/-100, DeathExpPenalty 0/5/10.
TEST_CASE("d2common: difficulty rows are clamped to normal..hell") {
    ENGINE_TEST_REQUIRE_DATA();
    REQUIRE(Data()->nTxtDifficultyLevelsSize == 3);
    D2DifficultyLevelsTxt * pNormal = Tbls::GetDifficultyLevels(0);
    D2DifficultyLevelsTxt * pNightmare = Tbls::GetDifficultyLevels(1);
    D2DifficultyLevelsTxt * pHell = Tbls::GetDifficultyLevels(2);
    CHECK(pNormal->ResistPenalty == 0);
    CHECK(pNightmare->ResistPenalty == -40);
    CHECK(pHell->ResistPenalty == -100);
    CHECK(pNormal->DeathExpPenalty == 0);
    CHECK(pNightmare->DeathExpPenalty == 5);
    CHECK(pHell->DeathExpPenalty == 10);
    CHECK(Tbls::GetDifficultyLevels(-3) == pNormal);
    CHECK(Tbls::GetDifficultyLevels(7) == pHell);
}

// GetNameByClassIdAndType (DataTbls.cpp): players by charstats class name, monsters and items by
// their localized name, objects by objects.txt Name, missiles by number. Bad types leave the
// buffer empty.
TEST_CASE("d2common: names of unit classes by type") {
    ENGINE_TEST_REQUIRE_DATA();
    char sz[64];
    CHECK(strcmp(Tbls::GetNameByClassIdAndType(UNIT_PLAYER, 0, sz, sizeof(sz)), "Amazon") == 0);
    CHECK(strcmp(Tbls::GetNameByClassIdAndType(UNIT_PLAYER, 6, sz, sizeof(sz)), "Assassin") == 0);
    CHECK(strcmp(Tbls::GetNameByClassIdAndType(UNIT_PLAYER, 40, sz, sizeof(sz)), "player 40") == 0);
    CHECK(strcmp(Tbls::GetNameByClassIdAndType(UNIT_MISSILE, 17, sz, sizeof(sz)), "missile 17") == 0);
    CHECK(strcmp(Tbls::GetNameByClassIdAndType(UNIT_MONSTER, kAkara, sz, sizeof(sz)), "Akara") == 0);
    CHECK(strcmp(Tbls::GetNameByClassIdAndType(UNIT_MONSTER, -1, sz, sizeof(sz)), "monster -1") == 0);
    // Objects use their objects.txt Name (ObjectsGetLine halts outside the table).
    D2ObjectsTxt * pObject = D2Common::DATATBLS::ObjectTbls::ObjectsGetLine(2);
    REQUIRE(pObject->Name[0] != '\0');
    CHECK(strcmp(Tbls::GetNameByClassIdAndType(UNIT_OBJECT, 2, sz, sizeof(sz)), pObject->Name) == 0);
    CHECK(strcmp(Tbls::GetNameByClassIdAndType(UNIT_ITEM, -1, sz, sizeof(sz)), "item -1") == 0);
    // items.txt "rin" is the Ring.
    const int nRing = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(0x206e6972);
    CHECK(strcmp(Tbls::GetNameByClassIdAndType(UNIT_ITEM, (int16_t)nRing, sz, sizeof(sz)), "Ring") == 0);
    strcpy(sz, "junk");
    CHECK(Tbls::GetNameByClassIdAndType(UNIT_WARP, 0, sz, sizeof(sz))[0] == '\0');

    // The name is cut to the buffer.
    char szSmall[4];
    CHECK(strcmp(Tbls::GetNameByClassIdAndType(UNIT_PLAYER, 0, szSmall, sizeof(szSmall)), "Ama") == 0);
    CHECK(strcmp(Tbls::GetNameByClassIdAndType(UNIT_MISSILE, 123, szSmall, sizeof(szSmall)), "mis") == 0);

    // GetUnitClassIdToName reads the type and class from the unit.
    D2UnitStrc u;
    memset(&u, 0, sizeof(u));
    u.eUnitType = UNIT_PLAYER;
    u.nClassId = 1;
    CHECK(strcmp(Tbls::GetUnitClassIdToName(&u, sz, sizeof(sz)), "Sorceress") == 0);
    u.eUnitType = UNIT_MISSILE;
    u.nClassId = 5;
    CHECK(strcmp(Tbls::GetUnitClassIdToName(&u, sz, sizeof(sz)), "missile 5") == 0);
    u.eUnitType = UNIT_MONSTER;
    u.nClassId = kSkeleton1;
    CHECK(strcmp(Tbls::GetUnitClassIdToName(&u, sz, sizeof(sz)), "Skeleton") == 0);
    u.eUnitType = UNIT_ITEM;
    u.nClassId = nRing;
    CHECK(strcmp(Tbls::GetUnitClassIdToName(&u, sz, sizeof(sz)), "Ring") == 0);
    u.eUnitType = UNIT_OBJECT;
    u.nClassId = 2;
    CHECK(strcmp(Tbls::GetUnitClassIdToName(&u, sz, sizeof(sz)), pObject->Name) == 0);
    u.eUnitType = UNIT_WARP;
    CHECK(Tbls::GetUnitClassIdToName(&u, sz, sizeof(sz))[0] == '\0');
    CHECK(Tbls::GetUnitClassIdToName(nullptr, sz, sizeof(sz))[0] == '\0');
}

// FindStringId returns the string table index of a key, or 0x1506 (5382, the string the game
// shows for a missing key) when the key is unknown.
TEST_CASE("d2common: string keys resolve to string ids") {
    ENGINE_TEST_REQUIRE_DATA();
    char sz[64];
    CHECK(Tbls::FindStringId(Str(sz, "no such string key, really")) == 0x1506);
    const int32_t nId = Tbls::FindStringId(Str(sz, "Skeleton"));
    CHECK(nId != 0x1506);
    CHECK(nId > 0);
    // monstats.txt NameStr of skeleton1 is the key "Skeleton".
    CHECK(MonTbls::MonStatsGetLine(kSkeleton1)->NameStr == (uint16_t)nId);
}

// Every component code (compcode.txt) is a three-character token padded with a space.
TEST_CASE("d2common: component codes are space-padded tokens") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nCodes = Data()->nTxtCompCodeSize;
    REQUIRE(nCodes > 0);
    for (int i = 0; i < nCodes; ++i) {
        const uint32_t n = Tbls::GetCompCodeByIndex(i);
        CAPTURE(i);
        CHECK(n == *(const uint32_t *)Data()->pTxtCompCode[i].code);
        CHECK((n >> 24) == 0x20u);
        CHECK((n & 0xffu) > 0x20u);
    }
    CHECK(Tbls::GetCompCodeByIndex(nCodes) == 0u);
    CHECK(Tbls::GetCompCodeByIndex(0x7fffffff) == 0u);
}

// FindCalcCode (DataTbls.cpp) resolves a calc-expression name. The name links (skills,
// missiles, itemstatcost) are only filled when the tables compile from .txt; loaded from the
// 1.14d .bin files they are empty, so only the stat modifiers, which need no link, are asked
// here, and the code-list fallbacks only when those lists exist.
TEST_CASE("d2common: calc stat modifiers resolve without the name links") {
    ENGINE_TEST_REQUIRE_DATA();
    REQUIRE(Data()->pTxtItemStatCostLink != nullptr);
    char sz[64];
    int nResolved = -1;
    D2TxtLinkStrc * pStatLink = Data()->pTxtItemStatCostLink;
    if (Fog::Src::Excel::GetLinkNodeIndex(pStatLink, Str(sz, "dexterity"), 0) >= 0) {
        CHECK(Tbls::FindCalcCode(Str(sz, "dexterity"), &nResolved, 1, 5) == 2);
        CHECK(nResolved == 1);
    }

    // The stat modifiers: base 1, mod 2, accr (and anything else) 0; never "resolved".
    nResolved = -1;
    CHECK(Tbls::FindCalcCode(Str(sz, "base"), &nResolved, 1, 5) == 1);
    CHECK(nResolved == 0);
    CHECK(Tbls::FindCalcCode(Str(sz, "mod"), &nResolved, 1, 5) == 2);
    CHECK(Tbls::FindCalcCode(Str(sz, "accr"), &nResolved, 1, 5) == 0);
    CHECK(Tbls::FindCalcCode(Str(sz, "qqqq"), &nResolved, 1, 5) == 0);

    // The missile table's checker (1.14d mac 00146770) knows skills (by skill-header link) and
    // missiles; everything else goes to the missile-calc codes.
    // Unknown names fall back to the skill-calc / missile-calc code lists, which have no "zz".
    // Those links are only built when the tables compile from .txt, not from the 1.14d .bin
    // files; without them the fallback would read a null link.
    if (Data()->pTxtSkillCalcLink && Data()->pTxtMissCalcLink) {
        nResolved = -1;
        CHECK(Tbls::FindCalcCode(Str(sz, "zz"), &nResolved, 1, 3) == -1);
        CHECK(nResolved == 0);
        CHECK(Tbls::FindCalcCode(Str(sz, "zz"), &nResolved, 1, 6) == -1);
        CHECK(Tbls::FindCalcCode(Str(sz, "zz"), &nResolved, 1, 4) == -1);
        nResolved = -1;
        CHECK(Tbls::FindCalcCode(Str(sz, "zzz"), &nResolved, 0, 0) == -1);
        CHECK(nResolved == 0);
        CHECK(Tbls::FindCalcCode(Str(sz, ""), &nResolved, 0, 0) == -1);
        CHECK(Tbls::FindCalcCode(Str(sz, "z"), &nResolved, 0, 0) == -1);
        CHECK(Tbls::FindCalcCode(Str(sz, "zzzzz"), &nResolved, 0, 0) == -1);
        nResolved = -1;
        CHECK(Miss::CheckCalcCode(Str(sz, "zz"), &nResolved, 1, 4) == -1);
        CHECK(nResolved == 0);
        CHECK(Miss::CheckCalcCode(Str(sz, ""), &nResolved, 0, 0) == -1);
        CHECK(Miss::CheckCalcCode(Str(sz, "z"), &nResolved, 2, 0) == -1);
        CHECK(Miss::CheckCalcCode(Str(sz, "zzzz"), &nResolved, 1, 0) == -1);
    }
}

// CalcVelocity (1.14d mac 00146be8): Vel + VelLev * level / 8, from missiles.txt.
TEST_CASE("d2common: missile velocity grows by VelLev every eight levels") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nMissiles = Data()->nTxtMissilesSize;
    REQUIRE(nMissiles > 300);
    int nWithVelLev = 0;
    for (int i = 0; i < nMissiles; ++i) {
        const D2MissilesTxt * p = Data()->pTxtMissiles + i;
        const int nVel = p->Vel;
        const int nVelLev = p->VelLev;
        CAPTURE(i);
        CHECK(Miss::CalcVelocity(i, 0) == nVel);
        CHECK(Miss::CalcVelocity(i, 7) == nVel + nVelLev * 7 / 8);
        CHECK(Miss::CalcVelocity(i, 16) == nVel + nVelLev * 2);
        if (nVelLev) {
            ++nWithVelLev;
        }
    }
    CHECK(Miss::CalcVelocity(-1, 10) == 0);
    CHECK(Miss::CalcVelocity(nMissiles, 10) == 0);
    D2MissilesTxt * pFirstMissile = Data()->pTxtMissiles;
    CHECK(Miss::GetMissleById(0) == pFirstMissile);
    CHECK(Miss::GetMissleById(nMissiles) == nullptr);
}

// overlay.txt getters return their own column, and 0 for rows outside the table.
TEST_CASE("d2common: overlay rows read back through their getters") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nOverlays = Data()->nTxtOverlaySize;
    REQUIRE(nOverlays > 100);
    int nLit = 0;
    for (int i = 0; i < nOverlays; ++i) {
        const D2OverlayTxt * p = Data()->pTxtOverlay + i;
        CAPTURE(i);
        const int nFrames = p->Frames;
        const int nXOff = p->Xoffset;
        const int nYOff = p->Yoffset;
        const int n1ofN = p->_1ofN;
        CHECK(Ovl::GetFrames(i) == nFrames);
        CHECK(Ovl::GetPreDraw(i) == (uint32_t)p->PreDraw);
        CHECK(Ovl::GetXOffset(i) == nXOff);
        CHECK(Ovl::GetYOffset(i) == nYOff);
        CHECK(Ovl::GetTrans(i) == (uint32_t)p->Trans);
        CHECK(Ovl::Get1ofN(i) == n1ofN);
        CHECK(Ovl::GetDir(i) == (uint32_t)p->Dir);
        int nInit = -1;
        int nRadius = -1;
        char r = 1;
        char g = 1;
        char b = 1;
        const uint32_t bLit = Ovl::GetLightRadiusAndRGB(i, &nInit, &nRadius, &r, &g, &b);
        const int nTxtInit = p->InitRadius;
        const int nTxtRadius = p->Radius;
        CHECK(nInit == nTxtInit);
        CHECK(nRadius == nTxtRadius);
        CHECK(r == p->Red);
        CHECK(g == p->Green);
        CHECK(b == p->Blue);
        CHECK(bLit == (uint32_t)(nTxtInit != 0 || nTxtRadius != 0));
        nLit += bLit ? 1 : 0;
    }
    CHECK(nLit > 0);   // e.g. the paladin resist-aura casts carry light
    for (int nBad = -1; nBad <= nOverlays; nBad += nOverlays + 1) {
        CAPTURE(nBad);
        CHECK(Ovl::GetFrames(nBad) == 0);
        CHECK(Ovl::GetPreDraw(nBad) == 0u);
        CHECK(Ovl::GetXOffset(nBad) == 0);
        CHECK(Ovl::GetYOffset(nBad) == 0);
        CHECK(Ovl::GetTrans(nBad) == 0u);
        CHECK(Ovl::Get1ofN(nBad) == 0);
        CHECK(Ovl::GetDir(nBad) == 0u);
        int nInit = -1;
        int nRadius = -1;
        char r = 1;
        char g = 1;
        char b = 1;
        CHECK(Ovl::GetLightRadiusAndRGB(nBad, &nInit, &nRadius, &r, &g, &b) == 0u);
        CHECK(nInit == 0);
        CHECK(nRadius == 0);
        CHECK(r == 0);
        CHECK(g == 0);
        CHECK(b == 0);
    }
}

// monstats2.txt component variants: a variant below the count names a compcode, others give 0.
TEST_CASE("d2common: monster component variants resolve to component codes") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc u;
    memset(&u, 0, sizeof(u));
    u.eUnitType = UNIT_MONSTER;
    u.nClassId = kSkeleton1;
    int nTotal = 0;
    for (int nComp = 0; nComp < 16; ++nComp) {
        const int nVariants = Ovl::GetMonStats2Component(kSkeleton1, nComp);
        CAPTURE(nComp);
        CHECK(Ovl::GetComponentsData(&u, (uint32_t)nComp) == (uint32_t)nVariants);
        CHECK(nVariants <= 12);
        nTotal += nVariants;
        for (int v = 0; v < nVariants; ++v) {
            const uint32_t nCode = Ovl::GetMonsterComponentOverlay(kSkeleton1, nComp, v);
            CAPTURE(v);
            CHECK((nCode >> 24) == 0x20u);
            // No room: the unit form gives the same code (the act 2 overrides need a room).
            CHECK(Ovl::MonsterGetComponentOverlay(&u, nComp, v) == nCode);
        }
        CHECK(Ovl::GetMonsterComponentOverlay(kSkeleton1, nComp, nVariants) == 0u);
        CHECK(Ovl::MonsterGetComponentOverlay(&u, nComp, nVariants) == 0u);
    }
    CHECK(nTotal > 0);   // a skeleton draws at least its head and torso
    CHECK(Ovl::GetMonStats2Component(kSkeleton1, 16) == 0);
    CHECK(Ovl::GetMonStats2Component(kSkeleton1, -1) == 0);
    CHECK(Ovl::GetMonStats2Component(-1, 0) == 0);
    CHECK(Ovl::GetMonsterComponentOverlay(kSkeleton1, 16, 0) == 0u);
    CHECK(Ovl::GetMonsterComponentOverlay(-1, 0, 0) == 0u);
    CHECK(Ovl::GetComponentsData(&u, 16) == 0u);
    CHECK(Ovl::MonsterGetComponentOverlay(&u, 16, 0) == 0u);
    CHECK(Ovl::GetComponentsData(nullptr, 0) == 0u);
    CHECK(Ovl::MonsterGetComponentOverlay(nullptr, 0, 0) == 0u);
    u.eUnitType = UNIT_PLAYER;
    CHECK(Ovl::GetComponentsData(&u, 0) == 0u);
    CHECK(Ovl::MonsterGetComponentOverlay(&u, 0, 0) == 0u);
}

// hireling.txt: act 1 rogues (roguehire, sold by Kashya), act 2 (act2hire, Greiz), act 3
// (act3hire, Asheara), act 5 (act5hire1/2, Qual-Kehk); act 4 has none. Difficulty is 1-based in
// the table and 0-based in the lookups.
TEST_CASE("d2common: hireling rows by act, seller and name id") {
    ENGINE_TEST_REQUIRE_DATA();
    struct Row {
        int nAct;      // 0-based
        int nSeller;
        int nClass;
    };
    const Row aRows[] = {
        { 0, kKashya, kRogueHire }, { 1, kGreiz, kAct2Hire }, { 2, kAsheara, kAct3Hire },
    };
    for (size_t i = 0; i < sizeof(aRows) / sizeof(aRows[0]); ++i) {
        CAPTURE(i);
        for (int nDiff = 0; nDiff < 3; ++nDiff) {
            CAPTURE(nDiff);
            D2HirelingTxt * p = MonTbls::GetHirelingDataTable(TRUE, aRows[i].nAct, nDiff, nullptr);
            REQUIRE(p != nullptr);
            const int nClass = p->classId;
            const int nAct = p->act;
            const int nDifficulty = p->difficulty;
            const int nVersion = p->version;
            CHECK(nClass == aRows[i].nClass);
            CHECK(nAct == aRows[i].nAct + 1);
            CHECK(nDifficulty == nDiff + 1);
            CHECK(nVersion == 100);
            // The next row of the same act, difficulty and level, if any, comes later.
            D2HirelingTxt * pNext = MonTbls::GetHirelingDataTable(TRUE, aRows[i].nAct, nDiff, p);
            if (pNext) {
                const int nLevel = p->level;
                const int nNextLevel = pNext->level;
                CHECK(pNext > p);
                CHECK(nNextLevel == nLevel);
            }

            D2HirelingTxt * pSold = MonTbls::GetHirelingEntry(TRUE, aRows[i].nSeller, nDiff, nullptr);
            REQUIRE(pSold != nullptr);
            const int nSoldClass = pSold->classId;
            const int nSeller = pSold->seller;
            CHECK(nSoldClass == aRows[i].nClass);
            CHECK(nSeller == aRows[i].nSeller);
            D2HirelingTxt * pSold2 = MonTbls::GetHirelingEntry(TRUE, aRows[i].nSeller, nDiff, pSold);
            if (pSold2) {
                CHECK(pSold2 > pSold);
            }
        }
    }
    CHECK(MonTbls::GetHirelingDataTable(TRUE, 3, 0, nullptr) == nullptr);   // act 4
    D2HirelingTxt * pBarb = MonTbls::GetHirelingDataTable(TRUE, 4, 0, nullptr);
    REQUIRE(pBarb != nullptr);
    const int nBarbClass = pBarb->classId;
    CHECK((nBarbClass == 560 || nBarbClass == 561));
    D2HirelingTxt * pQual = MonTbls::GetHirelingEntry(TRUE, kQualKehk, 2, nullptr);
    REQUIRE(pQual != nullptr);
    const int nQualClass = pQual->classId;
    CHECK((nQualClass == 560 || nQualClass == 561));
    CHECK(MonTbls::GetHirelingEntry(TRUE, kAkara, 0, nullptr) == nullptr);
    CHECK(MonTbls::GetHirelingDataTable(TRUE, 0, 3, nullptr) == nullptr);

    // Name ids: the rogue rows span a range of merc name strings.
    D2HirelingTxt * pRogue = MonTbls::GetHirelingEntryByClassId(TRUE, kRogueHire, nullptr);
    REQUIRE(pRogue != nullptr);
    const uint16_t nFirst = pRogue->nNameFirst;
    const uint16_t nLast = pRogue->nNameLast;
    CHECK(nFirst <= nLast);
    for (int nName = nFirst; nName <= nLast; nName += (nLast - nFirst) / 2 + 1) {
        D2HirelingTxt * p = MonTbls::GetHirelingEntryByNameId(TRUE, (uint16_t)nName, nullptr);
        REQUIRE(p != nullptr);
        const int nClass = p->classId;
        CHECK(nClass == kRogueHire);
        CHECK(p <= pRogue);
        D2HirelingTxt * pAgain = MonTbls::GetHirelingEntryByNameId(TRUE, (uint16_t)nName, p);
        if (pAgain) {
            CHECK(pAgain > p);
        }
    }
    CHECK(MonTbls::GetHirelingEntryByNameId(TRUE, 0, nullptr) == nullptr);
}

// FreeTransformArrays numbers each monster in its class chain (monstats.txt BaseId/NextInClass):
// fallen1..fallen5 are its first five members, 0..4.
TEST_CASE("d2common: monster upgrade chains are numbered") {
    ENGINE_TEST_REQUIRE_DATA();
    for (int i = 0; i < 5; ++i) {
        uint32_t nMax = 0;
        int32_t nChain = -1;
        CAPTURE(i);
        CHECK(MonTbls::GetUpgradeDataByMonStatsId(kFallen1 + i, &nMax, &nChain) == i);
        CHECK(nChain == i);
        // The chain runs on past fallen5 through NextInClass; every member reports one length.
        uint32_t nFirstMax = 0;
        MonTbls::GetUpgradeDataByMonStatsId(kFallen1, &nFirstMax, nullptr);
        CHECK(nMax == nFirstMax);
        CHECK(nMax >= 5u);
    }
    CHECK(MonTbls::GetUpgradeDataByMonStatsId(kFallen1 + 2, nullptr, nullptr) == 2);
    uint32_t nMax = 9;
    int32_t nChain = 9;
    CHECK(MonTbls::GetUpgradeDataByMonStatsId(-1, &nMax, &nChain) == 0);
    CHECK(nMax == 0u);
    CHECK(nChain == 0);
    CHECK(MonTbls::GetUpgradeDataByMonStatsId(Data()->nTxtMonStatsSize, nullptr, nullptr) == 0);
}

// CalcLevelScaledStats (1.14d mac 00147118): monlvl.txt percentages of the monstats.txt values,
// or the raw values for NoRatio monsters. Champions use the champion columns of monlvl.txt,
// which are never lower. Difficulty and level are clamped.
TEST_CASE("d2common: level-scaled monster stats follow monlvl and clamp their inputs") {
    ENGINE_TEST_REQUIRE_DATA();
    D2MonStatsInitStrc tOut;
    memset(&tOut, 0x5a, sizeof(tOut));
    CHECK(MonTbls::CalcLevelScaledStats(-1, 0, 0, 1, 0x1ff, &tOut) == 0);
    CHECK(MonTbls::CalcLevelScaledStats(Data()->nTxtMonStatsSize, 0, 0, 1, 0x1ff, &tOut) == 0);
    CHECK(MonTbls::CalcLevelScaledStats(kZombie1, 0, 0, -1, 0x1ff, &tOut) == 0);   // no monlvl row
    CHECK(tOut.nMinHP == 0x5a5a5a5a);

    // No flags: nothing is written.
    CHECK(MonTbls::CalcLevelScaledStats(kZombie1, 0, 0, 5, 0, &tOut) == 1);
    CHECK(tOut.nMinHP == 0x5a5a5a5a);

    D2MonStatsTxt * pZombie = MonTbls::MonStatsGetLine(kZombie1);
    REQUIRE(pZombie != nullptr);
    REQUIRE((pZombie->aFlagBytes[0] & 4) == 0);   // zombies scale with monlvl
    D2MonStatsInitStrc aLevel[3];
    for (int nDiff = 0; nDiff < 3; ++nDiff) {
        memset(&aLevel[nDiff], 0, sizeof(aLevel[nDiff]));
        REQUIRE(MonTbls::CalcLevelScaledStats(kZombie1, 0, nDiff, 20 + nDiff * 20, 0x1ff, &aLevel[nDiff]) == 1);
        CAPTURE(nDiff);
        CHECK(aLevel[nDiff].nMinHP > 0);
        CHECK(aLevel[nDiff].nMinHP <= aLevel[nDiff].nMaxHP);
        CHECK(aLevel[nDiff].nExp > 0);
        CHECK(aLevel[nDiff].nA1MinD <= aLevel[nDiff].nA1MaxD);
    }
    CHECK(aLevel[0].nMaxHP < aLevel[1].nMaxHP);
    CHECK(aLevel[1].nMaxHP < aLevel[2].nMaxHP);

    // Clamps: difficulty 9 is hell, -2 is normal; level 10000 is the last monlvl row.
    D2MonStatsInitStrc a;
    D2MonStatsInitStrc b;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    MonTbls::CalcLevelScaledStats(kZombie1, 0, 9, 30, 0x1ff, &a);
    MonTbls::CalcLevelScaledStats(kZombie1, 0, 2, 30, 0x1ff, &b);
    CHECK(memcmp(&a, &b, sizeof(a)) == 0);
    MonTbls::CalcLevelScaledStats(kZombie1, 0, (uint32_t)-2, 30, 0x1ff, &a);
    MonTbls::CalcLevelScaledStats(kZombie1, 0, 0, 30, 0x1ff, &b);
    CHECK(memcmp(&a, &b, sizeof(a)) == 0);
    MonTbls::CalcLevelScaledStats(kZombie1, 0, 1, 10000, 0x1ff, &a);
    MonTbls::CalcLevelScaledStats(kZombie1, 0, 1, Data()->nTxtMonLvlSize - 1, 0x1ff, &b);
    CHECK(memcmp(&a, &b, sizeof(a)) == 0);

    // Champions and higher levels are never weaker.
    for (int nLevel = 1; nLevel < 90; nLevel += 7) {
        D2MonStatsInitStrc tNormal;
        D2MonStatsInitStrc tChamp;
        D2MonStatsInitStrc tNext;
        memset(&tNormal, 0, sizeof(tNormal));
        memset(&tChamp, 0, sizeof(tChamp));
        memset(&tNext, 0, sizeof(tNext));
        MonTbls::CalcLevelScaledStats(kZombie1, 0, 1, nLevel, 1 | 2 | 4, &tNormal);
        MonTbls::CalcLevelScaledStats(kZombie1, 1, 1, nLevel, 1 | 2 | 4, &tChamp);
        MonTbls::CalcLevelScaledStats(kZombie1, 0, 1, nLevel + 7, 1 | 2 | 4, &tNext);
        CAPTURE(nLevel);
        CHECK(tChamp.nMaxHP >= tNormal.nMaxHP);
        CHECK(tChamp.nExp >= tNormal.nExp);
        CHECK(tNext.nMaxHP >= tNormal.nMaxHP);
        CHECK(tNext.nAC >= tNormal.nAC);
        CHECK(tNext.nExp >= tNormal.nExp);
    }

    // Each attack group rewrites the to-hit; the elemental groups write the duration.
    for (int nFlag = 8; nFlag <= 0x100; nFlag <<= 1) {
        D2MonStatsInitStrc t;
        memset(&t, 0, sizeof(t));
        CAPTURE(nFlag);
        CHECK(MonTbls::CalcLevelScaledStats(kZombie1, 0, 0, 10, (uint32_t)nFlag, &t) == 1);
        CHECK(t.nMinHP == 0);
        CHECK(t.nAC == 0);
        CHECK(t.nExp == 0);
    }

    // A NoRatio monster takes its monstats.txt numbers as they are.
    for (int i = 0; i < Data()->nTxtMonStatsSize; ++i) {
        D2MonStatsTxt * p = MonTbls::MonStatsGetLine(i);
        if (!(p->aFlagBytes[0] & 4) || p->aMaxHP[1] <= 0) {
            continue;
        }
        D2MonStatsInitStrc t;
        memset(&t, 0, sizeof(t));
        REQUIRE(MonTbls::CalcLevelScaledStats(i, 1, 1, 50, 0x1ff, &t) == 1);
        CAPTURE(i);
        const int nMin = p->aMinHP[1];
        const int nMax = p->aMaxHP[1];
        const int nAC = p->aAC[1];
        const int nExp = p->aExp[1];
        CHECK(t.nMinHP == nMin);
        CHECK(t.nMaxHP == nMax);
        CHECK(t.nAC == nAC);
        CHECK(t.nExp == nExp);
        break;
    }
}

// TcGetParsedTreasureClassByLevel (1.14d mac 001483de): within a group the highest member whose
// level does not exceed the asked one; ungrouped classes and level 0 give the class itself.
TEST_CASE("d2common: treasure class groups pick the highest member at or below the level") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nTCs = Data()->nParsedTreasureClassSize;
    D2ParsedTreasureClassStrc * pBase = Data()->pParsedTreasureClass;
    REQUIRE(nTCs > 100);
    int nGroups = 0;
    for (int t = 1; t < nTCs - 1; ++t) {
        if (!pBase[t].nGroup || (t > 1 && pBase[t - 1].nGroup == pBase[t].nGroup)) {
            if (!pBase[t].nGroup) {
                CHECK(MonTbls::TcGetParsedTreasureClassByLevel((uint16_t)t, 50) == &pBase[t]);
            }
            continue;
        }
        ++nGroups;
        CAPTURE(t);
        CHECK(MonTbls::TcGetParsedTreasureClassByLevel((uint16_t)t, 0) == &pBase[t]);
        D2ParsedTreasureClassStrc * pPrev = &pBase[t];
        for (int nLevel = 1; nLevel < 100; ++nLevel) {
            D2ParsedTreasureClassStrc * p = MonTbls::TcGetParsedTreasureClassByLevel((uint16_t)t, nLevel);
            REQUIRE(p != nullptr);
            CHECK(p->nGroup == pBase[t].nGroup);
            CHECK(p >= pPrev);
            if (p != &pBase[t]) {
                CHECK(p->nLevel <= nLevel);
            }
            if (p[1].nGroup == p->nGroup) {
                CHECK(p[1].nLevel > nLevel);
            }
            pPrev = p;
        }
        if (nGroups > 20) {
            break;
        }
    }
    CHECK(nGroups > 0);
    CHECK(MonTbls::TcGetParsedTreasureClassByLevel(0, 10) == nullptr);
    CHECK(MonTbls::TcGetParsedTreasureClassByLevel((uint16_t)nTCs, 10) == nullptr);
}

TEST_CASE("d2common: chest treasure classes clamp difficulty, act and tier") {
    ENGINE_TEST_REQUIRE_DATA();
    CHECK(MonTbls::GetChestTreasureClass(-1, -1, -1) == MonTbls::GetChestTreasureClass(0, 0, 0));
    CHECK(MonTbls::GetChestTreasureClass(5, 9, 9) == MonTbls::GetChestTreasureClass(2, 4, 2));
    CHECK(MonTbls::GetChestTreasureClass(1, 7, 0) == MonTbls::GetChestTreasureClass(1, 4, 0));
    CHECK(MonTbls::GetChestTreasureClass(0, 0, 0) != MonTbls::GetChestTreasureClass(2, 4, 2));
}

TEST_CASE("d2common: small monster table getters check their range") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nPercent = *(const int *)D2Common::DATATBLS::ItemTbls::GetMonItemPercentDataTables();
    CHECK(MonTbls::GetMonItemPercentTxtRecord(-1) == nullptr);
    CHECK(MonTbls::GetMonItemPercentTxtRecord(nPercent) == nullptr);
    if (nPercent > 0) {
        D2MonItemPercentTxt * p0 = MonTbls::GetMonItemPercentTxtRecord(0);
        REQUIRE(p0 != nullptr);
        CHECK(MonTbls::GetMonItemPercentTxtRecord(nPercent - 1) == p0 + (nPercent - 1));
    }

    const int nSeqs = Data()->nMonSeqMonsterTblsSize;
    CHECK(MonTbls::GetMonsterSequenceTableByIndex(-1) == nullptr);
    CHECK(MonTbls::GetMonsterSequenceTableByIndex(nSeqs) == nullptr);
    if (nSeqs > 0) {
        CHECK(MonTbls::GetMonsterSequenceTableByIndex(nSeqs - 1) == MonTbls::GetMonsterSequenceTableByIndex(0) + (nSeqs - 1));
    }

    // A monster's sound row is its monstats.txt MonSound.
    D2MonStatsTxt * pZombie = MonTbls::MonStatsGetLine(kZombie1);
    const int nSound = pZombie->MonSound;
    CHECK(MonTbls::GetMonSoundsTxtRecord(kZombie1) == MonTbls::TxtGetMonSoundsLine(nSound));
    CHECK(MonTbls::GetMonSoundsTxtRecord(Data()->nTxtMonStatsSize) == nullptr);
}

// The random unique-monster names come from uniqueprefix/suffix/appellation.txt by the unit's
// seed: the same seed always gives the same name.
TEST_CASE("d2common: random unique monster names follow the unit seed") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc a;
    D2UnitStrc b;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    a.sSeed.nSeedLow = 0x1234;
    a.sSeed.nSeedHigh = 0x666;
    b.sSeed = a.sSeed;
    typedef uint16_t * (__fastcall * NameFn)(D2UnitStrc *);
    const NameFn aFns[] = {
        MonTbls::GetRandomUniquePrefix, MonTbls::GetRandomUniquePrefix2, MonTbls::GetRandomUniqueSuffix,
        MonTbls::GetRandomUniqueAppelation,
    };
    for (int i = 0; i < 4; ++i) {
        CAPTURE(i);
        uint16_t * pA = aFns[i](&a);
        uint16_t * pB = aFns[i](&b);
        REQUIRE(pA != nullptr);
        CHECK(pA == pB);
        CHECK(memcmp(&a.sSeed, &b.sSeed, sizeof(a.sSeed)) == 0);
        uint16_t * pN = MonTbls::GetRandomUniqueName(&b, i);
        uint16_t * pM = MonTbls::GetRandomUniqueName(&a, i);
        CHECK(pN == pM);
        // Without a unit the default (empty) name comes back.
        uint16_t * pDefault = aFns[i](nullptr);
        REQUIRE(pDefault != nullptr);
        CHECK(MonTbls::GetRandomUniqueName(nullptr, i) == pDefault);
    }
}

// levels.txt Warp columns name lvlwarp.txt ids; LvlWarpInit finds them for 'b' (either
// direction). levels.txt SubType names a lvlsub.txt type; LvlSubGetLineFromSubType finds its
// first row.
TEST_CASE("d2common: level warps, substitutions and level-type files") {
    ENGINE_TEST_REQUIRE_DATA();
    int nWarps = 0;
    int nSubs = 0;
    for (int nLevel = 1; nLevel < Data()->nTxtLevelsSize && nLevel < 137; ++nLevel) {
        D2LevelDefsTxt * pDef = Lvl::LevelDefsGetLine((eD2LevelId)nLevel);
        REQUIRE(pDef != nullptr);
        CAPTURE(nLevel);
        for (int w = 0; w < 8; ++w) {
            const int nWarp = pDef->Warp[w];
            if (nWarp < 0) {
                continue;
            }
            D2LvlWarpTxt * p = Lvl::LvlWarpInit(nWarp, 'b');
            REQUIRE(p != nullptr);
            const int nId = p->Id;
            CHECK(nId == nWarp);
            ++nWarps;
        }
        const int nSubType = pDef->SubType;
        if (nSubType >= 0) {
            D2LvlSubTxt * pSub = Lvl::LvlSubGetLineFromSubType(nSubType);
            REQUIRE(pSub != nullptr);
            const int nType = pSub->Type;
            CHECK(nType == nSubType);
            ++nSubs;
        }
    }
    CHECK(nWarps > 50);
    CHECK(nSubs > 10);

    // The level type's files read back through GetLvlTypeFilename; index 32 and up is empty.
    const int nType = Lvl::LevelDefsGetLine((eD2LevelId)2)->LevelType;   // Blood Moor
    D2LvlTypesTxt * pType = Lvl::LvlTypesGetLine(nType);
    uint8_t szFile[64];
    for (int i = 0; i < 32; ++i) {
        memset(szFile, 0x7f, sizeof(szFile));
        Lvl::GetLvlTypeFilename(nType, i, szFile);
        CAPTURE(i);
        CHECK(strcmp((const char *)szFile, pType->File[i]) == 0);
    }
    CHECK(pType->File[0][0] != '\0');
    memset(szFile, 0x7f, sizeof(szFile));
    Lvl::GetLvlTypeFilename(nType, 32, szFile);
    CHECK(szFile[0] == 0);
    const int nLvlPrest = Data()->nTxtLvlPrestSize;
    CHECK(Lvl::GetLvlPrestTxtCount() == nLvlPrest);
    CHECK(Lvl::GetRandomCellNo(0, 0, 0, 0) == -1);
}
