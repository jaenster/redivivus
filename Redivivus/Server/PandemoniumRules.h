// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Pandemonium Event's decisions, apart from the engine calls (PandemoniumEvent.cpp gathers the
// facts and does what these say), so each can be tested without a game. A roll is the boss's or the
// player's own seed, Roll(n) in [0, n). Every roll advances that seed, so which rolls are taken and
// in what order is part of the behaviour.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace Redivivus::PandemoniumEvent::Rules {

// The buffer CountNearbyMinionsByClass (0x005dd140) fills: the living monsters around a unit by kind.
// It reads nMaxDistance and does not write it.
struct Census {
    int32_t nMephisto = 0;              // 704
    int32_t nDiablo = 0;                // 705
    int32_t nBaal = 0;                  // 709
    int32_t nMaxDistance = 0x7fffffff;
    int32_t nOther = 0;                 // every other monster
    int32_t nHoles = 0;                 // 711, the demon hole
    int32_t nTentacles = 0;             // 731 to 733, what SpawnTentacle (0x005fd0f0) makes
    int32_t nPitLords = 0;              // 712, what the demon hole makes
};
static_assert(offsetof(Census, nMaxDistance) == 12 && sizeof(Census) == 32, "the callback indexes this as int[8]");

enum class Boss { Mephisto, Diablo, Baal };

// Whether a census found neither of the boss's two partners.
inline bool NoPartner(const Census & c, Boss eBoss) {
    return (eBoss == Boss::Mephisto || !c.nMephisto) && (eBoss == Boss::Diablo || !c.nDiablo) &&
           (eBoss == Boss::Baal || !c.nBaal);
}

// Whether a second census, around the boss himself, is taken after the one around his target.
inline bool TakesSecondCensus(const Census & tFirst, bool bTarget, Boss eBoss) {
    return bTarget && NoPartner(tFirst, eBoss);
}

// Mephisto calls a minion each think while fewer than 30 others are about and he fights alone, or
// fewer than 15 when Diablo or Baal is there. pSecond is null when it was not taken; it reaches 0
// far, so in practice it leaves the first one's answer.
inline bool MephistoSpawns(const Census & tFirst, const Census * pSecond) {
    const bool bAlone = NoPartner(pSecond ? *pSecond : tFirst, Boss::Mephisto);
    return (bAlone && tFirst.nOther < 30) || tFirst.nOther < 15;
}

// Diablo and Baal fight alone without a target, else when neither census holds a partner.
inline bool IsAlone(const Census & tFirst, const Census * pSecond, bool bTarget, Boss eBoss) {
    return !bTarget || (NoPartner(tFirst, eBoss) && (!pSecond || NoPartner(*pSecond, eBoss)));
}

// Diablo opens a demon hole. Alone: Roll(100) up to 32 with at most one hole and nine pit lords.
// Failing that: no hole, fewer than four pit lords and Roll(100) below 15. The first roll is taken
// before its counts are looked at, the second only after.
template <class TRoll> bool DiabloSpawns(const Census & c, bool bAlone, TRoll && Roll) {
    if (bAlone && Roll(100) <= 32 && c.nHoles <= 1 && c.nPitLords <= 9) {
        return true;
    }
    return !c.nHoles && c.nPitLords < 4 && Roll(100) < 15;
}

// Baal raises a tentacle. Alone: Roll(100) up to 44 with at most 14 of them. Failing that: fewer
// than seven and Roll(100) below 30.
template <class TRoll> bool BaalSpawns(const Census & c, bool bAlone, TRoll && Roll) {
    if (bAlone && Roll(100) <= 44 && c.nTentacles <= 14) {
        return true;
    }
    return c.nTentacles < 7 && Roll(100) < 30;
}

// What Baal's choice of action looks at.
struct BaalFacts {
    bool bMelee = false;         // the target is in reach
    bool bClear = false;         // no wall between them
    bool bTargetCold = false;
    bool bTargetFeared = false;  // it holds Blizzard, Meteor or a levelled Fire Wall or Immolation Arrow
    int32_t nLife = 100;         // per cent
    int32_t nTargetLife = 100;   // per cent
    int32_t nDistance = 0;       // his to the target
    int32_t nTargetDistance = 0; // the target's to him
    int32_t nCandidates = 1;     // targets SelectTargetBaal weighed
    int32_t nScore = 0;          // the best one's score
    int32_t nPlayers = 1;        // what InitLevelDifficultyScaling counts
    int32_t nClones = 0;         // made so far
};

// The weights of ExecuteAction's (0x005fcb60) sixteen actions: 1 wait, 2 and 6 approach, 3 close in,
// 8 curse, 9 tentacle, 10 attack, 11 nova, 12 inferno, 13 cold missiles, 14 teleport, 15 clone.
// Act V's Baal has the same three tables (0x005fc630) with other numbers, measures "far" from where
// he was made, walks back there and waits longer in Normal; none of that applies here.
inline void BaalWeights(const BaalFacts & f, int32_t (&w)[16]) {
    for (int32_t & n : w) {
        n = 0;
    }
    const bool bFar = f.nTargetDistance > 75;
    const bool bVeryFar = f.nTargetDistance > 100;
    if (f.bMelee) {
        w[1] = 100 - f.nLife;
        w[8] = f.bTargetCold ? 0 : 20;
        w[9] = 10;
        w[10] = f.nTargetLife < 33 ? 200 : 150;
        w[11] = f.bTargetCold || !f.bClear ? 0 : 10;
        w[12] = f.bClear ? 10 : 0;
        w[13] = f.bTargetCold || !f.bClear ? 0 : 70;
        return;
    }
    if (!f.bClear) {
        w[2] = 50;
        w[6] = 20;
        w[8] = 10;
        w[9] = 10;
        w[14] = 100;
        if (f.nCandidates < 2) {
            w[2] = 75;
            w[10] = 25;
        }
        if (f.bTargetFeared && !bFar) {
            w[13] += 50;
            w[14] += 50;
        }
        if (bFar) {
            w[2] = 0;
            w[6] = 0;
            w[11] += 25;
            w[13] += 25;
            w[14] += 100;
        }
    } else {
        w[2] = 80;
        w[3] = 5;
        w[6] = 20;
        w[8] = 10;
        w[9] = 10;
        w[11] = 70;
        w[12] = 80;
        w[13] = 60;
        w[14] = 80;
        w[15] = f.nClones < 2 ? (2 - f.nClones) * 10 : 0;
        if (f.nDistance > 35) {
            w[6] += 10;
            w[13] = 0;
        }
        if (f.nDistance > 25) {
            w[14] += 100;
            w[11] = 0;
        }
        if (f.nCandidates < 2) {
            w[11] -= 10;
        }
        if (f.nCandidates > 3) {
            w[13] += 25;
        }
        if (f.nScore > 60) {
            w[8] += 30;
        }
        if (f.nCandidates < 2 && f.nPlayers < 2) {
            w[8] = 0;
        }
        if (f.bTargetFeared && !bFar) {
            w[6] += 30;
            w[11] += 10;
            w[14] += 100;
        }
        if (bFar) {
            w[2] = 0;
            w[6] += 25;
            w[14] += 100;
        }
    }
    if (bVeryFar) {
        w[14] += 100;
    }
}

// The three levels a set of keys opens: Matron's Den, Forgotten Sands and Furnace of Pain, bits 0 to
// 2 of nOpened, and Uber Tristram, bit 3. The key roll, Roll(3), names the level tried first and the
// next ones follow, wrapping round; the first one still closed is the answer, -1 when none is.
constexpr int32_t kFirstKeyLevel = 133;
constexpr uint32_t kOpenedByKeys = 7;
constexpr uint32_t kOpenedTristram = 1u << 3;
inline int32_t KeyPortal(uint32_t nRoll, uint32_t nOpened) {
    for (uint32_t i = 0; i < 3; i++) {
        const uint32_t nPortal = (nRoll + i) % 3;
        if (!(nOpened & 1u << nPortal)) {
            return (int32_t)nPortal;
        }
    }
    return -1;
}

// Two portals this many subtiles apart along an axis each show and take a click. The places tried for
// one that would cover another are this far from the player, then twice, and so on.
constexpr int32_t kPortalSpacing = 7;
constexpr int32_t kPortalRings = 3;
constexpr int32_t kPortalSteps[8][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, -1}, {-1, 1}, {1, 1}, {-1, -1}};
inline bool Covers(int32_t nDx, int32_t nDy) {
    return nDx > -5 && nDx < 5 && nDy > -5 && nDy < 5;
}

}  // namespace Redivivus::PandemoniumEvent::Rules
