// Redivivus' own code, not recovered from any Blizzard binary.
//
// The quest dispatchers of QUESTS.cpp (OnPlayerEnteredArea, OnNpcInteraction, OnNpcGossip,
// NpcWantsInteract, SendQuestUpdateToPlayer, GetQuestLogDisplayState) driven with a player in the
// shared game. Expected values are the branches of the 1.14d dispatchers and of the callbacks they
// reach.
#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"

#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Headers/D2OriginalLimits.h"

using namespace D2GamePlayersQuestTest;
using D2GamePlayersTest::TestPlayer;

namespace {

namespace Clients = D2Game::GAME::Clients;

// The town npcs of each act: NPCINTRO_ListAct1/2/3/5 (QUESTS.cpp), Act IV's Tyrael, Cain and Halbu.
const int16_t kaNpcs[] = {
    0x94, 0x9a, 0x96, 0x93, 0x9b, 0x109,
    0xaf, 0xb0, 0xb1, 0xb2, 0xca, 0xc8, 0xd2, 0xc9, 0xc6, 0xc7, 0xf4,
    0xf5, 0xfc, 0xfd, 0xfe, 0xff, 0x108, 0x129,
    0x16f, 0x10b, 0x101,
    0x208, 0x209, 0x1ff, 0x200, 0x201, 0x202, 0x203,
};

// Quests whose level-change callback spawns or removes units (A1Q4 spawns Cain, A2Q3 starts the
// eclipse, A2Q4 replaces Jerhyn, A5Q3 and A5Q5 clean up or animate their monsters): the level sweep
// leaves them out.
bool SpawnsOnLevelChange(eD2QuestsInternal nQuest) {
    return nQuest == QUESTINT_TheSearchForCain || nQuest == QUESTINT_TheTaintedSun || nQuest == QUESTINT_TheArcaneSanctuary ||
           nQuest == QUESTINT_PrisonOfIce || nQuest == QUESTINT_RiteOfPassage;
}

void SetAllStates(::SGAMEDATA * pGame, uint8_t nState, uint8_t nPrev) {
    for (D2QuestDataStrc * p = pGame->hsQuestList->pQuestData; p; p = p->pPrev) {
        p->nStateFlag = nState;
        p->nStateFlagPrev = nPrev;
        p->bInThisGame = 1;
    }
}

}  // namespace

TEST_CASE("d2game players: quests entering an area reaches every level-change callback") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "QDispLevel");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    // OnPlayerEnteredArea broadcasts event 3 to every quest with a handler (sDispatchBroadcast with
    // bFlag1 set and no act filter): A1Q2 at state 2 entering the Burial Grounds (0x11) goes to 3;
    // A1Q6 at state 1 entering Catacombs 2 (0x22) goes to 3.
    D2QuestDataStrc * pBurial = Quest(pGame, QUESTINT_SistersBurialGrounds);
    D2QuestDataStrc * pAndy = Quest(pGame, QUESTINT_SistersToTheSlaughter);
    pBurial->nStateFlag = 2;
    Q::OnPlayerEnteredArea(pGame, 3, 0x11, tPlayer.pUnit);
    CHECK(pBurial->nStateFlag == 3);
    pAndy->nStateFlag = 1;
    pAndy->nStateFlagPrev = 0;
    Q::OnPlayerEnteredArea(pGame, 0x21, 0x22, tPlayer.pUnit);
    CHECK(pAndy->nStateFlag == 3);
    // A quest without a level handler slot is skipped: unhook A1Q2 and nothing moves it.
    pBurial->nStateFlag = 2;
    pBurial->sStateFunctions.pCallback[QUESTCALLBACK_CHANGEDLEVEL] = nullptr;
    Q::OnPlayerEnteredArea(pGame, 3, 0x11, tPlayer.pUnit);
    CHECK(pBurial->nStateFlag == 2);

    // The sweep: every level entered from the one before and left for the one after, with every
    // quest at states 1..4. Only the quests that do not spawn on a level change take part.
    for (D2QuestDataStrc * p = pGame->hsQuestList->pQuestData; p; p = p->pPrev) {
        if (SpawnsOnLevelChange(p->nQuestNoInternal)) {
            p->sStateFunctions.pCallback[QUESTCALLBACK_CHANGEDLEVEL] = nullptr;
        }
    }
    for (uint8_t nState = 1; nState <= 4; nState++) {
        for (int nLevel = 1; nLevel < 0x88; nLevel++) {
            SetAllStates(pGame, nState, nState == 1 ? 0 : 1);
            Q::OnPlayerEnteredArea(pGame, nLevel - 1, nLevel, tPlayer.pUnit);
            SetAllStates(pGame, nState, nState == 1 ? 0 : 1);
            Q::OnPlayerEnteredArea(pGame, nLevel, nLevel + 1, tPlayer.pUnit);
        }
    }
    // A1Q6 at state 4 entering Lut Gholein (0x28) goes to 5.
    SetAllStates(pGame, 4, 1);
    Q::OnPlayerEnteredArea(pGame, 1, 0x28, tPlayer.pUnit);
    CHECK(pAndy->nStateFlag == 5);
}

TEST_CASE("d2game players: quests the npc dialog dispatchers reach the act's quests") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "QDispNpc");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestDataStrc * pBurial = Quest(pGame, QUESTINT_SistersBurialGrounds);
    ScopedNpc tKashya(tPlayer, 0x96);
    REQUIRE(tKashya.Get() != nullptr);

    // OnNpcGossip: event 0xB with the npc's class found from its GUID; Kashya 0x51 accepts A1Q2.
    pBurial->nStateFlag = 1;
    Q::OnNpcGossip(pGame, tPlayer.pUnit, UnitGetId(tKashya.Get()), 0x51);
    CHECK(pBurial->nStateFlag == 2);
    CHECK(Has(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_Step0x02));
    // An unknown GUID gives class 0: no quest answers.
    pBurial->nStateFlag = 1;
    Q::OnNpcGossip(pGame, tPlayer.pUnit, 0xfffffff0u, 0x51);
    CHECK(pBurial->nStateFlag == 1);

    // OnNpcInteraction: event 0 to the quests of the player's act; A1Q2 at RewardAwaits adds row 3.
    Set(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_RewardAwaits);
    D2SCmdPresetTalkMessageListStrc * pList = D2Common::Text::AllocTxtMessageForPacket0x27(pGame->pMemoryPool);
    Q::OnNpcInteraction(tPlayer.pClient, tPlayer.pUnit, tKashya.Get(), pList);
    std::vector<int> aSeen;
    for (D2SCmdPresetTalkMessageStrc * p = pList->pMessage; p; p = p->pPrev) {
        aSeen.push_back((uint16_t)p->nMessage);
    }
    D2Common::Text::FreeTxtMessageForPacket0x27(pList);
    for (int nString : GossipStrings(pBurial, 3, 0x96)) {
        bool bFound = false;
        for (int n : aSeen) {
            bFound = bFound || n == nString;
        }
        CHECK(bFound);
    }

    // SendNpcGossipPacket: the same broadcast, then packet 0x27 for the npc (type 1, its GUID).
    tPlayer.Drain();
    Q::SendNpcGossipPacket(pGame, tPlayer.pUnit, tKashya.Get());
    const std::vector<uint8_t> aPacket = D2GamePlayersTest::FindPacket(tPlayer.Drain(), 0x27, 6);
    REQUIRE(aPacket.size() == 6);
    CHECK(aPacket[1] == UNIT_MONSTER);
    CHECK(D2GamePlayersTest::ReadU32(&aPacket[2]) == UnitGetId(tKashya.Get()));

    // Every act-I npc at every state, with and without a waiting reward: the act's activate
    // callbacks each add only lines of their own tables.
    for (int i = 0; i < 6; i++) {
        ScopedNpc tNpc(tPlayer, (uint32_t)kaNpcs[i]);
        REQUIRE(tNpc.Get() != nullptr);
        // States 0..5: A1Q3's NpcActivateCallback indexes an int[6] by state; in 1.14d 6 reads the next table.
        for (uint8_t nState = 0; nState <= 5; nState++) {
            for (int bReward = 0; bReward < 2; bReward++) {
                SetAllStates(pGame, nState, 0);
                D2SCmdPresetTalkMessageListStrc * pSweep = D2Common::Text::AllocTxtMessageForPacket0x27(pGame->pMemoryPool);
                Q::OnNpcInteraction(tPlayer.pClient, tPlayer.pUnit, tNpc.Get(), pSweep);
                D2Common::Text::FreeTxtMessageForPacket0x27(pSweep);
                for (int nQuest = QUEST_DenOfEvil; nQuest <= QUEST_SistersToTheSlaughter; nQuest++) {
                    if (bReward) {
                        Set(pRecord, (eD2Quests)nQuest, QUESTSTATE_RewardAwaits);
                    } else {
                        D2Common::QuestRecord::UnsetQuestState(pRecord, (eD2Quests)nQuest, QUESTSTATE_RewardAwaits);
                    }
                }
            }
        }
    }
}

TEST_CASE("d2game players: quests NpcWantsInteract asks the act's active filters") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(5, "QDispHail");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestDataStrc * pBurial = Quest(pGame, QUESTINT_SistersBurialGrounds);
    ScopedNpc tKashya(tPlayer, 0x96);
    REQUIRE(tKashya.Get() != nullptr);
    // Kashya with A1Q2 introduced at state 1: its ActiveFilter answers, packet 0x8a
    // {0x8a, UNIT_MONSTER, GUID} goes out and the result is 1.
    SetAllStates(pGame, 0, 0);
    pBurial->nStateFlag = 1;
    tPlayer.Drain();
    CHECK(Q::NpcWantsInteract(pGame, tPlayer.pUnit, tKashya.Get()) == 1);
    const std::vector<uint8_t> aHail = D2GamePlayersTest::FindPacket(tPlayer.Drain(), 0x8a, 6);
    REQUIRE(aHail.size() == 6);
    CHECK(aHail[1] == UNIT_MONSTER);
    CHECK(D2GamePlayersTest::ReadU32(&aHail[2]) == UnitGetId(tKashya.Get()));

    // Every act, npc and state: the result is 1 exactly when a quest of the client's act has an
    // ActiveFilter that answers for that npc (the loop of NpcWantsInteract).
    const uint8_t nActWas = Clients::GetAct(tPlayer.pClient);
    for (int i = 0; i < (int)(sizeof(kaNpcs) / sizeof(kaNpcs[0])); i++) {
        ScopedNpc tNpc(tPlayer, (uint32_t)kaNpcs[i]);
        if (!tNpc.Get()) {
            continue;
        }
        for (uint8_t nAct = 0; nAct < 5; nAct++) {
            Clients::SetAct(tPlayer.pClient, nAct);
            for (uint8_t nState = 0; nState <= 5; nState++) {
                SetAllStates(pGame, nState, 0);
                bool bExpected = false;
                for (D2QuestDataStrc * p = pGame->hsQuestList->pQuestData; p; p = p->pPrev) {
                    if (p->nAct == nAct && p->pActiveFilter && p->pActiveFilter(p, kaNpcs[i], tPlayer.pUnit, pRecord, tNpc.Get())) {
                        bExpected = true;
                        break;
                    }
                }
                CHECK(Q::NpcWantsInteract(pGame, tPlayer.pUnit, tNpc.Get()) == (bExpected ? 1u : 0u));
            }
        }
        tPlayer.Drain();
    }
    Clients::SetAct(tPlayer.pClient, nActWas);
}

TEST_CASE("d2game players: quests SendQuestUpdateToPlayer and the quest log display state") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(6, "QDispLog");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2BitBufferStrc * pRecord = Record(tPlayer);

    // GetQuestLogDisplayState (QUESTS.cpp): below nInitNo the previous state shows, or 0xc when the
    // player cannot complete it in this game.
    D2QuestDataStrc * pBurial = Quest(pGame, QUESTINT_SistersBurialGrounds);
    uint8_t nOut = 0xff;
    pBurial->nStateFlag = 0;
    pBurial->nStateFlagPrev = 2;
    Q::GetQuestLogDisplayState(pBurial, &nOut, pRecord);
    CHECK((pBurial->nInitNo > 0 ? nOut == 2 : nOut == 0xc));
    Set(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_CannotCompleteQuestInGame);
    Q::GetQuestLogDisplayState(pBurial, &nOut, pRecord);
    CHECK(nOut == 0xc);
    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_CannotCompleteQuestInGame);
    // At or past nInitNo: JustCompleted shows the previous state; otherwise 0xc.
    pBurial->nStateFlag = pBurial->nInitNo;
    Q::GetQuestLogDisplayState(pBurial, &nOut, pRecord);
    CHECK(nOut == 0xc);
    Set(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_JustCompleted);
    Q::GetQuestLogDisplayState(pBurial, &nOut, pRecord);
    CHECK(nOut == 2);
    // The Tainted Sun past nInitNo: 4 when the previous state is 4, else 0xc.
    D2QuestDataStrc * pSun = Quest(pGame, QUESTINT_TheTaintedSun);
    pSun->nStateFlag = pSun->nInitNo;
    pSun->nStateFlagPrev = 4;
    Q::GetQuestLogDisplayState(pSun, &nOut, pRecord);
    CHECK(nOut == 4);
    pSun->nStateFlagPrev = 3;
    Q::GetQuestLogDisplayState(pSun, &nOut, pRecord);
    CHECK(nOut == 0xc);
    // The Search for Cain past nInitNo with CannotComplete: 0xc at state 6, else the previous state.
    D2QuestDataStrc * pCain = Quest(pGame, QUESTINT_TheSearchForCain);
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame);
    pCain->nStateFlag = 6 > pCain->nInitNo ? 6 : pCain->nInitNo;
    pCain->nStateFlagPrev = 5;
    Q::GetQuestLogDisplayState(pCain, &nOut, pRecord);
    CHECK(nOut == (pCain->nStateFlag == 6 ? 0xc : 5));
    pCain->nStateFlag = 7;
    Q::GetQuestLogDisplayState(pCain, &nOut, pRecord);
    CHECK(nOut == 5);

    // SendQuestUpdateToPlayer: packet 0x5d {id, quest, flags, status, extra} for a quest of the act
    // the player stands in (Act I), nothing for another act's quest.
    for (D2QuestDataStrc * p = pGame->hsQuestList->pQuestData; p; p = p->pPrev) {
        for (uint8_t nState = 0; nState <= 6; nState++) {
            p->nStateFlag = nState;
            p->nQuestPacketFlags = 0;
            tPlayer.Drain();
            Q::SendQuestUpdateToPlayer(pGame, tPlayer.pUnit, p->nQuestNoInternal);
            const std::vector<uint8_t> aAlert = D2GamePlayersTest::FindPacket(tPlayer.Drain(), 0x5d, 6);
            if (p->nAct == 0) {
                REQUIRE(aAlert.size() == 6);
                CHECK(aAlert[1] == (uint8_t)p->nQuestNoInternal);
                CHECK(aAlert[2] == 0);
            } else {
                CHECK(aAlert.empty());
            }
        }
    }
    // Quest flags: the game quest flags read back what SetQuestRecordState writes.
    Q::SetQuestRecordState(pGame, QUEST_SistersBurialGrounds, QUESTSTATE_Step0x07);
    CHECK(Q::GetQuestRecordState(pGame, QUEST_SistersBurialGrounds, QUESTSTATE_Step0x07) == 1);
    // CheckIntroductionFlagByInternalQuestId mirrors bIsNotIntroduction.
    pBurial->bInThisGame = 1;
    CHECK(Q::CheckIntroductionFlagByInternalQuestId(pGame, QUESTINT_SistersBurialGrounds) == 1);
    pBurial->bInThisGame = 0;
    CHECK(Q::CheckIntroductionFlagByInternalQuestId(pGame, QUESTINT_SistersBurialGrounds) == 0);
}
