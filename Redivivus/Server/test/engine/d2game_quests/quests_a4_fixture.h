// Redivivus' own code, not recovered from any Blizzard binary.
//
// Helpers of the Act IV / Act V quest cases (quests_a4_*_test.cpp): a joined player standing in the
// town of any act (the act checks of the party-credit callbacks read the player's room), npcs and
// objects spawned beside it, a scope that frees every unit a case added, a party of two, and the
// gossip/packet readers. Quest state itself is saved and restored by QuestScope
// (d2game_players/quests_test_scope.h).
#pragma once

#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"

#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Game/D2ObjectInitFnArg.h"
#include "Source/D2Game/D2ObjectOperateFnArg.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Game/SCmd.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Items/ItemMode.h"
#include "Source/D2Game/Items/Items/Drop.h"
#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Game/Unit/PlayerList.h"
#include "Source/D2Game/Unit/SUnit.h"

#include <string.h>

#include <set>
#include <utility>
#include <vector>

namespace d2game_quests_a4 {

namespace Q = D2Game::Quests::QUESTS;
namespace Clients = D2Game::GAME::Clients;
namespace SUnit = D2Game::UNIT::SUnit;

// Client ids no network connection and no other fixture of the test server uses.
inline uint32_t NextClientId() {
    static uint32_t s_nNext = 0x5a40;
    return s_nNext++;
}

// A new expansion character joined through the engine's own join path (as TestPlayer joins one) but
// put in the town of act nAct: SetAct before LoadActAndSetState2, and PlacePlayerInRoom with no room
// spawns it at that act's town (Clients.cpp PlacePlayerInRoom: GetTownLevelIdFromAct of pAct[act]).
struct ActPlayer {
    ::SGAMEDATA * pGame = nullptr;
    D2ClientStrc * pClient = nullptr;
    D2UnitStrc * pUnit = nullptr;
    uint32_t nClientId = 0;
    int32_t nJoinResult = -1;

    ActPlayer(uint8_t nAct, uint8_t nClass, const char * szName, ::SGAMEDATA * pInGame = nullptr) {
        pGame = pInGame ? pInGame : EngineTest::SharedGame();
        if (!pGame) {
            return;
        }
        nClientId = NextClientId();
        char szChar[16];
        char szAccount[16];
        strncpy(szChar, szName, sizeof(szChar) - 1);
        szChar[sizeof(szChar) - 1] = 0;
        strcpy(szAccount, "test");
        pClient = Clients::CreateClient(pGame, nClientId, nClass, szChar, szAccount, 0, 0, 0, 0);
        if (!pClient) {
            return;
        }
        Clients::SetFileFlags(pClient, 0x20);
        Clients::SetAct(pClient, nAct);
        nJoinResult = Clients::LoadCharacterAndSendGameData(pClient, pGame, 0, nullptr, 0, 0);
        if (nJoinResult) {
            Clients::CleanUpClient(pGame, nClientId, 0);
            pClient = nullptr;
            return;
        }
        Clients::SetAct(pClient, nAct);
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
    }
    ~ActPlayer() {
        if (pClient) {
            Drain();
            Clients::CleanUpClient(pGame, nClientId, 0);
        }
    }
    ActPlayer(const ActPlayer &) = delete;
    ActPlayer & operator=(const ActPlayer &) = delete;

    bool Ok() const { return pUnit != nullptr && nJoinResult == 0; }

    // The act the player's room belongs to (Drlg GetActNoFromLevelNumber of the room's level).
    int Act() const {
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pUnit);
        return pRoom ? (int)D2Common::Drlg::GetActNoFromLevelNumber(D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom)) : -1;
    }

    D2BitBufferStrc * Record() const { return Q::GetQuestBitBuffer(pGame, pUnit); }

    std::vector<uint8_t> Drain() {
        std::vector<uint8_t> aBytes;
        if (!pClient) {
            return aBytes;
        }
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
};

inline bool Has(D2BitBufferStrc * pRecord, eD2Quests nQuest, eD2QuestState eState) {
    return D2Common::QuestRecord::GetQuestState(pRecord, nQuest, eState) != 0;
}

inline void Set(D2BitBufferStrc * pRecord, eD2Quests nQuest, eD2QuestState eState) {
    D2Common::QuestRecord::SetQuestState(pRecord, nQuest, eState);
}

inline void Unset(D2BitBufferStrc * pRecord, eD2Quests nQuest, eD2QuestState eState) {
    D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, eState);
}

// Whether aPrefix occurs anywhere in the (unframed) packet stream.
inline bool Contains(const std::vector<uint8_t> & aStream, const std::vector<uint8_t> & aPrefix) {
    for (size_t i = 0; i + aPrefix.size() <= aStream.size(); i++) {
        if (memcmp(&aStream[i], aPrefix.data(), aPrefix.size()) == 0) {
            return true;
        }
    }
    return false;
}

// The head of the 0x27 npc text packet SendNpcGossipPacket sends for pNpc: id, unit type, GUID.
inline std::vector<uint8_t> TalkPacket(D2UnitStrc * pNpc) {
    const uint32_t n = UnitGetId(pNpc);
    return {0x27, (uint8_t)UnitGetType(pNpc), (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), (uint8_t)(n >> 24)};
}

// Every unit the game holds, as (type, GUID).
inline std::set<std::pair<int, uint32_t>> AllUnits(::SGAMEDATA * pGame) {
    std::set<std::pair<int, uint32_t>> tUnits;
    for (int t = 0; t < 5; t++) {
        for (int i = 0; i < 128; i++) {
            for (D2UnitStrc * p = pGame->pUnitList[t][i]; p; p = p->pListNext) {
                tUnits.insert(std::make_pair((int)p->eUnitType, p->nUnitGUID));
            }
        }
    }
    return tUnits;
}

// Frees, when it ends, every monster, object, missile and ground item added since it began, the way
// CleanUpClient removes a unit (AllocDrlgDelete from its room, then FreeServerUnit). Players are left
// to their fixtures; items in a player's inventory go with the player.
class UnitScope {
public:
    explicit UnitScope(::SGAMEDATA * pGame) : mpGame(pGame), mtBefore(AllUnits(pGame)) {}
    ~UnitScope() { FreeAdded(); }
    UnitScope(const UnitScope &) = delete;
    UnitScope & operator=(const UnitScope &) = delete;

    // The added units of a type that still exist.
    std::vector<D2UnitStrc *> Added(int nType) const {
        std::vector<D2UnitStrc *> a;
        for (const auto & k : AllUnits(mpGame)) {
            if (k.first == nType && !mtBefore.count(k)) {
                D2UnitStrc * p = SUnit::FindUnitFromTable(mpGame, (eD2UnitType)k.first, k.second);
                if (p) {
                    a.push_back(p);
                }
            }
        }
        return a;
    }
    std::vector<D2UnitStrc *> AddedOfClass(int nType, int nClass) const {
        std::vector<D2UnitStrc *> a;
        for (D2UnitStrc * p : Added(nType)) {
            if ((int)UnitGetClass(p) == nClass) {
                a.push_back(p);
            }
        }
        return a;
    }
    // Added ground items (in a room, not owned by a player).
    int GroundItemsAdded() const {
        int n = 0;
        for (D2UnitStrc * p : Added(UNIT_ITEM)) {
            n += D2Common::Units::UnitGetRoom(p) ? 1 : 0;
        }
        return n;
    }

    void FreeAdded() {
        static const int kOrder[4] = {3, 1, 2, 4};
        for (int nPass = 0; nPass < 4; nPass++) {
            std::vector<std::pair<int, uint32_t>> tNew;
            for (int nType : kOrder) {
                for (const auto & k : AllUnits(mpGame)) {
                    if (k.first == nType && !mtBefore.count(k)) {
                        tNew.push_back(k);
                    }
                }
            }
            if (tNew.empty()) {
                return;
            }
            for (const auto & k : tNew) {
                D2UnitStrc * p = SUnit::FindUnitFromTable(mpGame, (eD2UnitType)k.first, k.second);
                if (!p) {
                    continue;
                }
                // An item a player holds is freed with the player.
                if (k.first == UNIT_ITEM && !D2Common::Units::UnitGetRoom(p)) {
                    continue;
                }
                D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(p);
                if (pRoom) {
                    D2Common::DUNGEON::Dungeon::AllocDrlgDelete(pRoom, (eD2UnitType)k.first, UnitGetId(p));
                }
                SUnit::FreeServerUnit(mpGame, p);
            }
        }
    }

private:
    ::SGAMEDATA * mpGame;
    std::set<std::pair<int, uint32_t>> mtBefore;
};

// A monster of MonStats row nClass beside pNear, spawned the way the quests spawn theirs
// (SpawnMonsterNearCoords). A UnitScope frees it.
inline D2UnitStrc * SpawnNear(::SGAMEDATA * pGame, D2UnitStrc * pNear, uint32_t nClass, int nDx = 3, int nDy = 3) {
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pNear);
    if (!pRoom) {
        return nullptr;
    }
    return Q::SpawnMonsterNearCoords(pGame, D2Common::Units::GetXPosFromDynamicPathUnit(pNear) + nDx,
                                     D2Common::Units::GetYPosFromDynamicPathUnit(pNear) + nDy, pRoom, 0, nClass);
}

// An object of objects.txt row nClass beside pNear (SUnit::CreateUnit, as the quests create theirs).
// A UnitScope frees it.
inline D2UnitStrc * ObjectNear(::SGAMEDATA * pGame, D2UnitStrc * pNear, int nClass, int nDx = 4, int nDy = 4) {
    POINT tAt;
    D2Common::Units::GetCoords(pNear, &tAt);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pNear);
    D2RoomStrc * pAt = D2Common::Collision::DungeonFindRoomGame(pRoom, tAt.x + nDx, tAt.y + nDy);
    return SUnit::CreateUnit(UNIT_OBJECT, nClass, tAt.x + nDx, tAt.y + nDy, pGame, pAt ? pAt : pRoom, 1, 0, 0);
}

// The string ids an event 0 (npc activate) callback adds when the player speaks to pNpc.
inline std::vector<int> Gossip(QUESTCALLBACKFN fpCallback, D2QuestDataStrc * pQuest, ::SGAMEDATA * pGame, D2UnitStrc * pPlayer, D2UnitStrc * pNpc) {
    D2SCmdPresetTalkMessageListStrc * pList = D2Common::Text::AllocTxtMessageForPacket0x27(pGame->pMemoryPool);
    D2QuestArgStrc tArg = D2GamePlayersQuestTest::MakeArg(pGame, 0, pPlayer, pNpc);
    tArg.sQuestArgs.sNpcActivate.pTextControl = pList;
    fpCallback(pQuest, &tArg);
    std::vector<int> a;
    for (D2SCmdPresetTalkMessageStrc * p = pList->pMessage; p; p = p->pPrev) {
        a.insert(a.begin(), (uint16_t)p->nMessage);
    }
    D2Common::Text::FreeTxtMessageForPacket0x27(pList);
    return a;
}

// The npc dialog answer (event 0xb) for npc class nNpc and message nMessage, the npc unit as target.
inline D2QuestArgStrc Message(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, D2UnitStrc * pNpc, int16_t nNpc, uint16_t nMessage) {
    D2QuestArgStrc tArg = D2GamePlayersQuestTest::MakeArg(pGame, 0xb, pPlayer, pNpc ? pNpc : pPlayer);
    tArg.sQuestArgs.sNpcMessage.nNPCNo = nNpc;
    tArg.sQuestArgs.sNpcMessage.nMessageIndex = nMessage;
    return tArg;
}

inline D2QuestArgStrc Level(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, int nOld, int nNew) {
    return D2GamePlayersQuestTest::MakeLevelArg(pGame, pPlayer, nOld, nNew);
}

inline int32_t SendRaw(::SGAMEDATA * pGame, D2UnitStrc * pUnit, const std::vector<uint8_t> & aBytes) {
    std::vector<char> aPacket(aBytes.begin(), aBytes.end());
    aPacket.resize(aBytes.size() + 8, 0);
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(pGame, pUnit, aPacket.data(), (uint32_t)aBytes.size());
}

// A invites B and B accepts (0x5E actions 6 and 8, PartyScreenSendPartyInvite /
// PartyScreenAcceptPartyInvite): both in one party. True when they share a party id.
inline bool MakeParty(::SGAMEDATA * pGame, D2UnitStrc * pA, D2UnitStrc * pB) {
    const uint32_t nA = UnitGetId(pA);
    const uint32_t nB = UnitGetId(pB);
    std::vector<uint8_t> aInvite = {0x5e, 0x06, (uint8_t)nB, (uint8_t)(nB >> 8), (uint8_t)(nB >> 16), (uint8_t)(nB >> 24)};
    std::vector<uint8_t> aAccept = {0x5e, 0x08, (uint8_t)nA, (uint8_t)(nA >> 8), (uint8_t)(nA >> 16), (uint8_t)(nA >> 24)};
    SendRaw(pGame, pA, aInvite);
    SendRaw(pGame, pB, aAccept);
    return SUnit::GetPartyId(pA) != 0xffff && SUnit::GetPartyId(pA) == SUnit::GetPartyId(pB);
}

inline uint32_t Code(const char * sz) {
    uint32_t n = 0x20202020;
    memcpy(&n, sz, strlen(sz));
    return n;
}

// A new item of code szCode equipped at eLoc: made by CreateFromTemplate, dropped beside the player,
// picked to the cursor and equipped without the requirement check (as the items fixture's WearItem).
inline D2UnitStrc * Wear(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, const char * szCode, eD2BodyLoc eLoc) {
    const int32_t nClassId = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(Code(szCode));
    if (nClassId < 0) {
        return nullptr;
    }
    D2UnitStrc * pItem = D2Game::ITEMS::Items::Drop::CreateFromTemplate(nullptr, nClassId, pGame, 0, QUALITY_NORMAL, FALSE, FALSE, 30, 1, 0x1234, 0x5678);
    if (!pItem) {
        return nullptr;
    }
    POINT tAt;
    D2Common::Units::GetCoords(pPlayer, &tAt);
    D2Game::ITEMS::Items::Drop::DropItem(pGame, nullptr, pItem, D2Common::Units::UnitGetRoom(pPlayer), tAt.x + 1, tAt.y + 1);
    uint32_t nResult = 0;
    D2Game::ITEMS::ItemMode::PickToCursor(pGame, pPlayer, UnitGetId(pItem), &nResult);
    if (D2Common::INVENTORY::Inventory::INVENTORYGetHandItem(pPlayer->pInventory) != pItem) {
        return nullptr;
    }
    BOOL bBad = 0;
    if (!D2Game::ITEMS::ItemMode::EquipItemToBodyLoc(pGame, pPlayer, UnitGetId(pItem), eLoc, 1, &bBad)) {
        return nullptr;
    }
    return pItem;
}

// Deletes whatever the player holds in both hands (grid offsets 4 and 5, the right and left arm), so
// that Wear can put a weapon of either grip there.
inline void EmptyHands(::SGAMEDATA * pGame, D2UnitStrc * pPlayer) {
    for (int nLoc = 4; nLoc <= 5; nLoc++) {
        D2UnitStrc * pItem = D2Common::INVENTORY::Inventory::GetItemByGridOffset(pPlayer->pInventory, nLoc);
        if (pItem) {
            D2Game::ITEMS::ItemMode::DeleteItemFromInventory(pGame, pPlayer, pItem, 1);
        }
    }
}

}  // namespace d2game_quests_a4
