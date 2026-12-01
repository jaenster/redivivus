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
    if (D2Common::Units::GetTypeInline(pUnit) == UNIT_MONSTER && pUnit->pUnitData.pUnitDataMonster) {
      return pUnit->pUnitData.pUnitDataMonster->pAiGeneralOrClientFlags.pAiGeneral;
    }

    return nullptr;
}

// AssignMinionOwner as its callers expand it: a monster gets the owner's GUID, type and game, and
// optionally the boss (2) and minion (1) AI flags.
static inline void AssignMinionOwnerInline(::SGAMEDATA * pGame, D2UnitStrc * pUnit, int32_t nOwnerGUID, eD2UnitType eOwnerType, int32_t nParam, BOOL bTransferBoss) {
    if (D2Common::Units::GetTypeInline(pUnit) != UNIT_MONSTER) {
      return;
    }

    D2AiGeneralStrc* pAiGeneral = GetAiGeneralFromUnitInline(pUnit);
    if (bTransferBoss) {
      Monster::AI::SetUnsetAiFlag(pAiGeneral, 2, 1);
    }
    if (nParam) {
      Monster::AI::SetUnsetAiFlag(pAiGeneral, 1, 1);
    }

    pAiGeneral->nOwnerGUIDEx = nOwnerGUID;
    pAiGeneral->eOwnerTypeEx = eOwnerType;
    pAiGeneral->pGame = pGame;
}

}}} // namespace D2Game::Ai::AiGeneral
