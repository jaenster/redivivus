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
    STATS_MINDAMAGE, STATS_MAXDAMAGE, STATS_FIREMINDAM, STATS_FIREMAXDAM, STATS_LIGHTMINDAM,
    STATS_LIGHTMAXDAM, STATS_MAGICMINDAM, STATS_MAGICMAXDAM, STATS_COLDMINDAM, STATS_COLDMAXDAM,
    STATS_COLDLENGTH, STATS_POISONMINDAM, STATS_POISONMAXDAM, STATS_POISONLENGTH, STATS_POISON_COUNT,
    STATS_LIFEDRAINMINDAM, STATS_MANADRAINMINDAM, STATS_STAMDRAINMINDAM, STATS_STUNLENGTH,
    STATS_BURNINGMIN, STATS_BURNINGMAX, STATS_FIRELENGTH, STATS_DAMAGEPERCENT,
    STATS_ITEM_DEMONDAMAGE_PERCENT, STATS_ITEM_UNDEADDAMAGE_PERCENT, STATS_ITEM_DEADLYSTRIKE,
    STATS_SKILL_BYPASS_UNDEAD, STATS_SKILL_BYPASS_DEMONS, STATS_SKILL_BYPASS_BEASTS,
    STATS_PASSIVE_FIRE_MASTERY, STATS_PASSIVE_LTNG_MASTERY, STATS_PASSIVE_COLD_MASTERY,
    STATS_PASSIVE_POIS_MASTERY, STATS_PASSIVE_MAG_MASTERY,
};

// missiles.txt 0 (arrow), a missile of the player's whose row's EType each case sets.
constexpr int kArrow = 0;

struct MissileFixture {
    FieldPlayer tPlayer;
    d2game_units::UnitScope tScope;
    EngineTest::TxtRowScope<D2MissilesTxt> tRow;
    UNIT * pMissile = nullptr;
    explicit MissileFixture(const char * szName) : tPlayer(0, szName), tRow(EngineTest::MissilesRow(kArrow)) {
        if (!tPlayer.Ok() || !tRow.Ok()) {
            return;
        }
        UNIT * p = tPlayer.Unit();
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
    UNIT * pUnit = f.tPlayer.Unit();
    // monstats 0 skeleton (lUndead), 19 fallen (demon).
    UNIT * pSkeleton = SpawnNear(pUnit, 0, 4, 0);
    UNIT * pFallen = SpawnNear(pUnit, 19, 4, 2);
    REQUIRE(pSkeleton != nullptr);
    REQUIRE(pFallen != nullptr);
    f.Set(STATS_MINDAMAGE, 40);
    f.Set(STATS_MAXDAMAGE, 40);
    f.Set(STATS_FIREMINDAM, 40);
    f.Set(STATS_FIREMAXDAM, 40);
    f.Set(STATS_PASSIVE_FIRE_MASTERY, 50);
    f.Set(STATS_LIGHTMINDAM, 30);
    f.Set(STATS_LIGHTMAXDAM, 30);
    f.Set(STATS_MAGICMINDAM, 20);
    f.Set(STATS_MAGICMAXDAM, 20);
    f.Set(STATS_COLDMINDAM, 12);
    f.Set(STATS_COLDMAXDAM, 12);
    f.Set(STATS_COLDLENGTH, 50);
    f.Set(STATS_POISONMINDAM, 8);
    f.Set(STATS_POISONMAXDAM, 8);
    f.Set(STATS_POISONLENGTH, 100);
    f.Set(STATS_POISON_COUNT, 4);
    f.Set(STATS_LIFEDRAINMINDAM, 6);
    f.Set(STATS_MANADRAINMINDAM, 7);
    f.Set(STATS_STAMDRAINMINDAM, 3);
    f.Set(STATS_STUNLENGTH, 11);
    f.Set(STATS_BURNINGMIN, 4);
    f.Set(STATS_BURNINGMAX, 4);
    f.Set(STATS_FIRELENGTH, 25);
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
    f.Set(STATS_DAMAGEPERCENT, 50);
    f.Set(STATS_ITEM_DEMONDAMAGE_PERCENT, 50);
    f.Set(STATS_ITEM_UNDEADDAMAGE_PERCENT, 25);
    D2DamageStrc t = Zero();
    CHECK(MMode::CalcElementalDamage(Game(), f.pMissile, pFallen, &t) == 40 + 40 * 100 / 100);
    t = Zero();
    CHECK(MMode::CalcElementalDamage(Game(), f.pMissile, pSkeleton, &t) == 40 + 40 * 75 / 100);
    f.Set(STATS_DAMAGEPERCENT, -300);
    t = Zero();
    CHECK(MMode::CalcElementalDamage(Game(), f.pMissile, pSkeleton, &t) == 40 + 40 * -90 / 100);
    // Deadly strike doubles it and flags the result 0x2000.
    f.Set(STATS_DAMAGEPERCENT, 0);
    f.Set(STATS_ITEM_DEADLYSTRIKE, 1);
    t = Zero();
    CHECK(MMode::CalcElementalDamage(Game(), f.pMissile, nullptr, &t) == 80);
    CHECK((t.wResultFlags & 0x2000) != 0);
}

TEST_CASE("skills4: SetDamage fills every field from the missile's stats and applies the target bonuses") {
    SKILLS_TEST_REQUIRE_WORLD();
    MissileFixture f("Sk4MDmgS");
    REQUIRE(f.pMissile != nullptr);
    UNIT * pUnit = f.tPlayer.Unit();
    UNIT * pFallen = SpawnNear(pUnit, 19, 4, 2);
    REQUIRE(pFallen != nullptr);
    // No max damage: no physical part.
    D2DamageStrc t = Zero();
    MMode::SetDamage(Game(), pUnit, f.pMissile, nullptr, &t);
    CHECK(t.dwPhysDamage == 0);
    // Min above max is swapped: 100..120.
    f.Set(STATS_MINDAMAGE, 120);
    f.Set(STATS_MAXDAMAGE, 100);
    MMode::SetDamage(Game(), pUnit, f.pMissile, nullptr, &t);
    CHECK(t.dwPhysDamage >= 100);
    CHECK(t.dwPhysDamage < 120);
    f.Set(STATS_MINDAMAGE, 100);
    f.Set(STATS_COLDMINDAM, 9);
    f.Set(STATS_COLDMAXDAM, 9);
    f.Set(STATS_COLDLENGTH, 40);
    f.Set(STATS_POISONMINDAM, 8);
    f.Set(STATS_POISONMAXDAM, 8);
    f.Set(STATS_POISONLENGTH, 90);
    f.Set(STATS_POISON_COUNT, 3);
    f.Set(STATS_LIFEDRAINMINDAM, 5);
    f.Set(STATS_STUNLENGTH, 6);
    f.Set(STATS_BURNINGMIN, 2);
    f.Set(STATS_BURNINGMAX, 2);
    f.Set(STATS_FIRELENGTH, 30);
    f.Set(STATS_SKILL_BYPASS_UNDEAD, 1);
    f.Set(STATS_SKILL_BYPASS_DEMONS, 1);
    f.Set(STATS_SKILL_BYPASS_BEASTS, 1);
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
    f.Set(STATS_DAMAGEPERCENT, 20);
    f.Set(STATS_ITEM_DEMONDAMAGE_PERCENT, 30);
    MMode::SetDamage(Game(), pUnit, f.pMissile, pFallen, &t);
    CHECK(t.dwPhysDamage == 150);
    f.Set(STATS_DAMAGEPERCENT, -500);
    MMode::SetDamage(Game(), pUnit, f.pMissile, pFallen, &t);
    CHECK(t.dwPhysDamage == 10);
    // Deadly strike doubles the physical part and flags 0x2000.
    f.Set(STATS_DAMAGEPERCENT, 0);
    f.Set(STATS_ITEM_DEMONDAMAGE_PERCENT, 0);
    f.Set(STATS_ITEM_DEADLYSTRIKE, 1);
    MMode::SetDamage(Game(), pUnit, f.pMissile, nullptr, &t);
    CHECK(t.dwPhysDamage == 200);
    CHECK((t.wResultFlags & 0x2000) != 0);
}
