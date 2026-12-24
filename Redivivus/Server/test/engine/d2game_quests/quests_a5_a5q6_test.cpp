// Redivivus' own code, not recovered from any Blizzard binary.
//
// A5Q6 Eve of Destruction: the quest opens once the Ancients fall, the Worldstone Keep descent is
// unlocked, and Baal's death (event slot 8) completes it for the players in the Worldstone Chamber and
// their party. Expected values are the branches of the 1.14d functions (Source/D2Game/Quests/A5Q6.cpp)
// and docs/quests.md. Nothing here moves a player: the level transitions (InitLevel) and the
// JustCompleted trip home through Tyrael's portal are left out, and the chamber-only branches
// (LEVEL_TheWorldstoneChamber 0x84) are checked from Harrogath.
#include "Redivivus/Server/test/engine/d2game_quests/quests_a5_fixture.h"

#include "Source/D2Common/DataTbls/MonsterTbls.inline.h"
#include "Source/D2Game/Quests/A5Q6.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a5;

namespace {

namespace A5Q6 = D2Game::Quests::QUESTS::A5Q6;

D2QuestDataStrc * Eve(::SGAMEDATA * pGame) {
    return Quest(pGame, QUESTINT_EveOfDestruction);
}

D2ObjectInitFnArg InitArg(TestPlayer & t, UNIT * pObject) {
    D2ObjectInitFnArg tArg;
    memset(&tArg, 0, sizeof(tArg));
    tArg.pGame = t.pGame;
    tArg.pObject = pObject;
    tArg.pRoom = D2Common::Units::UnitGetRoom(pObject);
    return tArg;
}

UNIT * MakeObject(TestPlayer & t, int nClass) {
    return D2Game::UNIT::SUnit::CreateUnit(UNIT_OBJECT, nClass, D2Common::Units::GetXPosFromDynamicPathUnit(t.pUnit) + 4,
                                           D2Common::Units::GetYPosFromDynamicPathUnit(t.pUnit) + 4, t.pGame,
                                           D2Common::Units::UnitGetRoom(t.pUnit), 1, 0, 0);
}

// The 0x50 quest-special packet of quest 0x24 (sSendQuestSpecialPacket, D2SCmdQuestDataStrc:
// [0x50][type u16 = 0x24][payload u16 ...], 15 bytes).
bool HasSpecial(const std::vector<uint8_t> & aStream, uint16_t nMonster) {
    for (size_t i = 0; i + 15 <= aStream.size(); i++) {
        uint16_t n = 0;
        memcpy(&n, &aStream[i + 3], 2);
        if (aStream[i] == 0x50 && aStream[i + 1] == 0x24 && aStream[i + 2] == 0 && n == nMonster) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("quests: A5Q6 filters, the rejoin restore and the descent flag") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q6Filter");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Eve(pGame);
    D2QuestDataA5Q6Strc * pBlock = pQuest->pQuestSpecificData.pA5Q6;
    D2QuestDataA5Q5Strc * pRite = Quest(pGame, QUESTINT_RiteOfPassage)->pQuestSpecificData.pA5Q5;
    D2BitBufferStrc * pRecord = Record(*p);
    pQuest->bIsNotIntroduction = 1;

    // ActiveFilter, the statues: the Ancients beaten (spawned, none alive), state 1, Anya not yet changed.
    pRite->bAncientsSpawned = 1;
    pRite->nAncientsAlive = 0;
    pQuest->nStateFlag = 1;
    pBlock->bAnyaTransformed = 0;
    CHECK(A5Q6::ActiveFilter(pQuest, MonsterUnitAncientStatue2, p->pUnit, pRecord, nullptr));
    pBlock->bAnyaTransformed = 1;
    CHECK_FALSE(A5Q6::ActiveFilter(pQuest, MonsterUnitAncientStatue2, p->pUnit, pRecord, nullptr));
    pBlock->bAnyaTransformed = 0;
    pRite->nAncientsAlive = 1;
    CHECK_FALSE(A5Q6::ActiveFilter(pQuest, MonsterUnitAncientStatue2, p->pUnit, pRecord, nullptr));
    pRite->nAncientsAlive = 0;
    pRite->bAncientsSpawned = 0;
    CHECK_FALSE(A5Q6::ActiveFilter(pQuest, MonsterUnitAncientStatue2, p->pUnit, pRecord, nullptr));
    // Not Completed: no townsfolk.
    CHECK_FALSE(A5Q6::ActiveFilter(pQuest, MONSTERCLASS_LARZUK, p->pUnit, pRecord, nullptr));
    // Completed: each npc until its own step (Larzuk 4, Cain 5 unless Step0x10, Malah 6, Tyrael 7,
    // Qual-Kehk 8, Anya 9).
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Completed);
    struct Npc {
        eD2MonsterClassId nClass;
        eD2QuestState eStep;
    };
    const Npc aNpcs[6] = {
        {MONSTERCLASS_LARZUK, QUESTSTATE_Step0x04},  {MonsterUnitDeckardCain6, QUESTSTATE_Step0x05}, {MONSTERCLASS_MALAH, QUESTSTATE_Step0x06},
        {MonsterUnitTyrael3, QUESTSTATE_Step0x07}, {MONSTERCLASS_QUALKEHK, QUESTSTATE_Step0x08},     {MONSTERCLASS_DREHYA, QUESTSTATE_Step0x09},
    };
    for (const Npc & n : aNpcs) {
        CHECK(A5Q6::ActiveFilter(pQuest, n.nClass, p->pUnit, pRecord, nullptr));
        Set(pRecord, QUEST_EveOfDestruction, n.eStep);
        CHECK_FALSE(A5Q6::ActiveFilter(pQuest, n.nClass, p->pUnit, pRecord, nullptr));
    }
    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x05);
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x10);
    CHECK_FALSE(A5Q6::ActiveFilter(pQuest, MonsterUnitDeckardCain6, p->pUnit, pRecord, nullptr));
    CHECK_FALSE(A5Q6::ActiveFilter(pQuest, MONSTERCLASS_NIHLATHAK_TOWN, p->pUnit, pRecord, nullptr));
    ClearQuest(pRecord, QUEST_EveOfDestruction);

    // SequenceFilter: open at state 0 -> Anya changed, state 2, journal 1, Step0x02; always true.
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    pBlock->bAnyaTransformed = 0;
    CHECK(A5Q6::SequenceFilter(pQuest));
    CHECK(pBlock->bAnyaTransformed == 1);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x02));
    CHECK(A5Q6::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 2);
    ClearQuest(pRecord, QUEST_EveOfDestruction);

    // SetStep0x2And0x3: Completed or RewardAwaits or outside Act V -> nothing; state 3 -> Step0x03.
    pQuest->nStateFlag = 3;
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_RewardAwaits);
    A5Q6::SetStep0x2And0x3(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x03));
    ClearQuest(pRecord, QUEST_EveOfDestruction);
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Completed);
    A5Q6::SetStep0x2And0x3(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x03));
    ClearQuest(pRecord, QUEST_EveOfDestruction);
    TestPlayer tFar(0, "qa5q6FilterFar");
    REQUIRE(tFar.Ok());
    A5Q6::SetStep0x2And0x3(pGame, tFar.pUnit, nullptr);
    CHECK_FALSE(Has(Record(tFar), QUEST_EveOfDestruction, QUESTSTATE_Step0x03));
    A5Q6::SetStep0x2And0x3(pGame, p->pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x03));
    ClearQuest(pRecord, QUEST_EveOfDestruction);

    // PlayerJoined: Completed -> Step0x10.
    D2QuestArgStrc tJoin = MakeArg(pGame, 0xe, p->pUnit, nullptr);
    A5Q6::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK_FALSE(Has(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x10));
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Completed);
    A5Q6::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(Has(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x10));
    ClearQuest(pRecord, QUEST_EveOfDestruction);

    // PlayerStarted: done (Completed or FinishedInPreviousGame) -> Step0x10; RewardAwaits -> nothing;
    // Step0x03 -> state 3 journal 1; Step0x02 -> also Anya changed; none -> nothing.
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, p->pUnit, nullptr);
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_FinishedInPreviousGame);
    A5Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(Has(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x10));
    ClearQuest(pRecord, QUEST_EveOfDestruction);
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Completed);
    A5Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(Has(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x10));
    ClearQuest(pRecord, QUEST_EveOfDestruction);
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x03);
    A5Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_EveOfDestruction, QUESTSTATE_RewardAwaits);
    A5Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    ClearQuest(pRecord, QUEST_EveOfDestruction);
    pQuest->nStateFlag = 0;
    pBlock->bAnyaTransformed = 0;
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x02);
    A5Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pBlock->bAnyaTransformed == 1);
    ClearQuest(pRecord, QUEST_EveOfDestruction);
    pQuest->nStateFlag = 0;
    A5Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);

    // The descent flag: accepted, journal 3 below 3; IsBaalAlive answers 0 once accepted.
    pBlock->bAcceptedQuest = 0;
    CHECK(A5Q6::IsBaalAlive(pGame) == 1);
    pQuest->nStateFlagPrev = 2;
    A5Q6::SetFlagToOpenedStairs(pGame);
    CHECK(pBlock->bAcceptedQuest == 1);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(A5Q6::IsBaalAlive(pGame) == 0);
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlagPrev = 1;
    A5Q6::SetFlagToOpenedStairs(pGame);
    CHECK(pQuest->nStateFlagPrev == 1);
    pQuest->bIsNotIntroduction = 1;

    // SendQuestBitsIfNeeded: the 0x5D of quest 0x24 unless done earlier without fresh news.
    p->Drain();
    pQuest->nQuestPacketFlags = 0;
    A5Q6::SendQuestBitsIfNeeded(pGame, p->pUnit, nullptr);
    CHECK(HasAlert(p->Drain(), 0x24, 0));
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Completed);
    A5Q6::SendQuestBitsIfNeeded(pGame, p->pUnit, nullptr);
    CHECK_FALSE(HasAlert(p->Drain(), 0x24, 0));
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_CannotCompleteQuestInGame);
    A5Q6::SendQuestBitsIfNeeded(pGame, p->pUnit, nullptr);
    CHECK(HasAlert(p->Drain(), 0x24, 0));
    ClearQuest(pRecord, QUEST_EveOfDestruction);
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_FinishedInPreviousGame);
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_JustCompleted);
    A5Q6::SendQuestBitsIfNeeded(pGame, p->pUnit, nullptr);
    CHECK(HasAlert(p->Drain(), 0x24, 0));
    ClearQuest(pRecord, QUEST_EveOfDestruction);

    // The leave hook drops the GUID from both lists.
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(p->pUnit));
    Q::AddPlayerToList(&pBlock->sQuestGUID, UnitGetId(p->pUnit));
    D2QuestArgStrc tGone = MakeArg(pGame, 10, p->pUnit, nullptr);
    A5Q6::PlayerLeavesGameCallback(pQuest, &tGone);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(p->pUnit)));
}

TEST_CASE("quests: A5Q6 gossip rows, the town lines and the level changes") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q6Talk");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Eve(pGame);
    D2QuestDataA5Q6Strc * pBlock = pQuest->pQuestSpecificData.pA5Q6;
    D2QuestDataA5Q5Strc * pRite = Quest(pGame, QUESTINT_RiteOfPassage)->pQuestSpecificData.pA5Q5;
    D2BitBufferStrc * pRecord = Record(*p);
    ScopedNpc tLarzuk(*p, kLarzuk);
    ScopedNpc tCain(*p, kCain);
    ScopedNpc tMalah(*p, kMalah);
    ScopedNpc tTyrael(*p, kTyrael);
    ScopedNpc tQual(*p, kQualKehk);
    ScopedNpc tAnya(*p, kAnya);
    ScopedNpc tStatue(*p, MonsterUnitAncientStatue3);
    REQUIRE(tLarzuk.Get() != nullptr);
    REQUIRE(tCain.Get() != nullptr);
    REQUIRE(tMalah.Get() != nullptr);
    REQUIRE(tTyrael.Get() != nullptr);
    REQUIRE(tQual.Get() != nullptr);
    REQUIRE(tAnya.Get() != nullptr);
    REQUIRE(tStatue.Get() != nullptr);
    pQuest->bIsNotIntroduction = 1;

    // The statue: row 3 once the Ancients are beaten, at state 1 before Anya changes or state 2 after.
    // The A5Q6 gossip table has no statue rows (InitData: 0x1ff/0x208/0x201/0x203/0x200), so the row is
    // empty either way; the branch is still walked.
    pRite->bAncientsSpawned = 1;
    pRite->nAncientsAlive = 0;
    pQuest->nStateFlag = 1;
    pBlock->bAnyaTransformed = 0;
    CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, tStatue.Get()) == GossipStrings(pQuest, 3, MonsterUnitAncientStatue3));
    pQuest->nStateFlag = 2;
    CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, tStatue.Get()).empty());
    pBlock->bAnyaTransformed = 1;
    CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, tStatue.Get()) == GossipStrings(pQuest, 3, MonsterUnitAncientStatue3));
    pRite->nAncientsAlive = 2;
    CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, tStatue.Get()).empty());
    pRite->bAncientsSpawned = 0;
    pRite->nAncientsAlive = 0;

    // Before completion: the row {-1, -1, -1, 0, 1, 2}[state] below state 4.
    pQuest->nStateFlag = 3;
    CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, tMalah.Get()) == GossipStrings(pQuest, 0, kMalah));
    pQuest->nStateFlag = 2;
    CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, tMalah.Get()).empty());
    pQuest->nStateFlag = 4;
    CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, tMalah.Get()).empty());

    // The town lines set the steps: 0x4ed2 -> 4, 0x4ed1 -> 5, 0x4ed3 -> 6, 0x4ecf -> 7, 0x4ed4 -> 8,
    // 0x4ed0 -> 9; any other message sets nothing.
    const uint16_t aMessages[6] = {0x4ed2, 0x4ed1, 0x4ed3, 0x4ecf, 0x4ed4, 0x4ed0};
    const eD2QuestState aSteps[6] = {QUESTSTATE_Step0x04, QUESTSTATE_Step0x05, QUESTSTATE_Step0x06,
                                     QUESTSTATE_Step0x07, QUESTSTATE_Step0x08, QUESTSTATE_Step0x09};
    D2QuestArgStrc tNone = NpcMessage(pGame, p->pUnit, tMalah.Get(), kMalah, 0x4ece);
    A5Q6::ScrollMessageCallback(pQuest, &tNone);
    for (int i = 0; i < 6; i++) {
        CHECK_FALSE(Has(pRecord, QUEST_EveOfDestruction, aSteps[i]));
        D2QuestArgStrc tLine = NpcMessage(pGame, p->pUnit, tMalah.Get(), kMalah, aMessages[i]);
        A5Q6::ScrollMessageCallback(pQuest, &tLine);
        CHECK(Has(pRecord, QUEST_EveOfDestruction, aSteps[i]));
    }

    // Completed: with each step set and the quest just done, the "after" row (Larzuk/Malah/Qual-Kehk/
    // Anya 3, Cain 5, Tyrael 2); step set without JustCompleted -> nothing; step missing -> the "first"
    // row (2, Cain 4). Cain says nothing at all once Step0x10 is set.
    struct Npc {
        UNIT * pNpc;
        int16_t nClass;
        eD2QuestState eStep;
        int nFirst;
        int nAfter;
    };
    const Npc aNpcs[5] = {
        {tLarzuk.Get(), kLarzuk, QUESTSTATE_Step0x04, 2, 3},   {tCain.Get(), kCain, QUESTSTATE_Step0x05, 4, 5},
        {tMalah.Get(), kMalah, QUESTSTATE_Step0x06, 2, 3},     {tQual.Get(), kQualKehk, QUESTSTATE_Step0x08, 2, 3},
        {tAnya.Get(), kAnya, QUESTSTATE_Step0x09, 2, 3},
    };
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Completed);
    for (const Npc & n : aNpcs) {
        CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, n.pNpc).empty());
    }
    CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, tTyrael.Get()).empty());
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_JustCompleted);
    for (const Npc & n : aNpcs) {
        CHECK(!GossipStrings(pQuest, n.nAfter, n.nClass).empty());
        CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, n.pNpc) == GossipStrings(pQuest, n.nAfter, n.nClass));
    }
    CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, tTyrael.Get()) == GossipStrings(pQuest, 2, kTyrael));
    for (const Npc & n : aNpcs) {
        D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_EveOfDestruction, n.eStep);
        CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, n.pNpc) == GossipStrings(pQuest, n.nFirst, n.nClass));
    }
    CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, tStatue.Get()).empty());
    Set(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x10);
    CHECK(Gossip(A5Q6::NpcActivateCallback, pQuest, *p, tCain.Get()).empty());
    ClearQuest(pRecord, QUEST_EveOfDestruction);

    // Entering Harrogath sends the quest-special packet (0x50, quest 0x24, the zoo monster).
    pBlock->nZooMonsterId = 0x123;
    p->Drain();
    D2QuestArgStrc tIn = MakeLevelArg(pGame, p->pUnit, 0x6e, LEVEL_Harrogath);
    A5Q6::ChangedLevelCallback(pQuest, &tIn);
    CHECK(HasSpecial(p->Drain(), 0x123));
    // Leaving Harrogath at state 2: the player leaves the list, state 3, journal 1, Step0x03.
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(p->pUnit));
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tOut = MakeLevelArg(pGame, p->pUnit, LEVEL_Harrogath, 0x6e);
    A5Q6::ChangedLevelCallback(pQuest, &tOut);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(p->pUnit)));
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x03));
    ClearQuest(pRecord, QUEST_EveOfDestruction);
    // Completed or RewardAwaits at state 2: nothing.
    for (eD2QuestState e : {QUESTSTATE_Completed, QUESTSTATE_RewardAwaits}) {
        Set(pRecord, QUEST_EveOfDestruction, e);
        pQuest->nStateFlag = 2;
        A5Q6::ChangedLevelCallback(pQuest, &tOut);
        CHECK(pQuest->nStateFlag == 2);
        ClearQuest(pRecord, QUEST_EveOfDestruction);
    }
    // Entering the Throne (0x83) or deeper with journal below 2: journal 2, steps synced.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 1;
    D2QuestArgStrc tThrone = MakeLevelArg(pGame, p->pUnit, 0x82, 0x83);
    A5Q6::ChangedLevelCallback(pQuest, &tThrone);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(Has(pRecord, QUEST_EveOfDestruction, QUESTSTATE_Step0x02));
    ClearQuest(pRecord, QUEST_EveOfDestruction);
    // Below 0x83: nothing more.
    pQuest->nStateFlagPrev = 1;
    D2QuestArgStrc tLow = MakeLevelArg(pGame, p->pUnit, 0x80, 0x82);
    A5Q6::ChangedLevelCallback(pQuest, &tLow);
    CHECK(pQuest->nStateFlagPrev == 1);

    // NpcDeactivate on Tyrael (0x209): the tentacle pass runs once (nobody stands in the chamber, so no
    // 0x235 object), then latches.
    const std::vector<uint32_t> aObjects = D2GamePlayersTest::UnitGuids(pGame, UNIT_OBJECT);
    pBlock->bCreatedTentacle = 0;
    D2QuestArgStrc tOther = MakeArg(pGame, 2, p->pUnit, tMalah.Get());
    A5Q6::NpcDeactivateCallback(pQuest, &tOther);
    CHECK(pBlock->bCreatedTentacle == 0);
    D2QuestArgStrc tTy = MakeArg(pGame, 2, p->pUnit, tTyrael.Get());
    A5Q6::NpcDeactivateCallback(pQuest, &tTy);
    CHECK(pBlock->bCreatedTentacle == 1);
    CHECK(NewUnits(pGame, UNIT_OBJECT, aObjects).empty());
    CHECK(A5Q6::CreateObject0x235Tentacle4(pGame, p->pUnit, nullptr) == 0);
}

TEST_CASE("quests: A5Q6 Baal's death locks out the absent and credits the party") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> pA = MakeAct5Player(4, "qa5q6BaalA");
    std::unique_ptr<TestPlayer> pB = MakeAct5Player(3, "qa5q6BaalB");
    REQUIRE(pA);
    REQUIRE(pB);
    REQUIRE(pA->Ok());
    REQUIRE(pB->Ok());
    TestPlayer tFar(0, "qa5q6BaalFar");
    REQUIRE(tFar.Ok());
    QuestScope tScope(pA->pGame);
    ::SGAMEDATA * pGame = pA->pGame;
    D2QuestDataStrc * pQuest = Eve(pGame);
    D2QuestDataA5Q6Strc * pBlock = pQuest->pQuestSpecificData.pA5Q6;
    D2BitBufferStrc * pRecA = Record(*pA);
    D2BitBufferStrc * pRecB = Record(*pB);
    ScopedNpc tVictim(*pA, kQualKehk);
    REQUIRE(tVictim.Get() != nullptr);
    PortalFlagReset tFlag(D2Common::Units::UnitGetRoom(tVictim.Get()));
    pQuest->bIsNotIntroduction = 1;

    // A's record already Completed, B just completed (party credit spreads from B), the far player not.
    // The kill: event 0x13 (0x89), the room stored, journal 4, nobody in the chamber, so no gold; every
    // non-Completed player not in the party is locked out (0x5D quest 0x24 status 0xc), the JustCompleted
    // one gets the 0x5D alert 2; state 5; the BaalfxControl missile marks its room.
    Set(pRecA, QUEST_EveOfDestruction, QUESTSTATE_Completed);
    Set(pRecB, QUEST_EveOfDestruction, QUESTSTATE_JustCompleted);
    Set(pRecB, QUEST_EveOfDestruction, QUESTSTATE_Completed);
    pQuest->nStateFlag = 3;
    pQuest->nStateFlagPrev = 3;
    pA->Drain();
    pB->Drain();
    tFar.Drain();
    const std::vector<uint32_t> aMissiles = D2GamePlayersTest::UnitGuids(pGame, UNIT_MISSILE);
    const std::vector<uint32_t> aItems = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
    {
        ScopedParty tParty(pGame, pA->pUnit, pB->pUnit);
        D2QuestArgStrc tKill = MakeArg(pGame, 8, pB->pUnit, tVictim.Get());
        A5Q6::CompleteQuestCallback(pQuest, &tKill);
    }
    CHECK(pBlock->pRoomTarget == (uint8_t *)D2Common::Units::UnitGetRoom(tVictim.Get()));
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pBlock->nPlayersInWorldstone == 0);
    CHECK(NewUnits(pGame, UNIT_ITEM, aItems).empty());
    CHECK(Has(Record(tFar), QUEST_EveOfDestruction, QUESTSTATE_CannotCompleteQuestInGame));
    const std::vector<uint8_t> aFar = tFar.Drain();
    CHECK(HasByte(aFar, 0x89));
    CHECK(HasAlert(aFar, 0x24, 0, 0xc));
    CHECK(HasAlert(pB->Drain(), 0x24, 2));
    CHECK_FALSE(Has(pRecA, QUEST_EveOfDestruction, QUESTSTATE_CannotCompleteQuestInGame));
    bool bFx = false;
    for (UNIT * pMissile : NewUnits(pGame, UNIT_MISSILE, aMissiles)) {
        bFx = bFx || UnitGetClass(pMissile) == MISSILE_BAALFXCONTROL;
    }
    CHECK(bFx);

    // Closed quest: only the event and the missile; the state stays.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 3;
    D2QuestArgStrc tKill2 = MakeArg(pGame, 8, pA->pUnit, tVictim.Get());
    A5Q6::CompleteQuestCallback(pQuest, &tKill2);
    CHECK(pQuest->nStateFlag == 3);
    pQuest->bIsNotIntroduction = 1;
    // No killer: journal 4 and state 5 but no player passes.
    pQuest->nStateFlagPrev = 3;
    ClearQuest(Record(tFar), QUEST_EveOfDestruction);
    D2QuestArgStrc tKill3 = MakeArg(pGame, 8, nullptr, tVictim.Get());
    A5Q6::CompleteQuestCallback(pQuest, &tKill3);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(pQuest->nStateFlag == 5);
    CHECK_FALSE(Has(Record(tFar), QUEST_EveOfDestruction, QUESTSTATE_CannotCompleteQuestInGame));

    // Party credit on its own: Completed or RewardAwaits or outside Act V -> nothing; else Completed +
    // JustCompleted.
    ClearQuest(pRecA, QUEST_EveOfDestruction);
    Set(pRecA, QUEST_EveOfDestruction, QUESTSTATE_RewardAwaits);
    A5Q6::SetCompleteForPartyMember(pGame, pA->pUnit, nullptr);
    CHECK_FALSE(Has(pRecA, QUEST_EveOfDestruction, QUESTSTATE_Completed));
    ClearQuest(pRecA, QUEST_EveOfDestruction);
    A5Q6::SetCompleteForPartyMember(pGame, tFar.pUnit, nullptr);
    CHECK_FALSE(Has(Record(tFar), QUEST_EveOfDestruction, QUESTSTATE_Completed));
    A5Q6::SetCompleteForPartyMember(pGame, pA->pUnit, nullptr);
    CHECK(Has(pRecA, QUEST_EveOfDestruction, QUESTSTATE_Completed));
    CHECK(Has(pRecA, QUEST_EveOfDestruction, QUESTSTATE_JustCompleted));
    A5Q6::SetCompleteForPartyMember(pGame, pA->pUnit, nullptr);
    CHECK(Has(pRecA, QUEST_EveOfDestruction, QUESTSTATE_Completed));
    // No party: nothing to spread.
    ClearQuest(pRecB, QUEST_EveOfDestruction);
    A5Q6::PropagateCompleteToParty(pGame, pA->pUnit, nullptr);
    CHECK_FALSE(Has(pRecB, QUEST_EveOfDestruction, QUESTSTATE_Completed));
    // The chamber check: Completed -> nothing; in Harrogath -> nothing.
    A5Q6::CheckWorldstoneChamber(pGame, pA->pUnit, nullptr);
    A5Q6::CheckWorldstoneChamber(pGame, pB->pUnit, nullptr);
    CHECK_FALSE(Has(pRecB, QUEST_EveOfDestruction, QUESTSTATE_Completed));
    CHECK(pBlock->nPlayersInWorldstone == 0);
    // SendCompletionNotification: only for JustCompleted.
    pB->Drain();
    A5Q6::SendCompletionNotification(pGame, pB->pUnit, nullptr);
    CHECK_FALSE(HasAlert(pB->Drain(), 0x24, 2));
    ClearQuest(pRecA, QUEST_EveOfDestruction);
    ClearQuest(Record(tFar), QUEST_EveOfDestruction);
}

TEST_CASE("quests: A5Q6 the Worldstone objects, the zoo roll and Tyrael's arrival") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q6Objects");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Eve(pGame);
    D2QuestDataA5Q6Strc * pBlock = pQuest->pQuestSpecificData.pA5Q6;
    UNIT * pObject = MakeObject(*p, 0x1db);
    REQUIRE(pObject != nullptr);
    D2ObjectInitFnArg tInit = InitArg(*p, pObject);

    // Baal's portal and the last portal take their stored mode once, then store 2.
    pBlock->nBaalPortalObjectMode = 1;
    A5Q6::InitFuncBaalsPortal(&tInit);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->nBaalPortalObjectMode == 2);
    pBlock->nLastPortalObjectMode = 0;
    A5Q6::InitFuncLastPortal(&tInit);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_NEUTRAL);
    CHECK(pBlock->nLastPortalObjectMode == 2);

    // Tyrael's portal: not open (mode != 2) -> nothing; open without JustCompleted -> the locked sound
    // only, the record untouched.
    D2ObjectOperateFnArg tOp;
    memset(&tOp, 0, sizeof(tOp));
    tOp.sArg.pGame = pGame;
    tOp.sArg.hObject = pObject;
    tOp.hPlayer = p->pUnit;
    tOp.nObjectClassId = UnitGetClass(pObject);
    pBlock->nLastPortalObjectMode = 1;
    CHECK(A5Q6::OperateFuncTyraelPortalToEnd(&tOp) == 0);
    pBlock->nLastPortalObjectMode = 2;
    CHECK(A5Q6::OperateFuncTyraelPortalToEnd(&tOp) == 0);
    CHECK_FALSE(Has(Record(*p), QUEST_EveOfDestruction, QUESTSTATE_Step0x10));
    CHECK(LevelOf(p->pUnit) == LEVEL_Harrogath);

    // The zoo: rolls a MonStats row whose zoo flag is set (MonStats.txt "zoo"), once, and sends it in the
    // 0x50 packet. The quest seed is put back afterwards.
    D2SeedStrc tSeed = *Q::GetQuestControlSeed(pGame);
    pBlock->bZooInitialized = 0;
    pBlock->nZooMonsterId = -1;
    p->Drain();
    A5Q6::InitFuncZoo(&tInit);
    CHECK(pBlock->bZooInitialized == 1);
    const int32_t nZoo = pBlock->nZooMonsterId;
    CHECK(nZoo >= 0);
    CHECK(nZoo < (int32_t)D2Common::ITEMS::Items::sgptDataTable->nMonsterStats);
    if (nZoo > 0) {
        D2MonStatsTxt * pLine = D2Common::DATATBLS::MonsterTbls::TXT_MonStats_GetLineInline(nZoo);
        REQUIRE(pLine != nullptr);
        CHECK((pLine->aFlagBytes[2] & Fog::BitBuffer::gadwBitMasks[6]) != 0);
    }
    CHECK(HasSpecial(p->Drain(), (uint16_t)nZoo));
    A5Q6::InitFuncZoo(&tInit);
    CHECK(pBlock->nZooMonsterId == nZoo);
    *Q::GetQuestControlSeed(pGame) = tSeed;

    // Tyrael (0x209) appears in neutral mode about 5 tiles up-left of the unit.
    const std::vector<uint32_t> aMonsters = D2GamePlayersTest::UnitGuids(pGame, UNIT_MONSTER);
    A5Q6::SpawnTyrael(pGame, D2Common::Units::UnitGetRoom(p->pUnit), p->pUnit);
    std::vector<UNIT *> aNew = NewUnits(pGame, UNIT_MONSTER, aMonsters);
    bool bTyrael = false;
    for (UNIT * pMonster : aNew) {
        bTyrael = bTyrael || UnitGetClass(pMonster) == kTyrael;
    }
    CHECK(bTyrael);
}
