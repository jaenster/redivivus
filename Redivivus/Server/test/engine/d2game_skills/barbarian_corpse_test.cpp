// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Barbarian's corpse skills (Find Potion, Find Item, Grim Ward): each consumes the corpse it is
// cast on (UNIT_STATE_CORPSE_NOSELECT) and refuses one already used.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

using namespace d2game_skills;

namespace {

constexpr int kQuillRat = 63;
constexpr int kFindPotion = 131;
constexpr int kGrimWard = 150;
constexpr int kFindItem = 142;

}  // namespace

TEST_CASE("skills: the Barbarian corpse skills use their corpse up") {
    SKILLS_TEST_REQUIRE_WORLD();
    for (int nSkill : {kFindPotion, kGrimWard, kFindItem}) {
        CAPTURE(nSkill);
        FieldPlayer tPlayer(4, "SkillCorpse");
        REQUIRE(tPlayer.Ok());
        d2game_units::UnitScope tScope;
        const std::vector<bool> aBefore = States(tPlayer.Unit());
        UNIT * pCorpse = SpawnCorpse(tPlayer.Unit(), tPlayer.Unit(), kQuillRat, 2, 0);
        REQUIRE(pCorpse != nullptr);
        REQUIRE_FALSE(HasState(pCorpse, UNIT_STATE_CORPSE_NOSELECT));
        Aim(tPlayer.Unit(), pCorpse);
        const CastReport r = Cast(tPlayer.Unit(), nSkill, 5);
        CHECK(r.bStarted);
        CHECK(HasState(pCorpse, UNIT_STATE_CORPSE_NOSELECT));
        Uncast(tPlayer.Unit(), aBefore);
        tPlayer.Reset();
    }
}
