// CollectModulesCallback (00402c30): the inline __fastcall module-table append that
// crashy's module enumeration expands. An ordinary object's COMDAT that the link kept
// among crashy's /LTCG code (evidence/flags.md "/GL for crashy"), so built without /GL.

#include "3rdparty/crashy/crashyRoot.h"
#include "Source/Fog/Fog.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/Fog/Debug.h"
#include "Source/D2Common/D2Common.h"

namespace Fog { namespace _3rdparty { namespace crashy {
bool __fastcall CollectModulesCallback(D2FogDebugModuleEntryStrc * pSrcEntry, D2FogDebugModuleTableStrc * pTable) {
    int iVar1;
    if (!pTable) {
      return false;
    }

    D2FogDebugModuleEntryStrc* pDVar2 = pTable->aEntries + pTable->nCount;
    *pDVar2 = *pSrcEntry;
    pTable->nCount++;
    return pTable->nCount < 0x100;
}
}}} // namespace Fog::_3rdparty::crashy
