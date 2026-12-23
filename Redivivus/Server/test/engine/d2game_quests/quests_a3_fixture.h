// Redivivus' own code, not recovered from any Blizzard binary.
//
// Helpers of the Act III quest cases (quests_a3_*_test.cpp): moving a fixture player into Act III the
// way a waypoint or portal does (Level::WarpToAct), quest items given and taken as the quests do, and
// the Act III quest ids.
#pragma once

#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"

#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Items/Items/Drop.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Game/D2ObjectInitFnArg.h"
#include "Source/D2Game/D2ObjectOperateFnArg.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Game/Player/PlayerMsg.h"

namespace d2game_quests_a3 {

using D2GamePlayersTest::TestPlayer;
namespace Q = D2Game::Quests::QUESTS;

// monstats.txt rows of the Act III npcs (d2_enums.h MonsterUnit*).
constexpr int16_t kCain3 = 0xf5;
constexpr int16_t kAsheara = 0xfc;
constexpr int16_t kHratli = 0xfd;
constexpr int16_t kAlkor = 0xfe;
constexpr int16_t kOrmus = 0xff;
constexpr int16_t kMeshif2 = 0x108;
constexpr int16_t kNatalya = 0x129;

// Item codes as the quests compare them (little-endian four characters).
constexpr uint32_t kTome = 0x20626262;    // "bbb "
constexpr uint32_t kGidbinn = 0x20333367; // "g33 "
constexpr uint32_t kJade = 0x2034336a;    // "j34 "
constexpr uint32_t kGoldBird = 0x20343367;// "g34 "
constexpr uint32_t kPotion = 0x207a7978;  // "xyz "
constexpr uint32_t kEye = 0x20796571;     // "qey "
constexpr uint32_t kBrain = 0x20726271;   // "qbr "
constexpr uint32_t kHeart = 0x20726871;   // "qhr "
constexpr uint32_t kFlail = 0x20316671;   // "qf1 "
constexpr uint32_t kWill = 0x20326671;    // "qf2 "
constexpr uint32_t kSoulstone = 0x2073736d;// "mss "

// The level the player's room belongs to (0 without a room).
inline int LevelOf(D2UnitStrc * pUnit) {
    ROOM * pRoom = D2Common::Units::UnitGetRoom(pUnit);
    return pRoom ? (int)D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) : 0;
}

// Moves the player to eLevel of another act as a waypoint does (WarpToAct), then puts the client back
// in the game (connection state 4), as the client's act-loaded answer does. True when it arrived.
inline bool WarpToLevel(TestPlayer & tPlayer, eD2LevelId eLevel) {
    if (!tPlayer.Ok()) {
        return false;
    }
    D2Game::GAME::Level::WarpToAct(tPlayer.pGame, tPlayer.pClient, eLevel, 0);
    D2Game::GAME::Clients::SetConnectionState(tPlayer.pClient, 4);
    tPlayer.Drain();
    return LevelOf(tPlayer.pUnit) == (int)eLevel;
}

// The player in the Act III town (Kurast Docks, level 75).
inline bool ToKurast(TestPlayer & tPlayer) {
    return WarpToLevel(tPlayer, LEVEL_KurastDocktown);
}

// A quest item put in the player's inventory the way the quests reward one (ItemRewardItemInInventory).
inline D2UnitStrc * GiveQuestItem(TestPlayer & tPlayer, uint32_t dwCode) {
    return Q::ItemRewardItemInInventory(tPlayer.pGame, tPlayer.pUnit, (int32_t)dwCode, 1, QUALITY_NORMAL, 0);
}

inline bool Holds(TestPlayer & tPlayer, uint32_t dwCode) {
    return D2Game::ITEMS::Items::Drop::HasQuestItem(tPlayer.pGame, tPlayer.pUnit, dwCode) != nullptr;
}

// Takes every item of dwCode off the player again (RemoveQuestItemFromPlayer).
inline void TakeQuestItem(TestPlayer & tPlayer, uint32_t dwCode) {
    for (int i = 0; i < 8 && Holds(tPlayer, dwCode); i++) {
        Q::RemoveQuestItemFromPlayer(tPlayer.pGame, tPlayer.pUnit, dwCode);
    }
}

// Whether a 0x5D quest-state packet for internal quest nQuest is in the drained stream
// (0x5D, quest, flags, display byte, u16: six bytes).
inline bool HasQuestState(const std::vector<uint8_t> & aStream, int nQuest) {
    for (size_t i = 0; i + 6 <= aStream.size(); i++) {
        if (aStream[i] == 0x5d && aStream[i + 1] == (uint8_t)nQuest) {
            return true;
        }
    }
    return false;
}

// Removes a unit the case spawned, the way CleanUpClient removes one: AllocDrlgDelete, then
// FreeServerUnit.
inline void FreeSpawned(::SGAMEDATA * pGame, D2UnitStrc * pUnit) {
    if (!pUnit) {
        return;
    }
    ROOM * pRoom = D2Common::Units::UnitGetRoom(pUnit);
    if (pRoom) {
        D2Common::DUNGEON::Dungeon::AllocDrlgDelete(pRoom, UnitGetType(pUnit), UnitGetId(pUnit));
    }
    D2Game::UNIT::SUnit::FreeServerUnit(pGame, pUnit);
}

inline void FreeMonsterByGuid(::SGAMEDATA * pGame, uint32_t nGuid) {
    FreeSpawned(pGame, D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, nGuid));
}

// An object of objects.txt row nClass beside the player, spawned as the level populators spawn one
// (SpawnUnitByType, which runs the row's init function), and removed again.
class ScopedObject {
public:
    ScopedObject(TestPlayer & tPlayer, int nClass, int nDx = 4, int nDy = 4) : mpGame(tPlayer.pGame) {
        ROOM * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
        if (pRoom) {
            // Kept inside the player's room: a unit placed outside its room halts (sDrlgRoomCheckUnitPosition).
            D2DrlgRoomCoordsStrc tCoords;
            D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomCoordinates(pRoom, &tCoords);
            int nX = D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit) + nDx;
            int nY = D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit) + nDy;
            if (nX >= tCoords.nBackCornerGameX + tCoords.nSizeGameX) nX = tCoords.nBackCornerGameX + tCoords.nSizeGameX - 1;
            if (nY >= tCoords.nBackCornerGameY + tCoords.nSizeGameY) nY = tCoords.nBackCornerGameY + tCoords.nSizeGameY - 1;
            if (nX < tCoords.nBackCornerGameX) nX = tCoords.nBackCornerGameX;
            if (nY < tCoords.nBackCornerGameY) nY = tCoords.nBackCornerGameY;
            mpUnit = D2Game::UNIT::SUnit::SpawnUnitByType(mpGame, pRoom, UNIT_OBJECT, nClass, nX, nY, 0, 0);
        }
    }
    ~ScopedObject() { FreeSpawned(mpGame, mpUnit); }
    ScopedObject(const ScopedObject &) = delete;
    ScopedObject & operator=(const ScopedObject &) = delete;
    D2UnitStrc * Get() const { return mpUnit; }

private:
    ::SGAMEDATA * mpGame;
    D2UnitStrc * mpUnit = nullptr;
};

// An object operate argument as ObjectsMode builds one for an operate function.
inline D2ObjectOperateFnArg MakeOperateArg(TestPlayer & tPlayer, D2UnitStrc * pObject) {
    D2ObjectOperateFnArg tArg;
    memset(&tArg, 0, sizeof(tArg));
    tArg.sArg.pGame = tPlayer.pGame;
    tArg.sArg.pVictim = pObject;
    tArg.pAttacker = tPlayer.pUnit;
    tArg.nObjectClassId = pObject ? (int)UnitGetClass(pObject) : 0;
    return tArg;
}

// An object init argument at the player's position, as the room populator builds one.
inline D2ObjectInitFnArg MakeInitArg(TestPlayer & tPlayer, D2UnitStrc * pObject) {
    D2ObjectInitFnArg tArg;
    memset(&tArg, 0, sizeof(tArg));
    tArg.pGame = tPlayer.pGame;
    tArg.pObject = pObject;
    tArg.pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    // A spot a monster can stand on: where SpawnMonsterNearCoords puts a probe npc, freed again.
    {
        D2GamePlayersQuestTest::ScopedNpc tProbe(tPlayer, 0xfd);
        if (tProbe.Get()) {
            tArg.pRoom = D2Common::Units::UnitGetRoom(tProbe.Get());
            tArg.nX = D2Common::Units::GetXPosFromDynamicPathUnit(tProbe.Get());
            tArg.nY = D2Common::Units::GetYPosFromDynamicPathUnit(tProbe.Get());
        }
    }
    return tArg;
}

inline int32_t StatOf(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return D2Common::Stats::StatsEx::GetUnitStat(pUnit, eStat, 0);
}

inline void Unset(D2BitBufferStrc * pRecord, eD2Quests nQuest, eD2QuestState eState) {
    D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, eState);
}

// Clears every bit of record slot nQuest (16 states), so a case leaves the player's record as found.
inline void ClearSlot(D2BitBufferStrc * pRecord, eD2Quests nQuest) {
    for (int i = 0; i < 16; i++) {
        D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, (eD2QuestState)i);
    }
}

// The display byte of the first 0x5D for internal quest nQuest in the stream, -1 when there is none.
inline int QuestStateByte(const std::vector<uint8_t> & aStream, int nQuest) {
    for (size_t i = 0; i + 6 <= aStream.size(); i++) {
        if (aStream[i] == 0x5d && aStream[i + 1] == (uint8_t)nQuest) {
            return aStream[i + 3];
        }
    }
    return -1;
}

// A client packet handed to the server as the network layer hands one over.
inline int32_t SendRawPacket(TestPlayer & tPlayer, std::vector<uint8_t> aBytes) {
    const uint32_t nSize = (uint32_t)aBytes.size();
    aBytes.resize(nSize + 8, 0);
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(tPlayer.pGame, tPlayer.pUnit, (char *)aBytes.data(), nSize);
}

// Two players in one party for the case: A invites B, B accepts (0x5E actions 6 and 8); A leaves
// again (action 9) when it ends, which disbands it.
class ScopedParty {
public:
    ScopedParty(TestPlayer & tA, TestPlayer & tB) : mA(tA), mB(tB) {
        Send(mA, 6, UnitGetId(mB.pUnit));
        Send(mB, 8, UnitGetId(mA.pUnit));
    }
    ~ScopedParty() {
        // A party of one left behind is disbanded (RemoveUnitFromParty), so A leaving frees both.
        Send(mA, 9, UnitGetId(mA.pUnit));
        mA.Drain();
        mB.Drain();
    }
    ScopedParty(const ScopedParty &) = delete;
    ScopedParty & operator=(const ScopedParty &) = delete;
    bool Ok() const {
        return D2Game::UNIT::SUnit::GetPartyId(mA.pUnit) != 0xffff && D2Game::UNIT::SUnit::GetPartyId(mA.pUnit) == D2Game::UNIT::SUnit::GetPartyId(mB.pUnit);
    }

private:
    static void Send(TestPlayer & t, uint8_t nAction, uint32_t nGuid) {
        std::vector<uint8_t> a = {0x5e, nAction, (uint8_t)nGuid, (uint8_t)(nGuid >> 8), (uint8_t)(nGuid >> 16), (uint8_t)(nGuid >> 24)};
        SendRawPacket(t, a);
    }
    TestPlayer & mA;
    TestPlayer & mB;
};

// Frees every monster that is not in aKeep (what a case spawned, minions included).
inline int FreeMonstersExcept(::SGAMEDATA * pGame, const std::vector<uint32_t> & aKeep) {
    int nFreed = 0;
    for (uint32_t nGuid : D2GamePlayersTest::UnitGuids(pGame, UNIT_MONSTER)) {
        bool bKeep = false;
        for (uint32_t k : aKeep) {
            bKeep = bKeep || k == nGuid;
        }
        if (!bKeep) {
            FreeMonsterByGuid(pGame, nGuid);
            nFreed++;
        }
    }
    return nFreed;
}

}  // namespace d2game_quests_a3
