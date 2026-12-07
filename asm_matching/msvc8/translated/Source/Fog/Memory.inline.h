#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_Fog)
#error "Fog header included by a module that may not use Fog (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_Fog) && !defined(D2_LOADS_Fog)
#error "internal Fog header included from another module; include Fog's public header (see module-gates.tsv)"
#endif

#include <cstdint>
#include "Source/D2Headers/d2_platform.h"

namespace Fog { namespace Memory {

#ifndef D2_DEFINED_INLINE_00409000
#define D2_DEFINED_INLINE_00409000
// The number of bits needed to hold nValue (0 for 0): BSR plus one.
// 00409000 is the out-of-line copy, with no callers. Fog's ComputeSizeClassIndex, D2Client's 0xAC
// handler (0045f190) and D2Game's 0xAC sender (0053e2e0) expand it; the Mac expands it too.
inline uint32_t __fastcall BitLength(uint32_t nValue) {
    if (!nValue) {
      return 0;
    }
#if defined(_MSC_VER) && defined(_M_IX86)
    __asm {
      bsr eax, nValue
      inc eax
      mov nValue, eax
    }
    return nValue;
#elif defined(_MSC_VER)
    unsigned long nHighBit;
    _BitScanReverse(&nHighBit, nValue);
    return nHighBit + 1;
#else
    return 32 - __builtin_clz(nValue);
#endif
}
#endif // D2_DEFINED_INLINE_00409000

}} // namespace Fog::Memory
