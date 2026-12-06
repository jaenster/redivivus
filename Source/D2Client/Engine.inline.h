// The client engine's header inlines: player-data getters its callers expand at their call sites.

#pragma once

#include "Source/D2Client/Engine.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Client::Engine {

// The pending-interaction getters: INPUT_ValidateSkillAction (004621d0) expands them with their
// guards re-tested at every use; 1.14d also keeps unreferenced out-of-line copies (keep_ in Engine.cpp).
inline int __fastcall Unreferenced_004607d0(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->eUnitType == UNIT_PLAYER && pUnit->pUnitData.pUnitDataPlayer) {
      return pUnit->pUnitData.pUnitDataPlayer->eQueuedSkillId;
    }

    return 0;
}

inline int __fastcall Unreferenced_004607f0(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->eUnitType == UNIT_PLAYER && pUnit->pUnitData.pUnitDataPlayer) {
      return pUnit->pUnitData.pUnitDataPlayer->eTargetUnitType;
    }

    return 0;
}

inline int __fastcall Unreferenced_00460810(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->eUnitType == UNIT_PLAYER && pUnit->pUnitData.pUnitDataPlayer) {
      return pUnit->pUnitData.pUnitDataPlayer->nTargetUnitGUID;
    }

    return 0;
}

} // namespace D2Client::Engine
