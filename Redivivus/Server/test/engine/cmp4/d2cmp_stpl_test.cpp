// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2CMP's instantiations of Storm's list templates for CELLIST (cases of redivivus_engine_test,
// engine_test.h): TSExplicitList, TSGrowableArray, TSHashTable/TSHashTableReuse and the export
// tables, plus the out-of-line COMDAT copies the two stpl_CELLIST units keep. Everything runs on
// containers of the test's own, so gCelCmpCacheHandler is never touched.
//
// The expected values follow from Storm's intrusive list model (STORM.H, Storm.h's StormLinkStrc):
// a link is {previous link, next element}; the last link's next is the complement of the list
// terminator's address, so a positive next is an element and a non-positive one is the end. A
// list's terminator links to itself when the list is empty.
#include "Source/D2CMP/Src/CelCmp/CELLIST.h"
#include "Source/Storm/H/stpl.h"
#include "Source/Storm/Storm.h"
#include "Source/Storm/Source/SMem.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <vector>

// The free COMDAT copies in Source/D2CMP/Src/stpl_CELLIST.cpp and Src/CelCmp/stpl_CELLIST.cpp that
// no header declares.
uint32_t * __fastcall InitLink(uint32_t * pData);
uint32_t * __fastcall InitLink2(uint32_t * pData);
uint32_t * __fastcall InitLink3(uint32_t * pData);
StormLinkedListStrc * __fastcall InitList2(StormLinkedListStrc * pList);
StormLinkedListStrc * __fastcall InitList3(StormLinkedListStrc * pList);
intptr_t __fastcall InitTerminator3(StormLinkedListStrc * pList);
intptr_t __fastcall InitTerminator4(StormLinkedListStrc * pList);
intptr_t __fastcall InitTerminator5(StormLinkedListStrc * pList);
uint8_t * __fastcall ApplyLinkOffset(uint8_t * pBase, intptr_t nOffset);
uint8_t * __fastcall ApplyLinkOffset2(uint8_t * pBase, intptr_t nOffset);
int Unknown8();
uint32_t * __fastcall Unknown9(uint32_t * param_1);
::CELLIST * __fastcall GameNext2(TSLink<::CELLIST> * pLink);
TSGrowableArray<TSExplicitList<::CELLIST, -572662307>> * __fastcall InitArray(TSGrowableArray<TSExplicitList<::CELLIST, -572662307>> * pArray);
TSGrowableArray<::CELLIST> * __fastcall InitArray2(TSGrowableArray<::CELLIST> * pArray);
void __fastcall UnlinkAndDestroy(TSHashObjectChunk<::CELLIST, HASHKEY_NONE> * pChunk);
TSHashObjectChunk<::CELLIST, HASHKEY_NONE> * __fastcall Unknown10(TSHashObjectChunk<::CELLIST, HASHKEY_NONE> * pChunk);

namespace cmp4_stpl {

using List = TSExplicitList<CELLIST, -572662307>;
using Chunk = TSHashObjectChunk<CELLIST, HASHKEY_NONE>;
using ChunkList = TSExplicitList<Chunk, 16>;
using ListArray = TSGrowableArray<List>;
using CelArray = TSGrowableArray<CELLIST>;
using Export = TSExportTableSync<CELLIST, HCELLIST__ *, HLOCKEDCELLIST__ *, CCritSect, 0>;

const int kSlot = (int)offsetof(CELLIST, m_linktoslot);
const int kFull = (int)offsetof(CELLIST, m_linktofull);

TSLink<CELLIST> * LinkAt(CELLIST * p, int nOffset) {
    return (TSLink<CELLIST> *)((char *)p + nOffset);
}

// The end marker a list's last link carries: the complement of its terminator's address.
intptr_t EndOf(TSLink<CELLIST> * pTerminator) {
    return (intptr_t) ~(uintptr_t)pTerminator;
}

// The list's elements, head to tail, through Next.
std::vector<CELLIST *> WalkList(List * pList) {
    std::vector<CELLIST *> v;
    for (CELLIST * p = pList->Next(nullptr); p; p = pList->Next(p)) {
        v.push_back(p);
        if (v.size() > 64) {
            break;
        }
    }
    return v;
}

// The chunk after p (the head for null), or null at the end; ChunkList has no out-of-line Next.
Chunk * ChunkNext(ChunkList * pList, Chunk * p) {
    TSLink<Chunk> * pLink = p ? (TSLink<Chunk> *)((char *)p + pList->m_linkoffset) : &pList->m_terminator;
    return pLink->m_next > 0 ? (Chunk *)pLink->m_next : nullptr;
}

bool IsEmpty(List * pList) {
    return pList->m_terminator.m_prevlink == &pList->m_terminator &&
           pList->m_terminator.m_next == EndOf(&pList->m_terminator);
}

bool Unlinked(TSLink<CELLIST> * pLink) {
    return pLink->m_prevlink == nullptr && pLink->m_next == 0;
}

// A zeroed CELLIST block the test owns, constructed the way NewNode builds one.
CELLIST * Alloc() {
    CELLIST * p = (CELLIST *)Storm::Source::SMem::SMemAlloc(sizeof(CELLIST), __FILE__, __LINE__, 8);
    p->Constructor();
    return p;
}

void Free(CELLIST * p) {
    Storm::Source::SMem::SMemFree(p, __FILE__, __LINE__, 0);
}

}  // namespace cmp4_stpl

using namespace cmp4_stpl;

TEST_CASE("d2cmp: TSExplicitList<CELLIST> links, moves, unlinks and frees nodes in order") {
    List l;
    l.Constructor();
    // Constructor links at the template offset, -572662307 (0xdddddddd, the unset marker).
    CHECK(l.m_linkoffset == -572662307);
    l.ChangeLinkOffset(kSlot);
    CHECK(l.m_linkoffset == kSlot);
    CHECK(IsEmpty(&l));
    CHECK(l.Link(nullptr) == &l.m_terminator);
    CHECK(Link2(&l, nullptr) == &l.m_terminator);

    // nLocation 2 links at the tail (the default branch of LinkNode: before the terminator),
    // nLocation 1 at the head (after the terminator).
    CELLIST * a = l.NewNode(2, 0, 0);
    CELLIST * b = l.NewNode(2, 0, 0);
    CELLIST * c = l.NewNode(2, 0, 0);
    CELLIST * d = l.NewNode(1, 0, 0);
    REQUIRE(a);
    REQUIRE(b);
    REQUIRE(c);
    REQUIRE(d);
    // NewNode builds the node like CELLIST's constructor: an empty frame list at offset 0.
    CHECK(a->m_frames.m_linkoffset == 0);
    CHECK(Unlinked(LinkAt(a, kFull)));
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{d, a, b, c}));
    CHECK(l.Link(a) == LinkAt(a, kSlot));
    CHECK(Link2(&l, b) == LinkAt(b, kSlot));
    // The last node's next is the end marker; RawNext returns it as is, Next as null.
    CHECK((intptr_t)l.RawNext(c) == EndOf(&l.m_terminator));
    CHECK(l.Next(c) == nullptr);
    CHECK(l.RawNext(nullptr) == d);
    CHECK(GameNext2(LinkAt(a, kSlot)) == b);
    CHECK(GameNext2(LinkAt(c, kSlot)) == nullptr);
    CHECK(l.m_terminator.m_prevlink == LinkAt(c, kSlot));

    // nLinkType 1 moves a node after pExisting, any other type before it.
    l.LinkNode(a, 1, c);
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{d, b, c, a}));
    CHECK(l.m_terminator.m_prevlink == LinkAt(a, kSlot));
    l.LinkNode(a, 2, b);
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{d, a, b, c}));
    l.LinkNode(d, 2, nullptr);
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{a, b, c, d}));

    // UnlinkNode and its orphan copy take one node out and leave its link cleared; unlinking an
    // unlinked node changes nothing.
    l.UnlinkNode(b);
    CHECK(Unlinked(LinkAt(b, kSlot)));
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{a, c, d}));
    UnlinkNode2(&l, d);
    CHECK(Unlinked(LinkAt(d, kSlot)));
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{a, c}));
    l.UnlinkNode(b);
    UnlinkNode2(&l, d);
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{a, c}));
    CHECK(l.m_terminator.m_prevlink == LinkAt(c, kSlot));

    // The static unlink copies work on the raw StormLinkStrc of a node.
    l.LinkNode(b, 2, nullptr);
    l.LinkNode(d, 2, nullptr);
    List::LinkedListUnlinkSelf2((StormLinkStrc *)LinkAt(a, kSlot));
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{c, b, d}));
    List::LinkedListUnlinkSelf3((StormLinkStrc *)LinkAt(d, kSlot));
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{c, b}));
    TSLink<CELLIST>::LinkedListUnlinkSelf2((StormLinkStrc *)LinkAt(c, kSlot));
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{b}));
    CHECK(Unlinked(LinkAt(a, kSlot)));
    CHECK(Unlinked(LinkAt(c, kSlot)));
    CHECK(Unlinked(LinkAt(d, kSlot)));
    // An unlinked StormLinkStrc is left alone.
    List::LinkedListUnlinkSelf2((StormLinkStrc *)LinkAt(a, kSlot));
    List::LinkedListUnlinkSelf3((StormLinkStrc *)LinkAt(a, kSlot));
    TSLink<CELLIST>::LinkedListUnlinkSelf2((StormLinkStrc *)LinkAt(a, kSlot));
    CHECK(Unlinked(LinkAt(a, kSlot)));

    // DeleteNode destroys the node (CELLIST's destructor unlinks both links) and returns the node
    // that followed it.
    l.LinkNode(a, 2, nullptr);
    l.LinkNode(c, 2, nullptr);
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{b, a, c}));
    CHECK(l.DeleteNode(b) == a);
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{a, c}));
    CHECK(l.DeleteNode(c) == nullptr);
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{a}));

    // UnlinkAll empties the list but keeps the nodes; Clear frees whatever is still linked.
    l.LinkNode(d, 1, nullptr);
    l.UnlinkAll();
    CHECK(IsEmpty(&l));
    CHECK(Unlinked(LinkAt(a, kSlot)));
    CHECK(Unlinked(LinkAt(d, kSlot)));
    l.LinkNode(a, 2, nullptr);
    l.LinkNode(d, 2, nullptr);
    l.Clear();
    CHECK(IsEmpty(&l));
    l.Clear();
    CHECK(IsEmpty(&l));
}

TEST_CASE("d2cmp: TSExplicitList<CELLIST> resets, assigns and tears down its terminator") {
    List l;
    l.Constructor();
    l.SetLinkOffset(kFull);
    CELLIST * a = Alloc();
    CELLIST * b = Alloc();
    l.LinkNode(a, 2, nullptr);
    l.LinkNode(b, 2, nullptr);

    // Assign takes the source's link offset and resets this list to empty, without touching
    // the nodes it held.
    List src;
    src.Constructor();
    src.SetLinkOffset(kSlot);
    List dst;
    dst.Constructor();
    dst.SetLinkOffset(kFull);
    dst.Assign(&src);
    CHECK(dst.m_linkoffset == kSlot);
    CHECK(IsEmpty(&dst));
    // SetLinkOffset2 is the same reset with an explicit offset.
    SetLinkOffset2(&dst, 0x24);
    CHECK(dst.m_linkoffset == 0x24);
    CHECK(IsEmpty(&dst));
    // ConstructInPlace: an empty list at the template offset 0xdddddddd.
    dst.ConstructInPlace();
    CHECK(dst.m_linkoffset == -0x22222223);
    CHECK(IsEmpty(&dst));

    // The destructor copies unlink every node and then unlink the terminator itself.
    CHECK(WalkList(&l) == (std::vector<CELLIST *>{a, b}));
    Destructor2(&l);
    CHECK(Unlinked(&l.m_terminator));
    CHECK(Unlinked(LinkAt(a, kFull)));
    CHECK(Unlinked(LinkAt(b, kFull)));
    l.SetLinkOffset(kFull);
    l.LinkNode(a, 2, nullptr);
    Destructor3(&l);
    CHECK(Unlinked(&l.m_terminator));
    CHECK(Unlinked(LinkAt(a, kFull)));
    // A terminator that is already unlinked: nothing to undo.
    Destructor2(&l);
    Destructor3(&l);
    CHECK(Unlinked(&l.m_terminator));
    l.SetLinkOffset(kFull);
    l.LinkNode(b, 2, nullptr);
    CHECK(l.ScalarDeletingDestructor(0) == &l);
    CHECK(Unlinked(&l.m_terminator));
    CHECK(Unlinked(LinkAt(b, kFull)));

    // A heap list with flag 1 is freed by the scalar deleting destructor.
    List * pHeap = (List *)Storm::Source::SMem::SMemAlloc(sizeof(List), __FILE__, __LINE__, 0);
    pHeap->Constructor();
    pHeap->SetLinkOffset(kFull);
    pHeap->LinkNode(a, 2, nullptr);
    CHECK(pHeap->ScalarDeletingDestructor(1) == pHeap);
    CHECK(Unlinked(LinkAt(a, kFull)));

    // CELLIST's destructor copy unlinks both of the node's links.
    List s;
    s.Constructor();
    s.SetLinkOffset(kSlot);
    List f;
    f.Constructor();
    f.SetLinkOffset(kFull);
    s.LinkNode(a, 2, nullptr);
    f.LinkNode(a, 2, nullptr);
    s.LinkNode(b, 2, nullptr);
    Destructor2(a);
    CHECK(Unlinked(LinkAt(a, kSlot)));
    CHECK(Unlinked(LinkAt(a, kFull)));
    CHECK(WalkList(&s) == (std::vector<CELLIST *>{b}));
    CHECK(IsEmpty(&f));
    // TSHashObject's destructor with only the slot link set.
    a->TSHashObject<CELLIST, HASHKEY_NONE>::Destructor();
    b->TSHashObject<CELLIST, HASHKEY_NONE>::Destructor();
    CHECK(IsEmpty(&s));
    CHECK(Unlinked(LinkAt(b, kSlot)));
    Free(a);
    Free(b);
}

TEST_CASE("d2cmp: the CELLIST link helpers follow the next element or the end marker") {
    List l;
    l.Constructor();
    l.SetLinkOffset(kSlot);
    CELLIST * a = Alloc();
    CELLIST * b = Alloc();
    l.LinkNode(a, 2, nullptr);
    l.LinkNode(b, 2, nullptr);
    TSLink<CELLIST> * pA = LinkAt(a, kSlot);
    TSLink<CELLIST> * pB = LinkAt(b, kSlot);

    // A positive next plus a non-negative offset: the next element's link at that offset.
    CHECK(pA->NextLink(kSlot) == pB);
    CHECK(NextLink2(pA, kSlot) == pB);
    CHECK(NextLink3(pA, kSlot) == pB);
    // A negative offset derives it from the previous link: this link minus this element.
    CHECK(pA->NextLink(-1) == pB);
    CHECK(NextLink2(pA, -1) == pB);
    CHECK(NextLink3(pA, -1) == pB);
    // The last link's next is the end marker: the terminator itself, whatever the offset.
    CHECK(pB->NextLink(kSlot) == &l.m_terminator);
    CHECK(NextLink2(pB, 0x40) == &l.m_terminator);
    CHECK(NextLink3(pB, -1) == &l.m_terminator);

    l.UnlinkAll();
    Free(a);
    Free(b);

    // The raw constructors: an unlinked link, an empty list at offset 0, an empty terminator.
    uint32_t aWords[6];
    memset(aWords, 0xcc, sizeof(aWords));
    CHECK(InitLink(aWords) == aWords);
    CHECK(aWords[0] == 0u);
    CHECK(aWords[1] == 0u);
    CHECK(aWords[2] == 0xccccccccu);
    memset(aWords, 0xcc, sizeof(aWords));
    CHECK(InitLink2(aWords + 1) == aWords + 1);
    CHECK(aWords[0] == 0xccccccccu);
    CHECK(aWords[1] == 0u);
    CHECK(aWords[2] == 0u);
    memset(aWords, 0xcc, sizeof(aWords));
    CHECK(InitLink3(aWords) == aWords);
    CHECK(List::InitLink(aWords + 2) == aWords + 2);
    CHECK(aWords[0] == 0u);
    CHECK(aWords[1] == 0u);
    CHECK(aWords[2] == 0u);
    CHECK(aWords[3] == 0u);
    CHECK(aWords[4] == 0xccccccccu);
    // Unknown9 and ChunkList::Unknown3 zero the four words after the first.
    memset(aWords, 0xcc, sizeof(aWords));
    CHECK(Unknown9(aWords) == aWords);
    CHECK(aWords[0] == 0xccccccccu);
    for (int i = 1; i <= 4; i++) {
        CHECK(aWords[i] == 0u);
    }
    CHECK(aWords[5] == 0xccccccccu);
    memset(aWords, 0xcc, sizeof(aWords));
    CHECK(ChunkList::Unknown3(aWords, 0, 0) == (void *)aWords);
    CHECK(aWords[0] == 0xccccccccu);
    for (int i = 1; i <= 4; i++) {
        CHECK(aWords[i] == 0u);
    }
    CHECK(aWords[5] == 0xccccccccu);

    StormLinkedListStrc tList;
    StormLinkedListStrc * (__fastcall * aInit[])(StormLinkedListStrc *) = {InitList2, InitList3, List::InitList};
    for (auto pfn : aInit) {
        memset(&tList, 0xcc, sizeof(tList));
        CHECK(pfn(&tList) == &tList);
        CHECK(tList.nLinkOffset == 0);
        CHECK(tList.head.pPrevLink == &tList.head);
        CHECK(tList.head.pNext == (intptr_t) ~(uintptr_t)&tList.head);
    }
    intptr_t (__fastcall * aTerm[])(StormLinkedListStrc *) = {InitTerminator3, InitTerminator4, InitTerminator5};
    for (auto pfn : aTerm) {
        memset(&tList, 0xcc, sizeof(tList));
        CHECK(pfn(&tList) == (intptr_t) ~(uintptr_t)&tList.head);
        CHECK(tList.head.pPrevLink == &tList.head);
        CHECK(tList.head.pNext == (intptr_t) ~(uintptr_t)&tList.head);
        // The terminator alone: the offset word is left as it was.
        CHECK(tList.nLinkOffset == (int32_t)0xcccccccc);
    }

    uint8_t aBytes[16];
    CHECK(ApplyLinkOffset(aBytes, 12) == aBytes + 12);
    CHECK(ApplyLinkOffset2(aBytes + 12, -8) == aBytes + 4);
    CHECK(Unknown8() == 4);
}

TEST_CASE("d2cmp: the slot-list array grows by its chunk size and builds and drops lists") {
    ListArray a;
    CHECK(InitArray(&a) == &a);
    CHECK(a.m_alloc == 0u);
    CHECK(a.m_count == 0u);
    CHECK(a.m_data == nullptr);
    CHECK(a.m_chunk == 0u);
    CHECK(a.Unknown2() == &a);

    // Below 0x15 the chunk is the largest power of two not above the count (at least 1); from
    // 0x15 on it is 0x15, which the array keeps.
    CHECK(a.CalcChunkSize(0) == 1u);
    CHECK(a.CalcChunkSize(1) == 1u);
    CHECK(a.CalcChunkSize(5) == 4u);
    CHECK(a.CalcChunkSize(0x14) == 0x10u);
    CHECK(a.m_chunk == 0u);

    // SetCount(5): chunk 4, so room for 8; five empty lists at the template offset.
    a.SetCount(5);
    CHECK(a.m_count == 5u);
    CHECK(a.m_alloc == 8u);
    REQUIRE(a.m_data != nullptr);
    for (uint32_t i = 0; i < 5; i++) {
        CAPTURE(i);
        CHECK(a.OperatorIndex(i) == a.m_data + i);
        CHECK(a.m_data[i].m_linkoffset == -572662307);
        CHECK(IsEmpty(&a.m_data[i]));
    }

    // Shrinking unlinks every node of the dropped lists and their terminators.
    a.m_data[4].SetLinkOffset(kSlot);
    CELLIST * n = Alloc();
    a.m_data[4].LinkNode(n, 2, nullptr);
    a.SetCount(2);
    CHECK(a.m_count == 2u);
    CHECK(a.m_alloc == 8u);
    CHECK(Unlinked(LinkAt(n, kSlot)));
    CHECK(Unlinked(&a.m_data[4].m_terminator));
    SetCount2(&a, 2);
    CHECK(a.m_count == 2u);
    // Growing within the allocation builds the new lists only.
    SetCount2(&a, 7);
    CHECK(a.m_count == 7u);
    CHECK(a.m_alloc == 8u);
    CHECK(IsEmpty(&a.m_data[6]));

    // Reserve(n, 1) rounds count + n to the chunk: 7 + 10 = 17, chunk 16, so 32.
    a.Reserve(10, 1);
    CHECK(a.m_alloc == 32u);
    CHECK(a.m_count == 7u);
    for (uint32_t i = 0; i < 7; i++) {
        CHECK(a.m_data[i].m_linkoffset == -572662307);
    }
    // Inside the allocation Reserve does nothing; unrounded it takes count + n as is.
    a.Reserve(25, 1);
    CHECK(a.m_alloc == 32u);
    a.Reserve(30, 0);
    CHECK(a.m_alloc == 37u);
    // Growing past 0x15 sets the kept chunk of 0x15: 40 rounds up to 42.
    a.SetCount(40);
    CHECK(a.m_chunk == 0x15u);
    CHECK(a.m_alloc == 42u);
    CHECK(a.m_count == 40u);
    CHECK(IsEmpty(&a.m_data[39]));

    // Clear destroys everything and zeroes the header, but keeps the chunk.
    a.Clear();
    CHECK(a.m_alloc == 0u);
    CHECK(a.m_count == 0u);
    CHECK(a.m_data == nullptr);
    CHECK(a.m_chunk == 0x15u);

    // The destructor copies on an array with lists in it.
    a.SetCount(3);
    DestructorUnwindThunk(&a);
    a.m_data = nullptr;
    a.m_count = 0;
    a.m_alloc = 0;
    a.SetCount(2);
    CHECK(a.ScalarDeletingDestructor(0) == &a);
    a.m_data = nullptr;
    a.m_count = 0;
    a.m_alloc = 0;

    ListArray * pHeap = (ListArray *)Storm::Source::SMem::SMemAlloc(sizeof(ListArray), __FILE__, __LINE__, 0);
    InitArray(pHeap);
    pHeap->SetCount(4);
    CHECK(pHeap->ScalarDeletingDestructor(1) == pHeap);
    Free(n);
}

TEST_CASE("d2cmp: the CELLIST array builds unlinked nodes and grows by eight") {
    CelArray a;
    CHECK(InitArray2(&a) == &a);
    CHECK(a.m_data == nullptr);
    // 256 / sizeof(CELLIST) is below 8, so the block step is 8.
    CHECK(a.CalcChunkSize(0) == 1u);
    CHECK(a.CalcChunkSize(3) == 2u);
    CHECK(a.CalcChunkSize(7) == 4u);
    CHECK(a.m_chunk == 0u);

    // The first New: count 1, chunk 1.
    CELLIST * p0 = a.New();
    CHECK(a.m_count == 1u);
    CHECK(a.m_alloc == 1u);
    CHECK(p0 == a.m_data);
    CHECK(Unlinked(LinkAt(p0, kSlot)));
    CHECK(Unlinked(LinkAt(p0, kFull)));
    CHECK(p0->m_frames.m_linkoffset == 0);
    CHECK(p0->m_frames.m_terminator.m_prevlink == &p0->m_frames.m_terminator);
    for (uint32_t i = 1; i < 9; i++) {
        CELLIST * p = a.New();
        CHECK(p == a.m_data + i);
        p->nFrameCount = i;
    }
    // Nine elements: the chunk reached the block step 8, kept from then on: 16.
    CHECK(a.m_count == 9u);
    CHECK(a.m_chunk == 8u);
    CHECK(a.m_alloc == 16u);
    CHECK(a.CalcChunkSize(100) == 8u);
    for (uint32_t i = 1; i < 9; i++) {
        CHECK(a.m_data[i].nFrameCount == i);
    }

    a.ReserveNoRound(3);
    CHECK(a.m_alloc == 16u);
    a.ReserveNoRound(10);
    CHECK(a.m_alloc == 19u);
    a.Reserve(5, 1);
    CHECK(a.m_alloc == 19u);
    a.Reserve(12, 1);
    CHECK(a.m_alloc == 24u);
    a.Reserve(20, 0);
    CHECK(a.m_alloc == 29u);
    CHECK(a.m_count == 9u);
    for (uint32_t i = 1; i < 9; i++) {
        CHECK(a.m_data[i].nFrameCount == i);
    }
    // Reallocating below the count destroys the cut elements.
    a.ReallocData(4);
    CHECK(a.m_alloc == 4u);
    CHECK(a.m_data[3].nFrameCount == 3u);
    a.m_count = 4;
    a.Destructor();
    a.m_data = nullptr;
    a.m_count = 0;
    a.m_alloc = 0;

    // DestructorUnwindThunk5 is the CELLIST array's New on the same header.
    a.m_chunk = 0;
    ((ListArray *)&a)->DestructorUnwindThunk5();
    CHECK(a.m_count == 1u);
    CHECK(Unlinked(LinkAt(a.m_data, kSlot)));
}

TEST_CASE("d2cmp: the CELLIST export table hands out unique handles under its lock") {
    Export t;
    HASHKEY_NONE tKey = {};
    // The constructor seeds the sequence from the table's own address (STORM.H's
    // TSExportTableSimple: ~this & 0x0fffffff); the case restarts it at 0 so handles count from 1.
    CHECK(t.nSequence == (~(uint32_t)(uintptr_t)&t & 0xfffffffu));
    CHECK(t.bWrapped == 0);
    t.nSequence = 0;
    CHECK(t.nSlotMask == 3u);
    CHECK(t.CalcSlot(0x12345) == 1u);

    // NewLock takes the lock for writing (handle 1) and the next sequence number.
    uint32_t h1 = 0;
    int32_t nLocked = 0;
    CELLIST * p1 = t.NewLock(&h1, &nLocked);
    REQUIRE(p1);
    CHECK(h1 == 1u);
    CHECK(nLocked == 1);
    CHECK(p1->m_hashval == 1u);
    CHECK(t.IsForWriting(nLocked) == 1);
    t.Unlock(nLocked);

    uint32_t h2 = 0;
    CELLIST * p2 = t.New(&h2);
    CHECK(h2 == 2u);
    CHECK(t.Ptr(1) == p1);
    CHECK(t.Ptr(2) == p2);
    CHECK(t.Ptr(3) == nullptr);
    CHECK(t.TSHashTable<CELLIST, HASHKEY_NONE>::Ptr(2, &tKey) == p2);

    // Lock for reading marks the handle -1; a missing node leaves the lock and returns 0.
    CHECK(t.Lock(2, &nLocked, 0) == p2);
    CHECK(nLocked == -1);
    CHECK(t.IsForWriting(nLocked) == 0);
    t.SyncLeaveLock(nLocked);
    CHECK(t.Lock(77, &nLocked, 1) == nullptr);
    CHECK(nLocked == 0);
    t.Unlock(0);
    t.SyncLeaveLock(0);
    t.SyncEnterLock(&nLocked, 0);
    CHECK(nLocked == -1);
    t.SyncLeaveLock(nLocked);
    t.SyncEnterLock(&nLocked, 5);
    CHECK(nLocked == 1);
    t.Unlock(nLocked);

    // After the sequence wraps, handles that are still in use are skipped: 0 is never handed
    // out, and 1 and 2 exist, so the next one is 3.
    t.nSequence = 0xffffffffu;
    CHECK(t.GenerateUniqueHandle() == 3u);
    CHECK(t.bWrapped == 1);
    uint32_t h4 = 0;
    CELLIST * p4 = t.New(&h4);
    CHECK(h4 == 4u);

    // DeleteUnlock frees the node and leaves the write lock taken by Lock.
    CHECK(t.Lock(1, &nLocked, 1) == p1);
    CHECK(nLocked == 1);
    t.DeleteUnlock(p1, nLocked);
    CHECK(t.Ptr(1) == nullptr);
    CHECK(t.Lock(4, &nLocked, 0) == p4);
    t.DeleteUnlock(p4, 0);
    t.SyncLeaveLock(nLocked);
    CHECK(t.Ptr(4) == nullptr);
    // With 1 free again the wrapped sequence hands it out.
    t.nSequence = 0;
    CHECK(t.GenerateUniqueHandle() == 1u);

    // Delete through the simple table and through the hash table.
    uint32_t h5 = 0;
    CELLIST * p5 = t.New(&h5);
    CHECK(h5 == 3u);  // 2 is still in use
    t.TSExportTableSimple<CELLIST, HCELLIST__ *, 0>::Delete(p5);
    CHECK(t.Ptr(3) == nullptr);
    t.TSHashTable<CELLIST, HASHKEY_NONE>::Delete(p2);
    CHECK(t.Ptr(2) == nullptr);
    CHECK(IsEmpty(&t.tFullList));
}

TEST_CASE("d2cmp: the CELLIST hash table unlinks, clears and destroys its slots") {
    TSHashTableReuse<CELLIST, HASHKEY_NONE, 0> t;
    HASHKEY_NONE tKey = {};
    CHECK(t.nChunkSize == 0x10u);
    CHECK(t.tReuseList.m_linkoffset == kSlot);
    CHECK(t.tFullList.m_linkoffset == kFull);

    std::vector<CELLIST *> v;
    for (uint32_t h = 0; h < 6; h++) {
        v.push_back(t.New(h, &tKey, 0, 0));
    }
    // Unlink takes a node out of its slot and the full list; a node already out is skipped.
    t.Unlink(v[2]);
    CHECK(Unlinked(LinkAt(v[2], kSlot)));
    CHECK(Unlinked(LinkAt(v[2], kFull)));
    CHECK(t.Ptr(2, &tKey) == nullptr);
    t.Unlink(v[2]);
    t.InternalDelete(v[2]);

    // InternalClear(1) unlinks every node and keeps them; the slot array stays.
    t.InternalClear(1);
    CHECK(IsEmpty(&t.tFullList));
    for (uint32_t i = 0; i < t.tSlotListArray.m_count; i++) {
        CHECK(IsEmpty(&t.tSlotListArray.m_data[i]));
    }
    CHECK(t.nFullnessIndicator == 0u);
    for (uint32_t h : {0u, 1u, 3u, 4u, 5u}) {
        CHECK(Unlinked(LinkAt(v[h], kSlot)));
        CHECK(Unlinked(LinkAt(v[h], kFull)));
        t.InternalDelete(v[h]);
    }

    // InternalClear(0) deletes the nodes through the table.
    for (uint32_t h = 10; h < 16; h++) {
        t.New(h, &tKey, 0, 0);
    }
    t.InternalClear(0);
    CHECK(IsEmpty(&t.tFullList));
    CHECK(t.Ptr(12, &tKey) == nullptr);
    CHECK(t.tSlotListArray.m_count == 4u);

    // TSHashTable::Destroy drops the slot array as well.
    t.New(1, &tKey, 0, 0);
    TSHashTable<CELLIST, HASHKEY_NONE> * pBase = &t;
    CELLIST * pKeep = t.Ptr(1, &tKey);
    t.TSHashTable<CELLIST, HASHKEY_NONE>::Destroy();
    CHECK(t.nSlotMask == 0u);
    CHECK(t.tSlotListArray.m_count == 0u);
    CHECK(t.tSlotListArray.m_data == nullptr);
    CHECK(Unlinked(LinkAt(pKeep, kSlot)));
    CHECK(Unlinked(LinkAt(pKeep, kFull)));
    pBase->TSHashTable<CELLIST, HASHKEY_NONE>::InternalDelete(pKeep);

    // TSHashTableReuse::Destroy and InternalDestroy clear its own lists.
    t.InternalDestroy();
    CHECK(IsEmpty(&t.tReuseList));
    t.TSHashTableReuse<CELLIST, HASHKEY_NONE, 0>::Destroy();
    CHECK(IsEmpty(&t.tReuseList));
}

// 64-bit divergence (OURS): the chunk list's template argument hardcodes 16, the chunk link's
// offset in 1.14d (the static_assert in Src/stpl_CELLIST.cpp pins 0x10 on 32-bit). With 8-byte
// pointers TSHashObjectChunk<CELLIST> puts pArray at 8 and m_link at 0x18, so a list built by
// Constructor() addresses the link 8 bytes early, over nArrayChunk and the padding. 1.14d never
// links a chunk (TSHashTableReuse<CELLIST>::InternalNew allocates nodes one by one), so it is
// latent.
TEST_CASE("d2cmp: the CELLIST chunk list's template offset is the chunk's link"
          * doctest::may_fail(sizeof(void *) == 8)) {
    ChunkList l;
    l.Constructor();
    CHECK(l.m_linkoffset == 16);
    CHECK(l.m_linkoffset == (int)offsetof(Chunk, m_link));
}

TEST_CASE("d2cmp: the CELLIST chunk list links, clears and frees its chunks") {
    ChunkList l;
    l.Constructor();
    // Linked at the chunk's real link offset, so the walk is the same on any pointer size (the
    // template offset is checked above).
    l.SetLinkOffset((int)offsetof(Chunk, m_link));
    Chunk * a = l.NewNode(2, 0, 0);
    Chunk * b = l.NewNode(2, 0, 0);
    Chunk * c = l.NewNode(1, 0, 0);
    REQUIRE(a);
    REQUIRE(b);
    REQUIRE(c);
    CHECK(a->nArrayAlloc == 0u);
    CHECK(a->pArray == nullptr);
    CHECK(ChunkNext(&l, nullptr) == c);
    CHECK(ChunkNext(&l, c) == a);
    CHECK(ChunkNext(&l, a) == b);
    CHECK(ChunkNext(&l, b) == nullptr);
    l.LinkNode(c, 1, b);
    CHECK(ChunkNext(&l, nullptr) == a);
    CHECK(ChunkNext(&l, b) == c);
    l.LinkNode(c, 2, a);
    CHECK(ChunkNext(&l, nullptr) == c);
    // NewNode with location 0 leaves the chunk unlinked.
    Chunk * d = l.NewNode(0, 0, 0);
    CHECK(d->m_link.m_prevlink == nullptr);
    CHECK(d->m_link.m_next == 0);

    // Assign: the source's offset, empty.
    ChunkList m;
    m.Constructor();
    m.SetLinkOffset(4);
    m.Assign(&l);
    CHECK(m.m_linkoffset == (int)offsetof(Chunk, m_link));
    CHECK(m.m_terminator.m_prevlink == &m.m_terminator);

    // UnlinkAndDestroy and the scalar deleting destructor take a chunk out of the list and
    // destroy its array; flag 1 frees it.
    UnlinkAndDestroy(a);
    CHECK(a->m_link.m_prevlink == nullptr);
    CHECK(ChunkNext(&l, nullptr) == c);
    CHECK(ChunkNext(&l, c) == b);
    Storm::Source::SMem::SMemFree(a, __FILE__, __LINE__, 0);
    CHECK(b->ScalarDeletingDestructor(0) == b);
    CHECK(ChunkNext(&l, c) == nullptr);
    Storm::Source::SMem::SMemFree(b, __FILE__, __LINE__, 0);
    CHECK(d->ScalarDeletingDestructor(1) == d);

    // A chunk whose array holds nodes: Clear destroys the array and frees the chunk.
    CelArray * pArray = (CelArray *)c;
    pArray->New();
    pArray->New();
    CHECK(c->nArrayCount == 2u);
    l.LinkNode(Unknown10((Chunk *)Storm::Source::SMem::SMemAlloc(sizeof(Chunk), __FILE__, __LINE__, 0)), 2, nullptr);
    l.Clear();
    CHECK(l.m_terminator.m_prevlink == &l.m_terminator);
    CHECK(ChunkNext(&l, nullptr) == nullptr);

    // UnlinkAll and the orphan destructor copy only unlink.
    Chunk * e = l.NewNode(2, 0, 0);
    Chunk * f = l.NewNode(2, 0, 0);
    l.UnlinkAll();
    CHECK(e->m_link.m_prevlink == nullptr);
    CHECK(ChunkNext(&l, nullptr) == nullptr);
    l.LinkNode(e, 2, nullptr);
    l.LinkNode(f, 2, nullptr);
    Destructor2(&l);
    CHECK(e->m_link.m_prevlink == nullptr);
    CHECK(f->m_link.m_prevlink == nullptr);
    CHECK(l.m_terminator.m_prevlink == nullptr);
    Destructor2(&l);
    Storm::Source::SMem::SMemFree(e, __FILE__, __LINE__, 0);
    Storm::Source::SMem::SMemFree(f, __FILE__, __LINE__, 0);
    l.SetLinkOffset((int)offsetof(Chunk, m_link));
}
