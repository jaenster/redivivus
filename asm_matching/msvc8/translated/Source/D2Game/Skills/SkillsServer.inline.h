// The server skill unit's header inlines: helpers the skill do-functions expand at their call sites.

#pragma once

#include "Source/D2Game/Skills/SkillsServer.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Game/Unit/SUnitDmg.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace SKILLS { namespace SkillsServer {

// SKILLS_SetSrvDoFuncAndAttackTarget as Skills_SrvDoFunc_002_GenericMeleeHit expands it (the Mac
// build calls it). The exported SKILLS_SetSrvDoFuncAndAttackTarget keeps its own body, built on this twin.
static inline BOOL SKILLS_SetSrvDoFuncAndAttackTargetInline(::SGAMEDATA * pGame, D2UnitStrc * pUnit) {
    if (pUnit) {
      pUnit->eUnitFlags |= UNITFLAG_SKSRVDOFUNC;
    }

    D2UnitStrc* pTarget = UNIT::SUnit::GetTargetEx(pGame, pUnit);
    if (!pTarget) {
      return 0;
    }

    UNIT::SUnitDmg::DAMAGE_ProcessCombatQueueEntry(pGame, pUnit, pTarget, 0);
    return 1;
}

}}} // namespace D2Game::SKILLS::SkillsServer
