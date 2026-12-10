// Endian.h - ours.
//
// The StarInstaller keeps every on-disk structure in the byte order of the Windows original:
// MPQ headers, hash and block tables, sector offset tables, RIFF/WAVE chunks, the StarCraft
// .fnt glyph offsets, the 'REV:' trailer on the Tome's DF. members. The PowerPC build reads and
// writes them with lwbrx/lhbrx/stwbrx, so in the binary every such access is an unconditional
// byte swap: the program only ever ran on a big-endian CPU.
//
// The reconstruction writes those swaps as "little-endian <-> host" conversions instead. On the
// PowerPC target they compile to the same swap the original does; on a little-endian host (the
// native test build) they are the identity, so the code keeps its meaning (the data on disk is
// little-endian either way) and stays testable there.
//
// The out-of-line helpers the original has (SwapWordsLE 0x10000720 and SwapDwordsLE 0x100007e0,
// both in Source/Crypt.cpp) remain reconstructed functions; they are written with these macros.
#pragma once

#include <stdint.h>

#if defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#define STARINSTALLER_BIG_ENDIAN 1
#elif defined(__BIG_ENDIAN__) || defined(__ppc__) || defined(__POWERPC__) || defined(_BIG_ENDIAN)
#define STARINSTALLER_BIG_ENDIAN 1
#else
#define STARINSTALLER_BIG_ENDIAN 0
#endif

// Unconditional byte reversal (what lhbrx/lwbrx do).
static inline uint16_t ByteSwap16(uint16_t value) {
    return (uint16_t)((value >> 8) | (value << 8));
}

static inline uint32_t ByteSwap32(uint32_t value) {
    return (value >> 24) | ((value >> 8) & 0x0000ff00u) | ((value << 8) & 0x00ff0000u) | (value << 24);
}

// Little-endian <-> host. The conversion is its own inverse, so one name serves both directions.
#if STARINSTALLER_BIG_ENDIAN
#define SwapLE16(x) ByteSwap16((uint16_t)(x))
#define SwapLE32(x) ByteSwap32((uint32_t)(x))
#else
#define SwapLE16(x) ((uint16_t)(x))
#define SwapLE32(x) ((uint32_t)(x))
#endif

// Reads a little-endian value from an unaligned byte pointer (the RIFF and .fnt parsers walk
// byte buffers).
static inline uint16_t ReadLE16(const void *ptr) {
    const uint8_t *bytes = (const uint8_t *)ptr;
    return (uint16_t)(bytes[0] | (bytes[1] << 8));
}

static inline uint32_t ReadLE32(const void *ptr) {
    const uint8_t *bytes = (const uint8_t *)ptr;
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}
