// Redivivus' own code, not recovered from any Blizzard binary.
//
// The quest bosses' death effects in Monster/Ai/QuestsFX.cpp: the kill-around sweep (evil monsters
// near the boss get the quest umod 0x15 and a QUESTFN timer, the Diablo clone is spared, Blood Raven
// takes undead only), Radament's and Mephisto's death missiles, the Compelling Orb launch at the
// orb object and the Uber Tristram loot gate. Expected values from the 1.14d bodies (QuestsFX.cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"

#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Units/Missile.h"
#include "Source/D2Game/Monster/Ai/AI.h"

using namespace quests3;

namespace {

namespace AI = D2Game::Monster::AI;

constexpr uint8_t kQuestUmod = 0x15;   // InitUmods(pGame, pVictim, 0x15, 0) in sQuestFxKillMonstersAroundBoss
constexpr uint32_t kQuestFnTimer = 7;  // SetEvent(pGame, pVictim, 7, frame + delay, 0, 0)

struct Victims {
    D2UnitStrc * pSkeleton;  // skeleton1: evil, undead (MonStats lUndead)
    D2UnitStrc * pFallen;    // fallen1: evil, not undead
    D2UnitStrc * pClone;     // diabloclone 0x14d: always spared
};

Victims SpawnVictims(TestPlayer & tPlayer) {
    Victims t;
    t.pSkeleton = MonsterBeside(tPlayer, MonsterUnitSkeleton1, 4, 2);
    t.pFallen = MonsterBeside(tPlayer, MonsterUnitFallen, 2, 5);
    t.pClone = MonsterBeside(tPlayer, MonsterUnitDiabloClone, 5, 5);
    return t;
}

// The QUESTFN timer is due within [frame + nMin, frame + nMax) (RandomRandomNumberSelector(max - min) + min).
bool DueWithin(::SGAMEDATA * pGame, D2UnitStrc * p, uint32_t nMin, uint32_t nMax) {
    const uint32_t n = TimerFrame(pGame, p, kQuestFnTimer);
    return n >= pGame->dwGameFrame + nMin && n < pGame->dwGameFrame + nMax;
}

}  // namespace

TEST_CASE("quests: QuestsFX Andariel's death marks every evil monster around her but the Diablo clone") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3fxAndy");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tWild(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tWild.Ok());
    SpawnScope tSpawn(tPlayer.pGame);
    D2UnitStrc * pBoss = MonsterBeside(tPlayer, MonsterUnitAndariel, 3, 3);
    Victims t = SpawnVictims(tPlayer);
    REQUIRE((pBoss && t.pSkeleton && t.pFallen && t.pClone));

    AI::QuestFxAndarielDeath(tPlayer.pGame, pBoss);
    // radius 0x23, delay 1..0x33, not undead-only
    CHECK(HasUmod(t.pSkeleton, kQuestUmod));
    CHECK(HasUmod(t.pFallen, kQuestUmod));
    CHECK(DueWithin(tPlayer.pGame, t.pSkeleton, 1, 0x33));
    CHECK(DueWithin(tPlayer.pGame, t.pFallen, 1, 0x33));
    // class 0x14d is skipped
    CHECK_FALSE(HasUmod(t.pClone, kQuestUmod));
    CHECK(TimerFrame(tPlayer.pGame, t.pClone, kQuestFnTimer) == 0);
}

TEST_CASE("quests: QuestsFX Blood Raven's death takes only the undead") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3fxRaven");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tWild(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tWild.Ok());
    SpawnScope tSpawn(tPlayer.pGame);
    D2UnitStrc * pBoss = MonsterBeside(tPlayer, MonsterUnitBloodraven, 3, 3);
    Victims t = SpawnVictims(tPlayer);
    REQUIRE((pBoss && t.pSkeleton && t.pFallen && t.pClone));

    AI::QuestFxBloodRavenDeath(tPlayer.pGame, pBoss);
    // bUndeadOnly = 1: IsMonsterUndead gates the mark; delay 0x19..0x7d
    CHECK(HasUmod(t.pSkeleton, kQuestUmod));
    CHECK(DueWithin(tPlayer.pGame, t.pSkeleton, 0x19, 0x7d));
    CHECK_FALSE(HasUmod(t.pFallen, kQuestUmod));
    CHECK(TimerFrame(tPlayer.pGame, t.pFallen, kQuestFnTimer) == 0);
    CHECK_FALSE(HasUmod(t.pClone, kQuestUmod));
}

TEST_CASE("quests: QuestsFX Izual's death fires every timer exactly one frame later") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3fxIzual");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tWild(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tWild.Ok());
    SpawnScope tSpawn(tPlayer.pGame);
    D2UnitStrc * pBoss = MonsterBeside(tPlayer, MonsterUnitIzual, 3, 3);
    Victims t = SpawnVictims(tPlayer);
    REQUIRE((pBoss && t.pSkeleton && t.pFallen));

    AI::QuestFxIzualDeath(tPlayer.pGame, pBoss);
    // radius 0x69, delay 1..2: RandomRandomNumberSelector(1) is 0, so frame + 1
    CHECK(TimerFrame(tPlayer.pGame, t.pSkeleton, kQuestFnTimer) == tPlayer.pGame->dwGameFrame + 1);
    CHECK(TimerFrame(tPlayer.pGame, t.pFallen, kQuestFnTimer) == tPlayer.pGame->dwGameFrame + 1);
    CHECK(HasUmod(t.pFallen, kQuestUmod));
}

TEST_CASE("quests: QuestsFX Shenk's death marks undead and living alike") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3fxShenk");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tWild(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tWild.Ok());
    SpawnScope tSpawn(tPlayer.pGame);
    D2UnitStrc * pBoss = MonsterBeside(tPlayer, MonsterUnitOverSeer, 3, 3);
    Victims t = SpawnVictims(tPlayer);
    REQUIRE((pBoss && t.pSkeleton && t.pFallen));

    AI::QuestFxShenkDeath(tPlayer.pGame, pBoss);
    CHECK(DueWithin(tPlayer.pGame, t.pSkeleton, 0x19, 0x7d));
    CHECK(DueWithin(tPlayer.pGame, t.pFallen, 0x19, 0x7d));
    AI::QuestFxAncientsDeath();  // an empty body in 1.14d
}

TEST_CASE("quests: QuestsFX Radament's death sweeps with the missile's range and casts Radament's death") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3fxRada");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tWild(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tWild.Ok());
    SpawnScope tSpawn(tPlayer.pGame);
    D2UnitStrc * pBoss = MonsterBeside(tPlayer, MonsterUnitRadament, 3, 3);
    Victims t = SpawnVictims(tPlayer);
    REQUIRE((pBoss && t.pSkeleton && t.pFallen));

    // max delay = max(missiles row 0x15b Range - 100, 100), min 0x28
    const D2MissilesTxt * pRow = D2Common::ITEMS::Items::sgptDataTable->pTxtMissiles + 0x15b;
    const int nMax = pRow->Range - 100 >= 100 ? pRow->Range - 100 : 100;
    AI::QuestFxRadamentDeath(tPlayer.pGame, pBoss);
    CHECK(DueWithin(tPlayer.pGame, t.pSkeleton, 0x28, (uint32_t)nMax));
    CHECK(DueWithin(tPlayer.pGame, t.pFallen, 0x28, (uint32_t)nMax));
    // CreateMissileAtTarget(..., MISSILE_Radamentdeath, boss x, boss y)
    CHECK(tSpawn.AddedOfClass(UNIT_MISSILE, MISSILE_Radamentdeath) == 1);
}

TEST_CASE("quests: QuestsFX Mephisto's death spawns the death control missile he owns") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3fxMeph");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tWild(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tWild.Ok());
    SpawnScope tSpawn(tPlayer.pGame);
    D2UnitStrc * pBoss = MonsterBeside(tPlayer, MonsterUnitMephisto, 3, 3);
    REQUIRE(pBoss);

    AI::MephistoSpawnDeathMissile(tPlayer.pGame, pBoss);
    CHECK(tSpawn.AddedOfClass(UNIT_MISSILE, MISSILE_Mephistodeathcontrol) == 1);
}

TEST_CASE("quests: QuestsFX the Compelling Orb launch aims an orb mist missile at the orb object") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3fxOrb");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tWild(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tWild.Ok());
    QuestScope tQuests(tPlayer.pGame);
    SpawnScope tSpawn(tPlayer.pGame);
    // FindUnitInNeighboredRooms(room, UNIT_OBJECT, 0x182): halts when there is none, so place one
    ScopedUnit tOrb(tPlayer, 0x182, 2, 2);
    REQUIRE(tOrb.Get());
    D2UnitStrc * pCaster = MonsterBeside(tPlayer, MonsterUnitSkeleton1, 4, 4);
    REQUIRE(pCaster);

    AI::BossLaunchOrbAtObject(tPlayer.pGame, pCaster);
    D2UnitStrc * pMissile = AddedOfClass(tPlayer.pGame, tSpawn, UNIT_MISSILE, MISSILE_Orbmist);
    REQUIRE(pMissile);
    // SetTargetX(missile, object GUID)
    CHECK((uint32_t)D2Common::Units::Missile::GetTargetX(pMissile) == tOrb.Guid());
}

TEST_CASE("quests: QuestsFX Uber Tristram drops nothing until all three ubers are dead") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3fxUber");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    const int aSaved[3] = {pGame->bUberDiablo, pGame->bUberBaal, pGame->nUberQuestObjectIndex};
    pGame->bUberDiablo = 0;
    pGame->bUberBaal = 0;
    pGame->nUberQuestObjectIndex = 0;
    {
        SpawnScope tSpawn(pGame);
        D2UnitStrc * pMeph = MonsterBeside(tPlayer, MonsterUnitUberMephisto, 3, 3);
        D2UnitStrc * pDia = MonsterBeside(tPlayer, MonsterUnitUberDiablo, -3, 3);
        D2UnitStrc * pBaal = MonsterBeside(tPlayer, MonsterUnitUberBaal, 3, -3);
        REQUIRE((pMeph && pDia && pBaal));

        // 0x2c0 sets the flag at +0x1DF0, 0x2c1 the one at +0x1DEC, 0x2c5 the one at +0x1DE8
        AI::UberTristramCheckDeathAndDropLoot(pGame, pMeph);
        CHECK(pGame->bUberDiablo == 1);
        CHECK(pGame->bUberBaal == 0);
        AI::UberTristramCheckDeathAndDropLoot(pGame, pDia);
        CHECK(pGame->bUberBaal == 1);
        CHECK(pGame->nUberQuestObjectIndex == 0);
        CHECK(tSpawn.Added(UNIT_ITEM).empty());

        // the third: one unique 'cm2 ' (the torch) and one 'std ' per client
        AI::UberTristramCheckDeathAndDropLoot(pGame, pBaal);
        CHECK(pGame->nUberQuestObjectIndex == 1);
        CHECK(AddedItemsOfCode(pGame, tSpawn, Code4('c', 'm', '2', ' ')) == 1);
        CHECK(AddedItemsOfCode(pGame, tSpawn, Code4('s', 't', 'd', ' ')) == pGame->nClientsCount);
    }
    pGame->bUberDiablo = aSaved[0];
    pGame->bUberBaal = aSaved[1];
    pGame->nUberQuestObjectIndex = aSaved[2];
}
