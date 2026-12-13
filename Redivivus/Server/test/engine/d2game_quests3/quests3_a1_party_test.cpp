// Redivivus' own code, not recovered from any Blizzard binary.
//
// Act I party credit: each quest's PropagateRewardToParty runs its member callback over the party of
// a player who just completed (Den, Burial Grounds, Forgotten Tower, Sisters to the Slaughter), and
// the member callbacks' early outs. Two fixture players in one party in the Rogue Encampment (an
// Act I level). Expected values from the 1.14d bodies (A1Q1/A1Q2/A1Q3/A1Q5/A1Q6 .cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"

#include "Source/D2Game/Quests/A1Q1.h"
#include "Source/D2Game/Quests/A1Q2.h"
#include "Source/D2Game/Quests/A1Q3.h"
#include "Source/D2Game/Quests/A1Q5.h"
#include "Source/D2Game/Quests/A1Q6.h"
#include "Source/D2Game/Unit/Party.h"

using namespace quests3;

namespace {

// Two players in one party (CreateParty, AddUnitToParty), left again at the end.
class Party {
public:
    Party(::SGAMEDATA * pGame, D2UnitStrc * pA, D2UnitStrc * pB) : mpGame(pGame), mpA(pA), mpB(pB) {
        const int16_t nParty = D2Game::UNIT::Party::CreateParty(pGame);
        D2Game::UNIT::Party::AddUnitToParty(pGame, nParty, pA);
        D2Game::UNIT::Party::AddUnitToParty(pGame, nParty, pB);
    }
    ~Party() {
        D2Game::UNIT::Party::RemoveUnitFromParty(mpGame, mpA);
        if (D2Game::UNIT::SUnit::GetPartyId(mpB) != 0xffff) {
            D2Game::UNIT::Party::RemoveUnitFromParty(mpGame, mpB);
        }
    }
    Party(const Party &) = delete;
    Party & operator=(const Party &) = delete;

private:
    ::SGAMEDATA * mpGame;
    D2UnitStrc * mpA;
    D2UnitStrc * mpB;
};

void Clear(D2BitBufferStrc * p, eD2Quests nQuest) {
    for (int s = 0; s < 16; s++) {
        Unset(p, nQuest, (eD2QuestState)s);
    }
}

typedef BOOL(__fastcall * PropagateFn)(::SGAMEDATA *, D2UnitStrc *, void *);

}  // namespace

TEST_CASE("quests: A1Q1 A1Q2 A1Q5 A1Q6 a just-completed player shares the credit with the party") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(0, "q3a1PartyA");
    TestPlayer tB(1, "q3a1PartyB", tA);
    REQUIRE((tA.Ok() && tB.Ok()));
    QuestScope tScope(tA.pGame);
    Party tParty(tA.pGame, tA.pUnit, tB.pUnit);
    REQUIRE(D2Game::UNIT::SUnit::GetPartyId(tB.pUnit) != 0xffff);
    D2BitBufferStrc * pA = Record(tA);
    D2BitBufferStrc * pB = Record(tB);

    struct Row {
        eD2Quests nQuest;
        PropagateFn fn;
        eD2QuestState eSecond;  // the member callback's second bit besides JustCompleted
    };
    // A1Q1/A1Q2/A1Q6 members get JustCompleted + RewardAwaits; A1Q5's SetPartyMemberRewardStates
    // writes JustCompleted + Completed (00220bff -> member callback)
    const Row aRows[4] = {
        {QUEST_DenOfEvil, D2Game::Quests::QUESTS::A1Q1::PropagateRewardToParty, QUESTSTATE_RewardAwaits},
        {QUEST_SistersBurialGrounds, D2Game::Quests::QUESTS::A1Q2::PropagateRewardToParty, QUESTSTATE_RewardAwaits},
        {QUEST_ForgottenTower, D2Game::Quests::QUESTS::A1Q5::PropagateRewardToParty, QUESTSTATE_Completed},
        {QUEST_SistersToTheSlaughter, D2Game::Quests::QUESTS::A1Q6::PropagateRewardToParty, QUESTSTATE_RewardAwaits},
    };
    for (int i = 0; i < 4; i++) {
        CAPTURE(i);
        Clear(pA, aRows[i].nQuest);
        Clear(pB, aRows[i].nQuest);
        // the sender has not just completed: nothing for the member
        aRows[i].fn(tA.pGame, tA.pUnit, nullptr);
        CHECK_FALSE(Has(pB, aRows[i].nQuest, QUESTSTATE_JustCompleted));
        Set(pA, aRows[i].nQuest, QUESTSTATE_JustCompleted);
        CHECK(aRows[i].fn(tA.pGame, tA.pUnit, nullptr) == 0);
        CHECK(Has(pB, aRows[i].nQuest, QUESTSTATE_JustCompleted));
        CHECK(Has(pB, aRows[i].nQuest, aRows[i].eSecond));
        Clear(pA, aRows[i].nQuest);
        Clear(pB, aRows[i].nQuest);
    }
}

TEST_CASE("quests: A1Q6 RegisterActIPlayerForCompletion skips finished players") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "q3a1Andy");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SistersToTheSlaughter);
    D2QuestDataA1Q6Strc * pData = pQuest->pQuestSpecificData.pA1Q6;
    D2BitBufferStrc * pRec = Record(tPlayer);
    Clear(pRec, QUEST_SistersToTheSlaughter);
    pData->sQuestGUIDCain.nPlayerCount = 0;
    Set(pRec, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed);
    D2Game::Quests::QUESTS::A1Q6::RegisterActIPlayerForCompletion(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(pData->sQuestGUIDCain.nPlayerCount == 0);
    Clear(pRec, QUEST_SistersToTheSlaughter);
    Set(pRec, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits);
    D2Game::Quests::QUESTS::A1Q6::RegisterActIPlayerForCompletion(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(pData->sQuestGUIDCain.nPlayerCount == 0);
    CHECK_FALSE(Has(pRec, QUEST_SistersToTheSlaughter, QUESTSTATE_JustCompleted));
    // unfinished in Act I: listed (Cain list) and credited
    Clear(pRec, QUEST_SistersToTheSlaughter);
    D2Game::Quests::QUESTS::A1Q6::RegisterActIPlayerForCompletion(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(pData->sQuestGUIDCain.nPlayerCount == 1);
    CHECK(Has(pRec, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits));
    Clear(pRec, QUEST_SistersToTheSlaughter);
}

TEST_CASE("quests: A1Q3 CheckPlayerHasMalus flags the party only for a Malus carrier") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "q3a1Malus");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_ToolsOfTheTrade);
    D2QuestDataA1Q3Strc * pData = pQuest->pQuestSpecificData.pA1Q3;
    pData->bPartyHasMalus = false;
    D2Game::Quests::QUESTS::A1Q3::CheckPlayerHasMalus(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(pData->bPartyHasMalus);
    REQUIRE(GiveItem(tPlayer, d2game_quests_a1::kMalus));
    D2Game::Quests::QUESTS::A1Q3::CheckPlayerHasMalus(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(pData->bPartyHasMalus);
}

TEST_CASE("quests: A1Q5 leaving town after the Countess drops the player from the tower list") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "q3a1Tower");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_ForgottenTower);
    D2QuestDataA1Q5Strc * pData = pQuest->pQuestSpecificData.pA1Q5;
    const int32_t nMe = (int32_t)tPlayer.pUnit->nUnitGUID;
    pQuest->bIsNotIntroduction = 1;
    pQuest->bIsActive = 1;
    pQuest->nStateFlag = 5;
    D2QuestArgStrc tArg = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, LEVEL_RogueEncampment, LEVEL_BloodMoor);

    // sRemovePlayerFromTrackingList(0, ...): found before the last entry -> the last moves into its slot
    pData->aPlayersInTowerGUIDs[0] = nMe;
    pData->aPlayersInTowerGUIDs[1] = 99;
    pData->nPlayersInTowerCount = 2;
    pData->nPlayersForRewardCount = 0;
    D2Game::Quests::QUESTS::A1Q5::ChangedLevelCallback(pQuest, &tArg);
    CHECK(pData->nPlayersInTowerCount == 1);
    CHECK(pData->aPlayersInTowerGUIDs[0] == 99);
    CHECK(pQuest->bIsActive == 1);  // one still listed
    // not listed: nothing removed
    D2Game::Quests::QUESTS::A1Q5::ChangedLevelCallback(pQuest, &tArg);
    CHECK(pData->nPlayersInTowerCount == 1);
    // the last listed player gone and no reward list: the quest goes inactive
    pData->aPlayersInTowerGUIDs[0] = nMe;
    D2Game::Quests::QUESTS::A1Q5::ChangedLevelCallback(pQuest, &tArg);
    CHECK(pData->nPlayersInTowerCount == 0);
    CHECK(pQuest->bIsActive == 0);

    // PlayerLeavesGameCallback: both lists compacted the same way
    pData->aPlayersForRewardGUIDs[0] = nMe;
    pData->aPlayersForRewardGUIDs[1] = 98;
    pData->nPlayersForRewardCount = 2;
    pData->aPlayersInTowerGUIDs[0] = nMe;
    pData->aPlayersInTowerGUIDs[1] = 97;
    pData->nPlayersInTowerCount = 2;
    D2QuestArgStrc tLeave = MakeArg(tPlayer.pGame, 10, tPlayer.pUnit, nullptr);
    D2Game::Quests::QUESTS::A1Q5::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK(pData->nPlayersForRewardCount == 1);
    CHECK(pData->aPlayersForRewardGUIDs[0] == 98);
    CHECK(pData->nPlayersInTowerCount == 1);
    CHECK(pData->aPlayersInTowerGUIDs[0] == 97);
}
