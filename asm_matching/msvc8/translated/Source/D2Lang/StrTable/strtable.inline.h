#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Lang)
#error "D2Lang header included by a module that may not use D2Lang (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Lang) && !defined(D2_LOADS_D2Lang)
#error "internal D2Lang header included from another module; include D2Lang's public header (see module-gates.tsv)"
#endif

#include <cstdlib>
#include "Source/D2Lang/StrTable/strtable.h"
#include "Source/D2Lang/D2Lang.globals.h"
#include "Source/Fog/Fog.h"
#include "Source/D2Headers/d2_platform.h"

// The string-table lookups of the original's strtable.cpp that it expands at their call sites. VC8
// at /Ob1 expands only functions marked inline, so the out-of-line export calls these and the
// callers that the original expanded them in use them directly.

namespace D2Lang { namespace StrTable { namespace strtable {

uint16_t * __fastcall STRTABLE_GetStringByIndex(D2StringTableTblFileStrc * pStrTable, uint16_t * * ppEntryTable, uint16_t wRawIndex);

// GetLocaleString (00524a30) as the game inlines it: STRTABLE_LoadAbbreviationSymbols 00525770.
// Indices from 20000 come from the expansion table, from 10000 the patch table, the rest (and any
// index those tables lack) from the base table, which must be loaded. It halts, so force-inline.
D2_FORCEINLINE uint16_t * GetLocaleStringInline(uint16_t nStringIndex) {
    uint16_t* pResult;
    if (nStringIndex >= 20000) {
      if (!gpStringTableExpansion) {
        nStringIndex = 0x2b46;
      } else {
        pResult = STRTABLE_GetStringByIndex(gpStringTableExpansion, gpStringIndexExpansion, nStringIndex - 20000);
        if (pResult) {
          return pResult;
        }
      }
    }
    if (gpStringTablePatchD2 && nStringIndex >= 10000) {
      pResult = STRTABLE_GetStringByIndex(gpStringTablePatchD2, gpStringIndexPatchD2, nStringIndex - 10000);
      if (pResult) {
        return pResult;
      }
    }
    if (!gpStringTableBase) {
      Fog::Src::ErrorManager::ERROR_UnrecoverableInternalError_Halt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x246);
      exit(-1);
    }

    return STRTABLE_GetStringByIndex(gpStringTableBase, gpStringIndexBase, nStringIndex);
}

}}} // namespace D2Lang::StrTable::strtable
