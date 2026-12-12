// Redivivus' own code, not recovered from any Blizzard binary.
//
// A5Q3 Prison of Ice (record 37, internal 33) driven through its callbacks, filters, object functions
// and helpers with a player who joined in Harrogath. Expected values are the branches of the 1.14d
// functions (Source/D2Game/Quests/A5Q3.cpp) and docs/quests.md (Act V table).
#include "Redivivus/Server/test/engine/d2game_quests/quests_a5_fixture.h"

#include "Source/D2Game/Quests/A5Q3.h"
#include "Source/D2Game/Quests/A5Q4.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a5;

namespace {

namespace A5Q3 = D2Game::Quests::QUESTS::A5Q3;

D2QuestDataStrc * Prison(::SGAMEDATA * pGame) {
    return Quest(pGame, QUESTINT_PrisonOfIce);
}

bool Holds(TestPlayer & t, uint32_t nCode) {
    return D2Game::ITEMS::Items::Drop::HasQuestItem(t.pGame, t.pUnit, nCode) != nullptr;
}

uint8_t Status(D2QuestDataStrc * pQuest, TestPlayer & t) {
    uint8_t n = 0xff;
    CHECK(A5Q3::StatusFilter(pQuest, t.pUnit, t.pGame->pQuestControl->pQuestFlags, Record(t), &n));
    return n;
}

}  // namespace

TEST_CASE("quests: A5Q3 ActiveFilter shows the mark per npc and record") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q3Active");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    D2QuestDataStrc * pQuest = Prison(p->pGame);
    D2BitBufferStrc * pRecord = Record(*p);
    pQuest->bIsNotIntroduction = 1;
    pQuest->pQuestSpecificData.pA5Q3->nIceItemCount = 0;

    // Malah 0x201: state 1 -> mark; state 4 with no scroll in the game -> mark; state 2 -> none.
    pQuest->nStateFlag = 1;
    CHECK(A5Q3::ActiveFilter(pQuest, kMalah, p->pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 4;
    CHECK(A5Q3::ActiveFilter(pQuest, kMalah, p->pUnit, pRecord, nullptr));
    pQuest->pQuestSpecificData.pA5Q3->nIceItemCount = 1;
    CHECK_FALSE(A5Q3::ActiveFilter(pQuest, kMalah, p->pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 2;
    CHECK_FALSE(A5Q3::ActiveFilter(pQuest, kMalah, p->pUnit, pRecord, nullptr));
    // RewardAwaits without Step0x08 (Malah's gift not yet given) -> mark; with it -> none.
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits);
    CHECK(A5Q3::ActiveFilter(pQuest, kMalah, p->pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x08);
    CHECK_FALSE(A5Q3::ActiveFilter(pQuest, kMalah, p->pUnit, pRecord, nullptr));

    // Anya 0x200: RewardAwaits without Step0x09 (her weapon) -> mark; with it -> none.
    CHECK(A5Q3::ActiveFilter(pQuest, kAnya, p->pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x09);
    CHECK_FALSE(A5Q3::ActiveFilter(pQuest, kAnya, p->pUnit, pRecord, nullptr));
    ClearQuest(pRecord, QUEST_PrisonOfIce);
    CHECK_FALSE(A5Q3::ActiveFilter(pQuest, kAnya, p->pUnit, pRecord, nullptr));

    // Frozen Anya 0x20f: live quest below state 5, the player holds no "ice " -> mark.
    pQuest->nStateFlag = 3;
    CHECK(A5Q3::ActiveFilter(pQuest, kFrozenAnya, p->pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 5;
    CHECK_FALSE(A5Q3::ActiveFilter(pQuest, kFrozenAnya, p->pUnit, pRecord, nullptr));
    // Any other npc: never.
    CHECK_FALSE(A5Q3::ActiveFilter(pQuest, kQualKehk, p->pUnit, pRecord, nullptr));
}

TEST_CASE("quests: A5Q3 StatusFilter maps the record to the journal byte") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q3Status");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    D2QuestDataStrc * pQuest = Prison(p->pGame);
    D2BitBufferStrc * pRecord = Record(*p);
    // Completed -> 0.
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Completed);
    CHECK(Status(pQuest, *p) == 0);
    ClearQuest(pRecord, QUEST_PrisonOfIce);
    // RewardAwaits: no Step0x08 -> 5; Step0x08 without Step0x09 -> 6; both -> 0xd.
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits);
    CHECK(Status(pQuest, *p) == 5);
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x08);
    CHECK(Status(pQuest, *p) == 6);
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x09);
    CHECK(Status(pQuest, *p) == 0xd);
    ClearQuest(pRecord, QUEST_PrisonOfIce);
    // JustCompleted alone takes the same branch: no Step0x08 -> 5.
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_JustCompleted);
    CHECK(Status(pQuest, *p) == 5);
    ClearQuest(pRecord, QUEST_PrisonOfIce);
    // Closed for the game -> 0.
    pQuest->bIsNotIntroduction = 0;
    CHECK(Status(pQuest, *p) == 0);
    pQuest->bIsNotIntroduction = 1;
    // No scroll anywhere, CannotComplete -> 0xc.
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_CannotCompleteQuestInGame);
    CHECK(Status(pQuest, *p) == 0xc);
    ClearQuest(pRecord, QUEST_PrisonOfIce);
    // From state 5 on -> 0; below it the journal state nStateFlagPrev.
    pQuest->nStateFlag = 5;
    CHECK(Status(pQuest, *p) == 0);
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 3;
    CHECK(Status(pQuest, *p) == 3);

    // In a party where nobody holds the scroll the party scan finds none: still nStateFlagPrev.
    std::unique_ptr<TestPlayer> pMate = MakeAct5Player(1, "qa5q3StatMate");
    REQUIRE(pMate);
    REQUIRE(pMate->Ok());
    {
        ScopedParty tParty(p->pGame, p->pUnit, pMate->pUnit);
        REQUIRE(D2Game::UNIT::SUnit::GetPartyId(p->pUnit) != 0xffff);
        CHECK(Status(pQuest, *p) == 3);
        CHECK(pQuest->pQuestSpecificData.pA5Q3->bScrollOfResistanceFound == 0);
    }
}

TEST_CASE("quests: A5Q3 SequenceFilter opens the quest, then chains to Betrayal") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame);
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Prison(pGame);
    D2QuestDataStrc * pBetrayal = Quest(pGame, QUESTINT_BetrayalOfHaggorath);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    CHECK(A5Q3::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);
    // Finished (state 5): nSequenceQuestId 34 is consumed as internal slot 34, A5Q4 (docs/quests.md,
    // the sequence chain), whose filter opens Betrayal 0 -> 1.
    pQuest->nStateFlag = 5;
    pBetrayal->bIsNotIntroduction = 1;
    pBetrayal->nStateFlag = 0;
    CHECK(A5Q3::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pBetrayal->nStateFlag == 1);
}

TEST_CASE("quests: A5Q3 Malah's first talk moves the quest to state 2") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q3Intro");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    D2QuestDataStrc * pQuest = Prison(p->pGame);
    D2QuestDataA5Q3Strc * pBlock = pQuest->pQuestSpecificData.pA5Q3;
    D2BitBufferStrc * pRecord = Record(*p);
    ScopedNpc tMalah(*p, kMalah);
    REQUIRE(tMalah.Get() != nullptr);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    p->Drain();
    // 0x4e94: talked, state 2, UpdateQuestStep records Step0x02, the gossip goes out (0x27).
    D2QuestArgStrc tArg = NpcMessage(p->pGame, p->pUnit, tMalah.Get(), kMalah, 0x4e94);
    A5Q3::ScrollMessageCallback(pQuest, &tArg);
    CHECK(pBlock->bMalachaiTalked == 1);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x02));
    CHECK(HasByte(p->Drain(), 0x27));

    // UpdateQuestStep at state 3 records Step0x03; a player with RewardAwaits is skipped.
    pQuest->nStateFlag = 3;
    A5Q3::UpdateQuestStep(p->pGame, p->pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x03));
    ClearQuest(pRecord, QUEST_PrisonOfIce);
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits);
    A5Q3::UpdateQuestStep(p->pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x03));
    ClearQuest(pRecord, QUEST_PrisonOfIce);
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Completed);
    A5Q3::UpdateQuestStep(p->pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x03));
    ClearQuest(pRecord, QUEST_PrisonOfIce);

    // Closing Malah's dialog: the talk flag broadcasts journal state 1 and clears.
    D2QuestArgStrc tClose = MakeArg(p->pGame, 2, p->pUnit, tMalah.Get());
    A5Q3::NpcDeactivateCallback(pQuest, &tClose);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bMalachaiTalked == 0);
    // Another npc is ignored.
    pBlock->bMalachaiTalked = 1;
    D2QuestArgStrc tOther = MakeArg(p->pGame, 2, p->pUnit, p->pUnit);
    A5Q3::NpcDeactivateCallback(pQuest, &tOther);
    CHECK(pBlock->bMalachaiTalked == 1);

    // NotifyQuestState sends the 0x5D of internal quest 0x21 unless the player is done and not just
    // done: a fresh record sends it.
    pQuest->nQuestPacketFlags = 0;
    p->Drain();
    A5Q3::NotifyQuestState(p->pGame, p->pUnit, nullptr);
    CHECK(HasAlert(p->Drain(), 0x21, 0));
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Completed);
    A5Q3::NotifyQuestState(p->pGame, p->pUnit, nullptr);
    CHECK_FALSE(HasAlert(p->Drain(), 0x21, 0));
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_CannotCompleteQuestInGame);
    A5Q3::NotifyQuestState(p->pGame, p->pUnit, nullptr);
    CHECK(HasAlert(p->Drain(), 0x21, 0));
}

TEST_CASE("quests: A5Q3 Malah's scroll frees Anya and both rewards complete the quest") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q3Rescue");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Prison(pGame);
    D2QuestDataA5Q3Strc * pBlock = pQuest->pQuestSpecificData.pA5Q3;
    D2BitBufferStrc * pRecord = Record(*p);
    ScopedNpc tMalah(*p, kMalah);
    ScopedNpc tAnya(*p, kAnya);
    REQUIRE(tMalah.Get() != nullptr);
    REQUIRE(tAnya.Get() != nullptr);
    PortalFlagReset tFlag(D2Common::Units::UnitGetRoom(p->pUnit));
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 3;
    pQuest->nStateFlagPrev = 1;
    pBlock->nIceItemCount = 0;
    pBlock->nAnyaState = 0;
    pBlock->bTransformComplete = 0;
    p->Drain();

    // 0x4e9f: "ice " into the inventory, the game count 1, 0x5D quest 33 flags 1, the scroll flag.
    D2QuestArgStrc tGive = NpcMessage(pGame, p->pUnit, tMalah.Get(), kMalah, 0x4e9f);
    A5Q3::ScrollMessageCallback(pQuest, &tGive);
    CHECK(Holds(*p, kIce));
    CHECK(pBlock->nIceItemCount == 1);
    CHECK(pBlock->bIceScrollCollected == 1);
    CHECK(HasAlert(p->Drain(), 33, 1));
    // Once per game: asked again, nothing changes.
    A5Q3::ScrollMessageCallback(pQuest, &tGive);
    CHECK(pBlock->nIceItemCount == 1);

    // Holding it: the journal shows 4, the frozen Anya loses her mark, Malah offers no scroll gossip.
    CHECK(Status(pQuest, *p) == 4);
    CHECK_FALSE(A5Q3::ActiveFilter(pQuest, kFrozenAnya, p->pUnit, Record(*p), nullptr));
    pQuest->nStateFlag = 4;
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tMalah.Get()).empty());
    pQuest->nStateFlag = 3;
    // Closing Malah's dialog with the scroll collected: journal state 4, the flag cleared.
    D2QuestArgStrc tClose = MakeArg(pGame, 2, p->pUnit, tMalah.Get());
    A5Q3::NpcDeactivateCallback(pQuest, &tClose);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(pBlock->bIceScrollCollected == 0);

    // Join handlers count the held scroll: event 13 sets the count 1 and jumps to state 3 / journal 4;
    // event 14 adds one more.
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, p->pUnit, nullptr);
    pBlock->nIceItemCount = 0;
    A5Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->nIceItemCount == 1);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 4);
    D2QuestArgStrc tJoin = MakeArg(pGame, 0xe, p->pUnit, nullptr);
    A5Q3::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pBlock->nIceItemCount == 2);
    // A leaving holder takes his scroll out of the count.
    D2QuestArgStrc tLeave = MakeArg(pGame, 0xa, p->pUnit, nullptr);
    A5Q3::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK(pBlock->nIceItemCount == 1);

    // The frozen Anya object (0x22e) beside the player, as SpawnFrozenAnya places it once.
    pBlock->bFrozenAnyaSpawning = 0;
    A5Q3::SpawnFrozenAnya(pGame, p->pUnit);
    CHECK(pBlock->bFrozenAnyaSpawning == 1);
    D2UnitStrc * pIce = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_OBJECT, pBlock->nFrozenAnyaObjectGUID);
    REQUIRE(pIce != nullptr);
    CHECK(UnitGetClass(pIce) == 0x22e);

    // Operating it with the scroll: the scroll is used up, state 5, Anya found (1), JustCompleted and
    // RewardAwaits, journal 5, the transform timer armed with the object's coordinates.
    D2ObjectOperateFnArg tOp;
    memset(&tOp, 0, sizeof(tOp));
    tOp.sArg.pGame = pGame;
    tOp.sArg.pVictim = pIce;
    tOp.pAttacker = p->pUnit;
    tOp.nObjectClassId = 0x22e;
    D2QuestTimerStrc * pTimerBefore = pGame->pQuestControl->pTimer;
    CHECK(A5Q3::OperateFuncRescueAnyaFromPortal(&tOp) == 0);
    CHECK_FALSE(Holds(*p, kIce));
    CHECK(pBlock->nIceItemCount == 0);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 5);
    CHECK(pBlock->nAnyaState == 1);
    CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits));
    CHECK(pBlock->bTransformComplete == 1);
    CHECK(pBlock->nTransformX == D2Common::Units::GetXPosFromDynamicPathUnit(pIce));
    CHECK(pBlock->nTransformY == D2Common::Units::GetYPosFromDynamicPathUnit(pIce));
    REQUIRE(pGame->pQuestControl->pTimer != pTimerBefore);
    CHECK(pGame->pQuestControl->pTimer->pfUpdate == A5Q3::TransformFrozenAnya);
    CHECK(pGame->pQuestControl->pTimer->dwTimeout == 1);
    // The player who freed her is not locked out.
    CHECK_FALSE(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_CannotCompleteQuestInGame));

    // The transform timer: step 0 stops the ice object (mode 2), step 1 spawns the thawed Anya
    // (0x20f) at the stored coordinates, takes the object out of its room and re-runs the chain.
    pBlock->nPresetObjectUnit = UnitGetId(pIce);
    pBlock->bAnyaTransformed = 0;
    pBlock->nTransformStep = 0;
    CHECK(A5Q3::TransformFrozenAnya(pGame, pQuest) == 0);
    CHECK(pBlock->nTransformStep == 1);
    CHECK(UnitGetMode(pIce) == 2);
    CHECK(A5Q3::TransformFrozenAnya(pGame, pQuest) == 1);
    CHECK(pBlock->nTransformStep == 2);
    CHECK(pBlock->bAnyaTransformed == 1);
    CHECK(pBlock->bTransformComplete == 0);
    D2UnitStrc * pThawed = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, pBlock->nAnyaMonsterGUID);
    REQUIRE(pThawed != nullptr);
    CHECK(UnitGetClass(pThawed) == kFrozenAnya);
    // Done: a third call does nothing.
    CHECK(A5Q3::TransformFrozenAnya(pGame, pQuest) == 0);

    // Malah 0x4ea4 with RewardAwaits: "tr2 " given, Step0x08, 0x5D flags 2; no Step0x09 yet, so the
    // journal goes to 6; Anya found (1) -> the thawed Anya is despawned, she is reachable and rescued (2).
    p->Drain();
    D2QuestArgStrc tGift = NpcMessage(pGame, p->pUnit, tMalah.Get(), kMalah, 0x4ea4);
    A5Q3::ScrollMessageCallback(pQuest, &tGift);
    CHECK(Holds(*p, kTr2));
    CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x08));
    CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Completed));
    CHECK(HasAlert(p->Drain(), 33, 2));
    CHECK(pQuest->nStateFlagPrev == 6);
    CHECK(pBlock->bFrozenAnyaDespawned == 1);
    CHECK(pBlock->bAnyaReachable == 1);
    CHECK(pBlock->nAnyaState == 2);

    // Anya's gossip with RewardAwaits and no Step0x09: row 5.
    CHECK(!GossipStrings(pQuest, 5, kAnya).empty());
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tAnya.Get()) == GossipStrings(pQuest, 5, kAnya));
    // Malah has given hers (Step0x08): no row 5 for her.
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tMalah.Get()).empty());

    // Anya 0x4ea8: a rare from the normal table of the player's class (barbarian: ba1..ba5, the 1.14d
    // gaQ33_Normal_BarbarianAxeCodes), 0x5D flags 0x10, Step0x09; with Step0x08 already set the quest
    // completes; Step0x10 guards the roll.
    const std::vector<uint32_t> aItems = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
    D2QuestArgStrc tWeapon = NpcMessage(pGame, p->pUnit, tAnya.Get(), kAnya, 0x4ea8);
    A5Q3::ScrollMessageCallback(pQuest, &tWeapon);
    std::vector<D2UnitStrc *> aNew = NewUnits(pGame, UNIT_ITEM, aItems);
    REQUIRE(aNew.size() == 1);
    const uint32_t nCode = (uint32_t)D2Common::DATATBLS::ItemTbls::ItemsGetLine(UnitGetClass(aNew[0]))->dwCode;
    CHECK((nCode == Code("ba1 ") || nCode == Code("ba2 ") || nCode == Code("ba3 ") || nCode == Code("ba4 ") || nCode == Code("ba5 ")));
    CHECK(D2Common::ITEMS::Items::GetItemQuality(aNew[0]) == QUALITY_RARE);
    CHECK(HasAlert(p->Drain(), 33, 0x10));
    CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x09));
    CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits));
    CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x10));
    // Completed: a second ask rolls nothing.
    const std::vector<uint32_t> aItems2 = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
    A5Q3::ScrollMessageCallback(pQuest, &tWeapon);
    CHECK(NewUnits(pGame, UNIT_ITEM, aItems2).empty());

    // After completion Malah re-gives a lost Scroll of Resistance once per game (not read: no
    // Step0x07, none held). Held: nothing.
    pBlock->bScrollOfResistanceUsed = 0;
    A5Q3::ScrollMessageCallback(pQuest, &tGift);
    CHECK(pBlock->bScrollOfResistanceUsed == 0);
    Q::RemoveQuestItemFromPlayer(pGame, p->pUnit, kTr2);
    REQUIRE_FALSE(Holds(*p, kTr2));
    // Her gossip offers it: row 5... unless Step0x08 is set, which the asm tests twice (the second test
    // is inverted), so with Step0x08 set no row 5 is added (A5Q3.cpp NpcActivateCallback).
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tMalah.Get()).empty());
    A5Q3::ScrollMessageCallback(pQuest, &tGift);
    CHECK(Holds(*p, kTr2));
    CHECK(pBlock->bScrollOfResistanceUsed == 1);

    // A finished player: event 13 marks Anya rescued (2) and the clean-up done.
    pBlock->nAnyaState = 0;
    pBlock->nAnyaStateExtra = 0;
    A5Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->nAnyaState == 2);
    CHECK(pBlock->nAnyaStateExtra == 1);
}
