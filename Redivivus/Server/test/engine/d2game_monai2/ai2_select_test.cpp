// Redivivus' own code, not recovered from any Blizzard binary.
//
// The weighted action pickers of Uber Diablo and Diablo (UberDiabloDecideAction, DiabloDecideAction) and
// the AI scan helpers of Monster/Ai/AiUtil (CountNearbyMinionsByClass, FindUnitAtPositionByBaseId),
// called on monsters beside a player in the Cold Plains. The pick is predicted from the weight
// tables in the asm and the game's seed step.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/Skills/Skills.h"

using namespace d2game_monai2;
using d2game_units::Stat;
using d2game_units::UnitScope;

namespace {

namespace AI = D2Game::Monster::AI;

typedef int32_t(__fastcall * PickFn)(D2AiGeneralStrc *, D2UnitStrc *, D2UnitStrc *, uint32_t, int32_t, D2MonsterAiCmdStrc *);

// The game's seed step (low * 0x6AC690C5 + high), on a copy.
uint32_t NextRoll(D2SeedStrc tSeed) {
    const uint64_t n = (uint64_t)(uint32_t)tSeed.nSeedLow * 0x6ac690c5u + (uint64_t)(uint32_t)tSeed.nSeedHigh;
    return (uint32_t)n;
}

// The cumulative pick of the 17-slot table: D2_SeedRollLimited(sum), then the first slot whose running
// sum passes the roll (11 when none does).
int Pick(const int32_t (&aWeights)[17], uint32_t nRoll) {
    int nSum = 0;
    for (int i = 0; i < 17; i++) {
        nSum += aWeights[i];
    }
    if (nSum <= 0) {
        return 11;
    }
    const int nAt = (nSum & (nSum - 1)) ? (int)(nRoll % (uint32_t)nSum) : (int)(nRoll & (uint32_t)(nSum - 1));
    int nRun = 0;
    for (int i = 0; i < 17; i++) {
        nRun += aWeights[i];
        if (nAt < nRun) {
            return i;
        }
    }
    return 11;
}

struct Picker {
    const char * szName;
    PickFn pfn;
    int32_t aMelee[17];
    int32_t aOpen[17];
};

// UberDiabloDecideAction 0x005e9750 and DiabloDecideAction 0x005e8810: the melee table and the
// open-field table each copies before its adjustments (Uber Diablo's stores at 005e9a23..005e9a41
// and 005e9be3..005e9bfe). They differ in slot 5.
const Picker kPickers[2] = {
    {"uber_diablo", &AI::UberDiabloDecideAction,
     {0, 0, 40, 70, 0, 75, 24, 40, 15, 0, 0, 0, 0, 0, 0, 0, 0},
     {0, 0, 0, 0, 0, 5, 25, 0, 15, 20, 10, 0, 20, 0, 0, 0, 0}},
    {"diablo", &AI::DiabloDecideAction,
     {0, 0, 40, 70, 0, 40, 24, 40, 15, 0, 0, 0, 0, 0, 0, 0, 0},
     {0, 0, 0, 0, 0, 25, 25, 0, 15, 20, 10, 0, 20, 0, 0, 0, 0}},
};

// The player's fire and light resists are equal (a new character), it is at full life and not cold,
// so the melee table is used unchanged.
void SetSeed(D2UnitStrc * p, uint32_t n) {
    D2Common::Seed::InitSeedParam666(&p->sSeed, (int32_t)n);
}

// Bucket counts as CountNearbyMinionsByClass 0x005dd140 fills them.
struct Buckets {
    int a[8] = {0, 0, 0, 0, 0, 0, 0, 0};
};

}  // namespace

TEST_CASE("ai2 select: a stored decision is returned as it is") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2sel1");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(0, 2, 0, 0x2b01);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    REQUIRE(pAi != nullptr);
    for (const Picker & t : kPickers) {
        CAPTURE(t.szName);
        // nArgs[0] (AiGeneral + 0x14) set: returned before anything else.
        pAi->nArgs[0] = 7;
        const D2SeedStrc tBefore = pMon->sSeed;
        CHECK(t.pfn(pAi, pMon, f.Player(), 2, 2, nullptr) == 7);
        CHECK(V(pMon->sSeed.nSeedLow) == V(tBefore.nSeedLow));
        pAi->nArgs[0] = 0;
    }
}

TEST_CASE("ai2 select: without a target the picker idles or, one time in a thousand, taunts") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2sel2");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(0, 3, 0, 0x2b02);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    pAi->nArgs[0] = 0;
    for (const Picker & t : kPickers) {
        for (uint32_t nSeed = 1; nSeed <= 20; nSeed++) {
            CAPTURE(t.szName);
            CAPTURE(nSeed);
            SetSeed(pMon, nSeed);
            const uint32_t nRoll = NextRoll(pMon->sSeed);
            const int n = t.pfn(pAi, pMon, nullptr, 0, 2, nullptr);
            // 0x10 when a big unit's collision stands on its tile; otherwise one seed step, 4 when
            // its low word % 1000 is 0, else 0xb.
            if (n != 0x10) {
                CHECK(n == (nRoll % 1000 < 1 ? 4 : 0xb));
            }
        }
    }
}

TEST_CASE("ai2 select: beside the target the pick follows the melee weight table") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2sel3");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.SpawnInReach(0, 0x2b03);
    REQUIRE(pMon != nullptr);
    REQUIRE(D2Common::Units::IsInMeleeRange(pMon, f.Player(), 0));
    REQUIRE(AI::CollisionWithWall(pMon, f.Player()));
    REQUIRE(Stat(f.Player(), UNITSTAT_fireresist) == Stat(f.Player(), UNITSTAT_lightresist));
    D2AiGeneralStrc * pAi = AiOf(pMon);
    pAi->nArgs[0] = 0;
    int aSeen[17] = {};
    for (const Picker & t : kPickers) {
        for (uint32_t nSeed = 1; nSeed <= 40; nSeed++) {
            CAPTURE(t.szName);
            CAPTURE(nSeed);
            SetSeed(pMon, nSeed * 7919u);
            const uint32_t nRoll = NextRoll(pMon->sSeed);
            const int n = t.pfn(pAi, pMon, f.Player(), 1, 2, nullptr);
            CHECK(n == Pick(t.aMelee, nRoll));
            if (n >= 0 && n < 17) {
                aSeen[n]++;
            }
        }
    }
    // Only weighted slots are ever picked.
    CHECK(aSeen[0] == 0);
    CHECK(aSeen[1] == 0);
    CHECK(aSeen[4] == 0);
    CHECK(aSeen[3] > 0);
}

TEST_CASE("ai2 select: a wounded or chilled target shifts the melee table") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2sel4");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.SpawnInReach(0, 0x2b04);
    REQUIRE(pMon != nullptr);
    REQUIRE(D2Common::Units::IsInMeleeRange(pMon, f.Player(), 0));
    REQUIRE(AI::CollisionWithWall(pMon, f.Player()));
    D2AiGeneralStrc * pAi = AiOf(pMon);
    pAi->nArgs[0] = 0;
    // Below 20% life slot 2 weighs 50; cold zeroes slots 7 and 8; fire resist above light takes 10
    // from slot 6.
    D2Common::Stats::StatsEx::SetUnitStat(f.Player(), UNITSTAT_hitpoints, kSturdyHp / 10, 0);
    D2Common::DATATBLS::ItemStats::SetState(f.Player(), STATE_cold, 1);
    D2Common::Stats::StatsEx::SetUnitStat(f.Player(), UNITSTAT_fireresist, 40, 0);
    REQUIRE(D2Common::Units::GetCurrentLifePercentage(f.Player()) < 20);
    for (const Picker & t : kPickers) {
        int32_t a[17];
        memcpy(a, t.aMelee, sizeof(a));
        a[2] = 50;
        a[7] = 0;
        a[8] = 0;
        a[6] -= 10;
        for (uint32_t nSeed = 1; nSeed <= 30; nSeed++) {
            CAPTURE(t.szName);
            CAPTURE(nSeed);
            SetSeed(pMon, nSeed * 104729u);
            const uint32_t nRoll = NextRoll(pMon->sSeed);
            CHECK(t.pfn(pAi, pMon, f.Player(), 1, 2, nullptr) == Pick(a, nRoll));
        }
    }
    D2Common::DATATBLS::ItemStats::SetState(f.Player(), STATE_cold, 0);
    D2Common::Stats::StatsEx::SetUnitStat(f.Player(), UNITSTAT_fireresist, 0, 0);
    MakeSturdy(f.Player());
}

TEST_CASE("ai2 select: at range the pick comes from the open-field table") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2sel5");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(0, 8, 0, 0x2b05);
    REQUIRE(pMon != nullptr);
    REQUIRE(!D2Common::Units::IsInMeleeRange(pMon, f.Player(), 0));
    REQUIRE(AI::CollisionWithWall(pMon, f.Player()));
    D2AiGeneralStrc * pAi = AiOf(pMon);
    pAi->nArgs[0] = 0;
    for (const Picker & t : kPickers) {
        // Difficulty context 2, distance 8 (not above 25), equal resists, no feared skill: the open
        // table unchanged, except slot 9 (cleared when skill 199 can land at the target).
        int32_t aWith[17];
        int32_t aWithout[17];
        memcpy(aWith, t.aOpen, sizeof(aWith));
        memcpy(aWithout, t.aOpen, sizeof(aWithout));
        aWithout[9] = 0;
        for (uint32_t nSeed = 1; nSeed <= 30; nSeed++) {
            CAPTURE(t.szName);
            CAPTURE(nSeed);
            SetSeed(pMon, nSeed * 15485863u);
            const uint32_t nRoll = NextRoll(pMon->sSeed);
            const int n = t.pfn(pAi, pMon, f.Player(), 8, 2, nullptr);
            CHECK((n == Pick(aWith, nRoll) || n == Pick(aWithout, nRoll)));
            // Slots 2, 3 and 7 weigh nothing out of melee range.
            CHECK(n != 2);
            CHECK(n != 3);
            CHECK(n != 7);
        }
    }
}

TEST_CASE("ai2 select: a target holding Blizzard or a far one changes only weighted slots") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2sel6");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(0, 8, 0, 0x2b06);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    pAi->nArgs[0] = 0;
    D2Common::Skills::AddSkill(f.Player(), SKILL_Blizzard, 1, 0, (char *)__FILE__, __LINE__);
    D2Common::Skills::SelectSkillLeft(f.Player(), SKILL_Blizzard, -1);
    REQUIRE(D2Common::Units::GetLeftSkill(f.Player()) != nullptr);
    for (const Picker & t : kPickers) {
        // Feared skill, target not far: slot 6 +10, slot 10 = 30, slot 13 = 15 on top of the open
        // table (slot 9 again subject to skill 199).
        int32_t a[17];
        memcpy(a, t.aOpen, sizeof(a));
        a[6] += 10;
        a[10] = 30;
        a[13] = 15;
        int32_t b[17];
        memcpy(b, a, sizeof(b));
        b[9] = 0;
        bool bSawThirteen = false;
        for (uint32_t nSeed = 1; nSeed <= 60; nSeed++) {
            CAPTURE(t.szName);
            CAPTURE(nSeed);
            SetSeed(pMon, nSeed * 32452843u);
            const uint32_t nRoll = NextRoll(pMon->sSeed);
            const int n = t.pfn(pAi, pMon, f.Player(), 8, 2, nullptr);
            CHECK((n == Pick(a, nRoll) || n == Pick(b, nRoll)));
            bSawThirteen = bSawThirteen || n == 13;
        }
        CHECK(bSawThirteen);
        // Low difficulty contexts (below 2) take 10 more from slot 6; above 3 add 5. The pick is still
        // one of the slots the table weighs.
        for (int32_t nCtx : {0, 1, 4}) {
            SetSeed(pMon, 0x51u + (uint32_t)nCtx);
            const int n = t.pfn(pAi, pMon, f.Player(), 70, nCtx, nullptr);
            CHECK((n == 5 || n == 6 || n == 8 || n == 9 || n == 10 || n == 12 || n == 13));
        }
    }
    D2Common::Skills::SelectSkillLeft(f.Player(), SKILL_Attack, -1);
}

TEST_CASE("ai2 select: the minion census counts each class into its own bucket within range") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2cnt");
    REQUIRE(f.Ok());
    // monstats.txt hcIdx: 0 skeleton1, 711 demonhole (0x2c7), 712 megademon6 (0x2c8), 731 vampire9
    // (0x2db).
    D2UnitStrc * pSkel = f.Spawn(0, 2, 0, 0x2b10);
    D2UnitStrc * pHole = f.Spawn(711, 0, 3, 0x2b11);
    D2UnitStrc * pMega = f.Spawn(712, -3, 0, 0x2b12);
    D2UnitStrc * pVamp = f.Spawn(731, 0, -3, 0x2b13);
    D2UnitStrc * pFar = f.Spawn(0, 14, 0, 0x2b14);
    REQUIRE(pSkel != nullptr);
    REQUIRE(pMega != nullptr);
    REQUIRE(pVamp != nullptr);
    REQUIRE(pFar != nullptr);
    Buckets t;
    t.a[3] = 8;  // the range, pCountBuf[3]
    D2UnitStrc * pCenter = f.Player();
    for (D2UnitStrc * p : {pSkel, pHole, pMega, pVamp, pFar, f.Player()}) {
        if (p) {
            CHECK(AI::CountNearbyMinionsByClass(0, pCenter, p, t.a) == 0);
        }
    }
    CHECK(t.a[4] == 1);                 // any other class: the skeleton (the far one is out of range)
    CHECK(t.a[5] == (pHole ? 1 : 0));   // 0x2c7
    CHECK(t.a[7] == 1);                 // 0x2c8
    CHECK(t.a[6] == 1);                 // 0x2db..0x2dd
    CHECK(t.a[0] == 0);
    CHECK(t.a[1] == 0);
    CHECK(t.a[2] == 0);
    CHECK(t.a[3] == 8);
}

TEST_CASE("ai2 select: the unit at a position is found by its monstats base row") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2pos");
    REQUIRE(f.Ok());
    // monstats.txt: skeleton2 (1) has BaseId skeleton1 (0).
    D2UnitStrc * pMon = f.Spawn(1, 3, 1, 0x2b20);
    REQUIRE(pMon != nullptr);
    const POINT t = Coords(pMon);
    // FindUnitAtPositionByBaseId 0x005dd370: the room holding the spot, a monster of that base at
    // exactly that spot.
    CHECK(AI::FindUnitAtPositionByBaseId(0, f.Room(), t.x, t.y, 0) == pMon);
    CHECK(AI::FindUnitAtPositionByBaseId(0, f.Room(), t.x, t.y, 1) == nullptr);
    const POINT tPlayer = Coords(f.Player());
    CHECK(AI::FindUnitAtPositionByBaseId(0, f.Room(), tPlayer.x, tPlayer.y, 0) == nullptr);
}

TEST_CASE("ai2 select: Diablo's open table for a target far from the arena centre or holding Fire Wall") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2sel7");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(0, 8, 0, 0x2b07);
    REQUIRE(pMon != nullptr);
    REQUIRE(!D2Common::Units::IsInMeleeRange(pMon, f.Player(), 0));
    REQUIRE(AI::CollisionWithWall(pMon, f.Player()));
    D2AiGeneralStrc * pAi = AiOf(pMon);
    pAi->nArgs[0] = 0;
    const POINT tPlayer = Coords(f.Player());
    // DiabloDecideAction (0x005e8810), open table {5:25, 6:25, 8:15, 9:20, 10:10, 12:20}, distance 8,
    // context 2, equal resists. The arena command's centre (args 1/2) sets "far" beyond 0x55 and
    // "very far" beyond 0x69 of weighted distance from the target. Far: slot 1 = 0, 12 = 10, 10 = 0,
    // 13 = 15, slot 9 = 10 when empty. Very far also: 9 = 20, 14 = 60. Slot 9 is cleared afterwards
    // when skill 199 can land at the target.
    struct Case {
        int nOff;
        int32_t a[17];
    };
    const Case kCases[] = {
        // 0x60 away: far only (slot 9 keeps the table's 20).
        {0x60, {0, 0, 0, 0, 0, 25, 25, 0, 15, 20, 0, 0, 10, 15, 0, 0, 0}},
        // 0x90 away: very far.
        {0x90, {0, 0, 0, 0, 0, 25, 25, 0, 15, 20, 0, 0, 10, 15, 60, 0, 0}},
    };
    for (const Case & c : kCases) {
        D2MonsterAiCmdStrc tArena;
        memset(&tArena, 0, sizeof(tArena));
        tArena.nCmdArg[0] = 10;
        tArena.nCmdArg[1] = tPlayer.x + c.nOff;
        tArena.nCmdArg[2] = tPlayer.y;
        int32_t b[17];
        memcpy(b, c.a, sizeof(b));
        b[9] = 0;
        bool bSawFourteen = false;
        for (uint32_t nSeed = 1; nSeed <= 40; nSeed++) {
            CAPTURE(c.nOff);
            CAPTURE(nSeed);
            SetSeed(pMon, nSeed * 49979687u);
            const uint32_t nRoll = NextRoll(pMon->sSeed);
            const int n = AI::DiabloDecideAction(pAi, pMon, f.Player(), 8, 2, &tArena);
            CHECK((n == Pick(c.a, nRoll) || n == Pick(b, nRoll)));
            bSawFourteen = bSawFourteen || n == 14;
        }
        CHECK(bSawFourteen == (c.nOff == 0x90));
    }
    // Fire Wall above level 3 on the right hand is feared (target not far): slot 6 + 10, 10 = 30,
    // 13 = 15. Immolation Arrow counts only above level 7.
    D2Common::Skills::AddSkill(f.Player(), SKILL_FireWall, 5, 0, (char *)__FILE__, __LINE__);
    D2Common::Skills::SelectSkillRight(f.Player(), SKILL_FireWall, -1);
    REQUIRE(D2Common::Units::GetRightSkill(f.Player()) != nullptr);
    int32_t a[17] = {0, 0, 0, 0, 0, 25, 35, 0, 15, 20, 30, 0, 20, 15, 0, 0, 0};
    int32_t b[17];
    memcpy(b, a, sizeof(b));
    b[9] = 0;
    for (uint32_t nSeed = 1; nSeed <= 40; nSeed++) {
        CAPTURE(nSeed);
        SetSeed(pMon, nSeed * 86028121u);
        const uint32_t nRoll = NextRoll(pMon->sSeed);
        const int n = AI::DiabloDecideAction(pAi, pMon, f.Player(), 8, 2, nullptr);
        CHECK((n == Pick(a, nRoll) || n == Pick(b, nRoll)));
    }
    D2Common::Skills::AddSkill(f.Player(), SKILL_ImmolationArrow, 3, 0, (char *)__FILE__, __LINE__);
    D2Common::Skills::SelectSkillRight(f.Player(), SKILL_ImmolationArrow, -1);
    // Level 3 Immolation Arrow is not feared: the plain open table.
    const int32_t * pOpen = kPickers[1].aOpen;
    int32_t c[17];
    int32_t d[17];
    memcpy(c, pOpen, sizeof(c));
    memcpy(d, pOpen, sizeof(d));
    d[9] = 0;
    for (uint32_t nSeed = 1; nSeed <= 20; nSeed++) {
        SetSeed(pMon, nSeed * 2750159u);
        const uint32_t nRoll = NextRoll(pMon->sSeed);
        const int n = AI::DiabloDecideAction(pAi, pMon, f.Player(), 8, 2, nullptr);
        CHECK((n == Pick(c, nRoll) || n == Pick(d, nRoll)));
    }
    D2Common::Skills::SelectSkillRight(f.Player(), SKILL_Attack, -1);
}
