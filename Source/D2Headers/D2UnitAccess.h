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
