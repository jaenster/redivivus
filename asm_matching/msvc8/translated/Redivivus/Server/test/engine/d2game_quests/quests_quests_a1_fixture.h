// Redivivus' own code, not recovered from any Blizzard binary.
//
// Helpers of the Act I quest cases (quests_quests_a1_*_test.cpp): objects spawned beside a fixture
// player through the engine's own spawn path and removed again, the operate and init arguments the
// object code passes, a room of another Act I level and moving a player there and back, quest items
// handed over the way quests hand them over, and the 0x5D packets a drained stream holds.
#pragma once

#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"

#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/D2ObjectInitFnArg.h"
#include "Source/D2Game/D2ObjectOperateFnArg.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Items/Items/Drop.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Game/Unit/SUnit.h"

#include <string.h>

#include <vector>

namespace d2game_quests_a1 {

using D2GamePlayersTest::TestPlayer;
namespace Q = D2Game::Quests::QUESTS;

// Item codes (ItemsTxt "code", little-endian dwords as the quest code compares them).
constexpr uint32_t kScrollOfInifuss = 0x20736b62;   // 'bks '
constexpr uint32_t kDecipheredScroll = 0x20646b62;  // 'bkd '
constexpr uint32_t kMalus = 0x206d6468;             // 'hdm '

// A unit of type eType and class nClass spawned at (nX, nY) in pRoom through SpawnUnitByType, the
// path the level loader takes (it runs the object's InitFn), and removed the way CleanUpClient
// removes one: AllocDrlgDelete, then FreeServerUnit. Not freed again if the case already freed it.
class ScopedUnit {
public:
    ScopedUnit(::SGAMEDATA * pGame, D2RoomStrc * pRoom, int eType, int nClass, int nX, int nY) : mpGame(pGame), meType(eType) {
        if (pRoom) {
            mpUnit = D2Game::UNIT::SUnit::SpawnUnitByType(pGame, pRoom, (eD2UnitType)eType, nClass, nX, nY, 0, 0);
        }
        mnGuid = mpUnit ? mpUnit->nUnitGUID : 0;
    }
    // An object beside the player (three tiles off).
    ScopedUnit(TestPlayer & tPlayer, int nClass, int nDx = 3, int nDy = 3) : mpGame(tPlayer.pGame), meType(UNIT_OBJECT) {
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
        POINT tAt;
        D2Common::Units::GetCoords(tPlayer.pUnit, &tAt);
        if (pRoom) {
            mpUnit = D2Game::UNIT::SUnit::SpawnUnitByType(mpGame, pRoom, UNIT_OBJECT, nClass, tAt.x + nDx, tAt.y + nDy, 0, 0);
        }
        mnGuid = mpUnit ? mpUnit->nUnitGUID : 0;
    }
    ~ScopedUnit() {
        D2UnitStrc * p = mpUnit ? D2Game::UNIT::SUnit::FindUnitFromTable(mpGame, (eD2UnitType)meType, mnGuid) : nullptr;
        if (p) {
            D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(p);
            if (pRoom) {
                D2Common::DUNGEON::Dungeon::AllocDrlgDelete(pRoom, (eD2UnitType)meType, mnGuid);
            }
            D2Game::UNIT::SUnit::FreeServerUnit(mpGame, p);
        }
    }
    ScopedUnit(const ScopedUnit &) = delete;
    ScopedUnit & operator=(const ScopedUnit &) = delete;
    D2UnitStrc * Get() const { return mpUnit; }
    uint32_t Guid() const { return mnGuid; }

private:
    ::SGAMEDATA * mpGame;
    int meType;
    D2UnitStrc * mpUnit = nullptr;
    uint32_t mnGuid = 0;
};

// Records the game's monsters, objects, missiles and ground items when made and, when it ends, removes
// every one added since (what the quest code under test spawned or dropped): missiles, then monsters,
// then objects through AllocDrlgDelete and FreeServerUnit, then the ground items.
class SpawnScope {
public:
    explicit SpawnScope(::SGAMEDATA * pGame) : mpGame(pGame) {
        for (int t = 1; t <= 3; t++) {
            maBefore[t] = D2GamePlayersTest::UnitGuids(pGame, t);
        }
        maBefore[4] = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
    }
    ~SpawnScope() {
        static const int kOrder[3] = {UNIT_MISSILE, UNIT_MONSTER, UNIT_OBJECT};
        for (int nType : kOrder) {
            for (uint32_t nGuid : Added(nType)) {
                D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(mpGame, (eD2UnitType)nType, nGuid);
                if (!p) {
                    continue;
                }
                D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(p);
                if (pRoom) {
                    D2Common::DUNGEON::Dungeon::AllocDrlgDelete(pRoom, (eD2UnitType)nType, nGuid);
                }
                D2Game::UNIT::SUnit::FreeServerUnit(mpGame, p);
            }
        }
        D2GamePlayersTest::RemoveGroundItemsExcept(mpGame, maBefore[4]);
    }
    // The GUIDs of the units of type nType added since the scope began (items: those on the ground).
    std::vector<uint32_t> Added(int nType) const {
        const int nSlot = nType == UNIT_ITEM ? 4 : nType;
        std::vector<uint32_t> a;
        for (uint32_t n : D2GamePlayersTest::UnitGuids(mpGame, nType)) {
            bool bOld = false;
            for (uint32_t m : maBefore[nSlot]) {
                bOld = bOld || m == n;
            }
            D2UnitStrc * p = bOld ? nullptr : D2Game::UNIT::SUnit::FindUnitFromTable(mpGame, (eD2UnitType)nType, n);
            if (p && (nType != UNIT_ITEM || D2Common::Units::UnitGetRoom(p))) {
                a.push_back(n);
            }
        }
        return a;
    }
    // How many added units of type nType have class nClass.
    int AddedOfClass(int nType, int nClass) const {
        int n = 0;
        for (uint32_t nGuid : Added(nType)) {
            D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(mpGame, (eD2UnitType)nType, nGuid);
            n += p && (int)p->nClassId == nClass ? 1 : 0;
        }
        return n;
    }
    SpawnScope(const SpawnScope &) = delete;
    SpawnScope & operator=(const SpawnScope &) = delete;

private:
    ::SGAMEDATA * mpGame;
    std::vector<uint32_t> maBefore[5];
};

// The argument ObjectsMode passes an operate function: the object, the player who operates it.
inline D2ObjectOperateFnArg OperateArg(::SGAMEDATA * pGame, D2UnitStrc * pObject, D2UnitStrc * pPlayer) {
    D2ObjectOperateFnArg tArg;
    memset(&tArg, 0, sizeof(tArg));
    tArg.sArg.pGame = pGame;
    tArg.sArg.pVictim = pObject;
    tArg.pAttacker = pPlayer;
    tArg.pSeed = &pGame->pGameSeed;
    tArg.nObjectClassId = pObject ? (int)pObject->nClassId : 0;
    return tArg;
}

// The argument the object loader passes an init function.
inline D2ObjectInitFnArg InitArg(::SGAMEDATA * pGame, D2UnitStrc * pObject) {
    D2ObjectInitFnArg tArg;
    memset(&tArg, 0, sizeof(tArg));
    tArg.pGame = pGame;
    tArg.pObject = pObject;
    tArg.pRoom = pObject ? D2Common::Units::UnitGetRoom(pObject) : nullptr;
    tArg.pSeed = &pGame->pGameSeed;
    if (pObject) {
        POINT tAt;
        D2Common::Units::GetCoords(pObject, &tAt);
        tArg.nX = tAt.x;
        tArg.nY = tAt.y;
    }
    return tArg;
}

// A room of an Act I level of the shared game and a free spot in it (the DRLG spawn search the
// unit cases use), or null.
struct LevelRoom {
    D2RoomStrc * pRoom = nullptr;
    int nX = 0;
    int nY = 0;
};

inline LevelRoom RoomOf(::SGAMEDATA * pGame, eD2LevelId eLevel) {
    LevelRoom t;
    D2Game::GAME::Level::EnsureDrlgActLoaded(pGame, 0);
    if (pGame->pAct[0]) {
        t.pRoom = D2Common::DUNGEON::Dungeon::SpawnUnit(pGame->pAct[0], eLevel, 0, &t.nX, &t.nY, 1);
    }
    return t;
}

inline eD2LevelId LevelOf(D2UnitStrc * pUnit) {
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pUnit);
    return pRoom ? D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) : (eD2LevelId)0;
}

// Moves the player into another room of Act I with RelocateUnit (the engine's teleport) and
// back to a free spot of the Rogue Encampment when the scope ends.
class ScopedMove {
public:
    ScopedMove(TestPlayer & tPlayer, const LevelRoom & tTo) : mtPlayer(tPlayer) {
        if (tTo.pRoom) {
            mbMoved = D2Game::UNIT::SUnit::RelocateUnit(tPlayer.pGame, tPlayer.pUnit, tTo.pRoom, tTo.nX, tTo.nY, 0, 0) != 0;
        }
    }
    ~ScopedMove() {
        if (mbMoved) {
            LevelRoom tTown = RoomOf(mtPlayer.pGame, LEVEL_RogueEncampment);
            if (tTown.pRoom) {
                D2Game::UNIT::SUnit::RelocateUnit(mtPlayer.pGame, mtPlayer.pUnit, tTown.pRoom, tTown.nX, tTown.nY, 0, 0);
            }
        }
    }
    bool Moved() const { return mbMoved; }
    ScopedMove(const ScopedMove &) = delete;
    ScopedMove & operator=(const ScopedMove &) = delete;

private:
    TestPlayer & mtPlayer;
    bool mbMoved = false;
};

// A quest item put into the player's inventory the way the quests reward one.
inline D2UnitStrc * GiveItem(TestPlayer & tPlayer, uint32_t nCode) {
    return Q::ItemRewardItemInInventory(tPlayer.pGame, tPlayer.pUnit, (int32_t)nCode, 0, QUALITY_NORMAL, 0);
}

inline bool HasItem(TestPlayer & tPlayer, uint32_t nCode) {
    return D2Game::ITEMS::Items::Drop::HasQuestItem(tPlayer.pGame, tPlayer.pUnit, nCode) != nullptr;
}

// Every 0x5D quest-state packet (6 bytes: id, quest, alert flags, filter status, u16 extra) for
// quest nQuest in a drained stream.
inline std::vector<std::vector<uint8_t>> QuestStatePackets(const std::vector<uint8_t> & aStream, uint8_t nQuest) {
    std::vector<std::vector<uint8_t>> a;
    for (size_t i = 0; i + 6 <= aStream.size(); i++) {
        if (aStream[i] == 0x5d && aStream[i + 1] == nQuest) {
            a.push_back(std::vector<uint8_t>(aStream.begin() + (ptrdiff_t)i, aStream.begin() + (ptrdiff_t)(i + 6)));
        }
    }
    return a;
}

inline void Unset(D2BitBufferStrc * pRecord, eD2Quests nQuest, eD2QuestState eState) {
    D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, eState);
}

}  // namespace d2game_quests_a1
