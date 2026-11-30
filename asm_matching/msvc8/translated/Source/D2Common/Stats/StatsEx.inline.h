#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Common)
#error "D2Common header included by a module that may not use D2Common (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Common) && !defined(D2_LOADS_D2Common)
#error "internal D2Common header included from another module; include D2Common's public header (see module-gates.tsv)"
#endif

#include "Source/D2Common/Stats/StatsEx.h"

// The stat-list getters of the original's StatsEx.cpp that it expands at their call sites. VC8 at
// /Ob1 expands only functions marked inline, so the out-of-line copies call these and the callers
// that the original expanded them in use them directly.

namespace D2Common { namespace Stats { namespace StatsEx {

// STATLIST_GetStatBonusFromList (00625520) as the game inlines it: STATLIST_GetStatBonusFromLists 00625560.
static inline int STATLIST_GetStatBonusFromListInline(D2StatListExStrc * pStatList, eD2UnitStat eUnitStat, uint32_t nLayer) {
    if (!pStatList) {
      return 0;
    }

    int32_t nMinShifted = STATLIST_GetStatValueByIdAndLayer(pStatList, eUnitStat, (uint16_t)nLayer);
    int32_t nBaseValue = STATLIST_GetStatFromBaseArray(pStatList, eUnitStat, (uint16_t)nLayer);
    return nMinShifted - nBaseValue;
}

}}} // namespace D2Common::Stats::StatsEx
