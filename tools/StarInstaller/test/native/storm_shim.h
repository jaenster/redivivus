// storm_shim.h (test only): what the drivers see of storm_shim.cpp beyond MacStorm.h.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "scomp_common.h"

// Storm's vc_rand: state = state * mul + add; result (state >> shift) & mask. vcrand.ts decodes
// these from the Storm fragment's vc_rand and the initial state from its data section, and the
// test fails if they differ.
static const uint32_t kShimVcRandMul = 214013;
static const uint32_t kShimVcRandAdd = 2531011;
static const uint32_t kShimVcRandShift = 16;
static const uint32_t kShimVcRandMask = 0x7fff;
static const uint32_t kShimVcRandInit = 1;

extern "C" {
extern uint32_t g_shimLastError;
extern uint32_t g_shimLastSErr;
extern uint32_t g_shimAllocs;
extern uint32_t g_shimFrees;
extern uint32_t g_shimOpenFiles;
}
extern uint32_t g_shimImplodeCalls;
