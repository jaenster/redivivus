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

// PARTY_GetLivingPartyMemberCountInSameLevel as PARTY_SplitGoldToPartyMembers expands it.
static inline uint32_t PARTY_GetLivingPartyMemberCountInSameLevelInline(::SGAMEDATA * pGame, D2UnitStrc * pUnit) {
    DWORD dwCount = 0;
    PARTY_IteratePartyMembersInSameLevel(pGame, pUnit, (pfnPartyMemberFilter)PARTY_CountLivingUnitsCallback, &dwCount);
    return dwCount;
}

// ChangeGoldForPlayer as PARTY_SplitGoldToPartyMembers expands it for the lone-player share.
// The exported ChangeGoldForPlayer keeps its own body: built on this twin, VC8 emits it as a call.
static inline void ChangeGoldForPlayerInline(D2UnitStrc * pUnit, eD2UnitStat eUnitStat, int32_t nGoldDifference) {
    if (!pUnit) {
      return;
    }

    int nCurrentGold = D2Common::Stats::StatsEx::STATSEX_GetCurrentStat(pUnit, eUnitStat, 0);
    nCurrentGold += nGoldDifference;
    if (nCurrentGold < 0) {
      D2Common::Stats::StatsEx::STATLIST_SetUnitStat(pUnit, eUnitStat, 0, 0);
      return;
    }
    if (pUnit->eUnitType == UNIT_PLAYER) {
      uint32_t nGoldLimit;
      switch (eUnitStat) {
        case UNITSTAT_gold:
          {
            nGoldLimit = D2Common::Units::GetInventoryGoldLimit(pUnit);
            if (nCurrentGold > (int)nGoldLimit) {
              D2Common::Stats::StatsEx::STATLIST_SetUnitStat(pUnit, UNITSTAT_gold, 0, 0);
              return;
            }

            break;
          }
        case UNITSTAT_goldbank:
          {
            nGoldLimit = D2Common::Units::GetStashGoldLimit(pUnit);
            if (nCurrentGold > (int)nGoldLimit) {
              D2Common::Stats::StatsEx::STATLIST_SetUnitStat(pUnit, UNITSTAT_goldbank, 0, 0);
              return;
            }

            break;
          }
      }
    }

    D2Common::Stats::StatsEx::STATLIST_AddUnitStat(pUnit, eUnitStat, nGoldDifference, 0);
}

}}} // namespace D2Game::UNIT::Party
