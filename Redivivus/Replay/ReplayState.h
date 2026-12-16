// Redivivus' own code, not recovered from any Blizzard binary.
//
// The full-state serializer: walks the game state from a root (an SGAMEDATA) over the generated
// schema (ReplaySchema.h), writes every object it reaches as a byte string, and compares two such
// writings field by field.
//
// The walk. Objects are found breadth first from the root through the walked labels (own,
// own_array, link, backref) and numbered in the order found: that number is the object's ID. A
// pointer into an object already found (its start or inside it) is not a new object. Embedded
// records and the live member of a union are part of their owner.
//
// A window of rows (an own_array with rows=, ReplaySchema.h FieldDesc::tRowLen: a room's grid into
// the larger grid of its level or preset map) is written row by row, nothing between its rows, and
// is the allocation of no other object: a pointer finds it only at its start. One that lies in no
// walked object (a DS1 layer of the process-wide DS1 cache) is memory other code writes too: in
// single player the client builds its own rooms over the same layers. Those windows are marked
// (Object::bOutside) for the recorder's outside-write check (ReplaySession.h).
//
// Objects that lie inside another object's bytes (a pointer into a block found before the block
// itself, or an array that runs past the end of the record it starts in) keep their own ID and
// name the outermost object they lie in and where (Object::nParent): restoring them places them
// there rather than allocating them.
//
// The writing of one object is its fields in schema order: scalars as their bytes, pointers as
// a tag and a stable ID (never an address), embedded records in place:
//   0 null
//   1 object: u32 ID, u32 byte offset into it
//   2 unit: u32 type, u32 GUID
//   3 txt row: u16 table, u32 row, u32 byte offset into the row
//   4 function: i64, the function's 1.14d Game.exe address (ReplayHost.h)
//   5 unresolved: points at nothing the walk found and no table, or a function the host does not
//     know (no value written)
//   6 asset: u16 kind, u16 name length, name, u32 index, u32 byte offset (ReplaySchema.h AssetKey)
// A slot of a pointer array outside its first= / limit= range is no state and writes 0 (logs
// written before that wrote 5 when the slot held something; readers treat either as null). So is
// an element of an own_array of pointers or records past its used= count (Object::nUsed): written
// as null (a record's scalars as zeros), not walked, skipped by the compare whatever a log holds
// there. A
// union writes one byte first: the member index the rule picked, 0xFE for none, 0xFF for raw
// bytes. Skipped fields write nothing.
#pragma once

#include <stdint.h>

#include <string>
#include <utility>
#include <vector>

#include "Redivivus/Replay/ReplaySchema.h"

namespace Replay {

constexpr uint16_t kBytesRecord = 0xFFFF;
constexpr uint32_t kNoParent = 0xFFFFFFFFu;

struct Object {
    uintptr_t nAddr = 0;
    uint16_t nRecord = 0;     // the record index, kBytesRecord for a scalar array
    uint32_t nCount = 1;      // elements written
    uint32_t nCapacity = 1;   // elements allocated (a capacity the game grows into), >= nCount
    uint32_t nElemSize = 0;   // the size of one element
    // The object whose bytes this one lies in (the outermost one, an allocation of its own), and
    // where: a pointer into another object's block (a list head inside its owner, a sub-grid's
    // cells inside the parent grid's) found before that block. kNoParent: an allocation of its own.
    uint32_t nParent = kNoParent;
    uint32_t nParentOffset = 0;
    std::string sPath;        // how the walk first reached it (only when asked for)
    // Not in the log, only in a live snapshot: a window of rows has nCount / nRowLen rows of nRowLen
    // elements, row r nRowStarts[r] elements past nAddr (nRowStarts: the live int array of row
    // starts); nRowLen 0: the elements follow each other. nCapacity of a window is its span (its
    // last row's start plus a row). bOutside: a window in no walked object (shared memory that
    // others write).
    uint32_t nRowLen = 0;
    uintptr_t nRowStarts = 0;
    bool bOutside = false;
    // Not in the log either: an array of pointers or records whose field has used=
    // (FieldDesc::tUsed) holds state in its first nUsed elements only; the rest are written as null
    // and not compared.
    uint32_t nUsed = 0xFFFFFFFFu;
    // Not in the log either: the cells of a grid embedded at a field labelled `identities`
    // (FieldDesc::bUnread 3): each cell holds a pointer as an int, so the compare takes them as
    // identities (which cells name the same thing), not as values.
    bool bIdentities = false;
};

// The address of element k of a live object (a window's rows taken into account).
uintptr_t ElementAddr(const Object & o, uint32_t k);
// A scalar array's writing as the walk takes it (rows of a window in order), and back: aBytes into
// the live object's elements (false when the length is not the object's).
void ReadElements(const Object & o, std::vector<uint8_t> * paBytes);
bool WriteElements(const Object & o, const uint8_t * pBytes, size_t nBytes);
// The rows of a window as the game laid them: false when the row starts are not a window (no
// array, not ascending by at least a row, or contiguous: then it is a plain array).
bool WindowRows(uintptr_t nRowStarts, uint32_t nCount, uint32_t nRowLen, uint32_t * pnSpan);

struct WalkStats {
    uint32_t nUnresolved = 0;   // pointers to nothing found
    uint32_t nLenClamped = 0;   // own_array lengths over the cap
    uint32_t nSkipped = 0;      // fields not written (infra, client, undefined, vtable)
    uint32_t nInside = 0;       // objects inside another object's bytes
    uint32_t nUnknownFunctions = 0;  // code pointers the host has no address for (in nUnresolved)
    uint32_t nWindows = 0;           // windows of rows written as their own object
    uint32_t nOutside = 0;           // of them, in no walked object (bOutside)
};

// Where the walk is: the record and field it reads now and the record's address. For a host that
// reports a fault inside a walk (the recorder DLL in a process whose memory it does not own).
struct WalkCursor {
    const char * szRecord;
    const char * szField;
    uintptr_t nAddr;
};
extern WalkCursor gtWalkCursor;

struct Snapshot {
    std::vector<Object> aObjects;
    std::vector<std::vector<uint8_t>> aBlobs;
    WalkStats tStats;
};

struct WalkOptions {
    bool bPaths = false;       // keep each object's path (for reports)
    uint32_t nMaxObjects = 4000000;
    uint32_t nMaxArray = 1u << 20;  // an own_array longer than this is cut (and counted)
};

// Walks the state from pRoot (a record of the schema's root type) and writes every object.
Snapshot Take(const Schema & tSchema, const void * pRoot, const WalkOptions & tOptions = WalkOptions());

// One difference between a recorded object and the live one.
struct Mismatch {
    uint32_t nObject = 0;
    std::string sPath;     // the object's path and the field, e.g. pGame->pUnitList[1][17]->dwFlags
    std::string sRecorded;
    std::string sLive;
    bool bShape = false;   // a pointer or a union member differs: not restorable by bytes
};

// The address a stale pointer (FieldDesc::bUnread 4) takes where the recording's is dangling: no
// walked object is there, so an address compare against live objects finds nothing. Never read
// through.
const void * StaleNowhere();

struct CompareResult {
    uint32_t nObjects = 0;
    uint32_t nObjectsDiffering = 0;
    uint32_t nFields = 0;          // scalar fields that differ (all of them, not only the reported)
    uint32_t nRestored = 0;        // of those, written back
    uint32_t nUnread = 0;          // fields labelled unread that differ: not compared, not in nFields
    uint32_t nAbsent = 0;          // fields the recording has no value for (CompareOptions::pAbsent), skipped
    uint32_t nIdentityCells = 0;   // cells compared as identities (Object::bIdentities)
    uint32_t nIdentityCellsSkipped = 0;  // such cells not compared: a 64-bit target keeps them pointer-sized
    // Stale pointers (FieldDesc::bUnread 4) the recording names an object for and the live game
    // holds dangling or at another object: pointed at the live object of that ID, not compared.
    // Other: of those, the ones ours had at another object. Dangling: the recording names nothing
    // and ours an object: pointed at StaleNowhere(). NotFound: no such live object (left as it
    // was; the shape or a later frame shows it).
    uint32_t nStale = 0;
    uint32_t nStaleOther = 0;
    uint32_t nStaleDangling = 0;
    uint32_t nStaleNotFound = 0;
    // The stale pointers so pointed: the slot and the address written there (ReplayStale.h tells a
    // read through one of them from a read through ours).
    std::vector<std::pair<uintptr_t, uintptr_t>> aStaleWrites;
    bool bShape = false;           // the object set or a pointer differs
    std::string sShape;            // what differs in the object set
    std::vector<Mismatch> aMismatches;  // the first nMaxReport
    // Pointers the recording wrote unresolved (5: to nothing its walk found), compared or not: their
    // paths, every one.
    std::vector<std::string> aUnresolved;
};

struct CompareOptions {
    uint32_t nMaxReport = 50;
    bool bResync = false;          // write the recorded scalars into the live objects
    // [record][field]: 1 for a field the recording has no value for (a log of another schema,
    // ReplayMigrate.h): not compared, not restored, counted in CompareResult::nAbsent.
    const std::vector<std::vector<uint8_t>> * pAbsent = nullptr;
};

// Compares recorded (aObjects + aBlobs as written at record time) with live (a Snapshot just
// taken, with paths). With bResync, restores the recorded scalar fields that differ into the
// live objects, unless the object set differs (then nothing is restored and bShape is set).
CompareResult Compare(const Schema & tSchema, const std::vector<Object> & aRecObjects,
    const std::vector<std::vector<uint8_t>> & aRecBlobs, const Snapshot & tLive, const CompareOptions & tOptions);

// The report as compiler-style lines, at most nMax mismatches.
std::string FormatReport(const CompareResult & tResult, uint32_t nFrame, uint32_t nMax);

// A function's ID: its 1.14d Game.exe address, from the host (ReplayHost.h); 0 when unknown.
uint32_t FunctionId(const void * pFunction);

// A length (or a capacity, or a limit) of a field of the record at nOwner, for its pointer nIndex.
uint64_t EvalLen(const Schema & tSchema, const LenDesc & tLen, uintptr_t nOwner, uint32_t nIndex);

// The end of the range of an array of pointers that holds pointers (FieldDesc::tLimit).
uint32_t Limit(const Schema & tSchema, const FieldDesc & tField, uintptr_t nOwner);

}  // namespace Replay
