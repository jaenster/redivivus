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

#include <string>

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
    Ref,       // a pointer that may dangle: written as an object reference when it points into an
               // object the walk found, else as unresolved; never walked
    Data,      // a pointer-typed field that holds no pointer (always null, or data stored in place):
               // written as its bytes
    Asset,     // into data the process loads once and shares between games (a DT1 tile, a DS1
               // preset file, an AnimData record): written as (kind, name, index, offset) by
               // AssetKey and found again by AssetFind
    Infra,     // locks, pools, the allocator: skipped
    Client,    // client-only: skipped
    Undefined, // ownership not established: skipped and counted
    Unread,    // a Scalar 1.14d never reads and never initialises: written, not compared (a
               // differing one is counted in CompareResult::nUnread)
};

// One factor of a length: a constant, a sibling field of the record holding the pointer, element
// i of a sibling array (i the pointer's index in its own array), or a generated expression.
enum LenTermKind : uint8_t {
    kLenConst = 0,
    kLenField = 1,
    kLenIndexedField = 2,
    kLenExpr = 3,
};

struct LenTerm {
    uint8_t bField;   // a LenTermKind
    uint8_t nSize;    // the field's (or one element's) size
    uint32_t nValue;  // the constant, the field's offset, or the expression's index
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
    // A walked pointer whose pointee's record depends on a flag of the pointee: when
    // (pointee[nPolyOffset] & nPolyMask) != 0 the pointee is a nPolyTarget, else a nTarget.
    int16_t nPolyTarget;
    uint32_t nPolyOffset;
    uint8_t nPolySize;
    uint32_t nPolyMask;
    // An array of pointers of which only [nFirst, tLimit) hold pointers (tLimit unset: to nCount);
    // the others are not read.
    uint16_t nFirst;
    LenDesc tLimit;
    // OwnArray: the elements allocated when more than written (a capacity the game grows into);
    // unset: tLen.
    LenDesc tCap;
    // OwnArray laid out in rows (tRowLen set): a window into a larger grid. The tLen elements are
    // tLen / tRowLen rows of tRowLen elements; row r starts nRowStarts[r] elements past the pointer,
    // nRowStarts the int array the record's pointer at nRowsAt holds. The walk reads and writes
    // the window row by row, and nothing between its rows (those cells are other rooms').
    uint32_t nRowsAt;
    LenDesc tRowLen;
    // A pointer (not walked) 1.14d never reads: written as its label says, never followed, and a
    // differing one is counted in CompareResult::nUnread rather than compared (the schema's
    // `<label> unread`). Scalars say this with Label::Unread. 2: only in a record whose scalar at
    // nUnreadIfOffset (nUnreadIfSize bytes, the live one), masked by nUnreadIfMask, equals
    // nUnreadIfValue (the schema's `unread_if=`: a pool slot that is free). 3, on an embedded
    // record: its own_array cells hold pointers stored as ints (the schema's `identities`),
    // compared as identities (Object::bIdentities). 4, on a ref or a unit pointer: a pointer 1.14d keeps after its
    // pointee is freed and compares only by address (the schema's `stale`): where the recording
    // names an object and the live pointer points at nothing the walk found, or at another object
    // (ours put a different one at the freed address), the live pointer is pointed at the
    // recording's object (the one its allocator put there; for a unit, the live unit of the type and
    // GUID the recording names) and counted in CompareResult::nStale,
    // not compared. Where the recording names nothing and ours an object (ours reused the address,
    // 1.14d did not), the live pointer is pointed at an address no object has (Replay::StaleNowhere),
    // which the address compare finds nowhere, as 1.14d's did; counted too. That holds only while
    // nothing reads through the pointer: a reader that does is marked in the game and a replay
    // reports its read as red where the pointer holds a freed or another object (ReplayStale.h). A scalar with Label::Unread takes 2 as well
    // (`unread unread_if=`): left out only in a record whose condition holds.
    uint8_t bUnread;
    // OwnArray of pointers (not walked) or of records: only the first tUsed elements hold state;
    // the slots past it keep what removals or the allocator left there. Those are written as null
    // and not compared. Unset: all.
    LenDesc tUsed;
    uint32_t nUnreadIfOffset;
    uint8_t nUnreadIfSize;
    uint32_t nUnreadIfMask;
    uint32_t nUnreadIfValue;
    // A scalar with Label::Unread: the bytes of each element left out of the compare, bit k for
    // byte k (the schema's `unread bytes=`); 0: all of them. The other bytes are compared.
    uint8_t nUnreadBytes;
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

// A field as the i686 build lays it out (the build a 32-bit recorder, Charon's in the 1.14d
// Game.exe included, writes with), evaluated by clang for i686 when the schema is generated. A
// build of another width reads such a log through these (ReplayWidth.h): scalars written at their
// i686 size, and byte offsets into objects measured in the i686 layout.
struct FieldLayout32 {
    uint32_t nOffset;
    uint32_t nElemSize;
    uint32_t nTargetElemSize;  // Pointer: one pointee element (FieldDesc::nTargetElemSize)
    uint8_t bSigned;           // a signed integer scalar (sign-extended when widened)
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
    const FieldLayout32 * pFields32;  // nFields entries, in the order of pFields
    uint32_t nSize32;
};

struct TxtTableDesc {
    const char * szName;
    const char * szRecord;
    uint32_t nRowSize;
    uint32_t nRowSize32;  // in the i686 layout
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
    // A length expression of the schema (len=@...): nIndex is the pointer's index in its array,
    // pOwner the record holding the pointer.
    uint32_t (*pfnExpr)(uint32_t nExpr, uint32_t nIndex, const void * pOwner);
    const char * const * pAssetKinds;  // the asset kinds, by FieldDesc::nTxt of an Asset pointer
    uint32_t nAssetKinds;
    // The hash this schema would have without rows= (own arrays laid out in rows). A reader no longer
    // needs it: a log of another schema says in its description which windows it wrote as runs
    // (ReplayMigrate.h, MigrateStats::bLinearWindows).
    uint64_t nHashBeforeRows;
};

// Asset pointers (Label::Asset), defined by the game side of the replay (ReplayGame.cpp): the key of
// p in the shared data of its kind (false: not in it), and the address of a key in this process
// (loading what it is in when it is not loaded yet; null: not found). bAcquire: the pointer is about
// to be stored in a restored game, which will release it as its own (a reference count to take).
bool AssetKey(const char * szKind, const void * p, std::string * psName, uint32_t * pnIndex, uint32_t * pnOffset);
void * AssetFind(const char * szKind, const std::string & sName, uint32_t nIndex, uint32_t nOffset, bool bAcquire);

const Schema & GeneratedSchema();

// Bytes of an outgoing packet that 1.14d never writes before it sends it (a stack buffer queued at a
// fixed size larger than what its sender fills), from the schema's `packet <opcode> unwritten` lines:
// the original sends whatever its stack held there, so they are counted, not compared. Like the
// unread label they are not part of the schema hash.
struct PacketMask {
    enum Kind : uint8_t {
        kBytes,     // offsets nFirst..nLast
        kAfterNul,  // the string at nFirst..nLast: the bytes after its first NUL, through nLast
    };
    uint8_t nOpcode;
    uint8_t eKind;
    uint16_t nFirst;
    uint16_t nLast;
    uint16_t nWhenAt;    // 0: every packet of the opcode; else only those whose byte here is nWhenValue
    uint8_t nWhenValue;
};
// Sorted by opcode; null when there are none.
const PacketMask * PacketMasks(uint32_t * pnCount);

}  // namespace Replay
