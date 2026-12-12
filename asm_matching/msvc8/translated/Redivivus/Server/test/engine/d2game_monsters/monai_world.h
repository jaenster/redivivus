// Redivivus' own code, not recovered from any Blizzard binary.
//
// The arena the monster AI cases run in: a fixture player moved out of town into the Blood Moor
// room of units_world.h, made too sturdy to die, with monsters spawned beside it whose AI the
// engine's own timers drive (EVENTTYPE 2 is ExecuteAiFunc, D2Game.cpp timer table).
#pragma once

#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Unit/SUnit.h"

namespace d2game_monsters {

using d2game_units::GetWorld;
using d2game_units::World;

// Hit points (in 1/256 units, as the stat stores them) that no monster in a few hundred frames
// removes.
constexpr int32_t kSturdyHp = 200000 << 8;

inline void MakeSturdy(D2UnitStrc * pUnit) {
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_maxhp, kSturdyHp, 0);
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_hitpoints, kSturdyHp, 0);
}

inline POINT Coords(D2UnitStrc * pUnit) {
    POINT t;
    D2Common::Units::GetCoords(pUnit, &t);
    return t;
}

// A test player standing in the Blood Moor at the world spawn point. Ok() is false when the join
// or the move failed.
struct Arena {
    D2GamePlayersTest::TestPlayer tPlayer;
    bool bMoved = false;
    // bInTown keeps the player at its Rogue Encampment spawn instead.
    explicit Arena(uint8_t nClass = 1, const char * szName = "MonAi", bool bInTown = false)
        : tPlayer(nClass, szName) {
        World * pWorld = GetWorld();
        if (!pWorld || !tPlayer.Ok()) {
            return;
        }
        bMoved = bInTown || D2Game::UNIT::SUnit::RelocateUnit(pWorld->pGame, tPlayer.pUnit, pWorld->pRoom, pWorld->nX, pWorld->nY, 0, 0) != 0;
        MakeSturdy(tPlayer.pUnit);
        UpdateClient();
    }
    bool Ok() const { return bMoved && tPlayer.Ok(); }
    D2UnitStrc * Player() const { return tPlayer.pUnit; }
    // The server's per-frame client update (sUpdateClients): on a room change it reveals the rooms
    // around the player to its client, which counts the client in each (the AI's target scans skip
    // rooms no client sees). The packets it queues are dropped.
    void UpdateClient() {
        D2Game::GAME::Clients::UpdateSingleClient(tPlayer.pGame, tPlayer.pClient);
        tPlayer.Drain();
    }
    // nFrames server frames: the timers, then the client update, with the player kept alive.
    void Run(int nFrames) {
        for (int i = 0; i < nFrames; i++) {
            d2game_units::Tick();
            UpdateClient();
            MakeSturdy(tPlayer.pUnit);
        }
    }
};

}  // namespace d2game_monsters
