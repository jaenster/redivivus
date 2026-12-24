// Redivivus' own code, not recovered from any Blizzard binary.
//
// A2Q4 The Arcane Sanctuary: the journal's portal outside town, the harem blocker found or gone when
// the journal opens, Jerhyn stepping past the blocker, and the record and sequence branches the
// earlier cases leave. Expected values are the branches of the 1.14d bodies
// (Source/D2Game/Quests/A2Q4.cpp, byte-matched).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a2_fixture.h"

#include "Source/D2Game/Quests/A2Q4.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace quests3;

namespace {

namespace A2Q4 = D2Game::Quests::QUESTS::A2Q4;

constexpr int16_t kJerhyn = 0xc9;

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
    UNIT * mpPlayer;
    eD2LevelId meLevel;
    d2game_quests_a1::ScopedMove * mpMove = nullptr;
};

}  // namespace

TEST_CASE("quests: A2Q4 the journal's portal opens outside town and marks the game") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3a2JrnPort");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2QuestDataA2Q4Strc * pBlock = pQuest->pQuestSpecificData.pA2Q4;
    Act2Move tMove(tPlayer, LEVEL_RockyWaste);
    REQUIRE(tMove.Ok());
    SpawnScope tSpawn(pGame);
    d2game_quests_a2::ClearGameFlag(pGame, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted);

    pQuest->bInThisGame = 1;
    pQuest->nStateFlagPrev = 5;
    pBlock->bPortalSpawned = false;
    pBlock->pPortalSpawnRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    // 0x18c in the journal's room: SpawnPortal class 0x3c to the Canyon of the Magi, the flag set
    // and the game record's JustCompleted for the quest.
    d2game_quests_a2::Message(A2Q4::ScrollMessageCallback, pQuest, tPlayer, 0x14c, 0x18c, nullptr);
    CHECK(pBlock->bPortalSpawned);
    CHECK(tSpawn.AddedOfClass(UNIT_OBJECT, 0x3c) >= 1);
    CHECK(D2Common::QuestRecord::GetQuestState(pGame->hsQuestList->pQuestFlags, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted));
    // Spawned already: no second portal.
    const int nPortals = tSpawn.AddedOfClass(UNIT_OBJECT, 0x3c);
    d2game_quests_a2::Message(A2Q4::ScrollMessageCallback, pQuest, tPlayer, 0x14c, 0x18c, nullptr);
    CHECK(tSpawn.AddedOfClass(UNIT_OBJECT, 0x3c) == nPortals);
    d2game_quests_a2::ClearGameFlag(pGame, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted);
    pBlock->pPortalSpawnRoom = nullptr;
}

TEST_CASE("quests: A2Q4 opening the journal opens the harem blocker when it is still there") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3a2JrnBlk");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2QuestDataA2Q4Strc * pBlock = pQuest->pQuestSpecificData.pA2Q4;
    d2game_quests_a2::ScopedObject tBlocker(tPlayer, 0x40);
    REQUIRE(tBlocker.Get());
    pQuest->bInThisGame = 0;

    // Blocker spawned but its GUID unknown: the hook stops after the record pass.
    D2Common::Units::ChangeAnimMode(tBlocker.Get(), OBJECT_MODE_NEUTRAL);
    pBlock->bPortalJerhynSpawned = 1;
    pBlock->nJerhynObjectGUID = 0x7ffffff0;
    pBlock->nPortalPlacedState = 2;
    A2Q4::OnHoradricStaffAssembled(pGame);
    CHECK(pBlock->nPortalPlacedState == 2);
    CHECK(UnitGetMode(tBlocker.Get()) == OBJECT_MODE_NEUTRAL);
    // Found: mode 2.
    pBlock->nJerhynObjectGUID = (int32_t)UnitGetId(tBlocker.Get());
    A2Q4::OnHoradricStaffAssembled(pGame);
    CHECK(UnitGetMode(tBlocker.Get()) == OBJECT_MODE_OPENED);
}

TEST_CASE("quests: A2Q4 the record mirror skips a pending reward and the filter tolerates no successor") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3a2ArcRec");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    Clear(pRecord, QUEST_TheArcaneSanctuary);

    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    CHECK(A2Q4::UpdateQuestRecord(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x02));
    Clear(pRecord, QUEST_TheArcaneSanctuary);
    CHECK(A2Q4::UpdateQuestRecord(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x02));
    Clear(pRecord, QUEST_TheArcaneSanctuary);

    // First activation with an unknown successor slot: state 1, still true.
    pQuest->bInThisGame = 1;
    pQuest->nStateFlag = 0;
    pQuest->nSequenceQuestId = (eD2Quests)77;
    CHECK(A2Q4::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);
}

TEST_CASE("quests: A2Q4 Jerhyn steps past the harem blocker once he reaches it") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "q3a2JerStep");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheArcaneSanctuary);
    D2QuestDataA2Q4Strc * pBlock = pQuest->pQuestSpecificData.pA2Q4;
    D2QuestDataStrc * pTombs = Quest(pGame, QUESTINT_TheSevenTombs);
    d2game_quests_a2::ClearGameFlag(pGame, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted);
    d2game_quests_a2::ClearGameFlag(pGame, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted);
    ScopedNpc tJerhyn(tPlayer, kJerhyn);
    REQUIRE(tJerhyn.Get());
    d2game_quests_a2::ScopedObject tBlocker(tPlayer, 0x40, 6, 0);
    REQUIRE(tBlocker.Get());

    pQuest->bInThisGame = 1;
    pBlock->bShouldSpawnJerhyn = 1;
    pBlock->bJerhynRelocated = 0;
    pTombs->bInThisGame = 1;
    pTombs->nStateFlag = 0;
    pBlock->bJerhynWalkPending = 1;
    pBlock->bJerhynWalkIssued = 1;
    pBlock->bJerhynInitial = 0;
    pBlock->bPortalJerhynSpawned = 1;
    pBlock->nJerhynObjectGUID = (int32_t)UnitGetId(tBlocker.Get());
    POINT tJ;
    D2Common::Units::GetCoords(tJerhyn.Get(), &tJ);
    pBlock->nHaremBlockerX = tJ.x;
    pBlock->nHaremBlockerY = tJ.y;

    // Within 2 of the blocker coords and the blocker found: a free spot near blocker x+4, Jerhyn
    // relocated there, initial and relocated set; the out-params stay (0, 1) as set before the check.
    BOOL bDefault = 7;
    BOOL bDelay = 7;
    D2Game::Quests::QUESTS::JerhynNpcAILogic(pGame, tJerhyn.Get(), &bDefault, &bDelay);
    CHECK(pBlock->bJerhynRelocated == 1);
    CHECK(pBlock->bJerhynInitial == 1);
    CHECK(bDefault == 0);
    CHECK(bDelay == 1);
    POINT tAfter;
    D2Common::Units::GetCoords(tJerhyn.Get(), &tAfter);
    CHECK((tAfter.x != tJ.x || tAfter.y != tJ.y));

    // Relocated: back to the default AI.
    D2Game::Quests::QUESTS::JerhynNpcAILogic(pGame, tJerhyn.Get(), &bDefault, &bDelay);
    CHECK(bDefault == 1);
    CHECK(bDelay == 0);
}
