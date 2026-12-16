// Redivivus' own code, not recovered from any Blizzard binary.
//
// Record and replay of a server game (Redivivus/Replay): a scripted single-player session in a
// game of its own (join, walk, run, attacks and a skill, an item dropped and picked up, a few
// hundred frames) is recorded to a log in the temp directory, then replayed in a fresh game from
// frame zero. The replay compares the whole state under SGAMEDATA and the outgoing packets each
// frame. A second replay changes one live field mid-way and checks the report names it, the
// resync restores it and the frames after it compare clean again.
//
// The packets go in where the engine tests feed the server (HandleIncomingPacketAfterClientCheck,
// the dispatcher ProcessClientMessage calls), through one 512-byte receive buffer that is never
// cleared, as HandleAnyIncomingPacket's is. Frames run as the server's game tick runs them
// (dwStatsTick 0x400, then ServerGameLoop), each client's dwTimeOut refreshed first as a packet
// from it would, and each frame is followed by the flush the server loop runs after it
// (Replay::Game::Flush). What the server sends from the frame's first packet through that flush
// (Replay::Game::Network) is the frame's outgoing packets.
#include "Redivivus/Replay/ReplayClock.h"
#include "Redivivus/Replay/ReplayGame.h"
#include "Redivivus/Replay/ReplayHost.h"
#include "Redivivus/Replay/ReplayMigrate.h"
#include "Redivivus/Replay/ReplaySchema.h"
#include "Redivivus/Replay/ReplaySchemaDesc.h"
#include "Redivivus/Replay/ReplaySession.h"
#include "Redivivus/Replay/ReplayState.h"
#include "Redivivus/Replay/ReplayTreeHost.h"
#include "Redivivus/Replay/ReplayUnwritten.h"
#include "Redivivus/Replay/recorder/redivivus_recorder.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Drlg/Path.h"
#include "Source/D2Common/Drlg/D2DrlgGridStrc.h"
#include "Source/D2Common/Drlg/RoomTile.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Seed.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/StaleRead.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/CCmd.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/SCmd.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Items/ItemMode.h"
#include "Source/D2Game/Player/Player.h"
#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Game/Player/PlayerSave.h"
#include "Source/D2Game/Unit/PlayerList.h"
#include "Source/D2Game/Unwritten.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Source/D2Net/D2Net.h"
#include "Source/D2Net/Src/Server.h"
#include "Source/Fog/Src/LogManager.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/engine_test.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {

namespace Clients = D2Game::GAME::Clients;
namespace Inv = D2Common::INVENTORY::Inventory;

// A client id no other case and no network connection uses; the recorded game's player leaves
// before the replay's joins with the same id.
constexpr uint32_t kClientId = 0x7e10;
constexpr int32_t kInitSeed = 0x5eed;
constexpr int kFrames = 320;

// The temp directory (TMPDIR, TEMP or TMP; /tmp), never the game's save folder.
std::string LogPath(const char * szName) {
    const char * szDir = nullptr;
    for (const char * szVar : {"TMPDIR", "TEMP", "TMP"}) {
        szDir = getenv(szVar);
        if (szDir && *szDir) {
            break;
        }
    }
#ifdef _WIN32
    const char * szSep = "\\";
#else
    const char * szSep = "/";
#endif
    std::string s = szDir && *szDir ? szDir : "/tmp";
    if (s.back() != szSep[0]) {
        s += szSep;
    }
    return s + "redivivus-replay-" + szName + "-" + std::to_string((unsigned)GetCurrentProcessId()) + ".log";
}

// The quest set a first joiner picks (as engine_test_main.cpp's shared game does).
void PickQuestSet(::SGAMEDATA * pGame) {
    pGame->pQuestControl->bPickedSet = 1;
    static const eD2QuestsInternal aHeads[] = {QUESTINT_DenOfEvil, QUESTINT_RadamentsLair, QUESTINT_TheGoldenBird,
                                               QUESTINT_TheFallenAngel, QUESTINT_SiegeOnHaggorath};
    for (eD2QuestsInternal nQuest : aHeads) {
        D2QuestDataStrc * pQuest = D2Game::Quests::QUESTS::GetQuestDataByQuestNoInternal(pGame, nQuest);
        if (pQuest && pQuest->fpSequenceFilter) {
            pQuest->fpSequenceFilter(pQuest);
        }
    }
}

// A new sorceress joined into pGame through the engine's join path (as TestPlayer joins the shared
// game), then moved to the Blood Moor.
struct Session {
    ::SGAMEDATA * pGame = nullptr;
    D2ClientStrc * pClient = nullptr;
    D2UnitStrc * pUnit = nullptr;
    std::unique_ptr<EngineTest::WildernessScope> pWild;
    uint8_t aReceive[Replay::kPacketBufferSize] = {};
    uint32_t nClientId = kClientId;

    // nId: the client's ID (single player's is 0, D2Net's default token).
    bool Join(const char * szGame, uint32_t nId = kClientId) {
        nClientId = nId;
        // A forced game seed (the -seed path of RollSeed): the game seed, and the monster region's
        // seed rolled from it while the game is made, would otherwise come from the clock, and the
        // two games would spawn different monsters before frame zero.
        D2Game::GAME::Server::SetForcedGameSeed((uint32_t)kInitSeed);
        pGame = EngineTest::CreateGame(szGame, 0, true, kInitSeed);
        D2Game::GAME::Server::SetForcedGameSeed((uint32_t)-1);
        if (!pGame) {
            return false;
        }
        PickQuestSet(pGame);
        char szChar[16] = "Replayer";
        char szAccount[16] = "test";
        pClient = Clients::CreateClient(pGame, nClientId, 1, szChar, szAccount, 0, 0, 0, 0);
        if (!pClient) {
            return false;
        }
        Clients::SetFileFlags(pClient, 0x20);
        Clients::SetAct(pClient, 0);
        if (Clients::LoadCharacterAndSendGameData(pClient, pGame, 0, nullptr, 0, 0)) {
            return false;
        }
        D2Game::GAME::Server::LoadActAndSetState2(pGame, pClient);
        pUnit = Clients::ClientGetControlUnit(pClient, 1);
        Clients::PlacePlayerInRoom(pClient, pUnit, pGame, nullptr, 0, 0);
        Clients::SetConnectionState(pClient, 3);
        Clients::UpdateSingleClient(pGame, pClient);
        D2Game::GAME::SCmd::SendStateCommand(pClient, 4);
        Clients::SetConnectionState(pClient, 4);
        D2Game::ITEMS::ItemMode::RecalcAndRefreshInventory(pGame, pUnit, 0, 1);
        D2Game::GAME::Server::BroadcastPlayerJoin(pGame, pClient);
        D2Game::UNIT::PlayerList::PartyBroadcastPlayerToAllUnits(pGame, pUnit);
        pWild.reset(new EngineTest::WildernessScope(pGame, pUnit, 2));
        if (!pWild->Ok()) {
            return false;
        }
        // Ten frames to settle: the rooms around the player come up and populate.
        for (int i = 0; i < 10; i++) {
            Frame();
        }
        Drain();
        return true;
    }

    // The player leaves and the game is closed: each holds one of the engine's game slots
    // (RD_ENGINE_MAX_GAMES) and one of Fog's eight pool systems while it lives.
    bool Leave() {
        if (!pClient) {
            const bool bClosed = !pGame || EngineTest::CloseGame(pGame);
            pGame = nullptr;
            return bClosed;
        }
        // Not back to town: the frames freed the town rooms the scope would move the player back to
        // (FreeIdleRooms), and the game is never used again. The scope is let go undestroyed.
        (void)pWild.release();
        Drain();
        D2GamePlayersTest::ClearUnitCollision(pUnit);
        Clients::CleanUpClient(pGame, nClientId, 0);
        pClient = nullptr;
        const bool bClosed = EngineTest::CloseGame(pGame);
        pGame = nullptr;
        return bClosed;
    }

    void Frame() {
        // A read on the game's behalf: captured like the game's own (ReplayClock.h).
        const uint32_t nNow = Replay::Clock::TickCount();
        for (D2ClientStrc * p = pGame->pClient; p; p = p->pNext) {
            p->dwTimeOut = nNow;
        }
        pGame->dwStatsTick = 0x400;
        D2Game::GAME::Server::ServerGameLoop(pGame);
    }

    // The packet as the receive path leaves it: copied over the front of the buffer, the rest kept.
    // A recorder logs it before the server handles it, as the replay feeds it: the shared globals
    // logged with it are the ones the handler starts from, not the ones it leaves.
    // pRecorder (TreeRecorder, DllRecorder): logs the packet before the server handles it.
    template <class R = void>
    void Feed(const uint8_t * p, uint32_t n, R * pRecorder = nullptr) {
        memcpy(aReceive, p, n);
        if constexpr (!std::is_void<R>::value) {
            if (pRecorder) {
                pRecorder->Packet(aReceive, n);
            }
        }
        D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(pGame, pUnit, (char *)aReceive, n);
    }

    // The flush after the frame, and what was sent since the frame's first packet.
    std::vector<Replay::PacketOut> Flush(Replay::Game::Network & tNet) {
        Replay::Game::Flush(pGame);
        return tNet.Take();
    }

    std::vector<uint8_t> Drain() {
        std::vector<uint8_t> aBytes;
        D2PacketListStrc * pList = pClient->pDispatchList;
        while (pList) {
            D2PacketListStrc * pNext = pList->pNext;
            aBytes.insert(aBytes.end(), (const uint8_t *)pList->pBytes, (const uint8_t *)pList->pBytes + pList->nSize);
            pList->nSize = 0;
            pList->pNext = pClient->pEmpty;
            pClient->pEmpty = pList;
            pList = pNext;
        }
        pClient->pDispatchList = nullptr;
        pClient->pPacketList = nullptr;
        return aBytes;
    }

    int32_t X() const { return pWild->X(); }
    int32_t Y() const { return pWild->Y(); }
};

struct Pkt {
    std::vector<uint8_t> a;
    explicit Pkt(uint8_t nOpcode) { a.push_back(nOpcode); }
    Pkt & U16(uint32_t n) { a.push_back((uint8_t)n); a.push_back((uint8_t)(n >> 8)); return *this; }
    Pkt & U32(uint32_t n) { for (int i = 0; i < 4; i++) a.push_back((uint8_t)(n >> (8 * i))); return *this; }
};

// The script: which packets go in before which frame (frames counted from frame zero).
std::vector<std::pair<int, Pkt>> Script(const Session & s, D2UnitStrc ** ppItem) {
    std::vector<std::pair<int, Pkt>> a;
    const uint32_t x = (uint32_t)s.X(), y = (uint32_t)s.Y();
    a.push_back({5, Pkt(0x01).U16(x + 6).U16(y)});         // walk
    a.push_back({40, Pkt(0x03).U16(x + 6).U16(y + 6)});    // run
    a.push_back({70, Pkt(0x05).U16(x + 9).U16(y + 6)});    // left skill (attack) on a location
    a.push_back({90, Pkt(0x05).U16(x + 9).U16(y + 7)});
    a.push_back({110, Pkt(0x0c).U16(x + 10).U16(y + 6)});  // right skill on a location
    a.push_back({130, Pkt(0x03).U16(x).U16(y)});           // run back
    // An item lifted from the grid to the cursor, dropped, and picked up again.
    D2UnitStrc * pItem = nullptr;
    // The identify scroll every new character carries in its grid (msg_items_test.cpp lifts it the same way).
    uint32_t nIsc = 0x20202020;
    memcpy(&nIsc, "isc", 3);
    for (D2UnitStrc * p = Inv::GetFirstItem(s.pUnit->pInventory); p; p = Inv::GetNextItem(p)) {
        if (D2Common::ITEMS::Items::GetItemsTxtCode(p) == nIsc) {
            pItem = p;
        }
    }
    *ppItem = pItem;
    if (pItem) {
        const uint32_t nGuid = UnitGetId(pItem);
        a.push_back({170, Pkt(0x19).U32(nGuid)});
        a.push_back({175, Pkt(0x17).U32(nGuid)});
        a.push_back({200, Pkt(0x16).U32(UNIT_ITEM).U32(nGuid).U32(0)});  // to the inventory, not the cursor
    }
    a.push_back({240, Pkt(0x01).U16(x + 3).U16(y + 3)});
    return a;
}

std::vector<std::pair<std::string, std::string>> Config() {
    return {
        {"game_version", "1.14d"},
        {"recording_build", std::string("redivivus engine test ") + __DATE__ + " " + __TIME__},
        {"target", sizeof(void *) == 8 ? "64-bit" : "32-bit"},
        {"clock_captured", Replay::Clock::Available() ? "yes" : "no"},
        {"seed", std::to_string(kInitSeed)},
        {"nosave", "1"},
        {"act", "1"},
        {"frame_rate", "25"},
        {"expansion", "1"},
        {"players", "1"},
        {"tables", "MPQ txt (engine test server)"},
        {Replay::Game::kCallbackTableKey, Replay::Game::CallbackTableSlots()},
        {Replay::Game::kFrameTimeKey, Replay::Game::FrameTime()},
    };
}

// What the recorded session did, read from the game as it ran (so a replay of a session that did
// nothing cannot pass for one).
struct SessionTrace {
    int32_t nStartX = 0, nStartY = 0;
    int32_t nMovedX = 0, nMovedY = 0;   // after the walk and the run
    bool bItem = false;
    bool bItemOnFloor = false;          // after the drop
    bool bItemCarried = false;          // after the pick-up
    uint32_t nMonsters = 0;             // in the unit hash table at the end
    size_t nObjects = 0;                // objects in the last snapshot
    uint64_t nOutBytes = 0;             // bytes the server sent the client
    uint32_t nVitalFrames = 0;          // frames whose flush sent the vital stats (0x95)
    uint32_t nUnknownFunctions = 0;     // code pointers in frame zero with no 1.14d address
    bool bClosed = false;
};

uint32_t CountUnits(const ::SGAMEDATA * pGame, int nRow) {
    uint32_t n = 0;
    for (D2UnitStrc * p : pGame->pUnitList[nRow]) {
        for (; p; p = p->pListNext) {
            n++;
        }
    }
    return n;
}

// The recorder of this tree, as Record drives it.
struct TreeRecorder {
    Replay::Recorder r;
    bool Open(const std::string & sPath) { return r.Open(sPath, Config()); }
    void FrameZero(const ::SGAMEDATA * pGame) { r.FrameZero(pGame, (uint32_t)pGame->dwGameFrame, Replay::Game::SharedGlobals()); }
    void BeginFrame(const ::SGAMEDATA * pGame) { r.BeginFrame((uint32_t)pGame->dwGameFrame); }
    void Packet(const uint8_t * p, uint32_t n) { r.Packet(kClientId, p, n); }
    void Outgoing(const std::vector<Replay::PacketOut> & a) {
        for (const Replay::PacketOut & p : a) {
            r.Outgoing(p.nClientId, p.aBytes);
        }
    }
    void EndFrame(const ::SGAMEDATA * pGame) {
        r.EndFrame(pGame, (uint32_t)pGame->dwGameFrame);
        r.TurnEnd();
    }
    uint32_t UnknownFunctions() const { return r.Last().tStats.nUnknownFunctions; }
    size_t Objects() const { return r.Last().aObjects.size(); }
    void End(uint32_t * pnFrames, uint64_t * pnBytes) {
        r.End();
        *pnFrames = r.Frames();
        *pnBytes = r.LogBytes();
    }
};

// Records the session; returns the path, or empty.
template <class R = TreeRecorder>
std::string Record(uint32_t * pnFrames, uint64_t * pnBytes, SessionTrace * pTrace, const char * szName = "session") {
    const std::string sPath = LogPath(szName);
    R r;
    if (!r.Open(sPath)) {
        return std::string();
    }
    Session s;
    if (!s.Join("replay-rec")) {
        r.End(pnFrames, pnBytes);
        return std::string();
    }
    r.FrameZero(s.pGame);
    pTrace->nUnknownFunctions = r.UnknownFunctions();
    D2UnitStrc * pItem = nullptr;
    const auto aScript = Script(s, &pItem);
    pTrace->bItem = pItem != nullptr;
    pTrace->nStartX = s.X();
    pTrace->nStartY = s.Y();
    size_t nNext = 0;
    for (int f = 0; f < kFrames; f++) {
        Replay::Game::Network tNet;
        r.BeginFrame(s.pGame);
        while (nNext < aScript.size() && aScript[nNext].first == f) {
            const std::vector<uint8_t> & a = aScript[nNext].second.a;
            s.Feed(a.data(), (uint32_t)a.size(), &r);
            nNext++;
        }
        s.Frame();
        const std::vector<Replay::PacketOut> aOut = s.Flush(tNet);
        std::vector<uint8_t> aStream;
        for (const Replay::PacketOut & p : aOut) {
            aStream.insert(aStream.end(), p.aBytes.begin(), p.aBytes.end());
        }
        pTrace->nOutBytes += aStream.size();
        pTrace->nVitalFrames += !D2GamePlayersTest::FindFramedPacket(aStream, 0x95, 13).empty();
        r.Outgoing(aOut);
        r.EndFrame(s.pGame);
        if (f == 69) {
            pTrace->nMovedX = s.X();
            pTrace->nMovedY = s.Y();
        } else if (f == 195 && pItem) {
            pTrace->bItemOnFloor = D2Common::Units::UnitGetRoom(pItem) != nullptr;
        } else if (f == kFrames - 1 && pItem) {
            for (D2UnitStrc * p = Inv::GetFirstItem(s.pUnit->pInventory); p; p = Inv::GetNextItem(p)) {
                pTrace->bItemCarried |= p == pItem && D2Common::Units::UnitGetRoom(pItem) == nullptr;
            }
        }
    }
    pTrace->nMonsters = CountUnits(s.pGame, UNIT_MONSTER);
    pTrace->nObjects = r.Objects();
    r.End(pnFrames, pnBytes);
    pTrace->bClosed = s.Leave();
    return sPath;
}

struct ReplayRun {
    uint32_t nFrames = 0;
    uint32_t nGreen = 0;
    std::string sFirstReport;
    std::vector<Replay::FrameResult> aResults;
    Replay::FrameResult tFrameZero;     // the restored game against the recording: must be equal
    std::string sRestore;               // the restore's report
    uint32_t nPlayerGuid = 0;
    uint32_t nPerturbFrame = 0;
    uint32_t nSharedSet = 0;            // shared globals the log set to another value than they held
    uint32_t nOutsideApplied = 0;       // outside writes written into the replay's game
    bool bClosed = false;
};

// The replay's game, from the log alone: the host's game record (a name, a token, a pool and a
// slot in the server, via rd_game_create), emptied of everything the engine put in it, then built
// from frame zero. No join, no act load, no character load.
bool Restore(Replay::Player & p, const char * szGame, Session & s, std::string * psReport) {
    s.pGame = EngineTest::CreateGame(szGame, 0, true, 1);
    if (!s.pGame) {
        *psReport = "the host could not make a game record";
        return false;
    }
    Replay::Game::EmptyForRestore(s.pGame);
    const Replay::Game::RestoreReport r = Replay::Game::RestoreFrameZero(p, s.pGame);
    *psReport = r.Text();
    if (getenv("REPLAY_VERBOSE")) {
        fprintf(stderr, "%s", psReport->c_str());
        const Replay::Schema & S = Replay::GeneratedSchema();
        const std::vector<Replay::Object> & a = p.ExpectedObjects();
        auto Name = [&](uint16_t n) { return n == Replay::kBytesRecord ? "bytes" : S.pRecords[n].szName; };
        std::map<std::string, uint32_t> tCount;
        for (const Replay::Object & o : a) {
            tCount[Name(o.nRecord)]++;
        }
        for (const auto & kv : tCount) {
            fprintf(stderr, "objects: %s %u\n", kv.first.c_str(), kv.second);
        }
        for (size_t i = 0; i < a.size(); i++) {
            if (a[i].nParent != Replay::kNoParent) {
                fprintf(stderr, "inside: #%zu %s x%u in #%u %s x%u (cap %u) at +%u\n", i, Name(a[i].nRecord), a[i].nCount, a[i].nParent,
                    Name(a[a[i].nParent].nRecord), a[a[i].nParent].nCount, a[a[i].nParent].nCapacity, a[i].nParentOffset);
            }
        }
    }
    if (!r.bOk) {
        return false;
    }
    p.RestoreShared(Replay::Game::FrameGlobals());
    s.pClient = s.pGame->pClient;
    if (!s.pClient || s.pClient->nClientNo != kClientId) {
        *psReport += "restore: no client " + std::to_string(kClientId);
        return false;
    }
    s.pUnit = Clients::ClientGetControlUnit(s.pClient, 1);
    return s.pUnit != nullptr;
}

// Replays the log in a game restored from it. pfnPerturb, when given, changes the live state after
// frame nPerturbAt ran and before it is compared.
// bOutside false leaves the log's outside writes out (a replay that does not apply them).
ReplayRun Play(const std::string & sPath, const char * szGame, int nPerturbAt, void (*pfnPerturb)(Session &), bool bOutside = true) {
    ReplayRun out;
    Replay::Player p;
    std::string sError;
    REQUIRE_MESSAGE(p.Open(sPath, &sError), sError);
    // The callback table the recording ran with is the one the replay runs with.
    REQUIRE(p.Header().Get(Replay::Game::kCallbackTableKey) == Replay::Game::CallbackTableSlots());
    Session s;
    const bool bRestored = Restore(p, szGame, s, &out.sRestore);
    REQUIRE_MESSAGE(bRestored, out.sRestore);
    out.nPlayerGuid = UnitGetId(s.pUnit);
    out.tFrameZero = p.FrameZero(s.pGame, false);
    if (getenv("REPLAY_VERBOSE")) {
        fprintf(stderr, "frame zero after the restore: %u fields differ\n%s", out.tFrameZero.tState.nFields, out.tFrameZero.Report(40).c_str());
    }
    const std::vector<Replay::SharedGlobal> aShared = Replay::Game::FrameGlobals();
    Replay::FrameInputs in;
    int f = 0;
    while (p.NextFrame(&in)) {
        Replay::Game::Network tNet;
        out.nSharedSet += Replay::Player::SetShared(in.aShared, aShared);
        out.nOutsideApplied += bOutside ? p.ApplyOutside(in.aOutside) : 0;
        for (const Replay::PacketIn & pk : in.aPackets) {
            REQUIRE(pk.nClientId == kClientId);
            out.nSharedSet += Replay::Player::SetShared(pk.aShared, aShared);
            out.nOutsideApplied += bOutside ? p.ApplyOutside(pk.aOutside) : 0;
            memcpy(s.aReceive, pk.aBuffer, sizeof(s.aReceive));
            D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(s.pGame, s.pUnit, (char *)s.aReceive, pk.nSize);
        }
        out.nOutsideApplied += bOutside ? p.ApplyOutside(in.aOutsideLast) : 0;
        s.Frame();
        const std::vector<Replay::PacketOut> aOut = s.Flush(tNet);
        if (f == nPerturbAt && pfnPerturb) {
            pfnPerturb(s);
            out.nPerturbFrame = in.nGameFrame;
        }
        Replay::FrameResult r = p.EndFrame(s.pGame, aOut, true);
        if (r.Green()) {
            out.nGreen++;
        } else if (out.sFirstReport.empty()) {
            out.sFirstReport = r.Report(20);
        }
        out.aResults.push_back(std::move(r));
        out.nFrames++;
        f++;
    }
    out.bClosed = s.Leave();
    return out;
}

constexpr uint32_t kPerturbValue = 0x5a5a5a5au;

// The fields the clock feeds each frame, by their last name: SGAMEDATA.dwTickCount and
// dwCycleCount/dwCycleLastSecond (ServerGameLoop from GetTickCount), dwLastActivityTime
// (GetHighResolutionTime), D2ClientStrc.dwTimeOut (the harness, GetTickCount), and
// D2UnitDataPlayerStrc.dwPosHistoryTick (GetTickCount on a move).
bool ClockFed(const std::string & sPath) {
    static const char * const aNames[] = {"dwTickCount", "dwCycleCount", "dwCycleLastSecond", "dwLastActivityTime", "dwTimeOut",
                                          "dwPosHistoryTick"};
    const size_t k = sPath.find_last_of(">.");
    const std::string sName = k == std::string::npos ? sPath : sPath.substr(k + 1);
    for (const char * sz : aNames) {
        if (sName == sz) {
            return true;
        }
    }
    return false;
}

// A frame's mismatches but the clock-fed ones.
std::vector<Replay::Mismatch> Others(const Replay::FrameResult & r) {
    std::vector<Replay::Mismatch> a;
    for (const Replay::Mismatch & m : r.tState.aMismatches) {
        if (!ClockFed(m.sPath)) {
            a.push_back(m);
        }
    }
    return a;
}

void PerturbPlayer(Session & s) {
    // Restored before the next frame reads it, so nothing after this frame changes.
    s.pUnit->eUnitFlagsEx = (eD2UnitFlagsEx)((uint32_t)s.pUnit->eUnitFlagsEx ^ kPerturbValue);
}

// What a replay case changes outside its own games, given back when the case ends, so the cases
// after it run as they would without it, in any order:
//   - the shared globals (Replay::Game::SharedGlobals): the log sets the counters and the timer
//     base before each frame and packet, and the case's games advance the game-token counter
//     (QServerNextToken). With that counter left on, the next game made takes the second token
//     slot while the first stays empty, and QServerGetFirstActiveGame, which reads the first
//     slot only, finds no game. The token slots themselves are left as they are: a game frees
//     its slot when it closes, and a game a failed case left open keeps it.
//   - the send hook (Replay::Game::Network) and the clock capture (Replay::Clock), each released
//     by its owner, released here too when a failed check ends the case first.
struct ReplayIsolation {
    ReplayIsolation() : m_pfnSend(D2Net::Game::Server::gpfnSendPacketHook) {
        for (const Replay::SharedGlobal & g : Replay::Game::SharedGlobals()) {
            if (g.sName != "gaQServerGameTokens") {
                m_aSaved.emplace_back(g, std::vector<uint8_t>((const uint8_t *)g.pAddr, (const uint8_t *)g.pAddr + g.nSize));
            }
        }
    }
    ~ReplayIsolation() {
        Replay::Clock::Stop();
        D2Game::gpfnUnwrittenHook = nullptr;
        D2Net::Game::Server::gpfnSendPacketHook = m_pfnSend;
        for (const auto & t : m_aSaved) {
            memcpy(t.first.pAddr, t.second.data(), t.first.nSize);
        }
    }
    D2Net::Game::Server::SendPacketHook m_pfnSend;
    std::vector<std::pair<Replay::SharedGlobal, std::vector<uint8_t>>> m_aSaved;
};

}  // namespace

TEST_CASE_FIXTURE(ReplayIsolation, "replay: the serializer's layout agrees with 1.14d") {
    const Replay::Schema & S = Replay::GeneratedSchema();
    REQUIRE(S.nRoot >= 0);
    const Replay::RecordDesc & G = S.pRecords[S.nRoot];
    CHECK(std::string(G.szName) == "SGAMEDATA");
    auto Off = [&](const Replay::RecordDesc & R, const char * szField) -> int64_t {
        for (uint32_t i = 0; i < R.nFields; i++) {
            if (strcmp(R.pFields[i].szName, szField) == 0) {
                return R.pFields[i].nOffset;
            }
        }
        return -1;
    };
    // Every field the descriptors name sits where the compiler puts it (self-consistency).
    CHECK(Off(G, "dwGameFrame") == (int64_t)offsetof(::SGAMEDATA, dwGameFrame));
    CHECK(Off(G, "pUnitList") == (int64_t)offsetof(::SGAMEDATA, pUnitList));
    CHECK(G.nSize == sizeof(::SGAMEDATA));
#if defined(_WIN32) && defined(__i386__)
    // 1.14d: sizeof(SGAMEDATA) 0x1DF4; ServerGameLoop's callee 0052d310 reads dwGameFrame at
    // [EDI+0xa8]; the unit hash table starts at 0x1120 (ganUnitHashTableBaseOffsets - 0x1120 in
    // FindUnit); pAct at 0xBC, pClient at 0x88 (SGAMEDATA.h, offsets checked against the asm).
    CHECK(G.nSize == 0x1DF4);
    CHECK(Off(G, "dwGameFrame") == 0xA8);
    CHECK(Off(G, "pUnitList") == 0x1120);
    CHECK(Off(G, "pAct") == 0xBC);
    CHECK(Off(G, "pClient") == 0x88);
    for (uint32_t i = 0; i < S.nRecords; i++) {
        if (strcmp(S.pRecords[i].szName, "D2UnitStrc") == 0) {
            CHECK(S.pRecords[i].nSize == 0xF4);
        }
    }
#endif
}

// The i686 layout the schema carries for reading a 32-bit log on another width (ReplayWidth.h):
// the 1.14d offsets on every build, and on a 32-bit build the very layout the build itself has.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: the schema's i686 layout is the 1.14d layout") {
    const Replay::Schema & S = Replay::GeneratedSchema();
    REQUIRE(S.nRoot >= 0);
    const Replay::RecordDesc & G = S.pRecords[S.nRoot];
    REQUIRE(G.pFields32 != nullptr);
    auto Off32 = [&](const Replay::RecordDesc & R, const char * szField) -> int64_t {
        for (uint32_t i = 0; i < R.nFields; i++) {
            if (strcmp(R.pFields[i].szName, szField) == 0) {
                return R.pFields32[i].nOffset;
            }
        }
        return -1;
    };
    // The anchors of the serializer case above, read from the i686 layout on any build.
    CHECK(G.nSize32 == 0x1DF4);
    CHECK(Off32(G, "dwGameFrame") == 0xA8);
    CHECK(Off32(G, "pUnitList") == 0x1120);
    CHECK(Off32(G, "pAct") == 0xBC);
    CHECK(Off32(G, "pClient") == 0x88);
    for (uint32_t i = 0; i < S.nRecords; i++) {
        if (strcmp(S.pRecords[i].szName, "D2UnitStrc") == 0) {
            CHECK(S.pRecords[i].nSize32 == 0xF4);
        }
    }
#if defined(__i386__)
    uint32_t nDiffer = 0;
    std::string sFirst;
    for (uint32_t r = 0; r < S.nRecords; r++) {
        const Replay::RecordDesc & R = S.pRecords[r];
        if (R.nSize32 != R.nSize && sFirst.empty()) {
            sFirst = std::string(R.szName) + " size";
        }
        nDiffer += R.nSize32 != R.nSize;
        for (uint32_t i = 0; i < R.nFields; i++) {
            const Replay::FieldDesc & f = R.pFields[i];
            const Replay::FieldLayout32 & l = R.pFields32[i];
            const bool bSame = l.nOffset == f.nOffset && l.nElemSize == f.nElemSize && l.nTargetElemSize == f.nTargetElemSize;
            if (!bSame && sFirst.empty()) {
                sFirst = std::string(R.szName) + "." + f.szName;
            }
            nDiffer += !bSame;
        }
    }
    for (uint32_t t = 0; t < S.nTxt; t++) {
        nDiffer += S.pTxt[t].nRowSize32 != S.pTxt[t].nRowSize;
    }
    CHECK_MESSAGE(nDiffer == 0, "first: " << sFirst);
#endif
}

// One recorded game and one replay game, each closed when done (the engine holds
// RD_ENGINE_MAX_GAMES (7) games and Fog eight pool systems; the other cases keep theirs). The replay changes one field after frame kAt ran; every other frame must
// compare clean.
// The host environment the replay cases run with: this tree's, given back when the case ends.
struct TreeHostScope {
    TreeHostScope() : tPrev(Replay::Host()) { Replay::SetHost(Replay::TreeHost()); }
    ~TreeHostScope() { Replay::SetHost(tPrev); }
    Replay::HostEnv tPrev;
};

// A function ID is the function's 1.14d Game.exe address: both ways through the generated table.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: function IDs are 1.14d addresses") {
    TreeHostScope tHost;
    uint32_t n = 0;
    const Replay::FunctionName * a = Replay::Functions(&n);
    REQUIRE(n > 0);
    uint32_t nRoundTrip = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (i) {
            CHECK(a[i - 1].nAddress < a[i].nAddress);
        }
        const void * p = Replay::TreeFunctionAt(a[i].nAddress);
        REQUIRE(p != nullptr);
        nRoundTrip += Replay::FunctionId(p) == a[i].nAddress;
        CHECK(Replay::FunctionNameAt(a[i].nAddress) == a[i].szName);
    }
    CHECK(nRoundTrip == n);
    // A function outside the table (not game code) has no ID.
    CHECK(Replay::FunctionId((const void *)&Replay::FunctionNameAt) == 0);
    CHECK(Replay::FunctionNameAt(0) == nullptr);
}

TEST_CASE_FIXTURE(ReplayIsolation, "replay: a recorded session replays clean, and a changed field is reported and restored") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    uint32_t nFrames = 0;
    uint64_t nBytes = 0;
    SessionTrace t;
    const std::string sLog = Record(&nFrames, &nBytes, &t);
    REQUIRE_MESSAGE(!sLog.empty(), "the session could not be recorded");
    MESSAGE("replay: recorded " << nFrames << " frames, " << nBytes << " bytes, " << t.nObjects << " objects in the last frame, "
                                << t.nMonsters << " monsters, to " << sLog);
    REQUIRE(nFrames == (uint32_t)kFrames);
    // The session did what the script asked.
    CHECK((t.nMovedX != t.nStartX || t.nMovedY != t.nStartY));
    REQUIRE(t.bItem);
    CHECK(t.bItemOnFloor);
    CHECK(t.bItemCarried);
    CHECK(t.nMonsters > 0);
    CHECK(t.bClosed);
    // The flush after each frame sent the player's vital stats (SendPlayerVitalStats, queued in
    // the flush itself): those frames are logged and compared with them.
    MESSAGE("replay: " << t.nVitalFrames << " frames sent the vital stats in their flush");
    CHECK(t.nVitalFrames > 0);
    // Every code pointer of frame zero has its 1.14d address in the function table.
    CHECK(t.nUnknownFunctions == 0);
    {
        // This schema's walk over the log's object graph numbers the objects as the recorder's walk
        // did (ReplayMigrate.h): a log of this schema, walked again, comes out byte for byte.
        Replay::LogHeader h;
        std::vector<Replay::LogRecord> aRecords;
        std::string sError;
        REQUIRE_MESSAGE(Replay::ReadLog(sLog, &h, &aRecords, &sError), sError);
        CHECK(!h.sSchemaDesc.empty());
        const std::vector<Replay::LogRecord> aBefore = aRecords;
        Replay::SchemaDesc d;
        REQUIRE_MESSAGE(Replay::LogSchemaDesc(h, &d, &sError), sError);
        Replay::AbsentFields tAbsent;
        Replay::MigrateStats st;
        REQUIRE_MESSAGE(Replay::Migrate(d, Replay::GeneratedSchema(), aRecords, &tAbsent, &st, &sError, true), sError);
        CHECK(st.bRenumbered);
        CHECK(st.nFieldsAbsent == 0);
        CHECK(st.aNotes.empty());
        size_t nSame = 0, nFirst = aRecords.size();
        for (size_t i = 0; i < aRecords.size(); i++) {
            if (aRecords[i].aPayload == aBefore[i].aPayload) {
                nSame++;
            } else if (nFirst == aRecords.size()) {
                nFirst = i;
            }
        }
        CHECK_MESSAGE(nSame == aRecords.size(), "record " << nFirst << " of " << aRecords.size() << " differs after the walk");
    }
    constexpr int kAt = 150;
    ReplayRun r = Play(sLog, "replay-play", kAt, PerturbPlayer);
    MESSAGE(r.sRestore);
    // The restored game is the recorded one: every object, every field, every pointer.
    CHECK_MESSAGE(r.tFrameZero.tState.nFields == 0, r.tFrameZero.Report(20));
    CHECK_MESSAGE(!r.tFrameZero.tState.bShape, r.tFrameZero.Report(20));
    MESSAGE("replay: the log set " << r.nSharedSet << " shared globals to another value than the restored game held");
    REQUIRE(r.aResults.size() == (size_t)kFrames);
    // Without the clock capture (a Windows build: ReplayClock.h) the frames read the live clock, and
    // the fields it feeds differ every frame; those are left out there, and only there.
    const bool bClock = Replay::Clock::Available();
    if (!bClock) {
        MESSAGE("replay: no clock capture in this build; the clock-fed fields are not compared");
    }
    uint32_t nClean = 0;
    std::string sFirst;
    for (size_t i = 0; i < r.aResults.size(); i++) {
        if (i == (size_t)kAt) {
            continue;
        }
        const Replay::FrameResult & x = r.aResults[i];
        const bool bClean = bClock ? x.Green() : (x.tState.nFields == x.tState.aMismatches.size() && !x.tState.bShape && !x.nPacketMismatches && Others(x).empty());
        if (bClean) {
            nClean++;
        } else if (sFirst.empty()) {
            sFirst = x.Report(20);
        }
    }
    CHECK_MESSAGE(nClean == (uint32_t)kFrames - 1, sFirst);
    // The changed frame: one field, named by its path, restored.
    const Replay::FrameResult & tHit = r.aResults[(size_t)kAt];
    CHECK(r.bClosed);
    CHECK_FALSE(tHit.tState.bShape);
    const std::vector<Replay::Mismatch> aHit = bClock ? tHit.tState.aMismatches : Others(tHit);
    if (bClock) {
        CHECK(tHit.tState.nFields == 1);
        CHECK(tHit.tState.nRestored == 1);
    } else {
        CHECK(tHit.tState.nRestored == tHit.tState.nFields);
    }
    REQUIRE(aHit.size() == 1);
    const Replay::Mismatch & m = aHit[0];
    // The player is the only unit of row 0 (players) of the unit hash table, in slot GUID & 0x7f
    // (FindUnit at SUnit.cpp: pUnitList[(base - 0x1120) / 0x200][nUnitGUID & 0x7f]).
    const std::string sSlot = "pGame->pUnitList[0][" + std::to_string(r.nPlayerGuid & 0x7f) + "]->eUnitFlagsEx";
    CHECK_MESSAGE(m.sPath == sSlot, m.sPath);
    const std::string sReport = tHit.Report(50);
    CHECK_MESSAGE(sReport.find("frame " + std::to_string(tHit.nGameFrame) + ": mismatch: " + sSlot) != std::string::npos, sReport);
    if (bClock) {
        CHECK_MESSAGE(sReport.find("frame " + std::to_string(tHit.nGameFrame) + ": mismatch: " + sSlot) == 0, sReport);
    }
    CHECK(tHit.nGameFrame == r.nPerturbFrame);
    // REPLAY_KEEP_LOG keeps it for a look with Redivivus/tools/replay-gen/replay-dump.ts.
    if (!getenv("REPLAY_KEEP_LOG")) {
        remove(sLog.c_str());
    }
}

TEST_CASE_FIXTURE(ReplayIsolation, "replay: a game restored from a log runs on with live input, and saves") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    uint32_t nFrames = 0;
    uint64_t nBytes = 0;
    SessionTrace t;
    const std::string sLog = Record(&nFrames, &nBytes, &t);
    REQUIRE_MESSAGE(!sLog.empty(), "the session could not be recorded");
    REQUIRE(t.bClosed);
    MESSAGE("replay: the recorded session sent " << t.nOutBytes << " bytes");
    Replay::Player p;
    std::string sError;
    REQUIRE_MESSAGE(p.Open(sLog, &sError), sError);
    Session s;
    std::string sReport;
    const bool bRestored = Restore(p, "replay-live", s, &sReport);
    REQUIRE_MESSAGE(bRestored, sReport);
    const uint32_t nFrame0 = (uint32_t)s.pGame->dwGameFrame;
    // Live from here: the real clock, packets made now (not from the log), the frames the engine runs.
    POINT tAt = {0, 0};
    D2Common::Units::GetCoords(s.pUnit, &tAt);
    const int32_t nX = tAt.x, nY = tAt.y;
    constexpr int kLive = 200;
    const auto aLive = std::vector<std::pair<int, Pkt>>{
        {5, Pkt(0x03).U16((uint32_t)nX + 8).U16((uint32_t)nY)},
        {60, Pkt(0x05).U16((uint32_t)nX + 10).U16((uint32_t)nY + 2)},
        {100, Pkt(0x01).U16((uint32_t)nX).U16((uint32_t)nY + 6)},
        {150, Pkt(0x03).U16((uint32_t)nX).U16((uint32_t)nY)},
    };
    size_t nNext = 0;
    uint32_t nOutBytes = 0;
    POINT tMoved = {0, 0};
    for (int f = 0; f < kLive; f++) {
        while (nNext < aLive.size() && aLive[nNext].first == f) {
            s.Feed(aLive[nNext].second.a.data(), (uint32_t)aLive[nNext].second.a.size());
            nNext++;
        }
        s.Frame();
        nOutBytes += (uint32_t)s.Drain().size();
        if (f == 99) {
            D2Common::Units::GetCoords(s.pUnit, &tMoved);
        }
    }
    CHECK((uint32_t)s.pGame->dwGameFrame == nFrame0 + kLive);
    POINT tEnd = {0, 0};
    D2Common::Units::GetCoords(s.pUnit, &tEnd);
    // The run and the attack moved the restored player; the walk and the run back bring it home.
    MESSAGE("replay: the restored player at " << nX << "," << nY << ", " << tMoved.x << "," << tMoved.y << " after the run, "
                                              << tEnd.x << "," << tEnd.y << " at the end");
    CHECK((tMoved.x != nX || tMoved.y != nY));
    // A save of the restored character: the open-game path serializes it into the client's save
    // buffer (sSaveToBuffer), which writes no file.
    const eD2HostGameType eType = s.pGame->nGameType;
    s.pGame->nGameType = SGAMETYPE_OBNET_HOST;
    char szName[16] = "Replayer";
    CHECK(D2Game::PLAYER::PlayerSave::SaveGameAllGameTypes(s.pGame, s.pUnit, szName, 0) == 1);
    s.pGame->nGameType = eType;
    const uint32_t nSave = Clients::GetSaveGameSize(s.pClient);
    MESSAGE(sReport << "replay: " << kLive << " live frames after the restore, " << nOutBytes << " bytes sent, a " << nSave
                    << "-byte save");
    CHECK(nSave > 0);
    CHECK(s.Leave());
    if (!getenv("REPLAY_KEEP_LOG")) {
        remove(sLog.c_str());
    }
}

// The byte offsets where each record of a format 4 log ends (the header first), read as
// ReplayLog.h lays it out.
static std::vector<std::pair<Replay::Tag, size_t>> RecordEnds(const std::vector<uint8_t> & a, size_t * pnHeader) {
    Replay::Reader r(a);
    r.Raw(8);
    const uint32_t nVersion = r.U32();
    r.U64();
    for (uint32_t i = 0, n = r.U32(); i < n; i++) {
        r.Str();
    }
    for (uint32_t i = 0, n = r.U32(); i < n; i++) {
        r.Str();
        r.Str();
    }
    if (nVersion >= 4) {
        r.Raw(r.U32());  // the schema description
    }
    *pnHeader = r.At();
    std::vector<std::pair<Replay::Tag, size_t>> out;
    while (!r.Done() && !r.Bad()) {
        const Replay::Tag e = (Replay::Tag)r.U8();
        r.Raw(r.U32());
        if (!r.Bad()) {
            out.emplace_back(e, r.At());
        }
    }
    return out;
}

// A log's header and records as a format 4 writer laid them out (the format before compression).
static std::vector<uint8_t> Format4(const Replay::LogHeader & h, const std::vector<Replay::LogRecord> & a) {
    Replay::Bytes b;
    b.Raw("D2RPLAY", 8);
    b.U32(4);
    b.U64(h.nSchemaHash);
    b.U32((uint32_t)h.aRecordNames.size());
    for (const std::string & s : h.aRecordNames) {
        b.Str(s);
    }
    b.U32((uint32_t)h.aConfig.size());
    for (const auto & kv : h.aConfig) {
        b.Str(kv.first);
        b.Str(kv.second);
    }
    b.U32((uint32_t)h.sSchemaDesc.size());
    b.Raw(h.sSchemaDesc.data(), h.sSchemaDesc.size());
    for (const Replay::LogRecord & r : a) {
        b.U8((uint8_t)r.eTag);
        b.U32((uint32_t)r.aPayload.size());
        b.Raw(r.aPayload.data(), r.aPayload.size());
    }
    b.U8((uint8_t)Replay::Tag::End);
    b.U32(0);
    return b.a;
}

static bool WriteBytes(const std::string & sPath, const std::vector<uint8_t> & a, size_t n) {
    FILE * f = fopen(sPath.c_str(), "wb");
    if (!f) {
        return false;
    }
    const bool bOk = fwrite(a.data(), 1, n, f) == n;
    fclose(f);
    return bOk;
}

static std::vector<uint8_t> ReadBytes(const std::string & sPath) {
    std::vector<uint8_t> a;
    FILE * f = fopen(sPath.c_str(), "rb");
    if (f) {
        uint8_t buf[65536];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
            a.insert(a.end(), buf, buf + n);
        }
        fclose(f);
    }
    return a;
}

namespace {
// The log's size after each frame's flush, kept past the recorder's end (it lives inside Record).
std::vector<uint64_t> gaFlushedAt;
struct FlushSizeRecorder : TreeRecorder {
    bool Open(const std::string & sPath) {
        gaFlushedAt.clear();
        return TreeRecorder::Open(sPath);
    }
    void EndFrame(const ::SGAMEDATA * pGame) {
        TreeRecorder::EndFrame(pGame);
        gaFlushedAt.push_back(r.LogBytes());
    }
};

uint32_t PlayerFrames(const std::string & sLog) {
    Replay::Player p;
    std::string sError;
    REQUIRE_MESSAGE(p.Open(sLog, &sError), sError);
    CHECK(p.Truncated());
    MESSAGE("replay: " << p.Header().sTruncated);
    Replay::FrameInputs in;
    uint32_t n = 0;
    while (p.NextFrame(&in)) {
        n++;
    }
    return n;
}
}  // namespace

// A recorder whose process exits without closing the log, or is killed, leaves no end record: the
// log is read to its last whole record, marked truncated, and replays to its last whole frame. The
// current format is compressed with a flush at each frame's end, so a cut leaves the frames up to
// the last flush; a log of format 4 (written here from the same records) can be cut anywhere.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: a log cut short is read as truncated and replays to its last whole frame") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    uint32_t nFrames = 0;
    uint64_t nBytes = 0;
    SessionTrace t;
    const std::string sLog = Record<FlushSizeRecorder>(&nFrames, &nBytes, &t, "whole");
    REQUIRE(!sLog.empty());
    Replay::LogHeader hWhole;
    std::vector<Replay::LogRecord> aWhole;
    {
        std::string sError;
        REQUIRE_MESSAGE(Replay::ReadLog(sLog, &hWhole, &aWhole, &sError), sError);
        CHECK_FALSE(hWhole.bTruncated);
        CHECK(hWhole.nFormat == Replay::kLogVersion);
    }
    const std::vector<uint8_t> a = ReadBytes(sLog);
    REQUIRE(gaFlushedAt.size() == (size_t)kFrames);
    CHECK(gaFlushedAt.back() < a.size());
    // The 100th frame's delta.
    constexpr uint32_t kWhole = 100;
    size_t nDelta = 0, nAt = 0;
    for (size_t i = 0; i < aWhole.size(); i++) {
        if (aWhole[i].eTag == Replay::Tag::Delta && ++nDelta == kWhole) {
            nAt = i;
            break;
        }
    }
    REQUIRE(nAt > 0);
    auto CheckPrefix = [&](const std::vector<Replay::LogRecord> & b) {
        REQUIRE(b.size() == nAt + 1);
        for (size_t i = 0; i < b.size(); i++) {
            if (b[i].eTag != aWhole[i].eTag || b[i].aPayload != aWhole[i].aPayload) {
                FAIL_CHECK("record " << i << " differs from the whole log's");
                break;
            }
        }
    };
    // The current format, cut at the 100th frame's flush and 3 bytes into the next frame's.
    const std::string sFlush = LogPath("cut-flush"), sFlushInside = LogPath("cut-flush-inside");
    REQUIRE(WriteBytes(sFlush, a, (size_t)gaFlushedAt[kWhole - 1]));
    REQUIRE(WriteBytes(sFlushInside, a, (size_t)gaFlushedAt[kWhole - 1] + 3));
    for (const std::string & s : {sFlush, sFlushInside}) {
        Replay::LogHeader h;
        std::vector<Replay::LogRecord> aRecords;
        std::string sError;
        REQUIRE_MESSAGE(Replay::ReadLog(s, &h, &aRecords, &sError), sError);
        CHECK(h.bTruncated);
        CHECK_MESSAGE(h.sTruncated.find("cut short") != std::string::npos, h.sTruncated);
        CheckPrefix(aRecords);
    }
    CHECK(PlayerFrames(sFlush) == kWhole);
    // Format 4: the end of the 100th frame (its delta), and of the records of the 101st before its
    // delta.
    const std::vector<uint8_t> a4 = Format4(hWhole, aWhole);
    size_t nHeader = 0;
    const auto aEnds = RecordEnds(a4, &nHeader);
    REQUIRE(aEnds.size() == aWhole.size() + 1);
    CHECK(aEnds.back().first == Replay::Tag::End);
    CHECK(aEnds.back().second == a4.size());
    CHECK(aEnds[nAt].first == Replay::Tag::Delta);
    size_t nCut = 0;
    for (size_t i = nAt + 1; i < aEnds.size() && aEnds[i].first != Replay::Tag::Delta; i++) {
        nCut = aEnds[i].second;
    }
    REQUIRE(nCut > aEnds[nAt].second);
    const std::string sBoundary = LogPath("cut-boundary"), sInside = LogPath("cut-inside");
    // At a record boundary inside frame 101 (its tick and inputs, no delta), and inside a record.
    REQUIRE(WriteBytes(sBoundary, a4, nCut));
    REQUIRE(WriteBytes(sInside, a4, aEnds[nAt].second + 3));
    {
        Replay::LogHeader h;
        std::vector<Replay::LogRecord> aRecords;
        std::string sError;
        REQUIRE_MESSAGE(Replay::ReadLog(sInside, &h, &aRecords, &sError), sError);
        CHECK(h.nFormat == 4);
        CHECK(h.bTruncated);
        CHECK_MESSAGE(h.sTruncated.find("cut short") != std::string::npos, h.sTruncated);
        CheckPrefix(aRecords);
        // Not a log at all, or a header cut short: still an error, in either format.
        REQUIRE(WriteBytes(sInside + ".h", a4, nHeader - 2));
        CHECK_FALSE(Replay::ReadLog(sInside + ".h", &h, &aRecords, &sError));
        REQUIRE(WriteBytes(sInside + ".h", a, nHeader - 2));
        CHECK_FALSE(Replay::ReadLog(sInside + ".h", &h, &aRecords, &sError));
        remove((sInside + ".h").c_str());
    }
    // The format 4 cut at a record boundary: the player stops after frame 100.
    CHECK(PlayerFrames(sBoundary) == kWhole);
    // The cuts inside a record: replayed in a restored game, 100 frames, each as clean as the whole log's.
    for (const std::string & s : {sInside, sFlushInside}) {
        CAPTURE(s);
        ReplayRun x = Play(s, "replay-cut", -1, nullptr);
        CHECK(x.aResults.size() == (size_t)kWhole);
        uint32_t nClean = 0;
        std::string sFirst;
        for (const Replay::FrameResult & y : x.aResults) {
            const bool bClean = Replay::Clock::Available() ? y.Green() : (!y.tState.bShape && !y.nPacketMismatches && Others(y).empty());
            if (bClean) {
                nClean++;
            } else if (sFirst.empty()) {
                sFirst = y.Report(20);
            }
        }
        CHECK_MESSAGE(nClean == kWhole, sFirst);
        CHECK(x.bClosed);
    }
    for (const std::string & s : {sBoundary, sInside, sFlush, sFlushInside, sLog}) {
        remove(s.c_str());
    }
}

namespace {

// The tree's recorder with a writer outside the server: before frame kOutsideAt's turn, one cell of
// a window into a DS1 layer (shared memory, as single player's client writes it) is changed, and
// before frame kOutsideAt + 7 one cell of another, as the client's room setup sets border flags.
constexpr int kOutsideAt = 120;
// What the recorder wrote, kept past its end (the recorder lives inside Record).
std::vector<uint32_t> gaOutsideWritten;
uint32_t gnOutsideWindows = 0;
struct OutsideRecorder : TreeRecorder {
    int nFrame = 0;
    uint32_t nWindows = 0;              // outside-writable windows when the first write was made
    std::vector<uint32_t> aWritten;     // object IDs written
    std::vector<std::pair<uintptr_t, uint32_t>> aUndo;  // address, value before (put back at the end)
    void Write(size_t nPick) {
        const Replay::Snapshot & t = r.Last();
        std::vector<uint32_t> aIds;
        for (size_t i = 0; i < t.aObjects.size(); i++) {
            if (t.aObjects[i].bOutside && t.aObjects[i].nCount >= 2 * t.aObjects[i].nRowLen) {
                aIds.push_back((uint32_t)i);
            }
        }
        if (!nWindows) {
            nWindows = (uint32_t)aIds.size();
        }
        if (aIds.empty()) {
            return;
        }
        const uint32_t nId = aIds[nPick % aIds.size()];
        const Replay::Object & o = t.aObjects[nId];
        // A cell of the second row: past the first row, where a linear read of the window would
        // have read another room's cells.
        const uintptr_t a = Replay::ElementAddr(o, o.nRowLen + 1);
        uint32_t v;
        memcpy(&v, (const void *)a, 4);
        aUndo.emplace_back(a, v);
        v ^= 0x00400000u;
        memcpy((void *)a, &v, 4);
        aWritten.push_back(nId);
    }
    void BeginFrame(const ::SGAMEDATA * pGame) {
        if (nFrame == kOutsideAt) {
            Write(0);
        } else if (nFrame == kOutsideAt + 7) {
            Write(3);
        }
        nFrame++;
        TreeRecorder::BeginFrame(pGame);
    }
    void End(uint32_t * pnFrames, uint64_t * pnBytes) {
        gaOutsideWritten = aWritten;
        gnOutsideWindows = nWindows;
        TreeRecorder::End(pnFrames, pnBytes);
    }
    ~OutsideRecorder() {
        // The DS1 cache outlives the game: the other cases must not see these writes.
        for (auto it = aUndo.rbegin(); it != aUndo.rend(); ++it) {
            memcpy((void *)it->first, &it->second, 4);
        }
    }
};

}  // namespace

// Memory the server walks and another writer changes between two server turns (single player's
// client, building its own rooms over the DS1 layers the server's preset rooms are windows into)
// is logged as an input before the next turn (kOutside) and written into the replay's game there:
// the replay is green. A replay that leaves the outside writes out differs from the frame of the
// first one on, in that cell.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: a write from outside the server between frames is logged and replayed") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    uint32_t nFrames = 0;
    uint64_t nBytes = 0;
    SessionTrace t;
    const std::string sLog = Record<OutsideRecorder>(&nFrames, &nBytes, &t, "outside");
    const std::vector<uint32_t> aWritten = gaOutsideWritten;
    const uint32_t nWindows = gnOutsideWindows;
    REQUIRE_MESSAGE(!sLog.empty(), "the session could not be recorded");
    MESSAGE("replay: " << nWindows << " windows into DS1 layers in the recorded game");
    REQUIRE(nWindows > 0);
    REQUIRE(aWritten.size() == 2);
    // The log holds the writes, before the turn of the frame they came before.
    Replay::LogHeader h;
    std::vector<Replay::LogRecord> aRecords;
    std::string sError;
    REQUIRE_MESSAGE(Replay::ReadLog(sLog, &h, &aRecords, &sError), sError);
    CHECK(h.nVersion == Replay::kLogVersion);
    std::vector<uint32_t> aLogged;
    std::vector<uint32_t> aBeforeFrame;
    for (size_t i = 0; i < aRecords.size(); i++) {
        if (aRecords[i].eTag != Replay::Tag::Outside) {
            continue;
        }
        Replay::Reader rd(aRecords[i].aPayload);
        for (uint32_t k = 0, n = rd.U32(); k < n && !rd.Bad(); k++) {
            aLogged.push_back(rd.U32());
            rd.Raw(rd.U32());
        }
        for (size_t j = i + 1; j < aRecords.size(); j++) {
            if (aRecords[j].eTag == Replay::Tag::Tick) {
                aBeforeFrame.push_back(Replay::Reader(aRecords[j].aPayload).U32());
                break;
            }
        }
    }
    CHECK(aLogged == aWritten);
    REQUIRE(aBeforeFrame.size() == 2);
    CHECK(aBeforeFrame[1] - aBeforeFrame[0] == 7);
    // Replayed with them: every frame clean.
    ReplayRun r = Play(sLog, "replay-outside", -1, nullptr);
    CHECK_MESSAGE(r.tFrameZero.tState.nFields == 0, r.tFrameZero.Report(20));
    CHECK(r.nOutsideApplied == 2);
    REQUIRE(r.aResults.size() == (size_t)kFrames);
    const bool bClock = Replay::Clock::Available();
    auto Clean = [&](const Replay::FrameResult & x) {
        return bClock ? x.Green() : (!x.tState.bShape && !x.nPacketMismatches && Others(x).empty());
    };
    uint32_t nClean = 0;
    std::string sFirst;
    for (const Replay::FrameResult & x : r.aResults) {
        if (Clean(x)) {
            nClean++;
        } else if (sFirst.empty()) {
            sFirst = x.Report(20);
        }
    }
    CHECK_MESSAGE(nClean == (uint32_t)kFrames, sFirst);
    CHECK(r.bClosed);
    // Replayed without them: the frame of the first write differs, in a cell of that window.
    ReplayRun n = Play(sLog, "replay-noout", -1, nullptr, false);
    REQUIRE(n.aResults.size() == (size_t)kFrames);
    CHECK(n.nOutsideApplied == 0);
    size_t nFirstRed = n.aResults.size();
    for (size_t i = 0; i < n.aResults.size(); i++) {
        if (!Clean(n.aResults[i])) {
            nFirstRed = i;
            break;
        }
    }
    REQUIRE(nFirstRed < n.aResults.size());
    CHECK(n.aResults[nFirstRed].nGameFrame == aBeforeFrame[0]);
    const std::vector<Replay::Mismatch> aMiss = Others(n.aResults[nFirstRed]);
    REQUIRE_FALSE(aMiss.empty());
    CHECK_MESSAGE(aMiss[0].sPath.find("->pCellsFlags[1][1]") != std::string::npos, aMiss[0].sPath);
    CHECK(aMiss[0].nObject == aWritten[0]);
    if (!getenv("REPLAY_KEEP_LOG")) {
        remove(sLog.c_str());
    }
}

namespace D2Game::PLAYER::Player {
int32_t * HostPlayerCountOverride();
}  // namespace D2Game::PLAYER::Player

namespace {

// The tree's recorder with single player's client typing "/players 8" before frame kPlayersAt's
// turn: ChatCommandProcessor (0x47c4fa) calls CommandPlayersX, which writes the count CountPlayers
// reads for monster hit points, experience and drops, from outside the server.
constexpr int kPlayersAt = 90;
struct PlayersRecorder : TreeRecorder {
    int nFrame = 0;
    void BeginFrame(const ::SGAMEDATA * pGame) {
        if (nFrame++ == kPlayersAt) {
            D2Game::PLAYER::Player::CommandPlayersX(8);
        }
        TreeRecorder::BeginFrame(pGame);
    }
    ~PlayersRecorder() { D2Game::PLAYER::Player::CommandPlayersX(0); }
};

}  // namespace

// The /players count is a shared global: frame zero holds it, a change made between turns is
// logged before the next turn, and the replay sets it there (the fifth original recording ran
// with "/players 8": its monsters had 4.5 times the hit points of a replay that left it out).
TEST_CASE_FIXTURE(ReplayIsolation, "replay: the /players count set between turns is logged and replayed") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    int32_t * pnPlayers = D2Game::PLAYER::Player::HostPlayerCountOverride();
    REQUIRE(*pnPlayers == 0);
    bool bListed = false;
    for (const Replay::SharedGlobal & g : Replay::Game::SharedGlobals()) {
        bListed |= g.sName == "PlayerCountOverride" && g.pAddr == pnPlayers && g.nSize == sizeof(int32_t);
    }
    REQUIRE(bListed);
    uint32_t nFrames = 0;
    uint64_t nBytes = 0;
    SessionTrace t;
    const std::string sLog = Record<PlayersRecorder>(&nFrames, &nBytes, &t, "players");
    REQUIRE_MESSAGE(!sLog.empty(), "the session could not be recorded");
    REQUIRE(*pnPlayers == 0);
    Replay::LogHeader h;
    std::vector<Replay::LogRecord> aRecords;
    std::string sError;
    REQUIRE_MESSAGE(Replay::ReadLog(sLog, &h, &aRecords, &sError), sError);
    // Every value as frame zero saw it (0), then 8 before the tick of the frame it was typed before.
    std::vector<std::pair<int32_t, uint32_t>> aLogged;  // value, the game frame of the next tick
    for (size_t i = 0; i < aRecords.size(); i++) {
        if (aRecords[i].eTag != Replay::Tag::Shared) {
            continue;
        }
        Replay::Reader rd(aRecords[i].aPayload);
        for (uint32_t k = 0, n = rd.U32(); k < n && !rd.Bad(); k++) {
            const std::string sName = rd.Str();
            const uint32_t nSize = rd.U32();
            const uint8_t * p = rd.Raw(nSize);
            if (sName != "PlayerCountOverride" || !p || nSize != sizeof(int32_t)) {
                continue;
            }
            int32_t v;
            memcpy(&v, p, sizeof(v));
            uint32_t nTick = 0;
            for (size_t j = i + 1; j < aRecords.size(); j++) {
                if (aRecords[j].eTag == Replay::Tag::Tick) {
                    nTick = Replay::Reader(aRecords[j].aPayload).U32();
                    break;
                }
            }
            aLogged.emplace_back(v, nTick);
        }
    }
    REQUIRE(aLogged.size() == 2);
    CHECK(aLogged[0].first == 0);
    CHECK(aLogged[1].first == 8);
    CHECK(aLogged[1].second == aLogged[0].second + (uint32_t)kPlayersAt);
    // Replayed: every frame clean, and the replay set the count from the log.
    ReplayRun r = Play(sLog, "replay-players", -1, nullptr);
    const int32_t nReplayed = *pnPlayers;
    D2Game::PLAYER::Player::CommandPlayersX(0);
    CHECK(nReplayed == 8);
    CHECK(r.nSharedSet >= 1);
    REQUIRE(r.aResults.size() == (size_t)kFrames);
    const bool bClock = Replay::Clock::Available();
    uint32_t nClean = 0;
    std::string sFirst;
    for (const Replay::FrameResult & x : r.aResults) {
        if (bClock ? x.Green() : (!x.tState.bShape && !x.nPacketMismatches && Others(x).empty())) {
            nClean++;
        } else if (sFirst.empty()) {
            sFirst = x.Report(20);
        }
    }
    CHECK_MESSAGE(nClean == (uint32_t)kFrames, sFirst);
    if (!getenv("REPLAY_KEEP_LOG")) {
        remove(sLog.c_str());
    }
}

namespace {

// Pages of their own, so that memory given back faults when it is read.
void * MapPages(size_t n) {
#if defined(_WIN32)
    return VirtualAlloc(nullptr, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
#else
    void * p = mmap(nullptr, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    return p == MAP_FAILED ? nullptr : p;
#endif
}

void UnmapPages(void * p, size_t n) {
#if defined(_WIN32)
    (void)n;
    VirtualFree(p, 0, MEM_RELEASE);
#else
    munmap(p, n);
#endif
}

// The tree's recorder with a turn of packets only that frees memory the last snapshot holds, as
// 1.14d's single player does when the client's queued packets are taken between two frames (the
// first recording of a fresh character stopped there: its turn end read a freed window). Before
// frame kStaleAt one window's cells move to pages of their own (a grid of the game points there),
// that frame's snapshot holds them; then a turn takes a packet and runs no frame, and inside it
// the grid points back and the pages are given back.
constexpr int kStaleAt = 60;
struct StaleStats {
    bool bMoved = false;        // a window was moved to its own pages before kStaleAt
    bool bSnapped = false;      // the frame's snapshot held it there, as an outside window
    bool bFreed = false;        // the pages were given back inside the turn
    uint32_t nWalks = 0;
    uint32_t nDropped = 0;
    uint32_t nWindowsBefore = 0, nWindowsAfter = 0;
};
StaleStats gtStale;
struct StaleRecorder : TreeRecorder {
    int nFrame = 0;
    uintptr_t pGrid = 0;      // the grid (4-aligned: grids sit inside packed records)
    uintptr_t pOld = 0;
    void * pPages = nullptr;
    size_t nPages = 0;
    void Move() {
        const Replay::Snapshot & t = r.Last();
        for (const Replay::Object & w : t.aObjects) {
            if (!w.bOutside || w.nCount < 2 * w.nRowLen) {
                continue;
            }
            // The grid it is a window of: a record that holds the cells pointer and the row starts
            // pointer one after the other (grids are records of their own or inside others).
            for (const Replay::Object & g : t.aObjects) {
                if (g.nRecord == Replay::kBytesRecord) {
                    continue;
                }
                const size_t nSpan = (size_t)g.nCount * g.nElemSize;
                for (size_t k = 0; k + sizeof(D2DrlgGridStrc) <= nSpan && !pGrid; k += 4) {
                    uintptr_t aPtr[2];
                    memcpy(&aPtr[0], (const void *)(g.nAddr + k + offsetof(D2DrlgGridStrc, pCellsFlags)), sizeof(uintptr_t));
                    memcpy(&aPtr[1], (const void *)(g.nAddr + k + offsetof(D2DrlgGridStrc, pCellsRowOffsets)), sizeof(uintptr_t));
                    if (aPtr[0] == w.nAddr && aPtr[1] == w.nRowStarts) {
                        pGrid = g.nAddr + k;
                    }
                }
            }
            if (!pGrid) {
                continue;
            }
            nPages = ((size_t)w.nCapacity * w.nElemSize + 0xFFFF) & ~(size_t)0xFFFF;
            pPages = MapPages(nPages);
            if (!pPages) {
                pGrid = 0;
                return;
            }
            memcpy(pPages, (const void *)w.nAddr, (size_t)w.nCapacity * w.nElemSize);
            pOld = w.nAddr;
            Point((uintptr_t)pPages);
            gtStale.bMoved = true;
            return;
        }
    }
    void Point(uintptr_t p) {
        memcpy((void *)(pGrid + offsetof(D2DrlgGridStrc, pCellsFlags)), &p, sizeof(p));
    }
    void BeginFrame(const ::SGAMEDATA * pGame) {
        if (nFrame == kStaleAt) {
            Move();
        }
        TreeRecorder::BeginFrame(pGame);
    }
    void EndFrame(const ::SGAMEDATA * pGame) {
        TreeRecorder::EndFrame(pGame);
        if (nFrame++ != kStaleAt || !pPages) {
            return;
        }
        for (const Replay::Object & o : r.Last().aObjects) {
            gtStale.bSnapped |= o.bOutside && o.nAddr == (uintptr_t)pPages;
        }
        gtStale.nWindowsBefore = r.OutsideWindows();
        // The turn: a packet taken, no frame. The packet is only logged (this log is not replayed).
        r.TurnStart();
        uint8_t aBuffer[512] = {0x4b};
        r.Packet(kClientId, aBuffer, 9);
        Point(pOld);
        UnmapPages(pPages, nPages);
        pPages = nullptr;
        gtStale.bFreed = true;
        r.TurnEnd();
        gtStale.nWalks = r.TurnWalks();
        gtStale.nDropped = r.OutsideDropped();
        gtStale.nWindowsAfter = r.OutsideWindows();
    }
    ~StaleRecorder() {
        if (pPages) {
            Point(pOld);
            UnmapPages(pPages, nPages);
        }
    }
};

}  // namespace

// A turn that takes packets and runs no frame may free what the last snapshot holds: its end walks
// the game again instead of reading the snapshot's windows, stops checking the one that is gone, and
// the turns after it read only live memory. Read through the snapshot, the freed pages fault.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: a turn of packets only that frees a window is walked again, not read") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    gtStale = StaleStats();
    uint32_t nFrames = 0;
    uint64_t nBytes = 0;
    SessionTrace t;
    const std::string sLog = Record<StaleRecorder>(&nFrames, &nBytes, &t, "stale");
    REQUIRE_MESSAGE(!sLog.empty(), "the session could not be recorded");
    REQUIRE(gtStale.bMoved);
    CHECK(gtStale.bSnapped);
    CHECK(gtStale.bFreed);
    CHECK(gtStale.nWalks == 1);
    CHECK(gtStale.nDropped == 1);
    CHECK(gtStale.nWindowsAfter == gtStale.nWindowsBefore - 1);
    // The frames after it ran and were logged.
    CHECK(nFrames == (uint32_t)kFrames);
    Replay::LogHeader h;
    std::vector<Replay::LogRecord> aRecords;
    std::string sError;
    REQUIRE_MESSAGE(Replay::ReadLog(sLog, &h, &aRecords, &sError), sError);
    CHECK_FALSE(h.bTruncated);
    if (!getenv("REPLAY_KEEP_LOG")) {
        remove(sLog.c_str());
    }
}

// 1.14d writes a tile's coord-list pointer for wall tiles only (FillTileGridFlags 0x66c9c0); a
// roof tile keeps what the pool left there, and GrowTileDataArray 0x66efb0 reallocs the roof
// tiles without filling the tail. The fourth recording of the original stopped on such a value:
// the walk followed it as a link. A roof tile grown the same way and left holding an address
// nothing maps is written as a pointer to nothing found, not read.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: a roof tile's coord-list pointer is written, not followed") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    Session s;
    REQUIRE(s.Join("rooftile"));
    D2RoomExStrc * pRoomEx = nullptr;
    for (D2RoomStrc * pRoom = s.pGame->pAct[0] ? s.pGame->pAct[0]->pRoom : nullptr; pRoom && !pRoomEx; pRoom = pRoom->pDrlgRoomNext) {
        if (pRoom->pRoomEx && pRoom->pRoomEx->pRoomTiles && pRoom->pRoomTiles == &pRoom->pRoomEx->pRoomTiles->sRoomTiles) {
            pRoomEx = pRoom->pRoomEx;
        }
    }
    REQUIRE(pRoomEx);
    D2DrlgTileGridStrc * pTileGrid = pRoomEx->pRoomTiles;
    const Replay::Snapshot tBefore = Replay::Take(Replay::GeneratedSchema(), s.pGame);
    D2Common::Drlg::RoomTile::GrowTileDataArray(pRoomEx->pLevel->pDrlg->pMemoryPool, pTileGrid, 1);
    D2DrlgTileDataStrc * pTail = &pTileGrid->sRoomTiles.pRoofTiles[pTileGrid->sRoomTiles.nRoofTilesCount - 1];
    memset(pTail, 0, sizeof(*pTail));
    // Inside the first 64 KiB (never mapped on Windows) and under __PAGEZERO on the Mac.
    constexpr uintptr_t kNothing = 0x1123;
    pTail->pRoomCoordList = (D2RoomCoordListStrc *)kNothing;
    const Replay::Snapshot tAfter = Replay::Take(Replay::GeneratedSchema(), s.pGame);
    pTail->pRoomCoordList = nullptr;
    bool bObject = false;
    for (const Replay::Object & o : tAfter.aObjects) {
        bObject |= o.nAddr <= kNothing && kNothing < o.nAddr + (uintptr_t)o.nCount * o.nElemSize;
    }
    CHECK_FALSE(bObject);
    CHECK(tAfter.tStats.nUnresolved == tBefore.tStats.nUnresolved + 1);
    CHECK(s.Leave());
}

// An outgoing batch is split into packets by the client's sizes; a byte the schema marks as never
// written by 1.14d (packet ... unwritten) that differs is counted, not compared, and any other
// byte is a difference. The batch is the first one the original sent in the act1-town recording:
// 0x21 (byte 11 is what SendSetSkillLevel 0053c4a0 never writes), 0x67 and 0x1D.
TEST_CASE("replay: an outgoing packet differs only where 1.14d writes it") {
    TreeHostScope tHost;
    const std::vector<uint8_t> aRecorded = {0x21, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x26, 0x00, 0x01, 0x13, 0x03, 0x67, 0x01, 0x00, 0x00,
        0x00, 0x01, 0x22, 0x14, 0x56, 0x14, 0x01, 0x00, 0x07, 0x46, 0x00, 0x05, 0x1d, 0x05, 0x12};
    REQUIRE(Replay::HostServerPacketSize(aRecorded.data(), (uint32_t)aRecorded.size()) == 12);
    const Replay::PacketOut tRec{0, aRecorded};
    Replay::PacketOut tSent{0, aRecorded};
    {
        const Replay::OutgoingCompare t = Replay::CompareOutgoing(tRec, tSent);
        CHECK(t.bEqual);
        CHECK(t.nMasked == 0);
    }
    // Byte 11 of the 0x21: masked, counted.
    tSent.aBytes[11] = 0;
    {
        const Replay::OutgoingCompare t = Replay::CompareOutgoing(tRec, tSent);
        CHECK(t.bEqual);
        CHECK(t.nMasked == 1);
    }
    // Byte 10 of the 0x21 (the level SendSetSkillLevel writes): a difference, and where.
    tSent.aBytes[10] ^= 1;
    {
        const Replay::OutgoingCompare t = Replay::CompareOutgoing(tRec, tSent);
        CHECK_FALSE(t.bEqual);
        CHECK(t.nFirstDiff == 10);
    }
    tSent.aBytes[10] ^= 1;
    // Byte 11 of the next packet (0x67) is not masked although it is byte 23 of the batch.
    tSent.aBytes[12 + 11] ^= 1;
    {
        const Replay::OutgoingCompare t = Replay::CompareOutgoing(tRec, tSent);
        CHECK_FALSE(t.bEqual);
        CHECK(t.nFirstDiff == 23);
    }
    tSent.aBytes[12 + 11] ^= 1;
    // A batch of another length is a difference whatever the masks say.
    tSent.aBytes.push_back(0);
    CHECK_FALSE(Replay::CompareOutgoing(tRec, tSent).bEqual);

    // A sub-type: 0x58 with byte 5 = 5 is the one sender that writes byte 6 (ReceiveItemToObject's
    // success send 005853ed); with byte 5 = 6 (UseMenu) byte 6 is masked.
    const Replay::PacketOut tAccept{0, {0x58, 0x11, 0x22, 0x33, 0x44, 0x05, 0x01}};
    Replay::PacketOut tAcceptSent = tAccept;
    tAcceptSent.aBytes[6] = 0;
    CHECK_FALSE(Replay::CompareOutgoing(tAccept, tAcceptSent).bEqual);
    Replay::PacketOut tMenu = tAccept, tMenuSent = tAcceptSent;
    tMenu.aBytes[5] = tMenuSent.aBytes[5] = 6;
    CHECK(Replay::CompareOutgoing(tMenu, tMenuSent).bEqual);

    // after_nul: 0x82's name (5..20) is masked after its NUL only.
    std::vector<uint8_t> aPortal(29, 0);
    aPortal[0] = 0x82;
    aPortal[5] = 'a';
    aPortal[6] = 'b';
    aPortal[7] = 0;
    for (size_t i = 8; i <= 20; i++) {
        aPortal[i] = (uint8_t)(0xc0 + i);
    }
    const Replay::PacketOut tPortal{0, aPortal};
    Replay::PacketOut tPortalSent{0, aPortal};
    for (size_t i = 8; i <= 20; i++) {
        tPortalSent.aBytes[i] = 0;
    }
    {
        const Replay::OutgoingCompare t = Replay::CompareOutgoing(tPortal, tPortalSent);
        CHECK(t.bEqual);
        CHECK(t.nMasked == 13);
    }
    tPortalSent.aBytes[6] = 'c';
    CHECK_FALSE(Replay::CompareOutgoing(tPortal, tPortalSent).bEqual);
    tPortalSent.aBytes[6] = 'b';
    tPortalSent.aBytes[21] ^= 1;  // past the name: written by 1.14d
    CHECK_FALSE(Replay::CompareOutgoing(tPortal, tPortalSent).bEqual);

    // Without a host that splits the batch, every byte counts.
    Replay::SetHost(Replay::HostEnv());
    Replay::PacketOut tSkill{0, aRecorded};
    tSkill.aBytes[11] = 0;
    CHECK_FALSE(Replay::CompareOutgoing(tRec, tSkill).bEqual);
}

// The flush after a frame sends each queued list; a send that fails is not sent (no outgoing
// record), the game keeps the list and counts the failure, and its next flush sends it.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: a send that fails is no outgoing packet, and the next flush sends the list") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    Session s;
    REQUIRE(s.Join("replay-flush"));
    const Pkt tWalk = Pkt(0x01).U16((uint32_t)s.X() + 4).U16((uint32_t)s.Y());
    Replay::Game::Network tNet;
    s.Feed(tWalk.a.data(), (uint32_t)tWalk.a.size());
    s.Frame();
    // Half the player's life, and the ticker at 0x14: the flush queues the vital stats
    // (SendPlayerVitalStats, as loop4's flush case): something to send.
    const int32_t nMax = D2Common::Stats::StatsEx::GetMaxLifeFromUnit(s.pUnit);
    const int32_t nHp = D2Common::Stats::StatsEx::GetUnitStat(s.pUnit, UNITSTAT_hitpoints, 0);
    D2Common::Stats::StatsEx::SetUnitStat(s.pUnit, UNITSTAT_hitpoints, (nMax / 2) & ~0xff, 0);
    s.pClient->dwRoomTicker = 0x14;
    s.pClient->dwPacketsInList = 0;
    tNet.Fail(1);
    CHECK(s.Flush(tNet).empty());
    CHECK(s.pClient->dwPacketsInList == 1);
    REQUIRE(s.pClient->pDispatchList != nullptr);
    const std::vector<uint8_t> aKept((const uint8_t *)s.pClient->pDispatchList->pBytes,
        (const uint8_t *)s.pClient->pDispatchList->pBytes + s.pClient->pDispatchList->nSize);
    s.Frame();
    const std::vector<Replay::PacketOut> aOut = s.Flush(tNet);
    REQUIRE(!aOut.empty());
    // The kept list goes first, once; the frame's own packets and its vital stats after it.
    CHECK(aOut[0].nClientId == kClientId);
    CHECK(aOut[0].aBytes == aKept);
    uint32_t nSame = 0;
    for (const Replay::PacketOut & p : aOut) {
        nSame += p.aBytes == aKept;
    }
    CHECK(nSame == 1);
    CHECK(s.pClient->dwPacketsInList == 0);
    CHECK(s.pClient->pDispatchList == nullptr);
    D2Common::Stats::StatsEx::SetUnitStat(s.pUnit, UNITSTAT_hitpoints, nHp, 0);
    CHECK(s.Leave());
}

// The clock reads a recording logs and a replay serves are server code's (ReplayClock.h): the
// same set the 1.14d recorder logs from Game.exe.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: only the clock reads of server code are captured") {
    if (!Replay::Clock::Available()) {
        MESSAGE("replay: no clock capture in this build");
        return;
    }
    auto In = [](auto pfn) { return (const void *)((const char *)(void *)pfn + 8); };
    CHECK(Replay::Clock::Captures(In(&D2Game::GAME::Server::ServerGameLoop), nullptr));
    CHECK(Replay::Clock::Captures(In(&D2Common::Seed::GenerateRandomSeed), nullptr));
    CHECK_FALSE(Replay::Clock::Captures(In(&D2Game::GAME::Server::SrvProcessAllGames), nullptr));
    CHECK_FALSE(Replay::Clock::Captures(In(&D2Game::GAME::Server::QServerDispatchAndCleanup), nullptr));
    CHECK_FALSE(Replay::Clock::Captures(In(&Fog::Src::LogManager::InitHighResTimer), nullptr));
    // Fog's seconds clock by its caller.
    CHECK(Replay::Clock::Captures(In(&Fog::Src::LogManager::GetHighResolutionTime), In(&D2Game::GAME::Server::ServerGameLoop)));
    CHECK_FALSE(Replay::Clock::Captures(In(&Fog::Src::LogManager::GetHighResolutionTime), In(&Fog::Src::LogManager::InitHighResTimer)));
    CHECK_FALSE(Replay::Clock::Captures(In(&Fog::Src::LogManager::GetHighResolutionTime), nullptr));
    // Live: D2Common's seed reads _time32 and GetTickCount; Fog's seconds clock read by this test
    // (not server code) is not captured; a read on the game's behalf is.
    std::vector<std::pair<uint32_t, uint64_t>> a;
    Replay::Clock::StartRecording([&a](uint32_t nClock, uint64_t nValue) { a.emplace_back(nClock, nValue); });
    (void)D2Common::Seed::GenerateRandomSeed(0);
    const size_t nSeed = a.size();
    (void)Fog::Src::LogManager::GetHighResolutionTime();
    const size_t nHighRes = a.size();
    (void)Replay::Clock::TickCount();
    Replay::Clock::Stop();
    REQUIRE(nSeed == 2);
    CHECK(a[0].first == 7u);
    CHECK(a[1].first == 1u);
    CHECK(nHighRes == nSeed);
    REQUIRE(a.size() == nSeed + 1);
    CHECK(a.back().first == 1u);
}
#if defined(_WIN32) && defined(__i386__)
// The recorder DLL (Redivivus/Replay/recorder), loaded as a host that is not this tree loads it,
// with this tree's host environment through its C ABI.
struct DllRecorder {
    HMODULE hDll = nullptr;
    rr_recorder * r = nullptr;
    rr_host tHost = {};
    decltype(&rr_open) pfnOpen = nullptr;
    decltype(&rr_frame_zero) pfnFrameZero = nullptr;
    decltype(&rr_frame) pfnFrame = nullptr;
    decltype(&rr_packet_in) pfnPacketIn = nullptr;
    decltype(&rr_packet_out) pfnPacketOut = nullptr;
    decltype(&rr_get_stats) pfnStats = nullptr;
    decltype(&rr_close) pfnClose = nullptr;
    decltype(&rr_turn_start) pfnTurnStart = nullptr;
    decltype(&rr_turn_end) pfnTurnEnd = nullptr;
    decltype(&rr_clock_from) pfnClockFrom = nullptr;
    decltype(&rr_clocks_between_turns) pfnClocksBetweenTurns = nullptr;
    decltype(&rr_unwritten) pfnUnwritten = nullptr;
    bool bUnwritten = true;  // log memory nothing wrote as Charon does (header pair "unwritten")
    static DllRecorder * gpUnwritten;
    static void Unwritten(uint32_t nSite, void * pBase, uint32_t nSize, uint32_t, uint32_t) {
        gpUnwritten->pfnUnwritten(gpUnwritten->r, nSite, pBase, nSize);
    }
    rr_stats tStats = {};
    bool bClock = false;

    static int TxtRange(void *, uint32_t nTable, const void ** ppBase, uint32_t * pnCount) {
        const Replay::HostEnv & h = Replay::TreeHost();
        return h.pfnTxtRange(h.pUser, nTable, ppBase, pnCount) ? 1 : 0;
    }
    static uint32_t FunctionAddress(void *, const void * p) {
        const Replay::HostEnv & h = Replay::TreeHost();
        return h.pfnFunctionAddress(h.pUser, p);
    }
    static const void * DataTables(void *) { return Replay::TreeDataTables(); }
    static int AssetKey(void *, const char * szKind, const void * p, char * szName, uint32_t nNameSize, uint32_t * pnIndex,
        uint32_t * pnOffset) {
        std::string sName;
        if (!Replay::AssetKey(szKind, p, &sName, pnIndex, pnOffset) || sName.size() >= nNameSize) {
            return 0;
        }
        memcpy(szName, sName.c_str(), sName.size() + 1);
        return 1;
    }
    template <class T>
    void Get(T * pfn, const char * szName) {
        *pfn = (T)(void *)GetProcAddress(hDll, szName);
    }
    bool Open(const std::string & sPath) {
        hDll = LoadLibraryA("redivivus_recorder.dll");
        if (!hDll) {
            return false;
        }
        Get(&pfnOpen, "rr_open");
        Get(&pfnFrameZero, "rr_frame_zero");
        Get(&pfnFrame, "rr_frame");
        Get(&pfnPacketIn, "rr_packet_in");
        Get(&pfnPacketOut, "rr_packet_out");
        Get(&pfnStats, "rr_get_stats");
        Get(&pfnClose, "rr_close");
        Get(&pfnTurnStart, "rr_turn_start");
        Get(&pfnTurnEnd, "rr_turn_end");
        Get(&pfnClockFrom, "rr_clock_from");
        Get(&pfnClocksBetweenTurns, "rr_clocks_between_turns");
        Get(&pfnUnwritten, "rr_unwritten");
        if (!pfnClockFrom || !pfnClocksBetweenTurns || !pfnTurnStart || !pfnTurnEnd || !pfnOpen || !pfnFrameZero || !pfnFrame ||
            !pfnPacketIn || !pfnPacketOut || !pfnStats || !pfnClose) {
            return false;
        }
        tHost.size = sizeof(tHost);
        tHost.txt_range = TxtRange;
        tHost.function_address = FunctionAddress;
        tHost.data_tables = DataTables;
        tHost.asset_key = AssetKey;
        std::vector<std::string> aKeys, aValues;
        for (const auto & kv : Config()) {
            aKeys.push_back(kv.first);
            aValues.push_back(kv.second);
        }
        if (bUnwritten) {
            if (!pfnUnwritten) {
                return false;
            }
            aKeys.push_back(Replay::Unwritten::kHeaderKey);
            aValues.push_back("host");
        }
        std::vector<const char *> k, v;
        for (size_t i = 0; i < aKeys.size(); i++) {
            k.push_back(aKeys[i].c_str());
            v.push_back(aValues[i].c_str());
        }
        r = pfnOpen(sPath.c_str(), &tHost, k.data(), v.data(), (uint32_t)k.size());
        return r != nullptr;
    }
    void FrameZero(const ::SGAMEDATA * pGame) {
        const std::vector<Replay::SharedGlobal> aGlobals = Replay::Game::SharedGlobals();
        std::vector<rr_shared> aShared;
        for (const Replay::SharedGlobal & g : aGlobals) {
            aShared.push_back(rr_shared{g.sName.c_str(), g.pAddr, g.nSize});
        }
        pfnFrameZero(r, pGame, (uint32_t)pGame->dwGameFrame, aShared.data(), (uint32_t)aShared.size());
        pfnStats(r, &tStats);
        // The clock reads as Charon hands them over: the tree's capture takes them (the DLL opens
        // with its own capture off), the DLL drops those made between turns.
        if (Replay::Clock::Available()) {
            Replay::Clock::StartRecording([this](uint32_t nClock, uint64_t nValue) { pfnClockFrom(r, nClock, nValue, 0); });
            bClock = true;
        }
        if (bUnwritten) {
            gpUnwritten = this;
            D2Game::gpfnUnwrittenHook = Unwritten;
        }
    }
    // The turn as Charon marks it: HandleAnyIncomingPacket's start, and after the loop's flush.
    void BeginFrame(const ::SGAMEDATA *) { pfnTurnStart(r); }
    void Packet(const uint8_t * p, uint32_t n) { pfnPacketIn(r, kClientId, p, n, 0); }
    void Outgoing(const std::vector<Replay::PacketOut> & a) {
        for (const Replay::PacketOut & p : a) {
            pfnPacketOut(r, p.nClientId, p.aBytes.data(), (uint32_t)p.aBytes.size());
        }
    }
    void EndFrame(const ::SGAMEDATA * pGame) {
        pfnFrame(r, pGame, (uint32_t)pGame->dwGameFrame);
        pfnTurnEnd(r);
        pfnStats(r, &tStats);
    }
    uint32_t UnknownFunctions() const { return tStats.unknown_functions; }
    size_t Objects() const { return tStats.objects; }
    void End(uint32_t * pnFrames, uint64_t * pnBytes) {
        if (bUnwritten) {
            D2Game::gpfnUnwrittenHook = nullptr;
        }
        if (bClock) {
            Replay::Clock::Stop();
            bClock = false;
        }
        if (r) {
            pfnStats(r, &tStats);
            pfnClose(r);
            r = nullptr;
        }
        *pnFrames = tStats.frames;
        *pnBytes = tStats.bytes;
    }
    ~DllRecorder() {
        if (bClock) {
            Replay::Clock::Stop();
        }
        if (r) {
            pfnClose(r);
        }
        if (hDll) {
            FreeLibrary(hDll);
        }
    }
};
DllRecorder * DllRecorder::gpUnwritten = nullptr;

// The DLL writes what the tree's recorder writes: the same session recorded both ways gives the
// same records in the same order (the shared globals and the clock reads aside; memory nothing
// wrote goes through rr_unwritten, as Charon logs it), the same inputs and the same frame-zero
// objects, and the DLL's log replays clean (with no clock capture, but for the fields the live
// clock fed).
TEST_CASE_FIXTURE(ReplayIsolation, "replay: the recorder DLL records what the tree's recorder records") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    uint32_t nFrames = 0, nDllFrames = 0;
    uint64_t nBytes = 0, nDllBytes = 0;
    SessionTrace t, tDll;
    const std::string sLog = Record(&nFrames, &nBytes, &t, "tree");
    REQUIRE(!sLog.empty());
    const std::string sDll = Record<DllRecorder>(&nDllFrames, &nDllBytes, &tDll, "dll");
    REQUIRE_MESSAGE(!sDll.empty(), "redivivus_recorder.dll did not load or open (build the redivivus_recorder target)");
    CHECK(nDllFrames == nFrames);
    CHECK(tDll.nUnknownFunctions == 0);
    Replay::LogHeader a, b;
    std::vector<Replay::LogRecord> ra, rb;
    std::string sError;
    REQUIRE_MESSAGE(Replay::ReadLog(sLog, &a, &ra, &sError), sError);
    REQUIRE_MESSAGE(Replay::ReadLog(sDll, &b, &rb, &sError), sError);
    CHECK(a.nSchemaHash == b.nSchemaHash);
    CHECK(a.aRecordNames == b.aRecordNames);
    CHECK(b.Get("recorder").find("redivivus_recorder.dll") == 0);
    // The shared globals' records follow the wall clock too (Fog's timer base is refreshed after
    // 30 s), so the two runs may log them at different places: they are left out here, and so are
    // the clock reads (the refresh reads two more), which both logs must hold when the build
    // captures the clock.
    auto Count = [](const std::vector<Replay::LogRecord> & r, Replay::Tag e) {
        return std::count_if(r.begin(), r.end(), [e](const Replay::LogRecord & x) { return x.eTag == e; });
    };
    const bool bClock = Replay::Clock::Available();
    CHECK((Count(ra, Replay::Tag::Clock) > kFrames) == bClock);
    CHECK((Count(rb, Replay::Tag::Clock) > kFrames) == bClock);
    auto NoShared = [](std::vector<Replay::LogRecord> & r) {
        r.erase(std::remove_if(r.begin(), r.end(), [](const Replay::LogRecord & x) { return x.eTag == Replay::Tag::Shared || x.eTag == Replay::Tag::Clock; }),
            r.end());
    };
    NoShared(ra);
    NoShared(rb);
    REQUIRE(ra.size() == rb.size());
    size_t nTags = 0, nInputs = 0, nInputsSame = 0;
    for (size_t i = 0; i < ra.size(); i++) {
        nTags += ra[i].eTag == rb[i].eTag;
        if (ra[i].eTag == Replay::Tag::Tick || ra[i].eTag == Replay::Tag::PacketIn) {
            nInputs++;
            nInputsSame += ra[i].aPayload == rb[i].aPayload;
        }
    }
    CHECK(nTags == ra.size());
    CHECK(nInputs > (size_t)kFrames);
    CHECK(nInputsSame == nInputs);
    // Frame zero: the game frame and the object table (record and count of every object).
    auto Table = [](const std::vector<Replay::LogRecord> & r) {
        for (const Replay::LogRecord & x : r) {
            if (x.eTag == Replay::Tag::FrameZero) {
                Replay::Reader p(x.aPayload);
                std::vector<uint32_t> a{p.U32()};
                for (uint32_t i = 0, n = p.U32(); i < n && !p.Bad(); i++) {
                    a.push_back(p.U16());
                    a.push_back(p.U32());
                }
                return a;
            }
        }
        return std::vector<uint32_t>();
    };
    const std::vector<uint32_t> aTable = Table(ra);
    CHECK(aTable.size() > 100);
    CHECK(aTable == Table(rb));
    ReplayRun x = Play(sDll, "replay-dll", -1, nullptr);
    REQUIRE(x.aResults.size() == (size_t)kFrames);
    CHECK_MESSAGE(!x.tFrameZero.tState.bShape, x.tFrameZero.Report(20));
    uint32_t nClean = 0;
    std::string sFirst;
    for (const Replay::FrameResult & y : x.aResults) {
        const bool bClean = bClock ? y.Green() : (y.tState.nFields == y.tState.aMismatches.size() && !y.tState.bShape && !y.nPacketMismatches && Others(y).empty());
        if (bClean) {
            nClean++;
        } else if (sFirst.empty()) {
            sFirst = y.Report(20);
        }
    }
    CHECK_MESSAGE(nClean == (uint32_t)kFrames, sFirst);
    CHECK(x.bClosed);
    if (!getenv("REPLAY_KEEP_LOG")) {
        remove(sLog.c_str());
        remove(sDll.c_str());
    }
}

// Charon takes frame zero at the end of a server turn, before it has marked any turn start; the
// client's act load that follows reads the clock through D2Common. A turn end marks the host as
// one that marks turns: those reads are counted, not logged, and the next turn's are logged.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: the recorder DLL logs no clock read after a turn end, before the first turn start") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    const std::string sPath = LogPath("dll-turn-end");
    std::string sError;
    {
        DllRecorder d;
        REQUIRE_MESSAGE(d.Open(sPath), "redivivus_recorder.dll did not load or open (build the redivivus_recorder target)");
        Session s;
        REQUIRE(s.Join("replay-dll-turn"));
        d.FrameZero(s.pGame);
        d.pfnTurnEnd(d.r);
        d.pfnClockFrom(d.r, 0, 1234, 0x61beb1);
        d.pfnClockFrom(d.r, 0, 1239, 0x6671fe);
        CHECK(d.pfnClocksBetweenTurns(d.r) == 2);
        d.pfnTurnStart(d.r);
        d.pfnClockFrom(d.r, 0, 1400, 0x52d727);
        CHECK(d.pfnClocksBetweenTurns(d.r) == 2);
        uint32_t nFrames = 0;
        uint64_t nBytes = 0;
        d.End(&nFrames, &nBytes);
        CHECK(s.Leave());
    }
    Replay::LogHeader h;
    std::vector<Replay::LogRecord> a;
    REQUIRE_MESSAGE(Replay::ReadLog(sPath, &h, &a, &sError), sError);
    std::vector<uint64_t> aClock;
    for (const Replay::LogRecord & x : a) {
        if (x.eTag == Replay::Tag::Clock) {
            Replay::Reader rd(x.aPayload);
            rd.U8();
            aClock.push_back(rd.U64());
        }
    }
    CHECK(aClock == std::vector<uint64_t>{1400});
    if (!getenv("REPLAY_KEEP_LOG")) {
        remove(sPath.c_str());
    }
}
#endif

namespace {

// A mismatch's path with its indices dropped (pGame->pUnitList[1][17]->dwFlags reads
// pGame->pUnitList[][]->dwFlags): the cause a mismatch belongs to, whichever unit it is on.
std::string CauseOf(const std::string & sPath) {
    std::string s;
    bool bIndex = false;
    for (char c : sPath) {
        if (c == '[') {
            bIndex = true;
            s += "[]";
        } else if (c == ']') {
            bIndex = false;
        } else if (!bIndex) {
            s += c;
        }
    }
    return s;
}

struct Cause {
    uint32_t nFirstFrame = 0;
    uint32_t nFrames = 0;
    uint32_t nLastFrame = 0;
    std::string sExample;
};

void Count(std::map<std::string, Cause> & t, const std::string & sKey, uint32_t nFrame, const std::string & sExample) {
    Cause & c = t[sKey];
    if (c.nFrames == 0) {
        c.nFirstFrame = nFrame;
        c.sExample = sExample;
    }
    if (c.nLastFrame != nFrame || c.nFrames == 0) {
        c.nFrames++;
    }
    c.nLastFrame = nFrame;
}


// One log recorded from the original 1.14d Game.exe (Charon's replay recorder), replayed as single
// player ran it.
//
// The game is restored from frame zero and every frame is replayed and compared, state and
// outgoing packets, with no resync: a field that goes wrong stays wrong, and the first frame it
// shows in is the finding. The frame is fed as SrvProcessAllGames runs it in single player
// (dwStatsTick 0x400, then ServerGameLoop) and followed by the flush. Each packet goes in where
// HandleAnyIncomingPacket hands it on from the queue it was dequeued from, with the buffer as it
// was dequeued: setup (form 1 + mode 0) to CCmd::ProcessClientMessageGameSetup, in game (mode 1)
// to CCmd::ProcessClientMessage, system (mode 2) to ProcessClientMessageSystem. The restore puts
// the client in the server's tables as the join does, so their lookups find the restored game.
// A log written by a 32-bit recorder is widened to this build's layout when it is read
// (ReplayWidth.h).
// The compare runs main's game code as it is. Where main deliberately differs from 1.14d (the
// fixes that once sat under D2_HARDENED, 96e8ba229), the only visible difference on well-formed
// input is the packet bytes 1.14d's senders never write and ours zero: the schema's packet masks
// leave exactly those out, counted in the totals (game.schema, "packet ... unwritten"). Every other
// byte of every packet, and every state field not labelled unread, is compared.
//
// Saves. The recording logs each character save the original wrote (SaveToFile's fwrite, 0x5322f3,
// as kFileWrite "save.d2s"); the replay's server writes its saves into Replay::Game::SaveFiles in
// place of the disk, and each frame's saves are compared with the frame's recorded ones, in order,
// byte for byte. A save is what the next game of a session loads, so this is the compare at each
// game transition (the leave saves twice: SaveAllPlayers, then the client's clean-up). Saves are
// reported apart from the frames: a frame whose state and packets are equal is green whatever its
// save. A recording made with no host callback table (Game.exe's own single player: "callbacks"
// none) is replayed with none too (NoBattleNetScope), as with a table the save would go to the
// realm (SaveToFileBnet) and not to SaveToFile.
struct OriginalGame {
    std::string sLog;
    std::string sReport;   // in full: the restore, frame zero, the causes, the first red frames
    std::string sSummary;  // the totals and the causes
    uint32_t nFrames = 0;
    uint32_t nGreen = 0;
    uint32_t nFirstRed = 0;
    uint32_t nStaleReads = 0;  // reads through a stale-labelled pointer (Replay::StaleRead), each red
    bool bFrameZeroGreen = false;
    uint32_t nSavesRecorded = 0;
    uint32_t nSavesWritten = 0;
    uint32_t nSavesEqual = 0;
    std::string sSaves;    // a line per save that differs, is missing or extra
    bool bClosed = false;
    bool SavesEqual() const { return nSavesEqual == nSavesRecorded && nSavesEqual == nSavesWritten; }
    std::string Line() const {
        char sz[256];
        snprintf(sz, sizeof(sz), "frames %u, green %u, first red %u; saves recorded %u, written %u, equal %u", nFrames, nGreen,
            nFirstRed, nSavesRecorded, nSavesWritten, nSavesEqual);
        return sz;
    }
};

// nLimit: at most that many frames.
OriginalGame ReplayOriginal(const std::string & sLog, uint32_t nLimit) {
    OriginalGame g;
    g.sLog = sLog;
    Replay::Player p;
    std::string sError;
    // Every mismatch is reported, not the first 50 of a frame: one cause must not hide the others.
    p.tOptions.nMaxReport = 0xffffffffu;
    REQUIRE_MESSAGE(p.Open(sLog, &sError), sError);
    std::string sOut = "log " + sLog + (p.Truncated() ? " (truncated)" : "") + "\n";
    if (p.Migrated()) {
        sOut += p.Migration().Text();
        MESSAGE(p.Migration().Text());
    }
    if (p.Widened()) {
        sOut += p.Width().Text() + "\n";
        MESSAGE(p.Width().Text());
    }
    const std::string sCallbacks = p.Header().Get(Replay::Game::kCallbackTableKey);
    std::unique_ptr<EngineTest::NoBattleNetScope> pNoRealm;
    if (sCallbacks == "none") {
        pNoRealm.reset(new EngineTest::NoBattleNetScope());
    }
    sOut += "callbacks: recorded '" + sCallbacks + "', replayed with '" + Replay::Game::CallbackTableSlots() + "'\n";
    const std::string sFrameTime = p.Header().Get(Replay::Game::kFrameTimeKey);
    sOut += "frame period: " + (sFrameTime.empty() ? std::string("not logged") : sFrameTime + " ms") + "\n";

    // The restore points the client's ID at the restored game in D2Net's table (the join's
    // AssignClientToToken); single player's ID 0 is D2Net's default token, put back at the end.
    const uint32_t nDefaultToken = D2Net::Game::Server::QServerGetClientGameToken(0);
    Session s;
    s.pGame = EngineTest::CreateGame("replay-original", 0, true, 1);
    REQUIRE(s.pGame);
    Replay::Game::EmptyForRestore(s.pGame);
    const Replay::Game::RestoreReport tRestore = Replay::Game::RestoreFrameZero(p, s.pGame);
    sOut += "restore:\n" + tRestore.Text();
    MESSAGE(tRestore.Text());
    REQUIRE_MESSAGE(tRestore.bOk, tRestore.Text());
    p.RestoreShared(Replay::Game::FrameGlobals());
    s.pClient = s.pGame->pClient;
    REQUIRE_MESSAGE(s.pClient, "the restored game has no client");
    const uint32_t nClientId = s.pClient->nClientNo;
    {
        ::SGAMEDATA * pFound = D2Game::GAME::Server::FindGameByClientId((int32_t)nClientId);
        REQUIRE_MESSAGE(pFound == s.pGame, "the server does not find the restored game by the client ID " << nClientId);
        D2Game::GAME::Server::Unlock(pFound);
    }

    const Replay::FrameResult tZero = p.FrameZero(s.pGame, false);
    g.bFrameZeroGreen = tZero.Green();
    sOut += "frame zero against the recording: " + std::to_string(tZero.tState.nFields) + " fields differ" +
        (tZero.tState.bShape ? ", shape: " + tZero.tState.sShape : std::string()) + "\n" + tZero.Report(40);

    std::map<std::string, Cause> tCauses;
    std::vector<std::string> aFirst;
    const std::vector<Replay::SharedGlobal> aShared = Replay::Game::FrameGlobals();
    Replay::FrameInputs in;
    Replay::Game::SaveFiles tSaves;
    uint32_t nPackets = 0, nSkipped = 0;
    // Totals over all frames: differing state fields (of them, cells of a grid), outgoing batches
    // that differ, clock reads not served in order, logged reads not made.
    uint64_t nFields = 0, nGridFields = 0, nPacketsOut = 0, nClockOrder = 0, nClockLeft = 0;
    uint64_t nPacketMasked = 0, nUnread = 0;  // bytes and fields 1.14d never writes that differ (not compared)
    uint64_t nIdentityCells = 0, nIdentityCellsSkipped = 0;  // grid cells holding pointers: compared as identities, or not (64-bit)
    uint32_t nOutside = 0;  // outside writes the log carries, written into the game
    // Pointers the recording wrote unresolved, by field (the frames they are in), and those of the
    // last frame replayed: what the recorder's close line counts.
    std::map<std::string, Cause> tUnresolved;
    std::vector<std::string> aLastUnresolved;
    uint32_t nLastFrame = 0;
    while (g.nFrames < nLimit && p.NextFrame(&in)) {
        Replay::Game::Network tNet;
        Replay::Player::SetShared(in.aShared, aShared);
        nOutside += p.ApplyOutside(in.aOutside);
        for (const Replay::PacketIn & pk : in.aPackets) {
            Replay::Player::SetShared(pk.aShared, aShared);
            nOutside += p.ApplyOutside(pk.aOutside);
            memcpy(s.aReceive, pk.aBuffer, sizeof(s.aReceive));
            if (pk.nForm == 1) {
                D2Game::GAME::CCmd::ProcessClientMessageGameSetup((D2GSClientMsgEnvelopeStrc *)s.aReceive, (int32_t)pk.nSize);
                nPackets++;
            } else if (pk.nForm == 2) {
                D2Game::GAME::CCmd::ProcessClientMessage((char *)s.aReceive, pk.nSize);
                nPackets++;
            } else if (pk.nForm == 3) {
                D2Game::GAME::Server::ProcessClientMessageSystem(s.aReceive, (int32_t)pk.nSize);
                nPackets++;
            } else {
                nSkipped++;
                Count(tCauses, "input: packet form " + std::to_string(pk.nForm) + " not fed", in.nGameFrame,
                    "client " + std::to_string(pk.nClientId) + " size " + std::to_string(pk.nSize));
            }
        }
        nOutside += p.ApplyOutside(in.aOutsideLast);
        s.pGame->dwStatsTick = 0x400;
        D2Game::GAME::Server::ServerGameLoop(s.pGame);
        const std::vector<Replay::PacketOut> aOut = s.Flush(tNet);
        const Replay::FrameResult r = p.EndFrame(s.pGame, aOut, false);
        g.nFrames++;
        g.nStaleReads += (uint32_t)r.aStaleReads.size();
        nPacketMasked += r.nPacketMasked;
        nUnread += r.tState.nUnread;
        nIdentityCells += r.tState.nIdentityCells;
        nIdentityCellsSkipped += r.tState.nIdentityCellsSkipped;
        for (const std::string & sPath : r.tState.aUnresolved) {
            Count(tUnresolved, CauseOf(sPath), r.nGameFrame, sPath);
        }
        aLastUnresolved = r.tState.aUnresolved;
        nLastFrame = r.nGameFrame;

        // The frame's saves against the recorded ones, in order.
        const std::vector<Replay::FileOut> aWritten = tSaves.Take();
        const std::vector<Replay::FileOut> & aRecorded = p.ExpectedFiles();
        g.nSavesRecorded += (uint32_t)aRecorded.size();
        g.nSavesWritten += (uint32_t)aWritten.size();
        for (size_t i = 0; i < aRecorded.size() || i < aWritten.size(); i++) {
            std::string sWhat;
            if (i < aRecorded.size() && i < aWritten.size()) {
                const Replay::FileCompare c = Replay::CompareFile(aRecorded[i], aWritten[i]);
                if (c.bEqual) {
                    g.nSavesEqual++;
                    continue;
                }
                sWhat = aRecorded[i].sName + " " + std::to_string(aRecorded[i].aBytes.size()) + " bytes recorded, " +
                    std::to_string(aWritten[i].aBytes.size()) + " written: " + c.Text();
            } else if (i < aRecorded.size()) {
                sWhat = aRecorded[i].sName + " " + std::to_string(aRecorded[i].aBytes.size()) + " bytes recorded, not written";
            } else {
                sWhat = aWritten[i].sName + " " + std::to_string(aWritten[i].aBytes.size()) + " bytes written, not recorded";
            }
            g.sSaves += "  game frame " + std::to_string(r.nGameFrame) + ", file " + std::to_string(i) + ": " + sWhat + "\n";
        }

        if (g.nFrames % 500 == 0) {
            fprintf(stderr, "replay: %u frames, %u green\n", g.nFrames, g.nGreen);
        }
        if (r.Green()) {
            g.nGreen++;
            continue;
        }
        if (!g.nFirstRed) {
            g.nFirstRed = r.nGameFrame;
        }
        nFields += r.tState.nFields;
        nPacketsOut += r.nPacketMismatches;
        nClockOrder += r.nClockMismatches;
        nClockLeft += r.nClockLeft;
        for (const Replay::Mismatch & m : r.tState.aMismatches) {
            nGridFields += m.sPath.find("->pCellsFlags[") != std::string::npos;
            Count(tCauses, "state: " + CauseOf(m.sPath), r.nGameFrame, m.sPath + " recorded " + m.sRecorded + ", live " + m.sLive);
        }
        if (r.tState.bShape) {
            Count(tCauses, "shape: object set or pointer", r.nGameFrame, r.tState.sShape.substr(0, 300));
        }
        for (const Replay::StaleRead & x : r.aStaleReads) {
            Count(tCauses, "stale read: " + x.sField + " by " + x.sReader, x.nFrame, x.Text());
        }
        if (r.nPacketMismatches) {
            Count(tCauses, "packets out", r.nGameFrame, r.sPacketReport.substr(0, 300));
        }
        if (r.nClockMismatches) {
            Count(tCauses, "clock: read not served in order", r.nGameFrame, r.sClockFirst);
        }
        if (r.nClockLeft) {
            Count(tCauses, "clock: logged read not made", r.nGameFrame,
                std::to_string(r.nClockLeft) + " left" + (r.sClockLeftCallers.empty() ? std::string() : ", returned to " + r.sClockLeftCallers));
        }
        if (aFirst.size() < 3) {
            aFirst.push_back("game frame " + std::to_string(r.nGameFrame) + ":\n" + r.Report(40));
        }
    }

    std::vector<std::pair<std::string, Cause>> aCauses(tCauses.begin(), tCauses.end());
    std::sort(aCauses.begin(), aCauses.end(), [](const auto & a, const auto & b) {
        return a.second.nFirstFrame != b.second.nFirstFrame ? a.second.nFirstFrame < b.second.nFirstFrame : a.first < b.first;
    });
    char szLine[256];
    snprintf(szLine, sizeof(szLine), "frames %u, green %u, first red game frame %u, packets fed %u, not fed %u\n", g.nFrames, g.nGreen,
        g.nFirstRed, nPackets, nSkipped);
    std::string sSummary = szLine;
    snprintf(szLine, sizeof(szLine), "log version %u%s, outside writes applied %u (not found %u)\n", p.Header().nVersion,
        p.LinearWindows() ? ", windows written as the elements after their start (compared where they overlap)" : "", nOutside,
        p.OutsideFailed());
    sSummary += szLine;
    snprintf(szLine, sizeof(szLine), "totals: %llu state fields differ (%llu of them grid cells), %llu outgoing batches, %llu clock reads out of order, %llu logged reads not made\n",
        (unsigned long long)nFields, (unsigned long long)nGridFields, (unsigned long long)nPacketsOut, (unsigned long long)nClockOrder,
        (unsigned long long)nClockLeft);
    sSummary += szLine;
    uint32_t nMasks = 0;
    Replay::PacketMasks(&nMasks);
    snprintf(szLine, sizeof(szLine), "not compared: %llu outgoing packet bytes 1.14d never writes (%u packet masks), %llu fields labelled unread\n",
        (unsigned long long)nPacketMasked, nMasks, (unsigned long long)nUnread);
    sSummary += szLine;
    snprintf(szLine, sizeof(szLine), "grid cells holding pointers: %llu compared as identities, %llu not compared (pointer-sized on this target)\n",
        (unsigned long long)nIdentityCells, (unsigned long long)nIdentityCellsSkipped);
    sSummary += szLine;
    snprintf(szLine, sizeof(szLine), "stale reads: %u reads through a pointer labelled stale that held a freed or another object\n", g.nStaleReads);
    sSummary += szLine;
    snprintf(szLine, sizeof(szLine), "saves: recorded %u, written %u, equal %u\n", g.nSavesRecorded, g.nSavesWritten, g.nSavesEqual);
    sSummary += szLine + g.sSaves;
    std::map<std::string, uint32_t> tLast;
    for (const std::string & sPath : aLastUnresolved) {
        tLast[CauseOf(sPath)]++;
    }
    snprintf(szLine, sizeof(szLine), "recorded unresolved pointers: %zu at the last frame (game frame %u); by field (first frame, frames, at the last frame, first example):\n",
        aLastUnresolved.size(), nLastFrame);
    sSummary += szLine;
    for (const auto & kv : tUnresolved) {
        snprintf(szLine, sizeof(szLine), "  %6u %6u %4u  ", kv.second.nFirstFrame, kv.second.nFrames, tLast.count(kv.first) ? tLast[kv.first] : 0);
        sSummary += szLine + kv.first + "\n      " + kv.second.sExample + "\n";
    }
    sSummary += "causes (first frame, frames, cause, first example):\n";
    for (const auto & kv : aCauses) {
        snprintf(szLine, sizeof(szLine), "  %6u %6u  ", kv.second.nFirstFrame, kv.second.nFrames);
        sSummary += szLine + kv.first + "\n      " + kv.second.sExample + "\n";
    }
    sOut += sSummary;
    for (const std::string & sFrame : aFirst) {
        sOut += sFrame;
    }
    g.sSummary = sSummary;
    g.sReport = sOut;
    // The player leaves as Session::Leave has it, by the recorded client ID, when the log ended
    // with it in the game (a log that ends at the leave has freed it); after the report, so a fault
    // in the leave does not take the report with it. Its saves there have no recorded counterpart.
    s.pClient = nullptr;
    for (D2ClientStrc * pc = s.pGame->pClient; pc; pc = pc->pNext) {
        if (pc->nClientNo == nClientId) {
            s.pClient = pc;
        }
    }
    if (s.pClient) {
        if (D2UnitStrc * pUnit = Clients::ClientGetControlUnit(s.pClient, 1)) {
            D2GamePlayersTest::ClearUnitCollision(pUnit);
        }
        Clients::CleanUpClient(s.pGame, nClientId, 0);
        s.pClient = nullptr;
    }
    g.bClosed = EngineTest::CloseGame(s.pGame);
    s.pGame = nullptr;
    D2Net::Game::Server::AssignClientToToken(0, nDefaultToken);
    return g;
}

void WriteReport(const char * szEnv, const std::string & sText) {
    const char * szReport = getenv(szEnv);
    if (szReport && *szReport) {
        if (FILE * f = fopen(szReport, "w")) {
            fwrite(sText.data(), 1, sText.size(), f);
            fclose(f);
        }
    }
}

// A session folder replayed log by log, in the order they were written (Replay::SessionLogs).
struct SessionRun {
    std::vector<OriginalGame> aGames;
    std::string sReport;   // a line per game, the session's totals, then each game's report
    std::string sSummary;  // a line per game and the totals
};

SessionRun ReplaySession(const std::string & sFolder, uint32_t nLimit) {
    SessionRun out;
    const std::vector<std::string> aLogs = Replay::SessionLogs(sFolder);
    uint32_t nFrames = 0, nGreen = 0, nRecorded = 0, nWritten = 0, nEqual = 0, nGamesEqual = 0, nStaleReads = 0;
    std::string sGames;
    for (size_t i = 0; i < aLogs.size(); i++) {
        fprintf(stderr, "replay session: game %zu of %zu, %s\n", i + 1, aLogs.size(), aLogs[i].c_str());
        out.aGames.push_back(ReplayOriginal(aLogs[i], nLimit));
        const OriginalGame & g = out.aGames.back();
        nFrames += g.nFrames;
        nGreen += g.nGreen;
        nStaleReads += g.nStaleReads;
        nRecorded += g.nSavesRecorded;
        nWritten += g.nSavesWritten;
        nEqual += g.nSavesEqual;
        nGamesEqual += g.SavesEqual();
        sGames += "game " + std::to_string(i + 1) + " " + g.sLog + ": " + g.Line() + "\n" + g.sSaves;
    }
    char sz[256];
    snprintf(sz, sizeof(sz), "session: %zu games, frames %u, green %u; saves recorded %u, written %u, equal %u; games with every save equal %u; stale reads %u\n",
        aLogs.size(), nFrames, nGreen, nRecorded, nWritten, nEqual, nGamesEqual, nStaleReads);
    out.sSummary = sGames + sz;
    out.sReport = out.sSummary;
    for (size_t i = 0; i < out.aGames.size(); i++) {
        out.sReport += "\n== game " + std::to_string(i + 1) + "\n" + out.aGames[i].sReport;
    }
    return out;
}

uint32_t FrameLimit() {
    const char * szLimit = getenv("REDIVIVUS_ORIGINAL_REPLAY_FRAMES");
    return szLimit && *szLimit ? (uint32_t)strtoul(szLimit, nullptr, 10) : 0xffffffffu;
}

}  // namespace

// A log recorded from the original Game.exe, named by REDIVIVUS_ORIGINAL_REPLAY; skipped without
// it. Such logs hold Blizzard's game state and live outside this repository
// (docs/analysis/integration-phase0/recordings in the workspace). REDIVIVUS_ORIGINAL_REPLAY_FRAMES
// limits the frames; REDIVIVUS_ORIGINAL_REPLAY_REPORT names a file for the full report (the
// mismatches by cause, the saves, the first frames in full).
TEST_CASE_FIXTURE(ReplayIsolation, "replay: a log recorded from the original Game.exe") {
    TreeHostScope tHost;
    const char * szLog = getenv("REDIVIVUS_ORIGINAL_REPLAY");
    if (!szLog || !*szLog) {
        MESSAGE("REDIVIVUS_ORIGINAL_REPLAY not set: skipped");
        return;
    }
    const OriginalGame g = ReplayOriginal(szLog, FrameLimit());
    WriteReport("REDIVIVUS_ORIGINAL_REPLAY_REPORT", g.sReport);
    MESSAGE(g.sSummary);
    fprintf(stderr, "%s", g.sSummary.c_str());
    CHECK(g.bClosed);
    CHECK_MESSAGE(g.bFrameZeroGreen, "frame zero differs from the recording after the restore");
    CHECK_MESSAGE(g.nGreen == g.nFrames, "frames that differ from the recording: " << g.nFrames - g.nGreen);
    CHECK_MESSAGE(g.SavesEqual(), "saves: " << g.Line());
}

// A session recorded from the original Game.exe: the folder REDIVIVUS_ORIGINAL_SESSION names, whose
// logs one process wrote one per game as Charon's bot left a game and made the next. Skipped
// without it. Each log is replayed as the case above replays one, in the order they were written;
// the report gives each game's frames and saves and the session's totals.
// REDIVIVUS_ORIGINAL_SESSION_REPORT names a file for it (each game's full report after it);
// REDIVIVUS_ORIGINAL_REPLAY_FRAMES limits each game's frames.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: a session of logs recorded from the original Game.exe") {
    TreeHostScope tHost;
    const char * szFolder = getenv("REDIVIVUS_ORIGINAL_SESSION");
    if (!szFolder || !*szFolder) {
        MESSAGE("REDIVIVUS_ORIGINAL_SESSION not set: skipped");
        return;
    }
    const SessionRun t = ReplaySession(szFolder, FrameLimit());
    WriteReport("REDIVIVUS_ORIGINAL_SESSION_REPORT", t.sReport);
    MESSAGE(t.sSummary);
    fprintf(stderr, "%s", t.sSummary.c_str());
    REQUIRE_MESSAGE(!t.aGames.empty(), "no .d2rplay logs in " << szFolder);
    for (const OriginalGame & g : t.aGames) {
        CHECK(g.bClosed);
        CHECK_MESSAGE(g.bFrameZeroGreen, g.sLog << ": frame zero differs from the recording after the restore");
        CHECK_MESSAGE(g.nGreen == g.nFrames, g.sLog << ": frames that differ from the recording: " << g.nFrames - g.nGreen);
        CHECK_MESSAGE(g.SavesEqual(), g.sLog << ": saves: " << g.Line());
    }
}

namespace {

// A folder of the temp directory, made and removed by the case.
std::string MakeFolder(const char * szName) {
    std::string s = LogPath(szName);
    s.resize(s.size() - 4);  // no ".log"
#ifdef _WIN32
    CreateDirectoryA(s.c_str(), nullptr);
    return s + "\\";
#else
    mkdir(s.c_str(), 0755);
    return s + "/";
#endif
}

void RemoveFolder(const std::string & sFolder, const std::vector<std::string> & aFiles) {
    for (const std::string & f : aFiles) {
        remove((sFolder + f).c_str());
    }
    std::string s = sFolder;
    s.pop_back();
#ifdef _WIN32
    RemoveDirectoryA(s.c_str());
#else
    rmdir(s.c_str());
#endif
}

// A log as a format 4 writer lays it out, whatever format it was written in: its records' bytes then
// stand in the file as they are, so a save's bytes can be found and changed there.
std::vector<uint8_t> LogAsFormat4(const std::string & sPath) {
    Replay::LogHeader h;
    std::vector<Replay::LogRecord> a;
    std::string sError;
    if (!Replay::ReadLog(sPath, &h, &a, &sError)) {
        return {};
    }
    return Format4(h, a);
}

std::vector<uint8_t> ReadBytes(const std::string & sPath) {
    std::vector<uint8_t> a;
    if (FILE * f = fopen(sPath.c_str(), "rb")) {
        uint8_t b[65536];
        size_t n;
        while ((n = fread(b, 1, sizeof(b), f)) > 0) {
            a.insert(a.end(), b, b + n);
        }
        fclose(f);
    }
    return a;
}

// The .d2s checksum as the format defines it (server_test.c has the same rule): every byte added
// to the sum rotated left by one, the checksum field itself (0x0c..0x0f) taken as zero.
uint32_t D2sChecksum(const std::vector<uint8_t> & a) {
    uint32_t n = 0;
    for (size_t i = 0; i < a.size(); i++) {
        n = ((n << 1) | (n >> 31)) + (i >= 0x0c && i < 0x10 ? 0 : a[i]);
    }
    return n;
}

uint32_t U32At(const std::vector<uint8_t> & a, size_t n) {
    return (uint32_t)a[n] | (uint32_t)a[n + 1] << 8 | (uint32_t)a[n + 2] << 16 | (uint32_t)a[n + 3] << 24;
}

// The dequeue buffer HandleAnyIncomingPacket hands on (ReplayLog.h, form 1 + mode): the client ID,
// then the packet.
std::vector<uint8_t> Dequeued(uint32_t nClientId, const std::vector<uint8_t> & aPacket) {
    std::vector<uint8_t> a(Replay::kPacketBufferSize, 0);
    memcpy(a.data(), &nClientId, 4);
    memcpy(a.data() + 4, aPacket.data(), aPacket.size());
    return a;
}

// One game of a single-player session as Game.exe's own runs it, recorded by this tree's recorder
// the way Charon records the original: no host callback table, single player's client 0 on D2Net's
// default token, each packet fed where HandleAnyIncomingPacket hands it on (in game: mode 1,
// CCmd::ProcessClientMessage; the leave: mode 0, ProcessClientMessageGameSetup) and logged with its
// form, each frame as SrvProcessAllGames runs it, then the flush. The last frame takes the leave
// (D2GS_LEAVEGAME, 'i'): LeaveServer2 saves the character and frees the client, and each save
// SaveToFile writes is logged as the recorded file write (Replay::Game::SaveFiles stands in for the
// disk, as Charon logs the fwrite). nWalk: the frame the walk goes in; nFrames: frames after frame
// zero, the leave in the last.
bool RecordGameOfSession(const std::string & sPath, const char * szGame, int nWalk, int nFrames, int32_t nDx) {
    EngineTest::NoBattleNetScope tNoRealm;
    const uint32_t nDefaultToken = D2Net::Game::Server::QServerGetClientGameToken(0);
    Session s;
    if (!s.Join(szGame, 0)) {
        return false;
    }
    s.pGame->nGameType = SGAMETYPE_SINGLEPLAYER;
    D2Net::Game::Server::AssignClientToToken(0, s.pGame->m_hashval);
    TreeRecorder r;
    if (!r.Open(sPath)) {
        return false;
    }
    r.FrameZero(s.pGame);
    Replay::Game::SaveFiles tSaves;
    const uint32_t x = (uint32_t)(s.X() + nDx), y = (uint32_t)s.Y();
    for (int f = 0; f < nFrames; f++) {
        Replay::Game::Network tNet;
        r.BeginFrame(s.pGame);
        if (f == nWalk) {
            const std::vector<uint8_t> a = Dequeued(0, Pkt(0x01).U16(x).U16(y + 2).a);
            memcpy(s.aReceive, a.data(), a.size());
            r.r.Packet(0, s.aReceive, 5, 2);
            D2Game::GAME::CCmd::ProcessClientMessage((char *)s.aReceive, 5);
        }
        if (f == nFrames - 1) {
            (void)s.pWild.release();  // the leave frees the player the scope would move back
            const std::vector<uint8_t> a = Dequeued(0, {(uint8_t)'i'});
            memcpy(s.aReceive, a.data(), a.size());
            r.r.Packet(0, s.aReceive, 1, 1);
            D2Game::GAME::CCmd::ProcessClientMessageGameSetup((D2GSClientMsgEnvelopeStrc *)s.aReceive, 1);
            s.pClient = nullptr;
            s.pUnit = nullptr;
        }
        s.pGame->dwStatsTick = 0x400;
        D2Game::GAME::Server::ServerGameLoop(s.pGame);
        r.Outgoing(s.Flush(tNet));
        for (const Replay::FileOut & w : tSaves.Take()) {
            r.r.FileWrite(w.sName, w.aBytes.data(), (uint32_t)w.aBytes.size());
        }
        r.EndFrame(s.pGame);
    }
    uint32_t nLogFrames = 0;
    uint64_t nBytes = 0;
    r.End(&nLogFrames, &nBytes);
    const bool bLeft = s.pGame->pClient == nullptr;
    const bool bClosed = s.Leave();
    D2Net::Game::Server::AssignClientToToken(0, nDefaultToken);
    return bLeft && bClosed && nLogFrames == (uint32_t)nFrames;
}

// The file writes a log carries: where each payload's bytes start in the file, and the bytes.
std::vector<std::pair<size_t, std::vector<uint8_t>>> LoggedFiles(const std::vector<uint8_t> & aLog) {
    std::vector<std::pair<size_t, std::vector<uint8_t>>> out;
    size_t nHeader = 0;
    const auto aEnds = RecordEnds(aLog, &nHeader);
    size_t nStart = nHeader;
    for (const auto & e : aEnds) {
        if (e.first == Replay::Tag::FileWrite) {
            Replay::Reader rd(aLog.data() + nStart + 5, e.second - nStart - 5);
            rd.Str();
            const uint32_t n = rd.U32();
            const size_t nAt = nStart + 5 + rd.At();
            out.emplace_back(nAt, std::vector<uint8_t>(aLog.begin() + (long)nAt, aLog.begin() + (long)(nAt + n)));
        }
        nStart = e.second;
    }
    return out;
}

}  // namespace

TEST_CASE("replay: a session's logs are taken in the order they were written") {
    std::vector<std::string> a = {"/s/1797000001-1.d2rplay", "/s/1797000000-10.d2rplay", "/s/1797000000-9.d2rplay",
                                  "/s/1797000000-2.d2rplay"};
    std::sort(a.begin(), a.end(), Replay::SessionLogBefore);
    CHECK(a == std::vector<std::string>{"/s/1797000000-2.d2rplay", "/s/1797000000-9.d2rplay", "/s/1797000000-10.d2rplay",
                                        "/s/1797000001-1.d2rplay"});
}

// Two games of one session, as Charon's bot plays them: one log each, named as Charon names them,
// replayed log by log. Each game's frames compare green, and each save the replay's server writes
// at the leave equals the recorded one. What the saves are compared with is what the log holds,
// checked here against the .d2s format alone (signature, version, size, checksum, name), never
// made again by this tree's code; a byte of one recorded save changed in a copy of the session is
// found at that byte, in that game only.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: a session replays log by log, and each game's saves compare with the recorded ones") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    const std::string sFolder = MakeFolder("session");
    // Charon's names: <seconds>-<n>.d2rplay. -10 after -9 only by number. The notes file is no log.
    const std::vector<std::string> aNames = {"1797000000-9.d2rplay", "1797000000-10.d2rplay", "recorder.txt"};
    REQUIRE(RecordGameOfSession(sFolder + aNames[0], "replay-sess-1", 4, 30, 6));
    REQUIRE(RecordGameOfSession(sFolder + aNames[1], "replay-sess-2", 6, 40, -6));
    if (FILE * f = fopen((sFolder + aNames[2]).c_str(), "w")) {
        fputs("recording to this folder\n", f);
        fclose(f);
    }
    CHECK(Replay::SessionLogs(sFolder) == std::vector<std::string>{sFolder + aNames[0], sFolder + aNames[1]});

    // The recorded saves: two per game (SaveAllPlayers, then the client's clean-up), each a .d2s.
    std::vector<std::vector<uint8_t>> aLogs;
    for (int i = 0; i < 2; i++) {
        aLogs.push_back(LogAsFormat4(sFolder + aNames[i]));
        const auto aFiles = LoggedFiles(aLogs.back());
        REQUIRE(aFiles.size() == 2);
        for (const auto & t : aFiles) {
            const std::vector<uint8_t> & d = t.second;
            REQUIRE(d.size() > 0x30);
            CHECK(U32At(d, 0) == 0xaa55aa55u);
            CHECK(U32At(d, 4) == 0x60u);
            CHECK(U32At(d, 8) == d.size());
            CHECK(U32At(d, 0x0c) == D2sChecksum(d));
            CHECK(memcmp(&d[0x14], "Replayer", 9) == 0);
        }
    }

    const SessionRun t = ReplaySession(sFolder, 0xffffffffu);
    MESSAGE(t.sSummary);
    REQUIRE(t.aGames.size() == 2);
    CHECK(t.aGames[0].sLog == sFolder + aNames[0]);
    for (const OriginalGame & g : t.aGames) {
        CHECK(g.bClosed);
        CHECK(g.bFrameZeroGreen);
        CHECK(g.nGreen == g.nFrames);
        CHECK(g.nSavesRecorded == 2);
        CHECK(g.nSavesWritten == 2);
        CHECK(g.nSavesEqual == 2);
    }
    CHECK(t.aGames[0].nFrames == 30);
    CHECK(t.aGames[1].nFrames == 40);

    // The same session with byte 0x2b (the character's level) of game 2's first recorded save
    // changed: game 2's first save differs there, one byte, and nothing else does. Both logs of
    // this copy are format 4, as an older recorder wrote them.
    const std::string sChanged = MakeFolder("session-changed");
    {
        std::vector<uint8_t> a = aLogs[1];
        const auto aFiles = LoggedFiles(a);
        a[aFiles[0].first + 0x2b] ^= 0x40;
        REQUIRE(WriteBytes(sChanged + aNames[1], a, a.size()));
        REQUIRE(WriteBytes(sChanged + aNames[0], aLogs[0], aLogs[0].size()));
    }
    const SessionRun c = ReplaySession(sChanged, 0xffffffffu);
    MESSAGE(c.sSummary);
    REQUIRE(c.aGames.size() == 2);
    CHECK(c.aGames[0].SavesEqual());
    CHECK(c.aGames[1].nSavesEqual == 1);
    CHECK(c.aGames[1].nGreen == c.aGames[1].nFrames);
    CHECK(c.aGames[1].sSaves.find("file 0: save.d2s") != std::string::npos);
    CHECK(c.aGames[1].sSaves.find("differs from byte 43 (0x2b), 1 bytes differ") != std::string::npos);
    CHECK(c.sSummary.find("saves recorded 4, written 4, equal 3; games with every save equal 1") != std::string::npos);

    if (!getenv("REPLAY_KEEP_LOG")) {
        RemoveFolder(sFolder, aNames);
        RemoveFolder(sChanged, {aNames[0], aNames[1]});
    }
}

// The frame period (Frames_TimeBetweenFrames, 1.14d 0x883d60) is in the log's header and in frame
// zero's shared globals, from the tree's recorder and (i686 Windows) from the recorder DLL, at the
// value SetFrameRate gave it: Charon's TargetFPS 175 is 1000 / 175 = 5 ms.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: the frame period is logged in the header and with the shared globals") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    D2Game::GAME::Server::SetFrameRate(175);
    auto Check = [](const std::string & sPath) {
        Replay::LogHeader h;
        std::vector<Replay::LogRecord> a;
        std::string sError;
        REQUIRE_MESSAGE(Replay::ReadLog(sPath, &h, &a, &sError), sError);
        CHECK(h.Get(Replay::Game::kFrameTimeKey) == "5");
        bool bShared = false;
        for (const Replay::LogRecord & x : a) {
            if (x.eTag != Replay::Tag::Shared) {
                continue;
            }
            Replay::Reader rd(x.aPayload);
            for (uint32_t i = 0, n = rd.U32(); i < n && !rd.Bad(); i++) {
                const std::string sName = rd.Str();
                const uint32_t nSize = rd.U32();
                const uint8_t * p = rd.Raw(nSize);
                if (sName == Replay::Game::kFrameTimeKey && nSize == 4 && p) {
                    bShared = p[0] == 5 && !p[1] && !p[2] && !p[3];
                }
            }
            break;  // frame zero's
        }
        CHECK(bShared);
    };
    auto RecordShort = [](auto & r, const std::string & sPath) {
        REQUIRE(r.Open(sPath));
        Session s;
        REQUIRE(s.Join("replay-fps"));
        r.FrameZero(s.pGame);
        uint32_t nFrames = 0;
        uint64_t nBytes = 0;
        r.End(&nFrames, &nBytes);
        CHECK(s.Leave());
    };
    const std::string sTree = LogPath("frametime-tree");
    {
        TreeRecorder r;
        RecordShort(r, sTree);
    }
    Check(sTree);
    remove(sTree.c_str());
#if defined(_WIN32) && defined(__i386__)
    const std::string sDll = LogPath("frametime-dll");
    {
        DllRecorder d;
        RecordShort(d, sDll);
    }
    Check(sDll);
    remove(sDll.c_str());
#endif
    D2Game::GAME::Server::SetFrameRate(25);
}

// Memory 1.14d takes that nothing wrote (Redivivus/Replay/ReplayUnwritten.h) is an input. The
// tree's recorder logs the region the game's hook hands it at a site; a replay writes the logged
// bytes into the part the site says is never written, at the same site and in order, and leaves
// the written part to its game. The values are a recording's: the stack an AI command struct held
// past the argument ThinkFallen sets (rec6 game 1, frame 1579), and an NPC interaction node's pool
// bytes. A log whose header does not say it logged them is replayed with the game's own bytes.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: memory 1.14d never wrote is logged where it is taken and served there") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    const int32_t aStack[5] = {1, 0x0309007c, 0x032c1900, 0x0022f838, 0x0309007c};
    const uint8_t aPool[4] = {0x00, 0x40, 0x2f, 0x06};
    auto RecordTwo = [&](const std::string & sPath, bool bCapture) {
        Replay::Recorder r;
        r.bCaptureUnwritten = bCapture;
        REQUIRE(r.Open(sPath, Config()));
        Session s;
        REQUIRE(s.Join("replay-unwr"));
        r.FrameZero(s.pGame, (uint32_t)s.pGame->dwGameFrame, Replay::Game::SharedGlobals());
        CHECK((D2Game::gpfnUnwrittenHook != nullptr) == bCapture);
        for (int f = 0; f < 2; f++) {
            r.BeginFrame((uint32_t)s.pGame->dwGameFrame);
            if (f == 1) {
                D2MonsterAiCmdStrc t;
                memcpy(t.nCmdArg, aStack, sizeof(aStack));
                D2_UNWRITTEN_CMD_ARGS(0x5f04be, t, 1, 4);
                uint8_t aNode[4];
                memcpy(aNode, aPool, sizeof(aNode));
                D2_UNWRITTEN(0x536cf4, aNode, 4u, 0u, 4u);
            }
            s.Frame();
            r.EndFrame(s.pGame, (uint32_t)s.pGame->dwGameFrame);
        }
        r.End();
        CHECK(D2Game::gpfnUnwrittenHook == nullptr);
        CHECK(s.Leave());
    };
    struct Asked {
        D2MonsterAiCmdStrc t;
        uint8_t aNode[4];
    };
    // Replays the log; in its second frame the game asks at the sites in aOrder (0: the command,
    // 1: the node) with its own bytes in both. Returns that frame's result.
    auto Replay2 = [&](const std::string & sPath, std::initializer_list<int> aOrder, Asked * pOut, bool * pbServes) {
        Replay::Player p;
        std::string sError;
        REQUIRE_MESSAGE(p.Open(sPath, &sError), sError);
        *pbServes = p.ServesUnwritten();
        Session s;
        REQUIRE(s.Join("replay-unwr2"));
        Replay::FrameInputs in;
        Replay::FrameResult r;
        for (int f = 0; f < 2; f++) {
            REQUIRE(p.NextFrame(&in));
            if (f == 1) {
                for (int k = 0; k < 4; k++) {
                    pOut->t.nCmdArg[k] = 0x7a7a0000 + k;
                }
                pOut->t.nCmdArg[4] = 0x7a7a0004;
                memset(pOut->aNode, 0xEE, sizeof(pOut->aNode));
                for (int k : aOrder) {
                    if (k == 0) {
                        D2_UNWRITTEN_CMD_ARGS(0x5f04be, pOut->t, 1, 4);
                    } else {
                        D2_UNWRITTEN(0x536cf4, pOut->aNode, 4u, 0u, 4u);
                    }
                }
            }
            r = p.EndFrame(s.pGame, {}, false);
            CHECK(D2Game::gpfnUnwrittenHook == nullptr);
        }
        CHECK(s.Leave());
        return r;
    };

    const std::string sPath = LogPath("unwritten");
    RecordTwo(sPath, true);
    {
        Replay::LogHeader h;
        std::vector<Replay::LogRecord> a;
        std::string sError;
        REQUIRE_MESSAGE(Replay::ReadLog(sPath, &h, &a, &sError), sError);
        CHECK(h.Get(Replay::Unwritten::kHeaderKey) == "hook");
        std::vector<std::pair<uint32_t, uint32_t>> aSites;
        for (const Replay::LogRecord & x : a) {
            if (x.eTag == Replay::Tag::Unwritten) {
                Replay::Reader rd(x.aPayload);
                const uint32_t nSite = rd.U32();
                aSites.emplace_back(nSite, rd.U32());
            }
        }
        REQUIRE(aSites.size() == 2);
        CHECK(aSites[0] == std::make_pair(0x5f04beu, 20u));
        CHECK(aSites[1] == std::make_pair(0x536cf4u, 4u));
    }

    // In order: arguments 1..4 and the node take the recording's bytes, argument 0 stays the game's.
    Asked t;
    bool bServes = false;
    Replay::FrameResult r = Replay2(sPath, {0, 1}, &t, &bServes);
    CHECK(bServes);
    CHECK(r.nUnwrittenServed == 2);
    CHECK(r.nUnwrittenMismatches == 0);
    CHECK(r.nUnwrittenLeft == 0);
    CHECK(t.t.nCmdArg[0] == 0x7a7a0000);
    for (int k = 1; k < (int)(sizeof(aStack) / sizeof(aStack[0])); k++) {
        CHECK(t.t.nCmdArg[k] == aStack[k]);
    }
    CHECK(memcmp(t.aNode, aPool, sizeof(aPool)) == 0);

    // The node asked for first and the command never: the node is served out of order, the command
    // is left; both are errors of the frame.
    r = Replay2(sPath, {1}, &t, &bServes);
    CHECK(r.nUnwrittenServed == 1);
    CHECK(r.nUnwrittenMismatches == 1);
    CHECK(r.nUnwrittenLeft == 1);
    CHECK(!r.Green());
    CHECK(memcmp(t.aNode, aPool, sizeof(aPool)) == 0);
    CHECK(r.Report(0).find("unwritten memory at 00536cf4") != std::string::npos);

#if defined(_WIN32) && defined(__i386__)
    // The recorder DLL as Charon drives it (rr_unwritten, the header pair from the host): the
    // same records, served the same way.
    remove(sPath.c_str());
    {
        DllRecorder d;
        d.bUnwritten = true;
        REQUIRE(d.Open(sPath));
        Session s;
        REQUIRE(s.Join("replay-unwr"));
        d.FrameZero(s.pGame);
        for (int f = 0; f < 2; f++) {
            d.BeginFrame(s.pGame);
            if (f == 1) {
                D2MonsterAiCmdStrc t;
                memcpy(t.nCmdArg, aStack, sizeof(aStack));
                D2_UNWRITTEN_CMD_ARGS(0x5f04be, t, 1, 4);
                uint8_t aNode[4];
                memcpy(aNode, aPool, sizeof(aNode));
                D2_UNWRITTEN(0x536cf4, aNode, 4u, 0u, 4u);
            }
            s.Frame();
            d.EndFrame(s.pGame);
        }
        uint32_t nFrames = 0;
        uint64_t nBytes = 0;
        d.End(&nFrames, &nBytes);
        CHECK(D2Game::gpfnUnwrittenHook == nullptr);
        CHECK(s.Leave());
    }
    r = Replay2(sPath, {0, 1}, &t, &bServes);
    CHECK(bServes);
    CHECK(r.nUnwrittenServed == 2);
    CHECK(r.nUnwrittenMismatches == 0);
    CHECK(r.nUnwrittenLeft == 0);
    CHECK(t.t.nCmdArg[0] == 0x7a7a0000);
    CHECK(t.t.nCmdArg[1] == aStack[1]);
    CHECK(t.t.nCmdArg[4] == aStack[4]);
    CHECK(memcmp(t.aNode, aPool, sizeof(aPool)) == 0);
#endif

    // A recorder that logs none says so: nothing is served, the game keeps its bytes.
    remove(sPath.c_str());
    RecordTwo(sPath, false);
    r = Replay2(sPath, {0, 1}, &t, &bServes);
    CHECK(!bServes);
    CHECK(r.nUnwrittenServed == 0);
    CHECK(r.nUnwrittenLeft == 0);
    CHECK(t.t.nCmdArg[1] == 0x7a7a0001);
    CHECK(t.aNode[0] == 0xEE);
    remove(sPath.c_str());
}

// A read through a pointer the schema labels stale (Redivivus/Replay/ReplayStale.h) is a red finding
// of its frame. A replay of a short game, and in its first frame a monster's path aims at a unit
// (type 1, GUID 68) that is then freed, then reallocated as another unit (1/76), and pointed at an
// address no unit has (where a recording's held none). The game's real reader
// GetMissileTargetPosition reads through it; the read through the stored unit is no finding, each
// of the others one, with the field, the reader and the frame. The values are the case's own.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: a read through a stale pointer is red, with the field, the reader and the frame") {
    ENGINE_TEST_REQUIRE_DATA();
    TreeHostScope tHost;
    const std::string sPath = LogPath("stale-read");
    {
        Replay::Recorder r;
        REQUIRE(r.Open(sPath, Config()));
        Session s;
        REQUIRE(s.Join("replay-stale"));
        r.FrameZero(s.pGame, (uint32_t)s.pGame->dwGameFrame, Replay::Game::SharedGlobals());
        for (int f = 0; f < 2; f++) {
            r.BeginFrame((uint32_t)s.pGame->dwGameFrame);
            s.Frame();
            r.EndFrame(s.pGame, (uint32_t)s.pGame->dwGameFrame);
        }
        r.End();
        CHECK(s.Leave());
    }

    // A monster at subtile (5000, 4000) and the missile whose path aims at it.
    D2DynamicPathStrc tTargetPath{};
    tTargetPath.Coords.tSubtile.nPosX = 5000;
    tTargetPath.Coords.tSubtile.nPosY = 4000;
    D2UnitStrc tTarget{};
    tTarget.eUnitType = UNIT_MONSTER;
    tTarget.nUnitGUID = 68;
    tTarget.pPath.pDynamicPath = &tTargetPath;
    D2UnitStrc tMissile{};
    tMissile.eUnitType = UNIT_MISSILE;
    tMissile.nUnitGUID = 900;
    D2DynamicPathStrc tPath{};
    tPath.pOwner = &tMissile;
    tPath.pTargetUnit = &tTarget;
    tPath.eTargetType = UNIT_MONSTER;
    tPath.nTargetGUID = 68;
    D2PathPointStrc tAt{};

    Replay::Player p;
    std::string sError;
    REQUIRE_MESSAGE(p.Open(sPath, &sError), sError);
    Session s;
    REQUIRE(s.Join("replay-stale2"));
    CHECK(D2Common::gpfnStaleReadHook == nullptr);
    p.FrameZero(s.pGame, false);
    REQUIRE(D2Common::gpfnStaleReadHook != nullptr);
    REQUIRE(D2Common::gpfnUnitLifetimeHook != nullptr);

    // The game's allocator tells the player: a unit freed by Free is known freed until reallocated.
    D2UnitStrc * pReal = D2Common::Units::AllocUnit(s.pGame->pMemoryPool, UNIT_OBJECT);
    REQUIRE(pReal);
    CHECK(!p.Stale().Freed(pReal));
    D2Common::Units::Free(pReal);
    CHECK(p.Stale().Freed(pReal));

    Replay::FrameInputs in;
    REQUIRE(p.NextFrame(&in));
    const uint32_t nFrame1 = in.nGameFrame;
    // The stored unit: no finding.
    D2Common::Drlg::Path::GetMissileTargetPosition(&tAt, &tPath);
    CHECK(tAt.nX == 5000);
    CHECK(tAt.nY == 4000);
    // Freed: a finding, once a frame however often it is read.
    D2_UNIT_LIFETIME(&tTarget, 0);
    D2Common::Drlg::Path::GetMissileTargetPosition(&tAt, &tPath);
    D2Common::Drlg::Path::GetMissileTargetPosition(&tAt, &tPath);
    Replay::FrameResult r = p.EndFrame(s.pGame, {}, false);
    REQUIRE(r.aStaleReads.size() == 1);
    CHECK(r.aStaleReads[0].nFrame == nFrame1);
    CHECK(r.aStaleReads[0].sField == "D2DynamicPathStrc.pTargetUnit");
    CHECK(r.aStaleReads[0].sReader == "GetMissileTargetPosition");
    CHECK(r.aStaleReads[0].sWhat == "it holds a freed unit (ours); owner unit 3/900");
    CHECK(!r.Green());
    CHECK(r.Report(0).find("frame " + std::to_string(nFrame1) +
                           ": error: stale read: D2DynamicPathStrc.pTargetUnit read through by GetMissileTargetPosition: it holds a freed "
                           "unit (ours); owner unit 3/900\n") != std::string::npos);

    REQUIRE(p.NextFrame(&in));
    const uint32_t nFrame2 = in.nGameFrame;
    // Reallocated at the address as another unit: ours, and then as the recording's (as if this
    // frame's compare had pointed the slot there; Frame starts the once-a-frame count again).
    D2_UNIT_LIFETIME(&tTarget, 1);
    tTarget.nUnitGUID = 76;
    D2Common::Drlg::Path::GetMissileTargetPosition(&tAt, &tPath);
    p.Stale().Frame(nFrame2);
    p.Stale().Compared({{(uintptr_t)&tPath.pTargetUnit, (uintptr_t)&tTarget}});
    D2Common::Drlg::Path::GetMissileTargetPosition(&tAt, &tPath);
    // No unit at the address: where the recording's held none (only the hook; nothing to read there).
    tPath.pTargetUnit = (D2UnitStrc *)Replay::StaleNowhere();
    D2_STALE_TARGET_READ("CalcPath", &tPath);
    // A null target is no read.
    tPath.pTargetUnit = nullptr;
    D2_STALE_TARGET_READ("CalcPath", &tPath);
    r = p.EndFrame(s.pGame, {}, false);
    REQUIRE(r.aStaleReads.size() == 3);
    CHECK(r.aStaleReads[0].nFrame == nFrame2);
    CHECK(r.aStaleReads[0].sWhat == "it holds unit 1/76, the record stored 1/68 (ours); owner unit 3/900");
    CHECK(r.aStaleReads[1].sWhat == "it holds unit 1/76, the record stored 1/68 (the recording's: 1.14d's address held another unit); owner unit 3/900");
    CHECK(r.aStaleReads[2].sReader == "CalcPath");
    CHECK(r.aStaleReads[2].sWhat == "the recording's address held no object (1.14d read freed memory); owner unit 3/900");
    CHECK(!r.Green());
    CHECK(s.Leave());
}

// Nothing after the player: the hooks are null again.
TEST_CASE_FIXTURE(ReplayIsolation, "replay: the stale-read hooks are null outside a replay") {
    CHECK(D2Common::gpfnStaleReadHook == nullptr);
    CHECK(D2Common::gpfnUnitLifetimeHook == nullptr);
}
