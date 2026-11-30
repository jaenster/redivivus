#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Common)
#error "D2Common header included by a module that may not use D2Common (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Common) && !defined(D2_LOADS_D2Common)
#error "internal D2Common header included from another module; include D2Common's public header (see module-gates.tsv)"
#endif

#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/D2Common.globals.h"

// SKILLS_ValidateSkillDescIndex (00627af0), an inline function of the original's headers.
// ITEM_DeserializeFromBitBuffer calls it rather than expanding it (the reader halts, so VC8 refuses
// the inline), but its frame layout shows VC8 saw the body. Nothing in StatsEx.cpp calls it, so the
// out-of-line copy the link keeps is the one the item code emits.

namespace D2Common { namespace Stats { namespace StatsEx {

inline BOOL __fastcall SKILLS_ValidateSkillDescIndex(int32_t nSkillId) {
    D2SkillsTxt* pSkillsTxt = nSkillId >= 0 && nSkillId < ITEMS::Items::sgptDataTable->nTxtSkillsCount ? ITEMS::Items::sgptDataTable->pTxtSkills + nSkillId : nullptr;
    if (pSkillsTxt) {
      int nSkillDescIndex;
      nSkillDescIndex = (int)pSkillsTxt->skilldesc;
      if (nSkillDescIndex >= 0 && nSkillDescIndex < ITEMS::Items::sgptDataTable->nTxtSkillDescSize) {
        return 1;
      }
    }

    return 0;
}

}}} // namespace D2Common::Stats::StatsEx
