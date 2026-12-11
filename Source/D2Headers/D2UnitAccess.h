#pragma once

// The original's unit accessors. The asserts of 1.00-1.13 quote them in the source's own words
// (`UnitGetType(hUnit) == UNIT_MONSTER`, UnitGetClass, UnitGetId), always with the null test
// written beside them (`!hUnit || UnitGetType(hUnit) != UNIT_MONSTER`), so they read the field and
// nothing else. Macros: they expand to the field read itself, which keeps every caller's code as it
// was and lets this header stay free of the unit struct (each caller already includes it). The cast
// costs no code; it makes a receiver that is not a unit (other structs carry an eUnitType too) a
// compile error instead of a quiet read of the wrong field.
struct D2UnitStrc;
#ifndef UnitGetType
#define UnitGetType(hUnit) (static_cast<const D2UnitStrc *>(hUnit)->eUnitType)
#endif
#ifndef UnitGetClass
#define UnitGetClass(hUnit) (static_cast<const D2UnitStrc *>(hUnit)->nClassId)
#endif
#ifndef UnitGetId
#define UnitGetId(hUnit) (static_cast<const D2UnitStrc *>(hUnit)->nUnitGUID)
#endif
// UnitGetMode: the unit's animation mode (`UnitGetMode(hItem) == ITEM_MODE_INVBODY`, PlrModes.cpp).
// Every member of the mode union is the same uint32_t, so the player-mode member stands for all.
#ifndef UnitGetMode
#define UnitGetMode(hUnit) (static_cast<const D2UnitStrc *>(hUnit)->eAnimMode.ePlayerMode)
#endif
// UnitIsDead: unlike the accessors above, a function in 1.14d (005541b0, D2Game), not a field read:
// null, UNITFLAG_ISDEAD, a player in mode 0 or 0x11, a monster in mode 0 or 0xc, and any other unit
// type all count as dead (`UnitIsDead (hUnit) == FALSE`, AiThink.cpp). The macro names the call;
// callers include the function's header already.
#ifndef UnitIsDead
#define UnitIsDead(hUnit) (::D2Game::UNIT::SUnit::CheckForModeZeroDeath(static_cast<D2UnitStrc *>(hUnit)))
#endif
