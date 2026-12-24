// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q3 Blade of the Old Religion (Source/D2Game/Quests/A3Q3.cpp): Hratli's request, the Gidbinn altar
// and its serpent pack, Ormus' and Asheara's rewards, the journal filters, driven through their
// callbacks with players in the shared game. Expected values are the branches of the 1.14d callbacks
// and docs/quests.md (record 19, internal 17, Gidbinn "g33 ", Completed needs both Step0x07 and 0x08).
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Game/Quests/A3Q3.h"
#include "Source/D2Headers/D2OriginalLimits.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q3 = D2Game::Quests::QUESTS::A3Q3;

D2QuestDataStrc * Blade(TestPlayer & tPlayer) {
    return Quest(tPlayer.pGame, QUESTINT_BladeOfTheOldReligion);
}

}  // namespace

TEST_CASE("quests: A3Q3 status filter journal codes") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BladeStatus");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Blade(tPlayer);
    D2QuestDataA3Q3Strc * pBlock = pQuest->pQuestSpecificData.pA3Q3;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    memset(pBlock, 0, sizeof(*pBlock));
    BYTE nCode = 0x55;
    auto Code = [&]() {
        CHECK(A3Q3::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nCode));
        return (int)nCode;
    };
    CHECK(Code() == 0);
    Set(pRecord, QUEST_AbleGoToAct3, QUESTSTATE_Completed);
    CHECK(Code() == 0);
    // Step0x02 -> 1, Step0x03 -> 2, Step0x04 -> 2, or 3 once the Gidbinn dropped.
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x02);
    CHECK(Code() == 1);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x03);
    CHECK(Code() == 2);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x04);
    CHECK(Code() == 2);
    pBlock->bSerpentItemDropped = 1;
    CHECK(Code() == 3);
    // Step0x06: 5 until Step0x07; with 0x07 and not 0x08 -> 6; with both nothing more (0).
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06);
    CHECK(Code() == 5);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x07);
    CHECK(Code() == 6);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x08);
    CHECK(Code() == 0);
    // The Gidbinn lost with its carrier: 8 single player, 7 otherwise.
    pBlock->bQuestItemLost = 1;
    CHECK(Code() == (tPlayer.pGame->nGameType == SGAMETYPE_SINGLEPLAYER ? 8 : 7));
    // Holding the Gidbinn: 4.
    REQUIRE(GiveQuestItem(tPlayer, kGidbinn) != nullptr);
    CHECK(Code() == 4);
    TakeQuestItem(tPlayer, kGidbinn);
    // Completed: 0xb, just now 0xd.
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed);
    CHECK(Code() == 0xb);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_JustCompleted);
    CHECK(Code() == 0xd);
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
    ClearSlot(pRecord, QUEST_AbleGoToAct3);
}

TEST_CASE("quests: A3Q3 active filter and gossip for Hratli, Ormus and Asheara") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BladeTalk");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Blade(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tHratli(tPlayer, kHratli);
    ScopedNpc tOrmus(tPlayer, kOrmus);
    ScopedNpc tAsheara(tPlayer, kAsheara);
    REQUIRE(tHratli.Get() != nullptr);
    REQUIRE(tOrmus.Get() != nullptr);
    REQUIRE(tAsheara.Get() != nullptr);
    auto Active = [&](int nNpc) { return A3Q3::ActiveFilter(pQuest, nNpc, tPlayer.pUnit, pRecord, nullptr); };
    auto Talk = [&](UNIT * pNpc) { return Gossip(A3Q3::NpcActivateCallback, pQuest, tPlayer, pNpc); };
    auto Rows = [&](int nRow, int nNpc) { return GossipStrings(pQuest, nRow, nNpc); };

    // State 1: Hratli active; state rows {-1, 0, 1, 2, 3, 4} by state.
    pQuest->nStateFlag = 1;
    CHECK(Active(kHratli));
    CHECK_FALSE(Active(kOrmus));
    CHECK_FALSE(Active(kAsheara));
    CHECK_FALSE(Active(kAlkor));
    CHECK(Talk(tHratli.Get()) == Rows(0, kHratli));
    pQuest->nStateFlag = 3;
    CHECK_FALSE(Active(kHratli));
    CHECK(Talk(tHratli.Get()) == Rows(2, kHratli));
    pQuest->nStateFlag = 0;
    CHECK(Talk(tHratli.Get()).empty());
    pQuest->nStateFlag = 4;
    CHECK(Talk(tHratli.Get()).empty());
    // The Gidbinn in hand: Ormus active; with Step0x05 (and not 0x08) row 3; without Step0x05 nothing
    // at state 2 (a holder hears no state line).
    pQuest->nStateFlag = 2;
    REQUIRE(GiveQuestItem(tPlayer, kGidbinn) != nullptr);
    CHECK(Active(kOrmus));
    CHECK_FALSE(Active(kHratli));
    CHECK(Talk(tOrmus.Get()).empty());
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x05);
    CHECK(Talk(tOrmus.Get()) == Rows(3, kOrmus));
    TakeQuestItem(tPlayer, kGidbinn);
    // Step0x05 without the item: row 4.
    CHECK(Talk(tOrmus.Get()) == Rows(4, kOrmus));
    // Step0x06: Ormus row 6 and active until Step0x08; Asheara row 5 and active until Step0x07.
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06);
    CHECK(Active(kOrmus));
    CHECK(Active(kAsheara));
    CHECK(Talk(tOrmus.Get()) == Rows(6, kOrmus));
    CHECK(Talk(tAsheara.Get()) == Rows(5, kAsheara));
    // Another npc (Hratli) at Step0x06: row 5 while 0x07 is missing.
    CHECK(Talk(tHratli.Get()) == Rows(5, kHratli));
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x07);
    CHECK_FALSE(Active(kAsheara));
    // Asheara with 0x07 but not 0x08: row 6; Hratli likewise.
    CHECK(Talk(tAsheara.Get()) == Rows(6, kAsheara));
    CHECK(Talk(tHratli.Get()) == Rows(6, kHratli));
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x08);
    CHECK_FALSE(Active(kOrmus));
    CHECK(Talk(tOrmus.Get()).empty());
    // Ormus at 0x06 + 0x08 without 0x07: row 5.
    Unset(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x07);
    CHECK(Talk(tOrmus.Get()) == Rows(5, kOrmus));
    // Completed: row 4 for participants, nothing for others; never active.
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed);
    CHECK_FALSE(Active(kHratli));
    CHECK(Talk(tOrmus.Get()).empty());
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    CHECK(Talk(tOrmus.Get()) == Rows(4, kOrmus));
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
}

TEST_CASE("quests: A3Q3 Hratli's request, the deactivate journal and leaving the docks") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BladeAccept");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Blade(tPlayer);
    D2QuestDataA3Q3Strc * pBlock = pQuest->pQuestSpecificData.pA3Q3;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->bInThisGame = 1;
    pQuest->nStateFlag = 1;
    // Hratli 0x23b: state 2 (a3q3.cpp:0x293), accepted (+0x01).
    D2QuestArgStrc tWrong = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kHratli, 0x23c);
    A3Q3::ScrollMessageCallback(pQuest, &tWrong);
    CHECK(pQuest->nStateFlag == 1);
    D2QuestArgStrc tAccept = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kHratli, 0x23b);
    A3Q3::ScrollMessageCallback(pQuest, &tAccept);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pBlock->bAcceptedQuest);
    // NpcDeactivateCallback (it reads the block as A2Q3's, +0x01 as the armed flag): Hratli -> journal
    // 2, flag cleared, PlayerUpdateBladeState at state 2 writes Step0x03.
    ScopedNpc tHratli(tPlayer, kHratli);
    ScopedNpc tOrmus(tPlayer, kOrmus);
    REQUIRE(tHratli.Get() != nullptr);
    REQUIRE(tOrmus.Get() != nullptr);
    D2QuestArgStrc tDeact = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tHratli.Get());
    A3Q3::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK_FALSE(pBlock->bAcceptedQuest);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x03));
    // Ormus with +0x07 set: +0x07 cleared, +0x06 set.
    pBlock->bGidbinnBroughtToOrmus = 1;
    pBlock->bAltarCanBeActivated = 0;
    tDeact.pTarget = tOrmus.Get();
    A3Q3::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pBlock->bGidbinnBroughtToOrmus == 0);
    CHECK(pBlock->bAltarCanBeActivated == 1);

    // ChangedLevelCallback: entering 0x4e (Flayer Jungle, level 78) at state 0 -> 1.
    pQuest->nStateFlag = 0;
    D2QuestArgStrc tEnter = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x4d, 0x4e);
    A3Q3::ChangedLevelCallback(pQuest, &tEnter);
    CHECK(pQuest->nStateFlag == 1);
    // Leaving 0x4b at state 2: state 3 (a3q3.cpp:0x1e2).
    pQuest->nStateFlag = 2;
    D2QuestArgStrc tLeave = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x4b, 0x4c);
    A3Q3::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    // Finished in a previous game: stays at 2.
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_FinishedInPreviousGame);
    A3Q3::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    // At state 5 the quest goes inactive.
    pQuest->nStateFlag = 5;
    pQuest->bIsActive = 1;
    A3Q3::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->bIsActive == 0);
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
}

TEST_CASE("quests: A3Q3 Ormus takes the Gidbinn, credits the party and locks the others") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BladeOrmus");
    TestPlayer tMate(0, "qa3BladeMate");
    TestPlayer tAway(4, "qa3BladeAway");
    REQUIRE(tPlayer.Ok());
    REQUIRE(tMate.Ok());
    REQUIRE(tAway.Ok());
    REQUIRE(ToKurast(tPlayer));
    REQUIRE(ToKurast(tMate));
    ScopedParty tParty(tPlayer, tMate);
    REQUIRE(tParty.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Blade(tPlayer);
    D2QuestDataA3Q3Strc * pBlock = pQuest->pQuestSpecificData.pA3Q3;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->bInThisGame = 1;
    pQuest->nStateFlag = 4;
    REQUIRE(GiveQuestItem(tPlayer, kGidbinn) != nullptr);
    pBlock->nBladeItemCount = 1;
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x05);
    // Ormus 0x24b: Gidbinn taken, count down, Step0x06 for the player and the Act III party member;
    // the player in Act I without the item is locked out; the game's JustCompleted; journal 0xd;
    // state 5 (a3q3.cpp:0x26d).
    D2QuestArgStrc tGive = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kOrmus, 0x24b);
    A3Q3::ScrollMessageCallback(pQuest, &tGive);
    CHECK_FALSE(Holds(tPlayer, kGidbinn));
    CHECK(pBlock->nBladeItemCount == 0);
    CHECK(pBlock->bGidbinnBroughtToOrmus == 1);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06));
    CHECK(Has(Record(tMate), QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06));
    CHECK_FALSE(Has(Record(tMate), QUEST_BladeOfTheOldReligion, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(Has(Record(tAway), QUEST_BladeOfTheOldReligion, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(GameFlag(tPlayer.pGame, QUEST_BladeOfTheOldReligion, QUESTSTATE_JustCompleted));
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(pQuest->nStateFlag == 5);

    // Ormus 0x251 at Step0x06: Step0x08 and a rare ring ("rin ", ilvl 0x15 in normal) in the
    // inventory; not Completed before Asheara's Step0x07.
    D2QuestArgStrc tRing = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kOrmus, 0x251);
    A3Q3::ScrollMessageCallback(pQuest, &tRing);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x08));
    UNIT * pRing = D2Game::ITEMS::Items::Drop::HasQuestItem(tPlayer.pGame, tPlayer.pUnit, 0x206e6972);
    REQUIRE(pRing != nullptr);
    CHECK(D2Common::ITEMS::Items::ITEMSDataGetModType(pRing) == QUALITY_RARE);
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed));
    TakeQuestItem(tPlayer, 0x206e6972);
    // A second 0x251 does nothing (Step0x08 already set).
    A3Q3::ScrollMessageCallback(pQuest, &tRing);
    CHECK_FALSE(Holds(tPlayer, 0x206e6972));
    // Asheara 0x24d: Step0x07, and with 0x08 already set JustCompleted + Completed and listed.
    D2QuestArgStrc tMerc = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAsheara, 0x24d);
    A3Q3::ScrollMessageCallback(pQuest, &tMerc);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x07));
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_JustCompleted));
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    // Completed: further messages are ignored.
    pQuest->nStateFlag = 3;
    D2QuestArgStrc tAgain = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kHratli, 0x23b);
    A3Q3::ScrollMessageCallback(pQuest, &tAgain);
    CHECK(pQuest->nStateFlag == 3);
}

TEST_CASE("quests: A3Q3 Asheara first, then Ormus' ring completes; empty-handed Ormus still journals") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BladeRing");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Blade(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    // Ormus 0x24b without the Gidbinn, not introduced: journal 0xd only, no state change.
    pQuest->bInThisGame = 0;
    pQuest->nStateFlag = 2;
    D2QuestArgStrc tGive = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kOrmus, 0x24b);
    A3Q3::ScrollMessageCallback(pQuest, &tGive);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(pQuest->nStateFlag == 2);
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06));
    // Ormus 0x251 before Step0x06: nothing.
    D2QuestArgStrc tRing = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kOrmus, 0x251);
    A3Q3::ScrollMessageCallback(pQuest, &tRing);
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x08));
    // Asheara 0x24d: Step0x07; a second time nothing new; not Completed without 0x08.
    D2QuestArgStrc tMerc = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAsheara, 0x24d);
    A3Q3::ScrollMessageCallback(pQuest, &tMerc);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x07));
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed));
    A3Q3::ScrollMessageCallback(pQuest, &tMerc);
    // Another Asheara line, or another npc: nothing.
    D2QuestArgStrc tOther = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAsheara, 0x24e);
    A3Q3::ScrollMessageCallback(pQuest, &tOther);
    D2QuestArgStrc tAlkor = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAlkor, 0x24d);
    A3Q3::ScrollMessageCallback(pQuest, &tAlkor);
    // Ormus 0x251 at Step0x06 with Step0x07: the ring, then Completed and listed.
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06);
    A3Q3::ScrollMessageCallback(pQuest, &tRing);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x08));
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed));
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    CHECK(Holds(tPlayer, 0x206e6972));
    TakeQuestItem(tPlayer, 0x206e6972);
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
}

TEST_CASE("quests: A3Q3 per-player blade state, the notify and the party step") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BladeWriters");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Blade(tPlayer);
    D2QuestDataA3Q3Strc * pBlock = pQuest->pQuestSpecificData.pA3Q3;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    memset(pBlock, 0, sizeof(*pBlock));
    // PlayerUpdateBladeState: state 2 -> Step0x03; the Gidbinn dropped -> Step0x04 and, without
    // Step0x03, Step0x02; holding it -> Step0x05; Step0x06 or Completed stop it.
    pQuest->nStateFlag = 1;
    A3Q3::PlayerUpdateBladeState(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x03));
    pBlock->bSerpentItemDropped = 1;
    A3Q3::PlayerUpdateBladeState(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x04));
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x02));
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x03);
    A3Q3::PlayerUpdateBladeState(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x04));
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x02));
    pBlock->bSerpentItemDropped = 0;
    pQuest->nStateFlag = 2;
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
    A3Q3::PlayerUpdateBladeState(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x03));
    REQUIRE(GiveQuestItem(tPlayer, kGidbinn) != nullptr);
    A3Q3::PlayerUpdateBladeState(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x05));
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06);
    A3Q3::PlayerUpdateBladeState(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x05));
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed);
    A3Q3::PlayerUpdateBladeState(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x05));
    TakeQuestItem(tPlayer, kGidbinn);
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);

    // PlayerNotifyCompleted: unfinished -> 0x5D of internal 17; Completed without transient -> none.
    tPlayer.Drain();
    A3Q3::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(HasQuestState(tPlayer.Drain(), QUESTINT_BladeOfTheOldReligion));
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_FinishedInPreviousGame);
    A3Q3::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(HasQuestState(tPlayer.Drain(), QUESTINT_BladeOfTheOldReligion));
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_JustCompleted);
    A3Q3::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(HasQuestState(tPlayer.Drain(), QUESTINT_BladeOfTheOldReligion));
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);

    // PlayerCheckInAct3SetStep06: an Act III player without progress gets Step0x06; any of
    // Completed/0x06/0x08/0x07 stops it.
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x08);
    A3Q3::PlayerCheckInAct3SetStep06(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06));
    Unset(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x08);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x07);
    A3Q3::PlayerCheckInAct3SetStep06(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06));
    Unset(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x07);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed);
    A3Q3::PlayerCheckInAct3SetStep06(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06));
    Unset(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed);
    A3Q3::PlayerCheckInAct3SetStep06(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06));
    A3Q3::PlayerCheckInAct3SetStep06(tPlayer.pGame, tPlayer.pUnit, nullptr);
    // PlayerCheckBladeQuestCannotComplete: progress or the item spare the player.
    A3Q3::PlayerCheckBladeQuestCannotComplete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_CannotCompleteQuestInGame));
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x08);
    A3Q3::PlayerCheckBladeQuestCannotComplete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    Unset(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x08);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x07);
    A3Q3::PlayerCheckBladeQuestCannotComplete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    Unset(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x07);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed);
    A3Q3::PlayerCheckBladeQuestCannotComplete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    Unset(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed);
    REQUIRE(GiveQuestItem(tPlayer, kGidbinn) != nullptr);
    A3Q3::PlayerCheckBladeQuestCannotComplete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_CannotCompleteQuestInGame));
    TakeQuestItem(tPlayer, kGidbinn);
    A3Q3::PlayerCheckBladeQuestCannotComplete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_CannotCompleteQuestInGame));
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
}

TEST_CASE("quests: A3Q3 Gidbinn pickup, carrier counts and the rejoin restore") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BladeItem");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Blade(tPlayer);
    D2QuestDataA3Q3Strc * pBlock = pQuest->pQuestSpecificData.pA3Q3;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    memset(pBlock, 0, sizeof(*pBlock));
    UNIT * pGidbinn = GiveQuestItem(tPlayer, kGidbinn);
    REQUIRE(pGidbinn != nullptr);
    // ItemPickedUpCallback with the Gidbinn, introduced: Step0x09 once, state 4, journal 3; the blade
    // state sync gives the holder Step0x05.
    pQuest->bInThisGame = 1;
    pQuest->nStateFlag = 3;
    D2QuestArgStrc tPick = MakeArg(tPlayer.pGame, 4, tPlayer.pUnit, pGidbinn);
    A3Q3::ItemPickedUpCallback(pQuest, &tPick);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x09));
    CHECK(pQuest->nStateFlag == 4);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x05));
    // Not introduced: only the sync.
    pQuest->bInThisGame = 0;
    pQuest->nStateFlag = 2;
    A3Q3::ItemPickedUpCallback(pQuest, &tPick);
    CHECK(pQuest->nStateFlag == 2);
    pQuest->bInThisGame = 1;

    // PlayerDroppedWithQuestItemCallback: the last Gidbinn after the drop, below state 5 -> lost.
    pBlock->nBladeItemCount = 1;
    pBlock->bSerpentItemDropped = 1;
    D2QuestArgStrc tDrop = MakeArg(tPlayer.pGame, 9, tPlayer.pUnit, pGidbinn);
    A3Q3::PlayerDroppedWithQuestItemCallback(pQuest, &tDrop);
    CHECK(pBlock->nBladeItemCount == 0);
    CHECK(pBlock->bQuestItemLost == 1);
    // Another item: ignored.
    REQUIRE(GiveQuestItem(tPlayer, kTome) != nullptr);
    tDrop.pTarget = D2Game::ITEMS::Items::Drop::HasQuestItem(tPlayer.pGame, tPlayer.pUnit, kTome);
    pBlock->nBladeItemCount = 3;
    A3Q3::PlayerDroppedWithQuestItemCallback(pQuest, &tDrop);
    CHECK(pBlock->nBladeItemCount == 3);
    TakeQuestItem(tPlayer, kTome);
    // PlayerJoinedGameCallback: a holder raises the count; back to one clears the lost flag.
    pBlock->nBladeItemCount = 0;
    D2QuestArgStrc tJoin = MakeArg(tPlayer.pGame, 0xe, tPlayer.pUnit, nullptr);
    A3Q3::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pBlock->nBladeItemCount == 1);
    CHECK(pBlock->bQuestItemLost == 0);

    // PlayerStartedGameCallback: holding it -> count up, 4/4.
    D2QuestArgStrc tStart = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    pBlock->nBladeItemCount = 0;
    pQuest->nStateFlag = 0;
    A3Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->nBladeItemCount == 1);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(pQuest->nStateFlagPrev == 4);
    TakeQuestItem(tPlayer, kGidbinn);
    // Without it: Step0x02 -> 3/1; Step0x03 -> 2/2; Step0x05 then Step0x04 -> 2/2.
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x02);
    A3Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x03);
    A3Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 2);
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x05);
    pQuest->nStateFlag = 0;
    A3Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    // Step0x06: stage 2, state 5; journal 5 without 0x07, 6 without 0x08, else Completed and closed.
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x06);
    A3Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->nQuestStage == 2);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 5);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x07);
    A3Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlagPrev == 6);
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x08);
    pQuest->bInThisGame = 1;
    A3Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed));
    CHECK(pQuest->bInThisGame == 0);
    // Completed: only the stage.
    pBlock->nQuestStage = 0;
    A3Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->nQuestStage == 2);
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
}

TEST_CASE("quests: A3Q3 sequence filter, InitData and the serpent accessors") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_BladeOfTheOldReligion);
    D2QuestDataA3Q3Strc * pBlock = pQuest->pQuestSpecificData.pA3Q3;
    memset(pBlock, 0, sizeof(*pBlock));
    // SequenceFilter: live, state 0 -> 1, true; finished -> internal 15's filter.
    pQuest->bInThisGame = 1;
    pQuest->nStateFlag = 0;
    CHECK(A3Q3::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->nSequenceQuestId == QUESTINT_LamEsensTome);
    D2QuestDataStrc * pNext = Quest(pGame, QUESTINT_LamEsensTome);
    pNext->bInThisGame = 1;
    pNext->nStateFlag = 1;
    pQuest->nStateFlag = 5;
    CHECK(A3Q3::SequenceFilter(pQuest));

    // GetBladeHasBeenGiven reads +0x04.
    CHECK(A3Q3::GetBladeHasBeenGiven(pGame) == 0);
    pBlock->nBladeGivenFlag = 1;
    CHECK(A3Q3::GetBladeHasBeenGiven(pGame) == 1);
    // GetSerpentKillerGUID: live and the boss may drop -> the serpent's GUID.
    int nGuid = 0;
    CHECK_FALSE(A3Q3::GetSerpentKillerGUID(pGame, &nGuid));
    pBlock->bCanDropBlade = true;
    pBlock->nSerpentUnitGUID = 4711;
    CHECK(A3Q3::GetSerpentKillerGUID(pGame, &nGuid));
    CHECK(nGuid == 4711);
    // GetSerpentLocation: the altar spot once the altar can be used.
    uint32_t aSpot[2] = {0, 0};
    CHECK(A3Q3::GetSerpentLocation(pGame, aSpot) == 0);
    pBlock->bAltarCanBeActivated = 1;
    pBlock->nAltarX = 123;
    pBlock->nAltarY = 456;
    CHECK(A3Q3::GetSerpentLocation(pGame, aSpot) == 1);
    CHECK(aSpot[0] == 123);
    CHECK(aSpot[1] == 456);
    // ActivateSerpentObject without the object: only the altar flag cleared.
    pBlock->nSerpentObjectGUID = -7;
    A3Q3::ActivateSerpentObject(pGame);
    CHECK(pBlock->bAltarCanBeActivated == 0);
    CHECK(pBlock->nQuestStage == 0);

    A3Q3::InitData(pQuest);
    CHECK(pQuest->eFilter == QUEST_BladeOfTheOldReligion);
    CHECK(pQuest->sStateFunctions.pCallback[2] == A3Q3::NpcDeactivateCallback);
    CHECK(pQuest->sStateFunctions.pCallback[QUESTCALLBACK_PLAYERDROPPEDWITHQUESTITEM] == A3Q3::PlayerDroppedWithQuestItemCallback);
    CHECK(pQuest->sStateFunctions.pCallback[QUESTCALLBACK_PLAYERJOINEDGAME] == A3Q3::PlayerJoinedGameCallback);
    CHECK(pQuest->sStateFunctions.pCallback[8] == nullptr);
    CHECK(pQuest->pActiveFilter == A3Q3::ActiveFilter);
    REQUIRE(pQuest->pQuestSpecificData.pA3Q3 != nullptr);
    CHECK(pQuest->pQuestSpecificData.pA3Q3->nQuestStage == 0);
}

TEST_CASE("quests: A3Q3 the Gidbinn altar wakes the serpent pack whose boss drops the Gidbinn") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3BladeSerpent");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Blade(tPlayer);
    D2QuestDataA3Q3Strc * pBlock = pQuest->pQuestSpecificData.pA3Q3;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    memset(pBlock, 0, sizeof(*pBlock));
    const std::vector<uint32_t> aMonsters = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_MONSTER);
    const std::vector<uint32_t> aItems = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM);
    // objects.txt row 252 gidbinn: bOperateFunction 31, bInitFunction 25.
    ScopedObject tAltar(tPlayer, 252, 1, 1);
    REQUIRE(tAltar.Get() != nullptr);
    D2Common::Units::ChangeAnimMode(tAltar.Get(), OBJECT_MODE_NEUTRAL);
    pQuest->bInThisGame = 1;
    pQuest->nStateFlag = 0;

    // InitFuncGidbinn: live -> the serpent spot is the object's.
    D2ObjectInitFnArg tInit = MakeInitArg(tPlayer, tAltar.Get());
    A3Q3::InitFuncGidbinn(&tInit);
    CHECK(pBlock->bSerpentLocationValid);
    CHECK(pBlock->nGidbinnX == tInit.nX);
    CHECK(pBlock->nGidbinnY == tInit.nY);
    // InitFuncGidbinnAltar: records the altar object and shows it in the stage's mode (0).
    A3Q3::InitFuncGidbinnAltar(&tInit);
    CHECK(pBlock->nSerpentObjectGUID == (int32_t)UnitGetId(tAltar.Get()));
    CHECK(pBlock->nAltarX == tInit.nX);
    CHECK(UnitGetMode(tAltar.Get()) == OBJECT_MODE_NEUTRAL);

    // A completed player: only a sound.
    D2ObjectOperateFnArg tOp = MakeOperateArg(tPlayer, tAltar.Get());
    Set(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed);
    CHECK(A3Q3::OperateFuncActivateGidbinn(&tOp) == 0);
    CHECK(pQuest->nStateFlag == 0);
    Unset(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Completed);
    // OperateFuncActivateGidbinn: state 0 -> 1, object operating, +0x03 (serpent arrived) set, and the
    // first time +0x05 plus a 7-tick QuestUpdate timer.
    D2QuestTimerStrc * pTimerBefore = tPlayer.pGame->hsQuestList->pTimer;
    CHECK(A3Q3::OperateFuncActivateGidbinn(&tOp) == 0);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(UnitGetMode(tAltar.Get()) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->bSerpentArrived);
    CHECK(pBlock->bSpawnTimerStarted == 1);
    D2QuestTimerStrc * pTimer = tPlayer.pGame->hsQuestList->pTimer;
    REQUIRE(pTimer != pTimerBefore);
    CHECK(pTimer->dwTimeout == 7);
    // A second operate on the operating object does nothing.
    CHECK(A3Q3::OperateFuncActivateGidbinn(&tOp) == 0);

    // QuestUpdate (the timer): the player stands next to the Gidbinn spot -> the unique serpent pack
    // (0x197) spawns, the boss may drop the blade, slot 8 hooks MonsterKilledCallback.
    CHECK(A3Q3::QuestUpdate(tPlayer.pGame, pQuest) == 1);
    CHECK(pBlock->bSpawnTimerStarted == 0);
    CHECK(pBlock->bCanDropBlade);
    CHECK_FALSE(pBlock->bSerpentArrived);
    CHECK(pBlock->nBladeGivenFlag == 0);
    CHECK(pQuest->sStateFunctions.pCallback[8] == A3Q3::MonsterKilledCallback);
    UNIT * pBoss = D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_MONSTER, pBlock->nSerpentUnitGUID);
    REQUIRE(pBoss != nullptr);
    // A second update: the boss may already drop, no second pack.
    const size_t nMonsters = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_MONSTER).size();
    CHECK(A3Q3::QuestUpdate(tPlayer.pGame, pQuest) == 1);
    CHECK(D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_MONSTER).size() == nMonsters);

    // MonsterKilledCallback: a plain monster (an npc) drops nothing; the boss drops the Gidbinn,
    // marks it dropped, unhooks slot 8 and syncs the blade state (Step0x04, Step0x02).
    {
        ScopedNpc tPlain(tPlayer, kOrmus);
        REQUIRE(tPlain.Get() != nullptr);
        D2QuestArgStrc tKillPlain = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, tPlain.Get());
        A3Q3::MonsterKilledCallback(pQuest, &tKillPlain);
        CHECK(pBlock->bSerpentItemDropped == 0);
    }
    D2QuestArgStrc tKill = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, pBoss);
    A3Q3::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->bSerpentItemDropped == 1);
    CHECK(pQuest->sStateFunctions.pCallback[8] == nullptr);
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x04));
    CHECK(Has(pRecord, QUEST_BladeOfTheOldReligion, QUESTSTATE_Step0x02));
    // The boss may no longer drop: nothing.
    pBlock->bCanDropBlade = false;
    A3Q3::MonsterKilledCallback(pQuest, &tKill);

    // ActivateSerpentObject with the altar present: operating, stage 2.
    D2Common::Units::ChangeAnimMode(tAltar.Get(), OBJECT_MODE_NEUTRAL);
    pBlock->bAltarCanBeActivated = 1;
    A3Q3::ActivateSerpentObject(tPlayer.pGame);
    CHECK(UnitGetMode(tAltar.Get()) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->nQuestStage == 2);
    CHECK(pBlock->bAltarCanBeActivated == 0);
    // InitFuncGidbinn not introduced: object mode 2.
    pQuest->bInThisGame = 0;
    A3Q3::InitFuncGidbinn(&tInit);
    CHECK(UnitGetMode(tAltar.Get()) == OBJECT_MODE_OPENED);
    ClearSlot(pRecord, QUEST_BladeOfTheOldReligion);
    CHECK(D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aItems) >= 1);
    CHECK(FreeMonstersExcept(tPlayer.pGame, aMonsters) >= 1);
}
