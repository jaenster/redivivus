#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Common)
#error "D2Common header included by a module that may not use D2Common (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Common) && !defined(D2_LOADS_D2Common)
#error "internal D2Common header included from another module; include D2Common's public header (see module-gates.tsv)"
#endif

#include "Source/D2Common/Stats/StatsEx.h"

// The stat-list getters of the original's StatsEx.cpp that it expands at their call sites. VC8 at
// /Ob1 expands only functions marked inline, so the out-of-line copies call these and the callers
// that the original expanded them in use them directly.

namespace D2Common { namespace Stats { namespace StatsEx {

}}} // namespace D2Common::Stats::StatsEx
