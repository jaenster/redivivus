// Redivivus' own code, not recovered from any Blizzard binary.
//
// The compare-only parts of the replay schema (ReplaySchema.h) on a small hand-made schema: a
// pointer labelled unread is written and never followed, and a differing one is counted, not a
// shape error; an own_array of pointers with used= holds state only below its count, the slots
// past it written as null and skipped by the compare whatever a recording holds there; a pointer
// with unread_if= is left out only in a record whose condition holds (a free pool slot); the cells
// of a grid embedded at a field labelled identities compare by which cells hold the same value.
#include "Redivivus/Replay/ReplaySchema.h"
#include "Redivivus/Replay/ReplayState.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <vector>

namespace {

using Replay::FieldDesc;
using Replay::FieldKind;
using Replay::Label;

struct CNode {
    int32_t nValue;
    uint16_t nState;    // 2: a free slot
    CNode * pOwner;     // ref, unread_if=nState=2
};

struct CRoot {
    CNode * pNode;      // own
    CNode * pStale;     // ref, unread: what the allocator left there
    CNode * pSeen;      // ref, compared
    CNode ** ppSlots;   // own_array len=nSlotsMax of ref used=nSlots
    uint32_t nSlots;
    uint32_t nSlotsMax;
};

struct CSlot {
    CNode * p;
};

FieldDesc Fd(const char * szName, size_t nOffset, size_t nElem, FieldKind e, Label l, int16_t nTarget = -1, size_t nTargetElem = 0) {
    FieldDesc f{};
    f.szName = szName;
    f.nOffset = (uint32_t)nOffset;
    f.nElemSize = (uint32_t)nElem;
    f.nCount = 1;
    f.eKind = e;
    f.eLabel = l;
    f.nTarget = nTarget;
    f.nTargetElemSize = (uint32_t)nTargetElem;
    f.nRule = -1;
    f.nTxt = -1;
    f.nPolyTarget = -1;
    return f;
}

Replay::LenDesc FieldLen(size_t nOffset) {
    Replay::LenDesc l{};
    l.nTerms = 1;
    l.aTerms[0] = Replay::LenTerm{Replay::kLenField, 4, (uint32_t)nOffset};
    return l;
}

FieldDesc Unread(FieldDesc f) {
    f.bUnread = 1;
    return f;
}

FieldDesc Slots() {
    FieldDesc f = Fd("ppSlots", offsetof(CRoot, ppSlots), sizeof(void *), FieldKind::Pointer, Label::OwnArray, 2, sizeof(CSlot));
    f.tLen = FieldLen(offsetof(CRoot, nSlotsMax));
    f.tUsed = FieldLen(offsetof(CRoot, nSlots));
    return f;
}

// Records: 0 CRoot, 1 CNode, 2 CSlot.
const FieldDesc kRoot[] = {
    Fd("pNode", offsetof(CRoot, pNode), sizeof(void *), FieldKind::Pointer, Label::Own, 1, sizeof(CNode)),
    Unread(Fd("pStale", offsetof(CRoot, pStale), sizeof(void *), FieldKind::Pointer, Label::Ref)),
    Fd("pSeen", offsetof(CRoot, pSeen), sizeof(void *), FieldKind::Pointer, Label::Ref),
    Slots(),
    Fd("nSlots", offsetof(CRoot, nSlots), 4, FieldKind::Scalar, Label::None),
    Fd("nSlotsMax", offsetof(CRoot, nSlotsMax), 4, FieldKind::Scalar, Label::None),
};
FieldDesc UnreadIfFree(FieldDesc f) {
    f.bUnread = 2;
    f.nUnreadIfOffset = (uint32_t)offsetof(CNode, nState);
    f.nUnreadIfSize = 2;
    f.nUnreadIfMask = 0xffffffffu;
    f.nUnreadIfValue = 2;
    return f;
}

const FieldDesc kNode[] = {
    Fd("nValue", offsetof(CNode, nValue), 4, FieldKind::Scalar, Label::None),
    Fd("nState", offsetof(CNode, nState), 2, FieldKind::Scalar, Label::None),
    UnreadIfFree(Fd("pOwner", offsetof(CNode, pOwner), sizeof(void *), FieldKind::Pointer, Label::Ref)),
};
const FieldDesc kSlot[] = {
    Fd("p", offsetof(CSlot, p), sizeof(void *), FieldKind::Pointer, Label::Ref),
};
Replay::FieldLayout32 kRoot32[6], kNode32[3], kSlot32[1];
const Replay::RecordDesc kRecords[] = {
    {"CRoot", (uint32_t)sizeof(CRoot), kRoot, 6, 0, kRoot32, (uint32_t)sizeof(CRoot)},
    {"CNode", (uint32_t)sizeof(CNode), kNode, 3, 0, kNode32, (uint32_t)sizeof(CNode)},
    {"CSlot", (uint32_t)sizeof(CSlot), kSlot, 1, 0, kSlot32, (uint32_t)sizeof(CSlot)},
};

const Replay::Schema & CompareSchema() {
    static const Replay::Schema s = {kRecords, 3, nullptr, 0, nullptr, 0, 0, -1, 0x5151777733339999ull, nullptr, nullptr, nullptr, nullptr, 0, 0};
    return s;
}

Replay::CompareResult Diff(const Replay::Snapshot & tRec, const CRoot & tLive) {
    Replay::WalkOptions o;
    o.bPaths = true;
    const Replay::Snapshot tNow = Replay::Take(CompareSchema(), &tLive, o);
    return Replay::Compare(CompareSchema(), tRec.aObjects, tRec.aBlobs, tNow, Replay::CompareOptions());
}

}  // namespace

TEST_CASE("replay: an unread pointer is written, not followed, and not compared") {
    CNode tNode{7, 0, nullptr};
    CNode tOther{8, 0, nullptr};
    CNode * apSlots[3] = {&tNode, nullptr, nullptr};
    // pStale holds an address no walk reaches: an object of nothing (a pointer to a freed block).
    CRoot tRoot{&tNode, (CNode *)(uintptr_t)0x10, &tNode, apSlots, 1, 3};
    const Replay::Snapshot tRec = Replay::Take(CompareSchema(), &tRoot, Replay::WalkOptions());
    REQUIRE(tRec.aObjects.size() == 3);  // root, node, slots: pStale is not followed
    CHECK(tRec.tStats.nUnresolved == 1);

    // pStale now points at a walked object: the writing changes, the compare counts it.
    tRoot.pStale = &tNode;
    Replay::CompareResult r = Diff(tRec, tRoot);
    CHECK(!r.bShape);
    CHECK(r.nFields == 0);
    CHECK(r.nUnread == 1);

    // The same change in a ref that is compared is a shape difference.
    tRoot.pSeen = &tOther;
    r = Diff(tRec, tRoot);
    CHECK(r.bShape);
    (void)tOther;
}

TEST_CASE("replay: the slots of a pointer array past its used count are no state") {
    CNode tNode{7, 0, nullptr};
    CNode tGone{9, 0, nullptr};
    // Slot 1 keeps a client that was removed (the count dropped to 1, the slot was not cleared).
    CNode * apSlots[3] = {&tNode, &tGone, nullptr};
    CRoot tRoot{&tNode, nullptr, nullptr, apSlots, 1, 3};
    const Replay::Snapshot tRec = Replay::Take(CompareSchema(), &tRoot, Replay::WalkOptions());
    REQUIRE(tRec.aObjects.size() == 3);
    // The slots past the count are written as null: the stale pointer is not in the log.
    const std::vector<uint8_t> & aSlots = tRec.aBlobs[2];
    REQUIRE(aSlots.size() == 9 + 1 + 1);  // object #1+0, then two nulls
    CHECK(aSlots[0] == 1);
    CHECK(aSlots[9] == 0);
    CHECK(aSlots[10] == 0);

    // A recording that holds something past the count (an older recorder wrote the stale slot)
    // compares clean with a live array that holds something else there.
    std::vector<uint8_t> aOld = aSlots;
    aOld[9] = 5;  // unresolved
    Replay::Snapshot tOld = tRec;
    tOld.aBlobs[2] = aOld;
    apSlots[1] = nullptr;
    apSlots[2] = &tNode;
    Replay::CompareResult r = Diff(tOld, tRoot);
    CHECK(!r.bShape);
    CHECK(r.nFields == 0);

    // Below the count every slot is compared.
    tRoot.nSlots = 2;
    apSlots[1] = &tNode;
    r = Diff(tRec, tRoot);
    CHECK(r.nFields == 2);  // nSlots 1 -> 2, and slot 1
    CHECK(r.bShape);        // slot 1: recorded null, live object #1
}

TEST_CASE("replay: a pointer unread in a free slot is compared in a used one") {
    CNode tNode{7, 0, nullptr};
    CNode * apSlots[1] = {&tNode};
    CRoot tRoot{&tNode, nullptr, nullptr, apSlots, 1, 1};
    const Replay::Snapshot tRec = Replay::Take(CompareSchema(), &tRoot, Replay::WalkOptions());

    // In use: the pointer is compared.
    tNode.pOwner = &tNode;
    Replay::CompareResult r = Diff(tRec, tRoot);
    CHECK(r.bShape);

    // Free in the live game (and recorded in use): the state differs, the stale pointer does not count.
    tNode.nState = 2;
    r = Diff(tRec, tRoot);
    CHECK(!r.bShape);
    CHECK(r.nFields == 1);  // nState
    CHECK(r.nUnread == 1);
}

namespace {

// A grid embedded twice: once labelled identities (its int cells hold pointers, as the coord-index
// grid's region nodes), once plain (flags).
struct GGrid {
    uint32_t * pCells;  // own_array len=nCells
    uint32_t nCells;
};

struct GRoot {
    GGrid sNodes;  // identities
    GGrid sFlags;
};

FieldDesc Cells() {
    FieldDesc f = Fd("pCells", offsetof(GGrid, pCells), sizeof(void *), FieldKind::Pointer, Label::OwnArray, -1, 4);
    f.tLen = FieldLen(offsetof(GGrid, nCells));
    return f;
}

FieldDesc Embedded(const char * szName, size_t nOffset, bool bIdentities) {
    FieldDesc f = Fd(szName, nOffset, sizeof(GGrid), FieldKind::Struct, Label::None, 1);
    f.bUnread = bIdentities ? 3 : 0;
    return f;
}

const FieldDesc kGRoot[] = {
    Embedded("sNodes", offsetof(GRoot, sNodes), true),
    Embedded("sFlags", offsetof(GRoot, sFlags), false),
};
const FieldDesc kGGrid[] = {
    Cells(),
    Fd("nCells", offsetof(GGrid, nCells), 4, FieldKind::Scalar, Label::None),
};
Replay::FieldLayout32 kGRoot32[2], kGGrid32[2];
const Replay::RecordDesc kGRecords[] = {
    {"GRoot", (uint32_t)sizeof(GRoot), kGRoot, 2, 0, kGRoot32, (uint32_t)sizeof(GRoot)},
    {"GGrid", (uint32_t)sizeof(GGrid), kGGrid, 2, 0, kGGrid32, (uint32_t)sizeof(GGrid)},
};

const Replay::Schema & GridSchema() {
    static const Replay::Schema s = {kGRecords, 2, nullptr, 0, nullptr, 0, 0, -1, 0x5151777733338888ull, nullptr, nullptr, nullptr, nullptr, 0, 0};
    return s;
}

Replay::CompareResult GridDiff(const Replay::Snapshot & tRec, const GRoot & tLive) {
    Replay::WalkOptions o;
    o.bPaths = true;
    const Replay::Snapshot tNow = Replay::Take(GridSchema(), &tLive, o);
    return Replay::Compare(GridSchema(), tRec.aObjects, tRec.aBlobs, tNow, Replay::CompareOptions());
}

}  // namespace

TEST_CASE("replay: the cells of a grid of region nodes compare by which cells hold the same node") {
    // Recorded: cells 0-1 one node, 2 another, 3 none (1.14d heap addresses).
    uint32_t aRecNodes[4] = {0x06442240, 0x06442240, 0x05f2bb40, 0};
    uint32_t aFlags[2] = {1, 2};
    GRoot tRoot{{aRecNodes, 4}, {aFlags, 2}};
    const Replay::Snapshot tRec = Replay::Take(GridSchema(), &tRoot, Replay::WalkOptions());
    REQUIRE(tRec.aObjects.size() == 3);

    // Live: the same regions under other addresses.
    uint32_t aLiveNodes[4] = {0x20280b00, 0x20280b00, 0x20287ac0, 0};
    tRoot.sNodes.pCells = aLiveNodes;
    Replay::CompareResult r = GridDiff(tRec, tRoot);
    CHECK(!r.bShape);
    CHECK(r.nFields == 0);
    if (sizeof(void *) == 4) {
        CHECK(r.nIdentityCells == 4);
        // Cell 1 now names the node of cell 2: another region. Both differ: cell 1 is no longer
        // with cell 0, and cell 2's node is now first held by cell 1.
        aLiveNodes[1] = 0x20287ac0;
        r = GridDiff(tRec, tRoot);
        CHECK(r.bShape);
        CHECK(r.nFields == 2);
        // A cell no region claims where the recording has one.
        aLiveNodes[1] = 0x20280b00;
        aLiveNodes[2] = 0;
        r = GridDiff(tRec, tRoot);
        CHECK(r.nFields == 1);
    } else {
        // A 64-bit target keeps such cells pointer-sized: counted, not compared.
        CHECK(r.nIdentityCellsSkipped == 4);
        CHECK(r.nIdentityCells == 0);
    }

    // The plain grid's cells are values.
    aFlags[1] = 3;
    aLiveNodes[2] = 0x20287ac0;
    r = GridDiff(tRec, tRoot);
    CHECK(r.nFields == 1);
}

namespace {

// A stale room pointer and two pool fields 1.14d leaves part of unwritten.
struct SRoom {
    int32_t nId;
};

struct SProxy {
    uint32_t bGambling;  // unread bytes=1-3
    int32_t nAction;     // unread unread_if=nEntryType=1
    int32_t nEntryType;
};

struct SRoot {
    SRoom * pRoomA;     // own
    SRoom * pRoomB;     // own
    SRoom * pRoomNext;  // ref stale
    SProxy * pProxy;    // own
};

FieldDesc StaleRef(FieldDesc f) {
    f.bUnread = 4;
    return f;
}

FieldDesc UnreadBytes(FieldDesc f, uint8_t nMask) {
    f.nUnreadBytes = nMask;
    return f;
}

FieldDesc UnreadIfType1(FieldDesc f) {
    f.bUnread = 2;
    f.nUnreadIfOffset = (uint32_t)offsetof(SProxy, nEntryType);
    f.nUnreadIfSize = 4;
    f.nUnreadIfMask = 0xffffffffu;
    f.nUnreadIfValue = 1;
    return f;
}

// Records: 0 SRoot, 1 SRoom, 2 SProxy.
const FieldDesc kSRoot[] = {
    Fd("pRoomA", offsetof(SRoot, pRoomA), sizeof(void *), FieldKind::Pointer, Label::Own, 1, sizeof(SRoom)),
    Fd("pRoomB", offsetof(SRoot, pRoomB), sizeof(void *), FieldKind::Pointer, Label::Own, 1, sizeof(SRoom)),
    StaleRef(Fd("pRoomNext", offsetof(SRoot, pRoomNext), sizeof(void *), FieldKind::Pointer, Label::Ref)),
    Fd("pProxy", offsetof(SRoot, pProxy), sizeof(void *), FieldKind::Pointer, Label::Own, 2, sizeof(SProxy)),
};
const FieldDesc kSRoom[] = {
    Fd("nId", offsetof(SRoom, nId), 4, FieldKind::Scalar, Label::None),
};
const FieldDesc kSProxy[] = {
    UnreadBytes(Fd("bGambling", offsetof(SProxy, bGambling), 4, FieldKind::Scalar, Label::Unread), 0x0e),
    UnreadIfType1(Fd("nAction", offsetof(SProxy, nAction), 4, FieldKind::Scalar, Label::Unread)),
    Fd("nEntryType", offsetof(SProxy, nEntryType), 4, FieldKind::Scalar, Label::None),
};
Replay::FieldLayout32 kSRoot32[4], kSRoom32[1], kSProxy32[3];
const Replay::RecordDesc kSRecords[] = {
    {"SRoot", (uint32_t)sizeof(SRoot), kSRoot, 4, 0, kSRoot32, (uint32_t)sizeof(SRoot)},
    {"SRoom", (uint32_t)sizeof(SRoom), kSRoom, 1, 0, kSRoom32, (uint32_t)sizeof(SRoom)},
    {"SProxy", (uint32_t)sizeof(SProxy), kSProxy, 3, 0, kSProxy32, (uint32_t)sizeof(SProxy)},
};

const Replay::Schema & StaleSchema() {
    static const Replay::Schema s = {kSRecords, 3, nullptr, 0, nullptr, 0, 0, -1, 0x5151777733337777ull, nullptr, nullptr, nullptr, nullptr, 0, 0};
    return s;
}

Replay::CompareResult StaleDiff(const Replay::Snapshot & tRec, const SRoot & tLive) {
    Replay::WalkOptions o;
    o.bPaths = true;
    const Replay::Snapshot tNow = Replay::Take(StaleSchema(), &tLive, o);
    return Replay::Compare(StaleSchema(), tRec.aObjects, tRec.aBlobs, tNow, Replay::CompareOptions());
}

}  // namespace

// The room a unit left stays in its path after the room is freed (1.14d: FreeRoom 0x61a840 leaves
// it, GetTargetRoom 0x5545c0 compares only the address). In the recording a new room took the
// freed address, so the recording names that room; ours points at freed memory. The compare
// takes the recording's room and points the live pointer at it, as 1.14d's address compare sees
// it; so does a live pointer at another room (our allocator put that one at the freed address).
// A recording that names nothing where ours names a room takes an address no object has.
TEST_CASE("replay: a stale pointer takes the object the recording names") {
    SRoom tA{1}, tB{2};
    SProxy tProxy{0, 0, 1};
    SRoot tRoot{&tA, &tB, &tB, &tProxy};
    const Replay::Snapshot tRec = Replay::Take(StaleSchema(), &tRoot, Replay::WalkOptions());
    REQUIRE(tRec.aObjects.size() == 4);  // root, room A, room B, proxy

    // Live: the pointer holds an address no walked object has (the freed room).
    tRoot.pRoomNext = (SRoom *)(uintptr_t)0x10;
    Replay::CompareResult r = StaleDiff(tRec, tRoot);
    CHECK(!r.bShape);
    CHECK(r.nFields == 0);
    CHECK(r.nStale == 1);
    CHECK(r.nStaleNotFound == 0);
    CHECK(tRoot.pRoomNext == &tB);

    // Live names room A where the recording names room B: pointed at B, counted as another object.
    tRoot.pRoomNext = &tA;
    r = StaleDiff(tRec, tRoot);
    CHECK(!r.bShape);
    CHECK(r.nStale == 1);
    CHECK(r.nStaleOther == 1);
    CHECK(tRoot.pRoomNext == &tB);

    // Recorded dangling, live a room: pointed at an address that is neither room.
    tRoot.pRoomNext = (SRoom *)(uintptr_t)0x10;
    const Replay::Snapshot tRecDangling = Replay::Take(StaleSchema(), &tRoot, Replay::WalkOptions());
    tRoot.pRoomNext = &tB;
    r = StaleDiff(tRecDangling, tRoot);
    CHECK(!r.bShape);
    CHECK(r.nStale == 1);
    CHECK(r.nStaleDangling == 1);
    CHECK(tRoot.pRoomNext != &tA);
    CHECK(tRoot.pRoomNext != &tB);
    CHECK(tRoot.pRoomNext != nullptr);
    // The next frame compares it as dangling against a dangling recording: equal.
    r = StaleDiff(tRecDangling, tRoot);
    CHECK(!r.bShape);
    CHECK(r.nStale == 0);
}

namespace {

// A stale unit pointer: a unit is written as (type, GUID), not as an object index.
struct UUnit {
    uint32_t nType;
    uint32_t nGuid;
};

struct URoot {
    UUnit * pUnitA;       // own
    UUnit * pUnitB;       // own
    UUnit * pLastTarget;  // unit stale
};

void UnitKey(const void * p, uint32_t * pnType, uint32_t * pnGuid) {
    *pnType = static_cast<const UUnit *>(p)->nType;
    *pnGuid = static_cast<const UUnit *>(p)->nGuid;
}

// Records: 0 URoot, 1 UUnit (the unit record).
const FieldDesc kURoot[] = {
    Fd("pUnitA", offsetof(URoot, pUnitA), sizeof(void *), FieldKind::Pointer, Label::Own, 1, sizeof(UUnit)),
    Fd("pUnitB", offsetof(URoot, pUnitB), sizeof(void *), FieldKind::Pointer, Label::Own, 1, sizeof(UUnit)),
    StaleRef(Fd("pLastTarget", offsetof(URoot, pLastTarget), sizeof(void *), FieldKind::Pointer, Label::Unit)),
};
const FieldDesc kUUnit[] = {
    Fd("nType", offsetof(UUnit, nType), 4, FieldKind::Scalar, Label::None),
    Fd("nGuid", offsetof(UUnit, nGuid), 4, FieldKind::Scalar, Label::None),
};
Replay::FieldLayout32 kURoot32[3], kUUnit32[2];
const Replay::RecordDesc kURecords[] = {
    {"URoot", (uint32_t)sizeof(URoot), kURoot, 3, 0, kURoot32, (uint32_t)sizeof(URoot)},
    {"UUnit", (uint32_t)sizeof(UUnit), kUUnit, 2, 0, kUUnit32, (uint32_t)sizeof(UUnit)},
};

const Replay::Schema & UnitStaleSchema() {
    static const Replay::Schema s = {kURecords, 2, nullptr, 0, nullptr, 0, 0, 1, 0x5151777733338888ull, nullptr, UnitKey, nullptr, nullptr, 0, 0};
    return s;
}

Replay::CompareResult UnitStaleDiff(const Replay::Snapshot & tRec, const URoot & tLive) {
    const Replay::Snapshot tNow = Replay::Take(UnitStaleSchema(), &tLive, Replay::WalkOptions());
    return Replay::Compare(UnitStaleSchema(), tRec.aObjects, tRec.aBlobs, tNow, Replay::CompareOptions());
}

}  // namespace

// The monster path cache keeps its last target's address after that unit is freed (1.14d:
// sGetPathCount 0x5a6290 compares it by address at 0x5a62bc and never reads through it). The
// recording names the unit 1.14d's allocator put at the freed address, by type and GUID: the
// live pointer is pointed at our unit of that type and GUID. A recording that names nothing
// where ours names a unit takes an address no object has.
TEST_CASE("replay: a stale unit pointer takes the unit the recording names") {
    UUnit tA{2, 63}, tB{2, 66};
    URoot tRoot{&tA, &tB, &tB};
    const Replay::Snapshot tRec = Replay::Take(UnitStaleSchema(), &tRoot, Replay::WalkOptions());
    REQUIRE(tRec.aObjects.size() == 3);

    // Live dangling where the recording names unit (2, 66).
    tRoot.pLastTarget = (UUnit *)(uintptr_t)0x10;
    Replay::CompareResult r = UnitStaleDiff(tRec, tRoot);
    CHECK(!r.bShape);
    CHECK(r.nFields == 0);
    CHECK(r.nStale == 1);
    CHECK(r.nStaleNotFound == 0);
    CHECK(tRoot.pLastTarget == &tB);

    // Live names unit (2, 63): pointed at (2, 66), counted as another unit.
    tRoot.pLastTarget = &tA;
    r = UnitStaleDiff(tRec, tRoot);
    CHECK(!r.bShape);
    CHECK(r.nStale == 1);
    CHECK(r.nStaleOther == 1);
    CHECK(tRoot.pLastTarget == &tB);

    // The recording names a unit no longer in the live game: left as it is, counted not found.
    tB.nGuid = 67;
    tRoot.pLastTarget = &tA;
    r = UnitStaleDiff(tRec, tRoot);
    CHECK(r.nStale == 1);
    CHECK(r.nStaleNotFound == 1);
    CHECK(tRoot.pLastTarget == &tA);
    // The report's note is whole, its line ended.
    const std::string sReport = Replay::FormatReport(r, 4294967295u, 10);
    CHECK(sReport.find("frame 4294967295: note: 1 stale pointers pointed at the object the recording names "
                       "(1 held another object, 0 dangling in the recording, 1 not found)\n") != std::string::npos);
    tB.nGuid = 66;

    // Recorded dangling, live a unit: pointed at an address that is neither unit.
    tRoot.pLastTarget = (UUnit *)(uintptr_t)0x10;
    const Replay::Snapshot tRecDangling = Replay::Take(UnitStaleSchema(), &tRoot, Replay::WalkOptions());
    tRoot.pLastTarget = &tA;
    r = UnitStaleDiff(tRecDangling, tRoot);
    CHECK(!r.bShape);
    CHECK(r.nStale == 1);
    CHECK(r.nStaleDangling == 1);
    CHECK(tRoot.pLastTarget != &tA);
    CHECK(tRoot.pLastTarget != &tB);
    CHECK(tRoot.pLastTarget != nullptr);
    r = UnitStaleDiff(tRecDangling, tRoot);
    CHECK(!r.bShape);
    CHECK(r.nStale == 0);
}

// NPC pool memory 1.14d never writes: bytes 1..3 of bGambling (every access is byte-wide), and
// nAction of a node of type 1 (its readers are behind the type). The rest is compared.
TEST_CASE("replay: an unread scalar leaves out only its unread bytes, and only where its condition holds") {
    SRoom tA{1}, tB{2};
    SProxy tProxy{0x062f4000u, 0x341, 1};
    SRoot tRoot{&tA, &tB, nullptr, &tProxy};
    const Replay::Snapshot tRec = Replay::Take(StaleSchema(), &tRoot, Replay::WalkOptions());

    // Bytes 1..3 and nAction in a type 1 node differ: counted, not compared.
    tProxy.bGambling = 0;
    tProxy.nAction = 0x140000;
    Replay::CompareResult r = StaleDiff(tRec, tRoot);
    CHECK(r.nFields == 0);
    CHECK(r.nUnread == 2);

    // Byte 0 is read: a difference there is one.
    tProxy.bGambling = 1;
    r = StaleDiff(tRec, tRoot);
    CHECK(r.nFields == 1);
    CHECK(r.nUnread == 1);

    // In a node of type 0 nAction is read: compared (and the type itself differs).
    tProxy.bGambling = 0x062f4000u;
    tProxy.nEntryType = 0;
    r = StaleDiff(tRec, tRoot);
    CHECK(r.nFields == 2);
    CHECK(r.nUnread == 0);
}

namespace {

struct CPoint {
    int32_t x;
    int32_t y;
};

struct CPointRoot {
    CPoint * pPoints;   // own_array len=6 used=nPoints (a preset room's navigation points)
    int32_t nPoints;
};

FieldDesc Points() {
    FieldDesc f = Fd("pPoints", offsetof(CPointRoot, pPoints), sizeof(void *), FieldKind::Pointer, Label::OwnArray, 1, sizeof(CPoint));
    Replay::LenDesc l{};
    l.nTerms = 1;
    l.aTerms[0] = Replay::LenTerm{Replay::kLenConst, 0, 6};
    f.tLen = l;
    f.tUsed = FieldLen(offsetof(CPointRoot, nPoints));
    return f;
}

// Records: 0 CPointRoot, 1 CPoint.
const FieldDesc kPointRoot[] = {
    Points(),
    Fd("nPoints", offsetof(CPointRoot, nPoints), 4, FieldKind::Scalar, Label::None),
};
const FieldDesc kPoint[] = {
    Fd("x", offsetof(CPoint, x), 4, FieldKind::Scalar, Label::None),
    Fd("y", offsetof(CPoint, y), 4, FieldKind::Scalar, Label::None),
};
Replay::FieldLayout32 kPointRoot32[2], kPoint32[2];
const Replay::RecordDesc kPointRecords[] = {
    {"CPointRoot", (uint32_t)sizeof(CPointRoot), kPointRoot, 2, 0, kPointRoot32, (uint32_t)sizeof(CPointRoot)},
    {"CPoint", (uint32_t)sizeof(CPoint), kPoint, 2, 0, kPoint32, (uint32_t)sizeof(CPoint)},
};

const Replay::Schema & PointSchema() {
    static const Replay::Schema s = {kPointRecords, 2, nullptr, 0, nullptr, 0, 0, -1, 0x5151777733338888ull, nullptr, nullptr, nullptr, nullptr, 0, 0};
    return s;
}

Replay::CompareResult PointDiff(const Replay::Snapshot & tRec, const CPointRoot & tLive) {
    Replay::WalkOptions o;
    o.bPaths = true;
    const Replay::Snapshot tNow = Replay::Take(PointSchema(), &tLive, o);
    return Replay::Compare(PointSchema(), tRec.aObjects, tRec.aBlobs, tNow, Replay::CompareOptions());
}

}  // namespace

TEST_CASE("replay: the records of an array past its used count are no state") {
    // One point stored; the other five are what the pool left in the block.
    CPoint aPoints[6] = {{0x1d6a, 0x1428}, {4, 9}, {0, 0x5f02c0}, {1, 73}, {-1, -1}, {0x1405, 0x1642}};
    CPointRoot tRoot{aPoints, 1};
    const Replay::Snapshot tRec = Replay::Take(PointSchema(), &tRoot, Replay::WalkOptions());
    REQUIRE(tRec.aObjects.size() == 2);
    // Point 0 as stored, little-endian; points 1..5 written as zeros.
    const std::vector<uint8_t> & aBlob = tRec.aBlobs[1];
    REQUIRE(aBlob.size() == 48);
    const uint8_t aFirst[8] = {0x6a, 0x1d, 0x00, 0x00, 0x28, 0x14, 0x00, 0x00};
    CHECK(memcmp(aBlob.data(), aFirst, 8) == 0);
    for (size_t i = 8; i < 48; i++) {
        CHECK(aBlob[i] == 0);
    }

    // A recording that holds the pool's bytes past the count (a log of the original) compares
    // clean with other bytes there.
    Replay::Snapshot tOld = tRec;
    tOld.aBlobs[1][8] = 4;
    tOld.aBlobs[1][12] = 9;
    aPoints[1] = CPoint{0x260062, 0x4d0004};
    aPoints[5] = CPoint{0, 0};
    Replay::CompareResult r = PointDiff(tOld, tRoot);
    CHECK(!r.bShape);
    CHECK(r.nFields == 0);

    // Below the count every point is compared: point 0 changed.
    aPoints[0].y = 0x1429;
    r = PointDiff(tRec, tRoot);
    CHECK(r.nFields == 1);

    // The count grows to 2: nPoints and both coordinates of point 1 (recorded as zeros) differ.
    aPoints[0].y = 0x1428;
    tRoot.nPoints = 2;
    r = PointDiff(tRec, tRoot);
    CHECK(r.nFields == 3);
}
