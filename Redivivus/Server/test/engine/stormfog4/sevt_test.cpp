// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's event dispatcher (SEVT.CPP) past the basic register/dispatch cases: unregistering by key
// with and without a handler, a break request for data no dispatch is running with (dropped after
// the next dispatch), SEvtDestroy and the static set-up and tear-down, and SEVT's own small list
// helpers (the int-slot head readers, the dword link constructors, the node allocator and the
// relink). The server registers no events, so each case owns all SEvt state it leaves. No tables.
#include "Source/Storm/Source/SEVT.h"
#include "Source/Storm/Source/SEVT.data.h"
#include "Source/Storm/Source/SComp.h"  // StormLinkedListStrc
#include "Source/Storm/Source/SMem.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace stormfog4 {

namespace E = Storm::Source::SEVT;

const uint32_t kEvent = 0x7e570f40;
const uintptr_t kSub = 0x44;

int gnCallsA, gnCallsB;
void * gpLastData;
void __stdcall HandlerA(void * pData) {
    gnCallsA++;
    gpLastData = pData;
}
void __stdcall HandlerB(void * pData) {
    gnCallsB++;
    gpLastData = pData;
}
void ResetCalls() {
    gnCallsA = gnCallsB = 0;
    gpLastData = nullptr;
}

struct Node {
    StormLinkStrc link;
    int nValue;
};

}  // namespace stormfog4

using namespace stormfog4;

TEST_CASE("storm: SEvtUnregisterHandler removes one handler or every handler of a key") {
    ResetCalls();
    REQUIRE(E::SEvtRegisterHandler(kEvent, kSub, 3, 0, HandlerA));
    REQUIRE(E::SEvtRegisterHandler(kEvent, kSub, 3, 0, HandlerB));
    REQUIRE(E::SEvtRegisterHandler(kEvent, kSub, 4, 0, HandlerB));
    // A handler not registered for the key, a key with nothing, an event with nothing.
    CHECK(!E::SEvtUnregisterHandler(kEvent, kSub, 4, HandlerA));
    CHECK(!E::SEvtUnregisterHandler(kEvent, kSub, 5, nullptr));
    CHECK(!E::SEvtUnregisterHandler(kEvent + 1, kSub, 3, nullptr));
    // A null handler removes every handler of the key (the pfnHandler test at 00426617).
    CHECK(E::SEvtUnregisterHandler(kEvent, kSub, 3, nullptr));
    CHECK(!E::SEvtDispatch(kEvent, kSub, 3, nullptr));
    CHECK(gnCallsA + gnCallsB == 0);
    int n = 0;
    CHECK(E::SEvtDispatch(kEvent, kSub, 4, &n));
    CHECK(gnCallsB == 1);
    CHECK(gpLastData == &n);
    CHECK(E::SEvtUnregisterType(kEvent, kSub));
    CHECK(!E::SEvtUnregisterType(kEvent, kSub));
    CHECK(!E::SEvtPopState(kEvent, kSub));
}

TEST_CASE("storm: a break request for data that is not being dispatched is dropped after the next dispatch") {
    ResetCalls();
    int nOther = 0, nMine = 0;
    REQUIRE(E::SEvtRegisterHandler(kEvent, kSub, 7, 0, HandlerA));
    // Queued outside any dispatch, for nOther.
    CHECK(E::SEvtBreakHandlerChain(&nOther) == 1);
    CHECK(gpSevtBreakCmdListHead.head.pNext > 0);
    // A dispatch with other data is not stopped; afterwards the queue is cleared of nMine only, so
    // the request for nOther stays.
    CHECK(E::SEvtDispatch(kEvent, kSub, 7, &nMine));
    CHECK(gnCallsA == 1);
    CHECK(gpSevtBreakCmdListHead.head.pNext > 0);
    // A dispatch with nOther meets the request before its first handler: nothing runs, and the
    // request is used up.
    ResetCalls();
    CHECK(!E::SEvtDispatch(kEvent, kSub, 7, &nOther));
    CHECK(gnCallsA == 0);
    CHECK(gpSevtBreakCmdListHead.head.pNext <= 0);
    // Two requests for the same data: the dispatch takes one before it starts and the clean-up
    // after it drops the other.
    CHECK(E::SEvtBreakHandlerChain(&nMine) == 1);
    CHECK(E::SEvtBreakHandlerChain(&nOther) == 1);
    CHECK(E::SEvtBreakHandlerChain(&nOther) == 1);
    CHECK(!E::SEvtDispatch(kEvent, kSub, 7, &nOther));
    CHECK(gpSevtBreakCmdListHead.head.pNext > 0);
    CHECK(!E::SEvtDispatch(kEvent, kSub, 7, &nMine));
    CHECK(gpSevtBreakCmdListHead.head.pNext <= 0);
    CHECK(E::SEvtUnregisterType(kEvent, kSub));
}

TEST_CASE("storm: SEvtDestroy removes every event and the static set-up starts again") {
    ResetCalls();
    REQUIRE(E::SEvtRegisterHandler(kEvent, kSub, 1, 0, HandlerA));
    REQUIRE(E::SEvtRegisterHandler(kEvent + 2, kSub, 1, 0, HandlerB));
    REQUIRE(E::SEvtPushState(kEvent, kSub));
    CHECK(E::SEvtDestroy() == 1);
    CHECK(!E::SEvtDispatch(kEvent, kSub, 1, nullptr));
    CHECK(!E::SEvtDispatch(kEvent + 2, kSub, 1, nullptr));
    CHECK(gnCallsA + gnCallsB == 0);
    // Destroying an empty registry is fine, and registering afterwards builds it again.
    CHECK(E::SEvtDestroy() == 1);
    REQUIRE(E::SEvtRegisterHandler(kEvent, kSub, 1, 0, HandlerA));
    CHECK(E::SEvtDispatch(kEvent, kSub, 1, nullptr));
    CHECK(gnCallsA == 1);
    CHECK(E::SEvtUnregisterType(kEvent, kSub));

    // The break list's tear-down unlinks its head; set up again it is empty and usable.
    E::StaticFiniGSevtBreakCmdList();
    CHECK(gpSevtBreakCmdListHead.head.pPrevLink == nullptr);
    CHECK(gpSevtBreakCmdListHead.head.pNext == 0);
    gpSevtBreakCmdListHead.head.pPrevLink = &gpSevtBreakCmdListHead.head;
    E::StaticInitGSevtBreakCmdList();
    CHECK(gpSevtBreakCmdListHead.head.pNext == ~(intptr_t)&gpSevtBreakCmdListHead.head);
    // The lock, deleted and made again, still guards a dispatch.
    E::StaticFiniSEvtCriticalSection();
    E::StaticInitSEvtCriticalSection();
    int n = 0;
    CHECK(E::SEvtBreakHandlerChain(&n) == 1);
    CHECK(!E::SEvtDispatch(kEvent, kSub, 1, &n));
    CHECK(gpSevtBreakCmdListHead.head.pNext <= 0);
}

TEST_CASE("storm: SEVT's head readers, dword constructors and power of two") {
    // The int-slot readers return the third dword when it is positive, else 0 (mov eax,[ecx+8]).
    typedef uint32_t(__fastcall * HeadFn)(int *);
    const HeadFn aHeads[] = {E::LinkedListGetCount, E::LinkedListGetCount2, E::TSListHead, E::TSListHead2,
                             E::TSListHead3, E::TSListHead4, E::LinkedListGetCount3, E::LinkedListGetCount4,
                             E::LinkedListGetCount5, E::LinkedListGetCount6, E::LinkedListGetCount7, E::GetHead,
                             E::LinkedListGetCount8, E::LinkedListGetCount9, E::GetHead2, E::LinkedListGetCount10,
                             E::LinkedListGetCount11};
    for (HeadFn pfn : aHeads) {
        int aPositive[3] = {9, 9, 0x1234};
        int aEnd[3] = {9, 9, -5};
        int aZero[3] = {9, 9, 0};
        CHECK(pfn(aPositive) == 0x1234u);
        CHECK(pfn(aEnd) == 0u);
        CHECK(pfn(aZero) == 0u);
    }
    // The second dword is the link offset.
    int aList[3] = {0, 12, 0};
    CHECK(E::LinkedListGetNextOffset(aList) == 12u);

    typedef uint32_t *(__fastcall * DwordCtorFn)(uint32_t *);
    const DwordCtorFn aCtors[] = {E::TSLinkConstruct, E::TSLinkConstruct2, E::TSLinkConstructor2, E::InitLink,
                                  E::Constructor};
    for (DwordCtorFn pfn : aCtors) {
        uint32_t a[3] = {1, 2, 3};
        CHECK(pfn(a) == a);
        CHECK(a[0] == 0u);
        CHECK(a[1] == 0u);
        CHECK(a[2] == 3u);
    }

    // The smallest power of two above 2n + 2 (the loop at 00426290).
    CHECK(E::NextPowerOf2(0) == 4u);
    CHECK(E::NextPowerOf2(1) == 8u);
    CHECK(E::NextPowerOf2(3) == 16u);
    CHECK(E::NextPowerOf2(6) == 16u);
    CHECK(E::NextPowerOf2(7) == 32u);

    // The iterator start: a node is itself, null is the list's link (this + 4).
    CHECK(E::LinkedListGetNextOrHead(0x100, 0x500) == 0x500);
    CHECK(E::LinkedListGetNextOrHead(0x100, 0) == 0x104);
}

TEST_CASE("storm: SEVT's link helpers build, walk, relink and free nodes") {
    StormLinkedListStrc tList;
    memset(&tList, 0, sizeof(tList));
    CHECK(E::TSListConstructor(&tList) == &tList);
    CHECK(tList.head.pNext == ~(intptr_t)&tList.head);
    E::InitTerminator(&tList);
    CHECK(tList.head.pPrevLink == &tList.head);
    E::InitTerminator2(&tList);
    CHECK(tList.nLinkOffset == 0);

    // Nodes linked with mode 1 go after the anchor, others before it (LinkedListLinkNode, the
    // switch at 00426b3f); a null anchor is the list's terminator.
    Node a, b, c;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    memset(&c, 0, sizeof(c));
    E::LinkedListLinkNode((int **)&tList, (int **)&a, 2, nullptr);
    E::LinkedListLinkNode((int **)&tList, (int **)&b, 2, nullptr);
    E::LinkedListLinkNode((int **)&tList, (int **)&c, 1, nullptr);
    // c first (after the terminator), then a, then b.
    CHECK(tList.head.pNext == (intptr_t)&c);
    CHECK(c.link.pNext == (intptr_t)&a);
    CHECK(a.link.pNext == (intptr_t)&b);
    CHECK(b.link.pNext == ~(intptr_t)&tList.head);
    CHECK((intptr_t)E::LinkGetNext(&c.link) == (intptr_t)&a);
    CHECK(E::LinkGetNext(&b.link) == nullptr);
    CHECK(E::LinkedListGetCountMasked(&tList, nullptr) == (uintptr_t)&c);
    CHECK(E::LinkedListGetCountMasked(&tList, &b.link) == 0u);
    CHECK(E::LinkedListGetValueAtIndex(&tList, nullptr) == (intptr_t)&c);
    CHECK(E::LinkedListGetValueAtIndex(&tList, &a.link) == (intptr_t)&b);
    // At the end mark the node-offset helper gives back the terminator (the ~ of the mark).
    CHECK(E::LinkedListGetNodeOffset(&b.link, 0x10) == ~(uintptr_t)b.link.pNext);
    // Relinking a linked node moves it: a goes to the front.
    E::LinkedListLinkNode((int **)&tList, (int **)&a, 1, nullptr);
    CHECK(tList.head.pNext == (intptr_t)&a);
    CHECK(a.link.pNext == (intptr_t)&c);
    CHECK(c.link.pNext == (intptr_t)&b);
    // Unlinked with the "get head" helper (it unlinks the given link) and the unlink-and-free copy.
    E::LinkedListGetHead(&tList, &c.link);
    CHECK(a.link.pNext == (intptr_t)&b);
    CHECK(c.link.pPrevLink == nullptr);
    CHECK(E::LinkedListUnlinkAndFree(&a.link, 0) == (int *)&a);
    CHECK(tList.head.pNext == (intptr_t)&b);
    E::LinkedListUnlinkSelf9(&b.link);
    CHECK(tList.head.pNext == ~(intptr_t)&tList.head);

    // The node allocator: a zeroed node of data + 12 bytes, linked when a mode is given.
    int ** pNode = E::LinkedListAllocNode((int **)&tList, 2, 4, 0);
    REQUIRE(pNode != nullptr);
    CHECK(tList.head.pNext == (intptr_t)pNode);
    CHECK(((StormLinkStrc *)pNode)->pPrevLink == &tList.head);
    int ** pLoose = E::LinkedListAllocNode((int **)&tList, 0, 4, 0);
    REQUIRE(pLoose != nullptr);
    CHECK(((StormLinkStrc *)pLoose)->pPrevLink == nullptr);
    CHECK(((StormLinkStrc *)pLoose)->pNext == 0);
    E::LinkedListUnlinkAndFree((StormLinkStrc *)pLoose, 1);
    // Unlink-free-and-next: frees the node and gives the one after it (none here).
    CHECK(E::LinkedListUnlinkFreeAndGetCount(&tList, (StormLinkStrc *)pNode) == nullptr);
    CHECK(tList.head.pNext == ~(intptr_t)&tList.head);

    // The list clear unlinks the head too.
    Node d;
    memset(&d, 0, sizeof(d));
    E::LinkedListLinkNode((int **)&tList, (int **)&d, 2, nullptr);
    E::LinkedListInsertHead(&tList);
    CHECK(tList.head.pPrevLink == nullptr);
    CHECK(d.link.pPrevLink == nullptr);

    StormLinkStrc tLink;
    memset(&tLink, 0xcd, sizeof(tLink));
    CHECK(E::TSLinkConstructor3(&tLink) == &tLink);
    CHECK(tLink.pNext == 0);
}
