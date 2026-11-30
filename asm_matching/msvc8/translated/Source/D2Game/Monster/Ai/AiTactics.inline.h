// The AI tactics unit's header inlines: StartMonsterMove as its in-unit callers expanded it.

#pragma once

#include "Source/D2Game/Monster/Ai/AI.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Source/D2Game/Ai/D2AiGeneralStrc.h"
#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Monster/MonsterMode.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace Monster { namespace AI {

// StartMonsterMove as WalkRandomOffsetAroundUnit and MONSTERAI_CommandWalkRandomOffset expand it:
// forced inline, the original computed the move there with the arguments already evaluated.
static D2_FORCEINLINE int32_t StartMonsterMoveInline(::SGAMEDATA * pGame, D2UnitStrc * pUnit, D2UnitStrc * pTarget, eD2MonsterAnimMode nAnimMode, int32_t nX, int32_t nY, uint8_t nSteps, uint8_t nFlags) {
    if (nAnimMode == eD2MonsterAnimMode_ns::Run && D2Common::DATATBLS::ItemStats::UNIT_GetUnitState(pUnit, STATE_decrepify)) {
      MonsterMode::ResetEngagedCombatAndStats(pUnit);
      nAnimMode = Walk;
    }

    D2Common::PATH::DynamicPath::SetStepNum(pUnit->pPath.pDynamicPath, nSteps);
    D2ModeChangeStrc sModeChange;
    MonsterMode::MONMODE_InitModeChange(pUnit, nAnimMode, &sModeChange);
    if (pTarget) {
      sModeChange.pTargetUnit = pTarget;
    } else {
      sModeChange.nTargetX = nX;
      sModeChange.nTargetY = nY;
    }

    int32_t nResult = MonsterMode::MONSTERAI_ExecuteLifecycleTransition(pGame, &sModeChange, 1);
    if (nResult) {
      return nResult;
    }
    if (nFlags & 4) {
      GAME::Event::EVENT_RemoveUnitTimersByType(pGame, pUnit, UNITEVENTCALLBACK_AITHINK, 0);
    }
    if (nFlags & 1 && pUnit->eUnitType == UNIT_MONSTER && pUnit->pUnitData.pUnitDataMonster) {
      D2AiGeneralStrc* pAiGeneral = pUnit->pUnitData.pUnitDataMonster->pAiGeneralOrClientFlags.pAiGeneral;
      if (pAiGeneral) {
        SetUnsetAiFlag(pAiGeneral, 0x40, 1);
      }
    }
    if (nFlags & 2) {
      nResult = 1;
      if ((int32_t)(D2_SeedRoll(&pUnit->sSeed) % 100) < 70) {
        WalkRandomOffset(pGame, pUnit, 4);
      } else {
        PlanNextAiMove(pGame, pUnit, 10);
      }
    }
    return nResult;
}

}}} // namespace D2Game::Monster::AI
