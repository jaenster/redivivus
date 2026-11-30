#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Common)
#error "D2Common header included by a module that may not use D2Common (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Common) && !defined(D2_LOADS_D2Common)
#error "internal D2Common header included from another module; include D2Common's public header (see module-gates.tsv)"
#endif

#include "Source/D2Common/DataTbls/MonsterTbls.inline.h"

// MonStats lookups as the monster AI expands them. They live here, in a header only the AI TUs
// include, because unused statics in MonsterTbls.inline.h shift VC8's symbol phase in every TU
// that includes it.

namespace D2Common { namespace DATATBLS { namespace MonsterTbls {

// ValidateClassId as the game inlines it at its call sites: the class id, or -1 when it is
// outside monstats.
static inline int32_t ValidateClassIdInline(int32_t nClassId) {
    if (nClassId < 0 || nClassId >= ITEMS::Items::sgptDataTable->nTxtMonStatsSize) {
      return -1;
    }

    return nClassId;
}

}}} // namespace D2Common::DATATBLS::MonsterTbls
