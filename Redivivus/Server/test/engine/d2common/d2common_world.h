// Redivivus' own code, not recovered from any Blizzard binary.
//
// The real units the d2common_units3/missile/merc cases look at: the shared game's Blood Moor (the
// Rogue Encampment if that fails), monsters and missiles spawned into it through D2Game on ground
// whose collision cells are free, and a scope that frees every unit added, unloads every room the
// case loaded and puts the game seed and the rooms' seeds back, so a case leaves the shared game as
// it found it and does not depend on what the cases before it left behind. Copied in spirit from
// d2game_units/units_world.h.
#pragma once

#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/Drlg/D2DrlgActStrc.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/Seed.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Monsters/Spawn.h"
#include "Source/D2Game/Skills/SkillsServer.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Redivivus/Server/test/engine/engine_test.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include <set>
#include <utility>
#include <vector>

namespace {

struct D2cWorld {
    ::SGAMEDATA * pGame;
    D2RoomStrc * pRoom;
    int nX;
    int nY;
};

inline D2cWorld * D2cGetWorld() {
    static D2cWorld tWorld = {nullptr, nullptr, 0, 0};
    static bool bTried = false;
    if (tWorld.pRoom || bTried) {
        return tWorld.pRoom ? &tWorld : nullptr;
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
            return &tWorld;
        }
    }
    return nullptr;
}

// The act's rooms, in list order.
inline std::vector<D2RoomStrc *> D2cActRooms() {
    std::vector<D2RoomStrc *> t;
    for (D2RoomStrc * p = D2cGetWorld()->pRoom->pDrlgAct->pRoom; p; p = p->pDrlgRoomNext) {
        t.push_back(p);
    }
    return t;
}

inline bool D2cInside(D2RoomStrc * pRoom, int nX, int nY) {
    return nX >= pRoom->sCoords.dwXStart && nX < pRoom->sCoords.dwXStart + pRoom->sCoords.dwXSize && nY >= pRoom->sCoords.dwYStart
        && nY < pRoom->sCoords.dwYStart + pRoom->sCoords.dwYSize;
}

// The loaded room near the world's room that holds subtile (nX, nY), or null.
inline D2RoomStrc * D2cRoomAt(int nX, int nY) {
    D2RoomStrc * pNear = D2cGetWorld()->pRoom;
    for (uint32_t i = 0; i < pNear->nRoomListCount; ++i) {
        D2RoomStrc * p = pNear->ppRoomList[i];
        if (p && p->pCollisionGrid && D2cInside(p, nX, nY)) {
            return p;
        }
    }
    return nullptr;
}

// A cell is free when a loaded room holds it and it has no collision bit but visible, preset
// and blank: no wall, missile, player, monster, item, object, door or corpse bit, whether a unit
// stands there or a case before this one left it behind.
constexpr int kD2cIgnoredBits = COLBIT_VISIBLE | COLBIT_PRESET | COLBIT_BLANK;

inline bool D2cCellFree(int nX, int nY) {
    D2RoomStrc * p = D2cRoomAt(nX, nY);
    if (!p) {
        return false;
    }
    eCollisionFlags * pMap = p->pCollisionGrid->pMapStart;
    const int n = pMap[(nY - p->sCoords.dwYStart) * p->sCoords.dwXSize + (nX - p->sCoords.dwXStart)];
    return (n & ~kD2cIgnoredBits & 0xffff) == 0;
}

// Whether the nW x nH rectangle at (nX, nY), with a margin of nMargin around it, is all free.
inline bool D2cAreaFree(int nX, int nY, int nW, int nH, int nMargin) {
    for (int dy = -nMargin; dy < nH + nMargin; dy++) {
        for (int dx = -nMargin; dx < nW + nMargin; dx++) {
            if (!D2cCellFree(nX + dx, nY + dy)) {
                return false;
            }
        }
    }
    return true;
}

// A point (*pX, *pY) of the loaded rooms near the world's room such that, for every i, the
// pRects[i] = {dx, dy, w, h} rectangle offset from it, with a margin of 2, is free: ground where
// units put on those rectangles stand where they are put. False if there is none.
inline bool D2cClearRects(const int (*pRects)[4], int nRects, int * pX, int * pY) {
    D2RoomStrc * pNear = D2cGetWorld()->pRoom;
    for (uint32_t r = 0; r < pNear->nRoomListCount; ++r) {
        D2RoomStrc * pRoom = pNear->ppRoomList[r];
        if (!pRoom || !pRoom->pCollisionGrid) {
            continue;
        }
        const int nX0 = pRoom->sCoords.dwXStart;
        const int nY0 = pRoom->sCoords.dwYStart;
        for (int y = nY0; y < nY0 + pRoom->sCoords.dwYSize; y++) {
            for (int x = nX0; x < nX0 + pRoom->sCoords.dwXSize; x++) {
                bool bFree = true;
                for (int i = 0; bFree && i < nRects; i++) {
                    bFree = D2cAreaFree(x + pRects[i][0], y + pRects[i][1], pRects[i][2], pRects[i][3], 2);
                }
                if (bFree) {
                    *pX = x;
                    *pY = y;
                    return true;
                }
            }
        }
    }
    return false;
}

// The top-left of a free nW x nH rectangle with a free margin of 2 around it.
inline bool D2cClearSpot(int nW, int nH, int * pX, int * pY) {
    const int aRect[1][4] = {{0, 0, nW, nH}};
    return D2cClearRects(aRect, 1, pX, pY);
}

// Every unit the game holds, as (type, GUID), from its GUID hash buckets.
inline std::set<std::pair<int, uint32_t>> D2cAllUnits() {
    std::set<std::pair<int, uint32_t>> tUnits;
    ::SGAMEDATA * pGame = D2cGetWorld()->pGame;
    for (int t = 0; t < 5; t++) {
        for (int i = 0; i < 128; i++) {
            for (D2UnitStrc * p = pGame->pUnitList[t][i]; p; p = p->pListNext) {
                tUnits.insert(std::make_pair((int)p->eUnitType, p->nUnitGUID));
            }
        }
    }
    return tUnits;
}

// Where D2cSpawnMonster's offsets count from: a free 8 x 5 rectangle, found by each scope.
struct D2cBase {
    bool bFound;
    int nX;
    int nY;
};

inline D2cBase & D2cSpawnBase() {
    static D2cBase tBase = {false, 0, 0};
    return tBase;
}

// Made at the start of a case: records the game's units, the act's rooms and the seed, and picks
// free ground to spawn on. Destroyed at its end: frees every unit added since (missiles first,
// items last), removes the rooms the case loaded and restores the game seed and every act room's seed.
struct D2cScope {
    std::set<std::pair<int, uint32_t>> tBefore;
    std::vector<D2RoomStrc *> tRooms;
    D2SeedStrc tSeed;
    // Every act room's sSeed: a spawn advances its room's seed. Destroyed after the body below.
    EngineTest::RoomSeedScope tRoomSeeds;
    D2cScope() : tBefore(D2cAllUnits()), tRooms(D2cActRooms()), tSeed(D2cGetWorld()->pGame->pGameSeed) {
        tRoomSeeds.Take(D2cGetWorld()->pGame);
        D2Common::Seed::InitSeedParam666(&D2cGetWorld()->pGame->pGameSeed, 0x2c0de);
        D2cBase & tBase = D2cSpawnBase();
        tBase.bFound = D2cClearSpot(8, 5, &tBase.nX, &tBase.nY);
    }
    ~D2cScope() {
        static const int kOrder[5] = {3, 1, 2, 0, 4};
        ::SGAMEDATA * pGame = D2cGetWorld()->pGame;
        for (int nPass = 0; nPass < 4; nPass++) {
            std::vector<std::pair<int, uint32_t>> tNew;
            const std::set<std::pair<int, uint32_t>> tNow = D2cAllUnits();
            for (int nType : kOrder) {
                for (const auto & k : tNow) {
                    if (k.first == nType && !tBefore.count(k)) {
                        tNew.push_back(k);
                    }
                }
            }
            if (tNew.empty()) {
                break;
            }
            for (const auto & k : tNew) {
                D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, (eD2UnitType)k.first, k.second);
                if (p) {
                    D2Game::UNIT::SUnit::FreeServerUnit(pGame, p);
                }
            }
        }
        // The rooms loaded during the case, removed as the server removes an idle room.
        D2DrlgActStrc * pAct = D2cGetWorld()->pRoom->pDrlgAct;
        const std::set<D2RoomStrc *> tOld(tRooms.begin(), tRooms.end());
        const std::vector<D2RoomStrc *> tNow = D2cActRooms();
        for (size_t i = tNow.size(); i-- > 0;) {
            if (!tOld.count(tNow[i]) && !tNow[i]->pUnitList) {
                D2Common::DUNGEON::Dungeon::DrlgRoomRemoveRoomFromAct(pAct, tNow[i]);
            }
        }
        CHECK(D2cActRooms() == tRooms);
        pGame->pGameSeed = tSeed;
        D2cSpawnBase().bFound = false;
    }
};

// A monster of monstats.txt row nClass at (nX, nY), in the loaded room that holds it, neutral.
inline D2UnitStrc * D2cSpawnMonsterAt(int nClass, int nX, int nY) {
    D2RoomStrc * pRoom = D2cRoomAt(nX, nY);
    if (!pRoom) {
        return nullptr;
    }
    return D2Game::Monsters::Spawn::SpawnMonster(D2cGetWorld()->pGame, pRoom, nClass, nX, nY, 1);
}

// A monster of monstats.txt row nClass nDx/nDy tiles (0..7, 0..4) into the scope's free ground.
inline D2UnitStrc * D2cSpawnMonster(int nClass, int nDx, int nDy) {
    const D2cBase & tBase = D2cSpawnBase();
    if (!tBase.bFound) {
        return nullptr;
    }
    return D2cSpawnMonsterAt(nClass, tBase.nX + nDx, tBase.nY + nDy);
}

// A missile of missiles.txt row nMissile fired by pShooter at (nTargetX, nTargetY), at skill level nLevel.
inline D2UnitStrc * D2cFire(D2UnitStrc * pShooter, int nMissile, int nLevel, int nTargetX, int nTargetY) {
    return D2Game::SKILLS::SkillsServer::CreateMissileFromUnit(D2cGetWorld()->pGame, nMissile, pShooter, 0, nLevel, 0, 0, nTargetX, nTargetY, 0);
}

inline int32_t D2cX(D2UnitStrc * pUnit) {
    return D2Common::Units::GetXPosFromDynamicPathUnit(pUnit);
}

inline int32_t D2cY(D2UnitStrc * pUnit) {
    return D2Common::Units::GetYPosFromDynamicPathUnit(pUnit);
}

inline int32_t D2cStat(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return D2Common::Stats::StatsEx::StatsGetCurrentStat(pUnit, eStat, 0);
}

}  // namespace

#define D2C_REQUIRE_WORLD()          \
    ENGINE_TEST_REQUIRE_DATA();      \
    REQUIRE(D2cGetWorld() != nullptr)
