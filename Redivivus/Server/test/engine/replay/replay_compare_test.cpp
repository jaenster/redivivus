// Redivivus' own code, not recovered from any Blizzard binary.
//
// The compare-only parts of the replay schema (ReplaySchema.h) on a small hand-made schema: a
// pointer labelled unread is written and never followed, and a differing one is counted, not a
// shape error; an own_array of pointers with used= holds state only below its count, the slots
// past it written as null and skipped by the compare whatever a recording holds there; a pointer
// with unread_if= is left out only in a record whose condition holds (a free pool slot).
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
