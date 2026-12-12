// Redivivus' own code, not recovered from any Blizzard binary.
//
// The damage-record helpers of the server missiles (D2Game MissilesMode SetElementalDamageField,
// GetElementalDamageField, AddElementalDamageBonus, SetDamageByElementType, ClearDamageStruct and
// CalcElementalDamage): for one missile of each missiles.txt EType, which D2DamageStrc field each
// writes, reads or clears. The field per element type comes from the decompiled switches (mac
// 001cbed8 and its neighbours; win 005a9270); the missiles are made by a monster in a Cold Plains room
// and freed again.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Common/Units/Missile.h"
#include "Source/D2Game/Missiles/MissilesMode.h"
#include "Source/D2Game/Skills/SkillsServer.h"

using namespace d2game_units;

namespace d2game_items2_mdmg {

namespace MMode = D2Game::MISSILES::MissilesMode;

// The D2DamageStrc field each element type maps to.
int D2DamageStrc::*FieldOf(int eElem) {
    switch (eElem) {
        case 0: return &D2DamageStrc::dwPhysDamage;   // ELEMENTAL_NONE
        case 1: return &D2DamageStrc::dwFireDmg;      // FIRE
        case 2: return &D2DamageStrc::dwLtngDamage;   // LIGHTNING
        case 3: return &D2DamageStrc::dwMagDamage;    // MAGIC
        case 4: return &D2DamageStrc::dwColdDmg;      // COLD
        case 5: return &D2DamageStrc::dwPoisDamage;   // POISON
        case 6: return &D2DamageStrc::dwLifeLeech;    // LIFEDRAIN
        case 7: return &D2DamageStrc::dwManaLeech;    // MANADRAIN
        case 8: return &D2DamageStrc::dwStamLeech;    // STAMDRAIN
        case 9: return &D2DamageStrc::dwStunLen;      // STUN
        case 11: return &D2DamageStrc::dwBurnDmg;     // BURNING (10 is RANDOM, in no switch)
        case 12: return &D2DamageStrc::dwColdDmg;     // FREEZE
    }
    return nullptr;
}

// The length a zero damage clears in SetElementalDamageField, and SetDamageByElementType writes.
int D2DamageStrc::*LengthOf(int eElem) {
    switch (eElem) {
        case 4: return &D2DamageStrc::dwColdLength;
        case 5: return &D2DamageStrc::dwPoisLength;
        case 11: return &D2DamageStrc::dwBurnLen;
        case 12: return &D2DamageStrc::dwFrzLength;
    }
    return nullptr;
}

int D2DamageStrc::*const kAllFields[] = {
    &D2DamageStrc::dwPhysDamage, &D2DamageStrc::dwFireDmg,   &D2DamageStrc::dwBurnDmg,    &D2DamageStrc::dwBurnLen,
    &D2DamageStrc::dwLtngDamage, &D2DamageStrc::dwMagDamage, &D2DamageStrc::dwColdDmg,    &D2DamageStrc::dwPoisDamage,
    &D2DamageStrc::dwPoisLength, &D2DamageStrc::dwColdLength, &D2DamageStrc::dwFrzLength, &D2DamageStrc::dwLifeLeech,
    &D2DamageStrc::dwManaLeech,  &D2DamageStrc::dwStamLeech, &D2DamageStrc::dwStunLen,
};
const int kFieldCount = (int)(sizeof(kAllFields) / sizeof(kAllFields[0]));

// Every field a distinct non-zero value.
D2DamageStrc Filled() {
    D2DamageStrc d;
    memset(&d, 0, sizeof(d));
    for (int i = 0; i < kFieldCount; i++) {
        d.*kAllFields[i] = 1000 + i;
    }
    return d;
}

// Fields other than the ones named that differ between a and b.
int OthersChanged(const D2DamageStrc & a, const D2DamageStrc & b, int D2DamageStrc::*p1, int D2DamageStrc::*p2 = nullptr) {
    int n = 0;
    for (int i = 0; i < kFieldCount; i++) {
        if (kAllFields[i] == p1 || kAllFields[i] == p2) {
            continue;
        }
        n += a.*kAllFields[i] != b.*kAllFields[i] ? 1 : 0;
    }
    return n;
}

struct Shooter {
    ::SGAMEDATA * pGame = nullptr;
    D2UnitStrc * pMonster = nullptr;
    int nX = 0;
    int nY = 0;
};

Shooter MakeShooter() {
    Shooter t;
    t.pGame = GetWorld()->pGame;
    D2RoomStrc * pRoom = EngineTest::PopulatedRoom(t.pGame, LEVEL_ColdPlains, &t.nX, &t.nY);
    if (pRoom) {
        t.pMonster = D2Game::Monsters::Spawn::SpawnMonster(t.pGame, pRoom, 0, t.nX, t.nY, 1);
    }
    return t;
}

// The first missiles.txt row of the element type that a monster can fire.
D2UnitStrc * MissileOfElement(const Shooter & t, int eElem, int * pRow) {
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMissilesSize;
    for (int nRow = 0; nRow < nRows; nRow++) {
        // baalfx control (625) reads the quest record in its do-function.
        if (nRow == 625 || D2Common::Units::Missile::GetElemTypeFromMissileId(nRow) != eElem) {
            continue;
        }
        D2UnitStrc * pMissile = D2Game::SKILLS::SkillsServer::CreateMissileFromUnit(t.pGame, nRow, t.pMonster, 0, 1, 0, 0, t.nX + 3, t.nY, 0);
        if (pMissile) {
            *pRow = nRow;
            return pMissile;
        }
    }
    return nullptr;
}

}  // namespace d2game_items2_mdmg

using namespace d2game_items2_mdmg;

TEST_CASE("d2game items2: the missile damage-field helpers follow the missile's missiles.txt EType") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    ResetSeed(0x5d10);
    Shooter t = MakeShooter();
    REQUIRE(t.pMonster != nullptr);
    int nElements = 0;
    for (int eElem = 0; eElem <= 12; eElem++) {
        CAPTURE(eElem);
        int nRow = -1;
        D2UnitStrc * pMissile = MissileOfElement(t, eElem, &nRow);
        if (!pMissile) {
            continue;
        }
        CAPTURE(nRow);
        nElements++;
        if (eElem == 10) {
            // ELEMENTAL_RANDOM is in none of the switches: nothing is written, the read gives 0, and
            // the clear only takes the damage fields and the default case's lengths.
            D2DamageStrc d0 = Filled();
            D2DamageStrc d = d0;
            MMode::SetElementalDamageField(0, pMissile, 0, &d, 77);
            MMode::AddElementalDamageBonus(t.pGame, pMissile, nullptr, &d, 5);
            MMode::SetDamageByElementType(t.pGame, pMissile, nullptr, &d, 33);
            CHECK(OthersChanged(d0, d, nullptr) == 0);
            CHECK(MMode::GetElementalDamageField(0, pMissile, 0, &d, 0) == 0);
            continue;
        }
        int D2DamageStrc::*pField = FieldOf(eElem);
        int D2DamageStrc::*pLength = LengthOf(eElem);

        // SetElementalDamageField writes the element's field only.
        D2DamageStrc d0 = Filled();
        D2DamageStrc d = d0;
        MMode::SetElementalDamageField(0, pMissile, 0, &d, 77);
        CHECK(d.*pField == 77);
        CHECK(OthersChanged(d0, d, pField) == 0);
        // A damage of 0 also clears the length of cold, poison, burning and freeze.
        d = d0;
        MMode::SetElementalDamageField(0, pMissile, 0, &d, 0);
        CHECK(d.*pField == 0);
        if (pLength) {
            CHECK(d.*pLength == 0);
        }
        CHECK(OthersChanged(d0, d, pField, pLength) == 0);

        // GetElementalDamageField reads the same field.
        d = d0;
        CHECK(MMode::GetElementalDamageField(0, pMissile, 0, &d, 0) == d0.*pField);

        // AddElementalDamageBonus adds to it; for FREEZE the original stores the bonus instead
        // (mac 001cbed8: nMagicMaxDamage = nBonusDamage, the +0x24 cold field).
        d = d0;
        MMode::AddElementalDamageBonus(t.pGame, pMissile, nullptr, &d, 5);
        CHECK(d.*pField == (eElem == 12 ? 5 : d0.*pField + 5));
        CHECK(OthersChanged(d0, d, pField) == 0);

        // SetDamageByElementType writes the duration of cold, poison, stun, burning and freeze.
        d = d0;
        MMode::SetDamageByElementType(t.pGame, pMissile, nullptr, &d, 33);
        int D2DamageStrc::*pDuration = eElem == 9 ? &D2DamageStrc::dwStunLen : pLength;
        if (pDuration) {
            CHECK(d.*pDuration == 33);
        }
        CHECK(OthersChanged(d0, d, pDuration) == 0);

        // ClearDamageStruct zeroes every damage and leech field; of the lengths it keeps the
        // element's own: poison keeps PoisLength, burning BurnLen, cold and freeze ColdLength and
        // FrzLength, every other type keeps none.
        d = d0;
        MMode::ClearDamageStruct(t.pGame, pMissile, &d);
        CHECK(d.dwPhysDamage == 0);
        CHECK(d.dwFireDmg == 0);
        CHECK(d.dwLtngDamage == 0);
        CHECK(d.dwMagDamage == 0);
        CHECK(d.dwColdDmg == 0);
        CHECK(d.dwPoisDamage == 0);
        CHECK(d.dwLifeLeech == 0);
        CHECK(d.dwManaLeech == 0);
        CHECK(d.dwStamLeech == 0);
        CHECK(d.dwStunLen == 0);
        CHECK(d.dwBurnDmg == 0);
        CHECK(d.dwPoisLength == (eElem == 5 ? d0.dwPoisLength : 0));
        CHECK(d.dwBurnLen == (eElem == 11 ? d0.dwBurnLen : 0));
        const bool bColdKeeps = eElem == 4 || eElem == 12;
        CHECK(d.dwColdLength == (bColdKeeps ? d0.dwColdLength : 0));
        CHECK(d.dwFrzLength == (bColdKeeps ? d0.dwFrzLength : 0));
    }
    // missiles.txt has rows of most element types.
    CHECK(nElements >= 8);
}

TEST_CASE("d2game items2: CalcElementalDamage rolls the element's min..max stats of the missile") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    ResetSeed(0x5d20);
    Shooter t = MakeShooter();
    REQUIRE(t.pMonster != nullptr);
    // min, max stat of each rolled element (CalcElementalDamage's sRollElementalDamage calls).
    struct Rolled {
        int eElem;
        eD2UnitStat eMin;
        eD2UnitStat eMax;
        eD2UnitStat eMastery;
        int nReturnMul;  // the return value is the roll times this
    };
    const Rolled kRolled[] = {
        {0, UNITSTAT_mindamage, UNITSTAT_maxdamage, UNITSTAT_strength, 1},
        {1, UNITSTAT_firemindam, UNITSTAT_firemaxdam, UNITSTAT_passive_fire_mastery, 1},
        {2, UNITSTAT_lightmindam, UNITSTAT_lightmaxdam, UNITSTAT_passive_ltng_mastery, 1},
        {3, UNITSTAT_magicmindam, UNITSTAT_magicmaxdam, UNITSTAT_passive_mag_mastery, 1},
        {4, UNITSTAT_coldmindam, UNITSTAT_coldmaxdam, UNITSTAT_passive_cold_mastery, 1},
        {5, UNITSTAT_poisonmindam, UNITSTAT_poisonmaxdam, UNITSTAT_passive_pois_mastery, 25},
        {11, UNITSTAT_burningmin, UNITSTAT_burningmax, UNITSTAT_passive_fire_mastery, 25},
        {12, UNITSTAT_coldmindam, UNITSTAT_coldmaxdam, UNITSTAT_passive_cold_mastery, 1},
    };
    int nChecked = 0;
    for (const Rolled & r : kRolled) {
        CAPTURE(r.eElem);
        int nRow = -1;
        D2UnitStrc * pMissile = MissileOfElement(t, r.eElem, &nRow);
        if (!pMissile) {
            continue;
        }
        nChecked++;
        D2Common::Stats::StatsEx::SetUnitStat(pMissile, r.eMin, 12, 0);
        D2Common::Stats::StatsEx::SetUnitStat(pMissile, r.eMax, 12, 0);
        if (r.eElem != 0) {
            D2Common::Stats::StatsEx::SetUnitStat(pMissile, r.eMastery, 0, 0);
        } else {
            D2Common::Stats::StatsEx::SetUnitStat(pMissile, UNITSTAT_item_deadlystrike, 0, 0);
        }
        D2Common::Stats::StatsEx::SetUnitStat(pMissile, UNITSTAT_coldlength, 50, 0);
        D2Common::Stats::StatsEx::SetUnitStat(pMissile, UNITSTAT_poisonlength, 60, 0);
        D2Common::Stats::StatsEx::SetUnitStat(pMissile, UNITSTAT_poison_count, 0, 0);
        D2Common::Stats::StatsEx::SetUnitStat(pMissile, UNITSTAT_firelength, 70, 0);
        D2DamageStrc d;
        memset(&d, 0, sizeof(d));
        // min == max: RandomRandomNumberSelector(0) + min, so exactly 12.
        const int32_t nReturn = MMode::CalcElementalDamage(t.pGame, pMissile, nullptr, &d);
        CHECK(d.*FieldOf(r.eElem) == 12);
        CHECK(nReturn == 12 * r.nReturnMul);
        if (r.eElem == 4) {
            CHECK(d.dwColdLength == 50);
        }
        if (r.eElem == 12) {
            CHECK(d.dwFrzLength == 50);
        }
        if (r.eElem == 5) {
            CHECK(d.dwPoisLength == 60);
        }
        if (r.eElem == 11) {
            CHECK(d.dwBurnLen == 70);
        }
        // A max below 1 rolls nothing.
        D2Common::Stats::StatsEx::SetUnitStat(pMissile, r.eMax, 0, 0);
        memset(&d, 0, sizeof(d));
        MMode::CalcElementalDamage(t.pGame, pMissile, nullptr, &d);
        CHECK(d.*FieldOf(r.eElem) == 0);
    }
    CHECK(nChecked >= 5);

    // The drains and stun copy their stat and return 0.
    struct Copied {
        int eElem;
        eD2UnitStat eStat;
    };
    const Copied kCopied[] = {
        {6, UNITSTAT_lifedrainmindam}, {7, UNITSTAT_manadrainmindam}, {8, UNITSTAT_stamdrainmindam}, {9, UNITSTAT_stunlength}};
    for (const Copied & c : kCopied) {
        CAPTURE(c.eElem);
        int nRow = -1;
        D2UnitStrc * pMissile = MissileOfElement(t, c.eElem, &nRow);
        if (!pMissile) {
            continue;
        }
        D2Common::Stats::StatsEx::SetUnitStat(pMissile, c.eStat, 9, 0);
        D2DamageStrc d;
        memset(&d, 0, sizeof(d));
        CHECK(MMode::CalcElementalDamage(t.pGame, pMissile, nullptr, &d) == 0);
        CHECK(d.*FieldOf(c.eElem) == 9);
    }
}
