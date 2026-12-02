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

}}} // namespace D2Game::PLAYER::PlayerPets
