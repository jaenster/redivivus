// Redivivus' own code, not recovered from any Blizzard binary.
//
// A log written by a 32-bit recorder, read by a build of another width. A writing (ReplayState.h)
// holds no addresses, but three things in it are measured in the recorder's layout: a scalar is
// written at its size there (a pointer-sized integer, a pointer kept as data, a raw union), and a
// byte offset into an object (an object reference, an object inside another one) counts the
// recorder's bytes. Widen rewrites the frame zero and every delta of such a log into this build's
// layout, field by field, from the i686 layout the schema carries (FieldLayout32), so the restore,
// the compare and the replay read it as one of their own.
//
// Scalars are sign- or zero-extended by their type; a raw union keeps its first bytes. An offset
// lands on the same field and element in this build's layout. An offset that lies on no field (in
// padding), into a txt row whose layout differs, or into an asset entry stays as recorded and is
// counted in WidthStats: what a replay of such a log can no longer claim is listed, not hidden.
#pragma once

#include <stdint.h>

#include <string>
#include <vector>

#include "Redivivus/Replay/ReplayLog.h"
#include "Redivivus/Replay/ReplaySchema.h"

namespace Replay {

struct WidthStats {
    uint32_t nWritings = 0;        // object writings rewritten
    uint32_t nScalars = 0;         // scalar elements whose size differs (widened or narrowed)
    uint32_t nNarrowedLossy = 0;   // narrowed with bits lost
    uint32_t nOffsets = 0;         // object offsets that moved
    uint32_t nRawUnions = 0;       // raw unions whose size differs (first bytes kept)
    uint32_t nBytesObjects = 0;    // scalar arrays whose element size differs
    uint32_t nUnmapped = 0;        // offsets kept as recorded (padding, txt rows, assets)
    std::string sFirstUnmapped;
    std::string Text() const;
};

// Whether a log's header names a recorder of another width than this build's ("target").
bool NeedsWidening(const LogHeader & tHeader, std::string * psError);

// Rewrites every frame-zero and delta record of a log written with the i686 layout into this
// build's layout. False (with sError) when a writing does not fit the schema.
bool Widen(const Schema & tSchema, std::vector<LogRecord> & aRecords, WidthStats * pStats, std::string * psError);

}  // namespace Replay
