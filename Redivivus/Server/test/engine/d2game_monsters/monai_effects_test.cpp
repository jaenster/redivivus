// Redivivus' own code, not recovered from any Blizzard binary.
//
// The unique-monster and death effects of Monster/Monsters: lightning-enchanted bolts, the bug
// lightning and cold death rings, the amplify-damage curse, each run on a monster beside a player in
// the Blood Moor and checked against the decompiled loops and skills.txt.
#include "Redivivus/Server/test/engine/d2game_monsters/monai_world.h"

#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Game/Monster/Monsters.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace d2game_monsters;
using namespace d2game_units;

namespace {

int MissilesOf(UNIT * pOwner, int nMissile) {
    int n = 0;
    for (UNIT * p : UnitsOfType(UNIT_MISSILE)) {
        if (p->eOwnerType == UNIT_MONSTER && p->nOwnerGUID == pOwner->dwId && p->nClassId == nMissile) {
            n++;
        }
    }
    return n;
}

// monstats.txt row 0, skeleton1, three tiles east of the arena's player.
UNIT * Skeleton(Arena & tArena) {
    const POINT tAt = Coords(tArena.Player());
    return D2Game::Monsters::Spawn::SpawnMonster(GetWorld()->pGame, D2Common::Units::UnitGetRoom(tArena.Player()), 0, tAt.x + 3, tAt.y, MMODE_NEUTRAL);
}

}  // namespace

TEST_CASE("monai: a lightning-enchanted burst fires eight bolts at most once in ten frames") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Arena tArena;
    REQUIRE(tArena.Ok());
    ResetSeed(0xc001);
    tArena.Run(12);
    UNIT * pMon = Skeleton(tArena);
    REQUIRE(pMon != nullptr);
    ::SGAMEDATA * pGame = GetWorld()->pGame;
    // CastLightningUniqueBolts (1.14d mac 0x001e777a): nothing without the trigger.
    D2Game::Monsters::CastLightningUniqueBolts(pGame, pMon, 0, 0);
    CHECK(MissilesOf(pMon, MISSILE_LIGHTUNIQUE) == 0);
    // With it, ten or more frames after the last burst: two charged bolts for each of four directions,
    // and the burst flag 0x100 of the monster type set.
    D2Game::Monsters::CastLightningUniqueBolts(pGame, pMon, 0, 1);
    CHECK(MissilesOf(pMon, MISSILE_LIGHTUNIQUE) == 8);
    CHECK((pMon->uTypeData.ptMonsterInfo->eMonsterType & 0x100) != 0);
    // Again in the same frame: no bolts, the flag cleared.
    D2Game::Monsters::CastLightningUniqueBolts(pGame, pMon, 0, 1);
    CHECK(MissilesOf(pMon, MISSILE_LIGHTUNIQUE) == 8);
    CHECK((pMon->uTypeData.ptMonsterInfo->eMonsterType & 0x100) == 0);
}

TEST_CASE("monai: the bug lightning death burst fires two bolts in each of four directions") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Arena tArena;
    REQUIRE(tArena.Ok());
    ResetSeed(0xc002);
    UNIT * pMon = Skeleton(tArena);
    REQUIRE(pMon != nullptr);
    // BugLightningDeathBolts (1.14d mac 0x001e7c96): MISSILE_BUGLIGHTNING, 4 x 2.
    D2Game::Monsters::BugLightningDeathBolts(GetWorld()->pGame, pMon, 0, 0);
    CHECK(MissilesOf(pMon, MISSILE_BUGLIGHTNING) == 8);
}

TEST_CASE("monai: the cold death ring is a ring of cold unique missiles only when triggered") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Arena tArena;
    REQUIRE(tArena.Ok());
    ResetSeed(0xc003);
    UNIT * pMon = Skeleton(tArena);
    REQUIRE(pMon != nullptr);
    D2Game::Monsters::DeathMissileRing(GetWorld()->pGame, pMon, 0, 0);
    CHECK(MissilesOf(pMon, MISSILE_COLDUNIQUE) == 0);
    D2Game::Monsters::DeathMissileRing(GetWorld()->pGame, pMon, 0, 1);
    // CreateMissileRing: one missile per direction of the ring.
    CHECK(MissilesOf(pMon, MISSILE_COLDUNIQUE) > 1);
}

TEST_CASE("monai: the amplify damage curse puts the skills.txt target state on the player") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Arena tArena;
    REQUIRE(tArena.Ok());
    ResetSeed(0xc004);
    UNIT * pMon = Skeleton(tArena);
    REQUIRE(pMon != nullptr);
    D2SkillsTxt * pSkill = D2Common::ITEMS::Items::sgptDataTable->pTxtSkills + SKILL_AMPLIFYDAMAGE;
    // skills.txt Amplify Damage: auratargetstate amplifydamage.
    REQUIRE(pSkill->wAuraTargetState == UNIT_STATE_AMPLIFYDAMAGE);
    CHECK(!D2Common::DATATBLS::ItemStats::StatsGetState(tArena.Player(), UNIT_STATE_AMPLIFYDAMAGE));
    D2Game::Monsters::ApplyAmplifyDamageCurse(GetWorld()->pGame, pMon, tArena.Player(), 3);
    CHECK(D2Common::DATATBLS::ItemStats::StatsGetState(tArena.Player(), UNIT_STATE_AMPLIFYDAMAGE));
    // The state ends after its skills.txt duration (auralencalc frames): long gone after 30 s.
    tArena.Run(750);
    CHECK(!D2Common::DATATBLS::ItemStats::StatsGetState(tArena.Player(), UNIT_STATE_AMPLIFYDAMAGE));
}

TEST_CASE("monai: a corpse explosion beside a player burns it with physical and fire damage") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Arena tArena;
    REQUIRE(tArena.Ok());
    ResetSeed(0xc005);
    UNIT * pMon = Skeleton(tArena);
    REQUIRE(pMon != nullptr);
    const int nBefore = Stat(tArena.Player(), STATS_HITPOINTS);
    // CorpseExplode (1.14d mac 0x001e6e99): a Monstercorpseexplode missile at the corpse, then area
    // damage of radius difficulty + 4 rolled from 60..100% of the scaled max hp (less a quarter on
    // normal), as both physical and fire. The player stands three tiles away.
    D2Game::Monsters::CorpseExplode(GetWorld()->pGame, pMon, 0, 0);
    CHECK(MissilesOf(pMon, MISSILE_MONSTERCORPSEEXPLODE) == 1);
    CHECK(Stat(tArena.Player(), STATS_HITPOINTS) < nBefore);
}
