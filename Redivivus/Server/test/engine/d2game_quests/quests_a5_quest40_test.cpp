// Redivivus' own code, not recovered from any Blizzard binary.
//
// Quest40 (internal quest 40, nQuestIdReal QUEST_ActIntroduced): the Act V townsfolk's first lines, which
// vary with the player's class, and the Harrogath preset of Anya. Expected values are the branches of
// the 1.14d functions (Source/D2Game/Quests/Quests/Quest40.cpp): player classes 0 amazon .. 6 assassin.
#include "Redivivus/Server/test/engine/d2game_quests/quests_a5_fixture.h"

#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Player/PlayerIntro.h"
#include "Source/D2Game/Quests/Quests/Quest40.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a5;

namespace {

namespace Q40 = D2Game::Quests::QUESTS::Quest40;

D2QuestDataStrc * Intro(::SGAMEDATA * pGame) {
    return Quest(pGame, QUESTINT_SimpleQuest4);
}

bool Spoken(TestPlayer & t, int nNpc) {
    return D2Game::PLAYER::PlayerIntro::CheckIfSpokenWithNPC(t.pUnit, t.pGame, nNpc) != 0;
}

}  // namespace

TEST_CASE("quests: Quest40 the hardcoded superunique index and the filters") {
    ENGINE_TEST_REQUIRE_DATA();
    // Rows 0..0x41 come from the table; past it -1.
    CHECK(Q40::SuperUniquesHardcodedGetSuperUniqueIndex(0) == (uint32_t)D2Common::ITEMS::Items::sgptDataTable->aTxtSuperUniquesHardcoded[0]);
    CHECK(Q40::SuperUniquesHardcodedGetSuperUniqueIndex(0x41) == (uint32_t)D2Common::ITEMS::Items::sgptDataTable->aTxtSuperUniquesHardcoded[0x41]);
    CHECK(Q40::SuperUniquesHardcodedGetSuperUniqueIndex(0x42) == 0xffffffffu);

    TestPlayer t(1, "qa5q40Filter");
    REQUIRE(t.Ok());
    QuestScope tScope(t.pGame);
    D2QuestDataStrc * pQuest = Intro(t.pGame);
    REQUIRE(pQuest != nullptr);
    CHECK(pQuest->nQuestIdReal == QUEST_ActIntroduced);
    // StatusFilter: always byte 0 and false.
    BYTE nCode = 0xff;
    CHECK_FALSE(Q40::StatusFilter(pQuest, t.pUnit, Record(t), Record(t), &nCode));
    CHECK(nCode == 0);
    // ActiveFilter: Malah (0x201) until spoken with; nobody else.
    CHECK(Q40::ActiveFilter(pQuest, kMalah, t.pUnit, Record(t), nullptr));
    CHECK_FALSE(Q40::ActiveFilter(pQuest, kQualKehk, t.pUnit, Record(t), nullptr));
    D2Game::PLAYER::PlayerIntro::SetSpokenWithNPC(t.pUnit, t.pGame, kMalah);
    CHECK_FALSE(Q40::ActiveFilter(pQuest, kMalah, t.pUnit, Record(t), nullptr));
}

TEST_CASE("quests: Quest40 first lines follow the npc and the player class") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> pBarb = MakeAct5Player(4, "qa5q40Barb");
    REQUIRE(pBarb);
    REQUIRE(pBarb->Ok());
    QuestScope tScope(pBarb->pGame);
    ::SGAMEDATA * pGame = pBarb->pGame;
    D2QuestDataStrc * pQuest = Intro(pGame);
    ScopedNpc tAnya(*pBarb, kAnya);
    ScopedNpc tCain(*pBarb, kCain);
    ScopedNpc tMalah(*pBarb, kMalah);
    ScopedNpc tTown(*pBarb, kNihlathakTown);
    ScopedNpc tQual(*pBarb, kQualKehk);
    ScopedNpc tLarzuk(*pBarb, kLarzuk);
    REQUIRE(tAnya.Get() != nullptr);
    REQUIRE(tCain.Get() != nullptr);
    REQUIRE(tMalah.Get() != nullptr);
    REQUIRE(tTown.Get() != nullptr);
    REQUIRE(tQual.Get() != nullptr);
    REQUIRE(tLarzuk.Get() != nullptr);

    // The class columns: Malah row 1 for class 4 (barbarian), row 2 for class 1 (sorceress); the town
    // npc 0x202 row 1 for 6 (assassin), row 2 for 2 (necromancer); Qual-Kehk row 1 for 5 (druid), row 2
    // for 3 (paladin); Anya and Cain have no class row (7); anyone else row 0.
    struct Case {
        uint8_t nClass;
        D2UnitStrc * pNpc;
        int16_t nNpc;
        int nRow;
    };
    TestPlayer tSorc(1, "qa5q40Sorc");
    TestPlayer tNec(2, "qa5q40Nec");
    TestPlayer tPal(3, "qa5q40Pal");
    TestPlayer tDru(5, "qa5q40Dru");
    TestPlayer tAsn(6, "qa5q40Asn");
    REQUIRE(tSorc.Ok());
    REQUIRE(tNec.Ok());
    REQUIRE(tPal.Ok());
    REQUIRE(tDru.Ok());
    REQUIRE(tAsn.Ok());
    TestPlayer * apBy[7] = {nullptr, &tSorc, &tNec, &tPal, pBarb.get(), &tDru, &tAsn};
    const Case aCases[] = {
        {4, tMalah.Get(), kMalah, 1},   {1, tMalah.Get(), kMalah, 2},       {2, tMalah.Get(), kMalah, 0},
        {6, tTown.Get(), kNihlathakTown, 1}, {2, tTown.Get(), kNihlathakTown, 2}, {4, tTown.Get(), kNihlathakTown, 0},
        {5, tQual.Get(), kQualKehk, 1}, {3, tQual.Get(), kQualKehk, 2},     {4, tQual.Get(), kQualKehk, 0},
        {4, tAnya.Get(), kAnya, 0},     {6, tCain.Get(), kCain, 0},
    };
    for (const Case & c : aCases) {
        CHECK(!GossipStrings(pQuest, c.nRow, c.nNpc).empty());
        CHECK(Gossip(Q40::NpcActivateCallback, pQuest, *apBy[c.nClass], c.pNpc) == GossipStrings(pQuest, c.nRow, c.nNpc));
    }
    // Larzuk is not one of them.
    CHECK(Gossip(Q40::NpcActivateCallback, pQuest, *pBarb, tLarzuk.Get()).empty());

    // The answers mark the npc as spoken with: Cain 0x4e23, Anya 0x4e2e, Malah 0x4e45..0x4e47, the town
    // npc 0x4e55..0x4e57, Qual-Kehk 0x4e61..0x4e63; another message does not.
    struct Answer {
        int16_t nNpc;
        uint16_t nMessage;
        TestPlayer * pBy;
    };
    const Answer aAnswers[] = {
        {kCain, 0x4e23, &tSorc}, {kAnya, 0x4e2e, &tSorc},
        {kMalah, 0x4e45, &tSorc}, {kMalah, 0x4e46, &tNec}, {kMalah, 0x4e47, &tPal},
        {kNihlathakTown, 0x4e55, &tSorc}, {kNihlathakTown, 0x4e56, &tNec}, {kNihlathakTown, 0x4e57, &tPal},
        {kQualKehk, 0x4e61, &tSorc}, {kQualKehk, 0x4e62, &tNec}, {kQualKehk, 0x4e63, &tPal},
    };
    for (const Answer & a : aAnswers) {
        D2QuestArgStrc tWrong = MakeMessageArg(pGame, a.pBy->pUnit, a.nNpc, 0x4e22);
        Q40::ScrollMessageCallback(pQuest, &tWrong);
        CHECK_FALSE(Spoken(*a.pBy, a.nNpc));
        D2QuestArgStrc tRight = MakeMessageArg(pGame, a.pBy->pUnit, a.nNpc, a.nMessage);
        Q40::ScrollMessageCallback(pQuest, &tRight);
        CHECK(Spoken(*a.pBy, a.nNpc));
        // Spoken with: the first line is not offered again.
        if (a.pBy == &tSorc) {
            D2UnitStrc * pNpc = a.nNpc == kCain ? tCain.Get() : a.nNpc == kAnya ? tAnya.Get() : a.nNpc == kMalah ? tMalah.Get()
                              : a.nNpc == kNihlathakTown ? tTown.Get() : tQual.Get();
            CHECK(Gossip(Q40::NpcActivateCallback, pQuest, tSorc, pNpc).empty());
        }
    }
    // Another npc's message: nothing.
    D2QuestArgStrc tLarzukLine = MakeMessageArg(pGame, tSorc.pUnit, kLarzuk, 0x4e23);
    Q40::ScrollMessageCallback(pQuest, &tLarzukLine);
    CHECK_FALSE(Spoken(tSorc, kLarzuk));

    // Malah's answer opens Siege on Harrogath (state 0 -> 1) while it is live; not when closed.
    D2QuestDataStrc * pSiege = Quest(pGame, QUESTINT_SiegeOnHaggorath);
    D2QuestArgStrc tMalahLine = MakeMessageArg(pGame, tNec.pUnit, kMalah, 0x4e45);
    pSiege->bIsNotIntroduction = 0;
    pSiege->nStateFlag = 0;
    Q40::ScrollMessageCallback(pQuest, &tMalahLine);
    CHECK(pSiege->nStateFlag == 0);
    pSiege->bIsNotIntroduction = 1;
    Q40::ScrollMessageCallback(pQuest, &tMalahLine);
    CHECK(pSiege->nStateFlag == 1);
    pSiege->nStateFlag = 2;
    Q40::ScrollMessageCallback(pQuest, &tMalahLine);
    CHECK(pSiege->nStateFlag == 2);
}

TEST_CASE("quests: Quest40 the Harrogath Anya preset spawns her once rescued") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q40Preset");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pPrison = Quest(pGame, QUESTINT_PrisonOfIce);
    D2QuestDataA5Q3Strc * pBlock = pPrison->pQuestSpecificData.pA5Q3;
    D2QuestDataA5Q4Strc * pBetrayal = Quest(pGame, QUESTINT_BetrayalOfHaggorath)->pQuestSpecificData.pA5Q4;
    D2UnitStrc * pObject = D2Game::UNIT::SUnit::CreateUnit(UNIT_OBJECT, 0x1db, D2Common::Units::GetXPosFromDynamicPathUnit(p->pUnit) + 4,
                                                           D2Common::Units::GetYPosFromDynamicPathUnit(p->pUnit) + 4, pGame,
                                                           D2Common::Units::UnitGetRoom(p->pUnit), 1, 0, 0);
    REQUIRE(pObject != nullptr);
    D2ObjectInitFnArg tInit;
    memset(&tInit, 0, sizeof(tInit));
    tInit.pGame = pGame;
    tInit.pObject = pObject;
    tInit.pRoom = D2Common::Units::UnitGetRoom(pObject);
    tInit.nX = D2Common::Units::GetXPosFromDynamicPathUnit(pObject);
    tInit.nY = D2Common::Units::GetYPosFromDynamicPathUnit(pObject);

    // Anya rescued (state 2), not yet in town: the preset records itself, runs the Prison of Ice chain and
    // spawns the town Anya (0x200) at the preset.
    pPrison->bIsNotIntroduction = 1;
    pPrison->nStateFlag = 6;
    pBlock->nAnyaState = 2;
    pBlock->bFrozenAnyaSpawned = 0;
    pBlock->pDrlgMap = nullptr;
    pBetrayal->bNotifiedCompletion = 0;
    D2Game::Quests::QUESTS::Quest40::InitFuncDrehyaStartInTown(&tInit);
    CHECK(pBlock->bObjectPresetLoaded == 1);
    CHECK(pBlock->nPresetObjectGUID == (int)UnitGetId(pObject));
    REQUIRE(pBlock->bFrozenAnyaSpawned == 1);
    D2UnitStrc * pAnya = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, pBlock->nFrozenAnyaGUID);
    REQUIRE(pAnya != nullptr);
    CHECK(UnitGetClass(pAnya) == kAnya);
    CHECK(D2Game::GAME::Event::GetTimerFrame(pGame, pObject, (eD2TimerTypeDWORD)7) == 0);
    // Spawned already: no second Anya. A pending Betrayal notice arms event 7 on the object.
    const int32_t nAnya = pBlock->nFrozenAnyaGUID;
    pBetrayal->bNotifiedCompletion = 1;
    D2Game::Quests::QUESTS::Quest40::InitFuncDrehyaStartInTown(&tInit);
    CHECK(pBlock->nFrozenAnyaGUID == nAnya);
    CHECK(D2Game::GAME::Event::GetTimerFrame(pGame, pObject, (eD2TimerTypeDWORD)7) != 0);
    D2Game::GAME::Event::RemoveUnitTimersByType(pGame, pObject, (eD2TimerTypeDWORD)7, 0);
}
