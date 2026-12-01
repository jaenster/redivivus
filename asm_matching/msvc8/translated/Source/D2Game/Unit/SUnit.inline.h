// The server unit's header inlines: helpers the server code expands at its call sites.

#pragma once

#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Game/Unit/Party.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace UNIT { namespace SUnit {

// GetPartyId as its callers expand it: the party of a player unit that belongs to a game, else
// 0xffff (no party).
static D2_FORCEINLINE uint16_t GetPartyIdInline(D2UnitStrc * pUnit) {
    if (pUnit && pUnit->uSideData.pServerSide.pGame && pUnit->eUnitType == UNIT_PLAYER) {
      return Party::GetPartyIdFromUnit(pUnit->uSideData.pServerSide.pGame, pUnit);
    }

    return 0xffff;
}

}}} // namespace D2Game::UNIT::SUnit
