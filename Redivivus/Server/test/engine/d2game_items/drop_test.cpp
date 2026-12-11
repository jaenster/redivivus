// Redivivus' own code, not recovered from any Blizzard binary.
//
// Item and gold creation on the ground and durability wear (D2Game Items/Drop): gold piles, the
// gold pack limit, the room's random armor/weapon/misc spawns, and ReduceDurability's odds.
// Expected values come from the decompiled branches (cited by name) and items.txt rows.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/DataTbls/LvlTbls.h"

#include <set>
#include <vector>

using namespace d2game_items;

namespace {

// Every gold item lying in the town room or a room next to it.
std::vector<D2UnitStrc *> GroundGold() {
    std::vector<D2UnitStrc *> tOut;
    const int32_t nGold = ClassIdOf("gld");
    D2RoomStrc ** ppRooms = nullptr;
    int nRooms = 0;
    D2Common::DUNGEON::Dungeon::DrlgRoomGetAdjacentRoomsList(Town().pRoom, &ppRooms, &nRooms);
    std::set<D2RoomStrc *> tRooms;
    tRooms.insert(Town().pRoom);
    for (int i = 0; i < nRooms; i++) {
        tRooms.insert(ppRooms[i]);
    }
    for (D2RoomStrc * pRoom : tRooms) {
        for (D2UnitStrc * pUnit = pRoom ? pRoom->pUnitList : nullptr; pUnit; pUnit = pUnit->pRoomNext) {
            if (UnitGetType(pUnit) == UNIT_ITEM && pUnit->nClassId == nGold) {
                tOut.push_back(pUnit);
            }
        }
    }
    return tOut;
}

// The gold piles that appeared since the snapshot.
std::vector<D2UnitStrc *> NewGold(const std::vector<D2UnitStrc *> & tBefore) {
    std::set<D2UnitStrc *> tOld(tBefore.begin(), tBefore.end());
    std::vector<D2UnitStrc *> tOut;
    for (D2UnitStrc * p : GroundGold()) {
        if (!tOld.count(p)) {
            tOut.push_back(p);
        }
    }
    return tOut;
}

const D2ItemsTxt * ItemsTxtOf(D2UnitStrc * pItem) {
    return D2Common::DATATBLS::ItemTbls::ItemsGetLine((uint32_t)pItem->nClassId);
}

// The room spawners roll on the room's seed; the case puts it back afterwards.
struct RoomSeedGuard {
    D2SeedStrc tSaved;
    RoomSeedGuard() : tSaved(Town().pRoom->sSeed) {}
    ~RoomSeedGuard() { Town().pRoom->sSeed = tSaved; }
};

}  // namespace

TEST_CASE("d2game items: gold piles hold exactly the amount spawned") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    for (uint32_t nAmount : {1u, 77u, 5000u, 123456u}) {
        INFO(nAmount);
        D2UnitStrc * apPiles[32] = {};
        int nCount = 0;
        Drop::SpawnGoldPiles(Town().pGame, tHero.pPlayer, nAmount, apPiles, &nCount, 32);
        // One pile per 2000000000 gold (SpawnGoldPiles' pile cap).
        REQUIRE(nCount == 1);
        CHECK(apPiles[0]->nClassId == ClassIdOf("gld"));
        CHECK(ModeOf(apPiles[0]) == eD2ItemAnimMode_ns::Ground);
        CHECK((uint32_t)Stat(apPiles[0], UNITSTAT_gold) == nAmount);
        FreeGround(apPiles[0]);
    }
    // No gold, no pile.
    D2UnitStrc * apPiles[32] = {};
    int nCount = 7;
    Drop::SpawnGoldPiles(Town().pGame, tHero.pPlayer, 0, apPiles, &nCount, 32);
    CHECK(nCount == 0);
}

TEST_CASE("d2game items: gold given past the pack limit drops the excess beside the player") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    SetStat(tHero.pPlayer, UNITSTAT_level, 2);  // limit 2 x 10000
    SetStat(tHero.pPlayer, UNITSTAT_gold, 15000);
    std::vector<D2UnitStrc *> tBefore = GroundGold();
    // Within the limit: all of it goes into the pack, nothing drops.
    Drop::GiveGoldOrDrop(Town().pGame, tHero.pPlayer, 3000);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 18000);
    CHECK(NewGold(tBefore).empty());
    // Past it: the pack fills to 20000 and the 1500 over lies on the ground.
    Drop::GiveGoldOrDrop(Town().pGame, tHero.pPlayer, 3500);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 20000);
    std::vector<D2UnitStrc *> tNew = NewGold(tBefore);
    int nDropped = 0;
    for (D2UnitStrc * p : tNew) {
        nDropped += Stat(p, UNITSTAT_gold);
    }
    CHECK(nDropped == 1500);
    // At the limit: the whole amount drops.
    Drop::GiveGoldOrDrop(Town().pGame, tHero.pPlayer, 400);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 20000);
    tNew = NewGold(tBefore);
    nDropped = 0;
    for (D2UnitStrc * p : tNew) {
        nDropped += Stat(p, UNITSTAT_gold);
    }
    CHECK(nDropped == 1900);
    for (D2UnitStrc * p : tNew) {
        FreeGround(p);
    }
}

TEST_CASE("d2game items: the room spawners make ground items of the asked category") {
    ITEMS_TEST_REQUIRE_TOWN();
    RoomSeedGuard tGuard;
    Where & w = Town();
    // Item type filter -1 takes any type (sIsItemClassEligible); a type with no candidate would make
    // the roll read an unfilled slot, so the cases only use -1 and types items.txt has at level 1.
    const int32_t nTownLevel = D2Common::DATATBLS::LvlTbls::LevelsGetMonLvlForDifficulty(LEVEL_RogueEncampment, w.pGame->nDifficulty, w.pGame->bExpansion);
    const int32_t nItemLevel = nTownLevel > 1 ? nTownLevel - 1 : 1;
    for (int i = 0; i < 20; i++) {
        POINT tAt = {w.nX + 2, w.nY + 2};
        D2UnitStrc * pArmor = Drop::SpawnArmorItem(w.pGame, w.pRoom, &tAt, -1, 0, nullptr);
        D2UnitStrc * pWeapon = Drop::SpawnWeaponItem(w.pGame, w.pRoom, &tAt, -1, 0, nullptr);
        D2UnitStrc * pMisc = Drop::SpawnMiscItem(w.pGame, w.pRoom, &tAt, -1, 0, nullptr);
        REQUIRE(pArmor != nullptr);
        REQUIRE(pWeapon != nullptr);
        CHECK(CItems::ITEMSIsA(pArmor, ITEMTYPE_AnyArmor));
        CHECK(CItems::ITEMSIsA(pWeapon, ITEMTYPE_Weapon));
        CHECK(ModeOf(pArmor) == eD2ItemAnimMode_ns::Ground);
        CHECK(ModeOf(pWeapon) == eD2ItemAnimMode_ns::Ground);
        // The base item's items.txt level is within the room's item level.
        CHECK(ItemsTxtOf(pArmor)->nLevel <= nItemLevel);
        CHECK(ItemsTxtOf(pWeapon)->nLevel <= nItemLevel);
        CHECK(ItemsTxtOf(pArmor)->bSpawnable);
        CHECK(ItemsTxtOf(pWeapon)->bSpawnable);
        if (pMisc) {
            CHECK_FALSE(CItems::ITEMSIsA(pMisc, ITEMTYPE_AnyArmor));
            CHECK_FALSE(CItems::ITEMSIsA(pMisc, ITEMTYPE_Weapon));
            FreeGround(pMisc);
        }
        FreeGround(pArmor);
        FreeGround(pWeapon);
    }
}

TEST_CASE("d2game items: wear takes one durability point at the item kind's odds") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    // The roll uses the player's own seed, which a bare CreateUnit leaves at zero (always rolling 0);
    // a joined character has one seeded, so the case seeds it.
    D2Common::Seed::SetSeed(&tHero.pPlayer->sSeed, 0x2f6b1a93u, 666);
    // ReduceDurability rolls seed % 100 against 10 for armor and throwing weapons, 4 for other
    // weapons. Over 2000 tries: armor mean 200 (sd 13), sword mean 80 (sd 9).
    struct Kind {
        const char * szCode;
        int nMin;
        int nMax;
    };
    const Kind kKinds[] = {{"qui", 140, 260}, {"lsd", 45, 125}};
    for (const Kind & k : kKinds) {
        INFO(k.szCode);
        D2UnitStrc * pItem = NewItem(k.szCode);
        REQUIRE(pItem != nullptr);
        const int nMax = D2Common::Stats::StatsEx::GetMaxDurabilityFromUnit(pItem);
        REQUIRE(nMax > 2);
        int nLost = 0;
        for (int i = 0; i < 2000; i++) {
            SetStat(pItem, UNITSTAT_durability, nMax);
            Drop::ReduceDurability(Town().pGame, tHero.pPlayer, pItem);
            const int nNow = Stat(pItem, UNITSTAT_durability);
            CHECK((nNow == nMax || nNow == nMax - 1));
            nLost += nNow == nMax - 1;
        }
        CHECK(nLost >= k.nMin);
        CHECK(nLost <= k.nMax);
        FreeItem(pItem);
    }
    // An item without durability (a ring) is never touched.
    D2UnitStrc * pRing = NewItem("rin");
    REQUIRE(pRing != nullptr);
    for (int i = 0; i < 200; i++) {
        Drop::ReduceDurability(Town().pGame, tHero.pPlayer, pRing);
    }
    CHECK(Stat(pRing, UNITSTAT_durability) == 0);
    FreeItem(pRing);
}
