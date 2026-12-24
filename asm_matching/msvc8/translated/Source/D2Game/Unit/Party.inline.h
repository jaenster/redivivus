// The party unit's header inlines: helpers the server's party code expands at its call sites.

#pragma once

#include "Source/D2Game/Unit/Party.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace UNIT { namespace Party {

// ChangeGoldForPlayer as SplitGoldToPartyMembers expands it for the lone-player share.
// The exported ChangeGoldForPlayer keeps its own body: built on this twin, VC8 emits it as a call.
static inline void ChangeGoldForPlayerInline(::UNIT * pUnit, eD2UnitStat eUnitStat, int32_t nGoldDifference) {
    if (!pUnit) {
      return;
    }

    int nCurrentGold = D2Common::Stats::StatsEx::StatsGetCurrentStat(pUnit, eUnitStat, 0);
    nCurrentGold += nGoldDifference;
    if (nCurrentGold < 0) {
      D2Common::Stats::StatsEx::SetUnitStat(pUnit, eUnitStat, 0, 0);
      return;
    }
    if (pUnit->eType == UNIT_PLAYER) {
      uint32_t nGoldLimit;
      switch (eUnitStat) {
        case STATS_GOLD:
          {
            nGoldLimit = D2Common::Units::GetInventoryGoldLimit(pUnit);
            if (nCurrentGold > (int)nGoldLimit) {
              D2Common::Stats::StatsEx::SetUnitStat(pUnit, STATS_GOLD, 0, 0);
              return;
            }

            break;
          }
        case STATS_GOLDBANK:
          {
            nGoldLimit = D2Common::Units::GetStashGoldLimit(pUnit);
            if (nCurrentGold > (int)nGoldLimit) {
              D2Common::Stats::StatsEx::SetUnitStat(pUnit, STATS_GOLDBANK, 0, 0);
              return;
            }

            break;
          }
      }
    }

    D2Common::Stats::StatsEx::AddUnitStat(pUnit, eUnitStat, nGoldDifference, 0);
}

}}} // namespace D2Game::UNIT::Party
