// The object mode unit's header inlines: helpers the object mode callbacks expand at their call sites.

#pragma once

#include "Source/D2Game/Objects/ObjectsMode.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace Objects { namespace ObjectsMode {

// OBJMODE_ClearObjectUnitLink as OBJMODE_OnWaypointFinish expands it (with no player to match).
// The exported OBJMODE_ClearObjectUnitLink keeps its own body, built on this twin.
static inline void OBJMODE_ClearObjectUnitLinkInline(::SGAMEDATA * pGame, D2UnitStrc * pUnit, D2UnitStrc * pObject) {
    if (!pObject || pObject->nClassId != 0x151) {
      return;
    }

    uint32_t* pnLinkedGUID = (uint32_t*)D2Common::Units::GetTimerArg(pObject)->pTimerList;
    if (pUnit && (!pnLinkedGUID || UNIT::SUnit::FindUnitFromTable(pGame, UNIT_PLAYER, *pnLinkedGUID) != pUnit)) {
      return;
    }

    if (pnLinkedGUID) {
      *pnLinkedGUID = -1;
    }
}

}}} // namespace D2Game::Objects::ObjectsMode
