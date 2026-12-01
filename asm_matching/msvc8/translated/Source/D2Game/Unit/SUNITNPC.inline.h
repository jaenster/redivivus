// The NPC unit's header inlines: helpers the server's NPC code expands at its call sites.

#pragma once

#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/Fog/Src/ErrorManager.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace UNIT { namespace SUNITNPC {

// GetHirelingNamesAndSize (00575ff0) as its callers expand it: the hireling line's name-id range,
// optionally its class, and the number of names in the range. The range test halts, so forced.
static D2_FORCEINLINE int32_t GetHirelingNamesAndSizeInline(::SGAMEDATA * pGame, int32_t nNpcClassId, int * pNameFirst, int * pNameLast, int * pClassId) {
    D2HirelingTxt* pHirelingTxt = D2Common::DATATBLS::MonsterTbls::GetHirelingEntry(pGame->bExpansion, nNpcClassId, 0, nullptr);
    if (!pHirelingTxt) {
      *pNameFirst = 0;
      *pNameLast = 0;
      *pClassId = 0;
      return -1;
    }

    *pNameFirst = pHirelingTxt->nNameFirst;
    *pNameLast = pHirelingTxt->nNameLast;
    if (pClassId) {
      *pClassId = pHirelingTxt->classId;
    }

    if (*pNameLast - *pNameFirst + 1 == -1) {
      Fog::Src::ErrorManager::ERROR_UnrecoverableInternalError_Halt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x60);
      exit(-1);
    }

    return *pNameLast - *pNameFirst + 1;
}

}}} // namespace D2Game::UNIT::SUNITNPC
