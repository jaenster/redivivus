#pragma once
// CLIENT_GetEffectiveInventory as the original's header defines it: an out-of-line inline whose body
// every user sees. Gfx.cpp holds its code; GfxUtil.cpp includes it because the body steers
// GFXUTIL_BuildCofParams' frame (codegen-chosen: the callee body visible to its caller).

#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Client/Unit/CUnit.h"
#include "Source/D2Client/Engine/Gfx.h"

namespace D2Client { namespace Engine { namespace Gfx {

// The flag bit as the original's header getter returns it: a value of its own, tested in a register.
static D2_FORCEINLINE uint32_t GFX_UnitFlagsEx3Bit(D2UnitStrc * p) {
    if (!p) {
        return 0;
    }
    return p->eUnitFlagsEx >> 3 & 1;
}

__declspec(noinline) inline D2InventoryStrc * __fastcall CLIENT_GetEffectiveInventory(D2UnitStrc * pUnit, int * pUnit2) {
    D2UnitStrc* pOwnerUnit;
    if (!(pUnit && GFX_UnitFlagsEx3Bit(pUnit))) {
      if (pUnit2) {
        *pUnit2 = 0;
      }

      return pUnit->pInventory;
    }

    {
      BOOL bHasStateFlag;
      bHasStateFlag = D2Common::DATATBLS::ItemStats::ITEMSTATS_CheckUnitHasStateFlagIndex(pUnit, 0x25);
      if (bHasStateFlag) {
        pOwnerUnit = UNIT::CUnit::MISSILE_GetOwnerUnit(pUnit);
        if (pOwnerUnit) {
          if (pUnit2) {
            *pUnit2 = 1;
          }

          return pOwnerUnit->pInventory;
        }
      }
    }
    if (pUnit2) {
      *pUnit2 = 0;
    }

    return pUnit->pInventory;
}

}}} // namespace D2Client::Engine::Gfx
