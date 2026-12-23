// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common stat lists (Stats/StatsEx.cpp) and unit states (DataTbls/ItemStats.cpp), cases of
// redivivus_engine_test: lists made with AllocStatList or AllocStatListEx on units the cases
// allocate themselves (no game), layered keys (stat << 16 | layer), base against full values,
// the itemstatcost.txt ops, child lists, expiry, and the states.txt flag tables.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2StatInfoStrc.h"
#include "Source/D2Common/D2StatListExStrc.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

#include <vector>

namespace SE = D2Common::Stats::StatsEx;
namespace IS = D2Common::DATATBLS::ItemStats;

namespace {

// A plain (non-root) stat list with no pool and no owner unit.
D2StatListExStrc * NewPlainList(uint32_t nFlags) {
    return (D2StatListExStrc *)SE::AllocStatList(nullptr, (int32_t)nFlags, 0, UNIT_MONSTER, 7);
}

// The base stats of a list as (key, value) pairs, through CopyStatsToBuffer.
std::vector<D2StatStrc> BaseStats(D2StatListExStrc * pList) {
    std::vector<D2StatStrc> v(64);
    const int n = SE::CopyStatsToBuffer(pList, v.data(), (int32_t)v.size());
    v.resize(n);
    return v;
}

int32_t StatKey(uint32_t nStat, uint32_t nLayer) {
    return (int32_t)((nStat << 16) | nLayer);
}

struct ChangeRecord {
    int32_t nKey;
    int32_t nOld;
    int32_t nNew;
};
std::vector<ChangeRecord> gChanges;

void __fastcall RecordChange(::SGAMEDATA *, UNIT *, UNIT *, eD2Skills eKey, int32_t nOld, int32_t nNew) {
    ChangeRecord r;
    r.nKey = (int32_t)eKey;
    r.nOld = nOld;
    r.nNew = nNew;
    gChanges.push_back(r);
}

struct StatSeen {
    int nStat;
    uint32_t nValue;
};
std::vector<StatSeen> gSeen;

void __fastcall RecordStat(UNIT *, int nStatId, uint32_t dwValue, UNIT *) {
    StatSeen s;
    s.nStat = nStatId;
    s.nValue = dwValue;
    gSeen.push_back(s);
}

int gExpireCalls = 0;
eD2States gExpireState = 0;
void __fastcall RecordExpire(UNIT *, eD2States eState, D2StatListExStrc *) {
    ++gExpireCalls;
    gExpireState = eState;
}

}  // namespace

// ---------------------------------------------------------------------------------------
// Plain lists: no tables needed (PropagateStatChange finds no parent).
// ---------------------------------------------------------------------------------------

TEST_CASE("d2common: AllocStatList records owner, flags and timeout") {
    D2StatListStrc * p = SE::AllocStatList(nullptr, 0x40, 123, UNIT_OBJECT, 99);
    REQUIRE(p != nullptr);
    D2StatListExStrc * pEx = (D2StatListExStrc *)p;
    CHECK(SE::GetOwnerType(pEx) == UNIT_OBJECT);
    CHECK(SE::GetOwnerGUID(pEx) == 99);
    CHECK(SE::GetExpireFrame(pEx) == 123);
    CHECK(SE::GetFullListPtr(pEx) == 123);
    CHECK(p->nFlags == 0x40);
    CHECK(SE::GetStatCountFromStatList(pEx) == 0);
    CHECK(SE::GetState(pEx) == 0);
    SE::SetState(pEx, UNIT_STATE_MIGHT);
    CHECK(SE::GetState(pEx) == UNIT_STATE_MIGHT);
    SE::SetSkillId(pEx, 98);
    SE::SetSkillLevel(pEx, 7);
    CHECK(SE::GetSkillId(pEx) == 98);
    CHECK(SE::GetSkillLevel(pEx) == 7);
    // A positive timeout sets the timed flag (2); zero leaves it.
    SE::SetTimeoutWithFlag(pEx, 0);
    CHECK((p->nFlags & 2) == 0);
    SE::SetTimeoutWithFlag(pEx, 50);
    CHECK((p->nFlags & 2) == 2);
    CHECK(SE::GetExpireFrame(pEx) == 50);
    p->nFlags &= ~2;
    SE::SetStatListTimeout(pEx, 9);
    CHECK((p->nFlags & 2) == 2);
    CHECK(SE::GetExpireFrame(pEx) == 9);
    SE::SetExpireFunc(pEx, RecordExpire);
    CHECK(p->fpExpire == RecordExpire);
    SE::FreeStatList(p);
}

TEST_CASE("d2common: null stat lists answer the documented defaults") {
    CHECK(SE::GetOwnerType(nullptr) == NUM_UNITTYPE);
    CHECK(SE::GetOwnerGUID(nullptr) == 0);
    CHECK(SE::GetState(nullptr) == 0);
    CHECK(SE::GetExpireFrame(nullptr) == 0);
    CHECK(SE::GetStatCountFromStatList(nullptr) == 0);
    CHECK(SE::GetStatValueByIndex(nullptr, 0) == 0);
    CHECK(SE::CopyStatsToBuffer(nullptr, nullptr, 4) == 0);
    CHECK(SE::SetStatValue(nullptr, UNITSTAT_strength, 5, 0) == 0);
    CHECK(SE::GetStatListByState(nullptr, UNIT_STATE_MIGHT) == nullptr);
    CHECK(SE::GetStatListByFlags(nullptr, 1) == nullptr);
    CHECK(SE::FindStatListWithFlags(nullptr, 1) == nullptr);
    CHECK(SE::GetUnitTotalStats(nullptr) == 0);
    CHECK(SE::IsOverlayPending(nullptr) == 0);
    CHECK(SE::StatsGetAlignment(nullptr) == 0);
    CHECK(SE::GetStateFlags(nullptr) == nullptr);
    CHECK(SE::GetUnitGfxFlags(nullptr) == nullptr);
    CHECK(SE::CopyStatsToBuffer2(nullptr, nullptr, 1) == 0);
    uint32_t bNotDynamic = 7;
    CHECK(SE::SeverItemGetOwner(nullptr, &bNotDynamic) == nullptr);
    CHECK(bNotDynamic == 0);
    // No-ops on null.
    SE::AddStatValue(nullptr, UNITSTAT_strength, 3, 0);
    SE::RemoveAllStats(nullptr);
    SE::MergeBaseStats(nullptr, nullptr);
    SE::SetState(nullptr, UNIT_STATE_MIGHT);
    SE::SetTimeoutWithFlag(nullptr, 5);
    SE::FreeStatList(nullptr);
}

TEST_CASE("d2common: stats keep a sorted key of stat << 16 | layer") {
    D2StatListExStrc * p = NewPlainList(0);
    // Inserted out of order; the array is binary-searched, so it must come back sorted.
    CHECK(SE::SetStatValue(p, UNITSTAT_item_singleskill, 3, 54) == 1);
    CHECK(SE::SetStatValue(p, UNITSTAT_strength, 10, 0) == 1);
    CHECK(SE::SetStatValue(p, UNITSTAT_item_singleskill, 2, 36) == 1);
    CHECK(SE::SetStatValue(p, UNITSTAT_level, 5, 0) == 1);
    std::vector<D2StatStrc> v = BaseStats(p);
    REQUIRE(v.size() == 4);
    CHECK(v[0].uKey.nPackedStatId == StatKey(UNITSTAT_strength, 0));
    CHECK(v[0].nStatValue == 10);
    CHECK(v[1].uKey.nPackedStatId == StatKey(UNITSTAT_level, 0));
    CHECK(v[2].uKey.nPackedStatId == StatKey(UNITSTAT_item_singleskill, 36));
    CHECK(v[2].nStatValue == 2);
    CHECK(v[2].uKey.sKey.wStatIndex == UNITSTAT_item_singleskill);
    CHECK(v[2].uKey.sKey.wSubIndex == 36);
    CHECK(v[3].uKey.nPackedStatId == StatKey(UNITSTAT_item_singleskill, 54));
    CHECK(v[3].nStatValue == 3);
    CHECK(SE::GetStatCountFromStatList(p) == 4);
    CHECK(SE::GetStatValueByIndex(p, 1) == 5);
    CHECK(SE::GetStatValueByIndex(p, 4) == 0);
    // A short buffer takes only the first stats.
    D2StatStrc a[2];
    CHECK(SE::CopyStatsToBuffer(p, a, 2) == 2);
    CHECK(a[1].uKey.nPackedStatId == StatKey(UNITSTAT_level, 0));
    SE::FreeStatList(&p->sStatList);
}

TEST_CASE("d2common: SetStatValue reports change, and zero removes the stat") {
    D2StatListExStrc * p = NewPlainList(0);
    CHECK(SE::SetStatValue(p, UNITSTAT_strength, 0, 0) == 0);  // absent and zero: nothing
    CHECK(SE::GetStatCountFromStatList(p) == 0);
    CHECK(SE::SetStatValue(p, UNITSTAT_strength, 25, 0) == 1);
    CHECK(SE::SetStatValue(p, UNITSTAT_strength, 25, 0) == 0);  // same value: no change
    CHECK(SE::SetStatValue(p, UNITSTAT_strength, -4, 0) == 1);
    CHECK(SE::GetStatValueByIndex(p, 0) == -4);
    CHECK(SE::SetStatValue(p, UNITSTAT_strength, 0, 0) == 1);
    CHECK(SE::GetStatCountFromStatList(p) == 0);
    // The other setters and thunks write the same array.
    SE::D2AddStatToStatsListEx(p, UNITSTAT_level, 8, 0);
    SE::SetStatValueThunk(p, UNITSTAT_strength, 11, 0);
    SE::SetStatValueSimple(p, UNITSTAT_mana, 12, 1234);
    CHECK(SE::SetStatValueInBaseArray(p, UNITSTAT_maxhp, 13, 0, nullptr) == 1);
    SE::SetStatValueInBaseArraySafe(p, UNITSTAT_maxmana, 14, 0, nullptr);
    SE::SetStatValueInBaseArraySafe(nullptr, UNITSTAT_maxmana, 14, 0, nullptr);
    CHECK(SE::SetStatValueInBaseArray(p, UNITSTAT_maxhp, 13, 0, nullptr) == 0);
    CHECK(SE::SetStatValueInBaseArray(p, UNITSTAT_hitpoints, 0, 0, nullptr) == 0);
    std::vector<D2StatStrc> v = BaseStats(p);
    REQUIRE(v.size() == 5);
    CHECK(v[0].nStatValue == 11);  // strength 0
    CHECK(v[1].nStatValue == 13);  // maxhp 7
    CHECK(v[2].nStatValue == 12);  // mana 8
    CHECK(v[3].nStatValue == 14);  // maxmana 9
    CHECK(v[4].nStatValue == 8);   // level 12
    CHECK(SE::SetStatValueInBaseArray(p, UNITSTAT_maxhp, 0, 0, nullptr) == 1);
    CHECK(SE::GetStatCountFromStatList(p) == 4);
    SE::FreeStatList(&p->sStatList);
}

TEST_CASE("d2common: AddStatValue accumulates and drops a stat that sums to zero") {
    D2StatListExStrc * p = NewPlainList(0);
    SE::AddStatValue(p, UNITSTAT_strength, 5, 0);
    SE::AddStatValue(p, UNITSTAT_strength, 7, 0);
    SE::AddStatValueThunk(p, UNITSTAT_strength, -2, 0);
    SE::AddStatValue(p, UNITSTAT_strength, 0, 0);  // zero is ignored
    REQUIRE(SE::GetStatCountFromStatList(p) == 1);
    CHECK(SE::GetStatValueByIndex(p, 0) == 10);
    SE::AddStatValue(p, UNITSTAT_strength, -10, 0);
    CHECK(SE::GetStatCountFromStatList(p) == 0);
    // Layers of one stat are separate entries.
    SE::AddStatValue(p, UNITSTAT_item_singleskill, 1, 36);
    SE::AddStatValue(p, UNITSTAT_item_singleskill, 1, 36);
    SE::AddStatValue(p, UNITSTAT_item_singleskill, 4, 37);
    std::vector<D2StatStrc> v = BaseStats(p);
    REQUIRE(v.size() == 2);
    CHECK(v[0].nStatValue == 2);
    CHECK(v[1].nStatValue == 4);
    SE::FreeStatList(&p->sStatList);
}

TEST_CASE("d2common: the stat array grows past its capacity and shrinks back") {
    D2StatListExStrc * p = NewPlainList(0);
    // 40 layers, inserted descending so every insert shifts the array (capacity grows by 4).
    for (int i = 39; i >= 0; --i) {
        SE::SetStatValue(p, UNITSTAT_item_singleskill, 100 + i, (uint16_t)i);
    }
    REQUIRE(SE::GetStatCountFromStatList(p) == 40);
    CHECK(p->sStatList.sBaseStats.wStatCapacity >= 40);
    for (int i = 0; i < 40; ++i) {
        CHECK(SE::GetStatValueByIndex(p, i) == 100 + i);
    }
    // Remove all but two from the middle out; capacity shrinks by 4 while it exceeds count + 8.
    for (int i = 1; i < 39; ++i) {
        SE::SetStatValue(p, UNITSTAT_item_singleskill, 0, (uint16_t)i);
    }
    REQUIRE(SE::GetStatCountFromStatList(p) == 2);
    CHECK(SE::GetStatValueByIndex(p, 0) == 100);
    CHECK(SE::GetStatValueByIndex(p, 1) == 139);
    CHECK(p->sStatList.sBaseStats.wStatCapacity - p->sStatList.sBaseStats.wStatCount <= 8);
    SE::RemoveAllStats(p);
    CHECK(SE::GetStatCountFromStatList(p) == 0);
    SE::FreeStatList(&p->sStatList);
}

TEST_CASE("d2common: MergeBaseStats adds the source's stats into the destination") {
    D2StatListExStrc * pDest = NewPlainList(0);
    D2StatListExStrc * pSrc = NewPlainList(0);
    SE::SetStatValue(pDest, UNITSTAT_strength, 10, 0);
    SE::SetStatValue(pDest, UNITSTAT_level, 3, 0);
    SE::SetStatValue(pSrc, UNITSTAT_strength, 5, 0);
    SE::SetStatValue(pSrc, UNITSTAT_level, -3, 0);
    SE::SetStatValue(pSrc, UNITSTAT_item_singleskill, 2, 47);
    SE::MergeBaseStats(pDest, pSrc);
    std::vector<D2StatStrc> v = BaseStats(pDest);
    REQUIRE(v.size() == 2);  // level 3 + -3 is removed
    CHECK(v[0].uKey.nPackedStatId == StatKey(UNITSTAT_strength, 0));
    CHECK(v[0].nStatValue == 15);
    CHECK(v[1].uKey.nPackedStatId == StatKey(UNITSTAT_item_singleskill, 47));
    CHECK(v[1].nStatValue == 2);
    CHECK(SE::GetStatCountFromStatList(pSrc) == 3);  // the source is untouched
    SE::FreeStatList(&pDest->sStatList);
    SE::FreeStatList(&pSrc->sStatList);
}

TEST_CASE("d2common: list lookups by flags and the sibling chain") {
    D2StatListExStrc * pA = NewPlainList(0x1);
    D2StatListExStrc * pB = NewPlainList(0x40);
    D2StatListExStrc * pC = NewPlainList(0x80);
    // A plain list is its own chain head: GetStatListByFlags walks pPrevLink from it.
    pA->sStatList.pPrevLink = pB;
    pB->sStatList.pPrevLink = pC;
    CHECK(SE::GetStatListByFlags(pA, 0x1) == pA);
    CHECK(SE::GetStatListByFlags(pA, 0x80) == pC);
    CHECK(SE::GetStatListByFlags(pA, 0x2000 | 0x40) == pB);  // 0x2000 is masked off
    CHECK(SE::GetStatListByFlags(pA, 0x100) == nullptr);
    // FindStatListWithFlags starts after the list it is given.
    CHECK(SE::FindStatListWithFlags(pA, 0x1) == nullptr);
    CHECK(SE::FindStatListWithFlags(pA, 0x40) == pB);
    // A plain list has no state chain.
    pB->sStatList.eState = UNIT_STATE_MIGHT;
    CHECK(SE::GetStatListByState(pA, UNIT_STATE_MIGHT) == nullptr);
    CHECK(SE::GetStatListByState(pA, 0) == nullptr);
    pA->sStatList.pPrevLink = nullptr;
    pB->sStatList.pPrevLink = nullptr;
    SE::FreeStatList(&pA->sStatList);
    SE::FreeStatList(&pB->sStatList);
    SE::FreeStatList(&pC->sStatList);
}

TEST_CASE("d2common: stat formula min, max and random helpers") {
    CHECK(SE::MathMin(3, 9, 0, nullptr) == 3);
    CHECK(SE::MathMin(9, 3, 0, nullptr) == 3);
    CHECK(SE::MathMin(-5, -5, 0, nullptr) == -5);
    CHECK(SE::MathMax(3, 9, 0, nullptr) == 9);
    CHECK(SE::MathMax(9, -3, 0, nullptr) == 9);
    CHECK(SE::DebugTraceHitRoll(17, nullptr) == 0);
    CHECK(SE::MathRandomRange(1, 10, 0, nullptr) == 0);
    UNIT tUnit;
    memset(&tUnit, 0, sizeof(tUnit));
    D2ItemCalcContextStrc tCtx;
    tCtx.pUnit = &tUnit;
    tCtx.nContext = nullptr;
    // min >= max returns min without touching the seed (0016f687).
    CHECK(SE::MathRandomRange(8, 8, 0, &tCtx) == 8);
    CHECK(SE::MathRandomRange(9, 2, 0, &tCtx) == 9);
    tUnit.sSeed.nSeedLow = 12345;
    tUnit.sSeed.nSeedHigh = 666;
    for (int i = 0; i < 50; ++i) {
        const int n = SE::MathRandomRange(3, 7, 0, &tCtx);
        CHECK(n >= 3);
        CHECK(n <= 7);
    }
    CHECK(SE::UnitsGetStatValueByType(UNITSTAT_strength, 0, 0, nullptr) == 0);
}

// ---------------------------------------------------------------------------------------
// Root lists on units: these read itemstatcost.txt and states.txt.
// ---------------------------------------------------------------------------------------

TEST_CASE("d2common: AllocStatListEx makes a root list owned by the unit") {
    ENGINE_TEST_REQUIRE_DATA();
    UNIT * pUnit = D2cNewUnit(UNIT_MONSTER, 1, 1234);
    D2StatListExStrc * p = pUnit->pStatsEx;
    REQUIRE(p != nullptr);
    CHECK((uint32_t)p->sStatList.nFlags == 0x80000000u);
    CHECK(p->pOwner == pUnit);
    CHECK(SE::GetOwnerType(p) == UNIT_MONSTER);
    CHECK(SE::GetOwnerGUID(p) == 1234);
    // A copy: gcc cannot bind CHECK's reference to the packed field.
    int * pStateFlags = p->pStateFlags;
    CHECK(SE::GetStateFlags(pUnit) == pStateFlags);
    // The gfx half follows the (185 + 31) / 32 = 6 words of states (states.txt has 185 rows).
    CHECK(SE::GetUnitGfxFlags(pUnit) == pStateFlags + 6);
    // Allocating again replaces the old list.
    SE::AllocStatListEx(pUnit, 1, nullptr, nullptr);
    CHECK(((uint32_t)pUnit->pStatsEx->sStatList.nFlags) == 0x80000001u);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: unit stat getters read the base and full values by layer") {
    ENGINE_TEST_REQUIRE_DATA();
    UNIT * pUnit = D2cNewUnit(UNIT_MONSTER, 1, 1);
    SE::SetUnitStat(pUnit, UNITSTAT_item_singleskill, 3, 36);
    SE::SetUnitStat(pUnit, UNITSTAT_item_singleskill, 1, 54);
    SE::AddUnitStat(pUnit, UNITSTAT_item_singleskill, 2, 54);
    SE::AddUnitStat(pUnit, UNITSTAT_level, 0, 0);
    CHECK(SE::GetUnitStat(pUnit, UNITSTAT_item_singleskill, 36) == 3);
    CHECK(SE::GetUnitStat(pUnit, UNITSTAT_item_singleskill, 54) == 3);
    CHECK(SE::GetUnitStat(pUnit, UNITSTAT_item_singleskill, 0) == 0);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_item_singleskill, 36) == 3);
    CHECK(SE::UnitGetStatValueUnchecked(pUnit, UNITSTAT_item_singleskill, 54) == 3);
    CHECK(SE::GetStatValueByIdAndLayer(pUnit->pStatsEx, UNITSTAT_item_singleskill, 54) == 3);
    CHECK(SE::GetMinimalStatValueShiftedThunk(pUnit->pStatsEx, UNITSTAT_item_singleskill, 54) == 3);
    CHECK(SE::GetStatFromBaseArrayThunk(pUnit->pStatsEx, UNITSTAT_item_singleskill, 36) == 3);
    CHECK(SE::GetBaseStatValue(pUnit->pStatsEx, UNITSTAT_item_singleskill, 36) == 3);
    CHECK(SE::GetStatByState(pUnit->pStatsEx, UNITSTAT_item_singleskill) == 0);
    CHECK(SE::GetStatForDamageCalc(nullptr, pUnit, UNITSTAT_item_singleskill) == 0);
    CHECK(SE::GetUnitTotalStats(pUnit) == 2);
    // Both layers come back through the pair copy, in layer order.
    D2StatStrc a[4];
    REQUIRE(SE::CopyStatPairsFromStatList(pUnit->pStatsEx, UNITSTAT_item_singleskill, a, 4) == 2);
    CHECK(a[0].uKey.nPackedStatId == StatKey(UNITSTAT_item_singleskill, 36));
    CHECK(a[1].uKey.nPackedStatId == StatKey(UNITSTAT_item_singleskill, 54));
    CHECK(SE::CopyStatPairsFromStatList(pUnit->pStatsEx, UNITSTAT_item_singleskill, a, 1) == 1);
    CHECK(SE::CopyStatPairsFromStatList(pUnit->pStatsEx, UNITSTAT_strength, a, 4) == 0);
    CHECK(SE::GetItemStatBonusValues(pUnit, UNITSTAT_item_singleskill, a, 4) == 2);
    CHECK(SE::CopyStatsToBuffer2(pUnit, a, 4) == 2);
    CHECK(a[1].nStatValue == 3);
    // Mode 1 reads the base array, 2 and the rest the full one.
    UNIT * pp = pUnit;
    SE::SetUnitStat(pUnit, UNITSTAT_strength, 40, 0);
    CHECK(SE::UnitsGetStatValueByType(UNITSTAT_strength, 1, 0, &pp) == 40);
    CHECK(SE::UnitsGetStatValueByType(UNITSTAT_strength, 2, 0, &pp) == 40);
    CHECK(SE::UnitsGetStatValueByType(UNITSTAT_strength, 0, 0, &pp) == 40);
    CHECK(SE::UnitsGetStatValueByType((eD2UnitStat)100000, 1, 0, &pp) == 0);
    CHECK(SE::UnitsCalcCombinedStatValue(pUnit, UNITSTAT_strength) == 40);
    // A stat id past itemstatcost.txt (359 rows) reads as 0.
    CHECK(SE::GetUnitStat(pUnit, (eD2UnitStat)400, 0) == 0);
    CHECK(SE::GetStatFromBaseArray(pUnit->pStatsEx, (eD2UnitStat)400, 0) == 0);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: strength reads as minaccr on a player when stored below it") {
    ENGINE_TEST_REQUIRE_DATA();
    // itemstatcost.txt row 0 (strength): fMin 1, minaccr 1, valshift 0. sFindBaseStatWithMinAccr
    // and sGetStatValueByKey return minaccr << valshift for a player or monster owner.
    UNIT * pPlayer = D2cNewUnit(UNIT_PLAYER, 1, 1);
    SE::SetUnitStat(pPlayer, UNITSTAT_strength, -5, 0);
    CHECK(SE::GetUnitStat(pPlayer, UNITSTAT_strength, 0) == 1);
    CHECK(SE::StatsGetCurrentStat(pPlayer, UNITSTAT_strength, 0) == 1);
    UNIT * pObject = D2cNewUnit(UNIT_OBJECT, 1, 2);
    SE::SetUnitStat(pObject, UNITSTAT_strength, -5, 0);
    CHECK(SE::GetUnitStat(pObject, UNITSTAT_strength, 0) == -5);
    D2cFreeUnit(pObject);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: strength per level is level * value >> 3 and follows the level") {
    ENGINE_TEST_REQUIRE_DATA();
    // itemstatcost.txt row 220 (item_strength_perlevel): op 2, op param 3, op base level,
    // op stat1 strength. CalcCombinedStatValue case 2 adds (level >> 0) * value >> 3.
    UNIT * pUnit = D2cNewUnit(UNIT_PLAYER, 1, 1);
    D2StatListExStrc * p = pUnit->pStatsEx;
    SE::SetUnitStat(pUnit, UNITSTAT_strength, 20, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_level, 16, 0);
    SE::SetUnitStat(pUnit, (eD2UnitStat)220, 8, 0);
    CHECK(SE::GetStatFromBaseArray(p, UNITSTAT_strength, 0) == 20);
    CHECK(SE::GetStatValueByIdAndLayer(p, UNITSTAT_strength, 0) == 20 + 16 * 8 / 8);
    CHECK(SE::GetStatBonusFromList(p, UNITSTAT_strength, 0) == 16);
    CHECK(SE::GetStatBonusFromLists(pUnit, UNITSTAT_strength, 0) == 16);
    CHECK(SE::UnitsCalcCombinedStatValue(pUnit, UNITSTAT_strength) == 36);
    // A level change recomputes the dependent strength: 24 * 8 >> 3 = 24.
    SE::SetUnitStat(pUnit, UNITSTAT_level, 24, 0);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 44);
    // 3/8 per level at level 24 is 9.
    SE::SetUnitStat(pUnit, (eD2UnitStat)220, 3, 0);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 29);
    // A monster owner qualifies too; an object does not (op 2 needs a player or monster list).
    UNIT * pObject = D2cNewUnit(UNIT_OBJECT, 1, 2);
    SE::SetUnitStat(pObject, UNITSTAT_level, 16, 0);
    SE::SetUnitStat(pObject, (eD2UnitStat)220, 8, 0);
    CHECK(SE::StatsGetCurrentStat(pObject, UNITSTAT_strength, 0) == 0);
    D2cFreeUnit(pObject);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: CalcStatWithPercentBonus applies a percent stat to the base") {
    ENGINE_TEST_REQUIRE_DATA();
    UNIT * pUnit = D2cNewUnit(UNIT_MONSTER, 1, 1);
    SE::SetUnitStat(pUnit, UNITSTAT_armorclass, 200, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_item_armor_percent, 50, 0);
    // item_armor_percent (row 16) is op 13 on armorclass: only an item owner's base counts, so
    // a monster's full armorclass stays 200 and the helper adds 50% of it: 200 + 100.
    CHECK(SE::GetDefenseFromUnit(pUnit) == 200);
    CHECK(SE::CalcStatWithPercentBonus(pUnit->pStatsEx, UNITSTAT_armorclass, UNITSTAT_item_armor_percent, 0) == 300);
    CHECK(SE::CalcStatWithPercentBonus(pUnit->pStatsEx, UNITSTAT_armorclass, UNITSTAT_item_armor_percent, 1) == 300);
    CHECK(SE::UnitsCalcUnitStatWithPercentBonus(pUnit, UNITSTAT_armorclass, UNITSTAT_item_armor_percent, 0) == 300);
    CHECK(SE::CalcStatWithPercentBonus(nullptr, UNITSTAT_armorclass, UNITSTAT_item_armor_percent, 0) == 0);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: an item's armor percent applies to its own defense (op 13)") {
    ENGINE_TEST_REQUIRE_DATA();
    // itemstatcost.txt row 16 (item_armor_percent): op 13, op stat1 armorclass. Case 0xd adds
    // armorclass(base) * percent / 100 when the list belongs to an item.
    UNIT * pItem = D2cNewUnit(UNIT_ITEM, 1, 5);
    SE::SetUnitStat(pItem, UNITSTAT_armorclass, 120, 0);
    SE::SetUnitStat(pItem, UNITSTAT_item_armor_percent, 50, 0);
    CHECK(SE::GetDefenseFromUnit(pItem) == 180);
    CHECK(SE::GetUnitStat(pItem, UNITSTAT_armorclass, 0) == 120);
    SE::SetUnitStat(pItem, UNITSTAT_item_armor_percent, 0, 0);
    CHECK(SE::GetDefenseFromUnit(pItem) == 120);
    D2cFreeUnit(pItem);
}

TEST_CASE("d2common: resource caps, max values and damage getters") {
    ENGINE_TEST_REQUIRE_DATA();
    UNIT * pUnit = D2cNewUnit(UNIT_MONSTER, 1, 1);
    // Life, mana and stamina are valshift 8 (itemstatcost.txt rows 6-11).
    SE::SetUnitStat(pUnit, UNITSTAT_maxhp, 100 << 8, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_hitpoints, 150 << 8, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_maxmana, 40 << 8, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_mana, 30 << 8, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_maxstamina, 50 << 8, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_stamina, 90 << 8, 0);
    CHECK(SE::GetMaxLifeFromUnit(pUnit) == 100 << 8);
    CHECK(SE::GetMaxManaFromUnit(pUnit) == 40 << 8);
    CHECK(SE::GetMaxStaminaFromUnit(pUnit) == 50 << 8);
    SE::UpdateResourceStats(pUnit);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_hitpoints, 0) == 100 << 8);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_mana, 0) == 30 << 8);  // under its cap
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_stamina, 0) == 50 << 8);
    SE::SetUnitStat(pUnit, UNITSTAT_mindamage, 3, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_maxdamage, 9, 0);
    SE::SetUnitStat(pUnit, (eD2UnitStat)23, 4, 0);  // secondary_mindamage
    SE::SetUnitStat(pUnit, (eD2UnitStat)24, 11, 0);  // secondary_maxdamage
    SE::SetUnitStat(pUnit, (eD2UnitStat)159, 6, 0);  // item_throw_mindamage
    SE::SetUnitStat(pUnit, (eD2UnitStat)160, 13, 0);  // item_throw_maxdamage
    CHECK(SE::GetMinDamageFromUnit(pUnit, 0) == 3);
    CHECK(SE::GetMaxDamageFromUnit(pUnit, 0) == 9);
    CHECK(SE::GetMinDamageFromUnit(pUnit, 1) == 4);
    CHECK(SE::GetMaxDamageFromUnit(pUnit, 1) == 11);
    CHECK(SE::GetMinThrowDamageFromUnit(pUnit) == 6);
    CHECK(SE::GetMaxThrowDamageFromUnit(pUnit) == 13);
    CHECK(SE::GetMaxDurabilityFromUnit(pUnit) == 0);
    SE::SetUnitStat(pUnit, (eD2UnitStat)73, 25, 0);  // maxdurability
    CHECK(SE::GetMaxDurabilityFromUnit(pUnit) == 25);
    CHECK(SE::GetMaxLifeFromUnit(nullptr) == 0);
    CHECK(SE::GetMinDamageFromUnit(nullptr, 1) == 0);
    CHECK(SE::GetMaxDamageFromUnit(nullptr, 0) == 0);
    CHECK(SE::GetDefenseFromUnit(nullptr) == 0);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: a player's saved stats are tracked as changed, volatile ones are not") {
    ENGINE_TEST_REQUIRE_DATA();
    UNIT * pUnit = D2cNewUnit(UNIT_PLAYER, 1, 1);
    // strength is Saved in itemstatcost.txt; hitpoints is skipped by sTrackChangedStat.
    SE::SetUnitStat(pUnit, UNITSTAT_strength, 30, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_hitpoints, 50 << 8, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_level, 2, 0);
    D2StatListExStrc * p = pUnit->pStatsEx;
    REQUIRE(p->sChangedStats.wCount == 2);
    CHECK(p->sChangedStats.pChangedStatIds[0] == StatKey(UNITSTAT_strength, 0));
    CHECK(p->sChangedStats.pChangedStatIds[1] == StatKey(UNITSTAT_level, 0));
    gSeen.clear();
    SE::IterateChangedStats(pUnit, pUnit, RecordStat);
    REQUIRE(gSeen.size() == 2);
    CHECK(gSeen[0].nStat == UNITSTAT_strength);
    CHECK(gSeen[0].nValue == 30);
    CHECK(gSeen[1].nStat == UNITSTAT_level);
    CHECK(gSeen[1].nValue == 2);
    // 00196a9b returns early when the changed-list search gives an insert position (stat absent)
    // and dispatches only when it gives -1 (stat present): strength is sent, hitpoints is not.
    gSeen.clear();
    SE::DispatchUnchangedStatToCallback(pUnit, pUnit, UNITSTAT_hitpoints, RecordStat);
    CHECK(gSeen.empty());
    SE::DispatchUnchangedStatToCallback(pUnit, pUnit, UNITSTAT_strength, RecordStat);
    REQUIRE(gSeen.size() == 1);
    CHECK(gSeen[0].nStat == UNITSTAT_strength);
    CHECK(gSeen[0].nValue == 30);
    SE::ClearChangedStatFlags(pUnit);
    CHECK(p->sChangedStats.wCount == 0);
    CHECK(p->sChangedStats.pChangedStatIds == nullptr);
    // A removed stat reports 0.
    SE::SetUnitStat(pUnit, UNITSTAT_strength, 0, 0);
    gSeen.clear();
    SE::IterateChangedStats(pUnit, pUnit, RecordStat);
    REQUIRE(gSeen.size() == 1);
    CHECK(gSeen[0].nStat == UNITSTAT_strength);
    CHECK(gSeen[0].nValue == 0);
    // A monster tracks nothing.
    UNIT * pMon = D2cNewUnit(UNIT_MONSTER, 1, 2);
    SE::SetUnitStat(pMon, UNITSTAT_strength, 30, 0);
    CHECK(pMon->pStatsEx->sChangedStats.wCount == 0);
    D2cFreeUnit(pMon);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: the change callback fires for fCallback stats with old and new values") {
    ENGINE_TEST_REQUIRE_DATA();
    // itemstatcost.txt row 127 (item_allskills) has fCallback; strength does not.
    gChanges.clear();
    UNIT * pUnit = D2cNewUnit(UNIT_PLAYER, 1, 1, 0, RecordChange);
    SE::SetUnitStat(pUnit, UNITSTAT_strength, 10, 0);
    CHECK(gChanges.empty());
    SE::SetUnitStat(pUnit, UNITSTAT_item_allskills, 2, 0);
    SE::AddUnitStat(pUnit, UNITSTAT_item_allskills, 1, 0);
    REQUIRE(gChanges.size() == 2);
    CHECK(gChanges[0].nKey == StatKey(UNITSTAT_item_allskills, 0));
    CHECK(gChanges[0].nOld == 0);
    CHECK(gChanges[0].nNew == 2);
    CHECK(gChanges[1].nOld == 2);
    CHECK(gChanges[1].nNew == 3);
    D2cFreeUnit(pUnit);
    gChanges.clear();
}

TEST_CASE("d2common: a child list adds into the root and is taken back on detach") {
    ENGINE_TEST_REQUIRE_DATA();
    UNIT * pUnit = D2cNewUnit(UNIT_MONSTER, 1, 1);
    SE::SetUnitStat(pUnit, UNITSTAT_strength, 10, 0);
    D2StatListExStrc * pChild = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 0, UNIT_MONSTER, 1);
    SE::SetStatValue(pChild, UNITSTAT_strength, 5, 0);
    SE::SetStatValue(pChild, UNITSTAT_mindamage, 7, 0);
    SE::SetState(pChild, UNIT_STATE_MIGHT);
    SE::AttachStatListToUnit(pUnit, pChild, 1);
    CHECK(pChild->sStatList.pParent == pUnit->pStatsEx);
    CHECK(pUnit->pStatsEx->pActiveHead == pChild);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 15);
    CHECK(SE::GetUnitStat(pUnit, UNITSTAT_strength, 0) == 10);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_mindamage, 0) == 7);
    // Base changes in the child follow into the root.
    SE::AddStatValue(pChild, UNITSTAT_strength, 3, 0);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 18);
    CHECK(SE::GetStatsByState(pUnit, UNIT_STATE_MIGHT) == pChild);
    CHECK(SE::GetStatListByStateOrFlagsIfNotExists(pUnit, UNIT_STATE_MIGHT, 0) == pChild);
    CHECK(SE::GetStatList(pUnit, UNIT_STATE_MIGHT, 0) == pChild);
    CHECK(SE::GetStatList(pUnit, UNIT_STATE_MIGHT, 0x80) == nullptr);
    CHECK(SE::GetStatsByState(pUnit, UNIT_STATE_AMPLIFYDAMAGE) == nullptr);
    // Attaching a list to itself (a cycle) is refused.
    SE::AttachStatListToUnit(pUnit, pUnit->pStatsEx, 1);
    CHECK(pUnit->pStatsEx->sStatList.pParent == nullptr);
    SE::SetExpireFunc(pChild, RecordExpire);
    gExpireCalls = 0;
    SE::RemoveAndRecalc(pUnit, pChild);
    CHECK(gExpireCalls == 1);
    CHECK(gExpireState == UNIT_STATE_MIGHT);
    CHECK(pChild->sStatList.pParent == nullptr);
    CHECK(pUnit->pStatsEx->pActiveHead == nullptr);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 10);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_mindamage, 0) == 0);
    SE::FreeStatList(&pChild->sStatList);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: an inactive attach skips damage-related stats") {
    ENGINE_TEST_REQUIRE_DATA();
    // mindamage (row 21) is damagerelated; strength is not. bActive 0 sets 0x40000000.
    UNIT * pUnit = D2cNewUnit(UNIT_PLAYER, 1, 1);
    UNIT * pItem = D2cNewUnit(UNIT_ITEM, 1, 77);
    SE::SetUnitStat(pItem, UNITSTAT_strength, 5, 0);
    SE::SetUnitStat(pItem, UNITSTAT_mindamage, 7, 0);
    SE::AttachStatListToUnit(pUnit, pItem->pStatsEx, 0);
    CHECK((pItem->pStatsEx->sStatList.nFlags & 0x40000000) != 0);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 5);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_mindamage, 0) == 0);
    uint32_t bNotDynamic = 9;
    CHECK(SE::SeverItemGetOwner(pItem, &bNotDynamic) == pUnit);
    CHECK(bNotDynamic == 0);
    // Activation adds the damage stats; a second activation does nothing.
    CHECK(SE::ActivateItemStats(pUnit, pItem) == 1);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_mindamage, 0) == 7);
    CHECK(SE::ActivateItemStats(pUnit, pItem) == 0);
    CHECK(SE::SeverItemGetOwner(pItem, &bNotDynamic) == pUnit);
    CHECK(bNotDynamic == 1);
    CHECK(SE::DeactivateItemStats(pUnit, pItem) == 1);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_mindamage, 0) == 0);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 5);
    CHECK(SE::DeactivateItemStats(pUnit, pItem) == 0);
    CHECK(SE::ActivateItemStats(nullptr, pItem) == 0);
    CHECK(SE::DeactivateItemStats(pUnit, nullptr) == 0);
    // Freeing the item's list rolls its stats back out of the player.
    SE::RemoveFromOwnerAndRecalc(pUnit, pItem);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 0);
    D2cFreeUnit(pItem);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: defense per level on an item uses the wearer's level (op 4)") {
    ENGINE_TEST_REQUIRE_DATA();
    // itemstatcost.txt row 214 (item_armor_perlevel): op 4, op param 3, op base level, op stat1
    // armorclass. Case 4 reads the level of the unit the list is attached to: 16 * 8 >> 3 = 16.
    UNIT * pUnit = D2cNewUnit(UNIT_PLAYER, 1, 1);
    SE::SetUnitStat(pUnit, UNITSTAT_level, 16, 0);
    UNIT * pItem = D2cNewUnit(UNIT_ITEM, 1, 77);
    SE::SetUnitStat(pItem, UNITSTAT_item_armor_perlevel, 8, 0);
    CHECK(SE::GetDefenseFromUnit(pItem) == 0);  // not worn: no level to read
    SE::AttachStatListToUnit(pUnit, pItem->pStatsEx, 1);
    CHECK(SE::GetDefenseFromUnit(pItem) == 16);
    CHECK(SE::GetDefenseFromUnit(pUnit) == 16);
    D2cFreeUnit(pItem);
    CHECK(SE::GetDefenseFromUnit(pUnit) == 0);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: timed child lists expire by countdown or by frame") {
    ENGINE_TEST_REQUIRE_DATA();
    UNIT * pUnit = D2cNewUnit(UNIT_MONSTER, 1, 1);
    D2StatListExStrc * pA = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 0, UNIT_MONSTER, 1);
    SE::SetStatValue(pA, UNITSTAT_strength, 4, 0);
    SE::SetState(pA, UNIT_STATE_MIGHT);
    SE::SetTimeoutWithFlag(pA, 2);
    SE::AttachStatListToUnit(pUnit, pA, 1);
    D2StatListExStrc * pB = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 0, UNIT_MONSTER, 1);
    SE::SetStatValue(pB, UNITSTAT_level, 3, 0);
    SE::SetState(pB, UNIT_STATE_AMPLIFYDAMAGE);
    SE::SetTimeoutWithFlag(pB, 100);
    SE::AttachStatListToUnit(pUnit, pB, 1);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 4);
    // Frame 0 counts each timed list down by one.
    SE::RemoveStatListAfterTimeout(pUnit, 0);
    CHECK(SE::GetStatsByState(pUnit, UNIT_STATE_MIGHT) == pA);
    SE::RemoveStatListAfterTimeout(pUnit, 0);
    CHECK(SE::GetStatsByState(pUnit, UNIT_STATE_MIGHT) == nullptr);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 0);
    // pB, the head, was counted twice on the second call: after a list is freed the walk
    // restarts at the head (00196f83), so pB holds 100 - 3 = 97. A frame number frees lists
    // whose timeout is at or before it.
    CHECK(SE::GetExpireFrame(pB) == 97);
    SE::RemoveStatListAfterTimeout(pUnit, 96);
    CHECK(SE::GetStatsByState(pUnit, UNIT_STATE_AMPLIFYDAMAGE) == pB);
    SE::RemoveStatListAfterTimeout(pUnit, 97);
    CHECK(SE::GetStatsByState(pUnit, UNIT_STATE_AMPLIFYDAMAGE) == nullptr);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_level, 0) == 0);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: MarkUnitStatsChanged frees the lists flagged for removal") {
    ENGINE_TEST_REQUIRE_DATA();
    UNIT * pUnit = D2cNewUnit(UNIT_MONSTER, 1, 1);
    D2StatListExStrc * pKeep = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 0, UNIT_MONSTER, 1);
    SE::SetState(pKeep, UNIT_STATE_AMPLIFYDAMAGE);
    SE::SetStatValue(pKeep, UNITSTAT_level, 2, 0);
    SE::AttachStatListToUnit(pUnit, pKeep, 1);
    // Flag 4 on a child sets flag 2 on the root when attached.
    D2StatListExStrc * pDrop = (D2StatListExStrc *)SE::AllocStatList(nullptr, 4, 0, UNIT_MONSTER, 1);
    SE::SetState(pDrop, UNIT_STATE_MIGHT);
    SE::SetStatValue(pDrop, UNITSTAT_strength, 6, 0);
    SE::AttachStatListToUnit(pUnit, pDrop, 1);
    IS::SetState(pUnit, UNIT_STATE_MIGHT, 1);
    CHECK((pUnit->pStatsEx->sStatList.nFlags & 2) == 2);
    SE::MarkUnitStatsChanged(pUnit);
    CHECK((pUnit->pStatsEx->sStatList.nFlags & 2) == 0);
    CHECK(SE::GetStatsByState(pUnit, UNIT_STATE_MIGHT) == nullptr);
    CHECK(SE::GetStatsByState(pUnit, UNIT_STATE_AMPLIFYDAMAGE) == pKeep);
    CHECK(IS::StatsGetState(pUnit, UNIT_STATE_MIGHT) == 0);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 0);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_level, 0) == 2);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: on death only states that stay on death keep their lists") {
    ENGINE_TEST_REQUIRE_DATA();
    // states.txt: alignment (105) has plrstaydeath/monstaydeath, might (33) does not.
    UNIT * pUnit = D2cNewUnit(UNIT_PLAYER, 1, 1);
    D2StatListExStrc * pAlign = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 0, UNIT_PLAYER, 1);
    SE::SetState(pAlign, UNIT_STATE_ALIGNMENT);
    SE::SetStatValue(pAlign, UNITSTAT_alignment, 1, 0);
    SE::AttachStatListToUnit(pUnit, pAlign, 1);
    D2StatListExStrc * pMight = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 0, UNIT_PLAYER, 1);
    SE::SetState(pMight, UNIT_STATE_MIGHT);
    SE::AttachStatListToUnit(pUnit, pMight, 1);
    CHECK(SE::StatsGetAlignment(pUnit) == 1);
    SE::RecalcAfterRemove(pUnit);
    CHECK(SE::GetStatsByState(pUnit, UNIT_STATE_MIGHT) == nullptr);
    CHECK(SE::GetStatsByState(pUnit, UNIT_STATE_ALIGNMENT) == pAlign);
    CHECK(SE::StatsGetAlignment(pUnit) == 1);
    D2cFreeUnit(pUnit);
    // Units past monsters are always alignment 2 (00196cac).
    UNIT * pObject = D2cNewUnit(UNIT_OBJECT, 1, 2);
    CHECK(SE::StatsGetAlignment(pObject) == 2);
    D2cFreeUnit(pObject);
}

TEST_CASE("d2common: disabling a state list moves it to the inactive chain") {
    ENGINE_TEST_REQUIRE_DATA();
    UNIT * pUnit = D2cNewUnit(UNIT_MONSTER, 1, 1);
    D2StatListExStrc * pList = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 0, UNIT_MONSTER, 1);
    SE::SetState(pList, UNIT_STATE_MIGHT);
    SE::SetStatValue(pList, UNITSTAT_strength, 9, 0);
    SE::AttachStatListToUnit(pUnit, pList, 1);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 9);
    CHECK(SE::ToggleStateDisabled(pUnit, UNIT_STATE_MIGHT, 1) == 1);
    CHECK(SE::ToggleStateDisabled(pUnit, UNIT_STATE_MIGHT, 1) == 0);
    CHECK(pUnit->pStatsEx->pInactiveHead == pList);
    CHECK(pUnit->pStatsEx->pActiveHead == nullptr);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 0);
    // Still found by state, and by flags through the inactive chain (0x2000).
    CHECK(SE::GetStatsByState(pUnit, UNIT_STATE_MIGHT) == pList);
    CHECK(SE::GetStatList(pUnit, UNIT_STATE_MIGHT, 0x2000) == pList);
    CHECK(SE::ToggleStateDisabled(pUnit, UNIT_STATE_MIGHT, 0) == 1);
    CHECK(SE::ToggleStateDisabled(pUnit, UNIT_STATE_MIGHT, 0) == 0);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 9);
    CHECK(SE::ToggleStateDisabled(pUnit, UNIT_STATE_AMPLIFYDAMAGE, 1) == 0);
    CHECK(SE::ToggleStateDisabled(pUnit, 0, 1) == 0);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: the overlay list is emptied and the overlay flag toggles") {
    ENGINE_TEST_REQUIRE_DATA();
    UNIT * pUnit = D2cNewUnit(UNIT_MONSTER, 1, 1);
    D2StatListExStrc * pOverlay = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0x80, 0, UNIT_MONSTER, 1);
    SE::SetStatValue(pOverlay, UNITSTAT_strength, 3, 0);
    SE::SetStatValue(pOverlay, UNITSTAT_level, 4, 0);
    SE::AttachStatListToUnit(pUnit, pOverlay, 1);
    CHECK(SE::GetStatsByFlags(pUnit, 0x80) == pOverlay);
    SE::SetOverlayPending(pUnit);
    CHECK(SE::IsOverlayPending(pUnit) == 1);
    SE::RemoveAllStatsFromOverlay(pUnit);
    CHECK(SE::IsOverlayPending(pUnit) == 0);
    CHECK(SE::GetStatCountFromStatList(pOverlay) == 0);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 0);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_level, 0) == 0);
    D2cFreeUnit(pUnit);
}

// ---------------------------------------------------------------------------------------
// States (DataTbls/ItemStats.cpp): the states.txt flag tables and a unit's state bits.
// ---------------------------------------------------------------------------------------

TEST_CASE("d2common: states.txt flag columns for known states") {
    ENGINE_TEST_REQUIRE_DATA();
    // might is an aura; amplifydamage is a curse and curable; neither the other way.
    CHECK(IS::CheckStateFlagArray1(UNIT_STATE_MIGHT) != 0);
    CHECK(IS::CheckStateFlagArray1(UNIT_STATE_AMPLIFYDAMAGE) == 0);
    CHECK(IS::CheckStateFlagArray11(UNIT_STATE_AMPLIFYDAMAGE) != 0);
    CHECK(IS::CheckStateFlagArray11(UNIT_STATE_MIGHT) == 0);
    CHECK(IS::CheckStateFlagArray12(UNIT_STATE_AMPLIFYDAMAGE) != 0);
    CHECK(IS::CheckStateFlagArray12(UNIT_STATE_MIGHT) == 0);
    // freeze (1) makes monsters shatter and turns them blue.
    CHECK(IS::CheckStateFlagArray31(1) != 0);
    CHECK(IS::CheckStateFlagArray31(UNIT_STATE_MIGHT) == 0);
    CHECK(IS::CheckStateFlagArray30(UNIT_STATE_MIGHT) == 0);
    CHECK(IS::CheckStateFlagArray4(UNIT_STATE_MIGHT) == 0);
    CHECK(IS::CheckStateFlagArray2(UNIT_STATE_MIGHT) == 0);
    // Out of range ids answer 0.
    CHECK(IS::CheckStateFlagArray1((eD2States)-1) == 0);
    CHECK(IS::CheckStateFlagArray11((eD2States)5000) == 0);
    CHECK(IS::CheckStateFlagArray12(5000) == 0);
    CHECK(IS::CheckStateFlagArray30(5000) == 0);
    CHECK(IS::CheckStateFlagArray31(5000) == 0);
    CHECK(IS::CheckStateFlagArray4((eD2States)5000) == 0);
    // alignment stays on death for players and monsters; might does not.
    UNIT tPlayer;
    memset(&tPlayer, 0, sizeof(tPlayer));
    tPlayer.eType = UNIT_PLAYER;
    UNIT tMonster;
    memset(&tMonster, 0, sizeof(tMonster));
    tMonster.eType = UNIT_MONSTER;
    CHECK(IS::StatesDoesStateStayOnDeath(&tPlayer, UNIT_STATE_ALIGNMENT) != 0);
    CHECK(IS::StatesDoesStateStayOnDeath(&tMonster, UNIT_STATE_ALIGNMENT) != 0);
    CHECK(IS::StatesDoesStateStayOnDeath(&tPlayer, UNIT_STATE_MIGHT) == 0);
    CHECK(IS::StatesDoesStateStayOnDeath(nullptr, UNIT_STATE_MIGHT) == 0);
    CHECK(IS::StatesDoesStateStayOnDeath(&tPlayer, -1) == 0);
}

TEST_CASE("d2common: setting and clearing a state bit on a unit") {
    ENGINE_TEST_REQUIRE_DATA();
    UNIT * pUnit = D2cNewUnit(UNIT_MONSTER, 1, 1);
    CHECK(IS::StatsGetState(pUnit, UNIT_STATE_MIGHT) == 0);
    IS::SetState(pUnit, UNIT_STATE_MIGHT, 1);
    CHECK(IS::StatsGetState(pUnit, UNIT_STATE_MIGHT) != 0);
    CHECK(SE::GetStateBitFlag(pUnit, UNIT_STATE_MIGHT) != 0);
    CHECK(IS::StatsGetState(pUnit, UNIT_STATE_AMPLIFYDAMAGE) == 0);
    // The changed-state half (after the 6 words of states) records the toggle.
    const int * pFlags = SE::GetStateFlags(pUnit);
    CHECK((pFlags[6 + (UNIT_STATE_MIGHT >> 5)] & (1 << (UNIT_STATE_MIGHT & 31))) != 0);
    CHECK(IS::StatesHasAuraFlagState(pUnit) == 1);
    CHECK(IS::StatesHasDamBlueFlagState(pUnit) == 1);
    CHECK(IS::StatesHasRestrictFlagState(pUnit) == 0);
    CHECK(IS::CheckUnitHasStateFlagIndex(pUnit, 1) == 1);
    CHECK(IS::CheckUnitHasStateFlagIndex(pUnit, 0x28) == 0);
    CHECK(IS::CheckUnitHasStateFlagIndex(nullptr, 1) == 0);
    CHECK(IS::UnitGetStateListStateFlagsThunk(pUnit) == SE::GetStateFlags(pUnit));
    IS::SetState(pUnit, UNIT_STATE_MIGHT, 0);
    CHECK(IS::StatsGetState(pUnit, UNIT_STATE_MIGHT) == 0);
    CHECK(IS::StatesHasAuraFlagState(pUnit) == 0);
    // Poison turns the life bar green; freeze shatters and is blue.
    IS::SetState(pUnit, UNIT_STATE_POISON, 1);
    CHECK(IS::StatesHasGreenFlagState(pUnit) == 1);
    IS::SetState(pUnit, 1, 1);
    CHECK(IS::StatesHasShatterFlagState(pUnit) == 1);
    CHECK(IS::StatesHasBlueFlagState(pUnit) == 1);
    // States of out-of-range ids and of unit types without states read 0.
    CHECK(IS::StatsGetState(pUnit, (eD2States)5000) == 0);
    CHECK(IS::StatsGetState(nullptr, UNIT_STATE_POISON) == 0);
    UNIT * pItem = D2cNewUnit(UNIT_ITEM, 1, 2);
    CHECK(IS::StatsGetState(pItem, UNIT_STATE_POISON) == 0);
    D2cFreeUnit(pItem);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: werewolf form marks the unit shapeshifted until cleared") {
    ENGINE_TEST_REQUIRE_DATA();
    // states.txt: wolf (139) and bear (140) carry disguise, so SetUnitState sets
    // UNITFLAGEX_ISSHAPESHIFTED; clearing the last disguise state clears it.
    UNIT * pUnit = D2cNewUnit(UNIT_PLAYER, 1, 1);
    CHECK(IS::UnitsIsShapeshifted(pUnit) == 0);
    IS::SetState(pUnit, UNIT_STATE_WOLF, 1);
    CHECK(IS::UnitsIsShapeshifted(pUnit) == 1);
    CHECK(IS::StatesHasRestrictFlagState(pUnit) == 1);
    IS::SetState(pUnit, UNIT_STATE_BEAR, 1);
    IS::SetState(pUnit, UNIT_STATE_WOLF, 0);
    CHECK(IS::UnitsIsShapeshifted(pUnit) == 1);  // bear still disguises
    IS::SetState(pUnit, UNIT_STATE_BEAR, 0);
    CHECK(IS::UnitsIsShapeshifted(pUnit) == 0);
    CHECK(IS::UnitsIsShapeshifted(nullptr) == 0);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: gfx state flags set, read, move and clear") {
    ENGINE_TEST_REQUIRE_DATA();
    UNIT * pUnit = D2cNewUnit(UNIT_PLAYER, 1, 1);
    CHECK(IS::StatesHasAnyGfxFlag(pUnit) == 0);
    IS::D2StatesTogglegfx(pUnit, UNIT_STATE_MIGHT, 1);
    CHECK(IS::GetStateGfxFlag(pUnit, UNIT_STATE_MIGHT) != 0);
    CHECK(IS::GetStateGfxFlag(pUnit, UNIT_STATE_POISON) == 0);
    CHECK(IS::GetStateGfxFlag(pUnit, (eD2States)5000) == 0);
    CHECK(IS::StatesHasAnyGfxFlag(pUnit) == 1);
    IS::D2StatesTogglegfx(pUnit, UNIT_STATE_MIGHT, 0);
    CHECK(IS::StatesHasAnyGfxFlag(pUnit) == 0);
    IS::D2StatesTogglegfx(pUnit, UNIT_STATE_POISON, 1);
    IS::StatesClearGfxFlags(pUnit);
    CHECK(IS::StatesHasAnyGfxFlag(pUnit) == 0);
    CHECK(IS::StatesAssertGetGfxFlags(pUnit) == SE::GetUnitGfxFlags(pUnit));
    // SetUnitState marks a toggled state in this same second half (pStateFlags[words + state / 32]),
    // so a state just set is also a gfx bit until cleared.
    IS::SetState(pUnit, UNIT_STATE_MIGHT, 1);
    IS::SetState(pUnit, UNIT_STATE_POISON, 1);
    CHECK(IS::GetStateGfxFlag(pUnit, UNIT_STATE_POISON) != 0);
    IS::StatesClearGfxFlags(pUnit);
    // Moving a mask copies the masked active states into gfx and clears them.
    uint32_t aMask[6] = {0, 0, 0, 0, 0, 0};
    aMask[UNIT_STATE_MIGHT >> 5] |= 1u << (UNIT_STATE_MIGHT & 31);
    IS::StatesMoveToGfxFlags(pUnit, aMask);
    CHECK(IS::StatsGetState(pUnit, UNIT_STATE_MIGHT) == 0);
    CHECK(IS::StatsGetState(pUnit, UNIT_STATE_POISON) != 0);
    CHECK(IS::GetStateGfxFlag(pUnit, UNIT_STATE_MIGHT) != 0);
    // A player keeps only the states that stay on its death (plrstaydeath); the rest go to gfx.
    IS::SetState(pUnit, UNIT_STATE_ALIGNMENT, 1);
    IS::StatesClearGfxFlags(pUnit);
    IS::StatesFilterStatesByContext(pUnit, 0);
    CHECK(IS::StatsGetState(pUnit, UNIT_STATE_ALIGNMENT) != 0);
    CHECK(IS::StatsGetState(pUnit, UNIT_STATE_POISON) == 0);
    CHECK(IS::GetStateGfxFlag(pUnit, UNIT_STATE_POISON) != 0);
    CHECK(IS::GetStateGfxFlag(pUnit, UNIT_STATE_ALIGNMENT) == 0);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: each states.txt flag query reads its own column") {
    ENGINE_TEST_REQUIRE_DATA();
    // The StatesHas*FlagState wrappers are CheckUnitHasStateFlagIndex on a fixed column; set
    // each state in turn and compare them with the index the decompilation names.
    typedef BOOL(__stdcall * HasFn)(UNIT *);
    struct Col {
        HasFn pfn;
        uint32_t nIdx;
    };
    const Col aCols[] = {
        {IS::StatesHasAuraFlagState, 1},        {IS::StatesHasPgsvFlagState, 4},
        {(HasFn)IS::StatesHasHideFlagState, 2}, {IS::StatesHasActiveFlagState, 5},
        {IS::StatesHasRemHitFlagState, 6},      {IS::StatesHasDamBlueFlagState, 7},
        {IS::StatesHasDamRedFlagState, 8},      {IS::StatesHasAttBlueFlagState, 9},
        {IS::StatesHasAttRedFlagState, 10},     {IS::StatesHasBlueFlagState, 0x12},
        {IS::StatesHasArmBlueFlagState, 0x13},  {IS::StatesHasRfBlueFlagState, 0x14},
        {IS::StatesHasRcBlueFlagState, 0x15},   {IS::StatesHasRlBlueFlagState, 0x16},
        {IS::StatesHasRpBlueFlagState, 0x17},   {IS::StatesHasArmRedFlagState, 0x19},
        {IS::StatesHasRfRedFlagState, 0x1a},    {IS::StatesHasRcRedFlagState, 0x1b},
        {IS::StatesHasRlRedFlagState, 0x1c},    {IS::StatesHasRpRedFlagState, 0x1d},
        {IS::StatesHasExpFlagState, 0x1e},      {IS::StatesHasShatterFlagState, 0x1f},
        {IS::StatesHasLifeFlagState, 0x20},     {(HasFn)IS::StatesHasUdeadFlagState, 0x21},
        {IS::StatesHasGreenFlagState, 0x22},
    };
    UNIT * pUnit = D2cNewUnit(UNIT_MONSTER, 1, 1);
    int nTrue = 0;
    for (int nState = 1; nState < 185; ++nState) {
        IS::SetState(pUnit, nState, 1);
        for (const Col & c : aCols) {
            const BOOL b = c.pfn(pUnit);
            CHECK(b == IS::CheckUnitHasStateFlagIndex(pUnit, c.nIdx));
            nTrue += b ? 1 : 0;
        }
        CHECK(IS::StatesHasRestrictFlagState(pUnit) == IS::CheckUnitHasStateFlagIndex(pUnit, 0x11));
        IS::SetState(pUnit, nState, 0);
    }
    CHECK(nTrue > 0);
    // pgsv states move to gfx.
    IS::SetState(pUnit, UNIT_STATE_MIGHT, 1);
    IS::StatesClearGfxFlags(pUnit);
    IS::StatesMovePgsvToGfx(pUnit);
    CHECK(IS::StatsGetState(pUnit, UNIT_STATE_MIGHT) != 0);  // might is not pgsv
    D2cFreeUnit(pUnit);
}
