// The monster AI unit's header inlines: the AI block accessor its callers expand.

#pragma once

#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Game/Monster/MonsterAI.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace Monster { namespace MonsterAI {

// The monster's AI block as the original's header accessor returns it.
static inline D2MonsterAiStrc * GetMonsterAiInline(D2UnitStrc * pUnit) {
    if ((!pUnit ? UNIT_COUNT : pUnit->eUnitType) == UNIT_MONSTER) {
        D2UnitDataMonsterStrc* pData = pUnit->pUnitData.pUnitDataMonster;
        return !pData ? nullptr : pData->pMonsterAi;
    }
    return nullptr;
}

}}} // namespace D2Game::Monster::MonsterAI
