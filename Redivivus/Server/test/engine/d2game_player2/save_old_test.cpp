// Redivivus' own code, not recovered from any Blizzard binary.
//
// The pre-1.08 .d2s formats (versions 0x47 to 0x5b), which LoadPlayerFromSaveFile hands to
// SeverLoadFromOldSavegame: a 0x82-byte header, then the quest, waypoint, npc, stat ("gf" with a
// presence mask), skill ("if"), item, corpse and merc sections and the second hotkey block. The images
// are built from that layout (PlayerSave.h D2OldSaveHeaderStrc and the OldSaveGameLoadingPart readers).
#include "Redivivus/Server/test/engine/d2game_player2/save_util.h"

#include "Source/D2Common/D2BitBufferStrc.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Player/PlayerPets.h"
#include "Source/Fog/BitBuffer.h"

#include <initializer_list>
#include <string>

using namespace D2GamePlayersTest;
using namespace D2GamePlayer2Save;

namespace {

namespace Clients = D2Game::GAME::Clients;

int32_t Stat(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return D2Common::Stats::StatsEx::GetUnitStat(pUnit, eStat, 0);
}

void Bytes(std::vector<uint8_t> & a, std::initializer_list<uint8_t> b) {
    a.insert(a.end(), b.begin(), b.end());
}

void U16(std::vector<uint8_t> & a, uint16_t v) {
    a.push_back((uint8_t)v);
    a.push_back((uint8_t)(v >> 8));
}

void U32(std::vector<uint8_t> & a, uint32_t v) {
    for (int i = 0; i < 4; i++) {
        a.push_back((uint8_t)(v >> (8 * i)));
    }
}

struct OldSave {
    uint32_t nVersion = 0x5b;
    std::string sName;
    uint32_t nFlags = 0x20 | 0x2000;  // expansion, weapons swapped
    uint8_t nClass = 0;
    uint8_t nDifficulty = 0;
    uint16_t nSkillList = 0x82;
    // The stats 0..15 the "gf" section sets (the mask has a bit for each).
    int32_t aStats[16] = {50, 20, 40, 30, 5, 2, 100 << 8, 100 << 8, 20 << 8, 20 << 8, 80 << 8, 80 << 8, 12, 60000, 5000, 3000000};
    bool bMerc = false;
    bool bCorpse = false;
    // Item records ("JM" + record each) of the player's and the corpse's item lists.
    std::vector<uint8_t> aItems;
    uint16_t nItems = 0;
    std::vector<uint8_t> aCorpseItems;
    uint16_t nCorpseItems = 0;
    uint32_t nMercExp = 110000;
    uint16_t nMercType = 0;
    char cBreak = 0;  // the section whose magic is damaged: q w n s k

    std::vector<uint8_t> Build() const {
        std::vector<uint8_t> a;
        // Header, 0x82 bytes.
        U32(a, 0xaa55aa55);
        U32(a, nVersion);
        char szName[16] = {0};
        strncpy(szName, sName.c_str(), 15);
        a.insert(a.end(), szName, szName + 16);
        U32(a, nFlags);
        U16(a, (uint16_t)D2Common::ITEMS::Items::sgptDataTable->nTxtSkillsCount);
        U16(a, 0x10);
        U16(a, nSkillList);
        U16(a, nClass);
        a.resize(0x46, 0);
        // Hotkeys 0..7 (skill byte, hand byte): Magic Arrow (6) left on key 0, old id 160 (+65 = 225) on key 1.
        Bytes(a, {6, 1, 160, 0});
        for (int i = 2; i < 8; i++) {
            Bytes(a, {0xff, 0});
        }
        Bytes(a, {0, 6});  // left Attack, right Magic Arrow
        a.push_back(nDifficulty);
        U16(a, 0x0004);  // guild flags
        Bytes(a, {'A', 'B', 'C', 0});
        char szGuild[28] = {0};
        strcpy(szGuild, "OldGuild");
        a.insert(a.end(), szGuild, szGuild + 28);
        Bytes(a, {7, 8, 9});
        U32(a, 0x1234);
        // Quests: "Woo!", version 6, size, three acts of 96 bytes.
        U32(a, cBreak == 'q' ? 0 : 0x216f6f57);
        U32(a, 6);
        U16(a, 0x12a);
        a.resize(a.size() + 3 * 96, 0);
        // Waypoints: "WS", version, size, three 24-byte records with signature 0x102.
        U16(a, cBreak == 'w' ? 0 : 0x5357);
        U32(a, 1);
        U16(a, 0x50);
        for (int i = 0; i < 3; i++) {
            U16(a, 0x102);
            Bytes(a, {0x01, 0, 0, 0});
            a.resize(a.size() + 18, 0);
        }
        // Npc introductions: 0x7701, size, 48 bytes.
        U16(a, cBreak == 'n' ? 0 : 0x7701);
        U16(a, 0x34);
        a.resize(a.size() + 48, 0);
        // Stats: "gf", a 3-byte mask (stats 0..15 present), then one dword per present stat.
        U16(a, cBreak == 's' ? 0 : 0x6667);
        Bytes(a, {0xff, 0xff, 0});
        for (int32_t n : aStats) {
            U32(a, (uint32_t)n);
        }
        // Skills: "if", one level byte per class skill: Magic Arrow 3, Fire Arrow 1 (amazon skills 0 and 1).
        U16(a, cBreak == 'k' ? 0 : 0x6669);
        Bytes(a, {3, 1});
        a.resize(a.size() + 28, 0);
        // The items; a corpse is "JM", a count, 12 bytes and its item list.
        Bytes(a, {'J', 'M'});
        U16(a, nItems);
        a.insert(a.end(), aItems.begin(), aItems.end());
        if (bCorpse) {
            Bytes(a, {'J', 'M', 1, 0});
            a.resize(a.size() + 12, 0);
            Bytes(a, {'J', 'M'});
            U16(a, nCorpseItems);
            a.insert(a.end(), aCorpseItems.begin(), aCorpseItems.end());
        } else {
            Bytes(a, {'J', 'M', 0, 0});
        }
        if (nVersion == 0x47) {
            Bytes(a, {'J', 'M', 0, 0, 0, 0, 0, 0});  // the 0x47 merc: "JM", seed 0, name 0
        } else if (bMerc) {
            // The old merc record: magic, flags, seed, name offset, hireling id 0 (Rogue Scout), experience.
            Bytes(a, {1, 0});
            U32(a, 0);
            U32(a, 0x00abcdef);
            U16(a, 1);
            U16(a, nMercType);
            U32(a, nMercExp);
            Bytes(a, {'J', 'M', 0, 0});
        } else {
            a.push_back(0);
        }
        // Hotkeys 8..15, six bytes each: Fire Arrow (7) right on key 8; then the shift skills.
        Bytes(a, {7, 0, 0, 0, 0, 0});
        for (int i = 1; i < 8; i++) {
            Bytes(a, {0xff, 0, 0, 0, 0, 0});
        }
        U32(a, 0);
        U32(a, 7);
        return a;
    }
};

}  // namespace

// The stats come from the mask and values, gold over the stash limit (2500000, D2Common
// GetStashGoldLimit) is cleared, stamina is set to its maximum, the skills by class index, the
// hotkeys with ids 156..216 moved up by 65, the guild strings and the weapon swap from flag bit 13.
TEST_CASE("d2game player: a version 0x5b save loads through the old-format reader") {
    ENGINE_TEST_REQUIRE_DATA();
    OldSave tSave;
    tSave.sName = "TestOldSave";
    const std::vector<uint8_t> aImage = tSave.Build();
    std::vector<uint8_t> aResave;
    {
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestOldSave");
        INFO("join result " << tLoaded.nJoinResult);
        REQUIRE(tLoaded.Ok());
        D2UnitStrc * pUnit = tLoaded.pUnit;
        CHECK(UnitGetClass(pUnit) == 0);
        CHECK(Stat(pUnit, UNITSTAT_strength) == 50);
        CHECK(Stat(pUnit, UNITSTAT_energy) == 20);
        CHECK(Stat(pUnit, UNITSTAT_dexterity) == 40);
        CHECK(Stat(pUnit, UNITSTAT_vitality) == 30);
        CHECK(Stat(pUnit, UNITSTAT_statpts) == 5);
        CHECK(Stat(pUnit, UNITSTAT_newskills) == 2);
        CHECK(Stat(pUnit, UNITSTAT_level) == 12);
        CHECK(Stat(pUnit, UNITSTAT_experience) == 60000);
        CHECK(Stat(pUnit, UNITSTAT_gold) == 5000);
        CHECK(Stat(pUnit, UNITSTAT_goldbank) == 0);
        CHECK(Stat(pUnit, UNITSTAT_stamina) == Stat(pUnit, UNITSTAT_maxstamina));
        D2SkillStrc * pMagic = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)6);
        D2SkillStrc * pFire = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)7);
        REQUIRE(pMagic != nullptr);
        REQUIRE(pFire != nullptr);
        CHECK(D2Common::Skills::GetSkillLevel(pUnit, pMagic, 0) == 3);
        CHECK(D2Common::Skills::GetSkillLevel(pUnit, pFire, 0) == 1);
        CHECK(D2Common::Units::GetPlayerData(pUnit)->eRightSkillId == 6);
        int nSkill = 0;
        uint32_t nHand = 0;
        int nItem = 0;
        Clients::GetHotKey(tLoaded.pClient, 0, &nSkill, &nHand, &nItem);
        CHECK(nSkill == 6);
        CHECK(nHand == 1);
        Clients::GetHotKey(tLoaded.pClient, 1, &nSkill, &nHand, &nItem);
        CHECK(nSkill == 225);
        Clients::GetHotKey(tLoaded.pClient, 8, &nSkill, &nHand, &nItem);
        CHECK(nSkill == 7);
        CHECK(nHand == 0);
        eD2Skills eShift = 0;
        int nOwner = 0;
        D2Common::Units::GetShiftRightSkillData(pUnit, &eShift, &nOwner);
        CHECK(eShift == 7);
        char szTag[8] = {0};
        Clients::GetGuildTag(tLoaded.pClient, szTag);
        CHECK(strcmp(szTag, "ABC") == 0);
        char szGuild[32] = {0};
        Clients::GetGuildName(tLoaded.pClient, szGuild);
        CHECK(strcmp(szGuild, "OldGuild") == 0);
        CHECK(Clients::GetGuildFlags(tLoaded.pClient) == 4);
        CHECK(Clients::HasWeaponSwapped(tLoaded.pClient) != 0);
        CHECK(!FindFramedPacket(tLoaded.Drain(), 0x97, 1).empty());
        aResave = tLoaded.Save();
    }
    // The character saves in the current format.
    REQUIRE(aResave.size() > 0x14f);
    CHECK(ReadU32(&aResave[4]) == 0x60);
    CHECK(aResave[0x2b] == 12);
    TestPlayer tAgain(aResave.data(), (uint32_t)aResave.size(), 0, "TestOldSave");
    REQUIRE(tAgain.Ok());
    CHECK(Stat(tAgain.pUnit, UNITSTAT_strength) == 50);
    CHECK(Stat(tAgain.pUnit, UNITSTAT_gold) == 5000);
}

// Version 0x47 reads its items with PlrSaveRestoreItemsFromStream and has an 8-byte merc record
// ("JM", seed, name; seed 0 makes no merc) and no second hotkey block (OldSaveGameLoadingPart9 stops
// at versions up to 0x48).
TEST_CASE("d2game player: a version 0x47 save loads with the oldest item and merc layout") {
    ENGINE_TEST_REQUIRE_DATA();
    OldSave tSave;
    tSave.sName = "TestOld47";
    tSave.nVersion = 0x47;
    const std::vector<uint8_t> aImage = tSave.Build();
    TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestOld47");
    INFO("join result " << tLoaded.nJoinResult);
    REQUIRE(tLoaded.Ok());
    CHECK(Stat(tLoaded.pUnit, UNITSTAT_level) == 12);
    CHECK(D2Game::PLAYER::PlayerPets::GetUnitPetByTypeId(tLoaded.pGame, tLoaded.pUnit, PETTYPE_hireable, 1) == nullptr);
    int nSkill = 0;
    uint32_t nHand = 0;
    int nItem = 0;
    Clients::GetHotKey(tLoaded.pClient, 8, &nSkill, &nHand, &nItem);
    CHECK(nSkill != 7);
}

// OldSaveGameLoadingPart7: each corpse record makes a player unit of the loader's class in state
// playerbody, linked to the player's inventory, and the 0x8e corpse-assign packet goes out; for 0x47
// its items are read by PlrSaveRestoreItemsFromStream, later versions by PlrSaveLoadItemListFromStream.
TEST_CASE("d2game player: an old save's corpse record makes an empty corpse") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    const std::vector<uint32_t> aPlayers = UnitGuids(pGame, UNIT_PLAYER);
    for (uint32_t nVersion : {0x5bu, 0x47u}) {
        INFO("version " << nVersion);
        OldSave tSave;
        tSave.sName = "TestOldCorpse";
        tSave.nVersion = nVersion;
        tSave.bCorpse = true;
        const std::vector<uint8_t> aImage = tSave.Build();
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestOldCorpse");
        INFO("join result " << tLoaded.nJoinResult);
        REQUIRE(tLoaded.Ok());
        D2CorpseStrc * pRec = D2Common::INVENTORY::Inventory::GetCorpse(tLoaded.pUnit->pInventory);
        REQUIRE(pRec != nullptr);
        D2UnitStrc * pCorpse = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_PLAYER, (uint32_t)D2Common::INVENTORY::Inventory::RoomCorpseGetGUID(pRec));
        REQUIRE(pCorpse != nullptr);
        CHECK(UnitGetClass(pCorpse) == 0);
        CHECK((pCorpse->eUnitFlags & UNITFLAG_CANBEATTACKED) == 0);
        CHECK(D2Common::INVENTORY::Inventory::ItemItemsInItem(pCorpse->pInventory) == 0);
        const std::vector<uint8_t> a8e = FindCorpseAssign(tLoaded.Drain(), UnitGetId(tLoaded.pUnit));
        REQUIRE(a8e.size() == 10);
        CHECK(ReadU32(&a8e[2]) == UnitGetId(tLoaded.pUnit));
        CHECK(ReadU32(&a8e[6]) == UnitGetId(pCorpse));
    }
    FreeNew(pGame, UNIT_PLAYER, aPlayers);
}

// OldSaveGameLoadingPart7: each corpse record makes a player unit of the loader's class in state
// playerbody, linked to the player's inventory, and the 0x8e corpse-assign packet goes out; for 0x47
// its items are read by PlrSaveRestoreItemsFromStream, later versions by PlrSaveLoadItemListFromStream.
TEST_CASE("d2game player: an old save's corpse record makes an empty corpse") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    const std::vector<uint32_t> aPlayers = UnitGuids(pGame, UNIT_PLAYER);
    for (uint32_t nVersion : {0x5bu, 0x47u}) {
        INFO("version " << nVersion);
        OldSave tSave;
        tSave.sName = "TestOldCorpse";
        tSave.nVersion = nVersion;
        tSave.bCorpse = true;
        const std::vector<uint8_t> aImage = tSave.Build();
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestOldCorpse");
        INFO("join result " << tLoaded.nJoinResult);
        REQUIRE(tLoaded.Ok());
        D2CorpseStrc * pRec = D2Common::INVENTORY::Inventory::GetCorpse(tLoaded.pUnit->pInventory);
        REQUIRE(pRec != nullptr);
        D2UnitStrc * pCorpse = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_PLAYER, (uint32_t)D2Common::INVENTORY::Inventory::RoomCorpseGetGUID(pRec));
        REQUIRE(pCorpse != nullptr);
        CHECK(UnitGetClass(pCorpse) == 0);
        CHECK((pCorpse->eUnitFlags & UNITFLAG_CANBEATTACKED) == 0);
        CHECK(D2Common::INVENTORY::Inventory::ItemItemsInItem(pCorpse->pInventory) == 0);
        const std::vector<uint8_t> a8e = FindCorpseAssign(tLoaded.Drain(), UnitGetId(tLoaded.pUnit));
        REQUIRE(a8e.size() == 10);
        CHECK(ReadU32(&a8e[2]) == UnitGetId(tLoaded.pUnit));
        CHECK(ReadU32(&a8e[6]) == UnitGetId(pCorpse));
    }
    FreeNew(pGame, UNIT_PLAYER, aPlayers);
}

// The old merc record (sOldSaveGameLoadingPart8): hireling.txt Id 0 is class 271 with ExpPerLvl 100,
// level L needs 100 * L * L * (L + 1), so 110000 is level 10. Up to version 0x59 the experience is
// first raised to at least its level's base (OldSaveGameLoadingPart8Part1), never lowered.
TEST_CASE("d2game player: an old save's merc record makes the merc") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    const std::vector<uint32_t> aMonsters = UnitGuids(pGame, UNIT_MONSTER);
    for (uint32_t nVersion : {0x5bu, 0x59u}) {
        INFO("version " << nVersion);
        OldSave tSave;
        tSave.sName = "TestOldMerc";
        tSave.nVersion = nVersion;
        tSave.bMerc = true;
        const std::vector<uint8_t> aImage = tSave.Build();
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestOldMerc");
        INFO("join result " << tLoaded.nJoinResult);
        REQUIRE(tLoaded.Ok());
        D2UnitStrc * pMerc = D2Game::PLAYER::PlayerPets::GetUnitPetByTypeId(pGame, tLoaded.pUnit, PETTYPE_hireable, 1);
        REQUIRE(pMerc != nullptr);
        CHECK(UnitGetClass(pMerc) == 271);
        D2PetDataStrc * pPet = D2Game::PLAYER::PlayerPets::GetPlayersPetData(tLoaded.pUnit, (int32_t)UnitGetId(pMerc));
        REQUIRE(pPet != nullptr);
        CHECK(pPet->nSeed == 0x00abcdef);
        CHECK(pPet->nType == 0);
        CHECK(Stat(pMerc, UNITSTAT_hitpoints) == D2Common::Stats::StatsEx::GetMaxLifeFromUnit(pMerc));
        if (nVersion == 0x5b) {
            CHECK(Stat(pMerc, UNITSTAT_experience) == 110000);
            CHECK(Stat(pMerc, UNITSTAT_level) == 10);
        } else {
            CHECK((uint32_t)Stat(pMerc, UNITSTAT_experience) >= 110000u);
        }
    }
    FreeNew(pGame, UNIT_MONSTER, aMonsters);
}

// Every hireling.txt Id (0..29) through a version 0x59 merc record: the merc is the class of the
// Id's expansion rows (Rogue 271, Desert Mercenary 338, Eastern Sorceror 359, Barbarian 561) and its
// saved experience is only ever raised by OldSaveGameLoadingPart8Part1.
TEST_CASE("d2game player: an old save's merc of each hireling id gets its hireling.txt class") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    const std::vector<uint32_t> aMonsters = UnitGuids(pGame, UNIT_MONSTER);
    for (uint16_t nId = 0; nId < 30; nId++) {
        INFO("hireling " << nId);
        OldSave tSave;
        tSave.sName = "TestOldMercId";
        tSave.nVersion = 0x59;
        tSave.bMerc = true;
        tSave.nMercType = nId;
        tSave.nMercExp = 3000;
        const std::vector<uint8_t> aImage = tSave.Build();
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestOldMercId");
        INFO("join result " << tLoaded.nJoinResult);
        REQUIRE(tLoaded.Ok());
        D2UnitStrc * pMerc = D2Game::PLAYER::PlayerPets::GetUnitPetByTypeId(pGame, tLoaded.pUnit, PETTYPE_hireable, 1);
        REQUIRE(pMerc != nullptr);
        const int32_t nClass = nId < 6 ? 271 : nId < 15 ? 338 : nId < 24 ? 359 : 561;
        CHECK(UnitGetClass(pMerc) == nClass);
        CHECK((uint32_t)Stat(pMerc, UNITSTAT_experience) >= 3000u);
        D2PetDataStrc * pPet = D2Game::PLAYER::PlayerPets::GetPlayersPetData(tLoaded.pUnit, (int32_t)UnitGetId(pMerc));
        REQUIRE(pPet != nullptr);
        CHECK(pPet->nType == nId);
    }
    FreeNew(pGame, UNIT_MONSTER, aMonsters);
}

// Each failure of the header checks (OldSaveGameLoadingPart) and of the section magics (Parts 2 to 6)
// returns its own code, which the join returns as is.
TEST_CASE("d2game player: an old save's header checks and section magics refuse the join") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    const std::vector<uint32_t> aPlayers = UnitGuids(pGame, UNIT_PLAYER);
    struct Case {
        const char * szWhat;
        int nFlags;
        uint8_t nDifficulty;
        char cBreak;
        int32_t nExpected;
    };
    const Case aCases[] = {
        {"hardcore", 0x20 | 4, 0, 0, 0x14},
        {"dead hardcore", 0x20 | 4 | 8, 0, 0, 0x15},
        {"classic", 0, 0, 0, 0x17},
        {"difficulty 3", 0x20, 0x30, 0, 9},
        {"act 5", 0x20, 0x05, 0, 9},
        {"quests", 0x20, 0, 'q', 2},
        {"waypoints", 0x20, 0, 'w', 3},
        {"npcs", 0x20, 0, 'n', 0xb},
        {"stats", 0x20, 0, 's', 4},
        {"skills", 0x20, 0, 'k', 5},
    };
    for (const Case & t : aCases) {
        INFO(t.szWhat);
        OldSave tSave;
        tSave.sName = "TestOldBad";
        tSave.nFlags = (uint32_t)t.nFlags;
        tSave.nDifficulty = t.nDifficulty;
        tSave.cBreak = t.cBreak;
        const std::vector<uint8_t> aImage = tSave.Build();
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestOldBad");
        CHECK(tLoaded.nJoinResult == t.nExpected);
    }
    // Another character's file: 1. Shorter than the 0x82-byte header: 9.
    {
        OldSave tSave;
        tSave.sName = "TestOldOther";
        const std::vector<uint8_t> aImage = tSave.Build();
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestOldBad");
        CHECK(tLoaded.nJoinResult == 1);
        TestPlayer tShort(aImage.data(), 0x81, 0, "TestOldOther");
        CHECK(tShort.nJoinResult == 9);
    }
    // The reader does not free the unit of a failed load (only the modern one does); the case does.
    FreeNew(pGame, UNIT_PLAYER, aPlayers);
}

namespace {

uint32_t Code(const char * sz) {
    uint32_t n = 0;
    for (int i = 0; i < 4; i++) {
        n |= (uint32_t)(uint8_t)(sz[i] ? sz[i] : ' ') << (8 * i);
        if (!sz[i]) {
            for (int k = i + 1; k < 4; k++) {
                n |= (uint32_t)' ' << (8 * k);
            }
            break;
        }
    }
    return n;
}

// One record of the item list PlrSaveRestoreItemsFromStream reads (version 0x47), in the layout
// ParseItemFromBuffer (00206ffc) reads it, written with Fog's bit writer. With flag 0x100000 the
// record names the item by code; with 0x200000 as well it is the compact form.
struct OldItem {
    uint32_t nFlags = ITEMFLAG_100000 | ITEMFLAG_IDENTIFIED;
    const char * szCode = "cap";
    uint8_t nLoc = 0;
    uint8_t nStorage = 0;
    uint16_t nLevel = 10;
    uint8_t nMode = 0;
    uint8_t nQuality = QUALITY_NORMAL;
    int32_t nQuantity = 0;
    uint8_t nDurability = 0;
    uint8_t nMaxDurability = 0;
    uint8_t nX = 0;
    uint8_t nY = 0;
    int32_t nFileIndex = 0;
    uint32_t nSeed = 0x1234;
    uint8_t nPage = 0;

    void AppendTo(std::vector<uint8_t> & a) const {
        uint8_t aBits[64] = {};
        D2BitBufferStrc tBits;
        Fog::BitBuffer::InitBitBuffer(&tBits, aBits, sizeof(aBits));
        auto W = [&](uint32_t v, int n) { Fog::BitBuffer::WriteValueToBitBuffer(&tBits, (int32_t)v, n); };
        W(nFlags, 32);
        W(0x47, 10);
        if (nFlags & ITEMFLAG_COMPACT) {
            W(nLoc, 5);
            W(nMode, 3);
            W(nX, 5);
            W(nY, 3);
            W(nPage, 8);
            W(Code(szCode), 32);
        } else {
            W(Code(szCode), 32);
            W(nLoc, 5);
            W(nStorage, 3);
            W(nLevel, 12);
            W(nMode, 3);
            W(nQuality, 4);
            W((uint32_t)nQuantity, 20);
            W(nDurability, 8);
            W(nMaxDurability, 8);
            W(nX, 5);
            W(nY, 3);
            W((uint32_t)nFileIndex, 10);
            W(nSeed, 32);
            W(nSeed ^ 0x5555, 32);
            W(nPage, 8);
        }
        Bytes(a, {'J', 'M'});
        const int32_t nBytes = Fog::BitBuffer::GetNextPositon(&tBits);
        a.insert(a.end(), aBits, aBits + nBytes);
    }
};

OldItem Compact(const char * szCode, uint8_t nMode, uint8_t nX, uint8_t nY) {
    OldItem t;
    t.nFlags = ITEMFLAG_100000 | ITEMFLAG_COMPACT | ITEMFLAG_IDENTIFIED;
    t.szCode = szCode;
    t.nMode = nMode;
    t.nX = nX;
    t.nY = nY;
    return t;
}

D2UnitStrc * Carried(D2UnitStrc * pUnit, const char * szCode) {
    const int32_t nClass = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(Code(szCode));
    for (D2UnitStrc * p = D2Common::INVENTORY::Inventory::GetFirstItem(pUnit->pInventory); p; p = D2Common::INVENTORY::Inventory::GetNextItem(p)) {
        if (UnitGetClass(p) == nClass) {
            return p;
        }
    }
    return nullptr;
}

}  // namespace

// PlrSaveRestoreItemFromSaveData: the record's mode says where the item goes: 0 the grid at its x/y,
// 1 the body location of the record, 2 the belt slot x, 4 the cursor.
TEST_CASE("d2game player: a 0x47 save restores old item records by their mode") {
    ENGINE_TEST_REQUIRE_DATA();
    OldSave tSave;
    tSave.sName = "TestOldItems";
    tSave.nVersion = 0x47;
    OldItem tCap;
    tCap.nX = 2;
    tCap.nY = 1;
    tCap.nLevel = 17;
    tCap.AppendTo(tSave.aItems);
    OldItem tSword;
    tSword.szCode = "lsd";
    tSword.nMode = 1;
    tSword.nLoc = BODYLOC_R_ARM;
    tSword.nLevel = 20;
    tSword.nSeed = 0x7777;
    tSword.AppendTo(tSave.aItems);
    Compact("hp1", 2, 1, 0).AppendTo(tSave.aItems);
    Compact("isc", 4, 0, 0).AppendTo(tSave.aItems);
    tSave.nItems = 4;
    const std::vector<uint8_t> aImage = tSave.Build();
    TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestOldItems");
    INFO("join result " << tLoaded.nJoinResult);
    REQUIRE(tLoaded.Ok());
    D2UnitStrc * pCap = Carried(tLoaded.pUnit, "cap");
    REQUIRE(pCap != nullptr);
    CHECK(UnitGetMode(pCap) == eD2ItemAnimMode_ns::Container);
    CHECK(D2Common::Units::GetXPosFromDynamicPathUnit(pCap) == 2);
    CHECK(D2Common::Units::GetYPosFromDynamicPathUnit(pCap) == 1);
    CHECK(D2Common::ITEMS::Items::GetItemDataItemLevel(pCap) == 17);
    CHECK(D2Common::ITEMS::Items::GetItemQuality(pCap) == QUALITY_NORMAL);
    D2UnitStrc * pSword = Carried(tLoaded.pUnit, "lsd");
    REQUIRE(pSword != nullptr);
    CHECK(UnitGetMode(pSword) == eD2ItemAnimMode_ns::Equipment);
    CHECK(D2Common::ITEMS::Items::GetBodyLocation(pSword) == BODYLOC_R_ARM);
    D2UnitStrc * pPotion = Carried(tLoaded.pUnit, "hp1");
    REQUIRE(pPotion != nullptr);
    CHECK(UnitGetMode(pPotion) == eD2ItemAnimMode_ns::Belt);
    CHECK(D2Common::Units::GetXPosFromDynamicPathUnit(pPotion) == 1);
    D2UnitStrc * pScroll = D2Common::INVENTORY::Inventory::INVENTORYGetHandItem(tLoaded.pUnit->pInventory);
    REQUIRE(pScroll != nullptr);
    CHECK(UnitGetClass(pScroll) == D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(Code("isc")));
}

// A record whose list tag is not "JM" fails the items section with 0xe, but SeverLoadFromOldSavegame
// only skips the sections after it (corpses, merc, hotkeys) and still returns 0: its tail ignores what the item, corpse and merc sections returned.
TEST_CASE("d2game player: a 0x47 item list with a damaged record tag stops the load after the stats") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    const std::vector<uint32_t> aPlayers = UnitGuids(pGame, UNIT_PLAYER);
    const std::vector<uint32_t> aItems = UnitGuids(pGame, UNIT_ITEM);
    {
        OldSave tSave;
        tSave.sName = "TestOldBadItem";
        tSave.nVersion = 0x47;
        OldItem().AppendTo(tSave.aItems);
        tSave.aItems[0] = 'X';
        tSave.nItems = 1;
        tSave.bCorpse = true;
        const std::vector<uint8_t> aImage = tSave.Build();
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestOldBadItem");
        INFO("join result " << tLoaded.nJoinResult);
        REQUIRE(tLoaded.Ok());
        CHECK(Carried(tLoaded.pUnit, "cap") == nullptr);
        CHECK(D2Common::INVENTORY::Inventory::GetCorpse(tLoaded.pUnit->pInventory) == nullptr);
        CHECK(D2Common::Stats::StatsEx::GetUnitStat(tLoaded.pUnit, UNITSTAT_level, 0) == 12);
    }
    // The player leaves through ~TestPlayer first; FreeNew then frees what it left behind.
    FreeNew(pGame, UNIT_PLAYER, aPlayers);
    FreeNew(pGame, UNIT_ITEM, aItems);
}

// sPlrSaveRestoreEquippedItem, for a 0x47 corpse: a mode 0 record goes into the corpse's grid; a mode
// 1 record needs the item's body location, which nothing has set on a new item (CreateItemInstance
// leaves it 0), so the corpse fails with 0xd before AddCorpse; the load itself still succeeds.
TEST_CASE("d2game player: a 0x47 corpse restores its grid items and drops a corpse with worn ones") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    const std::vector<uint32_t> aPlayers = UnitGuids(pGame, UNIT_PLAYER);
    const std::vector<uint32_t> aItems = UnitGuids(pGame, UNIT_ITEM);
    {
        OldSave tSave;
        tSave.sName = "TestOldCorpseIt";
        tSave.nVersion = 0x47;
        tSave.bCorpse = true;
        OldItem tSword;
        tSword.szCode = "lsd";
        tSword.nX = 3;
        tSword.AppendTo(tSave.aCorpseItems);
        tSave.nCorpseItems = 1;
        const std::vector<uint8_t> aImage = tSave.Build();
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestOldCorpseIt");
        INFO("join result " << tLoaded.nJoinResult);
        REQUIRE(tLoaded.Ok());
        D2CorpseStrc * pRec = D2Common::INVENTORY::Inventory::GetCorpse(tLoaded.pUnit->pInventory);
        REQUIRE(pRec != nullptr);
        D2UnitStrc * pCorpse = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_PLAYER, (uint32_t)D2Common::INVENTORY::Inventory::RoomCorpseGetGUID(pRec));
        REQUIRE(pCorpse != nullptr);
        D2UnitStrc * pSword = Carried(pCorpse, "lsd");
        REQUIRE(pSword != nullptr);
        CHECK(D2Common::Units::GetXPosFromDynamicPathUnit(pSword) == 3);
        CHECK(Carried(tLoaded.pUnit, "lsd") == nullptr);
        // PlrSaveSerializeCorpseData writes it back: "JM", count 1, the 12-byte record (its x and y at
        // 4 and 8), then the corpse's item list, here "JM", 1 and the sword's record; 16 + the list.
        std::vector<uint8_t> aOut(0x2000);
        const int32_t n = D2Game::PLAYER::PlayerSave::PlrSaveSerializeCorpseData(pGame, tLoaded.pUnit, aOut.data(), (uint32_t)aOut.size(), 0);
        std::vector<uint8_t> aList = {'J', 'M', 1, 0};
        const std::vector<uint8_t> aRecord = ItemRecord(pGame, pCorpse, pSword);
        REQUIRE(!aRecord.empty());
        aList.insert(aList.end(), aRecord.begin(), aRecord.end());
        REQUIRE(n == (int32_t)(16 + aList.size()));
        CHECK(aOut[0] == 'J');
        CHECK(aOut[1] == 'M');
        CHECK(ReadU16(&aOut[2]) == 1);
        CHECK((int32_t)ReadU32(&aOut[8]) == D2Common::Units::GetXPosFromDynamicPathUnit(pCorpse));
        CHECK((int32_t)ReadU32(&aOut[12]) == D2Common::Units::GetYPosFromDynamicPathUnit(pCorpse));
        CHECK(std::vector<uint8_t>(aOut.begin() + 16, aOut.begin() + n) == aList);
    }
    {
        OldSave tSave;
        tSave.sName = "TestOldCorpseEq";
        tSave.nVersion = 0x47;
        tSave.bCorpse = true;
        OldItem tCap;
        tCap.nMode = 1;
        tCap.nLoc = BODYLOC_HEAD;
        tCap.AppendTo(tSave.aCorpseItems);
        tSave.nCorpseItems = 1;
        const std::vector<uint8_t> aImage = tSave.Build();
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestOldCorpseEq");
        INFO("join result " << tLoaded.nJoinResult);
        REQUIRE(tLoaded.Ok());
        CHECK(D2Common::INVENTORY::Inventory::GetCorpse(tLoaded.pUnit->pInventory) == nullptr);
        // Without a corpse: "JM" and count 0, 4 bytes.
        std::vector<uint8_t> aOut(64, 0xee);
        CHECK(D2Game::PLAYER::PlayerSave::PlrSaveSerializeCorpseData(pGame, tLoaded.pUnit, aOut.data(), (uint32_t)aOut.size(), 0) == 4);
        CHECK(std::vector<uint8_t>(aOut.begin(), aOut.begin() + 5) == std::vector<uint8_t>({'J', 'M', 0, 0, 0xee}));
    }
    FreeNew(pGame, UNIT_PLAYER, aPlayers);
    FreeNew(pGame, UNIT_ITEM, aItems);
}
