// Redivivus' own code, not recovered from any Blizzard binary.
//
// The txt and spawn helpers of engine_world.h: TxtRowScope over skills, missiles and monstats rows,
// MonsterSpawnOverride for the disabled and the water-only monster classes, SetMonsterOwner and
// SpawnRoom, each checked to put the tables and the shared game back.
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Redivivus/Server/test/engine/engine_test.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/D2MissilesTxt.h"
#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/Monsters/Spawn.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Source/D2Headers/D2OriginalModes.h"

#include <string.h>

#include <stdexcept>
#include <vector>

using D2GamePlayersTest::TestPlayer;

namespace harness_overrides {

// monstats.txt: 5 Zombie (no minions, no SetBoss), 19 Fallen (SetBoss, minion1 itself), 230 firebeast and 334 mosquito nest (enabled 0), 247 frog demon
// (monstats2 SpawnCol 1).
constexpr int32_t kZombie = 5;
constexpr int32_t kFallen = 19;
constexpr int32_t kFireBeast = 230;
constexpr int32_t kMosquitoNest = 334;
constexpr int32_t kFrogDemon = 247;
// levels.txt Id 1 Rogue Encampment, Id 9 Cave Level 1.
constexpr int32_t kRogueEncampment = 1;
constexpr int32_t kCaveLevel1 = 9;

template <typename T>
std::vector<uint8_t> Bytes(const T * p) {
    return std::vector<uint8_t>((const uint8_t *)p, (const uint8_t *)p + sizeof(T));
}

// SpawnMonster with a plain class code goes through sSpawnMonsterWithCollisionObj and CreateMonster.
UNIT * Spawn(int32_t nClass) {
    d2game_units::World * w = d2game_units::GetWorld();
    return D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, nClass, w->nX, w->nY, MMODE_NEUTRAL);
}

}  // namespace harness_overrides

using namespace harness_overrides;

TEST_CASE("harness: TxtRowScope gives skills, missiles and monstats rows back, also on a throw") {
    ENGINE_TEST_REQUIRE_DATA();
    // Each table's Id column is the row number: skills.txt 36 Fire Bolt, missiles.txt 0 arrow.
    D2SkillsTxt * pSkill = EngineTest::SkillsRow(36);
    D2MissilesTxt * pMissile = EngineTest::MissilesRow(0);
    D2MonStatsTxt * pMonStats = EngineTest::MonStatsRow(kFallen);
    REQUIRE(pSkill != nullptr);
    REQUIRE(pMissile != nullptr);
    REQUIRE(pMonStats != nullptr);
    CHECK(pSkill->skill == 36);
    CHECK(pMissile->Missile == 0);
    CHECK(pMonStats->Id == kFallen);
    CHECK(EngineTest::SkillsRow(-1) == nullptr);
    CHECK(EngineTest::SkillsRow(D2Common::ITEMS::Items::sgptDataTable->nNumSkills) == nullptr);
    const std::vector<uint8_t> aSkill = Bytes(pSkill);
    const std::vector<uint8_t> aMissile = Bytes(pMissile);
    const std::vector<uint8_t> aMonStats = Bytes(pMonStats);
    {
        EngineTest::TxtRowScope<D2SkillsTxt> tSkill(pSkill);
        EngineTest::TxtRowScope<D2MissilesTxt> tMissile(pMissile);
        EngineTest::TxtRowScope<D2MonStatsTxt> tMonStats(pMonStats);
        REQUIRE(tSkill.Ok());
        tSkill->skill = 999;
        tMissile->Missile = 999;
        tMonStats.Row()->enabled = 0;
        CHECK(EngineTest::SkillsRow(36)->skill == 999);
        CHECK(EngineTest::MissilesRow(0)->Missile == 999);
        // CreateUnit refuses a monster whose enabled bit is clear.
        CHECK(Spawn(kFallen) == nullptr);
    }
    CHECK(Bytes(pSkill) == aSkill);
    CHECK(Bytes(pMissile) == aMissile);
    CHECK(Bytes(pMonStats) == aMonStats);
    try {
        EngineTest::TxtRowScope<D2SkillsTxt> tSkill(pSkill);
        memset(tSkill.Row(), 0xff, sizeof(D2SkillsTxt));
        throw std::runtime_error("a failed REQUIRE");
    } catch (const std::runtime_error &) {
    }
    CHECK(Bytes(pSkill) == aSkill);
    EngineTest::TxtRowScope<D2SkillsTxt> tNone(nullptr);
    CHECK_FALSE(tNone.Ok());
}

TEST_CASE("harness: MonsterSpawnOverride spawns the disabled and the water-only classes on land") {
    ENGINE_TEST_REQUIRE_DATA();
    REQUIRE(d2game_units::GetWorld() != nullptr);
    ::SGAMEDATA * pGame = d2game_units::GetWorld()->pGame;
    const std::set<std::pair<int32_t, uint32_t>> tBefore = EngineTest::GameUnits(pGame);
    D2MonStatsTxt * pFireBeast = EngineTest::MonStatsRow(kFireBeast);
    D2MonStats2Txt * pFrog2 = EngineTest::MonStats2Row(kFrogDemon);
    REQUIRE(pFireBeast != nullptr);
    REQUIRE(pFrog2 != nullptr);
    CHECK(pFireBeast->enabled == 0);
    CHECK(EngineTest::MonStatsRow(kMosquitoNest)->enabled == 0);
    CHECK((uint8_t)pFrog2->spawnCol == 1);
    const std::vector<uint8_t> aFireBeast = Bytes(pFireBeast);
    const std::vector<uint8_t> aFrog2 = Bytes(pFrog2);
    // CreateUnit refuses the disabled rows; CreateMonster finds no water floor tile in the Blood Moor
    // room for a SpawnCol 1 class (FindDiagonalNonCollisionCoords).
    CHECK(Spawn(kFireBeast) == nullptr);
    CHECK(Spawn(kMosquitoNest) == nullptr);
    CHECK(Spawn(kFrogDemon) == nullptr);
    {
        EngineTest::MonsterSpawnOverride tFireBeast(kFireBeast);
        EngineTest::MonsterSpawnOverride tNest(kMosquitoNest);
        EngineTest::MonsterSpawnOverride tFrog(kFrogDemon);
        REQUIRE(tFireBeast.Ok());
        CHECK((uint8_t)pFrog2->spawnCol == 0);
        UNIT * pBeast = Spawn(kFireBeast);
        UNIT * pNest = Spawn(kMosquitoNest);
        UNIT * pFrog = Spawn(kFrogDemon);
        REQUIRE(pBeast != nullptr);
        REQUIRE(pNest != nullptr);
        REQUIRE(pFrog != nullptr);
        CHECK((int32_t)pBeast->nClassId == kFireBeast);
        CHECK((int32_t)pNest->nClassId == kMosquitoNest);
        CHECK((int32_t)pFrog->nClassId == kFrogDemon);
        EngineTest::FreeUnitsExcept(pGame, tBefore);
    }
    CHECK(Bytes(pFireBeast) == aFireBeast);
    CHECK(Bytes(pFrog2) == aFrog2);
    CHECK(Spawn(kFireBeast) == nullptr);
    CHECK(Spawn(kFrogDemon) == nullptr);
    CHECK_FALSE(EngineTest::MonsterSpawnOverride(-1).Ok());
    CHECK(EngineTest::GameUnits(pGame) == tBefore);
}

TEST_CASE("harness: SetMonsterOwner makes both owner lookups find a monster or player owner") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "howner1");
    REQUIRE(tPlayer.Ok());
    REQUIRE(d2game_units::GetWorld() != nullptr);
    ::SGAMEDATA * pGame = d2game_units::GetWorld()->pGame;
    REQUIRE(pGame == tPlayer.pGame);
    const std::set<std::pair<int32_t, uint32_t>> tBefore = EngineTest::GameUnits(pGame);
    UNIT * pBoss = Spawn(kZombie);
    UNIT * pMinion = Spawn(kZombie);
    UNIT * pPet = Spawn(kZombie);
    REQUIRE(pBoss != nullptr);
    REQUIRE(pMinion != nullptr);
    REQUIRE(pPet != nullptr);
    // A plain spawn has no owner: AiGeneral::GetOwnerUnit needs the AI block's game (null until
    // AssignMinionOwner), SUnit::GetOwnerUnit the UNITFLAGEX_STOREOWNERINFO bit.
    CHECK(D2Game::Ai::AiGeneral::GetOwnerUnit(pMinion) == nullptr);
    CHECK(D2Game::UNIT::SUnit::GetOwnerUnit(pGame, pMinion) == nullptr);
    EngineTest::SetMonsterOwner(pGame, pMinion, pBoss);
    EngineTest::SetMonsterOwner(pGame, pPet, tPlayer.pUnit);
    CHECK(D2Game::Ai::AiGeneral::GetOwnerUnit(pMinion) == pBoss);
    CHECK(D2Game::UNIT::SUnit::GetOwnerUnit(pGame, pMinion) == pBoss);
    CHECK(((uint32_t)pMinion->eUnitFlagsEx & (uint32_t)UNITFLAGEX_STOREOWNERINFO) != 0);
    CHECK(D2Game::Ai::AiGeneral::GetOwnerUnit(pPet) == tPlayer.pUnit);
    CHECK(D2Game::UNIT::SUnit::GetOwnerUnit(pGame, pPet) == tPlayer.pUnit);
    // GetOwnerData reads the same AI block back (type and GUID of the owner).
    uint32_t nGuid = 0;
    int eType = -1;
    D2Game::Ai::AiGeneral::GetOwnerData(pMinion, &nGuid, &eType);
    CHECK(nGuid == UnitGetId(pBoss));
    CHECK(eType == UNIT_MONSTER);
    EngineTest::FreeUnitsExcept(pGame, tBefore);
    CHECK(EngineTest::GameUnits(pGame) == tBefore);
}

TEST_CASE("harness: SpawnRoom falls back to the level's entry room when no room is populated") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    const std::set<std::pair<int32_t, uint32_t>> tBefore = EngineTest::GameUnits(pGame);
    // A town has no populated level (GetLevelIdFromPopulatedRoom gives LEVEL_ID_NONE), so PopulatedRoom
    // gives nothing and SpawnRoom the entry room Dungeon::SpawnUnit picks.
    CHECK(EngineTest::PopulatedRoom(pGame, kRogueEncampment, nullptr, nullptr) == nullptr);
    int32_t nX = 0;
    int32_t nY = 0;
    bool bPopulated = true;
    ROOM * pTown = EngineTest::SpawnRoom(pGame, kRogueEncampment, &nX, &nY, &bPopulated);
    REQUIRE(pTown != nullptr);
    CHECK_FALSE(bPopulated);
    CHECK((int32_t)D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pTown) == kRogueEncampment);
    CHECK(D2Common::Collision::DungeonFindRoomGame(pTown, nX, nY) == pTown);
    UNIT * pMonster = D2Game::Monsters::Spawn::SpawnMonster(pGame, pTown, kFallen, nX, nY, MMODE_NEUTRAL);
    CHECK(pMonster != nullptr);
    EngineTest::FreeUnitsExcept(pGame, tBefore);
    // A level with a populated room takes PopulatedRoom's.
    ROOM * pCave = EngineTest::SpawnRoom(pGame, kCaveLevel1, &nX, &nY, &bPopulated);
    REQUIRE(pCave != nullptr);
    CHECK(bPopulated);
    CHECK((int32_t)D2Common::DUNGEON::Dungeon::GetLevelIdFromPopulatedRoom(pCave) == kCaveLevel1);
    CHECK(EngineTest::SpawnRoom(pGame, 0, &nX, &nY) == nullptr);
    CHECK(EngineTest::GameUnits(pGame) == tBefore);
}
