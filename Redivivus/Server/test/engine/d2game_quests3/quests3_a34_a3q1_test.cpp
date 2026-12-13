// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q1 Lam Esen's Tome branches the Act III quest cases leave out: Hratli's end init finding him alive
// and handing him the preset map AI, InitHratliMapAi, Alkor's other messages, the hand-in without the
// tome, the dropped/joined callbacks, the party tome check of the status filter and the sequence
// filter's dead end. Expected values are the branches of the 1.14d functions (A3Q1.cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a4_fixture.h"

#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/D2Game.h"
#include "Source/D2Game/Quests/A3Q1.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q1 = D2Game::Quests::QUESTS::A3Q1;

D2QuestDataStrc * LamEsen(TestPlayer & tPlayer) {
    return Quest(tPlayer.pGame, QUESTINT_LamEsensTome);
}

bool InList(const D2QuestDataStrc * pQuest, int32_t nGuid) {
    for (int i = 0; i < (int)pQuest->sQuestGUID.nPlayerCount; i++) {
        if (pQuest->sQuestGUID.aPlayerGUID[i] == nGuid) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("quests: A3Q1 Hratli's end init finds him alive and the map AI goes to him once") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Hratli");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataA3Q0Strc * pBlock = Quest(pGame, QUESTINT_SpokeToHratli)->pQuestSpecificData.pA3Q0;
    memset(pBlock, 0, sizeof(*pBlock));
    D2ObjectInitFnArg tInit = MakeInitArg(tPlayer, nullptr);
    Q::SetQuestRecordState(pGame, QUEST_SpokeToHratli, QUESTSTATE_JustCompleted);

    // spawned and still alive: only bHasHratliCoords, no new Hratli
    {
        ScopedNpc tHratli(tPlayer, kHratli);
        REQUIRE(tHratli.Get());
        pBlock->bHratliSpawned = 1;
        pBlock->nHratliGUID = (int32_t)UnitGetId(tHratli.Get());
        A3Q1::InitFuncHratliEnd(&tInit);
        CHECK(bool(pBlock->bHasHratliCoords));
        CHECK_FALSE(bool(pBlock->bHratliMapAiSet));
        CHECK(pBlock->nHratliGUID == (int32_t)UnitGetId(tHratli.Get()));
        int32_t aCoords[2] = {0, 0};
        CHECK(A3Q1::GetHratliCoords(pGame, aCoords) == 1);
        CHECK(aCoords[0] == tInit.nX);
        CHECK(aCoords[1] == tInit.nY);
    }

    // not spawned, a preset map waiting: Hratli (0xfd) spawned and TransferMapAI moves the map to him
    D2PathPosStrc tPos;
    memset(&tPos, 0, sizeof(tPos));
    D2MapAIStrc tMap;
    tMap.nSize = 1;
    tMap.pPosition = &tPos;
    memset(pBlock, 0, sizeof(*pBlock));
    pBlock->pDrlgMap = &tMap;
    A3Q1::InitFuncHratliEnd(&tInit);
    REQUIRE(bool(pBlock->bHratliMapAiSet));
    D2UnitStrc * pHratli = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, (uint32_t)pBlock->nHratliGUID);
    REQUIRE(pHratli);
    CHECK(UnitGetClass(pHratli) == kHratli);
    CHECK((pHratli->eUnitFlags & (UNITFLAG_ISRESURRECT | UNITFLAG_ISINIT)) == (UNITFLAG_ISRESURRECT | UNITFLAG_ISINIT));
    D2MapAIStrc ** ppMapAi = D2Game::Ai::AiGeneral::GetMonsterMapAi(pHratli);
    CHECK(*ppMapAi == &tMap);
    CHECK(pBlock->pDrlgMap == nullptr);
    CHECK(bool(pBlock->bDrlgMapTaken));
    *ppMapAi = nullptr;  // the map is ours, not the pool's

    // InitHratliMapAi: stores the map; with the map-AI flag and Hratli alive it moves it to him
    D2MapAIStrc tMap2;
    tMap2.nSize = 1;
    tMap2.pPosition = &tPos;
    pBlock->bDrlgMapTaken = 0;
    pBlock->bHratliMapAiSet = 0;
    A3Q1::InitHratliMapAi(pGame, &tMap2);
    CHECK(pBlock->pDrlgMap == &tMap2);
    CHECK(*ppMapAi == nullptr);
    pBlock->bHratliMapAiSet = 1;
    A3Q1::InitHratliMapAi(pGame, &tMap2);
    CHECK(*ppMapAi == &tMap2);
    CHECK(pBlock->pDrlgMap == nullptr);
    CHECK(bool(pBlock->bDrlgMapTaken));
    *ppMapAi = nullptr;
    FreeSpawned(pGame, pHratli);
}

TEST_CASE("quests: A3Q1 Alkor's other messages and a hand-in without the tome") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Alkor");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = LamEsen(tPlayer);
    D2QuestDataA3Q1Strc * pBlock = pQuest->pQuestSpecificData.pA3Q1;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearSlot(pRecord, QUEST_LamEsensTome);
    ScopedNpc tAlkor(tPlayer, kAlkor);
    REQUIRE(tAlkor.Get());

    // a message other than 0x225 / 0x234: nothing
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tArg = MakeMessageArg(pGame, tPlayer.pUnit, kAlkor, 0x226);
    tArg.pTarget = tAlkor.Get();
    A3Q1::ScrollMessageCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->nStateFlagPrev == 0);

    // 0x234 without the tome and bCanComplete clear: journal 0xd, the player listed, no JustCompleted
    pBlock->bCanComplete = 0;
    pBlock->bTomePickedUp = 0;
    tArg.sQuestArgs.sNpcMessage.nMessageIndex = 0x234;
    A3Q1::ScrollMessageCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(InList(pQuest, (int32_t)UnitGetId(tPlayer.pUnit)));
    CHECK(pBlock->bTomePickedUp == 0);
    CHECK(pQuest->nStateFlag == 1);

    // JustCompleted on the player and live state already 5: game record gets JustCompleted, state stays
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_JustCompleted);
    D2Common::QuestRecord::UnsetQuestState(pGame->pQuestControl->pQuestFlags, QUEST_LamEsensTome, QUESTSTATE_JustCompleted);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 5;
    A3Q1::ScrollMessageCallback(pQuest, &tArg);
    CHECK(GameFlag(pGame, QUEST_LamEsensTome, QUESTSTATE_JustCompleted));
    CHECK(pQuest->nStateFlag == 5);

    // the hand-in sound handler: Alkor but no tome picked up -> nothing
    pBlock->bTomePickedUp = 0;
    pQuest->nStateFlag = 1;
    D2QuestArgStrc tDeact = MakeArg(pGame, 2, tPlayer.pUnit, tAlkor.Get());
    A3Q1::StateHandlerPlayTomeHandInSound(pQuest, &tDeact);
    CHECK(pQuest->nStateFlag == 1);

    // gossip with no npc: class -1 matches no row
    ClearSlot(pRecord, QUEST_LamEsensTome);
    CHECK(Gossip(A3Q1::NpcActivateCallback, pQuest, tPlayer, nullptr).empty());
}

TEST_CASE("quests: A3Q1 drop, join, completion and sequence guards") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34LamMisc");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = LamEsen(tPlayer);
    D2QuestDataA3Q1Strc * pBlock = pQuest->pQuestSpecificData.pA3Q1;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearSlot(pRecord, QUEST_LamEsensTome);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);

    // ItemDropped while not live: the player leaves the tome list, the state stays
    Q::AddPlayerToList(&pBlock->sQuestGUID, nGuid);
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 4;
    D2QuestArgStrc tArg = MakeArg(pGame, 5, tPlayer.pUnit, nullptr);
    A3Q1::ItemDroppedCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 4);
    bool bListed = false;
    for (int i = 0; i < (int)pBlock->sQuestGUID.nPlayerCount; i++) {
        bListed = bListed || pBlock->sQuestGUID.aPlayerGUID[i] == nGuid;
    }
    CHECK_FALSE(bListed);

    // joined with the tome, but nobody left: the counter only
    REQUIRE(GiveQuestItem(tPlayer, kTome));
    pQuest->bIsNotIntroduction = 1;
    pBlock->nPlayersInArea = 0;
    pBlock->bAllPlayersLeft = 0;
    pQuest->nStateFlagPrev = 3;
    D2QuestArgStrc tJoin = MakeArg(pGame, 14, tPlayer.pUnit, nullptr);
    A3Q1::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pBlock->nPlayersInArea == 1);
    CHECK(pQuest->nStateFlagPrev == 3);
    TakeQuestItem(tPlayer, kTome);

    // CompleteQuestStates: the reward still awaiting -> no JustCompleted
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_RewardAwaits);
    CHECK(A3Q1::CompleteQuestStates(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_LamEsensTome, QUESTSTATE_JustCompleted));
    CHECK_FALSE(Has(pRecord, QUEST_LamEsensTome, QUESTSTATE_Completed));

    // SequenceFilter: finished, but no quest at nSequenceQuestId -> false
    pQuest->nStateFlag = 5;
    pQuest->nSequenceQuestId = (eD2Quests)77;
    CHECK_FALSE(A3Q1::SequenceFilter(pQuest));
}

TEST_CASE("quests: A3Q1 the status filter shows 2 when a party member carries the tome") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "q3a34LamPa");
    REQUIRE(tA.Ok());
    TestPlayer tB(2, "q3a34LamPb", tA);
    REQUIRE(tB.Ok());
    QuestScope tScope(tA.pGame);
    ::SGAMEDATA * pGame = tA.pGame;
    REQUIRE(d2game_quests_a4::MakeParty(pGame, tA.pUnit, tB.pUnit));
    D2QuestDataStrc * pQuest = LamEsen(tA);
    D2QuestDataA3Q1Strc * pBlock = pQuest->pQuestSpecificData.pA3Q1;
    D2BitBufferStrc * pRecord = Record(tA);
    ClearSlot(pRecord, QUEST_LamEsensTome);
    Set(pRecord, QUEST_AbleGoToAct3, QUESTSTATE_Completed);

    REQUIRE(GiveQuestItem(tB, kTome));
    BYTE nCode = 0x55;
    CHECK(A3Q1::StatusFilter(pQuest, tA.pUnit, nullptr, pRecord, &nCode));
    // CheckPlayerHasTome over the party found B's tome
    CHECK(nCode == 2);
    CHECK(pBlock->nPlayersWithTome);
    TakeQuestItem(tB, kTome);

    // nobody holds it: the flag is cleared and the live stage decides (state <= 3, no notice: 1)
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 2;
    pBlock->bNotifiedPlayers = 0;
    CHECK(A3Q1::StatusFilter(pQuest, tA.pUnit, nullptr, pRecord, &nCode));
    CHECK_FALSE(pBlock->nPlayersWithTome);
    CHECK(nCode == 1);
}
