// Redivivus' own code, not recovered from any Blizzard binary.
//
// A4Q1 The Fallen Angel branches the Act IV quest cases leave out: Izual's death credit for a player in
// his room or the next one, the party completion guards (Completed, outside Act IV), Jerhyn's line
// with no npc and the sequence filter's dead end. Expected values are the branches of the 1.14d
// functions (A4Q1.cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a4_fixture.h"

#include "Source/D2Game/Quests/A4Q1.h"

using namespace D2GamePlayersQuestTest;
using D2GamePlayersTest::TestPlayer;
using quests3::Unset;

namespace {

namespace A4Q1 = D2Game::Quests::QUESTS::A4Q1;

void ClearFallenAngel(D2BitBufferStrc * pRecord) {
    for (int32_t e = 0; e < 16; e++) {
        Unset(pRecord, QUEST_TheFallenAngel, (eD2QuestState)e);
    }
}

// A monster spawned east of the player in a room adjacent to (not the same as) the player's; null when
// none of the probed spots landed there.
D2UnitStrc * MonsterNextRoom(d2game_quests_a4::ActPlayer & tPlayer) {
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    D2RoomStrc ** ppAdjacent = nullptr;
    int nAdjacent = 0;
    D2Common::DUNGEON::Dungeon::DrlgRoomGetAdjacentRoomsList(pRoom, &ppAdjacent, &nAdjacent);
    const int32_t aDx[8] = {8, -8, 16, -16, 24, -24, 32, -32};
    for (int32_t i = 0; i < 8; i++) {
        for (int32_t nAxis = 0; nAxis < 2; nAxis++) {
            D2UnitStrc * pMonster = Q::SpawnMonsterNearCoords(
                tPlayer.pGame, D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit) + (nAxis ? 0 : aDx[i]),
                D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit) + (nAxis ? aDx[i] : 0), pRoom, 0, MonsterUnitSkeleton1);
            if (!pMonster) {
                continue;
            }
            D2RoomStrc * pThere = D2Common::Units::UnitGetRoom(pMonster);
            if (pThere == pRoom) {
                continue;
            }
            for (int32_t j = 0; j < nAdjacent; j++) {
                if (ppAdjacent[j] == pThere) {
                    return pMonster;
                }
            }
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("quests: A4Q1 Izual's death credits a player in his room or the next one") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_quests_a4::ActPlayer tPlayer(3, 1, "q3a34Izual");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    quests3::SpawnScope tSpawn(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheFallenAngel);
    D2QuestDataA4Q1Strc * pBlock = pQuest->pQuestSpecificData.pA4Q1;
    D2BitBufferStrc * pRecord = tPlayer.Record();

    // the same room: JustCompleted + RewardAwaits
    D2UnitStrc * pHere = Q::SpawnMonsterNearCoords(pGame, D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit),
                                                   D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit) + 1,
                                                   D2Common::Units::UnitGetRoom(tPlayer.pUnit), 0, MonsterUnitSkeleton1);
    REQUIRE(pHere);
    REQUIRE(D2Common::Units::UnitGetRoom(pHere) == D2Common::Units::UnitGetRoom(tPlayer.pUnit));
    ClearFallenAngel(pRecord);
    pBlock->pIzualUnit = pHere;
    CHECK(A4Q1::PlayerCheckNearIzual(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits));

    // RewardAwaits already: nothing more (JustCompleted cleared stays cleared)
    Unset(pRecord, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted);
    A4Q1::PlayerCheckNearIzual(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted));

    // Completed: nothing
    ClearFallenAngel(pRecord);
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Completed);
    A4Q1::PlayerCheckNearIzual(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits));

    // the next room: credited through the adjacent list
    D2UnitStrc * pNext = MonsterNextRoom(tPlayer);
    REQUIRE(pNext);
    ClearFallenAngel(pRecord);
    pBlock->pIzualUnit = pNext;
    A4Q1::PlayerCheckNearIzual(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits));
    ClearFallenAngel(pRecord);
    pBlock->pIzualUnit = nullptr;
}

TEST_CASE("quests: A4Q1 the party completion skips Completed players and those outside Act IV") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_quests_a4::ActPlayer tPlayer(3, 1, "q3a34Angel");
    REQUIRE(tPlayer.Ok());
    TestPlayer tAway(1, "q3a34AngelAway");
    REQUIRE(tAway.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheFallenAngel);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2BitBufferStrc * pAway = Record(tAway);
    ClearFallenAngel(pRecord);
    ClearFallenAngel(pAway);

    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Completed);
    A4Q1::PartyMemberSetCompleted(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits));
    // Act I: returns before any write
    A4Q1::PartyMemberSetCompleted(pGame, tAway.pUnit, nullptr);
    CHECK_FALSE(Has(pAway, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted));
    CHECK_FALSE(Has(pAway, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits));
    // Act IV and open: JustCompleted + RewardAwaits
    ClearFallenAngel(pRecord);
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x02);
    A4Q1::PartyMemberSetCompleted(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x02));
    ClearFallenAngel(pRecord);

    CHECK(d2game_quests_a4::Gossip(A4Q1::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, nullptr).empty());
    pQuest->nStateFlag = 5;
    pQuest->bIsNotIntroduction = 0;
    pQuest->nSequenceQuestId = (eD2Quests)77;
    CHECK_FALSE(A4Q1::SequenceFilter(pQuest));
}
