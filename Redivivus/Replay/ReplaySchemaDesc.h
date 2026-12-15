// Redivivus' own code, not recovered from any Blizzard binary.
//
// A schema as data: every record and field a log's writings follow (ReplayState.h), by name, with
// the kinds, labels, counts and the layout the recorder wrote in. A log of format version 4 carries
// its own in the header (ReplayLog.h); for the older ones the descriptions of the schemas they were
// recorded with are compiled in (generated/ReplaySchemaHistory.gen.cpp, written by
// Redivivus/tools/replay-gen/schema-history.ts from the generated schemas of those commits). A
// reader of another schema matches the log's records and fields to its own by name
// (ReplayMigrate.h).
//
// The text form, one item per line, fields separated by one space:
//   d <hash, 16 hex digits> <layout: 32 or 64> <records>
//   r <name> <size> <flags> <fields>                  a record, in index order; its fields follow
//   f <name> <kind> <label> <count> <offset> <element size> <target record or -1>
//     <pointee element size> <rule or -1> <signed 0/1> <rows 0/1> <first slot>
//       kind: S scalar, P pointer, F function, T embedded record, U union, K skipped;
//       label: the Label names in lower case (none, own, ownarray, link, ...)
//   u <discriminator> <raw otherwise 0/1> <cases> <value>:<first member>:<last member> ...
//   t <txt table> <row size>
//   a <kinds> <asset kind> ...
#pragma once

#include <stdint.h>

#include <string>
#include <utility>
#include <vector>

#include "Redivivus/Replay/ReplaySchema.h"

namespace Replay {

struct LogHeader;

struct DescField {
    std::string sName;
    FieldKind eKind = FieldKind::Skip;
    Label eLabel = Label::None;
    uint32_t nCount = 1;
    uint32_t nOffset = 0;
    uint32_t nElemSize = 0;
    int32_t nTarget = -1;
    uint32_t nTargetElemSize = 0;
    int32_t nRule = -1;
    bool bSigned = false;
    bool bRows = false;
    uint32_t nFirst = 0;
};

struct DescRecord {
    std::string sName;
    uint32_t nSize = 0;
    uint8_t nFlags = 0;
    std::vector<DescField> aFields;
};

struct DescCase {
    int64_t nValue = 0;
    uint32_t nFirst = 0;
    uint32_t nLast = 0;
};

struct DescRule {
    std::string sOn;
    bool bRawOtherwise = false;
    std::vector<DescCase> aCases;
};

struct SchemaDesc {
    uint64_t nHash = 0;
    uint32_t nBits = 32;
    std::vector<DescRecord> aRecords;
    std::vector<DescRule> aRules;
    std::vector<std::pair<std::string, uint32_t>> aTxt;
    std::vector<std::string> aAssetKinds;

    int FindRecord(const std::string & sName) const;
};

// The description of a generated schema: in the i686 layout (FieldLayout32) or this build's.
SchemaDesc Describe(const Schema & tSchema, bool bI686);
std::string FormatDesc(const SchemaDesc & tDesc);
bool ParseDesc(const std::string & sText, SchemaDesc * pDesc, std::string * psError);

// A schema an older log was recorded with (generated/ReplaySchemaHistory.gen.cpp).
struct HistoricalSchema {
    uint64_t nHash;
    const char * const * ppLines;
    uint32_t nLines;
};
const HistoricalSchema * HistoricalSchemas(uint32_t * pnCount);

// The description of the schema a log was written with: its header's, else the compiled-in one of
// its hash. False (with sError) when there is neither.
bool LogSchemaDesc(const LogHeader & tHeader, SchemaDesc * pDesc, std::string * psError);

}  // namespace Replay
