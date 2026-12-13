// Redivivus' own code, not recovered from any Blizzard binary.
//
// A5Q3 Prison of Ice: the 0x5D the frozen-Anya AI hands its client, Malah's second gift closing the
// quest when Anya's part is already done, the rescue block without the scroll, the portal-spot nudge
// and the rescued Anya's walk timer outside town. Expected values are the branches of the 1.14d
// functions (Source/D2Game/Quests/A5Q3.cpp, a5q3.cpp in the asm paths).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a5_fixture.h"

#include "Source/D2Game/D2ObjectOperateFnArg.h"
#include "Source/D2Game/Quests/A5Q3.h"

using namespace quests3;
using d2game_quests_a5::MakeAct5Player;
using d2game_quests_a5::ClearQuest;
using d2game_quests_a5::HasAlert;
using d2game_quests_a5::NpcMessage;

namespace {

namespace A5Q3 = D2Game::Quests::QUESTS::A5Q3;

constexpr uint32_t kTr2 = 0x20327274;  // 'tr2 ', the Scroll of Resistance Malah gives (ItemRewardItemInInventory)

uint32_t Mode(D2UnitStrc * pUnit) {
    return pUnit->eAnimMode.field_1c;
}

}  // namespace

TEST_CASE("quests: A5Q3 the frozen Anya's quest state packet carries quest 0x21 and flags 0x20") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Pkt");
    REQUIRE(p);
    REQUIRE(p->Ok());
    p->Drain();
    A5Q3::SendQuestStatePacket(p->pUnit);
    CHECK(HasAlert(p->Drain(), 0x21, 0x20));
}

TEST_CASE("quests: A5Q3 Malah's scroll closes the quest when Anya's part is done") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Malah");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_PrisonOfIce);
    D2QuestDataA5Q3Strc * pBlock = pQuest->pQuestSpecificData.pA5Q3;
    D2BitBufferStrc * pRec = Record(*p);
    ClearQuest(pRec, QUEST_PrisonOfIce);
    pBlock->nAnyaState = 2;
    ScopedNpc tMalah(*p, d2game_quests_a5::kMalah);
    REQUIRE(tMalah.Get());

    // 0x4ea4 without RewardAwaits: nothing given.
    D2QuestArgStrc tArg = NpcMessage(pGame, p->pUnit, tMalah.Get(), d2game_quests_a5::kMalah, 0x4ea4);
    A5Q3::ScrollMessageCallback(pQuest, &tArg);
    CHECK_FALSE(HasItem(*p, kTr2));
    CHECK_FALSE(Has(pRec, QUEST_PrisonOfIce, QUESTSTATE_Step0x08));

    // RewardAwaits with Anya's part (Step0x09) done: 'tr2 ' given, Step0x08, the 0x5D alert 2,
    // RewardAwaits traded for Completed.
    Set(pRec, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits);
    Set(pRec, QUEST_PrisonOfIce, QUESTSTATE_Step0x09);
    p->Drain();
    A5Q3::ScrollMessageCallback(pQuest, &tArg);
    CHECK(HasItem(*p, kTr2));
    CHECK(Has(pRec, QUEST_PrisonOfIce, QUESTSTATE_Step0x08));
    CHECK(Has(pRec, QUEST_PrisonOfIce, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRec, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits));
    CHECK(HasAlert(p->Drain(), 0x21, 2));
    Q::RemoveQuestItemFromPlayer(pGame, p->pUnit, kTr2);
    ClearQuest(pRec, QUEST_PrisonOfIce);
}

TEST_CASE("quests: A5Q3 the ice block without the scroll asks for it and moves the journal to 3") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Block");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_PrisonOfIce);
    ScopedNpc tAnya(*p, d2game_quests_a5::kFrozenAnya);
    REQUIRE(tAnya.Get());
    REQUIRE_FALSE(HasItem(*p, d2game_quests_a5::kIce));
    D2ObjectOperateFnArg tOp = OperateArg(pGame, tAnya.Get(), p->pUnit);

    // Journal not at 1: only the npc info.
    pQuest->nStateFlagPrev = 2;
    CHECK(A5Q3::OperateFuncRescueAnyaFromPortal(&tOp) == 0);
    CHECK(pQuest->nStateFlagPrev == 2);
    // Journal at 1: packet flags 0 and the broadcast of 3.
    pQuest->nStateFlagPrev = 1;
    pQuest->nQuestPacketFlags = 0x55;
    CHECK(A5Q3::OperateFuncRescueAnyaFromPortal(&tOp) == 0);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(pQuest->nQuestPacketFlags == 0);
}

TEST_CASE("quests: A5Q3 the portal spot moves by three when no room holds Anya's position") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Spot");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    D2QuestDataA5Q3Strc * pBlock = Quest(pGame, QUESTINT_PrisonOfIce)->pQuestSpecificData.pA5Q3;
    pBlock->bAnyaPositionStored = 0;
    pBlock->nAnyaState = 1;
    pBlock->sAnyaPosition.x = 5;
    pBlock->sAnyaPosition.y = 7;
    // DungeonFindRoomGame finds nothing at (5, 7): +3 on both, return 0, nothing stored.
    CHECK(A5Q3::SpawnPortalNearAnya(pGame, p->pUnit) == 0);
    CHECK(pBlock->sAnyaPosition.x == 8);
    CHECK(pBlock->sAnyaPosition.y == 10);
    CHECK(pBlock->bAnyaPositionStored == 0);
    // Already stored: 1 at once.
    pBlock->bAnyaPositionStored = 1;
    CHECK(A5Q3::SpawnPortalNearAnya(pGame, p->pUnit) == 1);
    CHECK(pBlock->sAnyaPosition.x == 8);
}

TEST_CASE("quests: A5Q3 the rescued Anya's walk timer outside town runs once she can be reached") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Walk");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    EngineTest::WildernessScope tWild(*p, LEVEL_BloodyFoothills);
    REQUIRE(tWild.Ok());
    SpawnScope tSpawn(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_PrisonOfIce);
    D2QuestDataA5Q3Strc * pBlock = pQuest->pQuestSpecificData.pA5Q3;
    D2UnitStrc * pAnya = MonsterBeside(*p, d2game_quests_a5::kAnya, 3, 3);
    REQUIRE(pAnya);

    // Walk outside Harrogath, not reachable: no change.
    pBlock->bAnyaReachable = 0;
    D2Common::Units::ChangeAnimMode(pAnya, eD2MonsterAnimMode_ns::Walk);
    A5Q3::AnyaTimerCallback(pQuest, pAnya);
    CHECK(Mode(pAnya) == eD2MonsterAnimMode_ns::Walk);
    // Reachable: Walk -> GetHit (the run mode of the escort), GetHit -> Attack1, Neutral -> Walk.
    pBlock->bAnyaReachable = 1;
    A5Q3::AnyaTimerCallback(pQuest, pAnya);
    CHECK(Mode(pAnya) == eD2MonsterAnimMode_ns::GetHit);
    A5Q3::AnyaTimerCallback(pQuest, pAnya);
    CHECK(Mode(pAnya) == eD2MonsterAnimMode_ns::Attack1);
    D2Common::Units::ChangeAnimMode(pAnya, eD2MonsterAnimMode_ns::Neutral);
    A5Q3::AnyaTimerCallback(pQuest, pAnya);
    CHECK(Mode(pAnya) == eD2MonsterAnimMode_ns::Walk);
}
