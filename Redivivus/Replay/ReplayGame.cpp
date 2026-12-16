// Redivivus' own code, not recovered from any Blizzard binary.
//
// The game's side of a replay (ReplayGame.h): the asset keys of the process-wide data a game
// points into, emptying a new game, and building one from frame zero.
#include "Redivivus/Replay/ReplayGame.h"
#include "Redivivus/Replay/ReplayStale.h"
#include "Redivivus/Replay/ReplayTreeHost.h"
#include "Redivivus/Replay/ReplayUnwritten.h"

#include <stdio.h>
#include <string.h>

#include <map>
#include <mutex>

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2CMP/D2CMP.h"
#include "Source/D2CMP/Pallete.h"
#include "Source/D2CMP/Src/TileProjects.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Common/Drlg/Preset.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/StaleRead.h"
#include "Source/D2Game/D2Game.globals.h"
#include "Source/D2Game/Game/Arena.h"
#include "Source/D2Game/Game/Clients.data.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Monster/MonsterRegion.h"
#include "Source/D2Game/Objects/ObjectsRgn.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Game/Unit/Party.h"
#include "Source/D2Game/Unit/SUnitInactive.h"
#include "Source/D2Game/Unit/sunitproxy.h"
#include "Source/Fog/Memory.h"
#include "Source/Fog/SMem.h"
#include "Source/Fog/Src/LogManager.h"
#include "Source/Fog/Src/LogManager.data.h"
#include "Source/D2Game/Game/Server.data.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Net/Src/Server.h"
#include "Source/D2Game/Unwritten.h"

#include "Source/D2Client/D2BattleNetEventCallbackTable.h"

#if !defined(_MSC_VER) || _MSC_VER >= 1900
// The host accessors of the counters and tables that are file statics in the game (their files
// say why; the VC8 build has none of them).
namespace D2Game::UNIT::SUnit {
uint32_t * HostSeedCounter();
}  // namespace D2Game::UNIT::SUnit
namespace D2Game::Monster::AI {
int * HostMonsterAiCommandCounter();
}  // namespace D2Game::Monster::AI
namespace D2Game::UNIT::SUnitDmg {
uint8_t * HostElementalDamageTypeCallCount();
}  // namespace D2Game::UNIT::SUnitDmg
namespace D2Game::GAME::Server {
unsigned short * HostQServerNextToken();
uint32_t * HostQServerGameTokens(uint32_t * pnCount);
uint32_t * HostFramesTimeBetweenFrames();
}  // namespace D2Game::GAME::Server
namespace D2Game::GAME::Clients {
D2ClientStrc ** HostClientBucketByName(CRITICAL_SECTION ** ppLock);
}  // namespace D2Game::GAME::Clients
namespace D2Game::PLAYER::Player {
int32_t * HostPlayerCountOverride();
}  // namespace D2Game::PLAYER::Player
namespace D2Game::PLAYER::PlayerSave {
extern void (*gpfnSaveFileHook)(const char * szPath, const void * pBytes, uint32_t nSize);
}  // namespace D2Game::PLAYER::PlayerSave
namespace D2Common::Drlg {
unsigned int * HostDrlgLevelPlacementFlags();
}  // namespace D2Common::Drlg
namespace D2Common::Drlg::Preset {
// Preset.cpp: the DS1 cache's head (a host diagnostics accessor of the non-VC8 builds).
D2DrlgFileCacheNodeStrc * DRLGPRESET_GetFileCacheHead();
}  // namespace D2Common::Drlg::Preset
#endif

namespace Replay {

namespace {

// The game's unwritten-memory hook, which the recorder and the player point at themselves
// (ReplayUnwritten.h): given to them when this file is linked, which every build with the game is.
[[maybe_unused]] const bool gbUnwrittenSlot = (Unwritten::gppfnSlot = &D2Game::gpfnUnwrittenHook, true);

// The game's unit lifetime and stale-read hooks, which the player points at itself (ReplayStale.h).
[[maybe_unused]] const bool gbStaleSlots =
    (Stale::gppfnLifetimeSlot = &D2Common::gpfnUnitLifetimeHook, Stale::gppfnReadSlot = &D2Common::gpfnStaleReadHook, true);

// ---------- assets ----------

struct Gossip {
    const char * szQuest;
    const void * pTable;
    size_t nSize;
};

// Each quest file's NPC gossip table (D2QuestDataStrc.pNpcMessages).
const Gossip kGossip[] = {
    {"A1Q0", D2Game::Quests::QUESTS::A1Q0::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A1Q0::aNpcGossipData)},
    {"A1Q1", D2Game::Quests::QUESTS::A1Q1::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A1Q1::aNpcGossipData)},
    {"A1Q2", D2Game::Quests::QUESTS::A1Q2::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A1Q2::aNpcGossipData)},
    {"A1Q3", D2Game::Quests::QUESTS::A1Q3::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A1Q3::aNpcGossipData)},
    {"A1Q4", D2Game::Quests::QUESTS::A1Q4::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A1Q4::aNpcGossipData)},
    {"A1Q5", D2Game::Quests::QUESTS::A1Q5::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A1Q5::aNpcGossipData)},
    {"A1Q6", D2Game::Quests::QUESTS::A1Q6::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A1Q6::aNpcGossipData)},
    {"A1Q7", D2Game::Quests::QUESTS::A1Q7::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A1Q7::aNpcGossipData)},
    {"A2Q0", D2Game::Quests::QUESTS::A2Q0::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A2Q0::aNpcGossipData)},
    {"A2Q1", D2Game::Quests::QUESTS::A2Q1::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A2Q1::aNpcGossipData)},
    {"A2Q2", D2Game::Quests::QUESTS::A2Q2::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A2Q2::aNpcGossipData)},
    {"A2Q3", D2Game::Quests::QUESTS::A2Q3::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A2Q3::aNpcGossipData)},
    {"A2Q4", D2Game::Quests::QUESTS::A2Q4::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A2Q4::aNpcGossipData)},
    {"A2Q5", D2Game::Quests::QUESTS::A2Q5::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A2Q5::aNpcGossipData)},
    {"A2Q6", D2Game::Quests::QUESTS::A2Q6::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A2Q6::aNpcGossipData)},
    {"A2Q7", D2Game::Quests::QUESTS::A2Q7::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A2Q7::aNpcGossipData)},
    {"A2Q8", D2Game::Quests::QUESTS::A2Q8::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A2Q8::aNpcGossipData)},
    {"A3Q0", D2Game::Quests::QUESTS::A3Q0::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A3Q0::aNpcGossipData)},
    {"A3Q1", D2Game::Quests::QUESTS::A3Q1::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A3Q1::aNpcGossipData)},
    {"A3Q2", D2Game::Quests::QUESTS::A3Q2::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A3Q2::aNpcGossipData)},
    {"A3Q3", D2Game::Quests::QUESTS::A3Q3::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A3Q3::aNpcGossipData)},
    {"A3Q4", D2Game::Quests::QUESTS::A3Q4::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A3Q4::aNpcGossipData)},
    {"A3Q5", D2Game::Quests::QUESTS::A3Q5::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A3Q5::aNpcGossipData)},
    {"A3Q6", D2Game::Quests::QUESTS::A3Q6::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A3Q6::aNpcGossipData)},
    {"A4Q0", D2Game::Quests::QUESTS::A4Q0::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A4Q0::aNpcGossipData)},
    {"A4Q1", D2Game::Quests::QUESTS::A4Q1::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A4Q1::aNpcGossipData)},
    {"A4Q2", D2Game::Quests::QUESTS::A4Q2::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A4Q2::aNpcGossipData)},
    {"A4Q3", D2Game::Quests::QUESTS::A4Q3::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A4Q3::aNpcGossipData)},
    {"A4Q4", D2Game::Quests::QUESTS::A4Q4::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A4Q4::aNpcGossipData)},
    {"A5Q1", D2Game::Quests::QUESTS::A5Q1::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A5Q1::aNpcGossipData)},
    {"A5Q2", D2Game::Quests::QUESTS::A5Q2::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A5Q2::aNpcGossipData)},
    {"A5Q3", D2Game::Quests::QUESTS::A5Q3::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A5Q3::aNpcGossipData)},
    {"A5Q4", D2Game::Quests::QUESTS::A5Q4::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A5Q4::aNpcGossipData)},
    {"A5Q5", D2Game::Quests::QUESTS::A5Q5::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A5Q5::aNpcGossipData)},
    {"A5Q6", D2Game::Quests::QUESTS::A5Q6::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::A5Q6::aNpcGossipData)},
    {"Quest37", D2Game::Quests::QUESTS::Quest37::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::Quest37::aNpcGossipData)},
    {"Quest38", D2Game::Quests::QUESTS::Quest38::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::Quest38::aNpcGossipData)},
    {"Quest39", D2Game::Quests::QUESTS::Quest39::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::Quest39::aNpcGossipData)},
    {"Quest40", D2Game::Quests::QUESTS::Quest40::aNpcGossipData, sizeof(D2Game::Quests::QUESTS::Quest40::aNpcGossipData)},
};

// The tile project of each tile entry seen (the lookup walks every loaded project).
std::mutex gTileLock;
std::map<uintptr_t, D2TileLibraryHeaderStrc *> gTileLibraries;

D2TileLibraryHeaderStrc * LibraryOfTile(const void * p) {
    std::lock_guard<std::mutex> l(gTileLock);
    auto it = gTileLibraries.find((uintptr_t)p);
    if (it != gTileLibraries.end()) {
        return it->second;
    }
    D2TileLibraryHeaderStrc * h = D2CMP::Pallete::TileProjectFindLibraryOfTile((D2TileLibraryEntryStrc *)p);
    if (h) {
        gTileLibraries[(uintptr_t)p] = h;
    }
    return h;
}

std::string Name8(const char * sz) {
    size_t n = 0;
    while (n < 8 && sz[n]) {
        n++;
    }
    return std::string(sz, n);
}

}  // namespace

uint32_t TreeServerPacketSize(const uint8_t * p, uint32_t nAvail) {
    // The client splits the server stream with this (ParseReceiveBufferIntoPacketQueues); it only
    // reads the bytes it is given.
    int nSize = 0;
    if (!D2Net::Game::Server::GetIncomingPacketSizeFromTableAndVariableSize((char *)p, nAvail, &nSize) || nSize <= 0) {
        return 0;
    }
    return (uint32_t)nSize;
}

bool AssetKey(const char * szKind, const void * p, std::string * psName, uint32_t * pnIndex, uint32_t * pnOffset) {
    const uintptr_t q = (uintptr_t)p;
    if (!strcmp(szKind, "dt1")) {
        D2TileLibraryHeaderStrc * h = LibraryOfTile(p);
        if (!h) {
            return false;
        }
        const uintptr_t d = q - (uintptr_t)h->pTiles;
        *psName = h->szLibraryName;
        *pnIndex = (uint32_t)(d / sizeof(D2TileLibraryEntryStrc));
        *pnOffset = (uint32_t)(d % sizeof(D2TileLibraryEntryStrc));
        return true;
    }
    if (!strcmp(szKind, "ds1")) {
#if !defined(_MSC_VER) || _MSC_VER >= 1900
        // The low bit may be set (Preset.cpp: a map whose file a preset room took over).
        for (D2DrlgFileCacheNodeStrc * n = D2Common::Drlg::Preset::DRLGPRESET_GetFileCacheHead(); n; n = n->pNext) {
            if ((uintptr_t)n->pDrlgFile == (q & ~(uintptr_t)3)) {
                *psName = n->szName;
                *pnIndex = 0;
                *pnOffset = (uint32_t)(q & 3);
                return true;
            }
        }
#endif
        return false;
    }
    if (!strcmp(szKind, "animdata")) {
        D2AnimDataStrc * a = D2Common::DATATBLS::DataTbls::AnimTblsGet();
        if (!a) {
            return false;
        }
        if (q == (uintptr_t)&a->pDefaultRecord) {
            *psName = "<default>";
            *pnIndex = 1;
            *pnOffset = 0;
            return true;
        }
        if (q < (uintptr_t)a->pRecords) {
            return false;
        }
        *psName = Name8(((const D2AnimDataRecordStrc *)p)->szAnimDataName);
        *pnIndex = 0;
        *pnOffset = (uint32_t)(q - (uintptr_t)a->pRecords);
        return true;
    }
    if (!strcmp(szKind, "gossip")) {
        for (const Gossip & g : kGossip) {
            if (q >= (uintptr_t)g.pTable && q < (uintptr_t)g.pTable + g.nSize) {
                *psName = g.szQuest;
                *pnIndex = 0;
                *pnOffset = (uint32_t)(q - (uintptr_t)g.pTable);
                return true;
            }
        }
        return false;
    }
    return false;
}

void * AssetFind(const char * szKind, const std::string & sName, uint32_t nIndex, uint32_t nOffset, bool bAcquire) {
    if (!strcmp(szKind, "dt1")) {
        D2TileLibraryHashStrc * pHash = nullptr;
        char sz[260];
        snprintf(sz, sizeof(sz), "%s", sName.c_str());
        D2TileLibraryHeaderStrc * h = D2CMP::SRC::TileProjects::Alloc(&pHash, sz);
        if (!h || nIndex >= (uint32_t)h->nTiles) {
            return nullptr;
        }
        return (char *)&h->pTiles[nIndex] + nOffset;
    }
    if (!strcmp(szKind, "ds1")) {
        char sz[260];
        snprintf(sz, sizeof(sz), "%s", sName.c_str());
        D2DrlgFileStrc * f = nullptr;
        if (bAcquire) {
            // The game's own load: the cache's reference the map's free gives back.
            D2Common::Drlg::Preset::AllocDrlgFile(&f, nullptr, sz);
        } else {
#if !defined(_MSC_VER) || _MSC_VER >= 1900
            for (D2DrlgFileCacheNodeStrc * n = D2Common::Drlg::Preset::DRLGPRESET_GetFileCacheHead(); n && !f; n = n->pNext) {
                if (sName == n->szName) {
                    f = n->pDrlgFile;
                }
            }
#endif
        }
        return f ? (void *)((uintptr_t)f + nOffset) : nullptr;
    }
    if (!strcmp(szKind, "animdata")) {
        D2AnimDataStrc * a = D2Common::DATATBLS::DataTbls::AnimTblsGet();
        if (!a) {
            return nullptr;
        }
        if (nIndex == 1) {
            return &a->pDefaultRecord;
        }
        D2AnimDataRecordStrc * r = (D2AnimDataRecordStrc *)((char *)a->pRecords + nOffset);
        return Name8(r->szAnimDataName) == sName ? r : nullptr;
    }
    if (!strcmp(szKind, "gossip")) {
        for (const Gossip & g : kGossip) {
            if (sName == g.szQuest && nOffset < g.nSize) {
                return (char *)g.pTable + nOffset;
            }
        }
        return nullptr;
    }
    return nullptr;
}

namespace Game {

std::vector<SharedGlobal> SharedGlobals() {
    uint32_t nTokens = 0;
    uint32_t * pTokens = D2Game::GAME::Server::HostQServerGameTokens(&nTokens);
    return {
        {"gnSeedCounter", D2Game::UNIT::SUnit::HostSeedCounter(), (uint32_t)sizeof(uint32_t)},
        {"gnMonsterAiCommandCounter", D2Game::Monster::AI::HostMonsterAiCommandCounter(), (uint32_t)sizeof(int)},
        {"gnElementalDamageTypeCallCount", D2Game::UNIT::SUnitDmg::HostElementalDamageTypeCallCount(), (uint32_t)sizeof(uint8_t)},
        {"QServerNextToken", D2Game::GAME::Server::HostQServerNextToken(), (uint32_t)sizeof(unsigned short)},
        {"gaQServerGameTokens", pTokens, nTokens * (uint32_t)sizeof(uint32_t)},
        {"gdwDrlgLevelPlacementFlags", D2Common::Drlg::HostDrlgLevelPlacementFlags(), (uint32_t)sizeof(unsigned int)},
        {"gHighResTimerInitTimestamp", &gHighResTimerInitTimestamp, (uint32_t)sizeof(gHighResTimerInitTimestamp)},
        // The /players count (1.14d 0x883d70): single player's client writes it between turns.
        {"PlayerCountOverride", D2Game::PLAYER::Player::HostPlayerCountOverride(), (uint32_t)sizeof(int32_t)},
        // The frame period (1.14d 0x883d60): Charon's TargetFPS sets it through SetFrameRate.
        {kFrameTimeKey, D2Game::GAME::Server::HostFramesTimeBetweenFrames(), (uint32_t)sizeof(uint32_t)},
    };
}

std::string FrameTime() {
    return std::to_string(*D2Game::GAME::Server::HostFramesTimeBetweenFrames());
}

std::vector<SharedGlobal> FrameGlobals() {
    std::vector<SharedGlobal> a;
    for (SharedGlobal & g : SharedGlobals()) {
        if (g.sName != "QServerNextToken" && g.sName != "gaQServerGameTokens") {
            a.push_back(std::move(g));
        }
    }
    return a;
}

namespace {
Network * gpNetwork = nullptr;
}  // namespace

int32_t NetworkSend(uint8_t, int32_t nClientId, const char * pBytes, uint32_t nSize) {
    Network * n = gpNetwork;
    if (n->m_nFail) {
        n->m_nFail--;
        return 0;
    }
    n->m_aSent.push_back(PacketOut{(uint32_t)nClientId, std::vector<uint8_t>((const uint8_t *)pBytes, (const uint8_t *)pBytes + nSize)});
    return (int32_t)nSize;
}

Network::Network() {
    gpNetwork = this;
    D2Net::Game::Server::gpfnSendPacketHook = NetworkSend;
}

Network::~Network() {
    D2Net::Game::Server::gpfnSendPacketHook = nullptr;
    gpNetwork = nullptr;
}

std::vector<PacketOut> Network::Take() {
    std::vector<PacketOut> a;
    a.swap(m_aSent);
    return a;
}

namespace {
SaveFiles * gpSaveFiles = nullptr;
}  // namespace

void SaveFileWrite(const char *, const void * pBytes, uint32_t nSize) {
    gpSaveFiles->m_aWritten.push_back(FileOut{kSaveFileName, std::vector<uint8_t>((const uint8_t *)pBytes, (const uint8_t *)pBytes + nSize)});
}

SaveFiles::SaveFiles() {
    gpSaveFiles = this;
    D2Game::PLAYER::PlayerSave::gpfnSaveFileHook = SaveFileWrite;
}

SaveFiles::~SaveFiles() {
    D2Game::PLAYER::PlayerSave::gpfnSaveFileHook = nullptr;
    gpSaveFiles = nullptr;
}

std::vector<FileOut> SaveFiles::Take() {
    std::vector<FileOut> a;
    a.swap(m_aWritten);
    return a;
}

void Flush(::SGAMEDATA * pGame) {
    D2Game::GAME::Server::FlushAllClientPackets(pGame, 0);
}

std::string CallbackTableSlots() {
    if (!BattleNetServerService) {
        return "none";
    }
    std::string s;
    const uintptr_t * p = (const uintptr_t *)BattleNetServerService;
    for (size_t i = 0; i < sizeof(D2BattleNetEventCallbackTable) / sizeof(uintptr_t); i++) {
        if (p[i]) {
            char sz[16];
            snprintf(sz, sizeof(sz), "%s0x%02zx", s.empty() ? "" : ",", i * 4);
            s += sz;
        }
    }
    return s.empty() ? "empty" : s;
}

namespace {

int RecordIndex(const Schema & S, const char * szName) {
    for (uint32_t i = 0; i < S.nRecords; i++) {
        if (!strcmp(S.pRecords[i].szName, szName)) {
            return (int)i;
        }
    }
    return -1;
}

// Points every allocator field (infra pMemory / pMemoryPool, in the record or a record embedded in
// it) at the game's pool.
uint32_t PointPools(const Schema & S, uint16_t nRecord, uintptr_t p, void * pPool) {
    uint32_t n = 0;
    const RecordDesc & R = S.pRecords[nRecord];
    for (uint32_t i = 0; i < R.nFields; i++) {
        const FieldDesc & f = R.pFields[i];
        if (f.eKind == FieldKind::Struct) {
            for (uint32_t e = 0; e < f.nCount; e++) {
                n += PointPools(S, (uint16_t)f.nTarget, p + f.nOffset + (uintptr_t)e * f.nElemSize, pPool);
            }
        } else if (f.eKind == FieldKind::Skip && f.eLabel == Label::Infra && f.nElemSize == sizeof(void *) && f.nCount == 1 &&
                   (!strcmp(f.szName, "pMemory") || !strcmp(f.szName, "pMemoryPool"))) {
            memcpy((void *)(p + f.nOffset), &pPool, sizeof(pPool));
            n++;
        }
    }
    return n;
}

void * Alloc(void * pCtx, uint16_t, size_t nBytes) {
    ::SGAMEDATA * pGame = (::SGAMEDATA *)pCtx;
    void * p = Fog::Memory::AllocServerMemory(pGame->pMemoryPool, nBytes ? nBytes : 1, (char *)"Replay/ReplayGame.cpp", __LINE__, 0);
    if (p) {
        memset(p, 0, nBytes);
    }
    return p;
}

}  // namespace

void EmptyForRestore(::SGAMEDATA * pGame) {
    // The engine's own teardown of a game (DestroyGame), but the host's part: the pool, the lock,
    // the token and the name stay.
    D2Game::Monster::MonsterRegion::FreeMonsterRegion(pGame->pMemoryPool, pGame->pMonsterRegion);
    D2Game::Objects::ObjectsRgn::FreeObjectControl(pGame);
    D2Game::Quests::QUESTS::FreeQuestControl(pGame);
    D2Game::UNIT::sunitproxy::FreeNpcControl(pGame);
    D2Game::GAME::Clients::FreeClientList(pGame);
    D2Game::GAME::Level::FreeAllUnits(pGame);
    D2Game::UNIT::SUnitInactive::FreeAllInactiveLists(pGame);
    D2Game::GAME::Event::FreeTimerQueue(pGame);
    D2Game::UNIT::Party::FreePartyControl(pGame);
    D2Game::GAME::Arena::FreeArenaControl(pGame);
    for (int i = 0; i < 5; i++) {
        if (pGame->pAct[i]) {
            D2Common::DUNGEON::Dungeon::FreeAct(pGame->pAct[i]);
            pGame->pAct[i] = nullptr;
        }
    }
    // Every field that is game state goes to zero; the restore writes them all.
    const Schema & S = GeneratedSchema();
    const RecordDesc & R = S.pRecords[S.nRoot];
    for (uint32_t i = 0; i < R.nFields; i++) {
        const FieldDesc & f = R.pFields[i];
        if (f.eKind == FieldKind::Skip && f.eLabel == Label::Infra) {
            continue;
        }
        memset((char *)pGame + f.nOffset, 0, (size_t)f.nElemSize * f.nCount);
    }
}

std::string RestoreReport::Text() const {
    char sz[400];
    snprintf(sz, sizeof(sz),
        "restore: %s%s; %u objects allocated, %u inside others, %u pointers (%u unresolved, %u not found); %u allocator fields, %u clients, "
        "%u rooms' tile projects; windows %u by rows, %u from the elements after their start\n",
        bOk ? "ok" : "failed: ", bOk ? "" : sError.c_str(), tCore.nAllocated, tCore.nInside, tCore.nPointers, tCore.nUnresolved, tCore.nMissing,
        nPoolFields, nClients, nRoomTileProjects, tCore.nWindows, tCore.nWindowsLinear);
    std::string s = sz;
    for (const std::string & m : tCore.aMissing) {
        s += "restore: not found: " + m + "\n";
    }
    return s;
}

namespace {

struct Ctx {
    ::SGAMEDATA * pGame;
    const std::vector<Object> * pObjects;
    RestoreReport * pReport;
};

void BeforeAssets(void * pCtx, const std::vector<uintptr_t> & aAddr) {
    Ctx & c = *(Ctx *)pCtx;
    const Schema & S = GeneratedSchema();
    const int nRoomEx = RecordIndex(S, "D2RoomExStrc");
    const int nDrlg = RecordIndex(S, "D2DrlgStrc");
    for (size_t i = 0; i < aAddr.size(); i++) {
        const Object & o = (*c.pObjects)[i];
        for (uint32_t e = 0; e < o.nCount; e++) {
            if (o.nRecord == (uint16_t)nRoomEx) {
                // The room's tile projects (the DT1 files of its level type), loaded as the
                // room loaded them (RoomTile.cpp InitTileData, flag 0x1000000).
                D2RoomExStrc * p = (D2RoomExStrc *)(aAddr[i] + (uintptr_t)e * sizeof(D2RoomExStrc));
                if (p->eRoomExFlags & 0x1000000) {
                    D2Common::Drlg::InitTileData(p);
                    c.pReport->nRoomTileProjects++;
                }
            } else if (o.nRecord == (uint16_t)nDrlg) {
                D2Common::Drlg::LoadTileProjects((D2DrlgStrc *)(aAddr[i] + (uintptr_t)e * sizeof(D2DrlgStrc)));
            }
        }
    }
}

}  // namespace

RestoreReport RestoreFrameZero(Player & tPlayer, ::SGAMEDATA * pGame, const FunctionTable * pFunctions) {
    RestoreReport rep;
    const Schema & S = GeneratedSchema();
    const std::vector<Object> & aObjects = tPlayer.ExpectedObjects();
    Ctx c{pGame, &aObjects, &rep};
    RestoreHooks h;
    h.pCtx = &c;
    h.pfnAlloc = [](void * pCtx, uint16_t nRecord, size_t nBytes) { return Alloc(((Ctx *)pCtx)->pGame, nRecord, nBytes); };
    h.pFunctions = pFunctions;
    h.pfnBeforeAssets = BeforeAssets;
    rep.tCore = Restore(S, aObjects, tPlayer.ExpectedBlobs(), pGame, h);
    if (!rep.tCore.bOk) {
        rep.sError = rep.tCore.sError;
        return rep;
    }
    const std::vector<uintptr_t> & aAddr = rep.tCore.aAddr;
    // The allocators.
    for (size_t i = 0; i < aAddr.size(); i++) {
        const Object & o = aObjects[i];
        if (o.nRecord == kBytesRecord || i == 0) {
            continue;
        }
        for (uint32_t e = 0; e < o.nCount; e++) {
            rep.nPoolFields += PointPools(S, o.nRecord, aAddr[i] + (uintptr_t)e * S.pRecords[o.nRecord].nSize, pGame->pMemoryPool);
        }
    }
    // The server's client tables by ID and by name (CreateClient's insertion, Clients.cpp), and
    // D2Net's client-to-game table, which the join fills before it creates the client
    // (SrvJoinGame's and CreateSingleplayerGame's AssignClientToToken): FindGameByClientId finds a
    // game through it, so the packet handlers and the pong find the restored one. Single player's
    // client ID 0 is D2Net's default token. The token is the game's key in the server's game table
    // (its hash value, which QServerFindAndLockGame looks up), not the 16-bit nServerToken.
    CRITICAL_SECTION * pByNameLock = nullptr;
    D2ClientStrc ** pByName = D2Game::GAME::Clients::HostClientBucketByName(&pByNameLock);
    for (D2ClientStrc * p = pGame->pClient; p; p = p->pNext) {
        int nBucket = (int)(p->nClientNo & 0xff);
        EnterCriticalSection(&gQServerClientByIdCs);
        p->pServerNext = QServerClientBucketById[nBucket];
        QServerClientBucketById[nBucket] = p;
        LeaveCriticalSection(&gQServerClientByIdCs);
        nBucket = Fog::SMem::HashForName(p->szCharName) & 0xff;
        EnterCriticalSection(pByNameLock);
        p->pNextInListByName = pByName[nBucket];
        pByName[nBucket] = p;
        LeaveCriticalSection(pByNameLock);
        D2Net::Game::Server::AssignClientToToken((int32_t)p->nClientNo, pGame->m_hashval);
        rep.nClients++;
    }
    rep.bOk = true;
    return rep;
}

}  // namespace Game
}  // namespace Replay
