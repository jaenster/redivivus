// Redivivus' own code, not recovered from any Blizzard binary.
//
// Monster mode helpers of MonsterMode.cpp and Create.cpp called directly: the stored path overrides,
// the skill-3 and death mode updates, the siege beast's death hand-off to its owner
// (MonmodeOwnerCastOrDie) and the unit node lookup of the party flags.
#include "Redivivus/Server/test/engine/d2game_ai4/ai4_world.h"

#include "Source/D2Game/Game/Targets.h"
#include "Source/D2Game/Monster/Create.h"
#include "Source/D2Game/Monster/MonsterMode.h"
#include "Source/D2Game/Unit/SUnitDmg.h"
#include "Source/D2Headers/D2MaxPlayers.h"

using namespace d2game_ai4;

namespace {

namespace MM = D2Game::Monster::MonsterMode;

// monstats.txt rows: zombie1, sandleaper1 (BaseId 78, the one IsSandLeaper takes), siegebeast1
// (BaseId 441 MonsterUnitBeast: Skill1 Siege Beast Stomp in Sk1mode A2).
constexpr int kZombie = 5;
constexpr int kSandLeaper = 78;
constexpr int kSiegeBeast = 441;
// doomknight1: monstats2 doomknight1 has an S3 animation (mS3 1).
constexpr int kDoomKnight = 310;

void ToMode(::SGAMEDATA * pGame, D2UnitStrc * p, uint32_t nMode) {
    D2Game::UNIT::SUnit::FreeCombatAndChangeAnimMode(pGame, p, nMode);
}

}  // namespace

TEST_CASE("ai4 mode: the stored path overrides keep the nonzero parts and reset to zero") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4mod1");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kZombie, 4, 0, 0x4501);
    REQUIRE(pMon != nullptr);
    D2MonsterPathParamStrc * pParam = MM::GetAiParamFromUnit(pMon);
    REQUIRE(pParam != nullptr);
    // SetPathOverrides (0x005a6380 area) writes each part only when nonzero; GetStoredPosition reads
    // the three back; ResetEngagedCombatAndStats zeroes them.
    MM::SetPathOverrides(pParam, 7, 0x55, 3);
    int32_t nX = -1;
    int32_t nY = -1;
    uint8_t nSteps = 0xff;
    MM::GetStoredPosition(pParam, &nX, &nY, &nSteps);
    CHECK(nX == 7);
    CHECK(nY == 0x55);
    CHECK(nSteps == 3);
    MM::SetPathOverrides(pParam, 0, 0, 9);
    MM::GetStoredPosition(pParam, &nX, &nY, &nSteps);
    CHECK(nX == 7);
    CHECK(nY == 0x55);
    CHECK(nSteps == 9);
    MM::ResetEngagedCombatAndStats(pMon);
    MM::GetStoredPosition(pParam, &nX, &nY, &nSteps);
    CHECK(nX == 0);
    CHECK(nY == 0);
    CHECK(nSteps == 0);
    // A missile or no unit has no path parameters.
    CHECK(MM::GetAiParamFromUnit(nullptr) == nullptr);
    CHECK(MM::GetAiParamFromUnit(f.Player()) == nullptr);
    // Unknown1 (mac 001da7xx) adds 0x14.
    CHECK(MM::Unknown1(5) == 0x19);
    CHECK(MM::Unknown1(-0x14) == 0);
    f.Free(pMon);
}

TEST_CASE("ai4 mode: skill 3 plays its cycle out and goes on to skill 4") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4mod2");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kDoomKnight, 4, 1, 0x4502);
    REQUIRE(pMon != nullptr);
    ::SGAMEDATA * pGame = f.Game();
    // MonmodeUpdateSkill3 (mac 001dcc63): one frame per call, Skill4 (0xb) at the cycle's end.
    ToMode(pGame, pMon, kModeSkill3);
    REQUIRE(Mode(pMon) == kModeSkill3);
    int nCalls = 0;
    while (Mode(pMon) == kModeSkill3 && nCalls < 512) {
        CHECK(MM::MonmodeUpdateSkill3(pGame, pMon) == 1);
        nCalls++;
    }
    CHECK(Mode(pMon) == kModeSkill4);
    CHECK(nCalls >= 1);
    CHECK(nCalls < 512);
    ToNeutral(pGame, pMon);
    f.Free(pMon);
}

TEST_CASE("ai4 mode: the death update ends at once, a sand leaper's only at its cycle end") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4mod3");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    // MonmodeUpdateDeath (mac 001dc90c): not a sand leaper (IsSandLeaper, BaseId 0x4e) goes to Dead
    // (0xc) on the first call.
    D2UnitStrc * pZombie = f.Spawn(kZombie, 4, -1, 0x4503);
    REQUIRE(pZombie != nullptr);
    ToMode(pGame, pZombie, kModeDeath);
    CHECK(MM::MonmodeUpdateDeath(pGame, pZombie) == 1);
    CHECK(Mode(pZombie) == kModeDead);
    // A sand leaper plays its death cycle out first.
    D2UnitStrc * pLeaper = f.Spawn(kSandLeaper, -4, 1, 0x4504);
    REQUIRE(pLeaper != nullptr);
    REQUIRE(D2Common::Monsters::MONSTERS::IsSandLeaper(pLeaper, 0));
    ToMode(pGame, pLeaper, kModeDeath);
    int nCalls = 0;
    while (Mode(pLeaper) == kModeDeath && nCalls < 512) {
        CHECK(MM::MonmodeUpdateDeath(pGame, pLeaper) == 1);
        nCalls++;
    }
    CHECK(Mode(pLeaper) == kModeDead);
    CHECK(nCalls > 1);
    f.Free(pLeaper);
    f.Free(pZombie);
}

TEST_CASE("ai4 mode: a dead siege beast's owner stomps where it stands, or dies with a pet beast") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4mod4");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    D2UnitStrc * pBeast = f.Spawn(kSiegeBeast, 5, 0, 0x4505);
    D2UnitStrc * pOwner = f.Spawn(kSiegeBeast, -5, 0, 0x4506);
    REQUIRE(pBeast != nullptr);
    REQUIRE(pOwner != nullptr);
    // No owner: nothing happens (MonmodeOwnerCastOrDie returns on a null monstats row).
    MM::MonmodeOwnerCastOrDie(pGame, pBeast);
    CHECK(Mode(pOwner) == kModeNeutral);
    // A hostile beast (alignment 0) with a free spot by the owner: the owner casts its Skill1 in
    // Sk1mode at its own position and its AI timer is removed.
    EngineTest::SetMonsterOwner(pGame, pBeast, pOwner);
    REQUIRE(D2Game::UNIT::SUnit::GetOwnerUnit(pGame, pBeast) == pOwner);
    REQUIRE(D2Common::Stats::StatsEx::StatsGetAlignment(pBeast) == 0);
    MM::MonmodeOwnerCastOrDie(pGame, pBeast);
    CHECK(Mode(pOwner) == SkMode(pOwner, 1));
    CHECK(CastSkill(pOwner) == Skill(pOwner, 1));
    CHECK(ThinkIn(pGame, pOwner) == -1);
    CHECK_FALSE(UnitIsDead(pOwner));
    // A beast on the players' side (alignment 2) kills its owner instead.
    ToNeutral(pGame, pOwner);
    D2Game::UNIT::SUnit::SetAlignment(pBeast, 2, 0);
    MM::MonmodeOwnerCastOrDie(pGame, pBeast);
    CHECK(UnitIsDead(pOwner));
    f.Free(pBeast);
    f.Free(pOwner);
}

TEST_CASE("ai4 mode: the party slot lookup finds a unit's node and sets and clears its flags") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4mod5");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    D2UnitStrc * pA = f.Spawn(kZombie, 3, 3, 0x4507);
    D2UnitStrc * pB = f.Spawn(kZombie, -3, 3, 0x4508);
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    namespace Create = D2Game::Monster::Create;
    // Not on a node table (nNodeTableIndex 0xb): no slot.
    REQUIRE(pA->nNodeTableIndex == D2_UNIT_NODES_NONE);
    CHECK(Create::FindUnitInPartySlot(pA, pGame) == nullptr);
    CHECK(Create::FindUnitInPartySlot(nullptr, pGame) == nullptr);
    CHECK(Create::FindUnitInPartySlot(pA, nullptr) == nullptr);
    // AddNodeToTable (Targets 0x005xxxxx, mac 001b49d2) pushes a node on table 8 or 9; the lookup walks
    // that table's pPrev chain from the head.
    D2UnitNodeStrc * pHead8 = pGame->pUnitNodes[D2_UNIT_NODES_GOOD];
    D2Game::GAME::Targets::AddNodeToTable(pGame, pA, nullptr, D2_UNIT_NODES_GOOD);
    D2Game::GAME::Targets::AddNodeToTable(pGame, pB, nullptr, D2_UNIT_NODES_GOOD);
    REQUIRE(pA->nNodeTableIndex == D2_UNIT_NODES_GOOD);
    D2UnitNodeStrc * pNodeB = pGame->pUnitNodes[D2_UNIT_NODES_GOOD];
    REQUIRE(pNodeB != nullptr);
    D2UnitNodeStrc * pNodeA = pNodeB->pPrev;
    REQUIRE(pNodeA != nullptr);
    CHECK((void *)Create::FindUnitInPartySlot(pB, pGame) == (void *)pNodeB);
    CHECK((void *)Create::FindUnitInPartySlot(pA, pGame) == (void *)pNodeA);
    // SetClearPartyFlags ORs the mask into the node's second word and clears it again.
    Create::SetClearPartyFlags(pGame, pA, 0x14, 1);
    CHECK((uintptr_t)pNodeA->pUnknown == 0x14);
    CHECK(pNodeB->pUnknown == nullptr);
    Create::SetClearPartyFlags(pGame, pA, 0x4, 0);
    CHECK((uintptr_t)pNodeA->pUnknown == 0x10);
    Create::SetClearPartyFlags(pGame, pA, 0x10, 0);
    CHECK(pNodeA->pUnknown == nullptr);
    // A unit off the tables is left alone.
    Create::SetClearPartyFlags(pGame, f.Player(), 0x1, 1);
    Create::SetClearPartyFlags(nullptr, pA, 0x1, 1);
    CHECK(pNodeA->pUnknown == nullptr);
    D2Game::GAME::Targets::MonsterFreeUnitNodes(pGame, pB);
    D2Game::GAME::Targets::MonsterFreeUnitNodes(pGame, pA);
    CHECK(pGame->pUnitNodes[D2_UNIT_NODES_GOOD] == pHead8);
    f.Free(pA);
    f.Free(pB);
}
