// Redivivus' own code, not recovered from any Blizzard binary.
//
// A2Q2 The Horadric Staff, A2Q5 The Summoner and A2Q7's Tyrael helpers: the single-player branches,
// a piece picked up inside Act II, Tyrael's spawn spot in Lut Gholein, and the Summoner's completion
// sound. Expected values are the branches of the 1.14d bodies (Source/D2Game/Quests/A2Q2.cpp,
// A2Q5.cpp, A2Q7.cpp, byte-matched).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a2_fixture.h"

#include "Source/D2Game/Quests/A2Q2.h"
#include "Source/D2Game/Quests/A2Q5.h"
#include "Source/D2Game/Quests/A2Q7.h"

#include <cstring>

using namespace quests3;

namespace {

namespace A2Q2 = D2Game::Quests::QUESTS::A2Q2;
namespace A2Q5 = D2Game::Quests::QUESTS::A2Q5;
namespace A2Q7 = D2Game::Quests::QUESTS::A2Q7;

void Clear(D2BitBufferStrc * pRecord, eD2Quests nQuest) {
    for (int i = 0; i < 16; i++) {
        D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, (eD2QuestState)i);
    }
}

// The game typed single player for the scope.
class SinglePlayer {
public:
    explicit SinglePlayer(::SGAMEDATA * pGame) : mpGame(pGame), meOld(pGame->nGameType) { pGame->nGameType = SGAMETYPE_SINGLEPLAYER; }
    ~SinglePlayer() { mpGame->nGameType = meOld; }
    SinglePlayer(const SinglePlayer &) = delete;
    SinglePlayer & operator=(const SinglePlayer &) = delete;

private:
    ::SGAMEDATA * mpGame;
    eD2HostGameType meOld;
};

// The player moved into a room of an Act II level and back to the Rogue Encampment afterwards.
class Act2Move {
public:
    Act2Move(TestPlayer & tPlayer, eD2LevelId eLevel) : mpPlayer(tPlayer.pUnit), meLevel(eLevel) {
        d2game_quests_a2::Spot tSpot;
        d2game_quests_a1::LevelRoom tTo;
        if (d2game_quests_a2::Act2Spot(tPlayer.pGame, eLevel, tSpot)) {
            tTo.pRoom = tSpot.pRoom;
            tTo.nX = tSpot.nX;
            tTo.nY = tSpot.nY;
        }
        mpMove = new d2game_quests_a1::ScopedMove(tPlayer, tTo);
    }
    ~Act2Move() { delete mpMove; }
    Act2Move(const Act2Move &) = delete;
    Act2Move & operator=(const Act2Move &) = delete;
    bool Ok() const { return mpMove->Moved() && d2game_quests_a1::LevelOf(mpPlayer) == meLevel; }

private:
    D2UnitStrc * mpPlayer;
    eD2LevelId meLevel;
    d2game_quests_a1::ScopedMove * mpMove = nullptr;
};

}  // namespace

TEST_CASE("quests: A2Q2 losing the last staff piece in single player sets status 8") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a2StfSp");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheHoradricStaff);
    D2QuestDataA2Q2Strc * pBlock = pQuest->pQuestSpecificData.pA2Q2;
    D2QuestDataStrc * pTombs = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pTombsBlock = pTombs->pQuestSpecificData.pA2Q6;
    SinglePlayer tSp(pGame);
    memset(pBlock, 0, sizeof(*pBlock));
    pTombs->bIsNotIntroduction = 1;
    pTombsBlock->bStaffInserted = 0;
    pTombsBlock->bIzualLocationSet = 0;
    pTombsBlock->nStatusCode = 0;

    pBlock->bHasViperAmulet = true;
    pBlock->nMsfCount = 1;
    D2UnitStrc * pItem = d2game_items::NewItem("msf");
    REQUIRE(pItem != nullptr);
    D2QuestArgStrc tArg = d2game_quests_a2::MakeArg(pGame, 9, tPlayer.pUnit, pItem);
    A2Q2::PlayerDroppedWithQuestItemCallback(pQuest, &tArg);
    d2game_items::FreeItem(pItem);
    CHECK(pTombsBlock->bIzualLocationSet == 1);
    CHECK(pTombsBlock->nStatusCode == 8);
    CHECK(pBlock->bAllItemsAccountedFor);

    // A2Q7's setter takes the same single-player branch.
    pTombsBlock->bIzualLocationSet = 0;
    pTombsBlock->nStatusCode = 0;
    A2Q7::SetTyraelState(pTombs, 0);
    CHECK(pTombsBlock->bIzualLocationSet == 1);
    CHECK(pTombsBlock->nStatusCode == 8);
}

TEST_CASE("quests: A2Q2 a piece picked up inside Act II gives the same journal step") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a2StfAct2");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheHoradricStaff);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    Clear(pRecord, QUEST_TheHoradricStaff);
    Act2Move tMove(tPlayer, LEVEL_RockyWaste);
    REQUIRE(tMove.Ok());
    REQUIRE(pQuest->nAct == 1);

    // In the quest's act the staff-state check runs (its result unused); vip before Step0x03 -> 6,
    // after -> 2, also with the staff Completed.
    D2UnitStrc * pItem = d2game_items::NewItem("vip");
    REQUIRE(pItem != nullptr);
    D2QuestArgStrc tArg = d2game_quests_a2::MakeArg(pGame, 4, tPlayer.pUnit, pItem);
    pQuest->nStateFlagPrev = 0x22;
    A2Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlagPrev == 6);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Step0x03);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    pQuest->nStateFlagPrev = 0x22;
    A2Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlagPrev == 2);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_JustCompleted);
    pQuest->nStateFlagPrev = 0x22;
    A2Q2::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlagPrev == 2);
    d2game_items::FreeItem(pItem);
    Clear(pRecord, QUEST_TheHoradricStaff);
}

TEST_CASE("quests: A2Q7 Tyrael's spawn spot is found in Lut Gholein only while the portal spawns") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a2TyrSpot");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UnitsKeep tUnits(pGame);  // Act2Spot's room activation spawns Lut Gholein's presets
    QuestScope tScope(pGame);
    D2QuestDataA2Q6Strc * pTombsBlock = Quest(pGame, QUESTINT_TheSevenTombs)->pQuestSpecificData.pA2Q6;
    d2game_quests_a2::Spot tSpot;
    REQUIRE(d2game_quests_a2::Act2Spot(pGame, LEVEL_LutGholein, tSpot));

    POINT tPoint = {0, 0};
    D2RoomStrc * pRoom = nullptr;
    pTombsBlock->bPortalSpawnInProgress = 0;
    CHECK(A2Q7::GetTyraelSpawnCoords(pGame, &tPoint, &pRoom) == 0);
    CHECK(pRoom == nullptr);

    // In progress: the room of preset 0xc in Lut Gholein (the same SpawnUnit lookup), the free
    // spot searched from the caller's point, and the point overwritten with the preset's coords.
    int32_t nSpawnX = 0;
    int32_t nSpawnY = 0;
    D2RoomStrc * pPreset = D2Common::DUNGEON::Dungeon::SpawnUnit(pGame->pAct[1], LEVEL_LutGholein, 0xc, (int *)&nSpawnX, (int *)&nSpawnY, 3);
    REQUIRE(pPreset != nullptr);
    tPoint.x = nSpawnX;
    tPoint.y = nSpawnY;
    pTombsBlock->bPortalSpawnInProgress = 1;
    CHECK(A2Q7::GetTyraelSpawnCoords(pGame, &tPoint, &pRoom) == 1);
    REQUIRE(pRoom != nullptr);
    CHECK(D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) == LEVEL_LutGholein);
    CHECK(tPoint.x == nSpawnX);
    CHECK(tPoint.y == nSpawnY);
    pTombsBlock->bPortalSpawnInProgress = 0;
}

TEST_CASE("quests: A2Q5 the Summoner's completion sound plays only in the Arcane Sanctuary") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a2SumSnd");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    Clear(pRecord, QUEST_TheSummoner);
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted);
    // The iterator callback returns 0 on every path, in town and in the sanctuary (where it attaches
    // sound 0x33).
    CHECK(A2Q5::PlayCompletionSound(pGame, tPlayer.pUnit, nullptr) == 0);
    {
        Act2Move tMove(tPlayer, LEVEL_ArcaneSanctuary);
        REQUIRE(tMove.Ok());
        CHECK(A2Q5::PlayCompletionSound(pGame, tPlayer.pUnit, nullptr) == 0);
    }
    Clear(pRecord, QUEST_TheSummoner);
}
