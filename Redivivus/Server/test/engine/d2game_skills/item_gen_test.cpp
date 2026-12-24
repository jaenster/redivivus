// Redivivus' own code, not recovered from any Blizzard binary.
//
// Item quality rolls of D2Game Skills/Items.cpp (RollingItem, RollRareAffixes, the set and unique
// generators, the crude and superior qualities, the staff mods), reached through the drop template
// with each quality forced, over many seeds. Each item is held to what its quality means in the game.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/DataTbls/ItemTbls.h"

#include <cstring>

using namespace d2game_skills;

namespace {

// Weapons, armour, jewellery, a class staff, wand, orb and a set-and-unique base (Gothic Plate:
// Sigon's Shelter and Rattlecage in setitems/uniqueitems).
const char * const kBases[] = {"hax", "lsd", "sbw", "cap", "rin", "amu", "sst", "wnd", "ob1", "gth", "jav", "ktr"};
constexpr int kSeeds = 12;

UNIT * Roll(const char * szCode, eD2ItemQuality eQuality, int32_t nLevel, int nSeed) {
    const int32_t nClassId = d2game_items::ClassIdOf(szCode);
    if (nClassId < 0) {
        return nullptr;
    }
    return d2game_items::Drop::CreateFromTemplate(nullptr, nClassId, Game(), 0, eQuality, FALSE, FALSE, nLevel, 1, 0x1000 + nSeed * 7919, 0x2000 + nSeed * 104729);
}

// A unique spawns once per game (Drop.cpp marks fUniqueSpawn): the case starts with none spawned and
// leaves the bits as it found them, so neither the cases before it nor the ones after see its rolls.
struct UniqueSpawnGuard {
    uint32_t aBits[sizeof(::SGAMEDATA::fUniqueSpawn) / sizeof(uint32_t)];
    UniqueSpawnGuard() {
        memcpy(aBits, Game()->fUniqueSpawn, sizeof(aBits));
        memset(Game()->fUniqueSpawn, 0, sizeof(aBits));
    }
    ~UniqueSpawnGuard() { memcpy(Game()->fUniqueSpawn, aBits, sizeof(aBits)); }
};

}  // namespace

TEST_CASE("skills: forced magic items carry an affix and rares a rare name") {
    SKILLS_TEST_REQUIRE_WORLD();
    int nMagic = 0;
    int nRare = 0;
    for (const char * szCode : kBases) {
        for (int nSeed = 0; nSeed < kSeeds; nSeed++) {
            CAPTURE(szCode);
            CAPTURE(nSeed);
            UNIT * pItem = Roll(szCode, QUALITY_MAGIC, 40, nSeed);
            REQUIRE(pItem != nullptr);
            CHECK(D2Common::ITEMS::Items::ITEMSDataGetModType(pItem) == QUALITY_MAGIC);
            // A magic item has a prefix, a suffix or both (RollingItem).
            CHECK((D2Common::ITEMS::Items::GetMagicPrefix(pItem, 0) != 0 || D2Common::ITEMS::Items::GetMagicSuffix(pItem, 0) != 0));
            nMagic++;
            d2game_items::FreeItem(pItem);

            pItem = Roll(szCode, QUALITY_RARE, 60, nSeed);
            REQUIRE(pItem != nullptr);
            if (D2Common::ITEMS::Items::ITEMSDataGetModType(pItem) == QUALITY_RARE) {
                // A rare item is named by a rare prefix and suffix (RollRareAffixes) and carries at
                // least one affix.
                CHECK(D2Common::ITEMS::Items::GetRarePrefix(pItem) != 0);
                CHECK(D2Common::ITEMS::Items::GetRareSuffix(pItem) != 0);
                bool bAffix = false;
                for (int i = 0; i < 3; i++) {
                    bAffix = bAffix || D2Common::ITEMS::Items::GetMagicPrefix(pItem, i) != 0 || D2Common::ITEMS::Items::GetMagicSuffix(pItem, i) != 0;
                }
                CHECK(bAffix);
                nRare++;
            }
            d2game_items::FreeItem(pItem);
        }
    }
    CHECK(nMagic == (int)(sizeof(kBases) / sizeof(kBases[0])) * kSeeds);
    CHECK(nRare > nMagic / 2);
}

TEST_CASE("skills: forced set and unique items point at a row of their table") {
    SKILLS_TEST_REQUIRE_WORLD();
    UniqueSpawnGuard tUniques;
    int nSet = 0;
    int nUnique = 0;
    for (const char * szCode : kBases) {
        for (int nSeed = 0; nSeed < kSeeds; nSeed++) {
            CAPTURE(szCode);
            CAPTURE(nSeed);
            UNIT * pItem = Roll(szCode, QUALITY_SET, 85, nSeed);
            REQUIRE(pItem != nullptr);
            if (D2Common::ITEMS::Items::ITEMSDataGetModType(pItem) == QUALITY_SET) {
                CHECK(D2Common::ITEMS::Items::GetSetItemsLine(pItem) != nullptr);
                nSet++;
            }
            d2game_items::FreeItem(pItem);
            pItem = Roll(szCode, QUALITY_UNIQUE, 85, nSeed);
            REQUIRE(pItem != nullptr);
            if (D2Common::ITEMS::Items::ITEMSDataGetModType(pItem) == QUALITY_UNIQUE) {
                CHECK(D2Common::DATATBLS::ItemTbls::InvGetUniqueItemsTxtLine(D2Common::ITEMS::Items::GetItemDataFileIndex(pItem)) != nullptr);
                nUnique++;
            }
            d2game_items::FreeItem(pItem);
        }
    }
    // Gothic Plate has a set item and a unique (setitems.txt Sigon's Shelter, uniqueitems.txt
    // Rattlecage), as do the rings and amulets.
    CHECK(nSet > 0);
    CHECK(nUnique > 0);
}

TEST_CASE("skills: forced crude and superior items take their quality and a low-quality row") {
    SKILLS_TEST_REQUIRE_WORLD();
    for (const char * szCode : {"hax", "lsd", "cap", "gth", "sbw"}) {
        for (int nSeed = 0; nSeed < kSeeds; nSeed++) {
            CAPTURE(szCode);
            CAPTURE(nSeed);
            UNIT * pItem = Roll(szCode, QUALITY_LOW, 10, nSeed);
            REQUIRE(pItem != nullptr);
            CHECK(D2Common::ITEMS::Items::ITEMSDataGetModType(pItem) == QUALITY_LOW);
            // A low-quality item names its lowqualityitems.txt row (Crude, Cracked, Damaged, Low
            // Quality) in its file index (ApplyCrudeQuality).
            CHECK(D2Common::DATATBLS::ItemTbls::LowQualityItemsGetLine(D2Common::ITEMS::Items::GetItemDataFileIndex(pItem)) != nullptr);
            d2game_items::FreeItem(pItem);
            pItem = Roll(szCode, QUALITY_SUPERIOR, 30, nSeed);
            REQUIRE(pItem != nullptr);
            CHECK(D2Common::ITEMS::Items::ITEMSDataGetModType(pItem) == QUALITY_SUPERIOR);
            d2game_items::FreeItem(pItem);
        }
    }
}
