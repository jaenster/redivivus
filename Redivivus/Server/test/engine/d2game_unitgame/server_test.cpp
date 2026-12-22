// Redivivus' own code, not recovered from any Blizzard binary.
//
// The game server's table of games (D2Game Game/Server.cpp): tokens and names, the per-game export
// and count queries, the unit statistics list, broadcasts to the clients, and the id-to-name helpers.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Game/Game/Server.h"

#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

using namespace d2game_units;

namespace unitgame_server {

namespace Srv = D2Game::GAME::Server;
using D2GamePlayersTest::TestPlayer;

constexpr int kSkeleton = 0;

::SGAMEDATA * Shared() {
    return EngineTest::SharedGame();
}

uint16_t SharedToken() {
    return Shared()->nServerToken;
}

// QServerFindAndLockGame enters the game's critical section; every lookup is paired with this.
void ReleaseGame(::SGAMEDATA * pGame) {
    LeaveCriticalSection(pGame->lpCriticalSection);
}

std::vector<uint16_t> AllTokens() {
    std::vector<uint16_t> a(1024);
    a.resize((size_t)Srv::QServerFillServerTokenArray(a.data(), 1024));
    return a;
}

int CountOf(const std::vector<D2UnitStrc *> & a, int nClass) {
    return (int)std::count_if(a.begin(), a.end(), [nClass](D2UnitStrc * p) { return p->nClassId == nClass; });
}

bool StreamHas(const std::vector<uint8_t> & a, const char * sz) {
    const size_t n = strlen(sz);
    return std::search(a.begin(), a.end(), sz, sz + n) != a.end();
}

struct Counter {
    int nCalls = 0;
    D2ClientStrc * pLast = nullptr;
};

void __fastcall CountClient(D2ClientStrc * pClient, void * pContext) {
    Counter * p = (Counter *)pContext;
    p->nCalls++;
    p->pLast = pClient;
}

}  // namespace unitgame_server

using namespace unitgame_server;

TEST_CASE("unitgame: the shared game is found by token and by name, case-insensitively") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = Shared();
    REQUIRE(pGame != nullptr);
    const uint16_t nToken = SharedToken();
    REQUIRE(nToken != 0);
    // The slot of a live game holds its game token, which locks back to the same game.
    const uint32_t nGameToken = Srv::IsTokenValid(nToken);
    REQUIRE(nGameToken != 0);
    REQUIRE(nGameToken != 0xffffffffu);
    ::SGAMEDATA * pLocked = Srv::QServerFindAndLockGame(nGameToken);
    CHECK(pLocked == pGame);
    if (pLocked) {
        ReleaseGame(pLocked);
    }
    char szUpper[] = "SHARED";
    char szNone[] = "no such game";
    CHECK(Srv::QServerFindGameTokenByName(szUpper) == nGameToken);
    CHECK(Srv::QServerFindGameTokenByName(szNone) == 0);
    // CheckIfGameNameExistsSafely answers "is the name free".
    CHECK(Srv::CheckIfGameNameExistsSafely(szUpper) == 0);
    CHECK(Srv::CheckIfGameNameExistsSafely(szNone) == 1);
}

TEST_CASE("unitgame: SetGameName keeps a free name as given") {
    ENGINE_TEST_REQUIRE_DATA();
    std::vector<uint8_t> aGame(sizeof(::SGAMEDATA), 0);
    ::SGAMEDATA * pGame = (::SGAMEDATA *)aGame.data();
    char szName[] = "unitgame-free";
    Srv::SetGameName(pGame, szName, 0);
    CHECK(std::string(pGame->szGameName) == "unitgame-free");
}

TEST_CASE("unitgame: the per-game histograms and counters agree on the number of games") {
    ENGINE_TEST_REQUIRE_DATA();
    REQUIRE(Shared() != nullptr);
    const std::vector<uint16_t> aTokens = AllTokens();
    const int nGames = (int)aTokens.size();
    CHECK(std::find(aTokens.begin(), aTokens.end(), SharedToken()) != aTokens.end());
    // At most 7 games in this process (engine_test.h).
    CHECK(nGames >= 1);
    CHECK(nGames <= 7);

    short aByPlayers[9];
    Srv::QServerGetGameListByPlayerCount(aByPlayers, 8);
    int nSum = 0;
    for (short n : aByPlayers) {
        nSum += n;
    }
    CHECK(nSum == nGames);

    short aByAge[4];
    Srv::QServerGetGameListByAge(aByAge, 4);
    nSum = 0;
    for (short n : aByAge) {
        nSum += n;
    }
    CHECK(nSum == nGames);
    // Every game here is younger than five minutes' worth of frames (7500) unless the shared one
    // ran long; a cap of one bucket puts every game into bucket 0.
    short aOne[1];
    Srv::QServerGetGameListByAge(aOne, 1);
    CHECK(aOne[0] == nGames);

    // The shared game is expansion, so at least one.
    const int nExp = Srv::QServerCountExpansionGames();
    CHECK(nExp >= 1);
    CHECK(nExp <= nGames);

    int32_t aCounts[4] = {-1, -1, -1, -1};
    Srv::QServerCountObjectsAndPlayersAllGames(aCounts);
    CHECK(aCounts[0] == nGames);
    // [1] counts the second unit list (monsters, 0x80 buckets on), [3] the players; [2] is zeroed.
    CHECK(aCounts[1] >= (int)UnitsOfType(UNIT_MONSTER).size());
    CHECK(aCounts[2] == 0);
    CHECK(aCounts[3] >= (int)UnitsOfType(UNIT_PLAYER).size());

    // A token array smaller than the game count stops at its size.
    uint16_t aOneToken[1] = {0};
    CHECK(Srv::QServerFillServerTokenArray(aOneToken, 1) == 1);
    CHECK(Srv::QServerFillServerTokenArray(aOneToken, 0) == 0);
}

TEST_CASE("unitgame: a joined player shows in the client, unit count and unit export queries") {
    ENGINE_TEST_REQUIRE_DATA();
    REQUIRE(Shared() != nullptr);
    const uint16_t nToken = SharedToken();
    const uint32_t nClientsBefore = Srv::QServerGetClientCountByServerId(nToken);
    const int32_t nPlayersBefore = Srv::GetUnitCountByServerId(nToken);
    CHECK(nClientsBefore == (uint32_t)Shared()->nClientsCount);
    CHECK(nPlayersBefore == (int32_t)UnitsOfType(UNIT_PLAYER).size());
    {
        TestPlayer tP(3, "ExportPal");
        REQUIRE(tP.Ok());
        CHECK(Srv::QServerGetClientCountByServerId(nToken) == nClientsBefore + 1);
        CHECK(Srv::GetUnitCountByServerId(nToken) == nPlayersBefore + 1);

        std::vector<D2QServerUnitRecordStrc> aRecords(64);
        const int32_t nExported = Srv::QServerExportUnitListByServerId(nToken, aRecords.data(), 64);
        CHECK(nExported == nPlayersBefore + 1);
        bool bFound = false;
        for (int32_t i = 0; i < nExported; i++) {
            const D2QServerUnitRecordStrc & r = aRecords[(size_t)i];
            CHECK(r.eUnitType == UNIT_PLAYER);
            if (r.nUnitGUID == tP.pUnit->nUnitGUID) {
                bFound = true;
                CHECK(r.nClassId == 3);
                CHECK(std::string(r.szCharName) == "ExportPal");
                CHECK(r.nPosX == D2Common::Units::GetXPosFromDynamicPathUnit(tP.pUnit));
                CHECK(r.nPosY == D2Common::Units::GetYPosFromDynamicPathUnit(tP.pUnit));
            }
        }
        CHECK(bFound);
        // A buffer of one stops after one record.
        CHECK(Srv::QServerExportUnitListByServerId(nToken, aRecords.data(), 1) == 1);

        // Targeted export: the player by GUID, a missing GUID skipped.
        uint32_t aTypes[2] = {UNIT_PLAYER, UNIT_PLAYER};
        uint32_t aGuids[2] = {tP.pUnit->nUnitGUID, 0x7ffffff0u};
        D2QServerUnitRecordStrc aOut[2];
        memset(aOut, 0, sizeof(aOut));
        CHECK(Srv::QServerFindUnitsAndExportByServerId(nToken, 2, aOut, aTypes, aGuids) == 1);
        CHECK(aOut[0].nUnitGUID == tP.pUnit->nUnitGUID);
        CHECK(std::string(aOut[0].szCharName) == "ExportPal");

        // ForEachClient visits the clients in the in-game state (4), the new one among them.
        Counter tCount;
        Srv::ForEachClient(tP.pGame, CountClient, &tCount);
        CHECK(tCount.nCalls >= 1);
        CHECK(tCount.nCalls <= (int)nClientsBefore + 1);
    }
    CHECK(Srv::QServerGetClientCountByServerId(nToken) == nClientsBefore);
}

TEST_CASE("unitgame: the targeted export names a monster through its monstats.txt string") {
    UNITS_TEST_REQUIRE_WORLD();
    World * w = GetWorld();
    UnitScope tScope;
    ResetSeed(0x5e01);
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX, w->nY, 1);
    REQUIRE(pMon != nullptr);
    uint32_t aTypes[1] = {UNIT_MONSTER};
    uint32_t aGuids[1] = {pMon->nUnitGUID};
    D2QServerUnitRecordStrc aOut[4];
    memset(aOut, 0, sizeof(aOut));
    CHECK(Srv::QServerFindUnitsAndExportByServerId(SharedToken(), 1, aOut, aTypes, aGuids) == 1);
    CHECK(aOut[0].eUnitType == UNIT_MONSTER);
    CHECK(aOut[0].nClassId == kSkeleton);
    CHECK(aOut[0].nUnitGUID == pMon->nUnitGUID);
    // monstats.txt skeleton1 NameStr "Skeleton".
    CHECK(std::string(aOut[0].szCharName) == "Skeleton");
}

TEST_CASE("unitgame: GetUnitList counts the units of one type per class and names each class") {
    UNITS_TEST_REQUIRE_WORLD();
    World * w = GetWorld();
    UnitScope tScope;
    ResetSeed(0x5e02);
    for (int i = 0; i < 3; i++) {
        REQUIRE(D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX + 2 * i, w->nY, 1) != nullptr);
    }
    const std::vector<D2UnitStrc *> aMonsters = UnitsOfType(UNIT_MONSTER);
    D2Game_Line0x13af tRoot;
    memset(&tRoot, 0, sizeof(tRoot));
    tRoot.nValue = -1;
    Srv::GetUnitList(SharedToken(), &tRoot, UNIT_MONSTER);
    // sTrackGameStatistics: one node per class id with nWins the number of units of it (the token
    // argument is 1); nothing matches the root's -1.
    int nTotal = 0;
    bool bSkeleton = false;
    std::vector<D2Game_Line0x13af *> aNodes;
    for (D2Game_Line0x13af * p = tRoot.pNext; p; p = p->pNext) {
        aNodes.push_back(p);
        CAPTURE(p->nValue);
        CHECK(p->nWins == CountOf(aMonsters, p->nValue));
        CHECK(p->nLosses == 0);
        nTotal += p->nWins;
        if (p->nValue == kSkeleton) {
            bSkeleton = true;
            CHECK(p->nWins >= 3);
            CHECK(std::string((const char *)p->pad) == "Skeleton");
        }
    }
    CHECK(bSkeleton);
    CHECK(tRoot.nWins == 0);
    CHECK(nTotal == (int)aMonsters.size());
    for (D2Game_Line0x13af * p : aNodes) {
        Fog::Memory::FreeServerMemory(nullptr, p, __FILE__, __LINE__, 0);
    }
}

TEST_CASE("unitgame: the game stats export reflects the shared game") {
    UNITS_TEST_REQUIRE_WORLD();
    ::SGAMEDATA * pGame = Shared();
    // The export clears the path-count sample block once it holds more than 200 samples; keep it.
    uint32_t aPath[17];
    memcpy(aPath, pGame->nPathCount, sizeof(aPath));
    const int nPathCount = pGame->nPathCountCount;
    D2QServerGameStatsStrc tStats;
    memset(&tStats, 0, sizeof(tStats));
    REQUIRE(Srv::QServerExportGameStats(SharedToken(), &tStats) == 1);
    CHECK(tStats.nServerToken == SharedToken());
    CHECK(tStats.nSeedLow == (int32_t)pGame->pInitSeed.nSeedLow);
    CHECK(tStats.nClientCount == pGame->nClientsCount);
    CHECK(tStats.nPlayerCount == (int32_t)UnitsOfType(UNIT_PLAYER).size());
    CHECK(tStats.nMonsterCount == (int32_t)UnitsOfType(UNIT_MONSTER).size());
    CHECK(tStats.nObjectCount == (int32_t)UnitsOfType(UNIT_OBJECT).size());
    // The fourth and fifth hash lists hold items and missiles without being indexed by unit type
    // (units_world.h), so only the sum of those two counts is pinned.
    CHECK(tStats.nMissileCount + tStats.nItemCount == (int32_t)(UnitsOfType(UNIT_ITEM).size() + UnitsOfType(UNIT_MISSILE).size()));
    CHECK(tStats.dwSpawnedMonsters == (int32_t)pGame->anUnitGuidCounters[1]);
    CHECK(tStats.nGameFrameDiv100 == (int32_t)(pGame->dwGameFrame / 100));
    CHECK(std::string(tStats.szGameName) == "shared");
    CHECK(tStats.pMemoryPool == pGame->pMemoryPool);
    memcpy(pGame->nPathCount, aPath, sizeof(aPath));
    pGame->nPathCountCount = nPathCount;
}

TEST_CASE("unitgame: server broadcasts reach the game's clients") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(4, "HearBarb");
    REQUIRE(tP.Ok());
    tP.Drain();
    // Type 1: a 0x5a event message, type 0x0f, colour 4, the payload as its argument.
    Srv::QServerBroadcastPlayerMessage(1, 0x01020304u, nullptr);
    std::vector<uint8_t> a = tP.Drain();
    std::vector<uint8_t> p = D2GamePlayersTest::FindPacket(a, 0x5a, 40);
    REQUIRE(p.size() == 40);
    CHECK(p[1] == 0x0f);
    CHECK(p[2] == 4);
    CHECK(D2GamePlayersTest::ReadU32(&p[3]) == 0x01020304u);

    // Any other type: the text as a chat line.
    char szText[300];
    memset(szText, 0, sizeof(szText));
    strcpy(szText, "unitgame server notice");
    Srv::QServerBroadcastPlayerMessage(0, 0, szText);
    a = tP.Drain();
    CHECK(std::find(a.begin(), a.end(), (uint8_t)0x26) != a.end());
    CHECK(StreamHas(a, "unitgame server notice"));

    // By server id, and "<ABEND> " sets the update tick from the next character's low nibble.
    ::SGAMEDATA * pGame = tP.pGame;
    const int nUpdateTick = pGame->dwUpdateTick;
    char szAbend[300];
    memset(szAbend, 0, sizeof(szAbend));
    strcpy(szAbend, "<ABEND> 7 restarting");
    Srv::QServerBroadcastChatByServerId(pGame->nServerToken, szAbend);
    CHECK(pGame->dwUpdateTick == ('7' & 0xf));
    a = tP.Drain();
    CHECK(StreamHas(a, "<ABEND> 7 restarting"));
    pGame->dwUpdateTick = nUpdateTick;
}

TEST_CASE("unitgame: id-to-name helpers use the class tables and fall back to a number") {
    ENGINE_TEST_REQUIRE_DATA();
    char sz[128];
    // GetPlayerClassName writes the seven class names in class-id order.
    const char * aClass[] = {"Amazon", "Sorceress", "Necromancer", "Paladin", "Barbarian", "Druid", "Assassin"};
    for (int i = 0; i < 7; i++) {
        Srv::GetPlayerClassName(sz, i);
        CHECK(std::string(sz) == aClass[i]);
    }
    Srv::GetPlayerClassName(sz, 7);
    CHECK(std::string(sz) == "Invalid Class");
    Srv::MonsterIdToName(sz, kSkeleton);
    CHECK(std::string(sz) == "Skeleton");
    Srv::MonsterIdToName(sz, -1);
    CHECK(std::string(sz) == "Monster -1");
    Srv::MonsterIdToName(sz, 100000);
    CHECK(std::string(sz) == "Monster 100000");
    // items.txt row 0 is the Hand Axe.
    Srv::ItemIdToName(sz, 0);
    CHECK(std::string(sz) == "Hand Axe");
    Srv::ItemIdToName(sz, 100000);
    CHECK(std::string(sz) == "Item 100000");
    // objects.txt rows carry their own Name column.
    D2ObjectsTxt * pObj = D2Common::DATATBLS::ObjectTbls::ObjectsGetLine(1);
    REQUIRE(pObj != nullptr);
    Srv::ObjectIdToName(sz, 1);
    CHECK(std::string(sz) == std::string(pObj->Name));
    // An out-of-range object id halts inside ObjectsGetLine (ObjectTbls line 221), so the
    // "Object %d" fallback is unreachable and not exercised.
    Srv::MissileIdToname(sz, 42);
    CHECK(std::string(sz) == "Missile 42");
}

TEST_CASE("unitgame: SetStat clamps negative values and gold above the carry limits to zero") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(6, "GoldSin");
    REQUIRE(tP.Ok());
    D2UnitStrc * p = tP.pUnit;
    // Level 1: gold limit 10000 * level (charstats/inventory rule), stash limit from the bank table.
    const uint32_t nLimit = D2Common::Units::GetInventoryGoldLimit(p);
    REQUIRE(nLimit > 0);
    Srv::SetStat(p, UNITSTAT_gold, (int32_t)nLimit);
    CHECK(Stat(p, UNITSTAT_gold) == (int32_t)nLimit);
    Srv::SetStat(p, UNITSTAT_gold, (int32_t)nLimit + 1);
    CHECK(Stat(p, UNITSTAT_gold) == 0);
    const uint32_t nBank = D2Common::Units::GetStashGoldLimit(p);
    Srv::SetStat(p, UNITSTAT_goldbank, (int32_t)nBank + 1);
    CHECK(Stat(p, UNITSTAT_goldbank) == 0);
    Srv::SetStat(p, UNITSTAT_goldbank, 77);
    CHECK(Stat(p, UNITSTAT_goldbank) == 77);
    Srv::SetStat(p, UNITSTAT_strength, -5);
    CHECK(Stat(p, UNITSTAT_strength) == 0);
    Srv::SetStat(p, UNITSTAT_strength, 30);
    CHECK(Stat(p, UNITSTAT_strength) == 30);
    // No unit: nothing happens.
    Srv::SetStat(nullptr, UNITSTAT_gold, 1);
}

TEST_CASE("unitgame: the trivial server getters return what their asm returns") {
    // 0052dc10: MOV EAX,[0x731008] with the dword initialised to 100.
    CHECK(Srv::GetServerConstant() == 100u);
    CHECK(Srv::ReturnArgument(0xdeadbeefu) == 0xdeadbeefu);
    CHECK(Srv::ParamIsOne(1) == 1u);
    CHECK(Srv::ParamIsOne(2) == 0u);
    CHECK(Srv::ParamIsOne(0) == 0u);
    CHECK(Srv::Unknown16() == 0u);
    CHECK(Srv::Unknown17() == 0u);
    CHECK(Srv::IsHostedGamesRequestAllowed(5) == 1);
    CHECK(Srv::IsUploadedSaveAllowed(5) == 1);
    uint8_t aObj[0x28];
    memset(aObj, 0, sizeof(aObj));
    CHECK(Srv::QServerHasActiveTaskQueue(aObj) == 0);
    aObj[4] = 0x11;
    aObj[5] = 0x22;
    CHECK(Srv::QServerHasActiveTaskQueue(aObj) == 1);
    CHECK(Srv::QServerHasActiveTaskQueue2(aObj) == 1);
    CHECK(Srv::QServerHasActiveTaskQueue3(aObj) == 1);
    CHECK(Srv::RawNext(aObj) == 0x2211u);
}

namespace D2Game::GAME::Server {
uint32_t * HostFramesTimeBetweenFrames();  // Server.cpp, host builds (as the replay declares it)
}

// The dedicated server's loop sleeps to the engine's next frame (d2gs runtime/framepace.zig,
// sleepToNextFrame): the wait is the frame clock plus the period, less the clock.
TEST_CASE("unitgame: the wait to the next frame is the period less the time since the frame clock") {
    CHECK(Srv::ServerMsToFrame(1000, 1000, 40) == 40);
    CHECK(Srv::ServerMsToFrame(1010, 1000, 40) == 30);
    CHECK(Srv::ServerMsToFrame(1039, 1000, 40) == 1);
    // due now, or late: no wait (the loop's floor of 1 ms is its own)
    CHECK(Srv::ServerMsToFrame(1040, 1000, 40) == 0);
    CHECK(Srv::ServerMsToFrame(1100, 1000, 40) == 0);
    // another period: a 50 frames-a-second clock
    CHECK(Srv::ServerMsToFrame(1005, 1000, 20) == 15);
    // before the first frame there is nothing to aim at
    CHECK(Srv::ServerMsToFrame(1000, 0, 40) == -1);
    CHECK(Srv::ServerMsToFrame(1000, 1000, 0) == -1);
}

TEST_CASE("unitgame: the wait to the next frame is never longer than a period, across the clock's 31-bit wrap") {
    // a frame clock ahead of the clock (the clock wrapped, or went back): one period at most, so a
    // stalled accumulator cannot park the loop
    CHECK(Srv::ServerMsToFrame(990, 1000, 40) == 40);
    CHECK(Srv::ServerMsToFrame(5, 0x7fffff00u, 40) == 40);
    // the frame falls due past the wrap: the engine masks its clock to 31 bits, so does the wait
    CHECK(Srv::ServerMsToFrame(5, 0x7ffffff0u, 40) == 19);
    // before the clock wraps too, a due time past the wrap reads as due (framepace.zig's arithmetic:
    // the loop polls at its 1 ms floor for at most a period)
    CHECK(Srv::ServerMsToFrame(0x7ffffff8u, 0x7ffffff0u, 40) == 0);
    CHECK(Srv::ServerMsToFrame(0x18, 0x7ffffff0u, 40) == 0);
}

TEST_CASE("unitgame: the wait reads SrvProcessAllGames' own frame clock and its 40 ms period") {
    ENGINE_TEST_REQUIRE_DATA();
    REQUIRE(Shared() != nullptr);
    CHECK(*Srv::HostFramesTimeBetweenFrames() == 40u);
    if (Srv::ServerMsToNextFrame() < 0) {
        // the first call only starts the clock: no game is ticked
        const uint32_t nFrame = Shared()->dwGameFrame;
        Srv::SrvProcessAllGames(TRUE);
        CHECK(Shared()->dwGameFrame == nFrame);
    }
    const int32_t nWait = Srv::ServerMsToNextFrame();
    CHECK(nWait >= 0);
    CHECK(nWait <= 40);
}
