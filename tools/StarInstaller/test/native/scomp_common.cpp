// scomp_common.cpp (test only): Storm's SComp framing for method 8 (PKWARE implode) around the
// tree's DCL, shared by the Mac Storm shim (storm_shim.cpp, host) and the Windows one
// (storm_win.cpp, i686 under wine), so both writers compress through the same code.
//
// The framing follows the tree's Storm (Source/Storm/Source/SComp.cpp, SCompCompress and
// SCompDecompress, with PkwareCompress/PkwareDecompress): the compressor writes the method mask as
// the first byte; a pass that does not shrink the data by more than that byte is dropped and the
// input is stored as it is; the decompressor treats source size == destination size as stored.
// PkwareCompress picks the dictionary by input size (below 0x600 bytes 1 KB, below 0xc00 2 KB,
// else 4 KB) and the ASCII coding for level 2. Only method 8 is implemented: any other aborts.
// unsure: this is 1.14d Storm's SComp; the 1.00 Mac and Windows Storms are not reconstructed. Both
// sides of every comparison use it, so it cannot cause a Mac/Windows difference, but the bytes of a
// compressed sector are only as right as this assumption.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scomp_common.h"

struct TCmpStruct;
struct TDcmpStruct;
namespace Storm::_3rdparty::PKWARE::implode {
uint32_t implode(uint32_t (*read_buf)(void *, uint32_t *, void *), void (*write_buf)(void *, uint32_t *, void *),
                 TCmpStruct *work_buf, void *param, uint32_t *type, uint32_t *dsize);
}
namespace Storm::_3rdparty::PKWARE::explode {
uint8_t explode(uint32_t (*read_buf)(void *, uint32_t *, void *), void (*write_buf)(void *, uint32_t *, void *),
                TDcmpStruct *work_buf, void *param);
}

namespace {
struct Stream {
    const uint8_t *in;
    uint32_t inPos;
    uint32_t inLen;
    uint8_t *out;
    uint32_t outPos;
    uint32_t outLen;
};

uint32_t streamRead(void *buf, uint32_t *size, void *param) {
    Stream *s = (Stream *)param;
    uint32_t n = s->inLen - s->inPos;
    if (*size < n)
        n = *size;
    memcpy(buf, s->in + s->inPos, n);
    s->inPos += n;
    return n;
}

void streamWrite(void *buf, uint32_t *size, void *param) {
    Stream *s = (Stream *)param;
    uint32_t n = s->outLen - s->outPos;
    if (*size < n)
        n = *size;
    memcpy(s->out + s->outPos, buf, n);
    s->outPos += n;
}
} // namespace

uint32_t g_shimCompCalls;
uint32_t g_shimCompStored;

uint32_t ShimImplode(const uint8_t *in, uint32_t inLen, uint8_t *out, uint32_t outLen, uint32_t type, uint32_t dsize) {
    Stream s = {in, 0, inLen, out, 0, outLen};
    void *work = calloc(1, ShimSizeofTCmpStruct());
    Storm::_3rdparty::PKWARE::implode::implode(streamRead, streamWrite, (TCmpStruct *)work, &s, &type, &dsize);
    free(work);
    return s.outPos;
}

uint32_t ShimExplode(const uint8_t *in, uint32_t inLen, uint8_t *out, uint32_t outLen) {
    Stream s = {in, 0, inLen, out, 0, outLen};
    void *work = calloc(1, ShimSizeofTDcmpStruct());
    Storm::_3rdparty::PKWARE::explode::explode(streamRead, streamWrite, (TDcmpStruct *)work, &s);
    free(work);
    return s.outPos;
}

int ShimSCompCompress(uint8_t *dest, uint32_t *destsize, const uint8_t *source, uint32_t sourcesize,
                      uint32_t methodmask, uint32_t level) {
    if (!dest || !destsize || *destsize < sourcesize || !source)
        return -1;
    if (methodmask != 8) {
        fprintf(stderr, "scomp_common: SCompCompress method 0x%x is not covered\n", (unsigned)methodmask);
        abort();
    }
    g_shimCompCalls++;
    uint32_t dsize = sourcesize >= 0xc00 ? 0x1000 : sourcesize < 0x600 ? 0x400 : 0x800;
    uint8_t *tmp = (uint8_t *)malloc(sourcesize ? sourcesize : 1);
    uint32_t outLen = sourcesize ? ShimImplode(source, sourcesize, tmp, sourcesize - 1, level == 2, dsize) : 0;
    if (outLen + 1 < sourcesize) {
        dest[0] = 8;
        memcpy(dest + 1, tmp, outLen);
        *destsize = outLen + 1;
    }
    else {
        memmove(dest, source, sourcesize);
        *destsize = sourcesize;
        g_shimCompStored++;
    }
    free(tmp);
    return 1;
}

int ShimSCompDecompress(uint8_t *dest, uint32_t *destsize, const uint8_t *source, uint32_t sourcesize) {
    uint32_t outLen = *destsize;
    if (!dest || outLen < sourcesize || !source || !sourcesize)
        return -1;
    if (sourcesize == outLen) {
        memmove(dest, source, sourcesize);
        return 1;
    }
    // A method byte with a bit outside the methods Storm knows fails before anything is written: the
    // Mac Storm 1.00 SCompDecompress (0x10010fa0) clears the bits of its table at 0x10029e94 (0x40,
    // 0x80, 0x01, 0x08) and returns FALSE, without an error code, when any bit is left.
    if (source[0] & ~0xc9u)
        return 0;
    if (source[0] != 8) {
        fprintf(stderr, "scomp_common: SCompDecompress method 0x%x is not covered\n", source[0]);
        abort();
    }
    *destsize = ShimExplode(source + 1, sourcesize - 1, dest, outLen);
    return 1;
}
