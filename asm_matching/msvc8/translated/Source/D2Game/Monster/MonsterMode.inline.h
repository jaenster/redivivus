// The monster-mode header inlines: the MonStats accessor the original's callers expand.

#pragma once

#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Game/Monster/MonsterMode.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace Monster { namespace MonsterMode {

// The unit's MonStats.txt line; null for no unit or a class id outside the table.
static inline D2MonStatsTxt * GetMonStatsTxtFromUnitInline(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->nClassId >= 0 && pUnit->nClassId < D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize) {
      return D2Common::ITEMS::Items::sgptDataTable->pTxtMonStats + pUnit->nClassId;
    }

    return nullptr;
}

}}} // namespace D2Game::Monster::MonsterMode
