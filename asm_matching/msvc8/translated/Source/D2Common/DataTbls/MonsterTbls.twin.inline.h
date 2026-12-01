#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Common)
#error "D2Common header included by a module that may not use D2Common (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Common) && !defined(D2_LOADS_D2Common)
#error "internal D2Common header included from another module; include D2Common's public header (see module-gates.tsv)"
#endif

#include "Source/D2Common/DataTbls/MonsterTbls.inline.h"
#include "Source/D2Common/Units/Units.twin.inline.h"

// MonStats lookups as their callers expand them. They live here, in a header only those callers
// include, because unused statics in MonsterTbls.inline.h shift VC8's symbol phase in every TU
// that includes it. Forced inline: the callers halt (exit), and VC8 then refuses plain inline.

namespace D2Common { namespace DATATBLS { namespace MonsterTbls {

// TXT_MonStats_GetMonStats2 as the game inlines it: the MonStats2 record of a MonStats line.
static D2_FORCEINLINE D2MonStats2Txt * TXT_MonStats_GetMonStats2Inline(int32_t nClassId) {
    if (nClassId >= 0 && nClassId < ITEMS::Items::sgptDataTable->nTxtMonStatsSize) {
      const int32_t nMonStats2Id = ITEMS::Items::sgptDataTable->pTxtMonStats[nClassId].MonStatsEx;
      if (nMonStats2Id >= 0 && nMonStats2Id < ITEMS::Items::sgptDataTable->nTxtMonStatsExSize) {
        return ITEMS::Items::sgptDataTable->pTxtMonStatsEx + nMonStats2Id;
      }
    }

    return nullptr;
}

// The BaseId of a MonStats line; a class id without a line is its own base.
static D2_FORCEINLINE int32_t TXT_MonStats_GetBaseIdInline(int32_t nClassId) {
    D2MonStatsTxt* pMonStatsTxt = TXT_MonStats_GetLineInline(nClassId);
    if (!pMonStatsTxt) {
      return nClassId;
    }

    return pMonStatsTxt->BaseId;
}

// A monster unit's base class id, -1 for other units and for a base outside the MonStats table.
static D2_FORCEINLINE int32_t TXT_MonStats_GetUnitBaseIdInline(D2UnitStrc * pUnit) {
    if (Units::GetTypeInline(pUnit) == UNIT_MONSTER) {
      const int32_t nBaseId = TXT_MonStats_GetBaseIdInline(pUnit->nClassId);
      if (nBaseId >= 0 && nBaseId < ITEMS::Items::sgptDataTable->nTxtMonStatsSize) {
        return nBaseId;
      }
    }

    return -1;
}

}}} // namespace D2Common::DATATBLS::MonsterTbls
