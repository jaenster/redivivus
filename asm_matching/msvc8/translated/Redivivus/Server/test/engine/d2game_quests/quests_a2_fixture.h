// Redivivus' own code, not recovered from any Blizzard binary.
//
// Helpers of the Act II quest cases (quests_a2_*_test.cpp): objects spawned beside a fixture player
// and freed again, npc message events, gossip row checks, and quest items handed to the player
// through the engine's own pick-up path.
#pragma once

#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Items/Items/Drop.h"

#include <initializer_list>
#include <vector>

namespace d2game_quests_a2 {

using namespace D2GamePlayersQuestTest;
using D2GamePlayersTest::TestPlayer;

// An object of objects.txt row nClass in the player's room, spawned as the room spawner does
// (SpawnUnitByType, which runs the row's init function), and removed the way CleanUpClient removes a
// unit.
class ScopedObject {
public:
    ScopedObject(TestPlayer & tPlayer, int nClass, int nDx = 2, int nDy = 2) : mpGame(tPlayer.pGame) {
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
        if (pRoom) {
            mpUnit = D2Game::UNIT::SUnit::SpawnUnitByType(mpGame, pRoom, UNIT_OBJECT, nClass,
                                                          D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit) + nDx,
                                                          D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit) + nDy, 0, 0);
        }
    }
    ~ScopedObject() {
        if (mpUnit) {
            D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(mpUnit);
            if (pRoom) {
                D2Common::DUNGEON::Dungeon::AllocDrlgDelete(pRoom, UNIT_OBJECT, UnitGetId(mpUnit));
            }
            D2Game::UNIT::SUnit::FreeServerUnit(mpGame, mpUnit);
        }
    }
    ScopedObject(const ScopedObject &) = delete;
    ScopedObject & operator=(const ScopedObject &) = delete;
    D2UnitStrc * Get() const { return mpUnit; }

private:
    ::SGAMEDATA * mpGame;
    D2UnitStrc * mpUnit = nullptr;
};

// A spawn point in a room of an Act II level: the act's drlg is loaded on first use (as a player
// entering the act loads it) and the room found by the drlg spawner, as the units fixture finds its
// Blood Moor room.
struct Spot {
    D2RoomStrc * pRoom = nullptr;
    int nX = 0;
    int nY = 0;
};
inline bool Act2Spot(::SGAMEDATA * pGame, eD2LevelId eLevel, Spot & tSpot) {
    D2Game::GAME::Level::EnsureDrlgActLoaded(pGame, 1);
    if (!pGame->pAct[1]) {
        return false;
    }
    tSpot.pRoom = D2Common::DUNGEON::Dungeon::SpawnUnit(pGame->pAct[1], eLevel, 0, &tSpot.nX, &tSpot.nY, 1);
    return tSpot.pRoom != nullptr;
}

// A monster of MonStats row nClass at a spot, spawned and removed as ScopedNpc does.
class ScopedMonster {
public:
    ScopedMonster(::SGAMEDATA * pGame, const Spot & tSpot, uint32_t nClass) : mpGame(pGame) {
        if (tSpot.pRoom) {
            mpUnit = Q::SpawnMonsterNearCoords(pGame, tSpot.nX, tSpot.nY, tSpot.pRoom, 0, nClass);
        }
    }
    ~ScopedMonster() {
        if (mpUnit) {
            D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(mpUnit);
            if (pRoom) {
                D2Common::DUNGEON::Dungeon::AllocDrlgDelete(pRoom, UNIT_MONSTER, UnitGetId(mpUnit));
            }
            D2Game::UNIT::SUnit::FreeServerUnit(mpGame, mpUnit);
        }
    }
    ScopedMonster(const ScopedMonster &) = delete;
    ScopedMonster & operator=(const ScopedMonster &) = delete;
    D2UnitStrc * Get() const { return mpUnit; }

private:
    ::SGAMEDATA * mpGame;
    D2UnitStrc * mpUnit = nullptr;
};

// The item units of the game whose GUID is not in aBefore (what a case dropped), by ItemsTxt code.
inline int CountNewItems(::SGAMEDATA * pGame, const std::vector<uint32_t> & aBefore, uint32_t dwCode) {
    int n = 0;
    for (uint32_t nGuid : D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM)) {
        bool bOld = false;
        for (uint32_t nOld : aBefore) {
            bOld = bOld || nOld == nGuid;
        }
        if (bOld) {
            continue;
        }
        D2UnitStrc * pItem = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid);
        if (pItem && D2Common::ITEMS::Items::GetItemsTxtCode(pItem) == dwCode) {
            n++;
        }
    }
    return n;
}

// Event 0xB for the player: npc nNpc finished message nMessage.
inline void Message(QUESTCALLBACKFN fpCallback, D2QuestDataStrc * pQuest, TestPlayer & tPlayer, int16_t nNpc, uint16_t nMessage,
                    D2UnitStrc * pTarget = nullptr) {
    D2QuestArgStrc tArg = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, nNpc, nMessage);
    if (pTarget) {
        tArg.pTarget = pTarget;
    }
    fpCallback(pQuest, &tArg);
}

// The gossip a seeded roll picks equals one of the rows in aRows (and that row has lines for nNpc).
inline bool IsOneOfRows(const std::vector<int> & aGot, D2QuestDataStrc * pQuest, std::initializer_list<int> aRows, int nNpc) {
    if (aGot.empty()) {
        return false;
    }
    for (int nRow : aRows) {
        if (aGot == GossipStrings(pQuest, nRow, nNpc)) {
            return true;
        }
    }
    return false;
}

// The 0x5D quest state packet (6 bytes) the engine queued for the player since the last drain.
inline std::vector<uint8_t> QuestAlert(TestPlayer & tPlayer) {
    return D2GamePlayersTest::FindPacket(tPlayer.Drain(), 0x5d, 6);
}

// A quest item handed to the player: dropped beside the town spawn and picked into the inventory by the
// engine's pick-up path (items_fixture GiveItem); null when it did not fit. CleanUpClient frees it with
// the player.
inline D2UnitStrc * GiveQuestItem(TestPlayer & tPlayer, const char * szCode) {
    return d2game_items::GiveItem(tPlayer.pUnit, szCode, 0, 0, true);
}

// Clears a bit of the game-wide quest record (the counterpart of SetQuestRecordState).
inline void ClearGameFlag(::SGAMEDATA * pGame, eD2Quests nQuest, eD2QuestState eState) {
    D2Common::QuestRecord::UnsetQuestState(pGame->pQuestControl->pQuestFlags, nQuest, eState);
}

inline bool HasItem(TestPlayer & tPlayer, uint32_t dwCode) {
    return D2Game::ITEMS::Items::Drop::HasQuestItem(tPlayer.pGame, tPlayer.pUnit, dwCode) != nullptr;
}

// The four-character item codes the Act II quests test (ItemsTxt dwCode, little endian).
constexpr uint32_t kCodeHst = 0x20747368;  // "hst " Horadric Staff
constexpr uint32_t kCodeMsf = 0x2066736d;  // "msf " Staff of Kings
constexpr uint32_t kCodeVip = 0x20706976;  // "vip " Amulet of the Viper
constexpr uint32_t kCodeBox = 0x20786f62;  // "box " Horadric Cube
constexpr uint32_t kCodeTr1 = 0x20317274;  // "tr1 " Horadric Scroll
constexpr uint32_t kCodeAss = 0x20737361;  // "ass " Book of Skill

}  // namespace d2game_quests_a2
