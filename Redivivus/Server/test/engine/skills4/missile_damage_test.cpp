// Redivivus' own code, not recovered from any Blizzard binary.
//
// The missile damage helpers in MissilesMode that switch on the missile's elemental type (missiles.txt
// EType): SetDamage (0x005a89a0), CalcElementalDamage (0x005a8c70), SetDamageByElementType
// (0x005a8f20), SetElementalDamageField (0x005a8fb0), GetElementalDamageField (0x005a90e0) and
// AddElementalDamageBonus (0x005a9270). Each runs on one missile whose missiles.txt row is given every
// EType in turn (TxtRowScope); the min and max stats are equal so no roll moves the value
// (RandomRandomNumberSelector of 0 is 0). Expected values follow the decompiled arithmetic.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Missiles/MissilesMode.h"

#include <string.h>

using namespace d2game_skills;

namespace skills4_mdmg {

namespace MMode = D2Game::MISSILES::MissilesMode;
namespace StatsEx = D2Common::Stats::StatsEx;

constexpr int kTypes = 13;  // ELEMENTAL_NONE .. ELEMENTAL_FREEZE

D2DamageStrc Zero() {
    D2DamageStrc t;
    memset(&t, 0, sizeof(t));
    return t;
}

// The field each type writes (AddElementalDamageBonus's jump table: freeze shares the cold field).
int32_t * Field(D2DamageStrc & t, int e) {
    switch (e) {
        case ELEMENTAL_NONE: return &t.dwPhysDamage;
        case ELEMENTAL_FIRE: return &t.dwFireDmg;
        case ELEMENTAL_LIGHTNING: return &t.dwLtngDamage;
        case ELEMENTAL_MAGIC: return &t.dwMagDamage;
        case ELEMENTAL_COLD: return &t.dwColdDmg;
        case ELEMENTAL_POISON: return &t.dwPoisDamage;
        case ELEMENTAL_LIFEDRAIN: return &t.dwLifeLeech;
        case ELEMENTAL_MANADRAIN: return &t.dwManaLeech;
        case ELEMENTAL_STAMDRAIN: return &t.dwStamLeech;
        case ELEMENTAL_STUN: return &t.dwStunLen;
        case ELEMENTAL_BURNING: return &t.dwBurnDmg;
        default: return &t.dwColdDmg;
    }
}

// The damage stats CreateMissileFromUnit may copy from the owner, cleared before each case.
const eD2UnitStat kDamageStats[] = {
    UNITSTAT_mindamage, UNITSTAT_maxdamage, UNITSTAT_firemindam, UNITSTAT_firemaxdam, UNITSTAT_lightmindam,
    UNITSTAT_lightmaxdam, UNITSTAT_magicmindam, UNITSTAT_magicmaxdam, UNITSTAT_coldmindam, UNITSTAT_coldmaxdam,
    UNITSTAT_coldlength, UNITSTAT_poisonmindam, UNITSTAT_poisonmaxdam, UNITSTAT_poisonlength, UNITSTAT_poison_count,
    UNITSTAT_lifedrainmindam, UNITSTAT_manadrainmindam, UNITSTAT_stamdrainmindam, UNITSTAT_stunlength,
    UNITSTAT_burningmin, UNITSTAT_burningmax, UNITSTAT_firelength, UNITSTAT_damagepercent,
    UNITSTAT_item_demondamage_percent, UNITSTAT_item_undeaddamage_percent, UNITSTAT_item_deadlystrike,
    UNITSTAT_skill_bypass_undead, UNITSTAT_skill_bypass_demons, UNITSTAT_skill_bypass_beasts,
    UNITSTAT_passive_fire_mastery, UNITSTAT_passive_ltng_mastery, UNITSTAT_passive_cold_mastery,
    UNITSTAT_passive_pois_mastery, UNITSTAT_passive_mag_mastery,
};

// missiles.txt 0 (arrow), a missile of the player's whose row's EType each case sets.
constexpr int kArrow = 0;

struct MissileFixture {
    FieldPlayer tPlayer;
    d2game_units::UnitScope tScope;
    EngineTest::TxtRowScope<D2MissilesTxt> tRow;
    D2UnitStrc * pMissile = nullptr;
    explicit MissileFixture(const char * szName) : tPlayer(0, szName), tRow(EngineTest::MissilesRow(kArrow)) {
        if (!tPlayer.Ok() || !tRow.Ok()) {
            return;
        }
        D2UnitStrc * p = tPlayer.Unit();
        pMissile = SkSrv::CreateMissileFromUnit(Game(), (eMissilesId)kArrow, p, (eD2Skills)0, 1, 0, 0, X(p) + 4, Y(p), 0);
        if (pMissile) {
            for (eD2UnitStat e : kDamageStats) {
                Set(e, 0);
            }
        }
    }
    ~MissileFixture() {
        tPlayer.Reset();
    }
    void Type(int e) {
        tRow->EType = (char)e;
    }
    void Set(eD2UnitStat e, int32_t n) {
        StatsEx::SetUnitStat(pMissile, e, n, 0);
    }
};

}  // namespace skills4_mdmg

using namespace skills4_mdmg;

TEST_CASE("skills4: the missile damage field helpers write, read and add each elemental type's own field") {
    SKILLS_TEST_REQUIRE_WORLD();
    MissileFixture f("Sk4MDmgF");
    REQUIRE(f.pMissile != nullptr);
    int nTypes = 0;
    for (int e = 0; e < kTypes; e++) {
        CAPTURE(e);
        nTypes++;
        f.Type(e);
        D2DamageStrc t = Zero();
        MMode::SetElementalDamageField(0, f.pMissile, 0, &t, 77);
        if (e == ELEMENTAL_RANDOM) {
            // ELEMENTAL_RANDOM (10) has no case in any of the switches: nothing written or read.
            D2DamageStrc z = Zero();
            CHECK(memcmp(&t, &z, sizeof(t)) == 0);
            CHECK(MMode::GetElementalDamageField(0, f.pMissile, 0, &t, 0) == 0);
            MMode::AddElementalDamageBonus(Game(), f.pMissile, nullptr, &t, 5);
            MMode::SetDamageByElementType(Game(), f.pMissile, nullptr, &t, 33);
            CHECK(memcmp(&t, &z, sizeof(t)) == 0);
            CHECK(MMode::CalcElementalDamage(Game(), f.pMissile, nullptr, &t) == 0);
            continue;
        }
        CHECK(*Field(t, e) == 77);
        CHECK(MMode::GetElementalDamageField(0, f.pMissile, 0, &t, 0) == 77);
        // Every type adds, except freeze, which stores the bonus (MOV [EAX+0x24] at 0x005a932c).
        MMode::AddElementalDamageBonus(Game(), f.pMissile, nullptr, &t, 5);
        CHECK(*Field(t, e) == (e == ELEMENTAL_FREEZE ? 5 : 82));
        // A zero for the timed types clears their length too.
        t.dwColdLength = t.dwPoisLength = t.dwBurnLen = t.dwFrzLength = 9;
        MMode::SetElementalDamageField(0, f.pMissile, 0, &t, 0);
        CHECK(t.dwColdLength == (e == ELEMENTAL_COLD ? 0 : 9));
        CHECK(t.dwPoisLength == (e == ELEMENTAL_POISON ? 0 : 9));
        CHECK(t.dwBurnLen == (e == ELEMENTAL_BURNING ? 0 : 9));
        CHECK(t.dwFrzLength == (e == ELEMENTAL_FREEZE ? 0 : 9));
        // SetDamageByElementType writes the duration of the timed types only.
        D2DamageStrc d = Zero();
        MMode::SetDamageByElementType(Game(), f.pMissile, nullptr, &d, 33);
        CHECK(d.dwColdLength == (e == ELEMENTAL_COLD ? 33 : 0));
        CHECK(d.dwPoisLength == (e == ELEMENTAL_POISON ? 33 : 0));
        CHECK(d.dwStunLen == (e == ELEMENTAL_STUN ? 33 : 0));
        CHECK(d.dwBurnLen == (e == ELEMENTAL_BURNING ? 33 : 0));
        CHECK(d.dwFrzLength == (e == ELEMENTAL_FREEZE ? 33 : 0));
    }
    CHECK(nTypes == kTypes);
    // No missile: nothing.
    D2DamageStrc t = Zero();
    MMode::SetElementalDamageField(0, nullptr, 0, &t, 5);
    MMode::AddElementalDamageBonus(Game(), nullptr, nullptr, &t, 5);
    CHECK(MMode::GetElementalDamageField(0, nullptr, 0, &t, 0) == 0);
    CHECK(t.dwPhysDamage == 0);
    CHECK(MMode::CalcElementalDamage(Game(), nullptr, nullptr, &t) == 0);
}

TEST_CASE("skills4: CalcElementalDamage rolls the missile's own element from its stats") {
    SKILLS_TEST_REQUIRE_WORLD();
    MissileFixture f("Sk4MDmgC");
    REQUIRE(f.pMissile != nullptr);
    D2UnitStrc * pUnit = f.tPlayer.Unit();
    // monstats 0 skeleton (lUndead), 19 fallen (demon).
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 4, 0);
    D2UnitStrc * pFallen = SpawnNear(pUnit, 19, 4, 2);
    REQUIRE(pSkeleton != nullptr);
    REQUIRE(pFallen != nullptr);
    f.Set(UNITSTAT_mindamage, 40);
    f.Set(UNITSTAT_maxdamage, 40);
    f.Set(UNITSTAT_firemindam, 40);
    f.Set(UNITSTAT_firemaxdam, 40);
    f.Set(UNITSTAT_passive_fire_mastery, 50);
    f.Set(UNITSTAT_lightmindam, 30);
    f.Set(UNITSTAT_lightmaxdam, 30);
    f.Set(UNITSTAT_magicmindam, 20);
    f.Set(UNITSTAT_magicmaxdam, 20);
    f.Set(UNITSTAT_coldmindam, 12);
    f.Set(UNITSTAT_coldmaxdam, 12);
    f.Set(UNITSTAT_coldlength, 50);
    f.Set(UNITSTAT_poisonmindam, 8);
    f.Set(UNITSTAT_poisonmaxdam, 8);
    f.Set(UNITSTAT_poisonlength, 100);
    f.Set(UNITSTAT_poison_count, 4);
    f.Set(UNITSTAT_lifedrainmindam, 6);
    f.Set(UNITSTAT_manadrainmindam, 7);
    f.Set(UNITSTAT_stamdrainmindam, 3);
    f.Set(UNITSTAT_stunlength, 11);
    f.Set(UNITSTAT_burningmin, 4);
    f.Set(UNITSTAT_burningmax, 4);
    f.Set(UNITSTAT_firelength, 25);
    struct Expect {
        int e;
        int32_t nResult;
    };
    // Fire 40 + 50% fire mastery = 60, burning 4 + 50% = 6 (the same mastery stat); poison and burning return 25 times the damage; the drains and stun 0.
    const Expect kExpect[] = {
        {ELEMENTAL_NONE, 40}, {ELEMENTAL_FIRE, 60}, {ELEMENTAL_LIGHTNING, 30}, {ELEMENTAL_MAGIC, 20},
        {ELEMENTAL_COLD, 12}, {ELEMENTAL_POISON, 25 * 8}, {ELEMENTAL_LIFEDRAIN, 0}, {ELEMENTAL_MANADRAIN, 0},
        {ELEMENTAL_STAMDRAIN, 0}, {ELEMENTAL_STUN, 0}, {ELEMENTAL_BURNING, 25 * (4 + 2)}, {ELEMENTAL_FREEZE, 12},
    };
    for (const Expect & x : kExpect) {
        CAPTURE(x.e);
        f.Type(x.e);
        D2DamageStrc t = Zero();
        CHECK(MMode::CalcElementalDamage(Game(), f.pMissile, nullptr, &t) == x.nResult);
        switch (x.e) {
            case ELEMENTAL_COLD: CHECK(t.dwColdLength == 50); break;
            case ELEMENTAL_POISON: CHECK(t.dwPoisLength == 100 / 4); break;
            case ELEMENTAL_LIFEDRAIN: CHECK(t.dwLifeLeech == 6); break;
            case ELEMENTAL_MANADRAIN: CHECK(t.dwManaLeech == 7); break;
            case ELEMENTAL_STAMDRAIN: CHECK(t.dwStamLeech == 3); break;
            case ELEMENTAL_STUN: CHECK(t.dwStunLen == 11); break;
            case ELEMENTAL_BURNING: CHECK(t.dwBurnLen == 25); break;
            case ELEMENTAL_FREEZE: CHECK(t.dwFrzLength == 50); break;
            default: break;
        }
    }
    // Physical against a target: damagepercent plus the demon and undead bonuses, floored at -90.
    f.Type(ELEMENTAL_NONE);
    f.Set(UNITSTAT_damagepercent, 50);
    f.Set(UNITSTAT_item_demondamage_percent, 50);
    f.Set(UNITSTAT_item_undeaddamage_percent, 25);
    D2DamageStrc t = Zero();
    CHECK(MMode::CalcElementalDamage(Game(), f.pMissile, pFallen, &t) == 40 + 40 * 100 / 100);
    t = Zero();
    CHECK(MMode::CalcElementalDamage(Game(), f.pMissile, pSkeleton, &t) == 40 + 40 * 75 / 100);
    f.Set(UNITSTAT_damagepercent, -300);
    t = Zero();
    CHECK(MMode::CalcElementalDamage(Game(), f.pMissile, pSkeleton, &t) == 40 + 40 * -90 / 100);
    // Deadly strike doubles it and flags the result 0x2000.
    f.Set(UNITSTAT_damagepercent, 0);
    f.Set(UNITSTAT_item_deadlystrike, 1);
    t = Zero();
    CHECK(MMode::CalcElementalDamage(Game(), f.pMissile, nullptr, &t) == 80);
    CHECK((t.wResultFlags & 0x2000) != 0);
}

TEST_CASE("skills4: SetDamage fills every field from the missile's stats and applies the target bonuses") {
    SKILLS_TEST_REQUIRE_WORLD();
    MissileFixture f("Sk4MDmgS");
    REQUIRE(f.pMissile != nullptr);
    D2UnitStrc * pUnit = f.tPlayer.Unit();
    D2UnitStrc * pFallen = SpawnNear(pUnit, 19, 4, 2);
    REQUIRE(pFallen != nullptr);
    // No max damage: no physical part.
    D2DamageStrc t = Zero();
    MMode::SetDamage(Game(), pUnit, f.pMissile, nullptr, &t);
    CHECK(t.dwPhysDamage == 0);
    // Min above max is swapped: 100..120.
    f.Set(UNITSTAT_mindamage, 120);
    f.Set(UNITSTAT_maxdamage, 100);
    MMode::SetDamage(Game(), pUnit, f.pMissile, nullptr, &t);
    CHECK(t.dwPhysDamage >= 100);
    CHECK(t.dwPhysDamage < 120);
    f.Set(UNITSTAT_mindamage, 100);
    f.Set(UNITSTAT_coldmindam, 9);
    f.Set(UNITSTAT_coldmaxdam, 9);
    f.Set(UNITSTAT_coldlength, 40);
    f.Set(UNITSTAT_poisonmindam, 8);
    f.Set(UNITSTAT_poisonmaxdam, 8);
    f.Set(UNITSTAT_poisonlength, 90);
    f.Set(UNITSTAT_poison_count, 3);
    f.Set(UNITSTAT_lifedrainmindam, 5);
    f.Set(UNITSTAT_stunlength, 6);
    f.Set(UNITSTAT_burningmin, 2);
    f.Set(UNITSTAT_burningmax, 2);
    f.Set(UNITSTAT_firelength, 30);
    f.Set(UNITSTAT_skill_bypass_undead, 1);
    f.Set(UNITSTAT_skill_bypass_demons, 1);
    f.Set(UNITSTAT_skill_bypass_beasts, 1);
    MMode::SetDamage(Game(), pUnit, f.pMissile, nullptr, &t);
    CHECK(t.dwPhysDamage == 100);
    CHECK(t.dwColdDmg == 9);
    CHECK(t.dwColdLength == 40);
    CHECK(t.dwPoisDamage == 8);
    CHECK(t.dwPoisLength == 90 / 3);
    CHECK(t.dwLifeLeech == 5);
    CHECK(t.dwStunLen == 6);
    CHECK(t.dwBurnDmg == 2);
    CHECK(t.dwBurnLen == 30);
    CHECK((t.dwHitFlags & 0x700) == 0x700);
    // A demon target: damagepercent 20 + demon 30 = 50%; floored at -90.
    f.Set(UNITSTAT_damagepercent, 20);
    f.Set(UNITSTAT_item_demondamage_percent, 30);
    MMode::SetDamage(Game(), pUnit, f.pMissile, pFallen, &t);
    CHECK(t.dwPhysDamage == 150);
    f.Set(UNITSTAT_damagepercent, -500);
    MMode::SetDamage(Game(), pUnit, f.pMissile, pFallen, &t);
    CHECK(t.dwPhysDamage == 10);
    // Deadly strike doubles the physical part and flags 0x2000.
    f.Set(UNITSTAT_damagepercent, 0);
    f.Set(UNITSTAT_item_demondamage_percent, 0);
    f.Set(UNITSTAT_item_deadlystrike, 1);
    MMode::SetDamage(Game(), pUnit, f.pMissile, nullptr, &t);
    CHECK(t.dwPhysDamage == 200);
    CHECK((t.wResultFlags & 0x2000) != 0);
}
