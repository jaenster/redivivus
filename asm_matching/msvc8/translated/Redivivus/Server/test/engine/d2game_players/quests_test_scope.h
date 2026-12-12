// Redivivus' own code, not recovered from any Blizzard binary.
//
// Helpers of the quest cases (quests_*_test.cpp): QuestScope saves every quest of the shared game (the
// quest blocks, their quest-specific blocks, the game's quest flags and the timer list head) and puts
// them back when it ends, so a case may drive any quest through its callbacks.
#pragma once

#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/QuestRecord/QuestRecord.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Common/Text/Text.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Game/D2QuestDataStrc.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <algorithm>
#include <vector>

namespace D2GamePlayersQuestTest {

namespace Q = D2Game::Quests::QUESTS;

// The quest-specific block size of each entry of aQuestInitDataExtended, in table order (QUESTS.cpp:
// the InitData each entry names, and the block that InitData allocates; 0: it allocates none).
inline size_t QuestSpecificSize(eD2QuestsInternal nQuest) {
    static const size_t aSizes[37] = {
        0, sizeof(D2QuestDataA1Q1Strc), sizeof(D2QuestDataA1Q2Strc), sizeof(D2QuestDataA1Q3Strc),
        sizeof(D2QuestDataA1Q4Strc), sizeof(D2QuestDataA1Q5Strc), sizeof(D2QuestDataA1Q6Strc), 0,
        sizeof(D2QuestDataA2Q0Strc), sizeof(D2QuestDataA2Q1Strc), sizeof(D2QuestDataA2Q2Strc),
        sizeof(D2QuestDataA2Q3Strc), sizeof(D2QuestDataA2Q4Strc), sizeof(D2QuestDataA2Q5Strc),
        sizeof(D2QuestDataA2Q6Strc), sizeof(D2QuestDataA2Q7Strc), sizeof(D2QuestDataA2Q8Strc),
        sizeof(D2QuestDataA3Q0Strc), sizeof(D2QuestDataA3Q1Strc), sizeof(D2QuestDataA3Q2Strc),
        sizeof(D2QuestDataA3Q3Strc), sizeof(D2QuestDataA3Q4Strc), sizeof(D2QuestDataA3Q5Strc),
        sizeof(D2QuestDataA3Q6Strc), sizeof(D2QuestDataA3Q7Strc), 0, sizeof(D2QuestDataA4Q1Strc),
        sizeof(D2QuestDataA4Q2Strc), sizeof(D2QuestDataA4Q3Strc), 0, 0, sizeof(D2QuestDataA5Q1Strc),
        sizeof(D2QuestDataA5Q2Strc), sizeof(D2QuestDataA5Q3Strc), sizeof(D2QuestDataA5Q4Strc),
        sizeof(D2QuestDataA5Q5Strc), sizeof(D2QuestDataA5Q6Strc),
    };
    for (int i = 0; i < 37; i++) {
        if (Q::aQuestInitDataExtended[i].nQuestNoInternal == nQuest) {
            return aSizes[i];
        }
    }
    return 0;
}

class QuestScope {
public:
    explicit QuestScope(::SGAMEDATA * pGame) : mpGame(pGame) {
        D2QuestControlStrc * pControl = pGame->pQuestControl;
        mpTimer = pControl->pTimer;
        D2Common::QuestRecord::CopyQuestBitBuffer(pControl->pQuestFlags, maFlags, sizeof(maFlags), 0);
        for (D2QuestDataStrc * p = pControl->pQuestData; p; p = p->pPrev) {
            Saved s;
            s.pQuest = p;
            memcpy(&s.tQuest, p, sizeof(*p));
            const size_t nSize = p->nQuestNoInternal < QUESTINT_SimpleQuest1 ? QuestSpecificSize(p->nQuestNoInternal) : 0;
            if (nSize && p->pQuestSpecificData.pA1Q1) {
                s.aSpecific.assign((const uint8_t *)p->pQuestSpecificData.pA1Q1, (const uint8_t *)p->pQuestSpecificData.pA1Q1 + nSize);
            }
            maSaved.push_back(s);
        }
    }
    ~QuestScope() {
        for (const Saved & s : maSaved) {
            memcpy(s.pQuest, &s.tQuest, sizeof(s.tQuest));
            if (!s.aSpecific.empty()) {
                memcpy(s.pQuest->pQuestSpecificData.pA1Q1, s.aSpecific.data(), s.aSpecific.size());
            }
        }
        D2QuestControlStrc * pControl = mpGame->pQuestControl;
        D2Common::QuestRecord::ReadQuestRecordFromBuffer(pControl->pQuestFlags, (char *)maFlags, sizeof(maFlags), 0);
        pControl->pTimer = mpTimer;
    }
    QuestScope(const QuestScope &) = delete;
    QuestScope & operator=(const QuestScope &) = delete;

private:
    struct Saved {
        D2QuestDataStrc * pQuest;
        D2QuestDataStrc tQuest;
        std::vector<uint8_t> aSpecific;
    };
    ::SGAMEDATA * mpGame;
    D2QuestTimerStrc * mpTimer;
    uint8_t maFlags[0x60];
    std::vector<Saved> maSaved;
};

// A quest event argument as the dispatchers build one (sDispatchBroadcast, OnNpcGossip).
inline D2QuestArgStrc MakeArg(::SGAMEDATA * pGame, int nEvent, D2UnitStrc * pPlayer, D2UnitStrc * pTarget) {
    D2QuestArgStrc tArg;
    memset(&tArg, 0, sizeof(tArg));
    tArg.pGame = pGame;
    tArg.nEvent = nEvent;
    tArg.pPlayer = pPlayer;
    tArg.pTarget = pTarget;
    return tArg;
}

// Event 0xB, the npc dialog answer: npc class and message index (D2QuestArgStrcUnion2).
inline D2QuestArgStrc MakeMessageArg(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, int16_t nNpc, uint16_t nMessage) {
    D2QuestArgStrc tArg = MakeArg(pGame, 0xb, pPlayer, pPlayer);
    tArg.sQuestArgs.sNpcMessage.nNPCNo = nNpc;
    tArg.sQuestArgs.sNpcMessage.nMessageIndex = nMessage;
    return tArg;
}

// Event 3, a level change: old and new level ids (D2QuestArgStrcUnion3).
inline D2QuestArgStrc MakeLevelArg(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, int nOld, int nNew) {
    D2QuestArgStrc tArg = MakeArg(pGame, 3, pPlayer, nullptr);
    tArg.sQuestArgs.sLevelChange.nOldLevel = nOld;
    tArg.sQuestArgs.sLevelChange.nNewLevel = nNew;
    return tArg;
}

inline D2BitBufferStrc * Record(D2GamePlayersTest::TestPlayer & tPlayer) {
    return Q::GetQuestBitBuffer(tPlayer.pGame, tPlayer.pUnit);
}

inline bool Has(D2BitBufferStrc * pRecord, eD2Quests nQuest, eD2QuestState eState) {
    return D2Common::QuestRecord::GetQuestState(pRecord, nQuest, eState) != 0;
}

inline void Set(D2BitBufferStrc * pRecord, eD2Quests nQuest, eD2QuestState eState) {
    D2Common::QuestRecord::SetQuestState(pRecord, nQuest, eState);
}

// An npc of MonStats row nClass beside the player, spawned the way quests spawn theirs
// (SpawnMonsterNearCoords), and removed again the way CleanUpClient removes a unit.
class ScopedNpc {
public:
    ScopedNpc(D2GamePlayersTest::TestPlayer & tPlayer, uint32_t nClass) : mpGame(tPlayer.pGame) {
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
        if (pRoom) {
            const std::vector<uint32_t> aBefore = Monsters();
            mpUnit = Q::SpawnMonsterNearCoords(mpGame, D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit) + 3,
                                               D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit) + 3, pRoom, 0, nClass);
            // Some npcs spawn with company (minions, escorts): those go when the npc goes.
            for (uint32_t nGuid : Monsters()) {
                if ((!mpUnit || nGuid != UnitGetId(mpUnit)) && std::find(aBefore.begin(), aBefore.end(), nGuid) == aBefore.end()) {
                    maCompany.push_back(nGuid);
                }
            }
        }
    }
    ~ScopedNpc() {
        for (uint32_t nGuid : maCompany) {
            if (D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(mpGame, UNIT_MONSTER, nGuid)) {
                D2Game::UNIT::SUnit::FreeServerUnit(mpGame, p);
            }
        }
        if (mpUnit) {
            D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(mpUnit);
            if (pRoom) {
                D2Common::DUNGEON::Dungeon::AllocDrlgDelete(pRoom, UNIT_MONSTER, UnitGetId(mpUnit));
            }
            D2Game::UNIT::SUnit::FreeServerUnit(mpGame, mpUnit);
        }
    }
    ScopedNpc(const ScopedNpc &) = delete;
    ScopedNpc & operator=(const ScopedNpc &) = delete;
    D2UnitStrc * Get() const { return mpUnit; }

private:
    std::vector<uint32_t> Monsters() const {
        std::vector<uint32_t> a;
        for (int i = 0; i < 128; i++) {
            for (D2UnitStrc * p = mpGame->pUnitList[UNIT_MONSTER][i]; p; p = p->pListNext) {
                a.push_back(p->nUnitGUID);
            }
        }
        return a;
    }

    ::SGAMEDATA * mpGame;
    D2UnitStrc * mpUnit = nullptr;
    std::vector<uint32_t> maCompany;
};

// The string ids AddGossipMessageOnMonster adds for npc nNpc from row nRow of the quest's table.
inline std::vector<int> GossipStrings(D2QuestDataStrc * pQuest, int nRow, int nNpc) {
    std::vector<int> a;
    const D2NPCMessageTableStrc & t = pQuest->pNpcMessages[nRow];
    for (int i = 0; i < t.nMessagesCount; i++) {
        if (t.pMessages[i].nMonStatsId == nNpc) {
            a.push_back((uint16_t)t.pMessages[i].nStringIndex);
        }
    }
    return a;
}

// The string ids an event 0 (npc activate) callback adds when the player speaks to pNpc.
inline std::vector<int> Gossip(QUESTCALLBACKFN fpCallback, D2QuestDataStrc * pQuest, D2GamePlayersTest::TestPlayer & tPlayer, D2UnitStrc * pNpc) {
    D2SCmdPresetTalkMessageListStrc * pList = D2Common::Text::AllocTxtMessageForPacket0x27(tPlayer.pGame->pMemoryPool);
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 0, tPlayer.pUnit, pNpc);
    tArg.sQuestArgs.sNpcActivate.pTextControl = pList;
    fpCallback(pQuest, &tArg);
    std::vector<int> a;
    for (D2SCmdPresetTalkMessageStrc * p = pList->pMessage; p; p = p->pPrev) {
        a.insert(a.begin(), (uint16_t)p->nMessage);
    }
    D2Common::Text::FreeTxtMessageForPacket0x27(pList);
    return a;
}

inline bool GameFlag(::SGAMEDATA * pGame, eD2Quests nQuest, eD2QuestState eState) {
    return D2Common::QuestRecord::GetQuestState(pGame->pQuestControl->pQuestFlags, nQuest, eState) != 0;
}

inline D2QuestDataStrc * Quest(::SGAMEDATA * pGame, eD2QuestsInternal nQuest) {
    return Q::GetQuestDataByQuestNoInternal(pGame, nQuest);
}

}  // namespace D2GamePlayersQuestTest
