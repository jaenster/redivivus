// Redivivus' own code, not recovered from any Blizzard binary.
//
// The world the D2Game unit cases spawn into: the shared game's Act I, a room of the Blood Moor
// (the Rogue Encampment if that fails), and the helpers that spawn units through the engine and
// free them again, so a case leaves the shared game as it found it.
#pragma once

#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/Seed.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Monsters/Spawn.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Redivivus/Server/test/engine/engine_test.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include <stdio.h>
#include <string.h>

#include <set>
#include <utility>
#include <vector>

namespace d2game_units {

struct World {
    ::SGAMEDATA * pGame = nullptr;
    D2RoomStrc * pRoom = nullptr;
    int nX = 0;
    int nY = 0;
    eD2LevelId eLevel = 0;
};

inline World * GetWorld() {
    static World tWorld;
    static bool bTried = false;
    if (tWorld.pRoom) {
        return &tWorld;
    }
    if (bTried) {
        return nullptr;
    }
    bTried = true;
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    if (!pGame) {
        return nullptr;
    }
    D2Game::GAME::Level::EnsureDrlgActLoaded(pGame, 0);
    if (!pGame->pAct[0]) {
        return nullptr;
    }
    const eD2LevelId aLevels[2] = {LEVEL_BloodMoor, LEVEL_RogueEncampment};
    for (int i = 0; i < 2; i++) {
        int nX = 0;
        int nY = 0;
        D2RoomStrc * pRoom = D2Common::DUNGEON::Dungeon::SpawnUnit(pGame->pAct[0], aLevels[i], 0, &nX, &nY, 1);
        if (pRoom) {
            tWorld.pGame = pGame;
            tWorld.pRoom = pRoom;
            tWorld.nX = nX;
            tWorld.nY = nY;
            tWorld.eLevel = aLevels[i];
            return &tWorld;
        }
    }
    return nullptr;
}

// The game seed new units draw from, so a case does not depend on the ones before it.
inline void ResetSeed(uint32_t nSeed) {
    World * pWorld = GetWorld();
    D2Common::Seed::InitSeedParam666(&pWorld->pGame->pGameSeed, (int32_t)nSeed);
}

inline void FreeUnit(D2UnitStrc * pUnit) {
    if (pUnit) {
        D2Game::UNIT::SUnit::FreeServerUnit(GetWorld()->pGame, pUnit);
    }
}

inline D2MonStatsTxt * MonStats(int nClass) {
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    if (nClass < 0 || nClass >= pTables->nTxtMonStatsSize) {
        return nullptr;
    }
    return pTables->pTxtMonStats + nClass;
}

inline int32_t Stat(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return D2Common::Stats::StatsEx::GetUnitStat(pUnit, eStat, 0);
}

// Every unit the game holds, as (type, GUID), from its GUID hash buckets.
inline std::set<std::pair<int, uint32_t>> AllUnits() {
    std::set<std::pair<int, uint32_t>> tUnits;
    ::SGAMEDATA * pGame = GetWorld()->pGame;
    for (int t = 0; t < 5; t++) {
        for (int i = 0; i < 128; i++) {
            for (D2UnitStrc * p = pGame->pUnitList[t][i]; p; p = p->pListNext) {
                tUnits.insert(std::make_pair((int)p->eUnitType, p->nUnitGUID));
            }
        }
    }
    return tUnits;
}

// The game's units of one type. The hash lists are not indexed by unit type (missiles sit in the
// fifth), so this filters every list.
inline std::vector<D2UnitStrc *> UnitsOfType(int eType) {
    std::vector<D2UnitStrc *> tUnits;
    ::SGAMEDATA * pGame = GetWorld()->pGame;
    for (int t = 0; t < 5; t++) {
        for (int i = 0; i < 128; i++) {
            for (D2UnitStrc * p = pGame->pUnitList[t][i]; p; p = p->pListNext) {
                if ((int)p->eUnitType == eType) {
                    tUnits.push_back(p);
                }
            }
        }
    }
    return tUnits;
}

// Records the game's units when made and frees every unit added since when destroyed: the units a
// case spawned and whatever they spawned (missiles, minions, corpses' items).
// The collision grids of every room of the shared world's act, put back after the scope's units
// are freed. A unit freed in an odd state (dying, a corpse, mid-skill) can leave its collision bits
// behind, and a later case that spawns or paths near the spawn point finds cells blocked by
// nothing. A room's grid comes back only while every unit that was placed at the snapshot in it or
// beside it is still there, at the same spot with the same collision type.
struct CollisionKeep {
    struct Grid {
        D2RoomStrc * pRoom;
        D2RoomCollisionGridStrc * pGrid;
        std::vector<eCollisionFlags> aMap;
    };
    struct Placed {
        int nType;
        uint32_t nGuid;
        D2RoomStrc * pRoom;
        POINT tAt;
        int32_t eCollision;
    };
    std::vector<Grid> aGrids;
    std::vector<Placed> aPlaced;
    static D2DrlgActStrc * Act() {
        World * w = GetWorld();
        return w && w->pRoom ? w->pRoom->pDrlgAct : nullptr;
    }
    static std::vector<Placed> PlacedUnits() {
        std::vector<Placed> a;
        ::SGAMEDATA * pGame = GetWorld()->pGame;
        for (int t = 0; t < 5; t++) {
            for (int i = 0; i < 128; i++) {
                for (D2UnitStrc * p = pGame->pUnitList[t][i]; p; p = p->pListNext) {
                    if (D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(p)) {
                        Placed u;
                        u.nType = (int)p->eUnitType;
                        u.nGuid = p->nUnitGUID;
                        u.pRoom = pRoom;
                        D2Common::Units::GetCoords(p, &u.tAt);
                        u.eCollision = D2Common::Units::GetCollisionType(p);
                        a.push_back(u);
                    }
                }
            }
        }
        return a;
    }
    CollisionKeep() {
        D2DrlgActStrc * pAct = Act();
        if (!pAct) {
            return;
        }
        aPlaced = PlacedUnits();
        for (D2RoomStrc * p = pAct->pRoom; p; p = p->pDrlgRoomNext) {
            if (D2RoomCollisionGridStrc * g = p->pCollisionGrid) {
                const eCollisionFlags * a = g->pMapStart;
                aGrids.push_back(Grid{p, g, std::vector<eCollisionFlags>(a, a + (size_t)g->sCoords.dwXSize * g->sCoords.dwYSize)});
            }
        }
    }
    void Restore() {
        D2DrlgActStrc * pAct = Act();
        if (!pAct || aGrids.empty()) {
            return;
        }
        // A room keeps its grid when a unit that was placed at the snapshot moved, changed its
        // collision or went in it or a room beside it: the snapshot no longer describes that room.
        std::set<D2RoomStrc *> tDirty;
        auto MarkDirty = [&](D2RoomStrc * pRoom) {
            if (!pRoom) {
                return;
            }
            tDirty.insert(pRoom);
            for (uint32_t k = 0; k < pRoom->nRoomListCount; k++) {
                tDirty.insert(pRoom->ppRoomList[k]);
            }
        };
        for (const Placed & u : aPlaced) {
            D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(GetWorld()->pGame, (eD2UnitType)u.nType, u.nGuid);
            D2RoomStrc * pRoom = p ? D2Common::Units::UnitGetRoom(p) : nullptr;
            POINT tAt = u.tAt;
            if (pRoom) {
                D2Common::Units::GetCoords(p, &tAt);
            }
            if (!p || pRoom != u.pRoom || D2Common::Units::GetCollisionType(p) != u.eCollision || tAt.x != u.tAt.x || tAt.y != u.tAt.y) {
                MarkDirty(u.pRoom);
                MarkDirty(pRoom);
            }
        }
        for (const Grid & t : aGrids) {
            if (tDirty.count(t.pRoom)) {
                continue;
            }
            for (D2RoomStrc * p = pAct->pRoom; p; p = p->pDrlgRoomNext) {
                if (p == t.pRoom && p->pCollisionGrid == t.pGrid) {
                    memcpy(t.pGrid->pMapStart, t.aMap.data(), t.aMap.size() * sizeof(eCollisionFlags));
                    break;
                }
            }
        }
    }
};

struct UnitScope {
    std::set<std::pair<int, uint32_t>> tBefore;
    CollisionKeep tCollision;
    UnitScope() : tBefore(AllUnits()) {}
    int Added() const {
        int n = 0;
        for (const auto & k : AllUnits()) {
            n += tBefore.count(k) ? 0 : 1;
        }
        return n;
    }
    void FreeAdded() {
        // Missiles, then monsters and objects, items last: a monster's inventory frees with it.
        static const int kOrder[5] = {3, 1, 2, 0, 4};
        for (int nPass = 0; nPass < 4; nPass++) {
            std::vector<std::pair<int, uint32_t>> tNew;
            const std::set<std::pair<int, uint32_t>> tNow = AllUnits();
            for (int nType : kOrder) {
                for (const auto & k : tNow) {
                    if (k.first == nType && !tBefore.count(k)) {
                        tNew.push_back(k);
                    }
                }
            }
            if (tNew.empty()) {
                return;
            }
            for (const auto & k : tNew) {
                D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(GetWorld()->pGame, (eD2UnitType)k.first, k.second);
                // A ground item or a monster (alive or a corpse) leaves its collision in the room
                // unless it goes the way the game removes it: collision out first, then the unit
                // (FreeServerUnit does not clear it). A dying monster's grid holds its corpse
                // while its collision type is still COLLIDE_MONSTER.
                if (p && k.first == UNIT_ITEM && D2Common::Units::UnitGetRoom(p)) {
                    D2Common::Units::RemoveCollisionVector(p);
                }
                if (p && k.first == UNIT_MONSTER) {
                    D2GamePlayersTest::ClearUnitCollision(p);
                }
                if (p) {
                    FreeUnit(p);
                }
            }
        }
    }
    ~UnitScope() {
        FreeAdded();
        tCollision.Restore();
    }
};

// One server frame of timers: what ServerGameLoop runs for the units, without its room and level
// clean-up (no player is in the game, so that would free the rooms the cases use).
inline void Tick(int nFrames = 1) {
    ::SGAMEDATA * pGame = GetWorld()->pGame;
    for (int i = 0; i < nFrames; i++) {
        pGame->dwGameFrame++;
        D2Game::GAME::Event::DispatchAllTimers(pGame);
    }
}

}  // namespace d2game_units

#define UNITS_TEST_REQUIRE_WORLD()                 \
    ENGINE_TEST_REQUIRE_DATA();                    \
    REQUIRE(d2game_units::GetWorld() != nullptr)
