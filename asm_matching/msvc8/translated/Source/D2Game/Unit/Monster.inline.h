// The server monster unit's header inlines: helpers its callers expand at their call sites.

#pragma once

#include "Source/D2Game/Unit/Monster.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace UNIT { namespace Monster {

// Every caller expands it (MercHireAndReplaceMerc, the component roll and
// sRestoreMonsterStateFromInactive, on Windows and on the Mac); 1.14d also keeps an
// unreferenced out-of-line copy, which every unit that uses it emits.
inline void __fastcall SetComponent(D2UnitStrc * pUnit, uint8_t nComponent, uint8_t nValue) {
    D2UnitDataMonsterStrc* pMonsterData = pUnit && pUnit->eUnitType == UNIT_MONSTER && nComponent < 0x10 ? pUnit->pUnitData.pUnitDataMonster : nullptr;
    if (pMonsterData) {
      pMonsterData->Components[nComponent] = nValue;
    }
}

}}} // namespace D2Game::UNIT::Monster
