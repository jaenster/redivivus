// Parameter checks shared by Storm and its callers.
#pragma once

#include "Source/D2Headers/d2_platform.h"

namespace Storm {
namespace Source {
namespace SErr {

void __stdcall SErrSetLastError(DWORD dwErrCode);

// Report ERROR_INVALID_PARAMETER once for the entire block.
inline int CheckParameters(int nValid) {
    if (!nValid) {
      SErrSetLastError(0x57);
    }
    return nValid;
}

} // namespace SErr
} // namespace Source
} // namespace Storm

// VC8 evaluates each predicate, combines all-ones and zero masks and then
// treats the predicate as known. That is the instruction order of 1.14d.
// On other builds stop at the first failure. A later predicate may read
// through a pointer that an earlier one rejected.
#if defined(_MSC_VER) && _MSC_VER == 1400
#define STORM_CHECK(valid, c) ((valid) &= (c) ? -1 : 0, __assume(c))
#else
#define STORM_CHECK(valid, c) (valid) = (valid) && (c)
#endif
