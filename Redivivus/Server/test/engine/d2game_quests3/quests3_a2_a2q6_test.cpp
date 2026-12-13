// Redivivus' own code, not recovered from any Blizzard binary.
//
// A2Q6 The Seven Tombs: Tyrael's portal home, the answers that need a step first, Drognan's hint
// suppressed by the Arcane Sanctuary, the tomb chamber object's start mode, the staff used on a
// non-object, and the Summoner hook while the quest is closed. Expected values are the branches of
// the 1.14d bodies (Source/D2Game/Quests/A2Q6.cpp, byte-matched; a2q6.cpp lines in comments).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a2_fixture.h"

#include "Source/D2Game/Quests/A2Q6.h"

using namespace quests3;

namespace {

namespace A2Q6 = D2Game::Quests::QUESTS::A2Q6;

constexpr int16_t kTyrael = 0xfb;
constexpr int16_t kJerhyn = 0xc9;
constexpr int16_t kMeshif = 0xd2;
constexpr int16_t kDrognan = 0xb1;

void Clear(D2BitBufferStrc * pRecord, eD2Quests nQuest) {
    for (int i = 0; i < 16; i++) {
        D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, (eD2QuestState)i);
    }
}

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

TEST_CASE("quests: A2Q6 Tyrael's portal home moves the quest to 4 and locks the portal") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "q3a2Tyrael");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    Clear(pRecord, QUEST_TheSevenTombs);
    Act2Move tMove(tPlayer, LEVEL_RockyWaste);
    REQUIRE(tMove.Ok());
    SpawnScope tSpawn(pGame);

    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 3;
    pBlock->bTyraelPortalSpawnLock = 0;
    pBlock->bTyraelPortalFlag = 0;
    pQuest->sStateFunctions.fpQuestStateHandler[2] = nullptr;
    // Another message from Tyrael: nothing.
    D2QuestArgStrc tOther = MakeMessageArg(pGame, tPlayer.pUnit, kTyrael, 0x12f);
    A2Q6::ScrollMessageCallback(pQuest, &tOther);
    CHECK(pQuest->nStateFlag == 3);

    // 0x12e: SpawnPortal (class 0x3b) to Lut Gholein; on success state 4 (a2q6.cpp:0x241), the
    // credit iterators run (the player is not in the lair, so SetCannotComplete locks it), lock and
    // flag set, slot 2 hooked to NpcDeactivateCallback.
    D2QuestArgStrc tArg = MakeMessageArg(pGame, tPlayer.pUnit, kTyrael, 0x12e);
    A2Q6::ScrollMessageCallback(pQuest, &tArg);
    CHECK(tSpawn.AddedOfClass(UNIT_OBJECT, 0x3b) >= 1);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(pBlock->bTyraelPortalSpawnLock == 1);
    CHECK(pBlock->bTyraelPortalFlag == 1);
    CHECK(pBlock->bPortalSpawnInProgress == 0);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == A2Q6::NpcDeactivateCallback);
    CHECK(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x03));

    // Locked: a second answer spawns no further portal.
    const int nPortals = tSpawn.AddedOfClass(UNIT_OBJECT, 0x3b);
    pQuest->nStateFlag = 3;
    A2Q6::ScrollMessageCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(tSpawn.AddedOfClass(UNIT_OBJECT, 0x3b) == nPortals);
    Clear(pRecord, QUEST_TheSevenTombs);
}

TEST_CASE("quests: A2Q6 Jerhyn's and Meshif's answers need their step first") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "q3a2TombAns");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    Clear(pRecord, QUEST_TheSevenTombs);
    pBlock->bDragoneyeSpokenFlag = 0;

    // Jerhyn 0x1ba without Step0x03 and Meshif 0x1c2 without Step0x04: nothing.
    D2QuestArgStrc tJerhyn = MakeMessageArg(pGame, tPlayer.pUnit, kJerhyn, 0x1ba);
    A2Q6::ScrollMessageCallback(pQuest, &tJerhyn);
    CHECK(pBlock->bDragoneyeSpokenFlag == 0);
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x04));
    D2QuestArgStrc tMeshif = MakeMessageArg(pGame, tPlayer.pUnit, kMeshif, 0x1c2);
    Set(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    A2Q6::ScrollMessageCallback(pQuest, &tMeshif);
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x04));
    D2QuestArgStrc tMeshifOther = MakeMessageArg(pGame, tPlayer.pUnit, kMeshif, 0x1c3);
    A2Q6::ScrollMessageCallback(pQuest, &tMeshifOther);
    CHECK_FALSE(Has(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Step0x04));
    Unset(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed);

    // The completion notifier returns 0 on every path.
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_Completed);
    CHECK(A2Q6::NotifySevenTombsComplete(pGame, tPlayer.pUnit, nullptr) == 0);
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_CannotCompleteQuestInGame);
    CHECK(A2Q6::NotifySevenTombsComplete(pGame, tPlayer.pUnit, nullptr) == 0);
    Set(pRecord, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);
    CHECK(A2Q6::NotifySevenTombsComplete(pGame, tPlayer.pUnit, nullptr) == 0);
    Clear(pRecord, QUEST_TheSevenTombs);
}

TEST_CASE("quests: A2Q6 Drognan's second hint is withheld once the sanctuary is done in this game") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "q3a2TombGos");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    Clear(pRecord, QUEST_TheSevenTombs);
    ScopedNpc tDrognan(tPlayer, kDrognan);
    REQUIRE(tDrognan.Get());
    pQuest->sQuestGUID.nPlayerCount = 0;
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 2;  // gdwQ12QuestStateMessages[2] = 1

    D2Common::QuestRecord::UnsetQuestState(pGame->pQuestControl->pQuestFlags, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted);
    CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tDrognan.Get()) == GossipStrings(pQuest, 1, kDrognan));
    // Row 1 for Drognan with the game's Arcane Sanctuary JustCompleted: no line.
    D2Common::QuestRecord::SetQuestState(pGame->pQuestControl->pQuestFlags, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted);
    CHECK(Gossip(A2Q6::NpcActivateCallback, pQuest, tPlayer, tDrognan.Get()).empty());
}

TEST_CASE("quests: A2Q6 the tomb chamber object starts open unless the portal is still to come") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "q3a2Chamber");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pBlock = pQuest->pQuestSpecificData.pA2Q6;
    ScopedUnit tObject(tPlayer, 0x40, 3, 3);
    REQUIRE(tObject.Get());
    D2ObjectInitFnArg tArg = InitArg(pGame, tObject.Get());

    struct Row {
        int bLive;
        int bCreated;
        int bPending;
        uint32_t nMode;
    };
    // not live -> 2; created -> 2; pending -> 2; otherwise -> 0.
    const Row aRows[4] = {{0, 0, 0, 2}, {1, 1, 0, 2}, {1, 0, 1, 2}, {1, 0, 0, 0}};
    for (int i = 0; i < 4; i++) {
        pQuest->bIsNotIntroduction = (uint8_t)aRows[i].bLive;
        pBlock->bPortalCreated = (uint8_t)aRows[i].bCreated;
        pBlock->bPortalCreatePending = (uint8_t)aRows[i].bPending;
        pBlock->bChamberObjectPresent = 0;
        D2Common::Units::ChangeAnimMode(tObject.Get(), 1);
        A2Q6::InitFuncTombChamberObject(&tArg);
        CHECK(UnitGetMode(tObject.Get()) == aRows[i].nMode);
        CHECK(pBlock->bChamberObjectPresent == 1);
        CHECK(pBlock->nChamberObjectGUID == (int)tObject.Guid());
    }
}

TEST_CASE("quests: A2Q6 the staff used against a monster reads its position from the path") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "q3a2StfMon");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    SpawnScope tSpawn(pGame);
    D2QuestDataA2Q6Strc * pBlock = Quest(pGame, QUESTINT_TheSevenTombs)->pQuestSpecificData.pA2Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    Clear(pRecord, QUEST_TheHoradricStaff);
    D2UnitStrc * pMonster = MonsterBeside(tPlayer, MonsterUnitSkeleton1, 3, 3);
    REQUIRE(pMonster);

    // Already armed: no second timer, the flags still set; the record completes for the actor.
    pBlock->bPortalTimerArmed = 1;
    pBlock->bPortalCreatePending = 0;
    pBlock->bStaffInserted = 0;
    A2Q6::OnStaffUsedInOrifice(pGame, tPlayer.pUnit, pMonster);
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_JustCompleted));
    CHECK(pBlock->bPortalCreatePending == 1);
    CHECK(pBlock->bStaffInserted == 1);
    CHECK(pBlock->bPortalTimerArmed == 1);
    Clear(pRecord, QUEST_TheHoradricStaff);
}

TEST_CASE("quests: A2Q6 the Summoner's hook does nothing while The Summoner is closed for the game") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "q3a2SumHook");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pSummoner = Quest(pGame, QUESTINT_TheSummoner);
    pSummoner->bIsNotIntroduction = 0;
    pSummoner->nStateFlag = 0;
    pSummoner->pQuestSpecificData.pA2Q5->bSummonerAiActivated = 0;
    A2Q6::AICallbackSummoner(pGame, nullptr);
    CHECK(pSummoner->nStateFlag == 0);
    CHECK(pSummoner->pQuestSpecificData.pA2Q5->bSummonerAiActivated == 0);
}
