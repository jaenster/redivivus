// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's intrusive list (STPL.H TSList/TSLink), which VC8 instantiated once per element type, so
// each module carries its own copy of link, unlink, construct, next and destroy. Every copy is run
// against the same model: a link is {prev link, next item}, the end is ~&terminator, mode 1 links
// after the anchor and any other mode before it (the switch in TSList::LinkNode), and relinking a
// node first unlinks it. Nodes carry their link at offset 0.
#include "Source/Storm/Source/SEVT.h"
#include "Source/Storm/D2MPQFileStrc.h"
#include "Source/Storm/Source/SFile.h"
#include "Source/Storm/Source/SComp.h"
#include "Source/Storm/Source/SErr.h"
#include "Source/Storm/Source/SCMD.h"
#include "Source/Storm/Source/SSystem.h"
#include "Source/Storm/Source/SMem.h"
#include "Source/Storm/WindowHandle.h"
#include "Source/Storm/H/stpl.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace storm2_lists {

namespace EV = Storm::Source::SEVT;
namespace FI = Storm::Source::SFile;
namespace CO = Storm::Source::SComp;
namespace ER = Storm::Source::SErr;
namespace SY = Storm::Source::SSystem;
namespace CM = Storm::Source;
namespace WH = Storm::WindowHandle;

struct Node {
    StormLinkStrc link;
    int32_t nValue;
};

// An empty list built by the engine's constructor; the padding after nLinkOffset is cleared
// because the int** copies read the offset as a whole pointer.
void Init(StormLinkedListStrc * pList) {
    memset(pList, 0xcd, sizeof(*pList));
    memset(pList, 0, sizeof(int *));
    FI::TSListConstruct(pList);
}

void Clear(Node * pNodes, int nCount) {
    for (int i = 0; i < nCount; ++i) {
        pNodes[i].link.pPrevLink = nullptr;
        pNodes[i].link.pNext = 0;
        pNodes[i].nValue = i + 1;
    }
}

// The values in list order; false if any back link or the terminator is wrong.
bool Walk(StormLinkedListStrc * pList, std::vector<int32_t> & vOut) {
    vOut.clear();
    StormLinkStrc * pPrev = &pList->head;
    intptr_t nNext = pList->head.pNext;
    while (nNext > 0) {
        Node * pNode = (Node *)nNext;
        if (pNode->link.pPrevLink != pPrev || vOut.size() > 64) {
            return false;
        }
        vOut.push_back(pNode->nValue);
        pPrev = &pNode->link;
        nNext = pNode->link.pNext;
    }
    return nNext == ~(intptr_t)&pList->head && pList->head.pPrevLink == pPrev;
}

std::vector<int32_t> Order(StormLinkedListStrc * pList) {
    std::vector<int32_t> v;
    if (!Walk(pList, v)) {
        v.assign(1, -1);
    }
    return v;
}

bool Unlinked(const Node & n) { return n.link.pPrevLink == nullptr && n.link.pNext == 0; }

typedef std::vector<int32_t> V;

typedef void (*LinkFn)(StormLinkedListStrc *, Node *, int32_t, Node *);
#define LINK_INT(f) [](StormLinkedListStrc * l, Node * n, int32_t m, Node * a) { f((int **)l, (int **)n, m, (int **)a); }
const LinkFn kLinks[] = {
    LINK_INT(CO::LinkedListMoveNode),
    LINK_INT(EV::LinkedListLinkNode),
    LINK_INT(ER::SSystemListUnlinkAndInsert),
    LINK_INT(FI::LinkNode),
    LINK_INT(FI::InsertFileRecordIntoList3),
    LINK_INT(FI::InsertFileRecordIntoList4),
    LINK_INT(FI::InsertFileRecordIntoList5),
    LINK_INT(WH::WndInsertListNode),
    [](StormLinkedListStrc * l, Node * n, int32_t m, Node * a) { FI::InsertFileRecordIntoList2(l, (int **)n, m, (int **)a); },
};

typedef void (*UnlinkFn)(StormLinkStrc *);
#define UNLINK(f) [](StormLinkStrc * p) { f(p); }
const UnlinkFn kUnlinks[] = {
    UNLINK(CO::LinkedListNodeDestructor), UNLINK(CO::LinkedListNodeDestructor2), UNLINK(CO::LinkedListUnlinkSelf),
    UNLINK(CO::LinkedListNodeDestructor3), UNLINK(CO::LinkedListNodeDestructor4), UNLINK(CO::LinkedListNodeDestructor5),
    UNLINK(CO::LinkedListNodeDestructor6),
    UNLINK(EV::LinkedListUnlinkSelf), UNLINK(EV::LinkedListUnlinkSelf2), UNLINK(EV::LinkedListUnlinkSelf3),
    UNLINK(EV::LinkedListUnlinkSelf4), UNLINK(EV::LinkedListUnlinkSelf5), UNLINK(EV::LinkedListUnlinkSelf6),
    UNLINK(EV::LinkedListUnlinkSelf7), UNLINK(EV::LinkedListUnlinkSelf8), UNLINK(EV::LinkedListUnlinkSelf9),
    UNLINK(EV::LinkedListUnlinkSelf10), UNLINK(EV::LinkedListUnlinkSelf11), UNLINK(EV::LinkedListUnlinkSelf12),
    UNLINK(EV::LinkedListUnlinkSelf13), UNLINK(EV::LinkedListUnlinkSelf14), UNLINK(EV::LinkedListUnlinkSelf15),
    UNLINK(EV::LinkedListUnlinkSelf16), UNLINK(EV::LinkedListUnlinkSelf17), UNLINK(EV::LinkedListUnlinkSelf18),
    UNLINK(EV::LinkedListUnlinkSelf19), UNLINK(EV::LinkedListUnlinkSelf20), UNLINK(EV::LinkedListUnlinkSelf21),
    UNLINK(EV::LinkedListUnlinkSelf22), UNLINK(EV::LinkedListUnlinkSelf23), UNLINK(EV::LinkedListUnlinkSelf24),
    UNLINK(ER::LinkedListUnlinkSelf), UNLINK(ER::LinkedListUnlinkSelf2), UNLINK(ER::LinkedListUnlinkSelf3),
    UNLINK(FI::LinkedListUnlinkSelf), UNLINK(FI::LinkedListUnlinkSelf2), UNLINK(FI::LinkedListUnlinkSelf3),
    UNLINK(FI::LinkedListUnlinkSelf4), UNLINK(FI::LinkedListUnlinkSelf5), UNLINK(FI::LinkedListUnlinkSelf6),
    UNLINK(FI::LinkedListUnlinkSelf7), UNLINK(FI::LinkedListUnlinkSelf8),
    UNLINK(WH::LinkedListUnlinkSelf), UNLINK(WH::LinkedListUnlinkSelf2), UNLINK(WH::LinkedListUnlinkSelf3),
    [](StormLinkStrc * p) { EV::LinkedListUnlinkAndFree(p, 0); },
    [](StormLinkStrc * p) { ER::SSystemListFreeNode(p, 0); },
    [](StormLinkStrc * p) { WH::WndUnlinkAndFreeRecord((StormWndRecStrc *)p, 0); },
};

// Unlink a node, or the terminator itself when the node is null.
typedef void (*UnlinkInFn)(StormLinkedListStrc *, StormLinkStrc *);
#define UNLINK_IN(f) [](StormLinkedListStrc * l, StormLinkStrc * p) { f(l, p); }
const UnlinkInFn kUnlinkIns[] = {
    UNLINK_IN(EV::LinkedListGetHead), UNLINK_IN(ER::SSystemListUnlink), UNLINK_IN(FI::TSListUnlinkNode),
    UNLINK_IN(FI::TSListUnlinkNode2), UNLINK_IN(FI::TSListUnlinkNode3), UNLINK_IN(FI::TSListUnlinkNode4),
    UNLINK_IN(FI::TSListUnlinkNode5), UNLINK_IN(WH::WndUnlinkListNode),
    [](StormLinkedListStrc * l, StormLinkStrc * p) { CO::LinkedListUnlinkNode(l, (int *)p); },
    [](StormLinkedListStrc * l, StormLinkStrc * p) { ((TSList<CMDDEF, TSGetLink<CMDDEF>> *)l)->UnlinkNode((CMDDEF *)p); },
};

// TSLink::NextLink: the next item's link (pNext + offset, the offset derived from the previous
// link when negative), or the terminator at the end.
typedef uintptr_t (*NextLinkFn)(StormLinkStrc *, intptr_t);
#define NEXT_LINK(f) [](StormLinkStrc * p, intptr_t o) { return (uintptr_t)f(p, o); }
const NextLinkFn kNextLinks[] = {
    NEXT_LINK(EV::LinkedListGetNodeOffset), NEXT_LINK(ER::SSystemListOffsetToPointer),
    NEXT_LINK(FI::CompareFileTime1), NEXT_LINK(FI::CompareFileTime2), NEXT_LINK(FI::CompareFileSize1),
    NEXT_LINK(FI::CompareFileSize2), NEXT_LINK(FI::CompareFileName), NEXT_LINK(CO::HuffmanGetDecodedOffset),
    NEXT_LINK(WH::WndResolveListOffset),
    [](StormLinkStrc * p, intptr_t o) { return (uintptr_t)((TSLink<CMDDEF> *)p)->NextLink(o); },
};

// TSList::Next: the item after the node (or the first item), null at the end.
typedef uintptr_t (*NextFn)(StormLinkedListStrc *, StormLinkStrc *);
#define NEXT_IN(f) [](StormLinkedListStrc * l, StormLinkStrc * p) { return (uintptr_t)f(l, p); }
const NextFn kNexts[] = {
    NEXT_IN(EV::LinkedListGetCountMasked), NEXT_IN(ER::SSystemListGetNext), NEXT_IN(FI::CompareFileRecord1),
    NEXT_IN(FI::CompareFileRecord2), NEXT_IN(FI::CompareFileRecord3), NEXT_IN(WH::WndGetNodeMaskedOffset),
    [](StormLinkedListStrc * l, StormLinkStrc * p) { return (uintptr_t)((TSList<CMDDEF, TSGetLink<CMDDEF>> *)l)->Next((CMDDEF *)p); },
};
// TSList::RawNext: the next word as stored, so ~&terminator at the end.
const NextFn kRawNexts[] = {
    NEXT_IN(EV::LinkedListGetValueAtIndex), NEXT_IN(ER::SSystemListGetData), NEXT_IN(FI::TSListRawNext),
    NEXT_IN(FI::TSListRawNext2), NEXT_IN(FI::TSListRawNext3), NEXT_IN(WH::WndGetNodeData),
    [](StormLinkedListStrc * l, StormLinkStrc * p) { return (uintptr_t)((TSList<CMDDEF, TSGetLink<CMDDEF>> *)l)->RawNext((CMDDEF *)p); },
};

// TSLink::Next on a single link: masked (null at the end) and raw.
typedef uintptr_t (*LinkNextFn)(StormLinkStrc *);
#define LNEXT(f) [](StormLinkStrc * p) { return (uintptr_t)f(p); }
const LinkNextFn kLinkNexts[] = {
    LNEXT(CO::TSLinkNext), LNEXT(CO::TSLinkNext2), LNEXT(FI::TSLinkNext), LNEXT(FI::TSLinkNext2), LNEXT(FI::TSLinkNext3),
    LNEXT(FI::TSLinkNext5), LNEXT(FI::TSLinkNext8), LNEXT(CM::SourceNext), LNEXT(CM::SourceNext2), LNEXT(WH::TSLinkNext),
    LNEXT(WH::TSLinkNext2), LNEXT(EV::LinkGetNext), LNEXT(FI::TSLinkNext4), LNEXT(FI::TSLinkNext6), LNEXT(FI::TSLinkNext7),
    LNEXT(FI::TSLinkNext9),
};
const LinkNextFn kLinkRawNexts[] = {
    LNEXT(CO::TSLinkRawNext), LNEXT(SY::TSLinkRawNext), LNEXT(FI::TSLinkRawNext), LNEXT(FI::TSLinkRawNext2),
    LNEXT(WH::TSLinkRawNext),
};

typedef StormLinkStrc * (*LinkCtorFn)(StormLinkStrc *);
#define LCTOR(f) [](StormLinkStrc * p) { return (StormLinkStrc *)f(p); }
const LinkCtorFn kLinkCtors[] = {
    LCTOR(EV::TSLinkConstructor3), LCTOR(ER::TSLinkConstruct2), LCTOR(FI::TSLinkConstruct2), LCTOR(FI::TSLinkConstruct4),
    LCTOR(FI::TSLinkConstruct5), LCTOR(FI::TSLinkConstruct8), LCTOR(FI::TSLinkConstruct9), LCTOR(FI::TSLinkConstruct12),
    LCTOR(FI::TSLinkConstruct13), LCTOR(FI::TSLinkConstruct14), LCTOR(CM::Constructor2), LCTOR(WH::TSLinkConstruct2),
    LCTOR(CO::TSLinkConstruct),
};

// List constructors: those that return the list also clear the link offset; the two terminator
// setters leave the offset alone; the intptr_t ones return ~&terminator.
typedef StormLinkedListStrc * (*ListCtorFn)(StormLinkedListStrc *);
#define LIST_CTOR(f) [](StormLinkedListStrc * p) { return (StormLinkedListStrc *)f(p); }
const ListCtorFn kListCtors[] = {
    LIST_CTOR(CO::TSListConstruct), LIST_CTOR(EV::TSListConstructor), LIST_CTOR(ER::TSListConstruct),
    LIST_CTOR(FI::TSListConstruct3), LIST_CTOR(FI::TSListConstruct7), LIST_CTOR(CM::Constructor),
    LIST_CTOR(WH::TSListConstruct2),
};
typedef void (*ListInitFn)(StormLinkedListStrc *);
#define LIST_INIT(f) [](StormLinkedListStrc * p) { f(p); }
const ListInitFn kZeroingInits[] = {
    LIST_INIT(EV::InitTerminator2), LIST_INIT(FI::TSListConstruct), LIST_INIT(FI::TSListConstruct2),
    LIST_INIT(WH::TSListConstruct),
};
const ListInitFn kTerminatorInits[] = {
    LIST_INIT(CO::TSListInitTerminator), LIST_INIT(EV::InitTerminator), LIST_INIT(ER::TSListInitTerminator),
    LIST_INIT(FI::TSListInitTerminator), LIST_INIT(FI::TSListInitTerminator2), LIST_INIT(FI::TSListInitTerminator5),
    LIST_INIT(WH::TSListInitTerminator),
};
typedef intptr_t (*ListInitRetFn)(StormLinkedListStrc *);
const ListInitRetFn kTerminatorInitsRet[] = {
    [](StormLinkedListStrc * p) { return (intptr_t)FI::TSListInitTerminator3(p); },
    [](StormLinkedListStrc * p) { return (intptr_t)FI::TSListInitTerminator4(p); },
    [](StormLinkedListStrc * p) { return (intptr_t)CM::InitTerminator(p); },
};

// The destructors: unlink every item (without freeing it), then the terminator.
const ListInitFn kDestructors[] = {
    LIST_INIT(FI::CloseStream1), LIST_INIT(FI::CloseStream2), LIST_INIT(FI::CloseStream3), LIST_INIT(FI::CloseStream4),
    LIST_INIT(FI::CloseStream5), LIST_INIT(EV::LinkedListInsertHead), LIST_INIT(ER::TSListHandlerDestructor),
    LIST_INIT(WH::WndDetachAndClearChildren), LIST_INIT(CO::CompressFlushEncoderState),
};

// The node allocators: SMemAlloc(size + extra, flags | 8) with a cleared link, linked when the
// mode is non-zero.
typedef void * (*AllocFn)(StormLinkedListStrc *, int32_t, int32_t, uint32_t);
#define ALLOC(f) [](StormLinkedListStrc * l, int32_t m, int32_t n, uint32_t fl) { return (void *)f((int **)l, m, n, fl); }
const AllocFn kAllocs[] = {
    ALLOC(EV::LinkedListAllocNode), ALLOC(ER::SSystemListAllocNode), ALLOC(FI::AllocFileRecord1B),
    ALLOC(FI::AllocFileRecord2), ALLOC(FI::AllocFileRecord3), ALLOC(FI::AllocFileRecord4), ALLOC(FI::AllocFileRecord),
    ALLOC(WH::WndAllocRecord),
    [](StormLinkedListStrc * l, int32_t m, int32_t n, uint32_t fl) {
        return (void *)((TSList<CMDDEF, TSGetLink<CMDDEF>> *)l)->NewNode((uint32_t)m, (uint32_t)n, fl);
    },
};

// Unlink and free a node, returning the item that followed it.
typedef uintptr_t (*FreeNextFn)(StormLinkedListStrc *, StormLinkStrc *);
const FreeNextFn kFreeNexts[] = {
    [](StormLinkedListStrc * l, StormLinkStrc * p) { return (uintptr_t)EV::LinkedListUnlinkFreeAndGetCount(l, p); },
    [](StormLinkedListStrc * l, StormLinkStrc * p) { return (uintptr_t)ER::SSystemListRemoveAndFree(l, p); },
    [](StormLinkedListStrc * l, StormLinkStrc * p) { return (uintptr_t)WH::WndRemoveAndFreeRecord(l, (StormWndRecStrc *)p); },
    [](StormLinkedListStrc * l, StormLinkStrc * p) { return (uintptr_t)((TSList<CMDDEF, TSGetLink<CMDDEF>> *)l)->DeleteNode((CMDDEF *)p); },
};

}  // namespace storm2_lists

using namespace storm2_lists;

TEST_CASE("storm: every TSList::LinkNode copy links before or after the anchor and moves linked nodes") {
    int nIndex = 0;
    for (LinkFn pfn : kLinks) {
        CAPTURE(nIndex);
        StormLinkedListStrc list;
        Init(&list);
        Node n[4];
        Clear(n, 4);
        pfn(&list, &n[0], 2, nullptr);  // before the terminator: append
        pfn(&list, &n[1], 2, nullptr);
        CHECK(Order(&list) == V{1, 2});
        pfn(&list, &n[2], 1, nullptr);  // after the terminator: prepend
        CHECK(Order(&list) == V{3, 1, 2});
        pfn(&list, &n[3], 1, &n[0]);  // after node 1
        CHECK(Order(&list) == V{3, 1, 4, 2});
        pfn(&list, &n[1], 1, nullptr);  // a linked node is unlinked first
        CHECK(Order(&list) == V{2, 3, 1, 4});
        pfn(&list, &n[2], 0, &n[3]);  // before node 4
        CHECK(Order(&list) == V{2, 1, 3, 4});
        ++nIndex;
    }
}

TEST_CASE("storm: every TSLink::Unlink copy takes a node out and clears its link") {
    int nIndex = 0;
    for (UnlinkFn pfn : kUnlinks) {
        CAPTURE(nIndex);
        StormLinkedListStrc list;
        Init(&list);
        Node n[3];
        Clear(n, 3);
        for (Node & r : n) {
            FI::LinkNode((int **)&list, (int **)&r, 2, nullptr);
        }
        pfn(&n[1].link);
        CHECK(Order(&list) == V{1, 3});
        CHECK(Unlinked(n[1]));
        pfn(&n[1].link);  // an unlinked node is left alone
        CHECK(Order(&list) == V{1, 3});
        pfn(&n[2].link);
        CHECK(Order(&list) == V{1});
        pfn(&n[0].link);
        CHECK(Order(&list) == V{});
        CHECK(Unlinked(n[0]));
        ++nIndex;
    }
}

TEST_CASE("storm: every TSList::UnlinkNode copy unlinks a node, or the terminator of an empty list") {
    int nIndex = 0;
    for (UnlinkInFn pfn : kUnlinkIns) {
        CAPTURE(nIndex);
        StormLinkedListStrc list;
        Init(&list);
        Node n[2];
        Clear(n, 2);
        FI::LinkNode((int **)&list, (int **)&n[0], 2, nullptr);
        FI::LinkNode((int **)&list, (int **)&n[1], 2, nullptr);
        pfn(&list, &n[0].link);
        CHECK(Order(&list) == V{2});
        CHECK(Unlinked(n[0]));
        pfn(&list, &n[1].link);
        CHECK(Order(&list) == V{});
        // A null node names the terminator: unlinking it from itself clears it, as the
        // destructors do last.
        pfn(&list, nullptr);
        CHECK(list.head.pPrevLink == nullptr);
        CHECK(list.head.pNext == 0);
        ++nIndex;
    }
}

TEST_CASE("storm: every next-link, next and raw-next copy walks a two-item list") {
    StormLinkedListStrc list;
    Init(&list);
    Node n[2];
    Clear(n, 2);
    FI::LinkNode((int **)&list, (int **)&n[0], 2, nullptr);
    FI::LinkNode((int **)&list, (int **)&n[1], 2, nullptr);
    const uintptr_t nTerm = (uintptr_t)&list.head;
    int nIndex = 0;
    for (NextLinkFn pfn : kNextLinks) {
        CAPTURE(nIndex);
        CHECK(pfn(&n[0].link, 0) == (uintptr_t)&n[1]);
        CHECK(pfn(&n[0].link, 4) == (uintptr_t)&n[1] + 4);
        // A negative offset is derived from the previous link: here 0.
        CHECK(pfn(&n[0].link, -1) == (uintptr_t)&n[1]);
        CHECK(pfn(&n[1].link, 0) == nTerm);
        ++nIndex;
    }
    for (NextFn pfn : kNexts) {
        CAPTURE(nIndex);
        CHECK(pfn(&list, nullptr) == (uintptr_t)&n[0]);
        CHECK(pfn(&list, &n[0].link) == (uintptr_t)&n[1]);
        CHECK(pfn(&list, &n[1].link) == 0u);
        ++nIndex;
    }
    for (NextFn pfn : kRawNexts) {
        CAPTURE(nIndex);
        CHECK(pfn(&list, nullptr) == (uintptr_t)&n[0]);
        CHECK(pfn(&list, &n[1].link) == ~nTerm);
        ++nIndex;
    }
    for (LinkNextFn pfn : kLinkNexts) {
        CAPTURE(nIndex);
        CHECK(pfn(&n[0].link) == (uintptr_t)&n[1]);
        CHECK(pfn(&n[1].link) == 0u);
        CHECK(pfn(&list.head) == (uintptr_t)&n[0]);
        ++nIndex;
    }
    for (LinkNextFn pfn : kLinkRawNexts) {
        CAPTURE(nIndex);
        CHECK(pfn(&n[1].link) == ~nTerm);
        ++nIndex;
    }
    CHECK(((TSList<CMDDEF, TSGetLink<CMDDEF>> *)&list)->Link(nullptr) == (TSLink<CMDDEF> *)&list.head);
    CHECK(((TSList<CMDDEF, TSGetLink<CMDDEF>> *)&list)->Link((CMDDEF *)&n[1]) == (TSLink<CMDDEF> *)&n[1]);
}

// 64-bit divergence: the TSListIsEmpty copies test the sign of (int)head.pNext, the low 32 bits
// of a pointer (an item) or of its complement (the empty terminator). On i686 user addresses are
// below 0x80000000, so an item is positive and the terminator negative; on a 64-bit build the
// answer flips for a list whose address has bit 31 set, which depends on where the stack lies.
TEST_CASE("storm: every TSListIsEmpty copy follows the first item" * doctest::may_fail()) {
    StormLinkedListStrc list;
    Init(&list);
    Node n[2];
    Clear(n, 2);
    FI::LinkNode((int **)&list, (int **)&n[0], 2, nullptr);
    FI::LinkNode((int **)&list, (int **)&n[1], 2, nullptr);
    CHECK(FI::TSListIsEmpty(&list) == 0);
    StormLinkedListStrc empty;
    Init(&empty);
    CHECK(FI::TSListIsEmpty(&empty) == 1);
    CHECK(FI::TSListIsEmpty2(&empty) == 1);
    CHECK(WH::TSListIsEmpty(&empty) == 1);
    CHECK(WH::TSListIsEmpty(&list) == 0);
}

TEST_CASE("storm: every link and list constructor builds the empty state") {
    int nIndex = 0;
    for (LinkCtorFn pfn : kLinkCtors) {
        CAPTURE(nIndex);
        Node n;
        memset(&n, 0x5a, sizeof(n));
        CHECK(pfn(&n.link) == &n.link);
        CHECK(Unlinked(n));
        ++nIndex;
    }
    // Empty: the terminator's prev is itself and its next is ~itself.
    for (ListCtorFn pfn : kListCtors) {
        CAPTURE(nIndex);
        StormLinkedListStrc list;
        memset(&list, 0x5a, sizeof(list));
        CHECK(pfn(&list) == &list);
        CHECK(list.nLinkOffset == 0);
        CHECK(Order(&list) == V{});
        ++nIndex;
    }
    for (ListInitFn pfn : kZeroingInits) {
        CAPTURE(nIndex);
        StormLinkedListStrc list;
        memset(&list, 0x5a, sizeof(list));
        pfn(&list);
        CHECK(list.nLinkOffset == 0);
        CHECK(Order(&list) == V{});
        ++nIndex;
    }
    for (ListInitFn pfn : kTerminatorInits) {
        CAPTURE(nIndex);
        StormLinkedListStrc list;
        memset(&list, 0x5a, sizeof(list));
        list.nLinkOffset = 12;
        pfn(&list);
        CHECK(list.nLinkOffset == 12);
        CHECK(Order(&list) == V{});
        ++nIndex;
    }
    for (ListInitRetFn pfn : kTerminatorInitsRet) {
        CAPTURE(nIndex);
        StormLinkedListStrc list;
        memset(&list, 0x5a, sizeof(list));
        CHECK(pfn(&list) == ~(intptr_t)&list.head);
        CHECK(Order(&list) == V{});
        ++nIndex;
    }
}

TEST_CASE("storm: every list destructor unlinks all items and then the terminator") {
    int nIndex = 0;
    for (ListInitFn pfn : kDestructors) {
        CAPTURE(nIndex);
        StormLinkedListStrc list;
        Init(&list);
        Node n[3];
        Clear(n, 3);
        for (Node & r : n) {
            FI::LinkNode((int **)&list, (int **)&r, 2, nullptr);
        }
        pfn(&list);
        CHECK(Unlinked(n[0]));
        CHECK(Unlinked(n[1]));
        CHECK(Unlinked(n[2]));
        CHECK(list.head.pPrevLink == nullptr);
        CHECK(list.head.pNext == 0);
        ++nIndex;
    }
}

TEST_CASE("storm: every node allocator returns a cleared link and links it by mode") {
    int nIndex = 0;
    for (AllocFn pfn : kAllocs) {
        CAPTURE(nIndex);
        StormLinkedListStrc list;
        Init(&list);
        Node * a = (Node *)pfn(&list, 0, 8, 0);  // mode 0: not linked
        REQUIRE(a != nullptr);
        CHECK(Unlinked(*a));
        CHECK(Order(&list) == V{});
        Node * b = (Node *)pfn(&list, 2, 8, 0);  // appended
        Node * c = (Node *)pfn(&list, 1, 8, 0);  // prepended
        REQUIRE(b != nullptr);
        REQUIRE(c != nullptr);
        // Flag 8 zero-fills, so the word after the link is 0 in every record type.
        CHECK(b->nValue == 0);
        b->nValue = 2;
        c->nValue = 3;
        CHECK(Order(&list) == V{3, 2});
        // Unlink and free through each module's own deleters.
        CHECK((Node *)EV::LinkedListUnlinkAndFree(&c->link, 1) == c);
        CHECK(Order(&list) == V{2});
        ER::SSystemListFreeNode(&b->link, 1);
        CHECK(Order(&list) == V{});
        WH::WndUnlinkAndFreeRecord((StormWndRecStrc *)a, 1);
        ++nIndex;
    }
    // FILEREC records also start with no file: hFile is INVALID_HANDLE_VALUE (AllocFileRecord).
    StormLinkedListStrc list;
    Init(&list);
    D2MPQFileStrc * pRec = FI::AllocFileRecord((int **)&list, 0, 0, 0);
    REQUIRE(pRec != nullptr);
    CHECK(pRec->hFile == (HANDLE)-1);
    CHECK(pRec->pArchive == nullptr);
    CHECK(pRec->szFilePath == nullptr);
    EV::LinkedListUnlinkAndFree((StormLinkStrc *)pRec, 1);
}

TEST_CASE("storm: every delete-node copy frees a node and returns the next item") {
    int nIndex = 0;
    for (FreeNextFn pfn : kFreeNexts) {
        CAPTURE(nIndex);
        StormLinkedListStrc list;
        Init(&list);
        Node * n[3];
        for (int i = 0; i < 3; ++i) {
            n[i] = (Node *)ER::SSystemListAllocNode((int **)&list, 2, 8, 0);
            REQUIRE(n[i] != nullptr);
            n[i]->nValue = i + 1;
        }
        CHECK(pfn(&list, &n[1]->link) == (uintptr_t)n[2]);
        CHECK(Order(&list) == V{1, 3});
        CHECK(pfn(&list, &n[2]->link) == 0u);  // the last node has no next
        CHECK(pfn(&list, &n[0]->link) == 0u);
        CHECK(Order(&list) == V{});
        ++nIndex;
    }
    // TSListHandlerClear frees every node and keeps the empty list; TSList<CMDDEF>::Clear too.
    StormLinkedListStrc list;
    Init(&list);
    for (int i = 0; i < 3; ++i) {
        REQUIRE(ER::SSystemListAllocNode((int **)&list, 2, 8, 0) != nullptr);
    }
    ER::TSListHandlerClear(&list);
    CHECK(Order(&list) == V{});
    for (int i = 0; i < 2; ++i) {
        REQUIRE(((TSList<CMDDEF, TSGetLink<CMDDEF>> *)&list)->NewNode(1, 0, 0) != nullptr);
    }
    CHECK(Order(&list).size() == 2u);
    ((TSList<CMDDEF, TSGetLink<CMDDEF>> *)&list)->Clear();
    CHECK(Order(&list) == V{});
}
