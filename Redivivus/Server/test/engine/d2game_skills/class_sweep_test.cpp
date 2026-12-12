// Redivivus' own code, not recovered from any Blizzard binary.
//
// Every character-class row of skills.txt cast by a player of that class in the Blood Moor (D2Game
// Skills: SkillsServer's start and do dispatch and each class's SkillAma .. SkillAss handlers), each
// record held to its row's columns (sweep.h CheckRows).
#include "Redivivus/Server/test/engine/d2game_skills/sweep.h"

using namespace d2game_skills;

namespace {

void SweepClass(int nClass) {
    const std::vector<SweepRow> aRows = Sweep(nClass, {});
    // Each of the seven classes has 30 skills (three trees of ten).
    CHECK(aRows.size() == 30);
    CheckRows(aRows);
}

}  // namespace

TEST_CASE("skills: every Amazon skill casts and makes what its skills.txt row names") {
    SKILLS_TEST_REQUIRE_WORLD();
    SweepClass(0);
}

TEST_CASE("skills: every Sorceress skill casts and makes what its skills.txt row names") {
    SKILLS_TEST_REQUIRE_WORLD();
    SweepClass(1);
}

TEST_CASE("skills: every Necromancer skill casts and makes what its skills.txt row names") {
    SKILLS_TEST_REQUIRE_WORLD();
    SweepClass(2);
}

TEST_CASE("skills: every Paladin skill casts and makes what its skills.txt row names") {
    SKILLS_TEST_REQUIRE_WORLD();
    SweepClass(3);
}

TEST_CASE("skills: every Barbarian skill casts and makes what its skills.txt row names") {
    SKILLS_TEST_REQUIRE_WORLD();
    SweepClass(4);
}

TEST_CASE("skills: every Druid skill casts and makes what its skills.txt row names") {
    SKILLS_TEST_REQUIRE_WORLD();
    SweepClass(5);
}

TEST_CASE("skills: every Assassin skill casts and makes what its skills.txt row names") {
    SKILLS_TEST_REQUIRE_WORLD();
    SweepClass(6);
}
