// Redivivus' own code, not recovered from any Blizzard binary.
//
// Helpers of the Act V quest cases (quests_a5_*_test.cpp): a player who joins the shared game in
// Harrogath (a .d2s whose current-act byte names Act V, loaded the way the realm hands a save over),
// a two-player party, the player's level, and the quest record shortcuts of quests_test_scope.h.
#pragma once

#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Game/D2ObjectInitFnArg.h"
#include "Source/D2Game/D2ObjectOperateFnArg.h"
#include "Source/D2Game/Items/Items/Drop.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Game/Unit/Party.h"

#include <memory>
#include <string>

namespace d2game_quests_a5 {

using D2GamePlayersTest::TestPlayer;
using namespace D2GamePlayersQuestTest;
namespace Q = D2Game::Quests::QUESTS;

// The .d2s of a fresh character named szName whose current act on normal is Act V: the header's
// difficulty byte at 0xa8 is "active | act" (PlayerSave2.cpp, the save writer and the loader), so
// 0x84 puts the character in Act V; the checksum at 0xc is recomputed (rol(sum, 1) + byte over the file
// with the field zeroed).
inline std::vector<uint8_t> Act5Save(uint8_t nClass, const char * szName) {
    std::vector<uint8_t> aSave;
    {
        TestPlayer tFresh(nClass, szName);
        if (!tFresh.Ok()) {
            return aSave;
        }
        aSave = tFresh.Save();
    }
    if (aSave.size() < 0x300) {
        aSave.clear();
        return aSave;
    }
    aSave[0xa8] = 0x84;
    aSave[0xc] = aSave[0xd] = aSave[0xe] = aSave[0xf] = 0;
    uint32_t nSum = 0;
    for (size_t i = 0; i < aSave.size(); i++) {
        nSum = ((nSum << 1) | (nSum >> 31)) + aSave[i];
    }
    memcpy(&aSave[0xc], &nSum, 4);
    return aSave;
}

// A player who joined the shared game in Act V (placed in Harrogath, the act's town).
inline std::unique_ptr<TestPlayer> MakeAct5Player(uint8_t nClass, const char * szName) {
    const std::vector<uint8_t> aSave = Act5Save(nClass, szName);
    if (aSave.empty()) {
        return nullptr;
    }
    return std::unique_ptr<TestPlayer>(new TestPlayer(aSave.data(), (uint32_t)aSave.size(), nClass, szName));
}

inline eD2LevelId LevelOf(D2UnitStrc * pUnit) {
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pUnit);
    return pRoom ? D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) : LEVEL_None;
}

inline void SetLevel(D2UnitStrc * pUnit, int32_t nLevel) {
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_level, nLevel, 0);
}

// Two players in one party (CreateParty, AddUnitToParty); the party is left again when the scope ends.
class ScopedParty {
public:
    ScopedParty(::SGAMEDATA * pGame, D2UnitStrc * pA, D2UnitStrc * pB) : mpGame(pGame), mpA(pA), mpB(pB) {
        mnParty = D2Game::UNIT::Party::CreateParty(pGame);
        D2Game::UNIT::Party::AddUnitToParty(pGame, mnParty, pA);
        D2Game::UNIT::Party::AddUnitToParty(pGame, mnParty, pB);
    }
    ~ScopedParty() {
        // RemoveUnitFromParty disbands a party left with fewer than 2 members.
        D2Game::UNIT::Party::RemoveUnitFromParty(mpGame, mpA);
        if (D2Game::UNIT::SUnit::GetPartyId(mpB) != 0xffff) {
            D2Game::UNIT::Party::RemoveUnitFromParty(mpGame, mpB);
        }
    }
    ScopedParty(const ScopedParty &) = delete;
    ScopedParty & operator=(const ScopedParty &) = delete;
    int16_t Id() const { return mnParty; }

private:
    ::SGAMEDATA * mpGame;
    D2UnitStrc * mpA;
    D2UnitStrc * mpB;
    int16_t mnParty;
};

// Clears every record bit of quest nQuest for the player (the record is the player's, not the scope's).
inline void ClearQuest(D2BitBufferStrc * pRecord, eD2Quests nQuest) {
    for (int i = 0; i < 16; i++) {
        D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, (eD2QuestState)i);
    }
}

// Event 0xb as OnNpcGossip builds it: the npc unit as target, its class and the message index.
inline D2QuestArgStrc NpcMessage(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, D2UnitStrc * pNpc, int16_t nNpc, uint16_t nMessage) {
    D2QuestArgStrc tArg = MakeArg(pGame, 0xb, pPlayer, pNpc);
    tArg.sQuestArgs.sNpcMessage.nNPCNo = nNpc;
    tArg.sQuestArgs.sNpcMessage.nMessageIndex = nMessage;
    return tArg;
}

// Whether a drained stream holds a 0x5D QuestState [0x5d][quest][flags][status][u16] for quest nQuest
// with alert flags nFlags (and, when nStatus >= 0, display byte nStatus).
inline bool HasAlert(const std::vector<uint8_t> & aStream, uint8_t nQuest, uint8_t nFlags, int nStatus = -1) {
    for (size_t i = 0; i + 6 <= aStream.size(); i++) {
        if (aStream[i] == 0x5d && aStream[i + 1] == nQuest && aStream[i + 2] == nFlags && (nStatus < 0 || aStream[i + 3] == (uint8_t)nStatus)) {
            return true;
        }
    }
    return false;
}

inline bool HasByte(const std::vector<uint8_t> & aStream, uint8_t nOpcode) {
    for (uint8_t b : aStream) {
        if (b == nOpcode) {
            return true;
        }
    }
    return false;
}

// The units of type nType created since aBefore was taken (UnitGuids).
inline std::vector<D2UnitStrc *> NewUnits(::SGAMEDATA * pGame, int32_t nType, const std::vector<uint32_t> & aBefore) {
    std::vector<D2UnitStrc *> a;
    for (uint32_t nGuid : D2GamePlayersTest::UnitGuids(pGame, nType)) {
        bool bOld = false;
        for (uint32_t n : aBefore) {
            bOld = bOld || n == nGuid;
        }
        if (!bOld) {
            D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, (eD2UnitType)nType, nGuid);
            if (p) {
                a.push_back(p);
            }
        }
    }
    return a;
}

inline uint32_t Code(const char * sz) {
    return (uint32_t)(uint8_t)sz[0] | (uint32_t)(uint8_t)sz[1] << 8 | (uint32_t)(uint8_t)sz[2] << 16 | (uint32_t)(uint8_t)sz[3] << 24;
}

// The quest scroll items: "ice " (Malah's scroll that frees Anya) and "tr2 " (Scroll of Resistance).
constexpr uint32_t kIce = 0x20656369;
constexpr uint32_t kTr2 = 0x20327274;

// Npc classes (MonStats rows) of Act V.
constexpr int16_t kLarzuk = 0x1ff;
constexpr int16_t kAnya = 0x200;
constexpr int16_t kMalah = 0x201;
constexpr int16_t kNihlathakTown = 0x202;
constexpr int16_t kQualKehk = 0x203;
constexpr int16_t kCain = 0x208;
constexpr int16_t kTyrael = 0x209;
constexpr int16_t kFrozenAnya = 0x20f;

// Sets the room's has-portal flag back (ToggleHasPortalFlagRoom with bReset) when the scope ends; the
// quest code sets it on rooms of the shared game.
class PortalFlagReset {
public:
    explicit PortalFlagReset(D2RoomStrc * pRoom) : mpRoom(pRoom) {}
    ~PortalFlagReset() { D2Common::DUNGEON::Dungeon::ToggleHasPortalFlagRoom(mpRoom, 1); }
    PortalFlagReset(const PortalFlagReset &) = delete;
    PortalFlagReset & operator=(const PortalFlagReset &) = delete;

private:
    D2RoomStrc * mpRoom;
};

}  // namespace d2game_quests_a5
