// Redivivus' own code, not recovered from any Blizzard binary.
//
// The player fixture (player_fixture.h): a client and its player in the shared game, joined and left
// through the engine's own functions.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/SCmd.h"
#include "Source/D2Game/Items/ItemMode.h"
#include "Source/D2Game/Unit/PlayerList.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Player/PlayerSave2.h"
#include "Source/D2Net/Src/Server.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace D2GamePlayersTest {

namespace Clients = D2Game::GAME::Clients;

namespace {

// Client ids no network connection of the test server holds.
uint32_t gnNextClientId = 0x7a00;

}  // namespace

uint32_t ReadU32(const uint8_t * p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

uint16_t ReadU16(const uint8_t * p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

TestPlayer::TestPlayer(uint8_t nClass, const char * szName) {
    Join(nullptr, 0, nClass, szName);
}

TestPlayer::TestPlayer(uint8_t nClass, const char * szName, const TestPlayer & tNear) {
    Join(nullptr, 0, nClass, szName, &tNear);
}

TestPlayer::TestPlayer(const uint8_t * pSave, uint32_t nSize, uint8_t nClass, const char * szName) {
    Join(pSave, nSize, nClass, szName);
}

void TestPlayer::Join(const uint8_t * pSave, uint32_t nSize, uint8_t nClass, const char * szName, const TestPlayer * pNear) {
    pGame = EngineTest::SharedGame();
    if (!pGame) {
        return;
    }
    nClientId = gnNextClientId++;
    char szChar[16];
    char szAccount[16];
    strncpy(szChar, szName, sizeof(szChar) - 1);
    szChar[sizeof(szChar) - 1] = 0;
    strcpy(szAccount, "test");
    pClient = Clients::CreateClient(pGame, nClientId, nClass, szChar, szAccount, 0, 0, 0, 0);
    if (!pClient) {
        return;
    }
    // An expansion character (status bit 0x20), as the join packet declares it for a D2XP game.
    Clients::SetFileFlags(pClient, 0x20);
    Clients::SetAct(pClient, 0);
    if (pSave) {
        Clients::CopySafeBuffer(pClient, (void *)pSave, nSize);
    }
    nJoinResult = Clients::LoadCharacterAndSendGameData(pClient, pGame, pSave ? 1 : 0, nullptr, 0, 0);
    if (nJoinResult) {
        Clients::CleanUpClient(pGame, nClientId, 0);
        pClient = nullptr;
        return;
    }
    D2Game::GAME::Server::LoadActAndSetState2(pGame, pClient);
    pUnit = Clients::ClientGetControlUnit(pClient, 1);
    if (pNear && pNear->pUnit) {
        POINT tAt;
        D2Common::Units::GetCoords(pNear->pUnit, &tAt);
        Clients::PlacePlayerInRoom(pClient, pUnit, pGame, D2Common::Units::UnitGetRoom(pNear->pUnit), tAt.x + 1, tAt.y);
    } else {
        Clients::PlacePlayerInRoom(pClient, pUnit, pGame, nullptr, 0, 0);
    }
    Clients::SetConnectionState(pClient, 3);
    // The server's client update for state 3 (sUpdateClients, Server.cpp): the client is told to start
    // the act and is in the game (state 4). The server waits for the rooms around the player to be
    // active, which takes game frames the cases do not run; the fixture goes on at once.
    Clients::UpdateSingleClient(pGame, pClient);
    D2Game::GAME::SCmd::SendStateCommand(pClient, 4);
    Clients::SetConnectionState(pClient, 4);
    D2Game::ITEMS::ItemMode::RecalcAndRefreshInventory(pGame, pUnit, 0, 1);
    D2Game::GAME::Server::BroadcastPlayerJoin(pGame, pClient);
    D2Game::UNIT::PlayerList::PartyBroadcastPlayerToAllUnits(pGame, pUnit);
}

TestPlayer::~TestPlayer() {
    if (pClient) {
        Drain();
        // The player's collision, its corpse's too, stays in the room after CleanUpClient: out
        // first, so a later case finds the tiles it stood on free.
        ClearUnitCollision(pUnit);
        Clients::CleanUpClient(pGame, nClientId, 0);
    }
}

std::vector<uint8_t> TestPlayer::Drain() {
    std::vector<uint8_t> aBytes;
    if (!pClient) {
        return aBytes;
    }
    D2PacketListStrc * pList = pClient->pDispatchList;
    while (pList) {
        D2PacketListStrc * pNext = pList->pNext;
        aBytes.insert(aBytes.end(), (const uint8_t *)pList->pBytes, (const uint8_t *)pList->pBytes + pList->nSize);
        // Back onto the free list, which CleanUpClient frees.
        pList->nSize = 0;
        pList->pNext = pClient->pEmpty;
        pClient->pEmpty = pList;
        pList = pNext;
    }
    pClient->pDispatchList = nullptr;
    pClient->pPacketList = nullptr;
    return aBytes;
}

std::vector<uint8_t> TestPlayer::Save() const {
    std::vector<uint8_t> aSave(0x2000);
    int nSize = 0;
    const int nResult = D2Game::PLAYER::PlayerSave2::CreateSaveFile(pGame, pUnit, aSave.data(), &nSize, (int32_t)aSave.size(), 0, 0);
    if (nResult != 0 || nSize <= 0) {
        return std::vector<uint8_t>();
    }
    aSave.resize((size_t)nSize);
    return aSave;
}

// The unit table row of each unit type: SUnit's ganUnitHashTableBaseOffsets puts missiles in row 4
// and items in row 3.
int32_t UnitRow(int32_t nType) {
    static const int32_t anRows[5] = {0, 1, 2, 4, 3};
    return anRows[nType];
}

std::vector<uint32_t> UnitGuids(::SGAMEDATA * pGame, int32_t nType) {
    std::vector<uint32_t> aGuids;
    for (int i = 0; i < 128; i++) {
        for (D2UnitStrc * pUnit = pGame->pUnitList[UnitRow(nType)][i]; pUnit; pUnit = pUnit->pListNext) {
            aGuids.push_back(UnitGetId(pUnit));
        }
    }
    return aGuids;
}

int32_t RemoveGroundItemsExcept(::SGAMEDATA * pGame, const std::vector<uint32_t> & aKeep) {
    std::vector<D2UnitStrc *> aRemove;
    for (int i = 0; i < 128; i++) {
        for (D2UnitStrc * pUnit = pGame->pUnitList[UnitRow(UNIT_ITEM)][i]; pUnit; pUnit = pUnit->pListNext) {
            bool bKeep = false;
            for (uint32_t n : aKeep) {
                bKeep = bKeep || n == UnitGetId(pUnit);
            }
            if (!bKeep && D2Common::Units::UnitGetRoom(pUnit)) {
                aRemove.push_back(pUnit);
            }
        }
    }
    for (D2UnitStrc * pUnit : aRemove) {
        // Out of the room as the despawn takes it: its collision first (FreeServerUnit leaves it).
        D2Common::Units::RemoveCollisionVector(pUnit);
        D2Common::DUNGEON::Dungeon::AllocDrlgDelete(D2Common::Units::UnitGetRoom(pUnit), UNIT_ITEM, UnitGetId(pUnit));
        D2Game::UNIT::SUnit::FreeServerUnit(pGame, pUnit);
    }
    return (int32_t)aRemove.size();
}

std::vector<uint8_t> FindPacket(const std::vector<uint8_t> & aStream, uint8_t nOpcode, size_t nSize, size_t nFrom) {
    for (size_t i = nFrom; i + nSize <= aStream.size(); i++) {
        if (aStream[i] == nOpcode) {
            return std::vector<uint8_t>(aStream.begin() + (ptrdiff_t)i, aStream.begin() + (ptrdiff_t)(i + nSize));
        }
    }
    return std::vector<uint8_t>();
}

void ClearUnitCollision(D2UnitStrc * pUnit) {
    D2RoomStrc * pRoom = pUnit ? D2Common::Units::UnitGetRoom(pUnit) : nullptr;
    if (!pRoom) {
        return;
    }
    const eD2UnitType eType = UnitGetType(pUnit);
    const uint32_t eMode = pUnit->eAnimMode.eMonsterMode;
    // PlrMode.txt DT 0 / DD 17, MonMode.txt DT 0 / DD 12.
    const bool bCorpse = (eType == UNIT_PLAYER && (eMode == 0 || eMode == 17)) || (eType == UNIT_MONSTER && (eMode == 0 || eMode == 12));
    if (bCorpse && pUnit->pPath.pDynamicPath) {
        POINT tAt;
        D2Common::Units::GetCoords(pUnit, &tAt);
        D2Common::Collision::RemoveCollisionType(pRoom, tAt.x, tAt.y, (eD2CollisionShapeType)D2Common::PATH::DynamicPath::GetUnitCollisionPattern(pUnit), COLLIDE_CORPSE);
    }
    D2Common::Units::RemoveCollisionVector(pUnit);
}

std::vector<std::vector<uint8_t>> SplitPackets(const std::vector<uint8_t> & aStream) {
    std::vector<std::vector<uint8_t>> aPackets;
    size_t i = 0;
    while (i < aStream.size()) {
        std::vector<uint8_t> aRest(aStream.begin() + (ptrdiff_t)i, aStream.end());
        int nExpected = 0;
        // Nonzero when the opcode has a size, which it writes to nExpected.
        if (D2Net::Game::Server::GetIncomingPacketSizeFromTableAndVariableSize((char *)aRest.data(), aRest.size(), &nExpected) == 0) {
            break;
        }
        const size_t nSize = (size_t)nExpected;
        if (nExpected <= 0 || nSize > aRest.size()) {
            break;
        }
        aPackets.emplace_back(aRest.begin(), aRest.begin() + (ptrdiff_t)nSize);
        i += nSize;
    }
    return aPackets;
}

std::vector<uint8_t> FindFramedPacket(const std::vector<uint8_t> & aStream, uint8_t nOpcode, size_t nSize) {
    for (const std::vector<uint8_t> & a : SplitPackets(aStream)) {
        if (a.size() == nSize && a[0] == nOpcode) {
            return a;
        }
    }
    return std::vector<uint8_t>();
}

}  // namespace D2GamePlayersTest
