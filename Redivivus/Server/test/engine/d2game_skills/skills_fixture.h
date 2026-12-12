// Redivivus' own code, not recovered from any Blizzard binary.
//
// The D2Game skill cases' world: a fixture player (d2game_players) moved out of town into the units
// world's Blood Moor room (d2game_units), with the weapons a skill needs, a target to aim at (a hostile
// monster, a corpse or a ground item, as the skill's skills.txt flags ask), and a cast made the way the
// engine makes one: SelectSkill (the 0x3c select packet), the target on the unit's path, SrvStartSkill
// (the mode's start) and PeriodicSkillSpawnAndTimer (the action frame). What a cast made (missiles,
// monsters, states) is recorded, and the states and units it left behind are removed again, so the
// shared game ends as it began.
#pragma once

#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Skills/SkillsServer.h"
#include "Source/D2Game/Unit/SUnitDmg.h"

#include <set>
#include <utility>
#include <vector>

namespace d2game_skills {

using d2game_units::GetWorld;
using d2game_units::World;

namespace SkSrv = D2Game::SKILLS::SkillsServer;

inline ::SGAMEDATA * Game() {
    return GetWorld()->pGame;
}

inline D2SkillsTxt * SkillTxt(int nSkill) {
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    if (nSkill < 0 || nSkill >= pTables->nTxtSkillsCount) {
        return nullptr;
    }
    return pTables->pTxtSkills + nSkill;
}

inline int SkillCount() {
    return D2Common::ITEMS::Items::sgptDataTable->nTxtSkillsCount;
}

inline int StateCount() {
    return D2Common::ITEMS::Items::sgptDataTable->nTxtStatesSize;
}

inline int MissileCount() {
    return D2Common::ITEMS::Items::sgptDataTable->nTxtMissilesSize;
}

// skills.txt flag bit n, as the engine tests it (aFlagBytes[n / 8] & 1 << n % 8).
inline bool SkillFlag(const D2SkillsTxt * pTxt, int nBit) {
    return (pTxt->aFlagBytes[nBit / 8] >> (nBit % 8) & 1) != 0;
}
enum {
    kFlagPassive = 4,
    kFlagAura = 5,
    kFlagInTown = 8,
    kFlagTargetCorpse = 24,
    kFlagTargetPet = 25,
    kFlagTargetAlly = 26,
    kFlagTargetItem = 27,
};

inline bool HasState(D2UnitStrc * pUnit, int nState) {
    return pUnit && nState >= 0 && nState < StateCount() && D2Common::DATATBLS::ItemStats::StatsGetState(pUnit, (eD2States)nState) != 0;
}

// The states a unit has, by states.txt row.
inline std::vector<bool> States(D2UnitStrc * pUnit) {
    std::vector<bool> a((size_t)StateCount());
    for (int i = 0; i < StateCount(); i++) {
        a[(size_t)i] = HasState(pUnit, i);
    }
    return a;
}

// Takes off every state the unit did not have in aBefore, with its stat list, as D2UpdateState
// (SkillsServer.cpp) removes the states of a group.
inline void RestoreStates(D2UnitStrc * pUnit, const std::vector<bool> & aBefore) {
    for (int i = 0; i < StateCount(); i++) {
        if (aBefore[(size_t)i] || !HasState(pUnit, i)) {
            continue;
        }
        D2Common::DATATBLS::ItemStats::SetState(pUnit, (eD2States)i, 0);
        D2StatListExStrc * pStatList = D2Common::Stats::StatsEx::GetStatsByState(pUnit, (eD2States)i);
        if (pStatList) {
            D2Common::Stats::StatsEx::RemoveAndRecalc(pUnit, pStatList);
            D2Common::Stats::StatsEx::FreeStatList(&pStatList->sStatList);
        }
    }
}

inline int32_t Stat(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return D2Common::Stats::StatsEx::StatsGetCurrentStat(pUnit, eStat, 0);
}

// Hit points, mana and stamina back to their maxima (stats hold them in 1/256).
inline void Refill(D2UnitStrc * pUnit) {
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_hitpoints, Stat(pUnit, UNITSTAT_maxhp), 0);
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_mana, Stat(pUnit, UNITSTAT_maxmana), 0);
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_stamina, Stat(pUnit, UNITSTAT_maxstamina), 0);
}

// The weapons a player holds for a skill: item codes for the right and left hand, null to keep what
// the new character starts with.
struct Loadout {
    const char * szRight = nullptr;
    const char * szLeft = nullptr;
};

// A fixture player of class nClass with the loadout in hand, standing in the units world's room.
struct FieldPlayer {
    D2GamePlayersTest::TestPlayer tPlayer;
    bool bPlaced = false;
    bool bArmed = true;

    FieldPlayer(uint8_t nClass, const char * szName, Loadout tLoadout = Loadout()) : tPlayer(nClass, szName) {
        World * pWorld = GetWorld();
        if (!tPlayer.Ok() || !pWorld) {
            return;
        }
        // Armed in town, where the item fixture drops what it hands over.
        if (tLoadout.szRight) {
            bArmed = Replace(BODYLOC_L_ARM, nullptr) && Replace(BODYLOC_R_ARM, tLoadout.szRight) &&
                     (!tLoadout.szLeft || Replace(BODYLOC_L_ARM, tLoadout.szLeft));
        }
        bPlaced = D2Game::UNIT::SUnit::RelocateUnit(pWorld->pGame, tPlayer.pUnit, pWorld->pRoom, pWorld->nX, pWorld->nY, 1, 0) != 0;
        D2Common::Stats::StatsEx::SetUnitStat(tPlayer.pUnit, UNITSTAT_strength, 200, 0);
        D2Common::Stats::StatsEx::SetUnitStat(tPlayer.pUnit, UNITSTAT_dexterity, 200, 0);
        // Enough life (in 1/256) to outlast the monster spells cast beside it.
        D2Common::Stats::StatsEx::SetUnitStat(tPlayer.pUnit, UNITSTAT_maxhp, 50000 << 8, 0);
        Refill(tPlayer.pUnit);
    }
    D2UnitStrc * Unit() const { return tPlayer.pUnit; }
    bool Ok() const { return tPlayer.Ok() && bPlaced && bArmed; }

    // Back to the spawn point with full hit points and mana.
    void Reset() {
        World * pWorld = GetWorld();
        D2Game::UNIT::SUnit::RelocateUnit(pWorld->pGame, tPlayer.pUnit, pWorld->pRoom, pWorld->nX, pWorld->nY, 1, 0);
        Refill(tPlayer.pUnit);
    }

private:
    // Takes off what the body location holds (freed) and wears a new item of szCode there, if given.
    bool Replace(eD2BodyLoc eLoc, const char * szCode) {
        ::SGAMEDATA * pGame = tPlayer.pGame;
        D2UnitStrc * pUnit = tPlayer.pUnit;
        uint32_t bBad = 0;
        if (D2Game::ITEMS::ItemMode::TakeItemFromBodyLoc(pGame, pUnit, eLoc, 1, &bBad)) {
            D2UnitStrc * pOld = D2Common::INVENTORY::Inventory::INVENTORYGetHandItem(pUnit->pInventory);
            if (pOld) {
                D2Common::INVENTORY::Inventory::SetCursorItem(pUnit->pInventory, nullptr);
                d2game_items::FreeItem(pOld);
            }
        }
        return !szCode || d2game_items::WearItem(pUnit, szCode, eLoc) != nullptr;
    }
};

inline int X(D2UnitStrc * pUnit) {
    return D2Common::Units::GetXPosFromDynamicPathUnit(pUnit);
}

inline int Y(D2UnitStrc * pUnit) {
    return D2Common::Units::GetYPosFromDynamicPathUnit(pUnit);
}

// A monster of class nClass nDx tiles east and nDy south of pNear (monsters spawn hostile to players).
inline D2UnitStrc * SpawnNear(D2UnitStrc * pNear, int nClass, int nDx, int nDy) {
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pNear);
    return D2Game::Monsters::Spawn::SpawnMonster(Game(), pRoom ? pRoom : GetWorld()->pRoom, nClass, X(pNear) + nDx, Y(pNear) + nDy, 1);
}

// A monster beside pNear killed by pKiller and left lying as a corpse (its death animation runs out on
// the timers: about 24 frames for a skeleton).
inline D2UnitStrc * SpawnCorpse(D2UnitStrc * pNear, D2UnitStrc * pKiller, int nClass, int nDx, int nDy) {
    D2UnitStrc * pMonster = SpawnNear(pNear, nClass, nDx, nDy);
    if (!pMonster) {
        return nullptr;
    }
    D2Game::UNIT::SUnitDmg::KillMonster(Game(), pMonster, pKiller, 1);
    for (int i = 0; i < 60 && pMonster->eAnimMode.eMonsterMode != eD2MonsterAnimMode_ns::Dead; i++) {
        d2game_units::Tick(1);
    }
    return pMonster->eAnimMode.eMonsterMode == eD2MonsterAnimMode_ns::Dead ? pMonster : nullptr;
}

// A new item of szCode dropped on the ground beside pNear.
inline D2UnitStrc * DropNear(D2UnitStrc * pNear, const char * szCode, int nDx, int nDy) {
    D2UnitStrc * pItem = d2game_items::NewItem(szCode);
    if (pItem) {
        D2Game::ITEMS::Items::Drop::DropItem(Game(), nullptr, pItem, D2Common::Units::UnitGetRoom(pNear), X(pNear) + nDx, Y(pNear) + nDy);
    }
    return pItem;
}

// Aims pUnit at pTarget (or, with none, at the point nX, nY) as the cast packets do.
inline void Aim(D2UnitStrc * pUnit, D2UnitStrc * pTarget, int nX = 0, int nY = 0) {
    D2DynamicPathStrc * pPath = pUnit->pPath.pDynamicPath;
    if (pTarget) {
        if (pTarget->pPath.pDynamicPath) {
            nX = X(pTarget);
            nY = Y(pTarget);
        } else {
            nX = pTarget->pPath.pStaticPath->nPosX;
            nY = pTarget->pPath.pStaticPath->nPosY;
        }
    }
    // SetSP1 clears the target unit (Path.cpp), so the point goes first.
    D2Common::PATH::DynamicPath::SetSP1(pPath, nX, nY);
    D2Common::PATH::DynamicPath::SetTarget(pPath, pTarget);
}

typedef std::set<std::pair<int, uint32_t>> UnitSet;

struct CastReport {
    bool bHadSkill = false;
    bool bStarted = false;
    // What the cast made before any timer ran, as (class, GUID): the units may be gone by the time a
    // case looks at the report.
    std::vector<std::pair<int, uint32_t>> aMissiles;
    std::vector<std::pair<int, uint32_t>> aMonsters;
    std::vector<int> aStates;  // the caster's new states
};

// Gives pUnit the skill at nLevel, selects it on the right hand and casts it at the aimed target:
// the start function, then the action frame.
inline CastReport Cast(D2UnitStrc * pUnit, int nSkill, int nLevel) {
    CastReport r;
    SkSrv::SetSkill(pUnit, (eD2Skills)nSkill, nLevel, 1);
    D2SkillStrc * pSkill = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)nSkill);
    r.bHadSkill = pSkill != nullptr;
    if (!pSkill) {
        return r;
    }
    const std::vector<bool> aBefore = States(pUnit);
    const UnitSet tBefore = d2game_units::AllUnits();
    if (!SkillFlag(SkillTxt(nSkill), kFlagPassive)) {
        SkSrv::SelectSkill(pUnit, 0, (eD2Skills)nSkill, (uint32_t)-1);
    }
    D2Common::Units::SetCurrentSkill(pUnit, pSkill);
    r.bStarted = SkSrv::SrvStartSkill(Game(), pUnit, (eD2Skills)nSkill, nLevel, 1) != 0;
    if (r.bStarted) {
        SkSrv::PeriodicSkillSpawnAndTimer(Game(), pUnit);
    }
    for (const auto & k : d2game_units::AllUnits()) {
        if (tBefore.count(k)) {
            continue;
        }
        D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(Game(), (eD2UnitType)k.first, k.second);
        if (p && k.first == UNIT_MISSILE) {
            r.aMissiles.push_back(std::make_pair((int)p->nClassId, k.second));
        } else if (p && k.first == UNIT_MONSTER) {
            r.aMonsters.push_back(std::make_pair((int)p->nClassId, k.second));
        }
    }
    const std::vector<bool> aAfter = States(pUnit);
    for (int i = 0; i < StateCount(); i++) {
        if (aAfter[(size_t)i] && !aBefore[(size_t)i]) {
            r.aStates.push_back(i);
        }
    }
    return r;
}

// Undoes what a cast left on the caster: its current and right skill, its periodic timers and the
// states it gained since aBefore.
inline void Uncast(D2UnitStrc * pUnit, const std::vector<bool> & aBefore) {
    SkSrv::SelectSkill(pUnit, 0, SKILL_Attack, (uint32_t)-1);
    D2Common::Units::SetCurrentSkill(pUnit, nullptr);
    D2Game::GAME::Event::RemoveUnitTimersByType(Game(), pUnit, UNITEVENTCALLBACK_PERIODICSKILLS, 0);
    RestoreStates(pUnit, aBefore);
}

inline bool Contains(const std::vector<int> & a, int n) {
    for (int x : a) {
        if (x == n) {
            return true;
        }
    }
    return false;
}

inline int CountClass(const std::vector<std::pair<int, uint32_t>> & a, int nClass) {
    int n = 0;
    for (const auto & k : a) {
        n += k.first == nClass ? 1 : 0;
    }
    return n;
}

}  // namespace d2game_skills

#define SKILLS_TEST_REQUIRE_WORLD() UNITS_TEST_REQUIRE_WORLD()
