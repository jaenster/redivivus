// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Act IV gossip slots A4Q0 (Spoke to Tyrael, Quests/A4Q0.cpp) and A4Q4 (Spoke to Malachai =
// Hadriel, Quests/A4Q4.cpp), driven through their callbacks and filters with a player in the
// Pandemonium Fortress. Expected values are the branches of the 1.14d functions and the gossip tables.
#include "Redivivus/Server/test/engine/d2game_quests/quests_a4_fixture.h"

#include "Source/D2Game/Quests/Quests/A4Q0.h"
#include "Source/D2Game/Quests/Quests/A4Q4.h"

using namespace d2game_quests_a4;
using D2GamePlayersQuestTest::GossipStrings;
using D2GamePlayersQuestTest::Quest;
using D2GamePlayersQuestTest::QuestScope;

namespace {

namespace A4Q0 = D2Game::Quests::QUESTS::A4Q0;
namespace A4Q4 = D2Game::Quests::QUESTS::A4Q4;
constexpr int16_t kTyrael = 0x16f;   // tyrael2, MonStats row 367
constexpr int16_t kHadriel = 0x198;  // malachai, MonStats row 408 (Hadriel)

}  // namespace

TEST_CASE("quests: A4 the fixture puts a player in the Pandemonium Fortress and in Harrogath") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tFour(3, 1, "qa4Fortress");
    REQUIRE(tFour.Ok());
    // Levels.txt: the Pandemonium Fortress (103) is Act IV (act index 3), Harrogath (109) Act V.
    CHECK(tFour.Act() == 3);
    CHECK(D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(D2Common::Units::UnitGetRoom(tFour.pUnit)) == 103);
    ActPlayer tFive(4, 1, "qa4Harrogath");
    REQUIRE(tFive.Ok());
    CHECK(tFive.Act() == 4);
    CHECK(D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(D2Common::Units::UnitGetRoom(tFive.pUnit)) == 109);
}

TEST_CASE("quests: A4Q0 Tyrael's greeting shows until the message completes it") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 2, "qa4Tyrael");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_SpokeToTyrael);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2UnitStrc * pTyrael = SpawnNear(pGame, tPlayer.pUnit, kTyrael);
    D2UnitStrc * pOther = SpawnNear(pGame, tPlayer.pUnit, kHadriel, -3, 3);
    REQUIRE(pTyrael != nullptr);
    REQUIRE(pOther != nullptr);
    Unset(pRecord, QUEST_SpokeToTyrael, QUESTSTATE_Completed);

    // InitData: slot 0 and 0xb, record 24, the table's one line Tyrael 0x298.
    CHECK(pQuest->nQuestIdReal == QUEST_SpokeToTyrael);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[0] == A4Q0::NpcActivateCallback);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[0xb] == A4Q0::ScrollMessageCallback);
    CHECK(GossipStrings(pQuest, 0, kTyrael) == std::vector<int>{0x298});

    // NpcActivateCallback: Tyrael, not completed -> row 0; another npc -> nothing.
    CHECK(Gossip(A4Q0::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, pTyrael) == std::vector<int>{0x298});
    CHECK(Gossip(A4Q0::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, pOther).empty());
    // Filters: StatusFilter is a stub returning false; ActiveFilter only for Tyrael while not completed.
    uint8_t nCode = 0;
    CHECK_FALSE(A4Q0::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nCode));
    CHECK(A4Q0::ActiveFilter(pQuest, kTyrael, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A4Q0::ActiveFilter(pQuest, kHadriel, tPlayer.pUnit, pRecord, nullptr));

    // ScrollMessageCallback sets Completed unconditionally (any message).
    D2QuestArgStrc tMsg = Message(pGame, tPlayer.pUnit, pTyrael, kTyrael, 0x298);
    A4Q0::ScrollMessageCallback(pQuest, &tMsg);
    CHECK(Has(pRecord, QUEST_SpokeToTyrael, QUESTSTATE_Completed));
    CHECK(Gossip(A4Q0::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, pTyrael).empty());
    CHECK_FALSE(A4Q0::ActiveFilter(pQuest, kTyrael, tPlayer.pUnit, pRecord, nullptr));
}

TEST_CASE("quests: A4Q4 Hadriel's lines follow Hell's Forge and Diablo's death") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 3, "qa4Hadriel");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_SpokeToMalachai);
    D2QuestDataStrc * pTerror = Quest(pGame, QUESTINT_TerrorsEnd);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2UnitStrc * pHadriel = SpawnNear(pGame, tPlayer.pUnit, kHadriel);
    D2UnitStrc * pTyrael = SpawnNear(pGame, tPlayer.pUnit, kTyrael, -3, 3);
    REQUIRE(pHadriel != nullptr);
    REQUIRE(pTyrael != nullptr);

    CHECK(pQuest->nQuestIdReal == QUEST_SpokeToMalachai);
    // The table: row 0 Hadriel 0x29c (forge not done), row 1 Hadriel 0x29d.
    CHECK(GossipStrings(pQuest, 0, kHadriel) == std::vector<int>{0x29c});
    CHECK(GossipStrings(pQuest, 1, kHadriel) == std::vector<int>{0x29d});

    // Forge not done: row 0, and ActiveFilter true; other npcs hear nothing.
    CHECK(Gossip(A4Q4::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, pHadriel) == std::vector<int>{0x29c});
    CHECK(Gossip(A4Q4::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, pTyrael).empty());
    CHECK(A4Q4::ActiveFilter(pQuest, kHadriel, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A4Q4::ActiveFilter(pQuest, kTyrael, tPlayer.pUnit, pRecord, nullptr));
    uint8_t nCode = 0;
    CHECK_FALSE(A4Q4::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nCode));

    // Each of the three forge bits counts as done (Completed, RewardAwaits, JustCompleted): row 1 while
    // Diablo's kill was not broadcast; ActiveFilter stays true while Terror's End is not done.
    const eD2QuestState aForge[3] = {QUESTSTATE_Completed, QUESTSTATE_RewardAwaits, QUESTSTATE_JustCompleted};
    for (eD2QuestState e : aForge) {
        Unset(pRecord, QUEST_HellsForge, QUESTSTATE_Completed);
        Unset(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);
        Unset(pRecord, QUEST_HellsForge, QUESTSTATE_JustCompleted);
        Set(pRecord, QUEST_HellsForge, e);
        pTerror->pQuestSpecificData.pA4Q2->bDiabloKilledBroadcast = 0;
        CHECK(Gossip(A4Q4::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, pHadriel) == std::vector<int>{0x29d});
        CHECK(A4Q4::ActiveFilter(pQuest, kHadriel, tPlayer.pUnit, pRecord, nullptr));
    }
    // Diablo's kill broadcast: silent.
    pTerror->pQuestSpecificData.pA4Q2->bDiabloKilledBroadcast = 1;
    CHECK(Gossip(A4Q4::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, pHadriel).empty());
    // Terror's End JustCompleted or Completed: the filter goes false.
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_JustCompleted);
    CHECK_FALSE(A4Q4::ActiveFilter(pQuest, kHadriel, tPlayer.pUnit, pRecord, nullptr));
    Unset(pRecord, QUEST_TerrorsEnd, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed);
    CHECK_FALSE(A4Q4::ActiveFilter(pQuest, kHadriel, tPlayer.pUnit, pRecord, nullptr));
}
