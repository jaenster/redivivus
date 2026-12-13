// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Act I greeting pseudo-quests: SpokeToWarriv (A1Q0: Warriv's first line, the paladin's own line,
// the greeted bit) and the Act I intro slot (Quest37 = A1Intro: which npc answers mark the npc as met,
// and which npcs it never greets). Expected values from the 1.14d bodies (A1Q0/Quest37 .cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"

#include "Source/D2Game/Player/PlayerIntro.h"
#include "Source/D2Game/Quests/Quests/A1Q0.h"
#include "Source/D2Game/Quests/Quests/Quest37.h"

using namespace quests3;

namespace {

namespace A1Q0 = D2Game::Quests::QUESTS::A1Q0;
namespace Quest37 = D2Game::Quests::QUESTS::Quest37;
namespace Intro = D2Game::PLAYER::PlayerIntro;

constexpr uint32_t kWarriv = 0x9b;

}  // namespace

TEST_CASE("quests: A1Q0 Warriv greets a paladin with his own line until greeted") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3a1Warriv");  // class 3: paladin
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SpokeToWarriv);
    REQUIRE(pQuest);
    ScopedNpc tWarriv(tPlayer, kWarriv);
    REQUIRE(tWarriv.Get());
    D2BitBufferStrc * pRec = Record(tPlayer);
    Unset(pRec, QUEST_SpokeToWarriv, QUESTSTATE_Completed);

    // not greeted, paladin: row 1 of Warriv's table
    CHECK(Gossip(A1Q0::NpcActivateCallback, pQuest, tPlayer, tWarriv.Get()) == GossipStrings(pQuest, 1, kWarriv));
    // the answer: npc 0x9b, message 0 or 1 sets the greeted bit; another message does not
    D2QuestArgStrc tOther = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, (int16_t)kWarriv, 2);
    A1Q0::ScrollMessageCallback(pQuest, &tOther);
    CHECK_FALSE(Has(pRec, QUEST_SpokeToWarriv, QUESTSTATE_Completed));
    D2QuestArgStrc tAnswer = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, (int16_t)kWarriv, 1);
    A1Q0::ScrollMessageCallback(pQuest, &tAnswer);
    CHECK(Has(pRec, QUEST_SpokeToWarriv, QUESTSTATE_Completed));
    // greeted: no line any more
    CHECK(Gossip(A1Q0::NpcActivateCallback, pQuest, tPlayer, tWarriv.Get()).empty());
    Unset(pRec, QUEST_SpokeToWarriv, QUESTSTATE_Completed);
}

TEST_CASE("quests: Quest37 the Act I intro answers mark exactly their npc as met") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3a1Intro");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, (eD2QuestsInternal)37);
    REQUIRE(pQuest);
    // npc class and the two message indices that count as the intro (Quest37 ScrollMessageCallback)
    struct Row {
        int16_t nNpc;
        uint16_t nMessage;
    };
    const Row aRows[4] = {{0x96, 0x18}, {0x94, 0x0c}, {0x93, 0x2d}, {0x9a, 0x25}};
    for (int i = 0; i < 4; i++) {
        CHECK_FALSE(Intro::CheckIfSpokenWithNPC(tPlayer.pUnit, tPlayer.pGame, aRows[i].nNpc));
        D2QuestArgStrc tWrong = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, aRows[i].nNpc, 0x7f);
        Quest37::ScrollMessageCallback(pQuest, &tWrong);
        CHECK_FALSE(Intro::CheckIfSpokenWithNPC(tPlayer.pUnit, tPlayer.pGame, aRows[i].nNpc));
        D2QuestArgStrc tArg = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, aRows[i].nNpc, aRows[i].nMessage);
        Quest37::ScrollMessageCallback(pQuest, &tArg);
        CHECK(Intro::CheckIfSpokenWithNPC(tPlayer.pUnit, tPlayer.pGame, aRows[i].nNpc));
    }
}

TEST_CASE("quests: Quest37 the Act I intro skips met npcs and the ones it never greets") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a1Intro2");  // class 1: sorceress, Akara's (0x94) own class
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, (eD2QuestsInternal)37);
    REQUIRE(pQuest);
    ScopedNpc tAkara(tPlayer, 0x94);
    ScopedNpc tGheed(tPlayer, 0x95);
    REQUIRE((tAkara.Get() && tGheed.Get()));

    // Akara, not met, player of her class: row 1
    CHECK(Gossip(Quest37::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == GossipStrings(pQuest, 1, 0x94));
    // 0x95..0x99 return before any line
    CHECK(Gossip(Quest37::NpcActivateCallback, pQuest, tPlayer, tGheed.Get()).empty());
    // met: nothing
    Intro::SetSpokenWithNPC(tPlayer.pUnit, tPlayer.pGame, 0x94);
    CHECK(Gossip(Quest37::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()).empty());
    // no target and no player: the class switch defaults out
    D2SCmdPresetTalkMessageListStrc * pList = D2Common::Text::AllocTxtMessageForPacket0x27(tPlayer.pGame->pMemoryPool);
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 0, nullptr, nullptr);
    tArg.sQuestArgs.sNpcActivate.pTextControl = pList;
    Quest37::NpcActivateCallback(pQuest, &tArg);
    CHECK(pList->pMessage == nullptr);
    D2Common::Text::FreeTxtMessageForPacket0x27(pList);
}
