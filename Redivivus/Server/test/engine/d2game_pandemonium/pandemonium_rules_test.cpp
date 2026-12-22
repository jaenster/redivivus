// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Pandemonium Event's decisions (Redivivus/Server/PandemoniumRules.h): the census limits, the
// bosses' minion rules with the rolls they take and their order, Baal's weights and the keys'
// choice of level.
#include "Redivivus/Server/test/engine/engine_test.h"

#include "Redivivus/Server/PandemoniumRules.h"

#include <initializer_list>
#include <vector>

using namespace Redivivus::PandemoniumEvent::Rules;

namespace {

// Hands out the given rolls and counts them; a roll past the end is one the rule must not take.
struct Script {
    std::vector<int32_t> aRolls;
    size_t nTaken = 0;
    Script(std::initializer_list<int32_t> a) : aRolls(a) {}
    int32_t operator()(int32_t nLimit) {
        CHECK(nLimit == 100);
        REQUIRE(nTaken < aRolls.size());
        return aRolls[nTaken++];
    }
};

Census With(int32_t Census::*pField, int32_t n) {
    Census c;
    c.*pField = n;
    return c;
}

std::vector<int32_t> Weights(const BaalFacts & f) {
    int32_t w[16];
    BaalWeights(f, w);
    return std::vector<int32_t>(w, w + 16);
}

}  // namespace

TEST_CASE("pandemonium: Mephisto calls a minion below 30 others alone, below 15 with a partner") {
    CHECK(MephistoSpawns(With(&Census::nOther, 29), nullptr));
    CHECK(!MephistoSpawns(With(&Census::nOther, 30), nullptr));
    for (int32_t Census::*pPartner : {&Census::nDiablo, &Census::nBaal}) {
        Census c = With(pPartner, 1);
        c.nOther = 14;
        CHECK(MephistoSpawns(c, nullptr));
        c.nOther = 15;
        CHECK(!MephistoSpawns(c, nullptr));
        CHECK(!TakesSecondCensus(c, true, Boss::Mephisto));
        // the second census answers whether he is alone, the first how many are about
        const Census tEmpty;
        CHECK(MephistoSpawns(With(&Census::nOther, 20), &tEmpty));
        const Census tPartner = With(pPartner, 1);
        CHECK(!MephistoSpawns(With(&Census::nOther, 20), &tPartner));
    }
    // another Mephisto is no partner
    CHECK(TakesSecondCensus(With(&Census::nMephisto, 1), true, Boss::Mephisto));
    CHECK(!TakesSecondCensus(Census(), false, Boss::Mephisto));
}

TEST_CASE("pandemonium: Diablo and Baal are alone without a target, else when no census holds a partner") {
    const Census tNone;
    const Census tMephisto = With(&Census::nMephisto, 1);
    const Census tDiablo = With(&Census::nDiablo, 1);
    const Census tBaal = With(&Census::nBaal, 1);
    for (Boss e : {Boss::Diablo, Boss::Baal}) {
        const Census & tOther = e == Boss::Diablo ? tBaal : tDiablo;
        const Census & tOwn = e == Boss::Diablo ? tDiablo : tBaal;
        CHECK(IsAlone(tMephisto, nullptr, false, e));
        CHECK(!IsAlone(tMephisto, nullptr, true, e));
        CHECK(!IsAlone(tOther, nullptr, true, e));
        CHECK(IsAlone(tOwn, &tNone, true, e));
        CHECK(!IsAlone(tNone, &tOther, true, e));
        CHECK(TakesSecondCensus(tOwn, true, e));
        CHECK(!TakesSecondCensus(tOther, true, e));
        CHECK(!TakesSecondCensus(tNone, false, e));
    }
}

TEST_CASE("pandemonium: Diablo's demon hole, its limits and its rolls in order") {
    auto check = [](int32_t nHoles, int32_t nPitLords, bool bAlone, std::initializer_list<int32_t> aRolls, bool bSpawns) {
        CAPTURE(nHoles);
        CAPTURE(nPitLords);
        Census c;
        c.nHoles = nHoles;
        c.nPitLords = nPitLords;
        Script s(aRolls);
        CHECK(DiabloSpawns(c, bAlone, s) == bSpawns);
        CHECK(s.nTaken == aRolls.size());
    };
    check(1, 9, true, {32}, true);
    check(0, 0, true, {33, 14}, true);
    check(0, 0, true, {33, 15}, false);
    // the first roll comes before its counts, the second only after its own
    check(2, 0, true, {0}, false);
    check(0, 10, true, {0}, false);
    check(1, 0, true, {33}, false);
    check(0, 3, false, {14}, true);
    check(0, 3, false, {15}, false);
    check(0, 4, false, {}, false);
    check(1, 0, false, {}, false);
}

TEST_CASE("pandemonium: Baal's tentacle, its limits and its rolls in order") {
    auto check = [](int32_t nTentacles, bool bAlone, std::initializer_list<int32_t> aRolls, bool bSpawns) {
        CAPTURE(nTentacles);
        Script s(aRolls);
        CHECK(BaalSpawns(With(&Census::nTentacles, nTentacles), bAlone, s) == bSpawns);
        CHECK(s.nTaken == aRolls.size());
    };
    check(14, true, {44}, true);
    check(15, true, {0}, false);
    check(14, true, {45}, false);
    check(6, true, {45, 29}, true);
    check(6, true, {45, 30}, false);
    check(6, false, {29}, true);
    check(6, false, {30}, false);
    check(7, false, {}, false);
}

TEST_CASE("pandemonium: Baal's weights in reach") {
    BaalFacts f;
    f.bMelee = true;
    f.bClear = true;
    f.nLife = 60;
    CHECK(Weights(f) == std::vector<int32_t>{0, 40, 0, 0, 0, 0, 0, 0, 20, 10, 150, 10, 10, 70, 0, 0});
    f.nTargetLife = 33;
    CHECK(Weights(f)[10] == 150);
    f.nTargetLife = 32;
    CHECK(Weights(f)[10] == 200);
    f.bTargetCold = true;
    CHECK(Weights(f) == std::vector<int32_t>{0, 40, 0, 0, 0, 0, 0, 0, 0, 10, 200, 0, 10, 0, 0, 0});
    f.bTargetCold = false;
    f.bClear = false;
    CHECK(Weights(f) == std::vector<int32_t>{0, 40, 0, 0, 0, 0, 0, 0, 20, 10, 200, 0, 0, 0, 0, 0});
}

TEST_CASE("pandemonium: Baal's weights with a wall between") {
    BaalFacts f;
    f.nCandidates = 2;
    CHECK(Weights(f) == std::vector<int32_t>{0, 0, 50, 0, 0, 0, 20, 0, 10, 10, 0, 0, 0, 0, 100, 0});
    f.nCandidates = 1;
    CHECK(Weights(f) == std::vector<int32_t>{0, 0, 75, 0, 0, 0, 20, 0, 10, 10, 25, 0, 0, 0, 100, 0});
    f.bTargetFeared = true;
    f.nTargetDistance = 75;
    CHECK(Weights(f) == std::vector<int32_t>{0, 0, 75, 0, 0, 0, 20, 0, 10, 10, 25, 0, 0, 50, 150, 0});
    f.nTargetDistance = 76;
    CHECK(Weights(f) == std::vector<int32_t>{0, 0, 0, 0, 0, 0, 0, 0, 10, 10, 25, 25, 0, 25, 200, 0});
    f.nTargetDistance = 101;
    CHECK(Weights(f)[14] == 300);
}

TEST_CASE("pandemonium: Baal's weights in the open") {
    BaalFacts f;
    f.bClear = true;
    f.nCandidates = 2;
    CHECK(Weights(f) == std::vector<int32_t>{0, 0, 80, 5, 0, 0, 20, 0, 10, 10, 0, 70, 80, 60, 80, 20});
    f.nClones = 1;
    CHECK(Weights(f)[15] == 10);
    f.nClones = 3;
    CHECK(Weights(f)[15] == 0);
    f.nDistance = 26;
    CHECK(Weights(f) == std::vector<int32_t>{0, 0, 80, 5, 0, 0, 20, 0, 10, 10, 0, 0, 80, 60, 180, 0});
    f.nDistance = 36;
    CHECK(Weights(f) == std::vector<int32_t>{0, 0, 80, 5, 0, 0, 30, 0, 10, 10, 0, 0, 80, 0, 180, 0});
    f.nCandidates = 4;
    f.nScore = 61;
    CHECK(Weights(f) == std::vector<int32_t>{0, 0, 80, 5, 0, 0, 30, 0, 40, 10, 0, 0, 80, 25, 180, 0});
    // one target and one player: no curse, and the nova's weight goes below zero
    f.nCandidates = 1;
    CHECK(Weights(f) == std::vector<int32_t>{0, 0, 80, 5, 0, 0, 30, 0, 0, 10, 0, -10, 80, 0, 180, 0});
    f.nPlayers = 2;
    CHECK(Weights(f)[8] == 40);
    f.bTargetFeared = true;
    CHECK(Weights(f) == std::vector<int32_t>{0, 0, 80, 5, 0, 0, 60, 0, 40, 10, 0, 0, 80, 0, 280, 0});
    f.nTargetDistance = 101;
    CHECK(Weights(f) == std::vector<int32_t>{0, 0, 0, 5, 0, 0, 55, 0, 40, 10, 0, -10, 80, 0, 380, 0});
}

TEST_CASE("pandemonium: the key roll names a level, the next closed one is taken") {
    for (uint32_t r = 0; r < 3; r++) {
        CHECK(KeyPortal(r, 0) == (int32_t)r);
        CHECK(KeyPortal(r, 1u << r) == (int32_t)((r + 1) % 3));
        CHECK(KeyPortal(r, 7u & ~(1u << (r + 2) % 3)) == (int32_t)((r + 2) % 3));
        CHECK(KeyPortal(r, kOpenedTristram) == (int32_t)r);
        CHECK(KeyPortal(r, 7) == -1);
    }
}
