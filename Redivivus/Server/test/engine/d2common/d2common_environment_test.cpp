// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's day/night cycle (Environment.cpp) on an environment of the case's own hung on a
// zeroed act: allocation, the act getters, the cycle's six periods, light intensity and colour,
// the act speed-ups, time rates and the Tainted Sun eclipse. Rooms are built here with only the
// level id the act number is read from. The expected values are the source's formulas worked
// by hand over its tables (ENVIRONMENTDATA1/2/3, gnTimeRates = 0x80, 4, 8). Pure: no tables.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/Drlg/D2DrlgActStrc.h"
#include "Source/D2Common/Drlg/D2DrlgLevelStrc.h"
#include "Source/D2Common/Environment.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace Env = D2Common::Environment;

namespace {

// A zeroed act holding a newly allocated environment (period 2, time rate 0x80).
struct EnvAct {
    D2DrlgActStrc a;
    D2DrlgEnvironmentStrc * p;
    EnvAct() {
        memset(&a, 0, sizeof(a));
        p = Env::DrlgEnvAllocEnvironment(nullptr);
        a.pEnvironment = p;
    }
    ~EnvAct() { Env::DrlgEnvFreeEnvironment(nullptr, p); }
};

// A room whose level is eLevel, all else zero.
struct LevelRoom {
    D2RoomStrc * r;
    D2RoomExStrc * ex;
    D2DrlgLevelStrc * lvl;
    explicit LevelRoom(int eLevel) {
        r = (D2RoomStrc *)calloc(1, sizeof(D2RoomStrc));
        ex = (D2RoomExStrc *)calloc(1, sizeof(D2RoomExStrc));
        lvl = (D2DrlgLevelStrc *)calloc(1, sizeof(D2DrlgLevelStrc));
        lvl->eD2LevelId = eLevel;
        ex->pLevel = lvl;
        r->pRoomEx = ex;
    }
    ~LevelRoom() {
        free(r);
        free(ex);
        free(lvl);
    }
};

struct Rgb {
    int r, g, b;
};

Rgb Color(D2DrlgActStrc * pAct) {
    uint8_t r = 1, g = 1, b = 1;
    Env::DrlgEnvGetLightColorFromAct(pAct, &r, &g, &b);
    Rgb c = {r, g, b};
    return c;
}

int Ticks(D2DrlgActStrc * pAct) {
    int nIndex = -1, nTicks = -1;
    BOOL bEclipse = -1;
    Env::DrlgEnvGetCycleIndexTicksEclipseFromAct(pAct, &nIndex, &nTicks, &bEclipse);
    return nTicks;
}

}  // namespace

TEST_CASE("d2common: a new environment starts at noon of the cycle's period 2") {
    // Period 2 of ENVIRONMENTDATA1 is {0, 0, 0xffffff}: 0 ticks, period of day 0, white light. At
    // angle 0 the sine is 0, so the intensity is (int)(0 * 128 + 128 + 0.5) = 128.
    EnvAct e;
    CHECK(Env::DrlgEnvGetCycleIndexFromAct(&e.a) == 2);
    CHECK(Env::DrlgEnvGetTimeRateFromAct(&e.a) == 0x80);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 128);
    CHECK(Env::DrlgEnvGetUnusedMember(&e.a) == 0);
    int32_t nBase = -1;
    CHECK(Env::DrlgEnvGetPeriodOfDayFromAct(&e.a, &nBase) == 0);
    CHECK(nBase == 0);
    CHECK(Env::DrlgEnvGetPeriodOfDayFromAct(&e.a, nullptr) == 0);
    Rgb c = Color(&e.a);
    CHECK(c.r == 255);
    CHECK(c.g == 255);
    CHECK(c.b == 255);
    int nIndex = -1, nTicks = -1;
    BOOL bEclipse = -1;
    Env::DrlgEnvGetCycleIndexTicksEclipseFromAct(&e.a, &nIndex, &nTicks, &bEclipse);
    CHECK(nIndex == 2);
    CHECK(nTicks == 0);
    CHECK(bEclipse == 0);
    // fCos = -cos(0), fLast always 0, fSin = sin(0); the fourth output is always 0.
    float fCos = 5, fLast = 5, fSin = 5;
    int nZero = 5;
    Env::DrlgEnvGetStatistics(&e.a, &fCos, &fLast, &fSin, &nZero);
    CHECK(fCos == doctest::Approx(-1.0));
    CHECK(fLast == 0.0f);
    CHECK(fSin == doctest::Approx(0.0));
    CHECK(nZero == 0);
}

TEST_CASE("d2common: the act getters answer zero for an act without an environment") {
    D2DrlgActStrc a;
    memset(&a, 0, sizeof(a));
    CHECK(Env::DrlgEnvGetIntensityFromAct(&a) == 0);
    CHECK(Env::DrlgEnvGetUnusedMember(&a) == 0);
    CHECK(Env::DrlgEnvUpdateCycleIndex(&a, 0) == 0);
    int32_t nBase = 7;
    CHECK(Env::DrlgEnvGetPeriodOfDayFromAct(&a, &nBase) == 0);
    CHECK(nBase == 0);
    // The colour outputs are left alone.
    uint8_t r = 9, g = 8, b = 7;
    Env::DrlgEnvGetLightColorFromAct(&a, &r, &g, &b);
    CHECK(r == 9);
    CHECK(g == 8);
    CHECK(b == 7);
}

TEST_CASE("d2common: the light intensity follows the sun's angle") {
    // Angle = ticks / rate degrees; before 180 degrees intensity = sin * 128 + 128.5, after it the
    // sine is halved; clamped to 0..255.
    EnvAct e;
    struct Row {
        int nAngle;
        int nIntensity;
    };
    const Row rows[] = {
        {0x80 * 30, 192},   // sin 30 = 0.5: 192.5
        {0x80 * 90, 255},   // sin 90 = 1: 256.5, capped
        {0x80 * 180, 128},  // sin 180 = 0, halved
        {0x80 * 270, 64},   // sin 270 * 0.5 = -0.5: 64.5
        {0x80 * 360, 128},  // the last tick of the cycle is kept
        {0x80 * 360 + 1, 128},  // past the cycle: angle 0
    };
    for (const Row & row : rows) {
        CAPTURE(row.nAngle);
        Env::DrlgEnvInitEnvironment(&e.a, nullptr, 0, row.nAngle, FALSE);
        CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == row.nIntensity);
    }
    CHECK(Ticks(&e.a) == 0);
    // Period 0 is {320, 3, ...}: its period of day is 3; the colour is not recomputed.
    CHECK(Env::DrlgEnvGetCycleIndexFromAct(&e.a) == 0);
    CHECK(Env::DrlgEnvGetPeriodOfDayFromAct(&e.a, nullptr) == 3);
    CHECK(Color(&e.a).g == 255);

    Env::DrlgEnvInitEnvironment(&e.a, nullptr, 3, 0x80 * 90, FALSE);
    float fCos = 5, fLast = 5, fSin = 5;
    int nZero = 5;
    Env::DrlgEnvGetStatistics(&e.a, &fCos, &fLast, &fSin, &nZero);
    CHECK(fSin == doctest::Approx(1.0));
    CHECK(fCos == doctest::Approx(0.0).epsilon(0.001));
    CHECK(Env::DrlgEnvGetPeriodOfDayFromAct(&e.a, nullptr) == 1);
}

TEST_CASE("d2common: the act decides the light cap and Act IV's levels their own intensity") {
    EnvAct e;
    // Act V (levels 109..): capped at 0xaa.
    LevelRoom harrogath(LEVEL_Harrogath);
    Env::DrlgEnvInitEnvironment(&e.a, harrogath.r, 3, 0x80 * 90, FALSE);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 0xaa);
    // Act I: 0xff.
    LevelRoom moor(LEVEL_BloodMoor);
    Env::DrlgEnvInitEnvironment(&e.a, moor.r, 3, 0x80 * 90, FALSE);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 0xff);
    // Arreat Summit: always 200, with the light (0xf5, 0xf0, 0xff).
    LevelRoom summit(LEVEL_ArreatSummit);
    Env::DrlgEnvInitEnvironment(&e.a, summit.r, 3, 0x80 * 90, FALSE);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 200);
    Rgb c = Color(&e.a);
    CHECK(c.r == 0xf5);
    CHECK(c.g == 0xf0);
    CHECK(c.b == 0xff);
    CHECK_FALSE(Env::DrlgEnvUpdatePeriodOfDay(&e.a, summit.r));
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 200);
    c = Color(&e.a);
    CHECK(c.r == 0xf5);
    CHECK(c.b == 0xff);

    // Act IV steps the intensity by one a tick toward its level's cap: Pandemonium Fortress
    // 0x80, Outer Steppes 0x40, Plains of Despair 0x38, City of the Damned 0x30, else 0x10.
    Env::DrlgEnvInitEnvironment(&e.a, nullptr, 2, 0, FALSE);
    REQUIRE(Env::DrlgEnvGetIntensityFromAct(&e.a) == 128);
    LevelRoom fortress(LEVEL_ThePandemoniumFortress);
    Env::DrlgEnvUpdatePeriodOfDay(&e.a, fortress.r);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 0x80);
    LevelRoom steppes(LEVEL_OuterSteppes);
    Env::DrlgEnvUpdatePeriodOfDay(&e.a, steppes.r);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 0x7f);
    Env::DrlgEnvUpdatePeriodOfDay(&e.a, steppes.r);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 0x7e);
    LevelRoom river(LEVEL_RiverOfFlame);
    for (int i = 0; i < 200; ++i) {
        Env::DrlgEnvUpdatePeriodOfDay(&e.a, river.r);
    }
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 0x10);
    for (int i = 0; i < 40; ++i) {
        Env::DrlgEnvUpdatePeriodOfDay(&e.a, steppes.r);
    }
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 0x38);
    for (int i = 0; i < 40; ++i) {
        Env::DrlgEnvUpdatePeriodOfDay(&e.a, steppes.r);
    }
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 0x40);
}

TEST_CASE("d2common: Act IV takes its light colour from its own table and runs 16 times faster") {
    // From period 2 at tick 0 one Act IV tick adds 1 + 15. Its colour runs from
    // ENVIRONMENTDATA3[2] {0, 0x1414ff} to [3] {180, 0x1effff} by 16 / (180 * 128): red 0xff,
    // green and blue 0x14 + (int)(a fraction + 0.5) = 20.
    EnvAct e;
    LevelRoom steppes(LEVEL_OuterSteppes);
    Env::DrlgEnvInitEnvironment(&e.a, steppes.r, 2, 0, FALSE);
    CHECK_FALSE(Env::DrlgEnvUpdatePeriodOfDay(&e.a, steppes.r));
    CHECK(Ticks(&e.a) == 16);
    Rgb c = Color(&e.a);
    CHECK(c.r == 255);
    CHECK(c.g == 20);
    CHECK(c.b == 20);
}

TEST_CASE("d2common: an update blends the light between two periods") {
    // Period 4 is {180, 1, 0xc198c2}, period 5 {200, 2, 0xf3907d}. At tick 24321 the blend is
    // (24321 - 23040) / (25600 - 23040) = 0.5004: red 0xc2 + (int)(-69 * b + 0.5) = 160, green
    // 0x98 + (int)(-8 * b + 0.5) = 149, blue 0xc1 + (int)(50 * b + 0.5) = 218. The angle is
    // 190.008 degrees: intensity (int)(sin * 0.5 * 128 + 128.5) = 117.
    EnvAct e;
    Env::DrlgEnvInitEnvironment(&e.a, nullptr, 4, 0x80 * 190, FALSE);
    CHECK_FALSE(Env::DrlgEnvUpdatePeriodOfDay(&e.a, nullptr));
    CHECK(Ticks(&e.a) == 0x80 * 190 + 1);
    CHECK(Env::DrlgEnvGetCycleIndexFromAct(&e.a) == 4);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 117);
    Rgb c = Color(&e.a);
    CHECK(c.r == 160);
    CHECK(c.g == 149);
    CHECK(c.b == 218);

    // Past period 5's start the cycle moves on and the period of day changes (1 to 2): TRUE.
    Env::DrlgEnvInitEnvironment(&e.a, nullptr, 4, 0x80 * 200, FALSE);
    CHECK(Env::DrlgEnvUpdatePeriodOfDay(&e.a, nullptr));
    CHECK(Env::DrlgEnvGetCycleIndexFromAct(&e.a) == 5);
    CHECK(Ticks(&e.a) == 0x80 * 200);
    int32_t nBase = 0;
    CHECK(Env::DrlgEnvGetPeriodOfDayFromAct(&e.a, &nBase) == 2);
    CHECK(nBase == 200);
    // sin 200 * 0.5 = -0.171: 106.6.
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 106);
    c = Color(&e.a);
    CHECK(c.r == 0x7d);
    CHECK(c.g == 0x90);
    CHECK(c.b == 0xf3);
}

TEST_CASE("d2common: stepping the cycle walks the six periods and wraps") {
    // From period 2: each step sets the period's start tick (length * 0x80) and its period of
    // day; intensity from the angle, colour that period's own (blend 0).
    EnvAct e;
    struct Step {
        int nIndex;
        int nPeriod;
        int nTicks;
        int nIntensity;
        int r, g, b;
    };
    const Step steps[] = {
        {3, 1, 0x80 * 160, 172, 255, 255, 255},     // sin 160 = 0.342: 172.3
        {4, 1, 0x80 * 180, 128, 0xc2, 0x98, 0xc1},  // sin 180 = 0
        {5, 2, 0x80 * 200, 106, 0x7d, 0x90, 0xf3},  // sin 200 / 2: 106.6
        {0, 3, 0x80 * 320, 87, 0x7d, 0x90, 0xf3},   // sin 320 / 2: 87.4
        {1, 3, 0x80 * 340, 106, 0xd0, 0xb8, 0x83},  // sin 340 / 2: 106.6
        {2, 0, 0, 128, 255, 255, 255},
    };
    for (const Step & s : steps) {
        CAPTURE(s.nIndex);
        Env::DrlgEnvNextEnvCycle(&e.a, nullptr);
        CHECK(Env::DrlgEnvGetCycleIndexFromAct(&e.a) == s.nIndex);
        CHECK(Env::DrlgEnvGetPeriodOfDayFromAct(&e.a, nullptr) == s.nPeriod);
        CHECK(Ticks(&e.a) == s.nTicks);
        CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == s.nIntensity);
        Rgb c = Color(&e.a);
        CHECK(c.r == s.r);
        CHECK(c.g == s.g);
        CHECK(c.b == s.b);
    }
    // At Arreat Summit the step keeps the summit's light.
    LevelRoom summit(LEVEL_ArreatSummit);
    Env::DrlgEnvNextEnvCycle(&e.a, summit.r);
    Rgb c = Color(&e.a);
    CHECK(c.r == 0xf5);
    CHECK(c.g == 0xf0);
    CHECK(c.b == 0xff);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 200);
}

TEST_CASE("d2common: the cycle index update reports big jumps and period changes") {
    EnvAct e;
    // One plain tick from tick 0: nothing changed.
    CHECK_FALSE(Env::DrlgEnvUpdateCycleIndex(&e.a, 0));
    CHECK(Ticks(&e.a) == 1);
    // Period 5's period of day is 2, which adds a tick: 25600 + 2. The base time 200 is more
    // than 16 from the last reported (0): TRUE, and 200 is kept.
    Env::DrlgEnvInitEnvironment(&e.a, nullptr, 5, 0x80 * 200, FALSE);
    CHECK(Env::DrlgEnvUpdateCycleIndex(&e.a, 0));
    CHECK(Ticks(&e.a) == 0x80 * 200 + 2);
    CHECK_FALSE(Env::DrlgEnvUpdateCycleIndex(&e.a, 0));
    CHECK(Ticks(&e.a) == 0x80 * 200 + 4);
    // Act III adds 8 more there, Act IV 15 on any period.
    CHECK_FALSE(Env::DrlgEnvUpdateCycleIndex(&e.a, 2));
    CHECK(Ticks(&e.a) == 0x80 * 200 + 14);
    CHECK_FALSE(Env::DrlgEnvUpdateCycleIndex(&e.a, 3));
    CHECK(Ticks(&e.a) == 0x80 * 200 + 30);
    // In period 0 (period of day 3) Act III gets no extra.
    Env::DrlgEnvInitEnvironment(&e.a, nullptr, 0, 0x80 * 330, FALSE);
    Env::DrlgEnvUpdateCycleIndex(&e.a, 2);
    CHECK(Ticks(&e.a) == 0x80 * 330 + 1);
    // The cycle wraps at 360 * rate to tick 0; base time 0 is 330 from the last reported.
    Env::DrlgEnvInitEnvironment(&e.a, nullptr, 0, 0x80 * 360 - 1, FALSE);
    CHECK(Env::DrlgEnvUpdateCycleIndex(&e.a, 0));
    CHECK(Ticks(&e.a) == 0);
    CHECK(Env::DrlgEnvGetCycleIndexFromAct(&e.a) == 0);
    // Moving from period 3 into 4 changes the index: TRUE though the base time barely moved.
    Env::DrlgEnvInitEnvironment(&e.a, nullptr, 3, 0x80 * 180, FALSE);
    CHECK(Env::DrlgEnvUpdateCycleIndex(&e.a, 0));  // base 180 vs 0
    Env::DrlgEnvInitEnvironment(&e.a, nullptr, 3, 0x80 * 180, FALSE);
    CHECK(Env::DrlgEnvUpdateCycleIndex(&e.a, 0));
    CHECK(Env::DrlgEnvGetCycleIndexFromAct(&e.a) == 4);
}

TEST_CASE("d2common: the time rate cycles through 4, 8 and 0x80") {
    // gnTimeRates = {0x80, 4, 8}. The period's start tick is rescaled: period 2 starts at 0, so
    // step to period 3 first (length 160).
    EnvAct e;
    Env::DrlgEnvNextEnvCycle(&e.a, nullptr);
    REQUIRE(Env::DrlgEnvGetCycleIndexFromAct(&e.a) == 3);
    const int rates[] = {4, 8, 0x80};
    for (int nRate : rates) {
        CAPTURE(nRate);
        Env::DrlgEnvSetNextTimeRate(&e.a, nullptr);
        CHECK(Env::DrlgEnvGetTimeRateFromAct(&e.a) == nRate);
        CHECK(Ticks(&e.a) == 160 * nRate);
        CHECK(Env::DrlgEnvGetPeriodOfDayFromAct(&e.a, nullptr) == 1);
        // The angle is 160 degrees at every rate: 172.
        CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 172);
    }
    LevelRoom summit(LEVEL_ArreatSummit);
    Env::DrlgEnvSetNextTimeRate(&e.a, summit.r);
    CHECK(Env::DrlgEnvGetTimeRateFromAct(&e.a) == 4);
    CHECK(Color(&e.a).r == 0xf5);
}

TEST_CASE("d2common: the Tainted Sun darkens the sky and its end restores the cycle") {
    // Begin: rate 4, period 0 of ENVIRONMENTDATA2 {300, 3, 0xf31e00}: tick 1200, intensity
    // 128 - 8, colour (0x00, 0x1e, 0xf3).
    EnvAct e;
    Env::DrlgEnvTaintedSunBegin(&e.a);
    int nIndex = -1, nTicks = -1;
    BOOL bEclipse = 0;
    Env::DrlgEnvGetCycleIndexTicksEclipseFromAct(&e.a, &nIndex, &nTicks, &bEclipse);
    CHECK(nIndex == 0);
    CHECK(nTicks == 1200);
    CHECK(bEclipse == 1);
    CHECK(Env::DrlgEnvGetTimeRateFromAct(&e.a) == 4);
    CHECK(Env::DrlgEnvGetPeriodOfDayFromAct(&e.a, nullptr) == 3);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 120);
    Rgb c = Color(&e.a);
    CHECK(c.r == 0x00);
    CHECK(c.g == 0x1e);
    CHECK(c.b == 0xf3);
    // During the eclipse a tick adds just 1. Eclipse period 1 starts at 0, so tick 1201 is past
    // it: the cycle moves to period 1 {0, 0, 0xf41e00} at tick 0 and the period of day changes.
    // The light falls by 8 a tick, to no less than 0x20.
    CHECK(Env::DrlgEnvUpdatePeriodOfDay(&e.a, nullptr));
    CHECK(Env::DrlgEnvGetCycleIndexFromAct(&e.a) == 1);
    CHECK(Ticks(&e.a) == 0);
    CHECK(Env::DrlgEnvGetPeriodOfDayFromAct(&e.a, nullptr) == 0);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 112);
    c = Color(&e.a);
    CHECK(c.r == 0x00);
    CHECK(c.g == 0x1e);
    CHECK(c.b == 0xf4);
    for (int i = 0; i < 20; ++i) {
        CHECK_FALSE(Env::DrlgEnvUpdatePeriodOfDay(&e.a, nullptr));
    }
    CHECK(Ticks(&e.a) == 20);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 0x20);
    // End: rate 0x80, period 2, tick 0, period of day 0; the light falls once more (still
    // eclipsed when computed) and the eclipse is off.
    Env::DrlgEnvTaintedSunEnd(&e.a);
    Env::DrlgEnvGetCycleIndexTicksEclipseFromAct(&e.a, &nIndex, &nTicks, &bEclipse);
    CHECK(nIndex == 2);
    CHECK(nTicks == 0);
    CHECK(bEclipse == 0);
    CHECK(Env::DrlgEnvGetTimeRateFromAct(&e.a) == 0x80);
    CHECK(Env::DrlgEnvGetPeriodOfDayFromAct(&e.a, nullptr) == 0);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 0x20);
}

TEST_CASE("d2common: an eclipse set at init takes its period from the eclipse table") {
    // ENVIRONMENTDATA2[2] is {60, 1, 0xf31e00}: tick 60 * 0x80, period of day 1, intensity
    // 128 (from the angle 0 given) - 8.
    EnvAct e;
    Env::DrlgEnvInitEnvironment(&e.a, nullptr, 2, 0, TRUE);
    int nIndex = -1, nTicks = -1;
    BOOL bEclipse = 0;
    Env::DrlgEnvGetCycleIndexTicksEclipseFromAct(&e.a, &nIndex, &nTicks, &bEclipse);
    CHECK(nIndex == 2);
    CHECK(nTicks == 60 * 0x80);
    CHECK(bEclipse == 1);
    CHECK(Env::DrlgEnvGetPeriodOfDayFromAct(&e.a, nullptr) == 1);
    CHECK(Env::DrlgEnvGetIntensityFromAct(&e.a) == 120);
    Rgb c = Color(&e.a);
    CHECK(c.r == 0x00);
    CHECK(c.g == 0x1e);
    CHECK(c.b == 0xf3);
    // Stepping in an eclipse uses the eclipse table too: period 3 {120, 2}.
    Env::DrlgEnvNextEnvCycle(&e.a, nullptr);
    CHECK(Env::DrlgEnvGetPeriodOfDayFromAct(&e.a, nullptr) == 2);
    CHECK(Ticks(&e.a) == 120 * 0x80);
    // So does the time rate: rate 4, period 3 starts at 480.
    Env::DrlgEnvSetNextTimeRate(&e.a, nullptr);
    CHECK(Ticks(&e.a) == 480);
}
