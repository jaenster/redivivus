// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Flavie talk (A1Q7): her gossip and "!" follow the Den of Evil. Expected values are the branches
// of the 1.14d functions (Source/D2Game/Quests/Quests/A1Q7.cpp, MATCH).
#include "Redivivus/Server/test/engine/d2game_quests/quests_quests_a1_fixture.h"

#include "Source/D2Game/Quests/Quests/A1Q7.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a1;

namespace {

namespace A1Q7 = D2Game::Quests::QUESTS::A1Q7;
constexpr int16_t kFlavie = 0x10a;  // MonStats 266: flavie

// The quest table builds A1Q7 into internal slot Respec (classic) or UnknownDuplicate2.
D2QuestDataStrc * FlavieQuest(::SGAMEDATA * pGame) {
    for (eD2QuestsInternal n : {QUESTINT_Respec, QUESTINT_UnknownDuplicate2}) {
        D2QuestDataStrc * p = Quest(pGame, n);
        if (p && p->fpActiveFilter == A1Q7::ActiveFilter) {
            return p;
        }
    }
    return nullptr;
}

bool OneOfRows(const std::vector<int> & a, D2QuestDataStrc * pQuest, int nFirst, int nLast) {
    for (int r = nFirst; r <= nLast; r++) {
        if (a == GossipStrings(pQuest, r, kFlavie)) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("quests: A1Q7 Flavie's gossip and active filter follow the Den of Evil") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "qa1Flavie");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FlavieQuest(tPlayer.pGame);
    REQUIRE(pQuest != nullptr);
    D2QuestDataStrc * pDen = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    for (int s = QUESTSTATE_Completed; s <= QUESTSTATE_FinishedInPreviousGame; s++) {
        Unset(pRecord, QUEST_DenOfEvil, (eD2QuestState)s);
    }
    Unset(tPlayer.pGame->pQuestControl->pQuestFlags, QUEST_DenOfEvil, QUESTSTATE_JustCompleted);
    pDen->bIsNotIntroduction = 1;
    ScopedNpc tFlavie(tPlayer, kFlavie);
    ScopedNpc tAkara(tPlayer, 0x94);
    REQUIRE(tFlavie.Get() != nullptr);
    REQUIRE(tAkara.Get() != nullptr);
    auto G = [&](D2UnitStrc * pNpc) { return Gossip(A1Q7::NpcActivateCallback, pQuest, tPlayer, pNpc); };

    // Only Flavie talks for this quest.
    CHECK(G(tAkara.Get()).empty());
    CHECK_FALSE(A1Q7::ActiveFilter(pQuest, 0x94, tPlayer.pUnit, pRecord, nullptr));
    // The Den still open for the player: one of rows 0..1 (seed % 2), and "!".
    const std::vector<int> aOpen = G(tFlavie.Get());
    CHECK(!aOpen.empty());
    CHECK(OneOfRows(aOpen, pQuest, 0, 1));
    CHECK(A1Q7::ActiveFilter(pQuest, kFlavie, tPlayer.pUnit, pRecord, nullptr));
    // Den Completed, JustCompleted or rewarded: one of rows 2..4 (roll 3 + 2), no "!".
    const eD2QuestState aDone[3] = {QUESTSTATE_Completed, QUESTSTATE_JustCompleted, QUESTSTATE_RewardAwaits};
    for (eD2QuestState e : aDone) {
        Set(pRecord, QUEST_DenOfEvil, e);
        CHECK(OneOfRows(G(tFlavie.Get()), pQuest, 2, 4));
        CHECK_FALSE(A1Q7::ActiveFilter(pQuest, kFlavie, tPlayer.pUnit, pRecord, nullptr));
        Unset(pRecord, QUEST_DenOfEvil, e);
    }
    // The game's Den JustCompleted, or a closed Den: rows 2..4, no "!".
    Set(tPlayer.pGame->pQuestControl->pQuestFlags, QUEST_DenOfEvil, QUESTSTATE_JustCompleted);
    CHECK(OneOfRows(G(tFlavie.Get()), pQuest, 2, 4));
    CHECK_FALSE(A1Q7::ActiveFilter(pQuest, kFlavie, tPlayer.pUnit, pRecord, nullptr));
    Unset(tPlayer.pGame->pQuestControl->pQuestFlags, QUEST_DenOfEvil, QUESTSTATE_JustCompleted);
    pDen->bIsNotIntroduction = 0;
    CHECK(OneOfRows(G(tFlavie.Get()), pQuest, 2, 4));
    CHECK_FALSE(A1Q7::ActiveFilter(pQuest, kFlavie, tPlayer.pUnit, pRecord, nullptr));

    // StatusFilter is a stub returning false; MonsterKilledCallback does nothing.
    uint8_t nStatus = 0x55;
    CHECK_FALSE(A1Q7::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nStatus));
    CHECK(nStatus == 0x55);
    D2QuestArgStrc tKill = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, tAkara.Get());
    const uint8_t nState = pQuest->nStateFlag;
    A1Q7::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == nState);
}
