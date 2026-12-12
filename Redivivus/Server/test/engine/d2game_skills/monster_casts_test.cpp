// Redivivus' own code, not recovered from any Blizzard binary.
//
// Monster skills whose effect needs a particular target, cast by the first monster that has them
// (monstats Skill1..8): the random curse and the resurrection of a corpse.
#include "Redivivus/Server/test/engine/d2game_skills/sweep.h"

using namespace d2game_skills;

namespace {

constexpr int kSkeleton = 0;
constexpr int kResurrect = 181;     // srvdofunc 97: SrvDoFuncResurrectDeadMonster
constexpr int kMonCurseCast = 212;  // srvdofunc 112: SrvDoFuncRandomCurse

}  // namespace

TEST_CASE("skills: the monster random curse lays one of the Necromancer curses") {
    SKILLS_TEST_REQUIRE_WORLD();
    const int nMonster = MonsterWithSkill(kMonCurseCast);
    REQUIRE(nMonster >= 0);
    FieldPlayer tPlayer(4, "SkillMonCurse");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    // The curses a roll can pick (SrvDoFuncRandomCurse's table, seed mod 5): Amplify Damage (66),
    // Weaken (72), Life Tap (82), Decrepify (87), Lower Resist (91), each by its auratargetstate.
    std::set<int> tCurses;
    for (int nCurse : {66, 72, 82, 87, 91}) {
        tCurses.insert(SkillTxt(nCurse)->auratargetstate);
    }
    REQUIRE(tCurses.size() == 5);
    int nLanded = 0;
    std::set<int> tSeen;
    for (int i = 0; i < 12; i++) {
        d2game_units::UnitScope tScope;
        // Beside the player: the curse spreads over the picked curse's aurarangecalc round the caster.
        D2UnitStrc * pCaster = SpawnNear(pUnit, nMonster, 1, 0);
        REQUIRE(pCaster != nullptr);
        Aim(pCaster, pUnit);
        Cast(pCaster, kMonCurseCast, 5);
        const std::vector<bool> aNow = States(pUnit);
        int nNew = 0;
        for (size_t s = 0; s < aNow.size(); s++) {
            if (aNow[s] && !aBefore[s]) {
                CAPTURE(s);
                CHECK(tCurses.count((int)s) == 1);
                tSeen.insert((int)s);
                nNew++;
            }
        }
        CHECK(nNew <= 1);
        nLanded += nNew;
        RestoreStates(pUnit, aBefore);
        tScope.FreeAdded();
        tPlayer.Reset();
    }
    // A dozen casts from beside the player land curses, and more than one kind.
    CHECK(nLanded >= 3);
    CHECK(tSeen.size() > 1);
}

TEST_CASE("skills: the monster resurrection raises a dead monster where it fell") {
    SKILLS_TEST_REQUIRE_WORLD();
    const int nMonster = MonsterWithSkill(kResurrect);
    REQUIRE(nMonster >= 0);
    FieldPlayer tPlayer(4, "SkillMonRes");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pCaster = SpawnNear(pUnit, nMonster, 4, 0);
    REQUIRE(pCaster != nullptr);
    // SrvDoFuncResurrectDeadMonster refuses a corpse whose tile is taken (its collision check), so
    // corpses on a few sides of the caster; the first one free comes back (ResurrectUnit) on its
    // tile.
    bool bRaised = false;
    const int aSides[][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {2, 2}};
    for (const auto & tSide : aSides) {
        D2UnitStrc * pCorpse = SpawnCorpse(pCaster, pUnit, kSkeleton, tSide[0], tSide[1]);
        if (!pCorpse) {
            continue;
        }
        REQUIRE(UnitIsDead(pCorpse));
        const int nX = X(pCorpse);
        const int nY = Y(pCorpse);
        Aim(pCaster, pCorpse);
        Cast(pCaster, kResurrect, 5);
        if (!UnitIsDead(pCorpse)) {
            CHECK(Stat(pCorpse, UNITSTAT_hitpoints) > 0);
            CHECK(X(pCorpse) == nX);
            CHECK(Y(pCorpse) == nY);
            bRaised = true;
            break;
        }
    }
    CHECK(bRaised);
    tPlayer.Reset();
}
