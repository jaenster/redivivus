// Redivivus' own code, not recovered from any Blizzard binary.
//
// Monster AI (D2Game Monster/Ai, Monster/MonsterMode, Unit/SUnitDmg and the skills and missiles the
// AI starts): each monster's think function, from the AI table GetAiFuncFromTable resolves for its
// monstats.txt AI column, run against a good-aligned target beside it, with the timers ticked
// between thinks as ServerGameLoop does.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"

#include "Source/D2Client/Unit/Monster.h"
#include "Source/D2Game/Ai/AiGeneral.inline.h"
#include "Source/D2Game/Monster/Ai/AI.h"
#include "Source/D2Game/Monster/MonsterRegion.inline.h"

using namespace d2game_units;

namespace {

// prisondoor, catapult2, catapultspotter2: their spawn reads the quest record (QUESTS.cpp 0x7c5).
// bladecreeper (413), invisopet (414): player summons whose AI reads the owner's attack rate,
// which halts for a non-player owner (Units.cpp GetAttackRate, 0x107f).
bool NeedsQuestsOrPlayer(int nClass) {
    return nClass == 434 || nClass == 498 || nClass == 517 || nClass == 413 || nClass == 414;
}

constexpr uint8_t kAlignGood = 2;

struct Duel {
    D2UnitStrc * pMonster = nullptr;
    D2UnitStrc * pTarget = nullptr;
    uint32_t nMonsterGuid = 0;
    uint32_t nTargetGuid = 0;
};

D2UnitStrc * Find(uint32_t nGuid) {
    return D2Game::UNIT::SUnit::FindUnitFromTable(GetWorld()->pGame, UNIT_MONSTER, nGuid);
}

// The monster at the spawn point and a skeleton turned good nDistance tiles east of it.
Duel MakeDuel(int nClass, int nDistance, int nTargetClass = 0) {
    World * pWorld = GetWorld();
    Duel t;
    t.pMonster = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, nClass, pWorld->nX, pWorld->nY, 1);
    if (!t.pMonster) {
        return t;
    }
    t.pTarget = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, nTargetClass, pWorld->nX + nDistance, pWorld->nY, 1);
    if (!t.pTarget) {
        return t;
    }
    D2Game::UNIT::SUnit::SetAlignment(t.pTarget, kAlignGood, 0);
    t.nMonsterGuid = t.pMonster->nUnitGUID;
    t.nTargetGuid = t.pTarget->nUnitGUID;
    return t;
}

// One AI decision of the monster against the target, as ExecuteAiFunc makes it once it has a
// target. The engine thinks for a monster when its last action ended, so this does too: only in
// its neutral mode and not in an uninterruptable action (ExecuteLifecycleTransition halts on a
// mode change then). False once either unit is gone.
bool Think(Duel & t) {
    t.pMonster = Find(t.nMonsterGuid);
    t.pTarget = Find(t.nTargetGuid);
    if (!t.pMonster || !t.pTarget) {
        return false;
    }
    if (t.pMonster->eAnimMode.eMonsterMode != eD2MonsterAnimMode_ns::Neutral ||
        D2Common::DATATBLS::ItemStats::StatsGetState(t.pMonster, STATE_uninterruptable)) {
        return true;
    }
    D2AiParamStrc tParam;
    memset(&tParam, 0, sizeof(tParam));
    tParam.pMonsterAiGeneral = D2Game::Ai::AiGeneral::GetAiGeneralFromUnitInline(t.pMonster);
    tParam.pMonStats = MonStats(t.pMonster->nClassId);
    tParam.pMonStats2 = D2Game::Monster::MonsterRegion::GetMonStats2TxtFromUnitInline(t.pMonster);
    tParam.pTarget = t.pTarget;
    tParam.nDistanceToTarget = D2Game::Monster::AI::GetDistance(t.pMonster, t.pTarget);
    tParam.bEngagedInCombat = 1;
    D2AiListStrc * pAi = D2Game::Monster::AI::GetAiFuncFromTable(t.pMonster, 0);
    if (!tParam.pMonsterAiGeneral || !tParam.pMonStats2 || !pAi || !pAi->fpMain) {
        return false;
    }
    pAi->fpMain(GetWorld()->pGame, t.pMonster, &tParam);
    return true;
}

// The unit is where a live or dying monster must be: in a room, with 0 <= hit points <= max, and
// in its death or dead mode once its hit points are gone (rows without hit points, gorgon1's,
// spawn with none and live on).
void CheckSound(D2UnitStrc * pUnit) {
    if (!pUnit) {
        return;
    }
    CHECK(D2Common::Units::UnitGetRoom(pUnit) != nullptr);
    const int nHp = Stat(pUnit, UNITSTAT_hitpoints);
    CHECK(nHp >= 0);
    CHECK(nHp <= Stat(pUnit, UNITSTAT_maxhp));
    if (nHp == 0 && Stat(pUnit, UNITSTAT_maxhp) > 0) {
        const uint32_t eMode = pUnit->eAnimMode.eMonsterMode;
        CHECK((eMode == eD2MonsterAnimMode_ns::Death || eMode == eD2MonsterAnimMode_ns::Dead));
    }
}

int CountMissilesOf(uint32_t nOwnerGuid, int nMissileClass) {
    int n = 0;
    for (D2UnitStrc * p : UnitsOfType(UNIT_MISSILE)) {
        if (p->eOwnerType == UNIT_MONSTER && p->nOwnerGUID == nOwnerGuid && p->nClassId == nMissileClass) {
            n++;
        }
    }
    return n;
}

}  // namespace

TEST_CASE("units: a skeleton beside a hostile target attacks and wounds it") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    ResetSeed(7);
    Duel t = MakeDuel(0, 2);
    REQUIRE(t.pTarget != nullptr);
    // A unit spawned without a parent seed seeds from gnSeedCounter, which starts at GetTickCount
    // (SUnit.cpp), so the to-hit and damage rolls would differ per run: seed both units fixed.
    D2Common::Seed::InitSeedParam666(&t.pMonster->sSeed, 0x2007);
    D2Common::Seed::InitSeedParam666(&t.pTarget->sSeed, 0x2008);
    const int nFullHp = Stat(t.pTarget, UNITSTAT_maxhp);
    bool bWounded = false;
    for (int i = 0; i < 400 && !bWounded; i++) {
        if (!Think(t)) {
            break;
        }
        Tick();
        D2UnitStrc * pTarget = Find(t.nTargetGuid);
        bWounded = !pTarget || Stat(pTarget, UNITSTAT_hitpoints) < nFullHp;
    }
    // ThinkSkeleton walks to and swings at a target in melee range (monstats.txt skeleton1: isMelee,
    // A1 damage 1-2 at level 2); over 400 frames it lands a hit.
    CHECK(bWounded);
    CheckSound(Find(t.nMonsterGuid));
    CheckSound(Find(t.nTargetGuid));
}

TEST_CASE("units: archers shoot their monstats.txt missile at a target out of melee range") {
    UNITS_TEST_REQUIRE_WORLD();
    // monstats.txt cr_archer1 (160): MissA1 cr_arrow1 = missiles.txt row 13; sk_archer1 (170):
    // MissA1 skbowarrow1 = row 196.
    const int aArchers[2][2] = {{160, 13}, {170, 196}};
    for (const auto & aArcher : aArchers) {
        CAPTURE(aArcher[0]);
        UnitScope tScope;
        ResetSeed(8);
        Duel t = MakeDuel(aArcher[0], 7);
        REQUIRE(t.pTarget != nullptr);
        int nShot = 0;
        for (int i = 0; i < 200 && !nShot; i++) {
            if (!Think(t)) {
                break;
            }
            Tick();
            nShot = CountMissilesOf(t.nMonsterGuid, aArcher[1]);
        }
        CHECK(nShot > 0);
    }
}

TEST_CASE("units: every monster's AI against a hostile target keeps both units sound") {
    UNITS_TEST_REQUIRE_WORLD();
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize;
    int nDuels = 0;
    for (int nClass = 0; nClass < nRows; nClass++) {
        if (NeedsQuestsOrPlayer(nClass)) {
            continue;
        }
        CAPTURE(nClass);
        UnitScope tScope;
        ResetSeed(0x2000 + nClass);
        Duel t = MakeDuel(nClass, 3);
        if (!t.pTarget) {
            continue;
        }
        nDuels++;
        for (int i = 0; i < 120; i++) {
            if (!Think(t)) {
                break;
            }
            Tick();
            if (i % 8 == 7) {
                CheckSound(Find(t.nMonsterGuid));
                CheckSound(Find(t.nTargetGuid));
            }
        }
        // Every missile the duel made has an owner: the monster, the target or one of their spawns.
        const std::set<std::pair<int, uint32_t>> tNow = AllUnits();
        for (D2UnitStrc * p : UnitsOfType(UNIT_MISSILE)) {
            if (tScope.tBefore.count(std::make_pair((int)UNIT_MISSILE, p->nUnitGUID))) {
                continue;
            }
            const bool bOwned = tNow.count(std::make_pair((int)p->eOwnerType, p->nOwnerGUID)) &&
                                !tScope.tBefore.count(std::make_pair((int)p->eOwnerType, p->nOwnerGUID));
            CHECK(bOwned);
        }
    }
    CHECK(nDuels > 0);
}
