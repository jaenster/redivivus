// Redivivus' own code, not recovered from any Blizzard binary.
//
// The monster item-effect casts of AiTailB.cpp (MonsterCastItemEffectSkill mac 0025c8xx, by the skill's
// ItemTarget: self, a random walk point, a corpse, the killer; SkillCastOnTargetUnit, CastItemEffectSkill)
// and the trap retaliation of ObjEval.cpp (CalcCounterAttackDamage mac 001ee3f3).
#include "Redivivus/Server/test/engine/d2game_ai4/ai4_world.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/Path/DynamicPath.h"

#include <utility>
#include <vector>

using namespace d2game_ai4;

namespace {

namespace AI = D2Game::Monster::AI;

constexpr int kZombie = 5;
constexpr int kFallen = 19;

// skills.txt: Attack 0 and Jab 10 (no ItemEffect), Fire Bolt 36 (ItemEffect 1, no ItemTarget),
// Enchant 52 (ItemTarget 1 self), Teleport 54 (2 a walk point), Corpse Explosion 74 (3 a corpse),
// Bone Spirit 93 (4 the killer).
constexpr int kAttack = 0;
constexpr int kJab = 10;
constexpr int kFireBolt = 36;
constexpr int kEnchant = 52;
constexpr int kTeleport = 54;
constexpr int kCorpseExplosion = 74;
constexpr int kBoneSpirit = 93;

struct Out {
    eD2UnitType eType = (eD2UnitType)0x55;
    int nGuid = 0x55;
    uint32_t nX = 0x55;
    uint32_t nY = 0x55;
};

int32_t Cast(::SGAMEDATA * pGame, D2UnitStrc * pMon, int nSkill, D2UnitStrc * pTarget, Out & t) {
    return AI::MonsterCastItemEffectSkill(pGame, pMon, (eD2Skills)nSkill, 1, pTarget, 0, 0, &t.eType, &t.nGuid, &t.nX, &t.nY, 0);
}

uint32_t Sp1X(D2UnitStrc * p) {
    return D2Common::PATH::DynamicPath::GetXSP1(p->pPath.pDynamicPath);
}
uint32_t Sp1Y(D2UnitStrc * p) {
    return D2Common::PATH::DynamicPath::GetYSP1(p->pPath.pDynamicPath);
}

}  // namespace

TEST_CASE("ai4 tail: an item-effect cast needs an ItemEffect skill and puts the target and flag back") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4tal1");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    D2UnitStrc * pMon = f.Spawn(kZombie, 4, 0, 0x4701);
    REQUIRE(pMon != nullptr);
    Out t;
    // Attack and a skill without ItemEffect return 0 before touching anything.
    CHECK(Cast(pGame, pMon, kAttack, f.Player(), t) == 0);
    CHECK(Cast(pGame, pMon, kJab, f.Player(), t) == 0);
    CHECK(t.nGuid == 0x55);
    // Fire Bolt has no ItemTarget: the out values are NUM_UNITTYPE / -1 / 0, 0 and the missile spawns.
    // With no old target the SP1 the cast set is put back to what it was, and the SKSRVDOFUNC bit too.
    const uint32_t nX = Sp1X(pMon);
    const uint32_t nY = Sp1Y(pMon);
    pMon->eUnitFlags &= ~UNITFLAG_SKSRVDOFUNC;
    CHECK(Cast(pGame, pMon, kFireBolt, f.Player(), t) != 0);
    CHECK(t.eType == NUM_UNITTYPE);
    CHECK(t.nGuid == -1);
    CHECK(t.nX == 0);
    CHECK(t.nY == 0);
    CHECK((pMon->eUnitFlags & UNITFLAG_SKSRVDOFUNC) == 0);
    pMon->eUnitFlags |= UNITFLAG_SKSRVDOFUNC;
    CHECK(Cast(pGame, pMon, kFireBolt, nullptr, t) != 0);
    CHECK((pMon->eUnitFlags & UNITFLAG_SKSRVDOFUNC) != 0);
    CHECK(Sp1X(pMon) == nX);
    CHECK(Sp1Y(pMon) == nY);
    // Enchant (ItemTarget 1) targets the caster itself.
    CHECK(Cast(pGame, pMon, kEnchant, f.Player(), t) != 0);
    CHECK(t.eType == UNIT_MONSTER);
    CHECK(t.nGuid == (int)UnitGetId(pMon));
    f.Free(pMon);
}

TEST_CASE("ai4 tail: the walk-point cast picks a free spot within 20 from the seed's rolls") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4tal2");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    D2UnitStrc * pMon = f.Spawn(kZombie, 3, 2, 0x4702);
    REQUIRE(pMon != nullptr);
    for (uint32_t nSeed = 1; nSeed <= 8; nSeed++) {
        CAPTURE(nSeed);
        // The Teleport cast below moves the zombie: its spot is read each round.
        const POINT tAt = Coords(pMon);
        SetSeed(pMon, nSeed);
        // FindRandomWalkPoint (mac 0025c5e8): up to 10 tries of x + roll % 40 - 20, y + roll % 40 - 20;
        // the first free one goes to SP1.
        D2SeedStrc s = pMon->sSeed;
        std::vector<std::pair<int, int>> aTries;
        for (int i = 0; i < 10; i++) {
            s = Step(s);
            const int nX = tAt.x + (int)((uint32_t)s.nSeedLow % 40) - 20;
            s = Step(s);
            const int nY = tAt.y + (int)((uint32_t)s.nSeedLow % 40) - 20;
            aTries.push_back(std::make_pair(nX, nY));
        }
        REQUIRE(AI::FindRandomWalkPoint(pGame, pMon, (eD2Skills)kTeleport, 1));
        const std::pair<int, int> tGot((int)Sp1X(pMon), (int)Sp1Y(pMon));
        bool bOne = false;
        for (const auto & p : aTries) {
            bOne = bOne || p == tGot;
        }
        CHECK(bOne);
        // Through the Teleport cast (ItemTarget 2) the same pick comes out in pOutX / pOutY.
        SetSeed(pMon, nSeed);
        Out t;
        Cast(pGame, pMon, kTeleport, nullptr, t);
        CHECK((int)t.nX == tGot.first);
        CHECK((int)t.nY == tGot.second);
    }
    f.Free(pMon);
}

TEST_CASE("ai4 tail: the corpse cast targets a corpse in range and gives up without one") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4tal3");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    D2UnitStrc * pMon = f.Spawn(kZombie, -4, 0, 0x4703);
    REQUIRE(pMon != nullptr);
    Out t;
    // No corpse about: FindAndTargetCorpse fails and the cast returns 0 (the out values reset).
    CHECK(Cast(pGame, pMon, kCorpseExplosion, nullptr, t) == 0);
    CHECK(t.eType == NUM_UNITTYPE);
    CHECK(t.nGuid == -1);
    D2UnitStrc * pCorpse = Corpse(f, kFallen, -3, 2, 0x4704);
    REQUIRE(pCorpse != nullptr);
    eD2UnitType eType = NUM_UNITTYPE;
    int nGuid = -1;
    if (AI::FindAndTargetCorpse(pGame, pMon, kCorpseExplosion, 1, &eType, &nGuid)) {
        CHECK(eType == UNIT_MONSTER);
        CHECK(nGuid == (int)UnitGetId(pCorpse));
    } else {
        FAIL_CHECK("no corpse found");
    }
    f.Free(pCorpse);
    f.Free(pMon);
}

TEST_CASE("ai4 tail: the killer cast keeps a target the caster has") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4tal4");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    D2UnitStrc * pMon = f.Spawn(kZombie, 4, -2, 0x4705);
    REQUIRE(pMon != nullptr);
    // AcquireKillerAsTarget (mac 0025c7c7) only looks for the killer when there is no target: with
    // the player set as the target it returns 1 and writes nothing.
    D2Common::Units::SetTargetUnitForDynamicUnit(pMon, f.Player());
    eD2UnitType eType = (eD2UnitType)0x55;
    int nGuid = 0x55;
    CHECK(AI::AcquireKillerAsTarget(pGame, pMon, 0, 0, &eType, &nGuid) == 1);
    CHECK(eType == (eD2UnitType)0x55);
    CHECK(nGuid == 0x55);
    // Through Bone Spirit (ItemTarget 4) with the player as pUnit2 the out values stay NUM_UNITTYPE.
    Out t;
    CHECK(Cast(pGame, pMon, kBoneSpirit, f.Player(), t) != 0);
    CHECK(t.eType == NUM_UNITTYPE);
    CHECK(t.nGuid == -1);
    f.Free(pMon);
}

TEST_CASE("ai4 tail: casting on a unit or a point refuses an uninterruptable caster") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4tal5");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kZombie, 5, 1, 0x4706);
    REQUIRE(pMon != nullptr);
    const POINT tPl = Coords(f.Player());
    // SkillCastOnTargetUnit (mac 0025caf0) and CastItemEffectSkill (mac 0025cc00): 1 when the cast
    // spawned something, 0 for no unit, no ItemEffect, or STATE_uninterruptable.
    CHECK(AI::SkillCastOnTargetUnit(pMon, (eD2Skills)kFireBolt, 1, f.Player(), 0) == 1);
    CHECK(AI::SkillCastOnTargetUnit(pMon, (eD2Skills)kJab, 1, f.Player(), 0) == 0);
    CHECK(AI::SkillCastOnTargetUnit(pMon, (eD2Skills)kFireBolt, 1, nullptr, 0) == 0);
    CHECK(AI::SkillCastOnTargetUnit(nullptr, (eD2Skills)kFireBolt, 1, f.Player(), 0) == 0);
    CHECK(AI::CastItemEffectSkill(pMon, (eD2Skills)kFireBolt, 1, (uint32_t)tPl.x, (uint32_t)tPl.y, 0) == 1);
    CHECK(AI::CastItemEffectSkill(pMon, (eD2Skills)kTeleport, 1, (uint32_t)tPl.x, (uint32_t)tPl.y, 0) == 1);
    CHECK(AI::CastItemEffectSkill(pMon, (eD2Skills)kJab, 1, (uint32_t)tPl.x, (uint32_t)tPl.y, 0) == 0);
    CHECK(AI::CastItemEffectSkill(nullptr, (eD2Skills)kFireBolt, 1, 0, 0, 0) == 0);
    D2Common::DATATBLS::ItemStats::SetState(pMon, STATE_uninterruptable, 1);
    CHECK(AI::SkillCastOnTargetUnit(pMon, (eD2Skills)kFireBolt, 1, f.Player(), 0) == 0);
    CHECK(AI::CastItemEffectSkill(pMon, (eD2Skills)kFireBolt, 1, (uint32_t)tPl.x, (uint32_t)tPl.y, 0) == 0);
    D2Common::DATATBLS::ItemStats::SetState(pMon, STATE_uninterruptable, 0);
    f.Free(pMon);
}

TEST_CASE("ai4 tail: a trap's retaliation hits for a share of the victim's life by element") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4tal6");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    // objects.txt 61 Invisible object (Damage 100, no collision, so TestCollisionBetweenInteractingUnits
    // with 0x804 finds nothing between it and the victim): the "trap" whose seed and Damage column
    // CalcCounterAttackDamage reads.
    const POINT tPl = Coords(f.Player());
    D2UnitStrc * pTrap = nullptr;
    for (int dx = 2; dx <= 4 && !pTrap; dx++) {
        ROOM * pRoom = D2Common::Collision::DungeonFindRoomGame(f.Room(), tPl.x + dx, tPl.y);
        if (pRoom) {
            pTrap = D2Game::UNIT::SUnit::CreateUnit(UNIT_OBJECT, 61, tPl.x + dx, tPl.y, pGame, pRoom, 1, 0, 0);
        }
    }
    REQUIRE(pTrap != nullptr);
    // A victim of 40000 life (256ths): min = life >> 5 = 1250, max = life >> 3 = 5000; the roll is
    // RandomRandomNumberSelector(max - min + 0x100) + min, times Damage / 100. The hit chance is at
    // least 0x41 percent.
    // The victim is the player: DamageApplyDamageToUnit drops a hit the attacker could not make
    // (CheckIfCanAttackTarget), and a trap object attacks players.
    D2UnitStrc * pVictim = f.Player();
    const int32_t nLife = 40000;
    const int32_t nMin = nLife >> 5;
    const int32_t nMax = (nLife >> 3) + 0xff;
    int nHits = 0;
    for (int nType = 0; nType <= 3; nType++) {
        for (uint32_t nSeed = 1; nSeed <= 10; nSeed++) {
            CAPTURE(nType);
            CAPTURE(nSeed);
            D2Common::Stats::StatsEx::SetUnitStat(pVictim, UNITSTAT_maxhp, nLife, 0);
            D2Common::Stats::StatsEx::SetUnitStat(pVictim, UNITSTAT_hitpoints, nLife, 0);
            D2Common::Seed::InitSeedParam666(&pTrap->sSeed, (int32_t)nSeed);
            AI::CalcCounterAttackDamage(pGame, pTrap, pVictim, nType);
            const int32_t nLoss = nLife - Stat(pVictim, UNITSTAT_hitpoints);
            CHECK(nLoss >= 0);
            CHECK(nLoss <= nMax);
            if (nLoss > 0) {
                nHits++;
                // Physical damage against no damage reduction lands whole.
                if (nType == 0) {
                    CHECK(nLoss >= nMin);
                }
            }
            if (UnitIsDead(pVictim)) {
                break;
            }
        }
    }
    CHECK(nHits > 0);
    MakeSturdy(f.Player());
}
