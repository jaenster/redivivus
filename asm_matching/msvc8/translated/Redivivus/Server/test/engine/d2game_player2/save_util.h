// Redivivus' own code, not recovered from any Blizzard binary.
//
// Helpers of the save cases (save_*.cpp): sealing an edited .d2s image (size and checksum as
// ParseHeaderAndCreateUnit checks them), finding its sections, and one item's save record made by the
// engine's own serializer (SaveSerializeItemIfValid).
#pragma once

#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Game/Player/PlayerSave.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace D2GamePlayer2Save {

// The .d2s v96 header offsets (the 1.10 to 1.14 format): size at 8, checksum at 0xc, status at 0x24,
// class at 0x28, the merc record at 0xaf (flags, seed 0xb3, name 0xb7, type 0xb9, experience 0xbb).
constexpr size_t kSize = 0x08;
constexpr size_t kChecksum = 0x0c;
constexpr size_t kStatus = 0x24;
constexpr size_t kClass = 0x28;
constexpr size_t kMercFlags = 0xaf;
constexpr size_t kMercSeed = 0xb3;
constexpr size_t kMercName = 0xb7;
constexpr size_t kMercType = 0xb9;
constexpr size_t kMercExp = 0xbb;

inline void PutU16(std::vector<uint8_t> & a, size_t n, uint16_t v) {
    a[n] = (uint8_t)v;
    a[n + 1] = (uint8_t)(v >> 8);
}

inline void PutU32(std::vector<uint8_t> & a, size_t n, uint32_t v) {
    for (int i = 0; i < 4; i++) {
        a[n + i] = (uint8_t)(v >> (8 * i));
    }
}

// Writes the size and the checksum: over the file with the checksum field zeroed,
// sum = rol(sum, 1) + byte (Fog CalcChecksum, as the loader verifies it).
inline void Seal(std::vector<uint8_t> & a) {
    PutU32(a, kSize, (uint32_t)a.size());
    PutU32(a, kChecksum, 0);
    uint32_t nSum = 0;
    for (uint8_t b : a) {
        nSum = ((nSum << 1) | (nSum >> 31)) + b;
    }
    PutU32(a, kChecksum, nSum);
}

// The offset of the player item list ("JM" + count): it follows the "if" skill section, the magic
// and one byte per class skill (30, Skills.txt per class).
inline size_t ItemListAt(const std::vector<uint8_t> & a) {
    for (size_t p = 0x14f; p + 34 <= a.size(); p++) {
        if (a[p] == 'i' && a[p + 1] == 'f' && a[p + 32] == 'J' && a[p + 33] == 'M') {
            return p + 32;
        }
    }
    return 0;
}

// An expansion save without corpse, merc or golem ends in "JM" 0 0 (no corpse), "jf" (no merc
// items) and "kf" 0 (no golem): the last nine bytes.
inline bool HasEmptyTail(const std::vector<uint8_t> & a) {
    static const uint8_t kTail[9] = {'J', 'M', 0, 0, 'j', 'f', 'k', 'f', 0};
    return a.size() > 9 && memcmp(a.data() + a.size() - 9, kTail, 9) == 0;
}

// One item's save record as the save writer serializes it.
inline std::vector<uint8_t> ItemRecord(::SGAMEDATA * pGame, D2UnitStrc * pOwner, D2UnitStrc * pItem) {
    std::vector<uint8_t> a(0x2000);
    const int32_t n = D2Game::PLAYER::PlayerSave::SaveSerializeItemIfValid(pGame, pOwner, pItem, (char *)a.data(), a.size(), 0, 0, 0);
    a.resize(n > 0 ? (size_t)n : 0);
    return a;
}

// The units of a type in the game's table, by GUID, to find what a load left behind.
inline std::vector<uint32_t> NewGuids(const std::vector<uint32_t> & aBefore, const std::vector<uint32_t> & aAfter) {
    std::vector<uint32_t> aNew;
    for (uint32_t n : aAfter) {
        bool bOld = false;
        for (uint32_t m : aBefore) {
            bOld = bOld || m == n;
        }
        if (!bOld) {
            aNew.push_back(n);
        }
    }
    return aNew;
}

// Frees units of the type a case left in the game's table (not in any room), as FreeServerUnit does.
inline int32_t FreeNew(::SGAMEDATA * pGame, int32_t nType, const std::vector<uint32_t> & aBefore) {
    const std::vector<uint32_t> aNew = NewGuids(aBefore, D2GamePlayersTest::UnitGuids(pGame, nType));
    for (uint32_t n : aNew) {
        D2UnitStrc * pUnit = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, (eD2UnitType)nType, n);
        if (pUnit) {
            D2Game::UNIT::SUnit::FreeServerUnit(pGame, pUnit);
        }
    }
    return (int32_t)aNew.size();
}

// The 0x8e corpse-assign packet [8e][assign][player guid][corpse guid] naming nPlayerGuid, or
// nothing. A bare scan for the opcode byte can stop inside an earlier packet whose GUID or
// coordinate holds 0x8e, so the player GUID anchors the match.
inline std::vector<uint8_t> FindCorpseAssign(const std::vector<uint8_t> & aStream, uint32_t nPlayerGuid) {
    for (size_t i = 0; i + 10 <= aStream.size(); i++) {
        if (aStream[i] == 0x8e && D2GamePlayersTest::ReadU32(&aStream[i + 2]) == nPlayerGuid) {
            return std::vector<uint8_t>(aStream.begin() + (ptrdiff_t)i, aStream.begin() + (ptrdiff_t)(i + 10));
        }
    }
    return std::vector<uint8_t>();
}

}  // namespace D2GamePlayer2Save
