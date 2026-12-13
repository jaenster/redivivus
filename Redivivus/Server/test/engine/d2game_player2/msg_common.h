// Redivivus' own code, not recovered from any Blizzard binary.
//
// Shared helpers of the PlayerMsg cases in this directory: a packet builder, sending through the
// dispatcher (HandleIncomingPacketAfterClientCheck) as a joined fixture player, and item lookups.
#pragma once

#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace D2GamePlayer2Msg {

using D2GamePlayersTest::TestPlayer;
using D2GamePlayersTest::UnitGuids;
using D2GamePlayersTest::RemoveGroundItemsExcept;
using D2GamePlayersTest::FindFramedPacket;
using d2game_items::GridX;
using d2game_items::GridY;
namespace CItems = D2Common::ITEMS::Items;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace StatsEx = D2Common::Stats::StatsEx;

constexpr int32_t kOk = 0;
constexpr int32_t kBadTarget = 1;
constexpr int32_t kBadData = 2;
constexpr int32_t kBadParams = 3;

// A client packet, little endian fields appended in order.
struct Pkt {
    std::vector<uint8_t> a;
    explicit Pkt(uint8_t nOpcode) { a.push_back(nOpcode); }
    Pkt & U8(uint32_t n) {
        a.push_back((uint8_t)n);
        return *this;
    }
    Pkt & U16(uint32_t n) {
        a.push_back((uint8_t)n);
        a.push_back((uint8_t)(n >> 8));
        return *this;
    }
    Pkt & U32(uint32_t n) {
        for (int i = 0; i < 4; i++) {
            a.push_back((uint8_t)(n >> (8 * i)));
        }
        return *this;
    }
    Pkt & Str(const char * sz) {
        a.insert(a.end(), sz, sz + strlen(sz) + 1);
        return *this;
    }
};

// Sends the packet; the buffer has slack after the declared size, as the receive buffer has.
inline int32_t Send(TestPlayer & tPlayer, const Pkt & tPkt) {
    std::vector<char> aBuf(tPkt.a.begin(), tPkt.a.end());
    aBuf.resize(tPkt.a.size() + 64, 0);
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(tPlayer.pGame, tPlayer.pUnit, aBuf.data(),
                                                                                    (uint32_t)tPkt.a.size());
}

inline int32_t Stat(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return StatsEx::GetUnitStat(pUnit, eStat, 0);
}

inline uint32_t ItemCode(const char * szCode) {
    uint32_t nTag = 0x20202020;
    memcpy(&nTag, szCode, strlen(szCode));
    return nTag;
}

inline uint32_t ItemCode(D2UnitStrc * pItem) {
    return CItems::GetItemsTxtCode(pItem);
}

// The first item of the code in the player's inventory (grid, belt or body).
inline D2UnitStrc * FindCarried(D2UnitStrc * pUnit, const char * szCode) {
    for (D2UnitStrc * pItem = Inv::GetFirstItem(pUnit->pInventory); pItem; pItem = Inv::GetNextItem(pItem)) {
        if (ItemCode(pItem) == ItemCode(szCode)) {
            return pItem;
        }
    }
    return nullptr;
}

inline int CountCode(D2UnitStrc * pUnit, const char * szCode) {
    int n = 0;
    for (D2UnitStrc * pItem = Inv::GetFirstItem(pUnit->pInventory); pItem; pItem = Inv::GetNextItem(pItem)) {
        n += ItemCode(pItem) == ItemCode(szCode) ? 1 : 0;
    }
    return n;
}

inline D2UnitStrc * HandItem(D2UnitStrc * pUnit) {
    return Inv::INVENTORYGetHandItem(pUnit->pInventory);
}

}  // namespace D2GamePlayer2Msg
