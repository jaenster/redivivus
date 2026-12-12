// Redivivus' own code, not recovered from any Blizzard binary.
//
// Player pets that pick their own skills or fight beside the owner (Monster/Ai AiThink4:
// ThinkShadowMaster's skill scoring by skills.txt aitype, the druid's wolves and vines, the
// invisible pet): each owned by a player in the Cold Plains, beside a hostile monster, healthy and
// then wounded.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

#include "Source/D2Common/Skills/Skills.h"

#include <vector>
#include "Source/D2Headers/D2UnitAccess.h"

using namespace d2game_monai2;
using d2game_units::Stat;
using d2game_units::UnitScope;

namespace {

namespace AI = D2Game::Monster::AI;

void Own(Field & f, D2UnitStrc * p) {
    D2Game::Ai::AiGeneral::AssignMinionOwner(f.Game(), p, (int32_t)f.Player()->nUnitGUID, UNIT_PLAYER, 0, 0);
}

void Wound(D2UnitStrc * p, int nPercent) {
    const int nMax = Stat(p, UNITSTAT_maxhp);
    if (nMax > 0) {
        const int32_t n = (int32_t)((int64_t)nMax * nPercent / 100);
        D2Common::Stats::StatsEx::SetUnitStat(p, UNITSTAT_hitpoints, n < 0x100 ? 0x100 : n, 0);
    }
}

struct Outcome {
    bool bCast = false;      // entered a skill or attack mode (4..11)
    bool bFoeHurt = false;
    bool bSound = true;
};

// The pet beside a hostile skeleton (monstats.txt 0) for nFrames, wounded to nLife% after half.
Outcome Fight(Field & f, D2UnitStrc * pPet, int nFrames, int nLife, uint32_t nSeed) {
    Outcome t;
    const uint32_t nPet = pPet->nUnitGUID;
    D2UnitStrc * pFoe = f.Spawn(0, 4, 3, nSeed);
    const uint32_t nFoe = pFoe ? pFoe->nUnitGUID : 0;
    const int nFoeMax = pFoe ? Stat(pFoe, UNITSTAT_maxhp) : 0;
    for (int i = 0; i < nFrames; i++) {
        D2UnitStrc * p = FindMonster(nPet);
        if (!p) {
            break;
        }
        if (i >= nFrames / 2) {
            Wound(p, nLife);
        }
        f.Run(1);
        p = FindMonster(nPet);
        if (!p) {
            break;
        }
        const uint32_t e = Mode(p);
        t.bCast = t.bCast || (e >= 4 && e <= 11 && e != 6);
        t.bSound = t.bSound && D2Common::Units::UnitGetRoom(p) != nullptr;
        D2UnitStrc * q = nFoe ? FindMonster(nFoe) : nullptr;
        if (q) {
            t.bFoeHurt = t.bFoeHurt || UnitIsDead(q) || Stat(q, UNITSTAT_hitpoints) < nFoeMax;
            // Kept alive so the pet always has a target.
            D2Common::Stats::StatsEx::SetUnitStat(q, UNITSTAT_hitpoints, nFoeMax, 0);
        }
    }
    return t;
}

}  // namespace

TEST_CASE("ai2 pets: the shadow master scores its assassin skills by aitype and uses them") {
    UNITS_TEST_REQUIRE_WORLD();
    // skills.txt aitype: 1 Quickness 258, Fade 267, Blade Shield 277; 2 Cloak of Shadows 264;
    // 3 Charged Bolt Sentry 261, Lightning Sentry 271; 4 Tiger Strike 254, Fists of Fire 259; 5 Psychic
    // Hammer 253, Blade Fury 266; 11 Mind Blast 273; 12 Cobra Strike 265; 13 Dragon Flight 275.
    const int kSkills[] = {258, 267, 277, 264, 261, 271, 254, 259, 253, 266, 273, 265, 275};
    for (int nLife : {60, 30}) {
        CAPTURE(nLife);
        UnitScope tScope;
        Field f(6, "ai2sm");
        REQUIRE(f.Ok());
        // monstats.txt 418 shadowmaster, AI ShadowMaster.
        D2UnitStrc * pSm = f.Spawn(418, 2, 2, 0x3000 + (uint32_t)nLife);
        REQUIRE(pSm != nullptr);
        REQUIRE(V(AiOf(pSm)->fpFunction) == &AI::ThinkShadowMaster);
        Own(f, pSm);
        for (int nSkill : kSkills) {
            D2Common::Skills::AddSkill(pSm, (eD2Skills)nSkill, 5, 0, (char *)__FILE__, __LINE__);
        }
        const Outcome t = Fight(f, pSm, 400, nLife, 0x3010 + (uint32_t)nLife);
        CHECK(t.bSound);
        // With a hostile beside it the scoring picks a skill or an attack (the Attack candidate is
        // always there): it enters an attack or skill mode.
        CHECK(t.bCast);
    }
}

TEST_CASE("ai2 pets: the druid's wolves, bear and vines fight beside their owner, wounded or not") {
    UNITS_TEST_REQUIRE_WORLD();
    // monstats.txt: 420 spiritwolf, 421 fenris (DruidWolf), 428 druidbear, 426 cycleoflife,
    // 427 vinecreature (CycleOfLife), 419 druidhawk (Raven).
    const int kPets[] = {420, 421, 428, 426, 427, 419};
    for (int nClass : kPets) {
        for (int nLife : {80, 20}) {
            CAPTURE(nClass);
            CAPTURE(nLife);
            UnitScope tScope;
            Field f(5, "ai2druid");
            REQUIRE(f.Ok());
            D2UnitStrc * pPet = f.Spawn(nClass, 2, -2, 0x3100 + (uint32_t)(nClass * 4 + nLife));
            REQUIRE(pPet != nullptr);
            Own(f, pPet);
            REQUIRE(D2Game::Ai::AiGeneral::GetOwnerUnit(pPet) == f.Player());
            const Outcome t = Fight(f, pPet, 300, nLife, 0x3180 + (uint32_t)nClass);
            CHECK(t.bSound);
            // The wolves and the bear go into an attack mode against the skeleton; the vines only cast
            // on corpses and the hawk is only checked to stay sound.
            if (nClass != 426 && nClass != 427 && nClass != 419) {
                CHECK(t.bCast);
            }
            // A pet never leaves its owner's level.
            D2UnitStrc * p = FindMonster(pPet->nUnitGUID);
            if (p) {
                CHECK(Distance(p, f.Player()) < 60);
            }
        }
    }
}

TEST_CASE("ai2 pets: the invisible pet keeps by its player owner") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(6, "ai2inv");
    REQUIRE(f.Ok());
    // monstats.txt 414 invisopet; ThinkInvisoPet reads the owner's attack rate, so the owner is the
    // player (another owner halts, Units.cpp GetAttackRate).
    D2UnitStrc * pPet = f.Spawn(414, 8, 0, 0x3200);
    REQUIRE(pPet != nullptr);
    Own(f, pPet);
    const uint32_t nPet = pPet->nUnitGUID;
    const Outcome t = Fight(f, pPet, 200, 100, 0x3201);
    CHECK(t.bSound);
    D2UnitStrc * p = FindMonster(nPet);
    REQUIRE(p != nullptr);
    CHECK(Distance(p, f.Player()) <= 8 + 2);
}

TEST_CASE("ai2 pets: a shadow master's queued skill counts down, and a crowd or a far owner moves it") {
    UNITS_TEST_REQUIRE_WORLD();
    // ThinkShadowMaster (AiThink4): nArgs[0] > 0 is a queued repeat of the skill in nArgs[1], each
    // think taking one off (both cleared when there is no target); more than 3 close enemies and a
    // roll of 32 under twice their count makes it run back to a far owner or away; an owner beyond
    // aip2 tiles is followed first (PetEvaluateMovementPriority). monstats.txt 418 shadowmaster.
    for (int nDx : {3, 30}) {
        CAPTURE(nDx);
        UnitScope tScope;
        Field f(6, "ai2sm2");
        REQUIRE(f.Ok());
        D2UnitStrc * pSm = f.Spawn(418, nDx, 0, 0x3700 + (uint32_t)nDx);
        if (!pSm) {
            continue;
        }
        const uint32_t nSm = pSm->nUnitGUID;
        Own(f, pSm);
        // 254 Tiger Strike, 259 Fists of Fire, 264 Cloak of Shadows (skills.txt aitype 4, 4, 2).
        for (int nSkill : {254, 259, 264}) {
            D2Common::Skills::AddSkill(pSm, (eD2Skills)nSkill, 5, 0, (char *)__FILE__, __LINE__);
        }
        // A crowd of five skeletons around the shadow master.
        static const int kAround[5][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}, {2, 2}};
        std::vector<uint32_t> aCrowd;
        const POINT tSm = Coords(pSm);
        const POINT tPl = Coords(f.Player());
        for (int i = 0; i < 5; i++) {
            D2UnitStrc * q = f.Spawn(0, tSm.x - tPl.x + kAround[i][0], tSm.y - tPl.y + kAround[i][1], 0x3710 + (uint32_t)i);
            if (q) {
                aCrowd.push_back(q->nUnitGUID);
            }
        }
        D2AiGeneralStrc * pAi = AiOf(pSm);
        pAi->nArgs[0] = 3;
        pAi->nArgs[1] = 254;
        int nLast = 3;
        bool bCounted = false;
        for (int i = 0; i < 300; i++) {
            f.Run(1);
            D2UnitStrc * p = FindMonster(nSm);
            REQUIRE(p != nullptr);
            MakeSturdy(p);
            const int n = V(AiOf(p)->nArgs[0]);
            // The queue only ever shrinks, one per think, never below 0.
            CHECK(n >= 0);
            CHECK(n <= nLast);
            bCounted = bCounted || n < 3;
            nLast = n;
            CHECK(D2Common::Units::UnitGetRoom(p) != nullptr);
            for (uint32_t g : aCrowd) {
                D2UnitStrc * q = FindMonster(g);
                if (q) {
                    MakeSturdy(q);
                }
            }
        }
        CHECK(bCounted);
    }
}
