// Redivivus' own code, not recovered from any Blizzard binary.
//
// Helpers of the quests3 cases: the Act I quest fixture (objects, rooms, spawn cleanup) plus monster
// spawns beside a player, unit timers and umods, and drained-packet lookups.
#pragma once

#include "Redivivus/Server/test/engine/d2game_quests/quests_quests_a1_fixture.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Unit/SUnit.h"

#include <string.h>

#include <set>
#include <vector>

namespace quests3 {

using D2GamePlayersTest::TestPlayer;
using namespace D2GamePlayersQuestTest;
using d2game_quests_a1::ScopedUnit;
using d2game_quests_a1::OperateArg;
using d2game_quests_a1::InitArg;
using d2game_quests_a1::QuestStatePackets;
using d2game_quests_a1::GiveItem;
using d2game_quests_a1::HasItem;
using d2game_quests_a1::Unset;
namespace Q = D2Game::Quests::QUESTS;

// The Act I fixture's SpawnScope, which first takes the collision of every monster added since it
// began out of its room (ClearUnitCollision): FreeServerUnit leaves it behind, and a stale monster
// footprint moves later cases' players off the tile they are put on.
class SpawnScope : public d2game_quests_a1::SpawnScope {
public:
    explicit SpawnScope(::SGAMEDATA * pGame) : d2game_quests_a1::SpawnScope(pGame), mpGame(pGame) {}
    ~SpawnScope() {
        for (uint32_t nGuid : Added(UNIT_MONSTER)) {
            if (D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(mpGame, UNIT_MONSTER, nGuid)) {
                D2GamePlayersTest::ClearUnitCollision(p);
            }
        }
    }

private:
    ::SGAMEDATA * mpGame;
};

// A monster of MonStats row nClass spawned (nDx, nDy) off the player the way quests spawn theirs.
inline D2UnitStrc * MonsterBeside(TestPlayer & tPlayer, uint32_t nClass, int nDx, int nDy) {
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    if (!pRoom) {
        return nullptr;
    }
    return Q::SpawnMonsterNearCoords(tPlayer.pGame, D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit) + nDx,
                                     D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit) + nDy, pRoom, 0, nClass);
}

inline bool HasUmod(D2UnitStrc * pMonster, uint8_t nUmod) {
    const uint8_t * p = pMonster->pUnitData.pUnitDataMonster->MonUModList;
    for (int i = 0; p && i < 9 && p[i]; i++) {
        if (p[i] == nUmod) {
            return true;
        }
    }
    return false;
}

// The frame a unit's timer of type nType is due, 0 when it has none.
inline uint32_t TimerFrame(::SGAMEDATA * pGame, D2UnitStrc * pUnit, uint32_t nType) {
    return D2Game::GAME::Event::GetTimerFrame(pGame, pUnit, nType);
}

inline uint32_t ItemCode(D2UnitStrc * pItem) {
    return D2Common::ITEMS::Items::GetItemsTxtCode(pItem);
}

// How many ground items added since the scope began carry ItemsTxt code nCode.
inline int AddedItemsOfCode(::SGAMEDATA * pGame, const SpawnScope & tSpawn, uint32_t nCode) {
    int n = 0;
    for (uint32_t nGuid : tSpawn.Added(UNIT_ITEM)) {
        D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid);
        n += p && ItemCode(p) == nCode ? 1 : 0;
    }
    return n;
}

inline D2UnitStrc * AddedOfClass(::SGAMEDATA * pGame, const SpawnScope & tSpawn, int nType, int nClass) {
    for (uint32_t nGuid : tSpawn.Added(nType)) {
        D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, (eD2UnitType)nType, nGuid);
        if (p && (int)p->nClassId == nClass) {
            return p;
        }
    }
    return nullptr;
}

// Every unit the game holds when made; when it ends, frees the units added since (FreeUnitsExcept:
// whatever the case's spawns or room activations left, presets of newly loaded rooms included).
// Declare it after the case's TestPlayer so the player is kept.
class UnitsKeep {
public:
    explicit UnitsKeep(::SGAMEDATA * pGame) : mpGame(pGame), mtKeep(EngineTest::GameUnits(pGame)) {}
    ~UnitsKeep() { EngineTest::FreeUnitsExcept(mpGame, mtKeep); }
    UnitsKeep(const UnitsKeep &) = delete;
    UnitsKeep & operator=(const UnitsKeep &) = delete;

private:
    ::SGAMEDATA * mpGame;
    std::set<std::pair<int32_t, uint32_t>> mtKeep;
};

// Item code as the quest code compares it: four ASCII bytes, little-endian.
constexpr uint32_t Code4(char a, char b, char c, char d) {
    return (uint32_t)(uint8_t)a | (uint32_t)(uint8_t)b << 8 | (uint32_t)(uint8_t)c << 16 | (uint32_t)(uint8_t)d << 24;
}

}  // namespace quests3
