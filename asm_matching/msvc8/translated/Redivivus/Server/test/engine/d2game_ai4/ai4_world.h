// Redivivus' own code, not recovered from any Blizzard binary.
//
// Helpers for the monster AI cases of this directory, on top of d2game_monai3's field: the skill a
// monster is casting, a think run through the real dispatch (ExecuteAiFunc), and pets owned through
// EngineTest::SetMonsterOwner.
#pragma once

#include "Redivivus/Server/test/engine/d2game_monai3/ai3_world.h"

#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Monster/Ai/AI.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Source/D2Game/Unit/SUnitDmg.h"

namespace d2game_ai4 {

using namespace d2game_monai3;
using d2game_monai2::kSturdyHp;
using d2game_monai2::Distance;
using d2game_monai2::MakeSturdy;
using d2game_units::Stat;
using d2game_units::UnitScope;

// The skill UnitCastSkill (AiTactics 0x005dc5e0 area) made current, -1 when none.
inline int32_t CastSkill(D2UnitStrc * pMon) {
    D2SkillStrc * pSkill = D2Common::Units::GetCurrentSkill(pMon);
    if (!pSkill) {
        return -1;
    }
    return (int32_t)D2Common::Skills::GetSkillId(pSkill, (char *)__FILE__, __LINE__);
}

// The think through ExecuteAiFunc (AiThink 0x005d4160 area): the stun and door checks, AiDecideTarget
// (target, distance, engagement) and the distance checks, then the AI record's function.
inline void Dispatch(::SGAMEDATA * pGame, D2UnitStrc * pMon) {
    D2Game::Monster::AI::ExecuteAiFunc(pGame, pMon, 0, 0);
}

// A monstats.txt skill column (Skill1..Skill8, 1-based) and its mode (Sk1mode..).
inline int32_t Skill(D2UnitStrc * pMon, int n) {
    return (int32_t)D2Game::Monster::MonsterMode::GetMonStatsTxtFromUnitInline(pMon)->aSkill[n - 1];
}
inline uint32_t SkMode(D2UnitStrc * pMon, int n) {
    return (uint32_t)D2Game::Monster::MonsterMode::GetMonStatsTxtFromUnitInline(pMon)->aSkMode[n - 1];
}

inline void SetLife(D2UnitStrc * p, int nPct) {
    const int nMax = D2Common::Stats::StatsEx::StatsGetCurrentStat(p, UNITSTAT_maxhp, 0);
    int32_t n = (int32_t)((int64_t)nMax * nPct / 100);
    if (n < 0x100) {
        n = 0x100;
    }
    D2Common::Stats::StatsEx::SetUnitStat(p, UNITSTAT_hitpoints, n, 0);
}

}  // namespace d2game_ai4

namespace d2game_ai4 {

// A monster of row nClass at (dx, dy) from the field player, killed by the player and left lying
// (KillMonster, then frames until its death animation ends in Dead): a corpse FindNearbyCorpse takes.
inline D2UnitStrc * Corpse(Field & f, int nClass, int dx, int dy, uint32_t nSeed) {
    D2UnitStrc * p = f.Spawn(nClass, dx, dy, nSeed);
    if (!p) {
        return nullptr;
    }
    D2Game::UNIT::SUnitDmg::KillMonster(f.Game(), p, f.Player(), 1);
    for (int i = 0; i < 80 && Mode(p) != kModeDead; i++) {
        f.Run(1);
    }
    return Mode(p) == kModeDead ? p : nullptr;
}

// A monster at exactly (dx, dy) from pNear, or null when the spawn moved it off that spot.
inline D2UnitStrc * SpawnAt(Field & f, int nClass, D2UnitStrc * pNear, int dx, int dy, uint32_t nSeed) {
    const POINT tNear = Coords(pNear);
    const POINT tPl = Coords(f.Player());
    D2UnitStrc * p = f.Spawn(nClass, tNear.x - tPl.x + dx, tNear.y - tPl.y + dy, nSeed);
    if (!p) {
        return nullptr;
    }
    const POINT t = Coords(p);
    if (t.x != tNear.x + dx || t.y != tNear.y + dy) {
        f.Free(p);
        return nullptr;
    }
    return p;
}

}  // namespace d2game_ai4

namespace d2game_ai4 {

// A monster on the ring of spots nRing subtiles from pNear (the eight compass points, tried in turn),
// at exactly that spot; with nRing 1 also in pNear's melee reach. Null when none takes it.
inline D2UnitStrc * SpawnRing(Field & f, int nClass, D2UnitStrc * pNear, int nRing, uint32_t nSeed) {
    static const int kDir[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
    for (const auto & d : kDir) {
        D2UnitStrc * p = SpawnAt(f, nClass, pNear, d[0] * nRing, d[1] * nRing, nSeed);
        if (!p) {
            continue;
        }
        if (nRing == 1 && !D2Common::Units::IsInMeleeRange(p, pNear, 0)) {
            f.Free(p);
            continue;
        }
        return p;
    }
    return nullptr;
}

}  // namespace d2game_ai4
