#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Common)
#error "D2Common header included by a module that may not use D2Common (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Common) && !defined(D2_LOADS_D2Common)
#error "internal D2Common header included from another module; include D2Common's public header (see module-gates.tsv)"
#endif

#include "Source/D2Common/Skills/Skills.inline.h"

namespace D2Common { namespace Skills {

// GetSkillDescription as the game inlines it at its call sites. Static inline, and in a header
// only its callers include, for the reason Units.twin.inline.h gives: unused statics in
// Skills.inline.h shift VC8's register and frame choices in every TU that includes it.
static inline D2SkillDescTxt * GetSkillDescriptionInline(eD2Skills eSkillId) {
    D2SkillsTxt* pSkillsTxt = TXT_Skills_GetLineInline(eSkillId);
    if (pSkillsTxt) {
      int nSkillDescIdx = pSkillsTxt->skilldesc;
      if (nSkillDescIdx >= 0 && nSkillDescIdx < ITEMS::Items::sgptDataTable->nTxtSkillDescSize) {
        return ITEMS::Items::sgptDataTable->pTxtSkillDesc + nSkillDescIdx;
      }
    }

    return nullptr;
}

// MISSILE_GetBoltSpeed as the game inlines it at its call sites (the client's meteor hit function
// computes the centre missile's frame count with it in place).
static inline int32_t MISSILE_GetBoltSpeedInline(eD2Skills eSkill, int32_t nSkillLevel) {
    D2SkillsTxt* pSkillsTxtLine = TXT_Skills_GetLineInline(eSkill);
    if (!pSkillsTxtLine) {
      return 0;
    }
    if (nSkillLevel <= 0) {
      return 0;
    }

    return (nSkillLevel - 1) * pSkillsTxtLine->Param[3] + pSkillsTxtLine->Param[2];
}

}} // namespace D2Common::Skills
