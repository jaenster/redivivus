// Redivivus' own code, not recovered from any Blizzard binary.
//
// A player in the shared game without a network client, made through the engine's own join path:
// CreateClient, LoadCharacterAndSendGameData (a fresh character, or a .d2s handed over as the realm
// hands one over: CopySafeBuffer then the network-save loader), LoadActAndSetState2 and
// PlacePlayerInRoom, as SrvJoinAct runs them, then the server's state-3 client update that puts the
// client in the game (connection state 4). The destructor leaves through CleanUpClient. Packets the
// engine queues for the client stay on its list; Drain() takes them off as one byte stream.
#pragma once

#include <stdint.h>

#include <vector>

struct D2ClientStrc;
struct D2UnitStrc;
struct SGAMEDATA;

namespace D2GamePlayersTest {

struct TestPlayer {
    ::SGAMEDATA * pGame = nullptr;
    D2ClientStrc * pClient = nullptr;
    D2UnitStrc * pUnit = nullptr;
    uint32_t nClientId = 0;
    int32_t nJoinResult = -1;

    // A new character of class nClass (0 amazon .. 6 assassin), expansion, in act 1 town.
    TestPlayer(uint8_t nClass, const char * szName);
    // A new character placed one tile beside another fixture player instead of at the town spawn.
    TestPlayer(uint8_t nClass, const char * szName, const TestPlayer & tNear);
    // A character loaded from a .d2s image, as the realm delivers one.
    TestPlayer(const uint8_t * pSave, uint32_t nSize, uint8_t nClass, const char * szName);
    ~TestPlayer();
    TestPlayer(const TestPlayer &) = delete;
    TestPlayer & operator=(const TestPlayer &) = delete;

    bool Ok() const { return pUnit != nullptr && nJoinResult == 0; }
    // Every byte queued for the client since the last Drain, in order, and empties the queue.
    std::vector<uint8_t> Drain();
    // The engine's save image of the player (CreateSaveFile).
    std::vector<uint8_t> Save() const;

private:
    void Join(const uint8_t * pSave, uint32_t nSize, uint8_t nClass, const char * szName, const TestPlayer * pNear = nullptr);
};

// The first packet in a drained stream with opcode nOpcode and exactly nSize bytes, found by scanning
// (the stream is not framed); empty when none.
std::vector<uint8_t> FindPacket(const std::vector<uint8_t> & aStream, uint8_t nOpcode, size_t nSize, size_t nFrom = 0);

// The stream cut into packets by the client's own size rule (GetIncomingPacketSizeFromTableAndVariableSize),
// up to the first opcode it has no size for.
std::vector<std::vector<uint8_t>> SplitPackets(const std::vector<uint8_t> & aStream);
// The first packet of SplitPackets with opcode nOpcode and exactly nSize bytes; empty when none.
std::vector<uint8_t> FindFramedPacket(const std::vector<uint8_t> & aStream, uint8_t nOpcode, size_t nSize);

// Takes a player's or monster's collision out of its room as the game takes it when the unit goes:
// a dying or dead one's corpse (RemoveCollisionType COLLIDE_CORPSE over its pattern, as
// sReviveCorpse does), else its own collision (RemoveCollisionVector). FreeServerUnit and
// CleanUpClient leave it behind.
void ClearUnitCollision(D2UnitStrc * pUnit);

// The GUIDs of every unit of type nType in the game's unit table.
std::vector<uint32_t> UnitGuids(::SGAMEDATA * pGame, int32_t nType);
// Removes the items lying in a room whose GUID is not in aKeep (what a case dropped on the ground),
// the way CleanUpClient removes a unit: AllocDrlgDelete, then FreeServerUnit. Returns how many.
int32_t RemoveGroundItemsExcept(::SGAMEDATA * pGame, const std::vector<uint32_t> & aKeep);

uint32_t ReadU32(const uint8_t * p);
uint16_t ReadU16(const uint8_t * p);

}  // namespace D2GamePlayersTest
