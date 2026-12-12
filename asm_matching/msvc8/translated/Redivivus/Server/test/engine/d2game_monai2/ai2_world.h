// Redivivus' own code, not recovered from any Blizzard binary.
//
// The field the monster AI cases of this directory run in: a fixture player taken to the Cold
// Plains (WildernessScope), made too sturdy to die, with monsters spawned beside it whose thinks the
// engine's timers run. Each monster's own seed is set after the spawn (a unit's seed starts from the
// server's tick count), so its rolls repeat from run to run.
#pragma once

#include "Redivivus/Server/test/engine/engine_world.h"
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/Ai/AiGeneral.inline.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Monster/Ai/AI.h"
#include "Source/D2Game/Unit/SUnit.h"

namespace d2game_monai2 {

// levels.txt Id 3, Act 0.
constexpr int32_t kColdPlains = 3;

// Hit points (1/256 units) no monster removes in a few hundred frames.
constexpr int32_t kSturdyHp = 200000 << 8;

// A copy of a field, for doctest's assertions: they bind their operands by reference, and g++ refuses
// a reference to a member of a packed struct.
template <class T>
inline T V(T t) {
    return t;
}

inline void MakeSturdy(D2UnitStrc * pUnit) {
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_maxhp, kSturdyHp, 0);
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_hitpoints, kSturdyHp, 0);
}

inline POINT Coords(D2UnitStrc * pUnit) {
    POINT t;
    D2Common::Units::GetCoords(pUnit, &t);
    return t;
}

inline int Distance(D2UnitStrc * a, D2UnitStrc * b) {
    const POINT ta = Coords(a);
    const POINT tb = Coords(b);
    const int dx = ta.x > tb.x ? ta.x - tb.x : tb.x - ta.x;
    const int dy = ta.y > tb.y ? ta.y - tb.y : tb.y - ta.y;
    return dx > dy ? dx : dy;
}

inline D2UnitStrc * FindMonster(uint32_t nGuid) {
    return D2Game::UNIT::SUnit::FindUnitFromTable(d2game_units::GetWorld()->pGame, UNIT_MONSTER, nGuid);
}

inline D2AiGeneralStrc * AiOf(D2UnitStrc * pMon) {
    return D2Game::Ai::AiGeneral::GetAiGeneralFromUnitInline(pMon);
}

inline uint32_t Mode(D2UnitStrc * pUnit) {
    return pUnit->eAnimMode.eMonsterMode;
}

// A test player in the Cold Plains; the scopes are destroyed in reverse order, so the units a case
// spawned are freed (UnitScope) before the player walks home.
struct Field {
    D2GamePlayersTest::TestPlayer tPlayer;
    EngineTest::WildernessScope tWild;
    explicit Field(uint8_t nClass, const char * szName)
        : tPlayer(nClass, szName), tWild(tPlayer, kColdPlains) {
        if (Ok()) {
            MakeSturdy(tPlayer.pUnit);
            UpdateClient();
        }
    }
    bool Ok() const { return tPlayer.Ok() && tWild.Ok(); }
    ::SGAMEDATA * Game() const { return tPlayer.pGame; }
    D2UnitStrc * Player() const { return tPlayer.pUnit; }
    D2RoomStrc * Room() const { return D2Common::Units::UnitGetRoom(tPlayer.pUnit); }
    void UpdateClient() {
        D2Game::GAME::Clients::UpdateSingleClient(tPlayer.pGame, tPlayer.pClient);
        tPlayer.Drain();
    }
    // nFrames server frames, the player kept alive.
    void Run(int nFrames) {
        for (int i = 0; i < nFrames; i++) {
            d2game_units::Tick();
            UpdateClient();
            MakeSturdy(tPlayer.pUnit);
        }
    }
    // A monster of monstats.txt row nClass at (dx, dy) from the player, its seed set to nSeed; null
    // when no free tile takes it.
    D2UnitStrc * Spawn(int nClass, int dx, int dy, uint32_t nSeed, int nMode = 1) {
        const POINT t = Coords(Player());
        d2game_units::ResetSeed(nSeed);
        D2UnitStrc * p = D2Game::Monsters::Spawn::SpawnMonster(Game(), Room(), nClass, t.x + dx, t.y + dy, nMode);
        if (p) {
            D2Common::Seed::InitSeedParam666(&p->sSeed, (int32_t)nSeed);
        }
        return p;
    }
    // Frees a monster this case spawned, its collision out first (as UnitScope frees one).
    void Free(D2UnitStrc * p) {
        D2GamePlayersTest::ClearUnitCollision(p);
        d2game_units::FreeUnit(p);
    }
    // A monster in the player's melee reach (IsInMeleeRange with no extra range): the spawn moves a
    // monster off an occupied tile, so the spots around the player are tried in turn.
    D2UnitStrc * SpawnInReach(int nClass, uint32_t nSeed) {
        static const int kAround[8][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
        for (const auto & d : kAround) {
            D2UnitStrc * p = Spawn(nClass, d[0], d[1], nSeed);
            if (p && D2Common::Units::IsInMeleeRange(p, Player(), 0)) {
                return p;
            }
            if (p) {
                Free(p);
            }
        }
        return nullptr;
    }
};

}  // namespace d2game_monai2
