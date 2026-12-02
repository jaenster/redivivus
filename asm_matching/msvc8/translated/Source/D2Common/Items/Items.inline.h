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
#include "Source/Fog/BitBuffer.h"

// windef.h's min/max, which the non-Windows builds do not have.
#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif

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

static D2_FORCEINLINE eD2ItemFlag ITEM_GetItemData_eD2ItemFlagInline(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      return pUnit->pUnitData.pUnitDataItem->dwItemFlags;
    }

    return 0;
}

// An item-data flag test as the game inlines it: ITEMS_CalcTransactionCost 0062efb0 reads the
// flags without a null check on the unit.
static inline uint32_t ITEM_CheckItemDataFlagInline(D2UnitStrc * pItem, eD2ItemFlag eItemFlag) {
    if (pItem->eUnitType == UNIT_ITEM && pItem->pUnitData.pUnitDataItem) {
      return pItem->pUnitData.pUnitDataItem->dwItemFlags & eItemFlag;
    }

    return 0;
}

static inline D2ItemStatCostTxt * TXT_ItemStatCost_GetLineInline(eD2UnitStat eUnitStat) {
    if ((int)eUnitStat >= 0 && (int)eUnitStat < sgptDataTable->nTxtItemStatCostSize) {
      return sgptDataTable->pTxtItemStatCost + eUnitStat;
    }

    return nullptr;
}

// Two more stat-cost line getters that ITEM_DeserializeFromBitBuffer (0062cbe0) expands, each with
// its own bounds-test order (the asm tells the three apart). The reader halts, so VC8 refuses a
// plain inline there.
static D2_FORCEINLINE D2ItemStatCostTxt * ITEMS_GetStatCostRecordInline(eD2UnitStat eUnitStat) {
    if ((int)eUnitStat < sgptDataTable->nTxtItemStatCostSize && (int)eUnitStat >= 0) {
      return sgptDataTable->pTxtItemStatCost + eUnitStat;
    }

    return nullptr;
}

static D2_FORCEINLINE D2ItemStatCostTxt * ITEMS_GetItemStatCostTxtInline(eD2UnitStat eUnitStat) {
    if ((int)eUnitStat < 0 || (int)eUnitStat >= sgptDataTable->nTxtItemStatCostSize) {
      return nullptr;
    }

    return sgptDataTable->pTxtItemStatCost + eUnitStat;
}

// The bit reader of the original's item code, a thin wrapper over Fog's.
static inline uint32_t BITMANIP_ReadInline(D2BitBufferStrc * pBitBuffer, int32_t nBits) {
    return Fog::BitBuffer::ReadUnsigned(pBitBuffer, nBits);
}

static inline void SetMagixPrefixInline(D2UnitStrc * pUnit, int32_t wMagicPrefix, int32_t nIndex) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      pUnit->pUnitData.pUnitDataItem->wMagicPrefix[nIndex] = wMagicPrefix;
    }
}

// Whether an item lies on the floor (on the ground or still dropping).
static inline BOOL ITEMS_IsOnGroundInline(D2UnitStrc * pItem) {
    if (pItem && (pItem->eAnimMode.eItemMode == Ground || pItem->eAnimMode.eItemMode == Dropped)) {
      return TRUE;
    }

    return FALSE;
}

// ItemTypes_GetLine (D2Common::ITEMS::Items) as the game inlines it: GAME_GetItemQuality 00558640.
static inline D2ItemTypesTxt * ItemTypes_GetLineInline(int32_t nItemType) {
    if (nItemType >= 0 && nItemType < sgptDataTable->nTxtItemTypesSize) {
      return sgptDataTable->pTxtItemTypes + nItemType;
    }

    return nullptr;
}

}}} // namespace D2Common::ITEMS::Items
