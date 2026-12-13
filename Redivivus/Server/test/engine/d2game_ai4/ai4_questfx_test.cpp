// Redivivus' own code, not recovered from any Blizzard binary.
//
// The boss death effects of QuestsFX.cpp: the hostiles around a dying boss scheduled to die
// (sQuestFxKillMonstersAroundBoss mac 002455f5 through Blood Raven, Andariel, Shenk, Izual and
// Radament), the death missiles of Mephisto and Radament, and the Uber Tristram flags and loot
// (UberTristramCheckDeathAndDropLoot mac 00245bcb).
#include "Redivivus/Server/test/engine/d2game_ai4/ai4_world.h"

#include "Source/D2Common/Monsters/MONSTERS.h"

using namespace d2game_ai4;

namespace {

namespace AI = D2Game::Monster::AI;

// monstats.txt rows: skeleton1 and zombie1 (undead), fallen1 (a demon), ubermephisto 704,
// uberdiablo 705, uberbaal 709.
constexpr int kSkeleton = 0;
constexpr int kZombie = 5;
constexpr int kFallen = 19;
constexpr int kUberMephisto = 704;
constexpr int kUberDiablo = 705;
constexpr int kUberBaal = 709;

// The frames until the unit's event-7 timer (the convert/kill event the effect schedules), -1 if none.
int32_t KillIn(::SGAMEDATA * pGame, D2UnitStrc * p) {
    const uint32_t n = D2Game::GAME::Event::GetTimerFrame(pGame, p, (eD2TimerTypeDWORD)7);
    return n ? (int32_t)(n - pGame->dwGameFrame) : -1;
}

int Count(int nType) {
    int n = 0;
    for (const auto & k : d2game_units::AllUnits()) {
        n += k.first == nType ? 1 : 0;
    }
    return n;
}

typedef void(__fastcall * DeathFx)(::SGAMEDATA *, D2UnitStrc *);

// The boss and two hostiles about it; the effect is run and each hostile's event-7 delay returned.
struct Around {
    int32_t nSkeleton;
    int32_t nFallen;
};

Around RunFx(Field & f, DeathFx pfn, uint32_t nSeed) {
    Around t = {-2, -2};
    D2UnitStrc * pBoss = f.Spawn(kZombie, 3, 0, nSeed);
    D2UnitStrc * pSkeleton = f.Spawn(kSkeleton, 5, 2, nSeed + 1);
    D2UnitStrc * pFallen = f.Spawn(kFallen, 2, 3, nSeed + 2);
    if (!pBoss || !pSkeleton || !pFallen) {
        return t;
    }
    pfn(f.Game(), pBoss);
    t.nSkeleton = KillIn(f.Game(), pSkeleton);
    t.nFallen = KillIn(f.Game(), pFallen);
    f.Free(pFallen);
    f.Free(pSkeleton);
    f.Free(pBoss);
    return t;
}

}  // namespace

TEST_CASE("ai4 questfx: Blood Raven's death schedules only the undead about her") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4qfx1");
    REQUIRE(f.Ok());
    D2UnitStrc * pUndead = f.Spawn(kSkeleton, -3, -3, 1);
    D2UnitStrc * pDemon = f.Spawn(kFallen, -4, -4, 2);
    REQUIRE(pUndead != nullptr);
    REQUIRE(pDemon != nullptr);
    CHECK(D2Common::Monsters::MONSTERS::IsMonsterUndead(pUndead));
    CHECK_FALSE(D2Common::Monsters::MONSTERS::IsMonsterUndead(pDemon));
    f.Free(pUndead);
    f.Free(pDemon);
    // Radius 0x23, delay RandomRandomNumberSelector(0x7d - 0x19) + 0x19, undead only.
    const Around t = RunFx(f, &AI::QuestFxBloodRavenDeath, 0x4801);
    CHECK(t.nSkeleton >= 0x19);
    CHECK(t.nSkeleton < 0x7d);
    CHECK(t.nFallen == -1);
}

TEST_CASE("ai4 questfx: Andariel's, Shenk's and Izual's deaths schedule every hostile in their delays") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4qfx2");
    REQUIRE(f.Ok());
    // Andariel: radius 0x23, delay in [1, 0x33).
    Around t = RunFx(f, &AI::QuestFxAndarielDeath, 0x4802);
    CHECK(t.nSkeleton >= 1);
    CHECK(t.nSkeleton < 0x33);
    CHECK(t.nFallen >= 1);
    CHECK(t.nFallen < 0x33);
    // Shenk: radius 0x23, delay in [0x19, 0x7d).
    t = RunFx(f, &AI::QuestFxShenkDeath, 0x4803);
    CHECK(t.nSkeleton >= 0x19);
    CHECK(t.nSkeleton < 0x7d);
    CHECK(t.nFallen >= 0x19);
    CHECK(t.nFallen < 0x7d);
    // Izual: radius 0x69, delay in [1, 2): the next frame.
    t = RunFx(f, &AI::QuestFxIzualDeath, 0x4804);
    CHECK(t.nSkeleton == 1);
    CHECK(t.nFallen == 1);
}

TEST_CASE("ai4 questfx: Radament's death schedules the hostiles and leaves his death missile") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4qfx3");
    REQUIRE(f.Ok());
    // missiles.txt 0x15b (radamentdeath): the delay runs up to max(Range - 100, 100) from 0x28.
    D2MissilesTxt * pMissile = EngineTest::MissilesRow(0x15b);
    REQUIRE(pMissile != nullptr);
    const int32_t nMax = pMissile->Range - 100 >= 100 ? pMissile->Range - 100 : 100;
    D2UnitStrc * pBoss = f.Spawn(kZombie, 3, 0, 0x4805);
    D2UnitStrc * pFallen = f.Spawn(kFallen, 2, 3, 0x4806);
    REQUIRE(pBoss != nullptr);
    REQUIRE(pFallen != nullptr);
    const int nMissiles = Count(UNIT_MISSILE);
    AI::QuestFxRadamentDeath(f.Game(), pBoss);
    const int32_t n = KillIn(f.Game(), pFallen);
    CHECK(n >= 0x28);
    CHECK(n < nMax);
    CHECK(Count(UNIT_MISSILE) == nMissiles + 1);
    // Mephisto's death control missile (0x8000 flags, 100 frames) is one more.
    AI::MephistoSpawnDeathMissile(f.Game(), pBoss);
    CHECK(Count(UNIT_MISSILE) == nMissiles + 2);
    AI::QuestFxAncientsDeath();
    f.Free(pFallen);
    f.Free(pBoss);
}

TEST_CASE("ai4 questfx: the three Uber Tristram bosses set their flags and the last drops the loot") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4qfx4");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    const int nSaved[3] = {pGame->bUberDiablo, pGame->bUberBaal, pGame->nUberQuestObjectIndex};
    pGame->bUberDiablo = 0;
    pGame->bUberBaal = 0;
    pGame->nUberQuestObjectIndex = 0;
    D2UnitStrc * pMeph = f.Spawn(kUberMephisto, 4, 0, 0x4807);
    D2UnitStrc * pDiablo = f.Spawn(kUberDiablo, -4, 0, 0x4808);
    D2UnitStrc * pBaal = f.Spawn(kUberBaal, 0, 4, 0x4809);
    REQUIRE(pMeph != nullptr);
    REQUIRE(pDiablo != nullptr);
    REQUIRE(pBaal != nullptr);
    const int nItems = Count(UNIT_ITEM);
    // 0x2c0 sets bUberDiablo, 0x2c1 bUberBaal, 0x2c5 nUberQuestObjectIndex (the field names follow the
    // order the original tests them in, not the bosses).
    AI::UberTristramCheckDeathAndDropLoot(pGame, pMeph);
    CHECK(pGame->bUberDiablo == 1);
    CHECK(pGame->bUberBaal == 0);
    CHECK(Count(UNIT_ITEM) == nItems);
    AI::UberTristramCheckDeathAndDropLoot(pGame, pDiablo);
    CHECK(pGame->bUberBaal == 1);
    CHECK(Count(UNIT_ITEM) == nItems);
    // The third: the torch ('cm2 ') and one standard ('std ') per client.
    AI::UberTristramCheckDeathAndDropLoot(pGame, pBaal);
    CHECK(pGame->nUberQuestObjectIndex == 1);
    CHECK(Count(UNIT_ITEM) == nItems + 1 + pGame->nClientsCount);
    CHECK(pBaal->dwDropItemCode == 0x20647473u);
    pGame->bUberDiablo = nSaved[0];
    pGame->bUberBaal = nSaved[1];
    pGame->nUberQuestObjectIndex = nSaved[2];
}
