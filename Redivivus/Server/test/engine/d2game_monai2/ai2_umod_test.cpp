// Redivivus' own code, not recovered from any Blizzard binary.
//
// The unique-modifier spawn and the MonUMod event handlers of Monster/Monsters (SpawnWithUniqueModifiers,
// GetChampionUMod, DeathPoisonCloud, HandleMinionDeath, SelfResurrect, StealPotionFromBelt), each
// called on a monster beside a player in the Cold Plains and checked against its decompilation.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Game/Monster/Monsters.h"
#include "Source/D2Game/Unit/SUnitDmg.h"
#include "Source/D2Headers/D2UnitAccess.h"

// Defined in Monster/Monsters.cpp without a header declaration.
namespace D2Game::Monsters {
int32_t __fastcall GetChampionUMod(D2UnitStrc * pUnit);
}

using namespace d2game_monai2;
using d2game_units::UnitScope;
using d2game_units::UnitsOfType;

namespace {

// monstats.txt row 0, skeleton1.
constexpr int kSkeleton = 0;

int MissilesOf(D2UnitStrc * pOwner, int nMissile) {
    int n = 0;
    for (D2UnitStrc * p : UnitsOfType(UNIT_MISSILE)) {
        if (p->eOwnerType == UNIT_MONSTER && p->nOwnerGUID == pOwner->nUnitGUID && p->nClassId == nMissile) {
            n++;
        }
    }
    return n;
}

D2UnitStrc * Umod(Field & f, int nClass, const uint8_t (&aList)[9]) {
    const POINT t = Coords(f.Player());
    uint8_t aCopy[9];
    memcpy(aCopy, aList, sizeof(aCopy));
    // The re-activation of a stored monster passes the GUID it had; a new one comes from the game's
    // monster GUID counter, as CreateUnit takes it.
    const int32_t nGuid = (int32_t)D2Game::UNIT::SUnit::IncrementUnitGUIDCounter(f.Game(), UNIT_MONSTER);
    return D2Game::Monsters::SpawnWithUniqueModifiers(f.Game(), f.Room(), t.x + 4, t.y, nClass, nGuid, aCopy);
}

// The game's seed step (the D2 LCG: low * 0x6AC690C5 + high), on a copy.
uint32_t NextRoll(D2SeedStrc tSeed) {
    const uint64_t n = (uint64_t)(uint32_t)tSeed.nSeedLow * 0x6ac690c5u + (uint64_t)(uint32_t)tSeed.nSeedHigh;
    return (uint32_t)n;
}

int BeltCount(D2UnitStrc * pPlayer) {
    int n = 0;
    for (int i = 0; i < 16; i++) {
        n += D2Common::INVENTORY::Inventory::GetItemInBeltSlot(pPlayer->pInventory, i) ? 1 : 0;
    }
    return n;
}

// Ground items (in a room, not owned by an inventory) of an item class.
int GroundItems(int nClass) {
    int n = 0;
    for (D2UnitStrc * p : UnitsOfType(UNIT_ITEM)) {
        if (p->nClassId == nClass && D2Common::Units::UnitGetRoom(p) != nullptr) {
            n++;
        }
    }
    return n;
}

}  // namespace

TEST_CASE("ai2 umod: a monster spawned with unique modifiers keeps the list and is flagged 0x10") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2umod1");
    REQUIRE(f.Ok());
    d2game_units::ResetSeed(0x2a01);
    // MonUMod.txt: 5 strong, 6 fast, 8 resist.
    const uint8_t aList[9] = {5, 6, 8, 0, 0, 0, 0, 0, 0};
    D2UnitStrc * pMon = Umod(f, kSkeleton, aList);
    REQUIRE(pMon != nullptr);
    // SpawnWithUniqueModifiers (0x005a46e0): the nine ids copied into MonUModList, 0x10 ORed into
    // eMonsterType.
    D2UnitDataMonsterStrc * pData = pMon->pUnitData.pUnitDataMonster;
    for (int i = 0; i < 9; i++) {
        CAPTURE(i);
        CHECK(V(pData->MonUModList[i]) == aList[i]);
    }
    CHECK((V(pData->eMonsterType) & 0x10) != 0);
    CHECK(V(pMon->nClassId) == kSkeleton);
    CHECK(Mode(pMon) == eD2MonsterAnimMode_ns::Neutral);
}

TEST_CASE("ai2 umod: the champion modifier is the first champion row of the list, only for a champion") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2umod2");
    REQUIRE(f.Ok());
    d2game_units::ResetSeed(0x2a02);
    // MonUMod.txt champion column: 16 champion, 36 ghostly, 37 fanatic, 38 possessed, 39 berserk.
    const uint8_t aChamp[9] = {5, 37, 16, 0, 0, 0, 0, 0, 0};
    D2UnitStrc * pMon = Umod(f, kSkeleton, aChamp);
    REQUIRE(pMon != nullptr);
    // GetChampionUMod (0x005a0280): 0 unless MONTYPE_CHAMPION (4) is set.
    pMon->pUnitData.pUnitDataMonster->eMonsterType &= ~MONTYPE_CHAMPION;
    CHECK(D2Game::Monsters::GetChampionUMod(pMon) == 0);
    pMon->pUnitData.pUnitDataMonster->eMonsterType |= MONTYPE_CHAMPION;
    // The first slot whose MonUMod.txt row has champion set: 37 (5 is not one).
    CHECK(D2Game::Monsters::GetChampionUMod(pMon) == 37);
    // The scan stops at the first empty slot: none after it counts.
    const uint8_t aPlain[9] = {5, 6, 0, 39, 0, 0, 0, 0, 0};
    D2UnitStrc * pOther = Umod(f, kSkeleton, aPlain);
    REQUIRE(pOther != nullptr);
    pOther->pUnitData.pUnitDataMonster->eMonsterType |= MONTYPE_CHAMPION;
    CHECK(D2Game::Monsters::GetChampionUMod(pOther) == 0);
    // A player is no monster.
    CHECK(D2Game::Monsters::GetChampionUMod(f.Player()) == 0);
}

TEST_CASE("ai2 umod: the poison death leaves one corpse poison cloud") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2umod3");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kSkeleton, 4, 0, 0x2a03);
    REQUIRE(pMon != nullptr);
    // DeathPoisonCloud (0x005a2c20): one MISSILE_Corpsepoisoncloud at the unit, its level the
    // unit's.
    CHECK(MissilesOf(pMon, MISSILE_Corpsepoisoncloud) == 0);
    D2Game::Monsters::DeathPoisonCloud(f.Game(), pMon, 10, 1);
    CHECK(MissilesOf(pMon, MISSILE_Corpsepoisoncloud) == 1);
}

TEST_CASE("ai2 umod: the kill-self handler kills a free monster, waits while it is uninterruptable") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2umod4");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kSkeleton, 4, 0, 0x2a04);
    REQUIRE(pMon != nullptr);
    // HandleMinionDeath (0x005a3aa0): STATE_uninterruptable defers it three frames (an event), the
    // monster lives on.
    D2Common::DATATBLS::ItemStats::SetState(pMon, STATE_uninterruptable, 1);
    D2Game::Monsters::HandleMinionDeath(f.Game(), pMon, 0, 0);
    CHECK(!UnitIsDead(pMon));
    D2Common::DATATBLS::ItemStats::SetState(pMon, STATE_uninterruptable, 0);
    // Without the state and without a player owner: a Death mode change.
    D2Game::Monsters::HandleMinionDeath(f.Game(), pMon, 0, 0);
    CHECK(Mode(pMon) == eD2MonsterAnimMode_ns::Death);
    CHECK(UnitIsDead(pMon));
    // A dead one is left alone.
    D2Game::Monsters::HandleMinionDeath(f.Game(), pMon, 0, 0);
    CHECK(Mode(pMon) == eD2MonsterAnimMode_ns::Death);
}

TEST_CASE("ai2 umod: a slain monster with the after-death modifier rises at most twice") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2umod5");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kSkeleton, 5, 0, 0x2a05);
    REQUIRE(pMon != nullptr);
    const uint32_t nGuid = pMon->nUnitGUID;
    // SelfResurrect (0x005a3910): nothing for a living monster.
    D2Game::Monsters::SelfResurrect(f.Game(), pMon, 0, 0);
    CHECK(D2Game::Ai::AiGeneral::GetAiArgument(pMon, 1) == 0);
    D2Game::UNIT::SUnitDmg::KillMonster(f.Game(), pMon, nullptr, 1);
    for (int i = 0; i < 40 && FindMonster(nGuid) && Mode(FindMonster(nGuid)) != eD2MonsterAnimMode_ns::Dead; i++) {
        f.Run(1);
    }
    pMon = FindMonster(nGuid);
    REQUIRE(pMon != nullptr);
    REQUIRE(Mode(pMon) == eD2MonsterAnimMode_ns::Dead);
    // A dead, consumable, neutral-aligned corpse on a free tile casts SKILL_SelfResurrect and counts
    // the rise in AI argument 1.
    D2Game::Monsters::SelfResurrect(f.Game(), pMon, 0, 0);
    CHECK(D2Game::Ai::AiGeneral::GetAiArgument(pMon, 1) == 1);
    // Two rises are the limit: argument 1 at 2 stops it.
    D2Game::Ai::AiGeneral::SetAiArgument(pMon, 1, 2);
    D2Game::Monsters::SelfResurrect(f.Game(), pMon, 0, 0);
    CHECK(D2Game::Ai::AiGeneral::GetAiArgument(pMon, 1) == 2);
}

TEST_CASE("ai2 umod: the thief steals a belt potion of its target and drops a copy") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "ai2umod6");
    REQUIRE(f.Ok());
    // charstats.txt Amazon: item hp1, count 4, no location (the belt).
    const int nHp1 = f.Player()->pInventory ? D2Common::INVENTORY::Inventory::GetItemInBeltSlot(f.Player()->pInventory, 0)->nClassId : -1;
    REQUIRE(BeltCount(f.Player()) == 4);
    D2UnitStrc * pMon = f.Spawn(kSkeleton, 2, 0, 0x2a06);
    REQUIRE(pMon != nullptr);
    // StealPotionFromBelt (0x005a30e0): nothing without the trigger.
    D2Game::Monsters::StealPotionFromBelt(f.Game(), pMon, 0, 0);
    CHECK(BeltCount(f.Player()) == 4);
    // Nothing without a player target.
    D2Game::Monsters::StealPotionFromBelt(f.Game(), pMon, 0, 1);
    CHECK(BeltCount(f.Player()) == 4);
    D2Game::Monster::AI::ChangeModeAndTargetUnit(f.Game(), pMon, eD2MonsterAnimMode_ns::Attack1, f.Player());
    REQUIRE(D2Game::UNIT::SUnit::GetTargetEx(f.Game(), pMon) == f.Player());
    // Each trigger first rolls the monster's seed: below 30 of 100 it steals nothing; otherwise the
    // first filled slot leaves the belt and a copy lands beside the player.
    int nStolen = 0;
    for (int nTry = 0; nTry < 12 && BeltCount(f.Player()) > 0; nTry++) {
        CAPTURE(nTry);
        const int nBelt = BeltCount(f.Player());
        const int nGround = GroundItems(nHp1);
        const bool bSteals = NextRoll(pMon->sSeed) % 100 >= 30;
        D2Game::Monsters::StealPotionFromBelt(f.Game(), pMon, 0, 1);
        const int nTaken = nBelt - BeltCount(f.Player());
        CHECK(nTaken == (bSteals ? 1 : 0));
        CHECK(GroundItems(nHp1) - nGround == nTaken);
        nStolen += nTaken;
    }
    CHECK(nStolen == 4);
    CHECK(BeltCount(f.Player()) == 0);
}
