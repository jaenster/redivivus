// Redivivus' own code, not recovered from any Blizzard binary.
//
// SkillEMonst monster skills the sweeps' good-aligned targets never let land: an imp riding a siege
// beast (AttachToHost, DetachFromHost, SrvDoFuncAttachOrDetachFromHost), Impregnate on a hostile monster
// and the spawn when the pregnant monster dies (SrvDoFuncSetDeathSpawnState, OnDeathSpawnExpire). Expected
// values come from the decompiled branches (addresses on each case), monstats.txt and skills.txt.
#include "Redivivus/Server/test/engine/d2game_skills/sweep.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/Monsters/MONSTERS.h"
#include "Source/D2Game/Skills/SkillEMonst.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace d2game_skills;

namespace d2game_skills3_emon {

namespace EMon = D2Game::SKILLS::SkillEMonst;

// monstats.txt 1.14d: the imp (BaseId 0x1ec) and the siege beast (0x1b3) the code tests for.
constexpr int kImp = 0x1ec;
constexpr int kSiegeBeast = 0x1b3;
constexpr int kImpTeleport = 330;
constexpr int kImpregnate = 300;
constexpr uint32_t kTargetFlags = UNITFLAG_ISVALIDTARGET | UNITFLAG_CANBEATTACKED | UNITFLAG_TARGETABLE;

}  // namespace d2game_skills3_emon

using namespace d2game_skills3_emon;

TEST_CASE("skills3: an imp rides a siege beast and gets off it alive or dies under a tenth of its life") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "SkImpRide");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    UNIT * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    REQUIRE(d2game_units::MonStats(kImp)->BaseId == kImp);
    REQUIRE(d2game_units::MonStats(kSiegeBeast)->BaseId == kSiegeBeast);
    UNIT * pImp = SpawnNear(pUnit, kImp, 4, 0);
    UNIT * pBeast = SpawnNear(pUnit, kSiegeBeast, 0, 5);
    REQUIRE(pImp != nullptr);
    REQUIRE(pBeast != nullptr);
    // 0x005d18e0 AttachToHost: UNIT_STATE_ATTACHED, owner links both ways, untargetable.
    EMon::AttachToHost(pGame, pImp, pBeast, (eD2Skills)kImpTeleport, 1);
    CHECK(HasState(pImp, UNIT_STATE_ATTACHED));
    CHECK(D2Game::UNIT::SUnit::GetOwnerUnit(pGame, pImp) == pBeast);
    CHECK((pImp->eUnitFlags & kTargetFlags) == 0);
    // SrvDoFuncAttachOrDetachFromHost (0x005d1ab0) with an owner set: the imp gets off (DetachFromHost,
    // 0x005d19d0) at full life: no state, no owner, targetable again.
    Aim(pImp, nullptr, X(pUnit) + 2, Y(pUnit) - 2);
    CHECK(EMon::SrvDoFuncAttachOrDetachFromHost(pGame, pImp, (eD2Skills)kImpTeleport, 1) == 1);
    CHECK_FALSE(HasState(pImp, UNIT_STATE_ATTACHED));
    CHECK(D2Game::UNIT::SUnit::GetOwnerUnit(pGame, pImp) == nullptr);
    CHECK((pImp->eUnitFlags & kTargetFlags) == kTargetFlags);
    CHECK_FALSE(UnitIsDead(pImp));
    // Under 10 percent of its life the imp dies getting off.
    EMon::AttachToHost(pGame, pImp, pBeast, (eD2Skills)kImpTeleport, 1);
    REQUIRE(HasState(pImp, UNIT_STATE_ATTACHED));
    D2Common::Stats::StatsEx::SetUnitStat(pImp, STATS_HITPOINTS, Stat(pImp, STATS_MAXHP) / 20, 0);
    EMon::DetachFromHost(pGame, pImp, pBeast, kImpTeleport, 1);
    CHECK_FALSE(HasState(pImp, UNIT_STATE_ATTACHED));
    CHECK(UnitIsDead(pImp));
    // A skeleton is no imp: neither call does anything.
    UNIT * pSkeleton = SpawnNear(pUnit, 0, -3, 0);
    REQUIRE(pSkeleton != nullptr);
    EMon::AttachToHost(pGame, pSkeleton, pBeast, (eD2Skills)kImpTeleport, 1);
    CHECK_FALSE(HasState(pSkeleton, UNIT_STATE_ATTACHED));
    CHECK(D2Game::UNIT::SUnit::GetOwnerUnit(pGame, pSkeleton) == nullptr);
}

TEST_CASE("skills3: Impregnate marks a hostile monster pregnant and its death spawns the skill's summon") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "SkImpreg");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    UNIT * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    const int nCaster = MonsterWithSkill(kImpregnate);
    REQUIRE(nCaster >= 0);
    UNIT * pCaster = SpawnNear(pUnit, nCaster, 3, 0);
    UNIT * pTarget = SpawnNear(pUnit, 0, 0, 3);
    REQUIRE(pCaster != nullptr);
    REQUIRE(pTarget != nullptr);
    // CanImpregnateTarget (0x005d2140): a living monster, not pregnant, not good-aligned.
    REQUIRE(D2Common::Stats::StatsEx::StatsGetAlignment(pTarget) != 2);
    CHECK(EMon::CanImpregnateTarget(pCaster, pTarget));
    CHECK_FALSE(EMon::CanImpregnateTarget(pCaster, pUnit));
    Aim(pCaster, pTarget);
    // SrvDoFuncSetDeathSpawnState (0x005d2250): UNIT_STATE_PREGNANT with OnDeathSpawnExpire, no length.
    CHECK(EMon::SrvDoFuncSetDeathSpawnState(pGame, pCaster, (eD2Skills)kImpregnate, 1) == 1);
    REQUIRE(HasState(pTarget, UNIT_STATE_PREGNANT));
    CHECK_FALSE(EMon::CanImpregnateTarget(pCaster, pTarget));
    D2StatListExStrc * pList = D2Common::Stats::StatsEx::GetStatsByState(pTarget, UNIT_STATE_PREGNANT);
    REQUIRE(pList != nullptr);
    CHECK(D2Common::Stats::StatsEx::GetExpireFrame(pList) == 0);
    // Alive, the expiry only takes the state off (OnDeathSpawnExpire, 0x005d21b0, spawns for a dead unit only).
    const UnitSet tBefore = d2game_units::AllUnits();
    EMon::OnDeathSpawnExpire(pTarget, UNIT_STATE_PREGNANT, pList);
    CHECK_FALSE(HasState(pTarget, UNIT_STATE_PREGNANT));
    CHECK(d2game_units::AllUnits().size() == tBefore.size());
    // Dead: one monster of the skill's summon column (0x227 when it has none) beside it, through
    // SpawnMonsterBase, which spawns only in a populated level's room (a Cold Plains one here) and
    // takes the level's variant of the class (GetMonsterBaseId).
    int nX = 0;
    int nY = 0;
    ROOM * pRoom = EngineTest::PopulatedRoom(pGame, LEVEL_ColdPlains, &nX, &nY);
    REQUIRE(pRoom != nullptr);
    UNIT * pVictim = D2Game::Monsters::Spawn::SpawnMonster(pGame, pRoom, 0, nX, nY, MMODE_NEUTRAL);
    REQUIRE(pVictim != nullptr);
    Aim(pCaster, pVictim);
    REQUIRE(EMon::SrvDoFuncSetDeathSpawnState(pGame, pCaster, (eD2Skills)kImpregnate, 1) == 1);
    pList = D2Common::Stats::StatsEx::GetStatsByState(pVictim, UNIT_STATE_PREGNANT);
    REQUIRE(pList != nullptr);
    D2Game::UNIT::SUnitDmg::KillMonster(pGame, pVictim, pUnit, 1);
    REQUIRE(UnitIsDead(pVictim));
    // The death freed the victim's state lists (RecalcAfterRemove, FreeAnyStatList), so the expiry
    // gets a live Impregnate list in their place: the target's, pregnant again. OnDeathSpawnExpire
    // reads only its skill id.
    Aim(pCaster, pTarget);
    REQUIRE(EMon::SrvDoFuncSetDeathSpawnState(pGame, pCaster, (eD2Skills)kImpregnate, 1) == 1);
    pList = D2Common::Stats::StatsEx::GetStatsByState(pTarget, UNIT_STATE_PREGNANT);
    REQUIRE(pList != nullptr);
    REQUIRE(D2Common::Stats::StatsEx::GetSkillId(pList) == (eD2Skills)kImpregnate);
    const int nSummonRow = SkillTxt(kImpregnate)->wSummon > 0 ? SkillTxt(kImpregnate)->wSummon : 0x227;
    const int nSummon = D2Common::Monsters::MONSTERS::GetMonsterBaseId(D2Common::Units::UnitGetRoom(pVictim), nSummonRow);
    const UnitSet tDead = d2game_units::AllUnits();
    EMon::OnDeathSpawnExpire(pVictim, UNIT_STATE_PREGNANT, pList);
    int nSpawned = 0;
    for (const auto & k : d2game_units::AllUnits()) {
        if (!tDead.count(k) && k.first == UNIT_MONSTER) {
            UNIT * p = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, k.second);
            nSpawned += p && (int)p->nClassId == nSummon ? 1 : 0;
        }
    }
    CHECK(nSpawned == 1);
}
