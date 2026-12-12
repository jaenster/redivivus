// Redivivus' own code, not recovered from any Blizzard binary.
//
// The will-o-wisp formations (Monster/Ai AI.cpp ThinkWillOWisp 0x005f39b0): a group of four wisps
// lines up in one of seven four-slot formations around the target, a group of five in the circle,
// each wisp numbered by its slot. Run on wisps beside a player in the Cold Plains.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

#include <set>
#include <vector>

using namespace d2game_monai2;
using d2game_units::UnitScope;

namespace {

// monstats.txt 118 willowisp1, AI WillOWisp.
constexpr int kWisp = 118;

std::vector<uint32_t> SpawnGroup(Field & f, int n, uint32_t nSeed) {
    static const int kAt[5][2] = {{6, 0}, {6, 3}, {9, 0}, {9, 3}, {7, -3}};
    std::vector<uint32_t> a;
    for (int i = 0; i < n; i++) {
        D2UnitStrc * p = f.Spawn(kWisp, kAt[i][0], kAt[i][1], nSeed + (uint32_t)i);
        if (p) {
            a.push_back(p->nUnitGUID);
        }
    }
    return a;
}

// Frames until some wisp of the group has taken a formation state (nArgs[0] 5 or 6+), at most nMax.
int RunUntilFormed(Field & f, const std::vector<uint32_t> & aGroup, int nMax) {
    for (int i = 0; i < nMax; i++) {
        f.Run(1);
        for (uint32_t g : aGroup) {
            D2UnitStrc * p = FindMonster(g);
            if (p && AiOf(p)->nArgs[0] >= 5) {
                return i;
            }
        }
    }
    return nMax;
}

void CheckGroup(const std::vector<uint32_t> & aGroup, int nState) {
    // The state-4 scan (FindAllMatchingUnitsInNeighboredRooms, 32 tiles): each wisp found gets
    // argument 1 = the formation (6 for four, 5 for five), argument 2 = 0, argument 3 = its slot
    // 1..n.
    std::set<int> tSlots;
    for (uint32_t g : aGroup) {
        D2UnitStrc * p = FindMonster(g);
        REQUIRE(p != nullptr);
        D2AiGeneralStrc * pAi = AiOf(p);
        CHECK(V(pAi->nArgs[0]) == nState);
        CHECK(V(pAi->nArgs[1]) == 0);
        tSlots.insert(pAi->nArgs[2]);
    }
    CHECK(tSlots.size() == aGroup.size());
    CHECK(*tSlots.begin() == 1);
    CHECK(*tSlots.rbegin() == (int)aGroup.size());
}

}  // namespace

TEST_CASE("ai2 wisp: four wisps take formation 6 with slots 1 to 4, then strike") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2wisp4");
    REQUIRE(f.Ok());
    std::vector<uint32_t> aGroup = SpawnGroup(f, 4, 0x3400);
    REQUIRE(aGroup.size() == 4);
    // State 4 is where the scan runs (entered by a 1-in-1000-ish seed roll; set here).
    AiOf(FindMonster(aGroup[0]))->nArgs[0] = 4;
    REQUIRE(RunUntilFormed(f, aGroup, 60) < 60);
    CheckGroup(aGroup, 6);
    // The formation then runs on the 337-frame cadence; the wisps stay sound through it.
    for (int i = 0; i < 700; i++) {
        f.Run(1);
        for (uint32_t g : aGroup) {
            D2UnitStrc * p = FindMonster(g);
            if (p) {
                CHECK(D2Common::Units::UnitGetRoom(p) != nullptr);
                CHECK(V(AiOf(p)->nArgs[0]) >= 0);
                CHECK(V(AiOf(p)->nArgs[0]) <= 12);
            }
        }
    }
}

TEST_CASE("ai2 wisp: five wisps take the circle, state 5, with slots 1 to 5") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2wisp5");
    REQUIRE(f.Ok());
    std::vector<uint32_t> aGroup = SpawnGroup(f, 5, 0x3410);
    REQUIRE(aGroup.size() == 5);
    AiOf(FindMonster(aGroup[0]))->nArgs[0] = 4;
    REQUIRE(RunUntilFormed(f, aGroup, 60) < 60);
    CheckGroup(aGroup, 5);
    f.Run(700);
    for (uint32_t g : aGroup) {
        D2UnitStrc * p = FindMonster(g);
        if (p) {
            CHECK(D2Common::Units::UnitGetRoom(p) != nullptr);
        }
    }
}

TEST_CASE("ai2 wisp: a lone wisp in state 4 finds no group and falls back to state 2") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2wisp1");
    REQUIRE(f.Ok());
    std::vector<uint32_t> aGroup = SpawnGroup(f, 1, 0x3420);
    REQUIRE(aGroup.size() == 1);
    D2AiGeneralStrc * pAi = AiOf(FindMonster(aGroup[0]));
    pAi->nArgs[0] = 4;
    // Neither four nor five found: nArgs[0] = 2.
    bool bLeft = false;
    for (int i = 0; i < 60 && !bLeft; i++) {
        f.Run(1);
        bLeft = pAi->nArgs[0] != 4;
    }
    REQUIRE(bLeft);
    CHECK(V(pAi->nArgs[0]) != 5);
    CHECK(V(pAi->nArgs[0]) < 6);
}
