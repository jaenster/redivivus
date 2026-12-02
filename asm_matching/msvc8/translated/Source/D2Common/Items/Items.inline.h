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
static D2_FORCEINLINE eD2ItemQuality GetItemQualityInline(D2UnitStrc * pUnit) {
    if (Units::GetTypeInline(pUnit) == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      return pUnit->pUnitData.pUnitDataItem->eQuality;
    }

    return QUALITY_NORMAL;
}

// ITEM_GetItemsTxt_bHasInv as the game inlines it: ITEMS_CountContainerItems 0062a900, GetItemColor 0062c100.
static inline int32_t ITEM_GetItemsTxt_bHasInvInline(D2UnitStrc * pUnit) {
    if (Units::GetTypeInline(pUnit) != UNIT_ITEM) {
      return 0;
    }

    D2ItemsTxt* pItemsTxt = DATATBLS::ItemTbls::TXT_Items_GetLine(Units::GetClassIdInline(pUnit));
    if (pItemsTxt) {
      return pItemsTxt->bHasInv;
    }

    return 0;
}

// ITEMS_ValidateItemQualityCode (0062a250) as the game inlines it: GetItemColor 0062c100.
static inline char ITEMS_ValidateItemQualityCodeInline(int32_t nCode, uint32_t nQuality) {
    if (nCode <= 0 || nCode >= 9 || (int32_t)nQuality < 0 || (int32_t)nQuality >= 0x15) {
      return '\0';
    }

    uint8_t nPacked = nQuality & 0x1f;
    nPacked += nCode << 5;
    return (char)nPacked;
}
// GetMagicSuffix as the game inlines it: GetItemColor 0062c100.
static D2_FORCEINLINE uint16_t GetMagicSuffixInline(D2UnitStrc * pUnit, int nIndex) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      return pUnit->pUnitData.pUnitDataItem->wMagicSuffix[nIndex];
    }

    return 0;
}

static D2_FORCEINLINE uint16_t GetMagicPrefixInline(D2UnitStrc * pUnit, int32_t nIndex) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      return pUnit->pUnitData.pUnitDataItem->wMagicPrefix[nIndex];
    }

    return 0;
}

static inline uint16_t GetAutoMagicInline(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      return pUnit->pUnitData.pUnitDataItem->wAutoMagic;
    }

    return 0;
}

// ITEMS_WriteClampedValueToBitBuffer (0062af50) as the game inlines it at the call sites with a constant width.
static D2_FORCEINLINE void ITEMS_WriteClampedValueToBitBufferInline(int32_t nBits, uint32_t nValue, D2BitBufferStrc * pBitBuffer) {
    if (nBits != 32) {
      nValue = min(max(nValue, 0), (1 << D2_SHIFT_COUNT(nBits)) - 1); // steer-ok: windef.h min/max macros
    }

    Fog::BitBuffer::WriteValueToBitBuffer(pBitBuffer, nValue, nBits);
}

static inline eD2BodyLoc GetBodyLocationInline(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      return pUnit->pUnitData.pUnitDataItem->eBodyLoc;
    }

    return BODYLOC_NONE;
}

static inline eInventoryPage ITEM_GetContainingInventoryPageInline(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      return pUnit->pUnitData.pUnitDataItem->ePage;
    }

    return INVPAGE_None;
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

static D2_FORCEINLINE char * ITEM_GetItemData_szPlayerNameInline(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      return pUnit->pUnitData.pUnitDataItem->szPlayerName;
    }

    return nullptr;
}

static D2_FORCEINLINE uint8_t ITEM_GetItemData_nEarLevelInline(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      return pUnit->pUnitData.pUnitDataItem->nEarLevel;
    }

    return 1;
}

// The item-data getters SerializeComplexItem (0062fff0) expands: ITEM_GetItemData_wItemVersion
// (0062a670) with its three halts, ITEM_GetItemData_nItemLevel (006281e0) and
// ITEM_GetItemData_bVariant (006283f0). The writer halts, so VC8 refuses a plain inline there;
// these and the getters above that it expands are forced.
static D2_FORCEINLINE uint16_t ITEM_GetItemData_wItemVersionInline(D2UnitStrc * pUnit) {
    if (!pUnit) {
      Fog::Src::ErrorManager::ERROR_UnrecoverableInternalError_Halt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x1504);
      exit(-1);
    }

    if (pUnit->eUnitType != UNIT_ITEM) {
      Fog::Src::ErrorManager::ERROR_UnrecoverableInternalError_Halt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x1505);
      exit(-1);
    }

    if (!pUnit->pUnitData.pUnitDataItem) {
      Fog::Src::ErrorManager::ERROR_UnrecoverableInternalError_Halt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x1507);
      exit(-1);
    }

    return pUnit->pUnitData.pUnitDataItem->wItemVersion;
}

static D2_FORCEINLINE int32_t ITEM_GetItemData_nItemLevelInline(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      D2UnitDataItemStrc* pItemData = pUnit->pUnitData.pUnitDataItem;
      if (pItemData->nItemLevel < 1) {
        pItemData->nItemLevel = 1;
      }

      return pItemData->nItemLevel;
    }

    return 1;
}

static D2_FORCEINLINE uint8_t ITEM_GetItemData_bVariantInline(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      return pUnit->pUnitData.pUnitDataItem->bVariant;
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

// The item-data setters as ITEM_DeserializeFromBitBuffer (0062cbe0) expands them.
static inline void SetBodyLocInline(D2UnitStrc * pUnit, eD2BodyLoc eBodyLoc) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      pUnit->pUnitData.pUnitDataItem->eBodyLoc = eBodyLoc;
    }
}

static inline void ITEM_SetItemData_ePageInline(D2UnitStrc * pUnit, eInventoryPage ePage) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      pUnit->pUnitData.pUnitDataItem->ePage = ePage;
    }
}

static inline void ITEM_SetItemData_nItemLevelInline(D2UnitStrc * pUnit, int32_t nLevel) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      if (nLevel < 1) {
        nLevel = 1;
      }

      pUnit->pUnitData.pUnitDataItem->nItemLevel = nLevel;
    }
}

static inline void SetItemQualityInline(D2UnitStrc * pUnit, eD2ItemQuality eItemQuality) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      pUnit->pUnitData.pUnitDataItem->eQuality = eItemQuality;
    }
}

static inline void ITEM_SetItemData_bVariantInline(D2UnitStrc * pUnit, BYTE bVariant) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      pUnit->pUnitData.pUnitDataItem->bVariant = bVariant;
    }
}

static inline void SetAutoMagicInline(D2UnitStrc * pUnit, int16_t wAutoMagic) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      pUnit->pUnitData.pUnitDataItem->wAutoMagic = wAutoMagic;
    }
}

static inline void SetMagixPrefixInline(D2UnitStrc * pUnit, int32_t wMagicPrefix, int32_t nIndex) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      pUnit->pUnitData.pUnitDataItem->wMagicPrefix[nIndex] = wMagicPrefix;
    }
}

static inline void SetMagicSuffixInline(D2UnitStrc * pUnit, int32_t wMagicSuffix, int32_t nIndex) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      pUnit->pUnitData.pUnitDataItem->wMagicSuffix[nIndex] = wMagicSuffix;
    }
}

static inline void ITEM_SetItemData_nEarLevelInline(D2UnitStrc * pUnit, uint8_t nEarLevel) {
    if (pUnit && pUnit->eUnitType == UNIT_ITEM && pUnit->pUnitData.pUnitDataItem) {
      pUnit->pUnitData.pUnitDataItem->nEarLevel = nEarLevel;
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
