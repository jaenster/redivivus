// Redivivus' own code, not recovered from any Blizzard binary.
//
// Joining the shared game as a new character and as a saved one (player_fixture.h): the unit the
// engine makes, the save image it writes (the .d2s layout), and the round trip through the loader.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

using namespace D2GamePlayersTest;

namespace {

int32_t Stat(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return D2Common::Stats::StatsEx::GetUnitStat(pUnit, eStat, 0);
}

}  // namespace

TEST_CASE("d2game players: a new sorceress starts with the CharStats.txt base stats") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestSorc");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    CHECK(UnitGetType(pUnit) == UNIT_PLAYER);
    CHECK(UnitGetClass(pUnit) == 1);
    // CharStats.txt, Sorceress: str 10, dex 25, vit 10, int 35, hpadd 40 at level 1, mana 35, stamina 74.
    CHECK(Stat(pUnit, UNITSTAT_strength) == 10);
    CHECK(Stat(pUnit, UNITSTAT_dexterity) == 25);
    CHECK(Stat(pUnit, UNITSTAT_vitality) == 10);
    CHECK(Stat(pUnit, UNITSTAT_energy) == 35);
    CHECK(Stat(pUnit, UNITSTAT_level) == 1);
    CHECK(Stat(pUnit, UNITSTAT_experience) == 0);
    // Life, mana and stamina are fixed point with 8 fraction bits.
    CHECK(Stat(pUnit, UNITSTAT_maxhp) == 40 << 8);
    CHECK(Stat(pUnit, UNITSTAT_maxmana) == 35 << 8);
    CHECK(Stat(pUnit, UNITSTAT_maxstamina) == 74 << 8);
}

TEST_CASE("d2game players: the save image has the 1.14d .d2s header") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestSorcSave");
    REQUIRE(tPlayer.Ok());
    const std::vector<uint8_t> aSave = tPlayer.Save();
    REQUIRE(aSave.size() > 0x300);
    const uint8_t * p = aSave.data();
    // The .d2s v96 layout (1.10 to 1.14): magic, version 0x60, file size, checksum, name at 0x14,
    // status at 0x24, class at 0x28, level at 0x2b, then "Woo!" at 0x14f, "WS" at 0x279,
    // "w4" at 0x2ca, "gf" at 0x2fd.
    CHECK(ReadU32(p) == 0xaa55aa55);
    CHECK(ReadU32(p + 4) == 0x60);
    CHECK(ReadU32(p + 8) == aSave.size());
    CHECK(strcmp((const char *)p + 0x14, "TestSorcSave") == 0);
    CHECK((p[0x24] & 0x20) != 0);
    CHECK(p[0x28] == 1);
    CHECK(p[0x2b] == 1);
    CHECK(memcmp(p + 0x14f, "Woo!", 4) == 0);
    CHECK(memcmp(p + 0x279, "WS", 2) == 0);
    CHECK(memcmp(p + 0x2ca, "w4", 2) == 0);
    CHECK(memcmp(p + 0x2fd, "gf", 2) == 0);
    // The checksum: over the file with the checksum field zeroed, sum = rol(sum, 1) + byte.
    uint32_t nSum = 0;
    for (size_t i = 0; i < aSave.size(); i++) {
        const uint8_t b = (i >= 0xc && i < 0x10) ? 0 : p[i];
        nSum = ((nSum << 1) | (nSum >> 31)) + b;
    }
    CHECK(ReadU32(p + 0xc) == nSum);
}

// Freshly created starter items carry the "new since the last save" item flag (0x2000) in the first
// image; a load clears it. From the first load on, load and save are a fixed point.
TEST_CASE("d2game players: a saved character loads back and saves the same image") {
    ENGINE_TEST_REQUIRE_DATA();
    std::vector<uint8_t> aFirst;
    {
        TestPlayer tPlayer(4, "TestBarbRt");
        REQUIRE(tPlayer.Ok());
        aFirst = tPlayer.Save();
    }
    REQUIRE(!aFirst.empty());
    std::vector<uint8_t> aSecond;
    {
        TestPlayer tLoaded(aFirst.data(), (uint32_t)aFirst.size(), 4, "TestBarbRt");
        INFO("join result " << tLoaded.nJoinResult);
        REQUIRE(tLoaded.Ok());
        CHECK(UnitGetClass(tLoaded.pUnit) == 4);
        // CharStats.txt, Barbarian: str 30, dex 20, vit 25, int 10.
        CHECK(Stat(tLoaded.pUnit, UNITSTAT_strength) == 30);
        CHECK(Stat(tLoaded.pUnit, UNITSTAT_dexterity) == 20);
        CHECK(Stat(tLoaded.pUnit, UNITSTAT_vitality) == 25);
        CHECK(Stat(tLoaded.pUnit, UNITSTAT_energy) == 10);
        aSecond = tLoaded.Save();
    }
    REQUIRE(aSecond.size() == aFirst.size());
    size_t nDiffering = 0;
    for (size_t i = 0; i < aFirst.size(); i++) {
        if (i >= 0xc && i < 0x10) {
            continue;  // the checksum
        }
        if (i >= 0x30 && i < 0x34) {
            continue;  // the save time
        }
        if (aFirst[i] != aSecond[i]) {
            nDiffering++;
            CHECK((aFirst[i] ^ aSecond[i]) == 0x20);
        }
    }
    CHECK(nDiffering > 0);
    TestPlayer tAgain(aSecond.data(), (uint32_t)aSecond.size(), 4, "TestBarbRt");
    REQUIRE(tAgain.Ok());
    std::vector<uint8_t> aThird = tAgain.Save();
    REQUIRE(aThird.size() == aSecond.size());
    for (size_t i = 0x30; i < 0x34; i++) {
        aThird[i] = aSecond[i];
    }
    for (size_t i = 0xc; i < 0x10; i++) {
        aThird[i] = aSecond[i];
    }
    CHECK(memcmp(aThird.data(), aSecond.data(), aSecond.size()) == 0);
}
