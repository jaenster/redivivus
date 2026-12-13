// Redivivus' own code, not recovered from any Blizzard binary.
//
// The NPC service paths around money: ProcessRepair (00578050) when the gold does not cover the whole
// repair (a partial repair worth the gold carried), a refused smith, a refused repair-all, a throwing
// stack refilled; CheckIfPlayerCanAffordCost (00576d90) taking the rest from the stash; and the
// never-shipped Pray (ExecutePray 00578ed0) with its four answers.
#include "Redivivus/Server/test/engine/d2game_items/npc_fixture.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include <string>
#include <vector>

using namespace d2game_items;

namespace player3_npc {

void Prepare(Hero & tHero, int32_t nGold, int32_t nBank = 0) {
    SetStat(tHero.pPlayer, UNITSTAT_level, 30);
    SetStat(tHero.pPlayer, UNITSTAT_strength, 200);
    SetStat(tHero.pPlayer, UNITSTAT_dexterity, 200);
    SetStat(tHero.pPlayer, UNITSTAT_gold, nGold);
    SetStat(tHero.pPlayer, UNITSTAT_goldbank, nBank);
}

// The result byte of the last 15-byte 0x2A transaction answer in the stream, -1 when none.
int TxnResult(const std::string & s) {
    std::vector<uint8_t> a(s.begin(), s.end());
    int nResult = -1;
    for (const std::vector<uint8_t> & p : D2GamePlayersTest::SplitPackets(a)) {
        if (p.size() == 15 && p[0] == 0x2a) {
            nResult = p[2];
        }
    }
    return nResult;
}

// Type 3 repair cost (CalcTransactionCost): repMult * ((max - dur) * cost / max) / 1024, at least 1.
int32_t RepairCost(const Npc & tNpc, const char * szCode, int32_t nMax, int32_t nDur) {
    int32_t n = tNpc.Txt()->repMult * ((nMax - nDur) * (int32_t)ItemsTxt(szCode)->dwCost / nMax) / 1024;
    return n < 1 ? 1 : n;
}

}  // namespace player3_npc

using namespace player3_npc;

// Gold short of the full price: per point = (cost << 10) / (max - dur), the item gains
// (gold << 10) / per point (capped at max) and all the gold carried is taken; answer 2.
TEST_CASE("player3: a repair the gold cannot cover repairs as many points as the gold buys") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "p3repair");
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pAxe = GiveItem(tHero.pPlayer, "gax", 0, 0, true);
    REQUIRE(pAxe != nullptr);
    const int32_t nMax = D2Common::Stats::StatsEx::GetMaxDurabilityFromUnit(pAxe);
    REQUIRE(nMax > 4);
    SetStat(pAxe, UNITSTAT_durability, 1);
    Npc tNpc(kCharsi);
    REQUIRE(tNpc.pNpc != nullptr);
    const int32_t nCost = RepairCost(tNpc, "gax", nMax, 1);
    REQUIRE(nCost >= 4);
    const int32_t nGold = nCost / 2;
    Prepare(tHero, nGold);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    tHero.TakePackets();
    CHECK(NPC::ProcessRepair(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pAxe), 0, 0) == 0);
    const uint32_t nPerPoint = ((uint32_t)nCost << 10) / (uint32_t)(nMax - 1);
    int32_t nExpected = 1 + (nGold << 10) / (int32_t)nPerPoint;
    if (nExpected > nMax) {
        nExpected = nMax;
    }
    CHECK(Stat(pAxe, UNITSTAT_durability) == nExpected);
    CHECK(Stat(pAxe, UNITSTAT_durability) < nMax);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 0);
    CHECK(TxnResult(tHero.TakePackets()) == 2);
    // No gold at all: nothing changes and the answer is 0xc.
    CHECK(NPC::ProcessRepair(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pAxe), 0, 0) == 0);
    CHECK(Stat(pAxe, UNITSTAT_durability) == nExpected);
    CHECK(TxnResult(tHero.TakePackets()) == 0xc);
    tNpc.Close(tHero.pPlayer);
}

// CheckIfPlayerCanAffordCost: gold first, the rest from the stash.
TEST_CASE("player3: a repair takes what the carried gold lacks from the stash") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "p3bank");
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pAxe = GiveItem(tHero.pPlayer, "gax", 0, 0, true);
    REQUIRE(pAxe != nullptr);
    const int32_t nMax = D2Common::Stats::StatsEx::GetMaxDurabilityFromUnit(pAxe);
    SetStat(pAxe, UNITSTAT_durability, 1);
    Npc tNpc(kCharsi);
    const int32_t nCost = RepairCost(tNpc, "gax", nMax, 1);
    REQUIRE(nCost > 3);
    Prepare(tHero, 3, 100000);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    CHECK(NPC::ProcessRepair(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pAxe), 0, 0) == 0);
    CHECK(Stat(pAxe, UNITSTAT_durability) == nMax);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 0);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_goldbank) == 100000 - (nCost - 3));
    tNpc.Close(tHero.pPlayer);
}

// Only the smiths (monstats 0x9a Charsi, 0xb2 Fara, 0xfd Hratli, 0x101 Halbu, 0x1ff Larzuk) repair:
// Akara answers 9 and returns 1; an item the player does not hold returns 3.
TEST_CASE("player3: repair is refused by a non-smith and for an item not held") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "p3norep");
    REQUIRE(tHero.pPlayer != nullptr);
    Prepare(tHero, 10000);
    D2UnitStrc * pAxe = GiveItem(tHero.pPlayer, "hax", 0, 0, true);
    REQUIRE(pAxe != nullptr);
    SetStat(pAxe, UNITSTAT_durability, 1);
    D2UnitStrc * pSword = WearItem(tHero.pPlayer, "ssd", BODYLOC_R_ARM);
    REQUIRE(pSword != nullptr);
    {
        Npc tNpc(kAkara);
        tNpc.Talk(tHero.pPlayer);
        tHero.TakePackets();
        CHECK(NPC::ProcessRepair(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pAxe), 0, 0) == 1);
        CHECK(TxnResult(tHero.TakePackets()) == 9);
        CHECK(Stat(pAxe, UNITSTAT_durability) == 1);
        tNpc.Close(tHero.pPlayer);
    }
    {
        Npc tNpc(kCharsi);
        tNpc.Talk(tHero.pPlayer);
        tNpc.Menu(tHero.pPlayer, 1);
        D2UnitStrc * pLoose = GroundItem("hax");
        REQUIRE(pLoose != nullptr);
        tHero.TakePackets();
        CHECK(NPC::ProcessRepair(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pLoose), 0, 0) == 3);
        CHECK(TxnResult(tHero.TakePackets()) == 9);
        FreeGround(pLoose);
        // A repair-all costing more than the player has answers 0xc and mends nothing.
        SetStat(pSword, UNITSTAT_durability, 1);
        SetStat(tHero.pPlayer, UNITSTAT_gold, 0);
        CHECK(NPC::ProcessRepair(Town().pGame, tHero.pPlayer, tNpc.Guid(), 0, 0, 0x80000000u) == 1);
        CHECK(TxnResult(tHero.TakePackets()) == 0xc);
        CHECK(Stat(pSword, UNITSTAT_durability) == 1);
        tNpc.Close(tHero.pPlayer);
    }
}

// A stackable throwing weapon short of its stack is repairable at full durability; RepairItem sets the
// quantity to items.txt maxstack and charges the type 3 price.
TEST_CASE("player3: a smith refills a throwing stack") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "p3knife");
    REQUIRE(tHero.pPlayer != nullptr);
    Prepare(tHero, 100000);
    D2UnitStrc * pKnives = GiveItem(tHero.pPlayer, "tkf", 0, 0, true);
    REQUIRE(pKnives != nullptr);
    const int32_t nMaxStack = CItems::GetMaxStack(pKnives);
    REQUIRE(nMaxStack > 2);
    SetStat(pKnives, UNITSTAT_quantity, 2);
    SetStat(pKnives, UNITSTAT_durability, D2Common::Stats::StatsEx::GetMaxDurabilityFromUnit(pKnives));
    Npc tNpc(kCharsi);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    tHero.TakePackets();
    CHECK(NPC::ProcessRepair(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pKnives), 0, 0) == 0);
    CHECK(Stat(pKnives, UNITSTAT_quantity) == nMaxStack);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) < 100000);
    CHECK(TxnResult(tHero.TakePackets()) == 2);
    tNpc.Close(tHero.pPlayer);
}

// ExecutePray: nothing missing answers 0xe; gold + stash below GetHealingCost (level * (hp lack +
// mana lack, each >> 8) >> 2) answers 0xc; otherwise the cost is paid, life comes back, answer 6.
TEST_CASE("player3: the unused pray service heals for level times the missing life and mana") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "p3pray");
    REQUIRE(tHero.pPlayer != nullptr);
    Prepare(tHero, 0);
    Npc tNpc(kAkara);
    tNpc.Talk(tHero.pPlayer);
    D2UnitStrc * p = tHero.pPlayer;
    // A player made without a join has no life yet: give it 100 points (stored << 8).
    SetStat(p, UNITSTAT_maxhp, 100 << 8);
    const int32_t nMaxLife = D2Common::Stats::StatsEx::GetMaxLifeFromUnit(p);
    REQUIRE(nMaxLife == 100 << 8);
    SetStat(p, UNITSTAT_hitpoints, nMaxLife);
    SetStat(p, UNITSTAT_mana, D2Common::Stats::StatsEx::GetMaxManaFromUnit(p));
    SetStat(p, UNITSTAT_stamina, D2Common::Stats::StatsEx::GetMaxStaminaFromUnit(p));
    tHero.TakePackets();
    NPC::ExecutePray(Town().pGame, p, tNpc.Guid());
    CHECK(TxnResult(tHero.TakePackets()) == 0xe);

    SetStat(p, UNITSTAT_hitpoints, nMaxLife - (20 << 8));
    const int32_t nCost = 30 * 20 >> 2;
    SetStat(p, UNITSTAT_gold, nCost - 1);
    NPC::ExecutePray(Town().pGame, p, tNpc.Guid());
    CHECK(TxnResult(tHero.TakePackets()) == 0xc);
    CHECK(Stat(p, UNITSTAT_gold) == nCost - 1);

    SetStat(p, UNITSTAT_gold, nCost + 10);
    NPC::ExecutePray(Town().pGame, p, tNpc.Guid());
    CHECK(TxnResult(tHero.TakePackets()) == 6);
    CHECK(Stat(p, UNITSTAT_gold) == 10);
    CHECK(Stat(p, UNITSTAT_hitpoints) == nMaxLife);
    // Not talking to that NPC: no answer at all.
    tNpc.Close(tHero.pPlayer);
    NPC::ExecutePray(Town().pGame, p, tNpc.Guid());
    CHECK(TxnResult(tHero.TakePackets()) == -1);
}
