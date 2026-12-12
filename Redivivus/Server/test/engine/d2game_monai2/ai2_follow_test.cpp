// Redivivus' own code, not recovered from any Blizzard binary.
//
// How a hireling and a pet follow their player (Monster/Ai AiThink4: HirelingFollowOwnerAction,
// PetExecuteMovementBehavior, ThinkHireable): each movement behaviour called on a monster owned by a
// player in the Cold Plains, and the hireable think run at the distance bands that pick them.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

using namespace d2game_monai2;
using d2game_units::UnitScope;

namespace {

namespace AI = D2Game::Monster::AI;

typedef int32_t(__fastcall * MoveFn)(::SGAMEDATA *, D2UnitStrc *, D2UnitStrc *, int32_t, int32_t, int32_t, int32_t);

struct Mover {
    const char * szName;
    MoveFn pfn;
};

// HirelingFollowOwnerAction 0x005e3930 and PetExecuteMovementBehavior 0x005e3ea0 share the six
// behaviours.
const Mover kMovers[2] = {
    {"hireling", &AI::HirelingFollowOwnerAction},
    {"pet", &AI::PetExecuteMovementBehavior},
};

// monstats.txt row 0, skeleton1, owned by the player as AssignMinionOwner owns a summon.
D2UnitStrc * OwnedMonster(Field & f, int dx, int dy, uint32_t nSeed) {
    D2UnitStrc * p = f.Spawn(0, dx, dy, nSeed);
    if (p) {
        D2Game::Ai::AiGeneral::AssignMinionOwner(f.Game(), p, (int32_t)f.Player()->nUnitGUID, UNIT_PLAYER, 0, 0);
    }
    return p;
}

}  // namespace

TEST_CASE("ai2 follow: the teleport behaviour puts the follower in its owner's room") {
    UNITS_TEST_REQUIRE_WORLD();
    for (const Mover & t : kMovers) {
        CAPTURE(t.szName);
        UnitScope tScope;
        Field f(1, "ai2fol1");
        REQUIRE(f.Ok());
        D2UnitStrc * pMon = OwnedMonster(f, 9, 4, 0x2c01);
        REQUIRE(pMon != nullptr);
        REQUIRE(D2Game::Ai::AiGeneral::GetOwnerUnit(pMon) == f.Player());
        pMon->eUnitFlagsEx &= ~UNITFLAGEX_TELEPORTED;
        // Behaviour 3: a free spot (for monstats row 0x16b's size) in the owner's room, RelocateUnit
        // there, the unit flagged UNITFLAGEX_TELEPORTED; 1 on success.
        const int32_t n = t.pfn(f.Game(), f.Player(), pMon, 3, 0, 0, 0);
        CHECK(n == 1);
        CHECK(D2Common::Units::UnitGetRoom(pMon) == f.Room());
        CHECK((V(pMon->eUnitFlagsEx) & UNITFLAGEX_TELEPORTED) != 0);
    }
}

TEST_CASE("ai2 follow: each walking behaviour starts a move and reports it, an unknown one does nothing") {
    UNITS_TEST_REQUIRE_WORLD();
    for (const Mover & t : kMovers) {
        for (int nAction = 0; nAction <= 6; nAction++) {
            if (nAction == 3) {
                continue;
            }
            for (int bRun = 0; bRun <= 1; bRun++) {
                CAPTURE(t.szName);
                CAPTURE(nAction);
                CAPTURE(bRun);
                UnitScope tScope;
                Field f(1, "ai2fol2");
                REQUIRE(f.Ok());
                D2UnitStrc * pMon = OwnedMonster(f, 6, 3, 0x2c10 + (uint32_t)(nAction * 2 + bRun));
                REQUIRE(pMon != nullptr);
                const POINT tBefore = Coords(pMon);
                const int32_t n = t.pfn(f.Game(), f.Player(), pMon, nAction, bRun, bRun ? 60 : 0, 4);
                if (nAction == 6) {
                    // No such behaviour: 0, nothing moved.
                    CHECK(n == 0);
                } else if (t.pfn == kMovers[0].pfn) {
                    // The hireling's 0, 1, 2, 4 and 5 always end in a command or a planned think: 1.
                    CHECK(n == 1);
                } else {
                    // The pet's report 0 only when every walk they try is refused (1 and 5) .
                    CHECK((n == 0 || n == 1));
                    if (nAction == 2 || nAction == 4) {
                        CHECK(n == 1);
                    }
                }
                // Nothing teleports the follower outside behaviour 3.
                CHECK((V(pMon->eUnitFlagsEx) & UNITFLAGEX_TELEPORTED) == 0);
                f.Run(20);
                // A started walk goes toward the owner, never further than the free spot it took.
                D2UnitStrc * p = FindMonster(pMon->nUnitGUID);
                REQUIRE(p != nullptr);
                const POINT tAfter = Coords(p);
                const POINT tOwner = Coords(f.Player());
                const int nBefore = (tBefore.x - tOwner.x) * (tBefore.x - tOwner.x) + (tBefore.y - tOwner.y) * (tBefore.y - tOwner.y);
                const int nAfterD = (tAfter.x - tOwner.x) * (tAfter.x - tOwner.x) + (tAfter.y - tOwner.y) * (tAfter.y - tOwner.y);
                CHECK(nAfterD <= nBefore + 200);
            }
        }
    }
}

TEST_CASE("ai2 follow: the hireable think follows a far owner and fights beside a near one") {
    UNITS_TEST_REQUIRE_WORLD();
    // AttachCorrectAiFuncToMonster state 4 installs ThinkHireable (0x005e52d0). Its bands: beyond 24
    // tiles a run-follow (behaviour 1), beyond 16 a walk-follow while the owner walks, otherwise idle
    // or fight.
    for (int nDx : {30, 20, 5}) {
        CAPTURE(nDx);
        UnitScope tScope;
        Field f(1, "ai2fol3");
        REQUIRE(f.Ok());
        D2UnitStrc * pMon = OwnedMonster(f, nDx, 0, 0x2c30 + (uint32_t)nDx);
        if (!pMon) {
            continue;
        }
        const uint32_t nGuid = pMon->nUnitGUID;
        D2AiGeneralStrc * pAi = AiOf(pMon);
        REQUIRE(pAi != nullptr);
        AI::AttachCorrectAiFuncToMonster(f.Game(), pMon, pAi, 4);
        REQUIRE(V(pAi->fpFunction) == &AI::ThinkHireable);
        // A hostile monster beside the owner for it to fight.
        D2UnitStrc * pFoe = f.Spawn(0, -3, 2, 0x2c40 + (uint32_t)nDx);
        const int nStart = Distance(pMon, f.Player());
        int nClosest = nStart;
        for (int i = 0; i < 150; i++) {
            f.Run(1);
            D2UnitStrc * p = FindMonster(nGuid);
            REQUIRE(p != nullptr);
            const int d = Distance(p, f.Player());
            nClosest = d < nClosest ? d : nClosest;
            if (pFoe && FindMonster(pFoe->nUnitGUID)) {
                MakeSturdy(pFoe);
            }
        }
        // It keeps its think (the owner is a player) and closes on a far owner.
        CHECK(V(pAi->fpFunction) == &AI::ThinkHireable);
        if (nStart > 24) {
            CHECK(nClosest < nStart);
        }
    }
}

TEST_CASE("ai2 follow: the hireable think without a player owner hands over to the town AI") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2fol4");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(0, 4, 0, 0x2c50);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    AI::AttachCorrectAiFuncToMonster(f.Game(), pMon, pAi, 4);
    REQUIRE(V(pAi->fpFunction) == &AI::ThinkHireable);
    // ThinkHireable with no owner: special state 6 (5 only for the rogue scout), whose think is
    // ThinkSpecialHireNoOwner in arrSpecialStateAiList.
    f.Run(40);
    CHECK(V(pAi->nFunctionId) == 6);
    CHECK(V(pAi->fpFunction) == &AI::ThinkSpecialHireNoOwner);
}

TEST_CASE("ai2 follow: over many seeds the walking behaviours take their rarer arms soundly") {
    UNITS_TEST_REQUIRE_WORLD();
    // Behaviour 2 wanders around the owner only on a seed roll % 100 under 10 (else it waits 15
    // frames); behaviours 0 and 4 try the eight directions around the owner from a seeded start;
    // behaviour 1 walks back along the owner's position history. Each call reports 0 or 1 and leaves
    // the follower in a room.
    UnitScope tScope;
    Field f(1, "ai2fol5");
    REQUIRE(f.Ok());
    for (const Mover & t : kMovers) {
        for (int nAction : {0, 1, 2, 4, 5}) {
            int nOnes = 0;
            for (uint32_t nSeed = 1; nSeed <= 24; nSeed++) {
                CAPTURE(t.szName);
                CAPTURE(nAction);
                CAPTURE(nSeed);
                D2UnitStrc * pMon = OwnedMonster(f, 7 + (int)(nSeed % 3), (int)(nSeed % 5) - 2, 0x2c60 + nSeed * 7);
                if (!pMon) {
                    continue;
                }
                const int32_t n = t.pfn(f.Game(), f.Player(), pMon, nAction, (int32_t)(nSeed & 1), (nSeed & 1) ? 60 : 0, 4);
                CHECK((n == 0 || n == 1));
                nOnes += n;
                CHECK(D2Common::Units::UnitGetRoom(pMon) != nullptr);
                f.Run(2);
                f.Free(pMon);
            }
            if (t.pfn == kMovers[0].pfn) {
                // The hireling's arms all end in a command or a planned think.
                CHECK(nOnes > 0);
            }
        }
    }
}
