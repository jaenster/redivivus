#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Common)
#error "D2Common header included by a module that may not use D2Common (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Common) && !defined(D2_LOADS_D2Common)
#error "internal D2Common header included from another module; include D2Common's public header (see module-gates.tsv)"
#endif

#include "Source/D2Common/Items/ItemMods.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/D2UnitStrc.h"

#include "Source/D2Headers/D2MinMax.h"

namespace D2Common { namespace ITEMS { namespace ItemMods {

// Roll for sApplyRandomStatValue's maximized path (0065c5e0). The bounds are
// swapped when reversed. Items of version 1 and later include the upper bound.
static inline int32_t RollPropertyValueInline(D2UnitStrc * pItem, int32_t nMin, int32_t nMax) {
    if (nMax == nMin) {
      return nMin;
    }
    if (nMax < nMin) {
      int32_t nSwap = nMax;
      nMax = nMin;
      nMin = nSwap;
    }

    int32_t nRange;
    if (Items::GetItemDataItemVersion(pItem) < 1) {
      nRange = nMax - nMin;
    } else {
      nRange = nMax - nMin + 1;
    }

    return nMin + Seed::RandomRandomNumberSelector(Items::GetItemSeed(pItem), nRange);
}

}}} // namespace D2Common::ITEMS::ItemMods
