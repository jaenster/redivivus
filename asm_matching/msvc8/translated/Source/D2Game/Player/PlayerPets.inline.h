#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Game)
#error "D2Game header included by a module that may not use D2Game (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Game) && !defined(D2_LOADS_D2Game)
#error "internal D2Game header included from another module; include D2Game's public header (see module-gates.tsv)"
#endif

#include "Source/D2Game/Player/PlayerPets.h"
#include "Source/D2Game/D2Game.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/Items/Items.h"

namespace D2Game { namespace PLAYER { namespace PlayerPets {

// GetPetListFromId as its callers expanded it: the pet type's list in the player's pet table, or
// null when the type is out of PetType.txt's range.
static inline D2PetListStrc * GetPetListFromIdInline(D2UnitDataPlayerPetsStrc * pPets, int32_t nPetType) {
    if (nPetType >= 0 && nPetType < D2Common::ITEMS::Items::sgptDataTable->nTxtPetTypeSize) {
      return pPets->pPetList + nPetType;
    }

    return nullptr;
}

}}} // namespace D2Game::PLAYER::PlayerPets
