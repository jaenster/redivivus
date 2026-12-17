// Redivivus' own code, not recovered from any Blizzard binary.
//
// Baal's decision making (Monster/Ai/Baal.cpp, ThinkBaalCrab 0x005fcce0 and ThinkBaalCrabClone): an
// oracle written from the 1.14d decompilation of sSelectTargetBaal / sRiskAssignmentBaal /
// sEvaluateCombatAction and its three weighted pickers predicts the action from the inputs and the
// crab's seed, and each think is checked against the mode that action leaves Baal in (ExecuteAction).
// The setups vary what the weights read: melee reach, a wounded and chilled target, a far anchor,
// the target's skills (sHasPowerfulSkill), the clone count, extra players and the monster node
// tables 8/9. Plus the public helpers IsUnitInRange, CountLivingMinions and ExecuteAction's branches.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

#include "Source/D2Client/Unit/Monster.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Game/Targets.h"
#include "Source/D2Game/Monster/Ai/Baal.h"
#include "Source/D2Game/Monster/Monster.h"
#include "Source/D2Game/Player/Player.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Source/D2Headers/D2MaxPlayers.h"

#include <memory>
#include <vector>

using namespace d2game_monai2;
using d2game_units::UnitScope;
using d2game_units::UnitsOfType;

namespace {

namespace Baal = D2Game::Monster::AI::Baal;
namespace AI = D2Game::Monster::AI;
namespace Stats = D2Common::Stats::StatsEx;

// monstats.txt hcIdx: 544 baalcrab, 570 baalclone, 709 uberbaal.
constexpr int kBaalCrab = 544;
constexpr int kBaalClone = 570;
constexpr int kUberBaal = 709;
constexpr uint32_t kAiThinkTimer = 2;  // SetEvent(pGame, pUnit, 2, ...) in PlanNextAiMove / RestartAiThink

const D2MonStatsTxt * MonStats(int nClass) {
    return D2Common::ITEMS::Items::sgptDataTable->pTxtMonStats + nClass;
}

int AttackRank(D2SkillStrc * pSkill) {
    const int n = (int)D2Common::Skills::GetSkillId(pSkill, (char *)__FILE__, __LINE__);
    return D2Common::ITEMS::Items::sgptDataTable->pTxtSkills[n].attackrank;
}

int StatOf(D2UnitStrc * p, int nStat) {
    return Stats::StatsGetCurrentStat(p, nStat, 0);
}

struct Anchor {
    bool bHas;
    int nX;
    int nY;
};

// sRiskAssignmentBaal (Baal.cpp:59).
int Risk(D2UnitStrc * pBaal, D2UnitStrc * pTarget, const Anchor & a) {
    const BOOL bMelee = D2Common::Units::IsInMeleeRange(pBaal, pTarget, 0);
    int nAnchor = 0;
    if (a.bHas && AI::GetWeightedDistanceToPoint(pBaal, a.nX, a.nY) > 0x4b && AI::GetWeightedDistanceToPoint(pTarget, a.nX, a.nY) < 0x4b) {
        nAnchor = 100;
    }
    int nRes = (StatOf(pTarget, UNITSTAT_coldresist) + StatOf(pTarget, UNITSTAT_lightresist) +
                (StatOf(pTarget, UNITSTAT_damageresist) + StatOf(pTarget, UNITSTAT_magicresist) * 2) * 4 + StatOf(pTarget, UNITSTAT_fireresist)) / 0xf;
    const int nDam = ((StatOf(pTarget, UNITSTAT_poisonmaxdam) >> 8) + StatOf(pTarget, UNITSTAT_coldmaxdam) + StatOf(pTarget, UNITSTAT_magicmaxdam) +
                      StatOf(pTarget, UNITSTAT_lightmaxdam) + StatOf(pTarget, UNITSTAT_firemaxdam) + StatOf(pTarget, UNITSTAT_maxdamage)) / 2;
    const int nCold = D2Common::DATATBLS::ItemStats::StatsGetState(pTarget, STATE_cold) ? 100 : 0;
    const int nLife = D2Common::Units::GetCurrentLifePercentage(pTarget) < 0x14 ? 100 : 0;
    uint32_t nLeft = 0;
    uint32_t nRight = 0;
    int nLeftLvl = 0;
    int nRightLvl = 0;
    if (D2SkillStrc * p = D2Common::Units::GetLeftSkill(pTarget)) {
        nLeftLvl = D2Common::Skills::GetSkillLevel(pTarget, p, 1);
        nLeft = (uint32_t)AttackRank(p);
    }
    if (D2SkillStrc * p = D2Common::Units::GetRightSkill(pTarget)) {
        nRightLvl = D2Common::Skills::GetSkillLevel(pTarget, p, 1);
        nRight = (uint32_t)AttackRank(p);
    }
    int nThreat = (int)(nRight * (uint32_t)nRightLvl + nLeft * (uint32_t)nLeftLvl) / 4;
    int nMelee = bMelee ? 100 : (AI::CollisionWithWall(pBaal, pTarget) ? 0x4b : 0);
    if (UnitGetType(pTarget) == UNIT_MONSTER && MonStats((int)pTarget->nClassId)->threat <= 1) {
        return 0;
    }
    nThreat += nCold * 2 + nDam;
    int nRisk = (nLife * 3 + nRes + (nAnchor + nMelee) * 5 + nThreat * 2) / 0x16;
    return nRisk ? nRisk : 1;
}

struct Choice {
    D2UnitStrc * pTarget = nullptr;
    D2UnitStrc * pAlt = nullptr;  // the table-9 candidate the path test may swap in
    int nScore = 0;
    int nAltScore = 0;
    int nCount = 0;
    bool bPathTest = false;
};

// sSelectTargetBaal (Baal.cpp:127): player tables 0..7 gated by IsUnitInRange, table 8 by act, table
// 9 the close secondary.
Choice Select(::SGAMEDATA * pGame, D2UnitStrc * pBaal, const Anchor & a) {
    Choice c;
    const POINT tBaal = Coords(pBaal);
    for (int i = 0; i < D2_MAX_PLAYERS; i++) {
        D2UnitNodeStrc * pNode = pGame->pUnitNodes[i];
        if (!pNode || !Baal::IsUnitInRange(pBaal, (int *)pNode->pUnit)) {
            continue;
        }
        bool bHead = true;
        for (; pNode; pNode = pNode->pPrev) {
            D2UnitStrc * p = pNode->pUnit;
            int n;
            if (bHead && (UnitGetMode(p) == eD2PlayerAnimMode_ns::Dead || UnitGetMode(p) == 0)) {
                n = 0;
            } else {
                n = Risk(pBaal, p, a);
            }
            bHead = false;
            if (c.nScore < n) {
                c.nScore = n;
                c.pTarget = p;
            }
            c.nCount++;
        }
    }
    for (D2UnitNodeStrc * pNode = pGame->pUnitNodes[D2_UNIT_NODES_GOOD]; pNode; pNode = pNode->pPrev) {
        if (V(pNode->pUnit->nAct) == V(pBaal->nAct)) {
            const int n = Risk(pBaal, pNode->pUnit, a);
            if (c.nScore < n) {
                c.nScore = n;
                c.pTarget = pNode->pUnit;
            }
            c.nCount++;
        }
    }
    for (D2UnitNodeStrc * pNode = pGame->pUnitNodes[D2_UNIT_NODES_NEUTRAL]; pNode; pNode = pNode->pPrev) {
        if (V(pNode->pUnit->nAct) == V(pBaal->nAct)) {
            const int n = Risk(pBaal, pNode->pUnit, a);
            if (c.nAltScore < n) {
                c.nAltScore = n;
                c.pAlt = pNode->pUnit;
            }
        }
    }
    c.bPathTest = c.pAlt && AI::GetCollisionDistanceFromXY(c.pAlt, tBaal.x, tBaal.y) < 5 && !D2Common::Units::IsInMeleeRange(pBaal, c.pTarget, 0);
    return c;
}

bool SkillPowerful(D2UnitStrc * pUnit, D2SkillStrc * pSkill) {
    if (!pSkill) {
        return false;
    }
    const int n = (int)D2Common::Skills::GetSkillId(pSkill, (char *)__FILE__, __LINE__);
    if (n == SKILL_Blizzard || n == SKILL_Meteor) {
        return true;
    }
    if (n == SKILL_FireWall) {
        return D2Common::Skills::GetSkillLevel(pUnit, pSkill, 1) > 3;
    }
    if (n == SKILL_ImmolationArrow) {
        return D2Common::Skills::GetSkillLevel(pUnit, pSkill, 1) > 7;
    }
    return false;
}

// sHasPowerfulSkill: the right skill, then the left.
bool Powerful(D2UnitStrc * p) {
    return SkillPowerful(p, D2Common::Units::GetRightSkill(p)) || SkillPowerful(p, D2Common::Units::GetLeftSkill(p));
}

// The pick every chooser ends with: one roll of nMax (D2_SeedRollLimited) on Baal's seed, then the
// first bucket the roll falls below (1 when none).
int Pick(const int * w, D2SeedStrc * pSeed) {
    int nTotal = 0;
    for (int i = 0; i < 16; i++) {
        nTotal += w[i];
    }
    const int nRoll = (int)D2_SeedRollLimited(pSeed, nTotal);
    int nAcc = 0;
    for (int i = 0; i < 16; i++) {
        nAcc += w[i];
        if (nRoll < nAcc) {
            return i;
        }
    }
    return 1;
}


// sEvaluateCombatAction (Baal.cpp:519) with its pickers; advances the seed copy as the think does.
int Evaluate(::SGAMEDATA * pGame, D2UnitStrc * pBaal, D2AiGeneralStrc * pAi, const Choice & c, D2UnitStrc * pTarget, const Anchor & a, D2SeedStrc * pSeed) {
    if (V(pAi->nArgs[0])) {
        return V(pAi->nArgs[0]);
    }
    if (!pTarget) {
        const POINT t = Coords(pBaal);
        if (D2Common::Collision::CheckCollisionBlockPlayerType(D2Common::Units::UnitGetRoom(pBaal), t.x, t.y, COLLISION_PATTERN_BIG_UNIT_PRESENCE, 0x40)) {
            return 4;
        }
        return (int)(D2_SeedRoll(pSeed) % 100) < 8 ? 9 : 1;
    }
    int bThrone = 0;
    if (UnitGetType(pTarget) == UNIT_PLAYER) {
        D2UnitStrc * pObj = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_OBJECT, D2Game::PLAYER::Player::GetPlayerUniqueId(pTarget));
        if (pObj && D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(D2Common::Units::UnitGetRoom(pObj)) == LEVEL_TheWorldstoneChamber &&
            (!a.bHas || (uint32_t)D2Common::Collision::GetDistanceToXY(pObj, a.nX, a.nY) < 0x4b)) {
            bThrone = 1;
        }
    }
    int bBeyond = 0;
    int bVeryFar = 0;
    if (a.bHas) {
        const int n = AI::GetWeightedDistanceToPoint(pTarget, a.nX, a.nY);
        bVeryFar = n > 0x4b;
        bBeyond = n > 100;
    }
    const BOOL bMelee = D2Common::Units::IsInMeleeRange(pBaal, pTarget, 0);
    const uint32_t bWall = AI::CollisionWithWall(pBaal, pTarget);
    const int nBaalLife = D2Common::Units::GetCurrentLifePercentage(pBaal);
    if (bMelee) {
        // sCloneChooseAction (Baal.cpp:325)
        int w[16] = {0, 0x32, 0, 0, 0, 0, 0, 0, 0x14, 0x1e, 0x96, 10, 10, 0x46, 0x28, 0};
        if (!pGame->nDifficulty) {
            w[1] = 0x4b;
            w[0xd] = 0x2d;
        }
        if (D2Common::Units::GetCurrentLifePercentage(pTarget) < 0x21) {
            w[10] = 200;
        }
        w[1] += 100 - nBaalLife;
        if (D2Common::DATATBLS::ItemStats::StatsGetState(pTarget, STATE_cold)) {
            w[8] = 0;
            w[0xd] = 0;
            w[0xb] = 0;
        }
        if (!bWall) {
            w[0xb] = 0;
            w[0xd] = 0;
            w[0xc] = 0;
        }
        return Pick(w, pSeed);
    }
    if (bWall) {
        // sSelectActionWeighted (Baal.cpp:421)
        int w[16] = {0, 100, 5, 5, 5, 0, 5, 0, 0x28, 0x28, 0, 0x46, 0x50, 0x3c, 0x14, 0};
        if (!pGame->nDifficulty) {
            w[1] = 0x7d;
            w[0xd] = 0x28;
        }
        w[0xf] = (2 - V(pAi->nArgs[1])) * 10;
        if (w[0xf] < 0) {
            w[0xf] = 0;
        }
        const int nDist = AI::GetDistance(pBaal, pTarget);
        if (nDist > 0x23) {
            w[6] = 0xf;
            w[0xd] = 0;
        }
        w[1] += 100 - nBaalLife;
        if (nDist > 0x19) {
            w[0xe] = 0x1e;
            w[0xb] = 0;
        }
        if (c.nCount < 2) {
            w[0xb] -= 10;
        }
        if (c.nCount > 3) {
            w[0xd] += 0x19;
        }
        if (c.nScore > 0x3c) {
            w[8] = 0x46;
        }
        D2MonsterLevelDataStrc tLevel;
        D2Game::Monster::InitLevelDifficultyScaling(pGame, &tLevel, D2Common::Units::UnitGetRoom(pBaal), pBaal);
        if (c.nCount < 2 && (int)tLevel.nDifficulty < 2) {
            w[8] = 0;
        }
        const bool bPow = Powerful(pTarget);
        if (bPow && !bVeryFar) {
            w[6] += 0x1e;
            w[0xb] += 10;
            w[0xe] += 0xf;
        } else if (bVeryFar) {
            w[6] += 0x19;
            w[0xe] += 0x23;
            w[2] = 0;
            w[3] = 0x19;
        }
        if (bBeyond) {
            w[5] = 0x3c;
        }
        if (bThrone) {
            w[7] = 0;
        }
        return Pick(w, pSeed);
    }
    // sThroneRoomChooseAction (Baal.cpp:372)
    int w[16] = {0, 100, 0x14, 0x14, 0x14, 0, 0x14, 0, 0x50, 0x46, 0, 0, 0, 0, 0, 0};
    if (!pGame->nDifficulty) {
        w[1] = 0x7d;
    }
    if (c.nCount < 2) {
        w[2] = 0x2d;
        w[10] = 0x19;
    }
    w[1] += 100 - nBaalLife;
    if (Powerful(pTarget) && !bVeryFar) {
        w[0xd] = 0x32;
        w[0xe] = 0x32;
    } else if (bVeryFar) {
        w[0xd] = 0x19;
        w[2] = 0;
        w[6] = 0;
        w[3] = 0x23;
        w[0xb] = 0x19;
    }
    if (bBeyond) {
        w[5] = 0x3c;
    }
    return Pick(w, pSeed);
}

// Whether Baal's mode after ExecuteAction(nAction) fits the action (Baal.cpp:681): the casts and the
// attack have their mode, everything else ends walking or idle (PlanNextAiMove puts a non-neutral
// monster back to neutral), 3 may attack at once, 14 may fall back to idling.
bool ModeFits(int nClass, D2UnitStrc * pTarget, int nAction, uint32_t eMode) {
    const bool bIdle = eMode == 1 || eMode == 2 || eMode == 15;
    const D2MonStatsTxt * pTxt = MonStats(nClass);
    switch (nAction) {
        case 3:
            return true;
        case 9:
            return eMode == 9;
        case 10:
            return eMode == 5;
        case 11:
            return eMode == 10;
        case 12:
            return eMode == 8;
        case 13:
            return eMode == 4;
        case 14:
            return eMode == (uint32_t)pTxt->aSkMode[4] || eMode == 1;
        case 8: {
            if (!pTarget) {
                return eMode == 1;
            }
            const short nSk5 = pTxt->aSkill[5];
            const short nSk6 = pTxt->aSkill[6];
            const bool bPlayer = UnitGetType(pTarget) == UNIT_PLAYER;
            if (nSk5 > 0 && (Stats::GetMaxLifeFromUnit(pTarget) > Stats::GetMaxManaFromUnit(pTarget) || !bPlayer)) {
                return eMode == (uint32_t)pTxt->aSkMode[5];
            }
            if (nSk6 > 0 && bPlayer) {
                return eMode == (uint32_t)pTxt->aSkMode[6];
            }
            return bIdle;
        }
        default:
            return bIdle;
    }
}

D2AiParamStrc Param(D2UnitStrc * pMon) {
    D2AiParamStrc t;
    memset(&t, 0, sizeof(t));
    t.pMonsterAiGeneral = AiOf(pMon);
    return t;
}

struct Setup {
    int nDx = 5;
    int nDy = 0;
    bool bReach = false;      // spawn in melee reach
    int nAnchorDx = 0;        // > 0: an anchor command this far beside the player
    int nClones = 0;          // pAiGeneral->nArgs[1]
    int nForced = 0;          // pAiGeneral->nArgs[0]
};

// A monster at (dx, dy) from the player in whichever loaded room holds that spot (Field::Spawn only
// searches the player's room), its seed set as Field::Spawn sets it.
D2UnitStrc * SpawnAt(Field & f, int nClass, int nDx, int nDy, uint32_t nSeed) {
    const POINT t = Coords(f.Player());
    D2RoomStrc * pRoom = D2Common::Collision::DungeonFindRoomGame(f.Room(), t.x + nDx, t.y + nDy);
    if (!pRoom) {
        return nullptr;
    }
    d2game_units::ResetSeed(nSeed);
    D2UnitStrc * p = D2Game::Monsters::Spawn::SpawnMonster(f.Game(), pRoom, nClass, t.x + nDx, t.y + nDy, 1);
    if (p) {
        D2Common::Seed::InitSeedParam666(&p->sSeed, (int32_t)nSeed);
    }
    return p;
}

struct Tally {
    int nThinks = 0;
    int nMisfits = 0;
    int nDistinct = 0;
    bool aSeen[16] = {};
};

// One think of a fresh crab per seed: the oracle's action must fit the mode it ends in, and the next
// think is 0x19 frames away (RestartAiThink at the end of ThinkBaalCrab).
Tally RunThinks(Field & f, const Setup & s, uint32_t nSeedBase, int nSeeds) {
    Tally t;
    for (int i = 0; i < nSeeds; i++) {
        const uint32_t nSeed = nSeedBase + (uint32_t)i * 7919u;
        D2UnitStrc * pBaal = s.bReach ? f.SpawnInReach(kBaalCrab, nSeed) : SpawnAt(f, kBaalCrab, s.nDx, s.nDy, nSeed);
        if (!pBaal) {
            continue;
        }
        D2AiGeneralStrc * pAi = AiOf(pBaal);
        pAi->nArgs[1] = s.nClones;
        pAi->nArgs[0] = s.nForced;
        Anchor a;
        const POINT tBaal = Coords(pBaal);
        a.bHas = true;
        a.nX = tBaal.x;
        a.nY = tBaal.y;
        if (s.nAnchorDx) {
            const POINT tPl = Coords(f.Player());
            D2MonsterAiCmdStrc tCmd;
            memset(&tCmd, 0, sizeof(tCmd));
            tCmd.nCmdArg[0] = 10;
            tCmd.nCmdArg[1] = tPl.x + s.nAnchorDx;
            tCmd.nCmdArg[2] = tPl.y;
            D2Game::Ai::AiGeneral::CreateAiCmdAndFill(f.Game(), pBaal, &tCmd);
            a.nX = tCmd.nCmdArg[1];
            a.nY = tCmd.nCmdArg[2];
        }
        D2SeedStrc tSeed = pBaal->sSeed;
        const Choice c = Select(f.Game(), pBaal, a);
        int nExpect = Evaluate(f.Game(), pBaal, pAi, c, c.pTarget, a, &tSeed);
        int nExpectAlt = -1;
        if (c.bPathTest) {
            D2SeedStrc tSeed2 = pBaal->sSeed;
            Choice c2 = c;
            c2.nScore = c.nAltScore;
            nExpectAlt = Evaluate(f.Game(), pBaal, pAi, c2, c.pAlt, a, &tSeed2);
        }
        D2AiParamStrc tParam = Param(pBaal);
        Baal::ThinkBaalCrab(f.Game(), pBaal, &tParam);
        const uint32_t eMode = Mode(pBaal);
        const bool bFits = ModeFits(kBaalCrab, c.pTarget, nExpect, eMode) || (nExpectAlt >= 0 && ModeFits(kBaalCrab, c.pAlt, nExpectAlt, eMode));
        if (!bFits) {
            t.nMisfits++;
            MESSAGE("seed " << nSeed << " expected action " << nExpect << " mode " << eMode);
        }
        CHECK(D2Game::GAME::Event::GetTimerFrame(f.Game(), pBaal, kAiThinkTimer) == f.Game()->dwGameFrame + 0x19);
        if (nExpect >= 0 && nExpect < 16 && !t.aSeen[nExpect]) {
            t.aSeen[nExpect] = true;
            t.nDistinct++;
        }
        t.nThinks++;
        f.Free(pBaal);
    }
    return t;
}

// Saves and restores a player's left and right skill.
struct SkillSwap {
    D2UnitStrc * p;
    D2SkillStrc * pLeft;
    D2SkillStrc * pRight;
    explicit SkillSwap(D2UnitStrc * pUnit) : p(pUnit), pLeft(pUnit->pSkillsList->pLeftSkill), pRight(pUnit->pSkillsList->pRightSkill) {}
    ~SkillSwap() {
        p->pSkillsList->pLeftSkill = pLeft;
        p->pSkillsList->pRightSkill = pRight;
    }
    D2SkillStrc * Give(eD2Skills e, int nLevel) {
        D2Common::Skills::AddSkill(p, e, nLevel, 0, (char *)__FILE__, __LINE__);
        return D2Common::Skills::GetSkillByEnum(p, e);
    }
};

// Adds collision flag nFlag to the cells of a rectangle that lack it, and takes it off those cells
// again when the scope ends (cells that had it keep it).
struct FlagScope {
    D2RoomStrc * pNear;
    int nFlag;
    std::vector<POINT> aAdded;
    FlagScope(D2RoomStrc * pRoom, int nX0, int nY0, int nX1, int nY1, int nFlagIn) : pNear(pRoom), nFlag(nFlagIn) {
        for (int x = nX0; x <= nX1; x++) {
            for (int y = nY0; y <= nY1; y++) {
                D2RoomStrc * pR = D2Common::Collision::DungeonFindRoomGame(pNear, x, y);
                if (pR && !(D2Common::Collision::CheckCollisionBlockPlayerMissile(pR, x, y, (eCollisionFlags)nFlag) & nFlag)) {
                    D2Common::Collision::AddCollision(pR, x, y, (eCollisionFlags)nFlag);
                    POINT t;
                    t.x = x;
                    t.y = y;
                    aAdded.push_back(t);
                }
            }
        }
    }
    ~FlagScope() {
        for (size_t i = 0; i < aAdded.size(); i++) {
            D2RoomStrc * pR = D2Common::Collision::DungeonFindRoomGame(pNear, aAdded[i].x, aAdded[i].y);
            if (pR) {
                D2Common::Collision::RemoveCollision(pR, aAdded[i].x, aAdded[i].y, nFlag);
            }
        }
    }
};

}  // namespace

TEST_CASE("quests: Baal AI the think picks the decompiled action for a target at range") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "q3baal1");
    UnitScope tScope;
    REQUIRE(f.Ok());
    Setup s;
    Tally t = RunThinks(f, s, 0x51000, 24);
    CHECK(t.nThinks >= 20);
    CHECK(t.nMisfits == 0);
    CHECK(t.nDistinct >= 3);
    // a far anchor: very far (> 0x4b) and beyond the limit (> 100)
    s.nAnchorDx = 0x80;
    t = RunThinks(f, s, 0x52000, 24);
    CHECK(t.nMisfits == 0);
    s.nAnchorDx = 0x50;
    t = RunThinks(f, s, 0x53000, 16);
    CHECK(t.nMisfits == 0);
    // three clones out already: weight 15 = (2 - 3) * 10 clamps to 0
    s.nAnchorDx = 0;
    s.nClones = 3;
    t = RunThinks(f, s, 0x54000, 16);
    CHECK(t.nMisfits == 0);
    CHECK_FALSE(t.aSeen[15]);
    // out of melee reach with a clear line: sSelectActionWeighted, its distance steps at 0x19 and 0x23
    for (int nDx : {10, 16, 24, 32, 40, 48}) {
        CAPTURE(nDx);
        s.nDx = nDx;
        s.nClones = nDx == 16 ? 3 : 0;
        s.nAnchorDx = nDx == 24 ? 0x50 : 0;
        t = RunThinks(f, s, 0x54100 + (uint32_t)nDx * 64u, 12);
        CHECK(t.nMisfits == 0);
    }
}

TEST_CASE("quests: Baal AI behind a wall it takes the throne-room weights") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "q3baalw");
    UnitScope tScope;
    REQUIRE(f.Ok());
    const POINT tPl = Coords(f.Player());
    // CollisionWithWall is !TestCollisionWithUnit(.., 4): a flag-4 column between them blocks the line
    FlagScope tWall(f.Room(), tPl.x + 4, tPl.y - 12, tPl.x + 4, tPl.y + 12, 4);
    Setup s;
    s.nDx = 9;
    Tally t = RunThinks(f, s, 0x54800, 16);
    CHECK(t.nThinks > 0);
    CHECK(t.nMisfits == 0);
    s.nAnchorDx = 0x80;
    t = RunThinks(f, s, 0x54900, 12);
    CHECK(t.nMisfits == 0);
    s.nAnchorDx = 0;
    D2UnitStrc * pPl = f.Player();
    SkillSwap tSwap(pPl);
    pPl->pSkillsList->pRightSkill = tSwap.Give(SKILL_Blizzard, 1);
    t = RunThinks(f, s, 0x54a00, 12);
    CHECK(t.nMisfits == 0);
}

TEST_CASE("quests: Baal AI the think in melee reach weighs a wounded and chilled target") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "q3baal2");
    UnitScope tScope;
    REQUIRE(f.Ok());
    Setup s;
    s.bReach = true;
    Tally t = RunThinks(f, s, 0x55000, 20);
    CHECK(t.nThinks >= 16);
    CHECK(t.nMisfits == 0);
    // under a third of life: weight 10 (Attack2) becomes 200; chilled: 8, 11 and 13 drop to 0
    D2UnitStrc * pPl = f.Player();
    Stats::SetUnitStat(pPl, UNITSTAT_hitpoints, Stats::GetMaxLifeFromUnit(pPl) / 10, 0);
    D2Common::DATATBLS::ItemStats::SetState(pPl, STATE_cold, 1);
    t = RunThinks(f, s, 0x56000, 20);
    CHECK(t.nMisfits == 0);
    CHECK_FALSE(t.aSeen[8]);
    CHECK_FALSE(t.aSeen[11]);
    CHECK_FALSE(t.aSeen[13]);
    // and at range with the chilled, nearly dead, hard-hitting target: its risk passes 0x3c, so
    // sSelectActionWeighted raises weight 8 to 0x46
    s.bReach = false;
    s.nDx = 10;
    const int nMaxDam = StatOf(pPl, UNITSTAT_maxdamage);
    Stats::SetUnitStat(pPl, UNITSTAT_maxdamage, 2000, 0);
    D2UnitStrc * pProbe = SpawnAt(f, kBaalCrab, 10, 0, 0x56fff);
    REQUIRE(pProbe);
    const Anchor tAt = {true, Coords(pProbe).x, Coords(pProbe).y};
    CHECK(Risk(pProbe, pPl, tAt) > 0x3c);
    f.Free(pProbe);
    t = RunThinks(f, s, 0x57000, 16);
    CHECK(t.nMisfits == 0);
    s.nAnchorDx = 0x50;
    t = RunThinks(f, s, 0x57100, 8);
    CHECK(t.nMisfits == 0);
    Stats::SetUnitStat(pPl, UNITSTAT_maxdamage, nMaxDam, 0);
    D2Common::DATATBLS::ItemStats::SetState(pPl, STATE_cold, 0);
    MakeSturdy(pPl);
}

TEST_CASE("quests: Baal AI the target's powerful skills move the weights") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "q3baal3");
    UnitScope tScope;
    REQUIRE(f.Ok());
    D2UnitStrc * pPl = f.Player();
    SkillSwap tSwap(pPl);
    Setup s;
    s.nDx = 10;  // out of reach with a clear line: sSelectActionWeighted reads sHasPowerfulSkill
    struct Case {
        eD2Skills eSkill;
        int nLevel;
        bool bRight;
        bool bPowerful;  // sIsSkillPowerful: Blizzard, Meteor, Fire Wall above 3, Immolation Arrow above 7
    };
    const Case kCases[] = {
        {SKILL_Blizzard, 1, true, true},        {SKILL_Meteor, 1, true, true},         {SKILL_FireWall, 3, true, false},
        {SKILL_FireWall, 5, true, true},        {SKILL_ImmolationArrow, 7, true, false}, {SKILL_ImmolationArrow, 9, true, true},
        {SKILL_Blizzard, 1, false, true},       {SKILL_Meteor, 1, false, true},        {SKILL_FireWall, 2, false, false},
        {SKILL_FireWall, 6, false, true},       {SKILL_ImmolationArrow, 8, false, true}, {SKILL_ImmolationArrow, 4, false, false},
        {SKILL_Attack, 1, false, false},
    };
    uint32_t nBase = 0x58000;
    for (const Case & c : kCases) {
        CAPTURE((int)c.eSkill);
        CAPTURE(c.nLevel);
        CAPTURE(c.bRight);
        pPl->pSkillsList->pLeftSkill = tSwap.pLeft;
        pPl->pSkillsList->pRightSkill = tSwap.pRight;
        D2SkillStrc * pSkill = tSwap.Give(c.eSkill, c.nLevel);
        REQUIRE(pSkill);
        if (c.bRight) {
            pPl->pSkillsList->pRightSkill = pSkill;
        } else {
            pPl->pSkillsList->pLeftSkill = pSkill;
            pPl->pSkillsList->pRightSkill = tSwap.pLeft;
        }
        const int nLevel = D2Common::Skills::GetSkillLevel(pPl, pSkill, 1);
        const bool bExpect = (c.eSkill == SKILL_Blizzard || c.eSkill == SKILL_Meteor) || (c.eSkill == SKILL_FireWall && nLevel > 3) ||
                             (c.eSkill == SKILL_ImmolationArrow && nLevel > 7);
        CHECK(bExpect == c.bPowerful);
        CHECK(Powerful(pPl) == c.bPowerful);
        Tally t = RunThinks(f, s, nBase, 8);
        nBase += 0x100;
        CHECK(t.nMisfits == 0);
        s.nAnchorDx = s.nAnchorDx ? 0 : 0x50;
    }
    // no left skill at all: sIsSkillPowerful(null) is 0
    pPl->pSkillsList->pRightSkill = tSwap.pLeft;
    pPl->pSkillsList->pLeftSkill = nullptr;
    CHECK_FALSE(Powerful(pPl));
    s.nAnchorDx = 0;
    Tally t = RunThinks(f, s, 0x58f00, 6);
    CHECK(t.nMisfits == 0);
}

TEST_CASE("quests: Baal AI with four candidates and monsters in the node tables") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "q3baal4");
    UnitScope tScope;
    REQUIRE(f.Ok());
    std::vector<std::unique_ptr<D2GamePlayersTest::TestPlayer>> aMore;
    const char * kNames[3] = {"q3baal4a", "q3baal4b", "q3baal4c"};
    for (const char * sz : kNames) {
        aMore.emplace_back(new D2GamePlayersTest::TestPlayer(3, sz, f.tPlayer));
        REQUIRE(aMore.back()->Ok());
        MakeSturdy(aMore.back()->pUnit);
    }
    Setup s;
    s.nDx = 10;
    Tally t = RunThinks(f, s, 0x59000, 16);
    CHECK(t.nMisfits == 0);

    // A dead player's own node scores 0; a bone wall (monstats threat 1) hung on a player's node list
    // as its summons hang scores 0 too (sRiskAssignmentBaal returns 0 for threat <= 1).
    D2UnitStrc * pDead = aMore[0]->pUnit;
    const uint32_t eDeadMode = pDead->eAnimMode.eMonsterMode;
    pDead->eAnimMode.eMonsterMode = 0;  // PLAYERMODE Death
    D2UnitStrc * pWall = f.Spawn(344, -3, 3, 0x5a003);
    if (pWall) {
        D2Game::GAME::Targets::CreateUnitNode(f.Game(), pWall, nullptr, V(aMore[1]->pUnit->nNodeTableIndex));
        CHECK(V(pWall->nNodeTableIndex) == V(aMore[1]->pUnit->nNodeTableIndex));
        CHECK(MonStats(344)->threat <= 1);
    }
    t = RunThinks(f, s, 0x5a100, 12);
    CHECK(t.nMisfits == 0);
    if (pWall) {
        D2Game::GAME::Targets::UnitFreeUnitNodes(f.Game(), pWall);
        f.Free(pWall);
    }
    pDead->eAnimMode.eMonsterMode = eDeadMode;

    // A monster in table 8 (same act) is one more candidate, and beside Baal it outscores the far
    // players; one in table 9 beside Baal is the secondary the path test may swap in.
    REQUIRE(f.Game()->pUnitNodes[D2_UNIT_NODES_GOOD] == nullptr);
    REQUIRE(f.Game()->pUnitNodes[D2_UNIT_NODES_NEUTRAL] == nullptr);
    s.nDx = 12;
    D2UnitStrc * pM8 = SpawnAt(f, MonsterUnitSkeleton1, 15, 0, 0x5a001);
    D2UnitStrc * pM9 = SpawnAt(f, MonsterUnitSkeleton1, 12, 3, 0x5a002);
    REQUIRE((pM8 && pM9));
    D2Game::GAME::Targets::AddNodeToTable(f.Game(), pM8, nullptr, D2_UNIT_NODES_GOOD);
    D2Game::GAME::Targets::AddNodeToTable(f.Game(), pM9, nullptr, D2_UNIT_NODES_NEUTRAL);
    CHECK(V(pM8->nNodeTableIndex) == D2_UNIT_NODES_GOOD);
    CHECK(V(pM9->nNodeTableIndex) == D2_UNIT_NODES_NEUTRAL);
    t = RunThinks(f, s, 0x5b000, 16);
    CHECK(t.nMisfits == 0);
    // only the secondary left: the players far off, the table-9 monster within 5 of Baal, so the
    // path test runs (SetTarget, CalcPath) and swaps the secondary in when no path comes back
    D2Game::GAME::Targets::UnitFreeUnitNodes(f.Game(), pM8);
    t = RunThinks(f, s, 0x5c000, 12);
    CHECK(t.nMisfits == 0);
    D2Game::GAME::Targets::UnitFreeUnitNodes(f.Game(), pM9);
    CHECK(f.Game()->pUnitNodes[D2_UNIT_NODES_GOOD] == nullptr);
    CHECK(f.Game()->pUnitNodes[D2_UNIT_NODES_NEUTRAL] == nullptr);
    f.Free(pM8);
    f.Free(pM9);
}

TEST_CASE("quests: Baal AI with no target in its act it idles, wanders off a crowded spot or raises a tentacle") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "q3baal5");
    UnitScope tScope;
    REQUIRE(f.Ok());
    int nTentacle = 0;
    int nIdle = 0;
    for (uint32_t i = 0; i < 40; i++) {
        D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 5, 0, 0x5d000 + i * 131u);
        if (!pBaal) {
            continue;
        }
        // IsUnitInRange compares the acts: Baal "in" Act V sees no candidate (sSelectTargetBaal returns null)
        const uint8_t nAct = V(pBaal->nAct);
        pBaal->nAct = (decltype(pBaal->nAct))4;
        Anchor a = {false, 0, 0};
        Choice c;
        D2SeedStrc tSeed = pBaal->sSeed;
        const int nExpect = Evaluate(f.Game(), pBaal, AiOf(pBaal), c, nullptr, a, &tSeed);
        D2AiParamStrc tParam = Param(pBaal);
        Baal::ThinkBaalCrab(f.Game(), pBaal, &tParam);
        pBaal->nAct = (decltype(pBaal->nAct))nAct;
        // 4 (blocked spot) walks, 9 casts Baal Tentacle (mode S2), 1 plans a think
        CHECK(ModeFits(kBaalCrab, nullptr, nExpect, Mode(pBaal)));
        nTentacle += nExpect == 9 ? 1 : 0;
        nIdle += nExpect == 1 ? 1 : 0;
        f.Free(pBaal);
    }
    CHECK(nIdle > 0);
    CHECK(nTentacle > 0);  // 8 in 100 of the rolls

    // a 0x40 cell under Baal's spot: CheckCollisionBlockPlayerType answers and the action is 4
    for (uint32_t i = 0; i < 4; i++) {
        D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 5, 0, 0x5d900 + i);
        if (!pBaal) {
            continue;
        }
        const POINT t = Coords(pBaal);
        FlagScope tBlock(f.Room(), t.x - 2, t.y - 2, t.x + 2, t.y + 2, 0x40);
        const uint8_t nAct = V(pBaal->nAct);
        pBaal->nAct = (decltype(pBaal->nAct))4;
        Anchor a = {false, 0, 0};
        Choice c;
        D2SeedStrc tSeed = pBaal->sSeed;
        const int nExpect = Evaluate(f.Game(), pBaal, AiOf(pBaal), c, nullptr, a, &tSeed);
        CHECK(nExpect == 4);
        D2AiParamStrc tParam = Param(pBaal);
        Baal::ThinkBaalCrab(f.Game(), pBaal, &tParam);
        pBaal->nAct = (decltype(pBaal->nAct))nAct;
        CHECK(ModeFits(kBaalCrab, nullptr, nExpect, Mode(pBaal)));
        f.Free(pBaal);
    }
}

TEST_CASE("quests: Baal AI a forced combat state is the action itself") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "q3baal6");
    UnitScope tScope;
    REQUIRE(f.Ok());
    // sEvaluateCombatAction returns pAiGeneral->nArgs[0] when it is set
    for (int nForced : {12, 13, 10}) {
        CAPTURE(nForced);
        Setup s;
        s.nForced = nForced;
        Tally t = RunThinks(f, s, 0x5e000 + (uint32_t)nForced, 3);
        CHECK(t.nThinks > 0);
        CHECK(t.nMisfits == 0);
        CHECK(t.aSeen[nForced]);
    }
}

TEST_CASE("quests: Baal AI IsUnitInRange takes the same act within 0x3fc") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "q3baal7");
    UnitScope tScope;
    REQUIRE(f.Ok());
    D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 5, 0, 0x5f001);
    REQUIRE(pBaal);
    CHECK(Baal::IsUnitInRange(pBaal, (int *)f.Player()) == 1);
    const uint8_t nAct = V(pBaal->nAct);
    pBaal->nAct = (decltype(pBaal->nAct))3;
    CHECK(Baal::IsUnitInRange(pBaal, (int *)f.Player()) == 0);
    pBaal->nAct = (decltype(pBaal->nAct))nAct;
}

TEST_CASE("quests: Baal AI CountLivingMinions counts the living others only") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "q3baal8");
    UnitScope tScope;
    REQUIRE(f.Ok());
    D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 5, 0, 0x5f101);
    D2UnitStrc * pOther = f.Spawn(MonsterUnitSkeleton1, -3, 0, 0x5f102);
    REQUIRE((pBaal && pOther));
    D2UnitStrc * pSelf = pBaal;
    int n = 0;
    Baal::CountLivingMinions(pBaal, &pSelf, &n);  // itself
    CHECK(n == 0);
    Baal::CountLivingMinions(nullptr, &pSelf, &n);
    CHECK(n == 0);
    Baal::CountLivingMinions(pOther, &pSelf, &n);
    CHECK(n == 1);
    const uint32_t eMode = Mode(pOther);
    pOther->eAnimMode.eMonsterMode = 0;  // Death
    Baal::CountLivingMinions(pOther, &pSelf, &n);
    CHECK(n == 1);
    pOther->eAnimMode.eMonsterMode = eMode;
}

TEST_CASE("quests: Baal AI ExecuteAction's fallbacks, the idle delay by difficulty and the Uber teleport") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "q3baal9");
    UnitScope tScope;
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 5, 0, 0x5f201);
    REQUIRE(pBaal);
    // no unit: no monstats row, nothing happens
    const size_t nUnits = UnitsOfType(UNIT_MISSILE).size();
    Baal::ExecuteAction(pGame, nullptr, AiOf(pBaal), f.Player(), 9, nullptr);
    CHECK(UnitsOfType(UNIT_MISSILE).size() == nUnits);
    // 8 without a target becomes 0: PlanNextAiMove(5)
    Baal::ExecuteAction(pGame, pBaal, AiOf(pBaal), nullptr, 8, nullptr);
    CHECK(Mode(pBaal) == 1);
    CHECK(D2Game::GAME::Event::GetTimerFrame(pGame, pBaal, kAiThinkTimer) == pGame->dwGameFrame + 5);
    // 1: 35 frames on normal, 15 on nightmare, 5 on hell
    const uint8_t nDiff = V(pGame->nDifficulty);
    const int kDelay[3] = {35, 15, 5};
    for (int d = 0; d < 3; d++) {
        pGame->nDifficulty = (decltype(pGame->nDifficulty))d;
        Baal::ExecuteAction(pGame, pBaal, AiOf(pBaal), f.Player(), 1, nullptr);
        CHECK(D2Game::GAME::Event::GetTimerFrame(pGame, pBaal, kAiThinkTimer) == pGame->dwGameFrame + (uint32_t)kDelay[d]);
    }
    pGame->nDifficulty = (decltype(pGame->nDifficulty))nDiff;
    // 8 at a player whose mana is above its life: Skill7 when the row has one
    D2UnitStrc * pPl = f.Player();
    const int nMana = Stats::GetMaxManaFromUnit(pPl);
    Stats::SetUnitStat(pPl, UNITSTAT_maxmana, (Stats::GetMaxLifeFromUnit(pPl) + (64 << 8)), 0);
    REQUIRE(Stats::GetMaxManaFromUnit(pPl) > Stats::GetMaxLifeFromUnit(pPl));
    Baal::ExecuteAction(pGame, pBaal, AiOf(pBaal), pPl, 8, nullptr);
    CHECK(ModeFits(kBaalCrab, pPl, 8, Mode(pBaal)));
    Stats::SetUnitStat(pPl, UNITSTAT_maxmana, nMana, 0);
    f.Free(pBaal);

    // 14 on Uber Baal: Skill5 straight at the target's spot, no free-spot search
    D2UnitStrc * pUber = f.Spawn(kUberBaal, 6, 0, 0x5f202);
    REQUIRE(pUber);
    Baal::ExecuteAction(pGame, pUber, AiOf(pUber), pPl, 14, nullptr);
    CHECK(Mode(pUber) == (uint32_t)MonStats(kUberBaal)->aSkMode[4]);
    f.Free(pUber);
}

TEST_CASE("quests: Baal AI only one clone at a time, and a clone without a living owner dies") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "q3baala");
    UnitScope tScope;
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 6, 0, 0x5f301);
    REQUIRE(pBaal);
    D2AiGeneralStrc * pAi = AiOf(pBaal);
    Baal::ExecuteAction(pGame, pBaal, pAi, f.Player(), 15, nullptr);
    std::vector<D2UnitStrc *> aClones;
    for (D2UnitStrc * p : UnitsOfType(UNIT_MONSTER)) {
        if ((int)p->nClassId == kBaalClone && !tScope.tBefore.count(std::make_pair((int)UNIT_MONSTER, p->nUnitGUID))) {
            aClones.push_back(p);
        }
    }
    if (aClones.size() == 1) {
        // sSpawnClone: a living minion already out stops a second one (nArgs[1] stays)
        const int nCount = V(pAi->nArgs[1]);
        Baal::ExecuteAction(pGame, pBaal, pAi, f.Player(), 15, nullptr);
        int nNow = 0;
        for (D2UnitStrc * p : UnitsOfType(UNIT_MONSTER)) {
            nNow += (int)p->nClassId == kBaalClone && !tScope.tBefore.count(std::make_pair((int)UNIT_MONSTER, p->nUnitGUID)) ? 1 : 0;
        }
        CHECK(nNow == 1);
        CHECK(V(pAi->nArgs[1]) == nCount);
        CHECK(D2Game::GAME::Event::GetTimerFrame(pGame, pBaal, kAiThinkTimer) == pGame->dwGameFrame + 5);

        // the clone's think with a living owner: actions 7, 9, 14, 15 become 2, so never a tentacle
        D2UnitStrc * pClone = aClones[0];
        for (int i = 0; i < 12; i++) {
            D2AiParamStrc tParam = Param(pClone);
            Baal::ThinkBaalCrabClone(pGame, pClone, &tParam);
            CHECK(Mode(pClone) != 9);
            pClone->eAnimMode.eMonsterMode = 1;
        }
        // the owner dead (UNITFLAG_ISDEAD): KillMonster on the clone
        pBaal->eUnitFlags |= UNITFLAG_ISDEAD;
        D2AiParamStrc tParam = Param(pClone);
        Baal::ThinkBaalCrabClone(pGame, pClone, &tParam);
        pBaal->eUnitFlags &= ~UNITFLAG_ISDEAD;
        CHECK(UnitIsDead(pClone));
    } else {
        MESSAGE("no free spot for the clone");
    }

    // a clone with no owner at all dies on its first think
    D2UnitStrc * pLone = f.Spawn(kBaalClone, -5, 0, 0x5f302);
    REQUIRE(pLone);
    D2AiParamStrc tParam = Param(pLone);
    Baal::ThinkBaalCrabClone(pGame, pLone, &tParam);
    CHECK(UnitIsDead(pLone));
}
