// Redivivus' own code, not recovered from any Blizzard binary.
//
// Helpers for the monster AI cases of this directory: the Cold Plains field of d2game_monai2, plus a
// think function called directly with an AI parameter block the case fills (target, distance,
// engagement), so each branch of a think is reached on purpose, and the AI think timer it scheduled.
#pragma once

#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

#include <string.h>

#include "Source/D2Client/Unit/Monster.h"
#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Monster/MonsterRegion.h"
#include "Source/D2Game/Objects/Objects.h"
#include "Source/D2Game/Monster/MonsterMode.inline.h"
#include "Source/D2Game/Monster/MonsterRegion.inline.h"

namespace d2game_monai3 {

using d2game_monai2::AiOf;
using d2game_monai2::Coords;
using d2game_monai2::Field;
using d2game_monai2::FindMonster;
using d2game_monai2::Mode;
using d2game_monai2::V;

typedef void(__fastcall * ThinkFn)(::SGAMEDATA *, D2UnitStrc *, D2AiParamStrc *);

// The monster modes (monmode.txt rows).
constexpr uint32_t kModeDeath = 0;
constexpr uint32_t kModeNeutral = 1;
constexpr uint32_t kModeWalk = 2;
constexpr uint32_t kModeGetHit = 3;
constexpr uint32_t kModeAttack1 = 4;
constexpr uint32_t kModeAttack2 = 5;
constexpr uint32_t kModeBlock = 6;
constexpr uint32_t kModeCast = 7;
constexpr uint32_t kModeSkill1 = 8;
constexpr uint32_t kModeSkill2 = 9;
constexpr uint32_t kModeSkill3 = 10;
constexpr uint32_t kModeSkill4 = 11;
constexpr uint32_t kModeDead = 12;

inline void SetSeed(D2UnitStrc * p, uint32_t n) {
    D2Common::Seed::InitSeedParam666(&p->sSeed, (int32_t)n);
}

// The parameter block ExecuteAiFunc (0x005d4160 area) builds: AI record, monstats rows, the target
// and its distance and engagement as AiDecideTarget leaves them.
inline D2AiParamStrc Param(D2UnitStrc * pMon, D2UnitStrc * pTarget, int32_t nDistance, int32_t bEngaged) {
    D2AiParamStrc t;
    memset(&t, 0, sizeof(t));
    t.pMonsterAiGeneral = AiOf(pMon);
    t.pMonStats = D2Game::Monster::MonsterMode::GetMonStatsTxtFromUnitInline(pMon);
    t.pMonStats2 = D2Game::Monster::MonsterRegion::GetMonStats2TxtFromUnitInline(pMon);
    t.pTarget = pTarget;
    t.nDistanceToTarget = nDistance;
    t.bEngagedInCombat = bEngaged;
    return t;
}

inline void Think(ThinkFn pfn, ::SGAMEDATA * pGame, D2UnitStrc * pMon, D2UnitStrc * pTarget, int32_t nDistance,
                  int32_t bEngaged) {
    D2AiParamStrc t = Param(pMon, pTarget, nDistance, bEngaged);
    pfn(pGame, pMon, &t);
}

// The same with another monstats.txt row's AI parameters and skills, for a think whose row the engine
// does not place (a think reads only pAiParam->pMonStats for them).
inline void ThinkAs(ThinkFn pfn, ::SGAMEDATA * pGame, D2UnitStrc * pMon, int nRow, D2UnitStrc * pTarget,
                    int32_t nDistance, int32_t bEngaged) {
    D2AiParamStrc t = Param(pMon, pTarget, nDistance, bEngaged);
    t.pMonStats = d2game_units::MonStats(nRow);
    pfn(pGame, pMon, &t);
}

// Frames until the monster's next AI think (its UNITEVENTCALLBACK_AITHINK timer), -1 when none.
inline int32_t ThinkIn(::SGAMEDATA * pGame, D2UnitStrc * pMon) {
    const uint32_t n = D2Game::GAME::Event::GetTimerFrame(pGame, pMon, (eD2TimerTypeDWORD)UNITEVENTCALLBACK_AITHINK);
    if (!n) {
        return -1;
    }
    return (int32_t)(n - pGame->dwGameFrame);
}

// A monster placed as CreateMonster (0x005a9c90 area) places one once it has its spot, for rows whose
// own spawn rules refuse the Cold Plains (a spawnCol 1 row like the swamp dweller only spawns on a
// room's water tiles): CreateUnit at (dx, dy) from the player, the region's spawn count, its coord list.
inline D2UnitStrc * SpawnRaw(Field & f, int nClass, int dx, int dy, uint32_t nSeed) {
    const POINT t = Coords(f.Player());
    D2RoomStrc * pRoom = D2Common::Collision::DungeonFindRoomGame(f.Room(), t.x + dx, t.y + dy);
    if (!pRoom) {
        return nullptr;
    }
    d2game_units::ResetSeed(nSeed);
    D2UnitStrc * p = D2Game::UNIT::SUnit::CreateUnit(UNIT_MONSTER, nClass, t.x + dx, t.y + dy, f.Game(), pRoom, 1,
                                                     (int32_t)kModeNeutral, 0);
    if (!p) {
        return nullptr;
    }
    D2Game::Monster::MonsterRegion::IncreaseMonsterSpawnCount(f.Game()->pMonsterRegion, pRoom, p, 0);
    D2Game::Objects::MonsterSetSpawnCoordList(p, D2Common::DUNGEON::Dungeon::DrlgRoomGetCoordListFromSubtilePos(pRoom, t.x + dx, t.y + dy));
    SetSeed(p, nSeed);
    return p;
}

// A monstats.txt AI parameter (aip1..aip8, 1-based as the table's columns) for the game's difficulty.
inline int32_t Aip(int nRow, ::SGAMEDATA * pGame, int n) {
    return d2game_units::MonStats(nRow)->aip[n - 1][pGame->nDifficulty];
}
inline int32_t Aip(D2UnitStrc * pMon, ::SGAMEDATA * pGame, int n) {
    return D2Game::Monster::MonsterMode::GetMonStatsTxtFromUnitInline(pMon)->aip[n - 1][pGame->nDifficulty];
}

// Back to neutral mode as the AI puts a monster there (ChangeModeAndTargetUnit 0x005ddf90).
inline void ToNeutral(::SGAMEDATA * pGame, D2UnitStrc * pMon) {
    D2Game::Monster::AI::ChangeModeAndTargetUnit(pGame, pMon, (int32_t)kModeNeutral, nullptr);
}


// The game's seed step on a copy: the value UnitGetModuloFromSeed reduces (low * 0x6AC690C5 + high,
// the low word kept).
inline uint32_t NextRoll(const D2SeedStrc & tSeed) {
    const uint64_t n = (uint64_t)(uint32_t)tSeed.nSeedLow * 0x6ac690c5u + (uint64_t)(uint32_t)tSeed.nSeedHigh;
    return (uint32_t)n;
}
inline D2SeedStrc Step(const D2SeedStrc & tSeed) {
    const uint64_t n = (uint64_t)(uint32_t)tSeed.nSeedLow * 0x6ac690c5u + (uint64_t)(uint32_t)tSeed.nSeedHigh;
    D2SeedStrc t = tSeed;
    t.nSeedLow = (uint32_t)n;
    t.nSeedHigh = (uint32_t)(n >> 32);
    return t;
}
// The n-th roll % nMod from the unit's seed as it is now (n = 0 the next one).
inline uint32_t Roll(D2UnitStrc * p, int n, uint32_t nMod) {
    D2SeedStrc t = p->sSeed;
    for (int i = 0; i < n; i++) {
        t = Step(t);
    }
    return NextRoll(t) % nMod;
}

}  // namespace d2game_monai3
