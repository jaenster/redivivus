// Redivivus' own code, not recovered from any Blizzard binary.
//
// A5Q6 Eve of Destruction inside the Worldstone Keep: the chamber-only branches (the tentacle spawn
// beside a player in the Worldstone Chamber, the kill credit and the gold per present player at
// Baal's death), the Throne/Chamber level transition and Tyrael's portal home. Expected values are
// the branches of the 1.14d functions (Source/D2Game/Quests/A5Q6.cpp, a5q6.cpp in the asm paths).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a5_fixture.h"

#include "Source/D2Game/D2ObjectOperateFnArg.h"
#include "Source/D2Game/Quests/A5Q6.h"
#include "Source/D2Common/Unit.h"

using namespace quests3;
using d2game_quests_a5::MakeAct5Player;
using d2game_quests_a5::ClearQuest;
using d2game_quests_a5::HasAlert;
using d2game_quests_a5::HasByte;

namespace {

namespace A5Q6 = D2Game::Quests::QUESTS::A5Q6;

eD2LevelId Where(D2UnitStrc * pUnit) {
    return d2game_quests_a5::LevelOf(pUnit);
}

}  // namespace

TEST_CASE("quests: A5Q6 a player in the Worldstone Chamber gets the tentacle and the kill credit") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Chamber");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    EngineTest::WildernessScope tWild(*p, LEVEL_TheWorldstoneChamber);
    REQUIRE(tWild.Ok());
    REQUIRE(Where(p->pUnit) == LEVEL_TheWorldstoneChamber);
    SpawnScope tSpawn(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_EveOfDestruction);
    D2QuestDataA5Q6Strc * pBlock = pQuest->pQuestSpecificData.pA5Q6;
    D2BitBufferStrc * pRec = Record(*p);
    ClearQuest(pRec, QUEST_EveOfDestruction);

    // Slot 2 on Tyrael (0x209) with no tentacle yet: one object 0x235 five tiles off per chamber
    // player (CreateObject0x235Tentacle4 returns 1 there), then bCreatedTentacle latches.
    pBlock->bCreatedTentacle = 0;
    {
        ScopedNpc tTyrael(*p, 0x209);
        REQUIRE(tTyrael.Get());
        D2QuestArgStrc tArg = MakeArg(pGame, 2, p->pUnit, tTyrael.Get());
        A5Q6::NpcDeactivateCallback(pQuest, &tArg);
    }
    CHECK(pBlock->bCreatedTentacle == 1);
    CHECK(tSpawn.AddedOfClass(UNIT_OBJECT, 0x235) == 1);
    CHECK(A5Q6::CreateObject0x235Tentacle4(pGame, p->pUnit, nullptr) == 1);
    CHECK(tSpawn.AddedOfClass(UNIT_OBJECT, 0x235) == 2);

    // CheckWorldstoneChamber: RewardAwaits holds the credit back; a clean record gets JustCompleted +
    // Completed (sCompleteQuestAndSetStatus) and counts the player.
    pBlock->nPlayersInWorldstone = 0;
    Set(pRec, QUEST_EveOfDestruction, QUESTSTATE_RewardAwaits);
    A5Q6::CheckWorldstoneChamber(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_EveOfDestruction, QUESTSTATE_Completed));
    CHECK(pBlock->nPlayersInWorldstone == 0);
    ClearQuest(pRec, QUEST_EveOfDestruction);
    A5Q6::CheckWorldstoneChamber(pGame, p->pUnit, nullptr);
    CHECK(Has(pRec, QUEST_EveOfDestruction, QUESTSTATE_Completed));
    CHECK(Has(pRec, QUEST_EveOfDestruction, QUESTSTATE_JustCompleted));
    CHECK(pBlock->nPlayersInWorldstone == 1);
    // Completed: the first check returns at once.
    A5Q6::CheckWorldstoneChamber(pGame, p->pUnit, nullptr);
    CHECK(pBlock->nPlayersInWorldstone == 1);
    ClearQuest(pRec, QUEST_EveOfDestruction);
}

TEST_CASE("quests: A5Q6 Baal's death in the chamber drops gold for each player present") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Gold");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    EngineTest::WildernessScope tWild(*p, LEVEL_TheWorldstoneChamber);
    REQUIRE(tWild.Ok());
    SpawnScope tSpawn(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_EveOfDestruction);
    D2QuestDataA5Q6Strc * pBlock = pQuest->pQuestSpecificData.pA5Q6;
    D2BitBufferStrc * pRec = Record(*p);
    ClearQuest(pRec, QUEST_EveOfDestruction);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 3;
    D2UnitStrc * pBaal = MonsterBeside(*p, MonsterUnitSkeleton1, 3, 3);
    REQUIRE(pBaal);
    d2game_quests_a5::PortalFlagReset tFlag(D2Common::Units::UnitGetRoom(pBaal));
    p->Drain();

    // The killer has not completed it: the chamber credit counts one player, so one gold pile of
    // RollRange(6000 * difficulty + 0x5dc, 6000 * difficulty + 3000) (normal: 1500..3000).
    D2QuestArgStrc tKill = MakeArg(pGame, 8, p->pUnit, pBaal);
    A5Q6::CompleteQuestCallback(pQuest, &tKill);
    CHECK(pBlock->nPlayersInWorldstone == 1);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(Has(pRec, QUEST_EveOfDestruction, QUESTSTATE_Completed));
    const int nGold = AddedItemsOfCode(pGame, tSpawn, Code4('g', 'l', 'd', ' '));
    CHECK(nGold == 1);
    for (uint32_t nGuid : tSpawn.Added(UNIT_ITEM)) {
        D2UnitStrc * pItem = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid);
        if (pItem && ItemCode(pItem) == Code4('g', 'l', 'd', ' ')) {
            const int nAmount = D2Common::Stats::StatsEx::GetUnitStat(pItem, UNITSTAT_gold, 0);
            CHECK(nAmount >= 1500);
            CHECK(nAmount <= 3000);
        }
    }
    const std::vector<uint8_t> aStream = p->Drain();
    CHECK(HasByte(aStream, 0x89));
    CHECK(HasAlert(aStream, 0x24, 2));
    ClearQuest(pRec, QUEST_EveOfDestruction);
}

TEST_CASE("quests: A5Q6 the Worldstone transition takes the Throne to the Chamber only once accepted") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Stair");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    EngineTest::WildernessScope tWild(*p, LEVEL_TheWorldstoneChamber);
    REQUIRE(tWild.Ok());
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_EveOfDestruction);
    D2QuestDataA5Q6Strc * pBlock = pQuest->pQuestSpecificData.pA5Q6;
    D2ObjectOperateFnArg tOp = OperateArg(pGame, nullptr, p->pUnit);

    // Not in the Throne: InitLevel to the Throne of Destruction.
    CHECK(A5Q6::OperateFuncWorldstoneLevelTransition(&tOp) == 0);
    CHECK(Where(p->pUnit) == LEVEL_ThroneOfDestruction);
    // In the Throne, not accepted: stays.
    pBlock->bAcceptedQuest = 0;
    CHECK(A5Q6::OperateFuncWorldstoneLevelTransition(&tOp) == 0);
    CHECK(Where(p->pUnit) == LEVEL_ThroneOfDestruction);
    // Accepted (Baal went down the stairs): InitLevel to the Worldstone Chamber.
    pBlock->bAcceptedQuest = 1;
    CHECK(A5Q6::OperateFuncWorldstoneLevelTransition(&tOp) == 0);
    CHECK(Where(p->pUnit) == LEVEL_TheWorldstoneChamber);
}

TEST_CASE("quests: A5Q6 Tyrael's portal sends a player who just finished home with the end cinematic") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Tyrael");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    EngineTest::WildernessScope tWild(*p, LEVEL_TheWorldstoneChamber);
    REQUIRE(tWild.Ok());
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_EveOfDestruction);
    D2QuestDataA5Q6Strc * pBlock = pQuest->pQuestSpecificData.pA5Q6;
    D2BitBufferStrc * pRec = Record(*p);
    ClearQuest(pRec, QUEST_EveOfDestruction);
    D2UnitDataPlayerStrc * pData = D2Common::Units::GetPlayerData(p->pUnit);
    const int32_t bCutscene = pData->bCutscenePending;
    D2ObjectOperateFnArg tOp = OperateArg(pGame, nullptr, p->pUnit);

    // The portal is live only at mode 2.
    pBlock->nLastPortalObjectMode = 1;
    Set(pRec, QUEST_EveOfDestruction, QUESTSTATE_JustCompleted);
    CHECK(A5Q6::OperateFuncTyraelPortalToEnd(&tOp) == 0);
    CHECK(Where(p->pUnit) == LEVEL_TheWorldstoneChamber);
    pBlock->nLastPortalObjectMode = 2;
    p->Drain();
    CHECK(A5Q6::OperateFuncTyraelPortalToEnd(&tOp) == 0);
    // JustCompleted: Harrogath, bCutscenePending, 0x61 CanGoToAct(7), Step0x10.
    CHECK(Where(p->pUnit) == LEVEL_Harrogath);
    CHECK(pData->bCutscenePending == 1);
    CHECK(Has(pRec, QUEST_EveOfDestruction, QUESTSTATE_Step0x10));
    CHECK_FALSE(D2GamePlayersTest::FindFramedPacket(p->Drain(), 0x61, 2).empty());
    pData->bCutscenePending = bCutscene;
    ClearQuest(pRec, QUEST_EveOfDestruction);
}
