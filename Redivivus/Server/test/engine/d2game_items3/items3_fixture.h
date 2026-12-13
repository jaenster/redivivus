// Redivivus' own code, not recovered from any Blizzard binary.
//
// Shared helpers of the d2game_items3 cases: the PlayerMsg packet builder of d2game_player2, the
// object fixture of d2game_objects and a few lookups by class and level. Every case frees what it adds.
#pragma once

#include "Redivivus/Server/test/engine/d2game_player2/msg_common.h"
#include "Redivivus/Server/test/engine/d2game_objects/objects_fixture.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Units/Units.h"

#include <vector>

namespace d2game_items3 {

using D2GamePlayer2Msg::Pkt;
using D2GamePlayer2Msg::Send;
using D2GamePlayer2Msg::FindCarried;
using D2GamePlayer2Msg::HandItem;
using D2GamePlayersTest::TestPlayer;
using d2game_units::UnitScope;

constexpr int32_t kOk = 0;
constexpr int32_t kBadTarget = 1;
constexpr int32_t kBadData = 2;
constexpr int32_t kBadParams = 3;

inline int32_t LevelOf(D2UnitStrc * pUnit) {
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pUnit);
    return pRoom ? (int32_t)D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) : -1;
}

// The game's objects of the class, in level eLevel (any level for -1).
inline std::vector<D2UnitStrc *> ObjectsOf(int nClass, int32_t eLevel = -1) {
    std::vector<D2UnitStrc *> tOut;
    for (D2UnitStrc * p : d2game_units::UnitsOfType(UNIT_OBJECT)) {
        if ((int)p->nClassId == nClass && (eLevel < 0 || LevelOf(p) == eLevel)) {
            tOut.push_back(p);
        }
    }
    return tOut;
}

inline bool HasPacket(const std::vector<uint8_t> & aStream, uint8_t nOpcode, size_t nSize) {
    return !D2GamePlayersTest::FindFramedPacket(aStream, nOpcode, nSize).empty();
}

}  // namespace d2game_items3
