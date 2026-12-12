// Redivivus' own code, not recovered from any Blizzard binary.
//
// The quest framework's player side in QUESTS.cpp: the quest packets a joining or refreshing player
// gets (0x28, 0x29, 0x52, 0x50, 0x5E, 0x89, 0x5D, 0x27, 0x91), the act transitions through Warriv,
// Meshif, Tyrael and the Durance portal, quest rewards and quest items, party credit, the client's
// quest-item message and the level warp conditions. Expected values are the branches of the 1.14d
// functions (addresses from QUESTS.cpp.map) and docs/quests.md ("Packets", "Multiplayer credit").
#include "Redivivus/Server/test/engine/d2game_quests/quests_fw_fixture.h"

#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Player/PlayerIntro.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_fw;
using D2GamePlayersTest::FindPacket;
using D2GamePlayersTest::ReadU16;
using D2GamePlayersTest::ReadU32;

namespace {

// The 0x61 packet (CanGoToAct) is two bytes, the act 0..4. The stream is not framed, so a 0x61 byte
// inside another packet (a GUID, an item code) is passed over by its second byte being no act.
std::vector<uint8_t> FindGoToAct(const std::vector<uint8_t> & aStream) {
    for (size_t i = 0; i + 2 <= aStream.size(); i++) {
        if (aStream[i] == 0x61 && aStream[i + 1] < 5) {
            return std::vector<uint8_t>(aStream.begin() + (ptrdiff_t)i, aStream.begin() + (ptrdiff_t)(i + 2));
        }
    }
    return std::vector<uint8_t>();
}

namespace QR = D2Common::QuestRecord;
namespace Intro = D2Game::PLAYER::PlayerIntro;

uint8_t gnFilterStatus = 0;
bool gbFilterAnswer = false;

bool __fastcall SpyStatusFilter(D2QuestDataStrc *, D2UnitStrc *, D2BitBufferStrc *, D2BitBufferStrc *, BYTE * pStatus) {
    *pStatus = gnFilterStatus;
    return gbFilterAnswer;
}

std::vector<D2QuestDataStrc *> gaSequence;

bool __fastcall SpySequence(D2QuestDataStrc * pQuest) {
    gaSequence.push_back(pQuest);
    return true;
}

// The 96-byte quest record the engine copies into packets 0x28 and 0x29.
std::vector<uint8_t> RecordBytes(D2BitBufferStrc * pRecord) {
    std::vector<uint8_t> a(0x60);
    QR::CopyQuestBitBuffer(pRecord, a.data(), 0x60, 0);
    return a;
}

bool SameBytes(const std::vector<uint8_t> & aStream, size_t nAt, const std::vector<uint8_t> & aWant) {
    return nAt + aWant.size() <= aStream.size() && memcmp(&aStream[nAt], aWant.data(), aWant.size()) == 0;
}

void SetAllPrev(::SGAMEDATA * pGame, uint8_t nPrev) {
    for (D2QuestDataStrc * p = pGame->pQuestControl->pQuestData; p; p = p->pPrev) {
        p->nStateFlagPrev = nPrev;
    }
}

// The npc ids packet 0x91 lists, up to the first 0xffff.
std::vector<int> WelcomeIds(const std::vector<uint8_t> & aPacket) {
    std::vector<int> a;
    for (int i = 0; i < 12; i++) {
        const uint16_t n = ReadU16(&aPacket[2 + 2 * i]);
        if (n == 0xffff) {
            break;
        }
        a.push_back(n);
    }
    return a;
}

std::vector<uint8_t> Welcome(TestPlayer & tPlayer, eAct nAct) {
    tPlayer.Drain();
    Q::IntroNPCFillInPacketWithIntroNpcIdsInAct(tPlayer.pGame, tPlayer.pUnit, nAct);
    return FindPacket(tPlayer.Drain(), 0x91, 0x1a);
}

}  // namespace

TEST_CASE("quests: framework RefreshQuestDataForUnit sends 0x28, the 0x52 log by record id and 0x50 only with data") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "qfwRefresh");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    REQUIRE(!Has(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed));

    // Nothing shown (every nStateFlagPrev 0): 0x28 (0x67 bytes, the record) then 0x52 (0x2a bytes,
    // all zero), no 0x50 (@00546040).
    SetAllPrev(pGame, 0);
    tPlayer.Drain();
    Q::RefreshQuestDataForUnit(pGame, tPlayer.pUnit);
    std::vector<uint8_t> a = tPlayer.Drain();
    REQUIRE(a.size() == 0x67 + 0x2a);
    CHECK(a[0] == 0x28);
    CHECK(a[1] == 6);  // SendQuestInfoToUnit: update type 6
    CHECK(SameBytes(a, 7, RecordBytes(pRecord)));
    CHECK(a[0x67] == 0x52);
    for (int i = 1; i < 0x2a; i++) {
        CHECK(a[0x67 + i] == 0);
    }

    // A status filter answering true writes its byte at the record id; false leaves 0. A quest
    // without a filter shows GetQuestLogDisplayState (Burial below nInitNo: the previous state).
    D2QuestDataStrc * pDen = Quest(pGame, QUESTINT_DenOfEvil);
    D2QuestDataStrc * pBurial = Quest(pGame, QUESTINT_SistersBurialGrounds);
    D2QuestDataStrc * pTools = Quest(pGame, QUESTINT_ToolsOfTheTrade);
    D2QuestDataStrc * pRescue = Quest(pGame, QUESTINT_RescueOnMountArreat);
    pDen->nStateFlagPrev = 2;
    pDen->fpStatusFilter = SpyStatusFilter;
    pTools->nStateFlagPrev = 2;
    pTools->fpStatusFilter = SpyStatusFilter;
    gnFilterStatus = 9;
    gbFilterAnswer = true;
    pBurial->nStateFlagPrev = 3;
    pBurial->fpStatusFilter = nullptr;
    pBurial->nStateFlag = 0;
    REQUIRE(pBurial->nInitNo > 0);
    pDen->pQuestSpecificData.pA1Q1->nDenMonstersLeftToKillCount = 17;
    tPlayer.Drain();
    Q::RefreshQuestDataForUnit(pGame, tPlayer.pUnit);
    a = tPlayer.Drain();
    std::vector<uint8_t> aLog = FindPacket(a, 0x52, 0x2a, 0x67);
    REQUIRE(aLog.size() == 0x2a);
    CHECK(aLog[1 + QUEST_DenOfEvil] == 9);
    CHECK(aLog[1 + QUEST_ToolsOfTheTrade] == 9);
    CHECK(aLog[1 + QUEST_SistersBurialGrounds] == 3);
    // Den of Evil shown: 0x50 type 1 carries the monsters left (A1Q1 nDenMonstersLeftToKillCount)
    // in the first payload word; it goes out between 0x28 and 0x52.
    REQUIRE(a.size() == 0x67 + 0xf + 0x2a);
    CHECK(a[0x67] == 0x50);
    CHECK(ReadU16(&a[0x68]) == 1);
    CHECK(ReadU16(&a[0x6a]) == 17);
    CHECK(ReadU16(&a[0x6e]) == 0);

    // A false answer keeps the byte 0, so no 0x50 for the Den.
    gbFilterAnswer = false;
    tPlayer.Drain();
    Q::RefreshQuestDataForUnit(pGame, tPlayer.pUnit);
    a = tPlayer.Drain();
    REQUIRE(a.size() == 0x67 + 0x2a);
    CHECK(a[0x67 + 1 + QUEST_DenOfEvil] == 0);

    // Rescue on Mount Arreat shown: the third payload word is the prisoners left (A5Q2: 5 per
    // group not all freed, plus total - freed - killed).
    gbFilterAnswer = true;
    pDen->fpStatusFilter = nullptr;
    pDen->nStateFlagPrev = 0;
    pRescue->nStateFlagPrev = 2;
    pRescue->fpStatusFilter = SpyStatusFilter;
    D2QuestDataA5Q2Strc * pA5Q2 = pRescue->pQuestSpecificData.pA5Q2;
    pA5Q2->abGroupAllFreed[0] = 1;
    pA5Q2->abGroupAllFreed[1] = 0;
    pA5Q2->abGroupAllFreed[2] = 1;
    pA5Q2->nTotalPrisonersToFree = 15;
    pA5Q2->nPrisonersFreed = 4;
    pA5Q2->nPrisonersKilledByMonsters = 1;
    tPlayer.Drain();
    Q::RefreshQuestDataForUnit(pGame, tPlayer.pUnit);
    a = tPlayer.Drain();
    REQUIRE(a.size() == 0x67 + 0xf + 0x2a);
    CHECK(a[0x67] == 0x50);
    CHECK(ReadU16(&a[0x6a]) == 0);
    CHECK(ReadU16(&a[0x6e]) == 5 + 15 - 4 - 1);

    // The Summoner done (The Arcane Sanctuary completed): 0x50 always goes out once Act II is
    // loaded, with the tomb level - 0x42 in the second word.
    pRescue->nStateFlagPrev = 0;
    Set(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed);
    tPlayer.Drain();
    Q::RefreshQuestDataForUnit(pGame, tPlayer.pUnit);
    a = tPlayer.Drain();
    if (pGame->pAct[1]) {
        REQUIRE(a.size() == 0x67 + 0xf + 0x2a);
        CHECK(ReadU16(&a[0x6c]) == (uint16_t)(D2Common::DUNGEON::Dungeon::GetHoradricStaffTombLevelId(pGame->pAct[1]) - 0x42));
    } else {
        CHECK(a.size() == 0x67 + 0x2a);
    }
    QR::UnsetQuestState(pRecord, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed);
}

TEST_CASE("quests: framework SendQuestUpdateToPlayer uses the status filter and the Den count") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qfwUpdate");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pDen = Quest(pGame, QUESTINT_DenOfEvil);
    pDen->fpStatusFilter = SpyStatusFilter;
    pDen->nQuestPacketFlags = 0x10;
    pDen->pQuestSpecificData.pA1Q1->nDenMonstersLeftToKillCount = 23;
    // SendQuestUpdateToPlayer @00544190: {0x5d, internal id, flags, filter byte, u16 extra}.
    gnFilterStatus = 7;
    gbFilterAnswer = true;
    tPlayer.Drain();
    Q::SendQuestUpdateToPlayer(pGame, tPlayer.pUnit, QUESTINT_DenOfEvil);
    std::vector<uint8_t> a = FindPacket(tPlayer.Drain(), 0x5d, 6);
    REQUIRE(a.size() == 6);
    CHECK(a[1] == QUESTINT_DenOfEvil);
    CHECK(a[2] == 0x10);
    CHECK(a[3] == 7);
    CHECK(ReadU16(&a[4]) == 23);
    gbFilterAnswer = false;
    tPlayer.Drain();
    Q::SendQuestUpdateToPlayer(pGame, tPlayer.pUnit, QUESTINT_DenOfEvil);
    a = FindPacket(tPlayer.Drain(), 0x5d, 6);
    REQUIRE(a.size() == 6);
    CHECK(a[3] == 0);
    // A quest number the game does not hold sends nothing.
    tPlayer.Drain();
    Q::SendQuestUpdateToPlayer(pGame, tPlayer.pUnit, 60);
    CHECK(tPlayer.Drain().empty());

    // SendQuestState @005458e0: flags 2, nothing else. SendQuestStatePacket @00545920: the
    // CannotComplete display byte 0xc, only when the player's act is not below the given act.
    tPlayer.Drain();
    Q::SendQuestState(tPlayer.pUnit, 0x0b);
    a = tPlayer.Drain();
    REQUIRE(a.size() == 6);
    CHECK(a[0] == 0x5d);
    CHECK(a[1] == 0x0b);
    CHECK(a[2] == 2);
    CHECK(a[3] == 0);
    CHECK(ReadU16(&a[4]) == 0);
    Q::SendQuestStatePacket(tPlayer.pUnit, 0x0c, 1);
    CHECK(tPlayer.Drain().empty());
    Q::SendQuestStatePacket(tPlayer.pUnit, 0x0c, 0);
    a = tPlayer.Drain();
    REQUIRE(a.size() == 6);
    CHECK(a[0] == 0x5d);
    CHECK(a[1] == 0x0c);
    CHECK(a[2] == 0);
    CHECK(a[3] == 0xc);

    // SendNpcInfoPacket @005456a0: 0x27 for a monster unit with one message, the npc class.
    D2UnitStrc * pKashya = MonsterNear(tPlayer, 0x96);
    REQUIRE(pKashya != nullptr);
    tPlayer.Drain();
    Q::SendNpcInfoPacket(tPlayer.pUnit, pKashya, 0x96);
    a = tPlayer.Drain();
    REQUIRE(a.size() == 0x28);
    CHECK(a[0] == 0x27);
    CHECK(a[1] == 2);  // eUnitType is stored as 2 (@005456a0), not the npc's unit type
    CHECK(ReadU32(&a[2]) == UnitGetId(pKashya));
    CHECK(a[6] == 1);
    CHECK(a[8] == 0);
    CHECK(ReadU16(&a[10]) == 0x96);
    Q::SendNpcInfoPacket(tPlayer.pUnit, nullptr, 0x9a);
    a = tPlayer.Drain();
    REQUIRE(a.size() == 0x28);
    CHECK(ReadU32(&a[2]) == 0xffffffffu);
    D2Common::DUNGEON::Dungeon::AllocDrlgDelete(D2Common::Units::UnitGetRoom(pKashya), UNIT_MONSTER, UnitGetId(pKashya));
    D2Game::UNIT::SUnit::FreeServerUnit(pGame, pKashya);

    // NotifyPlayersAboutEvent @00545760: every player gets 0x28 then 0x89 {0x89, event}.
    const uint8_t nEventWas = pGame->pQuestControl->nEventId;
    tPlayer.Drain();
    Q::NotifyPlayersAboutEvent(pGame, 3);
    CHECK(pGame->pQuestControl->nEventId == 3);
    a = tPlayer.Drain();
    REQUIRE(a.size() == 0x67 + 2);
    CHECK(a[0] == 0x28);
    CHECK(a[0x67] == 0x89);
    CHECK(a[0x68] == 3);
    CHECK(Q::SendQuestInfoAndEventTrigger(pGame, tPlayer.pUnit, nullptr) == 0);
    pGame->pQuestControl->nEventId = nEventWas;
}

TEST_CASE("quests: framework OnPlayerJoinGame later joiner gets event 14 and the 0x5E, 0x28, 0x29, 0x89 packets") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "qfwJoinLate");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    REQUIRE(pGame->pQuestControl->bPickedSet == 1);
    D2QuestDataStrc * pDen = Quest(pGame, QUESTINT_DenOfEvil);
    UnhookAll(pGame, 13);
    UnhookAll(pGame, 14);
    pDen->sStateFunctions.fpQuestStateHandler[13] = SpyHandler;
    pDen->sStateFunctions.fpQuestStateHandler[14] = SpyHandler;
    SpyCalls().clear();
    // Den of Evil below state 4: QuestDataBool is false, no 0x89.
    pDen->bIsNotIntroduction = 1;
    pDen->nStateFlag = 1;
    tPlayer.Drain();
    Q::OnPlayerJoinGame(pGame, tPlayer.pUnit, 1);
    CHECK(SpyCount(pDen, 13) == 0);
    REQUIRE(SpyCount(pDen, 14) == 1);
    CHECK(SpyCalls()[0].pPlayer == tPlayer.pUnit);
    std::vector<uint8_t> a = tPlayer.Drain();
    REQUIRE(a.size() == 0x26 + 0x67 + 0x61);
    CHECK(a[0] == 0x5e);
    // 0x5E: bIsNotIntroduction of each aQuestInitDataExtended row's quest, in table order.
    for (int i = 0; i < 37; i++) {
        CHECK(a[1 + i] == Quest(pGame, Q::aQuestInitDataExtended[i].nQuestNoInternal)->bIsNotIntroduction);
    }
    CHECK(a[0x26] == 0x28);
    CHECK(SameBytes(a, 0x26 + 7, RecordBytes(Record(tPlayer))));
    CHECK(a[0x26 + 0x67] == 0x29);
    CHECK(SameBytes(a, 0x26 + 0x67 + 1, RecordBytes(pGame->pQuestControl->pQuestFlags)));
    // Den of Evil at state 4 or later: 0x89 {0x89, 0} closes the join packets.
    pDen->nStateFlag = 4;
    Q::OnPlayerJoinGame(pGame, tPlayer.pUnit, 1);
    a = tPlayer.Drain();
    REQUIRE(a.size() == 0x26 + 0x67 + 0x61 + 2);
    CHECK(a[a.size() - 2] == 0x89);
    CHECK(a[a.size() - 1] == 0);
    // The first joiner's flag is untouched by a later join.
    CHECK(pGame->pQuestControl->bPickedSet == 1);
    SpyCalls().clear();
}

TEST_CASE("quests: framework OnPlayerJoinGame first joiner picks the set, closes finished quests and runs the act heads") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qfwJoinFirst");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    const uint8_t nReconnectWas = D2Game::gbQuestReconnectMode;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    static const eD2QuestsInternal aHeads[5] = {QUESTINT_DenOfEvil, QUESTINT_RadamentsLair, QUESTINT_TheGoldenBird,
                                                QUESTINT_TheFallenAngel, QUESTINT_SiegeOnHaggorath};
    for (eD2QuestsInternal nQuest : aHeads) {
        Quest(pGame, nQuest)->fpSequenceFilter = SpySequence;
    }
    D2QuestDataStrc * pDen = Quest(pGame, QUESTINT_DenOfEvil);
    D2QuestDataStrc * pBurial = Quest(pGame, QUESTINT_SistersBurialGrounds);
    D2QuestDataStrc * pWarriv = Quest(pGame, QUESTINT_SpokeToWarriv);
    UnhookAll(pGame, 13);
    UnhookAll(pGame, 14);
    pBurial->sStateFunctions.fpQuestStateHandler[13] = SpyHandler;
    pBurial->sStateFunctions.fpQuestStateHandler[14] = SpyHandler;

    // A new character (nExperienceFrame 1): bPickedSet set, no close pass, no event 13, then the
    // five act-head sequence filters in order (docs/quests.md, "The sequence chain").
    pGame->pQuestControl->bPickedSet = 0;
    gaSequence.clear();
    SpyCalls().clear();
    tPlayer.Drain();
    Q::OnPlayerJoinGame(pGame, tPlayer.pUnit, 1);
    CHECK(pGame->pQuestControl->bPickedSet == 1);
    CHECK(SpyCalls().empty());
    REQUIRE(gaSequence.size() == 5);
    for (int i = 0; i < 5; i++) {
        CHECK(gaSequence[i] == Quest(pGame, aHeads[i]));
    }
    CHECK(FindPacket(tPlayer.Drain(), 0x5e, 0x26).size() == 0x26);

    // A loaded character with reconnect mode: every row with field3_0xc 0 that the player completed
    // is closed (bIsNotIntroduction, bIsActive, nStateFlagPrev cleared; game flag
    // FinishedInPreviousGame), rows with field3_0xc 1 (Spoke to Warriv) are skipped; then event 13
    // goes to every quest with the handler.
    Set(pRecord, QUEST_DenOfEvil, QUESTSTATE_Completed);
    Set(pRecord, QUEST_SpokeToWarriv, QUESTSTATE_Completed);
    pDen->bIsNotIntroduction = 1;
    pDen->bIsActive = 1;
    pDen->nStateFlagPrev = 3;
    pBurial->bIsNotIntroduction = 1;
    pWarriv->bIsNotIntroduction = 1;
    D2Game::gbQuestReconnectMode = 1;
    pGame->pQuestControl->bPickedSet = 0;
    gaSequence.clear();
    SpyCalls().clear();
    tPlayer.Drain();
    Q::OnPlayerJoinGame(pGame, tPlayer.pUnit, 0);
    CHECK(pDen->bIsNotIntroduction == 0);
    CHECK(pDen->bIsActive == 0);
    CHECK(pDen->nStateFlagPrev == 0);
    CHECK(GameFlag(pGame, QUEST_DenOfEvil, QUESTSTATE_FinishedInPreviousGame));
    CHECK(pBurial->bIsNotIntroduction == 1);
    CHECK(!GameFlag(pGame, QUEST_SistersBurialGrounds, QUESTSTATE_FinishedInPreviousGame));
    CHECK(pWarriv->bIsNotIntroduction == 1);
    CHECK(!GameFlag(pGame, QUEST_SpokeToWarriv, QUESTSTATE_FinishedInPreviousGame));
    CHECK(SpyCount(pBurial, 13) == 1);
    CHECK(SpyCount(pBurial, 14) == 0);
    CHECK(gaSequence.size() == 5);
    std::vector<uint8_t> aPicks = FindPacket(tPlayer.Drain(), 0x5e, 0x26);
    REQUIRE(aPicks.size() == 0x26);
    CHECK(aPicks[1 + 1] == 0);  // row 1, Den of Evil, now closed
    CHECK(aPicks[1 + 2] == 1);  // row 2, Sisters' Burial Grounds

    // Without reconnect mode nothing is closed.
    pDen->bIsNotIntroduction = 1;
    D2Game::gbQuestReconnectMode = 0;
    pGame->pQuestControl->bPickedSet = 0;
    Q::OnPlayerJoinGame(pGame, tPlayer.pUnit, 0);
    CHECK(pDen->bIsNotIntroduction == 1);
    D2Game::gbQuestReconnectMode = nReconnectWas;
    pGame->pQuestControl->bPickedSet = 1;
    QR::UnsetQuestState(pRecord, QUEST_DenOfEvil, QUESTSTATE_Completed);
    QR::UnsetQuestState(pRecord, QUEST_SpokeToWarriv, QUESTSTATE_Completed);
    SpyCalls().clear();
    gaSequence.clear();
}

TEST_CASE("quests: framework Warriv opens Act II once, introduces Act I and replays the Sisters' level change") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qfwWarriv");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    d2game_units::UnitScope tUnits;
    QuestScope tScope(pGame);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2UnitDataPlayerStrc * pData = D2Common::Units::GetPlayerData(tPlayer.pUnit);
    D2UnitStrc * pWarriv = MonsterNear(tPlayer, MonsterUnitWarrivAct1);
    REQUIRE(pWarriv != nullptr);
    // The Search for Cain done keeps A1Q4::ForceStartQuest out of the way.
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Completed);
    D2QuestDataStrc * pCain = Quest(pGame, QUESTINT_TheSearchForCain);
    const uint8_t nCainState = pCain->nStateFlag;

    // Not a monster: nothing (@005467e0).
    tPlayer.Drain();
    Q::ProcessActTransition(pGame, tPlayer.pUnit, tPlayer.pUnit, 1, 0);
    Q::ProcessActTransition(pGame, tPlayer.pUnit, nullptr, 1, 0);
    CHECK(tPlayer.Drain().empty());
    // No intro npc met yet in Act I: no 0x91.
    CHECK(Welcome(tPlayer, ACT_I).empty());

    pData->bCutscenePending = 0;
    tPlayer.Drain();
    Q::ProcessActTransition(pGame, tPlayer.pUnit, pWarriv, 1, 0);
    CHECK(Has(pRecord, QUEST_AbleGoToAct2, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_AbleGoToAct2, QUESTSTATE_JustCompleted));
    CHECK(pData->bCutscenePending == 1);
    std::vector<uint8_t> a = tPlayer.Drain();
    REQUIRE(a.size() == 0x67 + 2);
    CHECK(a[0] == 0x28);
    CHECK(SameBytes(a, 7, RecordBytes(pRecord)));
    CHECK(a[0x67] == 0x61);
    CHECK(a[0x68] == 2);
    CHECK(pCain->nStateFlag == nCainState);
    // sSetActNpcIntroFlags(ACT_I): all six NPCINTRO_ListAct1 npcs are met, in list order.
    std::vector<uint8_t> aWelcome = Welcome(tPlayer, ACT_I);
    REQUIRE(aWelcome.size() == 0x1a);
    CHECK(aWelcome[1] == ACT_I);
    const std::vector<int> aAct1 = {0x94, 0x9a, 0x96, 0x93, 0x9b, 0x109};
    CHECK(WelcomeIds(aWelcome) == aAct1);
    // Act IV has no intro list: nothing.
    CHECK(Welcome(tPlayer, ACT_IV).empty());

    // Once done, Warriv sends nothing more.
    Q::ProcessActTransition(pGame, tPlayer.pUnit, pWarriv, 1, 0);
    CHECK(tPlayer.Drain().empty());

    // Sisters to the Slaughter just completed: its level-change handler runs with the sentinel
    // levels (1, 0x28), but only while the quest is introduced.
    D2QuestDataStrc * pAndy = Quest(pGame, QUESTINT_SistersToTheSlaughter);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed);
    pAndy->sStateFunctions.fpQuestStateHandler[3] = SpyHandler;
    pAndy->bIsNotIntroduction = 1;
    SpyCalls().clear();
    Q::ProcessActTransition(pGame, tPlayer.pUnit, pWarriv, 1, 0);
    REQUIRE(SpyCount(pAndy, 3) == 1);
    CHECK(SpyCalls()[0].nLevelOld == 1);
    CHECK(SpyCalls()[0].nLevelNew == 0x28);
    CHECK(SpyCalls()[0].pPlayer == tPlayer.pUnit);
    pAndy->bIsNotIntroduction = 0;
    SpyCalls().clear();
    Q::ProcessActTransition(pGame, tPlayer.pUnit, pWarriv, 1, 0);
    CHECK(SpyCalls().empty());
    // Not just completed: no replay either.
    pAndy->bIsNotIntroduction = 1;
    QR::UnsetQuestState(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_JustCompleted);
    Q::ProcessActTransition(pGame, tPlayer.pUnit, pWarriv, 1, 0);
    CHECK(SpyCalls().empty());
    // Another monster class does nothing.
    D2UnitStrc * pOther = MonsterNear(tPlayer, 0, -3, 3);
    REQUIRE(pOther != nullptr);
    tPlayer.Drain();
    Q::ProcessActTransition(pGame, tPlayer.pUnit, pOther, 1, 0);
    CHECK(tPlayer.Drain().empty());
    tPlayer.Drain();
    SpyCalls().clear();
}

TEST_CASE("quests: framework Meshif completes the Horadric Staff and opens Act III; Tyrael opens Act V") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(5, "qfwMeshif");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    d2game_units::UnitScope tUnits;
    QuestScope tScope(pGame);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2UnitDataPlayerStrc * pData = D2Common::Units::GetPlayerData(tPlayer.pUnit);
    D2UnitStrc * pMeshif = MonsterNear(tPlayer, MonsterUnitMeshif);
    REQUIRE(pMeshif != nullptr);
    D2UnitStrc * pAmulet = d2game_items::GiveItem(tPlayer.pUnit, "vip", 0, 0, true);
    REQUIRE(pAmulet != nullptr);
    const int nItems = d2game_items::CountItems(tPlayer.pUnit);

    // Meshif: The Horadric Staff not done is completed here and its items ("msf ", "vip ") taken;
    // then Able to go to Act III, the Act II intros, 0x28 and CanGoToAct(3).
    pData->bCutscenePending = 0;
    tPlayer.Drain();
    Q::ProcessActTransition(pGame, tPlayer.pUnit, pMeshif, 2, 0);
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_AbleGoToAct3, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_AbleGoToAct3, QUESTSTATE_JustCompleted));
    CHECK(D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, 0x20706976) == nullptr);
    CHECK(d2game_items::CountItems(tPlayer.pUnit) == nItems - 1);
    std::vector<uint8_t> a = tPlayer.Drain();
    std::vector<uint8_t> aGo = FindGoToAct(a);
    REQUIRE(aGo.size() == 2);
    CHECK(aGo[1] == 3);
    CHECK(pData->bCutscenePending == 1);
    std::vector<uint8_t> aWelcome = Welcome(tPlayer, ACT_II);
    REQUIRE(aWelcome.size() == 0x1a);
    const std::vector<int> aAct2 = {0xaf, 0xb0, 0xb1, 0xb2, 0xca, 0xc8, 0xd2, 0xc9, 0xc6, 0xc7, 0xf4};
    CHECK(WelcomeIds(aWelcome) == aAct2);
    // Done: nothing more.
    pData->bCutscenePending = 0;
    Q::ProcessActTransition(pGame, tPlayer.pUnit, pMeshif, 2, 0);
    CHECK(tPlayer.Drain().empty());
    // Staff already done but Act III not yet: only the Act III bits; the staff's JustCompleted
    // stays as it was.
    QR::UnsetQuestState(pRecord, QUEST_AbleGoToAct3, QUESTSTATE_Completed);
    QR::UnsetQuestState(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_JustCompleted);
    pData->bCutscenePending = 1;
    Q::ProcessActTransition(pGame, tPlayer.pUnit, pMeshif, 2, 0);
    CHECK(Has(pRecord, QUEST_AbleGoToAct3, QUESTSTATE_Completed));
    CHECK(!Has(pRecord, QUEST_TheHoradricStaff, QUESTSTATE_JustCompleted));
    a = tPlayer.Drain();
    CHECK(FindGoToAct(a).empty());  // bCutscenePending already set
    CHECK(FindPacket(a, 0x28, 0x67).size() == 0x67);

    // Tyrael in an expansion game: Able to go to Act V, then 0x28, 0x5D {0x17, flags 2} and
    // CanGoToAct(5). It introduces Act II's npcs (ACT_II, @0054686c, docs/quests.md O52).
    REQUIRE(pGame->bExpansion);
    D2UnitStrc * pTyrael = MonsterNear(tPlayer, MonsterUnitTyrael, -3, 3);
    REQUIRE(pTyrael != nullptr);
    pData->bCutscenePending = 0;
    tPlayer.Drain();
    Q::ProcessActTransition(pGame, tPlayer.pUnit, pTyrael, 4, 0);
    CHECK(Has(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_JustCompleted));
    a = tPlayer.Drain();
    REQUIRE(a.size() == 0x67 + 6 + 2);
    CHECK(a[0] == 0x28);
    CHECK(a[0x67] == 0x5d);
    CHECK(a[0x68] == 0x17);
    CHECK(a[0x69] == 2);
    CHECK(a[0x6d] == 0x61);
    CHECK(a[0x6e] == 5);
    Q::ProcessActTransition(pGame, tPlayer.pUnit, pTyrael, 4, 0);
    CHECK(tPlayer.Drain().empty());
}

TEST_CASE("quests: framework the Durance portal completes Khalim's Will, takes his parts and opens Act IV") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(6, "qfwDurance");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2UnitDataPlayerStrc * pData = D2Common::Units::GetPlayerData(tPlayer.pUnit);
    REQUIRE(d2game_items::GiveItem(tPlayer.pUnit, "qey", 0, 0, true) != nullptr);
    REQUIRE(d2game_items::GiveItem(tPlayer.pUnit, "qhr", 0, 0, true) != nullptr);
    REQUIRE(d2game_items::GiveItem(tPlayer.pUnit, "qbr", 0, 0, true) != nullptr);
    // The flail on the cursor: sRemoveItemFromInventory clears the cursor.
    D2UnitStrc * pFlail = d2game_items::GroundItem("qf1");
    REQUIRE(pFlail != nullptr);
    const bool bOnCursor = d2game_items::PickUp(tPlayer.pUnit, pFlail);
    if (!bOnCursor) {
        d2game_items::FreeGround(pFlail);
    }
    const int nItems = d2game_items::CountItems(tPlayer.pUnit);

    pData->bCutscenePending = 0;
    tPlayer.Drain();
    Q::HellPortalActChange(pGame, tPlayer.pUnit, LEVEL_DuranceOfHateLevel3, nullptr);
    CHECK(Has(pRecord, QUEST_KhalimsWill, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_KhalimsWill, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_AbleGoToAct4, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_AbleGoToAct4, QUESTSTATE_JustCompleted));
    for (uint32_t nCode : {0x20796571u, 0x20726871u, 0x20726271u}) {  // "qey ", "qhr ", "qbr "
        CHECK(D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, nCode) == nullptr);
    }
    if (bOnCursor) {
        CHECK(D2Common::INVENTORY::Inventory::INVENTORYGetHandItem(tPlayer.pUnit->pInventory) == nullptr);
    }
    CHECK(d2game_items::CountItems(tPlayer.pUnit) == nItems - 3);
    std::vector<uint8_t> a = tPlayer.Drain();
    std::vector<uint8_t> aGo = FindGoToAct(a);
    REQUIRE(aGo.size() == 2);
    CHECK(aGo[1] == 4);
    CHECK(FindPacket(a, 0x28, 0x67).size() == 0x67);
    std::vector<uint8_t> aWelcome = Welcome(tPlayer, ACT_III);
    REQUIRE(aWelcome.size() == 0x1a);
    const std::vector<int> aAct3 = {0xf5, 0xfc, 0xfd, 0xfe, 0xff, 0x108, 0x129};
    CHECK(WelcomeIds(aWelcome) == aAct3);
    // Done: nothing more.
    pData->bCutscenePending = 0;
    Q::HellPortalActChange(pGame, tPlayer.pUnit, LEVEL_DuranceOfHateLevel3, nullptr);
    CHECK(tPlayer.Drain().empty());
    // Khalim's Will done before, Act IV not yet: only the Act IV bits; bCutscenePending set keeps
    // CanGoToAct back.
    QR::UnsetQuestState(pRecord, QUEST_AbleGoToAct4, QUESTSTATE_Completed);
    QR::UnsetQuestState(pRecord, QUEST_KhalimsWill, QUESTSTATE_JustCompleted);
    pData->bCutscenePending = 1;
    Q::HellPortalActChange(pGame, tPlayer.pUnit, LEVEL_DuranceOfHateLevel3, nullptr);
    CHECK(Has(pRecord, QUEST_AbleGoToAct4, QUESTSTATE_Completed));
    CHECK(!Has(pRecord, QUEST_KhalimsWill, QUESTSTATE_JustCompleted));
    a = tPlayer.Drain();
    CHECK(FindGoToAct(a).empty());

    // Any other level goes to A3Q7::HandleKhalimsWillCompletion: The Guardian's Mephisto modes to 2.
    D2QuestDataA3Q6Strc * pA3Q6 = Quest(pGame, QUESTINT_TheGuardian)->pQuestSpecificData.pA3Q6;
    pA3Q6->nMephistoApproachMode = 0;
    pA3Q6->nMephistoAnimMode = 0;
    pA3Q6->bBridgeObjectValid = 0;
    pA3Q6->bBridge2Valid = 0;
    Q::HellPortalActChange(pGame, tPlayer.pUnit, LEVEL_DuranceOfHateLevel1, nullptr);
    CHECK(pA3Q6->nMephistoApproachMode == 2);
    CHECK(pA3Q6->nMephistoAnimMode == 2);
}

TEST_CASE("quests: framework ItemRewardItemInInventory gives identified full-durability items, dropped when full") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "qfwReward");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    const std::vector<uint32_t> aGround = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
    // An unknown code gives nothing (@005466b0).
    CHECK(Q::ItemRewardItemInInventory(pGame, tPlayer.pUnit, 0x7a7a7a7a, 0, QUALITY_NORMAL, 1) == nullptr);
    // A magic ring goes into the inventory identified, at the given item level.
    D2UnitStrc * pRing = Q::ItemRewardItemInInventory(pGame, tPlayer.pUnit, 0x206e6972, 12, QUALITY_MAGIC, 0);  // "rin "
    REQUIRE(pRing != nullptr);
    CHECK(D2Common::ITEMS::Items::CheckItemFlag(pRing, ITEMFLAG_IDENTIFIED, 0, (char *)"") != 0);
    CHECK(D2Common::ITEMS::Items::GetItemDataItemLevel(pRing) == 12);
    CHECK(D2Common::INVENTORY::Inventory::GetFirstItem(tPlayer.pUnit->pInventory) != nullptr);
    CHECK(UnitGetMode(pRing) == eD2ItemAnimMode_ns::Container);
    // A hand axe at full durability.
    D2UnitStrc * pAxe = Q::ItemRewardItemInInventory(pGame, tPlayer.pUnit, 0x20786168, 0, QUALITY_NORMAL, 0);  // "hax "
    REQUIRE(pAxe != nullptr);
    const int32_t nMax = D2Common::Stats::StatsEx::GetMaxDurabilityFromUnit(pAxe);
    CHECK(nMax > 0);
    CHECK(D2Common::Stats::StatsEx::GetUnitStat(pAxe, UNITSTAT_durability, 0) == nMax);

    // Fill the grid with rings; the first one that does not fit is deleted (null) without bMustDrop.
    int nGiven = 0;
    D2UnitStrc * pLast = nullptr;
    for (int i = 0; i < 48; i++) {
        pLast = Q::ItemRewardItemInInventory(pGame, tPlayer.pUnit, 0x206e6972, 1, QUALITY_NORMAL, 0);
        if (!pLast) {
            break;
        }
        nGiven++;
    }
    REQUIRE(pLast == nullptr);
    CHECK(nGiven > 0);
    const int nItems = d2game_items::CountItems(tPlayer.pUnit);
    const size_t nUnits = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM).size();
    CHECK(Q::ItemRewardItemInInventory(pGame, tPlayer.pUnit, 0x206e6972, 1, QUALITY_NORMAL, 0) == nullptr);
    CHECK(D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM).size() == nUnits);  // the refused ring was freed
    // With bMustDrop it lands on the floor near the player instead.
    D2UnitStrc * pDropped = Q::ItemRewardItemInInventory(pGame, tPlayer.pUnit, 0x206e6972, 1, QUALITY_NORMAL, 1);
    REQUIRE(pDropped != nullptr);
    CHECK(d2game_items::CountItems(tPlayer.pUnit) == nItems);
    CHECK(D2Common::Units::UnitGetRoom(pDropped) != nullptr);
    CHECK(D2GamePlayersTest::RemoveGroundItemsExcept(pGame, aGround) >= 1);
}

TEST_CASE("quests: framework party credit, the client quest-item message and the warp conditions") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qfwCredit");
    REQUIRE(tPlayer.Ok());
    TestPlayer tOther(2, "qfwCredit2", tPlayer);
    REQUIRE(tOther.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pOther = Record(tOther);

    // SetSuccessFinishStates @005455f0: every listed player still in the game gets JustCompleted +
    // RewardAwaits, unless already Completed or RewardAwaits; unknown GUIDs are skipped.
    D2QuestGUIDStrc tList;
    memset(&tList, 0, sizeof(tList));
    Q::SetSuccessFinishStates(pGame, &tList, QUEST_ToolsOfTheTrade, 0);  // empty list
    CHECK(!Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits));
    Q::AddPlayerToList(&tList, (int)UnitGetId(tPlayer.pUnit));
    Q::AddPlayerToList(&tList, 0x7ffffff0);
    Q::AddPlayerToList(&tList, (int)UnitGetId(tOther.pUnit));
    Set(pOther, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed);
    Q::SetSuccessFinishStates(pGame, &tList, QUEST_ToolsOfTheTrade, 0x14);
    CHECK(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits));
    CHECK(!Has(pOther, QUEST_ToolsOfTheTrade, QUESTSTATE_JustCompleted));
    CHECK(!Has(pOther, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits));
    QR::UnsetQuestState(pOther, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed);
    Set(pOther, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits);
    Q::SetSuccessFinishStates(pGame, &tList, QUEST_ToolsOfTheTrade, 0);
    CHECK(!Has(pOther, QUEST_ToolsOfTheTrade, QUESTSTATE_JustCompleted));

    // SetRewardAndFinishFlags @00545530 sets nothing: with RewardAwaits and Completed it removes the
    // player from the quest's list.
    D2QuestDataStrc * pTools = Quest(pGame, QUESTINT_ToolsOfTheTrade);
    Q::SetPlayerCountToZero(&pTools->sQuestGUID);
    Q::AddPlayerToList(&pTools->sQuestGUID, (int)UnitGetId(tPlayer.pUnit));
    D2QuestArgStrc tArg = MakeArg(pGame, 0, tPlayer.pUnit, nullptr);
    Q::SetRewardAndFinishFlags(pTools, &tArg);  // RewardAwaits, not Completed
    CHECK(pTools->sQuestGUID.nPlayerCount == 1);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed);
    Q::SetRewardAndFinishFlags(pTools, &tArg);
    CHECK(pTools->sQuestGUID.nPlayerCount == 0);
    QR::UnsetQuestState(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits);
    Q::AddPlayerToList(&pTools->sQuestGUID, (int)UnitGetId(tPlayer.pUnit));
    Q::SetRewardAndFinishFlags(pTools, &tArg);  // no reward waiting
    CHECK(pTools->sQuestGUID.nPlayerCount == 1);

    // HandleClientQuestMessage @00544840: the deciphered scroll ("bkd ") held asks for the stone
    // order, 0x50 type 4 with each stone minus 0x11; other items, unknown GUIDs and items not held
    // send nothing.
    D2QuestDataStrc * pCain = Quest(pGame, QUESTINT_TheSearchForCain);
    D2QuestDataA1Q4Strc * pA1Q4 = pCain->pQuestSpecificData.pA1Q4;
    pA1Q4->sSub.bStoneOrderRolled = 1;
    int16_t * pStones = (int16_t *)pA1Q4;  // D2QuestDataA1Q4StonesStrc aStones[5] at +0 (A1Q4.cpp)
    const int16_t aOrder[5] = {0x13, 0x11, 0x15, 0x12, 0x14};
    memcpy(pStones, aOrder, sizeof(aOrder));
    D2UnitStrc * pScroll = d2game_items::GiveItem(tPlayer.pUnit, "bkd", 0, 0, true);
    REQUIRE(pScroll != nullptr);
    tPlayer.Drain();
    Q::HandleClientQuestMessage(pGame, tPlayer.pUnit, UnitGetId(pScroll));
    std::vector<uint8_t> a = tPlayer.Drain();
    REQUIRE(a.size() == 0xf);
    CHECK(a[0] == 0x50);
    CHECK(ReadU16(&a[1]) == 4);
    const uint16_t aWant[5] = {2, 0, 4, 1, 3};
    for (int i = 0; i < 5; i++) {
        CHECK(ReadU16(&a[3 + 2 * i]) == aWant[i]);
    }
    tOther.Drain();
    Q::HandleClientQuestMessage(pGame, tOther.pUnit, UnitGetId(pScroll));  // not tOther's
    Q::HandleClientQuestMessage(pGame, tPlayer.pUnit, 0x7ffffff0);
    for (D2UnitStrc * pItem = D2Common::INVENTORY::Inventory::GetFirstItem(tPlayer.pUnit->pInventory); pItem;
         pItem = D2Common::INVENTORY::Inventory::GetNextItem(pItem)) {
        if (pItem != pScroll) {
            Q::HandleClientQuestMessage(pGame, tPlayer.pUnit, UnitGetId(pItem));  // a starting item
            break;
        }
    }
    CHECK(tPlayer.Drain().empty());
    CHECK(FindPacket(tOther.Drain(), 0x50, 0xf).empty());
    Q::RemoveQuestItemFromPlayer(pGame, tPlayer.pUnit, 0x20646b62);
    CHECK(D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, 0x20646b62) == nullptr);

    // Unknown2 @005451b0: 1 when an inventory item's ItemsTxt dwBitfield1 has bit 2.
    uint32_t nExpected = 0;
    for (D2UnitStrc * pItem = D2Common::INVENTORY::Inventory::GetFirstItem(tPlayer.pUnit->pInventory); pItem;
         pItem = D2Common::INVENTORY::Inventory::GetNextItem(pItem)) {
        D2UnitStrc * pCarried = D2Common::INVENTORY::Inventory::GetCarriedItem(pItem);
        if (pCarried && (D2Common::DATATBLS::ItemTbls::ItemsGetLine(pCarried->nClassId)->dwBitfield1 & 2)) {
            nExpected = 1;
        }
    }
    CHECK(Q::Unknown2(tPlayer.pUnit) == nExpected);

    // CheckSpecialLevelCondition @00545b80, one arm per warp (docs/quests.md, "Direct hooks").
    D2QuestDataStrc * pTombs = Quest(pGame, QUESTINT_TheSevenTombs);
    pTombs->bIsNotIntroduction = 1;
    pTombs->pQuestSpecificData.pA2Q6->bPortalCreated = 0;
    CHECK(Q::CheckSpecialLevelCondition(pGame, tPlayer.pUnit, LEVEL_None, LEVEL_DurielsLair) == 1);
    pTombs->pQuestSpecificData.pA2Q6->bPortalCreated = 1;
    CHECK(Q::CheckSpecialLevelCondition(pGame, tPlayer.pUnit, LEVEL_None, LEVEL_DurielsLair) == 0);
    pTombs->bIsNotIntroduction = 0;
    pTombs->pQuestSpecificData.pA2Q6->bPortalCreated = 0;
    CHECK(Q::CheckSpecialLevelCondition(pGame, tPlayer.pUnit, LEVEL_None, LEVEL_DurielsLair) == 0);
    D2QuestDataStrc * pTemple = Quest(pGame, QUESTINT_TheBlackenedTemple);
    pTemple->pQuestSpecificData.pA3Q5->bOrbSmashed = 0;
    CHECK(Q::CheckSpecialLevelCondition(pGame, tPlayer.pUnit, LEVEL_None, LEVEL_DuranceOfHateLevel1) == 1);
    pTemple->pQuestSpecificData.pA3Q5->bOrbSmashed = 1;
    CHECK(Q::CheckSpecialLevelCondition(pGame, tPlayer.pUnit, LEVEL_None, LEVEL_DuranceOfHateLevel1) == 0);
    D2QuestDataStrc * pRite = Quest(pGame, QUESTINT_RiteOfPassage);
    pRite->bIsNotIntroduction = 1;
    pRite->pQuestSpecificData.pA5Q5->bAncientsDefeated = 0;
    CHECK(Q::CheckSpecialLevelCondition(pGame, tPlayer.pUnit, LEVEL_ArreatSummit, LEVEL_TheWorldstoneKeepLevel1) == 1);
    CHECK(Q::CheckSpecialLevelCondition(pGame, tPlayer.pUnit, LEVEL_ArreatSummit, LEVEL_AncientsWay) == 1);
    CHECK(Q::CheckSpecialLevelCondition(pGame, tPlayer.pUnit, LEVEL_DuranceOfHateLevel1, LEVEL_TheWorldstoneKeepLevel1) == 0);
    pRite->pQuestSpecificData.pA5Q5->bAncientsDefeated = 1;
    CHECK(Q::CheckSpecialLevelCondition(pGame, tPlayer.pUnit, LEVEL_ArreatSummit, LEVEL_TheWorldstoneKeepLevel1) == 0);
    pRite->bIsNotIntroduction = 0;
    pRite->pQuestSpecificData.pA5Q5->bAncientsDefeated = 0;
    CHECK(Q::CheckSpecialLevelCondition(pGame, tPlayer.pUnit, LEVEL_ArreatSummit, LEVEL_TheWorldstoneKeepLevel1) == 0);
    D2QuestDataA5Q6Strc * pA5Q6 = Quest(pGame, QUESTINT_EveOfDestruction)->pQuestSpecificData.pA5Q6;
    pA5Q6->bAcceptedQuest = 1;
    CHECK(Q::CheckSpecialLevelCondition(pGame, tPlayer.pUnit, LEVEL_None, LEVEL_TheWorldstoneChamber) == 0);
    pA5Q6->bAcceptedQuest = 0;
    CHECK(Q::CheckSpecialLevelCondition(pGame, tPlayer.pUnit, LEVEL_None, LEVEL_TheWorldstoneChamber) == 1);
    CHECK(Q::CheckSpecialLevelCondition(pGame, tPlayer.pUnit, LEVEL_None, LEVEL_BloodMoor) == 0);
    // IsPortalFromDuriel @00545830: only Duriel's Lair asks A2Q7; nothing in progress gives 0.
    POINT tPoint = {0, 0};
    D2RoomStrc * pRoom = nullptr;
    pTombs->pQuestSpecificData.pA2Q6->bPortalSpawnInProgress = 0;
    CHECK(Q::IsPortalFromDuriel(pGame, &tPoint, LEVEL_DurielsLair, &pRoom) == 0);
    CHECK(Q::IsPortalFromDuriel(pGame, &tPoint, LEVEL_BloodMoor, &pRoom) == 0);
}

TEST_CASE("quests: framework CheckNearbyPrisoners finds a dead prisoner in the rooms around the player") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qfwPrisoner");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    d2game_units::UnitScope tUnits;
    // @00588e10: a monster of class 0x1b2 in mode Dead in the player's room or an adjacent one.
    CHECK(Q::CheckNearbyPrisoners(pGame, tPlayer.pUnit, nullptr) == 0);
    D2UnitStrc * pPrisoner = MonsterNear(tPlayer, 0x1b2);
    REQUIRE(pPrisoner != nullptr);
    CHECK(Q::CheckNearbyPrisoners(pGame, tPlayer.pUnit, nullptr) == 0);  // alive
    const uD2UnitMode tWas = pPrisoner->eAnimMode;
    pPrisoner->eAnimMode.eMonsterMode = eD2MonsterAnimMode_ns::Dead;
    CHECK(Q::CheckNearbyPrisoners(pGame, tPlayer.pUnit, nullptr) == 1);
    // No unit: the single-player first client, else the fallback unit.
    D2UnitStrc * pExpected = tPlayer.pUnit;
    if (pGame->nGameType == SGAMETYPE_SINGLEPLAYER) {
        D2ClientStrc * pFirst = D2Game::GAME::Clients::GetFirstClientOfGame(pGame);
        if (pFirst && D2Game::GAME::Clients::ClientGetControlUnit(pFirst, 0)) {
            pExpected = D2Game::GAME::Clients::ClientGetControlUnit(pFirst, 0);
        }
    }
    if (pExpected == tPlayer.pUnit) {
        CHECK(Q::CheckNearbyPrisoners(pGame, nullptr, tPlayer.pUnit) == 1);
    }
    pPrisoner->eAnimMode = tWas;
}
