// Redivivus' own code, not recovered from any Blizzard binary.
//
// The short stats section of current-format saves up to version 0x5e (PlayerSave2 ReadStats): "gf",
// a bitmask of nConst16 (header 0x29) bits, then one dword per set bit, stat id = bit index; a stat
// whose bit is clear is set to 0. Version 0x5f and later use the 9-bit stat stream of ReadStatsLong.
#include "Redivivus/Server/test/engine/d2game_player2/save_util.h"

#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Game/Game/Clients.h"

using namespace D2GamePlayersTest;
using namespace D2GamePlayer2Save;

namespace {

// A saved character with its item list emptied, the stats section replaced by aStats (one dword per
// set bit of nMask) and the version set to nVersion.
std::vector<uint8_t> ShortStatsImage(const std::vector<uint8_t> & aBase, uint32_t nVersion, uint16_t nMask, const std::vector<int32_t> & aStats, uint16_t wMagic = 0x6667) {
    const size_t nStats = 0x2fd;
    const size_t nItems = ItemListAt(aBase);
    size_t nSkills = 0;
    for (size_t p = nStats; p + 1 < nItems; p++) {
        if (aBase[p] == 'i' && aBase[p + 1] == 'f') {
            nSkills = p;
        }
    }
    std::vector<uint8_t> a(aBase.begin(), aBase.begin() + nStats);
    a.push_back((uint8_t)wMagic);
    a.push_back((uint8_t)(wMagic >> 8));
    a.push_back((uint8_t)nMask);
    a.push_back((uint8_t)(nMask >> 8));
    for (int32_t n : aStats) {
        for (int i = 0; i < 4; i++) {
            a.push_back((uint8_t)((uint32_t)n >> (8 * i)));
        }
    }
    a.insert(a.end(), aBase.begin() + nSkills, aBase.begin() + nItems);
    static const uint8_t kTail[] = {'J', 'M', 0, 0, 'J', 'M', 0, 0, 'j', 'f', 'k', 'f', 0};
    a.insert(a.end(), kTail, kTail + sizeof(kTail));
    PutU32(a, 4, nVersion);
    a[0x29] = 16;
    Seal(a);
    return a;
}

// The 1-based position of the first carried item of the code in the unit's item list, and the item.
int32_t IndexOf(D2UnitStrc * pUnit, const char * szCode, D2UnitStrc ** ppItem) {
    const uint32_t nCode = (uint32_t)szCode[0] | (uint32_t)szCode[1] << 8 | (uint32_t)szCode[2] << 16 | 0x20000000u;
    const int32_t nClass = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nCode);
    int32_t n = 1;
    for (D2UnitStrc * p = D2Common::INVENTORY::Inventory::GetFirstItem(pUnit->pInventory); p; p = D2Common::INVENTORY::Inventory::GetNextItem(p), n++) {
        D2UnitStrc * pItem = D2Common::INVENTORY::Inventory::GetCarriedItem(p);
        if (pItem && UnitGetClass(pItem) == nClass) {
            *ppItem = pItem;
            return n;
        }
    }
    return 0;
}

D2UnitStrc * AtIndex(D2UnitStrc * pUnit, int32_t nIndex) {
    int32_t n = 1;
    for (D2UnitStrc * p = D2Common::INVENTORY::Inventory::GetFirstItem(pUnit->pInventory); p; p = D2Common::INVENTORY::Inventory::GetNextItem(p), n++) {
        if (n == nIndex) {
            return D2Common::INVENTORY::Inventory::GetCarriedItem(p);
        }
    }
    return nullptr;
}

}  // namespace

// A hotkey bound to an item is saved with the item's 1-based position in the item list
// (GetItemIndexInList) in the header's hotkey entry (0x38 + 4 * key: skill, then the index), and the
// load binds it to the GUID of whatever item is at that position of the loaded list
// (HotkeyGetAssignedItemGUID); the load does not keep the list order, so that need not be the scroll.
TEST_CASE("d2game player: a hotkey bound to an item comes back bound to the loaded item") {
    ENGINE_TEST_REQUIRE_DATA();
    std::vector<uint8_t> aSave;
    int32_t nIndex = 0;
    {
        TestPlayer tPlayer(4, "TestHotItem");
        REQUIRE(tPlayer.Ok());
        D2UnitStrc * pScroll = nullptr;
        nIndex = IndexOf(tPlayer.pUnit, "isc", &pScroll);
        REQUIRE(nIndex > 0);
        // Skill 217 is the identify scroll's (skills.txt "scroll of identify").
        D2Game::GAME::Clients::SetGotkeyInfo(tPlayer.pClient, 3, 217, 0, (int32_t)UnitGetId(pScroll));
        aSave = tPlayer.Save();
    }
    CHECK(ReadU16(&aSave[0x38 + 4 * 3]) == 217);
    CHECK(ReadU16(&aSave[0x38 + 4 * 3 + 2]) == nIndex);
    TestPlayer tLoaded(aSave.data(), (uint32_t)aSave.size(), 4, "TestHotItem");
    REQUIRE(tLoaded.Ok());
    D2UnitStrc * pBound = AtIndex(tLoaded.pUnit, nIndex);
    REQUIRE(pBound != nullptr);
    int nSkill = 0;
    uint32_t nHand = 0;
    int nItem = 0;
    D2Game::GAME::Clients::GetHotKey(tLoaded.pClient, 3, &nSkill, &nHand, &nItem);
    CHECK(nSkill == 217);
    CHECK(nItem == (int)UnitGetId(pBound));
}

TEST_CASE("d2game player: a version 0x5c save reads the short stats section by bitmask") {
    ENGINE_TEST_REQUIRE_DATA();
    std::vector<uint8_t> aBase;
    {
        TestPlayer tPlayer(4, "TestShortStats");
        REQUIRE(tPlayer.Ok());
        aBase = tPlayer.Save();
    }
    REQUIRE(ItemListAt(aBase) != 0);
    // Bits 0 strength, 2 dexterity, 3 vitality, 12 level, 13 experience, 14 gold (Itemstatcost ids).
    const uint16_t nMask = (1 << 0) | (1 << 2) | (1 << 3) | (1 << 12) | (1 << 13) | (1 << 14);
    const std::vector<uint8_t> aImage = ShortStatsImage(aBase, 0x5c, nMask, {77, 33, 44, 12, 60000, 1234});
    TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 4, "TestShortStats");
    INFO("join result " << tLoaded.nJoinResult);
    REQUIRE(tLoaded.Ok());
    D2UnitStrc * pUnit = tLoaded.pUnit;
    CHECK(D2Common::Stats::StatsEx::GetUnitStat(pUnit, UNITSTAT_strength, 0) == 77);
    CHECK(D2Common::Stats::StatsEx::GetUnitStat(pUnit, UNITSTAT_dexterity, 0) == 33);
    CHECK(D2Common::Stats::StatsEx::GetUnitStat(pUnit, UNITSTAT_vitality, 0) == 44);
    CHECK(D2Common::Stats::StatsEx::GetUnitStat(pUnit, UNITSTAT_level, 0) == 12);
    CHECK(D2Common::Stats::StatsEx::GetUnitStat(pUnit, UNITSTAT_experience, 0) == 60000);
    CHECK(D2Common::Stats::StatsEx::GetUnitStat(pUnit, UNITSTAT_gold, 0) == 1234);
    // Bit 1 (energy) and bit 15 (the stash gold) are clear: 0.
    CHECK(D2Common::Stats::StatsEx::GetUnitStat(pUnit, UNITSTAT_energy, 0) == 0);
    CHECK(D2Common::Stats::StatsEx::GetUnitStat(pUnit, UNITSTAT_goldbank, 0) == 0);
}

// SetStatsAndHotkeys clears gold over the pack limit (level x 10000) and stash gold over the stash
// limit (at most 2500000).
TEST_CASE("d2game player: loaded gold over its limits is cleared") {
    ENGINE_TEST_REQUIRE_DATA();
    std::vector<uint8_t> aBase;
    {
        TestPlayer tPlayer(4, "TestGoldLimit");
        REQUIRE(tPlayer.Ok());
        aBase = tPlayer.Save();
    }
    const uint16_t nMask = (1 << 12) | (1 << 14) | (1 << 15);
    for (int32_t nGold : {10000, 10001}) {
        INFO("gold " << nGold);
        const std::vector<uint8_t> aImage = ShortStatsImage(aBase, 0x5c, nMask, {1, nGold, nGold == 10000 ? 2500 : 5000000});
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 4, "TestGoldLimit");
        REQUIRE(tLoaded.Ok());
        CHECK(D2Common::Stats::StatsEx::GetUnitStat(tLoaded.pUnit, UNITSTAT_gold, 0) == (nGold == 10000 ? 10000 : 0));
        CHECK(D2Common::Stats::StatsEx::GetUnitStat(tLoaded.pUnit, UNITSTAT_goldbank, 0) == (nGold == 10000 ? 2500 : 0));
    }
}

// A wrong magic, or a mask whose dwords run past the file, is ReadStats' error 0x12, which the join
// maps to 4 (gdwPlayerSaveVersion[0x12]).
TEST_CASE("d2game player: a damaged short stats section fails the join with code 4") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    const std::vector<uint32_t> aPlayers = UnitGuids(pGame, UNIT_PLAYER);
    std::vector<uint8_t> aBase;
    {
        TestPlayer tPlayer(4, "TestShortBad");
        REQUIRE(tPlayer.Ok());
        aBase = tPlayer.Save();
    }
    const std::vector<uint8_t> aMagic = ShortStatsImage(aBase, 0x5d, 1, {50}, 0x6666);
    TestPlayer tMagic(aMagic.data(), (uint32_t)aMagic.size(), 4, "TestShortBad");
    CHECK(tMagic.nJoinResult == 4);
    // All 16 bits set but no dwords: the count needs 64 bytes, the rest of the file is shorter.
    std::vector<uint8_t> aShort = ShortStatsImage(aBase, 0x5d, 0xffff, {});
    TestPlayer tShort(aShort.data(), (uint32_t)aShort.size(), 4, "TestShortBad");
    CHECK(tShort.nJoinResult == 4);
    CHECK(FreeNew(pGame, UNIT_PLAYER, aPlayers) == 0);
}
