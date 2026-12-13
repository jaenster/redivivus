// Redivivus' own code, not recovered from any Blizzard binary.
//
// The object-placement bookkeeping of D2Game Objects/ObjectsRgn.cpp (the per-level exclusion
// points, the type counters, the density check, the trap monster pick and the debug report sent to
// every client), and the helpers of D2Game/D2GameRoot.cpp (the first-active-game lookups, the
// client visitors, the quest party callbacks).
#include "Redivivus/Server/test/engine/d2game_units4/u4_world.h"

#include "Redivivus/Server/test/engine/engine_world.h"
#include "Source/D2Common/QuestRecord/QuestRecord.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/D2Game.globals.h"
#include "Source/D2Game/D2GameRoot.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Game/Task.data.h"
#include "Source/D2Game/Objects/ObjectsRgn.h"

#include <string.h>

#include <string>

namespace D2Game {
// Defined in D2GameRoot.cpp, not declared in its header.
char * __fastcall Unknown1(void * pUnused, char * szText);
void __fastcall Unknown2(uint8_t * pObject, uint32_t dwValue);
}  // namespace D2Game

using namespace units4;

namespace units4_objrgn {

namespace Rgn = D2Game::Objects::ObjectsRgn;
namespace Srv = D2Game::GAME::Server;

constexpr int32_t kColdPlains = 3;

// A level's object RNG block, put back as it was.
struct RngKeep {
    D2ObjectRngStrc * p;
    D2ObjectRngStrc tSaved;
    explicit RngKeep(D2ObjectRngStrc * pRng) : p(pRng) { memcpy(&tSaved, pRng, sizeof(tSaved)); }
    ~RngKeep() { memcpy(p, &tSaved, sizeof(tSaved)); }
};

D2ObjectRngStrc * LevelRng(::SGAMEDATA * pGame, int32_t eLevel) {
    return pGame->pObjectControl ? pGame->pObjectControl->aLevelsRng[eLevel] : nullptr;
}

// The 0x26 chat packets of a stream, as (message type, unit type, text).
struct Chat {
    int nType;
    int nUnitType;
    std::string sText;
};
std::vector<Chat> Chats(const std::vector<uint8_t> & a) {
    std::vector<Chat> v;
    for (const std::vector<uint8_t> & p : PacketsOf(a, 0x26)) {
        if (p.size() < 12) {
            continue;
        }
        Chat c;
        c.nType = p[1];
        c.nUnitType = p[3];
        size_t i = 10;
        while (i < p.size() && p[i]) {
            i++;
        }
        i++;
        c.sText.assign((const char *)&p[i < p.size() ? i : p.size()]);
        v.push_back(c);
    }
    return v;
}

}  // namespace units4_objrgn

using namespace units4_objrgn;

TEST_CASE("units4: a level's object exclusion points block 50 or 100 subtiles on either axis") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    D2ObjectRngStrc * pRng = LevelRng(pGame, kColdPlains);
    REQUIRE(pRng != nullptr);
    RngKeep tKeep(pRng);
    pRng->nPointsSize1 = 0;
    pRng->nPointsSize2 = 0;
    // No points: every spot is clear.
    CHECK(Rgn::IsPositionClearOfPoints1(pGame, kColdPlains, 1000, 1000));
    CHECK(Rgn::IsPositionClearOfPoints2(pGame, kColdPlains, 1000, 1000));

    // 00547490: points1 holds at most 10.
    for (int i = 0; i < 12; i++) {
        Rgn::AddPointsToLevelRngPoints1(pGame, kColdPlains, 1000 + 1000 * i, 1000 + 1000 * i);
    }
    CHECK(V4(pRng->nPointsSize1) == 10);
    // 00547430: a spot is blocked when |dx| < 0x32 OR |dy| < 0x32 against any point - each axis on its own.
    CHECK_FALSE(Rgn::IsPositionClearOfPoints1(pGame, kColdPlains, 1049, 5000 + 333));
    CHECK_FALSE(Rgn::IsPositionClearOfPoints1(pGame, kColdPlains, 5000 + 333, 951));
    CHECK(Rgn::IsPositionClearOfPoints1(pGame, kColdPlains, 1050 + 400, 1050 + 400));
    CHECK(Rgn::IsPositionClearOfPoints1(pGame, kColdPlains, 950 - 400, 950 - 400));

    // 00547400: points2 holds at most 4; 005473a0 blocks within 100 on either axis.
    for (int i = 0; i < 6; i++) {
        Rgn::AddPointsToLevelRngPoints2(pGame, kColdPlains, 20000 + 1000 * i, 20000 + 1000 * i);
    }
    CHECK(V4(pRng->nPointsSize2) == 4);
    CHECK_FALSE(Rgn::IsPositionClearOfPoints2(pGame, kColdPlains, 20099, 50000));
    CHECK(Rgn::IsPositionClearOfPoints2(pGame, kColdPlains, 20100 + 400, 20100 + 400));
    CHECK_FALSE(Rgn::IsPositionClearOfPoints2(pGame, kColdPlains, 50000, 22901));
}

TEST_CASE("units4: the density check wants three quarters of the rooms done and no health shrine") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    D2ObjectRngStrc * pRng = LevelRng(pGame, kColdPlains);
    REQUIRE(pRng != nullptr);
    RngKeep tKeep(pRng);
    // 00547330: (processed << 7) / rooms > 0x60, rooms > 0 and no health shrine yet.
    pRng->nLevelRooms = 100;
    pRng->nHealthShrines = 0;
    pRng->nRoomsProcessed = 76;  // 76*128/100 = 97 > 96
    CHECK(Rgn::CheckDensityThreshold(pGame, kColdPlains) == 1);
    pRng->nRoomsProcessed = 75;  // 96, not above
    CHECK(Rgn::CheckDensityThreshold(pGame, kColdPlains) == 0);
    pRng->nRoomsProcessed = 90;
    pRng->nHealthShrines = 1;
    CHECK(Rgn::CheckDensityThreshold(pGame, kColdPlains) == 0);
    pRng->nHealthShrines = 0;
    pRng->nLevelRooms = 0;
    CHECK(Rgn::CheckDensityThreshold(pGame, kColdPlains) == 0);
}

TEST_CASE("units4: the trap monster of a level is cached, and picked from its region when unset") {
    UNITS_TEST_REQUIRE_WORLD();
    d2game_units::World * w = d2game_units::GetWorld();
    TestPlayer tP(0, "U4Trap");
    REQUIRE(tP.Ok());
    const int32_t eLevel = EngineTest::PlayerLevel(tP.pUnit);
    D2ObjectRngStrc * pRng = LevelRng(w->pGame, eLevel);
    REQUIRE(pRng != nullptr);
    RngKeep tKeep(pRng);
    D2ObjectModeArg tArg;
    tArg.pGame = w->pGame;
    tArg.pVictim = tP.pUnit;
    // A valid cached class comes back as is.
    pRng->nMonClassId = 42;
    CHECK(Rgn::GetTrapMonsterClassId(&tArg) == 42);
    // Unset (-1): 005474c0 starts from 0xea and takes the first region monster that falls in an
    // act family (5..9 in Act I, or 0, 0xaa, 0x112, 0x17b, 0x17f, 0x183 and the three after each),
    // and stores the pick.
    pRng->nMonClassId = -1;
    const int32_t n = Rgn::GetTrapMonsterClassId(&tArg);
    const int32_t aAllowed[] = {0xea, 5, 0, 0xaa, 0x112, 0x17b, 0x17f, 0x183};
    bool bAllowed = false;
    for (int32_t k : aAllowed) {
        bAllowed = bAllowed || n == k;
    }
    CHECK(bAllowed);
    CHECK(V4(pRng->nMonClassId) == n);
}

TEST_CASE("units4: the object debug report goes to every client as system chat") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(0, "U4ObjDbg");
    REQUIRE(tP.Ok());
    D2ObjectControlStrc * pCtl = tP.pGame->pObjectControl;
    REQUIRE(pCtl != nullptr);
    short aSaved[100];
    memcpy(aSaved, pCtl->aObjectTypeCount, sizeof(aSaved));
    memset(pCtl->aObjectTypeCount, 0, sizeof(pCtl->aObjectTypeCount));

    // 00546fc0 counts below 100 only.
    Rgn::IncrementObjectTypeCount(tP.pGame, 7);
    Rgn::IncrementObjectTypeCount(tP.pGame, 7);
    Rgn::IncrementObjectTypeCount(tP.pGame, 7);
    Rgn::IncrementObjectTypeCount(tP.pGame, 100);
    Rgn::IncrementObjectTypeCount(tP.pGame, 0x61);
    CHECK(V4(pCtl->aObjectTypeCount[7]) == 3);
    CHECK(V4(pCtl->aObjectTypeCount[0x61]) == 1);

    // Debug 00547080: one line per non-zero group 1..0x60, then the 0x62 and 0x61/0 counters, each
    // sent through SendDebugMessageToEveryone as a 0x26 message of type 1, unit type 2.
    tP.Drain();
    Rgn::Debug(tP.pGame);
    std::vector<Chat> v = Chats(tP.Drain());
    memcpy(pCtl->aObjectTypeCount, aSaved, sizeof(aSaved));
    REQUIRE(v.size() == 3);
    CHECK(v[0].nType == 1);
    CHECK(v[0].nUnitType == 2);
    CHECK(v[0].sText == "Attempted to place group 7 3 times\n");
    CHECK(v[1].sText == "0 Rooms where we wanted to place - no group beat the odds\n");
    CHECK(v[2].sText == "1 rooms tried to place 1+ group(s); 0 rooms w/no objs\n");
}

TEST_CASE("units4: the first-active-game lookups read the game QServer hands out first") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pShared = EngineTest::SharedGame();
    REQUIRE(pShared != nullptr);
    ::SGAMEDATA * pFirst = Srv::QServerGetFirstActiveGame();
    REQUIRE(pFirst != nullptr);
    LeaveCriticalSection(pFirst->lpCriticalSection);

    // The act pointer and the monster count, from that game (each lookup locks and leaves it).
    CHECK(D2Game::QServerGetActFromFirstActiveGame(0) == pFirst->pAct[0]);
    int nMonsters = 0;
    for (int i = 0; i < 128; i++) {
        for (D2UnitStrc * p = pFirst->pUnitList[UNIT_MONSTER][i]; p; p = p->pListNext) {
            nMonsters++;
        }
    }
    CHECK(D2Game::QServerCountMonstersInFirstActiveGame() == nMonsters);
    // An id no unit has: null.
    CHECK(D2Game::QServerFindUnitInFirstActiveGame(UNIT_MONSTER, 0x7ffffff0u) == nullptr);
    if (pFirst != pShared) {
        MESSAGE("the shared game is not the first active game; unit lookups skipped");
        return;
    }
    TestPlayer tP(0, "U4First");
    REQUIRE(tP.Ok());
    CHECK(D2Game::QServerFindUnitInFirstActiveGame(UNIT_PLAYER, tP.pUnit->nUnitGUID) == tP.pUnit);
    POINT t;
    D2Common::Units::GetCoords(tP.pUnit, &t);
    CHECK(D2Game::QServerFindRoomInFirstActiveGame(0, t.x, t.y) == D2Common::Units::UnitGetRoom(tP.pUnit));
}

TEST_CASE("units4: the QServer client counter counts expansion clients") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nBefore = D2Game::QServerCountClientsWithStatusFlag0x20();
    {
        TestPlayer tP(0, "U4Status");
        REQUIRE(tP.Ok());
        // A fixture character is an expansion one: status bit 0x20.
        CHECK((tP.pClient->nCharacterStatus & 0x20) != 0);
        CHECK(D2Game::QServerCountClientsWithStatusFlag0x20() == nBefore + 1);
        CHECK(D2Game::QServerCountClientsWithStatusFlag0x20Thunk() == nBefore + 1);

        // The client visitors: the first visited client sticks, and the save-complete one is
        // reported only with that flag (bit 5 of fClientFlags, GetSaveCompleteFlag).
        D2ClientStrc * pOut = nullptr;
        D2Game::GetFirstActiveClient(tP.pClient, &pOut);
        CHECK(pOut == tP.pClient);
        D2ClientStrc * pOther = (D2ClientStrc *)&pOut;
        D2Game::GetFirstActiveClient(tP.pClient, &pOther);
        CHECK(pOther == (D2ClientStrc *)&pOut);
        pOut = nullptr;
        const bool bSaved = D2Game::GAME::Clients::GetSaveCompleteFlag(tP.pClient) != 0;
        D2Game::GetSaveCompleteClient(tP.pClient, &pOut);
        CHECK((pOut == tP.pClient) == bSaved);
    }
    CHECK(D2Game::QServerCountClientsWithStatusFlag0x20() == nBefore);
}

TEST_CASE("units4: Tools of the Trade auto-completes for a party member of level 8 or more") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(0, "U4Tools");
    REQUIRE(tP.Ok());
    D2BitBufferStrc * pRec = D2Common::Units::GetPlayerData(tP.pUnit)->pQuestRecord[tP.pGame->nDifficulty];
    REQUIRE(pRec != nullptr);
    namespace QR = D2Common::QuestRecord;
    // A fresh level-1 character: below 8 nothing changes (D2GameRoot AutoCompleteIfHighLevel).
    D2Game::AutoCompleteIfHighLevel(tP.pGame, tP.pUnit, nullptr);
    CHECK_FALSE(QR::GetQuestState(pRec, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(QR::GetQuestState(pRec, QUEST_ToolsOfTheTrade, QUESTSTATE_JustCompleted));
    D2Common::Stats::StatsEx::SetUnitStat(tP.pUnit, UNITSTAT_level, 8, 0);
    D2Game::AutoCompleteIfHighLevel(tP.pGame, tP.pUnit, nullptr);
    CHECK(QR::GetQuestState(pRec, QUEST_ToolsOfTheTrade, QUESTSTATE_JustCompleted));
    CHECK(QR::GetQuestState(pRec, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits));

    // The Tainted Sun party credit needs the member in an Act II level: in Act I it sets nothing.
    D2Game::SetTaintedSunRewardOnPartyMember(tP.pGame, tP.pUnit, nullptr);
    CHECK_FALSE(QR::GetQuestState(pRec, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits));
    // Already pending: returns before the room test.
    QR::SetQuestState(pRec, QUEST_TheTaintedSun, QUESTSTATE_RewardAwaits);
    D2Game::SetTaintedSunRewardOnPartyMember(tP.pGame, tP.pUnit, nullptr);
    CHECK_FALSE(QR::GetQuestState(pRec, QUEST_TheTaintedSun, QUESTSTATE_JustCompleted));
}

TEST_CASE("units4: D2GameRoot's small setters and stubs") {
    ENGINE_TEST_REQUIRE_DATA();
    // PlayerSaveEnableSaveFileWriting writes the save switch.
    const BOOL bSaved = D2Game::PLAYER::PlayerSave::gbSaveFileWritingEnabled;
    D2Game::PlayerSaveEnableSaveFileWriting(TRUE);
    CHECK(D2Game::PLAYER::PlayerSave::gbSaveFileWritingEnabled == TRUE);
    D2Game::PlayerSaveEnableSaveFileWriting(FALSE);
    CHECK(D2Game::PLAYER::PlayerSave::gbSaveFileWritingEnabled == FALSE);
    D2Game::PLAYER::PlayerSave::gbSaveFileWritingEnabled = bSaved;

    // QuestsSetDebugPrint writes the quest debug switch; ClearGlobalFlag(Thunk) zero the reconnect flag.
    const BOOL bDebug = D2Game::Quests::QUESTS::DEBUGPRINT;
    D2Game::QuestsSetDebugPrint(TRUE);
    CHECK(D2Game::Quests::QUESTS::DEBUGPRINT == TRUE);
    D2Game::QuestsSetDebugPrint(bDebug);
    const uint8_t bReconnect = D2Game::gbQuestReconnectMode;
    D2Game::gbQuestReconnectMode = 1;
    D2Game::ClearGlobalFlag();
    CHECK(D2Game::gbQuestReconnectMode == 0);
    D2Game::gbQuestReconnectMode = 1;
    D2Game::ClearGlobalFlagThunk();
    CHECK(D2Game::gbQuestReconnectMode == 0);
    D2Game::gbQuestReconnectMode = bReconnect;

    // TaskInitClock stores whether QueryPerformanceFrequency succeeded, and the frequency.
    const uint32_t bQpc = gbPerformanceCounterAvailable;
    const LARGE_INTEGER tFreq = gnPerformanceFrequency;
    D2Game::TaskInitClock();
    LARGE_INTEGER tWant;
    CHECK(gbPerformanceCounterAvailable == (uint32_t)(QueryPerformanceFrequency(&tWant) != 0));
    CHECK(gnPerformanceFrequency.QuadPart == tWant.QuadPart);
    gbPerformanceCounterAvailable = bQpc;
    gnPerformanceFrequency = tFreq;

    // Unknown1 empties the string it is given; Unknown2 stores a dword at +0xc of a non-null object.
    char szText[4] = "abc";
    CHECK(D2Game::Unknown1(nullptr, szText) == szText);
    CHECK(szText[0] == 0);
    uint8_t aObject[0x10] = {};
    D2Game::Unknown2(aObject, 0x11223344u);
    uint32_t nAt;
    memcpy(&nAt, aObject + 0xc, 4);
    CHECK(nAt == 0x11223344u);
    D2Game::Unknown2(nullptr, 1);
}
