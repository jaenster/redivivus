// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Act V per-player credit and journal helpers the quests run over every player or party member:
// A5Q1 Siege, A5Q2 Rescue (with its prisoner reward tiers), A5Q4 Betrayal (gated on Prison of Ice).
// Each early return is one record state; the Act V gate is checked with an Act I player. Expected
// values are the branches of the 1.14d functions (Source/D2Game/Quests/A5Q1.cpp, A5Q2.cpp, A5Q4.cpp).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a5_fixture.h"

#include "Source/D2Game/Quests/A5Q1.h"
#include "Source/D2Game/Quests/A5Q2.h"
#include "Source/D2Game/Quests/A5Q4.h"
#include "Source/D2Game/Quests/Quests/Quest38.h"
#include "Source/D2Game/Quests/Quests/Quest40.h"
#include "Source/D2Common/Text/Text.h"

using namespace quests3;
using d2game_quests_a5::MakeAct5Player;
using d2game_quests_a5::ClearQuest;

namespace {

namespace A5Q1 = D2Game::Quests::QUESTS::A5Q1;
namespace A5Q2 = D2Game::Quests::QUESTS::A5Q2;
namespace A5Q4 = D2Game::Quests::QUESTS::A5Q4;

}  // namespace

TEST_CASE("quests: A5Q1 the party share of the Siege skips the credited and anyone outside Act V") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Siege");
    REQUIRE(p);
    REQUIRE(p->Ok());
    TestPlayer tAct1(0, "q3a5SiegeA1");
    REQUIRE(tAct1.Ok());
    ::SGAMEDATA * pGame = p->pGame;
    D2BitBufferStrc * pRec = Record(*p);
    ClearQuest(pRec, QUEST_SiegeOnHaggorath);

    // RewardAwaits: no JustCompleted added.
    Set(pRec, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits);
    A5Q1::SetCompleteForPartyMember(pGame, p->pUnit, pGame);
    CHECK_FALSE(Has(pRec, QUEST_SiegeOnHaggorath, QUESTSTATE_JustCompleted));
    // JustCompleted: no RewardAwaits added.
    ClearQuest(pRec, QUEST_SiegeOnHaggorath);
    Set(pRec, QUEST_SiegeOnHaggorath, QUESTSTATE_JustCompleted);
    A5Q1::SetCompleteForPartyMember(pGame, p->pUnit, pGame);
    CHECK_FALSE(Has(pRec, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));
    // Act I: nothing.
    ClearQuest(Record(tAct1), QUEST_SiegeOnHaggorath);
    A5Q1::SetCompleteForPartyMember(pGame, tAct1.pUnit, pGame);
    CHECK_FALSE(Has(Record(tAct1), QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));
    // Clean, in Harrogath: RewardAwaits + JustCompleted.
    ClearQuest(pRec, QUEST_SiegeOnHaggorath);
    A5Q1::SetCompleteForPartyMember(pGame, p->pUnit, pGame);
    CHECK(Has(pRec, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));
    CHECK(Has(pRec, QUEST_SiegeOnHaggorath, QUESTSTATE_JustCompleted));
    ClearQuest(pRec, QUEST_SiegeOnHaggorath);
}

TEST_CASE("quests: A5Q2 the party share of the Rescue picks the reward tier from the prisoners freed") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Rescue");
    REQUIRE(p);
    REQUIRE(p->Ok());
    TestPlayer tAct1(0, "q3a5RescueA1");
    REQUIRE(tAct1.Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RescueOnMountArreat);
    D2QuestDataA5Q2Strc * pBlock = pQuest->pQuestSpecificData.pA5Q2;
    D2BitBufferStrc * pRec = Record(*p);

    // Completed, RewardAwaits, outside Act V: no change.
    ClearQuest(pRec, QUEST_RescueOnMountArreat);
    Set(pRec, QUEST_RescueOnMountArreat, QUESTSTATE_Completed);
    A5Q2::SetCompleteForPartyMember(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_RescueOnMountArreat, QUESTSTATE_JustCompleted));
    ClearQuest(pRec, QUEST_RescueOnMountArreat);
    Set(pRec, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits);
    A5Q2::SetCompleteForPartyMember(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_RescueOnMountArreat, QUESTSTATE_JustCompleted));
    ClearQuest(Record(tAct1), QUEST_RescueOnMountArreat);
    A5Q2::SetCompleteForPartyMember(pGame, tAct1.pUnit, nullptr);
    CHECK_FALSE(Has(Record(tAct1), QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits));

    // nPrisonersFreed 0xe -> Step0x06; anything below -> Step0x07; 0xf -> Step0x05.
    const int aTier[3] = {0xe, 3, 0xf};
    const eD2QuestState aStep[3] = {QUESTSTATE_Step0x06, QUESTSTATE_Step0x07, QUESTSTATE_Step0x05};
    for (int i = 0; i < 3; i++) {
        ClearQuest(pRec, QUEST_RescueOnMountArreat);
        pBlock->nPrisonersFreed = aTier[i];
        A5Q2::SetCompleteForPartyMember(pGame, p->pUnit, nullptr);
        CHECK(Has(pRec, QUEST_RescueOnMountArreat, QUESTSTATE_JustCompleted));
        CHECK(Has(pRec, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits));
        for (int j = 0; j < 3; j++) {
            CHECK(Has(pRec, QUEST_RescueOnMountArreat, aStep[j]) == (i == j));
        }
    }

    // UpdateQuestStep: RewardAwaits holds the journal step back.
    ClearQuest(pRec, QUEST_RescueOnMountArreat);
    Set(pRec, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits);
    pQuest->nStateFlag = 2;
    A5Q2::UpdateQuestStep(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x02));
    ClearQuest(pRec, QUEST_RescueOnMountArreat);
}

TEST_CASE("quests: A5Q4 Betrayal's party share and journal step need Prison of Ice done first") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Betray");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_BetrayalOfHaggorath);
    D2BitBufferStrc * pRec = Record(*p);
    ClearQuest(pRec, QUEST_BetrayalOfHaggorath);
    ClearQuest(pRec, QUEST_PrisonOfIce);

    // Party share: RewardAwaits and JustCompleted return; Prison of Ice not done returns; done -> both.
    Set(pRec, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits);
    A5Q4::SetCompleteForPartyMember(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted));
    ClearQuest(pRec, QUEST_BetrayalOfHaggorath);
    Set(pRec, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted);
    A5Q4::SetCompleteForPartyMember(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    ClearQuest(pRec, QUEST_BetrayalOfHaggorath);
    A5Q4::SetCompleteForPartyMember(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    Set(pRec, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits);
    A5Q4::SetCompleteForPartyMember(pGame, p->pUnit, nullptr);
    CHECK(Has(pRec, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    CHECK(Has(pRec, QUEST_BetrayalOfHaggorath, QUESTSTATE_JustCompleted));

    // UpdateQuestStep: Betrayal Completed or RewardAwaits -> no step; else nStateFlag 2 -> Step0x02,
    // 3 -> Step0x03.
    ClearQuest(pRec, QUEST_BetrayalOfHaggorath);
    Set(pRec, QUEST_BetrayalOfHaggorath, QUESTSTATE_Completed);
    pQuest->nStateFlag = 2;
    A5Q4::UpdateQuestStep(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_BetrayalOfHaggorath, QUESTSTATE_Step0x02));
    ClearQuest(pRec, QUEST_BetrayalOfHaggorath);
    Set(pRec, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits);
    A5Q4::UpdateQuestStep(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_BetrayalOfHaggorath, QUESTSTATE_Step0x02));
    ClearQuest(pRec, QUEST_BetrayalOfHaggorath);
    A5Q4::UpdateQuestStep(pGame, p->pUnit, nullptr);
    CHECK(Has(pRec, QUEST_BetrayalOfHaggorath, QUESTSTATE_Step0x02));
    pQuest->nStateFlag = 3;
    A5Q4::UpdateQuestStep(pGame, p->pUnit, nullptr);
    CHECK(Has(pRec, QUEST_BetrayalOfHaggorath, QUESTSTATE_Step0x03));
    ClearQuest(pRec, QUEST_BetrayalOfHaggorath);
    ClearQuest(pRec, QUEST_PrisonOfIce);
}

TEST_CASE("quests: Quest38 and Quest40 intro gossip adds nothing without an npc or a player") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame);
    // pTarget null -> class ~0 (-1), pPlayer null -> -1: the switch default returns before any line.
    const eD2QuestsInternal aQuest[2] = {QUESTINT_SimpleQuest2, QUESTINT_SimpleQuest4};
    QUESTCALLBACKFN aFn[2] = {D2Game::Quests::QUESTS::Quest38::NpcActivateCallback, D2Game::Quests::QUESTS::Quest40::NpcActivateCallback};
    for (int i = 0; i < 2; i++) {
        D2QuestDataStrc * pQuest = Quest(pGame, aQuest[i]);
        REQUIRE(pQuest);
        D2SCmdPresetTalkMessageListStrc * pList = D2Common::Text::AllocTxtMessageForPacket0x27(pGame->pMemoryPool);
        D2QuestArgStrc tArg = MakeArg(pGame, 0, nullptr, nullptr);
        tArg.sQuestArgs.sNpcActivate.pTextControl = pList;
        aFn[i](pQuest, &tArg);
        CHECK(pList->pMessage == nullptr);
        D2Common::Text::FreeTxtMessageForPacket0x27(pList);
    }
}
