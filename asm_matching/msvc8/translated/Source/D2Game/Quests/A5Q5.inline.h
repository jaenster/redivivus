#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Game)
#error "D2Game header included by a module that may not use D2Game (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Game) && !defined(D2_LOADS_D2Game)
#error "internal D2Game header included from another module; include D2Game's public header (see module-gates.tsv)"
#endif

#include "Source/D2Headers/d2_platform.h"

// The Ancients' class test as the Act V quest code expands it: two signed compares against the
// first and the last statue (jl / jg in Q35_Callback00_NpcActivate, 0058c440).

namespace D2Game { namespace Quests { namespace QUESTS { namespace A5Q5 {

static inline bool Q35_IsAncientStatue(eD2MonsterClassId nClassId) {
    if (nClassId < MonsterUnitAncientStatue1) {
      return false;
    }

    if (nClassId > MonsterUnitAncientStatue3) {
      return false;
    }

    return true;
}

}}}} // namespace D2Game::Quests::QUESTS::A5Q5
