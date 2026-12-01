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

// The property-function helpers of the original's ItemMods.cpp that it expands at their call
// sites. VC8 at /Ob1 expands only functions marked inline, so the out-of-line copies call these
// and the callers that the original expanded them in use them directly.

// The original's min/max macros: the chosen argument is evaluated a second time, which is why a
// call inside D2_MIN appears twice in the asm (ITEM_GetMaxSockCount in ITEMPROP_SetSockets).
#ifndef D2_MIN
#define D2_MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef D2_MAX
#define D2_MAX(a, b) ((a) > (b) ? (a) : (b))
#endif

namespace D2Common { namespace ITEMS { namespace ItemMods {

// Unreferenced_0065e9b0 as the game inlines it: ITEMPROP_AddMinDamage 0065ecf0, ITEMPROP_AddMaxDamage 0065ee80.
static inline D2ItemsTxt * Unreferenced_0065e9b0Inline(D2UnitStrc * pUnit, D2UnitStrc * pFallback) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM) {
      int nClassId = pUnit->nClassId;
      return DATATBLS::ItemTbls::TXT_Items_GetLine(nClassId);
    }

    return DATATBLS::ItemTbls::TXT_Items_GetLine(!pFallback ? -1 : pFallback->nClassId);
}

// The roll of a property's min..max range as the game expands it in each property function: the
// bounds are swapped when reversed, and items of version 1 and later include the upper bound.
static D2_FORCEINLINE int32_t ITEMMODS_RollPropertyValueInline(D2UnitStrc * pItem, int32_t nMin, int32_t nMax) {
    if (nMax == nMin) {
      return nMin;
    }
    if (nMax < nMin) {
      int32_t nSwap = nMax;
      nMax = nMin;
      nMin = nSwap;
    }

    int32_t nRange;
    if (Items::ITEM_GetItemData_wItemVersion(pItem) < 1) {
      nRange = nMax - nMin;
    } else {
      nRange = nMax - nMin + 1;
    }

    return nMin + Seed::RANDOM_RandomNumberSelector(Items::GetItemSeed(pItem), nRange);
}

}}} // namespace D2Common::ITEMS::ItemMods
