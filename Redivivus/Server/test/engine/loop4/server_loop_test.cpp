// Redivivus' own code, not recovered from any Blizzard binary.
//
// The server's per-frame client paths (D2Game Game/Server.cpp and Game/Task.cpp): the state-3 join
// completion in sUpdateClients, the packet flush with its vital-stats update and send retry,
// SaveAllPlayers with the realm's ladder callback, RemoveObject, and the task queue's slot merge.
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Redivivus/Server/test/engine/engine_test.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/D2BattleNetEventCallbackTable.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Game/Server.data.h"
#include "Source/D2Game/Game/Task.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Source/Fog/Src/LogManager.h"

#include <stddef.h>
#include <string.h>

#include <algorithm>

#include <string>
#include <vector>

using D2GamePlayersTest::TestPlayer;

namespace loop4_server {

namespace Server = D2Game::GAME::Server;
namespace Clients = D2Game::GAME::Clients;
namespace Task = D2Game::GAME::Task;

// The realm callbacks the cases watch: a copy of the current table with fpEnterGame and
// fpUpdateCharacterLadder pointing at recorders. The old table comes back when destroyed.
struct RealmCalls {
    int nEnter = 0;
    std::string szEnterName;
    uint32_t nEnterClass = 0;
    uint32_t nEnterLevel = 0;
    int nLadder = 0;
    std::string szLadderName;
    uint32_t nLadderClass = 0;
    uint32_t nLadderLevel = 0;
    uint64_t nLadderExp = 0;
};
RealmCalls gtCalls;

void __fastcall RecordEnterGame(uint32_t, char * szName, uint16_t nClass, uint32_t nLevel, uint32_t) {
    gtCalls.nEnter++;
    gtCalls.szEnterName = szName ? szName : "";
    gtCalls.nEnterClass = nClass;
    gtCalls.nEnterLevel = nLevel;
}

void __fastcall RecordLadder(char * szName, uint16_t nClass, uint32_t nLevel, uint64_t nExp, uint16_t, void *) {
    gtCalls.nLadder++;
    gtCalls.szLadderName = szName ? szName : "";
    gtCalls.nLadderClass = nClass;
    gtCalls.nLadderLevel = nLevel;
    gtCalls.nLadderExp = nExp;
}

class RealmScope {
public:
    RealmScope() : m_pSaved(BattleNetServerService), m_bSaved(IsBattleNetServer) {
        memset(&m_tTable, 0, sizeof(m_tTable));
        if (m_pSaved) {
            memcpy(&m_tTable, m_pSaved, sizeof(m_tTable));
        }
        m_tTable.fpEnterGame = RecordEnterGame;
        m_tTable.fpUpdateCharacterLadder = RecordLadder;
        gtCalls = RealmCalls();
        Server::InitAsBnetServer(&m_tTable);
    }
    ~RealmScope() {
        BattleNetServerService = m_pSaved;
        IsBattleNetServer = m_bSaved;
    }
    RealmScope(const RealmScope &) = delete;
    RealmScope & operator=(const RealmScope &) = delete;

private:
    D2BattleNetEventCallbackTable m_tTable;
    D2BattleNetEventCallbackTable * m_pSaved;
    BOOL m_bSaved;
};

void KeepAlive(::SGAMEDATA * pGame) {
    for (D2ClientStrc * p = pGame->pClient; p; p = p->pNext) {
        p->dwTimeOut = (int)GetTickCount();
    }
}

// Bits nFrom.. of a bit-packed packet, least significant first (Fog's bit buffer).
uint32_t Bits(const std::vector<uint8_t> & a, int nFrom, int nCount) {
    uint32_t n = 0;
    for (int i = 0; i < nCount; i++) {
        const int nBit = nFrom + i;
        if (a[nBit >> 3] >> (nBit & 7) & 1) {
            n |= 1u << i;
        }
    }
    return n;
}

bool NoSlots() {
    for (D2TaskQueueSlotStrc * p : Task::gaTaskQueueHeadArray) {
        if (p) {
            return false;
        }
    }
    return true;
}

std::vector<D2LinkNodeStrc *> Ring(D2LinkNodeStrc * pHead) {
    std::vector<D2LinkNodeStrc *> a;
    for (D2LinkNodeStrc * p = pHead->pNext; p != pHead && a.size() < 64; p = p->pNext) {
        a.push_back(p);
    }
    return a;
}

}  // namespace loop4_server

using namespace loop4_server;

TEST_CASE("loop4 server: a client in state 3 enters state 4 on the next frame and its join is broadcast") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(0, "l4joinA");
    REQUIRE(tA.Ok());
    TestPlayer tB(3, "l4joinB", tA);
    REQUIRE(tB.Ok());
    RealmScope tRealm;
    EngineTest::FrameScope tFrames(tA.pGame);
    // sUpdateClients case 3 (Server.cpp, the join's last step): once the rooms near the client are all
    // active it sends state command 4, sets state 4, broadcasts the 0x5A join event (type 2, colour 4,
    // the character name at 8 and the account name at 24) and tells the realm through fpEnterGame.
    Clients::SetConnectionState(tB.pClient, 3);
    tA.Drain();
    tB.Drain();
    tFrames.Run(1);
    CHECK(tB.pClient->ConnectionState == 4);
    const std::vector<uint8_t> aB = tB.Drain();
    CHECK_FALSE(D2GamePlayersTest::FindFramedPacket(aB, 0x04, 1).empty());
    const std::vector<uint8_t> aEvent = D2GamePlayersTest::FindFramedPacket(tA.Drain(), 0x5a, 40);
    REQUIRE(aEvent.size() == 40);
    CHECK(aEvent[1] == 2);
    CHECK(aEvent[2] == 4);
    CHECK(strncmp((const char *)&aEvent[8], "l4joinB", 16) == 0);
    // TestPlayer joins every client with account "test".
    CHECK(strncmp((const char *)&aEvent[24], "test", 16) == 0);
    CHECK(gtCalls.nEnter == 1);
    CHECK(gtCalls.szEnterName == "l4joinB");
    CHECK(gtCalls.nEnterClass == 3u);
    // A new character is level 1.
    CHECK(gtCalls.nEnterLevel == 1u);
    // A client already in state 4 gets no second join.
    tFrames.Run(1);
    CHECK(gtCalls.nEnter == 1);
}

TEST_CASE("loop4 server: SaveAllPlayers stores every player's save and reports each to the ladder") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    const bool bBuffer = pGame->nGameType == SGAMETYPE_OBNET_HOST || pGame->nGameType == SGAMETYPE_LAN_HOST;
    if (!bBuffer && !BattleNetServerService) {
        MESSAGE("this server would write the save to disk; skipped");
        return;
    }
    TestPlayer tA(1, "l4saveA");
    REQUIRE(tA.Ok());
    TestPlayer tB(6, "l4saveB", tA);
    REQUIRE(tB.Ok());
    RealmScope tRealm;
    D2Common::Stats::StatsEx::SetUnitStat(tB.pUnit, UNITSTAT_experience, 600, 0);
    Server::SaveAllPlayers(pGame);
    // SaveGameAllGameTypes keeps the image on each client (save_misc_test.cpp), of the size
    // CreateSaveFile makes.
    REQUIRE(Clients::GetSaveGame(tA.pClient) != nullptr);
    CHECK(Clients::GetSaveGameSize(tA.pClient) == tA.Save().size());
    REQUIRE(Clients::GetSaveGame(tB.pClient) != nullptr);
    CHECK(Clients::GetSaveGameSize(tB.pClient) == tB.Save().size());
    if (pGame->eGameType == GAMETYPE_SINGLEPLAYER) {
        // The ladder callback is skipped for a single-player game.
        CHECK(gtCalls.nLadder == 0);
        return;
    }
    // One ladder update per client, in client-list order (the newest client first); the last is A.
    CHECK(gtCalls.nLadder == 2);
    CHECK(gtCalls.szLadderName == "l4saveA");
    CHECK(gtCalls.nLadderClass == 1u);
    CHECK(gtCalls.nLadderLevel == 1u);
    CHECK(gtCalls.nLadderExp == 0u);
}

TEST_CASE("loop4 server: the packet flush sends the vital stats and keeps the list when the send fails") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "l4flush1");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    REQUIRE(tPlayer.pClient->ConnectionState == 4);
    const int32_t nMax = D2Common::Stats::StatsEx::GetMaxLifeFromUnit(tPlayer.pUnit);
    const int32_t nHp = D2Common::Stats::StatsEx::GetUnitStat(tPlayer.pUnit, UNITSTAT_hitpoints, 0);
    REQUIRE(nMax > 0x200);
    // Half its life: the last life the client was told differs, so the update goes out.
    D2Common::Stats::StatsEx::SetUnitStat(tPlayer.pUnit, UNITSTAT_hitpoints, (nMax / 2) & ~0xff, 0);
    tPlayer.Drain();
    tPlayer.pClient->dwRoomTicker = 0x14;
    tPlayer.pClient->dwPacketsInList = 0;
    // sFlushClientPackets with status updates on (state 4): SendPlayerVitalStats forces the update at
    // dwRoomTicker >= 0x14 and zeroes the ticker when a packet went out. The client id is no
    // connection of the test server's QServer, so SendPacketToClient fails: the list is put back and
    // dwPacketsInList counts the failure (the client is dropped at 3).
    Server::FlushAllClientPackets(pGame, 0);
    CHECK(tPlayer.pClient->dwRoomTicker == 0);
    CHECK(tPlayer.pClient->dwPacketsInList == 1);
    const std::vector<uint8_t> aStream = tPlayer.Drain();
    // 0x95 (SendPlayerCommonStatChangeMedium, 13 bytes): 15 bits life, mana, stamina, then x, y.
    const std::vector<uint8_t> a95 = D2GamePlayersTest::FindFramedPacket(aStream, 0x95, 13);
    REQUIRE(a95.size() == 13);
    CHECK(Bits(a95, 8, 15) == (uint32_t)(((nMax / 2) & ~0xff) >> 8));
    CHECK(Bits(a95, 53, 16) == (uint32_t)D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit));
    CHECK(Bits(a95, 69, 16) == (uint32_t)D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit));
    // Nothing queued: the flush returns at once and counts nothing.
    Server::FlushAllClientPackets(pGame, 0);
    tPlayer.Drain();
    tPlayer.pClient->dwPacketsInList = 0;
    D2Common::Stats::StatsEx::SetUnitStat(tPlayer.pUnit, UNITSTAT_hitpoints, nHp, 0);
}

TEST_CASE("loop4 server: RemoveObject tells a client of a unit in its rooms, and RemoveObjects frees it") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "l4remove1");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pItem = d2game_items::GroundItem("hp1");
    REQUIRE(pItem != nullptr);
    const uint32_t nGuid = UnitGetId(pItem);
    tPlayer.Drain();
    // The item lies in the client's room or one adjacent: SendRemoveUnit, 0x0A, type, GUID (6 bytes).
    Server::RemoveObject(tPlayer.pClient, pItem);
    std::vector<uint8_t> a0a = D2GamePlayersTest::FindFramedPacket(tPlayer.Drain(), 0x0a, 6);
    REQUIRE(a0a.size() == 6);
    CHECK(a0a[1] == UNIT_ITEM);
    CHECK(D2GamePlayersTest::ReadU32(&a0a[2]) == nGuid);
    // A null unit is ignored.
    Server::RemoveObject(tPlayer.pClient, nullptr);
    CHECK(D2GamePlayersTest::FindFramedPacket(tPlayer.Drain(), 0x0a, 6).empty());
    // RemoveObjects runs RemoveObject for every client of the game, then FreeServerUnit (which leaves
    // the item's collision behind: out first, as FreeGround does).
    D2Common::Units::RemoveCollisionVector(pItem);
    D2Game::GAME::Server::RemoveObjects(pItem, tPlayer.pGame);
    a0a = D2GamePlayersTest::FindFramedPacket(tPlayer.Drain(), 0x0a, 6);
    REQUIRE(a0a.size() == 6);
    CHECK(D2GamePlayersTest::ReadU32(&a0a[2]) == nGuid);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, nGuid) == nullptr);
}

TEST_CASE("loop4 task: a third slot merges the tasks of two queues and loses none") {
    ENGINE_TEST_REQUIRE_DATA();
    REQUIRE(NoSlots());
    REQUIRE(Task::AllocTaskQueue() == 0u);
    D2TaskNodeStrc aTasks[12];
    memset(aTasks, 0, sizeof(aTasks));
    for (int i = 0; i < 6; i++) {
        REQUIRE(Task::EnqueueGameTask(&aTasks[i], 0, (uint32_t)(200 + i)) == 1);
        aTasks[i].dwTimestamp = (uint32_t)(10000 - 100 * i);
    }
    REQUIRE(Task::AllocTaskQueue() == 1u);
    for (int i = 6; i < 12; i++) {
        REQUIRE(Task::EnqueueGameTask(&aTasks[i], 0, (uint32_t)(200 + i)) == 1);
        aTasks[i].dwTimestamp = (uint32_t)(10050 - 100 * (i - 6));
    }
    // MoveTasksToSlotAndLinkSlot cuts part of both lists and merges it into the new slot: every task
    // ends on exactly one of the three lists, each still a consistent ring.
    REQUIRE(Task::AllocTaskQueue() == 2u);
    std::vector<uint32_t> aSeen;
    for (int nSlot = 0; nSlot < 3; nSlot++) {
        D2TaskQueueSlotStrc * pSlot = Task::gaTaskQueueHeadArray[nSlot];
        REQUIRE(pSlot != nullptr);
        D2LinkNodeStrc * pHead = &pSlot->sTaskList;
        for (D2LinkNodeStrc * p = pHead->pNext; p != pHead && aSeen.size() < 64; p = p->pNext) {
            CHECK(p->pNext->pPrev == p);
            aSeen.push_back(((D2TaskNodeStrc *)((char *)p - offsetof(D2TaskNodeStrc, sLink)))->dwUserData);
        }
    }
    std::sort(aSeen.begin(), aSeen.end());
    std::vector<uint32_t> aWant;
    for (uint32_t i = 0; i < 12; i++) {
        aWant.push_back(200 + i);
    }
    CHECK(aSeen == aWant);
    Task::FreeAllSlots();
    CHECK(NoSlots());
}
