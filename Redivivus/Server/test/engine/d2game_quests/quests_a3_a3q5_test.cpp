// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q5 The Blackened Temple (Source/D2Game/Quests/A3Q5.cpp): Ormus's charge, the council kills and
// their flail and cube drops, the Compelling Orb smash with Khalim's Will, Cain's hand-in, and the
// golden bird hooks this file also holds, driven through their callbacks with players in the shared
// game. Expected values are the branches of the 1.14d callbacks and docs/quests.md (record 21,
// internal 19; Ormus 0xff, Cain 0xf5; flail "qf1 ", will "qf2 ", cube "box ").
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Game/Items/ItemMode.h"
#include "Source/D2Game/Quests/A3Q4.h"
#include "Source/D2Game/Quests/A3Q5.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q5 = D2Game::Quests::QUESTS::A3Q5;
constexpr uint32_t kCube = 0x20786f62;  // "box "

D2QuestDataStrc * Temple(TestPlayer & tPlayer) {
    return Quest(tPlayer.pGame, QUESTINT_TheBlackenedTemple);
}

// A new item of the code dropped at the player's feet, picked up and equipped in the right hand
// (requirements skipped), as the 0x16 / 0x1A handlers would; null when any step refused it.
UNIT * Wield(TestPlayer & tPlayer, uint32_t dwCode) {
    // The starting weapon goes first (the class kit holds the right hand), through the same quest
    // remover, which takes any item of the code.
    UNIT * pOld = D2Common::INVENTORY::Inventory::GetEquipedWeapon(tPlayer.pUnit->pInventory);
    if (pOld) {
        Q::RemoveQuestItemFromPlayer(tPlayer.pGame, tPlayer.pUnit, D2Common::ITEMS::Items::GetItemsTxtCode(pOld));
    }
    const int32_t nClass = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(dwCode);
    UNIT * pItem = D2Game::ITEMS::Items::Drop::CreateFromTemplate(nullptr, nClass, tPlayer.pGame, 0, QUALITY_NORMAL, FALSE,
                                                                        FALSE, 30, 1, 0x1234, 0x5678);
    if (!pItem) {
        return nullptr;
    }
    D2Game::ITEMS::Items::Drop::DropItem(tPlayer.pGame, nullptr, pItem, D2Common::Units::UnitGetRoom(tPlayer.pUnit),
                                         D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit),
                                         D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit));
    uint32_t nResult = 0;
    D2Game::ITEMS::ItemMode::PickToCursor(tPlayer.pGame, tPlayer.pUnit, UnitGetId(pItem), &nResult);
    if (D2Common::INVENTORY::Inventory::INVENTORYGetHandItem(tPlayer.pUnit->pInventory) != pItem) {
        return nullptr;
    }
    BOOL bBad = 0;
    if (!D2Game::ITEMS::ItemMode::EquipItemToBodyLoc(tPlayer.pGame, tPlayer.pUnit, UnitGetId(pItem), INVBODYLOC_RARM, 1, &bBad)) {
        return nullptr;
    }
    return pItem;
}

}  // namespace

TEST_CASE("quests: A3Q5 golden bird hooks arm, confirm and clear the jade drop") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3TempleBird");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pBird = Quest(tPlayer.pGame, QUESTINT_TheGoldenBird);
    D2QuestDataA3Q4Strc * pBlock = pBird->pQuestSpecificData.pA3Q4;
    D2QuestDataStrc * pBlade = Quest(tPlayer.pGame, QUESTINT_BladeOfTheOldReligion);
    ScopedNpc tBoss(tPlayer, kOrmus);
    ScopedNpc tOther(tPlayer, kHratli);
    REQUIRE(tBoss.Get() != nullptr);
    REQUIRE(tOther.Get() != nullptr);
    // Not introduced, drop disabled or already armed: refused.
    pBird->bIsNotIntroduction = 0;
    pBlock->bBirdDropEnabled = true;
    pBlock->bCanDropBird = 1;
    CHECK_FALSE(A3Q5::CheckGoldenBirdDropConditions(pBird, tBoss.Get()));
    pBird->bIsNotIntroduction = 1;
    pBlock->bCanDropBird = 0;
    CHECK_FALSE(A3Q5::CheckGoldenBirdDropConditions(pBird, tBoss.Get()));
    pBlock->bCanDropBird = 1;
    // The Blade's Gidbinn already given (A3Q3 +0x?? nBladeGivenFlag): refused.
    const uint8_t nGiven = pBlade->pQuestSpecificData.pA3Q3->nBladeGivenFlag;
    pBlade->pQuestSpecificData.pA3Q3->nBladeGivenFlag = 1;
    CHECK_FALSE(A3Q5::CheckGoldenBirdDropConditions(pBird, tBoss.Get()));
    pBlade->pQuestSpecificData.pA3Q3->nBladeGivenFlag = 0;
    // Armed: slot 8 is A3Q4's kill handler, the drop is spent, tracking on, the boss's GUID kept.
    CHECK(A3Q5::CheckGoldenBirdDropConditions(pBird, tBoss.Get()));
    CHECK(pBird->sStateFunctions.pCallback[8] == D2Game::Quests::QUESTS::A3Q4::MonsterKilledCallback);
    CHECK(pBlock->bCanDropBird == 0);
    CHECK(pBlock->bBossKillTracking);
    CHECK(pBlock->nBirdKillerGUID == (int32_t)UnitGetId(tBoss.Get()));
    pBlade->pQuestSpecificData.pA3Q3->nBladeGivenFlag = nGiven;
    // OnCouncilMemberKilled: another unit leaves it; the tracked one gives the drop back. (The test
    // compares GUIDs only, so a player whose GUID equals the boss's would count too.)
    A3Q5::OnCouncilMemberKilled(pBird, tOther.Get());
    CHECK(pBlock->bBossKillTracking);
    A3Q5::OnCouncilMemberKilled(pBird, tBoss.Get());
    CHECK_FALSE(pBlock->bBossKillTracking);
    CHECK(pBlock->bCanDropBird == 1);
    A3Q5::OnCouncilMemberKilled(pBird, tBoss.Get());  // tracking off: nothing
    CHECK(pBlock->bCanDropBird == 1);
    // IsGoldenBirdQuestActive mirrors +0x00 (bBirdDropped); ClearGoldenBirdQuestFlag clears it.
    pBlock->bBirdDropped = 1;
    CHECK(A3Q5::IsGoldenBirdQuestActive(tPlayer.pGame));
    A3Q5::ClearGoldenBirdQuestFlag(tPlayer.pGame);
    CHECK(pBlock->bBirdDropped == 0);
    CHECK_FALSE(A3Q5::IsGoldenBirdQuestActive(tPlayer.pGame));
}

TEST_CASE("quests: A3Q5 active and status filters and the completion notify") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3TempleFilter");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Temple(tPlayer);
    D2QuestDataA3Q5Strc * pBlock = pQuest->pQuestSpecificData.pA3Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    auto Active = [&](int nNpc) { return A3Q5::ActiveFilter(pQuest, nNpc, tPlayer.pUnit, pRecord, nullptr); };
    // Ormus is active at state 1 only; Cain with Step0x04 until the orb is smashed.
    pQuest->nStateFlag = 1;
    CHECK(Active(kOrmus));
    pQuest->nStateFlag = 2;
    CHECK_FALSE(Active(kOrmus));
    CHECK_FALSE(Active(kCain3));
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04);
    pBlock->bOrbSmashed = false;
    CHECK(Active(kCain3));
    CHECK_FALSE(Active(kHratli));
    pBlock->bOrbSmashed = true;
    CHECK_FALSE(Active(kCain3));
    pQuest->nStateFlag = 1;
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed);
    CHECK_FALSE(Active(kOrmus));
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);

    char c = 0x55;
    auto Code = [&]() {
        CHECK(A3Q5::StatusFilter(pQuest, 0, pRecord, &c));
        return (int)(uint8_t)c;
    };
    // Act III closed: 0. Then the journal byte; Step0x04 gives 4, or 0xd once the orb is smashed;
    // Completed 0xb / 0xd; not introduced overrides the in-progress codes with 0.
    CHECK(Code() == 0);
    Set(pRecord, QUEST_AbleGoToAct3, QUESTSTATE_Completed);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlagPrev = 3;
    CHECK(Code() == 3);
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04);
    pBlock->bOrbSmashed = false;
    CHECK(Code() == 4);
    pBlock->bOrbSmashed = true;
    CHECK(Code() == 0xd);
    pQuest->bIsNotIntroduction = 0;
    CHECK(Code() == 0);
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed);
    CHECK(Code() == 0xb);
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_JustCompleted);
    CHECK(Code() == 0xd);
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    ClearSlot(pRecord, QUEST_AbleGoToAct3);

    // PlayerNotifyCompleted: open quest -> 0x5D for internal 0x13; Completed without a pending flag
    // -> nothing; FinishedInPreviousGame with CannotComplete -> sent.
    tPlayer.Drain();
    A3Q5::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(HasQuestState(tPlayer.Drain(), QUESTINT_TheBlackenedTemple));
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed);
    A3Q5::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(HasQuestState(tPlayer.Drain(), QUESTINT_TheBlackenedTemple));
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_JustCompleted);
    A3Q5::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(HasQuestState(tPlayer.Drain(), QUESTINT_TheBlackenedTemple));
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_FinishedInPreviousGame);
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_CannotCompleteQuestInGame);
    A3Q5::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(HasQuestState(tPlayer.Drain(), QUESTINT_TheBlackenedTemple));
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
}

TEST_CASE("quests: A3Q5 gossip rows follow the state table, Step0x04 and completion") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3TempleGossip");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Temple(tPlayer);
    D2QuestDataA3Q5Strc * pBlock = pQuest->pQuestSpecificData.pA3Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tOrmus(tPlayer, kOrmus);
    REQUIRE(tOrmus.Get() != nullptr);
    auto Talk = [&]() { return Gossip(A3Q5::NpcActivateCallback, pQuest, tPlayer, tOrmus.Get()); };
    auto Rows = [&](int nRow) { return GossipStrings(pQuest, nRow, kOrmus); };
    // Not introduced: nothing. Introduced: gdwQ19QuestStateMessages = {-1, 0, 1, 2, 3, 4, 5, 6}.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 2;
    CHECK(Talk().empty());
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    CHECK(Talk().empty());
    for (int nState = 1; nState <= 5; ++nState) {
        pQuest->nStateFlag = (uint8_t)nState;
        CHECK(Talk() == Rows(nState - 1));
    }
    // State 6 and up: row 6 only with the record's JustCompleted.
    pQuest->nStateFlag = 6;
    CHECK(Talk().empty());
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_JustCompleted);
    CHECK(Talk() == Rows(6));
    // Completed: only a listed participant hears it.
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed);
    CHECK(Talk().empty());
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    CHECK(Talk() == Rows(6));
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    // Step0x04: row 5 until the orb is smashed.
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04);
    pBlock->bOrbSmashed = false;
    CHECK(Talk() == Rows(5));
    pBlock->bOrbSmashed = true;
    CHECK(Talk().empty());
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
}

TEST_CASE("quests: A3Q5 Ormus's charge, the deactivate broadcast and the docks exit") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3TempleOrmus");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Temple(tPlayer);
    D2QuestDataA3Q5Strc * pBlock = pQuest->pQuestSpecificData.pA3Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tOrmus(tPlayer, kOrmus);
    REQUIRE(tOrmus.Get() != nullptr);
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    for (size_t i = 0; i < _countof(pQuest->sStateFunctions.pCallback); i++) {
        if (pQuest->sStateFunctions.pCallback[i] == A3Q5::NpcDeactivateCallback) {
            pQuest->sStateFunctions.pCallback[i] = nullptr;
        }
    }

    // Entering level 0x52 while introduced at state 0: state 1, slot 2 hooked; a second entry no-op.
    D2QuestArgStrc tEnter = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x51, 0x52);
    A3Q5::ChangedLevelCallback(pQuest, &tEnter);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->sStateFunctions.pCallback[2] == A3Q5::NpcDeactivateCallback);

    // Ormus message 0x252 without Lam Esen's game JustCompleted: state 3 (a3q5.cpp:0x1b4), tracked flag.
    D2QuestArgStrc tCharge = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kOrmus, 0x252);
    tCharge.pTarget = tOrmus.Get();
    A3Q5::ScrollMessageCallback(pQuest, &tCharge);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pBlock->nTrackedCouncilByte0 == 1);
    // Other Ormus lines: ignored.
    D2QuestArgStrc tOther = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kOrmus, 0x253);
    tOther.pTarget = tOrmus.Get();
    A3Q5::ScrollMessageCallback(pQuest, &tOther);
    // With Lam Esen's game JustCompleted: state 2 (0x1b0).
    Q::SetQuestRecordState(tPlayer.pGame, QUEST_LamEsensTome, QUESTSTATE_JustCompleted);
    A3Q5::ScrollMessageCallback(pQuest, &tCharge);
    CHECK(pQuest->nStateFlag == 2);

    // NpcDeactivate: another npc or no tracked flag -> nothing; Ormus -> journal 2, flag and slot
    // cleared, Step0x02 written to the player's record (state 2).
    D2QuestArgStrc tDeact = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tPlayer.pUnit);
    A3Q5::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pBlock->nTrackedCouncilByte0 == 1);
    tDeact.pTarget = tOrmus.Get();
    A3Q5::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pBlock->nTrackedCouncilByte0 == 0);
    CHECK(pQuest->sStateFunctions.pCallback[2] == nullptr);
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x02));
    CHECK_FALSE(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x03));
    A3Q5::NpcDeactivateCallback(pQuest, &tDeact);  // flag now clear: nothing
    CHECK(pQuest->nStateFlagPrev == 2);

    // Leaving the docks at state 2: unlisted; journal already 2, so no broadcast; Lam Esen's flag
    // -> state 4 (0x18b). Council tracking -> Step0x03 in the resync.
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    pBlock->bCouncilTrackingActive = true;
    D2QuestArgStrc tLeave = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x4b, 0x4c);
    A3Q5::ChangedLevelCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    CHECK(pQuest->nStateFlag == 4);
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x03));
    // State 3 with journal below 3 and no Lam Esen flag: journal 2 broadcast, state 5 (399).
    Unset(tPlayer.pGame->pQuestControl->pQuestFlags, QUEST_LamEsensTome, QUESTSTATE_JustCompleted);
    pQuest->nStateFlag = 3;
    pQuest->nStateFlagPrev = 1;
    A3Q5::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pQuest->nStateFlag == 5);
    // State 3 but the player at Step0x04 or Completed: nothing after the unlisting.
    pQuest->nStateFlag = 3;
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04);
    A3Q5::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed);
    A3Q5::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    // Completed: Ormus's line is ignored.
    A3Q5::ScrollMessageCallback(pQuest, &tCharge);
    CHECK(pQuest->nStateFlag == 3);
    // A Completed player is skipped by the resync.
    Unset(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x02);
    A3Q5::PlayerUpdateBlackenedTempleState(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x02));
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
}

TEST_CASE("quests: A3Q5 council kills drop the flail and the cube and finish at Travincal") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3TempleCouncil");
    TestPlayer tMate(0, "qa3TempleMate");
    REQUIRE(tPlayer.Ok());
    REQUIRE(tMate.Ok());
    REQUIRE(ToKurast(tPlayer));
    // The mate stays in Act I: the flail count and the party completion both need Act III.
    ScopedParty tParty(tPlayer, tMate);
    REQUIRE(tParty.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Temple(tPlayer);
    D2QuestDataA3Q5Strc * pBlock = pQuest->pQuestSpecificData.pA3Q5;
    D2QuestDataStrc * pKhalim = Quest(tPlayer.pGame, QUESTINT_KhalimsWill);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pMate = Record(tMate);
    const std::vector<uint32_t> aItems = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM);
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;

    // TrackCouncilKill: not introduced -> nothing; first killer listed, journal 1 broadcast (state
    // <= 1), state 5 without Lam Esen's flag (0x27a), Step0x03 resync; the same killer again is not
    // counted twice.
    pQuest->bIsNotIntroduction = 0;
    A3Q5::TrackCouncilKill(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pBlock->nCouncilKillCount == 0);
    pQuest->bIsNotIntroduction = 1;
    A3Q5::TrackCouncilKill(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pBlock->bCouncilTrackingActive);
    CHECK(pBlock->nCouncilKillCount == 1);
    CHECK(pBlock->anCouncilKillerGUIDs[0] == (int32_t)UnitGetId(tPlayer.pUnit));
    CHECK(pBlock->nCouncilKillsRemaining == 1);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x03));
    A3Q5::TrackCouncilKill(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pBlock->nCouncilKillCount == 1);
    // A second killer above state 1: journal 3, state 4 with Lam Esen's flag (0x276).
    Q::SetQuestRecordState(tPlayer.pGame, QUEST_LamEsensTome, QUESTSTATE_JustCompleted);
    A3Q5::TrackCouncilKill(tPlayer.pGame, tMate.pUnit);
    CHECK(pBlock->nCouncilKillCount == 2);
    CHECK(pBlock->nCouncilKillsRemaining == 2);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(pQuest->nStateFlag == 4);
    // Six logged: no more.
    pBlock->nCouncilKillCount = 6;
    A3Q5::TrackCouncilKill(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pBlock->nCouncilKillCount == 6);
    pBlock->nCouncilKillCount = 2;

    ScopedNpc tCouncil(tPlayer, kAlkor);
    REQUIRE(tCouncil.Get() != nullptr);
    D2QuestArgStrc tKill = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, tCouncil.Get());
    // First kill: one Act III player without a flail -> one unique flail; Khalim's Will count +1.
    const int32_t nKhalimCount = pKhalim->pQuestSpecificData.pA3Q2->nKhalimsWillCount;
    A3Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->nFlailDropPlayerCount == 1);
    CHECK(pBlock->bFirstFlailDropped);
    CHECK(pKhalim->pQuestSpecificData.pA3Q2->nKhalimsWillCount == nKhalimCount + 1);
    CHECK(pKhalim->pQuestSpecificData.pA3Q2->bOrbCountUpdated);
    CHECK(pBlock->nCouncilKillsRemaining == 1);
    CHECK(D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aItems) == 1);
    // Second kill: the cube for the one Act III player without one; the last remaining kill ->
    // state 6 (0x3d1, orb whole), journal 4, the player beside the council at Step0x04 +
    // JustCompleted, the mate in Act I marked CannotComplete.
    A3Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->bBoxDropped);
    CHECK(pBlock->nBoxDropPlayerCount == 1);
    CHECK(D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aItems) == 1);
    CHECK(pBlock->nCouncilKillsRemaining == 0);
    CHECK(pBlock->nLastKilledCouncilGUID == (int32_t)UnitGetId(tCouncil.Get()));
    CHECK(pQuest->nStateFlag == 6);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04));
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_JustCompleted));
    CHECK(Has(pMate, QUEST_TheBlackenedTemple, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(GameFlag(tPlayer.pGame, QUEST_TheBlackenedTemple, QUESTSTATE_JustCompleted));
    // Both dropped: further kills drop nothing; remaining 0: no state change.
    A3Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aItems) == 0);
    // The last kill with the orb already smashed: state 7 (0x3cc), journal 0xd.
    pBlock->bOrbSmashed = true;
    pBlock->nCouncilKillsRemaining = 1;
    A3Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == 7);
    CHECK(pQuest->nStateFlagPrev == 0xd);

    // PlayerCheckNearTravincal: Khalim's Will completed -> straight to Completed.
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Completed);
    A3Q5::PlayerCheckNearTravincal(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed));
    // PartyMemberSetCompleted for a member in Act III: same rule; one in Act I: untouched.
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    A3Q5::PartyMemberSetCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_JustCompleted));
    ClearSlot(pRecord, QUEST_KhalimsWill);
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    A3Q5::PartyMemberSetCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04));
    A3Q5::PartyMemberSetCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);  // at Step0x04: returns
    ClearSlot(pMate, QUEST_TheBlackenedTemple);
    A3Q5::PartyMemberSetCompleted(tPlayer.pGame, tMate.pUnit, nullptr);
    CHECK_FALSE(Has(pMate, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04));
    // PropagateCompletionToParty: a JustCompleted player in a party -> every member checked.
    A3Q5::PropagateCompletionToParty(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pMate, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04));
    // PartyMemberSetCannotComplete skips a player at Step0x04.
    A3Q5::PartyMemberSetCannotComplete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_CannotCompleteQuestInGame));

    // Cain's 0x272 at Step0x04 with Khalim's Will done: the five Khalim items are taken, the
    // record's JustCompleted (state 7 already) leaves the broadcast out, the record goes
    // Completed, Step0x04 cleared, the player listed.
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Completed);
    REQUIRE(GiveQuestItem(tPlayer, kEye) != nullptr);
    REQUIRE(GiveQuestItem(tPlayer, kHeart) != nullptr);
    ScopedNpc tCain(tPlayer, kCain3);
    REQUIRE(tCain.Get() != nullptr);
    D2QuestArgStrc tHandIn = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCain3, 0x272);
    tHandIn.pTarget = tCain.Get();
    A3Q5::ScrollMessageCallback(pQuest, &tHandIn);
    CHECK_FALSE(Holds(tPlayer, kEye));
    CHECK_FALSE(Holds(tPlayer, kHeart));
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04));
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    // Before state 7 with JustCompleted pending: journal 0xd broadcast and state 7 (0x1ce).
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    ClearSlot(pRecord, QUEST_KhalimsWill);
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04);
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_JustCompleted);
    pQuest->nStateFlag = 6;
    A3Q5::ScrollMessageCallback(pQuest, &tHandIn);
    CHECK(pQuest->nStateFlag == 7);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed));
    // Without Step0x04 or from another npc/line: nothing.
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    A3Q5::ScrollMessageCallback(pQuest, &tHandIn);
    CHECK_FALSE(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed));
    D2QuestArgStrc tWrong = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCain3, 0x273);
    A3Q5::ScrollMessageCallback(pQuest, &tWrong);
    D2QuestArgStrc tNobody = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kHratli, 0x272);
    A3Q5::ScrollMessageCallback(pQuest, &tNobody);
    CHECK_FALSE(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed));

    // PartyMemberPlayCompleteSound: only for a JustCompleted record (an event, nothing to read
    // back but that it runs on both).
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_JustCompleted);
    CHECK(A3Q5::PartyMemberPlayCompleteSound(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(A3Q5::PartyMemberPlayCompleteSound(tPlayer.pGame, tMate.pUnit, nullptr) == 0);
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    ClearSlot(pMate, QUEST_TheBlackenedTemple);
    // PlayerCheckKhalimsWillItems: an Act III player without the flail/will counts for both;
    // holding the flail and the cube counts for neither; the mate in Act I never counts.
    pBlock->nFlailDropPlayerCount = 0;
    pBlock->nBoxDropPlayerCount = 0;
    A3Q5::PlayerCheckKhalimsWillItems(tPlayer.pGame, tPlayer.pUnit, nullptr);
    A3Q5::PlayerCheckKhalimsWillItems(tPlayer.pGame, tMate.pUnit, nullptr);
    CHECK(pBlock->nFlailDropPlayerCount == 1);
    CHECK(pBlock->nBoxDropPlayerCount == 1);
    REQUIRE(GiveQuestItem(tPlayer, kFlail) != nullptr);
    REQUIRE(GiveQuestItem(tPlayer, kCube) != nullptr);
    A3Q5::PlayerCheckKhalimsWillItems(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->nFlailDropPlayerCount == 1);
    CHECK(pBlock->nBoxDropPlayerCount == 1);
    TakeQuestItem(tPlayer, kFlail);
    TakeQuestItem(tPlayer, kCube);
    ClearSlot(pRecord, QUEST_KhalimsWill);
    D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aItems);
}

TEST_CASE("quests: A3Q5 the Compelling Orb takes two blows with Khalim's Will") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3TempleOrb");
    TestPlayer tMate(0, "qa3TempleOrbMate");
    REQUIRE(tPlayer.Ok());
    REQUIRE(tMate.Ok());
    REQUIRE(ToKurast(tPlayer));
    ScopedParty tParty(tPlayer, tMate);
    REQUIRE(tParty.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Temple(tPlayer);
    D2QuestDataA3Q5Strc * pBlock = pQuest->pQuestSpecificData.pA3Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pMate = Record(tMate);
    const std::vector<uint32_t> aMonsters = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_MONSTER);
    ScopedObject tOrb(tPlayer, 404);  // objects.txt 404 compelling orb
    REQUIRE(tOrb.Get() != nullptr);
    // Its init (60) spawned the orb's guardian; gone again, so the smash finds no monster to launch.
    FreeMonstersExcept(tPlayer.pGame, aMonsters);
    memset(pBlock, 0, sizeof(*pBlock));
    pBlock->nCompellingOrbGUID = -1;
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 6;
    D2ObjectOperateFnArg tOp = MakeOperateArg(tPlayer, tOrb.Get());
    // Bare-handed: only the "can't" sound, no count.
    A3Q5::OperateFuncSmashCompellingOrb(&tOp);
    CHECK(pBlock->nCompellingOrbUseCount == 0);
    UNIT * pWill = Wield(tPlayer, kWill);
    REQUIRE(pWill != nullptr);
    CHECK(D2Common::INVENTORY::Inventory::GetEquipedWeapon(tPlayer.pUnit->pInventory) == pWill);
    // First blow: counted only.
    A3Q5::OperateFuncSmashCompellingOrb(&tOp);
    CHECK(pBlock->nCompellingOrbUseCount == 1);
    CHECK_FALSE(pBlock->bOrbSmashed);
    // Second blow at Step0x04: Khalim's Will Completed + JustCompleted, the will taken, the temple
    // Completed, the orb mode 1, smashed; the party mate in Act I is left alone.
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04);
    A3Q5::OperateFuncSmashCompellingOrb(&tOp);
    CHECK(pBlock->nCompellingOrbUseCount == 2);
    CHECK(Has(pRecord, QUEST_KhalimsWill, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_KhalimsWill, QUESTSTATE_JustCompleted));
    CHECK_FALSE(Holds(tPlayer, kWill));
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed));
    CHECK(UnitGetMode(tOrb.Get()) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->bOrbSmashed);
    CHECK_FALSE(Has(pMate, QUEST_KhalimsWill, QUESTSTATE_Completed));
    // A living (mode 1) orb ignores further blows.
    A3Q5::OperateFuncSmashCompellingOrb(&tOp);
    CHECK(pBlock->nCompellingOrbUseCount == 2);

    // PlayerCompleteKhalimsWill: a completed player loses the leftover pieces; an Act III player
    // without it gets Completed + JustCompleted, the pieces taken, and the temple Completed at
    // Step0x04; one in Act I is untouched.
    REQUIRE(GiveQuestItem(tPlayer, kBrain) != nullptr);
    A3Q5::PlayerCompleteKhalimsWill(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Holds(tPlayer, kBrain));
    ClearSlot(pRecord, QUEST_KhalimsWill);
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04);
    REQUIRE(GiveQuestItem(tPlayer, kEye) != nullptr);
    A3Q5::PlayerCompleteKhalimsWill(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_KhalimsWill, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_KhalimsWill, QUESTSTATE_JustCompleted));
    CHECK_FALSE(Holds(tPlayer, kEye));
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed));
    ClearSlot(pRecord, QUEST_KhalimsWill);
    A3Q5::PlayerCompleteKhalimsWill(tPlayer.pGame, tPlayer.pUnit, nullptr);  // temple done: Will only
    CHECK(Has(pRecord, QUEST_KhalimsWill, QUESTSTATE_Completed));
    A3Q5::PlayerCompleteKhalimsWill(tPlayer.pGame, tMate.pUnit, nullptr);
    CHECK_FALSE(Has(pMate, QUEST_KhalimsWill, QUESTSTATE_Completed));
    ClearSlot(pRecord, QUEST_KhalimsWill);
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
}

TEST_CASE("quests: A3Q5 the orb and Mephisto door inits and the orb guardian's death") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3TempleInit");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Temple(tPlayer);
    D2QuestDataA3Q5Strc * pBlock = pQuest->pQuestSpecificData.pA3Q5;
    const std::vector<uint32_t> aMonsters = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_MONSTER);
    ScopedObject tObj(tPlayer, 404);
    REQUIRE(tObj.Get() != nullptr);
    // The spawn already ran init 60 once; its guardian is freed and the block cleared to start over.
    FreeMonstersExcept(tPlayer.pGame, aMonsters);
    memset(pBlock, 0, sizeof(*pBlock));
    D2ObjectInitFnArg tInit = MakeInitArg(tPlayer, tObj.Get());
    // The Mephisto door: mode 2 only once the orb is smashed.
    A3Q5::InitFuncMephistoDoor(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_NEUTRAL);
    // The orb (read through the A2Q2 block shape: +0x0C smashed, +0x28 spawned, +0x2C GUID):
    // spawns monster 0x16e once, flagged NOTC, its GUID kept.
    A3Q5::InitFuncCompellingOrb(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_NEUTRAL);
    CHECK(pBlock->bCompellingOrbSpawned != 0);
    UNIT * pGuard = D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_MONSTER, pBlock->nCompellingOrbGUID);
    REQUIRE(pGuard != nullptr);
    CHECK(UnitGetClass(pGuard) == 0x16e);
    CHECK((pGuard->eUnitFlags & UNITFLAG_NOTC) != 0);
    const int32_t nGuid = pBlock->nCompellingOrbGUID;
    A3Q5::InitFuncCompellingOrb(&tInit);
    CHECK(pBlock->nCompellingOrbGUID == nGuid);
    pBlock->bOrbSmashed = true;
    A3Q5::InitFuncCompellingOrb(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPENED);
    D2Common::Units::ChangeAnimMode(tObj.Get(), OBJECT_MODE_NEUTRAL);
    A3Q5::InitFuncMephistoDoor(&tInit);
    CHECK(UnitGetMode(tObj.Get()) == OBJECT_MODE_OPENED);
    // The orb guardian's own death only re-flags it NOTC: no drops, no council count.
    pBlock->nCouncilKillsRemaining = 1;
    pQuest->bIsNotIntroduction = 1;
    pGuard->eUnitFlags &= ~UNITFLAG_NOTC;
    D2QuestArgStrc tKill = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, pGuard);
    A3Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK((pGuard->eUnitFlags & UNITFLAG_NOTC) != 0);
    CHECK(pBlock->nCouncilKillsRemaining == 1);
    CHECK_FALSE(pBlock->bFirstFlailDropped);
    FreeMonstersExcept(tPlayer.pGame, aMonsters);
}

TEST_CASE("quests: A3Q5 rejoin restore, the sequence filter and InitData") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3TempleStart");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Temple(tPlayer);
    D2QuestDataA3Q5Strc * pBlock = pQuest->pQuestSpecificData.pA3Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestArgStrc tStart = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    auto Start = [&]() {
        pQuest->bIsNotIntroduction = 1;
        pQuest->nStateFlag = 0;
        pQuest->nStateFlagPrev = 0;
        A3Q5::PlayerStartedGameCallback(pQuest, &tStart);
    };
    memset(pBlock, 0, sizeof(*pBlock));
    // Nothing: untouched.
    Start();
    CHECK(pQuest->nStateFlag == 0);
    CHECK_FALSE(pBlock->bOrbSmashed);
    // Step0x02 only: 2/3, with Lam Esen done 2/2.
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x02);
    Start();
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pQuest->nStateFlag == 3);
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_Completed);
    Start();
    CHECK(pBlock->bLamEsenComplete != 0);
    CHECK(pQuest->nStateFlag == 2);
    // Step0x03 (with or without Step0x02): 3/4 with Lam Esen, 3/5 without.
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x03);
    Start();
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(pQuest->nStateFlag == 4);
    ClearSlot(pRecord, QUEST_LamEsensTome);
    Unset(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x02);
    Start();
    CHECK(pQuest->nStateFlag == 5);
    // Khalim's Will done: the orb counts as smashed. Step0x04: the game's JustCompleted, intro over.
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04);
    Start();
    CHECK(pBlock->bOrbSmashed);
    CHECK(pQuest->bIsNotIntroduction == 0);
    CHECK(GameFlag(tPlayer.pGame, QUEST_TheBlackenedTemple, QUESTSTATE_JustCompleted));
    ClearSlot(pRecord, QUEST_KhalimsWill);
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);

    // SequenceFilter: live and not at 7 -> true. At 7 it hands to internal id nSequenceQuestId
    // (20 = the Guardian) and returns that filter's answer.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 3;
    CHECK(A3Q5::SequenceFilter(pQuest));
    pQuest->nStateFlag = 7;
    D2QuestDataStrc * pNext = Quest(tPlayer.pGame, (eD2QuestsInternal)pQuest->nSequenceQuestId);
    REQUIRE(pNext != nullptr);
    CHECK(A3Q5::SequenceFilter(pQuest) == pNext->pSequence(pNext));

    // PlayerLeavesGameCallback records the leaver through SetRewardAndFinishFlags without halting.
    D2QuestArgStrc tLeave = MakeArg(tPlayer.pGame, 10, tPlayer.pUnit, nullptr);
    A3Q5::PlayerLeavesGameCallback(pQuest, &tLeave);

    A3Q5::InitData(pQuest);
    CHECK(pQuest->nQuestIdReal == QUEST_TheBlackenedTemple);
    CHECK(pQuest->nSequenceQuestId == QUEST_TheGoldenBird);
    CHECK(pQuest->nInitNo == 6);
    CHECK(pQuest->pActiveFilter == A3Q5::ActiveFilter);
    CHECK(pQuest->sStateFunctions.pCallback[8] == A3Q5::MonsterKilledCallback);
    CHECK(pQuest->sStateFunctions.pCallback[QUESTCALLBACK_PLAYERSTARTEDGAME] == A3Q5::PlayerStartedGameCallback);
    REQUIRE(pQuest->pQuestSpecificData.pA3Q5 != nullptr);
    CHECK(pQuest->pQuestSpecificData.pA3Q5->nCouncilKillCount == 0);
}
