// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Act II credit paths that need players standing in Act II: two fixture players in one party,
// moved into Act II rooms with RelocateUnit, and the per-player and party-member credit functions
// of A2Q1 (Radament), A2Q4 (Arcane Sanctuary) and A2Q6 (the Horadric Staff, the true tomb and
// Duriel) plus A2Q6's portal timer. Expected bits are the branches of the 1.14d bodies
// (Source/D2Game/Quests/A2Q*.cpp, byte-matched) and the multiplayer credit rule of docs/quests.md:
// a party member is credited only while standing in the quest's act.
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a2_fixture.h"

#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Game/D2GameRoot.h"
#include "Source/D2Game/Quests/A2Q1.h"
#include "Source/D2Game/Quests/A2Q3.h"
#include "Source/D2Game/Quests/A2Q4.h"
#include "Source/D2Game/Quests/A2Q5.h"
#include "Source/D2Game/Quests/A2Q6.h"
#include "Source/D2Game/Unit/Party.h"
#include "Source/D2Headers/D2OriginalModes.h"

namespace D2Game {
// A2Q4's party-member credit, defined outside the A2Q4 namespace and not declared in a header.
void __fastcall SetArcaneCompleteOnPartyMember(::SGAMEDATA * pGame, ::UNIT * pUnit, void * pArg);
}  // namespace D2Game

using namespace quests3;

namespace {

namespace A2Q1 = D2Game::Quests::QUESTS::A2Q1;
namespace A2Q3 = D2Game::Quests::QUESTS::A2Q3;
namespace A2Q4 = D2Game::Quests::QUESTS::A2Q4;
namespace A2Q5 = D2Game::Quests::QUESTS::A2Q5;
namespace A2Q6 = D2Game::Quests::QUESTS::A2Q6;

constexpr uint32_t kHst = 0x20747368;  // 'hst ' Horadric Staff

// Moves a player into a room of an Act II level (the drlg spawner's free spot) and back to the
// Rogue Encampment when the scope ends.
class Act2Move {
public:
    Act2Move(TestPlayer & tPlayer, eD2LevelId eLevel) {
        d2game_quests_a2::Spot tSpot;
        d2game_quests_a1::LevelRoom tTo;
        if (d2game_quests_a2::Act2Spot(tPlayer.pGame, eLevel, tSpot)) {
            tTo.pRoom = tSpot.pRoom;
            tTo.nX = tSpot.nX;
            tTo.nY = tSpot.nY;
        }
        mpMove = new d2game_quests_a1::ScopedMove(tPlayer, tTo);
        mpPlayer = tPlayer.pUnit;
        meLevel = eLevel;
    }
    ~Act2Move() { delete mpMove; }
    Act2Move(const Act2Move &) = delete;
    Act2Move & operator=(const Act2Move &) = delete;
    bool Ok() const { return mpMove->Moved() && d2game_quests_a1::LevelOf(mpPlayer) == meLevel; }

private:
    d2game_quests_a1::ScopedMove * mpMove = nullptr;
    UNIT * mpPlayer = nullptr;
    eD2LevelId meLevel = (eD2LevelId)0;
};

// Two players in one party.
class Party {
public:
    Party(::SGAMEDATA * pGame, UNIT * pA, UNIT * pB) : mpGame(pGame), mpA(pA), mpB(pB) {
        const int16_t nParty = D2Game::UNIT::Party::CreateParty(pGame);
        D2Game::UNIT::Party::AddUnitToParty(pGame, nParty, pA);
        D2Game::UNIT::Party::AddUnitToParty(pGame, nParty, pB);
    }
    ~Party() {
        D2Game::UNIT::Party::RemoveUnitFromParty(mpGame, mpA);
        if (D2Game::UNIT::SUnit::GetPartyId(mpB) != 0xffff) {
            D2Game::UNIT::Party::RemoveUnitFromParty(mpGame, mpB);
        }
    }
    Party(const Party &) = delete;
    Party & operator=(const Party &) = delete;

private:
    ::SGAMEDATA * mpGame;
    UNIT * mpA;
    UNIT * mpB;
};

void Clear(D2BitBufferStrc * pRecord, eD2Quests nQuest) {
    for (int i = 0; i < 16; i++) {
        D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, (eD2QuestState)i);
    }
}

}  // namespace

TEST_CASE("quests: A2Q4 the sanctuary completion reaches a party member anywhere in Act II") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "q3a2ArcA");
    TestPlayer tB(1, "q3a2ArcB", tA);
    REQUIRE((tA.Ok() && tB.Ok()));
    ::SGAMEDATA * pGame = tA.pGame;
    QuestScope tScope(pGame);
    D2BitBufferStrc * pA = Record(tA);
    D2BitBufferStrc * pB = Record(tB);
    Clear(pA, QUEST_TheArcaneSanctuary);
    Clear(pB, QUEST_TheArcaneSanctuary);

    // A party member still in Act I gets nothing (DrlgGetActNum != ACT_II).
    D2Game::SetArcaneCompleteOnPartyMember(pGame, tB.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits));

    Party tParty(pGame, tA.pUnit, tB.pUnit);
    Act2Move tMoveA(tA, LEVEL_ArcaneSanctuary);
    Act2Move tMoveB(tB, LEVEL_RockyWaste);
    REQUIRE((tMoveA.Ok() && tMoveB.Ok()));
    Set(pB, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x02);

    // A stands in the sanctuary (level 0x4a): the full completion set, then every party member.
    A2Q4::CheckArcaneAndReward(pGame, tA.pUnit, nullptr);
    for (D2BitBufferStrc * p : {pA, pB}) {
        CHECK(Has(p, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted));
        CHECK(Has(p, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits));
        CHECK(Has(p, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed));
        CHECK(Has(p, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x08));
        CHECK(Has(p, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x07));
    }
    // UnsetQuestStepStates ran before the two journal steps.
    CHECK_FALSE(Has(pB, QUEST_TheArcaneSanctuary, QUESTSTATE_Step0x02));

    // The party-member credit skips Completed and RewardAwaits.
    Clear(pB, QUEST_TheArcaneSanctuary);
    Set(pB, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed);
    D2Game::SetArcaneCompleteOnPartyMember(pGame, tB.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted));
    Clear(pB, QUEST_TheArcaneSanctuary);
    Set(pB, QUEST_TheArcaneSanctuary, QUESTSTATE_RewardAwaits);
    D2Game::SetArcaneCompleteOnPartyMember(pGame, tB.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_TheArcaneSanctuary, QUESTSTATE_JustCompleted));
    Clear(pB, QUEST_TheArcaneSanctuary);
    D2Game::SetArcaneCompleteOnPartyMember(pGame, tB.pUnit, nullptr);
    CHECK(Has(pB, QUEST_TheArcaneSanctuary, QUESTSTATE_Completed));
    Clear(pA, QUEST_TheArcaneSanctuary);
    Clear(pB, QUEST_TheArcaneSanctuary);
}

TEST_CASE("quests: A2Q6 entering Duriel's lair marks the true tomb for the party") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(2, "q3a2TombA");
    TestPlayer tB(2, "q3a2TombB", tA);
    REQUIRE((tA.Ok() && tB.Ok()));
    ::SGAMEDATA * pGame = tA.pGame;
    QuestScope tScope(pGame);
    D2BitBufferStrc * pA = Record(tA);
    D2BitBufferStrc * pB = Record(tB);
    Clear(pA, QUEST_TheSevenTombs);
    Clear(pB, QUEST_TheSevenTombs);

    // B in Act I: SetTombEntryOnPartyMember's act gate.
    A2Q6::SetTombEntryOnPartyMember(pGame, tB.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_TheSevenTombs, QUESTSTATE_Step0x05));

    Party tParty(pGame, tA.pUnit, tB.pUnit);
    Act2Move tMoveA(tA, LEVEL_ID_ACT2_DURIELS_LAIR);
    Act2Move tMoveB(tB, LEVEL_RockyWaste);
    REQUIRE((tMoveA.Ok() && tMoveB.Ok()));

    // Any of Completed/Step0x03/Step0x04/Step0x05 on A: nothing.
    const eD2QuestState aDone[4] = {QUESTSTATE_Completed, QUESTSTATE_Step0x03, QUESTSTATE_Step0x04, QUESTSTATE_Step0x05};
    for (eD2QuestState e : aDone) {
        Set(pA, QUEST_TheSevenTombs, e);
        A2Q6::CheckTombEntryAndPropagate(pGame, tA.pUnit, nullptr);
        CHECK_FALSE(Has(pB, QUEST_TheSevenTombs, QUESTSTATE_Step0x05));
        Clear(pA, QUEST_TheSevenTombs);
    }
    // Fresh: A gets Step0x05 and so does B through SetTombEntryOnPartyMember.
    A2Q6::CheckTombEntryAndPropagate(pGame, tA.pUnit, nullptr);
    CHECK(Has(pA, QUEST_TheSevenTombs, QUESTSTATE_Step0x05));
    CHECK(Has(pB, QUEST_TheSevenTombs, QUESTSTATE_Step0x05));

    // The party member's own gates: any progress bit stops it.
    for (eD2QuestState e : aDone) {
        Clear(pB, QUEST_TheSevenTombs);
        Set(pB, QUEST_TheSevenTombs, e);
        A2Q6::SetTombEntryOnPartyMember(pGame, tB.pUnit, nullptr);
        if (e != QUESTSTATE_Step0x05) {
            CHECK_FALSE(Has(pB, QUEST_TheSevenTombs, QUESTSTATE_Step0x05));
        }
    }
    Clear(pA, QUEST_TheSevenTombs);
    Clear(pB, QUEST_TheSevenTombs);
}

TEST_CASE("quests: A2Q6 Duriel's death credits the lair and then the party") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(3, "q3a2DurA");
    TestPlayer tB(3, "q3a2DurB", tA);
    REQUIRE((tA.Ok() && tB.Ok()));
    ::SGAMEDATA * pGame = tA.pGame;
    QuestScope tScope(pGame);
    D2BitBufferStrc * pA = Record(tA);
    D2BitBufferStrc * pB = Record(tB);
    Clear(pA, QUEST_TheSevenTombs);
    Clear(pB, QUEST_TheSevenTombs);

    // Not in the lair (Act I town): no credit.
    A2Q6::CheckDurielLairAndComplete(pGame, tA.pUnit, nullptr);
    CHECK_FALSE(Has(pA, QUEST_TheSevenTombs, QUESTSTATE_Step0x03));
    // B in Act I: the party-member credit's act gate.
    A2Q6::SetDurielCompleteOnPartyMember(pGame, tB.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_TheSevenTombs, QUESTSTATE_Step0x03));

    Party tParty(pGame, tA.pUnit, tB.pUnit);
    // Without JustCompleted, PropagateRewardToParty does nothing.
    A2Q6::PropagateRewardToParty(pGame, tA.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted));

    Act2Move tMoveA(tA, LEVEL_ID_ACT2_DURIELS_LAIR);
    Act2Move tMoveB(tB, LEVEL_RockyWaste);
    REQUIRE((tMoveA.Ok() && tMoveB.Ok()));

    // In the lair: SetDurielComplete stamps JustCompleted and Step0x03 (a2q6.cpp:0x182).
    A2Q6::CheckDurielLairAndComplete(pGame, tA.pUnit, nullptr);
    CHECK(Has(pA, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted));
    CHECK(Has(pA, QUEST_TheSevenTombs, QUESTSTATE_Step0x03));
    // JustCompleted on A: every party member in Act II gets the same.
    A2Q6::PropagateRewardToParty(pGame, tA.pUnit, nullptr);
    CHECK(Has(pB, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted));
    CHECK(Has(pB, QUEST_TheSevenTombs, QUESTSTATE_Step0x03));

    // The party member's gates: Completed, Step0x03, Step0x04.
    const eD2QuestState aDone[3] = {QUESTSTATE_Completed, QUESTSTATE_Step0x03, QUESTSTATE_Step0x04};
    for (eD2QuestState e : aDone) {
        Clear(pB, QUEST_TheSevenTombs);
        Set(pB, QUEST_TheSevenTombs, e);
        A2Q6::SetDurielCompleteOnPartyMember(pGame, tB.pUnit, nullptr);
        CHECK_FALSE(Has(pB, QUEST_TheSevenTombs, QUESTSTATE_JustCompleted));
    }
    Clear(pA, QUEST_TheSevenTombs);
    Clear(pB, QUEST_TheSevenTombs);
}

TEST_CASE("quests: A2Q6 the staff in the orifice completes The Horadric Staff for the party and arms the portal") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(4, "q3a2StfA");
    TestPlayer tB(4, "q3a2StfB", tA);
    REQUIRE((tA.Ok() && tB.Ok()));
    ::SGAMEDATA * pGame = tA.pGame;
    QuestScope tScope(pGame);
    SpawnScope tSpawn(pGame);
    D2BitBufferStrc * pA = Record(tA);
    D2BitBufferStrc * pB = Record(tB);
    Clear(pA, QUEST_TheHoradricStaff);
    Clear(pB, QUEST_TheHoradricStaff);
    D2QuestDataA2Q6Strc * pTombs = Quest(pGame, QUESTINT_TheSevenTombs)->pQuestSpecificData.pA2Q6;

    // Party member in Act I: not credited (act gate).
    A2Q6::CompleteHoradricStaffOnPartyMember(pGame, tB.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_TheHoradricStaff, QUESTSTATE_Completed));

    Party tParty(pGame, tA.pUnit, tB.pUnit);
    Act2Move tMoveA(tA, LEVEL_RockyWaste);
    Act2Move tMoveB(tB, LEVEL_RockyWaste);
    REQUIRE((tMoveA.Ok() && tMoveB.Ok()));
    REQUIRE(GiveItem(tA, kHst));
    REQUIRE(GiveItem(tB, kHst));
    ScopedUnit tOrifice(tA, 0x40, 3, 3);
    REQUIRE(tOrifice.Get());

    pTombs->bPortalTimerArmed = 0;
    pTombs->bPortalCreatePending = 0;
    pTombs->bStaffInserted = 0;
    A2Q6::OnStaffUsedInOrifice(pGame, tA.pUnit, tOrifice.Get());
    for (D2BitBufferStrc * p : {pA, pB}) {
        CHECK(Has(p, QUEST_TheHoradricStaff, QUESTSTATE_Completed));
        CHECK(Has(p, QUEST_TheHoradricStaff, QUESTSTATE_JustCompleted));
    }
    // RemoveQuestItemFromPlayer('hst ') for the actor and the party member.
    CHECK_FALSE(HasItem(tA, kHst));
    CHECK_FALSE(HasItem(tB, kHst));
    CHECK(pTombs->bPortalCreatePending == 1);
    CHECK(pTombs->bStaffInserted == 1);
    CHECK(pTombs->bPortalTimerArmed == 1);
    // ChangeAnimMode(pOrifice, 1)
    CHECK(UnitGetMode(tOrifice.Get()) == OBJECT_MODE_OPERATING);

    // Completed already: the party credit returns before touching the record or items.
    Clear(pB, QUEST_TheHoradricStaff);
    Set(pB, QUEST_TheHoradricStaff, QUESTSTATE_Completed);
    A2Q6::CompleteHoradricStaffOnPartyMember(pGame, tB.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_TheHoradricStaff, QUESTSTATE_JustCompleted));
    Clear(pA, QUEST_TheHoradricStaff);
    Clear(pB, QUEST_TheHoradricStaff);
}

TEST_CASE("quests: A2Q6 the portal timer opens the chamber object and places the red portal beside the orifice") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "q3a2Timer");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    SpawnScope tSpawn(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSevenTombs);
    D2QuestDataA2Q6Strc * pTombs = pQuest->pQuestSpecificData.pA2Q6;

    // Nothing pending: only the armed flag drops, the timer is done (returns 1).
    pTombs->bPortalCreatePending = 0;
    pTombs->bPortalTimerArmed = 1;
    CHECK(A2Q6::TimerCreatePortal(pGame, pQuest) == 1);
    CHECK(pTombs->bPortalTimerArmed == 0);

    // Pending without either object: not ready, the timer re-arms (returns 0).
    pTombs->bPortalCreatePending = 1;
    pTombs->bPortalTimerArmed = 1;
    pTombs->bChamberObjectPresent = 0;
    pTombs->bOrificeObjectPresent = 0;
    CHECK(A2Q6::TimerCreatePortal(pGame, pQuest) == 0);
    CHECK(pTombs->bPortalCreatePending == 1);
    CHECK(pTombs->bPortalTimerArmed == 1);

    // Both objects: the chamber object in mode 0 goes to mode 1 (no resume flag), a class 100
    // portal is created 0xd west and 3 south of the orifice in mode 1; created, no longer pending.
    ScopedUnit tChamber(tPlayer, 0x40, 2, -6);
    ScopedUnit tOrifice(tPlayer, 0x40, 8, 4);
    REQUIRE((tChamber.Get() && tOrifice.Get()));
    D2Common::Units::ChangeAnimMode(tChamber.Get(), OBJECT_MODE_NEUTRAL);
    pTombs->bChamberObjectPresent = 1;
    pTombs->nChamberObjectGUID = (int)tChamber.Guid();
    pTombs->bOrificeObjectPresent = 1;
    pTombs->nOrificeObjectGUID = (int)tOrifice.Guid();
    pTombs->nStateResumeFlag = 0;
    pTombs->bPortalCreated = 0;
    CHECK(A2Q6::TimerCreatePortal(pGame, pQuest) == 1);
    CHECK(UnitGetMode(tChamber.Get()) == OBJECT_MODE_OPERATING);
    CHECK(pTombs->bPortalCreated == 1);
    CHECK(pTombs->bPortalCreatePending == 0);
    CHECK(pTombs->bPortalTimerArmed == 0);
    UNIT * pPortal = AddedOfClass(pGame, tSpawn, UNIT_OBJECT, 100);
    REQUIRE(pPortal);
    CHECK(UnitGetMode(pPortal) == OBJECT_MODE_OPERATING);
    POINT tAt;
    POINT tOri;
    D2Common::Units::GetCoords(pPortal, &tAt);
    D2Common::Units::GetCoords(tOrifice.Get(), &tOri);
    CHECK(tAt.x == tOri.x - 0xd);
    CHECK(tAt.y == tOri.y + 3);

    // The resume flag puts both in mode 2 instead.
    D2Common::Units::ChangeAnimMode(tChamber.Get(), OBJECT_MODE_NEUTRAL);
    pTombs->nStateResumeFlag = 1;
    pTombs->bPortalCreatePending = 1;
    const int nPortalsBefore = tSpawn.AddedOfClass(UNIT_OBJECT, 100);
    CHECK(A2Q6::TimerCreatePortal(pGame, pQuest) == 1);
    CHECK(UnitGetMode(tChamber.Get()) == OBJECT_MODE_OPENED);
    CHECK(tSpawn.AddedOfClass(UNIT_OBJECT, 100) == nPortalsBefore + 1);
}

TEST_CASE("quests: A2Q1 Radament's kill credits players beside his room and their party in Act II") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(5, "q3a2RadA");
    TestPlayer tB(5, "q3a2RadB", tA);
    REQUIRE((tA.Ok() && tB.Ok()));
    ::SGAMEDATA * pGame = tA.pGame;
    QuestScope tScope(pGame);
    D2BitBufferStrc * pA = Record(tA);
    D2BitBufferStrc * pB = Record(tB);
    Clear(pA, QUEST_RadamentsLair);
    Clear(pB, QUEST_RadamentsLair);
    D2QuestDataA2Q1Strc * pRada = Quest(pGame, QUESTINT_RadamentsLair)->pQuestSpecificData.pA2Q1;

    // Party member in Act I: SetRadamentRewardOnPartyMember's act gate.
    A2Q1::SetRadamentRewardOnPartyMember(pGame, tB.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits));

    Party tParty(pGame, tA.pUnit, tB.pUnit);
    Act2Move tMoveA(tA, LEVEL_RockyWaste);
    Act2Move tMoveB(tB, LEVEL_A2SewersLevel3);
    REQUIRE((tMoveA.Ok() && tMoveB.Ok()));

    // The kill room is A's own room (a2q1.cpp: pRoom == pRadamentRoom).
    pRada->pRadamentRoom = D2Common::Units::UnitGetRoom(tA.pUnit);
    A2Q1::CheckRadamentKillAndReward(pGame, tA.pUnit, nullptr);
    for (D2BitBufferStrc * p : {pA, pB}) {
        CHECK(Has(p, QUEST_RadamentsLair, QUESTSTATE_JustCompleted));
        CHECK(Has(p, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits));
        CHECK(Has(p, QUEST_RadamentsLair, QUESTSTATE_Step0x05));
    }

    // The party member's gates: Completed, RewardAwaits.
    Clear(pB, QUEST_RadamentsLair);
    Set(pB, QUEST_RadamentsLair, QUESTSTATE_Completed);
    A2Q1::SetRadamentRewardOnPartyMember(pGame, tB.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_RadamentsLair, QUESTSTATE_JustCompleted));
    Clear(pB, QUEST_RadamentsLair);
    Set(pB, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits);
    A2Q1::SetRadamentRewardOnPartyMember(pGame, tB.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_RadamentsLair, QUESTSTATE_JustCompleted));

    // A room of another level, neither A's nor adjacent to it: no credit.
    Clear(pA, QUEST_RadamentsLair);
    pRada->pRadamentRoom = D2Common::Units::UnitGetRoom(tB.pUnit);
    A2Q1::CheckRadamentKillAndReward(pGame, tA.pUnit, nullptr);
    CHECK_FALSE(Has(pA, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits));
    Clear(pA, QUEST_RadamentsLair);
    Clear(pB, QUEST_RadamentsLair);
}

TEST_CASE("quests: A2Q3 the Tainted Sun reward reaches party members standing in Act II") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(6, "q3a2SunA");
    TestPlayer tB(6, "q3a2SunB", tA);
    REQUIRE((tA.Ok() && tB.Ok()));
    ::SGAMEDATA * pGame = tA.pGame;
    QuestScope tScope(pGame);
    D2BitBufferStrc * pA = Record(tA);
    D2BitBufferStrc * pB = Record(tB);
    Clear(pA, QUEST_TheTaintedSun);
    Clear(pB, QUEST_TheTaintedSun);
    Party tParty(pGame, tA.pUnit, tB.pUnit);

    // A without JustCompleted: nothing propagates.
    A2Q3::PropagateRewardToParty(pGame, tA.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits));
    Set(pA, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted);
    // B in Act I: the party member's act gate (D2GameRoot.cpp SetTaintedSunRewardOnPartyMember).
    A2Q3::PropagateRewardToParty(pGame, tA.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits));

    Act2Move tMoveB(tB, LEVEL_RockyWaste);
    REQUIRE(tMoveB.Ok());
    A2Q3::PropagateRewardToParty(pGame, tA.pUnit, nullptr);
    CHECK(Has(pB, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted));
    CHECK(Has(pB, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits));
    // Completed or RewardAwaits on B: untouched.
    Clear(pB, QUEST_TheTaintedSun);
    Set(pB, QUEST_TheTaintedSun, QUESTSTATE_Completed);
    D2Game::SetTaintedSunRewardOnPartyMember(pGame, tB.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted));
    Clear(pB, QUEST_TheTaintedSun);
    Set(pB, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    D2Game::SetTaintedSunRewardOnPartyMember(pGame, tB.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted));
    Clear(pA, QUEST_TheTaintedSun);
    Clear(pB, QUEST_TheTaintedSun);
}

TEST_CASE("quests: A2Q5 the Summoner reward reaches party members standing in Act II") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(6, "q3a2SumA");
    TestPlayer tB(6, "q3a2SumB", tA);
    REQUIRE((tA.Ok() && tB.Ok()));
    ::SGAMEDATA * pGame = tA.pGame;
    QuestScope tScope(pGame);
    D2BitBufferStrc * pA = Record(tA);
    D2BitBufferStrc * pB = Record(tB);
    Clear(pA, QUEST_TheSummoner);
    Clear(pB, QUEST_TheSummoner);
    Party tParty(pGame, tA.pUnit, tB.pUnit);

    CHECK(A2Q5::PropagateRewardToParty(pGame, tA.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pB, QUEST_TheSummoner, QUESTSTATE_RewardAwaits));
    Set(pA, QUEST_TheSummoner, QUESTSTATE_JustCompleted);
    // B in Act I: the member's act gate.
    A2Q5::PropagateRewardToParty(pGame, tA.pUnit, nullptr);
    CHECK_FALSE(Has(pB, QUEST_TheSummoner, QUESTSTATE_RewardAwaits));
    Act2Move tMoveB(tB, LEVEL_ArcaneSanctuary);
    REQUIRE(tMoveB.Ok());
    A2Q5::PropagateRewardToParty(pGame, tA.pUnit, nullptr);
    CHECK(Has(pB, QUEST_TheSummoner, QUESTSTATE_JustCompleted));
    CHECK(Has(pB, QUEST_TheSummoner, QUESTSTATE_RewardAwaits));
    Clear(pA, QUEST_TheSummoner);
    Clear(pB, QUEST_TheSummoner);
}
