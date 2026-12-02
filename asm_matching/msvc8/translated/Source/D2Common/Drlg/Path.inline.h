#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Common)
#error "D2Common header included by a module that may not use D2Common (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Common) && !defined(D2_LOADS_D2Common)
#error "internal D2Common header included from another module; include D2Common's public header (see module-gates.tsv)"
#endif

#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Common/Drlg/Path.h"

// Direction from a point to one of its 8 neighbours, laid out [dy + 1][dx + 1]; -1 at the centre.
extern int32_t gaPathDirectionLookupTable[9];

namespace D2Common { namespace Drlg { namespace Path {

// DRLGPATH_GetSquaredDistancePacked (0067b9c0) as the game expands it at its call sites.
static inline int32_t DRLGPATH_GetSquaredDistancePackedInline(uint32_t nPackedA, uint32_t nPackedB) {
    int nDeltaX = (uint16_t)nPackedA - (uint16_t)nPackedB;
    int nDeltaY = (nPackedA >> 0x10) - (nPackedB >> 0x10);
    return nDeltaY * nDeltaY + nDeltaX * nDeltaX;
}

// DRLGPATH_GetDirectionLookupFromPacked (0067bbc0) as the game expands it at its call sites.
static inline uint32_t DRLGPATH_GetDirectionLookupFromPackedInline(uint32_t nSrcPacked, uint32_t nDstPacked) {
    return gaPathDirectionLookupTable[4 + ((int)(nDstPacked >> 0x10) - (int)(nSrcPacked >> 0x10)) * 3 + ((int)(uint16_t)nDstPacked - (int)(uint16_t)nSrcPacked)];
}

}}} // namespace D2Common::Drlg::Path
