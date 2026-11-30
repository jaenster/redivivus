#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Common)
#error "D2Common header included by a module that may not use D2Common (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Common) && !defined(D2_LOADS_D2Common)
#error "internal D2Common header included from another module; include D2Common's public header (see module-gates.tsv)"
#endif

#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2UnitDataItemStrc.h"
#include "Source/D2Common/Units/Units.twin.inline.h"

// The item helpers of the original's D2Common/CmnItems.h that it expands at their call sites.
// VC8 at /Ob1 expands only functions marked inline, so the exported copies call these and the
// callers that the original expanded them in use them directly. They live in their own header,
// included only by those callers: an unused static in a widely included header shifts VC8's
// register and frame choices in unrelated functions.

namespace D2Common { namespace ITEMS { namespace Items {

// ITEM_GetItemsTxt_nWidthAndHeight (006286c0) as the game inlines it: ITEM_SetSocketCount 0062be00.
static inline void ITEM_GetItemsTxt_nWidthAndHeightInline(D2UnitStrc * pUnit, uint8_t * pWidth, uint8_t * pHeight) {
    if (!(pUnit && pUnit->eUnitType == UNIT_ITEM)) {
      return;
    }

    int nClassId = pUnit->nClassId;
    D2ItemsTxt* pItemsTxt = DATATBLS::ItemTbls::TXT_Items_GetLine(nClassId);
    if (!pItemsTxt) {
      return;
    }

    *pWidth = pItemsTxt->bInvWidth;
    *pHeight = pItemsTxt->bInvHeight;
}

// ITEM_EditItemData_eItemFlag as the game inlines it: ITEM_SetSocketCount 0062be00.
static inline void ITEM_EditItemData_eItemFlagInline(D2UnitStrc * pUnit, eD2ItemFlag eItemFlag, BOOL bSet) {
    if (!(pUnit && pUnit->eUnitType == UNIT_ITEM)) {
      return;
    }

    D2UnitDataItemStrc* pItemData = pUnit->pUnitData.pUnitDataItem;
    if (!pItemData) {
      return;
    }
    if (bSet) {
      pItemData->dwItemFlags |= eItemFlag;
      return;
    }

    pItemData->dwItemFlags &= ~eItemFlag;
}

// GetItemQuality (00627e70) as the game inlines it: ITEM_RollSocketCount 0062bcb0.
static inline eD2ItemQuality GetItemQualityInline(D2UnitStrc * pUnit) {
    if (Units::GetTypeInline(pUnit) == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      return pUnit->pUnitData.pUnitDataItem->eQuality;
    }

    return QUALITY_NORMAL;
}

// ITEM_GetItemsTxt_bHasInv as the game inlines it: ITEMS_CountContainerItems 0062a900.
static inline int32_t ITEM_GetItemsTxt_bHasInvInline(D2UnitStrc * pUnit) {
    if (!(pUnit && pUnit->eUnitType == UNIT_ITEM)) {
      return 0;
    }

    int nClassId = pUnit->nClassId;
    D2ItemsTxt* pItemsTxt = DATATBLS::ItemTbls::TXT_Items_GetLine(nClassId);
    if (pItemsTxt) {
      return pItemsTxt->bHasInv;
    }

    return 0;
}

}}} // namespace D2Common::ITEMS::Items
