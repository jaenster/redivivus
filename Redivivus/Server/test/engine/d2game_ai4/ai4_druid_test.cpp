// Redivivus' own code, not recovered from any Blizzard binary.
//
// The druid's summons called directly with an owner set through SetMonsterOwner: the spirit wolf and
// the dire wolf (ThinkDruidWolfSpiritWolf mac 002acd36, ThinkDruidWolfFenris mac 002ad348) without an
// owner, with a far owner and by a corpse, the vines (ThinkCycleOfLife mac 002ac431) healing their
// owner from a corpse, and the raven (ThinkRaven mac 002ac8ba).
#include "Redivivus/Server/test/engine/d2game_ai4/ai4_world.h"

#include "Source/D2Common/DataTbls/ItemStats.h"

using namespace d2game_ai4;

namespace {

namespace AI = D2Game::Monster::AI;

// monstats.txt rows: druidhawk (AI Raven, Skill1 Raven), spiritwolf (AI DruidWolf, Skill1
// Teleport 2 in S1), fenris (AI DruidWolf, Skill1 fenris rage in A1, Skill2 Teleport 2 in S1),
// cycleoflife and vinecreature (AI CycleOfLife, Skill1 CorpseCycler / VineCycler in S1), fallen1.
constexpr int kRaven = 419;
constexpr int kSpiritWolf = 420;
constexpr int kFenris = 421;
constexpr int kCycleOfLife = 426;
constexpr int kVine = 427;
constexpr int kFallen = 19;

void Own(Field & f, D2UnitStrc * pPet) {
    EngineTest::SetMonsterOwner(f.Game(), pPet, f.Player());
}

}  // namespace

TEST_CASE("ai4 druid: an ownerless wolf teleports to the player it last served, else idles 10") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(5, "ai4dru1");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    // The spirit wolf casts Skill1 and the dire wolf Skill2 (both Teleport 2) at the player whose GUID
    // nArgs[2] holds, a mode event at +6 and the think in 8; with no GUID PlanNextAiMove(10).
    struct Row {
        int nClass;
        int nSlot;
        ThinkFn pfn;
    };
    const Row aRows[] = {{kSpiritWolf, 1, &AI::ThinkDruidWolfSpiritWolf}, {kFenris, 2, &AI::ThinkDruidWolfFenris}};
    for (const Row & r : aRows) {
        CAPTURE(r.nClass);
        D2UnitStrc * pWolf = f.Spawn(r.nClass, 6, 2, 0x4601);
        REQUIRE(pWolf != nullptr);
        REQUIRE(D2Game::Ai::AiGeneral::GetOwnerUnit(pWolf) == nullptr);
        D2AiGeneralStrc * pAi = AiOf(pWolf);
        pAi->nArgs[2] = 0;
        Think(r.pfn, pGame, pWolf, nullptr, 0, 0);
        CHECK(ThinkIn(pGame, pWolf) == 10);
        CHECK(Mode(pWolf) == kModeNeutral);
        pAi->nArgs[2] = (int32_t)UnitGetId(f.Player());
        Think(r.pfn, pGame, pWolf, nullptr, 0, 0);
        CHECK(CastSkill(pWolf) == Skill(pWolf, r.nSlot));
        CHECK(ThinkIn(pGame, pWolf) == 8);
        // A GUID no player has: back to idling.
        ToNeutral(pGame, pWolf);
        pAi->nArgs[2] = 0x7ffffff0;
        Think(r.pfn, pGame, pWolf, nullptr, 0, 0);
        CHECK(ThinkIn(pGame, pWolf) == 10);
        f.Free(pWolf);
    }
}

TEST_CASE("ai4 druid: an owned wolf takes its owner's GUID into nArgs[2]") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(5, "ai4dru2");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    for (int nClass : {kSpiritWolf, kFenris}) {
        CAPTURE(nClass);
        ThinkFn pfn = nClass == kSpiritWolf ? &AI::ThinkDruidWolfSpiritWolf : &AI::ThinkDruidWolfFenris;
        D2UnitStrc * pWolf = f.Spawn(nClass, 3, 1, 0x4602);
        REQUIRE(pWolf != nullptr);
        Own(f, pWolf);
        AiOf(pWolf)->nArgs[2] = 0;
        Think(pfn, pGame, pWolf, nullptr, 0, 0);
        CHECK(V(AiOf(pWolf)->nArgs[2]) == (int32_t)UnitGetId(f.Player()));
        f.Free(pWolf);
    }
}

TEST_CASE("ai4 druid: the dire wolf rages on a corpse at its side and runs to one a few steps off") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(5, "ai4dru3");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    D2UnitStrc * pCorpse = Corpse(f, kFallen, 4, 0, 0x4604);
    REQUIRE(pCorpse != nullptr);
    // Beside the corpse, within 6 of the owner (PetEvaluateMovementPriority then declines to move a
    // pet with nParam2 1), no living hostile about: with no target the corpse branch runs (fenris
    // rage, Skill1 in Sk1mode A1, on a corpse in melee range; nArgs[0] 0).
    D2UnitStrc * pWolf = SpawnRing(f, kFenris, pCorpse, 1, 0x4605);
    REQUIRE(pWolf != nullptr);
    Own(f, pWolf);
    REQUIRE_FALSE(D2Common::DATATBLS::ItemStats::StatsGetState(pWolf, STATE_fenris_rage));
    AiOf(pWolf)->nArgs[0] = 1;
    Think(&AI::ThinkDruidWolfFenris, pGame, pWolf, nullptr, 0, 0);
    CHECK(CastSkill(pWolf) == Skill(pWolf, 1));
    CHECK(Mode(pWolf) == SkMode(pWolf, 1));
    CHECK(V(AiOf(pWolf)->nArgs[0]) == 0);
    f.Free(pWolf);
    // The rage used that corpse up. Out of reach of a fresh one and not in melee reach of a target:
    // CommandRunToUnitDirect to it, nArgs[0] 1 and nArgs[1] the corpse's GUID.
    D2UnitStrc * pCorpse2 = Corpse(f, kFallen, -3, 2, 0x461a);
    REQUIRE(pCorpse2 != nullptr);
    // IsInMeleeRange counts the corpse's size: 4 subtiles is still in reach, 7 is not.
    D2UnitStrc * pFar = SpawnRing(f, kFenris, pCorpse2, 7, 0x4606);
    if (!pFar) {
        pFar = SpawnRing(f, kFenris, pCorpse2, 6, 0x4606);
    }
    REQUIRE(pFar != nullptr);
    REQUIRE_FALSE(D2Common::Units::IsInMeleeRange(pFar, pCorpse2, 0));
    Own(f, pFar);
    AiOf(pFar)->nArgs[0] = 1;
    AiOf(pFar)->nArgs[1] = 0;
    Think(&AI::ThinkDruidWolfFenris, pGame, pFar, nullptr, 0, 0);
    CHECK(V(AiOf(pFar)->nArgs[0]) == 1);
    CHECK(V(AiOf(pFar)->nArgs[1]) == (int32_t)UnitGetId(pCorpse2));
    CHECK(Mode(pFar) != kModeNeutral);
    f.Free(pFar);
    f.Free(pCorpse2);
    f.Free(pCorpse);
}

TEST_CASE("ai4 druid: the wolves attack a hostile in reach and run at one their owner can reach") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(5, "ai4dru6");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    for (int nClass : {kSpiritWolf, kFenris}) {
        CAPTURE(nClass);
        ThinkFn pfn = nClass == kSpiritWolf ? &AI::ThinkDruidWolfSpiritWolf : &AI::ThinkDruidWolfFenris;
        D2UnitStrc * pFoe = f.Spawn(kFallen, 5, 3, 0x4609);
        REQUIRE(pFoe != nullptr);
        MakeSturdy(pFoe);
        D2UnitStrc * pWolf = SpawnRing(f, nClass, pFoe, 1, 0x460a);
        REQUIRE(pWolf != nullptr);
        Own(f, pWolf);
        // FindTargetInRange finds the fallen in melee reach (bEngaged): Attack1 and the think in aip1.
        AiOf(pWolf)->nArgs[0] = 0;
        for (int i = 0; i < 4 && Mode(pWolf) != kModeAttack1; i++) {
            ToNeutral(pGame, pWolf);
            SetSeed(pWolf, 0x4610 + (uint32_t)i);
            Think(pfn, pGame, pWolf, nullptr, 0, 0);
        }
        CHECK(Mode(pWolf) == kModeAttack1);
        CHECK(ThinkIn(pGame, pWolf) == Aip(pWolf, pGame, 1));
        f.Free(pWolf);
        f.Free(pFoe);
    }
}

TEST_CASE("ai4 druid: the vines heal a hurt owner from a corpse in reach, on their cooldown") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(5, "ai4dru7");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    // The cooldown test needs the frame past aip1 (50).
    f.Run(60);
    for (int nClass : {kCycleOfLife, kVine}) {
        CAPTURE(nClass);
        // The cycler skills use a corpse up: one each.
        D2UnitStrc * pCorpse = Corpse(f, kFallen, nClass == kVine ? -4 : 4, 1, 0x4611);
        REQUIRE(pCorpse != nullptr);
        D2UnitStrc * pVine = SpawnRing(f, nClass, pCorpse, 1, 0x4612);
        REQUIRE(pVine != nullptr);
        D2AiGeneralStrc * pAi = AiOf(pVine);
        // No owner: the think returns at once and leaves the timer it had.
        D2Game::Monster::AI::PlanNextAiMove(pGame, pVine, 77);
        Think(&AI::ThinkCycleOfLife, pGame, pVine, nullptr, 0, 0);
        CHECK(ThinkIn(pGame, pVine) == 77);
        Own(f, pVine);
        // cycleoflife (0x1aa) heals life, vinecreature (0x1ab) mana: the owner is short of it, the
        // corpse in melee reach and aip1 + nArgs[1] behind the frame: Skill1 on the corpse, nArgs[1]
        // the frame.
        const eD2UnitStat eStat = nClass == kCycleOfLife ? UNITSTAT_hitpoints : UNITSTAT_mana;
        const eD2UnitStat eMax = nClass == kCycleOfLife ? UNITSTAT_maxhp : UNITSTAT_maxmana;
        D2Common::Stats::StatsEx::SetUnitStat(f.Player(), eMax, 100 << 8, 0);
        D2Common::Stats::StatsEx::SetUnitStat(f.Player(), eStat, 50 << 8, 0);
        pAi->nArgs[1] = 0;
        Think(&AI::ThinkCycleOfLife, pGame, pVine, nullptr, 0, 0);
        CHECK(CastSkill(pVine) == Skill(pVine, 1));
        CHECK(Mode(pVine) == SkMode(pVine, 1));
        CHECK(V(pAi->nArgs[1]) == (int32_t)pGame->dwGameFrame);
        // Within the cooldown it does not cast again.
        ToNeutral(pGame, pVine);
        D2Common::Units::SetCurrentSkill(pVine, nullptr);
        Think(&AI::ThinkCycleOfLife, pGame, pVine, nullptr, 0, 0);
        CHECK(CastSkill(pVine) != Skill(pVine, 1));
        // An owner at full life or mana needs no heal: no cast either.
        ToNeutral(pGame, pVine);
        pAi->nArgs[1] = 0;
        D2Common::Stats::StatsEx::SetUnitStat(f.Player(), eStat, 100 << 8, 0);
        Think(&AI::ThinkCycleOfLife, pGame, pVine, nullptr, 0, 0);
        CHECK(CastSkill(pVine) != Skill(pVine, 1));
        CHECK(V(pAi->nArgs[1]) == 0);
        MakeSturdy(f.Player());
        f.Free(pVine);
        f.Free(pCorpse);
    }
}

TEST_CASE("ai4 druid: the raven dies with no attacks left and strikes an engaged target on its roll") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(5, "ai4dru8");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    D2UnitStrc * pRaven = f.Spawn(kRaven, 3, 0, 0x4613);
    REQUIRE(pRaven != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pRaven);
    // No owner: PlanNextAiMove(10).
    Think(&AI::ThinkRaven, pGame, pRaven, nullptr, 0, 0);
    CHECK(ThinkIn(pGame, pRaven) == 10);
    Own(f, pRaven);
    D2UnitStrc * pFoe = f.Spawn(kFallen, 4, 2, 0x4614);
    REQUIRE(pFoe != nullptr);
    MakeSturdy(pFoe);
    // Attacks left and the cooldown (nArgs[1]) passed: roll % 100 < aip4 and the distance under aip5
    // engaged is Attack1, nArgs[1] = frame + 10 * aip3 and one attack fewer.
    int nStrikes = 0;
    for (uint32_t nSeed = 1; nSeed <= 30; nSeed++) {
        CAPTURE(nSeed);
        ToNeutral(pGame, pRaven);
        pAi->nArgs[0] = 5;
        pAi->nArgs[1] = 0;
        SetSeed(pRaven, nSeed);
        Think(&AI::ThinkRaven, pGame, pRaven, pFoe, 2, 1);
        if (Mode(pRaven) == kModeAttack1) {
            CHECK(V(pAi->nArgs[0]) == 4);
            CHECK(V(pAi->nArgs[1]) == (int32_t)(pGame->dwGameFrame + 10 * Aip(pRaven, pGame, 3)));
            nStrikes++;
        } else {
            CHECK(V(pAi->nArgs[0]) == 5);
        }
    }
    CHECK(nStrikes > 0);
    // With the cooldown ahead it only keeps by its owner: no strike.
    ToNeutral(pGame, pRaven);
    pAi->nArgs[0] = 5;
    pAi->nArgs[1] = (int32_t)pGame->dwGameFrame + 100;
    Think(&AI::ThinkRaven, pGame, pRaven, pFoe, 2, 1);
    CHECK(Mode(pRaven) != kModeAttack1);
    CHECK(V(pAi->nArgs[0]) == 5);
    // No attacks left: KillMonster.
    pAi->nArgs[0] = 0;
    Think(&AI::ThinkRaven, pGame, pRaven, pFoe, 2, 1);
    CHECK(UnitIsDead(pRaven));
    f.Free(pFoe);
    f.Free(pRaven);
}
