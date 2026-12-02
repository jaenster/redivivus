// The monster timer dispatcher as its callers expand it.

#pragma once

#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Game/D2Game.globals.h"
#include "Source/D2Game/Game/Event/Dispatch/Monster.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace GAME { namespace Event { namespace Dispatch { namespace Monster {

// MONSTEREVENT_DefaultCallback as the game inlines it: fires the monster's timer callback for
// eTimerType. Regeneration, traps, active and removed states and periodic skills fire always;
// every other timer waits while the monster is frozen, unless it is in its mode-zero death.
static inline void MONSTEREVENT_DefaultCallbackInline(::SGAMEDATA * pGame, D2UnitStrc * pUnit, eD2TimerTypeDWORD eTimerType, int32_t nArg1, int32_t nArg2) {
    if (eTimerType > UNITEVENTCALLBACK_REMOVESKILLCOOLDOWN) {
      return;
    }

    switch (eTimerType) {
      case UNITEVENTCALLBACK_STATREGEN:
      case UNITEVENTCALLBACK_TRAP:
      case UNITEVENTCALLBACK_ACTIVESTATE:
      case UNITEVENTCALLBACK_PERIODICSKILLS:
      case UNITEVENTCALLBACK_REMOVESTATE:
        break;
      default:
        if (D2Common::DATATBLS::ItemStats::UNIT_GetUnitState(pUnit, STATE_freeze) && !UNIT::SUnit::CheckForModeZeroDeath(pUnit)) {
          return;
        }
        break;
    }

    if (pTimerMethods.fpFunctionExByType[eTimerType]) {
      pTimerMethods.fpFunctionExByType[eTimerType](pGame, pUnit, nArg1, nArg2);
    }
}

}}}}} // namespace D2Game::GAME::Event::Dispatch::Monster
