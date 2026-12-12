// Redivivus' own code, not recovered from any Blizzard binary.
//
// The shared setup of the D2Game object cases: objects spawned through SpawnUnitByType beside a
// d2game_players TestPlayer (a character joined through the engine, so it has its charstats.txt
// life and mana) in the Rogue Encampment, operated through InteractWithObject (the 0x13 interact
// handler's server half), and everything a case added freed by the d2game_units UnitScope.
#pragma once

#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Common/D2Common.globals.h"
#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Game/Objects/Objects.h"
#include "Source/D2Game/Objects/ObjectsMode.h"

#include <vector>

namespace d2game_objects {

using d2game_items::Town;
using D2GamePlayersTest::TestPlayer;
using d2game_units::UnitScope;

inline D2ObjectsTxt * ObjTxt(int nClass) {
    return D2Common::DATATBLS::ObjectTbls::ObjectsGetLine(nClass);
}

// The first objects.txt row with the operate function, or -1.
inline int FirstWithOperateFn(int nOperateFn, int nFrom = 0) {
    const int nRows = D2Common::DATATBLS::ObjectTbls::nTxtObjectsSize;
    for (int i = nFrom; i < nRows; i++) {
        if ((uint8_t)ObjTxt(i)->OperateFn == nOperateFn) {
            return i;
        }
    }
    return -1;
}

// An object of the class spawned (dx, dy) from the player, in the player's room.
inline D2UnitStrc * SpawnObject(D2UnitStrc * pPlayer, int nClass, int nDx = 3, int nDy = 3) {
    const int nX = D2Common::Units::GetXPosFromDynamicPathUnit(pPlayer);
    const int nY = D2Common::Units::GetYPosFromDynamicPathUnit(pPlayer);
    return D2Game::UNIT::SUnit::SpawnUnitByType(Town().pGame, D2Common::Units::UnitGetRoom(pPlayer), UNIT_OBJECT, nClass,
                                                nX + nDx, nY + nDy, 0, 0);
}

// The player operates the object as the interact handler does; the handler's result.
inline BOOL Operate(D2UnitStrc * pPlayer, D2UnitStrc * pObject) {
    int nFlags = 0;
    return D2Game::Objects::ObjectsMode::InteractWithObject(Town().pGame, pPlayer, UNIT_OBJECT, pObject->nUnitGUID, &nFlags);
}

inline uint32_t ModeOf(D2UnitStrc * pObject) {
    return pObject->eAnimMode.eObjectMode;
}

inline int32_t Stat(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return D2Common::Stats::StatsEx::StatsGetCurrentStat(pUnit, eStat, 0);
}

inline void SetStat(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue) {
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, eStat, nValue, 0);
}

// The game's units of the type that the scope did not have when it was made.
inline std::vector<D2UnitStrc *> AddedOfType(const UnitScope & tScope, int eType) {
    std::vector<D2UnitStrc *> tOut;
    for (D2UnitStrc * p : d2game_units::UnitsOfType(eType)) {
        if (!tScope.tBefore.count(std::make_pair(eType, p->nUnitGUID))) {
            tOut.push_back(p);
        }
    }
    return tOut;
}

// One server frame of timers for the shared game (d2game_units::Tick).
inline void Tick(int nFrames = 1) {
    d2game_units::Tick(nFrames);
}

}  // namespace d2game_objects

#define OBJECTS_TEST_REQUIRE_TOWN()                       \
    ENGINE_TEST_REQUIRE_DATA();                           \
    REQUIRE(d2game_items::Town().pGame != nullptr);       \
    REQUIRE(d2game_units::GetWorld() != nullptr)
