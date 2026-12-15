#pragma once

// The original's absolute value: an inline function, not a macro like D2_MIN and D2_MAX. D2Client
// (DrawCellTree), D2Common (FindNearbyUnitByCallback) and D2Game (ThinkGargoyleTrap, the Cyclone
// Armor absorb event, SrvDoFuncFireLeadingMissile) expand it with its branch and negate, where
// the abs intrinsic compiles to cdq/xor/sub. Where the argument is a comparison (Cyclone Armor)
// the negate stays, as only an inline function's boundary leaves it. 1.14d keeps one out-of-line
// copy, unreferenced (00457450).
inline int __fastcall GetAbsoluteValue(int nValue) {
    return nValue < 0 ? -nValue : nValue;
}
