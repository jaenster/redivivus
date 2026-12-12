// Redivivus' own code, not recovered from any Blizzard binary.
//
// Helpers of the quest framework cases (quests_fw_*_test.cpp): a spy that stands in for a quest's
// event handler and records the argument it was handed, units spawned beside a fixture player and
// freed again, the 0x26 chat lines DEBUGPRINT sends, and a scoped DEBUGPRINT.
#pragma once

#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"

#include "Source/D2Game/D2Game.globals.h"
#include "Source/D2Game/Ai/D2AiGeneralStrc.h"

#include <string>
#include <vector>

namespace d2game_quests_fw {

using D2GamePlayersTest::TestPlayer;

// What the spy handlers saw: one entry per call.
struct SpyCall {
    D2QuestDataStrc * pQuest;
    int nEvent;
    D2UnitStrc * pTarget;
    D2UnitStrc * pPlayer;
    int32_t nLevelOld;
    int32_t nLevelNew;
};

inline std::vector<SpyCall> & SpyCalls() {
    static std::vector<SpyCall> a;
    return a;
}

inline void __fastcall SpyHandler(D2QuestDataStrc * pQuest, D2QuestArgStrc * pArg) {
    SpyCall t;
    t.pQuest = pQuest;
    t.nEvent = pArg->nEvent;
    t.pTarget = pArg->pTarget;
    t.pPlayer = pArg->pPlayer;
    t.nLevelOld = pArg->sQuestArgs.sLevelChange.nOldLevel;
    t.nLevelNew = pArg->sQuestArgs.sLevelChange.nNewLevel;
    SpyCalls().push_back(t);
}

// How many recorded calls went to pQuest with event nEvent.
inline int SpyCount(D2QuestDataStrc * pQuest, int nEvent) {
    int n = 0;
    for (const SpyCall & t : SpyCalls()) {
        n += (t.pQuest == pQuest && t.nEvent == nEvent) ? 1 : 0;
    }
    return n;
}

// Clears handler slot nEvent of every quest of the game, so a broadcast reaches only the spies a
// case installs afterwards. QuestScope puts the handlers back.
inline void UnhookAll(::SGAMEDATA * pGame, int nEvent) {
    for (D2QuestDataStrc * p = pGame->pQuestControl->pQuestData; p; p = p->pPrev) {
        p->sStateFunctions.fpQuestStateHandler[nEvent] = nullptr;
    }
}

// DEBUGPRINT on for the scope, back to its value after.
class ScopedDebugPrint {
public:
    explicit ScopedDebugPrint(BOOL bOn) : mbWas(D2Game::Quests::QUESTS::DEBUGPRINT) { D2Game::Quests::QUESTS::DEBUGPRINT = bOn; }
    ~ScopedDebugPrint() { D2Game::Quests::QUESTS::DEBUGPRINT = mbWas; }
    ScopedDebugPrint(const ScopedDebugPrint &) = delete;
    ScopedDebugPrint & operator=(const ScopedDebugPrint &) = delete;

private:
    BOOL mbWas;
};

// True when the drained stream holds a 0x26 chat packet whose text starts with szText.
inline bool HasChat(const std::vector<uint8_t> & aStream, const char * szText) {
    const std::string sText(szText);
    for (size_t i = 0; i < aStream.size(); i++) {
        if (aStream[i] != 0x26) {
            continue;
        }
        for (size_t j = i + 1; j + sText.size() <= aStream.size() && j < i + 0x20; j++) {
            if (memcmp(&aStream[j], sText.data(), sText.size()) == 0) {
                return true;
            }
        }
    }
    return false;
}

// A monster of MonStats row nClass spawned beside the player the way quests spawn theirs.
inline D2UnitStrc * MonsterNear(TestPlayer & tPlayer, uint32_t nClass, int nDx = 3, int nDy = 3) {
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    if (!pRoom) {
        return nullptr;
    }
    return D2Game::Quests::QUESTS::SpawnMonsterNearCoords(tPlayer.pGame, D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit) + nDx,
                                                          D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit) + nDy, pRoom, 0, nClass);
}

// An object of objects.txt row nClass spawned beside the player (SpawnUnitByType, as the room
// presets spawn theirs); null when the spot refused it.
inline D2UnitStrc * ObjectNear(TestPlayer & tPlayer, int nClass, int nDx = 4, int nDy = 4) {
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    if (!pRoom) {
        return nullptr;
    }
    return D2Game::UNIT::SUnit::SpawnUnitByType(tPlayer.pGame, pRoom, UNIT_OBJECT, nClass, D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit) + nDx,
                                                D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit) + nDy, 0, 0);
}

// True when the unit's quest event list holds pQuest.
inline bool OnEventList(D2UnitStrc * pUnit, D2QuestDataStrc * pQuest) {
    for (D2UnitQuestDataListStrc * p = pUnit->uSideData.pServerSide.pQuestEventList; p; p = p->pNext) {
        if (p->pQuestData == pQuest) {
            return true;
        }
    }
    return false;
}

inline int EventListLength(D2UnitStrc * pUnit) {
    int n = 0;
    for (D2UnitQuestDataListStrc * p = pUnit->uSideData.pServerSide.pQuestEventList; p; p = p->pNext) {
        n++;
    }
    return n;
}

}  // namespace d2game_quests_fw
