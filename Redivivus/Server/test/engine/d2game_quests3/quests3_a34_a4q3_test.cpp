// Redivivus' own code, not recovered from any Blizzard binary.
//
// A4Q3 Hell's Forge branches the Act IV quest cases leave out: the closing rune from the Nightmare and
// Hell tables, the idle forge struck without the soulstone before the quest opens or after it moved
// on, Cain's turn-in line with no npc, and the sequence filter's dead end. Expected values are the
// branches of the 1.14d functions (A4Q3.cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a4_fixture.h"

#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Quests/A4Q3.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a4;

namespace {

namespace A4Q3 = D2Game::Quests::QUESTS::A4Q3;
namespace Event = D2Game::GAME::Event;

// The Hellforge: the objects.txt row with operate function 49 and init function 48.
int32_t ForgeClass() {
    for (int32_t i = 0; i < 600; i++) {
        D2ObjectsTxt * p = D2Common::DATATBLS::ObjectTbls::ObjectsGetLine(i);
        if (p && p->bOperateFunction == 49 && p->bInitFunction == 48) {
            return i;
        }
    }
    return -1;
}

bool In(uint32_t n, const uint32_t * a, int32_t nCount) {
    for (int32_t i = 0; i < nCount; i++) {
        if (a[i] == n) {
            return true;
        }
    }
    return false;
}

// The ground items a scope added, by code.
std::vector<uint32_t> GroundCodes(UnitScope & tUnits) {
    std::vector<uint32_t> a;
    std::vector<UNIT *> aItems = tUnits.Added(UNIT_ITEM);
    for (size_t i = 0; i < aItems.size(); i++) {
        if (D2Common::Units::UnitGetRoom(aItems[i])) {
            a.push_back(D2Common::ITEMS::Items::GetItemsTxtCode(aItems[i]));
        }
    }
    return a;
}

struct DifficultyScope {
    ::SGAMEDATA * pGame;
    uint8_t nWas;
    DifficultyScope(::SGAMEDATA * p, uint8_t n) : pGame(p), nWas((uint8_t)p->bDifficultyLevel) { pGame->bDifficultyLevel = n; }
    ~DifficultyScope() { pGame->bDifficultyLevel = nWas; }
};

// aRunesListNightmare r12..r22 and aRunesListHell r15..r25.
const uint32_t kNightmareRunes[11] = {0x20323172, 0x20333172, 0x20343172, 0x20353172, 0x20363172, 0x20373172,
                                      0x20383172, 0x20393172, 0x20303272, 0x20313272, 0x20323272};
const uint32_t kHellRunes[11] = {0x20353172, 0x20363172, 0x20373172, 0x20383172, 0x20393172, 0x20303272,
                                 0x20313272, 0x20323272, 0x20333272, 0x20343272, 0x20353272};
// Q28_aForgeRuneCodesAct3, the normal gems of the last pass.
const uint32_t kNormalGems[7] = {0x20767367, 0x20727367, 0x20627367, 0x20797367, 0x20677367, 0x20777367, 0x20756b73};

}  // namespace

TEST_CASE("quests: A4Q3 the forge's closing rune comes from the Nightmare and Hell tables") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 4, "q3a34Runes");
    REQUIRE(tPlayer.Ok());
    quests3::UnitsKeep tKeepUnits(tPlayer.pGame);  // frees what the case leaves (objects, loose items)
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    REQUIRE(pGame->fExpansion);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_HellsForge);
    D2QuestDataA4Q3Strc * pBlock = pQuest->pQuestSpecificData.pA4Q3;
    const int32_t nForge = ForgeClass();
    REQUIRE(nForge >= 0);
    UNIT * pForge = ObjectNear(pGame, tPlayer.pUnit, nForge);
    REQUIRE(pForge);
    const uint8_t aDifficulty[2] = {1, 2};
    const uint32_t * aTables[2] = {kNightmareRunes, kHellRunes};
    for (int32_t i = 0; i < 2; i++) {
        DifficultyScope tDifficulty(pGame, aDifficulty[i]);
        UnitScope tUnits(pGame);
        memset(pBlock, 0, sizeof(*pBlock));
        pBlock->bDropActive = 1;
        pBlock->nItemsToDrop = 1;
        pBlock->nGemQuality = 1;
        A4Q3::TimerCallbackDropForgeRunes(pQuest, pForge);
        std::vector<uint32_t> aCodes = GroundCodes(tUnits);
        REQUIRE(aCodes.size() == 2);
        CHECK(In(aCodes[0], kNormalGems, 7) != In(aCodes[1], kNormalGems, 7));
        CHECK((In(aCodes[0], aTables[i], 11) || In(aCodes[1], aTables[i], 11)));
        CHECK(pBlock->nGemQuality == 0);
        CHECK(pBlock->bDropActive == 0);
        CHECK(Event::GetTimerFrame(pGame, pForge, 7) == 0);
    }
    memset(pBlock, 0, sizeof(*pBlock));
}

TEST_CASE("quests: A4Q3 the idle forge struck without the soulstone only opens a live quest at 0") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 4, "q3a34Smash");
    REQUIRE(tPlayer.Ok());
    quests3::UnitsKeep tKeepUnits(tPlayer.pGame);  // frees what the case leaves (objects, loose items)
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_HellsForge);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    for (int32_t e = 0; e < 16; e++) {
        Unset(pRecord, QUEST_HellsForge, (eD2QuestState)e);
    }
    const int32_t nForge = ForgeClass();
    REQUIRE(nForge >= 0);
    UNIT * pForge = ObjectNear(pGame, tPlayer.pUnit, nForge);
    REQUIRE(pForge);
    const int32_t nModeWas = (int32_t)UnitGetMode(pForge);
    D2Common::Units::ChangeAnimMode(pForge, OBJECT_MODE_NEUTRAL);
    D2ObjectOperateFnArg tOp;
    memset(&tOp, 0, sizeof(tOp));
    tOp.sArg.pGame = pGame;
    tOp.sArg.hObject = pForge;
    tOp.hPlayer = tPlayer.pUnit;
    tOp.nObjectClassId = nForge;

    // not introduced: the "can't" sound, the state kept
    pQuest->bInThisGame = 0;
    pQuest->nStateFlag = 0;
    CHECK(A4Q3::OperateFuncHellforgeSmash(&tOp) == 0);
    CHECK(pQuest->nStateFlag == 0);
    // introduced, already past 0: kept
    pQuest->bInThisGame = 1;
    pQuest->nStateFlag = 2;
    CHECK(A4Q3::OperateFuncHellforgeSmash(&tOp) == 0);
    CHECK(pQuest->nStateFlag == 2);
    // introduced at 0: SetStateFlag 1
    pQuest->nStateFlag = 0;
    CHECK(A4Q3::OperateFuncHellforgeSmash(&tOp) == 0);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(UnitGetMode(pForge) == OBJECT_MODE_NEUTRAL);
    // RewardAwaits: returns before looking at the forge
    pQuest->nStateFlag = 0;
    D2GamePlayersQuestTest::Set(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);
    CHECK(A4Q3::OperateFuncHellforgeSmash(&tOp) == 0);
    CHECK(pQuest->nStateFlag == 0);
    Unset(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);
    D2Common::Units::ChangeAnimMode(pForge, nModeWas);
}

TEST_CASE("quests: A4Q3 Cain with no npc, and the sequence filter's dead end") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 4, "q3a34Cain");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_HellsForge);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    for (int32_t e = 0; e < 16; e++) {
        Unset(pRecord, QUEST_HellsForge, (eD2QuestState)e);
    }
    // RewardAwaits picks line 2 on npc class -1: no npc carries it
    D2GamePlayersQuestTest::Set(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);
    CHECK(d2game_quests_a4::Gossip(A4Q3::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, nullptr).empty());
    Unset(pRecord, QUEST_HellsForge, QUESTSTATE_RewardAwaits);

    pQuest->nStateFlag = 5;
    pQuest->bInThisGame = 0;
    pQuest->nSequenceQuestId = (eD2Quests)77;
    CHECK_FALSE(A4Q3::SequenceFilter(pQuest));
}
