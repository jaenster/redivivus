// The AI-general header inlines: the accessors the original's callers expand.

#pragma once

#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/Monster/Ai/AI.h"
#include "Source/D2Common/Units/Units.twin.inline.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace Ai { namespace AiGeneral {

// A monster's AI-general block; null for no unit, a non-monster, or a monster without data.
static inline D2AiGeneralStrc * GetAiGeneralFromUnitInline(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->eUnitType == UNIT_MONSTER && pUnit->pUnitData.pUnitDataMonster) {
      return pUnit->pUnitData.pUnitDataMonster->pAiGeneralOrClientFlags.pAiGeneral;
    }

    return nullptr;
}

}}} // namespace D2Game::Ai::AiGeneral
