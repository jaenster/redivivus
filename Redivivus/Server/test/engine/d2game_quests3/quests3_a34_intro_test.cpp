// Redivivus' own code, not recovered from any Blizzard binary.
//
// Act III and IV introduction branches the quest cases leave out: Quest39's first-talk line from
// Meshif (row 1 for the class the asm pairs with him, 4 the barbarian; row 0 for the rest) and with no
// npc, and A4Q0 ignoring every Tyrael message but 0x298. Expected values are the branches of the 1.14d
// functions (Quest39.cpp.map, A4Q0.cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Game/Quests/Quests/A4Q0.h"
#include "Source/D2Game/Quests/Quests/Quest39.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace Quest39 = D2Game::Quests::QUESTS::Quest39;
namespace A4Q0 = D2Game::Quests::QUESTS::A4Q0;

}  // namespace

TEST_CASE("quests: A3Q0 Meshif's first-talk line is row 1 for the barbarian and row 0 for the rest") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tBarb(4, "q3a34Barb");
    TestPlayer tSorc(1, "q3a34Sorc");
    REQUIRE(tBarb.Ok());
    REQUIRE(tSorc.Ok());
    REQUIRE(ToKurast(tBarb));
    REQUIRE(ToKurast(tSorc));
    QuestScope tScope(tBarb.pGame);
    D2QuestDataStrc * pQuest = Quest(tBarb.pGame, QUESTINT_SimpleQuest3);
    REQUIRE(pQuest);
    ScopedNpc tMeshif(tBarb, MONSTERCLASS_MESHIFACT3);
    REQUIRE(tMeshif.Get());
    CHECK(Gossip(Quest39::NpcActivateCallback, pQuest, tBarb, tMeshif.Get()) == GossipStrings(pQuest, 1, MONSTERCLASS_MESHIFACT3));
    CHECK(Gossip(Quest39::NpcActivateCallback, pQuest, tSorc, tMeshif.Get()) == GossipStrings(pQuest, 0, MONSTERCLASS_MESHIFACT3));
    CHECK_FALSE(GossipStrings(pQuest, 1, MONSTERCLASS_MESHIFACT3).empty());
    // no npc: class -1 is not in the switch
    CHECK(Gossip(Quest39::NpcActivateCallback, pQuest, tBarb, nullptr).empty());
}

TEST_CASE("quests: A4Q0 only Tyrael's message 0x298 closes Speak to Tyrael") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Tyrael");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_SpokeToTyrael);
    REQUIRE(pQuest);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearSlot(pRecord, QUEST_SpokeToTyrael);
    D2QuestArgStrc tArg = MakeMessageArg(pGame, tPlayer.pUnit, 0x16f, 0x297);
    A4Q0::ScrollMessageCallback(pQuest, &tArg);
    CHECK_FALSE(Has(pRecord, QUEST_SpokeToTyrael, QUESTSTATE_Completed));
    tArg = MakeMessageArg(pGame, tPlayer.pUnit, 0x16e, 0x298);
    A4Q0::ScrollMessageCallback(pQuest, &tArg);
    CHECK_FALSE(Has(pRecord, QUEST_SpokeToTyrael, QUESTSTATE_Completed));
    tArg = MakeMessageArg(pGame, tPlayer.pUnit, 0x16f, 0x298);
    A4Q0::ScrollMessageCallback(pQuest, &tArg);
    CHECK(Has(pRecord, QUEST_SpokeToTyrael, QUESTSTATE_Completed));
    ClearSlot(pRecord, QUEST_SpokeToTyrael);
}
