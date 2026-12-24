// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common hireling helpers (Merc.cpp): the stats rolled from a seed against the merc tables of the
// decompilation, the monster sequence frames and events, the hireling act, revive cost and hire
// roll on monsters spawned into the shared game. Expected values are vanilla 1.13c/1.14d
// hireling.txt and monstats.txt columns (identical in both) or the decompiled code worked by hand.
#include "Redivivus/Server/test/engine/d2common/d2common_world.h"

#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/D2Common.globals.h"
#include "Source/D2Common/Merc.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Lang/D2Lang.h"
#include "Source/D2Headers/D2OriginalModes.h"

#include <string.h>

#include <algorithm>

namespace Merc = D2Common::Merc;
namespace SE = D2Common::Stats::StatsEx;

namespace {

// GenerateStatsFromSeed's tables (Merc.cpp, 1.14d), per row: secondary {armor, defense bonus,
// armor bonus}, tertiary {defense, defense bonus, armor bonus}, quaternary {armor bonus, health
// bonus, defense bonus}, quinary {health bonus, armor bonus}.
const int kSec[6][3] = {{30, 0, 0}, {60, 100, 2}, {120, 0, 0}, {180, 110, 3}, {240, 0, 0}, {400, 170, 3}};
const int kTer[6][3] = {{15, 0, 0}, {45, 80, 1}, {25, 0, 0}, {60, 90, 2}, {80, 0, 0}, {150, 125, 2}};
const int kQuat[6][3] = {{3, 0, 0}, {4, 75, 2}, {6, 0, 0}, {8, 125, 2}, {10, 200, 4}, {8, 0, 0}};
const int kSecDamage[6] = {0, 0, 0, 1, 0, 1};
const int kTerArmor[6] = {0, 1, 0, 1, 0, 1};
const int kQuatState[6] = {0, 1, 0, 1, 1, 0};
const int kQuin[12][2] = {{0, 0}, {55, 2}, {85, 2}, {0, 0}, {65, 1}, {75, 1}, {0, 0}, {50, 1}, {0, 0}, {145, 1}, {190, 2}, {130, 1}};
// Per class: base attack rating and defense, and the first row and row count of each roll.
const int kBase[4][2] = {{150, 3}, {300, 9}, {600, 15}, {0, 0}};
const int kSecRows[4][2] = {{0, 2}, {2, 2}, {4, 2}, {0, 1}};
const int kQuatRows[4][2] = {{0, 2}, {2, 2}, {4, 2}, {0, 1}};
const int kQuinRows[4][2] = {{0, 3}, {3, 3}, {6, 6}, {0, 1}};

int RowOf(const int (*aTable)[3], int nFirst, int nCount, int nValue) {
    for (int i = nFirst; i < nFirst + nCount; i++) {
        if (aTable[i][0] == nValue) {
            return i;
        }
    }
    return -1;
}

D2MercRolledStatsStrc Roll(int nSeed, int nClass, int nDifficulty, uint32_t * pResult) {
    D2MercRolledStatsStrc t;
    memset(&t, 0, sizeof(t));
    t.nMercClass = nClass;
    *pResult = Merc::GenerateStatsFromSeed(nSeed, &t, (uint8_t)nDifficulty);
    return t;
}

D2HirelingTxt * Hireling(int nRow) {
    return D2Common::ITEMS::Items::sgptDataTable->ptHirelingStats + nRow;
}

// The current skill of a monster, put back when done.
struct CurrentSkill {
    UNIT * pUnit;
    D2SkillStrc * pSaved;
    CurrentSkill(UNIT * p, D2SkillStrc * pSkill) : pUnit(p), pSaved(D2Common::Units::GetCurrentSkill(p)) {
        D2Common::Units::SetCurrentSkill(p, pSkill);
    }
    ~CurrentSkill() { D2Common::Units::SetCurrentSkill(pUnit, pSaved); }
};

}  // namespace

TEST_CASE("d2common: the fourth merc class rolls the same stats from every seed") {
    // Class 3 draws modulo 0 everywhere, which is 0: every table's row 0. Normal adds nothing,
    // nightmare and hell the difficulty table's {80, 40, 25, x2, x2, +3, x2} and {120, 60, 40, x3, x3, +5, x3}.
    const int aSecArmor[3] = {30, 110, 150};
    const int aTerDefense[3] = {15, 55, 75};
    const int aDefense[3] = {0, 25, 40};
    const int aQuatDamage[3] = {1, 2, 3};
    const int aQuatArmor[3] = {3, 6, 9};
    const int aQuinSecondary[3] = {0, 3, 5};
    for (int nSeed : {1, 77, 0x7fffffff, -12345}) {
        for (int nDiff = 0; nDiff < 3; nDiff++) {
            CAPTURE(nSeed);
            CAPTURE(nDiff);
            uint32_t nResult = 0;
            D2MercRolledStatsStrc t = Roll(nSeed, 3, nDiff, &nResult);
            CHECK(nResult == 1);
            CHECK(t.nAttackRating == 0);
            CHECK(t.nSecDamage == 0);
            CHECK(t.nSecArmor == aSecArmor[nDiff]);
            CHECK(t.nTerArmor == 0);
            CHECK(t.nTerDefense == aTerDefense[nDiff]);
            CHECK(t.nDefense == aDefense[nDiff]);
            CHECK(t.nStateA == 0);
            CHECK(t.nStateB == 0);
            CHECK(t.nQuatDamageBonus == aQuatDamage[nDiff]);
            CHECK(t.nQuatArmorBonus == aQuatArmor[nDiff]);
            CHECK(t.nQuinAbility == 0);
            CHECK(t.nQuinSecondary == aQuinSecondary[nDiff]);
            CHECK(t.nAbilityActiveFlag == 0);
            CHECK(t.wFlags == 0);
        }
    }
}

TEST_CASE("d2common: merc stats from a seed are a sum of rows of the merc tables") {
    for (int nClass = 0; nClass < 3; nClass++) {
        int aSeen[12] = {0};
        for (int nSeed = 1; nSeed <= 300; nSeed++) {
            CAPTURE(nClass);
            CAPTURE(nSeed);
            uint32_t nResult = 0;
            D2MercRolledStatsStrc t = Roll(nSeed, nClass, 0, &nResult);
            REQUIRE(nResult == 1);
            const int nSec = RowOf(kSec, kSecRows[nClass][0], kSecRows[nClass][1], t.nSecArmor);
            const int nTer = RowOf(kTer, kSecRows[nClass][0], kSecRows[nClass][1], t.nTerDefense);
            const int nQuat = RowOf(kQuat, kQuatRows[nClass][0], kQuatRows[nClass][1], t.nQuatArmorBonus);
            const int nQuin = (int)t.nQuinAbility;
            REQUIRE(nSec >= 0);
            REQUIRE(nTer >= 0);
            REQUIRE(nQuat >= 0);
            REQUIRE(nQuin >= kQuinRows[nClass][0]);
            REQUIRE(nQuin < kQuinRows[nClass][0] + kQuinRows[nClass][1]);
            aSeen[nQuin]++;
            CHECK(t.nAttackRating == kBase[nClass][0] + kSec[nSec][1] + kTer[nTer][1] + kQuat[nQuat][1] + kQuin[nQuin][0]);
            CHECK(t.nDefense == kBase[nClass][1] + kSec[nSec][2] + kTer[nTer][2] + kQuat[nQuat][2] + kQuin[nQuin][1]);
            // Abilities 9-11 are the active ones; the quaternary state goes to A below class 3.
            CHECK(t.nAbilityActiveFlag == (nQuin >= 9 ? 1 : 0));
            CHECK(t.nSecDamage == (uint32_t)kSecDamage[nSec]);
            CHECK(t.nTerArmor == (uint32_t)kTerArmor[nTer]);
            CHECK(t.nStateA == kQuatState[nQuat]);
            CHECK(t.nStateB == 0);
            CHECK(t.wFlags == 0);
        }
        // Every quinary row of the class comes up in 300 seeds.
        for (int i = kQuinRows[nClass][0]; i < kQuinRows[nClass][0] + kQuinRows[nClass][1]; i++) {
            CHECK(aSeen[i] > 0);
        }
    }
    // The same seed rolls the same stats; the difficulty adds the modifiers to that roll.
    uint32_t nResult = 0;
    D2MercRolledStatsStrc a = Roll(99, 2, 0, &nResult);
    D2MercRolledStatsStrc b = Roll(99, 2, 0, &nResult);
    D2MercRolledStatsStrc h = Roll(99, 2, 2, &nResult);
    CHECK(memcmp(&a, &b, sizeof(a)) == 0);
    CHECK(h.nSecArmor == a.nSecArmor + 120);
    CHECK(h.nTerDefense == a.nTerDefense + 60);
    CHECK(h.nDefense == a.nDefense + 40);
    CHECK(h.nQuatDamageBonus == a.nQuatDamageBonus * 3);
    CHECK(h.nQuatArmorBonus == a.nQuatArmorBonus * 3);
    CHECK(h.nQuinSecondary == a.nQuinSecondary + 5);
    CHECK(h.nAttackRating == a.nAttackRating * 3);
}

TEST_CASE("d2common: GenerateStatsFromSeed refuses seed 0, no output, bad difficulty or class") {
    uint32_t nResult = 9;
    Roll(0, 1, 0, &nResult);
    CHECK(nResult == 0);
    CHECK(Merc::GenerateStatsFromSeed(5, nullptr, 0) == 0);
    Roll(5, 1, 3, &nResult);
    CHECK(nResult == 0);
    Roll(5, 4, 0, &nResult);
    CHECK(nResult == 0);
    Roll(5, -1, 0, &nResult);
    CHECK(nResult == 0);
}

TEST_CASE("d2common: hireling base experience is (level + 1) * level^2 * exp per level") {
    CHECK(Merc::GetBaseExperience(10, 100) == 11 * 10 * 10 * 100);
    CHECK(Merc::GetBaseExperience(1, 7) == 14);
    CHECK(Merc::GetBaseExperience(0, 50) == 0);
}

TEST_CASE("d2common: sequence frame info reads the frame at the start and the events crossed") {
    // Merc.cpp's 007466dc sequence: mode 8 on frames 0, 2, 4, 7, 8, 10, 13; event 1 on entry 3.
    D2MonSeqTxt * pSeq = Merc::D2MonSeqTxt_ARRAY_007466dc;
    uint32_t nMode = 9;
    uint32_t nFrame = 9;
    uint32_t nDir = 9;
    uint32_t nEvent = 9;
    Merc::AnimGetSequenceFrameInfo(nullptr, 0, 0, &nMode, &nFrame, &nDir, &nEvent);
    CHECK(nMode == 0);
    CHECK(nFrame == 0);
    CHECK(nDir == 0);
    CHECK(nEvent == 0);
    // Start equals end: that entry's own event.
    Merc::AnimGetSequenceFrameInfo(pSeq, 3 << 8, 3 << 8, &nMode, &nFrame, &nDir, &nEvent);
    CHECK(nMode == 8);
    CHECK(nFrame == 7);
    CHECK(nDir == 0);
    CHECK(nEvent == 1);
    // From end + 1 to start: entries 2..5 cross the event at 3.
    Merc::AnimGetSequenceFrameInfo(pSeq, 5 << 8, 1 << 8, &nMode, &nFrame, &nDir, &nEvent);
    CHECK(nFrame == 10);
    CHECK(nEvent == 1);
    // Entries 4..6 cross none; the fraction of a frame is dropped.
    Merc::AnimGetSequenceFrameInfo(pSeq, (6 << 8) | 0x80, 3 << 8, &nMode, &nFrame, &nDir, &nEvent);
    CHECK(nFrame == 13);
    CHECK(nEvent == 0);
    int32_t nEventAt = 9;
    Merc::AnimGetEventFrame(pSeq, 3 << 8, &nEventAt);
    CHECK(nEventAt == 1);
    Merc::AnimGetEventFrame(pSeq, 4 << 8, &nEventAt);
    CHECK(nEventAt == 0);
    nEventAt = 9;
    Merc::AnimGetEventFrame(nullptr, 0, &nEventAt);
    CHECK(nEventAt == 0);
}

TEST_CASE("d2common: merc type strings and the hireling act by class or name") {
    ENGINE_TEST_REQUIRE_DATA();
    // GetMercTypeString's ids: 0 none, 1 0xd2b, ..., 8 0xd2f; out of range gives none.
    CHECK(Merc::GetMercTypeString(0) == nullptr);
    CHECK(Merc::GetMercTypeString(9) == nullptr);
    CHECK(Merc::GetMercTypeString((uint32_t)-1) == nullptr);
    CHECK(Merc::GetMercTypeString(1) == D2Lang::StrTable::strtable::StrGetStringByIndex(0xd2b));
    CHECK(Merc::GetMercTypeString(3) == D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b52));
    CHECK(Merc::GetMercTypeString(8) == D2Lang::StrTable::strtable::StrGetStringByIndex(0xd2f));
    CHECK(Merc::GetMercTypeString(8) != nullptr);
    // hireling.txt Class: roguehire 271 act 1, act2hire 338 act 2, act3hire 359 act 3, act5hire2 561 act 5.
    CHECK(Merc::GetMercAct(1, 271, 0) == 0);
    CHECK(Merc::GetMercAct(1, 338, 0) == 1);
    CHECK(Merc::GetMercAct(1, 359, 0) == 2);
    CHECK(Merc::GetMercAct(1, 561, 0) == 4);
    CHECK(Merc::GetMercAct(0, 338, 0) == 1);
    // Not a hireling class: by the name id range instead (the first act 2 row), else act 1.
    D2HirelingTxt * pAct2 = Hireling(24);
    REQUIRE(pAct2->act == 2);
    const uint16_t nName = pAct2->wNameFirst;
    CHECK(Merc::GetMercAct(0, 0, nName) == 1);
    CHECK(Merc::GetMercAct(1, 0, 0) == 0);
}

TEST_CASE("d2common: revive cost is level^2 / 2 * 15, at most 50000") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    UNIT * pUnit = D2cSpawnMonster(271, 0, 0);
    REQUIRE(pUnit != nullptr);
    const int32_t nLevel = D2cStat(pUnit, STATS_LEVEL);
    SE::SetUnitStat(pUnit, STATS_LEVEL, 10, 0);
    CHECK(Merc::GetReviveCost(pUnit) == 750);
    SE::SetUnitStat(pUnit, STATS_LEVEL, 11, 0);
    CHECK(Merc::GetReviveCost(pUnit) == 60 * 15);  // 121 / 2 = 60
    SE::SetUnitStat(pUnit, STATS_LEVEL, 81, 0);
    CHECK(Merc::GetReviveCost(pUnit) == 49200);
    SE::SetUnitStat(pUnit, STATS_LEVEL, 82, 0);
    CHECK(Merc::GetReviveCost(pUnit) == 50000);
    SE::SetUnitStat(pUnit, STATS_LEVEL, nLevel, 0);
}

TEST_CASE("d2common: RollMercStats picks a hireling.txt row and levels it to the buyer") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    UNIT * pBuyer = D2cSpawnMonster(0, 0, 0);
    REQUIRE(pBuyer != nullptr);
    const int32_t nSavedLevel = D2cStat(pBuyer, STATS_LEVEL);
    // hireling.txt expansion act 1 normal at its first level (3): Rogue Scouts id 0 (gold 100) and 1 (150).
    bool aSeen[2] = {false, false};
    for (int nBuyerLevel : {1, 30}) {
        SE::SetUnitStat(pBuyer, STATS_LEVEL, nBuyerLevel, 0);
        for (int nSeed = 1; nSeed <= 40; nSeed++) {
            CAPTURE(nBuyerLevel);
            CAPTURE(nSeed);
            D2HirelingHireData t;
            memset(&t, 0, sizeof(t));
            REQUIRE(Merc::RollMercStats(1, pBuyer, nSeed, 0, 0, &t) == 1);
            const int32_t nId = t.nId;
            REQUIRE((nId == 0 || nId == 1));
            aSeen[nId] = true;
            D2HirelingTxt * p = Hireling(nId == 0 ? 12 : 15);
            REQUIRE(p->nId == nId);
            REQUIRE(p->level == 3);
            // The level is the buyer's minus 5 plus 0..4, at least 2.
            const int32_t nLevel = t.nLevel;
            if (nBuyerLevel == 1) {
                CHECK(nLevel == 2);
            } else {
                CHECK(nLevel >= 25);
                CHECK(nLevel <= 29);
            }
            const int nUps = nLevel - 3;
            const int32_t nHp = t.nHp;
            const int32_t nStr = t.nStrength;
            const int32_t nDex = t.nDexterity;
            const int32_t nCost = t.nCost;
            const int32_t nExp = t.nExperience;
            const int32_t nDef = t.nDefense;
            const int32_t nMin = t.nMinDamage;
            const int32_t nMax = t.nMaxDamage;
            const int32_t nShare = t.nShare;
            const int32_t nResists = t.nResists;
            const int32_t nDesc = t.nHireDescription;
            const int32_t nOne = t.field13_0x34;
            CHECK(nHp == std::max(40, p->hp + nUps * p->hpPerlvl));
            CHECK(nStr == std::max(10, p->str + (nUps * p->strPerlvl >> 3)));
            CHECK(nDex == std::max(10, p->dex + (nUps * p->dexPerlvl >> 3)));
            const int nGold = p->gold;
            CHECK(nCost == std::max(nGold, nGold * (15 * nUps + 100) / 100));
            CHECK(nExp == (nLevel + 1) * p->expPerLvl * nLevel * nLevel);
            CHECK(nDef == std::max(0, p->defense + nUps * p->defPerlvl));
            CHECK(nMin == std::max(0, p->dmgMin + (nUps * p->dmgPerlvl >> 3)));
            CHECK(nMax == std::max(1, p->dmgMax + (nUps * p->dmgPerlvl >> 3)));
            const int nRowShare = p->share;
            const int nRowResist = p->resist;
            const int nRowDesc = p->hiredesc;
            CHECK(nShare == nRowShare);
            CHECK(nResists == nRowResist);
            CHECK(nDesc == nRowDesc);
            CHECK(nOne == 1);
            if (nBuyerLevel == 1) {
                // One level below the row's: the cost stays the row's gold (100 or 150).
                CHECK(nCost == (nId == 0 ? 100 : 150));
            }
        }
    }
    CHECK(aSeen[0]);
    CHECK(aSeen[1]);
    // hireling.txt has no act 4 hirelings.
    D2HirelingHireData t;
    CHECK(Merc::RollMercStats(1, pBuyer, 5, 3, 0, &t) == 0);
    SE::SetUnitStat(pBuyer, STATS_LEVEL, nSavedLevel, 0);
}

TEST_CASE("d2common: a monster's sequence skill gives its monseq frames and events") {
    D2C_REQUIRE_WORLD();
    D2cScope tScope;
    // monstats.txt skeleton1 (row 0): Skill1 158, Sk1mode SQ, Sk1seq 8.
    D2MonStatsTxt * pTxt = D2Common::ITEMS::Items::sgptDataTable->ptMonsterStats;
    REQUIRE(pTxt->aSkill[0] == 158);
    REQUIRE(pTxt->aSkSeq[0] == 8);
    UNIT * pUnit = D2cSpawnMonster(0, 0, 0);
    REQUIRE(pUnit != nullptr);
    // Without a current skill there is no sequence.
    {
        CurrentSkill tNone(pUnit, nullptr);
        CHECK(Merc::GetSequenceTxt(pUnit) == nullptr);
        CHECK(Merc::GetCounter1(pUnit) == 0);
        CHECK(Merc::GetCounter2(pUnit) == 0);
    }
    D2SkillStrc * pSkill = D2Common::Skills::GetSkillByEnum(pUnit, 158);
    REQUIRE(pSkill != nullptr);
    D2MonSeqMonsterTbls * pTbl = D2Common::DATATBLS::MonsterTbls::GetMonsterSequenceTableByIndex(8);
    REQUIRE(pTbl != nullptr);
    REQUIRE(pTbl->pMonSeqTxt != nullptr);
    CurrentSkill tSeq(pUnit, pSkill);
    CHECK(Merc::GetSequenceTxt(pUnit) == pTbl->pMonSeqTxt);
    CHECK(Merc::GetCounter1(pUnit) == pTbl->nCounter1 << 8);
    CHECK(Merc::GetCounter2(pUnit) == pTbl->nCounter2);

    // Entering the sequence mode (14) starts the sequence: its frames, at frame 0, sped 0x100.
    const int32_t nMode = pUnit->eAnimMode.field_1c;
    REQUIRE(D2Common::Units::ChangeAnimMode(pUnit, MMODE_SEQUENCE) == 1);
    CHECK(pUnit->hAnimSequence == pTbl->pMonSeqTxt);
    const int32_t nSeqFrameCount = pUnit->nSeqFrameCount;
    const int32_t nFrameCount = pUnit->nFrameCount;
    const int32_t nSeqFrame = pUnit->nSeqFrame;
    CHECK(nSeqFrameCount == pTbl->nCounter1 << 8);
    CHECK(nFrameCount == pTbl->nCounter2 << 8);
    CHECK(nSeqFrame == 0);
    // In that mode a monster's frame events are the sequence's.
    for (int i = 0; i < pTbl->nCounter1; i++) {
        CAPTURE(i);
        CHECK(D2Common::Units::GetEventFrameInfo(pUnit, i) == pTbl->pMonSeqTxt[i].event);
    }
    CHECK(D2Common::Units::GetEventFrameInfo(pUnit, 0x90) == 0);
    REQUIRE(D2Common::Units::ChangeAnimMode(pUnit, nMode) == 1);
    CHECK(pUnit->hAnimSequence == nullptr);
}

// The Jab sequence tables' first two rows point at records in 1.14d's .data at 00746708 (13) and
// 007467b0 (18), six bytes each. The tree held a byte and a dword there, so the event and mode
// reads past them came from whatever followed. Expected values are the bytes of Game.exe.
TEST_CASE("d2common: the Jab sequence rows read the records of 1.14d") {
    REQUIRE(Merc::gaPlayerSeqTblsJab[0].nCounter1 == 0xd);
    REQUIRE(Merc::gaPlayerSeqTblsJab[1].nCounter1 == 0x12);
    D2MonSeqTxt * pFirst = Merc::gaPlayerSeqTblsJab[0].pMonSeqTxt;
    D2MonSeqTxt * pSecond = Merc::gaPlayerSeqTblsJab[1].pMonSeqTxt;

    int32_t nEvent = -1;
    Merc::AnimGetEventFrame(pFirst, 8 << 8, &nEvent);
    CHECK(nEvent == 1);
    Merc::AnimGetEventFrame(pFirst, 12 << 8, &nEvent);
    CHECK(nEvent == 0);
    CHECK(pFirst[12].frame == 12);

    const uint8_t aEvents[18] = { 0, 3, 0, 1, 0, 0, 0, 3, 0, 1, 0, 0, 0, 3, 0, 1, 0, 0 };
    const uint8_t aModes[18] = { 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 7, 7, 7, 8, 8, 8, 8, 8 };
    const uint8_t aFrames[18] = { 5, 6, 8, 9, 10, 11, 13, 6, 8, 9, 10, 11, 13, 6, 8, 9, 10, 13 };
    for (int i = 0; i < 18; i++) {
        CAPTURE(i);
        Merc::AnimGetEventFrame(pSecond, i << 8, &nEvent);
        CHECK(nEvent == aEvents[i]);
        CHECK(pSecond[i].mode == aModes[i]);
        CHECK(pSecond[i].frame == aFrames[i]);
    }
}
