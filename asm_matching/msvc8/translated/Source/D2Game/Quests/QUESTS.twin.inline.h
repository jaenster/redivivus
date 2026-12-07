#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Game)
#error "D2Game header included by a module that may not use D2Game (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Game) && !defined(D2_LOADS_D2Game)
#error "internal D2Game header included from another module; include D2Game's public header (see module-gates.tsv)"
#endif

#include "Source/D2Common/D2Common.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace Quests { namespace QUESTS {

// A superunique's hard-coded index (superuniques.txt hcIdx), -1 out of range. Forced inline: both
// builds expand it at every site (QUEST_OnMonsterKilled, SPAWN_UniqueMonster; the Mac calls nothing),
// and Windows keeps an uncalled __fastcall out-of-line copy at 00543560 (keep_00543560 in QUESTS.cpp).
// In the header only its callers include.
D2_FORCEINLINE int __fastcall Unreferenced_00543560(int nIndex) {
    if (nIndex >= 0 && nIndex < D2Common::ITEMS::Items::sgptDataTable->nTxtSuperUniquesSize) {
      return D2Common::ITEMS::Items::sgptDataTable->pTxtSuperUniques[nIndex].hcIdx;
    }

    return -1;
}

}}} // namespace D2Game::Quests::QUESTS
