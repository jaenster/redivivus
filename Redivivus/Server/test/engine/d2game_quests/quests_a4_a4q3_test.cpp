// Redivivus' own code, not recovered from any Blizzard binary.
//
// A4Q3 Hell's Forge (Source/D2Game/Quests/A4Q3.cpp): Cain's lines, the forge object's init and
// operate (soulstone, three hammer strikes, the smash), the gem and rune drop timer and the per-player
// callbacks, with players in the Pandemonium Fortress. Expected values are the branches of the 1.14d
// functions, the gossip table (D2Game.cpp A4Q3::aNpcGossipData) and the item codes in the code
// ('mss ' Mephisto's Soulstone, 'hfh ' Hellforge Hammer, the gem and rune tables of
// TimerCallbackDropForgeRunes).
#include "Redivivus/Server/test/engine/d2game_quests/quests_a4_fixture.h"

#include "Source/D2Game/Quests/A4Q3.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Game/Game/Event.h"

using namespace d2game_quests_a4;
using D2GamePlayersQuestTest::GossipStrings;
using D2GamePlayersQuestTest::MakeArg;
using D2GamePlayersQuestTest::Quest;
using D2GamePlayersQuestTest::QuestScope;

namespace {

namespace A4Q3 = D2Game::Quests::QUESTS::A4Q3;
namespace Event = D2Game::GAME::Event;
constexpr int16_t kCain = 0xf6;              // cain4
constexpr uint32_t kSoulstone = 0x2073736d;  // 'mss '
constexpr uint32_t kHammer = 0x20686668;     // 'hfh '

void ClearForge(D2BitBufferStrc * pRecord) {
    for (int e = 0; e < 16; e++) {
        Unset(pRecord, QUEST_HellsForge, (eD2QuestState)e);
    }
}

UNIT * GiveSoulstone(::SGAMEDATA * pGame, UNIT * pPlayer) {
    return Q::ItemRewardItemInInventory(pGame, pPlayer, (int32_t)kSoulstone, 0, QUALITY_NORMAL, 0);
}

// The Hellforge object: the objects.txt row whose operate function is 49 (OperateFuncHellforgeSmash,
// ObjectsMode.cpp table) and init function 48 (InitFuncHellForge).
int ForgeClass() {
    for (int i = 0; i < 600; i++) {
        D2ObjectsTxt * p = D2Common::DATATBLS::ObjectTbls::ObjectsGetLine(i);
        if (p && p->bOperateFunction == 49 && p->bInitFunction == 48) {
            return i;
        }
    }
    return -1;
}

D2ObjectOperateFnArg Operate(::SGAMEDATA * pGame, UNIT * pForge, UNIT * pAttacker) {
    D2ObjectOperateFnArg t;
    memset(&t, 0, sizeof(t));
    t.sArg.pGame = pGame;
    t.sArg.hObject = pForge;
    t.hPlayer = pAttacker;
    t.nObjectClassId = pForge ? (int)UnitGetClass(pForge) : -1;
    return t;
}

std::vector<uint32_t> GroundCodes(UnitScope & tUnits) {
    std::vector<uint32_t> a;
    for (UNIT * p : tUnits.Added(UNIT_ITEM)) {
        if (D2Common::Units::UnitGetRoom(p)) {
            a.push_back(D2Common::ITEMS::Items::GetItemsTxtCode(p));
        }
    }
    return a;
}

bool In(uint32_t n, const uint32_t * a, int nCount) {
    for (int i = 0; i < nCount; i++) {
        if (a[i] == n) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("quests: A4Q3 InitData wires the Hell's Forge slot") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    D2QuestDataStrc tQuest;
    memset(&tQuest, 0, sizeof(tQuest));
    tQuest.pGame = pGame;
    tQuest.nStateFlag = 3;
    A4Q3::InitData(&tQuest);
    CHECK(tQuest.bIsActive == 1);
    CHECK(tQuest.nStateFlag == 0);
    CHECK(tQuest.nQuestIdReal == QUEST_HellsForge);
    CHECK(tQuest.nInitNo == 4);
    CHECK(tQuest.pStatusFilter == nullptr);
    CHECK(tQuest.pActiveFilter == A4Q3::ActiveFilter);
    CHECK(tQuest.pSequence == A4Q3::SequenceFilter);
    // Printed QUEST_AbleGoToAct4 (23) is consumed as the internal slot 23, Terror's End.
    CHECK((int)tQuest.nSequenceQuestId == (int)QUESTINT_TerrorsEnd);
    CHECK(tQuest.sStateFunctions.pCallback[4] == A4Q3::ItemPickedUpCallback);
    CHECK(tQuest.sStateFunctions.pCallback[8] == A4Q3::MonsterKilledCallback);
    CHECK(tQuest.sStateFunctions.pCallback[QUESTCALLBACK_PLAYERDROPPEDWITHQUESTITEM] == A4Q3::DecrementHellforgeWeaponCount);
    CHECK(tQuest.sStateFunctions.pCallback[QUESTCALLBACK_PLAYERJOINEDGAME] == A4Q3::CheckIfGotHammerCallback);
    REQUIRE(tQuest.pQuestSpecificData.pA4Q3 != nullptr);
    CHECK(tQuest.pQuestSpecificData.pA4Q3->nHammerStrikeCount == 0);
    CHECK(GossipStrings(&tQuest, 0, kCain) == std::vector<int>{0x2a6});
    CHECK(GossipStrings(&tQuest, 2, kCain) == std::vector<int>{0x2a8});
    A4Q3::Unknown1(pGame, 1);
}

TEST_CASE("quests: A4Q3 Cain's lines accept the quest, hand over the soulstone and take the turn-in") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 4, "qa4HfCain");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_HellsForge);
    D2QuestDataStrc * pTerror = Quest(pGame, QUESTINT_TerrorsEnd);
    D2QuestDataA4Q3Strc * pBlock = pQuest->pQuestSpecificData.pA4Q3;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    UNIT * pCain = SpawnNear(pGame, tPlayer.pUnit, kCain);
    REQUIRE(pCain != nullptr);
    ClearForge(pRecord);
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    pQuest->sQuestGUID.nPlayerCount = 0;
    tPlayer.Drain();

    // Another npc: ignored.
    D2QuestArgStrc tOther = Message(pGame, tPlayer.pUnit, pCain, 0x16f, 0x2a6);
    A4Q3::ScrollMessageCallback(pQuest, &tOther);
    CHECK(pBlock->bForgeQuestAccepted == 0);
    // 0x2a6: accepted, state 2, gossip packet.
    D2QuestArgStrc tAccept = Message(pGame, tPlayer.pUnit, pCain, kCain, 0x2a6);
    A4Q3::ScrollMessageCallback(pQuest, &tAccept);
    CHECK(pBlock->bForgeQuestAccepted == 1);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(Contains(tPlayer.Drain(), TalkPacket(pCain)));
    // 0x2a7: ItemRewardItemInInventory puts Mephisto's Soulstone into the inventory; bGotHammer; a
    // state below 2 is raised to 2.
    pBlock->bForgeQuestAccepted = 0;
    pQuest->nStateFlag = 1;
    CHECK(D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, kSoulstone) == nullptr);
    D2QuestArgStrc tGive = Message(pGame, tPlayer.pUnit, pCain, kCain, 0x2a7);
    A4Q3::ScrollMessageCallback(pQuest, &tGive);
    CHECK(D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, kSoulstone) != nullptr);
    CHECK(pBlock->bForgeQuestAccepted == 1);
    CHECK(pBlock->bGotHammer == 1);
    CHECK(pQuest->nStateFlag == 2);
    // At state 3 it stays 3.
    pQuest->nStateFlag = 3;
    A4Q3::ScrollMessageCallback(pQuest, &tGive);
    CHECK(pQuest->nStateFlag == 3);
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, kSoulstone);
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, kSoulstone);

    // 0x2a8 without RewardAwaits: nothing.
    D2QuestArgStrc tTurnIn = Message(pGame, tPlayer.pUnit, pCain, kCain, 0x2a8);
    pQuest->nStateFlag = 4;
    A4Q3::ScrollMessageCallback(pQuest, &tTurnIn);
    CHECK_FALSE(Has(pRecord, QUEST_HellsForge, QUESTSTATE_Completed));
    // RewardAwaits + JustCompleted: journal 0xd, state 5, the sequence filter chains to Terror's End
    // (introduced at 0 -> 1); Completed, RewardAwaits cleared, the player listed.
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_JustCompleted);
    pTerror->nStateFlag = 0;
    pTerror->bIsNotIntroduction = 1;
    pQuest->nStateFlagPrev = 0;
    A4Q3::ScrollMessageCallback(pQuest, &tTurnIn);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pTerror->nStateFlag == 1);
    CHECK(Has(pRecord, QUEST_HellsForge, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits));
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    // RewardAwaits again at state 5: finished without the finalize block.
    pQuest->nStateFlagPrev = 1;
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);
    A4Q3::ScrollMessageCallback(pQuest, &tTurnIn);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK_FALSE(Has(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits));
    // PlayerLeavesGameCallback drops the player from the list.
    D2QuestArgStrc tLeave = MakeArg(pGame, 10, tPlayer.pUnit, nullptr);
    A4Q3::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
}

TEST_CASE("quests: A4Q3 closing Cain's dialog broadcasts journal 1 or 4 and syncs the steps") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 4, "qa4HfClose");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_HellsForge);
    D2QuestDataA4Q3Strc * pBlock = pQuest->pQuestSpecificData.pA4Q3;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    UNIT * pCain = SpawnNear(pGame, tPlayer.pUnit, kCain);
    REQUIRE(pCain != nullptr);
    ClearForge(pRecord);
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->nStateFlag = 2;

    D2QuestArgStrc tClose = MakeArg(pGame, 2, tPlayer.pUnit, pCain);
    D2QuestArgStrc tSelf = MakeArg(pGame, 2, tPlayer.pUnit, tPlayer.pUnit);
    // Not accepted, or another target: nothing.
    pQuest->nStateFlagPrev = 0;
    A4Q3::NpcDeactivateCallback(pQuest, &tClose);
    pBlock->bForgeQuestAccepted = 1;
    A4Q3::NpcDeactivateCallback(pQuest, &tSelf);
    CHECK(pQuest->nStateFlagPrev == 0);
    // Accepted without the stone: journal 1, latch cleared, slot 2 unhooked; state 2 without the hammer
    // flag writes Step0x02.
    pQuest->sStateFunctions.pCallback[2] = A4Q3::NpcDeactivateCallback;
    A4Q3::NpcDeactivateCallback(pQuest, &tClose);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bForgeQuestAccepted == 0);
    CHECK(pQuest->sStateFunctions.pCallback[2] == nullptr);
    CHECK(Has(pRecord, QUEST_HellsForge, QUESTSTATE_Step0x02));
    // With it: journal 4 and Step0x05.
    pBlock->bForgeQuestAccepted = 1;
    pBlock->bGotHammer = 1;
    A4Q3::NpcDeactivateCallback(pQuest, &tClose);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(Has(pRecord, QUEST_HellsForge, QUESTSTATE_Step0x05));

    // PlayerUpdateForgeState: state 3 -> Step0x03; RewardAwaits or Completed -> nothing.
    ClearForge(pRecord);
    pQuest->nStateFlag = 3;
    A4Q3::PlayerUpdateForgeState(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_HellsForge, QUESTSTATE_Step0x03));
    ClearForge(pRecord);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);
    A4Q3::PlayerUpdateForgeState(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_HellsForge, QUESTSTATE_Step0x03));
    ClearForge(pRecord);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_Completed);
    A4Q3::PlayerUpdateForgeState(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_HellsForge, QUESTSTATE_Step0x03));
    ClearForge(pRecord);
    pQuest->nStateFlag = 1;
    A4Q3::PlayerUpdateForgeState(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_HellsForge, QUESTSTATE_Step0x02));

    // ChangedLevelCallback: from 103 at state 2 -> state 3 and Step0x03; not from 103, not at state 2,
    // or with RewardAwaits / Completed -> no change.
    D2QuestArgStrc tLeave = Level(pGame, tPlayer.pUnit, 0x67, 104);
    D2QuestArgStrc tOther = Level(pGame, tPlayer.pUnit, 104, 105);
    pQuest->nStateFlag = 2;
    A4Q3::ChangedLevelCallback(pQuest, &tOther);
    CHECK(pQuest->nStateFlag == 2);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);
    A4Q3::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    ClearForge(pRecord);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_Completed);
    A4Q3::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    ClearForge(pRecord);
    A4Q3::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(Has(pRecord, QUEST_HellsForge, QUESTSTATE_Step0x03));
    pQuest->nStateFlag = 1;
    A4Q3::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 1);
}

TEST_CASE("quests: A4Q3 Cain's gossip follows the stage, the soulstone and the reward") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 4, "qa4HfGossip");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_HellsForge);
    D2QuestDataA4Q3Strc * pBlock = pQuest->pQuestSpecificData.pA4Q3;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    UNIT * pCain = SpawnNear(pGame, tPlayer.pUnit, kCain);
    REQUIRE(pCain != nullptr);
    ClearForge(pRecord);
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->sQuestGUID.nPlayerCount = 0;
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlagPrev = 0;
    auto Says = [&]() { return Gossip(A4Q3::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, pCain); };

    // State 0: silent. State 1 without the stone or flag: row 1 (0x2a7).
    pQuest->nStateFlag = 0;
    CHECK(Says().empty());
    pQuest->nStateFlag = 1;
    CHECK(Says() == std::vector<int>{0x2a7});
    // The flag or journal >= 3 silences row 1.
    pBlock->bGotHammer = 1;
    CHECK(Says().empty());
    pBlock->bGotHammer = 0;
    pQuest->nStateFlagPrev = 3;
    CHECK(Says().empty());
    pQuest->nStateFlagPrev = 0;
    // State 2: row 1 under the same conditions; journal 3 or the flag silence it.
    pQuest->nStateFlag = 2;
    CHECK(Says() == std::vector<int>{0x2a7});
    pQuest->nStateFlagPrev = 3;
    CHECK(Says().empty());
    pQuest->nStateFlagPrev = 0;
    pBlock->bGotHammer = 1;
    CHECK(Says().empty());
    pBlock->bGotHammer = 0;
    // Carrying the soulstone: state 1 -> row 0 (0x2a6); state 2 -> silent.
    REQUIRE(GiveSoulstone(pGame, tPlayer.pUnit) != nullptr);
    CHECK(Says().empty());
    pQuest->nStateFlag = 1;
    CHECK(Says() == std::vector<int>{0x2a6});
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, kSoulstone);
    // State 4 needs JustCompleted (then row 1).
    pQuest->nStateFlag = 4;
    CHECK(Says().empty());
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_JustCompleted);
    CHECK(Says() == std::vector<int>{0x2a7});
    // Not introduced: silent; Completed: silent.
    pQuest->nStateFlag = 1;
    pQuest->bIsNotIntroduction = 0;
    CHECK(Says().empty());
    pQuest->bIsNotIntroduction = 1;
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_Completed);
    CHECK(Says().empty());
    // RewardAwaits: row 2 (0x2a8); a participant: row 3 (0x2a8).
    ClearForge(pRecord);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);
    CHECK(Says() == std::vector<int>{0x2a8});
    Unset(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    CHECK(Says() == std::vector<int>{0x2a8});
    pQuest->sQuestGUID.nPlayerCount = 0;

    // ActiveFilter: Cain at state 1, introduced, no flag, not done.
    pQuest->nStateFlag = 1;
    CHECK(A4Q3::ActiveFilter(pQuest, kCain, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A4Q3::ActiveFilter(pQuest, 0x16f, tPlayer.pUnit, pRecord, nullptr));
    pBlock->bGotHammer = 1;
    CHECK_FALSE(A4Q3::ActiveFilter(pQuest, kCain, tPlayer.pUnit, pRecord, nullptr));
    pBlock->bGotHammer = 0;
    pQuest->nStateFlag = 2;
    CHECK_FALSE(A4Q3::ActiveFilter(pQuest, kCain, tPlayer.pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 1;
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);
    CHECK_FALSE(A4Q3::ActiveFilter(pQuest, kCain, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_Completed);
    CHECK_FALSE(A4Q3::ActiveFilter(pQuest, kCain, tPlayer.pUnit, pRecord, nullptr));
}

TEST_CASE("quests: A4Q3 the sequence filter, the pickup bump and the rejoin restore") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 4, "qa4HfSeq");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_HellsForge);
    D2QuestDataStrc * pTerror = Quest(pGame, QUESTINT_TerrorsEnd);
    D2QuestDataA4Q3Strc * pBlock = pQuest->pQuestSpecificData.pA4Q3;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    ClearForge(pRecord);
    memset(pBlock, 0, sizeof(*pBlock));

    // SequenceFilter: introduced at 0 -> 1, true; mid-quest -> true; at 5 -> Terror's End's filter.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    CHECK(A4Q3::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);
    pQuest->nStateFlag = 3;
    CHECK(A4Q3::SequenceFilter(pQuest));
    pQuest->nStateFlag = 5;
    pTerror->bIsNotIntroduction = 1;
    pTerror->nStateFlag = 0;
    CHECK(A4Q3::SequenceFilter(pQuest));
    CHECK(pTerror->nStateFlag == 1);
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 0;
    pTerror->nStateFlag = 0;
    A4Q3::SequenceFilter(pQuest);
    CHECK(pTerror->nStateFlag == 1);
    CHECK(pQuest->nStateFlag == 0);

    // ItemPickedUpCallback: introduced, journal not 0xd, state 0, not done -> state 1.
    D2QuestArgStrc tPick = MakeArg(pGame, 4, tPlayer.pUnit, nullptr);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlagPrev = 0;
    A4Q3::ItemPickedUpCallback(pQuest, &tPick);
    CHECK(pQuest->nStateFlag == 1);
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0xd;
    A4Q3::ItemPickedUpCallback(pQuest, &tPick);
    CHECK(pQuest->nStateFlag == 0);
    pQuest->nStateFlagPrev = 0;
    const eD2QuestState aDone[3] = {QUESTSTATE_Completed, QUESTSTATE_JustCompleted, QUESTSTATE_RewardAwaits};
    for (eD2QuestState e : aDone) {
        ClearForge(pRecord);
        Set(pRecord, QUEST_HellsForge, e);
        A4Q3::ItemPickedUpCallback(pQuest, &tPick);
        CHECK(pQuest->nStateFlag == 0);
    }
    ClearForge(pRecord);

    // PlayerStartedGameCallback: Completed / FinishedInPreviousGame -> untouched; no soulstone ->
    // state 1; with it: Step0x05 -> flag, journal 4, state 2; Step0x03 -> 1/3; Step0x02 -> 1/2.
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, tPlayer.pUnit, nullptr);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_Completed);
    pQuest->nStateFlag = 7;
    A4Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 7);
    ClearForge(pRecord);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_FinishedInPreviousGame);
    A4Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 7);
    ClearForge(pRecord);
    A4Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 1);
    REQUIRE(GiveSoulstone(pGame, tPlayer.pUnit) != nullptr);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_Step0x05);
    A4Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->bGotHammer == 1);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(pQuest->nStateFlag == 2);
    ClearForge(pRecord);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_Step0x03);
    A4Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pQuest->nStateFlag == 3);
    ClearForge(pRecord);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_Step0x02);
    A4Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    ClearForge(pRecord);
    pQuest->nStateFlag = 6;
    A4Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 6);
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, kSoulstone);
}

TEST_CASE("quests: A4Q3 the hammer drops from its monster and the counters follow it") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 4, "qa4HfHammer");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_HellsForge);
    D2QuestDataA4Q3Strc * pBlock = pQuest->pQuestSpecificData.pA4Q3;
    memset(pBlock, 0, sizeof(*pBlock));
    UNIT * pMonster = SpawnNear(pGame, tPlayer.pUnit, kCain);
    REQUIRE(pMonster != nullptr);

    // MonsterKilledCallback: not introduced -> nothing; introduced -> 'hfh ' on the ground, count 1.
    D2QuestArgStrc tKill = MakeArg(pGame, 8, tPlayer.pUnit, pMonster);
    pQuest->bIsNotIntroduction = 0;
    A4Q3::MonsterKilledCallback(pQuest, &tKill);
    CHECK(tUnits.GroundItemsAdded() == 0);
    pQuest->bIsNotIntroduction = 1;
    A4Q3::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->nHammerDropCount == 1);
    CHECK(GroundCodes(tUnits) == std::vector<uint32_t>{kHammer});

    // DecrementHellforgeWeaponCount: only for a hammer.
    UNIT * pHammer = tUnits.Added(UNIT_ITEM)[0];
    D2QuestArgStrc tDrop = MakeArg(pGame, 9, tPlayer.pUnit, pHammer);
    A4Q3::DecrementHellforgeWeaponCount(pQuest, &tDrop);
    CHECK(pBlock->nHammerDropCount == 0);
    D2QuestArgStrc tNot = MakeArg(pGame, 9, tPlayer.pUnit, nullptr);
    pBlock->nHammerDropCount = 5;
    UNIT * pStone = GiveSoulstone(pGame, tPlayer.pUnit);
    REQUIRE(pStone != nullptr);
    tNot.pTarget = pStone;
    A4Q3::DecrementHellforgeWeaponCount(pQuest, &tNot);
    CHECK(pBlock->nHammerDropCount == 5);
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, kSoulstone);

    // CheckIfGotHammerCallback and PlayerStartedGameCallback count a carried hammer.
    D2QuestArgStrc tAdd = MakeArg(pGame, 0xe, tPlayer.pUnit, nullptr);
    A4Q3::CheckIfGotHammerCallback(pQuest, &tAdd);
    CHECK(pBlock->nHammerDropCount == 5);
    REQUIRE(Q::ItemRewardItemInInventory(pGame, tPlayer.pUnit, (int32_t)kHammer, 0, QUALITY_NORMAL, 0) != nullptr);
    A4Q3::CheckIfGotHammerCallback(pQuest, &tAdd);
    CHECK(pBlock->nHammerDropCount == 6);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    ClearForge(pRecord);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_Completed);
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, tPlayer.pUnit, nullptr);
    A4Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->nHammerDropCount == 7);
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, kHammer);
}

TEST_CASE("quests: A4Q3 the forge takes the soulstone and breaks on the third hammer strike") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 4, "qa4HfSmash");
    REQUIRE(tPlayer.Ok());
    ActPlayer tMate(3, 4, "qa4HfMate");
    REQUIRE(tMate.Ok());
    D2GamePlayersTest::TestPlayer tAway(5, "qa4HfAway");
    REQUIRE(tAway.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_HellsForge);
    D2QuestDataA4Q3Strc * pBlock = pQuest->pQuestSpecificData.pA4Q3;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2BitBufferStrc * pMate = tMate.Record();
    D2BitBufferStrc * pAway = Q::GetQuestBitBuffer(pGame, tAway.pUnit);
    ClearForge(pRecord);
    ClearForge(pMate);
    ClearForge(pAway);
    memset(pBlock, 0, sizeof(*pBlock));
    const int nForge = ForgeClass();
    REQUIRE(nForge >= 0);
    UNIT * pForge = ObjectNear(pGame, tPlayer.pUnit, nForge);
    REQUIRE(pForge != nullptr);

    // InitFuncHellForge: not introduced -> mode 3 (smashed look); introduced -> mode nForgeStage and,
    // with a journal outside {0xd, 2, 3}, journal 2.
    D2ObjectInitFnArg tInit;
    memset(&tInit, 0, sizeof(tInit));
    tInit.pGame = pGame;
    tInit.pObject = pForge;
    pQuest->bIsNotIntroduction = 0;
    A4Q3::InitFuncHellForge(&tInit);
    CHECK(UnitGetMode(pForge) == OBJECT_MODE_SPECIAL0);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlagPrev = 0;
    A4Q3::InitFuncHellForge(&tInit);
    CHECK(UnitGetMode(pForge) == OBJECT_MODE_NEUTRAL);
    CHECK(pQuest->nStateFlagPrev == 2);
    pQuest->nStateFlagPrev = 0xd;
    pBlock->nForgeStage = 2;
    A4Q3::InitFuncHellForge(&tInit);
    CHECK(UnitGetMode(pForge) == OBJECT_MODE_OPENED);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    D2Common::Units::ChangeAnimMode(pForge, OBJECT_MODE_NEUTRAL);
    pBlock->nForgeStage = 0;

    // Idle forge without the stone: the "can't" sound and state 0 -> 1.
    D2ObjectOperateFnArg tOp = Operate(pGame, pForge, tPlayer.pUnit);
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    CHECK(A4Q3::OperateFuncHellforgeSmash(&tOp) == 0);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(UnitGetMode(pForge) == OBJECT_MODE_NEUTRAL);
    // With the stone: mode 1, stage 2, journal 3, the stone consumed.
    REQUIRE(GiveSoulstone(pGame, tPlayer.pUnit) != nullptr);
    A4Q3::OperateFuncHellforgeSmash(&tOp);
    CHECK(UnitGetMode(pForge) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->nForgeStage == 2);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, kSoulstone) == nullptr);
    // Mode 1 (operating) is the default arm: nothing.
    A4Q3::OperateFuncHellforgeSmash(&tOp);
    CHECK(pBlock->nHammerStrikeCount == 0);

    // Mode 2 (opened) without a hammer: the sound only.
    D2Common::Units::ChangeAnimMode(pForge, OBJECT_MODE_OPENED);
    A4Q3::OperateFuncHellforgeSmash(&tOp);
    CHECK(pBlock->nHammerStrikeCount == 0);
    // A carried hammer that is not wielded: no strike.
    REQUIRE(Q::ItemRewardItemInInventory(pGame, tPlayer.pUnit, (int32_t)kHammer, 0, QUALITY_NORMAL, 0) != nullptr);
    A4Q3::OperateFuncHellforgeSmash(&tOp);
    CHECK(pBlock->nHammerStrikeCount == 0);
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, kHammer);
    // Wielded: strikes 1 and 2 count, the third smashes.
    EmptyHands(pGame, tPlayer.pUnit);
    REQUIRE(Wear(pGame, tPlayer.pUnit, "hfh", INVBODYLOC_RARM) != nullptr);
    REQUIRE(MakeParty(pGame, tPlayer.pUnit, tMate.pUnit));
    pQuest->nStateFlag = 3;
    A4Q3::OperateFuncHellforgeSmash(&tOp);
    A4Q3::OperateFuncHellforgeSmash(&tOp);
    CHECK(pBlock->nHammerStrikeCount == 2);
    CHECK(UnitGetMode(pForge) == OBJECT_MODE_OPENED);
    tPlayer.Drain();
    tAway.Drain();
    A4Q3::OperateFuncHellforgeSmash(&tOp);
    CHECK(pBlock->nHammerStrikeCount == 3);
    CHECK(UnitGetMode(pForge) == OBJECT_MODE_SPECIAL0);
    CHECK(pBlock->nForgeStage == 3);
    CHECK(D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, kHammer) == nullptr);
    CHECK(Has(pRecord, QUEST_HellsForge, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits));
    CHECK(pBlock->bSetupUpdateFlag == 1);
    CHECK(pBlock->bDropActive == 1);
    CHECK(pBlock->nGemQuality == 4);
    // The party member in Act IV is credited too and adds one drop per pass (1 + 1).
    CHECK(Has(pMate, QUEST_HellsForge, QUESTSTATE_JustCompleted));
    CHECK(Has(pMate, QUEST_HellsForge, QUESTSTATE_RewardAwaits));
    CHECK(pBlock->nItemsToDrop == 2);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    // The rune-drop event on the forge, everyone else locked out, event 0xe to all.
    CHECK(Event::GetTimerFrame(pGame, pForge, 7) > pGame->dwGameFrame);
    CHECK(Has(pAway, QUEST_HellsForge, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(Contains(tAway.Drain(), {0x5d, 0x18, 0x00, 0x0c}));
    CHECK(Contains(tPlayer.Drain(), {0x89, 0x0e}));
    Event::RemoveUnitTimersByType(pGame, pForge, 7, 0);
    Event::RemoveUnitTimersByType(pGame, pForge, 1, 0);
    // Done: the forge only plays the sound.
    pBlock->nHammerStrikeCount = 0;
    D2Common::Units::ChangeAnimMode(pForge, OBJECT_MODE_OPENED);
    A4Q3::OperateFuncHellforgeSmash(&tOp);
    CHECK(pBlock->nHammerStrikeCount == 0);
    Unset(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_Completed);
    A4Q3::OperateFuncHellforgeSmash(&tOp);
    CHECK(pBlock->nHammerStrikeCount == 0);
}

TEST_CASE("quests: A4Q3 the forge drops four passes of gems and then a rune") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 4, "qa4HfRunes");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_HellsForge);
    D2QuestDataA4Q3Strc * pBlock = pQuest->pQuestSpecificData.pA4Q3;
    memset(pBlock, 0, sizeof(*pBlock));
    const int nForge = ForgeClass();
    REQUIRE(nForge >= 0);
    UNIT * pForge = ObjectNear(pGame, tPlayer.pUnit, nForge);
    REQUIRE(pForge != nullptr);
    // The gem tables of TimerCallbackDropForgeRunes: chipped (quality 4), flawed (3 and 2), normal (1)
    // amethyst, ruby, sapphire, topaz, emerald, diamond, skull.
    const uint32_t aChipped[7] = {0x20767067, 0x20727067, 0x20627067, 0x20797067, 0x20677067, 0x20777067, 0x207a6b73};
    const uint32_t aFlawed[7] = {0x20767a67, 0x20726c67, 0x20626c67, 0x20796c67, 0x20676c67, 0x20776c67, 0x206c6b73};
    const uint32_t aNormal[7] = {0x20767367, 0x20727367, 0x20627367, 0x20797367, 0x20677367, 0x20777367, 0x20756b73};
    // Normal difficulty runes r01..r11.
    const uint32_t aRunes[11] = {0x20313072, 0x20323072, 0x20333072, 0x20343072, 0x20353072, 0x20363072,
                                 0x20373072, 0x20383072, 0x20393072, 0x20303172, 0x20313172};

    // Inactive: nothing; bSetupUpdateFlag alone sets mode Special2 (4).
    pBlock->bSetupUpdateFlag = 1;
    A4Q3::TimerCallbackDropForgeRunes(pQuest, pForge);
    CHECK(UnitGetMode(pForge) == OBJECT_MODE_SPECIAL1);
    CHECK(tUnits.GroundItemsAdded() == 0);
    // Out-of-table quality: returns before dropping.
    pBlock->bSetupUpdateFlag = 0;
    pBlock->bDropActive = 1;
    pBlock->nItemsToDrop = 1;
    pBlock->nGemQuality = 7;
    A4Q3::TimerCallbackDropForgeRunes(pQuest, pForge);
    CHECK(tUnits.GroundItemsAdded() == 0);
    CHECK(pBlock->nGemQuality == 7);

    pBlock->nGemQuality = 4;
    const uint32_t * aTables[4] = {aChipped, aFlawed, aFlawed, aNormal};
    for (int nPass = 0; nPass < 4; nPass++) {
        UnitScope tPass(pGame);
        Event::RemoveUnitTimersByType(pGame, pForge, 7, 0);
        A4Q3::TimerCallbackDropForgeRunes(pQuest, pForge);
        std::vector<uint32_t> aCodes = GroundCodes(tPass);
        CHECK(pBlock->nGemQuality == 3 - nPass);
        if (nPass < 3) {
            // One gem of this pass's table, and the next pass 20 frames on.
            REQUIRE(aCodes.size() == 1);
            CHECK(In(aCodes[0], aTables[nPass], 7));
            CHECK(Event::GetTimerFrame(pGame, pForge, 7) == pGame->dwGameFrame + 20);
            CHECK(pBlock->bDropActive == 1);
        } else {
            // The last pass: one normal gem and, in an expansion game, one normal-difficulty rune; done.
            REQUIRE(aCodes.size() == 2);
            CHECK(In(aCodes[0], aNormal, 7) != In(aCodes[1], aNormal, 7));
            CHECK((In(aCodes[0], aRunes, 11) || In(aCodes[1], aRunes, 11)));
            CHECK(pBlock->bDropActive == 0);
            CHECK(Event::GetTimerFrame(pGame, pForge, 7) == 0);
        }
    }
    Event::RemoveUnitTimersByType(pGame, pForge, 7, 0);
}

TEST_CASE("quests: A4Q3 per-player completion, lockout and the completion notice") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 4, "qa4HfParty");
    REQUIRE(tPlayer.Ok());
    D2GamePlayersTest::TestPlayer tAway(5, "qa4HfFar");
    REQUIRE(tAway.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_HellsForge);
    D2QuestDataA4Q3Strc * pBlock = pQuest->pQuestSpecificData.pA4Q3;
    memset(pBlock, 0, sizeof(*pBlock));
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2BitBufferStrc * pAway = Q::GetQuestBitBuffer(pGame, tAway.pUnit);
    ClearForge(pRecord);
    ClearForge(pAway);

    // PlayerCompleteForgeInAct4: Act I -> nothing; Act IV -> both quest items taken, credited, one
    // drop more; Completed or RewardAwaits -> skipped.
    A4Q3::PlayerCompleteForgeInAct4(pGame, tAway.pUnit, nullptr);
    CHECK_FALSE(Has(pAway, QUEST_HellsForge, QUESTSTATE_JustCompleted));
    REQUIRE(GiveSoulstone(pGame, tPlayer.pUnit) != nullptr);
    REQUIRE(Q::ItemRewardItemInInventory(pGame, tPlayer.pUnit, (int32_t)kHammer, 0, QUALITY_NORMAL, 0) != nullptr);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_Step0x03);
    A4Q3::PlayerCompleteForgeInAct4(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_HellsForge, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Has(pRecord, QUEST_HellsForge, QUESTSTATE_Step0x03));
    CHECK(D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, kSoulstone) == nullptr);
    CHECK(D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, kHammer) == nullptr);
    CHECK(pBlock->nItemsToDrop == 1);
    A4Q3::PlayerCompleteForgeInAct4(pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nItemsToDrop == 1);
    ClearForge(pRecord);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_Completed);
    A4Q3::PlayerCompleteForgeInAct4(pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nItemsToDrop == 1);

    // PartyMemberSetCannotComplete: skips Completed / RewardAwaits; marks a clean record + 0x5d.
    A4Q3::PartyMemberSetCannotComplete(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_HellsForge, QUESTSTATE_CannotCompleteQuestInGame));
    ClearForge(pRecord);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);
    A4Q3::PartyMemberSetCannotComplete(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_HellsForge, QUESTSTATE_CannotCompleteQuestInGame));
    ClearForge(pRecord);
    tPlayer.Drain();
    A4Q3::PartyMemberSetCannotComplete(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_HellsForge, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x18, 0x00, 0x0c}));

    // PlayerNotifyCompletedForge: done earlier and not Just/Cannot -> nothing; otherwise 0x5d 0x18.
    ClearForge(pRecord);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_FinishedInPreviousGame);
    CHECK(A4Q3::PlayerNotifyCompletedForge(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Contains(tPlayer.Drain(), {0x5d, 0x18}));
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_Completed);
    A4Q3::PlayerNotifyCompletedForge(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Contains(tPlayer.Drain(), {0x5d, 0x18}));
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_CannotCompleteQuestInGame);
    A4Q3::PlayerNotifyCompletedForge(pGame, tPlayer.pUnit, nullptr);
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x18}));
    Unset(pRecord, QUEST_HellsForge, QUESTSTATE_CannotCompleteQuestInGame);
    Set(pRecord, QUEST_HellsForge, QUESTSTATE_JustCompleted);
    A4Q3::PlayerNotifyCompletedForge(pGame, tPlayer.pUnit, nullptr);
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x18}));
    ClearForge(pRecord);
    A4Q3::PlayerNotifyCompletedForge(pGame, tPlayer.pUnit, nullptr);
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x18}));
}
