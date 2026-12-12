// Redivivus' own code, not recovered from any Blizzard binary.
//
// A5Q3 Prison of Ice: party credit, level changes, gossip rows, the difficulty reward tiers, the
// resistance bonus, and the object/escort helpers. Expected values are the branches of the 1.14d
// functions (Source/D2Game/Quests/A5Q3.cpp, Quests/Quest40.cpp) and docs/quests.md.
#include "Redivivus/Server/test/engine/d2game_quests/quests_a5_fixture.h"

#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/Quests/A5Q3.h"
#include "Source/D2Game/Quests/Quests/Quest40.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a5;

namespace {

namespace A5Q3 = D2Game::Quests::QUESTS::A5Q3;

D2QuestDataStrc * Prison(::SGAMEDATA * pGame) {
    return Quest(pGame, QUESTINT_PrisonOfIce);
}

D2UnitStrc * SpawnBeside(TestPlayer & t, uint32_t nClass, int nDx = 3) {
    return Q::SpawnMonsterNearCoords(t.pGame, D2Common::Units::GetXPosFromDynamicPathUnit(t.pUnit) + nDx,
                                     D2Common::Units::GetYPosFromDynamicPathUnit(t.pUnit) + 3, D2Common::Units::UnitGetRoom(t.pUnit), 0, nClass);
}

D2ObjectInitFnArg InitArg(TestPlayer & t, D2UnitStrc * pObject) {
    D2ObjectInitFnArg tArg;
    memset(&tArg, 0, sizeof(tArg));
    tArg.pGame = t.pGame;
    tArg.pObject = pObject;
    tArg.pRoom = D2Common::Units::UnitGetRoom(t.pUnit);
    tArg.nX = D2Common::Units::GetXPosFromDynamicPathUnit(t.pUnit) + 4;
    tArg.nY = D2Common::Units::GetYPosFromDynamicPathUnit(t.pUnit) + 4;
    return tArg;
}

// The unit's full stat value: base plus every attached list (GetUnitStat reads the base array only).
int32_t Stat(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return D2Common::Stats::StatsEx::UnitGetStatValueUnchecked(pUnit, eStat, 0);
}

bool IsDead(D2UnitStrc * pUnit) {
    return UnitGetMode(pUnit) == eD2MonsterAnimMode_ns::Dead || UnitGetMode(pUnit) == eD2MonsterAnimMode_ns::Death;
}

}  // namespace

TEST_CASE("quests: A5Q3 credit spreads to party members in Act V and locks out the rest") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> pA = MakeAct5Player(4, "qa5q3PartyA");
    std::unique_ptr<TestPlayer> pB = MakeAct5Player(1, "qa5q3PartyB");
    REQUIRE(pA);
    REQUIRE(pB);
    REQUIRE(pA->Ok());
    REQUIRE(pB->Ok());
    TestPlayer tFar(0, "qa5q3PartyFar");
    REQUIRE(tFar.Ok());
    QuestScope tScope(pA->pGame);
    ::SGAMEDATA * pGame = pA->pGame;
    D2BitBufferStrc * pRecA = Record(*pA);
    D2BitBufferStrc * pRecB = Record(*pB);
    D2BitBufferStrc * pRecFar = Record(tFar);
    {
        // No party: PropagateCompleteToParty does nothing for a JustCompleted player.
        Set(pRecA, QUEST_PrisonOfIce, QUESTSTATE_JustCompleted);
        A5Q3::PropagateCompleteToParty(pGame, pA->pUnit, nullptr);
        CHECK_FALSE(Has(pRecA, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits));
    }
    {
        ScopedParty tParty(pGame, pA->pUnit, pB->pUnit);
        D2Game::UNIT::Party::AddUnitToParty(pGame, tParty.Id(), tFar.pUnit);
        // A's JustCompleted credits every member standing in Act V: JustCompleted + RewardAwaits
        // (SetCompleteForPartyMember); the member in the Rogue Encampment (Act I) gets nothing.
        A5Q3::PropagateCompleteToParty(pGame, pA->pUnit, nullptr);
        CHECK(Has(pRecA, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits));
        CHECK(Has(pRecB, QUEST_PrisonOfIce, QUESTSTATE_JustCompleted));
        CHECK(Has(pRecB, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits));
        CHECK_FALSE(Has(pRecFar, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits));
        // A member already done is left alone.
        ClearQuest(pRecB, QUEST_PrisonOfIce);
        Set(pRecB, QUEST_PrisonOfIce, QUESTSTATE_Completed);
        A5Q3::PropagateCompleteToParty(pGame, pA->pUnit, nullptr);
        CHECK_FALSE(Has(pRecB, QUEST_PrisonOfIce, QUESTSTATE_JustCompleted));
        D2Game::UNIT::Party::RemoveUnitFromParty(pGame, tFar.pUnit);
    }
    // SetCannotComplete: a player with no progress is locked out and told (0x5D 0x21, status 0xc);
    // one with RewardAwaits or JustCompleted or Completed is not.
    ClearQuest(pRecB, QUEST_PrisonOfIce);
    pB->Drain();
    A5Q3::SetCannotComplete(pGame, pB->pUnit, nullptr);
    CHECK(Has(pRecB, QUEST_PrisonOfIce, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(HasAlert(pB->Drain(), 0x21, 0, 0xc));
    A5Q3::SetCannotComplete(pGame, pA->pUnit, nullptr);
    CHECK_FALSE(Has(pRecA, QUEST_PrisonOfIce, QUESTSTATE_CannotCompleteQuestInGame));
    ClearQuest(pRecA, QUEST_PrisonOfIce);
    Set(pRecA, QUEST_PrisonOfIce, QUESTSTATE_JustCompleted);
    A5Q3::SetCannotComplete(pGame, pA->pUnit, nullptr);
    CHECK_FALSE(Has(pRecA, QUEST_PrisonOfIce, QUESTSTATE_CannotCompleteQuestInGame));
    ClearQuest(pRecA, QUEST_PrisonOfIce);
    Set(pRecA, QUEST_PrisonOfIce, QUESTSTATE_Completed);
    A5Q3::SetCannotComplete(pGame, pA->pUnit, nullptr);
    CHECK_FALSE(Has(pRecA, QUEST_PrisonOfIce, QUESTSTATE_CannotCompleteQuestInGame));
}

TEST_CASE("quests: A5Q3 level changes open the quest, clean up and lock out on the way down") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q3Level");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Prison(pGame);
    D2QuestDataA5Q3Strc * pBlock = pQuest->pQuestSpecificData.pA5Q3;
    D2BitBufferStrc * pRecord = Record(*p);
    pQuest->bIsNotIntroduction = 1;

    // Entering 0x70 at state 0 opens the quest (1) and runs the clean-up: the rescued Anya monster
    // (0x200) is killed and taken out of its room, the 0x202 unit is killed instantly (hit points 0),
    // the object it names gets event 7 next frame, and the clean-up is marked done.
    D2UnitStrc * pAnyaUnit = SpawnBeside(*p, kAnya);
    D2UnitStrc * pGuard = SpawnBeside(*p, kNihlathakTown, 5);
    REQUIRE(pAnyaUnit != nullptr);
    REQUIRE(pGuard != nullptr);
    pBlock->bFrozenAnyaSpawning = 0;
    A5Q3::SpawnFrozenAnya(pGame, p->pUnit);
    D2UnitStrc * pObject = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_OBJECT, pBlock->nFrozenAnyaObjectGUID);
    REQUIRE(pObject != nullptr);
    pBlock->bFrozenAnyaSpawned = 1;
    pBlock->nAnyaState = 0;
    pBlock->nFrozenAnyaGUID = UnitGetId(pAnyaUnit);
    pBlock->bAnyaMonsterAlive = 1;
    pBlock->nAnyaCorpseGUID = UnitGetId(pGuard);
    pBlock->nNihlathakObjectGUID = UnitGetId(pObject);
    pBlock->nAnyaStateExtra = 0;
    pQuest->nStateFlag = 0;
    D2QuestArgStrc t70 = MakeLevelArg(pGame, p->pUnit, LEVEL_Harrogath, 0x70);
    A5Q3::ChangedLevelCallback(pQuest, &t70);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pBlock->bFrozenAnyaSpawned == 0);
    CHECK(D2Common::Units::UnitGetRoom(pAnyaUnit) == nullptr);
    CHECK(IsDead(pAnyaUnit));
    CHECK(pBlock->bAnyaMonsterAlive == 0);
    CHECK(Stat(pGuard, UNITSTAT_hitpoints) == 0);
    CHECK(IsDead(pGuard));
    CHECK(pBlock->nAnyaStateExtra == 1);
    // Units gone from the table: the clean-up removes their inactive records instead.
    pBlock->bFrozenAnyaSpawned = 1;
    pBlock->nFrozenAnyaGUID = -1;
    pBlock->bAnyaMonsterAlive = 1;
    pBlock->nAnyaCorpseGUID = -1;
    pQuest->nStateFlag = 0;
    A5Q3::ChangedLevelCallback(pQuest, &t70);
    CHECK(pBlock->bFrozenAnyaSpawned == 0);
    CHECK(pBlock->bAnyaMonsterAlive == 0);

    // 0x71 at state <= 2 with no journal: state 3, journal 1, Step0x03 for the player.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc t71 = MakeLevelArg(pGame, p->pUnit, 0x70, 0x71);
    A5Q3::ChangedLevelCallback(pQuest, &t71);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x03));
    // 0x72 with a journal already shown: state 3 again and the steps re-synced, the journal kept.
    ClearQuest(pRecord, QUEST_PrisonOfIce);
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 2;
    D2QuestArgStrc t72 = MakeLevelArg(pGame, p->pUnit, 0x71, 0x72);
    A5Q3::ChangedLevelCallback(pQuest, &t72);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x03));
    ClearQuest(pRecord, QUEST_PrisonOfIce);

    // Leaving Harrogath (old 0x6d) at state 2: the player leaves the list, state 3, journal 1.
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(p->pUnit));
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tOut = MakeLevelArg(pGame, p->pUnit, LEVEL_Harrogath, 0x6e);
    A5Q3::ChangedLevelCallback(pQuest, &tOut);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(p->pUnit)));
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x03));
    // A player with RewardAwaits leaving at state 2 changes nothing.
    ClearQuest(pRecord, QUEST_PrisonOfIce);
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits);
    pQuest->nStateFlag = 2;
    A5Q3::ChangedLevelCallback(pQuest, &tOut);
    CHECK(pQuest->nStateFlag == 2);
    ClearQuest(pRecord, QUEST_PrisonOfIce);

    // Entering 0x79..0x7c before the rescue (docs/quests.md): everyone without progress is locked out,
    // state 6, Anya counted as rescued (2).
    pQuest->nStateFlag = 3;
    pBlock->nAnyaState = 0;
    pBlock->nAnyaStateExtra = 0;
    D2QuestArgStrc t7a = MakeLevelArg(pGame, p->pUnit, 0x6f, 0x7a);
    A5Q3::ChangedLevelCallback(pQuest, &t7a);
    CHECK(pQuest->nStateFlag == 6);
    CHECK(pBlock->nAnyaState == 2);
    CHECK(pBlock->nAnyaStateExtra == 1);
    CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_CannotCompleteQuestInGame));
    // From state 5 on it does nothing.
    pQuest->nStateFlag = 5;
    D2QuestArgStrc t7c = MakeLevelArg(pGame, p->pUnit, 0x6f, 0x7c);
    A5Q3::ChangedLevelCallback(pQuest, &t7c);
    CHECK(pQuest->nStateFlag == 5);
}

TEST_CASE("quests: A5Q3 npc gossip rows follow the state and the record") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q3Gossip");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Prison(pGame);
    D2QuestDataA5Q3Strc * pBlock = pQuest->pQuestSpecificData.pA5Q3;
    D2BitBufferStrc * pRecord = Record(*p);
    ScopedNpc tMalah(*p, kMalah);
    ScopedNpc tQual(*p, kQualKehk);
    REQUIRE(tMalah.Get() != nullptr);
    REQUIRE(tQual.Get() != nullptr);
    pQuest->bIsNotIntroduction = 1;
    pBlock->nIceItemCount = 0;

    // Malah at state 4, the scroll not yet given in this game: row 3.
    pQuest->nStateFlag = 4;
    CHECK(!GossipStrings(pQuest, 3, kMalah).empty());
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tMalah.Get()) == GossipStrings(pQuest, 3, kMalah));
    // Given already: nothing.
    pBlock->nIceItemCount = 1;
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tMalah.Get()).empty());
    pBlock->nIceItemCount = 0;
    // Other states: the row gdwQuestCallbackAddressQ33[state] = {-1, 0, 1, 2, 3, 4, 5}[state].
    pQuest->nStateFlag = 1;
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tQual.Get()) == GossipStrings(pQuest, 0, kQualKehk));
    pQuest->nStateFlag = 3;
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tQual.Get()) == GossipStrings(pQuest, 2, kQualKehk));
    pQuest->nStateFlag = 0;
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tQual.Get()).empty());
    // From state 5 on, without JustCompleted: nothing; closed for the game: nothing.
    pQuest->nStateFlag = 5;
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tQual.Get()).empty());
    pQuest->nStateFlag = 2;
    pQuest->bIsNotIntroduction = 0;
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tQual.Get()).empty());
    pQuest->bIsNotIntroduction = 1;
    // A participant hears row 6.
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(p->pUnit));
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tQual.Get()) == GossipStrings(pQuest, 6, kQualKehk));
    Q::RemovePlayerFromList(&pQuest->sQuestGUID, UnitGetId(p->pUnit));
    // Completed (and not a participant): nothing.
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Completed);
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tQual.Get()).empty());
    ClearQuest(pRecord, QUEST_PrisonOfIce);
    // RewardAwaits: any other npc hears row 5.
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits);
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, tQual.Get()) == GossipStrings(pQuest, 5, kQualKehk));
    ClearQuest(pRecord, QUEST_PrisonOfIce);

    // The thawed Anya (0x20f) talked to at state 6 is killed; at another state left alone.
    D2UnitStrc * pThawed = SpawnBeside(*p, kFrozenAnya);
    REQUIRE(pThawed != nullptr);
    pQuest->nStateFlag = 5;
    Gossip(A5Q3::NpcActivateCallback, pQuest, *p, pThawed);
    CHECK_FALSE(IsDead(pThawed));
    pQuest->nStateFlag = 6;
    CHECK(Gossip(A5Q3::NpcActivateCallback, pQuest, *p, pThawed).empty());
    CHECK(IsDead(pThawed));

    // 0x4ea3 (the frozen Anya's "need the scroll" line) at state <= 3: state 4, clean-up, journal 3.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 1;
    pBlock->bFrozenAnyaSpawned = 0;
    pBlock->bAnyaMonsterAlive = 0;
    pBlock->nAnyaStateExtra = 0;
    D2QuestArgStrc tNeed = NpcMessage(pGame, p->pUnit, tQual.Get(), kQualKehk, 0x4ea3);
    A5Q3::ScrollMessageCallback(pQuest, &tNeed);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(pBlock->nAnyaStateExtra == 1);
}

TEST_CASE("quests: A5Q3 Anya's weapon tier follows difficulty and character level") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q3Tier");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Prison(pGame);
    ScopedNpc tAnya(*p, kAnya);
    REQUIRE(tAnya.Get() != nullptr);
    const uint8_t nDifficulty = pGame->nDifficulty;
    // Nightmare above level 45: the exceptional barbarian helms ba6..baa; Hell above 65: the elite
    // bab..baf (the 1.14d tables ScrollMessageCallback picks for difficulty 1 and 2).
    struct Tier {
        uint8_t nDifficulty;
        int32_t nLevel;
        const char * aCodes[5];
    };
    const Tier aTiers[2] = {
        {1, 46, {"ba6 ", "ba7 ", "ba8 ", "ba9 ", "baa "}},
        {2, 66, {"bab ", "bac ", "bad ", "bae ", "baf "}},
    };
    for (const Tier & t : aTiers) {
        pGame->nDifficulty = t.nDifficulty;
        D2BitBufferStrc * pRecord = Record(*p);
        ClearQuest(pRecord, QUEST_PrisonOfIce);
        Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_RewardAwaits);
        SetLevel(p->pUnit, t.nLevel);
        const std::vector<uint32_t> aItems = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
        D2QuestArgStrc tWeapon = NpcMessage(pGame, p->pUnit, tAnya.Get(), kAnya, 0x4ea8);
        A5Q3::ScrollMessageCallback(pQuest, &tWeapon);
        std::vector<D2UnitStrc *> aNew = NewUnits(pGame, UNIT_ITEM, aItems);
        CHECK(aNew.size() == 1);
        if (aNew.size() == 1) {
            const uint32_t nCode = (uint32_t)D2Common::DATATBLS::ItemTbls::ItemsGetLine(UnitGetClass(aNew[0]))->dwCode;
            bool bInTier = false;
            for (const char * sz : t.aCodes) {
                bInTier = bInTier || nCode == Code(sz);
            }
            CHECK(bInTier);
        }
        // No Step0x08 (Malah's gift): Step0x09 and the guard, not yet Completed.
        CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x09));
        CHECK(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x10));
        CHECK_FALSE(Has(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Completed));
        // The guard: asked again, nothing rolls.
        const std::vector<uint32_t> aItems2 = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
        A5Q3::ScrollMessageCallback(pQuest, &tWeapon);
        CHECK(NewUnits(pGame, UNIT_ITEM, aItems2).empty());
        ClearQuest(pRecord, QUEST_PrisonOfIce);
    }
    pGame->nDifficulty = nDifficulty;
}

TEST_CASE("quests: A5Q3 the read Scroll of Resistance adds 10 resistance per difficulty") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q3Resist");
    REQUIRE(p);
    REQUIRE(p->Ok());
    D2UnitDataPlayerStrc * pData = D2Common::Units::GetPlayerData(p->pUnit);
    const int32_t nFire = Stat(p->pUnit, UNITSTAT_fireresist);
    const int32_t nLight = Stat(p->pUnit, UNITSTAT_lightresist);
    const int32_t nCold = Stat(p->pUnit, UNITSTAT_coldresist);
    const int32_t nPoison = Stat(p->pUnit, UNITSTAT_poisonresist);
    // None read: nothing.
    A5Q3::CalcBonusResistances(p->pGame, p->pUnit);
    CHECK(Stat(p->pUnit, UNITSTAT_fireresist) == nFire);
    // Step0x07 on normal and hell: +20 to all four (CalcBonusResistances sums 10 per record).
    Set(pData->pQuestRecord[0], QUEST_PrisonOfIce, QUESTSTATE_Step0x07);
    Set(pData->pQuestRecord[2], QUEST_PrisonOfIce, QUESTSTATE_Step0x07);
    p->Drain();
    A5Q3::CalcBonusResistances(p->pGame, p->pUnit);
    CHECK(Stat(p->pUnit, UNITSTAT_fireresist) == nFire + 20);
    CHECK(Stat(p->pUnit, UNITSTAT_lightresist) == nLight + 20);
    CHECK(Stat(p->pUnit, UNITSTAT_coldresist) == nCold + 20);
    CHECK(Stat(p->pUnit, UNITSTAT_poisonresist) == nPoison + 20);
    CHECK(!p->Drain().empty());
    // Nightmare too: +30 more in one list.
    Set(pData->pQuestRecord[1], QUEST_PrisonOfIce, QUESTSTATE_Step0x07);
    A5Q3::CalcBonusResistances(p->pGame, p->pUnit);
    CHECK(Stat(p->pUnit, UNITSTAT_fireresist) == nFire + 50);
    CHECK(Stat(p->pUnit, UNITSTAT_poisonresist) == nPoison + 50);
}

TEST_CASE("quests: A5Q3 join handlers restore the stage and lock Betrayal until the rescue") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q3Join");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Prison(pGame);
    D2QuestDataStrc * pBetrayal = Quest(pGame, QUESTINT_BetrayalOfHaggorath);
    D2QuestDataA5Q3Strc * pBlock = pQuest->pQuestSpecificData.pA5Q3;
    D2BitBufferStrc * pRecord = Record(*p);
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, p->pUnit, nullptr);
    pBlock->nIceItemCount = 0;
    pQuest->bIsNotIntroduction = 1;
    // Step0x03 -> state 3, journal 1; Step0x02 -> state 2, journal 1.
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x03);
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    A5Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    ClearQuest(pRecord, QUEST_PrisonOfIce);
    Set(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x02);
    pQuest->nStateFlag = 0;
    A5Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    // Closed for the game: nothing restored.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 0;
    A5Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    ClearQuest(pRecord, QUEST_PrisonOfIce);

    // Event 14 once Prison is closed (or past state 5) with Betrayal live: a joiner without the rescue
    // gets Betrayal CannotComplete; with Prison done, not.
    D2QuestArgStrc tJoin = MakeArg(pGame, 0xe, p->pUnit, nullptr);
    pBetrayal->bIsNotIntroduction = 1;
    A5Q3::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(Has(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_CannotCompleteQuestInGame));
    ClearQuest(pRecord, QUEST_BetrayalOfHaggorath);
    const eD2QuestState aDone[3] = {QUESTSTATE_RewardAwaits, QUESTSTATE_Step0x06, QUESTSTATE_Completed};
    for (eD2QuestState e : aDone) {
        Set(pRecord, QUEST_PrisonOfIce, e);
        A5Q3::PlayerJoinedGameCallback(pQuest, &tJoin);
        CHECK_FALSE(Has(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_CannotCompleteQuestInGame));
        ClearQuest(pRecord, QUEST_PrisonOfIce);
    }
    // Betrayal closed too: nothing.
    pBetrayal->bIsNotIntroduction = 0;
    A5Q3::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK_FALSE(Has(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_CannotCompleteQuestInGame));
    // A party scan with nobody holding the scroll leaves the flag clear.
    pBlock->bScrollOfResistanceFound = 0;
    A5Q3::CheckPlayerHasScrollOfResistance(pGame, p->pUnit, nullptr);
    CHECK(pBlock->bScrollOfResistanceFound == 0);
}

TEST_CASE("quests: A5Q3 the frozen Anya objects, the escort and the rescue portal") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q3Escort");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Prison(pGame);
    D2QuestDataA5Q3Strc * pBlock = pQuest->pQuestSpecificData.pA5Q3;
    pQuest->bIsNotIntroduction = 1;

    // SpawnFrozenAnya: closed quest or already spawning -> nothing.
    pQuest->bIsNotIntroduction = 0;
    pBlock->bFrozenAnyaSpawning = 0;
    A5Q3::SpawnFrozenAnya(pGame, p->pUnit);
    CHECK(pBlock->bFrozenAnyaSpawning == 0);
    pQuest->bIsNotIntroduction = 1;
    A5Q3::SpawnFrozenAnya(pGame, p->pUnit);
    REQUIRE(pBlock->bFrozenAnyaSpawning == 1);
    const int32_t nIce = pBlock->nFrozenAnyaObjectGUID;
    A5Q3::SpawnFrozenAnya(pGame, p->pUnit);
    CHECK(pBlock->nFrozenAnyaObjectGUID == nIce);
    D2UnitStrc * pIce = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_OBJECT, nIce);
    REQUIRE(pIce != nullptr);

    // The object init of the start spot records its GUID (and schedules nothing once spawning).
    D2ObjectInitFnArg tInit = InitArg(*p, pIce);
    A5Q3::InitFuncDrehyaStartOutsideTown(&tInit);
    CHECK(pBlock->nAnyaStartObjectGUID == nIce);
    pBlock->bFrozenAnyaSpawning = 0;
    pBlock->nAnyaStartObjectGUID = 0;
    A5Q3::InitFuncDrehyaStartOutsideTown(&tInit);
    CHECK(pBlock->nAnyaStartObjectGUID == nIce);
    // The prison object init records its GUID and, below journal 2, shows journal 2.
    pQuest->nStateFlagPrev = 1;
    A5Q3::InitFuncFrozenAnya(&tInit);
    CHECK(pBlock->nPresetObjectUnit == nIce);
    CHECK(pQuest->nStateFlagPrev == 2);
    // OnNpcNotifyPlayers: the same journal 2 from below 2 only.
    pQuest->nStateFlagPrev = 0;
    A5Q3::OnNpcNotifyPlayers(pGame);
    CHECK(pQuest->nStateFlagPrev == 2);
    pQuest->nStateFlagPrev = 3;
    A5Q3::OnNpcNotifyPlayers(pGame);
    CHECK(pQuest->nStateFlagPrev == 3);

    // The Nihlathak town init: records the object, spawns 0x202 once at the init coordinates.
    pBlock->nAnyaStateExtra = 0;
    pBlock->bAnyaMonsterAlive = 0;
    pBlock->pAnyaRescuedDrlgMap = nullptr;
    A5Q3::InitFuncNihlathakStartInTown(&tInit);
    CHECK(pBlock->nNihlathakObjectGUID == nIce);
    REQUIRE(pBlock->bAnyaMonsterAlive == 1);
    D2UnitStrc * pTownUnit = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, pBlock->nAnyaCorpseGUID);
    REQUIRE(pTownUnit != nullptr);
    CHECK(UnitGetClass(pTownUnit) == kNihlathakTown);
    // The rescued-Anya map AI arriving afterwards goes to that unit once (OnPresetObjectLoad2).
    D2PathPosStrc aPath[2] = {{0, 10, 20}, {1, 30, 40}};
    D2MapAIStrc tMap = {2, aPath};
    pBlock->bAnyaRescuedMapTaken = 0;
    A5Q3::OnPresetObjectLoad2(pGame, nullptr, nullptr);
    CHECK(pBlock->bAnyaRescuedMapTaken == 0);
    A5Q3::OnPresetObjectLoad2(pGame, nullptr, &tMap);
    CHECK(pBlock->bAnyaRescuedMapTaken == 1);
    CHECK(pBlock->pAnyaRescuedDrlgMap == nullptr);
    D2MapAIStrc * pTaken = *D2Game::Ai::AiGeneral::GetMonsterMapAi(pTownUnit);
    REQUIRE(pTaken != nullptr);
    CHECK(pTaken->nSize == 2);
    CHECK(pTaken->pPosition[1].nXpos == 30);
    // KillAnyaMonsterTimer kills it instantly.
    A5Q3::KillAnyaMonsterTimer(pGame, nullptr);
    CHECK(Stat(pTownUnit, UNITSTAT_hitpoints) == 0);
    CHECK(IsDead(pTownUnit));
    // Spawned once: a second init spawns nothing more.
    const int32_t nTown = pBlock->nAnyaCorpseGUID;
    A5Q3::InitFuncNihlathakStartInTown(&tInit);
    CHECK(pBlock->nAnyaCorpseGUID == nTown);

    // Outside-town init after the clean-up (extra 1): the superunique of hardcoded row 0x3c, once.
    pBlock->nAnyaStateExtra = 1;
    pBlock->bNihlathakSpawned = 0;
    A5Q3::InitFuncNihlathakStartOutsideTown(&tInit);
    CHECK(pBlock->bNihlathakSpawned == 1);
    D2UnitStrc * pBoss = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, pBlock->nNihlathakGUID);
    REQUIRE(pBoss != nullptr);
    // SpawnMonster resolves the superunique id to its base class: Nihlathak is MonStats row 526
    // (nihlathakboss, SuperUniques.txt "Nihlathak").
    CHECK(UnitGetClass(pBoss) == 526);

    // The escort timer: Neutral -> Walk; Walk in Harrogath counts ticks and runs (GetHit mode) after 5;
    // GetHit -> Attack1. Every call re-arms it.
    D2UnitStrc * pAnyaUnit = SpawnBeside(*p, kAnya, 6);
    REQUIRE(pAnyaUnit != nullptr);
    D2Common::Units::ChangeAnimMode(pAnyaUnit, eD2MonsterAnimMode_ns::Neutral);
    A5Q3::AnyaTimerCallback(pQuest, pAnyaUnit);
    CHECK(UnitGetMode(pAnyaUnit) == eD2MonsterAnimMode_ns::Walk);
    pBlock->nWalkTickCount = 0;
    pBlock->bAnyaCanRun = 0;
    for (int i = 0; i < 5; i++) {
        A5Q3::AnyaTimerCallback(pQuest, pAnyaUnit);
    }
    CHECK(pBlock->nWalkTickCount == 5);
    CHECK(UnitGetMode(pAnyaUnit) == eD2MonsterAnimMode_ns::Walk);
    A5Q3::AnyaTimerCallback(pQuest, pAnyaUnit);
    CHECK(pBlock->bAnyaCanRun == 1);
    CHECK(UnitGetMode(pAnyaUnit) == eD2MonsterAnimMode_ns::GetHit);
    A5Q3::AnyaTimerCallback(pQuest, pAnyaUnit);
    CHECK(UnitGetMode(pAnyaUnit) == eD2MonsterAnimMode_ns::Attack1);

    // Coordinates: the portal spot only while the portal stands and Anya does not run.
    int32_t aXY[2] = {0, 0};
    pBlock->bPortalSpawned = 1;
    pBlock->bAnyaCanRun = 0;
    pBlock->nPortalSpawnX = 123;
    pBlock->nPortalSpawnY = 456;
    CHECK(A5Q3::GetAnyaCoordinates(pGame, aXY) == 1);
    CHECK(aXY[0] == 123);
    CHECK(aXY[1] == 456);
    A5Q3::SetAnyaCanRun(pGame);
    CHECK(pBlock->bAnyaCanRun == 1);
    CHECK(A5Q3::GetAnyaCoordinates(pGame, aXY) == 0);
    // IsAnyaInTown / IsFrozenAnyaAlive read the block.
    pBlock->bAnyaInTown = 1;
    CHECK(A5Q3::IsAnyaInTown(pGame) == 1);
    pBlock->bAnyaInTown = 0;
    CHECK(A5Q3::IsAnyaInTown(pGame) == 0);
    pBlock->nAnyaState = 0;
    CHECK(A5Q3::IsFrozenAnyaAlive(pGame) == 1);
    // GetAnyaOrPortalCoords: nothing before Anya is found; then the live position until one is stored.
    POINT tAt = {0, 0};
    CHECK(A5Q3::GetAnyaOrPortalCoords(pGame, pAnyaUnit, &tAt) == 0);
    pBlock->nAnyaState = 1;
    CHECK(A5Q3::IsFrozenAnyaAlive(pGame) == 0);
    pBlock->bAnyaPositionStored = 0;
    CHECK(A5Q3::GetAnyaOrPortalCoords(pGame, pAnyaUnit, &tAt) == 1);
    CHECK(tAt.x == D2Common::Units::GetXPosFromDynamicPathUnit(pAnyaUnit));
    // StoreAnyaPosition keeps the unit's coordinates.
    CHECK(A5Q3::StoreAnyaPosition(pGame, p->pUnit) == 1);
    CHECK(pBlock->bAnyaPositionValid == 1);
    CHECK((int32_t)pBlock->sAnyaPosition.x == D2Common::Units::GetXPosFromDynamicPathUnit(p->pUnit));
    // SpawnPortalNearAnya: a portal object (0xbd) at the stored spot, once.
    const std::vector<uint32_t> aObjects = D2GamePlayersTest::UnitGuids(pGame, UNIT_OBJECT);
    pBlock->bAnyaPositionStored = 0;
    CHECK(A5Q3::SpawnPortalNearAnya(pGame, p->pUnit) == 1);
    CHECK(pBlock->bAnyaPositionStored == 1);
    D2UnitStrc * pPortal = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_OBJECT, pBlock->nAnyaPortalGUID);
    REQUIRE(pPortal != nullptr);
    CHECK(UnitGetClass(pPortal) == 0xbd);
    CHECK(A5Q3::SpawnPortalNearAnya(pGame, p->pUnit) == 1);
    CHECK(NewUnits(pGame, UNIT_OBJECT, aObjects).size() == 1);
    // Stored: GetAnyaOrPortalCoords returns the stored spot.
    CHECK(A5Q3::GetAnyaOrPortalCoords(pGame, pAnyaUnit, &tAt) == 1);
    CHECK((int32_t)tAt.x == (int32_t)pBlock->sAnyaPosition.x);
    // Not found yet: no portal.
    pBlock->bAnyaPositionStored = 0;
    pBlock->nAnyaState = 0;
    CHECK(A5Q3::SpawnPortalNearAnya(pGame, p->pUnit) == 0);

    // StartAnyaRescuePhase: reachable, rescued (2), and with the town preset object known the rescued
    // Anya (0x200) and a town portal (0xbd) appear at it; then the chain runs.
    D2UnitStrc * pFrozenMonster = nullptr;
    pBlock->bObjectPresetLoaded = 1;
    pBlock->nPresetObjectGUID = nIce;
    pBlock->bFrozenAnyaSpawned = 0;
    pBlock->bPortalSpawned = 0;
    pBlock->pDrlgMap = nullptr;
    A5Q3::StartAnyaRescuePhase(pGame, p->pUnit);
    CHECK(pBlock->bAnyaReachable == 1);
    CHECK(pBlock->nAnyaState == 2);
    REQUIRE(pBlock->bFrozenAnyaSpawned == 1);
    pFrozenMonster = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, pBlock->nFrozenAnyaGUID);
    REQUIRE(pFrozenMonster != nullptr);
    CHECK(UnitGetClass(pFrozenMonster) == kAnya);
    CHECK(pBlock->bPortalSpawned == 1);
    // The ice-Anya map AI arriving afterwards goes to that monster once (OnPresetObjectLoad1).
    pBlock->bDrlgMapTaken = 0;
    A5Q3::OnPresetObjectLoad1(pGame, nullptr, nullptr);
    CHECK(pBlock->bDrlgMapTaken == 0);
    A5Q3::OnPresetObjectLoad1(pGame, nullptr, &tMap);
    CHECK(pBlock->bDrlgMapTaken == 1);
    CHECK(pBlock->pDrlgMap == nullptr);
    // Already spawned: a second start spawns nothing.
    const int32_t nRescued = pBlock->nFrozenAnyaGUID;
    A5Q3::StartAnyaRescuePhase(pGame, p->pUnit);
    CHECK(pBlock->nFrozenAnyaGUID == nRescued);

    // The town preset of Anya (Quest40 InitFuncDrehyaStartInTown) records the object and its spot.
    pBlock->bObjectPresetLoaded = 0;
    pBlock->nAnyaState = 0;
    D2Game::Quests::QUESTS::Quest40::InitFuncDrehyaStartInTown(&tInit);
    CHECK(pBlock->bObjectPresetLoaded == 1);
    CHECK(pBlock->nPresetObjectGUID == nIce);
    CHECK(pBlock->nPresetObjectX == tInit.nX);
    CHECK(pBlock->nPresetObjectY == tInit.nY);
}
