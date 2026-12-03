#pragma once

#include <stdlib.h>

// The game's assert: a false expr halts with the call site's address and the source line, then
// exits. The release build passes "" for the expression's text; nLine is the line the original's
// __LINE__ gave, which ours does not. The || expression lays the halt out where the if statement
// does; the conditional-expression form moves every halt after the epilogue (measured: -1586 MATCH).
#define D2_ASSERT(expr, nLine) \
  ((void)((expr) || (::Fog::Src::ErrorManager::ERROR_UnrecoverableInternalError_Halt("", ::Fog::Src::ErrorManager::GetInstructionPointer(), (nLine)), exit(-1), 0)))
