// Redivivus' own code, not recovered from any Blizzard binary.
//
// The shared setup of the D2Game item cases: a room in the shared game's Rogue Encampment, a
// player made by the engine's own CreateUnit (no client attached), items made by
// CreateFromTemplate, and their removal. Every case frees what it made.
#pragma once

#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2InventoryStrc.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Source/D2Common/Seed.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Items/ItemMode.h"
#include "Source/D2Game/Items/Items/Drop.h"
#include "Source/D2Game/Player/Player.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdio.h>
#include <string.h>

#include <string>

namespace d2game_items {

namespace CItems = D2Common::ITEMS::Items;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace Drop = D2Game::ITEMS::Items::Drop;
namespace IMode = D2Game::ITEMS::ItemMode;
namespace SUnit = D2Game::UNIT::SUnit;

struct Where {
    ::SGAMEDATA * pGame = nullptr;
    D2RoomStrc * pRoom = nullptr;
    int nX = 0;
    int nY = 0;
};

// The shared game with Act I loaded and a spawn point in the Rogue Encampment.
inline Where & Town() {
    static Where tWhere;
    static bool bTried = false;
    if (!bTried) {
        bTried = true;
        ::SGAMEDATA * pGame = EngineTest::SharedGame();
        if (pGame) {
            D2Game::GAME::Level::EnsureDrlgActLoaded(pGame, 0);
            int nX = 0;
            int nY = 0;
            D2RoomStrc * pRoom = D2Common::DUNGEON::Dungeon::SpawnUnit(pGame->pAct[0], LEVEL_RogueEncampment, 0, &nX, &nY, 1);
            if (pRoom) {
                tWhere.pGame = pGame;
                tWhere.pRoom = pRoom;
                tWhere.nX = nX;
                tWhere.nY = nY;
            }
        }
    }
    return tWhere;
}

inline int32_t ClassIdOf(const char * szCode) {
    uint32_t nTag = 0x20202020;
    memcpy(&nTag, szCode, strlen(szCode));
    return D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nTag);
}

// An item of the class, not placed anywhere (mode 0 as CreateFromTemplate leaves it).
inline D2UnitStrc * NewItem(const char * szCode, eD2ItemQuality eQuality = QUALITY_NORMAL, int32_t nLevel = 30) {
    Where & w = Town();
    const int32_t nClassId = ClassIdOf(szCode);
    if (!w.pGame || nClassId < 0) {
        return nullptr;
    }
    return Drop::CreateFromTemplate(nullptr, nClassId, w.pGame, 0, eQuality, FALSE, FALSE, nLevel, 1, 0x1234, 0x5678);
}

inline void FreeItem(D2UnitStrc * pItem) {
    if (pItem) {
        SUnit::FreeServerUnit(Town().pGame, pItem);
    }
}

// A player of the class (0 Amazon .. 6 Assassin) standing in the town room, no client.
inline D2UnitStrc * NewPlayer(int32_t nClass = 0) {
    Where & w = Town();
    if (!w.pGame) {
        return nullptr;
    }
    return SUnit::CreateUnit(UNIT_PLAYER, nClass, w.nX, w.nY, w.pGame, w.pRoom, 1, 1, 0);
}

inline void FreePlayer(D2UnitStrc * pPlayer) {
    if (pPlayer) {
        SUnit::FreeServerUnit(Town().pGame, pPlayer);
    }
}

// A player with a client, as a joining character has: the server sends the client its item and
// trade packets, which queue on the client (no game tick runs while the cases do). The destructor
// hands the queued lists back and removes client and player through CleanUpClient.
struct Hero {
    D2ClientStrc * pClient = nullptr;
    D2UnitStrc * pPlayer = nullptr;
    uint32_t nClientId = 0;

    explicit Hero(int32_t nClass = 0, const char * szName = "itemhero") {
        static uint32_t nNext = 0x7e170000;
        Where & w = Town();
        if (!w.pGame) {
            return;
        }
        nClientId = ++nNext;
        char szChar[16];
        snprintf(szChar, sizeof(szChar), "%.10s%u", szName, nClientId & 0xff);
        pClient = D2Game::GAME::Clients::CreateClient(w.pGame, nClientId, (uint8_t)nClass, szChar, (char *)"itemacct", 0, 0, 0, 0);
        if (!pClient) {
            return;
        }
        pPlayer = SUnit::CreateUnit(UNIT_PLAYER, nClass, w.nX, w.nY, w.pGame, w.pRoom, 1, 1, 0);
        if (pPlayer) {
            D2Game::GAME::Clients::LinkServerPlayerUnitToClient(pClient, pPlayer);
            SUnit::SetClient(pPlayer, pClient);
        }
    }

    // Every byte queued for the client since the last call, in order; the lists go to the free chain.
    std::string TakePackets() {
        std::string s;
        if (!pClient) {
            return s;
        }
        while (D2PacketListStrc * pList = D2Game::GAME::Clients::ClearDispatchList(pClient)) {
            s.append(pList->pBytes, (size_t)pList->nSize);
            pList->pNext = pClient->pEmpty;
            pClient->pEmpty = pList;
        }
        return s;
    }

    ~Hero() {
        if (!pClient) {
            return;
        }
        TakePackets();
        D2Game::GAME::Clients::CleanUpClient(Town().pGame, nClientId, 0);
    }

    Hero(const Hero &) = delete;
    Hero & operator=(const Hero &) = delete;
};

inline const D2ItemsTxt * ItemsTxt(const char * szCode) {
    const int32_t nClassId = ClassIdOf(szCode);
    return nClassId < 0 ? nullptr : D2Common::DATATBLS::ItemTbls::ItemsGetLine((uint32_t)nClassId);
}

inline D2InventoryStrc * InvOf(D2UnitStrc * pUnit) {
    return pUnit ? pUnit->pInventory : nullptr;
}

inline int ModeOf(D2UnitStrc * pItem) {
    return (int)UnitGetMode(pItem);
}

inline int GridX(D2UnitStrc * pItem) {
    return D2Common::Units::GetXPosFromDynamicPathUnit(pItem);
}

inline int GridY(D2UnitStrc * pItem) {
    return D2Common::Units::GetYPosFromDynamicPathUnit(pItem);
}

// Puts the item on the ground of the town room next to the spawn point, as a drop does.
inline D2UnitStrc * OnGround(D2UnitStrc * pItem, int nDx = 1, int nDy = 1) {
    Where & w = Town();
    if (pItem) {
        Drop::DropItem(w.pGame, nullptr, pItem, w.pRoom, w.nX + nDx, w.nY + nDy);
    }
    return pItem;
}

// A new item lying next to the spawn point.
inline D2UnitStrc * GroundItem(const char * szCode, eD2ItemQuality eQuality = QUALITY_NORMAL, int32_t nLevel = 30) {
    return OnGround(NewItem(szCode, eQuality, nLevel));
}

// Frees a ground item (or a loose one) as the despawn does: out of the room, then the unit.
inline void FreeGround(D2UnitStrc * pItem) {
    if (!pItem) {
        return;
    }
    if (D2Common::Units::UnitGetRoom(pItem)) {
        D2Common::Units::RemoveCollisionVector(pItem);
    }
    FreeItem(pItem);
}

// The player picks the ground item up to the cursor (the 0x16 pick-up handler's server half).
inline bool PickUp(D2UnitStrc * pPlayer, D2UnitStrc * pItem) {
    uint32_t nResult = 0;
    IMode::PickToCursor(Town().pGame, pPlayer, UnitGetId(pItem), &nResult);
    return Inv::INVENTORYGetHandItem(InvOf(pPlayer)) == pItem;
}

// The cursor item goes to the page's grid at (x, y) (or the first free cell with bAuto), the page set
// first as the 0x18 handler (ReceiveItemToInventory) sets it from the packet's buffer id.
inline bool ToGrid(D2UnitStrc * pPlayer, D2UnitStrc * pItem, int nX, int nY, bool bAuto = false,
                   eInventoryPage ePage = INVPAGE_INVENTORY) {
    CItems::SetItemDataPage(pItem, ePage);
    return IMode::ItemToInventory((char *)__FILE__, 0, Town().pGame, pPlayer, (int32_t)UnitGetId(pItem), nX, nY,
               bAuto ? 1 : 0, 1, nullptr) != 0;
}

// A new item of the class straight into the player's grid through the cursor; null when it did not fit.
inline D2UnitStrc * GiveItem(D2UnitStrc * pPlayer, const char * szCode, int nX, int nY, bool bAuto = false,
                             eD2ItemQuality eQuality = QUALITY_NORMAL, eInventoryPage ePage = INVPAGE_INVENTORY) {
    D2UnitStrc * pItem = GroundItem(szCode, eQuality);
    if (!pItem) {
        return nullptr;
    }
    if (!PickUp(pPlayer, pItem)) {
        FreeGround(pItem);
        return nullptr;
    }
    if (!ToGrid(pPlayer, pItem, nX, nY, bAuto, ePage)) {
        Inv::SetCursorItem(InvOf(pPlayer), nullptr);
        FreeItem(pItem);
        return nullptr;
    }
    return pItem;
}

// A new item of the class worn at the body location (picked up, then equipped without the
// requirement check); null when the slot refused it.
inline D2UnitStrc * WearItem(D2UnitStrc * pPlayer, const char * szCode, eD2BodyLoc eLoc,
                             eD2ItemQuality eQuality = QUALITY_NORMAL) {
    D2UnitStrc * pItem = GroundItem(szCode, eQuality);
    if (!pItem) {
        return nullptr;
    }
    if (!PickUp(pPlayer, pItem)) {
        FreeGround(pItem);
        return nullptr;
    }
    BOOL bBad = 0;
    if (!IMode::EquipItemToBodyLoc(Town().pGame, pPlayer, UnitGetId(pItem), eLoc, 1, &bBad) ||
        ModeOf(pItem) != eD2ItemAnimMode_ns::Equipment) {
        Inv::SetCursorItem(InvOf(pPlayer), nullptr);
        FreeItem(pItem);
        return nullptr;
    }
    return pItem;
}

inline int CountItems(D2UnitStrc * pPlayer, int32_t nClassId = -1) {
    int n = 0;
    for (D2UnitStrc * pItem = Inv::GetFirstItem(InvOf(pPlayer)); pItem; pItem = Inv::GetNextItem(pItem)) {
        if (nClassId < 0 || pItem->nClassId == nClassId) {
            n++;
        }
    }
    return n;
}

inline int32_t Stat(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return D2Common::Stats::StatsEx::StatsGetCurrentStat(pUnit, eStat, 0);
}

inline void SetStat(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue) {
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, eStat, nValue, 0);
}

}  // namespace d2game_items

#define ITEMS_TEST_REQUIRE_TOWN()                       \
    ENGINE_TEST_REQUIRE_DATA();                         \
    REQUIRE(d2game_items::Town().pGame != nullptr)
