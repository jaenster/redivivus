#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Game)
#error "D2Game header included by a module that may not use D2Game (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Game) && !defined(D2_LOADS_D2Game)
#error "internal D2Game header included from another module; include D2Game's public header (see module-gates.tsv)"
#endif

#include "Source/D2Game/Skills/Items.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Items/ItemMods.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace SKILLS { namespace Items {

// The rare affix group roll as the rare item generators expand it: the weighted table for items of
// version 1 and later, the classic table before that.
static inline uint16_t ITEMMOD_GetMaxAffixGroupVersionedInline(int32_t bPrefix, D2UnitStrc * pItem) {
    if (D2Common::ITEMS::Items::ITEM_GetItemData_wItemVersion(pItem) >= 1) {
      return vc8_thiscall(GetMaxToRoll)(bPrefix, pItem);
    }

    return vc8_thiscall(ITEMMOD_GetMaxAffixGroupClassic)(bPrefix, pItem);
}

// ITEMMOD_RollMagicAffixVersioned as the rare item generators expand it: the weighted roll for items of
// version 1 and later, the legacy uniform roll before that.
static inline int16_t ITEMMOD_RollMagicAffixVersionedInline(D2UnitStrc * pItem, int32_t bSpawnableOnly, int32_t bForceRoll, int32_t bApplyAffixStats, int32_t bIsPrefix, int32_t nForcedAffix) {
    if (D2Common::ITEMS::Items::ITEM_GetItemData_wItemVersion(pItem) >= 1) {
      return ITEMMOD_RollMagicAffix(pItem, bSpawnableOnly, bForceRoll, bApplyAffixStats, bIsPrefix, nForcedAffix, 0);
    }

    return ITEMMOD_RollMagicAffixLegacy(pItem, bSpawnableOnly, bForceRoll, bApplyAffixStats, bIsPrefix, nForcedAffix);
}

// True when one of the item's three prefix (or suffix) slots already holds nAffix or an affix of the
// same group. Expanded in place by the rare item generators (forced: VC8 keeps the loop out of line).
static D2_FORCEINLINE BOOL ITEMMOD_HasAffixOrAffixGroupInline(D2UnitStrc * pItem, uint16_t nAffix, int32_t bIsPrefix) {
    for (int nSlot = 0; nSlot < 3; ++nSlot) {
      const uint16_t nSlotAffix = bIsPrefix ? D2Common::ITEMS::Items::GetMagicPrefix(pItem, nSlot) : D2Common::ITEMS::Items::GetMagicSuffix(pItem, nSlot);
      D2MagicAffixTxt* pSlotAffixTxt = D2Common::DATATBLS::ItemTbls::TXT_magicaffixes_GetLine(nSlotAffix);
      if (pSlotAffixTxt) {
        D2MagicAffixTxt* pAffixTxt = D2Common::DATATBLS::ItemTbls::TXT_magicaffixes_GetLine(nAffix);
        if (nAffix == nSlotAffix || pAffixTxt->group == pSlotAffixTxt->group) {
          return TRUE;
        }
      }
    }

    return FALSE;
}

// Identifies the item and applies the properties of its three prefix and three suffix slots, as the
// rare item generators expand it in place (the asm has the loop inline; VC8 keeps a plain inline loop
// out of line).
static D2_FORCEINLINE void ITEMMOD_ApplyMagicAffixStatsInline(D2UnitStrc * pItem) {
    D2Common::ITEMS::Items::ITEM_EditItemData_eItemFlag(pItem, ITEMFLAG_IDENTIFIED, 0);
    for (int nSlot = 0; nSlot < 3; ++nSlot) {
      D2MagicAffixTxt* pPrefixTxt = D2Common::DATATBLS::ItemTbls::TXT_magicaffixes_GetLine(D2Common::ITEMS::Items::GetMagicPrefix(pItem, nSlot));
      if (pPrefixTxt) {
        D2Common::ITEMS::ItemMods::ApplyRuneAndGemStats(0, nullptr, pItem, pPrefixTxt, 0, 0);
      }

      D2MagicAffixTxt* pSuffixTxt = D2Common::DATATBLS::ItemTbls::TXT_magicaffixes_GetLine(D2Common::ITEMS::Items::GetMagicSuffix(pItem, nSlot));
      if (pSuffixTxt) {
        D2Common::ITEMS::ItemMods::ApplyRuneAndGemStats(0, nullptr, pItem, pSuffixTxt, 0, 0);
      }
    }
}

}}} // namespace D2Game::SKILLS::Items
