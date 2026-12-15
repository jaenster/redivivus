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
// that includes it.

namespace D2Common { namespace DATATBLS { namespace MonsterTbls {

// The BaseId of a MonStats line; a class id without a line is its own base.
static inline int32_t TXT_MonStats_GetBaseIdInline(int32_t nClassId) {
    D2MonStatsTxt* pMonStatsTxt = MonStatsGetLine(nClassId);
    if (!pMonStatsTxt) {
      return nClassId;
    }

    return pMonStatsTxt->BaseId;
}

// A monster unit's base class id, -1 for other units and for a base outside the MonStats table.
// VC8 needs forced inlining here to expand this check in sPlaySkillSound (004c8970).
static D2_FORCEINLINE int32_t TXT_MonStats_GetUnitBaseIdInline(D2UnitStrc * pUnit) {
    if (Units::GetType(pUnit) == UNIT_MONSTER) {
      const int32_t nBaseId = TXT_MonStats_GetBaseIdInline(pUnit->nClassId);
      if (nBaseId >= 0 && nBaseId < ITEMS::Items::sgptDataTable->nTxtMonStatsSize) {
        return nBaseId;
      }
    }

    return -1;
}

}}} // namespace D2Common::DATATBLS::MonsterTbls
