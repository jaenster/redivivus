// Redivivus' own code, not recovered from any Blizzard binary.
//
// A2Q3 The Tainted Sun: the darkness and daylight packets a client in Act II gets, and the gossip,
// record and sequence branches the earlier cases leave. Expected values are the branches of the 1.14d
// bodies (Source/D2Game/Quests/A2Q3.cpp, byte-matched) and the 0x53 layout (SCmd.h: id, cycle
// index, ticks, eclipse; 10 bytes).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"

#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Game/Quests/A2Q3.h"

using namespace quests3;

namespace {

namespace A2Q3 = D2Game::Quests::QUESTS::A2Q3;

constexpr int16_t kDrognan = 0xb1;

void Clear(D2BitBufferStrc * pRecord, eD2Quests nQuest) {
    for (int i = 0; i < 16; i++) {
        D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, (eD2QuestState)i);
    }
}

// Puts the player's client in act nAct (the byte GetAct reads) for the scope.
class ClientAct {
public:
    ClientAct(TestPlayer & tPlayer, uint8_t nAct) : mpClient(tPlayer.pClient), mnOld(tPlayer.pClient->bAct) { mpClient->bAct = nAct; }
    ~ClientAct() { mpClient->bAct = mnOld; }
    ClientAct(const ClientAct &) = delete;
    ClientAct & operator=(const ClientAct &) = delete;

private:
    D2ClientStrc * mpClient;
    uint8_t mnOld;
};

}  // namespace

TEST_CASE("quests: A2Q3 the darkness and the restored daylight go only to clients in Act II") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a2SunPkt");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    tPlayer.Drain();

    // The client in Act I (act 0): neither function sends anything.
    A2Q3::SendDarknessPacket(pGame, tPlayer.pUnit, nullptr);
    A2Q3::SendSunRestoredPacket(pGame, tPlayer.pUnit, nullptr);
    CHECK(D2GamePlayersTest::FindFramedPacket(tPlayer.Drain(), 0x53, 10).empty());

    ClientAct tAct(tPlayer, 1);
    // Darkness: 0x53 cycle 5, ticks 0, eclipse = the act byte (1); then 0x5D quest 10 flag 0x10.
    A2Q3::SendDarknessPacket(pGame, tPlayer.pUnit, nullptr);
    std::vector<uint8_t> aStream = tPlayer.Drain();
    std::vector<uint8_t> aDark = D2GamePlayersTest::FindFramedPacket(aStream, 0x53, 10);
    REQUIRE(aDark.size() == 10);
    CHECK(D2GamePlayersTest::ReadU32(&aDark[1]) == 5);
    CHECK(D2GamePlayersTest::ReadU32(&aDark[5]) == 0);
    CHECK(aDark[9] == 1);
    std::vector<uint8_t> aAlert = D2GamePlayersTest::FindFramedPacket(aStream, 0x5d, 6);
    REQUIRE(aAlert.size() == 6);
    CHECK(aAlert[1] == 10);
    CHECK(aAlert[2] == 0x10);

    // Daylight: 0x53 cycle 2, ticks 0, no eclipse.
    A2Q3::SendSunRestoredPacket(pGame, tPlayer.pUnit, nullptr);
    std::vector<uint8_t> aDay = D2GamePlayersTest::FindFramedPacket(tPlayer.Drain(), 0x53, 10);
    REQUIRE(aDay.size() == 10);
    CHECK(D2GamePlayersTest::ReadU32(&aDay[1]) == 2);
    CHECK(aDay[9] == 0);
}

TEST_CASE("quests: A2Q3 Drognan's gossip stops at Completed and from state 4") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a2SunGos");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheTaintedSun);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    Clear(pRecord, QUEST_TheTaintedSun);
    ScopedNpc tDrognan(tPlayer, kDrognan);
    REQUIRE(tDrognan.Get());
    pQuest->sQuestGUID.nPlayerCount = 0;
    pQuest->bIsNotIntroduction = 1;

    // gdwQ10QuestStateMessages {-1,0,1,2,3,0}: state 2 -> row 1.
    pQuest->nStateFlag = 2;
    CHECK(Gossip(A2Q3::NpcActivateCallback, pQuest, tPlayer, tDrognan.Get()) == GossipStrings(pQuest, 1, kDrognan));
    // Completed -> nothing; state 4 -> nothing.
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    CHECK(Gossip(A2Q3::NpcActivateCallback, pQuest, tPlayer, tDrognan.Get()).empty());
    Clear(pRecord, QUEST_TheTaintedSun);
    pQuest->nStateFlag = 4;
    CHECK(Gossip(A2Q3::NpcActivateCallback, pQuest, tPlayer, tDrognan.Get()).empty());

    // The record mirror skips RewardAwaits.
    pQuest->nStateFlag = 3;
    Set(pRecord, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    A2Q3::UpdateQuestRecord(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x02));
    Clear(pRecord, QUEST_TheTaintedSun);
    A2Q3::UpdateQuestRecord(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x02));
    CHECK(Has(pRecord, QUEST_TheTaintedSun, QUESTSTATE_Step0x04));
    Clear(pRecord, QUEST_TheTaintedSun);

    // Sequence filter: finished with an unknown successor slot -> false.
    pQuest->nStateFlag = 5;
    pQuest->nSequenceQuestId = (eD2Quests)77;
    CHECK_FALSE(A2Q3::SequenceFilter(pQuest));
}
