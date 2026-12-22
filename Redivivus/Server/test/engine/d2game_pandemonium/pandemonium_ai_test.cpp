// Redivivus' own code, not recovered from any Blizzard binary.
//
// The three bosses of Uber Tristram thinking on the engine (Redivivus/Server/PandemoniumEvent.cpp):
// which minions a think makes beside the monsters already there, and nothing while the event is off.
#include "Redivivus/Server/test/engine/d2game_ai4/ai4_world.h"

#include "Redivivus/Server/PandemoniumEvent.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Game/Monster/Ai/Baal.h"

using namespace d2game_ai4;

namespace {

namespace AI = D2Game::Monster::AI;
namespace PE = Redivivus::PandemoniumEvent;

constexpr int kDemonHole = 711;
constexpr int kPitLord = 712;
constexpr int kFirstSkeleton = 725;  // 725 to 730, what UberBossSpawnMinion makes
constexpr int kLastSkeleton = 730;
constexpr int kFirstTentacle = 731;  // 731 to 733
constexpr int kLastTentacle = 733;
constexpr int kZombie = 5;

struct EventScope {
    explicit EventScope(bool bOn = true) { PE::SetEnabled(bOn); }
    ~EventScope() { PE::SetEnabled(false); }
};

// Living monsters of rows nFirst to nLast.
int Count(int nFirst, int nLast) {
    int n = 0;
    for (const auto & k : d2game_units::AllUnits()) {
        if (k.first != UNIT_MONSTER) {
            continue;
        }
        D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(EngineTest::SharedGame(), UNIT_MONSTER, k.second);
        n += p && (int)UnitGetClass(p) >= nFirst && (int)UnitGetClass(p) <= nLast && Mode(p) != kModeDeath && Mode(p) != kModeDead;
    }
    return n;
}

struct Counts {
    int nSkeletons = Count(kFirstSkeleton, kLastSkeleton);
    int nHoles = Count(kDemonHole, kDemonHole);
    int nTentacles = Count(kFirstTentacle, kLastTentacle);
};

// Zombies beside the player until the census around him counts nWanted other monsters.
bool FillOthers(Field & f, int nWanted) {
    auto others = [&] {
        int an[8] = {0, 0, 0, 0x7fffffff, 0, 0, 0, 0};
        AI::ForEach(f.Game(), f.Player(), (D2MonsterAiParameterStruct *)an, (fpMonsterAiForEach)&AI::CountNearbyMinionsByClass, 0);
        return an[4];
    };
    for (int i = 0; i < 400 && others() < nWanted; i++) {
        f.Spawn(kZombie, i % 20 - 10, (i / 20) - 10, 0x5000 + i);
    }
    return others() == nWanted;
}

// A seed whose first rolls of 100 satisfy fnWant.
template <class T> uint32_t FindSeed(D2UnitStrc * p, T fnWant) {
    for (uint32_t n = 1; n < 100000; n++) {
        SetSeed(p, n);
        if (fnWant((int)Roll(p, 0, 100), (int)Roll(p, 1, 100))) {
            return n;
        }
    }
    return 0;
}

}  // namespace

TEST_CASE("pandemonium engine: the event is off at first, and the three thinks are then 1.14d's empty ones") {
    ENGINE_TEST_REQUIRE_DATA();
    Field f(1, "peOff");
    REQUIRE(f.Ok());
    UnitScope tUnits;
    CHECK(!PE::Enabled());
    for (int nClass : {704, 705, 709}) {
        CAPTURE(nClass);
        D2UnitStrc * p = f.Spawn(nClass, 5, 5, 1);
        REQUIRE(p != nullptr);
        const D2SeedStrc tSeed = p->sSeed;
        const int nUnits = tUnits.Added();
        const int32_t nThink = ThinkIn(f.Game(), p);
        // null parameters: an empty function reads nothing
        (nClass == 704 ? &AI::ThinkUberMephisto : nClass == 705 ? &AI::ThinkUberDiablo : &AI::Baal::ThinkUberBaal)(f.Game(), p, nullptr);
        CHECK(p->sSeed.nSeedLow == tSeed.nSeedLow);
        CHECK(p->sSeed.nSeedHigh == tSeed.nSeedHigh);
        CHECK(ThinkIn(f.Game(), p) == nThink);
        CHECK(tUnits.Added() == nUnits);
        f.Free(p);
    }
}

TEST_CASE("pandemonium engine: Uber Mephisto calls one skeleton a think up to 30 monsters, 15 with a partner there") {
    ENGINE_TEST_REQUIRE_DATA();
    for (int nPartner : {0, 705, 709}) {
        CAPTURE(nPartner);
        Field f(1, "peMeph");
        REQUIRE(f.Ok());
        UnitScope tUnits;
        EventScope tEvent;
        D2UnitStrc * pMephisto = f.Spawn(704, 6, 6, 7);
        REQUIRE(pMephisto != nullptr);
        if (nPartner) {
            REQUIRE(f.Spawn(nPartner, -6, 6, 8) != nullptr);
        }
        const int nLimit = nPartner ? 15 : 30;
        REQUIRE(FillOthers(f, nLimit - 1));
        const int nBefore = Counts().nSkeletons;
        Think(&AI::ThinkUberMephisto, f.Game(), pMephisto, f.Player(), 6, 0);
        CHECK(Counts().nSkeletons == nBefore + 1);
        // the skeleton itself fills the last place
        ToNeutral(f.Game(), pMephisto);
        Think(&AI::ThinkUberMephisto, f.Game(), pMephisto, f.Player(), 6, 0);
        CHECK(Counts().nSkeletons == nBefore + 1);
        // the minion gives no experience and has the event's state
        for (const auto & k : d2game_units::AllUnits()) {
            D2UnitStrc * p = k.first == UNIT_MONSTER ? D2Game::UNIT::SUnit::FindUnitFromTable(f.Game(), UNIT_MONSTER, k.second) : nullptr;
            if (p && (int)UnitGetClass(p) >= kFirstSkeleton && (int)UnitGetClass(p) <= kLastSkeleton) {
                CHECK((p->eUnitFlags & UNITFLAG_NOXP) != 0);
                CHECK(D2Common::DATATBLS::ItemStats::StatsGetState(p, STATE_uberminion) != 0);
            }
        }
    }
}

TEST_CASE("pandemonium engine: Uber Diablo opens a demon hole at a player on his rolls, seldom with a partner there") {
    ENGINE_TEST_REQUIRE_DATA();
    struct Case {
        int nPartner;
        int nHoles;
        bool bFirstRoll;  // what the first roll of 100 does: 0..32, or 33 and up with the second at 15 or more
        bool bSpawns;
    };
    // Alone the first roll is the 33 in 100 one; with a partner it is the 15 in 100 one, 15 to 32 failing it.
    const Case aCases[] = {
        {0, 0, true, true}, {0, 1, true, true}, {0, 2, true, false}, {0, 0, false, false}, {704, 0, true, false}, {709, 1, true, false}};
    for (const Case & c : aCases) {
        CAPTURE(c.nPartner);
        CAPTURE(c.nHoles);
        CAPTURE(c.bFirstRoll);
        Field f(1, "peDia");
        REQUIRE(f.Ok());
        UnitScope tUnits;
        EventScope tEvent;
        D2UnitStrc * pDiablo = f.Spawn(705, 6, 6, 7);
        REQUIRE(pDiablo != nullptr);
        if (c.nPartner) {
            REQUIRE(f.Spawn(c.nPartner, -6, 6, 8) != nullptr);
        }
        for (int i = 0; i < c.nHoles; i++) {
            REQUIRE(f.Spawn(kDemonHole, -6 + 4 * i, -8, 9 + i) != nullptr);
        }
        REQUIRE(FindSeed(pDiablo, [&](int a, int b) { return c.bFirstRoll ? a >= 15 && a <= 32 : a > 32 && b >= 15; }) != 0);
        const int nBefore = Counts().nHoles;
        Think(&AI::ThinkUberDiablo, f.Game(), pDiablo, f.Player(), 6, 0);
        CHECK(Counts().nHoles == nBefore + (c.bSpawns ? 1 : 0));
    }
}

TEST_CASE("pandemonium engine: Uber Diablo picks his action with 0x005e9750's weights, Act IV's with his own") {
    ENGINE_TEST_REQUIRE_DATA();
    Field f(1, "peDiaAct");
    REQUIRE(f.Ok());
    UnitScope tUnits;
    EventScope tEvent;
    D2UnitStrc * pDiablo = f.Spawn(705, 12, 0, 7);
    REQUIRE(pDiablo != nullptr);
    // ten pit lords: neither rule can spawn, only the first roll is taken
    for (int i = 0; i < 10; i++) {
        REQUIRE(f.Spawn(kPitLord, -12 + 4 * (i % 5), 8 + 4 * (i / 5), 30 + i) != nullptr);
    }
    D2MonsterAiCmdStrc tAnchor = {};
    tAnchor.nCmdArg[1] = Coords(pDiablo).x;
    tAnchor.nCmdArg[2] = Coords(pDiablo).y;
    int nDiffers = 0;
    for (uint32_t n = 1; n <= 60; n++) {
        CAPTURE(n);
        SetSeed(pDiablo, n);
        const int32_t nGot = PE::DiabloDecideAction(f.Game(), AiOf(pDiablo), pDiablo, f.Player(), 10, 1, &tAnchor);
        SetSeed(pDiablo, n);
        pDiablo->sSeed = Step(pDiablo->sSeed);  // the census rule's one roll
        const D2SeedStrc tSeed = pDiablo->sSeed;
        CHECK(nGot == AI::BaalChooseCombatAction(AiOf(pDiablo), pDiablo, f.Player(), 10, 1, &tAnchor));
        pDiablo->sSeed = tSeed;
        nDiffers += nGot != AI::DiabloDecideAction(AiOf(pDiablo), pDiablo, f.Player(), 10, 1, &tAnchor);
    }
    CHECK(nDiffers > 0);
}

TEST_CASE("pandemonium engine: Uber Baal raises a tentacle on his rolls, keeps his armour up, then acts") {
    ENGINE_TEST_REQUIRE_DATA();
    Field f(1, "peBaal");
    REQUIRE(f.Ok());
    UnitScope tUnits;
    EventScope tEvent;
    D2UnitStrc * pBaal = f.Spawn(709, 6, 6, 7);
    REQUIRE(pBaal != nullptr);
    const int32_t nArmor = Skill(pBaal, 8);
    REQUIRE(nArmor >= 0);
    const int32_t nState = EngineTest::SkillsRow(nArmor)->aurastate;
    REQUIRE(nState >= 0);

    // no armour: the think puts it up and does nothing after
    D2Common::DATATBLS::ItemStats::SetState(pBaal, nState, 0);
    REQUIRE(FindSeed(pBaal, [](int a, int b) { return a > 44 && b >= 30; }) != 0);
    int nBefore = Counts().nTentacles;
    Think(&AI::Baal::ThinkUberBaal, f.Game(), pBaal, f.Player(), 6, 0);
    CHECK(Counts().nTentacles == nBefore);
    CHECK(CastSkill(pBaal) == nArmor);
    CHECK(Mode(pBaal) == SkMode(pBaal, 8));

    // armour up: a tentacle on the first roll, and an action with the next think set
    ToNeutral(f.Game(), pBaal);
    D2Common::DATATBLS::ItemStats::SetState(pBaal, nState, 1);
    REQUIRE(FindSeed(pBaal, [](int a, int) { return a <= 44; }) != 0);
    nBefore = Counts().nTentacles;
    Think(&AI::Baal::ThinkUberBaal, f.Game(), pBaal, f.Player(), 6, 0);
    CHECK(Counts().nTentacles == nBefore + 1);
    CHECK(ThinkIn(f.Game(), pBaal) > 0);

    // with a partner the first roll is the 30 in 100 one
    ToNeutral(f.Game(), pBaal);
    REQUIRE(f.Spawn(704, -6, 6, 8) != nullptr);
    for (bool bSpawns : {false, true}) {
        ToNeutral(f.Game(), pBaal);
        REQUIRE(FindSeed(pBaal, [&](int a, int) { return bSpawns ? a < 30 : a >= 30 && a <= 44; }) != 0);
        nBefore = Counts().nTentacles;
        Think(&AI::Baal::ThinkUberBaal, f.Game(), pBaal, f.Player(), 6, 0);
        CHECK(Counts().nTentacles == nBefore + (bSpawns ? 1 : 0));
    }
}
