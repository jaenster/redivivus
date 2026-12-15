// Redivivus' own code, not recovered from any Blizzard binary.
//
// A log recorded with another schema, read by this tree. The log's writings (ReplayState.h) follow
// the schema it was recorded with, which its header describes (ReplaySchemaDesc.h) or this tree
// knows by its hash. Migrate rewrites every frame zero, delta and outside record into this tree's
// schema, matching records and fields by name, so the rest of the replay reads the log as one of
// its own:
//
// - A field of the same name is taken over: a scalar resized (sign- or zero-extended, or cut) when
//   its element size or count changed, a pointer's reference kept (an offset into an object moved
//   to the same field in this layout, a txt table or asset kind found by name), an embedded record
//   or a union member field by field.
// - A field this schema has and the log does not is taken from the log's bytes at its place when a
//   scalar of the log covers exactly the same bytes of the enclosing record (a field renamed in
//   place, loose fields gathered into an embedded record: matched by position). Otherwise it is not
//   in the log: written as zero or null, left out of the compare (AbsentFields) and reported
//   once. A game restored from such a log (ReplayRestore.h) holds zero or null there, as it does
//   for the fields no writing holds.
// - A field the log has and this schema does not is skipped, and reported once.
// - An embedded record whose log field was a walked pointer to an object of that record takes that
//   object's writing (the object then belongs to no walk and is dropped). The other way round, a
//   pointer whose log field was embedded, is not determinable: not in the log.
// - When which pointers the walk follows changed (a link that is a ref now, a record no longer in
//   the schema), the objects are numbered again as this schema's walk would find them: breadth
//   first from the root through the walked pointers, over the log's own object graph. Objects it
//   does not reach are dropped, and references to them become unresolved, as a live walk writes
//   them.
//
// The log is read in the recorder's layout (a 32-bit recorder's: this schema's i686 layout), so a
// 64-bit build widens it after (ReplayWidth.h).
#pragma once

#include <stdint.h>

#include <string>
#include <vector>

#include "Redivivus/Replay/ReplayLog.h"
#include "Redivivus/Replay/ReplaySchema.h"
#include "Redivivus/Replay/ReplaySchemaDesc.h"

namespace Replay {

struct MigrateStats {
    uint64_t nLogHash = 0;
    bool bFromHeader = false;      // the log described its schema; else this tree's history did
    uint32_t nRecordsByName = 0;   // records of the log this schema has
    uint32_t nRecordsLogOnly = 0;
    uint32_t nRecordsNew = 0;
    uint32_t nFieldsByName = 0;    // (record, field) pairs, over the records both have
    uint32_t nFieldsByPosition = 0;
    uint32_t nFieldsAbsent = 0;    // this schema's fields not in the log: not compared
    uint32_t nFieldsLogOnly = 0;   // the log's fields this schema lacks: skipped
    uint32_t nWritings = 0;        // object writings rewritten
    bool bRenumbered = false;      // objects numbered again by this schema's walk
    uint32_t nOrders = 0;          // walks of the log's object graph
    uint32_t nObjectsDropped = 0;  // most objects of the log one walk did not reach
    uint32_t nUnmapped = 0;        // offsets into objects that lie on no field of this layout
    bool bLinearWindows = false;   // the log wrote as runs windows this schema writes by rows
    // One line per difference, each once, in the order met.
    std::vector<std::string> aNotes;
    std::string Text() const;
};

// [record][field] of this schema: 1 where the log has no value (Migrate wrote zero or null there).
using AbsentFields = std::vector<std::vector<uint8_t>>;

// Rewrites a log recorded with tLog into tSchema (its i686 layout for a 32-bit log). False (with
// sError) when the log does not follow its own description. bWalkAgain: number the objects by this
// schema's walk even when the walk did not change (a log of this schema then comes out unchanged:
// the test of the walk over a log's object graph).
bool Migrate(const SchemaDesc & tLog, const Schema & tSchema, std::vector<LogRecord> & aRecords, AbsentFields * pAbsent,
    MigrateStats * pStats, std::string * psError, bool bWalkAgain = false);

}  // namespace Replay
