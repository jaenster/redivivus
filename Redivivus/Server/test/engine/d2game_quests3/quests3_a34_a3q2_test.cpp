// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q2 Khalim's Will branches the Act III quest cases leave out: the eye picked up with the other three
// relics held, and Cain's active filter with all four relics and every step already shown. Expected
// values are the branches of the 1.14d functions (A3Q2.cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Game/Quests/A3Q2.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q2 = D2Game::Quests::QUESTS::A3Q2;
constexpr int32_t kCain = 0xf5;  // cain3

}  // namespace

TEST_CASE("quests: A3Q2 the eye with the other three relics held shows display 7") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Relics");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_KhalimsWill);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearSlot(pRecord, QUEST_KhalimsWill);
    Set(pRecord, QUEST_AbleGoToAct3, QUESTSTATE_Completed);
    REQUIRE(GiveQuestItem(tPlayer, kFlail));
    REQUIRE(GiveQuestItem(tPlayer, kBrain));
    REQUIRE(GiveQuestItem(tPlayer, kHeart));
    D2UnitStrc * pEye = GiveQuestItem(tPlayer, kEye);
    REQUIRE(pEye);
    D2QuestArgStrc tArg = MakeArg(pGame, 4, tPlayer.pUnit, pEye);
    tPlayer.Drain();
    A3Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(QuestStateByte(tPlayer.Drain(), 0x10) == 7);

    // Cain's filter: all four held, every relic's step shown (5 flail, 3 eye, 6 heart, 4 brain) and the
    // count of four past Step0x05: not active
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x02);
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x03);
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x04);
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x05);
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x06);
    pQuest->nStateFlag = 1;
    CHECK_FALSE(A3Q2::ActiveFilter(pQuest, kCain, tPlayer.pUnit, pRecord, nullptr));
    // the heart's step missing: active again
    Unset(pRecord, QUEST_KhalimsWill, QUESTSTATE_Step0x06);
    CHECK(A3Q2::ActiveFilter(pQuest, kCain, tPlayer.pUnit, pRecord, nullptr));

    TakeQuestItem(tPlayer, kFlail);
    TakeQuestItem(tPlayer, kBrain);
    TakeQuestItem(tPlayer, kHeart);
    TakeQuestItem(tPlayer, kEye);
    ClearSlot(pRecord, QUEST_KhalimsWill);
    Unset(pRecord, QUEST_AbleGoToAct3, QUESTSTATE_Completed);
}
