// Redivivus' own code, not recovered from any Blizzard binary.
//
// Every monster and item row of skills.txt (charclass -1) cast by the first monstats.txt monster that
// has it (an Amazon when none does) in the Blood Moor at a skeleton turned good (D2Game Skills:
// SkillMonst, SkillEMonst and the shared SkillsServer handlers), each record held to its row's
// columns (sweep.h CheckRows).
#include "Redivivus/Server/test/engine/d2game_skills/sweep.h"

using namespace d2game_skills;

TEST_CASE("skills: every monster skill casts and makes what its skills.txt row names") {
    SKILLS_TEST_REQUIRE_WORLD();
    const std::vector<SweepRow> aRows = Sweep(-1, {});
    // skills.txt 1.14d: 357 rows, 7 x 30 of them class skills.
    CHECK(SkillCount() == 357);
    int nMonsterCast = 0;
    for (const SweepRow & t : aRows) {
        nMonsterCast += t.nCasterClass >= 0 ? 1 : 0;
    }
    CHECK(aRows.size() >= 140);
    CHECK(nMonsterCast > 100);
    CheckRows(aRows);
}
