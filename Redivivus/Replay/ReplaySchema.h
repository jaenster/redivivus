// Redivivus' own code, not recovered from any Blizzard binary.
//
// The shape of the game state the replay serializer walks: one RecordDesc per record reachable
// from SGAMEDATA and one FieldDesc per field, generated from clang's record layouts and the
// schema file (Redivivus/tools/replay-gen, Redivivus/Replay/schema/game.schema) into
// Redivivus/Replay/generated/ReplaySchema.gen.cpp. Offsets and sizes there are offsetof and sizeof
// of the field names, so the compiler of each target supplies them.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace Replay {

enum class FieldKind : uint8_t {
    Scalar,   // bytes compared and restored as they are (arrays of scalars as one field)
    Pointer,  // a data pointer (or an array of them), written as a stable ID per its label
    Func,     // a code pointer, written as a function ID
    Struct,   // an embedded record (or an array of them), or a base class
    Union,    // an embedded union: the member a `when` rule picks, or skipped / raw
    Skip,     // not written (infra, client-only, undefined, vtable pointer)
};

enum class Label : uint8_t {
    None,
    Own,       // owned object, walked
    OwnArray,  // owned array of Len elements, walked
    Link,      // list link to a node owned elsewhere, walked (the walk dedups)
    Backref,   // pointer back to an owner, walked (normally already seen)
    Unit,      // a unit, written as (type, GUID), not walked
    Txt,       // a row of a loaded txt table, written as (table, row), not walked
    Func,      // a function, written as a function ID
    Infra,     // locks, pools, the allocator: skipped
    Client,    // client-only: skipped
    Undefined, // ownership not established: skipped and counted
};

// One factor of a length: a constant, or an unsigned sibling field of the record holding the pointer.
struct LenTerm {
    uint8_t bField;
    uint8_t nSize;
    uint32_t nValue;  // the constant, or the field's offset
};

struct LenDesc {
    uint8_t nTerms;   // 0: one element
    uint8_t bCstr;    // NUL-terminated: the length is up to and including the NUL
    LenTerm aTerms[2];
    uint32_t nDivisor;  // 0: none; else the product over it, rounded up (a bit count to bytes)
};

struct FieldDesc {
    const char * szName;
    uint32_t nOffset;
    uint32_t nElemSize;  // one element (a scalar field: the whole field)
    uint32_t nCount;     // elements (1 when not an array)
    uint16_t anDims[3];  // array dimensions, outermost first, 0 when unused
    FieldKind eKind;
    Label eLabel;
    int16_t nTarget;     // Struct, Union, walked Pointer to a record: the record index; else -1
    uint32_t nTargetElemSize;  // Pointer: one pointee element's size
    int16_t nRule;       // Union: the rule index, -1 for none
    int16_t nTxt;        // Txt: the first table of this row type, -1 for none
    LenDesc tLen;        // OwnArray
};

struct UnionCase {
    int64_t nValue;
    uint16_t nFirst;     // members [nFirst, nLast] of the union record
    uint16_t nLast;
};

struct UnionRule {
    const char * szOn;   // the discriminator, for reports
    uint32_t nOnOffset;  // in the record that holds the union field
    uint8_t nOnSize;
    uint8_t bRawOtherwise;
    const UnionCase * pCases;
    uint32_t nCases;
};

enum RecordFlags : uint8_t {
    kRecordAlways = 1,   // written in full every frame
    kRecordUnion = 2,
};

struct RecordDesc {
    const char * szName;
    uint32_t nSize;
    const FieldDesc * pFields;
    uint32_t nFields;
    uint8_t nFlags;
};

struct TxtTableDesc {
    const char * szName;
    const char * szRecord;
    uint32_t nRowSize;
};

struct Schema {
    const RecordDesc * pRecords;
    uint32_t nRecords;
    const UnionRule * pRules;
    uint32_t nRules;
    const TxtTableDesc * pTxt;
    uint32_t nTxt;
    int16_t nRoot;
    int16_t nUnitRecord;     // the record the unit key is read from
    uint64_t nHash;          // of the schema text and the generated shape
    // The txt table's rows now: base and count (false when the tables are not loaded).
    bool (*pfnTxtRange)(uint32_t nTable, const void ** ppBase, uint32_t * pnCount);
    // The unit's (type, GUID).
    void (*pfnUnitKey)(const void * pUnit, uint32_t * pnType, uint32_t * pnGuid);
};

const Schema & GeneratedSchema();

}  // namespace Replay
