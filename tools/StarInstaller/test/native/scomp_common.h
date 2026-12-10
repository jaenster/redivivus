// scomp_common.h (test only): see scomp_common.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>

extern uint32_t g_shimCompCalls;
extern uint32_t g_shimCompStored;

// The tree's DCL over memory: returns the bytes written (output cut at outLen).
uint32_t ShimImplode(const uint8_t *in, uint32_t inLen, uint8_t *out, uint32_t outLen, uint32_t type, uint32_t dsize);
uint32_t ShimExplode(const uint8_t *in, uint32_t inLen, uint8_t *out, uint32_t outLen);

// SComp method 8: 1 done, -1 bad parameter (the caller sets ERROR_INVALID_PARAMETER and fails).
int ShimSCompCompress(uint8_t *dest, uint32_t *destsize, const uint8_t *source, uint32_t sourcesize,
                      uint32_t methodmask, uint32_t level);
int ShimSCompDecompress(uint8_t *dest, uint32_t *destsize, const uint8_t *source, uint32_t sourcesize);

// pkware.cpp: the sizes of the DCL work structures as this compiler lays them out.
size_t ShimSizeofTCmpStruct();
size_t ShimSizeofTDcmpStruct();
