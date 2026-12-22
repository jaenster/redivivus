// Redivivus' own code, not recovered from any Blizzard binary. See PandemoniumEvent.h.

#include "Redivivus/Server/PandemoniumEvent.h"
#include "Redivivus/Server/PandemoniumRules.h"
#include "Redivivus/Server/ServerInternal.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Client/Unit/Monster.h"
#include "Source/D2Client/Unit/Object.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/Drlg/Preset.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/Ai/D2AiGeneralStrc.h"
#include "Source/D2Game/Monster/Ai/AI.h"
#include "Source/D2Game/Monster/Ai/Baal.h"
#include "Source/D2Game/Monster/Monster.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Game/Skills/SkillsServer.h"
#include "Source/D2Game/Unit/SUnit.h"

namespace Redivivus::PandemoniumEvent {

namespace {

namespace AI = D2Game::Monster::AI;
namespace AiGeneral = D2Game::Ai::AiGeneral;
namespace Units = D2Common::Units;
namespace SUnit = D2Game::UNIT::SUnit;
using Rules::Boss;
using Rules::Census;

constexpr int32_t kAnchorCommand = 10;    // where the boss was made, as the Act IV and V bosses keep it
constexpr int32_t kRedPortal = 0x3c;      // objects.txt
constexpr int32_t kPortalBlocked = 0x3e01;  // SpawnPortal's own two masks
constexpr int32_t kPortalFieldBlocked = 0xc01;
constexpr int32_t kWall = 1;              // what stops a walking player
constexpr int32_t kCannotDoThat = 0x14;   // the refusal the cow portal's output plays
constexpr int32_t kCainCage = 0x1a;       // objects.txt: Uber Tristram's bosses
constexpr int32_t kBossChest = 0x18d;     // objects.txt: Matron's Den's and Furnace of Pain's
constexpr int32_t kSandsNotCounted = 0x192;

volatile LONG s_bEnabled = 0;

// The portals each game has open. SGAMEDATA is the 1.14d layout and has no field for them.
struct Opened {
    ::SGAMEDATA * pGame;
    uint32_t nPortals;
    Opened * pNext;
};
Opened * s_pOpened = nullptr;
Server::Lock s_tOpenedLock;

void SetOpened(::SGAMEDATA * pGame, uint32_t nPortal) {
    Server::LockGuard tLock(s_tOpenedLock);
    for (Opened * p = s_pOpened; p; p = p->pNext) {
        if (p->pGame == pGame) {
            p->nPortals |= nPortal;
            return;
        }
    }
    s_pOpened = new Opened{pGame, nPortal, s_pOpened};
}

int32_t Roll(D2UnitStrc * pUnit, int32_t nLimit) {
    return (int32_t)D2_SeedRollLimited(&pUnit->sSeed, nLimit);
}

eD2LevelId LevelOf(D2UnitStrc * pUnit) {
    D2RoomStrc * pRoom = Units::UnitGetRoom(pUnit);
    return pRoom ? D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) : LEVEL_None;
}

// The monsters in the rooms around pCentre, by kind.
Census TakeCensus(::SGAMEDATA * pGame, D2UnitStrc * pCentre, int32_t nMaxDistance) {
    Census tCensus;
    tCensus.nMaxDistance = nMaxDistance;
    AI::ForEach(pGame, pCentre, (D2MonsterAiParameterStruct *)&tCensus,
                (fpMonsterAiForEach)&AI::CountNearbyMinionsByClass, 0);
    return tCensus;
}

// Diablo's and Baal's census: around the target, or the boss without one, and whether he is alone.
Census TakeBossCensus(::SGAMEDATA * pGame, D2UnitStrc * pUnit, D2UnitStrc * pTarget, Boss eBoss, bool * pbAlone) {
    const Census tFirst = TakeCensus(pGame, pTarget ? pTarget : pUnit, 0x7fffffff);
    if (Rules::TakesSecondCensus(tFirst, pTarget != nullptr, eBoss)) {
        const Census tSecond = TakeCensus(pGame, pUnit, 0x7fffffff);
        *pbAlone = Rules::IsAlone(tFirst, &tSecond, true, eBoss);
    } else {
        *pbAlone = Rules::IsAlone(tFirst, nullptr, pTarget != nullptr, eBoss);
    }
    return tFirst;
}

// ThinkBaalCrab's (0x005fcfe0) anchor: the command that keeps where the boss was made.
D2MonsterAiCmdStrc * Anchor(::SGAMEDATA * pGame, D2UnitStrc * pUnit) {
    D2MonsterAiCmdStrc * pAnchor = AiGeneral::FindMonsterAiCmd(pUnit, kAnchorCommand, 0);
    if (!pAnchor) {
        D2MonsterAiCmdStrc tCommand = {};
        tCommand.nCmdArg[0] = kAnchorCommand;
        tCommand.nCmdArg[1] = Units::GetXPosFromDynamicPathUnit(pUnit);
        tCommand.nCmdArg[2] = Units::GetYPosFromDynamicPathUnit(pUnit);
        AiGeneral::CreateAiCmdAndFill(pGame, pUnit, &tCommand);
        pAnchor = AiGeneral::FindMonsterAiCmd(pUnit, kAnchorCommand, 0);
    }
    return pAnchor;
}

int32_t BaalDecideAction(::SGAMEDATA * pGame, D2AiGeneralStrc * pAiGeneral, D2UnitStrc * pUnit, D2UnitStrc * pTarget,
                         int32_t nScore, int32_t nCandidates) {
    if (pAiGeneral->nArgs[0]) {
        return pAiGeneral->nArgs[0];
    }
    if (!pTarget) {
        if (D2Common::Collision::CheckCollisionBlockPlayerType(Units::UnitGetRoom(pUnit), Units::GetXPosFromDynamicPathUnit(pUnit),
                                                               Units::GetYPosFromDynamicPathUnit(pUnit),
                                                               COLLISION_PATTERN_BIG_UNIT_PRESENCE, 0x40)) {
            return 4;
        }
        return Roll(pUnit, 100) < 8 ? 9 : 1;
    }

    Rules::BaalFacts f;
    f.bMelee = Units::IsInMeleeRange(pUnit, pTarget, 0) != 0;
    f.bClear = AI::CollisionWithWall(pUnit, pTarget) != 0;
    f.bTargetCold = D2Common::DATATBLS::ItemStats::StatsGetState(pTarget, STATE_cold) != 0;
    f.bTargetFeared = AI::Baal::HasPowerfulSkill(pTarget) != 0;
    f.nLife = Units::GetCurrentLifePercentage(pUnit);
    f.nTargetLife = Units::GetCurrentLifePercentage(pTarget);
    f.nDistance = AI::GetDistance(pUnit, pTarget);
    f.nTargetDistance = AI::GetDistance(pTarget, pUnit);
    f.nCandidates = nCandidates;
    f.nScore = nScore;
    f.nClones = pAiGeneral->nArgs[1];
    D2MonsterLevelDataStrc tLevel = {};
    D2Game::Monster::InitLevelDifficultyScaling(pGame, &tLevel, Units::UnitGetRoom(pUnit), pUnit);
    f.nPlayers = (int32_t)tLevel.nDifficulty;
    int32_t anWeights[16];
    Rules::BaalWeights(f, anWeights);
    return AI::Baal::SelectWeightedAction(anWeights, 16, pUnit);
}

// The aura state of the boss's eighth skill, -1 when he has no such skill or it has no aura.
int32_t AuraState(const D2MonStatsTxt * pMonStats) {
    const int32_t nSkill = pMonStats->aSkill[7];
    if (nSkill < 0 || nSkill >= D2Common::ITEMS::Items::sgptDataTable->nTxtSkillsCount) {
        return -1;
    }
    return D2Common::ITEMS::Items::sgptDataTable->pTxtSkills[nSkill].aurastate;
}

// A boss made as a preset monster is, at (nX, nY) in the room.
void SpawnBoss(::SGAMEDATA * pGame, D2RoomStrc * pRoom, int32_t nClassId, int32_t nX, int32_t nY) {
    D2PresetUnitStrc tPreset = {};
    tPreset.nMode = 1;
    tPreset.nClassId = nClassId;
    tPreset.eType = UNIT_MONSTER;
    tPreset.nPosX = nX;
    tPreset.nPosY = nY;
    SUnit::SpawnPresetUnit(pGame, pRoom, &tPreset);
}

// Whether a red portal of the player's level stands so close to the place that it would cover one there.
bool CoversPortal(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, const POINT & ptPlace) {
    const eD2LevelId eLevel = LevelOf(pPlayer);
    for (D2UnitStrc * pFirst : pGame->pUnitList[UNIT_OBJECT]) {
        for (D2UnitStrc * p = pFirst; p; p = SUnit::GetNextUnit(p)) {
            if ((int32_t)p->nClassId == kRedPortal && LevelOf(p) == eLevel &&
                Rules::Covers(ptPlace.x - Units::GetXPosFromDynamicPathUnit(p), ptPlace.y - Units::GetYPosFromDynamicPathUnit(p))) {
                return true;
            }
        }
    }
    return false;
}

// Where the player's next portal goes: where CubeSpecialOutputCowPortal (0x00594140) puts its own, unless
// that covers another red portal. This is a deliberate difference from 1.14d. There a portal's cells carry
// 0x8000 (0x006209d0), which neither that search (0x400) nor SpawnPortal's (0x0056d130: 0x3e01) looks
// for, so portals opened from one spot land on each other; only the top one can be clicked, and the
// keys of the others would be lost. The next place around him is taken instead, one he can walk
// to in a straight line. Null when there is none: the recipe is refused and the ingredients stay.
D2RoomStrc * PortalPlace(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, POINT * pPlace) {
    POINT ptPlayer;
    Units::GetCoords(pPlayer, &ptPlayer);
    D2RoomStrc * pPlayerRoom = Units::UnitGetRoom(pPlayer);
    D2RoomStrc * pFirstRoom = nullptr;
    POINT ptFirst = ptPlayer;
    D2Game::Quests::QUESTS::FindSpawnableLocation(pPlayerRoom, &ptFirst, 3, 0x400, &pFirstRoom, 4, 100);
    *pPlace = ptFirst;
    if (!pFirstRoom || !CoversPortal(pGame, pPlayer, ptFirst)) {
        return pFirstRoom;
    }
    for (int32_t nRing = 1; nRing <= Rules::kPortalRings; nRing++) {
        for (const auto & anStep : Rules::kPortalSteps) {
            POINT ptTry = {ptPlayer.x + anStep[0] * nRing * Rules::kPortalSpacing, ptPlayer.y + anStep[1] * nRing * Rules::kPortalSpacing};
            D2RoomStrc * pRoom = D2Common::Collision::DungeonFindRoomGame(pPlayerRoom, ptTry.x, ptTry.y);
            if (!pRoom || D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) != LevelOf(pPlayer)) {
                continue;
            }
            pRoom = D2Common::Collision::GetFreeCoordinatesWithFieldCoords(pRoom, &ptTry, &ptTry, 3, kPortalBlocked, kPortalFieldBlocked, 0);
            POINT ptFrom = ptPlayer;
            POINT ptTo = ptTry;
            if (pRoom && !CoversPortal(pGame, pPlayer, ptTry) &&
                !D2Common::Collision::TestCollision(pPlayerRoom, &ptFrom, &ptTo, kWall)) {  // 0: nothing in the way
                *pPlace = ptTry;
                return pRoom;
            }
        }
    }
    return nullptr;
}

// A red portal beside the player to eLevel, made as CubeSpecialOutputCowPortal makes its own.
bool OpenPortal(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, eD2LevelId eLevel) {
    POINT ptPortal;
    D2RoomStrc * pPortalRoom = PortalPlace(pGame, pPlayer, &ptPortal);
    D2UnitStrc * pPortal = nullptr;
    if (!pPortalRoom || !D2Game::SKILLS::SkillsServer::SpawnPortal(pGame, pPlayer, pPortalRoom, ptPortal.x, ptPortal.y,
                                                                   eLevel, &pPortal, kRedPortal, 0)) {
        return false;
    }
    if (pPortal) {
        // The level the client names the portal after. The object's init (0x0054fe70) takes it from the
        // level the portal stands in, and for Harrogath that is Nihlathak's Temple.
        pPortal->pUnitData.pUnitDataObject->nShrineId = (uint8_t)eLevel;
    }
    return true;
}

BOOL Refuse(D2UnitStrc * pPlayer) {
    SUnit::InitUpdateEventAttachEventSound(pPlayer, kCannotDoThat, pPlayer);
    return 0;
}

bool InHellHarrogath(::SGAMEDATA * pGame, D2UnitStrc * pPlayer) {
    return pGame->nDifficulty == 2 && LevelOf(pPlayer) == LEVEL_Harrogath;
}

}  // namespace

bool Enabled() {
    return s_bEnabled != 0;
}

void SetEnabled(bool bEnabled) {
    s_bEnabled = bEnabled;
}

void ThinkMephisto(::SGAMEDATA * pGame, D2UnitStrc * pUnit, D2AiParamStrc * pAiParam) {
    if (!Enabled()) {
        return;
    }
    D2UnitStrc * pTarget = pAiParam->pTarget;
    const Census tFirst = TakeCensus(pGame, pTarget ? pTarget : pUnit, 0x7fffffff);
    bool bSpawn;
    if (Rules::TakesSecondCensus(tFirst, pTarget != nullptr, Boss::Mephisto)) {
        const Census tSecond = TakeCensus(pGame, pUnit, 0);
        bSpawn = Rules::MephistoSpawns(tFirst, &tSecond);
    } else {
        bSpawn = Rules::MephistoSpawns(tFirst, nullptr);
    }
    if (bSpawn) {
        AI::UberBossSpawnMinion(pGame, pUnit, AI::BaalFindRandomTargetPlayer(pGame, pUnit));
    }
    AI::ThinkMephisto(pGame, pUnit, pAiParam);
}

void ThinkDiablo(::SGAMEDATA * pGame, D2UnitStrc * pUnit, D2AiParamStrc * pAiParam) {
    if (Enabled()) {
        AI::ThinkDiablo(pGame, pUnit, pAiParam);
    }
}

int32_t DiabloDecideAction(::SGAMEDATA * pGame, D2AiGeneralStrc * pAiGeneral, D2UnitStrc * pUnit, D2UnitStrc * pTarget,
                           int32_t nScore, int32_t nCandidates, D2MonsterAiCmdStrc * pAnchor) {
    bool bAlone;
    const Census tCensus = TakeBossCensus(pGame, pUnit, pTarget, Boss::Diablo, &bAlone);
    if (Rules::DiabloSpawns(tCensus, bAlone, [&](int32_t n) { return Roll(pUnit, n); })) {
        AI::SpawnSpecificMinions(pGame, AI::BaalFindRandomTargetPlayer(pGame, pUnit));
    }
    // 0x005e9750, named after Baal in the tree, is DiabloDecideAction with Uber Diablo's weights: he
    // walks at a target far away where Act IV's Diablo turns back, and measures that from himself.
    return AI::BaalChooseCombatAction(pAiGeneral, pUnit, pTarget, (uint32_t)nScore, nCandidates, pAnchor);
}

void ThinkBaal(::SGAMEDATA * pGame, D2UnitStrc * pUnit, D2AiParamStrc * pAiParam) {
    if (!Enabled()) {
        return;
    }
    D2AiGeneralStrc * pAiGeneral = pAiParam->pMonsterAiGeneral;
    const D2MonStatsTxt * pMonStats = pAiParam->pMonStats;
    int nScore = 0;
    int nCandidates = 0;
    D2UnitStrc * pTarget = AI::Baal::SelectTarget(pGame, pUnit, &nScore, &nCandidates);

    bool bAlone;
    const Census tCensus = TakeBossCensus(pGame, pUnit, pTarget, Boss::Baal, &bAlone);
    if (Rules::BaalSpawns(tCensus, bAlone, [&](int32_t n) { return Roll(pUnit, n); })) {
        AI::Baal::SpawnTentacle(pGame, pUnit);
    }

    // The eighth skill is an aura he keeps up; putting it up is the whole think.
    const int32_t nAuraState = AuraState(pMonStats);
    if (nAuraState >= 0 && !D2Common::DATATBLS::ItemStats::StatsGetState(pUnit, nAuraState)) {
        AI::UnitCastSkill(pGame, pUnit, pMonStats->aSkMode[7], pMonStats->aSkill[7], nullptr, 0, 0);
        return;
    }

    D2MonsterAiCmdStrc * pAnchor = Anchor(pGame, pUnit);
    // Taken without a target too: it rolls.
    const int32_t nAction = BaalDecideAction(pGame, pAiGeneral, pUnit, pTarget, nScore, nCandidates);
    if (!pTarget) {
        return;
    }
    if (Units::TestCollisionWithUnit(pUnit, pTarget, 6)) {
        // Something solid is between them: he teleports onto the target.
        AI::UnitCastSkill(pGame, pUnit, pMonStats->aSkMode[4], pMonStats->aSkill[4], nullptr,
                          Units::GetXPosFromDynamicPathUnit(pTarget), Units::GetYPosFromDynamicPathUnit(pTarget));
        return;
    }
    AI::Baal::ExecuteAction(pGame, pUnit, pAiGeneral, pTarget, nAction, pAnchor);
    AI::RestartAiThink(pGame, pUnit, 25);
}

bool HoldsBoss(::SGAMEDATA * pGame, D2RoomStrc * pRoom, D2PresetUnitStrc * pPresetUnit) {
    if (!Enabled()) {
        return false;
    }
    const bool bObject = pPresetUnit->eType == UNIT_OBJECT;
    switch (D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom)) {
        case LEVEL_UberTristram:
            return pPresetUnit->nClassId == kCainCage;
        case LEVEL_MatronsDen:
        case LEVEL_FurnaceofPain:
            return bObject && pPresetUnit->nClassId == kBossChest;
        case LEVEL_FogottenSands:
            // The game's seed picks the third, fourth or fifth object, which the caller has just held back.
            return bObject && pPresetUnit->nClassId != kSandsNotCounted &&
                   (uint32_t)pGame->nUberQuestObjectCount == pGame->pInitSeed.nSeedLow % 3 + 3;
        default:
            return false;
    }
}

void SpawnBosses(::SGAMEDATA * pGame, D2RoomStrc * pRoom, D2PresetUnitStrc * pHeld) {
    const int32_t nX = pHeld->nPosX;
    const int32_t nY = pHeld->nPosY;
    switch (D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom)) {
        case LEVEL_UberTristram:
            SpawnBoss(pGame, pRoom, MonsterUnitUberMephisto, nX, nY);
            SpawnBoss(pGame, pRoom, MonsterUnitUberBaal, nX, nY);
            SpawnBoss(pGame, pRoom, MonsterUnitUberDiablo, nX, nY);
            break;
        case LEVEL_MatronsDen:
            SpawnBoss(pGame, pRoom, MonsterUnitLilith, nX, nY);
            break;
        case LEVEL_FurnaceofPain:
            SpawnBoss(pGame, pRoom, MonsterUnitUberIzual, nX, nY);
            break;
        case LEVEL_FogottenSands:
            // At the room's corner, not at the object.
            SpawnBoss(pGame, pRoom, MonsterUnitUberDuriel, 0, 0);
            break;
        default:
            break;
    }
}

BOOL CubeKeys(::SGAMEDATA * pGame, D2UnitStrc * pPlayer) {
    if (!Enabled()) {
        return 0;
    }
    // With a level left to open the player's seed is rolled before the difficulty and the place are
    // checked, so a set refused for those moves it. With none left nothing is rolled.
    const uint32_t nOpened = OpenedPortals(pGame);
    if ((nOpened & Rules::kOpenedByKeys) == Rules::kOpenedByKeys) {
        return Refuse(pPlayer);
    }
    const int32_t nPortal = Rules::KeyPortal((uint32_t)Roll(pPlayer, 3), nOpened);
    if (!InHellHarrogath(pGame, pPlayer) || !OpenPortal(pGame, pPlayer, (eD2LevelId)(Rules::kFirstKeyLevel + nPortal))) {
        return Refuse(pPlayer);
    }
    SetOpened(pGame, 1u << nPortal);
    return 1;
}

BOOL CubeOrgans(::SGAMEDATA * pGame, D2UnitStrc * pPlayer) {
    if (!Enabled()) {
        return 0;
    }
    if (!InHellHarrogath(pGame, pPlayer) || OpenedPortals(pGame) & Rules::kOpenedTristram ||
        !OpenPortal(pGame, pPlayer, LEVEL_UberTristram)) {
        return Refuse(pPlayer);
    }
    SetOpened(pGame, Rules::kOpenedTristram);
    return 1;
}

uint32_t OpenedPortals(::SGAMEDATA * pGame) {
    Server::LockGuard tLock(s_tOpenedLock);
    for (Opened * p = s_pOpened; p; p = p->pNext) {
        if (p->pGame == pGame) {
            return p->nPortals;
        }
    }
    return 0;
}

void ForgetGame(::SGAMEDATA * pGame) {
    Server::LockGuard tLock(s_tOpenedLock);
    for (Opened ** pp = &s_pOpened; *pp; pp = &(*pp)->pNext) {
        if ((*pp)->pGame == pGame) {
            Opened * pEnded = *pp;
            *pp = pEnded->pNext;
            delete pEnded;
            return;
        }
    }
}

}  // namespace Redivivus::PandemoniumEvent
