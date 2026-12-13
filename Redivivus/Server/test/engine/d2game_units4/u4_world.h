// Redivivus' own code, not recovered from any Blizzard binary.
//
// Shared helpers of the units4 cases: the stream a fixture player's client received, read as
// little-endian fields, and the per-frame room update the server sends after a unit queued messages.
#pragma once

#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/Level.h"

#include <vector>

namespace units4 {

using D2GamePlayersTest::ReadU16;
using D2GamePlayersTest::ReadU32;
using D2GamePlayersTest::SplitPackets;
using D2GamePlayersTest::TestPlayer;

// A copy of a value, for doctest's assertions: they bind operands by reference, which g++ refuses
// for a member of a packed struct.
template <class T>
inline T V4(T t) {
    return t;
}

// The packets of a drained stream with opcode nOpcode, framed by the client's size rule.
inline std::vector<std::vector<uint8_t>> PacketsOf(const std::vector<uint8_t> & aStream, uint8_t nOpcode) {
    std::vector<std::vector<uint8_t>> aOut;
    for (const std::vector<uint8_t> & p : SplitPackets(aStream)) {
        if (!p.empty() && p[0] == nOpcode) {
            aOut.push_back(p);
        }
    }
    return aOut;
}

// What one server frame sends a client for the units on its rooms' update lists
// (SendAdjacentRoomUpdates, called by UpdateSingleClient), then the end-of-frame clean-up that frees
// the units' queued messages and empties the update lists (ProcessUnitUpdateFlags).
inline std::vector<uint8_t> FlushRoomUpdates(TestPlayer & tP) {
    tP.Drain();
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tP.pUnit);
    if (pRoom) {
        D2Game::GAME::Level::SendAdjacentRoomUpdates(tP.pGame, pRoom, tP.pClient);
    }
    std::vector<uint8_t> a = tP.Drain();
    D2Game::GAME::Level::ProcessUnitUpdateFlags(tP.pGame);
    return a;
}

}  // namespace units4
